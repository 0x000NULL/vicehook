# ViceHook: GTA VI script hook, .asi loader and trainer

![ViceHook: script hook and .asi loader for GTA VI story mode, with a full cheat menu](assets/social-preview.png)

[![Release](https://img.shields.io/github/v/release/0x000NULL/vicehook?color=ff3e9a)](https://github.com/0x000NULL/vicehook/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/0x000NULL/vicehook/total?color=2ee6d6)](https://github.com/0x000NULL/vicehook/releases)
[![Build](https://github.com/0x000NULL/vicehook/actions/workflows/build.yml/badge.svg)](https://github.com/0x000NULL/vicehook/actions/workflows/build.yml)

[中文说明](README.zh-CN.md)

ViceHook is a script hook for GTA VI, like Script Hook V is for GTA V. It loads `.asi` plugins and Lua mods into the
game, and it comes with ViceMenu, which is a mod menu.

It's for offline story mode on the Xbox Series build v1.0.2.1 (`game_scarlett_master.exe`, PE timestamp `1794606036`)
running on a PC under an Xbox compatibility layer. That's VIctory, darner, larp and their forks. Nothing in it touches
online play.

Only download it from this repo's [Releases](https://github.com/0x000NULL/vicehook/releases) or the mirror at
[projects.ethanaldrich.net/vicehook](https://projects.ethanaldrich.net/vicehook/). Every zip has a `.sha256` next to
it. I don't make or check the copies that get posted anywhere else, or the menus built on ViceHook, so problems with
those need to go to whoever published them.

## Install

1. Run the game under your layer once.
2. Download the [latest release](https://github.com/0x000NULL/vicehook/releases/latest), unzip it and run
   `install.bat`. It finds the mods folder for each layer on the PC and copies `ViceHook.dll` and `ViceMenu.asi`
   there. Close the game first.
3. Start the game and press F4 (or RB + d-pad right on a pad) to open ViceMenu.

To do it by hand, copy `ViceHook.dll` and `ViceMenu.asi` into the layer's mods folder. For VIctory that's
`%LOCALAPPDATA%\victory\mods` (make the folder if it isn't there).

To uninstall, delete those two files. If something doesn't work, look at `ViceHook.log` in the same folder first.

[docs/INSTALL.md](docs/INSTALL.md) has the mods folder for every layer, the installer's options, and what it does
when another mod already put a `ViceHook.dll` there. What's been run under each layer is in
[docs/COMPAT.md](docs/COMPAT.md). For a later game build, see [docs/NEW-BUILD.md](docs/NEW-BUILD.md).

## ViceMenu

ViceMenu is the mod menu that comes with ViceHook. It works with a keyboard (with or without a numpad) or an Xbox
pad, and it's in English and Simplified Chinese.

| Keyboard | Without a numpad | Xbox pad | |
|---|---|---|---|
| F4 | F4 | RB + d-pad right | open / close |
| Num 8 / Num 2 | Up / Down | d-pad up / down | move |
| Num 4 / Num 6 | Left / Right | d-pad left / right | change a value |
| Num 5 | Enter | A | select |
| Num 0 | Backspace | B | back |
| Num * | End | Y | add or remove a spawn favourite |
| Num / | Home | | give the item a hotkey |

What's in it:

- Player: god mode, heal, wanted level, no ragdoll, invisible, fast run, super jump, walk on water, add cash, and
  changing your player model
- Weapons: 117 weapons by category, infinite ammo, explosive bullets
- Vehicle: paint, window tint, neon, wheels and 475 rim styles, repair, engine power and performance parts
- Spawn: 325 vehicles, about 13,500 props and about 1,000 peds, with search, favourites and a prop editor
- A garage, saved positions, and 149 landmarks to teleport to
- Story: pass a mission that's on offer
- Time, weather and world settings
- A hotkey for any toggle or action, and every menu key can be changed

All of it is in [docs/VICEMENU.md](docs/VICEMENU.md): every page, hotkeys, the settings file and the optional preview
pictures. What was run in game for each version is in [docs/TEST-LOG.md](docs/TEST-LOG.md).

## Lua mods

Since 0.9.0 ViceMenu runs Lua 5.4 mods, so for most mods you don't need a compiler. A mod is a folder
`scripts\<mod>\` next to `ViceMenu.asi` with a `main.lua` in it. It can call natives by name, add menu pages and
items, bind hotkeys, run code every frame, keep files in its own folder, spawn things, and read and change vehicle
parts. It's sandboxed, so there's no file access outside its folder, no `os.execute` and no `require`. If a mod
fails, only that mod gets turned off, and its file and line are in `ViceHook.log`.

To install one, run `install.bat -Mod <mod.zip>` or unzip it into the mods folder. ViceMenu > Lua mods lists them,
and Reload Lua mods loads them all again without restarting the game.

To write one, start from [template-lua/](template-lua/), which is also on GitHub as
[vicehook-lua-template](https://github.com/0x000NULL/vicehook-lua-template). It has offline tests that run against a
stand-in game. The API is in [docs/lua-api.md](docs/lua-api.md). There are two examples.
[examples/garage/](examples/garage/) is a full mod: saved vehicles with every part they have, a favourite on F11, and
"Keep my last car". [examples/position-recorder/](examples/position-recorder/) is a small one that records your
position to a file.

## Writing plugins

A C++ plugin is for the things Lua can't get to, like the overlay, raw engine access or your own threads. The SDK is
`sdk/inc` plus `ViceHook.lib`, and both are in the release zip under `SDK/`.

Start by copying [template/](template/), which is also on GitHub as
[vicehook-plugin-template](https://github.com/0x000NULL/vicehook-plugin-template). It's a CMake project that builds
`MyPlugin.asi` and opens a one-item menu on F12.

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

Build it as an x64 DLL named `*.asi`, linked against `ViceHook.lib`. [docs/PLUGINS.md](docs/PLUGINS.md) has every
SDK function, and how GTA VI's script VM is different from GTA V's.

## Hot reload

Press Insert, or type `reload` in the console, and every plugin gets unloaded and loaded again. Plugins load from
copies in `%TEMP%\ViceHook`, so you can rebuild an `.asi` straight into the mods folder while the game is running.
There's more in [docs/PLUGINS.md](docs/PLUGINS.md#hot-reload).

## Native console

Press `` ` `` (the key left of 1) in game. You type a native's name and its arguments, and the result shows up below
it. Every call and result also goes to `ViceConsole.log`, which helps with working out the 4,700 natives that don't
have a name yet.

```
SET_CLOCK_TIME 12 0 0
GET_ENTITY_COORDS me false          -> $1 = (123.40, -456.70, 21.03)
SET_ENTITY_COORDS me $1 false false false false -1.0
GET_ENTITY_MODEL veh                -> $2 = 0x6B13B6B43F959856   (model keys are 64-bit)
```

It also has `flow` commands that read and drive the story (build 1.0.2.1 only).
[docs/CONSOLE.md](docs/CONSOLE.md) has all the commands.

## Native call tracer

From the console, `trace NAME` logs each distinct call the game's own scripts make to a native, with the arguments
and the result, to `ViceTrace.log`. `trace count 10` counts calls to every native for 10 seconds, so you can do
something in game and see which natives it uses. The rest is in
[docs/CONSOLE.md](docs/CONSOLE.md#native-call-tracer).

## ViceHook.ini

`ViceHook.ini` next to `ViceHook.dll` is optional (since 0.9.1). It moves ViceHook's two keys and can turn on its
timing log:

```ini
; ViceHook.ini, beside ViceHook.dll
[keys]
console_key=`
reload_key=Insert
[debug]
perf_log=1
```

Those keys are the defaults. The key names and the rest are in [docs/INSTALL.md](docs/INSTALL.md#vicehookini).

## Shipping ViceHook with your mod

ViceHook is MIT, so your mod can ship it. But a mods folder only has one `ViceHook.dll` and every plugin in it uses
that one, so the best thing is to not ship it. Say which version your mod needs and link the
[releases page](https://github.com/0x000NULL/vicehook/releases).

If you do ship it, use the official `bin\ViceHook.dll` unchanged, keep `LICENSE` and `NOTICE.md` with it, and don't
install over a newer one. [docs/SHIPPING.md](docs/SHIPPING.md) covers installers, modified builds and plugins. Lua
mods don't need any of this.

If you tag your repo `vicehook` on GitHub, it shows up on [github.com/topics/vicehook](https://github.com/topics/vicehook).

## Building

You need Visual Studio 2022 (MSVC, x64), CMake 3.21+ and Python 3. MinHook and Lua 5.4.7 get fetched at configure
time.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
cmake --install build --config Release --prefix dist
```

[docs/BUILDING.md](docs/BUILDING.md) has the offline tests (they don't need the game), the release script and the
generators. [CONTRIBUTING.md](CONTRIBUTING.md) has what a pull request needs.

## How it works

1. The layer loads `ViceHook.dll` from its `mods` folder before the game starts.
2. ViceHook waits for the layer to map the game. It looks for the largest module whose debug record names
   `game_scarlett_master.pdb`, or one named `victory-image-*`, `darner-image-*` or `larp-image-*`. Then it scans
   that module's exception table for native handlers and reads each one's id.
3. It detours the handler of `PLAYER_PED_ID`, which nearly every game script calls every frame (about 100,000 call
   sites in 722 programs). Once per game frame it ticks the plugin scripts from inside that call, so they run on the
   game's update path with a game script thread current.
4. It loads every `.asi` next to it, from copies in `%TEMP%\ViceHook` so hot reload works. Each one registers its
   scripts from `DllMain`.

Every native call is guarded. If one faults, it's caught, logged once for that native, and returns zeros. A native
that faults on 3 plugin calls in a row doesn't get called again until the game restarts.

There are no addresses from the game build in the code. Natives are bound by an id each handler has (6,820 of the
6,829 known ids bind on 1.0.2.1), and the engine functions that aren't natives are found by byte pattern. I wrote a
longer version of this on my blog:
[How a GTA VI script hook works](https://ethanaldrich.org/blog/vicehook-script-hook).

## Links

- Project page, changelog and a mirror with checksums:
  [projects.ethanaldrich.net/vicehook](https://projects.ethanaldrich.net/vicehook/)
- All 6,829 natives, searchable by name or hash:
  [natives page](https://projects.ethanaldrich.net/vicehook/natives.html)
- How the GTA VI script VM works: [NATIVES.txt](https://projects.ethanaldrich.net/vicehook/NATIVES.txt.html)
- Mods and tools tagged `vicehook`: [github.com/topics/vicehook](https://github.com/topics/vicehook). I don't check
  these, and some of them ship their own `ViceHook.dll`.
- [Kerosene](https://github.com/ACDevkit/Kerosene) ([kerosene.gg](https://kerosene.gg)), a story-mode mod menu and
  trainer built on the ViceHook SDK
- Questions, ideas, or to show your mod: [Discussions](https://github.com/0x000NULL/vicehook/discussions)
- Help, chat and release pings: the [Discord server](https://discord.gg/JMUHz5CDF3)
- If you want to help:
  [good first issues](https://github.com/0x000NULL/vicehook/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22)
  and [CONTRIBUTING.md](CONTRIBUTING.md)

## Also for GTA VI

- [vicerpf](https://github.com/0x000NULL/vicerpf) is an OpenIV-style tool for GTA VI's RPF9 archives: list, extract,
  search, mount, convert and repack. [Project page](https://projects.ethanaldrich.net/vicerpf/)
- The [GTA VI save editor](https://projects.ethanaldrich.net/gta6-save-editor/) edits GTA VI story saves in your
  browser, with nothing to install.
- Format write-ups: [NATIVES.txt](https://projects.ethanaldrich.net/vicehook/NATIVES.txt.html) (GTA VI's natives and
  script VM), [RPF9 archives](https://projects.ethanaldrich.net/vicerpf/FORMAT.txt.html) and
  [save files](https://projects.ethanaldrich.net/gta6-save-editor/FORMAT.txt.html)

If ViceHook is useful to you, a [star](https://github.com/0x000NULL/vicehook/stargazers) helps other players find it.

## Credits

- ACDevkit: darner support (#3); reading larp's SDL 3 pads and `getPadState` (#6, brought in for 0.6.0);
  `getHookKey`, `setHookKey`, `requestPluginReload`, `setPerfLog` and the `ViceHook.ini` format, ported from
  Kerosene's ViceHook build for 0.9.1; the overlay work from the same build (no owner window, the game in plain view,
  per-monitor DPI, out of scalers' capture, partial repaints), the XInput retry spread and the version info (#51 to
  #54, 0.10.0).
- XandarNull: the overlay above a borderless-fullscreen game under Wine's X11 driver (#60, 0.10.1).
- DeVerino-DVR: found why the game greyed out as "not responding" under the menu (Kerosene issue #47).
- NicolaiVdS: `getFlowState`, `setFlowRunning`, `getFlowActiveNodes`, `keyToText`, `unloadHandlerRegister`,
  `getTextWidth`, `nativeWatch`, the phone tiles and examples/phone-app, the map markers, visible spawned peds, the
  tracer's pointer cells and research notes (#24 to #30, #45 to #47, #49, #50; 0.10.0).
- Kabosune: the `flow jump` warnings (#21), Give every weapon's cause and fix (#43), examples/position-recorder (#44);
  0.10.0.
- afkarxyz: the optional preview pictures and their pack (#19, 0.10.0), and the #18 report.
- M-Rocchinotti: walk on water (#32, 0.10.0).
- ItsMK1: the surrender and arrest research notes (#22, 0.10.0).
- acuteflower: VODKA as a tested layer (#14), `pluginsReload`, `getPluginCount`, `getPluginInfo` (#16) and
  ViceMenu.ini read live (#17); 0.9.0.
- Cosatal (Leonida Undead): the name and timing of `ViceHookOnLoad` (ssyst3mfr/leonida-undead#4, 0.9.1).
- Woovie: drawing in software where Direct2D has no DC target, for Wine (#8, brought in for 0.6.0).
- Geckomacabre: the money, vehicle looks and movement research notes (#10).
- YorangSama: the first zh-CN translation (#2), continued in vicehook-zh.
- sdelectron: the waypoint crash report under larp (#9).

## Licence

MIT for ViceHook's code ([LICENSE](LICENSE)). The native database and `natives.h` are CC BY
4.0. See [NOTICE.md](NOTICE.md). Not affiliated with Rockstar Games, Take-Two, VIctory or
Script Hook V.
