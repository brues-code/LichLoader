#include <windows.h>

#include "inject.h"

BOOL RemoteLoadLibrary(LPCWSTR pDllPath, HANDLE hTargetProcess) {
	SIZE_T dllPathSize = (wcslen(pDllPath) + 1) * sizeof(WCHAR);
	LPVOID pRemoteDllPath = VirtualAllocEx(hTargetProcess, NULL, dllPathSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
	if(!pRemoteDllPath) {
		return FALSE;
	}

	BOOL loaded = FALSE;
	if(WriteProcessMemory(hTargetProcess, pRemoteDllPath, pDllPath, dllPathSize, NULL)) {
		// LoadLibraryW shares its address between launcher and target because kernel32
		// loads at the same base in both 32-bit processes
		HANDLE hThread = CreateRemoteThread(
			hTargetProcess, NULL, 0, (LPTHREAD_START_ROUTINE)&LoadLibraryW, pRemoteDllPath, 0, NULL);

		if(hThread) {
			// No timeout: the path string must stay valid until LoadLibraryW is done with it
			WaitForSingleObject(hThread, INFINITE);

			// The exit code is LoadLibraryW's return, the HMODULE (both processes are 32-bit)
			DWORD remoteModule = 0;
			loaded = GetExitCodeThread(hThread, &remoteModule) && remoteModule;
			CloseHandle(hThread);
		}
	}

	VirtualFreeEx(hTargetProcess, pRemoteDllPath, 0, MEM_RELEASE);
	return loaded;
}
