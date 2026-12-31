# Change ViceHook

This page is for people who change ViceHook or ViceMenu itself: where things are and the rules the code follows. [CONTRIBUTING.md](../../CONTRIBUTING.md) has the steps from a clone to a pull request. To make a mod, start at [Your first Lua mod](first-lua-mod.md) or [Your first plugin](first-plugin.md) instead.

You don't need all of it. Read the part about what you're changing.

## Where things are

| Folder | What's in it |
|---|---|
| `src/` | ViceHook.dll: natives, events, hooks, the overlay, the console |
| `menu/` | ViceMenu. Each page has a file in `menu/pages/`, and the Lua mods built into it are in `menu/mods/` |
| `sdk/` | The header for plugins, `sdk/inc/main.h`, and the tests of it |
| `lang/` | ViceMenu's translations, one file per language |
| `tests/` | The tests that need no game |
| `tools/` | The check, the generators and the `vh` command |
| `docs/` | The docs. The wiki's pages are in `docs/wiki/` |
| `template/`, `template-lua/` | The template repositories. Change them here, never there |

## Translations

- Each line in a `lang/` file is the English text, a tab, and the translation. Save the file as UTF-8.
- Keep every `%s` and `%d`, in the same order.
- All of them are machine-made so far. Corrections from native speakers are welcome, even for one line.
- `python tools/langcheck.py` checks the files. `python tools/langcheck.py --missing` lists the texts a language doesn't have yet.
- You can leave out the titles of the spawn list and of the clip groups, such as `Gangs` or `Dances`. The menu shows those in English then.

## Files made from other files

Many files are copies, or are made from another file. Change the source, run `python tools/sync.py`, and commit everything it writes. Your edit in a file it writes is gone after the next run. The sources are:

- `sdk/inc/main.h` for an export
- `tools/vh-api.d.lua` for the types of a `vh` function
- `data/` for the natives
- `menu/vh.lua`, and `template-lua/tools` for the same files in `examples/garage/tools`

`COPIES` in `tools/sync.py` has the rest. `python tools/sync.py check` changes nothing and fails when a file is out of date.

If a merge conflicts, fix the sources by hand, take either side of the files sync writes, and run it again. `template/SDK/lib/ViceHook.lib` needs a build, so you can leave it alone.

