# Mod packages

How to put a mod in one zip that ViceHook's installer can put in and take out. The zip can hold a plugin, a Lua mod and
changed game data, or any one of them. `install.bat -Mod <zip>` installs it into every mods folder, and
`install.bat -RemoveMod <id>` takes it out again. It doesn't take out a plain Lua mod, a zip with only `scripts/<id>/`
in it. Delete its folder, `scripts\<id>`, for that. Players can also drop the zip on `install.bat` (since 0.30.0).

## The zip

```text
vicemod.json
asi/            plugins: .asi and .dll files, copied beside ViceHook
scripts/<id>/   a Lua mod, main.lua and the mod's other files
data/           a vicerpf mod folder (vicerpf-mod.json and the files it lists), or loose files (see below)
```

The three folders are optional, but a package has at least one. Nothing else may be in the zip.

`vicemod.json`:

```json
{
  "id": "phone-app-example",
  "name": "Phone app example",
  "version": "1.0.0",
  "author": "you",
  "game_build": "1.0.2.1",
  "needs": { "vicehook": "0.10.0", "vicerpf": "0.3.4" }
}
```

`id`, `name` and `version` are required. The id is letters, digits, `-` and `_`, and it names `scripts/<id>/`.
A name Windows keeps for a device, like `nul`, `con` or `com1`, can't be an id.
`author`, `game_build` and `needs` are for people reading the zip. The installer does not check them yet.

A package never carries ViceHook's own files (`ViceHook.dll`, `ViceMenu.asi`, `ViceLua.asi`, `ViceLuau.asi`,
`ViceModSdk.asi`, `ViceJS.asi`), the ViceHook loader (`xinput1_4.dll`) or vicerpf's loader (`vicerpf_mods.dll`). They
come from their own releases, and the installer refuses a package that has one. It also refuses the name of any other
loader DLL (`version.dll`, `dinput8.dll` and so on). `asi/` takes only `.asi` and `.dll` files. Use plain file names in the
whole zip, ones Windows keeps as you wrote them.

Lua mod zips (only `scripts/<id>/`) and vicerpf mod folders keep working as they are.

## Make one

For a Lua, C++ or Rust mod without game data, use [`vh`](vh.md) from the release zip. `.\vh.bat package my-mod` makes
`my-mod\dist\<id>-<version>.zip`.

