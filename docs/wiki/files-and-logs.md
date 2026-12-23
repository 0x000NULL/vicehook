# Files and logs: what each file is for

Which files ViceHook, its menu and its helpers keep in your `mods` folder, and what the lines in `ViceHook.log` mean.

Your `mods` folder is the one with `ViceHook.dll` in it. [Where the files go](install.md#where-the-files-go) has it for each launcher.

## ViceHook.log

This is the first file to open when something is wrong. It's next to `ViceHook.dll`, and Notepad opens it. You can read it while the game runs. ViceHook starts a new one every time the game starts, so copy it before you start again if you need it.

ViceMenu and the Lua, Luau and JavaScript hosts write in it too.

### A good start

These lines come in this order. The dots stand for the parts that differ:

```text
ViceHook 0.29.2 (release ...) in <your mods folder>
game image at ..., build 1794606036 (Xbox Series 1.0.2.1)
natives bound: ...
plugin ViceMenu.asi loaded
ready: console key `, plugin reload key Insert ...
```

If you see `ready`, ViceHook works. A problem after that is with the menu or a mod.

### Lines that say what's wrong

| The log says | What it means |
|---|---|
| `no game image ... after 10 minutes` | ViceHook got loaded, but not into the game. Check the launcher's folder in [Launchers](launchers.md) |
| `UNKNOWN build: natives bind by id, may still work` | Your game is another version than ViceHook knows. Some features turn themselves off. See [Limits](limits.md#one-version-of-the-game) |
| `anti-cheat ... in the process: ViceHook stays off` | ViceHook is for offline story mode only, so it did nothing |
| `A second ViceHook (...) is loaded` | There are two copies of `ViceHook.dll`. Remove the one the line names |
| `is another program named ViceHook.dll, not ViceHook` | Another mod put its own file there. See [the install page](install.md#if-another-mod-put-its-own-vicehookdll-there) |
| `no .asi plugins in ...` | ViceHook runs but there's no menu. Put `ViceMenu.asi` in that folder, or run `install.bat` again |
| `plugin X did not load (Windows error 126)` | A file that plugin needs is missing. Ask the mod's maker what else to install |
| `plugin X did not load (Windows error 127): it needs ...` | The plugin was made for another ViceHook. Update both |
| `plugin X is already loaded (by the layer or an ASI loader)` | Two programs load your mods. It isn't loaded twice, so this one is fine |
| `plugin X switched off: it faulted 3 times` | That mod crashed three times, so ViceHook stopped it. The rest keeps running. Press Insert to try it again |
| `plugin X takes ... ms a frame (over 5 ms)` | That mod is slow and the game may stutter |
| `save backup: complete` | Since 0.31.0. Your saves were copied. The line has the number of saves and the save folder. With `nothing new since`, your last copy is still the same as your saves. See [Copies of your saves](#copies-of-your-saves) |
| `ViceLuau: Luau scripts: 3 of 3 running` | All your VISE scripts started. If the first number is lower, a line above says which one didn't and why |

## Crash report

When the game crashes, ViceHook writes `ViceHook-crash.txt` next to `ViceHook.dll`. The line that starts with `In module:` names the file the game crashed in. If it's a mod's file, that mod is the one to report to. Below it are the plugins that were loaded and the last game functions they used.

The file stays on your PC. Nobody gets it unless you send it. The next crash writes over it.

Since 0.12.0. The game can also close without a crash report, for example when Windows runs out of memory.

## Zip everything for a bug report

1. In the game, press `` ` `` to open the console.
2. Type `bundle` and press Enter.
3. It prints `support bundle:` and the path of a zip named `ViceHook-support-<date>-<time>.zip`. It's next to `ViceHook.dll`.

The zip has:

- `info.txt`: your ViceHook, launcher and plugin versions, and the memory in use
- `mods.txt`: the name, size and date of every file in your mods folder
- every `.log` and `.ini` file in that folder, and the crash report. A very long log is cut to its end

Your Windows user folder is written as `%USERPROFILE%`, so your user name isn't in those paths. Nothing is sent. You pick who gets the zip. Look through it first if you have private file names in that folder.

Since 0.21.0.

## Files in the mods folder

### The programs

| File | What it is |
|---|---|
| `ViceHook.dll` | ViceHook. It loads every `.asi` next to it |
| `ViceMenu.asi` | The ViceMenu menu. It also runs Lua mods |
| `ViceLua.asi` | Runs Lua mods when you don't have ViceMenu |
| `ViceLuau.asi` | Runs VISE's Luau scripts |
| `ViceModSdk.asi` | Runs mods made with gta6-mod-sdk |
| `ViceJS.asi` | Runs JavaScript mods |
| `ViceHook.NET.asi`, `ViceHook.NET.dll`, `ViceHook.NET.runtimeconfig.json` | Run C# mods. They come in their own zip |
| `vicerpf_mods.dll` | Loads mods that change game files |
| `<any mod>.asi` | A plugin you added |
| `<any mod>.asi.off` or `.asi.disabled` | A plugin that's turned off |

### Settings

| File | What it is |
|---|---|
| `ViceHook.ini` | ViceHook's settings. You make it yourself, see [ViceHook.ini](vicehook-ini.md) |
| `ViceMenu.ini` | Everything ViceMenu remembers. Delete it to start over. Since 0.31.0, when ViceMenu can't read it at the start of the game, it uses the defaults and saves nothing until it can. See [ViceMenu's settings](menu-settings.md) |
| `ViceMenu.theme` | Your own [colours, banner and font](vicemenu.md#your-own-colours-vicemenutheme) for ViceMenu |
| `ViceMenu-lang\` | Extra languages for ViceMenu |
| `ViceMenu props\` | Prop sets you saved in ViceMenu, one `.txt` each |

### Mods and their data

| File | What it is |
|---|---|
| `scripts\<mod>\main.lua` | A Lua mod |
| `scripts\<mod>\manifest.ini` | The mod's name and version |
| `scripts\<mod>\store.json` | What the mod saved. If it can't be read, it's kept as `store.json.bad` and the mod starts empty. Since 0.31.0, one that another program has open is left as it is |
| `scripts\garage\garage.txt` | The cars in the Garage mod |
| `scripts\<name>.luau` | A VISE script. What it saved is in `scripts\.data\`. Since 0.31.0, a file there that isn't valid any more is kept as `<script>.json.bad` |
| `packages\<mod>\` | A VISE package. Ones you turned off are in `packages\.disabled\` |
| `js\` | JavaScript mods |
| `gta6-mod-sdk\` | gta6-mod-sdk mods |
| `loose\<mod>\` | A mod's game files |
| `<plugin>.manifest.ini` | A plugin's version, and where to look for updates |

To keep a mod's data when you move to a new PC, copy its whole folder in `scripts`.

### Logs and pictures

| File | What it is |
|---|---|
| `ViceHook.log` | What ViceHook and the mods did since the game started |
| `ViceHook-crash.txt` | The last crash |
| `ViceConsole.log` | Every line you typed in the console and its answer. It keeps growing, and you can delete it |
| `ViceTrace.log` | What the console's trace commands found. It keeps growing too |
| `vicerpf_mods.log` | What the loader for game file mods did |
| `ViceHookLoader.log` | One line from the optional [ViceHook loader](launchers.md#gimzzys-larp-build) |
| `ViceHookKelvaroq.log` | What the Kelvaroq version of the loader did |
| `ViceHook-support-....zip` | A zip made with `bundle` |
| `ViceOverlay.png`, `ViceFrame.png` | Pictures made with the console's [overlayshot and frameshot](console.md#overlayshot-and-frameshot) |

### Files the installer keeps

| File | What it is |
|---|---|
| `ViceHook-installed.json` | The list of files `install.bat` put in this folder. Uninstall and update use it, so leave it there |
| `ViceHook-mods\<mod>.json` | The same for each mod package you installed. A plain Lua mod has none |

### Files you make to switch something

ViceHook only looks if these are there.

| File | What it does |
|---|---|
| `overlay-legacy-dpi.txt` | An empty file. The menu goes back to the old way of handling screen scaling. Try it if the menu is the wrong size or in the wrong place |
| `ViceConsole.run` | Console lines that [run by themselves](console.md#run-lines-from-a-file) |
| `ViceMenu.selftest` | Makes ViceMenu test itself in the game. Use it on a copy of your save only |

## Files in other places

| Folder | What's in it |
|---|---|
| `ViceHook-backup\` beside your mods folder | Files the installer replaced, with the date and time added to the name |
| `%LOCALAPPDATA%\ViceHook\installer.json` | The game folder you gave the installer |
| `%LOCALAPPDATA%\ViceHook\vicerpf\` | `vicerpf.exe`, for mods that change game files |
| `%LOCALAPPDATA%\ViceHook\save-backups\` | Since 0.31.0. [Copies of your saves](#copies-of-your-saves) |
| `%LOCALAPPDATA%\ViceHook\cache\` | Lists and pictures made from your own game files. You can delete it, and it's made again |
| `%TEMP%\ViceHook\` | Copies of your plugins while the game runs, so you can replace the real ones |

To open one of these, press the Windows key and R, paste the path and press Enter.

ViceHook doesn't put anything in the game's own folder.

## Copies of your saves

Since 0.31.0. ViceHook copies your saves once each time it starts, and keeps the last 10 copies. It only reads your launcher's save folder. It never changes anything in there.

- **What:** every save of the launcher you started, the autosave too. ViceHook knows the save folders of larp, GIMZZY's build, VODKA, VIctory, foxhound, darner and Kelvaroq. It doesn't know Nerr, or Bogdy's VIctory when it runs as `victory-amd.exe`, `victory-nvidia.exe` or `victory-intel.exe`. For those, [name the save folder](vicehook-ini.md#saves), or you get no copies.
- **When:** at the start, in the background. The game doesn't wait for it. A save you make later is in the next start's copy. If nothing changed since the last copy, there's no new one.
- **Where:** `%LOCALAPPDATA%\ViceHook\save-backups`. Each save folder on your PC has its own folder in there, with a name like `1a2b3c4d`. In it is one folder per copy, named by date and time, like `20261222-183005`. The file `backup.json` in a copy says which save folder it came from.
- **How many:** 10 for each save folder. After a new copy, ViceHook deletes the oldest ones over 10. If you rename a copy or put a file in it, ViceHook leaves that one alone for good.
- **Turn it off:** set `backup=0` under [`[saves]` in ViceHook.ini](vicehook-ini.md#saves).

ViceHook makes no copy in these cases, and `ViceHook.log` says why:

- It can't tell for sure where your saves are. For a launcher it doesn't know, [name the folder](vicehook-ini.md#saves).
- The save folder has a link in it.
- A save is only online. OneDrive does that.
- The saves are over 128 MB.
- The disk has less free space than three times their size.

If the game closes during the copy, a folder that ends in `.partial` stays behind. That's not a whole copy, and you can delete it.

These copies are on the same disk as your saves. So keep [a copy of your own](first-ten-minutes.md#1-copy-your-save) of a save you care about.

### Put a copy back

You do this by hand. A copy has all your saves as they were at that start, so they all go back together. Saves you made after it are then only in the `saves-old` folder from step 4.

1. Close the game and your launcher.
2. Open the copy you want in `%LOCALAPPDATA%\ViceHook\save-backups`. The date and time are in its name.
3. Open `backup.json` in it with Notepad. `source` is the save folder this copy came from. It has each `\` twice. Make sure it's the launcher you want: each save folder has its own copies.
4. Go to that save folder. It's named `saves`. Rename it to `saves-old`, or to another name if that one is taken. If there's no `saves` folder there, go on with step 5 and paste it there.
5. Copy the `saves` folder from the copy and paste it next to `saves-old`, not inside it. Copy it, don't move it.
6. Start the game and load your save.

Keep `saves-old` until you're sure you need nothing in it. ViceHook doesn't copy that folder.
