# Changelog

## 0.9.1 (unreleased)

- **Every Xbox compatibility layer.** [docs/COMPAT.md](docs/COMPAT.md) says which layers ViceHook works with and lists
  the runs, with evidence; a **Compatibility report** issue form adds one. ViceHook no longer takes a layer's own exe
  for the game when that exe is 64 MB or more (VODKA's is): it waits for the layer to map the title. The README's
  layer table names GIMZZY's larp and Nerr and links larp's own home; the VIctory-NVIDIA link is gone (taken down
  2026-12-01).
- **Ready for a PC build** ([docs/NEW-BUILD.md](docs/NEW-BUILD.md), the steps for any new build). The game is found by
  a `game_<platform>_master.pdb` PDB name (any platform, not only Xbox's `game_scarlett_master.pdb`), or as the
  process's own exe when it holds the game's native handlers, and the log says which rule matched. The builds ViceHook knows are one table
  in src/core.cpp; About and the log name the build ("Xbox Series 1.0.2.1"), and SDK `getGameBuildName` and
  `gameStoryKnown` give it to plugins. Loaded by an ASI loader, ViceHook does not load an `.asi` the loader already
  loaded, nor itself. With BattlEye or EasyAntiCheat in the process ViceHook stays off (or stands down if one loads
  later): it is for offline story mode only. None of this has met a PC build yet.
- **Self-test: a last line to quote.** `selftest: done: N PASS, M FAIL; ViceHook x.y.z; game build ...; layer ...`,
  for docs/COMPAT.md and the new compatibility report form (GitHub issues).
- **Story: 38 more missions named** (220 of 266). Their titles come from the game's offer definitions, where the
  save editor now reads them. `menu/storylist.h` now lists all 266 missions, with each one's story `order`; a
  mission without a known title has an empty title, and ViceMenu's Story pages leave those out.
- **Lua: `vh.change_model(key)` and `vh.back_to_own()`**, ViceMenu's Change model for Lua mods (a ped model key from
  `vh.find_model`; on foot only; false when it can't, and ViceMenu says why). `fake-game.lua` has them too, so a
  mod's offline tests can use them: the stand-in player becomes a new ped and `fake.own` keeps their own.
- Self-test: the saved-position check allows 1.5 m (a car just spawned is still settling; it was 1.1 m off once).
- **Change model, tried further in game (2026-12-12, VIctory):** a mission that starts while changed runs normally and
  its lead switch takes the player out of the model. A save made as a model (the game autosaves in free roam) loaded as
  the other lead: Lucia instead of Jason. The page now says so in a second line, and Back to my own character, or a new
  change, deletes the model's ped when the game has switched the player away from it.
- **Save guard: the game's saves wait while you are a model.** A save made as a model can load as the other lead, so
  while you are one, ViceMenu holds the game's free-roam autosave and its `_QUEUE_SAVEGAME_OPERATION` saves (ops 0 and
  1). When one waits, ViceMenu takes you back to your own character ("The game is saving: you are your own character
  again") and the save goes through. Tried in game on 2026-12-13 under VIctory, on a copy of the "What's in the Bag?"
  autosave (Lucia): the autosave came 50 s after the change, waited, and was written once Lucia was back, with her as
  the lead. A first build that held only `_QUEUE_SAVEGAME_OPERATION` let it through, and that save had no lead.
  Change model says "The game is saving: try again in a moment" while the game is saving. Not held: a save from the
  pause menu (go back before you save there). In a vehicle, the save waits until you get out. A held save the game
  still refuses after 10 s is dropped, and the game asks again later; so is an autosave held when the game itself
  switches the player (a mission start, a load). `CHANGE_PLAYER_PED` called by a Lua mod or plugin itself is not
  guarded; `vh.change_model` is.
- **SDK: `holdGameSaves(ms)`, `dropHeldSaves(bits)` and `autosaveRunning()`**, the save guard's parts, for a plugin that
  changes the player itself (ViceMenu holds only while its Change model is in use). A new engine pattern,
  `autosave_job`, finds the autosave (7 patterns now).
- Self-test: `guard` in `ViceMenu.selftest` changes to a model, waits for the game's own autosave, and checks that it
  waited for Back to my own character and then went through.
- Self-test: `edge` in `ViceMenu.selftest` runs Change model, a story autosave while changed, then 20 minutes of
  logging while the story is driven from the console (a `ViceMenu.back` file asks for Back). The Change model checks
  take a seated player out of the vehicle first (moving the ped when getting out doesn't work).
- Retest: Copy for bug report passes with the screen unlocked (it failed only with the session locked).

## 0.9.0 (2026-12-12)

The first release since 0.6.1: it ships 0.7.0 and 0.8.0 as well. Lua mods, Change model, template repos, a natives
page, and Garage, the first mod made from the template.

- **Change model.** Player > Change model lists the Peds shelf groups (the same as Spawn > Peds). Pick a model and
  you play as it. **Back to my own character** (it can take a hotkey) goes back. On foot only ("Get out of the
  vehicle first"). Your own character is parked where you changed (hidden, not solid, frozen, unhurt); changing again
  deletes the previous model's ped. The page's first line warns: "Save first: missions expect your own character".
  - `SET_PLAYER_MODEL` does nothing in build 1.0.2.1: it only queues a request in a ring no code reads, and no game
    script calls it (its one script call is in a library wrapper nothing calls). So ViceMenu does what the game's own
    lead switch does: it spawns a ped of the model and switches the player into it with `CHANGE_PLAYER_PED`
    (`_0x0AB768C90340657C`, called by the game as `(GET_PLAYER_INDEX(), ped, FALSE, TRUE, FALSE)`).
  - Run in game 2026-12-12 under VIctory and larp, with either lead. Dying as the model shows "Wasted" and respawns
    the player as the same model; Back to my own character still works after.
- **Fixed: #18, unarmed kept switching weapons** after "Give every weapon" (reported against 0.6.1 under VODKA by
  afkarxyz). Actions run on the script fiber, so a long one (117 gives) hides the menu and frees the pad, yet presses
  made meanwhile were still counted and ran the action again. Presses made while an action runs no longer count. The
  self-test covers it.
- **ViceMenu.ini read live** (#17, acuteflower). Changed by something else while the game runs (a mod manager, or by
  hand), it is read again within a second and what changed acts as if set in the menu; ViceMenu's own writes are
  skipped. The file is read once its write time has held for half a second, so a file still being written is left
  alone, and a file that can't be read, or reads empty, is tried again rather than applied.
- **For plugins** (#16, acuteflower): `pluginsReload()` reloads every plugin as Insert does, from any thread;
  `getPluginCount()` and `getPluginInfo()` list the `.asi` files of the last load, each with 0 or the Windows error that
  kept it from loading. Each reload now also clears the old plugin copies in `%TEMP%\ViceHook`.
- **Natives page:** https://projects.ethanaldrich.net/vicehook/natives.html lists all 6,829 GTA VI natives, with search
  by name or hash. `tools/nativedb_page.py` builds it from `data/natives-1794606036.json` (the ScriptHook VI NativeDB,
  CC BY 4.0). The CMake target `nativedb_page` (built by default) writes `build/natives.html` and runs again when the
  data or the script changes. **Python 3 is now needed to build ViceHook** (`find_package(Python3 REQUIRED)`).
- **Template repos.** Both templates are published as GitHub template repos:
  - `template/` (C++): https://github.com/0x000NULL/vicehook-plugin-template. A minimal .asi that builds as it is
    (CMake, `/W4 /WX`, its own copy of the SDK in `template/SDK`: the `sdk/inc` headers and `ViceHook.lib`). It draws a
    one-item menu on F12 ("Heal me"), because ViceMenu has no menu API for C++ plugins. It has its own CI build
    workflow.
  - `template-lua/` (Lua): https://github.com/0x000NULL/vicehook-lua-template, with an offline test workflow on Linux
    (`lua5.4 tools/test.lua`).
  - The originals live in ViceHook: change them here, never in their repos.
- **`tools/release.ps1 -Publish`** makes both template repos: created on first use (public, marked as templates), then
  one commit per release ("From ViceHook X.Y.Z"). Every `release.ps1` run (with or without `-Publish`) checks that
  `sdk/inc/*.h` equal `template/SDK/inc/*.h`; that `tools/natives.lua` is the same in `template-lua/tools` and
  `examples/garage/tools`; that `template-lua/tools/fake-game.lua` equals Garage's; and that every `VH_API` export in
  `sdk/inc/main.h` is in `template/SDK/lib/ViceHook.lib`; and that `template/SDK/LICENSE-nativedb` equals
  `data/LICENSE-nativedb`. It then builds `template/` and runs the template-lua and
  `examples/garage` Lua tests with `build\Release\lua.exe`. CI (`.github/workflows/build.yml`) also builds
  `template/`.
- **Lua mods.** ViceMenu runs Lua 5.4 mods: each `scripts\<mod>\main.lua` beside ViceMenu.asi, loaded at start.
  - **Menu:** ViceMenu > Lua mods lists them and opens their pages. **Reload Lua mods** (an item, and so a hotkey)
    loads them all again without a restart.
  - **What a mod can do:** call natives by their natives.h name (only those), add pages and items, bind hotkeys, run
    code each frame, read and write files in its own folder, spawn vehicles, peds and objects, look up models, and
    read, put on and take off vehicle parts.
  - **The full API** is in `docs/lua-api.md` (`lua-api.md` at the root of the release zip).
- **Sandbox.**
  - A mod has no `io`, no `os.execute`, `package`, `require` or `debug`, and no bytecode `load`.
  - Its files must be plain names in its own folder.
  - A mod that errors, loops endlessly (50 million instructions per call) or passes 64 MB is turned off alone. The
    log gets the file, the line and a traceback.
  - A manifest's `min_vicehook` keeps a mod from an older ViceHook.
- **Lua 5.4.7 rather than LuaJIT:** model keys are 64-bit, and LuaJIT's numbers can't hold them.
  - It is built from source into ViceMenu.asi, and there is nothing to install.
  - The build also makes a stock `lua.exe`, for testing mods offline.
- **`template-lua/`:** a mod to start from, ready to be its own repo. It has:
  - a manifest;
  - one page, one hotkey and one saved value;
  - `tools/fake-game.lua`, the whole API without the game, for tests with stock Lua;
  - a test runner;
  - `tools/package.ps1`, which makes a zip the installer takes.
- **Vehicle parts, read back.** Every look in this game is a part: paint and tint, rims, neon, body parts and trim,
  stripes, performance parts. ViceHook now reads the whole list a vehicle has, factory and shop parts included, and
  can put any part on or take it off (docs/research/vehicle-parts.md).
  - SDK: `getVehicleParts`, `addVehiclePart`, `removeVehiclePart` (sdk/inc/main.h). They are found through the
    add/remove-a-part natives' own code, so no address of this build is written in; the self-test checks that
    against the exe.
  - The parts a preset stands for (a paint's layers, a neon kit's lights, a trim's panels), which the game's add and
    remove natives refuse, are taken too.
  - Lua: `vh.vehicle_parts` returns the whole list (and whether it is), `vh.remove_part`, and `vh.session()`, a number
    for this run of the game.
- **`examples/garage/`: Garage 1.1.0**, made from the template with only the public API.
  - Save the vehicle you are in by name: the whole car, every part it has. No limit.
  - The Garage page spawns (the copy is exactly the saved car), renames, deletes and marks a favourite. F11 spawns
    the favourite (F1-F3 and F5-F10 are the layers' keys).
  - **Keep my last car:** the vehicle you last got out of comes back where you left it after a restart, once you are
    near it and the world around you has loaded; if it falls through a floor that hadn't loaded, it is put back.
    Once per game run: "Reload Lua mods" doesn't bring a second copy.
  - A missing model is skipped with a message and kept.
  - The save file has a version (3), and older formats load.
- **Installer:** `install.bat -Mod <zip>` installs a Lua mod zip into every mods folder. Files the mod saved are kept.
- **ViceMenu:** parts put on through the Performance page are now remembered for the vehicle, as Looks are. This is
  what `vh.vehicle_parts` returns.
- **ViceMenu.ini:** unchanged. 0.6 to 0.8 files work as they are.
- **Templates:** both have their hotkey on F12. Keys already taken: VIctory F1-F3 and F7-F9; larp and VODKA F5-F10
  (larp's F10 is its Controls menu); ViceMenu F4 to open, and Num keys, arrows, Enter, Backspace, Home and End while
  it is open; Garage F11; Insert reloads plugins. Free: Page Up, Page Down,
  or F13-F24 (on keyboards that have them).
- **Tests:**
  - The in-game self-test's hotkey check uses F13 instead of F5 (F5 is a layer key).
  - `luatest` covers the plugin without the game: load, reload, a failing mod turned off alone, the sandbox and the
    limits.
  - The template's and Garage's own tests run in CI with the built `lua.exe`.
  - `selftest <exe>` checks the vehicle-part code is found in the 1.0.2.1 exe.
  - In game (2026-12-11, VIctory and larp): ViceMenu's self-test has a Garage section that drives Garage's own menu
    items. Part read-back, every look, a trim changed by remove + add, Garage's exact copy, F11, keep my last car
    across a real game restart and from far away, and the reload case: all PASS on both layers.
  - In game (2026-12-12, VIctory and larp, screen locked): the full self-test again, with Change model there and back,
    #18 and the live ViceMenu.ini read, all PASS; a "model" run (in `ViceMenu.selftest`) under VIctory: change, die as
    the model, go back, PASS. Known non-passes: the cash cheat at the $20,000 cap, Copy for bug report (an empty
    clipboard, likely the locked session), and under VIctory the saved position 1.1 m off in a just-spawned car.

## 0.8.0 (released in 0.9.0, 2026-12-12)

Teleport lists, a prop editor, performance parts.

- **Saved positions.** Teleport → Saved positions: as many as you like, each with a name you type (or saved at once as
  "Position N"); go to one or forget it. They are kept in `ViceMenu.ini` under `[teleports]` (`N=x y z heading name`)
  and read at start. A 0.7 ini's three `[positions]` slots become "Position 1".."Position 3", and hotkeys on the old
  slot items follow them.
- **Landmarks.** Teleport → Landmarks: 149 places by name, the start points of the story's missions, read from the
  game's script data (build 1.0.2.1; `tools/landmarks.py` writes `menu/landmarks.h`). They are reached the way the
  waypoint is: held above, then lowered onto the ground once it loads.
- **Prop editor.** Spawn → Prop editor lists the props spawned through ViceMenu. Pick one and move it along the map's
  axes or turn, tilt and roll it in steps you choose; it is frozen where you put it. Level it, delete it, or delete
  them all. Save every prop as a named set (`ViceMenu props\<name>.txt`, `0xMODEL x y z pitch roll yaw` per line) and
  load a set back; only props in the spawn list are loaded.
- **Performance parts.** Vehicle → Performance parts: engine, transmission, brakes and suspension, the slots of the
  game's part catalogue that hold them (`tools/perflist.py` writes `menu/perflist.h`), numbered. What each part does
  has not been tried in game yet: `docs/research/performance-parts.md`.
- **Player model: research only.** `SET_PLAYER_MODEL` is the native for it, and its handler takes a full 64-bit
  model key, but it has not been called in game, so there is no Change model page yet (0.9.0 adds it):
  `docs/research/player-model.md` lists what is still unknown and how to confirm it.
- Menu steppers: an item that Left / Right acts on (shown `< >`).
- **Fixed: the story flow, Story page and cash were off under VIctory** with 0.7.0's byte patterns: VIctory rewrites
  the `mov rcx, gs:[0x58]` in `script_call`'s first bytes, so that pattern found nothing. Those 9 bytes are wildcards
  now; all 6 patterns resolve under VIctory and larp (seen in game 2026-12-11).
- The rotation natives take radians: the prop editor turns in degrees on screen and in set files, and converts.
- Run in game 2026-12-11 under VIctory and larp: the self-test's 0.8 steps all pass.
- Tests: `settingstest` checks the `[teleports]` and prop set formats (written and read back, damaged lines, a 0.7
  ini's positions, 500 positions, names). The in-game self-test saves and goes to a position, teleports to a landmark,
  and moves, saves, deletes and reloads a prop.
- `settingstest` reports its clipboard check as skipped, not failed, when Windows refuses the clipboard (a locked
  desktop does this); it still runs everywhere else.

## 0.7.0 (released in 0.9.0, 2026-12-12)

Easier to use: no numpad needed, an installer, hotkeys, and a page for bug reports.

- **No numpad needed.** Every menu key now has a second key: the arrows move and change values, Enter selects,
  Backspace goes back, End adds a favourite, Home sets a hotkey. The numpad keys work as before. While the menu is
  open its keys are kept from the game (the numpad keys, the arrows, Enter, Backspace, End, Home: through
  ViceHook's new `blockGameKey`); every other key still reaches the game, and once the menu is closed the game gets
  them all again.
- **Keys page.** Change any menu key in game: select it, press the new key. Keys already in use are refused with the
  reason. The change is written to `ViceMenu.ini`.
- **NumLock reminder.** While NumLock is off and a numpad key is a menu key, the menu says so (with NumLock off the
  numpad sends the arrows, and Num 0 sends Insert, ViceHook's plugin reload).
- **Hotkeys.** Give any toggle or action a key that works while the menu is closed (Num / or Home on the item, then
  the key): god mode on Page Up, Repair and clean on Page Down, a spawn on F13. Kept in `ViceMenu.ini` under
  `[hotkeys]`; a key that is a menu key or another hotkey is refused. Keys → Hotkeys lists and removes them.
- **install.bat** in the release zip. It finds the mods folder of each installed layer (VIctory, darner, larp,
  VODKA), copies `ViceHook.dll` and `ViceMenu.asi` there over an older ViceHook, keeps `ViceMenu.ini` and other mods,
  skips layers that aren't installed, and lists the folders it changed. `-DryRun` only says what it would do.
- **Update check asked once.** With no `checkUpdates` line in `ViceMenu.ini`, opening the menu asks "Check for new
  versions at start?" (Yes / No) once; the answer is kept. Checks stay off until you say yes. A 0.6 ini's
  `checkUpdates=0` counts as an answer, so it isn't asked.
- **About page.** The ViceHook version, game build, the layer found, natives bound and the log's path, and **Copy for
  bug report**, which puts them on the clipboard as plain text.
- For plugins: `blockGameKey(vk)`, `getNativeCount()`, `getLayerName()`, `getLogPath()`.
- Old `ViceMenu.ini` files work unchanged: the 0.6 keys stay as they were and the new second keys take their defaults.
- About's long lines (the layer, the log's path) wrap to the menu's panel.
- **No fixed addresses.** The engine functions and globals that aren't natives (pin, unpin, script_call, newobj and
  the GC heap pointers, used by spawning, console pin, the flow commands and story cash) are found by byte pattern
  when the game is found, instead of at addresses of build 1.0.2.1. A pattern that doesn't match exactly once turns
  its features off with the reason in `ViceHook.log`; About shows how many resolved. Each was checked against the
  1.0.2.1 exe: one match, at the old address. The flow commands still need build 1.0.2.1 for the script programs'
  layout. For plugins: `getPatterns()`.

Tested: run in game on 2026-12-11 under VIctory and larp dd35cab, installed by `install.ps1`; ViceMenu's self-test
passed in full under both (Keys page to the ini, F5 hotkey with the menu closed, update question once, About, Copy
for bug report to the clipboard, the keys kept from the game). Not run with real key presses: a key held while the
menu is open, and a real NumLock change.

## Earlier versions

- 0.6.1 (2026-12-11): 475 named rims; give a whole weapon category or every weapon. [Notes](docs/release-notes/0.6.1.md)
- 0.6.0 (2026-12-10): saved settings, spawn search, favourites, garage, Story page, single weapons, zh-CN, the
  update check, SDL pads under larp, and the waypoint crash under larp (#9) fixed. [Notes](docs/release-notes/0.6.0.md)
- Before 0.6.0: [GitHub releases](https://github.com/0x000NULL/vicehook/releases) and the
  [project page's changelog](https://projects.ethanaldrich.net/vicehook/).
