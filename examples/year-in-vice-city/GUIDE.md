# How A Year in Vice City is made

This page builds a small version of [A Year in Vice City](README.md): the four seasons one after the other, seen from a
camera above you, and then everything back as it was. It takes five steps, and the mod works after each one.

## What the game has

The game has a weather forecast with four seasons in `data.rpf/data/weatherlists.zmt`. Each season has an early and a
late part with its own list of days. You normally see one part at a time.

A native sets the season and the part. It takes their numbers in the file:

| Season | Its number | Early | Late |
| --- | --- | --- | --- |
| Winter | `0x3EAC282A` | `0xB0DCB669` | `0xD74C17E3` |
| Spring | `0x6A4FDBC9` | `0x011CFBC6` | `0x6F9D6D8A` |
| Summer | `0x91F6D955` | `0xE402EEEA` | `0x968B63D3` |
| Autumn | `0x6C51F409` | `0xB0F34E0C` | `0x2F8A57A0` |

ViceHook can also read which one is on now, so a mod can put it back.

## Before you start

1. Do [Your first Lua mod](../../docs/wiki/first-lua-mod.md) first, if you haven't. It shows where the folders are and how to load a mod.
2. You need ViceHook 0.32.0 or newer.
3. In `scripts`, make a folder named `my-year` with an empty `main.lua` in it.

Each block of code goes under the one before, at the end of `main.lua`. The full mod uses the Home key too, so take
`scripts\year-in-vice-city` out while you try this one.

## 1. Which season is it?

```lua
local SEASONS = {
  {name = "winter", id = 0x3EAC282A, parts = {0xB0DCB669, 0xD74C17E3}, weather = "am_clear"},
  {name = "spring", id = 0x6A4FDBC9, parts = {0x011CFBC6, 0x6F9D6D8A}, weather = "am_mixed"},
  {name = "summer", id = 0x91F6D955, parts = {0xE402EEEA, 0x968B63D3}, weather = "sunny"},
  {name = "autumn", id = 0x6C51F409, parts = {0xB0F34E0C, 0x2F8A57A0}, weather = "am_heavyrain"},
}

local function now()
  local season, part = vh.game_field(nil, "weather.season"), vh.game_field(nil, "weather.season_part")
  if season and part then return math.floor(season) + 1, math.floor(part) + 1 end
end

local page = vh.page("My Year")
page:action("Which season is it?", function()
  local season, part = now()
  if not season then return vh.notify("ViceHook can't read the season of this game version") end
  vh.notify("It is " .. (part == 1 and "early " or "late ") .. SEASONS[season].name)
end)
```

Save, pick **Reload Lua mods** and pick **Which season is it?**.

What the lines do:

- `vh.game_field(nil, name)` reads a value of the game's world. It gives `nil` when ViceHook doesn't know the place in your game version.
- The game counts from 0 and Lua lists count from 1, so `now` adds 1.

## 2. Set the season

```lua
local function set_season(season, part)
  vh.native("MISC::VI_SET_WEATHER_SEASON", SEASONS[season].id, SEASONS[season].parts[part])
end

local function set_weather(name)
  vh.native("MISC::SET_WEATHER_TYPE", vh.joaat(name), true, true, true, 0.0, true, false)
end
```

This adds no button yet. The season picks the list of days, and you would wait a day to see the difference. So `set_weather` also
puts in weather that fits the season, at once: the second `true` means "now".

## 3. A camera above you

```lua
local tour = nil

local function stop()
  if not tour then return end
  local t = tour
  tour = nil
  pcall(vh.native, "CAM::RENDER_SCRIPT_CAMS", false, false, 0, true, false, 0)
  pcall(vh.native, "CAM::DESTROY_CAM", t.cam, false)
  pcall(set_season, t.season, t.part)
  pcall(vh.native, "CLOCK::SET_CLOCK_TIME", t.hour, t.minute, 0, false)
  pcall(vh.native, "MISC::CLEAR_WEATHER_TYPE_PERSIST")
end

local function start()
  local season, part = now()
  if not season then return end
  local cam = vh.native("CAM::CREATE_CAMERA", vh.joaat("DEFAULT_SCRIPTED_CAMERA"), false)
  if not vh.native("CAM::DOES_CAM_EXIST", cam) then return end
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  tour = {
    began = vh.ticks(), cam = cam, season = season, part = part,
    hour = vh.native("CLOCK::GET_CLOCK_HOURS"), minute = vh.native("CLOCK::GET_CLOCK_MINUTES"),
    heading = vh.native("ENTITY::GET_ENTITY_HEADING", me),
  }
  local above = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = -30, z = 45})
  vh.native("CAM::SET_CAM_COORD", cam, above, true)
  vh.native("CAM::SET_CAM_ROT", cam, {x = math.rad(-14), y = 0, z = tour.heading}, 2, true)
  vh.native("CAM::SET_CAM_FOV", cam, 55.0)
  vh.native("CAM::SET_CAM_ACTIVE", cam, true)
  vh.native("CAM::RENDER_SCRIPT_CAMS", true, false, 0, true, false, 0)
end

local function toggle()
  if tour then stop() else start() end
end

page:action("Start or end the year", toggle)
vh.hotkey("HOME", toggle)
vh.on_unload(stop)
```

