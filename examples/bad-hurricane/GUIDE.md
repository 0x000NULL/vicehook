# How Bad Hurricane is made

This page builds a small version of [Bad Hurricane](README.md): a storm that comes in steps, a warning on the screen, and
hurricane days in the game's own autumn. It takes five steps, and the mod works after each one.

## What the game has

The game keeps its weather in two files. vicerpf opens both.

| File | What is in it |
| --- | --- |
| `common.rpf/data/levels/americas/weather.xml` | The 168 weather types, such as `sunny`, `am_heavyrain` and `hurricane`. |
| `data.rpf/data/weatherlists.zmt` | The forecast: 181 days with the weather of each, and 4 seasons with an early and a late part. |

One of the 181 days is called `AUTUMN bad hurricane`. No season lists it, so you never see that day. The last step puts it in.

## Before you start

1. Do [Your first Lua mod](../../docs/wiki/first-lua-mod.md) first, if you haven't. It shows where the folders are and how to load a mod.
2. You need ViceHook 0.32.0 or newer. For step 5 you also need vicerpf 0.12.0 or newer.
   If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
   close the window.
3. In `scripts`, make a folder named `my-storm` with an empty `main.lua` in it.

Each block of code goes under the one before, at the end of `main.lua`. The full mod uses the End key too, so take
`scripts\bad-hurricane` out while you try this one.

## 1. Change the weather

```lua
local function set_weather(name, fade)
  vh.native("MISC::SET_WEATHER_TYPE", vh.joaat(name), true, false, true, fade + 0.0, true, false)
end

local page = vh.page("My Storm")
page:action("Hurricane now", function() set_weather("hurricane", 6) end)
```

Save, pick **Reload Lua mods** and pick **Hurricane now**. The sky changes over 6 seconds.

What the lines do:

- `vh.joaat(name)` turns a name into the number the game uses for it.
- The first `true` makes the weather stay. The `false` after it means "fade, not at once". The third switch gives the sky new clouds.
- `fade` is the seconds. `+ 0.0` makes it a number with a decimal point, because the game wants one there.
- The last two are how the game's own scripts leave them.

The weather stays now. The next step gives it back.

## 2. A storm in steps

```lua
local STEPS = {
  {weather = "am_mixed",         fade = 8,  lasts = 12, text = "Hurricane warning for all of Leonida"},
  {weather = "am_heavyrain",     fade = 10, lasts = 15, text = "Get off the roads"},
  {weather = "am_thunder_storm", fade = 8,  lasts = 15, text = "Landfall in seconds"},
  {weather = "hurricane",        fade = 6},
}

local storm = nil

local function step(n)
  storm.step, storm.since = n, vh.ticks()
  set_weather(STEPS[n].weather, STEPS[n].fade)
  if STEPS[n].lasts then
    storm.timer = vh.after(STEPS[n].lasts * 1000, function() step(n + 1) end)
  end
end

local function stop()
  if not storm then return end
  if storm.timer then vh.cancel(storm.timer) end
  storm = nil
  vh.native("MISC::CLEAR_WEATHER_TYPE_PERSIST")
end

local function toggle()
  if storm then return stop() end
  storm = {}
  step(1)
end

page:action("Start or end the storm", toggle)
vh.hotkey("END", toggle)
vh.on_unload(stop)
```

Press End. Clouds come first, then rain, then thunder, then the hurricane. Press End again to end it.

What the lines do:

- `STEPS` is the whole storm. `lasts` is the seconds until the next step. The hurricane has none, so it stays.
- `storm` is `nil` when nothing runs. That one variable says if the storm is on.
- `vh.after(ms, fn)` runs a function later. `vh.cancel` stops it, so no step comes after you ended the storm.
- `MISC::CLEAR_WEATHER_TYPE_PERSIST` lets the game's own weather come back. It takes about a minute.
- `vh.on_unload(stop)` runs when the mod is reloaded or turned off, so a storm never stays behind.

## 3. The warning on the screen

