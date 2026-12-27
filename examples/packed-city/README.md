# Packed City

Fills the street round you with people and cars, or empties it, with a live count of both on the screen. The menu has
four levels:

- Empty: the game stops adding people and cars. The ones that are already there go when you don't look at them. Parked
  cars, police and people from a mission stay.
- Normal: the game as it is.
- Busy: 30 more people and 6 more cars.
- Packed: 80 more people and 12 more cars.

The new people look like the people who walk there already, so the beach gets a beach crowd. They walk round, and each
car has a driver. Nobody appears close to you where you can see it.

## Install

You need ViceHook 0.32.0 or newer.

1. Copy the contents of `mod` to `scripts\packed-city` beside `ViceMenu.asi`.
2. Pick ViceMenu > Lua mods > Reload Lua mods.
3. Pick a level in ViceMenu > Lua mods > Packed City.

The file edit lets the game's own people appear further away, up to 192 m. You need vicerpf 0.12.0 or newer for that.
Close the game, then run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods packed-city -Out packed-city-files
vicerpf mod install "D:\Games\GTA VI" packed-city-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
close the window.

If Windows refuses to run the script, put `powershell -ExecutionPolicy Bypass -File` in front of `.\make-files.ps1`. That only
counts for this one run.

## Uninstall

Delete `scripts\packed-city`. If you put in the file edit, close the game and run
`vicerpf mod uninstall "D:\Games\GTA VI" packed-city`.

## What to change

- `LEVELS` is how many people and cars each level adds.
- `CARS` is the models of the cars.
- `RADIUS` is how far round you the count goes, in metres.
- In `files.json`, `144` is how far away people appear, in metres. Stock is 112. `192` is the most it can be when you are
  high up. Stock is 160.

## Limits

- Tried in the game with ViceHook 0.32.0, on one street. With Packed, the people within 60 m went from 60 to 128
  at the most, and the vehicles within 150 m from 140 to 151. Most of the new cars are not close to you.
- The file edit was tried on larp with ViceHook 0.35.0, on one street and one PC, together with four rain values that are out now.
  The new file, with only the two distances, has not been in the game yet.
- With the edit about 58 people stood 144 to 192 m away, and without it 1. The total was about the same (about 265 and 245), so fewer
  were close to you: about 145 within 112 m, not 215.
- The first version of the file edit had four more values, to keep the streets full in rain. They didn't do that, so they are out.
  In heavy rain, after about a minute, about a quarter of the people were left. Without the edit it was about a sixth.
- It takes about 20 seconds until Busy is full and about 50 seconds for Packed. While it fills, text and pictures that
  mods draw on the screen blink, because ViceHook waits for the game at each new person.
- Another mod can get round the blinking. `vh.import("packed-city").prepare(4)` makes them all where nobody sees them,
  `.made()` says how many are done and how many it will be, and `.start(4)` then shows them all at once.
- The people and cars it adds go away when you pick a lower level, when you turn the mod off, or when you are 120 m away from them.
- The game takes a lower number of people from a mod but not a higher one. That is why this mod adds its own.
- The file is in `levels.rpf`. Installing the edit rebuilds that archive, so you need about 76 GB of free space. The mod works without the edit.
- The game has room for about 120 people and 100 cars from all mods and missions together. When it is full, the mod waits and tries again.
- The file edit makes the game keep people in a larger circle, so it costs some frames.
