# How Worst Day in Vice City is made

This page builds a small version of [Worst Day in Vice City](README.md): one mod that runs other mods, one after the other, with a
title and a moving camera. It takes five steps, and the mod works after each one.

## What ViceHook has

A Lua mod can hand functions to other mods. It puts them in `vh.exports`, and another mod gets them with `vh.import` and
the name of the folder. All six example mods do this with `start` and `stop`:

| Folder | What `start` takes |
| --- | --- |
| `packed-city` | the level, 1 to 4 |
| `year-in-vice-city` | seconds for each of the eight parts |
| `six-stars` | nothing |
| `neon-night` | the look, 1 to 3 |
| `explosion-lab` | the type, the pattern, the size, and slow motion or not |
| `bad-hurricane` | the step to start at, 1 to 4 |

So this mod has no weather, no police and no explosions of its own. It says who goes when.

## Before you start

1. Do [Your first Lua mod](../../docs/wiki/first-lua-mod.md) first, if you haven't. It shows where the folders are and how to load a mod.
2. You need ViceHook 0.32.0 or newer.
3. Install [Neon Night](../neon-night/README.md) and [Bad Hurricane](../bad-hurricane/README.md). This page uses those two.
4. In `scripts`, make a folder named `my-day` with an empty `main.lua` in it.

Each block of code goes under the one before, at the end of `main.lua`. The full mod uses the Page Up key too, so take
`scripts\worst-day` out while you try this one.

## 1. Call another mod

```lua
local function call(folder, name, ...)
  local other = vh.import(folder)
  if not other or not other[name] then return false end
  local good, why = pcall(other[name], ...)
  if not good then vh.log("My Day: " .. folder .. ": " .. tostring(why)) end
  return good
end

local page = vh.page("My Day")
page:action("Neon on", function() call("neon-night", "start", 1) end)
page:action("Neon off", function() call("neon-night", "stop") end)
```

Save, pick **Reload Lua mods** and pick **Neon on**.

What the lines do:

- `vh.import(folder)` gives the other mod's functions, or `nil` when that mod isn't there. The name is the folder in `scripts`.
- The import is inside the function and not at the top of the file. At the top, the other mod may not be loaded yet.
- `...` passes on whatever you give it.
- `pcall` keeps your mod running when the other one has a problem, and the log says which.

[Modules](../../docs/wiki/lua-modules.md) has more on this.

## 2. A list of acts

```lua
local ACTS = {
  {s = 7,  title = "It was a normal day", from = -25, to = 15},
  {s = 14, title = "The lights came on", mod = "neon-night", args = {1}, from = -20, to = 20},
  {s = 22, title = "And then the hurricane", mod = "bad-hurricane", args = {4}, from = 20, to = -20},
}

local show = nil

local function stop()
  if not show then return end
  for i = show.act, 1, -1 do
    if ACTS[i].mod then call(ACTS[i].mod, "stop") end
  end
  show = nil
end

local function begin(n)
  if not ACTS[n] then return stop() end
  show.act, show.began = n, vh.ticks()
  if ACTS[n].mod then call(ACTS[n].mod, "start", table.unpack(ACTS[n].args or {})) end
end

local function toggle()
  if show then return stop() end
  show = {facing = vh.native("ENTITY::GET_ENTITY_HEADING", vh.native("PLAYER::PLAYER_PED_ID"))}
  begin(1)
end

vh.on_frame(function()
  if show and vh.ticks() - show.began >= ACTS[show.act].s * 1000 then begin(show.act + 1) end
end)

page:action("Start or end the day", toggle)
vh.hotkey("PAGEUP", toggle)
vh.on_unload(stop)
```

Press Page Up. After 7 seconds the neon comes on, 14 seconds later the hurricane, and 22 seconds after that it all stops.

What the lines do:

- `ACTS` is the whole day. To change the order, move a line. To leave an act out, delete its line.
- `begin(n)` starts an act. When there is no act with that number, the day is over.
- `stop` goes from the last act to the first and stops each mod, so nothing stays on. Each mod puts its own things back.

## 3. A title for each act

