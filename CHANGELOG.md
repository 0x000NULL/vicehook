# Changelog

## 0.7.0 (unreleased)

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
  the key): god mode on F5, Repair and clean on F6, a spawn on F7. Kept in `ViceMenu.ini` under `[hotkeys]`; a key
  that is a menu key or another hotkey is refused. Keys → Hotkeys lists and removes them.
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
