# Writing a DLL that LichLoader loads

How a consumer DLL (for example WrathClassicAPI or awesome_wotlk) is loaded by
**LichLoader** and **LichCore.dll**, and when its code runs. Read this before you
write your DLL's entry points.

## Summary

- Build **Win32 (x86)**. LichCore refuses an x64 DLL with error 193.
- List your DLL in **`lichloader.txt`** (one path per line). Do **not** list `LichCore.dll`.
- Your `DllMain` and your optional **`Load()`** export both run on the game's main thread, early in startup: before the MPQ archives, the engine, FrameScript and the login screen exist.
- Install your hooks from `Load()` (outside the loader lock) or from `DllMain`. To act on engine state, hook the engine function that creates that state.

## How your DLL gets loaded

1. `LichLoader.exe` starts `WoW.exe` **suspended** and injects `LichCore.dll`. That is the only DLL the launcher injects.
2. `LichCore.dll` checks that `WoW.exe` is build 12340 and hooks `InitializeGlobal` (`0x004067F0`). The launcher resumes the game.
3. `CommonMain` calls `InitializeGlobal` once, on the main thread. Before the original function runs, LichCore:
   1. reads `lichloader.txt`;
   2. calls `LoadLibraryW` on each DLL, top to bottom. Your `DllMain(DLL_PROCESS_ATTACH)` runs here;
   3. calls each DLL's `Load()` export, top to bottom.
4. `InitializeGlobal` continues: command line, `Config.wtf`, the archives, then the event loop, the engine, FrameScript and the glue (login) screens.

If a DLL fails to load, LichCore shows its path and the Win32 error, then continues with the next DLL. The game keeps running.

## What has run before your code

Names are from wowdecomp (12340). Everything below is on the main thread.

```
CommonMain                      0x00406C70  Storm, SetPaths (cwd = game dir), crash handlers   ← already run
└ InitializeGlobal              0x004067F0  ← YOUR DllMain AND Load() RUN AT ITS ENTRY
  │                                           then: command line, Config.wtf, OpenArchives (0x00405DD0), event library, window
  └ EventDoMessageLoop          0x0047D060
    └ InitializeEngineCallback  0x004047E0  textures, M2, screen
      └ InitializeClient        0x00404130  FrameScript_Initialize (0x00819BB0), DB, world, ...
        └ CGlueMgr::Initialize  0x004DB9F0  once
          └ CGlueMgr::Resume    0x004DA5F0  rebuilds the glue Lua state, loads GlueXML.toc;
                                              runs again on leaving the world, on disconnect, on a glue reload
```

So when your code runs:

- No engine global is populated yet (CVars, archives, the Lua state, the device). Do not read them in `DllMain` or `Load()`.
- Every function listed above, apart from `CommonMain` and `InitializeGlobal`, has not run yet. A hook you install now sees its first call.
- A hook on `InitializeGlobal` itself never fires: that call is already in progress.

## The two entry points

### `DllMain(DLL_PROCESS_ATTACH)`

- **When:** during LichCore's `LoadLibraryW` of your DLL, on the main thread, **under the loader lock**.
- **Use for:** small, lock-safe setup. Hook installation works here (awesome_wotlk installs its Detours hooks from `DllMain`), but enabling a hook freezes threads, which MinHook documents as unsafe under the loader lock. Prefer `Load()` for that.
- **Must not:** call `LoadLibrary`, wait on threads, or call into sibling DLLs.
- **Return `TRUE`.** `FALSE` unloads your DLL and LichCore reports error 1114, "A dynamic link library (DLL) initialization routine failed".

### `Load()` (optional)

- **When:** on the main thread, **outside the loader lock**, after every DLL in `lichloader.txt` is mapped, in list order, once.
- **Use for:** installing hooks (`MH_Initialize`, create, enable), `LoadLibrary` of helper modules, starting worker threads, and calls into sibling DLLs.
- A nonzero return makes LichCore show a MessageBox naming your DLL and the returned value. The game keeps running.

