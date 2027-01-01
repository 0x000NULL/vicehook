# Game files, catalogues and textures in C++

This page is for a plugin that uses the game's own files: lists of every car and weapon, pictures of them, textures you swap while the game runs, and mods made with vicerpf.

This plugin draws a picture of the Banshee in the corner of the screen. The first time, ViceHook has to make the picture, so it says so for a few seconds. After that it's there at once.

```cpp
#include "natives.h"

static void scriptMain() {
    int picture = -2;  // -2: still being made
    for (;;) {
        if (picture == -2) {
            picture = thumbGet("vehicle", "4892be1f9e76de37", 256);  // the Banshee's key
            if (picture == -1) {
                char why[300];
                thumbGetError(why, sizeof(why));
                showNotification(why);
            }
        }
        if (picture >= 0) drawImage(picture, 0.04f, 0.10f, 0.14f, 0.25f, 1.0f);
        else if (picture == -2) drawText("Making the picture...", 0.04f, 0.10f, 0.03f, 0xFFFFFFFF, 0);
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

<!-- picture: cpp-thumb-banshee | the sample above running: the Banshee's picture on a clear background in the top left corner, in the world, no menu open -->

## What you need

Most of this page needs `vicerpf.exe`. [vicerpf](https://vicehook.com/vicerpf/) is a separate tool that reads and builds the game's archives. ViceHook's zip has a copy of it, and `install.bat` puts that in `%LOCALAPPDATA%\ViceHook\vicerpf`.

ViceHook looks for `vicerpf.exe` in three places:

1. `%LOCALAPPDATA%\ViceHook\vicerpf`
2. The `vicerpf` folder beside `ViceHook.dll`
3. The folders on PATH

If it finds more than one, it uses the newest. `ViceHook.log` says which one that is.

It also needs the game folder, the one with `game_scarlett_master.exe` in it. ViceHook takes the first of these that it finds:

1. `game` under `[vicerpf]` in `ViceHook.ini`
2. The `VICEHOOK_GAME_DIR` environment variable
3. The folder the launcher uses
4. The folder the player gave `install.bat`

The player can set both paths in `ViceHook.ini`:

```ini
[vicerpf]
exe=D:\tools\vicerpf\vicerpf.exe
game=D:\Games\GTA VI
```

A path in the ini is used as it is. If it's wrong, ViceHook doesn't look further. A relative path starts at ViceHook's own folder.

| What you call | Oldest vicerpf |
|---|---|
| `gameAtlas`, `gameAtlasAt`, `gameAtlasSdf`, `drawGameText` | None since 0.32.0. ViceHook reads the fonts and button icons by itself. |
| `catalogGet` | 0.7.0 |
| `thumbGet` | 0.8.0, and 0.8.1 for animals |
| `textureReplace` | 0.8.0 |
| `streamFiles` | The mod loader `vicerpf_mods.dll` 0.2.2. It doesn't need `vicerpf.exe`. |

Put `tools = vicerpf.exe` in your plugin's [manifest](asi-mods.md#the-manifest). A player without it is then told what is missing.

## Catalogues

| Export | |
|---|---|
| `catalogGet(kind, out, cap)` | One of the game's lists as JSON text. Returns its length in bytes, 0 while it's being made, or -1 when it failed. Any thread. Since 0.21.0. |
| `catalogGetError(out, cap)` | Why the last one failed. Returns the length, 0 when nothing failed. Any thread. Since 0.21.0. |

`kind` is `weapon`, `vehicle`, `ped`, `clothing`, `kit`, `part`, `paint` or `shopitem`. Since 0.35.0, it's also `addon-vehicle` or `addon-ped`. You get one JSON array:

```json
[{"kind": "vehicle", "key": "4892be1f9e76de37", "id": "banshee", "label": "...", "name": "..."}]
```

- `key` stays the same every time you start the game. It's lower-case hex: 16 digits for a model, 8 for an item or a part.
- `id` is the internal name. Only vehicles and most peds have one. It's empty for everything else.
- `label` is the text label's hash in hex. It can be empty, and for peds it always is.
- `name` is the name in the language the game shows now. It's empty when there is none. Peds and paints have none, and most kits, parts and clothing don't either. A few weapons and vehicles have none too, so have something else to show.
- A `part` and a `paint` also have a `slot`.

Since 0.35.0, the cars and peds that mods add are in the lists too. They come after the game's own in `vehicle` and `ped`:

```json
[{"kind": "ped", "key": "0123456789abcdef", "id": "my_ped", "label": "", "name": "My Ped", "addon": true}]
```

- Only these have `"addon": true`. After a game update, the game's own new cars and peds have it too, until ViceHook knows that build.
- `name` is the name the mod gives in its [`vicerpf-mod.json`](package-and-share.md#name-your-cars-and-peds), else the model's name.
- `id` and `name` are empty for a ped that its mod doesn't name anywhere. Its `key` works all the same.
- `addon-vehicle` and `addon-ped` give only these, at once and without vicerpf. You get `[]` while there are none.
- The game has room for 23 more cars and, by ViceHook's count, about 736 more peds. That many peds at once is not tried in game yet. The rest is left out, and `ViceHook.log` says so. A ped mod that doesn't fit is left out whole.

The first call starts making the lists. That takes some seconds. ViceHook keeps them in `%LOCALAPPDATA%\ViceHook\cache\catalog` and makes them once per game build.

A `kind` that isn't in the table gives -1, and `catalogGetError` has no reason for it. If making the lists fails, you get -1 until the game is restarted.

Call it with no buffer first to get the size:

```cpp part
int size = 0;
while ((size = catalogGet("weapon", nullptr, 0)) == 0) WAIT(100);
if (size > 0) {
    char* json = new char[size + 1];
    catalogGet("weapon", json, size + 1);
    logLine(json);  // read it with your JSON library here
    delete[] json;
} else {
    char why[300];
    catalogGetError(why, sizeof(why));
    showNotification(why);
}
```

If your buffer is too small, nothing is written and you get the size again.

To make a weapon or a car from its key, see [spawn things](cpp-world.md#spawn-things).

## Pictures of vehicles and weapons

| Export | |
|---|---|
| `thumbGet(kind, key, size)` | A square picture of one thing from a catalogue. Returns a texture for `drawImage`, -2 while it's being made, or -1 when it can't. Any thread. Since 0.22.0. |
| `thumbGetError(out, cap)` | Why the last one failed. Any thread. Since 0.22.0. |

- `kind` is `vehicle` or `weapon`. Since 0.28.1 it's also `ped`, but only for animals. There are no pictures of people or clothing.
- `key` is the `key` from `catalogGet`, in lower case.
- `size` is 16 to 1024 pixels.

While you get -2, call it again on a later frame. A picture that failed isn't tried again until the game is restarted. The first picture of each thing takes a few seconds. ViceHook keeps it in `%LOCALAPPDATA%\ViceHook\cache\thumbs`, so each one is made once.

The picture comes from the player's own game files. For pictures the game already has, like icons, see [pictures from the game](cpp-drawing.md#pictures-from-the-game).

## Swap a texture while the game runs

Since 0.25.0. The game reads most vehicle textures from big files called texture stores (`data\ttdb\...\*.ttpf`). ViceHook can hand it your picture instead when it reads one. There's no rebuild and no restart, and the game's files don't change.

| Export | |
|---|---|
| `textureReplace(store, key, png)` | Swaps one texture for a PNG file. Returns an id, or 0 with the reason in `ViceHook.log`. It takes a second or more. Any thread. |
| `textureSwapAdd(store, offset, storedSize, size, bytes)` | The same for one piece of a texture, with bytes you made yourself. Returns an id or 0. Any thread. |
| `textureSwapRemove(id)` | Takes a swap away. The game gets its own bytes again the next time it reads that texture. Any thread. |
| `textureSwapReads(id)` | How many times the game has read the swap, or -1 when it's gone. Any thread. |

1. Find the texture. This lists the textures of a model, and the store each one is in:

```bat
vicerpf refs "D:\Games\GTA VI" <model>
```

2. Make a PNG with the same width and height as the texture.
3. Call `textureReplace` with the store's path in the game folder, the texture's 64-bit key and the full path of your PNG. This swaps a 1024 x 1024 texture that the Banshee's tail lights use. A magenta PNG tints them purple:

```cpp part
const int swap = textureReplace("data/ttdb/vehicles/ttdb_vehicles.ttpf", 0x70fdc96dc6b44b63ull, "C:\\mods\\lights.png");
if (!swap) showNotification("The texture was not swapped. ViceHook.log says why.");
```

`textureReplace` blocks until vicerpf is done. Call it from a thread of your own, or once when your script starts. Don't call it every frame.

What to know:

- We tested this under larp only.
- It doesn't work on EngineHook. Since 0.40.1, `textureReplace` and `textureSwapAdd` return 0 there, and `ViceHook.log` says why.
- You see it the next time the game loads the texture. A car that is already there keeps its look until the game drops the texture. In our test that was about a minute after we went away from it.
- Many models share a texture. The swap shows on all of them.
- A texture inside a model's own file isn't in a store. These calls don't reach it. Use a vicerpf mod for that.
- A plugin's swaps go when the plugin is reloaded.
- `storage_hook=0` under `[textures]` in `ViceHook.ini` turns all of this off, since 0.28.1. Then you get 0.

For `textureSwapAdd`:

- `store` is the file's name only, like `ttdb_vehicles.ttpf`, or null for any file.
- `offset` is where the piece starts in the store file.
- `storedSize` is the piece's size in the file.
- `size` is its size in memory. `bytes` has to be that long.
- `bytes` is the piece the way the game holds it in memory: tiled and not compressed. ViceHook copies it, so you can free yours.

The three numbers have to match what the game reads, or the swap is never used. `vicerpf texture encode` writes the pieces, and a `chunks.json` with these numbers for each one. You get 0 for a size of 0 or no bytes.

## Install a vicerpf mod from your plugin

Since 0.13.0. A vicerpf mod is a folder with a `vicerpf-mod.json` in it, or a zip of one. It can change textures, texts, map objects and other game files. `vicerpf mod init` makes a new one.

| Export | |
|---|---|
| `rpfModInstall(path)` | Installs a mod, or updates it. A path that isn't complete starts at ViceHook's folder. Returns a job id. |
| `rpfModUninstall(name)` | Removes a mod by the name in its `vicerpf-mod.json`. Returns a job id. |
| `rpfModList()` | Lists the installed mods in the job's output, one JSON object per line. Returns a job id. |
| `rpfModJobState(job)` | How a job is doing, see below. |
| `rpfModJobOutput(job, out, cap)` | What vicerpf and ViceHook said, the last 256 KB of it. Returns the whole length, or -1 for a job it doesn't know. |
| `rpfModInfo(out, cap)` | Four lines: `vicerpf.exe`, the game folder, the mods folder, and if the mod loader is in it. |

All six take any thread, but not `DllMain`. They return at once. The jobs run one after another on a thread of ViceHook's own.

| State | Value | What it means |
|---|---|---|
| `VH_RPFMOD_UNKNOWN` | -2 | No such job. ViceHook remembers the last 256. |
| `VH_RPFMOD_FAILED` | -1 | It failed. The output says why. |
| `VH_RPFMOD_QUEUED` | 0 | It waits for another job. |
| `VH_RPFMOD_RUNNING` | 1 | vicerpf is working. |
| `VH_RPFMOD_DONE` | 2 | vicerpf is finished. The mod is in, or out after a removal, from the next start of the game. |

```cpp part
const int job = rpfModInstall("my-mods\\neon-signs");
while (rpfModJobState(job) == VH_RPFMOD_QUEUED || rpfModJobState(job) == VH_RPFMOD_RUNNING) WAIT(500);
if (rpfModJobState(job) == VH_RPFMOD_DONE) {
    showNotification("Neon signs are installed. Restart the game to see them.");
} else {
    char why[2048];
    rpfModJobOutput(job, why, sizeof(why));
    logLine(why);
    showNotification("Neon signs were not installed. ViceHook.log says why.");
}
```

A job that can't start still gets an id. It fails, and its output has the reason: no `vicerpf.exe`, no game folder or no such path.

ViceHook puts vicerpf's mod loader, `vicerpf_mods.dll`, in the mods folder the first time. The game reads the changed files through it.

What to know:

- The game opens its archives once, when it starts. So always tell the player to restart.
- vicerpf builds every archive the mod touches again, under `rpf` in the mods folder. That can take minutes and many GB.
- If a job fails, the mods folder stays as it was.
- A job can't replace a file the game has open. That happens when the mod changes an archive that another mod already changed. Close the game and use `install.bat -Mod`, see [with the installer](add-mods.md#with-the-installer).
- Models have limits. vicerpf puts an edited glTF model back only when it has the same triangles as before. For a prop of your own, `vicerpf fit` puts your model's shape on one of the game's props. [vicerpf's limits](https://github.com/0x000NULL/vicerpf/blob/main/docs/REFERENCE.md#limits) has the list.

These calls were tested with vicerpf outside the game. We have no test of a whole install from a plugin inside the game.

The console does the same by hand with [`rpfmod`](console.md#game-files).

## Loose files the game loaded

| Export | |
|---|---|
| `streamFiles(type, out, cap)` | The loose models, map files, archetype files and clip dictionaries that vicerpf's mod loader gave the game. Fills up to `cap` and returns how many there are. 0 before the game has loaded them, -1 without the loader. Any thread. Since 0.19.0. |

`type` 0 is every type, and `VH_STREAM_CLIP_DICTIONARY` is animations. In a `VhStreamFile`, `name` is the file's name without folder or extension. `flags` is 1 when it replaced a game file and 2 when it's new.

```cpp part
static VhStreamFile files[64];
const int count = streamFiles(0, files, 64);
for (int i = 0; i < count && i < 64; i++) logLine(files[i].name);
```

Use it to check that your mod's files are really in before you use them. How to ship loose files is in [Package and share](package-and-share.md).

## Next

- [Package and share your mod](package-and-share.md)
- [Draw text and pictures](cpp-drawing.md)
- [The same from Lua](lua-game.md#loose-files)
