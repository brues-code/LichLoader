#pragma once

#include <windows.h>

// Load a DLL into the target process via CreateRemoteThread(LoadLibraryW).
// Returns TRUE if LoadLibraryW returned a module handle in the target.
BOOL RemoteLoadLibrary(LPCWSTR pDllPath, HANDLE hTargetProcess);
