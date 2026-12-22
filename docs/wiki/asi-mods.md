# How ViceHook loads .asi plugins

An `.asi` file is a Windows DLL with another ending. This page says which ones ViceHook loads, in what order, how a plugin says what it needs, and what happens when one crashes.

## Which files load

ViceHook loads every `*.asi` in the folder that holds `ViceHook.dll`. That's the mods folder. It doesn't look in subfolders.

- A file that isn't x64 or isn't a DLL doesn't load.
- An `.asi` that the launcher or another ASI loader already loaded isn't loaded a second time. The log says `plugin X.asi is already loaded (by the layer or an ASI loader): not loaded again`. Its script runs, but ViceHook can't reload it.
- To switch a plugin off, move it out of the folder or give it another ending, such as `.asi.off`. Then press Insert.
- If the folder has no `.asi`, the log says `no .asi plugins in <folder>`.

Only one ViceHook runs. A second copy, or a renamed one, stays off and the log names it. Plugins beside that copy don't load.

## Load order

Plugins load one after the other, in the order Windows lists the files. On an NTFS drive that's by name. Don't build on it. If your plugin needs another one, look for it when you use it, not when you load. [Events](cpp-events-and-storage.md) work in any order.

`getPluginInfo` lists the plugins of the last load in the order they were tried.

## What happens to each file

1. ViceHook reads the plugin's [manifest](#the-manifest), if it has one. If something it needs is missing, the plugin isn't loaded.
2. The file is copied to a folder in `%TEMP%\ViceHook` and loaded from there. So the file in the mods folder is never locked, and you can build over it while the game runs. `GetModuleFileName` still gives your plugin its path in the mods folder.
3. Windows calls your `DllMain` with `DLL_PROCESS_ATTACH`. Register your script, key handler and events there. Don't call natives or wait in it.
4. ViceHook calls your `ViceHookOnLoad`, if you export one.
5. A plugin made for VISE or ScriptHook VI gets that hook's own start call. See [Compatibility](cpp-compatibility.md).
6. Your script starts on the next frame the game runs scripts.

If a DLL that your plugin needs isn't part of Windows, put it in the mods folder. It's found there, even though the plugin runs from a copy.

## A plugin that uses ViceHookOnLoad

Some work isn't allowed in `DllMain`, like starting a process or loading another DLL. Do it in `ViceHookOnLoad`. This plugin reads a file beside itself there and shows the first line of it in the game:

```cpp
#include <stdio.h>
#include <string.h>

#include <atomic>

#include "natives.h"

static HMODULE g_module;
static char g_line[128] = "no hello.txt beside the plugin";
static std::atomic<bool> g_ready{false};

// ViceHook calls this once per load. No natives here.
extern "C" __declspec(dllexport) void ViceHookOnLoad() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_module, path, MAX_PATH);  // the path in the mods folder, not the copy's
    if (wchar_t* slash = wcsrchr(path, L'\\')) {
        wcscpy_s(slash + 1, MAX_PATH - (slash + 1 - path), L"hello.txt");
        FILE* f = nullptr;
        if (!_wfopen_s(&f, path, L"r")) {
            if (fgets(g_line, sizeof(g_line), f)) g_line[strcspn(g_line, "\r\n")] = 0;
            fclose(f);
        }
    }
    g_ready = true;
}

static void scriptMain() {
    while (!g_ready) WAIT(0);
    showNotification(g_line);
    for (;;) WAIT(1000);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}
```

- On the first load it runs on ViceHook's start thread. Your script may already be running on the game's thread, so share data with an atomic or a lock.
- On a reload it runs on the script thread, and the frame waits for it. Return quickly.
- Natives are refused in it on both threads.
- A fault in it is caught and logged.
- It isn't called for an `.asi` that something else loaded.

Since 0.9.1. An older ViceHook never calls it.

## The manifest

Since 0.21.0. Put `MyPlugin.manifest.ini` beside `MyPlugin.asi` to say what your plugin needs. A player who is missing something is then told what it is.

