# ViceHook on Linux and Mac

How to install ViceHook when the game runs through Wine or Proton on Linux, or through WinMac on a Mac.

Get the same zip as on Windows: `ViceHook-<version>-windows-x64.zip` from [the release page](https://github.com/0x000NULL/vicehook/releases/latest). There's a script in it named `install.sh`.

## Linux

1. Start the game once with your launcher, so its folders are there. Then close it.
2. Unzip the release and open a terminal in that folder.
3. See which folders it finds. This changes nothing:

```text
sh install.sh --dry-run
```

4. If the list is right, install:

```text
sh install.sh
```

5. Start the game, wait until you can walk around and press **F4**.

It copies ViceHook, ViceMenu and the two script hosts (`ViceLua.asi` and `ViceLuau.asi`) into each `mods` folder. It doesn't ask which menu you want, you get ViceMenu. Since 0.31.0, it leaves ViceMenu out of a folder that has Kerosene. If both are on, it turns ViceMenu off (`ViceMenu.asi.off`).

### Where it looks

It goes through these Wine and Proton prefixes. A prefix is the folder that acts as the Windows drive:

- `$WINEPREFIX` and `~/.wine`
- Steam's Proton prefixes, also with the Steam Flatpak
- Lutris: `~/Games` and each game's own prefix
- Heroic and Bottles, also their Flatpaks
- umu

In each one it takes the `mods` folder of VIctory, darner and larp, and the one beside a `larp.exe` or `vodka.exe`. For VIctory and darner, their own folder (`AppData/Local/victory` or `AppData/Local/darner`) has to be there already, that's why you start the game once first. For larp and VODKA the `mods` folder itself has to be there. If it isn't, make an empty one and run the script again.

Since 0.31.0, it also looks in the prefixes that AmericasLauncher, VILauncher and larp keep in `~/.local/share`, and it finds [more launchers](launchers.md#more-launchers-that-load-mods). We only tested that on made-up folders, not on a real Linux PC. It doesn't read AmericasLauncher's `config.json`. So if you had it build VODKA in a folder you picked, name that VODKA's `mods` folder yourself.

### If it doesn't find yours

Name the prefix, or the `mods` folder itself:

```text
sh install.sh --prefix ~/my-prefix
sh install.sh --mods-folder ~/my-prefix/drive_c/larp/mods
```

### Update

Unzip the new release and run `sh install.sh` again. Your settings and your mods stay. A file that differs is copied to `ViceHook-backup` beside the mods folder first. That includes a `ViceHook.dll` that another mod put there, so check that folder if a mod stops working. A file you turned off (`.off` or `.disabled`) stays off.

### What it can't do

`install.sh` only copies those four files. For the rest:

- **Mods**: use **Mods > Install from a zip** in ViceMenu, or copy them by hand. [Add mods](add-mods.md) has both.
- **Uninstall**: delete `ViceHook.dll`, `ViceMenu.asi`, `ViceLua.asi` and `ViceLuau.asi` from the `mods` folder.
- **Kerosene as the menu**: copy its files by hand. To go back to ViceMenu, take `Kerosene.asi` out of the `mods` folder, and `Kerosene.asi.off` if it's there. If there's a `ViceMenu.asi.off`, take `.off` off its name. Then run `install.sh` again.
- **Mods that change game files**: the installer part for these is only in `install.bat`.

We test ViceHook in the game on Windows only. People who play on Linux sent some of the fixes. If the menu doesn't show, please [report it](report-a-bug.md) with `ViceHook.log`, your launcher, and if you use X11 or Wayland.

## Mac

There are two launchers for Macs with Apple Silicon: WinMac and [Florida Driving Sim](#florida-driving-sim).

### WinMac

This is a preview. We don't have a Mac, and these steps come from WinMac's own docs. One person tried it and the game froze on a black screen when the save loaded. 0.28.1 has a fix for that. One player has shown ViceMenu working on a Mac since then, but we haven't tested it ourselves. It opened with the controller there, and F4 on the keyboard did nothing. We don't know which ViceHook version that was.

[WinMac](https://github.com/sahib453/WinMac) runs the game on Macs with Apple Silicon.

1. Set up WinMac as its page says, and start the game once without mods.
2. Unzip the ViceHook release and open Terminal in that folder.
3. Run `sh install.sh --dry-run` to see what it found, then `sh install.sh`. It looks for WinMac in your home folder, `Downloads`, `Desktop` and `Applications`. If yours is somewhere else, name it:

```text
sh install.sh --winmac ~/games/WinMac
```

4. Start the game from WinMac's folder with mods turned on:

```text
WINMAC_MODS=1 ./tools/macos/play-main-mac.sh <the game's exe>
```

We haven't checked how to turn mods on when you start WinMac.app instead.

ViceHook is in the `mods` folder beside `winmac.exe`, under WinMac's `target` folder. `ViceHook.log` is there too. Its line with `WinMac` in it says if the menu can be drawn.

### If there's no menu in WinMac

It depends on how WinMac draws the game:

| WinMac setting | What you get |
|---|---|
| `WINMAC_GPU=metal`, the default | The menu only shows if your WinMac can draw it. The WinMac-flash fork can, WinMac itself can't yet. Without it mods still run, but you see no menu |
| `WINMAC_GPU=d3d12` | The menu is drawn like on Windows. If you don't see it, set [`in_frame=1`](vicehook-ini.md#overlay) in `ViceHook.ini` |

### Florida Driving Sim

We haven't tested this on a Mac. These steps come from Florida Driving Sim's own docs.

1. In the app, open **Mods**, then **Add mod**, and pick the ViceHook release zip. You don't need to unzip it.
2. Start the game. Mods only load on game version 1.0.2.1.

Florida Driving Sim draws the game with Metal, so ViceHook can't put its window or `in_frame=1` over it like on Windows. ViceHook gives its picture to Florida Driving Sim instead, which draws it over the game. Since 0.33.0. Older versions show no menu there.

If there's no menu, look in `ViceHook.log` for the lines that start with `Florida Driving Sim:`. They say if it took ViceHook's picture. If there are none, ViceHook didn't find Florida Driving Sim's calls for mods. Please send us the log.

Florida Driving Sim loads the plugins (`.asi` files) next to `ViceHook.dll` itself. So reloading a plugin with Insert probably doesn't work there. Restart the game instead.

If you try either one, please send a [compatibility report](report-a-bug.md#tell-us-it-works), also when it works.
