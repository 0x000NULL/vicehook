# How Explosion Lab is made

This page builds a small version of [Explosion Lab](README.md): any explosion in the game in front of you, in slow motion,
on a row of parked cars, and one explosion the game doesn't have. It takes six steps, and the mod works after each one.

## What the game has

`data.rpf/data/metadata/explosion.zmt` has 68 explosion types, number 0 to 67. Each has its damage and its size. Some of them:

| Type | Damage in the middle | Damage at the edge | Radius |
| --- | --- | --- | --- |
| 0 | 200 | 75 | 6 m |
| 5 | 600 | 60 | 7 m |
| 40 | 3000 | 300 | 5 m |
| 43 | 750 | 75 | 10 m |

The damage falls in a straight line from the middle to the edge. Type 0 does 200 in the middle, 137.5 at 3 m and 75 at 6 m.
The full list is in the full mod's `main.lua`, in `TYPES`.

## Before you start

1. Do [Your first Lua mod](../../docs/wiki/first-lua-mod.md) first, if you haven't. It shows where the folders are and how to load a mod.
2. You need ViceHook 0.32.0 or newer. For step 6 you also need vicerpf 0.12.0 or newer.
   If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
   close the window.
3. In `scripts`, make a folder named `my-lab` with an empty `main.lua` in it.
4. Stand somewhere open. The blasts can hurt you.

Each block of code goes under the one before, at the end of `main.lua`. The full mod uses number pad 0 too, so take
`scripts\explosion-lab` out while you try this one.

## 1. One explosion

```lua
local AHEAD = 30
local kind = 43

local function spot(right, forward, up)
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = right, y = forward, z = up})
end

local function blast(at)
  vh.native("FIRE::ADD_EXPLOSION", at, kind, 1.0, true, false, 1.0)
end

local page = vh.page("My Lab")
page:action("One", function() blast(spot(0, AHEAD, 0)) end)
page:choice("Type", {"0", "5", "40", "43"}, 4, function(i) kind = ({0, 5, 40, 43})[i] end)
```

Save, pick **Reload Lua mods** and pick **One**. It goes off 30 m in front of you.

What the lines do:

- `GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS` turns "30 m ahead of me" into a place on the map.
- `FIRE::ADD_EXPLOSION` takes the place, the type, the size, with sound, unseen, and how much the camera shakes.
- The size goes from 0.01 to 20. It changes the radius and not the damage.
- `page:choice` is a menu item with a list. The function gets the number of the one you picked, from 1.

## 2. Slow motion

```lua
local slow_until = nil

local function normal_speed()
  if slow_until then vh.native("MISC::SET_TIME_SCALE", 1.0) end
  slow_until = nil
end

vh.on_frame(function()
  if not slow_until then return end
  if vh.ticks() >= slow_until then return normal_speed() end
  vh.native("MISC::SET_TIME_SCALE", 0.25)
end)

page:action("One, slowly", function()
  slow_until = vh.ticks() + 2500
  blast(spot(0, AHEAD, 0))
end)
```

The game runs at a quarter of its speed for 2.5 seconds. `vh.ticks()` is real time in milliseconds, so the 2.5 seconds
don't get longer when the game gets slower.

## 3. A line of them

```lua
page:action("A line of 8", function()
  slow_until = vh.ticks() + 2500
  for i = 0, 7 do
    local at = spot(0, AHEAD + i * 8, 0)
    vh.after(i * 200, function() blast(at) end)
  end
end)
```

`at` is worked out before the timer starts. If you put `spot(...)` inside the timer, the line bends when you turn round.

The game burns at most 16 explosions at once, so keep a pattern under that.

## 4. Something to blow up