For a package with `data/`, or with a plugin and a Lua mod together, use `tools\vicemod.ps1`. It isn't in the release
zip, so get the [ViceHook source](https://github.com/0x000NULL/vicehook) and run this in its folder:

```bat
powershell -ExecutionPolicy Bypass -File tools\vicemod.ps1 -Manifest vicemod.json -Asi build\Release\MyMod.asi -Scripts lua -Data mod -Out my-mod-1.0.0.zip
```

`-Scripts` is your Lua mod's folder. `-Data` is a folder `vicerpf mod init` made. Give only the parts you have.
`data/` must not hold game files you didn't change: `vicerpf mod pack` and `mod check` say which ones are unchanged.

## What install.bat does with it

1. It refuses the package while the game runs, and changes nothing.
2. `asi/`: each file is copied into the mods folder. ViceHook does not check these files, so the installer prints
   each one's SHA-256. A file turned off in VODKA's launcher (`<file>.disabled` or `<file>.off`) stays off. A
   different file of the same name is copied to `ViceHook-backup` beside the mods folder first.
3. `scripts/<id>/`: as for a Lua mod. Files the mod saved there stay.
4. `data/`: `vicerpf mod install <game folder> <data> --mods <mods folder>`, with `vicerpf_mods.dll` put in the mods
   folder when it isn't there. It needs:
   - vicerpf: `-Vicerpf <vicerpf.exe>`, else on PATH, else the newer of the one beside install.bat and the one
     your last install or update put in `%LOCALAPPDATA%\ViceHook\vicerpf`. With none, it offers to download
     the vicerpf release the installer is pinned to from GitHub and checks the zip's SHA-256 before using it (`-GetVicerpf` downloads without asking).
   - the game folder: `-GameDir <folder>`, asked once and remembered in `%LOCALAPPDATA%\ViceHook\installer.json`.
   - 40 GB free on the mods folder's drive (`-MinFreeGB`), since a rebuild of a big archive can write tens of GB.

   Up to 0.30.0, the installer stops at vicerpf's first warning or note, and the game files may not go in. That happens,
   for example, when a changed file isn't the size of the game's, when the mod adds a file the game doesn't have, or when
   two mods change the same file. Since 0.31.0 it carries on. `install.bat -Update` doesn't replace `install.bat` itself,
   so use the one from the 0.31.0 zip or newer.
5. It writes what it put there to `ViceHook-mods\<id>.json` in the mods folder.

An update takes out what the last version had and the new one doesn't: plugins, loose files, and data through
`vicerpf mod uninstall`. The mod's `scripts\<id>` folder goes to `ViceHook-backup` beside the mods folder, with what the
mod saved in it. A file you changed since stays, and a plugin you turned off stays off. A plugin or file another package has too
stays, with `-RemoveMod` as well, until the last package that has it goes.

### Names for add-on cars and peds

A mod that adds cars or peds can say how lists show them. Add `cars` and `peds` to the `vicerpf-mod.json` that
`vicerpf mod init` made, beside what is in it:

```json
{
  "cars": [{"name": "my_car", "shown": "My Car"}],
  "peds": [{"name": "my_ped", "shown": "My Ped"}, {"name": "my_other_ped"}]
}
```

- `name` is the model's name. Spawning goes by this name.
- `shown` is the name ViceMenu, `vh.vehicles()`, `vh.peds()` and `catalogGet` show, up to 60 characters. You can leave it out.
- List a ped even without `shown`. The game keeps no names of its peds, so ViceHook may only know its key otherwise.
- When two mods name the same model, the later one in the load order wins, also when it gives no `shown`.

This is only read for mods that vicerpf installed. Loose files have no `vicerpf-mod.json`. After you change it, install the
mod again. `vicerpf mod init` writes the file new, so put `cars` and `peds` back in after you run it again.

### Loose files

`data/` can also hold plain files instead of a vicerpf mod folder: `data/<mount>/<path>`, with no
`vicerpf-mod.json`. `data/common/data/version.txt` is read in place of `common:/data/version.txt`. Mount `g` is the game
folder, so `data/g/common.rpf` is a whole archive in place of the game's `common.rpf`. The installer copies them to
`loose\<id>\` in the mods folder, and `vicerpf_mods.dll` (vicerpf-modloader 0.2.0 or newer) reads them there. Nothing
is rebuilt, so this needs no vicerpf, no game folder and no free space for a rebuild. The same mod can ship either way.

Streamed files (models, map files, clip dictionaries, archetype files) go in `data/stream/<name>`, as
`vicerpf mod pack --loose` writes them; they need vicerpf-modloader 0.2.1 or newer. A file with the name of one of the
game's replaces it, and a new name is added. Seen in the game: a replaced prop, a new prop with its archetype, a map
file that moves a billboard, and a walk clip made with vicerpf's clip import playing in place of the game's. A clip
dictionary under a new name loads, but its clips don't play yet, so for now a clip has to replace one of the game's
dictionaries.

`-RemoveMod` takes out the loose files that are still the ones it put there. A file you changed since stays.

`-RemoveMod <id>` reads that file. It removes the `asi/` files that are still the ones it put there, turned off or not, the
`scripts\<id>` folder with what the mod saved in it, and the data through `vicerpf mod uninstall`.

`-DryRun` says what either would do, and changes nothing.

## From the mod list

The list at [vicehook.com/mods/](https://vicehook.com/mods/) has our own mods. Garage is on it now. It holds no files:
each entry links to the mod's GitHub release and has the size and SHA-256 of the file. Other people's mods aren't on it.
To help players find yours, add the topic `vicehook` to your GitHub repo.

- `install.bat -ListMods` shows the list.
- `install.bat -FromList <id>` downloads that entry's file and installs it. `-FromList a,b` installs two.
- The download has to be a GitHub release file and match the list's size and SHA-256, or nothing changes.
- A Lua mod zip or a mod package goes in as `-Mod` would install it.
- A plain zip with an `.asi` in it needs copy rules in its entry, and only the files they name go into
  the mods folder. A rule never puts `ViceHook.dll`, `ViceMenu.asi`, `ViceLua.asi`, `xinput1_4.dll`,
  `vicerpf_mods.dll`, `Kerosene.asi` or another loader there.
- `install.bat -RemoveMod <id>` takes a plugin or a package out again. A file you changed since is kept. Remove a plain
  Lua mod, like Garage, on ViceMenu's Mods page.
- A copy rule can't put a file in `ViceHook-mods`. Only `install.bat` writes there. Write
  whole file names in a rule. A name Windows keeps for a device, like `nul.txt`, doesn't work either.

`list.json`, schema 1:

```json
{
  "schema": 1,
  "updated": "2026-12-18",
  "mods": [
    {
      "id": "radio-wheel", "name": "Radio Wheel", "author": "someone", "repo": "someone/radio-wheel",
      "version": "0.11.0", "summary": "One line on what it does",
      "url": "https://github.com/someone/radio-wheel/releases/download/v0.11.0/RadioWheel-v0.11.0.zip",
      "size": 123456, "sha256": "...",
      "copy": [{"from": "mods/RadioWheel.asi", "to": "RadioWheel.asi"}, {"from": "mods/RadioWheel/", "to": "RadioWheel/"}]
    }
  ]
}
```

A `from` ending in `/` copies that folder of the zip, and `to` is a path in the mods folder. A new release of a mod
needs its entry changed, since its size and hash change. `-ListUrl` reads your own list in place of ours: a list on
your PC can name zips beside it.

## Limits

- The installer doesn't check `needs` or `game_build` yet.
- A plugin in `asi/` runs with the game's rights, as every `.asi` does. Install packages from people you trust.

## Other formats

`install.bat -Mod` also takes other launchers' packages:

- **Keystone's `mod.json`** (at the top of the zip, or in one folder): a `plugin` mod for `vicehook`, `scripthook-vi`
  or `vise`. Its `entry` goes into the mods folder, since ViceHook runs all three kinds of plugin.
- **VISE's `mods.json`** (`"schema": "vise.mod_package.v1"`): the `.asi` files its `files` list names. A Luau mod's
  `scripts/<name>.luau` and `scripts/lib/<name>.luau` go into `scripts\` in the mods folder, where `ViceLuau.asi` runs
  them ([luau.md](luau.md)). Since 0.28.1.
- **VISE's one-folder package** (`vise.mod.json`, `"schema": "vise.mod.v1"`, in a folder named by its `id`): the
  folder goes to `packages\<id>\` in the mods folder, where `ViceLuau.asi` runs its `entry`. The `.asi` files its
  `plugins` list names go into the mods folder itself; `.so` files are for Linux and stay out. A plugin named like one
  of VISE's own bridges (`vise-menu`, `vise-luau`, `vise-vfs`, `vise-mnk`) is refused, as VISE refuses it.
  Since 0.28.1.
- **VISE's `.vmod`** (`vmod.json` on top, `"schema": "vise.vmod.v1"`): the `.asi` and `.dll` files in its
  `plugins/` folder. Every file's SHA-256 must be the one `vmod.json` lists. `vise_core.dll` is refused like
  ViceHook's own files. Since 0.15.0.

The installer refuses, and says why: a Keystone `script`, `framework` or `data` mod, a `native` plugin (that needs
Keystone's own loader), a `.luau` file outside `scripts/` in a `mods.json`, a `.vmod` with Luau scripts, files for
VISE's file overlay, menu translations or other mods it depends on, and a package with other files beside the
plugin (this installer places only the plugin). A README, LICENSE or `.md` and `.txt` files are fine. The install is
recorded under `ViceHook-mods` like any package, so `-RemoveMod <id>` takes it out. A Keystone id's dot becomes `_`
there (`someone.horn` is `someone_horn`).

Nerr's `.vmod` is not read: its format isn't published. A `.vmod` without VISE's `vmod.json` is taken as Nerr's and
refused.