These generated files are committed too: `menu/nativepictures.h`, `menu/spawnlist.h`, `menu/storylist.h`, `menu/landmarks.h`, `menu/perflist.h`, `menu/weaponlist.h`, `menu/luanatives.h`, the three `tools/natives.lua`, `src/native_table.inc`, `src/native_old_names.inc` and `sdk/inc/natives.h`. Change the generator in `tools/`, and say in the pull request what you ran it on. [BUILDING.md](../BUILDING.md#generators) lists the generators.

## The changelog

Don't edit `CHANGELOG.md`. In a pull request from a fork you can skip this part, because I write the line.

A change on our own branches adds a file in `changes/`, such as `changes/B41-reminders.md`, with the text as the changelog gets it: `- **What changed.**` and then the details. Each line after the first starts with two spaces. That way two branches never edit the same lines. `python tools/changes.py check` checks the files.

## Exports and engine code

- A new export in `sdk/inc/main.h` says which thread may call it and since which version. Most are for the script thread only.
- Don't use fixed addresses. An engine function or global that isn't a native goes in the table in `src/patterns.cpp`, as a byte pattern with `?` for call targets and offsets. The comment says what it finds, the build it's from and its address there.
- Add a check to `tests/selftest.cpp` that the pattern matches exactly once, at that address.
- A feature that uses a pattern asks `patternNeed()` first, so it turns off when the pattern isn't found.
- Make thread-local loads (`mov reg, gs:[0x58]`, 9 bytes) wildcards. VIctory changes them in memory, so the pattern would match the file but not the running game.
- Don't call anything from the script thread that can wait on a lock the launcher holds, such as SDL's joystick lock. The game ends itself when its frame waits too long.
- Don't load a system DLL by its bare name to look at it. ReShade, DXVK or Streamline in the game folder would load too early.
- Angles are radians in the rotation and heading natives. Show degrees, and convert at the call.

## ViceMenu

- Menu texts go through `tr()` or `notifyf()` as whole sentences, not as pieces put together. Each one gets a line in every file in `lang/`. Log lines stay English.
- Hotkeys know an item by its English label (`Item::id`). If you rename a toggle or an action, the hotkeys people gave it stop working.
- Items on a page that is built again with other items get no id. That's the garage and the missions on offer.
- Never rebuild a page inside an item's own callback. Set a flag, and rebuild at the start of the next input pass (`refreshPages()` in `menu/menu.cpp`).
- Code that needs no game goes in `menu/settings.h`, or in `menu/places.h` for saved positions, prop sets and typed names. It gets a check in `tests/settingstest.cpp`. Code that needs the game gets a step in [ViceMenu's self-test](../BUILDING.md#vicemenus-self-test).
- A page that only uses natives can be a Lua mod built into ViceMenu, in `menu/mods/<id>/`. The Time page is one: `menu/mods/time`. If a player has their own `scripts\<id>\` folder with the same id, it replaces the built-in one.

## The Lua API

`menu/luahost.cpp` has no game in it. What it needs from the game goes through `lh::Game`. A new `vh.` function gets these four:

1. A line in [lua-api.md](../lua-api.md).
2. Its types in `tools/vh-api.d.lua`.
3. A stand-in with the same checks in `template-lua/tools/fake-game.lua`.
4. A check in `tests/luatest.cpp`.

Make it general. Nothing goes in for one mod alone.

## Launchers

A new launcher gets a row in a table in [Launchers](launchers.md#other-launchers), with its mods folder and whether it's tested. Keep it in its own pull request.

## Crash fixes

A fix for a crash comes with a check that fails before the fix and passes after it. Make it a test without the game when you can, like `earlyhost`. If it needs the game, say so in the pull request, and I'll add the step to the self-test.

## The installer

`installer/install.ps1` has to run on the Windows PowerShell 5.1 that comes with Windows. Keep it plain ASCII, because 5.1 reads other characters wrong.

`tests\installtest.ps1` runs it on made-up folders. **Never try it on your own mods folders.** To try it by hand, put a release together first:

```
cmake --install build --config Release --prefix stage
```

Then run it on a folder tree you made, with `TREE` as its path:

```
powershell -ExecutionPolicy Bypass -File stage\install.ps1 -SearchRoot TREE\Games -LocalAppData TREE\LocalAppData -AppData TREE\AppData -DarnerHome TREE\none -LarpModsDir TREE\none
```

Add `-DryRun` and it changes nothing. For a launcher you don't want, name a folder that doesn't exist, not `''`. Windows PowerShell drops an empty value, and the next option takes its place.

## The menu's pictures

This one needs the game's files, Python 3.9 or newer and [vicerpf](https://github.com/0x000NULL/vicerpf). Run it after `spawnlist.h` or `weaponlist.h` changed, from the repository's folder:

```
python tools/nativepictures.py "D:\Game" --vicerpf "D:\Tools\vicerpf.exe"
build\Release\picturetest.exe "D:\Game"
```

`D:\Game` is the folder with `data` and `pack` in it. Only `menu/nativepictures.h` is committed. Add `--check` to the first command to compare without writing. To check a game folder with patches, run `picturetest.exe --layers` with the main game folder and then one or more patch folders, such as `D:\Game\pack\core_restofworld`. `tools/animalpictures.tsv` says which picture an animal gets.

## Next

- [BUILDING.md](../BUILDING.md): every test by its own command, the generators and the in-game self-test
- [TESTING.md](../TESTING.md): what checks what, and what nothing checks yet
- [Good first issues](https://github.com/0x000NULL/vicehook/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22)
