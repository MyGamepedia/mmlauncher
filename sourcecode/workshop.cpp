//========= Xenbase - MetaMod:Source Workshop Launcher ========================//
//
// Purpose: Find a Workshop descriptor and resolve its binary inside the selected item.
//
// Copyright (C) 2026 MyGamepedia
//
// This file is part of Metamod:Source Workshop Launcher.
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.
//
// Additional permission under GNU GPL version 3, section 7:
// See EXCEPTION for linking with Source Engine and game modules.
//
//=============================================================================//

#include "workshop.h"
#include "filesystem.h"
#include "error.h"

#include <algorithm>
#include <memory>

static const wchar_t s_wszMissingXenbase[] =
	L"Missing Xenbase from the Workshop catalog. Make sure you are subscribed to the addon.";

//-----------------------------------------------------------------------------
// Purpose: Recognize Workshop item directories without pinning a publisher ID.
//-----------------------------------------------------------------------------
static bool IsItemName( const wchar_t *pwszName )
{
	return *pwszName && pwszName[ wcsspn( pwszName, L"0123456789" ) ] == L'\0';
}

//-----------------------------------------------------------------------------
// Purpose: Support both common\<game>\<mod> and content\362890\<item>\<mod>.
//-----------------------------------------------------------------------------
static std::wstring GetWorkshopDirectory( const std::wstring &modDirectory )
{
	std::wstring parent = GetParentDirectory( modDirectory );
	std::wstring container = GetParentDirectory( parent );

	if ( !_wcsicmp( GetPathName( container ), L"362890" ) && IsItemName( GetPathName( parent ) ) )
	{
		return container;
	}

	if ( !_wcsicmp( GetPathName( container ), L"common" ) )
	{
		return GetParentDirectory( container ) + L"\\workshop\\content\\362890";
	}

	LauncherError( L"Cannot locate the Black Mesa Workshop catalog from the mod directory." );
}

//-----------------------------------------------------------------------------
// Purpose: Skip redirected directories while looking for a loose descriptor.
//-----------------------------------------------------------------------------
static bool IsContentDirectory( const std::wstring &directory, DWORD *pdwMissingError = nullptr )
{
	DWORD dwAttributes = GetPathAttributes( directory, pdwMissingError );
	return dwAttributes != INVALID_FILE_ATTRIBUTES && ( dwAttributes & FILE_ATTRIBUTE_DIRECTORY )
		&& !( dwAttributes & FILE_ATTRIBUTE_REPARSE_POINT );
}

//-----------------------------------------------------------------------------
// Purpose: Choose the first item with xenbase\addons\metamod.vdf. Remember an
//          incomplete install so the player can distinguish it from no item.
//-----------------------------------------------------------------------------
std::wstring FindXenbaseDirectory( const std::wstring &modDirectory )
{
	std::wstring workshopDirectory = GetWorkshopDirectory( modDirectory );
	std::wstring pattern = workshopDirectory + L"\\*";
	WIN32_FIND_DATAW entry;
	HANDLE hSearch = FindFirstFileW( pattern.c_str(), &entry );
	if ( hSearch == INVALID_HANDLE_VALUE )
	{
		DWORD dwError = GetLastError();
		if ( dwError == ERROR_FILE_NOT_FOUND || dwError == ERROR_PATH_NOT_FOUND )
		{
			LauncherSystemError( dwError, s_wszMissingXenbase );
		}

		LauncherSystemError( dwError, L"Cannot search " + workshopDirectory );
	}

	std::unique_ptr<void, decltype( &FindClose )> search( hSearch, FindClose );
	std::wstring incompleteRoot;
	DWORD dwDescriptorError = ERROR_SUCCESS;
	do
	{
		if ( !( entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) ||
			( entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ) || !IsItemName( entry.cFileName ) )
		{
			continue;
		}

		std::wstring root = workshopDirectory + L"\\" + entry.cFileName + L"\\xenbase";
		if ( !IsContentDirectory( root ) )
		{
			continue;
		}

		DWORD dwMissingError = ERROR_SUCCESS;
		if ( IsContentDirectory( root + L"\\addons", &dwMissingError ) )
		{
			DWORD dwAttributes = GetPathAttributes( root + L"\\addons\\metamod.vdf", &dwMissingError );
			if ( dwAttributes != INVALID_FILE_ATTRIBUTES &&
				!( dwAttributes & ( FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT ) ) )
			{
				return root;
			}
		}

		if ( incompleteRoot.empty() )
		{
			incompleteRoot = root;
			dwDescriptorError = dwMissingError;
		}
	}
	while ( FindNextFileW( hSearch, &entry ) );

	DWORD dwError = GetLastError();
	if ( dwError != ERROR_NO_MORE_FILES )
	{
		LauncherSystemError( dwError, L"Cannot finish searching " + workshopDirectory );
	}

	if ( !incompleteRoot.empty() )
	{
		if ( dwDescriptorError == ERROR_SUCCESS )
		{
			LauncherError( L"Invalid or redirected Xenbase addons directory or metamod.vdf." );
		}

		LauncherSystemError( dwDescriptorError,
			L"Failed to load Xenbase. Missing: addons\\metamod.vdf\n\n" + incompleteRoot );
	}

	LauncherError( s_wszMissingXenbase );
}

