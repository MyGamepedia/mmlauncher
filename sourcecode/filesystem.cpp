//========= Xenbase - MetaMod:Source Workshop Launcher ========================//
//
// Purpose: Resolve paths from the loaded DLL and read bounded Workshop descriptors.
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

#include "filesystem.h"
#include "error.h"

#include <algorithm>
#include <memory>

// MSVC supplies the image base for the current DLL even without a custom DllMain.
extern "C" IMAGE_DOS_HEADER __ImageBase;

//-----------------------------------------------------------------------------
// Purpose: Return the last component of a normalized Windows path.
//-----------------------------------------------------------------------------
const wchar_t *GetPathName( const std::wstring &path )
{
	const wchar_t *pwszSlash = wcsrchr( path.c_str(), L'\\' );
	return pwszSlash ? pwszSlash + 1 : path.c_str();
}

//-----------------------------------------------------------------------------
// Purpose: Walk up one directory without silently accepting a relative path.
//-----------------------------------------------------------------------------
std::wstring GetParentDirectory( const std::wstring &path )
{
	size_t iSlash = path.rfind( L'\\' );
	if ( iSlash == std::wstring::npos )
	{
		LauncherError( L"Cannot determine the mod directory from the launcher path." );
	}

	return path.substr( 0, iSlash );
}

//-----------------------------------------------------------------------------
// Purpose: Locate the mod containing addons\mmlauncher.dll, independent of CWD.
//-----------------------------------------------------------------------------
std::wstring GetModDirectory()
{
	HMODULE hLauncher = reinterpret_cast<HMODULE>( &__ImageBase );
	std::wstring path( MAX_PATH, L'\0' );
	for ( ;; )
	{
		DWORD nLength = GetModuleFileNameW( hLauncher, path.data(), static_cast<DWORD>( path.size() ) );
		if ( !nLength )
		{
			DWORD dwError = GetLastError();
			LauncherSystemError( dwError, L"Cannot locate the launcher DLL." );
		}

		if ( nLength < path.size() )
		{
			path.resize( nLength );
			break;
		}

		path.resize( path.size() * 2 );
	}

	std::replace( path.begin(), path.end(), L'/', L'\\' );
	std::wstring addonsDirectory = GetParentDirectory( path );
	if ( _wcsicmp( GetPathName( addonsDirectory ), L"addons" ) != 0 )
	{
		LauncherError( L"Install mmlauncher.dll in the mod's addons directory." );
	}

	return GetParentDirectory( addonsDirectory );
}

//-----------------------------------------------------------------------------
// Purpose: Treat absent candidates as optional, but preserve genuine I/O errors.
//-----------------------------------------------------------------------------
DWORD GetPathAttributes( const std::wstring &path, DWORD *pdwMissingError )
{
	DWORD dwAttributes = GetFileAttributesW( path.c_str() );
	if ( dwAttributes == INVALID_FILE_ATTRIBUTES )
	{
		DWORD dwError = GetLastError();
		if ( dwError != ERROR_FILE_NOT_FOUND && dwError != ERROR_PATH_NOT_FOUND )
		{
			LauncherSystemError( dwError, L"Cannot access " + path );
		}

		if ( pdwMissingError )
		{
			*pdwMissingError = dwError;
		}
	}

	return dwAttributes;
}

//-----------------------------------------------------------------------------
// Purpose: Read one complete VDF without holding it open during module loading.
//-----------------------------------------------------------------------------
std::string ReadDescriptor( const std::wstring &path )
{
	HANDLE hFile = CreateFileW( path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
		OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr );
	if ( hFile == INVALID_HANDLE_VALUE )
	{
		DWORD dwError = GetLastError();
		LauncherSystemError( dwError, L"Failed to read " + path );
	}

	std::unique_ptr<void, decltype( &CloseHandle )> file( hFile, CloseHandle );
	LARGE_INTEGER fileSize;
	if ( !GetFileSizeEx( hFile, &fileSize ) )
	{
		DWORD dwError = GetLastError();
		LauncherSystemError( dwError, L"Failed to determine the size of " + path );
	}

	// A plugin descriptor contains a handful of keys, never bulk content.
	if ( fileSize.QuadPart <= 0 || fileSize.QuadPart > 65536 )
	{
		LauncherError( L"Invalid addons\\metamod.vdf size. Expected 1 to 65536 bytes." );
	}

	std::string contents( fileSize.LowPart, '\0' );
	DWORD nBytesRead = 0;
	if ( !ReadFile( hFile, contents.data(), fileSize.LowPart, &nBytesRead, nullptr ) )
	{
		DWORD dwError = GetLastError();
		LauncherSystemError( dwError, L"Failed to read " + path );
	}

	if ( nBytesRead != fileSize.LowPart )
	{
		LauncherSystemError( ERROR_HANDLE_EOF, L"Incomplete read of " + path );
	}

	return contents;
}
