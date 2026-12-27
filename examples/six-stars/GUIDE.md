# How Six Stars is made

This page builds a small version of [Six Stars](README.md): a wanted level the game normally stops you from getting, a
clock that counts how long you last, and police that still come. It takes five steps, and the mod works after each one.

## What the game has

The game doesn't count stars. It keeps a score, and the stars come from it. The limits are in `data.rpf/data/ai/wanted/wanted.zmt`:

| Stars | 1 | 2 | 3 | 4 | 5 | 6 |
| --- | --- | --- | --- | --- | --- | --- |
| Score from | 1 | 400 | 1000 | 5000 | 9500 | 17011 |

`data.rpf/data/tune/wantedtuning.zmt` has the usual limit for that score, in the tag `_0x1E1F3E80`: 17010. That is one
point short of six stars. A mod can raise it while the game runs.

## Before you start

1. Do [Your first Lua mod](../../docs/wiki/first-lua-mod.md) first, if you haven't. It shows where the folders are and how to load a mod.
2. You need ViceHook 0.32.0 or newer. For step 5 you also need vicerpf 0.12.0 or newer.
   If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
   close the window.
3. In `scripts`, make a folder named `my-stars` with an empty `main.lua` in it.
4. Use a save you can go back to.

Each block of code goes under the one before, at the end of `main.lua`. The full mod uses the Page Down key too, so take
`scripts\six-stars` out while you try this one.

## 1. Raise the limit, then the stars

```lua
local STOCK_CAP, CAP = 17010, 20000
local began = nil

local function me() return vh.native("PLAYER::PLAYER_PED_ID") end

local function start()
  began = vh.ticks()
  vh.native("PLAYER::_SET_MAX_WANTED_LEVEL_2", CAP)
  vh.native("PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL", me(), 6)
end

local function stop()
  if not began then return end
  began = nil
  pcall(vh.native, "PLAYER::CLEAR_PLAYER_WANTED_LEVEL", me())
  pcall(vh.native, "PLAYER::SET_MAX_WANTED_LEVEL", 5)
  pcall(vh.native, "PLAYER::_SET_MAX_WANTED_LEVEL_2", STOCK_CAP)
end

local page = vh.page("My Stars")
page:action("Six stars", start)
page:action("No stars", stop)
vh.on_unload(stop)
```

Save, pick **Reload Lua mods** and pick **Six stars**. The sixth star lights up.

<!-- picture: guide-my-stars-six | The six stars on the screen, all lit. Setup: step 1 of this page, right after "Six stars" -->

What the lines do:

- The order in `start` matters. If you raise the stars first, the game stops the score at 17010 and you get five.
- `began` is `nil` when nothing runs. It is also the start of the clock in step 3.
- `pcall` runs a call and goes on when it fails. In `stop` you want that: one failed call must not leave the limit raised.
- `vh.on_unload(stop)` puts all of it back when the mod is reloaded or turned off.

## 2. Keep it at six

The game's own scripts can put the limit back, and the police lose you when they can't see you. This sets both again
every second, and it ends the run when you die or get arrested.

```lua
local function finish()
  if not began then return end
  local seconds = (vh.ticks() - began) // 1000
  local best = math.max(seconds, vh.store.get("best", 0))
  vh.store.set("best", best)
  stop()
  vh.notify("You lasted " .. seconds .. " seconds. Best: " .. best .. ".")
end

vh.every(1000, function()
  if not began then return end
  if vh.game_state().dead or vh.native("PLAYER::IS_PLAYER_BEING_ARRESTED", me(), true) then return finish() end
  vh.native("PLAYER::_SET_MAX_WANTED_LEVEL_2", CAP)
  vh.native("PLAYER::REPORT_POLICE_SPOTTED_PLAYER", me(), 0)
end)
```

What the lines do:

- `vh.store.get("best", 0)` reads a value the mod saved, or 0 when there is none. `vh.store.set` saves it. It is still there the next time you play.
- `vh.game_state().dead` is true while you are dead.
- `PLAYER::REPORT_POLICE_SPOTTED_PLAYER` tells the police where you are.

## 3. The clock

```lua
vh.on_frame(function()
  if not began then return end
  local seconds = (vh.ticks() - began) // 1000
  vh.draw.text(string.format("%d:%02d", seconds // 60, seconds % 60), 0.5, 0.105, 0.03, 0xFFFFFFFF, 1, 2)
end)
```

`//` divides and drops the rest, so 95 seconds is `1` minute, and `%` gives what is left: `35`. The clock says `1:35`.

## 4. One key

```lua
vh.hotkey("PAGEDOWN", function()
  if began then finish() else start() end
end)
```

## 5. Make the police come

With the mod alone you have six stars and nobody comes. We stood at one spot with six stars, and no unit came.

The reason is in `data.rpf/data/dispatch.zmt`. It lists which units come, and most of them have a condition with the
lowest and the highest number of stars they come for. For most of them the highest is 5. In normal play the game stops at
5 stars. Only a few of its own scripts go to 6.

To see it yourself, run this in the game folder:

```powershell
vicerpf convert data.rpf/data/dispatch.zmt -o D:\look
```

In the XML file it writes under `D:\look`, look for `_0x8CA0F496`. That is the type of the condition. Two of its tags matter:

| Tag | What it is | Stock | Edited |
| --- | --- | --- | --- |
| `_0x8613B62E` | The lowest number of stars | 2 to 5 | the same |
| `_0x8D3293C9` | The highest number of stars | 5 | 6 |

[files.json](files.json) changes the 5 to a 6 in 192 places in that file, and in 6 places in
`data.rpf/data/ai/referencedconditions.zmt`, which has conditions that more than one unit uses.

Close the game. From the folder with `make-files.ps1`, run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods six-stars -Out six-stars-files
vicerpf mod install "D:\Games\GTA VI" six-stars-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

The script makes the edit from your own copy of the game. If the number of places is off, it stops and makes nothing.

To take it out: `vicerpf mod uninstall "D:\Games\GTA VI" six-stars`.

With the edit, up to 20 units came in 150 seconds in one run and 17 in another. The first vehicle took 16 to 36 seconds,
officers on foot 39 to 62 and helicopters 51 to 70. They are the same kinds of units as at five stars.

## What the full mod adds

`start` and `stop` for other mods, with `vh.exports`. The rest is what you built here.

## Try next

- Add a second line under the clock with your best time, from `vh.store.get("best", 0)`.
- Change the edit in `files.json` to a lowest number of 2 and take the 3 to 5 out. Then only some units come at six. `count` has to change too, and it is a different
  number for each file. If it is off, `make-files.ps1` stops and says how many places it found. Put that number in and run it again.

## What we tried

- The full mod and the file edit ran in the game with ViceHook 0.32.0, at one spot with the player standing still.
- At another spot, going to six stars with the file edit brought 23 officers and 2 helicopters in 55 seconds. A second try
  there ended with an arrest after 51 seconds, with 15 officers there. Without the edit only ordinary street police came.
- The raise to six worked at one place and did nothing at another. If nothing happens, try it somewhere else.
- Standing still for a minute can get you arrested. That ends the clock.
- The police can remember you for a few minutes after you end it. In two test runs five stars came back 4 times, 2 to 4 minutes after the end.
- The game also ran with the file edit installed by the commands on this page with `--layer larp` (ViceHook 0.35.0). The edits of
  three other example mods were in at the same time.
- The small version on this page was only run in the offline test, not in the game.
