# Building

You need Visual Studio 2022 (MSVC, x64), CMake 3.21+ and Python 3. Python has been needed since 0.9.0, because the
build makes the natives page. MinHook and Lua 5.4.7 get fetched at configure time. Lua comes as source from lua.org
and is checked by its SHA-256.

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
cmake --install build --config Release --prefix dist
```

The first line of `ViceHook.log` names the commit a build was made from. CMake takes it when it configures, so run the
first command again before a build you give to somebody.

## Offline tests

None of these need the game.

- `build\Release\selftest.exe [path to game_scarlett_master.exe]` tests the console's argument parser and the
  tracer's hook on a stand-in handler. Give it the exe and it checks more. It checks the native scan against your
  dump, and the natives, code and VM offsets that `flow` relies on. It also checks that each engine pattern
  (`src/patterns.cpp`) matches exactly once, at the address build 1.0.2.1 used. It only maps the file. No game code
  runs.
- `build\Release\reloadtest.exe build\Release\testplugin.asi` tests plugin loading from copies, the paths plugins
  see, and hot reload. It also loads mods from a stand-in for VISE's plugins folder, and checks that none loads
  or starts twice, also when VISE loads one later.
- `build\Release\overlaytest.exe <image> out.png` renders rectangles, text, images and notifications into a PNG. It
  uses the overlay's paint code. It also checks that repainting only the changed part gives the same pixels as a
  whole repaint. It does that for the kind of changes a menu makes.
- `build\Release\dirtytest.exe` checks the overlay's changed-part logic (`src/overlay_dirty.h`). It runs random draw
  lists against whole repaints.
- `build\Release\bonetest.exe` checks the table of changed bones (`src/bonetable.h`). It fills all 512 slots, and it checks the counter that the game part `luakept` uses (`tests/bonecount.h`).
- `build\Release\settingstest.exe` tests ViceMenu's ini reading and writing, key names and search matching.
- `build\Release\luatest.exe` tests Lua mods without the game: loading, reloading, a failing mod getting turned off
  by itself, and the sandbox. `build\Release\lua.exe tools/test.lua` runs those mods' own tests. Run it in
  `template-lua/` and `examples/garage/`.
- `powershell -NoProfile -ExecutionPolicy Bypass -File tests\installtest.ps1 build\Release` runs the installer the
  way `install.bat` does, on Windows PowerShell 5.1. It runs against made-up mods folders, with stand-ins for other
  projects' `ViceHook.dll`.
- `build\Release\loadertest.exe build\loader\Release\xinput1_4.dll build\Release\fakehook_lean.dll` runs the optional
  loader (`xinput1_4.dll`) under a host that imports it. XInput is passed on and the ordinals are the system's.
  `ViceHook.dll` is loaded from `mods` when there is one, and nothing is loaded when there is none. It also checks
  that no `xinput1_4.dll` is in `build\Release`.
- `build\Release\crashtest.exe build\Release\testplugin.asi` lets a child process die in `testplugin.asi` and
  checks the crash report it leaves names the plugin, the exception and ViceHook's own lines.
- `build\Release\oldhost.exe` runs ViceMenu under a stand-in for ViceHook 0.2.0. ViceMenu loads and logs what that
  DLL is missing. It shows its notice in place of the menu and leaves `ViceMenu.ini` alone. Under a DLL that isn't
  ViceHook, ViceMenu refuses to load and nothing crashes. The same goes for no `ViceHook.dll` at all. Last, the
  `ViceHook.dll` built here gets loaded after the stand-in. It stays off and says to remove or move the older one. A
  renamed copy says to rename it as well. It also starts itself three times with a stand-in for VISE's own
  `ViceHook.dll` loaded first. The log then says which mods didn't start and where VISE loads mods from.
- `python tools/langcheck.py` checks that every language file has every menu text, with the same format specifiers. Titles of the spawn list and the clip groups may be missing.

## CI and releases

CI is GitHub Actions (`.github/workflows/build.yml`). It builds and runs all of these on every push and pull
request. It also builds `template/`.

Releases are built by GitHub Actions too (`.github/workflows/release.yml`), from the tag `vX.Y.Z`. The workflow builds,
signs ViceHook's own DLLs, .asi files and loaders (Azure Artifact Signing), then runs `tools/release.ps1 X.Y.Z -Prebuilt`,
which tests and packs that signed build without building it again. It also signs the zip's `install.ps1` and `vh.ps1`.
`install.ps1` gets the two SHA-256 of `bin` first, because a change after the signing breaks the signature. `release.ps1`
packs a signed script only when it is exactly its own with a signature after it. Then it attests every file, and also `bin`'s two
files and the loader's `xinput1_4.dll` on their own, and makes a draft release. On a PC, `pwsh tools/release.ps1 X.Y.Z`
does the same build as a dry run, and its files are never shipped.

`gh workflow run release.yml -f version=X.Y.Z` runs the whole workflow from main with no tag. It makes the draft
`dryrun-vX.Y.Z`, titled "DRY RUN vX.Y.Z (delete me)", after it deletes an earlier draft of that name. The workflow
never publishes it. Delete it after a look.

Every run also:

- checks that the table in `installer/install.ps1` has the two `bin` files of every published release (the SHA-256
  on its release page, since 0.9.1)
- stops while `changes/` still has changelog entries (`python tools/changes.py build X.Y.Z` moves them into `CHANGELOG.md`)
- runs `python tools/sync.py check`: the templates' copies and every generated file are current
- checks that `template/SDK/lib/ViceHook.lib` has every export of `main.h`
- builds `template/`
- runs the Lua template's and Garage's tests
- runs `build\Release\loadertest.exe` on the loader before it packs the loader zip
- runs `tests\releasetest.ps1`, which runs a copy of `tools/release.ps1` with stand-ins for `git` and `gh` and checks
  that `-Publish` and `-Finish` stop where they should

`-Publish` runs on main only. It fetches main and checks that HEAD is `origin/main` and that `build.yml` passed on it.
It also checks that `installer/install.ps1` in the commit it tags has the two `bin` files of every published release. A
branch made from a tag lacks that release's, because `-Finish` adds them to main later. `doccheck.py` checks the same
without the network, against the release tags. A tag `vX.Y.Z` that already exists, here or on origin, must be on HEAD.
Then it makes the tag and pushes it. It waits for the workflow, downloads the draft's files and checks each one's
attestation and `.sha256`. Those files then get tested in game, in the release pass ([TESTING.md](TESTING.md)). After
that, `-Finish -Pass <file>` takes that pass's record. It refuses unless the record is for the draft zip's
ViceHook.dll, with every setup clean and no crash file, and every DLL and `.asi` in the zips, `install.ps1` and `vh.ps1` are signed. A pass with
failed checks can go out with `-KnownIssues` ([TESTING.md](TESTING.md#known-issues-in-a-release)). Then it publishes
the draft and adds the two SHA-256 to `installer/install.ps1` on main. It pushes each template to its template repo as
one commit, "From ViceHook X.Y.Z". When a higher version is already published, the template repos stay as they are. The
repos are made on first use. The originals live here, so change the templates in ViceHook and never in their repos.
[CONTRIBUTING.md](../CONTRIBUTING.md) has the steps for a pull request, and [Change ViceHook](wiki/change-vicehook.md)
has the rules the code follows.

## Generators

- `python tools/sync.py` runs every generator below that needs only this repository, in the right order, and then makes the
  copies in `template/`, `template-lua/`, `examples/garage/` and `vscode/`. It says which files it wrote.
  `python tools/sync.py check` writes nothing and fails when one is stale.
- `python tools/gen_natives.py` regenerates `sdk/inc/natives.h`, `src/native_table.inc` and `src/native_old_names.inc` from `data/`: the NativeDB, with
  the names in `data/native-names.json` over it ([NATIVE-NAMES.md](NATIVE-NAMES.md)).
  `data/native-keys.json` has the arguments that take a model's 64-bit key. After a change, run `python tools/sync.py`,
  which also makes the lists that come from `natives.h`. `python tools/nativenames.py check` fails on a name that breaks the rules in
  NATIVE-NAMES.md; CI runs it.
- `python tools/storylist.py STORYFLOW.json` regenerates `menu/storylist.h` from the save editor's story data.
- `python tools/landmarks.py ZDATB MISSIONS.tsv SCRIPTS.md` regenerates `menu/landmarks.h`.
  `python tools/perflist.py VEHPARTS.json` regenerates `menu/perflist.h`. Each script says where its inputs come
  from.
- `python tools/luanatives.py` regenerates `menu/luanatives.h` from `sdk/inc/natives.h`. It also regenerates the
  `natives.lua` lists that the Lua template and Garage carry.
- `python tools/nativedb_page.py [OUT]` builds the site's
  [natives page](https://vicehook.com/natives.html) from `data/natives-1794606036.json`. The
  build runs it. The `nativedb_page` target writes `build/natives.html`. It writes it again whenever the data or the
  script changes.
- `python tools/apidocs.py [OUT]` builds the site's
  [API reference](https://vicehook.com/api.html): `api.html` and the pages in `api/`, under
  `build/site` by default. There is a page for each export, made from `sdk/abi/exports.txt` and the comments in
  `sdk/inc/main.h`, a page for each Lua `vh` function, from `tools/vh.d.lua` and the wiki's `docs/wiki/lua-*.md`, and the cookbook.
  `apidocs.py check` fails when an export or a `vh` function has no page or nothing says what it does. CI runs it.
- `python tools/wiki.py site OUT` builds the site's [wiki](https://vicehook.com/wiki/) from
  `docs/wiki`, and `python tools/wiki.py github OUT` builds the same pages for the GitHub wiki. `docs/wiki/pages.txt` has
  the pages in the order of the side menu. A page that isn't in it fails the check. `wiki.py check` also fails on a link
  that goes nowhere, and on an export or a `vh` function no page mentions. CI runs it.
- `python tools/doccheck.py` checks the docs against the code. It fails when a Lua function, an event, an ini key (ViceHook.ini or
  ViceMenu.ini) or a console command in the code has no entry in the docs. With the release tags in the checkout it also fails when a
  `Since` at the start of a row in `docs/lua-api.md` or `docs/wiki/lua-*.md` is not the first release that has the function. It also fails when rows of a
  table in any `.md` file lost their header row to a blank line, which shows them as plain text, and on any `Newer than X.Y.Z` left
  in a file (the phrase is `Since X`). A thing that is meant to stay out of the docs goes in `tools/doccheck-allow.txt`, with the
  reason. CI runs it.
- A version note says `Since X`, with X the release that first has the thing. For something no release has yet, write `Since next`
  (in the docs, in `sdk/inc/main.h`, in `tools/vh-api.d.lua`; then run `python tools/sync.py` for the copies).
  When you cut release V, run `python tools/doccheck.py since-next V` and `python tools/changes.py build V`, change `next` to V in
  `sdk/abi/exports.txt`, run `python tools/sync.py`, and commit the result before `tools/release.ps1 V -Publish`,
  so the tag carries the real numbers. The script runs `python tools/doccheck.py release V` and stops while a `Since next` is
  left. CI runs a dry run of the same rewrite on a temp copy, so a mistake shows up before a release does.

## ViceHook's self-test

`build\Release\ViceHookTest.asi` tests ViceHook's exports in the game without ViceMenu. It is never in the release
zip. Put it next to `ViceHook.dll` with a file named `ViceHookTest.selftest`, and leave ViceMenu out. Once you're in the
world it logs PASS/FAIL lines to `ViceHook.log`, the same way as ViceMenu's self-test, and ends with
`selftest: done: N PASS (M accepted), F FAIL; ...`.

With an empty file it checks that natives answer, spawns a prop, a person and a car by their keys, measures and draws
text on the overlay, watches a native, hooks a game function by pattern and takes the hook off, and reads, stops and
starts the story flow (last). With `vh-slow.asi` and `vh-fault.asi` next to it, it also checks that a slow plugin is
timed and that a plugin that faults three times is switched off.

A word in the file runs only part of it:

- `phone`: a tile of `phoneAppAdd` on the phone, which it opens itself
- `marker`: the map markers of `mapMarkerAdd`, which stay for 20 s so you can look at them
- `draw`: the drawing calls added in 0.11.0, each drawn for 2 s
- `hud`: the game's objective line, hints, subtitles, notices and prompts from plugins
- `helpers`: money, giving an item, time-cycle modifiers, outfits and `worldGetAll`
- `bankout`: money out of BuckMe checking (`moneyAdd` with a negative amount). It needs a copied save in a test home, and
  `vh-bankout.txt` beside the plugin with `home=` (that home) and `save=` (the original of the copy, which must not change)
- `frame`: drawing in the game's own frame (`ViceHook.ini` `[overlay]` `in_frame` on or off)
- `lock`: a native that faults while it holds the natives' lock
- `playerfree`: `gameState` in the load, free play, the phone, the pause menu and the map (needs the run script)
- `raycast`: `raycast` and `worldToScreen` with a car 6 m ahead, the ground, the sky and the camera (needs the run script)
- `near`: `worldGetNear`, `vh.nearby` and `vh.world` with peds, cars and objects at known places
- `weaponlist`: the weapon list and a text's height, from C++ and Lua. It gives a weapon, so it needs a copied save
- `route`: a mod's route on the map, from C++ and Lua, beside your waypoint too (needs the run script). `routekeep` leaves
  one on, and `routereload` checks that the reload took it off
- `drill`: a build ViceHook doesn't know (see [NEW-BUILD.md](NEW-BUILD.md))
- `pausemap`: the run script's way into the map's index (`selftest: pausemappic`, see [CONSOLE.md](CONSOLE.md))

A part that reloads the plugins itself (`textlabel`) calls `carryOverReload()` just before, so its PASS and FAIL
counts so far go to the new copy of the plugin and the done line counts the whole part.
- `others KEY`: another project's plugin on the VISE or ScriptHook VI host, opened with KEY
- `pipe`: `GET_ENTITY_COORDS` sent through the control pipe with the console closed (needs the run script)
- `crash`: `vh-crash.asi` crashes the game, for its crash report
- `hold`: no checks, only in the world, for the console and the pipe. At a game start it watches the load to its end, 60 s
  at most, and leaves what `gameState` said in `vh-playerfree-load.txt` beside the plugin. So `playerfree` can check the
  load when it is run later in the same game. With no loading screen or fade at the first tick, or no end of the load in
  60 s, it leaves no reading and the log says so
- `pausesave`, `pausesave2`: the pause menu's Save refused and let through (B92), only on a copied save, through
  `tests/pausesave.py`
- `boneperf`: what four bones held turned cost, from the perf log's own lines (45 s, on foot, no other mod that turns bones)
- `menuperf`: what ViceMenu costs while it is open, from the same lines (85 s, with ViceMenu.asi, its menu closed at the start)

It waits 15 s after reaching the world before it checks anything. `settle N` in the file sets the wait to N seconds. Put
it first, as `drive` and `others` read the words after them as their own: `settle 1 drive`. `tools/live.py` writes
`settle 1` for you, as its game is running already, except for `hud`, `phone` and the whole self-test, which keep 15 s.
The line `selftest: player ped found, checking in N s (...)` says how long. A part that reloads the plugins itself
(`limits`, `massreload`, `textlabel`, `textinput`) waits again after each reload, so `settle 1` saves 14 s each time.

Checks that look for a line in `ViceHook.log` read only what was logged since the plugins were last loaded, so a line
from an earlier run in the same game can't pass them. `phone` measures frame rates over 5 s each, not 20 s, when the ped
was there at the first tick.

## ViceMenu's self-test

A file named `ViceMenu.selftest` next to `ViceMenu.asi` makes the menu test itself once you're in the world. It logs
PASS/FAIL lines to `ViceHook.log`.

First it drives the Garage Lua mod's own menu items. Then, in order, it:

- reads and writes the clock and position back, heals, and teleports toward a point 300 m away
- spawns a prop, a ped and a vehicle, and paints the vehicle
- writes and reads `ViceMenu.ini`, and searches
- saves the vehicle to the garage and spawns it again
- gives a weapon and then every pistol
- saves a position and goes back to it, and teleports to a landmark
- moves and turns a prop, saves it as a set, deletes it and loads the set back
- adds a performance part
- sets a menu key and a hotkey, asks the update question, and reads About
- checks that a press made while an action runs doesn't run it again
- reads ViceMenu.ini again after something else changed it (the garage is kept)
- changes the player's model and back
- opens the menu for a minute while it changes the paint and rims every 8 s
- draws four of the game's own previews (a vehicle, a weapon icon, a rim and an animal) for 2 s each

A word in the file runs only part of it:

- `garage`: only the Garage mod's menu items
- `model`: only Change model, and what dying as the other model does
- `weather`: every weather type, time-cycle presets, thermal and night vision, with pictures; `weather1` is the
  first half (the sky pictures and every weather type), `weather2` the second (presets, thermal, night vision)
- `gamepic`: only the game's own previews: a vehicle, a weapon icon, a rim and an animal, each from the game's UI texture
  store and drawn for 2 s, and a key the store doesn't have
- `camangles`: only gun mode Push and Fly, against the way the camera looks. A `camangles SETUP` line means the step
  after it was not tested

It waits 15 s after reaching the world. `settle N` in the file sets the wait to N seconds, for example
`settle 1 weather1`. `tools/live.py` writes `settle 1` for you, except for `garage`, `guard`, `edge` and the whole
self-test, which keep 15 s. The "checking in N s" line says how long. With `settle 1` at a game start, the first
teleport can land before the ground has loaded.
