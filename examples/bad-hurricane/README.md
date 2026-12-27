# Bad Hurricane

A hurricane hits Leonida. First a weather alert, then rain, then thunder, then the hurricane. End starts it and End ends it.

The game's files have a day called "AUTUMN bad hurricane", but no season of the weather schedule lists it. The file edit
puts it on every 9th day of autumn, with the storm from 4 PM to midnight. The alert comes up by itself for those.

## Install

You need ViceHook 0.32.0 or newer.

1. Copy the contents of `mod` to `scripts\bad-hurricane` beside `ViceMenu.asi`.
2. Pick ViceMenu > Lua mods > Reload Lua mods.
3. Press End.

For the autumn hurricane days you also need vicerpf 0.12.0 or newer. Close the game, then run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods bad-hurricane -Out hurricane-files
vicerpf mod install "D:\Games\GTA VI" hurricane-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
close the window.

If Windows refuses to run the script, put `powershell -ExecutionPolicy Bypass -File` in front of `.\make-files.ps1`. That only
counts for this one run.

## Uninstall

Delete `scripts\bad-hurricane`. If you put in the file edit, close the game and run
`vicerpf mod uninstall "D:\Games\GTA VI" bad-hurricane`.

## What to change

- `STEPS` at the top of `main.lua` has the weather, the times and the words of each step.
- `KEY` is the key.
- In `files.json`, the `9` is how many days apart the hurricanes are and the `3` is how many days pass before the first one. Change `count` to match.

## Limits

- Tried in the game with ViceHook 0.32.0. Rain went from none to full, and the game's wind value from 1.6 to 29.
- With the file edit we set the game's date to two of the autumn hurricane days. Both had the hurricane at 8:30 PM, with full
  rain. Without the edit those two days were dry. We haven't played up to such a day, and didn't look for the alert.
- The game also ran with the file edit installed by the commands on this page with `--layer larp` (ViceHook 0.35.0). The edits of
  three other example mods were in at the same time.
- The game's own weather comes back about a minute after you end the storm.
- The file edit only shows in autumn.