//-----------------------------------------------------------------------------
// Purpose: Resolve a relative KeyValues path without letting the descriptor
//          redirect the Windows loader outside this item's addons directory.
//-----------------------------------------------------------------------------
std::wstring ResolveMetamodLibrary( const std::wstring &xenbaseDirectory, std::wstring relativePath )
{
	std::replace( relativePath.begin(), relativePath.end(), L'/', L'\\' );
	if ( _wcsnicmp( relativePath.c_str(), L"addons\\", 7 ) ||
		relativePath.find_first_of( L":*?\"<>|\r\n\t" ) != std::wstring::npos )
	{
		LauncherError( L"Invalid file path in addons\\metamod.vdf. Expected a relative path under addons." );
	}

	size_t iExtension = relativePath.rfind( L'.' );
	if ( iExtension == std::wstring::npos || iExtension < relativePath.rfind( L'\\' ) )
	{
		relativePath += L".dll";
	}
	else if ( _wcsicmp( relativePath.c_str() + iExtension, L".dll" ) )
	{
		LauncherError( L"Expected a DLL in addons\\metamod.vdf." );
	}

	std::wstring path = xenbaseDirectory;
	size_t iStart = 0;
	for ( ;; )
	{
		size_t iEnd = relativePath.find( L'\\', iStart );
		std::wstring component = relativePath.substr( iStart, iEnd - iStart );

		// Win32 may strip trailing spaces and dots. This also rejects "." and "..".
		if ( component.empty() || component.back() == L'.' || component.back() == L' ' )
		{
			LauncherError( L"Invalid path component in addons\\metamod.vdf." );
		}

		path += L"\\" + component;
		DWORD dwMissingError = ERROR_SUCCESS;
		DWORD dwAttributes = GetPathAttributes( path, &dwMissingError );
		if ( dwAttributes == INVALID_FILE_ATTRIBUTES )
		{
			LauncherSystemError( dwMissingError,
				L"Failed to load Xenbase. Missing: " + relativePath + L"\n\n" + xenbaseDirectory );
		}

		bool bDirectory = ( dwAttributes & FILE_ATTRIBUTE_DIRECTORY ) != 0;
		if ( ( dwAttributes & FILE_ATTRIBUTE_REPARSE_POINT ) || bDirectory != ( iEnd != std::wstring::npos ) )
		{
			LauncherError( L"Invalid file or redirected path in addons\\metamod.vdf." );
		}

		if ( iEnd == std::wstring::npos )
		{
			return path;
		}

		iStart = iEnd + 1;
	}
}
