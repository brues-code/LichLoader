#include <windows.h>
#include <shlwapi.h>
#include <stdlib.h>
#include <string.h>

#include <MinHook.h>

#include "macros.h"
#include "os.h"

#include "loader.h"

// InitializeGlobal in WoW 3.3.5a build 12340 (image base 0x400000; names from
// wowdecomp). CommonMain calls it exactly once, on the main thread, after Storm
// is up and the working directory is the game's, and before the command line,
// Config.wtf, the MPQ archives, the event loop, the engine, FrameScript and the
// glue screens. LichCore loads the consumer DLLs at its entry, so they can hook
// any of those before the game reaches them.
#define INITIALIZE_GLOBAL_ADDR 0x004067F0

// The first 16 bytes of InitializeGlobal in build 12340:
//   push ebp; mov ebp,esp; sub esp,0x238; push 0x11; push 0x009E1BE0
// The pushed .rdata address pins the build. Any other WoW.exe is refused rather
// than patched blind.
static const BYTE g_initializeGlobalPrologue[] = {
	0x55, 0x8B, 0xEC, 0x81, 0xEC, 0x38, 0x02, 0x00, 0x00, 0x6A, 0x11, 0x68, 0xE0, 0x1B, 0x9E, 0x00
};

// Returns its result in AL: CommonMain runs the message loop only when it is set.
typedef BOOLEAN(__cdecl *InitializeGlobal_t)(void);
static InitializeGlobal_t o_InitializeGlobal = NULL;

// Contract for a consumer DLL's optional init hook. Nonzero = failure.
typedef DWORD(__cdecl *PLOAD)(void);

// Load every DLL in lichloader.txt, in order, then call each one's exported
// Load(), in the same order. Runs on the main thread, outside the loader lock,
// so a failed load reports its real Win32 error.
static void LoadConsumers(void) {
	WCHAR gameDir[MAX_PATH];
	GetModuleFileName(NULL, gameDir, MAX_PATH);
	PathRemoveFileSpec(gameDir);

	WCHAR configPath[MAX_PATH];
	PathCombine(configPath, gameDir, L"lichloader.txt");

	WF_DLL_LIST_PARSE_DATA dllList = {0};
	LoaderParseConfig(gameDir, configPath, &dllList);

	HMODULE *pModules = calloc(dllList.nAdditionalDLLs, sizeof(HMODULE));

	// Map every DLL first, so each Load() can rely on all of its siblings being present
	for(int i = 0; i < dllList.nAdditionalDLLs; i++) {
		pModules[i] = LoadLibrary(dllList.pAdditionalDLLs[i]);
		if(!pModules[i]) {
			DWORD error = GetLastError();
			MessageBoxF(L"Failed to load:\r\n%ls\r\n\r\nError %lu: %ls\r\n"
				L"DLLs must be built for Win32 (x86) and target WoW 3.3.5a.",
				dllList.pAdditionalDLLs[i], error, GetErrorMessage(error));
		}
	}

	for(int i = 0; i < dllList.nAdditionalDLLs; i++) {
		// Load() is optional: a DLL that finishes its setup in DllMain need not export it
		PLOAD pLoad = pModules[i] ? (PLOAD)GetProcAddress(pModules[i], "Load") : NULL;
		if(pLoad) {
			DWORD result = pLoad();
			DebugOutputF(L"Load() returned %lu for %ls", result, dllList.pAdditionalDLLs[i]);
			if(result) {
				MessageBoxF(L"A DLL reported a load failure (Load() returned %lu):\r\n%ls",
					result, dllList.pAdditionalDLLs[i]);
			}
		}

		free(dllList.pAdditionalDLLs[i]);
	}

	free(pModules);
	free(dllList.pAdditionalDLLs);
}

// Detour for InitializeGlobal. Load the consumers before the game's own
// initialization starts. CommonMain calls InitializeGlobal only once, so this
// needs no run-once guard.
static BOOLEAN __cdecl h_InitializeGlobal(void) {
	LoadConsumers();
	return o_InitializeGlobal();
}

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
	if(fdwReason != DLL_PROCESS_ATTACH) {
		return TRUE;
	}

	DisableThreadLibraryCalls(hinstDLL);

	// Returning FALSE fails the launcher's LoadLibraryW, and the launcher then
	// terminates the game: there is no point starting it without its DLLs.
	if(memcmp((LPCVOID)INITIALIZE_GLOBAL_ADDR, g_initializeGlobalPrologue, sizeof(g_initializeGlobalPrologue)) != 0) {
		MessageBoxF(L"This WoW.exe is not the 3.3.5a build 12340 client that LichLoader supports.");
		return FALSE;
	}

	// The process is still suspended, so the hook is in place before any game code runs
	if(MH_Initialize() != MH_OK ||
		MH_CreateHook((LPVOID)INITIALIZE_GLOBAL_ADDR, &h_InitializeGlobal, (LPVOID *)&o_InitializeGlobal) != MH_OK ||
		MH_EnableHook((LPVOID)INITIALIZE_GLOBAL_ADDR) != MH_OK) {
		MessageBoxF(L"LichCore could not hook WoW.exe.");
		return FALSE;
	}

	return TRUE;
}