```lua
vh.on_frame(function()
  local text = storm and STEPS[storm.step].text
  if not text or vh.ticks() - storm.since > 8000 then return end
  vh.draw.rect(0, 0.09, 1, 0.075, 0x120306D0)
  vh.draw.text("NATIONAL WEATHER ALERT", 0.5, 0.099, 0.02, 0xFF6470FF, 1, 2)
  vh.draw.text(text, 0.5, 0.119, 0.034, 0xFFFFFFFF, 1, 2)
end)
```

<!-- picture: guide-my-storm-warning | The red warning bar over the street with "Get off the roads" and rain coming in. Setup: step 3 of this page, 14 seconds after End -->

What the lines do:

- `vh.on_frame` runs on every frame. What you draw is there for that one frame, so you draw it again each time.
- Places go from 0 to 1 over the screen. `0.5` is the middle.
- A colour is red, green, blue and how solid it is, two digits each. `0x120306D0` is a dark red you can see through a little.
- The `1` after the colour centres the text and the `2` is the font.

## 4. Warn about the game's own hurricanes

The game can tell you what comes next.

```lua
local HURRICANES = {[vh.joaat("hurricane")] = true, [vh.joaat("am_hurricane")] = true, [vh.joaat("am_hurricane_au")] = true}
local coming = false

vh.every(2000, function()
  if storm then return end
  local next_type = vh.native("MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME") & 0xFFFFFFFF
  local now = HURRICANES[next_type] == true
  if now and not coming then vh.notify("A hurricane is on its way") end
  coming = now
end)
```

What the lines do:

- `vh.every(2000, fn)` looks every 2 seconds. That is often enough, and it costs almost nothing.
- `& 0xFFFFFFFF` is there because the game can give the number as a negative one, and `vh.joaat` never does.
- `coming` remembers the last answer, so you get one message and not one every 2 seconds.

## 5. Put the lost day in the forecast

This step changes a game file. In the XML that vicerpf makes, a part of a season has a list of days, and each day is the
hash of its name in lowercase:

```powershell
vicerpf hash "autumn bad hurricane"
```

That gives `0x6622FE35`. To see the lists yourself, run this in the game folder:

```powershell
vicerpf convert data.rpf/data/weatherlists.zmt -o D:\look
```

In the XML file it writes under `D:\look`, look for these tags:

| Tag | What it is |
| --- | --- |
| `_0xACEC22BE` | The name of a day. |
| `_0x1B65493E` | The weather of each slot of that day. |
| `_0xC5838BD0` | The hours of each slot. |
| `_0x6678A517` | The list of days of one part of a season. |
| `_0x9C74AC89` | The day of the year of that part. The two autumn parts have 250 and 301. |

[files.json](files.json) puts `0x6622FE35` in 12 places in the two autumn lists: the 4th day and then every 9th. It
replaces a day each time, so the lists keep their length. The storm on that day runs from 4 PM to midnight.

Close the game. From the folder with `make-files.ps1`, run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods bad-hurricane -Out hurricane-files
vicerpf mod install "D:\Games\GTA VI" hurricane-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

The script makes the edit from your own copy of the game. If it doesn't find exactly 12 places, it stops and makes
nothing, so a game update can't give you a broken file.

To take it out: `vicerpf mod uninstall "D:\Games\GTA VI" bad-hurricane`.

## What the full mod adds

- Lightning every 4 to 11 seconds, with `MISC::FORCE_LIGHTNING_FLASH`.
- A bar that blinks.
- **Skip to the hurricane** in the menu.
- `start` and `stop` for other mods, with `vh.exports`.

## Try next

- Change `STEPS`. `am_clear`, `sunny` and `am_mixed` make a storm that clears up by itself.
- Change the `9` in `files.json` to have the days closer together. Change `count` to match.

## What we tried

- The storm ran in the game with ViceHook 0.32.0. Rain went from none to full, and the game's wind value from 1.6 to 29.
- With the file edit we set the game's date to two of the autumn hurricane days. Both had the hurricane at 8:30 PM, with full
  rain. Without the edit those two days were dry. We haven't played up to such a day, and didn't look for the alert.
- The game also ran with the file edit installed by the commands on this page with `--layer larp` (ViceHook 0.35.0). The edits of
  three other example mods were in at the same time.
- The small version on this page was only run in the offline test, not in the game.
