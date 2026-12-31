// SPDX-License-Identifier: GPL-3.0-or-later WITH LicenseRef-SourceEngine-Exception
// See EXCEPTION for the additional permission.
#pragma once
#include "mmlauncher.h"
#include <exception>

CreateInterfaceFn InitializeLauncher();
[[noreturn]] void ReportLauncherError( const char *message );