```ini
[plugin]
min_vicehook = 0.22.0
exports = textStyleCreate, layerDraw
tools = vicerpf.exe
version = 1.2.0
github = owner/repo
asset = MyPlugin-
```

| Key | What it says |
|---|---|
| `min_vicehook` | The oldest ViceHook the plugin runs on |
| `exports` | The ViceHook functions it calls, with commas between them |
| `tools` | Programs it runs. ViceHook looks for them in the mods folder, beside `ViceHook.dll` and on PATH. `vicerpf.exe` is also found where [`ViceHook.ini`](vicehook-ini.md) says it is |
| `version`, `github`, `asset` | Your release page, for the [update check](cpp-compatibility.md#the-update-check). Leave them out if you don't want one |

All the keys are optional. When something is missing, the plugin isn't loaded. A message in the game and a line in `ViceHook.log` name the plugin and each reason:

```text
plugin MyPlugin.asi not loaded: it needs ViceHook 0.22.0 or newer (this is 0.21.0); it needs vicerpf.exe, which isn't here (the mods folder, beside ViceHook.dll or on PATH)
```

`install.bat -Doctor` checks the same with the game closed. An older ViceHook doesn't read the file and loads the plugin as before.

## When it doesn't load

| The log says | Why |
|---|---|
| `did not load (Windows error 126)` | A DLL it needs isn't there |
| `did not load (Windows error 127): it needs A, B, which this ViceHook doesn't have` | It calls ViceHook functions that are newer than your ViceHook. Update ViceHook |
| `did not load (Windows error 193)` | It's 32-bit, or not a DLL |
| `did not load (Windows error 1114)` | Its own `DllMain` returned FALSE or failed |
| `not loaded: it needs ...` | Its manifest asks for something that's missing |

The other plugins load as usual. In the game, ViceMenu's [Mods page](menu-mods.md) lists each plugin and its error.

## When a plugin crashes

ViceHook catches a fault in a plugin's code on the script thread. The game goes on, and only the piece that faulted stops:

| What faulted | What stops |
|---|---|
| A script | That script |
| A key handler, event handler or native watcher | It's no longer called |
| A menu callback | Its page goes away |

The log names the plugin and the place:

```text
script of module 00007FFB12340000 (MyPlugin.asi) faulted (0xC0000005) at MyPlugin.asi+0x1A2B, writing 0x10 and was stopped
```

The third fault since the plugin loaded switches the whole plugin off. Its scripts, handlers, menu pages, hooks, drawing callbacks, textures and changed texts go. A message says `Plugin MyPlugin.asi switched off: it kept crashing (see ViceHook.log)`. Press Insert to try it again. Since 0.12.0.

ViceHook doesn't catch these:

- a fault on a thread your plugin started
- a fault in the game's own code after your plugin changed something, for example a hook or a memory write
- a script that never calls `WAIT`. The game hangs.

### The crash file

When the game itself dies, ViceHook writes `ViceHook-crash.txt` beside `ViceHook.dll`. It has the exception, the module and offset it happened in, the loaded plugins, and the last 16 natives with the plugin that called each. It stays on your PC. Attach it and `ViceHook.log` when you [report a bug](report-a-bug.md).

### Find the line

`MyPlugin.asi+0x1A2B` is an offset into your file. A map file turns it into a function name.

1. Add this to the end of your `CMakeLists.txt`:

   ```text
   target_link_options(MyPlugin PRIVATE "/MAP:${CMAKE_BINARY_DIR}/MyPlugin.map")
   ```

2. Build again and make the crash happen again.
3. Open `build\MyPlugin.map`. The column `Rva+Base` starts at `0000000180000000`, so look for `0000000180001A2B`. The function is the last one with a number at or below it.

## A slow plugin

A plugin that takes over 5 ms of a frame is named once in the log: `plugin X.asi takes N ms a frame (over 5 ms): the game may stutter`. Type `perf` in the [console](console.md) to see each plugin's time.

## Next

- [Hot reload](hot-reload.md)
- [Package and share](package-and-share.md)
- [Files and logs](files-and-logs.md)
