#include <windows.h>
#include <shlwapi.h>
#include <stdlib.h>

#include "macros.h"

#include "os.h"

#include "cmdline.h"
#include "inject.h"

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
	// Dialog boxes should be scaled to system DPI
	EnableDPIAwareness();

	// Resolve the directory of this executable; WoW.exe and LichCore.dll are both
	// expected to sit next to it
	LPWSTR pWowDirectory = malloc(MAX_PATH * sizeof(WCHAR));
	GetModuleFileName(NULL, pWowDirectory, MAX_PATH);
	AssertMessageBoxF(GetLastError() != ERROR_INSUFFICIENT_BUFFER, L"GetLastError() == ERROR_INSUFFICIENT_BUFFER");
	PathRemoveFileSpec(pWowDirectory);

	LPWSTR pWowExePath = malloc(MAX_PATH * sizeof(WCHAR));
	PathCombine(pWowExePath, pWowDirectory, L"WoW.exe");

	LPWSTR pCorePath = malloc(MAX_PATH * sizeof(WCHAR));
	PathCombine(pCorePath, pWowDirectory, L"LichCore.dll");

	WF_CMDLINE_PARSE_DATA cmdLineData = {0};
	cmdLineData.pWowExePath = pWowExePath;
	CmdLineParse(__argc, __wargv, &cmdLineData);

	AssertMessageBoxF(GetFileAttributes(cmdLineData.pWowExePath) != INVALID_FILE_ATTRIBUTES,
		L"WoW.exe not found. Place LichLoader.exe in the same directory as WoW 3.3.5a.");
	AssertMessageBoxF(GetFileAttributes(pCorePath) != INVALID_FILE_ATTRIBUTES,
		L"LichCore.dll not found. Place LichLoader.exe and LichCore.dll in the same directory as WoW 3.3.5a.");

	STARTUPINFO startupInfo = {0};
	PROCESS_INFORMATION processInfo = {0};

	startupInfo.cb = sizeof(startupInfo);
	// Pass shortcut properties to WoW executable
	startupInfo.wShowWindow = nCmdShow;
	startupInfo.dwFlags = STARTF_USESHOWWINDOW;

	LPWSTR pWowCmdLine = CmdLineFormat(&cmdLineData);

	// Create suspended so LichCore can hook the engine before any game code runs
	DWORD flags = CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT;
	BOOL processCreated =
		CreateProcess(NULL, pWowCmdLine, NULL, NULL, FALSE, flags, NULL, NULL, &startupInfo, &processInfo);
	AssertMessageBoxF(processCreated,
		L"Error creating process: %ls\r\n"
		L"This issue can occur if you have enabled compatibility mode on the WoW executable.",
		GetErrorMessage(GetLastError()));

	// LichCore is the only DLL the launcher injects. It loads the DLLs listed in
	// lichloader.txt itself, from inside the game, once the game starts.
	if(!RemoteLoadLibrary(pCorePath, processInfo.hProcess)) {
		TerminateProcess(processInfo.hProcess, 1);
		CloseHandle(processInfo.hThread);
		CloseHandle(processInfo.hProcess);
		MessageBoxF(L"LichCore.dll could not be loaded into WoW.exe, so the game was not started.\r\n%ls",
			pCorePath);
		return 1;
	}

	ResumeThread(processInfo.hThread);

	CloseHandle(processInfo.hProcess);
	CloseHandle(processInfo.hThread);

	return 0;
}