```lua
local cars = {}

local function clean_up()
  normal_speed()
  for _, car in ipairs(cars) do
    if vh.native("ENTITY::DOES_ENTITY_EXIST", car) then vh.delete_entity(car) end
  end
  cars = {}
end

page:action("Park 6 cars", function()
  clean_up()
  local model = vh.find_model("banshee")
  if not model then return vh.notify("This game has no banshee") end
  local heading = vh.native("ENTITY::GET_ENTITY_HEADING", vh.native("PLAYER::PLAYER_PED_ID"))
  local row = cars
  for i = 1, 6 do
    local at = spot((i - 3.5) * 4, AHEAD, 0.5)
    vh.after(i * 200, function()
      local car = vh.spawn_vehicle(model, at, heading)
      if car and row ~= cars then vh.delete_entity(car)
      elseif car then cars[#cars + 1] = car end
    end)
  end
end)
page:action("Clean up", clean_up)
vh.on_unload(clean_up)
```

<!-- picture: guide-my-lab-row | Six Banshees side by side with the line of explosions starting behind them. Setup: step 4 of this page, "Park 6 cars" and then "A line of 8" -->

What the lines do:

- `vh.find_model("banshee")` looks the name up in the game and gives the model, or `nil`.
- `vh.spawn_vehicle` waits a few frames while the game loads the car. That only works in a timer, which is why each car has one.
- `row ~= cars` catches a car that was still loading when you cleaned up. Without it that car stays behind.

[Spawning](../../docs/wiki/lua-spawning.md) has more on this.

## 5. One key

```lua
vh.hotkey("NUMPAD0", function()
  slow_until = vh.ticks() + 2500
  blast(spot(0, AHEAD, 0))
end)
```

## 6. An explosion the game doesn't have

This step changes a game file. To see the types yourself, run this in the game folder:

```powershell
vicerpf convert data.rpf/data/metadata/explosion.zmt -o D:\look
```

In the XML file it writes under `D:\look`, the list is `_0x82ECA25B` with `n="68"`. [files.json](files.json)
copies type 43 to the end of it, changes the `68` to `69`, and changes these in the copy:

| Tag | What it is | Type 43 | The new one |
| --- | --- | --- | --- |
| `_0x2554A5B0` | Damage in the middle | 750 | 3000 |
| `_0x56CFC098` | Damage at the edge | 75 | 600 |
| `_0x12422BA6` | Radius in metres | 10 | 20 |
| `_0xD8FCAF5A` | How fast it grows, in metres a second | 25 | 100 |
| `_0x5CA5CEB8` | Reaches a car behind a wall or another car | false | true |

The copy still says 43 in `_0x9E221643`. That is fine: the game looks a type up by its place in the list, and the first one is 0. So
the new one is number 68.

Close the game. From the folder with `make-files.ps1`, run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods explosion-lab -Out explosion-lab-files
vicerpf mod install "D:\Games\GTA VI" explosion-lab-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

The script makes the edit from your own copy of the game. If the list doesn't look as expected, it stops and makes nothing.

Now set it off:

```lua
page:action("Number 68", function()
  kind = 68
  slow_until = vh.ticks() + 2500
  blast(spot(0, AHEAD * 2, 0))
end)
```

It goes off 60 m away, because its radius is twice as large. Without the file edit you get a plain explosion.

To take the edit out: `vicerpf mod uninstall "D:\Games\GTA VI" explosion-lab`.

## What the full mod adds

- All 68 types in the menu, with their damage and radius.
- A ring of 12 round you, and five sizes.
- "Clean up" also puts the fires out, with `FIRE::STOP_FIRE_IN_RANGE`.
- `start`, `stop` and `cars` for other mods, with `vh.exports`.

## Try next

- Make a pattern of your own: change `spot(0, AHEAD + i * 8, 0)`. `spot((i - 3.5) * 8, AHEAD, 0)` is a wall of them.
- Change the numbers in `files.json` and make the files again.

## What we tried

- The numbers in the tables are from the game's file. We didn't test the growth or the part about walls in the game.
- The full mod ran in the game with ViceHook 0.32.0 and 0.35.0. The new explosion destroyed a parked car 15 m away 6 out
  of 7 times. We don't know why it missed once. Type 43, the one it is made from, did nothing to it at that distance.
  One try each: a car at 17 m was destroyed too, one at nearly 20 m was not touched.
- The game also ran with the file edit installed by the commands on this page with `--layer larp` (ViceHook 0.35.0). The edits of
  three other example mods were in at the same time.
- The small version on this page was only run in the offline test, not in the game.
