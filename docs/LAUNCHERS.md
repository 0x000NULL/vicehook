# ViceHook for launcher authors

How a launcher or mod manager installs ViceHook and keeps it up to date. Every release has a file for it,
`vicehook-bundle.json`, which says what to download, how to check it and where each file goes. If you play and want to
know where your launcher's mods folder is, see [ViceHook with your launcher](wiki/launchers.md).

## Install it

1. Download the bundle of the latest release. This address never changes:
   `https://github.com/0x000NULL/vicehook/releases/latest/download/vicehook-bundle.json`
   For one version, use `https://github.com/0x000NULL/vicehook/releases/download/v0.12.0/vicehook-bundle.json`.
2. Check it if you can: `gh attestation verify vicehook-bundle.json --repo 0x000NULL/vicehook`. The release
   workflow attests it, as it attests the zip. `vicehook-bundle.json.sha256` is next to it too.
3. Download the zip from `zip.url`. Check that its SHA-256 is `zip.sha256` and its size is `zip.size`. Stop if
   either differs.
4. For each entry in `files`, take `path` from the zip, check its `sha256`, and copy it to `to` in the layer's mods
   folder (below). Take whatever the bundle lists.

The zip's `bin` folder has six files. `install.bat` copies all six when the player picks ViceMenu. With Kerosene or no menu
it leaves out `ViceMenu.asi`:

| File | What it's for | In the bundle |
|---|---|---|
| `ViceHook.dll` | ViceHook itself | yes |
| `ViceMenu.asi` | The menu, which also runs Lua mods | yes |
| `ViceLua.asi` | Runs Lua mods when ViceMenu is not there | yes |
| `ViceLuau.asi` | Runs VISE's Luau scripts ([luau.md](luau.md)) | yes |
| `ViceModSdk.asi` | Runs gta6-mod-sdk mods, since 0.19.0 ([the guide](porting/from-gta6-mod-sdk.md)) | no |
| `ViceJS.asi` | Runs JavaScript mods, since 0.19.0 ([javascript.md](javascript.md)) | no |

ViceHook works without the last two. A player who has a gta6-mod-sdk or JavaScript mod needs them, so copy them from
`bin` as well. The zip's own SHA-256 covers them. C# mods need a download of their own ([csharp.md](csharp.md)).

The rest of the zip is the docs, the SDK and the installers.

## The bundle

```json
{
  "schema": 1,
  "name": "ViceHook",
  "version": "0.12.0",
  "game_builds": ["1.0.2.1"],
  "zip": {"name": "ViceHook-0.12.0-windows-x64.zip", "size": 1234567, "sha256": "…", "url": "https://github.com/…"},
  "files": [
    {"path": "bin/ViceHook.dll", "to": "mods/ViceHook.dll", "sha256": "…", "size": 456789},
    {"path": "bin/ViceMenu.asi", "to": "mods/ViceMenu.asi", "sha256": "…", "size": 345678}
  ],
  "verify": "gh attestation verify <file> --repo 0x000NULL/vicehook",
  "docs": "https://github.com/0x000NULL/vicehook/blob/v0.12.0/docs/LAUNCHERS.md"
}
```

- `schema` is 1. A change that would break a reader gets a new number, and the old fields keep their meaning.
- `game_builds` lists the game builds the release was tested on.
- Hashes are SHA-256 in lowercase hex.

## Where the mods folder is

| Layer | Mods folder |
|---|---|
| VIctory and its forks | `%LOCALAPPDATA%\victory\mods`, or `%VICTORY_HOME%\mods` when that is set |
| darner | `%LOCALAPPDATA%\darner\mods`, also when `DARNER_HOME` is set: that only moves its data. When `darner.exe` is in the `DARNER_HOME` folder or in a folder right in it, `%DARNER_HOME%\mods` |
| larp and Nerr's | `mods` beside `larp.exe`'s folder, then beside `larp.exe`, then `%LOCALAPPDATA%\larp\mods`. larp runs the first `ViceHook.dll` it finds in that order |
| GIMZZY's | `mods` beside `larp.exe`. It loads no mods, so it needs the ViceHook loader beside `larp.exe` |
| VODKA | `%LARP_MODS_DIR%`, `%LOCALAPPDATA%\VODKA\mods`, the launcher's extra mods folder, or `mods` beside `vodka.exe` |
| EngineHook | `mods` beside `enginehook.exe`. Not `mods` in its data folder, which is for data mods (below) |
| Kelvaroq | any folder the player picks, through ViceHook's adapter (below) |
| Coroq | any folder the player picks, `ViceHook.dll` added as a script hook (below) |

### Kelvaroq

Kelvaroq maps the game itself and loads only a script hook the player adds, so ViceHook has an adapter for it,
`ViceHookKelvaroq.dll` (since 0.17.0). It is in the `kelvaroq` folder of `ViceHook-loader-<version>-x64.zip`, not in the
main zip or the bundle. Put it in the folder that holds `ViceHook.dll`. The player then opens Kelvaroq's Mods page, picks
**Add a script hook…** and chooses that file. `install.bat` can't add it for you.
Since 0.31.0 it finds Kelvaroq and says what to do.
[Kelvaroq](wiki/launchers.md#kelvaroq) has the steps and what its refusal numbers mean.

### Coroq

Coroq maps the game itself too and calls the script hook the player adds. Since 0.33.2 `ViceHook.dll` has the export it
calls, `coroq_on_title_mapped`, so there is no adapter. The player puts `ViceHook.dll` and the plugins in one folder, opens
Coroq's Mods tab, picks **Add a mod…** and chooses `ViceHook.dll`. `install.bat` can't add it, and doesn't look for Coroq.
In Coroq's plain mods folder ViceHook isn't told where the game is.
[Coroq](wiki/launchers.md#coroq) has the steps and what the refusal numbers mean.

### EngineHook

Since 0.40.1. Tested by the author of the change, not by us.
EngineHook loads every `.dll` and `.asi` right in `mods` beside `enginehook.exe`, in name order, before it maps the game.
So the files go there as for any other layer, and there is no adapter. A plugin that needs `ViceHook.dll` and comes before
it in the alphabet can't load that early. EngineHook's output says that it did not load, and then ViceHook loads it. One
that comes after it is loaded by EngineHook, and ViceHook takes it over.
EngineHook has no storage queue of the console's kind, and a call of the game's `DStorageGetFactory` import ends the
program. So ViceHook leaves the storage alone there, and `textureReplace` and `textureSwapAdd` return 0.
After a game that crashed or was force-closed, EngineHook keeps all mods off until the player turns them on again on its
Mods page. [EngineHook](wiki/launchers.md#enginehook) has the steps.

## Rules

- Leave `ViceMenu.ini`, `ViceHook.ini` and `scripts\` alone. They are the player's settings and Lua mods.
- A file the player turned off is renamed `<file>.off` or `<file>.disabled`. Don't put it back.
- If the mods folder holds a newer ViceHook, or a `ViceHook.dll` that another mod depends on, ask the player
  first. `install.bat` names those cases. Its rules are in [INSTALL.md](INSTALL.md).
- Never copy the ViceHook loader (`xinput1_4.dll`) into a mods folder. It goes beside the layer's program, and only
  for a layer that has no mods loader of its own.
- All the files come from the same release. Don't mix them.

On Linux the same files go into the mods folders inside the Wine or Proton prefix. `install.sh` in the zip finds
them. It copies only `ViceHook.dll`, `ViceMenu.asi`, `ViceLua.asi` and `ViceLuau.asi`. Copy `ViceModSdk.asi` and
`ViceJS.asi` yourself.
