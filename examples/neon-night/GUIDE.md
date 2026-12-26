# How Neon Night is made

This page builds a small version of [Neon Night](README.md): a wet night city in blue and pink, with one key and no game
file changed. It takes four steps, and the mod works after each one.

## What the game has

The game has a list of picture settings that it works out again on every frame, from the weather and the time of day. The files call it the
time cycle. It has the colours, the glow round lights, the exposure (how bright the picture is), the fog and more. The files are in
`common.rpf/data/timecycle/`.

A mod can hold one of these settings at a value of its own. The rest keeps following the weather.

| Setting | What it does | Stock in sunny weather |
| --- | --- | --- |
| `postfx_intensity_bloom` | The glow round lights | 0.15 |
| `global_emissive_scale` | How bright signs and windows are | 1 |
| `minimum_wetness` | How wet the streets are at least | 0 |
| `postfx_color_grading_enabled` | Turns the colour settings on | 0 |
| `postfx_exposure` | How bright the picture is | changes all day |

## Before you start

1. Do [Your first Lua mod](../../docs/wiki/first-lua-mod.md) first, if you haven't. It shows where the folders are and how to load a mod.
2. You need ViceHook 0.32.0 or newer.
3. In `scripts`, make a folder named `my-night` with an empty `main.lua` in it.

Each block of code goes under the one before, at the end of `main.lua`. The full mod uses the Delete key too, so take
`scripts\neon-night` out while you try this one.

## 1. One setting

```lua
local page = vh.page("My Night")

page:action("Wet streets", function() vh.timecycle_var_set("minimum_wetness", 0.9) end)
page:action("Give it back", function() vh.timecycle_var_clear() end)
```

Save, pick **Reload Lua mods** and pick **Wet streets**. The street gets wet and there is no rain.

What the lines do:

- `vh.timecycle_var_set(name, value)` holds a setting at that value until you give it back.
- `vh.timecycle_var_clear()` gives back everything this mod holds. With a name it gives back that one.

## 2. A look

A look is a list of settings, so a table fits.

```lua
local LOOK = {
  postfx_color_grading_enabled = 1,
  postfx_color_grading_shadows_gain_r = 0.95,
  postfx_color_grading_shadows_gain_b = 1.35,
  postfx_color_grading_highlights_gain_r = 1.2,
  postfx_color_grading_highlights_gain_g = 0.88,
  postfx_color_grading_highlights_gain_b = 1.15,
  postfx_color_grading_global_saturation_a = 1.35,
  postfx_intensity_bloom = 0.45,
  global_emissive_scale = 2.5,
  minimum_wetness = 0.9,
}

local function colours()
  for name, value in pairs(LOOK) do
    if not vh.timecycle_var_set(name, value) then vh.log("This game has no " .. name) end
  end
end

page:action("Neon colours", colours)
```

What the lines do:

- `_r`, `_g` and `_b` are red, green and blue. 1 is stock for the gains, so `1.35` is more and `0.88` is less.
- The shadows get more blue and the bright parts get more red and blue, which is pink.
- `postfx_color_grading_enabled` has to be 1. Without it the colour settings do nothing.
- `vh.timecycle_var_set` gives `false` when it can't set one. The log then says which.

## 3. Make it night

```lua
local was = nil

local function stop()
  if not was then return end
  vh.timecycle_var_clear()
  vh.native("CLOCK::PAUSE_CLOCK", false, false)
  vh.native("CLOCK::SET_CLOCK_TIME", was.h, was.m, 0, false)
  was = nil
end

local function start()
  if was then return end
  was = {h = vh.native("CLOCK::GET_CLOCK_HOURS"), m = vh.native("CLOCK::GET_CLOCK_MINUTES")}
  colours()
  vh.native("CLOCK::SET_CLOCK_TIME", 20, 0, 0, false)
  vh.native("CLOCK::PAUSE_CLOCK", true, false)
end

page:action("Night on", start)
page:action("Night off", stop)
vh.on_unload(stop)
```

What the lines do:

- `was` keeps the time from before, so `stop` can put it back. It also says if the night is on.
- The clock is set to 8 PM and stands still.
- `vh.on_unload(stop)` puts all of it back when the mod is reloaded or turned off.

## 4. A bit more light

The night is dark, and a fixed exposure would be wrong for another hour. So read what the game has and add to it.

```lua
local function brighter()
  local this = was
  vh.after(500, function()
    if not was or was ~= this then return end
    local now = vh.timecycle_var("postfx_exposure")
    if now then vh.timecycle_var_set("postfx_exposure", now + 1.0) end
  end)
end

vh.hotkey("DELETE", function()
  if was then return stop() end
  start()
  brighter()
end)
```

<!-- picture: guide-my-night-street | A street with signs at 8 PM, wet ground, blue shadows and pink lights. Setup: step 4 of this page, one second after Delete -->

What the lines do:

- The game needs a moment to work out the picture for the new hour. Half a second later the exposure is the one for 8 PM.
- `vh.timecycle_var(name)` reads the value the game has now.
- `was ~= this` catches the case where you turned it off and on again within that half second.

## What the full mod adds

- Two more looks, Sunset 1986 and Black and white, and a menu item to pick one.
- `start` and `stop` for other mods, with `vh.exports`.

## Try next

- Set `postfx_color_grading_global_saturation_a` to 0. That is black and white.
- Add `postfx_vignette_intensity = 0.5` for dark corners, or `postfx_noise = 0.3` for film grain.
- [The game's state](../../docs/wiki/lua-game.md) has the three time-cycle functions.

## What we tried

- The full mod ran in the game with ViceHook 0.32.0. All three looks came up, and the colour and glow went back to stock after.
- The stock values in the table are the ones in sunny weather. Other weather has its own.
- The small version on this page was only run in the offline test, not in the game.
