# LichLoader

A minimal DLL loader for **World of Warcraft: Wrath of the Lich King (3.3.5a, build 12340)**.

LichLoader starts `WoW.exe`, and early in the game's startup loads the DLLs listed in `lichloader.txt`. It does no game patching of its own: it exists only to load separate community DLLs that do.

It ships as two files:

- **`LichLoader.exe`**: the launcher. Starts the game and injects `LichCore.dll`.
- **`LichCore.dll`**: the in-game loader. Loads the DLLs in `lichloader.txt`, in order, and calls each one's optional `Load()` callback.

## How it works

**Launcher (`LichLoader.exe`), while the game is suspended:**

1. `CreateProcess(WoW.exe, ..., CREATE_SUSPENDED, ...)`: the game's main thread is created but not started.
2. Inject `LichCore.dll`: copy its path into the game (`VirtualAllocEx` + `WriteProcessMemory`), then run `LoadLibraryW` on it with `CreateRemoteThread`. This works because `kernel32.dll` is mapped at the same address in both processes. If LichCore fails to load, the launcher stops the game and shows a message.
3. `ResumeThread`: the game starts.

**In-game loader (`LichCore.dll`):**

4. While the game is still suspended, LichCore checks that `WoW.exe` is build 12340 and hooks `InitializeGlobal`, one of the first functions the game runs.
5. When the game calls `InitializeGlobal`, LichCore loads each DLL in `lichloader.txt`, in order, then calls each one's exported `Load()`, in the same order. This happens on the main thread, outside the Windows loader lock, before the game opens its data files or starts the engine. If a DLL fails to load, LichCore shows the Windows error (for example, error 193 for a 64-bit DLL) and continues with the next one.

## Requirements

- Windows.
- A 32-bit 3.3.5a `WoW.exe` (build 12340 — the standard 3.3.5a client).
- DLLs you want to load must also be **Win32 (x86)**. A 64-bit DLL fails with error 193, "%1 is not a valid Win32 application".

The launcher and `LichCore.dll` are built x86 for the same reason: `CreateRemoteThread` into a 32-bit target needs a 32-bit `LoadLibraryW` address, which a 64-bit process can't provide.

## Install

Download the latest `LichLoader-<version>.zip` from the [Releases](../../releases) page and extract **both** `LichLoader.exe` and `LichCore.dll` into your WoW folder, next to `WoW.exe`. Then create a `lichloader.txt` (see below).

## Runtime layout

```
WoW/
├── WoW.exe
├── LichLoader.exe
├── LichCore.dll
├── lichloader.txt
└── ...
```

`lichloader.txt` is plain UTF-8, one DLL path per line, `#` introduces a comment. Relative paths resolve against the WoW directory; absolute paths are honored as-is. Lines pointing at files that don't exist are silently skipped, so you can keep entries for optional or disabled mods without editing the file every time. The order of the lines is the load order. **Do not list `LichCore.dll`**: the launcher injects it automatically.

Example `lichloader.txt`:

```
# Community engine extensions
awesome_wotlk.dll

# Optional — only loaded if the file actually exists
mods/experimental.dll
```

Any CLI arguments passed to `LichLoader.exe` are forwarded verbatim to `WoW.exe`, so shortcuts that pass realmlist overrides or `-console` keep working.

## For DLL authors: the `Load()` callback

Your DLL's `DllMain` runs when LichCore loads it, early in the game's startup, before the data files, the engine, the Lua state and the login screen exist. Hooks you install then are in place before the game reaches the hooked functions.

For work that `DllMain` **can't** safely do (`LoadLibrary`, starting threads, enabling hooks, calling into sibling DLLs), export a `Load()` callback. LichCore calls it once, on the main thread and outside the loader lock, after all the DLLs in `lichloader.txt` are loaded, in list order:

```cpp
extern "C" __declspec(dllexport) unsigned long __cdecl Load(void) {
    // Return 0 on success, nonzero to report a failure.
    return 0;
}
```

`Load()` runs before the engine is up. To act on engine state, hook the function that creates it. Full contract, boot timeline and hook points: [docs/CONSUMER_INTEGRATION.md](docs/CONSUMER_INTEGRATION.md).

## Compatibility with awesome_wotlk

[awesome_wotlk](https://github.com/FrostAtom/awesome_wotlk) is a popular set of engine extensions and Lua API additions for 3.3.5a, distributed as a single DLL. LichLoader is fully compatible with it — drop `AwesomeWotlkLib.dll` next to `WoW.exe` and reference it in `lichloader.txt`:

```
AwesomeWotlkLib.dll
```

That's all. It installs its hooks from `DllMain` (no `Load()` needed). LichCore loads it before the engine starts, so its hooks are in place before the game reaches any of the functions it hooks.

## Building

Both targets are built with CMake and **must** be configured as Win32. MinHook (used by `LichCore.dll`) is a git submodule, so clone recursively:

```powershell
git clone --recursive https://github.com/brues-code/LichLoader.git
# already cloned without --recursive:
git submodule update --init --recursive
```

From the **x86** Visual Studio Native Tools command prompt:

```powershell
cmake -B build -A Win32
cmake --build build --config Release
```

Or with Ninja from the same x86 VS environment:

```powershell
cmake -B build -G Ninja
ninja -C build
```

The CMake configure step intentionally fails with `FATAL_ERROR` if `CMAKE_SIZEOF_VOID_P != 4`, so an accidental x64 configure will not produce broken binaries.

Build output is written to `bin/LichLoader.exe` and `bin/LichCore.dll`.

## License

See the upstream [VanillaFixes](https://github.com/hannesmann/vanillafixes) repository for the original loader sources this project is derived from.
