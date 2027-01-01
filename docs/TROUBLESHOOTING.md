# Troubleshooting

Open `ViceHook.log` in your mods folder first. If there is no new log, nothing loaded ViceHook. Usually it's in the
wrong folder, or mods are off in the launcher. Not installed yet? Start with [Install ViceHook](wiki/install.md).

Find what you see in the list, then look for the quoted line in `ViceHook.log`. The log is in the mods folder, beside
`ViceHook.dll`. It starts over each time the game starts, so copy it before you launch again. `...` in a quoted line
stands for a part that changes, like a file name or a number.

- [ViceHook stays off](#vicehook-stays-off)
- [The menu doesn't open](#the-menu-doesnt-open)
- [A mod doesn't load](#a-mod-doesnt-load)
- [Another mod says "VirtualProtect failed"](#another-mod-says-virtualprotect-failed)
- [Stutter or low FPS](#stutter-or-low-fps)
- [The game crashes at boot](#the-game-crashes-at-boot)
- [The game crashes about a minute in, with VISE](#the-game-crashes-about-a-minute-in-with-vise)
- [Black screen when the save loads (Wine, WinMac)](#black-screen-when-the-save-loads-wine-winmac)
- [Antivirus deletes or flags a file](#antivirus-deletes-or-flags-a-file)
- [The camera is stuck in third person](#the-camera-is-stuck-in-third-person)
- [Your model changes back when the game saves](#your-model-changes-back-when-the-game-saves)
- [F5 opens an SDK panel](#f5-opens-an-sdk-panel)
- [What to attach to a bug report](#what-to-attach-to-a-bug-report)

Update first. The first line of the log has your version, and the newest one is on the
[releases page](https://github.com/0x000NULL/vicehook/releases). `install.bat -Update` gets it for you, and
`install.bat -Doctor` checks your mods folder and changes nothing.

Fixes for ViceHook only come from that releases page. Don't run a command or a file that somebody posts in a comment,
even if it says it's the fix.

Some steps below change `ViceHook.ini`. That is a plain text file of settings beside `ViceHook.dll`. If you don't have
one, make it in Notepad, and check that it isn't saved as `ViceHook.ini.txt`. A setting goes under its section name, like
this:

```
[debug]
perf_log=1
```

ViceHook reads the file when the game starts, so restart the game after a change.

## ViceHook stays off

If there is no new `ViceHook.log` at all, nothing loaded `ViceHook.dll`. Check that it's in the right folder for your
layer (the program you start the game with): [Other layers](INSTALL.md#other-layers) has the list. Two layers need one
more thing:

- Nerr: turn on **Load local DLL and ASI mods**.
- GIMZZY's larp build: put the ViceHook loader, `xinput1_4.dll`, beside `larp.exe`. It writes
  `ViceHookLoader.log` in the mods folder. `could not load ... (error ...)` there means Windows refused a file.

If there is a log, a good start ends with a line like this:

```
ready: console key ..., plugin reload key ... (ViceHook.ini [keys] console_key, reload_key)
```

If that isn't there, look for one of these.

`A second ViceHook (..., ...) is loaded and stays off: remove it` or
`... (ViceHook ...) loaded first, so plugins use it, and ... stays off: remove or move the first`

There are two copies of ViceHook, and only one runs. Another mod may have brought its own. You can get one of these even
if the log also has the `ready:` line. Do what the line says, but move the file to another folder instead of deleting
it. Two mods need the ViceHook they came with:

- Leonida Undead: if `ZombieMode.asi` is beside a copy, keep that copy. If your Leonida Undead already runs on the newest
  ViceHook, the installer updates that copy for you.
- VISE comes with its own `ViceHook.dll`. Leave that file where it is. The two can be there together, but only the one
  that loads first runs. See [ViceHook and VISE together](wiki/vise-together.md).

The copy that stays off has a log of its own, named after its file, or `ViceHook.dll.log`. That one says
`this copy (...) stays off: plugins use only the first ViceHook loaded as ViceHook.dll (...)`. The file in the last
brackets is the one that runs.

`VISE's ViceHook.dll (...) loaded first, so ... stays off` and
`Mods in ... that didn't start: .... To try them on VISE, put them in ...`

Since 0.37.0. VISE's copy runs, so ViceHook didn't start the mods in your mods folder. Leave VISE's file where it is. To try a
mod on VISE, move its `.asi` file to the folder the line names. VISE's copy doesn't have every function ViceHook has, so
some mods won't work there. A message on screen says it once per start too, about 15 seconds after VISE starts its scripts.
VISE draws that message, and it doesn't always do that while frame generation is there. The log always has the lines.
`vise_message=0` under `[ui]` in `ViceHook.ini` turns the message off.

`VISE's ViceHook.dll (...) is loaded too. This one loaded first and keeps running`

Since 0.37.0. The mods in your mods folder run on ViceHook. The ViceHook mods in VISE's `plugins` folder are left to VISE then,
and they may not start. `install.bat -Doctor` names them. Move those to your mods folder.

`... not found (VISE is here and may have changed it)`,
`... not found (a jump is there now, VISE is here and may have put it there)` and
`... not found (a jump is there now, another mod may have put it there)`

Since 0.37.0. ViceHook looks for places in the game's code when it starts, and VISE changes some of the same places. The
feature that needs that place stays off while both run. In our test on larp that was a mod's own rows in the pause menu and
its alert pages. The rest of ViceHook works. The end of the line says which feature is off. A jump means another mod sends
the game to its own code there. If you don't have VISE, take your mods out one at a time to find the one that does it.

`plugin ... in VISE's plugins folder not loaded: ...`

Since 0.37.0. ViceHook also loads the ViceHook mods in VISE's `plugins` folder, but not one that runs already. The rest of the line says
which file is used instead, that you turned the mod off in your mods folder, or that the file is left to VISE. For a
ScriptHook VI plugin it says to move the file to your mods folder.
`VISE runs it already` means VISE loaded that mod itself. That's normal, and you don't have to do anything.

`plugin ... in the mods folder not loaded: VISE runs one with the same name already` means VISE started its own first. The
line names that file. Keep only the one you want. There is [more about that folder](wiki/add-mods.md#mods-in-vises-plugins-folder).

`plugin ... needs a game restart to reload: something still uses it, so it stays in memory`

Since 0.37.0. You reloaded the plugins, and a mod in VISE's `plugins` folder is still in use, for example
because VISE loaded it too. Its scripts stopped. Restart the game to run it again.

`... is another program named ViceHook.dll, not ViceHook: plugins can't load under it. Move that file out of the way`

This one is only in the log of the copy that stays off. Move the file it names to another folder, then run the installer
again.

`no game image (...) after 10 minutes: ViceHook stays off`

ViceHook couldn't find the game in the program that loaded it. Check that your layer is one of the
[layers it works with](INSTALL.md#other-layers).

`anti-cheat ... in the process: ViceHook stays off (offline story mode only)`

ViceHook only runs in offline story mode. There is no setting to change that.

`out of memory while looking for the game's natives: ViceHook stays off`

Windows had no memory left when the game started. Close other programs or make the page file bigger, then start the game
again.

`PLAYER_PED_ID, GET_FRAME_COUNT or GET_ID_OF_THIS_THREAD missing after 30 s: ViceHook stays off`

ViceHook couldn't find three of the game's functions that it can't work without. Either it doesn't know your game build,
or another mod changed those functions first.

1. If you have `file_bytes=0` in `ViceHook.ini`, take it out. It can cause this.
2. Update ViceHook.
3. Try once with only `ViceHook.dll` and your menu in the mods folder. Mods can also load from the folder your layer's
   program is in, so look there too.
4. If it still says that, open an issue with the log.

`MinHook did not start (...): ViceHook stays off` or `hooking the tick failed (...): ViceHook stays off`

ViceHook couldn't put its hook in. A hook is a small change to one of the game's functions, so that ViceHook's code runs
too. Another mod may have changed the same function. Try step 3 above, then open an issue with the log.

## The menu doesn't open

The installer asks which menu you want, and Enter picks Kerosene. So look for the one you have:
`plugin Kerosene.asi loaded` or `plugin ViceMenu.asi loaded`. If neither is there, run `install.bat -Menu Kerosene` or
`install.bat -Menu ViceMenu`.

Keep only one menu on. `-Menu Kerosene` turns Kerosene on and ViceMenu off. `-Menu ViceMenu` does the opposite. The one
that is off stays in the mods folder as `Kerosene.asi.off` or `ViceMenu.asi.off`.

If you turned Kerosene off yourself, an install with `-NoPrompt` leaves it off. It then says that no menu is on.

Some steps on this page use ViceMenu's own pages, like Mods, Time per frame and About. You need ViceMenu for those.

Try the menu with a save loaded and your character on the street. If you have Kerosene,
[its page](https://github.com/ACDevkit/Kerosene) says which key opens it. ViceMenu opens with **F4**, or
**RB + d-pad right** on a pad. If ViceMenu is loaded and doesn't open:

1. Look at the `open=` line in `ViceMenu.ini`. It has the key that opens the menu, `F4` unless you changed it.
2. Try the keyboard if you were using a pad. With darner, some pad modes don't reach the menu.
   [Other layers](INSTALL.md#other-layers) says which.
3. Look for `still no script tick 20 s after the fallback`. It means the game's scripts haven't started yet, and the
   menu starts with them. Load a save and give it a minute.

If the log says `overlay: a menu is drawn but not shown: ... (in front: ...)`, the menu is open, but another window is in
the way. The line says which. Click on the game, close or move the other window, and make sure the game isn't
minimized. If that doesn't help, set `in_frame=1` under `[overlay]` in `ViceHook.ini`. The menu is then drawn in the
game's own picture instead of a window over it.

On a Mac, look for `this WinMac has no winmac_overlay_* exports`. With `WINMAC_GPU=metal` that WinMac can't show the
menu. The [Mac steps](INSTALL.md#mac-winmac-preview) say what to use instead. In Florida Driving Sim, look for the lines
that start with `Florida Driving Sim:`. They say if it took ViceHook's picture.

## A mod doesn't load

The log says why a mod didn't start. If you have ViceMenu, its Mods page also lists each mod and plugin, and you can turn
them on and off there.

If you have the zip of a Lua mod or a mod package, drop it on `install.bat` (since 0.30.0) or run
`install.bat -Mod <mod.zip>`. A plain `.asi` you copy yourself.

A plugin is an `.asi` file. It goes beside `ViceHook.dll`, and gets one of these lines:

| Line in the log | What to do |
| --- | --- |
| `plugin ... loaded` | It started. If it does nothing, ask the mod's author. |
| `plugin ... not loaded: it needs ViceHook ... or newer (this is ...)` | Update ViceHook. |
| `plugin ... not loaded: it needs ..., which isn't here (the mods folder, beside ViceHook.dll or on PATH)` | Put the program it names in the mods folder. The mod's page should say where to get it. |
| `plugin ... not loaded: it needs the export ..., which this ViceHook doesn't have` | Update ViceHook. If you have the newest one, ask the mod's author. |
| `plugin ... did not load (Windows error 127): it needs ..., which this ViceHook doesn't have (it was built for another ViceHook build)` | Update ViceHook. If you have the newest one, the mod needs a different build, so ask its author. |
| `plugin ... did not load (Windows error ...)` | Error 126 usually means a DLL it needs is missing. Copy every file from the mod's zip again. |
| `plugin ... is already loaded (by the layer or an ASI loader): not loaded again` | Nothing. It's running. |
| `plugin ... switched off: it faulted 3 times (the last in ...); reload plugins to try it again` | The mod crashed three times. Update it, or send its author the log. |
| `native ...: faulted (0x...) at ... called it (...). ViceHook caught it, but the game may hang now` | Since 0.38.0. One of the game's own commands crashed when a mod called it. The line names the mod and the command. If the game hangs after it, take that mod out and send its author the log. |
| `hooks: ... can't hook ...: ... has hooked it already (one hook a function)` | Since 0.38.0. Two mods want the same game function, and the second one named has it. A part of the first one doesn't work. Take one of them out, or tell both authors. |

A Lua mod is a folder of its own, `scripts\<name>\main.lua`, beside `ViceHook.dll`. First check that
`main.lua` is directly in `scripts\<name>`. A folder without it is skipped, and the log doesn't say so. A common mistake
is one folder too many after unzipping, like `scripts\<name>\<name>\main.lua`. Move the inner folder up one. Then look
for:

`Lua mod ... turned off: ...`

The rest of the line is the reason. `needs Lua API ... or newer (this ViceMenu has ...)` and
`needs ViceHook ... or newer (this is ...)` mean you should update ViceHook. `could not read it` after the path of
`main.lua` means Windows couldn't open the file. If it's a file name and a line number, the
mod has a mistake in it, and its author needs that line.

`needs ViceHook ... or newer, and another ViceHook is running (...)` means the `ViceHook.dll` in the brackets is another
project's. Running `install.bat` doesn't change that file. [This part](INSTALL.md#when-theres-already-a-vicehookdll) says
what your choices are. Before 0.36.0 the line said to update ViceHook here too. Your Windows user folder is written as
`%USERPROFILE%` in it, so your user name isn't shown.

`ViceMenu: another ViceHook is running (...), and it doesn't have what this ViceMenu needs: ...` is the same thing for
ViceMenu itself. The menu stays off, and two messages in the game say so.

`Luau script ... not loaded: ...` and `Luau script ... turned off: ...` are the same thing for mods that run in ViceLuau.

After you fix a Lua mod, pick **Reload Lua mods** in ViceMenu, or restart the game.

If ViceHook ignores your settings, look for
`ViceHook.ini starts with a UTF-8 BOM, which hides its first section: save it without one`. In Notepad, use Save as and
pick UTF-8, not UTF-8 with BOM.

## Another mod says "VirtualProtect failed"

This line is in the other mod's log, not in ViceHook's. Protagonist Swap wrote `dress hook: VirtualProtect failed` in
`protagonist-swap.log`. ViceHook 0.25.0 to 0.28.0 kept a second copy of the game in memory, and the other mod could take
it for the game. 0.28.1 fixed it, so update ViceHook.

If you added `file_bytes=0` to get around it, take that line out after you update.

## Stutter or low FPS

ViceHook writes a line when a mod is slow:

- `plugin ... takes ... ms a frame (over 5 ms): the game may stutter (console: perf)`
- `Lua mod ... takes ... ms a frame (over ... ms): the game may stutter`
- `a script of ... has run ... s without waiting: long work must call WAIT (vh.wait in Lua) every few hundred items`

Take out the mod it names, or turn it off in ViceMenu > Mods, and see if the game runs better. If it does, tell the mod's
author.

If there is no such line:

1. Press the key left of 1 (<kbd>`</kbd> on a US keyboard) to open ViceHook's console, type `perf` and press Enter. It
   lists how many ms each plugin takes. On 0.30.0 and older the key is `ù` on a French keyboard and `ö` on a German one
   ([more on this key](wiki/vicehook-ini.md)). At 60 FPS the game has about 16 ms for a whole frame. For Lua mods, use
   **Time per frame** in ViceMenu.
2. Take out all the mods except `ViceHook.dll` and your menu, then put them back one at a time.
3. Play once with no mods at all, not even ViceHook. If it still stutters, it isn't ViceHook.

If it only stutters with ViceHook in, put `perf_log=1` under `[debug]` in `ViceHook.ini` and play for a few minutes. The
log then gets the timings every 10 seconds. Open an issue with that log, and take the line out again after. The
`script ticks` lines end with `frames missed`: how many of the game's frames went by without the mods running. While the
game starts or loads a save, that can be nearly all of them. That's normal.

## The game crashes at boot

Look for `ViceHook-crash.txt` beside `ViceHook.dll`. Its `In module:` line names the file the crash happened in. If that
is one of your mods, take it out and tell its author. Not every crash leaves this file.

If there is no crash file, or it names something else:

1. Move everything except `ViceHook.dll` out of the mods folder. Mods can also load from the folder your layer's program
   is in, so look there too. Start the game. If it runs, put the mods back one at
   a time until it crashes again. The last one you put back is the one to report.
2. If it crashes with only `ViceHook.dll`, look at the end of the log. If it has a `game image at` line but no
   `natives bound` line, put `file_bytes=0` under `[natives]` in `ViceHook.ini` and try again. Natives are the game's own
   functions that mods call. Any that another mod changed aren't found with this setting, so only keep it if it helps.
3. Move `ViceHook.dll` out too. If the game still crashes, the problem is in the game or your layer.

## The game crashes about a minute in, with VISE

This one is [issue #90](https://github.com/0x000NULL/vicehook/issues/90), and I don't know the cause yet. The report is
from VODKA with VISE 0.7.1 and ViceHook 0.27.1. The VISE there may have been newer, because VISE 0.9.8 also calls itself
0.7.1 in the first line of `vise.log`. The crash was in the NVIDIA driver, `nvwgf2umx.dll`. It also crashed with ViceHook
0.24.0. No line in the log points to it.

If you have it too, these tests help find it. Do one at a time:

1. Take Kerosene and any other ViceHook plugins out of the mods folder. `ViceMenu.asi` can stay. Play for a few minutes.
2. If it still crashes, put them back and add `file_bytes=0` under `[natives]` in `ViceHook.ini`.
   Check that the log doesn't say `ViceHook stays off`, because then ViceHook isn't running and the test
   says nothing.
3. If it still crashes, take that line out and add `storage_hook=0` under `[textures]`. This needs 0.28.1 or newer. Mods
   can't swap textures while it's there.

Then say in the issue which test stopped the crash, or that none did. Attach the whole `ViceHook.log` from a run that
crashed.

## Black screen when the save loads (Wine, WinMac)

The game stopped on a black screen, and the log ended with a line like this:

```
a script of ViceHook.dll still hasn't waited after 15.2 s: the game ends itself in about 15 s
```

ViceHook used a Windows call that doesn't work under Wine on macOS. 0.28.1 has a fix for it, but nobody has confirmed it
on a Mac yet. Update ViceHook, and tell us in [issue #89](https://github.com/0x000NULL/vicehook/issues/89) if it works.
If you have 0.28.1 or newer and still see it, please open an issue with the log and your WinMac or Wine version.

## Antivirus deletes or flags a file

ViceHook changes code in the running game and loads other files into it. Malware does that too, so a scanner can flag the
real file. If `ViceHook.dll` or `ViceMenu.asi` is gone after you installed it, look in your antivirus's history.

1. Check that your download is the real one. [Verify your download](INSTALL.md#verify-your-download) has the commands.
   Since 0.29.2, `ViceHook.dll` and the `.asi` files from the release are also signed. Right-click the file, Properties,
   and then Digital Signatures should say Ethan Aldrich. Older downloads have no signature.
2. If the check fails, delete the file and get it again from the
   [releases page](https://github.com/0x000NULL/vicehook/releases).
3. If it passes, leave your antivirus on, and follow
   [Why does my antivirus complain](INSTALL.md#why-does-my-antivirus-complain). It says how to allow that one file and
   how to report the false alarm.

## The camera is stuck in third person

I don't know the cause of this one yet. It's [issue #84](https://github.com/0x000NULL/vicehook/issues/84). ViceHook
doesn't change the view by itself.

1. Press the game's own camera button. See if it switches the view at all.
2. Take out all the mods except `ViceHook.dll` and your menu, and try again. If it works now, put the mods back one
   at a time to find which one it is.
3. Move those two out as well, and try once more.

Then write in the issue what each step did, which mods you have, and which view you're stuck in. Attach `ViceHook.log`,
and say if it has a line that starts with `camera view mode:`.

## Your model changes back when the game saves

This is on purpose. The game can't save right while you play as another model, so ViceMenu puts your own character back,
lets the game save, and then changes you again. That takes about 2 seconds after the save, or 15 if it didn't see one.
If you pick another model yourself first, it leaves that one. The log has both steps:

```
ViceMenu: the game asked to save while the player is another model: back to the own character first
ViceMenu: the save is done: the model again
```

In a vehicle, or while you're dead, it waits.

A save from the pause menu doesn't wait. Change back to your own character before you save there. Since 0.32.0, Save is
refused while you're a model, and the game leaves the save screen. The line "Not saved: you are another model. Change back
first" shows at the bottom left, and `ViceHook.log` has:

```
saves: the pause menu's Save was refused (1 so far): Not saved: you are another model. Change back first
```

If the first line is there and the second one never comes, and you didn't pick another model or start a mission, open an
issue with the log.

## F5 opens an SDK panel

That was a bug, and 0.27.1 fixed it. Update ViceHook.

## What to attach to a bug report

If the game runs, open ViceHook's console with the key left of 1 (<kbd>`</kbd> on a US keyboard,
[more on this key](wiki/vicehook-ini.md)), type `bundle` and press Enter. It makes
`ViceHook-support-<date>-<time>.zip` beside `ViceHook.dll` and prints where it is. The zip has the logs and `.ini` files
from your mods folder, any crash file, and a list of your mods. It isn't sent anywhere. Look through it before you post
it, because other mods' logs and settings are in there too.

A Lua mod's own log, `mod.log` in the mod's folder, is not in the zip. If the mod's author asks for it, send it separately
and read it first.

If the game doesn't get that far, attach these by hand:

- the whole `ViceHook.log` from the run that went wrong
- `ViceHook-crash.txt`, if there is one
- which layer you use, and its version
- which other mods you have
- what you did, and what happened

If you have ViceMenu, About > **Copy for bug report** copies your ViceHook version, game build and layer, so you can paste
them.

Open the issue [here](https://github.com/0x000NULL/vicehook/issues), or ask on Discord first:
<https://discord.gg/JMUHz5CDF3>.
