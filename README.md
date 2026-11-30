# ViceHook

![ViceHook: script hook and .asi loader for GTA VI story mode under VIctory, with a full cheat menu](assets/social-preview.png)

[![Release](https://img.shields.io/github/v/release/0x000NULL/vicehook?color=ff3e9a)](https://github.com/0x000NULL/vicehook/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/0x000NULL/vicehook/total?color=2ee6d6)](https://github.com/0x000NULL/vicehook/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-30363d)](LICENSE)

**[Download v0.1.0](https://github.com/0x000NULL/vicehook/releases/latest)** · drop two files into
`%LOCALAPPDATA%\victory\mods` · press **F4** in game.

A script hook and `.asi` plugin loader for GTA VI story mode running under
[VIctory](https://github.com/trustno1-coder/VIctory-NVIDIA), in the spirit of
Script Hook V for GTA V. Plugins register a script, loop with `WAIT`, and call the game's
natives. **ViceMenu**, a full cheat menu, ships with it.

Target: the Xbox Series build v1.0.2.1 (`game_scarlett_master.exe`, PE timestamp
`1794606036`) under VIctory-NVIDIA. Offline story mode only; nothing here touches online play.

## Install

1. Run the game under VIctory-NVIDIA once, so `%LOCALAPPDATA%\victory` exists.
2. Copy `ViceHook.dll` and `ViceMenu.asi` (and any other `.asi` plugins) into
   `%LOCALAPPDATA%\victory\mods` (make the `mods` folder if it isn't there).
   VIctory loads every DLL in that folder at start; ViceHook then loads the `.asi`
   files beside it.
3. Start the game as usual. Press **F4** in game.

To uninstall, delete the two files. ViceHook writes `ViceHook.log` in the same folder:
look there first if something doesn't work.

## ViceMenu

| Key | |
|---|---|
| F4 | open / close |
| Num 8 / Num 2 | move |
| Num 4 / Num 6 | change a value |
| Num 5 | select |
| Num 0 | back |

Keep NumLock on: with it off the numpad sends the arrow keys, which VIctory maps to the d-pad.

- **Player**: god mode, heal (health and all six vitals), never wanted, clear or set the
  wanted level, police ignore you, everyone ignores you, no ragdoll, invisible, unlimited
  stamina, fast run with a speed choice, freeze, super jump, launch up, bring the other
  protagonist to you.
- **Weapons**: explosive bullets and one-shot kills (on the target you aim at), infinite ammo
  (no reload), the game's own cheat weapon sets (basic, gunslinger, heavy, stealth).
- **Vehicle**: repair and clean, indestructible, auto repair, engine power (up to x50), speed
  boost, stop, jump, flip upright, fix tyres, open / close all doors, lock / unlock, lights,
  engine on, seatbelt, invisible vehicle, explode.
- **Teleport**: to the map waypoint (waits for the ground to load), into the nearest vehicle,
  to the other protagonist, forward / up / down, three saved positions, no-clip (W/S along the
  camera, Space/Ctrl up and down, Shift faster).
- **Time**: hour ±1, presets, freeze clock, follow the PC clock, game speed (slow motion).
- **Weather**: eleven weather types, keep the weather, back to normal, rain, wind speed.
- **World**: traffic and pedestrian density, no random police / trains / boats, pedestrians
  flee, gravity, clear the area, explosion ahead.
- **Misc**: show position, speedometer, clear screen effects, next radio track, stop camera
  shake, log position.

Toggles are re-applied while on, because the game's own scripts set the same state back.
All of it was tried in game on 2026-11-30.

Not possible yet: spawning vehicles, peds and objects (GTA VI creates entities through async
natives that need a script-owned task object), single-weapon give, money, vehicle colours.

## Writing plugins

The SDK is `sdk/inc` plus `ViceHook.lib` (both in the release zip under `SDK/`).

```cpp
#include "natives.h"   // includes main.h, types.h, nativecaller.h

void scriptMain() {
    for (;;) {
        Ped me = PLAYER::PLAYER_PED_ID();
        Vector3 p = ENTITY::GET_ENTITY_COORDS(me, FALSE);
        char text[64];
        snprintf(text, sizeof(text), "%.1f %.1f %.1f", p.x, p.y, p.z);
        drawRect(0.40f, 0.01f, 0.20f, 0.03f, 0x101418E0);
        drawText(text, 0.50f, 0.014f, 0.018f, 0xFFFFFFFF, 1);
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

Build it as a DLL named `*.asi`, x64, linked against `ViceHook.lib`.

| Export | |
|---|---|
| `scriptRegister(module, main)` / `scriptUnregister(module)` | a script's main runs as a fiber on the game's script update thread |
| `scriptWait(ms)` / `WAIT(ms)` | give the frame back; resume after `ms` (0 = next frame) |
| `nativeInit(id)`, `nativePush64(cell)`, `nativeCall()` | call a native by its 64-bit id; `natives.h` wraps all 6,829 |
| `nativeExists(id)` | whether the id was found in the running game |
| `keyboardHandlerRegister(h)` / `Unregister` | key transitions while the game has focus (Script Hook V's signature) |
| `drawRect`, `drawText` | the 2D overlay: coordinates 0..1 of the window, colours `0xRRGGBBAA`; draw every frame |
| `getGameVersion()`, `getHookVersion()`, `getGameBase()`, `logLine()` | |

### How the GTA VI script VM differs from GTA V

- Natives have no name hashes. Each native's handler carries its own 64-bit id, which it
  writes out when called with a negative argument count. ViceHook reads those ids from the
  game's code at start and binds natives by id, so no addresses are hard-coded: 6,820 of the
  6,829 known ids bind on 1.0.2.1.
- Arguments and results are 8-byte cells. An entity is a 16-byte reference (two cells, `Entity`
  in `types.h`), not an int handle. A `Vector3` is two cells (x and y in one, z in the next).
- Headings are radians. Model keys are 64-bit.
- There is no global array; shared script state lives in module statics.
- There are no script drawing natives (the UI is data-bound), hence ViceHook's own overlay: a
  click-through layered window over the game, drawn with Direct2D. VIctory runs borderless, so
  it shows; it is hidden while nothing is drawn.

Names in `natives.h` come from the GTA VI NativeDB (see [NOTICE.md](NOTICE.md)). Each wrapper
carries the entry's confidence: `verified-*` names are checked in game, `corroborated` ones
match the code layout, `guide` names are unchecked. Argument meanings marked `Any` are unknown.

## Building

Visual Studio 2022 (MSVC, x64) and CMake 3.21+. MinHook is fetched at configure time.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
cmake --install build --config Release --prefix dist
```

`build\Release\selftest.exe <path to game_scarlett_master.exe>` checks the native scan and the
script-update signature against your dump offline (it only maps the file; no game code runs).

`python tools/gen_natives.py` regenerates `sdk/inc/natives.h` from `data/`.

A file named `ViceMenu.selftest` beside `ViceMenu.asi` makes the menu check itself once you're
in the world: it reads and writes the clock and position back, heals, opens the menu for a
minute and logs PASS/FAIL lines to `ViceHook.log`.

## How it works

1. VIctory loads `ViceHook.dll` from its `mods` folder before the game starts.
2. ViceHook waits for VIctory to map the game (`victory-image-*.dll`, the largest one), then
   scans its exception table for native handlers and reads each one's id.
3. It detours the handler of `PLAYER_PED_ID`, which nearly every game script calls every frame
   (about 100,000 call sites in 722 programs), and once per game frame (`GET_FRAME_COUNT`
   changes) ticks the plugin scripts there: on the game's update path, with a game script thread
   current. A tick polls the keyboard, switches to each script fiber whose wait is over, and
   publishes the frame's draw list to the overlay. Ticks always happen inside the same game
   script thread (the one calling on most frames, re-elected if it ends), because many ped and
   entity flags are owned by the script thread that set them: one set under another thread
   could not be cleared.
4. It loads every `.asi` beside it. Each one registers its scripts from `DllMain`.

Every native call is guarded: a fault is caught, logged once per native, and returns zeros.

## Licence

MIT for ViceHook's code ([LICENSE](LICENSE)). The native database and `natives.h` are CC BY
4.0. See [NOTICE.md](NOTICE.md). Not affiliated with Rockstar Games, Take-Two, VIctory or
Script Hook V.
