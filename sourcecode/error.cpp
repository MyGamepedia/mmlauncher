//========= Xenbase - MetaMod:Source Workshop Launcher ========================//
//
// Purpose: Report a fatal startup failure through the engine or the Windows desktop.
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

#include "error.h"

typedef void ( __cdecl *TierErrorFn )( const char *pszFormat, ... );

//-----------------------------------------------------------------------------
// Purpose: Stop initialization on an invalid layout or malformed descriptor.
//-----------------------------------------------------------------------------
void LauncherError( const wchar_t *pwszMessage )
{
	throw LauncherError_t{ pwszMessage, ERROR_SUCCESS };
}

//-----------------------------------------------------------------------------
// Purpose: Preserve the original error across path formatting and cleanup.
//-----------------------------------------------------------------------------
void LauncherSystemError( DWORD dwError, const std::wstring &message )
{
	throw LauncherError_t{ message, dwError };
}

//-----------------------------------------------------------------------------
// Purpose: Use the engine's fatal error handler when tier0 is already loaded.
//-----------------------------------------------------------------------------
void ReportLauncherError( const LauncherError_t &error )
{
	std::wstring message = L"mmlauncher.dll: " + error.message;
	if ( error.dwError != ERROR_SUCCESS )
	{
		message += L"\n\nWindows Error " + std::to_wstring( error.dwError );
		wchar_t wszDescription[ 2048 ];
		DWORD nLength = FormatMessageW( FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
			nullptr, error.dwError, 0, wszDescription, ARRAYSIZE( wszDescription ), nullptr );
		if ( nLength )
		{
			message += L":\n";
			message += wszDescription;
		}
	}

	HMODULE hTier0 = GetModuleHandleW( L"tier0.dll" );
	if ( hTier0 )
	{
		TierErrorFn pfnError = reinterpret_cast<TierErrorFn>( GetProcAddress( hTier0, "Error" ) );
		if ( pfnError )
		{
			// Tier0 takes a narrow printf format. Paths may contain percent signs.
			int nBytes = WideCharToMultiByte( CP_UTF8, 0, message.c_str(), -1, nullptr, 0, nullptr, nullptr );
			if ( nBytes > 0 )
			{
				std::string utf8Message( nBytes, '\0' );
				if ( WideCharToMultiByte( CP_UTF8, 0, message.c_str(), -1, utf8Message.data(), nBytes, nullptr, nullptr ) )
				{
					pfnError( "%s", utf8Message.c_str() );
				}
			}
		}
	}

	// Returning a null factory result alone would let the game run without Xenbase.
	MessageBoxW( nullptr, message.c_str(), L"Xenbase", MB_OK | MB_ICONERROR | MB_SETFOREGROUND );
	ExitProcess( EXIT_FAILURE );
}
