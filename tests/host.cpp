//========= Xenbase - MetaMod:Source Workshop Launcher ========================//
//
// Purpose: Exercise the public factory in an isolated process, without starting the game.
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

#include <windows.h>
#include <cstdio>
#include <cstdarg>

typedef void *( __cdecl *CreateInterfaceFn )( const char *pszName, int *pReturnCode );

// Only the test host and the stand-in plugin share this tiny VSP contract.
class ITestPlugin
{
public:
	virtual bool Load( CreateInterfaceFn pfnEngine, CreateInterfaceFn pfnServer ) = 0;
	virtual void Unload() = 0;
	virtual bool IsLoaded() const = 0;
};

#if defined( TEST_PLUGIN )

class CTestPlugin : public ITestPlugin
{
public:
	bool Load( CreateInterfaceFn pfnEngine, CreateInterfaceFn pfnServer ) override;
	void Unload() override;
	bool IsLoaded() const override { return m_bLoaded; }

private:
	bool m_bLoaded = false;
};

//-----------------------------------------------------------------------------
// Purpose: Reject any attempt by the launcher to call Load on the engine's behalf.
//-----------------------------------------------------------------------------
bool CTestPlugin::Load( CreateInterfaceFn pfnEngine, CreateInterfaceFn pfnServer )
{
	if ( m_bLoaded || !pfnEngine || !pfnServer || pfnEngine == pfnServer )
	{
		return false;
	}

	m_bLoaded = true;
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Make the engine's direct Unload call observable in the host.
//-----------------------------------------------------------------------------
void CTestPlugin::Unload()
{
	m_bLoaded = false;
}

//-----------------------------------------------------------------------------
// Purpose: Deliberately accept only the oldest version to exercise all probes.
//-----------------------------------------------------------------------------
extern "C" __declspec( dllexport ) void *__cdecl CreateInterface( const char *pszName, int *pReturnCode )
{
	static CTestPlugin s_Plugin;
	bool bMatches = !strcmp( pszName, "ISERVERPLUGINCALLBACKS001" );
	if ( pReturnCode )
	{
		*pReturnCode = bMatches ? 0 : 1;
	}

	return bMatches ? &s_Plugin : nullptr;
}

#elif defined( TEST_TIER0 )

//-----------------------------------------------------------------------------
// Purpose: Capture fatal diagnostics and exit before the real UI fallback.
//-----------------------------------------------------------------------------
extern "C" __declspec( dllexport ) void __cdecl Error( const char *pszFormat, ... )
{
	va_list args;
	va_start( args, pszFormat );
	vprintf( pszFormat, args );
	va_end( args );
	fflush( stdout );
	ExitProcess( 90 );
}

#else

//-----------------------------------------------------------------------------
// Purpose: Check version negotiation with another server.dll loaded first.
//          Pass "local" as the second argument to expect a complete opt-out.
//-----------------------------------------------------------------------------
int wmain( int argc, wchar_t **ppwszArgs )
{
	static_assert( sizeof( void * ) == 4, "Use a Win32 developer prompt." );
	SetErrorMode( SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX );
	if ( argc != 3 || !LoadLibraryW( L"tier0.dll" ) || !LoadLibraryW( L"server.dll" ) )
	{
		return 1;
	}

	HMODULE hLauncher = LoadLibraryW( ppwszArgs[ 1 ] );
	if ( !hLauncher )
	{
		printf( "LoadLibraryW: %lu\n", GetLastError() );
		return 2;
	}

	CreateInterfaceFn pfnFactory = reinterpret_cast<CreateInterfaceFn>( GetProcAddress( hLauncher, "CreateInterface" ) );
	if ( !pfnFactory )
	{
		return 3;
	}

	// Unknown queries must never start a GameDLL or load a Workshop module.
	int iResult = -1;
	if ( pfnFactory( "ServerGameDLL010", &iResult ) || iResult != 1 ||
		pfnFactory( "ISERVERPLUGINCALLBACKS", nullptr ) || pfnFactory( nullptr, nullptr ) )
	{
		return 4;
	}

	if ( pfnFactory( "ISERVERPLUGINCALLBACKS003", nullptr ) )
	{
		return 5;
	}

	bool bLocal = !wcscmp( ppwszArgs[ 2 ], L"local" );
	iResult = -1;
	void *pPlugin = pfnFactory( "ISERVERPLUGINCALLBACKS002", &iResult );
	if ( !wcscmp( ppwszArgs[ 2 ], L"callbacks" ) )
	{
		if ( pPlugin || iResult != 1 )
		{
			return 11;
		}

		ITestPlugin *pTest = static_cast<ITestPlugin *>( pfnFactory( "ISERVERPLUGINCALLBACKS001", &iResult ) );
		if ( !pTest || iResult || pTest->IsLoaded() )
		{
			return 12;
		}

		// The returned object's vtable must live in the selected module.
		HMODULE hTest = GetModuleHandleW( L"callbacks.dll" );
		if ( !hTest )
		{
			return 13;
		}

		CreateInterfaceFn pfnTest = reinterpret_cast<CreateInterfaceFn>( GetProcAddress( hTest, "CreateInterface" ) );
		if ( !pTest->Load( pfnFactory, pfnTest ) || !pTest->IsLoaded() )
		{
			return 14;
		}

		pTest->Unload();
		return pTest->IsLoaded() ? 15 : 0;
	}

	if ( bLocal )
	{
		return ( !pPlugin && iResult == 1 && !pfnFactory( "ISERVERPLUGINCALLBACKS001", nullptr ) ) ? 0 : 6;
	}

	if ( !pPlugin || iResult != 0 || pfnFactory( "ISERVERPLUGINCALLBACKS002", nullptr ) != pPlugin )
	{
		return 7;
	}

	// A second DLL with the same basename must not win by accident.
	HMODULE hOwner = nullptr;
	if ( !GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
		reinterpret_cast<LPCWSTR>( pPlugin ), &hOwner ) || hOwner == hLauncher )
	{
		return 8;
	}

	wchar_t wszPath[ 32768 ];
	if ( !GetModuleFileNameW( hOwner, wszPath, ARRAYSIZE( wszPath ) ) || _wcsicmp( wszPath, ppwszArgs[ 2 ] ) )
	{
		return 9;
	}

	CreateInterfaceFn pfnDirect = reinterpret_cast<CreateInterfaceFn>( GetProcAddress( hOwner, "CreateInterface" ) );
	if ( !pfnDirect || pfnDirect( "ISERVERPLUGINCALLBACKS002", nullptr ) != pPlugin )
	{
		return 10;
	}

	return 0;
}
#endif
