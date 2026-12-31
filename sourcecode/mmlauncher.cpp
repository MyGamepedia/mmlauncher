//========= Xenbase - MetaMod:Source Workshop Launcher ========================//
//
// Purpose: Expose the Workshop MetaMod VSP object to the Black Mesa plugin loader.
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

#include "mmlauncher.h"
#include <cstring>
#if defined(__linux__)
#include "linux_loader.h"
#else
#include "error.h"
#include "filesystem.h"
#include "vdfparser.h"
#include "workshop.h"
#endif

//-----------------------------------------------------------------------------
// Purpose: Only VSP queries belong to this loader. Other interface names would
//          enter MetaMod's separate GameDLL initialization path.
//-----------------------------------------------------------------------------
static bool IsServerPluginInterface( const char *pszName )
{
	static const char s_szPrefix[] = "ISERVERPLUGINCALLBACKS";
	constexpr size_t nPrefixLength = sizeof( s_szPrefix ) - 1;
	if ( !pszName || strncmp( pszName, s_szPrefix, nPrefixLength ) != 0 )
	{
		return false;
	}

	const char *pszVersion = pszName + nPrefixLength;
	return strspn( pszVersion, "0123456789" ) == 3 && pszVersion[ 3 ] == '\0';
}

//-----------------------------------------------------------------------------
// Purpose: Prefer the mod's own VDF. Otherwise acquire the Workshop factory
//          once, before the engine negotiates its supported callback version.
//-----------------------------------------------------------------------------
#if !defined(__linux__)
static CreateInterfaceFn InitializeLauncher()
{
	std::wstring modDirectory = GetModDirectory();
	DWORD dwAttributes = GetPathAttributes( modDirectory + L"\\addons\\metamod.vdf" );
	if ( dwAttributes != INVALID_FILE_ATTRIBUTES && !( dwAttributes & FILE_ATTRIBUTE_DIRECTORY ) )
	{
		// The engine discovers the local VDF independently, in either order.
		return nullptr;
	}

	std::wstring xenbaseDirectory = FindXenbaseDirectory( modDirectory );
	std::string contents = ReadDescriptor( xenbaseDirectory + L"\\addons\\metamod.vdf" );
	std::wstring library = ResolveMetamodLibrary( xenbaseDirectory, ParseMetamodVDF( contents ) );

	// Black Mesa also loads a server.dll. Always select the exact file and
	// restrict dependency lookup without changing the game's DLL search path.
	HMODULE hMetamod = LoadLibraryExW( library.c_str(), nullptr,
		LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32 );
	if ( !hMetamod )
	{
		DWORD dwError = GetLastError();
		LauncherSystemError( dwError, L"Failed to load Xenbase.\nFile: " + library );
	}

	CreateInterfaceFn pfnFactory = reinterpret_cast<CreateInterfaceFn>( GetProcAddress( hMetamod, "CreateInterface" ) );
	if ( !pfnFactory )
	{
		DWORD dwError = GetLastError();
		FreeLibrary( hMetamod );
		LauncherSystemError( dwError, L"Failed to load Xenbase. Missing CreateInterface in " + library );
	}

	if ( pfnFactory == CreateInterface )
	{
		FreeLibrary( hMetamod );
		LauncherError( L"Invalid addons\\metamod.vdf. The launcher cannot load itself." );
	}

	// The engine owns only mmlauncher.dll. Retain the LoadLibrary reference
	// for the process lifetime because the callback object belongs to MetaMod.
	return pfnFactory;
}
#endif

//-----------------------------------------------------------------------------
// Purpose: Return MetaMod's original object. The engine performs Load, Unload
//          and every other virtual call directly on that object.
//-----------------------------------------------------------------------------
void *MM_CALL CreateInterface( const char *pszName, int *pReturnCode )
{
	if ( IsServerPluginInterface( pszName ) )
	{
		try
		{
			// Function-local initialization runs outside DllMain and also caches
			// the local-install decision across the engine's 003/002/001 probes.
			static CreateInterfaceFn const s_pfnFactory = InitializeLauncher();
			if ( s_pfnFactory )
			{
				return s_pfnFactory( pszName, pReturnCode );
			}
		}
#if defined(__linux__)
		catch ( const std::exception &error )
		{
			ReportLauncherError( error.what() );
		}
		catch ( ... )
		{
			ReportLauncherError( "Unexpected failure while loading Xenbase." );
		}
#else
		catch ( const LauncherError_t &error )
		{
			ReportLauncherError( error );
		}
		catch ( ... )
		{
			ReportLauncherError( { L"Unexpected failure while loading Xenbase.", ERROR_SUCCESS } );
		}
#endif
	}

	if ( pReturnCode )
	{
		*pReturnCode = 1;
	}

	return nullptr;
}
