# Explosion Lab

Every explosion type in the game with its damage and its radius, on a row of parked cars, in slow motion. Set off one, a
line of 8 or a ring of 12. Number pad 0 sets it off.

## Install

You need ViceHook 0.32.0 or newer.

1. Copy the contents of `mod` to `scripts\explosion-lab` beside `ViceMenu.asi`.
2. Pick ViceMenu > Lua mods > Reload Lua mods.
3. Pick "Park a row of cars" in ViceMenu > Lua mods > Explosion Lab, then press number pad 0.

The game has 68 types, 0 to 67. The file edit adds number 68. The file gives it the same damage in the middle as the
strongest type in the game (40), but a radius of 20 m, not 5. It also sets it to grow four times as fast as type 43, and to
reach a car behind a wall or another car. We didn't test those two in the game. Without the edit the game sets off a plain
explosion for 68. You need vicerpf 0.12.0 or newer for the edit. Close the game, then run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods explosion-lab -Out explosion-lab-files
vicerpf mod install "D:\Games\GTA VI" explosion-lab-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
close the window.

If Windows refuses to run the script, put `powershell -ExecutionPolicy Bypass -File` in front of `.\make-files.ps1`. That only
counts for this one run.

## Uninstall

Delete `scripts\explosion-lab`. If you put in the file edit, close the game and run
`vicerpf mod uninstall "D:\Games\GTA VI" explosion-lab`.

## What to change

- `CAR` and `CARS` are the model and how many.
- `PATTERNS` has where each blast goes and when.
- `SLOW` and `SLOW_S` are the slow motion.
- In `files.json`, `3000`, `600` and `20` are the damage in the middle, the damage at the edge and the radius in metres of the new type.
  `100` is how fast it grows, in metres a second. Stock is 25 for the type it is made from. The last `true` is the part
  about walls.

## Limits

- Tested in the game with ViceHook 0.32.0 and 0.35.0. The new explosion destroyed a parked car 15 m away 6 out
  of 7 times. We don't know why it missed once. Type 43, the one it is made from, did nothing to it at that distance.
  One try each: a car at 17 m was destroyed too, one at nearly 20 m was not touched.
- The game also ran with the file edit installed by the commands on this page with `--layer larp` (ViceHook 0.35.0). The edits of
  three other example mods were in at the same time.
- The size setting changes the radius, not the damage.
- At most 16 explosions can burn at once.
- It sets the game speed back to normal when it ends, also if you had changed it.
- "Clean up" only deletes the cars this mod made.
- The blasts can hurt you. The ring starts 25 m away.
