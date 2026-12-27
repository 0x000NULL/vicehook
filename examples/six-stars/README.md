# Six Stars

A sixth star, and a clock that counts how long you last. Your best time is kept. Page Down starts it and ends it.

The game works out stars from a score, and it normally stops that score one point short of six stars. The mod raises the limit.

## Install

You need ViceHook 0.32.0 or newer.

1. Copy the contents of `mod` to `scripts\six-stars` beside `ViceMenu.asi`.
2. Pick ViceMenu > Lua mods > Reload Lua mods.
3. Press Page Down.

The game's files send most units only up to five stars. The file edit makes 198 of those checks count six as well. You need vicerpf 0.12.0 or newer for that. Close the game, then run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods six-stars -Out six-stars-files
vicerpf mod install "D:\Games\GTA VI" six-stars-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
close the window.

If Windows refuses to run the script, put `powershell -ExecutionPolicy Bypass -File` in front of `.\make-files.ps1`. That only
counts for this one run.

## Uninstall

Delete `scripts\six-stars`. If you put in the file edit, close the game and run
`vicerpf mod uninstall "D:\Games\GTA VI" six-stars`.

## What to change

`KEY` at the top of `main.lua` is the key.

## Limits

- Tried in the game with ViceHook 0.32.0. The wanted level went to 6, stayed there until the mod was stopped, and then went to 0.
- The game also ran with the file edit installed by the commands on this page with `--layer larp` (ViceHook 0.35.0). The edits of
  three other example mods were in at the same time.
- The file edit was tried in the game twice, on its own, at one spot with the player standing still. Going from 0 to 6 stars
  brought up to 20 police units in 150 seconds the first time and 17 the second time. Without the edit none came.
- At another spot, going to six stars with the file edit brought 23 officers and 2 helicopters in 55 seconds. A second try
  there ended with an arrest after 51 seconds, with 15 officers there. Without the edit only ordinary street police came.
- The first vehicle took 16 to 36 seconds, officers on foot 39 to 62 and helicopters 51 to 70.
- They are the same kinds of units as at five stars, and fewer than a start at five stars brought (31).
- The sixth star on the screen lights up at six stars. At five stars it is there but dim.
- The raise to six stars worked at one place in the game and did nothing at another. If nothing happens, try it somewhere else.
- Standing still for a minute can get you arrested, also when nothing can hurt you. An arrest ends the clock.
- Your wanted level is cleared when it ends, and the most stars you can get is 5 again. The police can still remember you
  for a few minutes. In our two test runs five stars came back 4 times, 2 to 4 minutes after the end.