Press Home. You look down on the street from 45 m up and 30 m behind you. Press Home again to go back.

What the lines do:

- `tour` keeps the camera and everything that has to go back: the season, the part and the time.
- `RENDER_SCRIPT_CAMS` with `true` shows your camera, and with `false` the game's own.
- The game takes headings and camera angles in radians, not degrees. `math.rad(-14)` is 14 degrees down. The field of view (`55.0`) is in degrees.
- Each line in `stop` has its own `pcall`. If one fails, the rest still goes back.

## 4. Let the year go by

```lua
local PART_S = 6
local shown = nil

vh.on_frame(function()
  if not tour then shown = nil return end
  local done = (vh.ticks() - tour.began) / (PART_S * 1000)
  if done >= 8 then return stop() end

  local n = math.floor(done)
  local season, part = n // 2 + 1, n % 2 + 1
  if shown ~= n then
    shown = n
    set_season(season, part)
    set_weather(SEASONS[season].weather)
  end

  local minute = math.floor((9 + 8 * (done % 1)) * 60)
  vh.native("CLOCK::SET_CLOCK_TIME", minute // 60, minute % 60, 0, false)
  local turn = math.rad(12) * (done - 4)
  vh.native("CAM::SET_CAM_ROT", tour.cam, {x = math.rad(-14), y = 0, z = tour.heading + turn}, 2, true)
end)
```

Press Home again. Eight parts of 6 seconds go by, and in each one the sun goes from 9 AM to 5 PM.

What the lines do:

- `done` counts in parts. `2.5` is halfway through the third, which is early spring.
- `n // 2` gives the season and `n % 2` says early or late.
- The season is set once for each part. The clock and the camera move on every frame, so they look smooth.
- After the eighth part, `stop` puts everything back.

## 5. The name on the screen

```lua
vh.on_frame(function()
  if not tour or not shown then return end
  local name = (shown % 2 == 0 and "Early " or "Late ") .. SEASONS[shown // 2 + 1].name
  vh.draw.gradient(0, 0.78, 1, 0.22, 0x00000000, 0x000000B0)
  vh.draw.text(name, 0.5, 0.85, 0.05, 0xFFFFFFFF, 1, 2)
  local done = (vh.ticks() - tour.began) / (PART_S * 8000)
  vh.draw.rect(0.3, 0.945, 0.4, 0.004, 0xFFFFFF40)
  vh.draw.rect(0.3, 0.945, 0.4 * done, 0.004, 0xFF4FA3FF)
end)
```

<!-- picture: guide-my-year-spring | The street from above with "Early spring" and the bar at a quarter. Setup: step 5 of this page, 14 seconds after Home -->

A mod can have more than one `vh.on_frame`. The gradient goes from clear to dark, so the white text is easy to read in any
weather. The two bars are the year, and how much of it is done.

## What the full mod adds

- Different weather for the early and the late part.
- A white haze in winter, with the field `weather.snow_level`. The game shows no snow on the ground in this version.
- The time of day under the name.
- `start` and `stop` for other mods, with `vh.exports`.

## Try next

- Set `PART_S` to 20 for a slow one.
- Change the `9` and the `8` in step 4 to see other hours. At night the picture can't get bright fast enough, so stay in the day.
- [Drawing](../../docs/wiki/lua-drawing.md) has more for the screen.

## What we tried

- The full mod ran in the game with ViceHook 0.32.0. All eight parts came up in order.
- The season, the clock and the camera went back at the end. The weather took longer: 7 seconds after the end it was still that of the last part.
- The small version on this page was only run in the offline test, not in the game.
