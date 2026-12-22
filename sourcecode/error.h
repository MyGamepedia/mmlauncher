//========= Xenbase - MetaMod:Source Workshop Launcher ========================//
//
// Purpose: Keep the failing path and its Win32 status together during startup.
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

#pragma once

#include <windows.h>
#include <string>

struct LauncherError_t
{
	std::wstring	message;
	DWORD			dwError;
};

[[noreturn]] void LauncherError( const wchar_t *pwszMessage );
[[noreturn]] void LauncherSystemError( DWORD dwError, const std::wstring &message );
[[noreturn]] void ReportLauncherError( const LauncherError_t &error );