## The `Load()` export contract

LichCore resolves your callback with `GetProcAddress(hModule, "Load")` and calls
it as `DWORD __cdecl Load(void)`. Export it **undecorated**:

```cpp
extern "C" __declspec(dllexport) unsigned long __cdecl Load(void) {
    // Runs on the main thread, outside the loader lock, early in startup.
    // Return 0 on success; nonzero to report a failure.
    return 0;
}
```

- The export name must be exactly `Load` (no `_Load@0`, no mangling). `extern "C"` + `__cdecl` gives that under MSVC; if you use a `.def` file, list `Load` there.
- A DLL that does all its setup in `DllMain` does not need to export `Load()`. LichCore skips it.

### Minimal skeleton

```cpp
#include <windows.h>
#include <MinHook.h>

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH)
        DisableThreadLibraryCalls(hinst);
    return TRUE;
}

extern "C" __declspec(dllexport) unsigned long __cdecl Load(void) {
    if (MH_Initialize() != MH_OK)
        return 1;
    // MH_CreateHook(...) for each engine hook, then:
    return MH_EnableHook(MH_ALL_HOOKS) == MH_OK ? 0 : 2;
}
```

## Acting on engine state

`Load()` runs too early for anything that needs the engine. Hook the function that
creates the state you need, and do the work in your detour:

| You need | Hook | Notes |
|---|---|---|
| Archives mounted | `OpenArchives` `0x00405DD0` | Post-hook |
| The Lua state | `FrameScript_Initialize` `0x00819BB0` | Created in `InitializeClient`. Recreated by `FrameScript_Flush` (`0x0081AC70`) |
| The login screen, once | `CGlueMgr::Initialize` `0x004DB9F0` | Called once per process |
| Each glue (login) build | `CGlueMgr::Resume` `0x004DA5F0` | Starts with `FrameScript_Flush`, so Lua functions registered earlier are lost. Register again on every call |

`CGlueMgr::Resume` resets the Lua state each time the glue screens are built. A
Lua function you register for GlueXML must be registered again on each call, not once.

## Build requirements

- **Win32 (x86)** only.
- Link the CRT statically (`/MT`, `MSVC_RUNTIME_LIBRARY MultiThreaded`). A dependency on a runtime DLL that is not installed fails with error 126, "The specified module could not be found".
- No LichLoader headers are needed. The only integration surface is the `Load()` export name and signature.

## Deployment

- Put your DLL anywhere under the game directory and add its path to `lichloader.txt` (UTF-8, one path per line, `#` for comments). Relative paths resolve against the game directory; absolute paths are used as-is. Paths that do not exist are silently skipped.
- **Order in `lichloader.txt` is the load order and the `Load()` order.**
- `LichLoader.exe` and `LichCore.dll` go next to `WoW.exe`. Do not list `LichCore.dll` in `lichloader.txt`.

## Verifying it works

- Put `OutputDebugStringW(L"...")` at the top of `Load()` and watch with DebugView. It fires once, before the game window appears.
- LichCore writes `OutputDebugString` traces prefixed `LichLoader:` for each `Load()` it calls (`Load() returned N for <path>`).

## Failure modes

| Symptom | Cause | Fix |
|---|---|---|
| "Failed to load ... Error 193" | DLL is x64 | Build Win32 |
| "Failed to load ... Error 126" | A dependency of your DLL is missing (often the VC++ runtime) | Link the CRT statically, or ship the dependency |
| "Failed to load ... Error 1114" | Your `DllMain` returned `FALSE` | Return `TRUE`; report problems from `Load()` |
| `Load()` never called | No `Load` export, or the name is mangled | `extern "C" __cdecl`, or a `.def` file |
| "Load() returned N" | Your `Load()` returned nonzero | Intended error channel: fix the underlying failure |
| Crash in your hook or `Load()` | Reading engine state that does not exist yet | Hook the function that creates it (table above) |
| "not the 3.3.5a build 12340 client" | `WoW.exe` is another build | LichLoader supports 12340 only |
