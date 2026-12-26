# A Year in Vice City

All four seasons in under a minute, seen from a camera above you. The sun crosses the sky in each part, and winter
has a white haze. Home starts it and Home ends it.

The game has a weather schedule with four seasons, and each has an early and a late part. The mod sets them one by one.

## Install

You need ViceHook 0.32.0 or newer.

1. Copy the contents of `mod` to `scripts\year-in-vice-city` beside `ViceMenu.asi`.
2. Pick ViceMenu > Lua mods > Reload Lua mods.
3. Press Home.

## Uninstall

Delete `scripts\year-in-vice-city`.

## What to change

- `PART_S` is how many seconds each of the eight parts takes.
- `FROM_H` and `TO_H` are the hours that go by in each part.
- `HEIGHT`, `BACK` and `TURN` are the camera.
- `SEASONS` has the weather of each part and how much haze there is.
- From another mod: `vh.import("year-in-vice-city").start(3)` with the seconds for a part.

## Limits

- Tried in the game with ViceHook 0.32.0. All eight parts came up in order.
- The season, clock, haze and camera go back when it ends. The calendar date is not touched.
- The weather takes longer. 7 seconds after the end it was still the weather of the last part.
- There is no snow on the ground. The game's snow setting only gives a haze in this version.