```lua
local TITLE_S = 4

vh.on_frame(function()
  if not show then return end
  local t = (vh.ticks() - show.began) / 1000
  if t >= TITLE_S then return end
  local solid = math.floor(math.max(0, math.min(1, t * 2, (TITLE_S - t) * 2)) * 255)
  vh.draw.text(ACTS[show.act].title, 0.062, 0.602, 0.06, solid * 180 // 255, 0, 2)
  vh.draw.text(ACTS[show.act].title, 0.06, 0.6, 0.06, 0xFFFFFF00 | solid, 0, 2)
end)
```

What the lines do:

- `solid` goes from 0 to 255 in the first half second, and back to 0 in the last half second. That is the fade.
- The last two digits of a colour are how solid it is. `0xFFFFFF00 | solid` is white with that value.
- The first text is black and a little to the side. That is the shadow.

## 4. The camera

```lua
local cam = nil
local FAR, HIGH = 10, 2

local function drop_camera()
  if not cam then return end
  vh.native("CAM::RENDER_SCRIPT_CAMS", false, false, 0, true, false, 0)
  vh.native("CAM::DESTROY_CAM", cam, false)
  cam = nil
end

local function make_camera()
  local new = vh.native("CAM::CREATE_CAMERA", vh.joaat("DEFAULT_SCRIPTED_CAMERA"), false)
  if not vh.native("CAM::DOES_CAM_EXIST", new) then return end
  cam = new
  vh.native("CAM::SET_CAM_FOV", cam, 50.0)
  vh.native("CAM::SET_CAM_ACTIVE", cam, true)
  vh.native("CAM::RENDER_SCRIPT_CAMS", true, false, 0, true, false, 0)
end

vh.on_frame(function()
  if not show then return drop_camera() end
  if not cam then make_camera() end
  if not cam then return end

  local act = ACTS[show.act]
  local part = math.min(1, (vh.ticks() - show.began) / (act.s * 1000))
  local angle = show.facing + math.rad(act.from + (act.to - act.from) * part)
  local x, y = math.sin(angle) * FAR, -math.cos(angle) * FAR

  local you = vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
  local head = {x = you.x, y = you.y, z = you.z + 1}
  local place = {x = head.x + x, y = head.y + y, z = head.z + HIGH - 1}
  local hit = vh.raycast(head, place)
  if hit then place = hit.pos end

  vh.native("CAM::SET_CAM_COORD", cam, place, true)
  vh.native("CAM::SET_CAM_ROT", cam, {x = -math.atan(HIGH - 1, FAR), y = 0, z = math.atan(x, -y)}, 2, true)
end)
vh.on_unload(drop_camera)
```

<!-- picture: guide-my-day-title | The player from behind at night in neon colours, with the title "The lights came on". Setup: step 4 of this page, 9 seconds after Page Up -->

What the lines do:

- `from` and `to` are the angles of an act, in degrees. 0 is behind you, 90 is on your right. The camera moves from one to the other during the act.
- `show.facing` is the way you stood at the start, so the camera doesn't swing when you turn. Headings are in radians, so `math.rad` turns the degrees into that.
- `vh.raycast(head, place)` looks from your head to the camera. When a wall is in the way, the camera goes to the point it hit.
- The last line points the camera at you. `math.atan` with two numbers gives the angle of a direction.

## 5. Let others call yours

```lua
vh.exports.start = function()
  if not show then toggle() end
end
vh.exports.stop = stop
```

Another mod can now run your day with `vh.import("my-day").start()`.

## What the full mod adds

- All six mods, and an act can stay on while the next one runs, or end an earlier one.
- It leaves out the acts whose mod you don't have.
- The people of Packed City are made out of sight before the day begins, so they are there at once.
- The camera goes back out slowly after a wall, and people who walk through don't push it.
- An end card, and nothing can hurt you while it runs.

## Try next

- Install [Six Stars](../six-stars/README.md) and put it between the lights and the hurricane: `{s = 14, title = "Six stars", mod = "six-stars", from = 15, to = -15},`.
- Give each act its own `FAR` and `HIGH`.

## What we tried

- The full mod ran in the game with ViceHook 0.32.0, twice from start to end, with the other six mods in.
- The small version on this page was only run in the offline test, not in the game.
