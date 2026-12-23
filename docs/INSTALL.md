# Installing ViceHook

## With install.bat

1. Run the game under your layer once. That's VIctory, darner, larp or VODKA.
2. Close the game. A ViceHook that's in use can't be replaced. The installer tells you if that's what happened.
3. Unzip `ViceHook-<version>-windows-x64.zip` from the [latest release](https://github.com/0x000NULL/vicehook/releases/latest)
   to a folder and double-click `install.bat`. It has been in the release since 0.7.0.
4. Start the game like normal and press F4.

The installer finds the mods folder for each layer on the PC. It copies `ViceHook.dll`, `ViceLua.asi` (Lua mods
without ViceMenu) and a menu there, over any older ViceHook. It keeps `ViceMenu.ini`, which holds your settings, and
every other mod. It skips layers that aren't installed. It lists the folders it changed.

Where it looks:

| Layer | Mods folder |
|---|---|
| VIctory and its forks | `%LOCALAPPDATA%\victory\mods` (made if missing) |
| darner | `%DARNER_HOME%\mods`, else `%LOCALAPPDATA%\darner\mods` |
| larp | `%LOCALAPPDATA%\larp\mods`, `%LARP_MODS_DIR%`, and the `mods` folders beside each `larp.exe` and beside its `bin` folder. Since 0.31.0, `%LARP_MODS_DIR%` is left out for larp-more-better and for a larp with its own launcher (`larp-launcher.exe`): they set it themselves |
| VODKA | `%LARP_MODS_DIR%`, `%LOCALAPPDATA%\VODKA\mods`, the extra mods folder set in VODKA's launcher, and the `mods` folder beside each `vodka.exe` |

It looks for `larp.exe` and `vodka.exe` on every fixed drive and in your user folder. It goes up to 5 folders deep,
which can take a minute. A copy with no `mods` folder next to it gets skipped and named. A backup is an example.

Since 0.31.0. It also finds the other runners in [Other layers](#other-layers), and the ones AmericasLauncher and
VILauncher put in `AppData`. If a runner it knows loads no mods, the installer tells you what to do.

larp and VODKA run the first `ViceHook.dll` they find in their folders. So out of one larp's or VODKA's folders, the
installer only updates the ones that already have ViceHook in them. A `ViceMenu.ini` counts too. A new copy in a
folder that loads earlier would run instead, and you'd be without your settings and mods. If none of the folders
have it yet, a new install goes to the first folder larp loads. For VODKA it goes next to `vodka.exe`.

### The menu

Since 0.15.0 the installer asks which menu you want: `Menu: Kerosene (default) / ViceMenu / none`. Enter picks
Kerosene, also one you had turned off. `-NoPrompt` picks it too, without asking, but leaves a Kerosene you turned off
as it is. If ViceMenu isn't on then either, it says that no menu is on. `install.bat -Menu Kerosene`, `-Menu ViceMenu`
or `-Menu None` picks for every folder.

- Kerosene is [ACDevkit's menu](https://github.com/ACDevkit/Kerosene). The installer takes its latest full release
  from GitHub and checks the zip against the release's `SHA256SUMS` file. Only `Kerosene.asi` and the `Kerosene`
  folder go into the mods folder. Kerosene's own `ViceHook.dll` and `xinput1_4.dll` never do.
- If Kerosene can't be downloaded or the check fails, the installer says so and keeps the menu you have. With no menu
  in the folder, it installs ViceMenu instead. With `-NoPrompt`, a ViceMenu you turned off stays off.
- Lua mods run with Kerosene too, through `ViceLua.asi`, but their pages only show in ViceMenu.
- A folder that already has `ViceMenu.asi` keeps ViceMenu on a plain update, so you don't lose your Lua mods.
  A folder with `Kerosene.asi` gets the latest Kerosene.
- `-Menu Kerosene` in a folder with ViceMenu turns ViceMenu off. It becomes `ViceMenu.asi.off`. `ViceMenu.ini` and
  your Lua mods stay. `-Menu ViceMenu` turns it back on, and turns Kerosene off (`Kerosene.asi.off`).
- Only one menu stays on. If both are on, a plain update keeps ViceMenu and turns Kerosene off. `-Menu None` leaves
  the menus you have as they are.
- On Linux and Mac, `install.sh` has no `-Menu`. It leaves ViceMenu out of a folder that has Kerosene, and turns
  ViceMenu off where both are on.
- `-Uninstall` removes the Kerosene files the installer put there. Files Kerosene saved there stay.

### Add a mod

Since 0.30.0. Drop the mod's zip on `install.bat` in Explorer. It takes the same zips as `-Mod`: a Lua mod, or a mod package
([PACKAGE.md](PACKAGE.md)). You can drop several at once. They are all checked first. If one is bad, none goes in, and it says why:

- **Not a zip, or only part of one:** download it again.
- **A folder:** drop the zip as you downloaded it, not the unzipped folder.
- **ViceHook itself:** unzip it and double-click the `install.bat` in there.
- **A zip with only a plugin (`.asi`):** if you trust who made it, unzip it and copy the file into the mods folder yourself.
- **A `.rar` or `.7z`:** look on the mod's page for a zip, or for its own install steps.

Install ViceHook first. A Lua mod needs `ViceLua.asi` or `ViceMenu.asi` in the folder to run.

### Options

Run these from a command prompt:

- `install.bat -DryRun` says what it would do and changes nothing
- `install.bat -ModsFolder D:\x\mods` adds a folder
- `install.bat -Mod my-mod.zip` installs a Lua mod or a mod package (`-Mod a.zip,b.zip` installs two), and
  `install.bat -RemoveMod <id>` removes a package ([PACKAGE.md](PACKAGE.md))
- `install.bat -ListMods` shows the mod list, and `install.bat -FromList <id>` installs a mod from it: the author's own
  release, checked against the size and SHA-256 the list approved ([PACKAGE.md](PACKAGE.md#from-the-mod-list))
- `-SearchRoot D:\Games` looks there instead
- `-Depth 7` looks deeper
- `install.bat -Replace` installs over the cases below that it normally leaves alone, and over a newer ViceHook
- `install.bat -Update` downloads the latest release from GitHub. It checks the zip's SHA-256 against the release's
  `.sha256` file first, and installs nothing when they differ. Since 0.12.0
- `install.bat -Doctor` checks each mods folder and says what's wrong: a missing or foreign `ViceHook.dll`, a
  `ViceMenu.asi` from another release, a second ViceHook, the loader in a mods folder, files turned off. It changes
  nothing. Since 0.12.0
- `install.bat -Toggle Kerosene.asi` turns that file off in each mods folder (it becomes `Kerosene.asi.off`, as
  VODKA's launcher does it), or back on. Since 0.12.0
- `install.bat -Uninstall` removes what the installer put in each folder (below). Since 0.12.0

Since 0.12.0 an install writes `ViceHook-installed.json` in each mods folder, with what it put there and each file's
SHA-256. When a file can't be copied after another one was, say the game still holds `ViceMenu.asi`, the files
already copied are put back as they were. So a folder never ends up with a new `ViceHook.dll` and an old
`ViceMenu.asi`.

### When there's already a ViceHook.dll

Since 0.9.1 the installer reads the `ViceHook.dll` that's already in a mods folder. It doesn't load it. It knows
each official release by its SHA-256.

- A newer ViceHook is kept, along with its `ViceMenu.asi`.
- A `ViceHook.dll` that another mod put there gets replaced. The installer names the mod. The one Kerosene ships is
  an example. It's a build of ACDevkit's fork. If that mod's installer or updater puts its copy back, ViceMenu tells
  you in game. Then you run `install.bat` again.
- A replaced file that isn't an official build gets copied to a `ViceHook-backup` folder first. That folder is next
  to the mods folder.
- Since 0.31.0. If a mods folder it installs to has an older `vicerpf_mods.dll` of ours, the installer replaces it with
  the one in the zip. It copies the old one to `ViceHook-backup` first. It keeps a build it doesn't know and tells you.
  It doesn't add one to a folder that has none. If an earlier run stopped halfway and left only
  `vicerpf_mods.dll.new`, it puts the zip's one in place. If the game is open, close it and run `install.bat` again.
- A file of Kerosene's that you changed, like a theme, gets copied to `ViceHook-backup` before the new one goes over it.
- You can uninstall after an install that stopped halfway. `install.bat -Uninstall` takes out what it had copied.
- A folder is left alone when its `ViceHook.dll` isn't ViceHook at all. That's another mod with the same file name.
- A folder is also left alone when Leonida Undead's `ZombieMode.asi` is next to another project's `ViceHook.dll`.
  ZombieMode needs that one, and ViceMenu can't run on it.
- A folder is left alone when its `ViceHook.dll` is VISE's own. VISE runs its plugins on it. When VISE is installed
  next to a layer's program, the installer says so and leaves its files alone. Only one ViceHook runs in a layer, so
  if VISE's plugins or ViceHook's stop loading, keep one of the two.
- A file that's turned off in VODKA's launcher stays off. While `ViceHook.dll` is off there, `ViceMenu.asi` doesn't
  get updated either.

## By hand

Copy `ViceHook.dll`, `ViceMenu.asi` and `ViceLua.asi` into the layer's mods folder. Copy any other `.asi` plugins
there too. For
VIctory that's `%LOCALAPPDATA%\victory\mods`. Make the `mods` folder if it isn't there. VIctory loads every DLL in
that folder when it starts. Then ViceHook loads the `.asi` files next to it.

## Uninstalling

Run `install.bat -Uninstall`. It removes the files listed in each folder's `ViceHook-installed.json`. A file that
changed since then is kept, and so are `ViceMenu.ini`, `ViceHook.ini` and `scripts\`. A folder installed before
0.12.0 has no list, so it removes the official builds it finds there.

Since 0.31.0: it also removes the listed files you turned off (`.off` or `.disabled`), even if you updated while they were off.
It removes the menu you had before too, if you switched with this version or a later one. After a switch with an older
version, delete the other menu's files by hand: `ViceMenu.asi.off`, or `Kerosene.asi` and the `Kerosene` folder.
The list stays while a changed file is kept. Delete that file and run `install.bat -Uninstall` again to finish.

If the list can't be read, nothing is removed and the list stays. Run `install.bat` to write a new one, then
`install.bat -Uninstall`. The new list only has the files of the menu you have now, so delete the other menu's files by hand.
It also removes nothing when every file the list names is outside the mods folder, and says so.

By hand: delete the two files. Leave `ViceHook.dll` if another mod in the folder still uses it.

ViceHook writes `ViceHook.log` in the same folder. Look there first if something doesn't work.
[Troubleshooting](TROUBLESHOOTING.md) lists common problems, the log line for each, and what to do.

## Verify your download

Every release zip has a `.sha256` file next to it. In PowerShell, `Get-FileHash ViceHook-X.Y.Z-windows-x64.zip` has to
print the same hash (`certutil -hashfile <zip> SHA256` works too). The release page also lists the SHA-256 of
`bin\ViceHook.dll` and `bin\ViceMenu.asi`.

Releases after 0.10.0 are built by GitHub Actions from the release's tag, and every file is attested. With the
[GitHub CLI](https://cli.github.com/) you can check that:

```
gh attestation verify ViceHook-X.Y.Z-windows-x64.zip -R 0x000NULL/vicehook
```

It passes only for a file that this repository's release workflow built. It also works on a `ViceHook.dll`, a
`ViceMenu.asi` or the loader's `xinput1_4.dll` alone, which helps when another mod ships them.

## Why does my antivirus complain

ViceHook does things that malware also does, so a scanner can flag it even when the file is the real one:

- It changes code in the running game. It hooks some of the game's functions and the key and pad reads
  (`GetAsyncKeyState`, XInput) so plugins and the menu get them.
- It loads other DLLs into the game: every `.asi` in the mods folder.
- Downloads older than 0.29.2 are not code-signed. Since 0.29.2, `ViceHook.dll`, the `.asi` files and the loader DLLs
  are, with Ethan Aldrich as the publisher. Right-click a file > Properties > Digital Signatures shows it.
- `install.bat` starts PowerShell with `-ExecutionPolicy Bypass`, because Windows blocks unsigned scripts otherwise, and
  `install.ps1` is not signed.

What to do:

1. Check the file first, as in [Verify your download](#verify-your-download). If the SHA-256 or the attestation
   doesn't match, delete it. That copy isn't mine.
2. If it matches, it is a false positive. Add an exclusion for that one file or the mods folder, not for the whole
   drive, and don't turn the antivirus off.
3. Please report it to your antivirus as a false positive. For Microsoft Defender that is
   <https://www.microsoft.com/wdsi/filesubmission>. Then open an issue here with the detection's name, so others
   can find it.

## Linux (Wine and Proton)

Since 0.12.0 the release zip has `install.sh` for Linux. It finds the Wine and Proton prefixes the layers run in and
installs into the mods folders there, by the same rules as install.bat.

1. Unzip the release.
2. Run `sh install.sh --dry-run` to see which folders it found.
3. Run `sh install.sh`.

It looks in `$WINEPREFIX`, `~/.wine`, Steam's Proton prefixes (also the Flatpak's), Lutris's (`~/Games` and each
game's `prefix` in `~/.config/lutris/games`), Heroic's, Bottles' and umu's. In each prefix it takes VIctory's,
darner's and larp's mods folders under `AppData/Local`, and the mods folder beside a `larp.exe` or `vodka.exe`.
Since 0.31.0. It also looks in the prefixes AmericasLauncher, VILauncher and larp keep in `~/.local/share`, and finds
the other runners in [Other layers](#other-layers). I only tested that on made-up folders, not on a real Linux setup.
It doesn't read AmericasLauncher's `config.json`. If you had it build VODKA in a folder of your own choice, name that
VODKA's `mods` folder with `--mods-folder`.
`--prefix <dir>` adds a prefix and `--mods-folder <dir>` adds a mods folder. A different `ViceHook.dll` is backed up
to `ViceHook-backup` first, and a file turned off (`.off` or `.disabled`) stays off. It only copies the two files:
mod packages and the other options need install.bat.

## Mac (WinMac, preview)

Untested on a Mac: we don't have one. This section is what should work, from WinMac's own docs. If you try it,
please open a **Compatibility report** issue with your `ViceHook.log`.

[WinMac](https://github.com/sahib453/WinMac) runs the game on Apple Silicon Macs under CrossOver Wine and Rosetta 2.
It loads mods from the `mods` folder beside its `winmac.exe` when `WINMAC_MODS=1` is set, and it already knows
ViceHook.

1. Set up WinMac as its README says and start the game once.
2. Unzip the ViceHook release and open Terminal in that folder.
3. Run `sh install.sh --dry-run` to see which folders it found, then `sh install.sh`. It looks for WinMac's folder in
   your home folder, `Downloads`, `Desktop` and `Applications`. If yours is somewhere else, add
   `--winmac <WinMac's folder>`. It copies the files into `mods` beside each `winmac.exe` under WinMac's `target`
   folder.
4. Start the game with `WINMAC_MODS=1` set, for example
   `WINMAC_MODS=1 ./tools/macos/play-main-mac.sh <the game's exe>` from WinMac's folder. We haven't checked how to
   set it when you start from WinMac.app.
5. `ViceHook.log` is in that `mods` folder. Its `WinMac` line says which GPU mode WinMac is in and how the overlay is
   drawn.

WinMac has two GPU modes, and the overlay depends on the mode:

- `WINMAC_GPU=metal`, WinMac's default: the game draws with Metal, so there's no D3D12 for the overlay. ViceHook
  draws through WinMac's overlay calls (`winmac_overlay_*`) when WinMac has them. The WinMac-flash fork has them;
  WinMac itself doesn't yet. Without them there's no overlay, but everything else works, and the log says so.
- `WINMAC_GPU=d3d12` (Apple's D3DMetal): the game draws through D3D12 as on Windows. The overlay uses its own
  window, or the game's frame with `[overlay] in_frame=1` in ViceHook.ini.

## Other layers

ViceHook works with the layers that load `.dll` mods. That's VIctory and its forks, darner, and most forks of larp.
You copy the same files into the layer's `mods` folder. Some layers load no mods, or only their own kind. The second
table has those. ViceHook finds the game by its debug record
(`game_scarlett_master.pdb`). It doesn't matter what the layer names the module. `ViceHook.log` says which module it
found. [COMPAT.md](COMPAT.md) has what was run under each layer, and when.

| Layer | Mods folder |
|---|---|
| VIctory and the forks of it that load mods | `%LOCALAPPDATA%\victory\mods` |
| darner | `%DARNER_HOME%\mods`, else `%LOCALAPPDATA%\darner\mods` |
| larp (LarpCity) | `<larp folder>\mods`, `<larp.exe folder>\mods` or `%LOCALAPPDATA%\larp\mods` |
| GIMZZY's larp build | `<larp folder>\mods` or `<larp.exe folder>\mods`, with the ViceHook loader beside `larp.exe`: this build has no mods loader of its own |
| Nerr (a build of larp) | the same as larp, but only while Nerr's **Load local DLL and ASI mods** is on (`LARP_LOAD_MODS=1`, off by default; its Mods page turns it on while an ASI or DLL mod is ticked) |
| VODKA (a fork of larp) | `<vodka.exe folder>\mods`, or the folder in `LARP_MODS_DIR` |
| VODKA built by AmericasLauncher | `%LOCALAPPDATA%\AmericasLauncher\sources\vodka\target\release\mods` |
| larp-more-better | `<larp folder>\mods`, `<larp.exe folder>\mods` or `%LOCALAPPDATA%\larp\mods`. AmericasLauncher installs it in `%LOCALAPPDATA%\larp-more-better` |
| larp (LarpCity) from AmericasLauncher | `%LOCALAPPDATA%\CNF-Larp-Community\mods` |
| ReVIctory | `<game folder>\mods`, then `%LOCALAPPDATA%\revictory\mods`. Set `VICTORY_MODS=1` under **Launch Overrides** in its launcher, or it loads none |
| A build from VILauncher | the `mods` folder of the layer it built, in VILauncher's `target` folder. A VIctory it built loads `%LOCALAPPDATA%\victory\mods` instead |

Since 0.31.0, the installer finds the last five by itself.

If AmericasLauncher built your VODKA, the files go in `mods`. They don't go in `release` or in `release\deps`. Make
the `mods` folder if it isn't there. AmericasLauncher 3.5.4 and later also has VODKA load
`%LOCALAPPDATA%\vodka\mods` first. If ViceHook is in there too, that's the one that runs, so the installer updates
both. This is from the source of VODKA and AmericasLauncher. I haven't run that build in the game.

For these I haven't seen the code that loads mods. The folder is the one AmericasLauncher uses, or for Bogdy's, the
one its files come in. The installer only uses it if it's already there:

| Layer | Mods folder |
|---|---|
| Vodka-RDNA | `%APPDATA%\app.vglalala.vodka-rdna\mods` |
| Kovak | `%APPDATA%\app.kovak\mods` |
| Larp-AMD | `%LOCALAPPDATA%\CNF-Larp-AMD\mods` |
| MiniXS | `%LOCALAPPDATA%\minixs\mods` |
| Bogdy's VIctory | `mods` beside its `victory-amd.exe`, `victory-nvidia.exe` or `victory-intel.exe`. It comes with its own `ViceHook.dll`. When the installer replaces it, the old one is kept in `ViceHook-backup` |

These don't load ViceHook from a `mods` folder by themselves. The installer tells you which one it found and what to do.
The first two are named `larp.exe`, like any larp. If you make a `mods` folder beside one, the installer puts ViceHook in
it. It puts nothing new in the others:

| Layer | What to do |
|---|---|
| The original CNF-Larp | It loads no mods. Make a `mods` folder and put the ViceHook loader beside `larp.exe`. I haven't tested that |
| GIMZZY's larp build | It loads no mods. Put the ViceHook loader beside `larp.exe` and make a `mods` folder |
| Vesper | It has no mod loader. ViceHook isn't tested there |
| Kelvaroq | Open its **Mods** page, choose **Add a script hook** and pick `ViceHookKelvaroq.dll` from the loader zip |
| Keystone | It only loads mods with a `mod.json`. A `mods` folder with `.keystone` in it is Keystone's. If ViceHook is already in it, the installer updates or removes it there |
| Leonida | It only loads mods with a `mod.json` |
| PengVIn (Linux) | It only loads Linux mods (`.so`) |

I don't know if LARPSLOP loads mods. Its source wasn't found.

The optional ViceHook loader (`xinput1_4.dll`, a zip of its own on the release page) is only for a layer with no
mods loader of its own. Today that's GIMZZY's larp build. [loader/LOADER.md](../loader/LOADER.md) says how to place
it and how to remove it.

larp loads every `.dll` and `.asi` in its mods folders itself. But it leaves the `.asi` files next to
`ViceHook.dll` for ViceHook, so they only load once. Builds of larp from before that change load them twice.

Some layers load `SDL3.dll` and read their controllers through it. That's Nerr and the larp builds that ship
`bin\SDL3.dll`, 57b0877 for example. Since 0.6.0 ViceHook reads the pads those layers read, from the layer's own
reads. That includes PlayStation pads. So pad buttons reach ViceMenu and plugins. The menu also keeps the d-pad, A
and B from the game, the same way it does with Xbox pads. This came from ACDevkit's PR #6. They tested it with a
DualSense under larp 57b0877. I tested larp dd35cab, which doesn't load `SDL3.dll`. It uses the system's XInput, and
ViceHook reads that anyway.

ViceHook also reads PlayStation pads itself, straight from Windows. It does that under every layer. It's there for the
larp builds without `SDL3.dll`, which read these pads the same way. It takes a DualSense, a DualSense Edge and a
DualShock 4, over USB or Bluetooth. Since 0.31.0 that includes a DualShock 4 over Bluetooth. That part was tested with
made-up reports. No real pad has tried it yet. After you plug a pad in again, or change from USB to Bluetooth, ViceHook
finds it within a few seconds. `ViceHook.log` has an `input: PlayStation pad` line when it starts and stops reading one.
These pads' buttons reach the menu and the game at the same time.

If you use DS4Windows, make sure it hides the real pad. If it doesn't, ViceHook reads the real pad and the virtual Xbox
pad together. Then one press can count as two buttons if you remapped them, and key hints show PlayStation shapes.

VODKA loads mods the same way larp does. It leaves the `.asi` files next to `ViceHook.dll` for ViceHook. It ships
`SDL3.dll`, and ViceHook reads its pads. ViceMenu's self-test passed in full under VODKA v0.5.5 (8c65543) on
2026-12-11. That included the waypoint teleport. It was ViceHook 0.6.0 on build 1.0.2.1 with an NVIDIA RTX 3090 Ti.

Under darner, the Gamepad input mode's Sony fallback and DualSense (Native) read the controller directly. They don't
go through XInput. So ViceMenu's input blocking doesn't work on that controller there. Its buttons should reach
ViceMenu through ViceHook's own reading, unless darner holds the pad alone. The keyboard works. darner uses F1 for its
own settings menu.

## ViceHook.ini

`ViceHook.ini` next to `ViceHook.dll` is optional. It was added in 0.9.1. It moves ViceHook's own two keys and
sets a few options, like the timing log, the update check and the overlay:

```ini
; ViceHook.ini, beside ViceHook.dll
[keys]
console_key=F12
reload_key=Insert
safe_key=F8
[safe]
mode=0
[debug]
perf_log=1
[overlay]
in_frame=1
[updates]
check=1
```

`console_key` opens the native console. Without that line it's the key left of 1. `reload_key` reloads the plugins.
Without that line it's `Insert`. `safe_key` and `mode` are
for [safe mode](#safe-mode) (since next).

Since 0.31.0, the key left of 1 is right on most keyboards: `` ` `` on a US one, `²` on a French one and `^` on a German
one. Before, a French or German keyboard had the console on `ù` or `ö`. A `console_key` line works as it did, so
`` console_key=` `` is still `ù` on a French keyboard. Take the line out to get the key left of 1. A keyboard with a digit
there, like a Hungarian one, or a key that switches the input method, like a Japanese one, keeps the old key. If the
key left of 1 opens the console and types a character, like `\` on an Italian keyboard, it types it once the console's
line has text. `` ` `` never types there, it always closes the console, and so does `Esc`. A hotkey or a plugin that
already uses that key stops getting it.

A key can be a name like `` ` ``, `Insert`, `Home`, `Page Up`, `F12`, `Num 5` or `Num *`. It can be a virtual-key
code like `0x2D`. It can be `none` (or `0`) for no key. It can't be a mouse or pad button.

Pick keys you never type. The console key and the reload key are taken away from the console and from every plugin. Also, every press of the
reload key reloads every plugin. If ViceHook doesn't know a key, it keeps the default and says so in `ViceHook.log`.
If those two are the same key, the console keeps it.

A comment is a whole line that starts with `;`. Save the file as plain text. Windows PowerShell's `-Encoding UTF8`
writes a UTF-8 BOM. Windows reads that BOM as part of the first line. That hides the section on that line unless a
comment line comes first, like in the example. `ViceHook.log` warns about a BOM.

`check=1` turns the update check on and `check=0` turns it off; with no line, a menu asks you. See Update check in
docs/PLUGINS.md for what it sends (one request to GitHub's releases API, nothing else).

`perf_log=1` writes the game thread's timings to `ViceHook.log` every 10 s. It covers keys and pads, plugins, and
the end of the frame. Since next, the line ends with how often ViceHook called Windows' `VirtualQuery` in that time:

```text
...; VirtualQuery 8 calls, in 2 frames, most 5 in one
```

That call looks up a piece of memory and can hold up the game. A few calls now and then are normal. Some things make a
few each time a mod uses them: animated scenes, a spawn or a give that waits, and `worldGetAll` and `worldGetNear`
when part of a pool can't be read. The mission events can make many at once, one for each part of the game's script
memory they search. If nearly every frame has calls and no mod does any of those, open an issue with that log. The
count is for all of ViceHook's threads.

`in_frame=1` draws the overlay (ViceMenu and every plugin's drawing) into the game's own picture, before it goes to
the screen, instead of in a window of its own over the game. So a game capture in OBS or a recording app shows the
menu. It is off by default. It needs the game's frames to go through `dxgi.dll`'s swap chain: when none is seen for
2 s, the overlay goes back to its window. HDR pictures (a 16-bit back buffer) show it too dark.

`[ui] hide_cursor=1` hides the mouse cursor over the game once the mouse has been still over it for 3 s, so it doesn't sit in the middle of the picture while you play on a pad. It comes back as soon as you move the
mouse. It stays shown while a plugin uses the mouse pointer (ViceMenu's). It is off by default. The console's `cursor`
line says what it is doing.

`[ui] skip_intro=1` gets the game past its start-up screen by itself. The screen that waits for a press is the dark
one with "ACCOUNT PICKER" and "PLAYER" at the bottom; after it, the loading pictures run into the game on their own.
ViceHook presses A on the first pad every 2 s from when it starts until the game's scripts run, then stops for good.
The presses go into the game's own pad reads, so it works with the window in the background. It never presses Y,
which opens the account picker. It is off by default. `ViceHook.log` says how many presses it took.

`[natives] file_bytes=0` turns off one step of how ViceHook finds the game's natives. When another program has
written a jump over a native's first bytes, ViceHook matches that native on the game file's own bytes instead
(added in 0.25.0). It is on by default. Turn it off only if ViceHook crashes at startup and `ViceHook.log` stops
before "natives bound". Natives that another program patched are then not found. Since 0.31.0, the tick then
also goes on the first bytes of `PLAYER_PED_ID`, where another mod can clash with it.

`[debug] tick_entry=1` puts the tick, which every plugin runs on, on the first bytes of `PLAYER_PED_ID`, as older
versions did. Since 0.31.0, it comes from a call inside that function. Add this line only if plugins stop running after
an update. Another mod that checks or hooks those bytes can then clash with ViceHook. The `tick on PLAYER_PED_ID` line
in `ViceHook.log` says which way is in use and why. With `perf_log=1`, the `script ticks` line counts the ticks from
each place.

`[textures] storage_hook=0` leaves the game's storage alone. ViceHook hooks the storage's file opens at startup
(added in 0.25.0), and its reads once a plugin swaps a texture. With this line neither happens, and texture swaps
(`textureReplace`, `textureSwapAdd`) do nothing and say so in `ViceHook.log`. It is on by default.

`[phone] read=0` keeps ViceHook from reading the phone's home screen. It only starts reading when a plugin asks
(`phoneHomeApps`, `phoneHomeStatus`, `phoneFocusedApp`; added in 0.26.0), and `ViceHook.log` then says "phone:
reading the home screen". With this line those give nothing back. Plugins' own phone apps (`phoneAppAdd`) still work.

`[phone] tiles=0` keeps plugins and Lua mods from adding tiles to the phone's home screen (`phoneAppAdd`,
`vh.phone_app_add`). Reading the home screen still works, and `read=0` does not stop tiles. (Since next.)

`[text] labels=0` keeps ViceHook from changing the game's texts. Plugins and Lua mods then can't set one (`textLabelSet`,
`vh.text_label`), and ViceHook doesn't hook the game's text lookup. The text of the rows and pages plugins add to the pause menu,
of their tabs and rows in Settings, and the names of added radio stations go through the same hook, so those are missing too.
(Since next.)

ViceHook reads `tiles` and `labels` when a plugin first uses them, and again after each plugin reload. `ViceHook.log` says
when one is off. A tile that is already on the phone stays there until the plugins reload. A text hook that is already in stays
in until the game restarts, but it changes no text. A pause menu row that a plugin added without a function stays through a plugin
reload, so after `labels=0` and back to `1` it has no text until the game restarts.

`[saves] backup=0` turns off the copy ViceHook makes of your saves at startup. `folder=` in the same part names the
runner's data folder, for a runner ViceHook doesn't know. See [Copies of your saves](#copies-of-your-saves). (Since 0.31.0.)

`[input] pad_holds=0` gives the game your whole pad, whatever plugins ask. Since 0.31.0, a plugin can keep some buttons or
sticks from the game while it uses them itself (`holdGamePad`). `ViceHook.log` says which plugin keeps what, and so
does `pad HOLDS` in the console. START always reaches the game.

ViceHook reads the file at startup. A plugin can move a key while the game is running with `setHookKey`. The new key
gets written into the file. The 0 key is written as `0x30`. Kerosene's Settings > Hotkeys > Reload Plugins does
this, because OptiScaler's overlay is on Insert too. Kerosene's own ViceHook build reads the same file, so keys you
set there carry over.

### Safe mode

Since next you can hold F8 while the game starts, and no plugin and no Lua mod is loaded for that start. ViceMenu is a
plugin, so it is off too. ViceHook and its console stay on.

- `safe_key` under `[keys]` picks another key, or `none` for no key. The key counts in whichever window is in front,
  because the game has no window yet when ViceHook looks. If F8 is a key of another program you use while the game
  starts, pick another one.
- `mode=1` under `[safe]` starts every time in safe mode, until you set it to 0. `mods safe on` and `mods safe off` in
  the console write that line for you.

No mod file is changed. ViceHook can't stop a plugin that another ASI loader has loaded. It tells you which one, and
`ViceHook.log` names it. Safe mode doesn't turn off vicerpf's file mods in `mods\rpf` either.

### Find the mod behind a problem

Since next the console can find it for you:

1. Open the console and type `culprit start`. If the game doesn't get that far with your mods on, hold F8 while it
   starts, then type it there.
2. Close the game and start it again, without F8. Each start leaves out about half of the mods that could be at fault,
   plugins and Lua mods alike.
3. Look for the problem. Type `culprit bad` if it happened or `culprit good` if it didn't.
4. Do steps 2 and 3 again until it names a mod.

A crash that ViceHook writes a crash report for counts as bad by itself. If the game hangs, or closes with no crash
report, ViceHook can't count it and the next start runs the same mods again. Hold F8 while the game starts, type
`culprit bad`, then start the game again without F8. If safe mode is on in `ViceHook.ini`, type `mods safe off` first.

One crash or hang can be chance. If that is all that points at the last mod, ViceHook runs that mod once more before it
names it. If that start goes well, the search ends and names no mod.

At the end ViceHook names the mod and sets it aside. Every other mod is back on. Turn the mod on again on ViceMenu's
Mods page, or with `mods on Name.asi`. `culprit` alone says how far it is, and `culprit stop` ends it.

- A half that was off in a bad start stays off until the end, and so does a mod you add during the search.
- Leave the mods it looks through in place. If you remove one or switch it off, the search stops and names that mod. It
  also stops if ViceHook sets one of them aside after a crash or a fault. Type `culprit start` again if the problem is
  still there.
- When two mods cause the problem on their own, it names one of them. Type `culprit start` again for the other one.
- When two mods only fail together, it names one of the two.
- It can't leave out ViceMenu, a plugin that another ASI loader has loaded, or vicerpf's file mods.
- The search is kept in `ViceHook-culprit.txt` in the mods folder.

### A pad combo as a key

Some VISE plugins read the keyboard themselves, like Modmee's F5 editor. A pad player can't press that key. The
`[padkeys]` section makes a pad combo read as a key to those plugins. Since 0.29.2.

```ini
[padkeys]
F5=LB+RB+Y
```

The buttons are A, B, X, Y, START, BACK, LB, RB, UP, DOWN, LEFT, RIGHT, LT and RT, joined with `+`. The key reads as
down for a VISE plugin's code while the whole combo is held. The game and every other plugin don't see it. There
are 8 lines at most, and none by default. The combo still does what its buttons do in the game, so pick one the game
ignores. The `key` line on the pipe and in the console now reaches those plugins the same way. A bad line is ignored
and `ViceHook.log` says why.

### Keys for testing only

These lines in `ViceHook.ini` are for ViceHook's own tests. Do not use them for normal play. The four drills write a
`TEST DRILL ON` warning to `ViceHook.log`. The two probes write what they see.

| Line | What it does | Since |
|---|---|---|
| `[debug]` `detour_drill=1` | Puts a jump over the first bytes of four of the game's natives (`GET_GAME_TIMER`, `GET_FRAME_COUNT`, `GET_FRAME_TIME`, `GET_ID_OF_THIS_THREAD`), as another mod can. It checks that ViceHook still finds and runs them. It stays on for the whole run. | 0.25.0 |
| `[debug]` `tick_drill=1` | Leaves the `PLAYER_PED_ID` tick off, so only the fallback tick starts the plugins. It checks that fallback. | after 0.28.1 |
| `[debug]` `tick_call_drill=1` | Puts a counting jump on the first bytes of `PLAYER_PED_ID` before ViceHook starts, as another mod's hook. It checks that the tick runs beside it. It stays on until the test takes it off. | next |
| `[debug]` `pool_bulk_fail=1` | Makes the quick check of an entity pool's memory in `worldGetAll` and `worldGetNear` fail on purpose, so the slower check, with `VirtualQuery`, runs. | 0.26.0 |
| `[debug]` `pause_probe=1` | Hooks the pause menu's list from the start and logs what the parser and the list hold. It helps when a plugin's pause row does not show. | 0.28.1 |
| `[debug]` `pad_probe=1` | Logs, at most every 250 ms and 60 times, when the pad the game reads shows A down and no ViceHook press holds it. It looks for stray accepts in the pause menu. | 0.28.1 |
| `[updates]` `fixtures=0` | With a `ViceHookTest` plugin loaded, the update check answers from files. `0` makes that one run ask GitHub for real. The default is `1`. It does nothing without that plugin. | 0.21.0 |

## Copies of your saves

Since 0.31.0. ViceHook copies your saves once each time it starts, and keeps the last 10 copies. Making a copy only reads
the runner's save folder. ViceHook changes that folder only when you ask it to put a copy back.

- **What:** every save of the runner you started, the autosave too. ViceHook knows the folders of larp, GIMZZY's
  build, VODKA, VIctory, foxhound, Darner and Kelvaroq.
- **When:** at startup, in the background. The game doesn't wait for it. Saves you make later in that session are in
  the next start's copy. When nothing changed since the last copy, it makes no new one.
- **Where:** `%LOCALAPPDATA%\ViceHook\save-backups`. Each save folder on the PC has its own folder in there, with a name
  like `1a2b3c4d`. In it is one folder per copy, named by date and time, like `20261222-183005`. The `backup.json` in a
  copy says which save folder it came from, at `source`.
- **How many:** 10 for each save folder. After a new copy, ViceHook deletes the oldest ones over 10. It only deletes a
  copy that is just as it made it. If you rename a copy, or put a file in it, ViceHook leaves it alone for good.
  The copies it makes when you put one back are counted apart. It keeps the last 3 of those.
- **Off:** put this in `ViceHook.ini`:

```ini
[saves]
backup=0
```

That only stops the copy at startup. **Back up now** in ViceMenu and `saves backup` in the
console still make one. A copy you asked to put back still
goes in at the next start, and ViceHook still keeps the saves it replaces.

`ViceHook.log` has a line that starts with `save backup: complete`, with the number of saves, the size, the time it took
and the save folder. If ViceHook can't tell for sure where the saves are, it makes no copy and says why in one line. For
a runner it doesn't know, name the runner's data folder, the one with `7952987A` in it, as a full path:

```ini
[saves]
folder=D:\my runner\data
```

ViceHook makes no copy when the save folder has a link in it, when a save is only online (OneDrive does that), when the
saves are over 128 MB, or when the disk has less free space than three times their size. If the game closes during the
copy, a folder that ends in `.partial` stays behind. It is not a whole copy, and you can delete it.

### Put a copy back

In ViceMenu:

1. Open Main → Mods → Save backups. It lists the copies, the newest first.
2. Choose one, and answer **Yes, put them back**. ViceHook checks every file in it and puts a copy of it next to your saves.
   **Cancel the restore** takes it back.
3. Close the game and start it again with the same runner. The copy goes in before the runner reads your saves. A notice then
   says if it worked, or why not.

In the console:

1. Open the console (the key left of 1) and type `saves`. It lists the copies with a number, the newest first.
2. Type `saves restore 2` for the second one. ViceHook checks every file in it and puts a copy of it next to your saves.
   Type `saves` again to see that it is queued. `saves cancel` takes it back.
3. Close the game and start it again with the same runner. The copy goes in before the runner reads your saves.

It puts back every save in that copy, not one slot. The saves you had are kept as a copy that says `before a restore`. To undo
it, restore that one the same way. Saves you make after step 2 are in that copy too.

ViceHook doesn't touch the `storage` folder next to your saves.

If the copy can't go in, your saves stay as they are and `ViceHook.log` says why, in a line with `saves:`.

The restore stays queued and waits for the next start when:

- Your saves have a file written more than a day after you queued the copy, or the PC's clock was set back since then. You may
  have played on without the copy, so ViceHook asks again. `saves` and `ViceHook.log` say which copy it is and when you queued
  it. On the Save backups page choose **Put the chosen backup back** or **Cancel the restore**. In the console, type
  `saves restore` and the copy's name, as that line gives it, to put that copy in at the next start, or `saves cancel` to drop it. If it isn't in
  the list any more, the queued one is the last of it, and `saves cancel` deletes that too.
- Another runner is open, also one with its own save folder. Close every other game before you start.
- You start a runner with a different save folder.
- The drive with your saves isn't connected.
- The runner is Darner or GIMZZY's build, or ViceHook is in a `loader` folder. It doesn't run there. Use the steps by hand.

ViceHook drops the restore, and you can queue it again, when:

- A save in the save folder is half written. That is a folder with a name that ends in `.new` or `.gone`, left by a game that
  stopped while it saved. `ViceHook.log` names it when you queue the restore.
- A file in the save folder isn't part of a save, or a folder there is a link.
- A program keeps a save file open for more than two seconds.
- A file in the queued copy is gone or has another size. The start checks names and sizes, not what is in the files. Every
  file was checked in full when you queued it.

Three limits:

- ViceHook knows the other runners by the name of their program. It doesn't see a runner under another name that has no
  ViceHook or an older one. Two games on the same saves can damage them, so close the other one first.
- The restore is tested in the game on larp only.
- Nerr's build has the same program name as larp, `larp.exe`. ViceHook can't tell them apart, so it runs there too.

If `ViceHook.log` says your saves are in a `vicehook-before-` folder and can't be put back, close the game without saving.
When the line names another game, close that one too. Then start it again, and ViceHook tries once more. You can also
rename that folder to `saves` yourself. If you did save a new game, that one stays in place and your older saves become a
copy that says `before a restore`. Restore that copy to get them back.

By hand, when the game doesn't start:

1. Close the game and the runner.
2. Find `save backup: complete` in `ViceHook.log`. The folder after `from` is your save folder. It ends in
   `7952987A\saves`.
3. Look in `7952987A` for a folder that starts with `vicehook-before-`. Those are your saves from before a restore that
   stopped halfway. If there is no `saves` folder next to it, rename it to `saves`. If those are the saves you want, do step 4
   and then start the game. If there is a `saves` folder too, leave the
   `vicehook-before-` folder there.
4. If a restore is still queued, delete `ViceHook-restore.json` in the mods folder. Otherwise it goes in at the next start,
   in place of what you put there.
5. Rename that `saves` folder to `saves-old`. Then you still have it if something goes wrong.
6. Open the copy you want in `%LOCALAPPDATA%\ViceHook\save-backups`. Copy the `saves` folder in it to where the old one
   was, inside `7952987A`. Copy it, don't move it.
7. Start the game and load your save. When it's right, you can delete `saves-old`.
