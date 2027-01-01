# Your first C++ plugin

This takes you from an installed Visual Studio 2022 to a plugin that draws a line on the screen and puts a car in front of you. It takes about ten minutes, most of it the first build.

If you haven't picked a language yet, read [Which language to write a mod in](pick-a-language.md) first. For most mods Lua is enough.

## What you need

- ViceHook installed and working. Press F4 in the game: if the menu opens, it works. If not, [install it](install.md).
- Visual Studio 2022 with the workload "Desktop development with C++". The free Community edition is fine. The workload brings CMake with it.
- The ViceHook release zip, unzipped somewhere you can find it. The steps below use `C:\vicehook`. It's the same zip you installed from.

## Make the plugin

1. Open the Start menu and run "x64 Native Tools Command Prompt for VS 2022".
2. Make a folder for your code and go into it:

   ```bat
   mkdir C:\code
   cd /d C:\code
   ```

3. Make a new plugin from the template:

   ```bat
   C:\vicehook\vh.bat new cpp "First Plugin"
   ```

   It says `made .\first-plugin (cpp)`. The new folder has the plugin's code in `src\plugin.cpp`, the build in `CMakeLists.txt`, and a copy of the SDK in `SDK\`.

You can also start from GitHub: press "Use this template" on [vicehook-plugin-template](https://github.com/0x000NULL/vicehook-plugin-template) and clone your copy. Then the plugin is called `MyPlugin` in the steps below.

## Write the code

Open `first-plugin\src\plugin.cpp`, delete what's there and paste this:

```cpp
#include <stdio.h>

#include <atomic>

#include "natives.h"  // brings main.h with it: every ViceHook function and every native

static std::atomic<bool> g_spawn{false};

// Runs for every key press. Don't call natives here: note the key and let the script do the work.
static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key == VK_F12 && !wasDown && !isUp) g_spawn = true;
}

static void spawnCar() {
    const Ped me = PLAYER::PLAYER_PED_ID();
    const Vector3 ahead = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me, Vector3{0.0f, 5.0f, 0.0f});
    Vehicle car;
    // 0x4892BE1F9E76DE37 is the game's key for the model "banshee"
    if (spawnVehicle(0x4892BE1F9E76DE37ull, ahead, ENTITY::GET_ENTITY_HEADING(me), &car))
        showNotification("Here's a Banshee");
    else
        showNotification("No car: see ViceHook.log");
}

static void scriptMain() {
    logLine("First plugin: running");
    for (;;) {
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), FALSE);
        char line[96];
        snprintf(line, sizeof(line), "You are at %.0f, %.0f, %.0f. F12 for a car.", at.x, at.y, at.z);
        drawRect(0.35f, 0.02f, 0.30f, 0.035f, 0x101418D0);  // left, top, width, height, colour as RRGGBBAA
        drawText(line, 0.50f, 0.026f, 0.020f, 0xFFFFFFFF, 1);  // 1 centres it on 0.50
        if (g_spawn.exchange(false)) spawnCar();
        WAIT(0);  // give the frame back to the game, and go on in the next one
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
```

Three things to know about it:

- `scriptMain` never returns. It does one frame's work, then calls `WAIT(0)`. Leave out the `WAIT` and the game hangs.
- Natives only work inside `scriptMain` and what it calls, and in menu callbacks. A key handler is not one of those, so it only sets a flag.
- Positions on the screen go from 0 to 1, so 0.5 is the middle on every monitor.

## Build it

1. In the same command prompt, go into the plugin's folder:

   ```bat
   cd first-plugin
   ```

2. Set up the build. You do this once:

   ```bat
   cmake -S . -B build -G "Visual Studio 17 2022" -A x64
   ```

3. Build:

   ```bat
   cmake --build build --config Release
   ```

The plugin is `build\Release\FirstPlugin.asi`. The template treats warnings as errors, so a build with a warning makes no file. The first error in the list is the one to fix.

## Try it without the game

The build also makes vhsim, which runs a plugin against a stand-in ViceHook. This presses F12 and checks that the plugin asked for a car:

```bat
build\vhsim\vhsim.exe build\Release\FirstPlugin.asi --key F12 --expect "log: First plugin: running" --expect "called spawnVehicle"
```

The last line says `PASS: 2 of 2`. The stand-in has no cars, so the plugin's message is "No car: see ViceHook.log" here.

## Run it in the game

1. Copy `FirstPlugin.asi` into your mods folder, beside `ViceHook.dll`:

   ```bat
   copy build\Release\FirstPlugin.asi "C:\path\to\mods\"
   ```

   [Launchers](launchers.md) says where the mods folder is for each one.
2. Start the game and load into the world. If the game is already running, press Insert. That reloads every plugin.
3. Look at the top of the screen. A dark box says where you are, and the numbers change as you walk.
4. Press F12 somewhere with room in front of you. A Banshee shows up 5 metres ahead, and a message says "Here's a Banshee".

<!-- picture: first-plugin | the game with the dark box "You are at ..., F12 for a car." at the top middle, a Banshee in front of the player and the "Here's a Banshee" message -->

## Change it while the game runs

1. Change something in `plugin.cpp`, for example the text or the colour.
2. Build it and copy it again. The game doesn't lock the file, so both work while it runs.
3. Press Insert in the game.

[Hot reload](hot-reload.md) says what a reload keeps and what it takes away.

## When it doesn't load

Open `ViceHook.log`. It's in the mods folder, beside `ViceHook.dll`. Search it for the name of your plugin.

| The log says | What to do |
|---|---|
| `plugin FirstPlugin.asi loaded` | It loaded. If you see nothing on the screen, look further down for `faulted` |
| nothing about your plugin | The file isn't beside the `ViceHook.dll` that runs. `no .asi plugins in ...` in the log names the folder it looked in |
| `did not load (Windows error 193)` | It's a 32-bit build. Run the cmake step with `-A x64` in a new `build` folder |
| `did not load (Windows error 126)` | It needs a DLL that isn't there. Put that DLL in the mods folder, or build with the template's `CMakeLists.txt`, which needs none |
| `did not load (Windows error 127): it needs ..., which this ViceHook doesn't have` | It was built with a newer SDK than the ViceHook you run. Update ViceHook |
| `not loaded: it needs ...` | Its [manifest](asi-mods.md#the-manifest) asks for something that's missing |
| `script of module ... faulted (0xC0000005) at FirstPlugin.asi+0x...` | Your code read or wrote a bad address. The script stopped there. The [crash part](asi-mods.md#when-a-plugin-crashes) says how to find the line |

No `ViceHook.log` at all means ViceHook itself didn't start. Go to [Troubleshooting](../TROUBLESHOOTING.md).

If F12 does nothing but the box is there, another program may take the key. Change `VK_F12` to a letter such as `'K'` and build again.

## Keys that are taken

| Keys | Who uses them |
|---|---|
| F1 to F3, F7 to F9 | VIctory |
| F5, F6, F8, F10 | larp, VODKA and darner. darner also has F1 and F9 |
| F3, F8 | FoxHound |
| F9, F10, F12 | Coroq |
| F6 to F12, [ and ] | EngineHook |
| F4 | ViceMenu. While it's open it also takes the arrows, Enter, Backspace, Home, End and the numpad |
| F11 | the Garage mod |
| Insert | plugin reload |
| F12 | the Lua template's sample mod |

A menu item needs no key at all. [Menu pages](cpp-menu-pages.md) shows how to add one to ViceMenu.

## Next

- [Scripts and natives](cpp-scripts-and-natives.md) for how a script runs and how to call the game.
- [Natives](natives.md) to find the one you need and see if its name was checked.
- [Drawing](cpp-drawing.md), [Vehicles](cpp-vehicles.md) and [Peds, weapons and money](cpp-world.md) for what ViceHook adds to them.
- [Package and share](package-and-share.md) when it's ready for other people.
