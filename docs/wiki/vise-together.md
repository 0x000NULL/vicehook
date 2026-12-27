# ViceHook and VISE together

You can have ViceHook and VISE in the same game on larp. This page says what runs, which folder a mod goes in, and what doesn't work.

Since 0.37.0, and tested with VISE 0.9.8. Older versions of ViceHook don't have these fixes.

## What we tested

We started the game on larp with both, once for each of two setups. The game got into the world both times, and ViceHook's own test found every function it looked for.

| Setup | What ran |
|---|---|
| VISE next to `larp.exe`, ViceHook in the `mods` folder there | ViceHook, VISE and VISE's menu |
| VISE and `larp.exe` in `bin`, ViceHook in the `mods` folder next to `bin` | The same |

- One start each is a small test. It can still go wrong on your PC.
- ViceMenu and Kerosene weren't in the test. The mods were a small car mod and ViceHook's own test.
- We built VISE 0.9.8 from its public source for this. We haven't tested its download.
- We haven't tested VODKA or any other launcher. One player's game [crashes with both on VODKA](https://github.com/0x000NULL/vicehook/issues/90), and we don't know why yet.
- We read which key does what from the log. We didn't press the keys.

## Install both

Close the game, then run each one's own installer. ViceHook's asks first when it finds VISE. On larp, press Enter to install. It doesn't change any of VISE's files.

VISE comes with its own `ViceHook.dll`. Leave it where it is. Only the copy that loads first runs, and `ViceHook.log` says which one that is. In both of our tests it was ours.

Then run `install.bat -Doctor`. It says whose files are where and changes nothing.

## Which folder a mod goes in

| The mod | Folder |
|---|---|
| Made for ViceHook (`.asi`, or a script) | ViceHook's `mods` folder. [Add mods](add-mods.md) has the details |
| Made for VISE | Where VISE wants it. Its plugins go in VISE's `plugins` folder |

Is a ViceHook `.asi` mod in VISE's `plugins` folder already? You can leave it there. [ViceHook loads it from there](add-mods.md#mods-in-vises-plugins-folder), unless VISE or your mods folder runs it already. This part is tried in the game with a stand-in for VISE, not with VISE itself.

VISE 0.9.8 skips that mod, and `vise.log` counts it as failed then, for example `loaded=1, failed=1`, with a line that says `VISE bridge unavailable for` and the mod's file. That's normal, because ViceHook loads the mod instead. `ViceHook.log` says if it did.

## Keys

- **Insert** opens VISE's menu. ViceHook leaves the key alone while VISE runs, so plugin reload has no key then. Type `reload` in the [console](console.md), or pick a key with `reload_key` in [`ViceHook.ini`](vicehook-ini.md).
- **F4** opens ViceMenu. VISE's log said its menu takes F4 too. If one press opens both, pick another key for ViceMenu in [its settings](menu-settings.md).

## What doesn't work

While VISE runs, two things that mods can add are off:

- a mod's own rows in the pause menu
- the game's alert page with a mod's text

VISE changes the same places in the game's code. The log has a line for each place, and it ends in `off: pause rows` or `off: pause rows and alert pages`. The rest of the mod still works.

## If VISE's menu is gone

VISE starts through its own `xinput1_4.dll`, next to the launcher's program. If another installer replaced that file, VISE doesn't start.

1. Run `install.bat -Doctor`. If it says `not VISE's, so VISE may not start` next to `xinput1_4.dll`, that's the cause.
2. Close the game and run VISE's installer again.
3. If an installer asks to replace `xinput1_4.dll`, answer no when the file is VISE's.

## If the game crashes

[Troubleshooting](../TROUBLESHOOTING.md#the-game-crashes-about-a-minute-in-with-vise) has the tests that help find it. Send us the whole `ViceHook.log` and say which launcher you use and where each `ViceHook.dll` is. [Report a bug](report-a-bug.md) has the steps.
