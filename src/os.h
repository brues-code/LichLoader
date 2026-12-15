#pragma once

#include <windows.h>

// System message text for a Win32 error code
LPWSTR GetErrorMessage(DWORD error);

// Set process DPI awareness using SetProcessDpiAwarenessContext (if available) or SetProcessDPIAware
void EnableDPIAwareness();
