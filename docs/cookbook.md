# Lua cookbook

Short Lua mods for ViceMenu to copy and change, one job each. If you haven't made a mod yet, start with
[your first Lua mod](wiki/first-lua-mod.md). Every recipe is a whole `main.lua`. To try one, make a folder
`scripts\<name>\` beside `ViceMenu.asi`, save the code there as `main.lua`, then pick ViceMenu > Lua mods > Reload
Lua mods. The functions are all in [lua-api.md](lua-api.md).

Most recipes need ViceHook and ViceMenu 0.12.0 or newer. The ones with `vh.on_unload` need 0.16.0. The hotkeys here
are `PAGEUP`, `PAGEDOWN`, the number pad and `F13` to `F24`, since other mods use most F keys. Change them to suit you.

`tools/cookbook-test.lua`, in the source repository, runs every recipe offline in the Lua template's stand-in game. It loads each one, uses
every menu item it makes, presses each hotkey and runs frames, timers and events. CI runs it on each push, so the
code here always runs. `lua.exe` comes from a build of ViceHook ([BUILDING.md](BUILDING.md)). From the repo root:

```bat
build\Release\lua.exe tools\cookbook-test.lua
```

## 1. A page with one item

The smallest mod. It adds a page under ViceMenu > Lua mods with one item that shows a message.

```lua
vh.page("Hello"):action("Say hello", function()
  vh.notify("Hello from Lua!")
end)
```

## 2. An ON/OFF item that works every frame

The toggle keeps a flag, and the frame function does the work while it is on. Turning it off undoes it once.
`vh.on_unload` undoes it when the mod reloads. Without that, god mode would stay on while the item says OFF.

```lua
local god = false

local function set(on)
  vh.native("ENTITY::SET_ENTITY_INVINCIBLE", vh.native("PLAYER::PLAYER_PED_ID"), on)
end

vh.page("God mode"):toggle("Can't be hurt", god, function(on)
  god = on
  if not on then set(false) end
end)

vh.on_frame(function()
  if god then set(true) end
end)

vh.on_unload(function()
  if god then set(false) end
end)
```

## 3. A choice of options

Left and Right pick an option, and the function gets its number. This one sets the most wanted stars you can get.

```lua
local stars = {"0", "1", "2", "3", "4", "5"}

vh.page("Wanted cap"):choice("Most stars", stars, 6, function(i)
  vh.native("PLAYER::SET_MAX_WANTED_LEVEL", i - 1)
  vh.notify("Most stars: " .. (i - 1))
end)
```

## 4. Pages that link to each other

The first page is the one on the Lua mods page. Links reach the others, and `vh.back` goes back one page.

```lua
local main = vh.page("Toolbox")
local player = vh.page("Player")
local world = vh.page("World")
main:link("Player", player)
main:link("World", world)

player:action("Clear wanted level", function()
  vh.native("PLAYER::CLEAR_PLAYER_WANTED_LEVEL", vh.native("PLAYER::PLAYER_PED_ID"))
end)
player:action("Back", vh.back)

world:action("Noon", function() vh.native("CLOCK::SET_CLOCK_TIME", 12, 0, 0, false) end)
world:action("Midnight", function() vh.native("CLOCK::SET_CLOCK_TIME", 0, 0, 0, false) end)
world:action("Back", vh.back)
```

## 5. A page that builds itself again

`page:clear()` empties a page so you can fill it from your own list. This one keeps a short to-do list.

```lua
local page = vh.page("To do")
local list = {}
local build

function build()
  page:clear()
  page:title("To do (" .. #list .. ")")
  page:action("Add a line", function()
    vh.ask_text("New line", "", function(text)
      list[#list + 1] = text
      build()
    end)
  end)
  for i, line in ipairs(list) do
    page:action("Done: " .. line, function()
      table.remove(list, i)
      build()
    end)
  end
end

build()
```

## 6. Ask the player for text

`vh.ask_text` opens ViceMenu's name page. The function gets the text when the player picks Save.

```lua
local name = "Jason"
local page = vh.page("Greeting")

page:action("Set my name", function()
  vh.ask_text("Your name", name, function(text)
    name = text
    vh.notify("Hi " .. name .. "!")
  end)
end)
page:action("Greet me", function() vh.notify("Hi " .. name .. "!") end)
```

## 7. Open your page from a hotkey

`page:open()` shows a page and opens the menu if it is closed.

```lua
local page = vh.page("Quick page")
page:info("Opened with Page Up")
page:action("Close the page", vh.back)

vh.hotkey("PAGEUP", function() page:open() end)
```

## 8. Show live values on a page

An info line can't be used, but you can rebuild it. Here a timer rewrites it twice a second with your position.

```lua
local page = vh.page("Where am I")

vh.every(500, function()
  local p = vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
  page:clear()
  page:info(string.format("X %.1f  Y %.1f  Z %.1f", p.x, p.y, p.z))
end)
```

## 9. Heal on a hotkey

A hotkey runs while the menu is closed. This one fills the player's health.

```lua
vh.hotkey("PAGEDOWN", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local max = vh.native("ENTITY::GET_ENTITY_MAX_HEALTH", me, false)
  vh.native("ENTITY::SET_ENTITY_HEALTH", me, max, nil, false, false)
  vh.notify("Healed")
end)
```

## 10. A hotkey that turns something on and off

Keep the state in a local and flip it on each press. A reload puts it back.

```lua
local ignored = false

vh.hotkey("NUMPAD1", function()
  ignored = not ignored
  vh.native("PLAYER::SET_POLICE_IGNORE_PLAYER", vh.native("PLAYER::PLAYER_PED_ID"), ignored)
  vh.notify(ignored and "Police ignore you" or "Police see you again")
end)

vh.on_unload(function()
  if ignored then vh.native("PLAYER::SET_POLICE_IGNORE_PLAYER", vh.native("PLAYER::PLAYER_PED_ID"), false) end
end)
```

## 11. Let the player bind a key to a menu item

Every action and toggle can have a hotkey, set in ViceMenu by its name `<mod name>: <label>`. So a mod needs no
key of its own. In `scripts\wanted`, this item is `wanted: Clear wanted level`.

```lua
vh.page("Wanted"):action("Clear wanted level", function()
  vh.native("PLAYER::CLEAR_PLAYER_WANTED_LEVEL", vh.native("PLAYER::PLAYER_PED_ID"))
  vh.notify("Wanted level cleared")
end)
```

## 12. Move 10 metres forward

`GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS` turns "10 m in front of me" into a map position.

```lua
vh.hotkey("NUMPAD8", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local ahead = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 10, z = 0})
  vh.native("ENTITY::SET_ENTITY_COORDS", me, ahead, false, false, false, false, -1.0)
end)
```

## 13. Teleport to the waypoint

The waypoint has no height. So the mod holds the player high up until the ground there loads, then asks the game
for the ground's height. That native writes into memory, so it gets buffers, and it is called by its id from
natives.h.

The player is frozen in the air while that runs, so the mod must always let go. `pcall` catches an error, and
`vh.on_unload` covers a reload. Both put the player back where they were.

Since 0.31.0, this recipe finds the ground. In older versions the game can't write its answer into the buffer, so the mod
says "No ground found there" every time and puts you back.

```lua
local GROUND_Z = 0x9CE61954D5D63565  -- MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD

local function groundZ(x, y)
  local z, normal = vh.buffer(8), vh.buffer(32)
  if vh.native(GROUND_Z, {x = x, y = y, z = 1000.0}, z, normal) then return z:f32(0) end
end

local function put(e, x, y, z)
  vh.native("ENTITY::SET_ENTITY_COORDS", e, {x = x, y = y, z = z}, false, false, false, false, -1.0)
end

local undo  -- set while the player hangs in the air
vh.on_unload(function() if undo then undo() end end)

local function go()
  if undo then return end  -- still on the way
  if not vh.native("HUD::IS_WAYPOINT_ACTIVE") then return vh.notify("No waypoint set") end
  local to = vh.native("MAP::_GET_WAYPOINT_COORDS")
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local mover = vh.native("PED::GET_VEHICLE_PED_IS_USING", me, false) or me
  local from = vh.native("ENTITY::GET_ENTITY_COORDS", mover, true)
  local function letGo()
    undo = nil
    vh.native("ENTITY::FREEZE_ENTITY_POSITION", mover, false)
  end
  undo = function()
    letGo()
    put(mover, from.x, from.y, from.z)
  end
  local ok, z = pcall(function()
    vh.native("ENTITY::FREEZE_ENTITY_POSITION", mover, true)
    put(mover, to.x, to.y, 300.0)
    for _ = 1, 50 do  -- up to 5 seconds for the ground to load
      if vh.native("ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY", mover) then break end
      vh.wait(100)
    end
    return groundZ(to.x, to.y)
  end)
  if not undo then return end  -- a reload put the player back meanwhile
  if ok and z then
    letGo()
    put(mover, to.x, to.y, z + 1.0)
  else
    undo()
    if not ok then vh.log(z) end  -- z is the error's text here
    vh.notify(ok and "No ground found there" or "That didn't work, see ViceHook.log")
  end
end

vh.page("Waypoint"):action("Go to the waypoint", function() vh.after(0, go) end)
```

## 14. Save a spot and come back to it

`vh.store` keeps the spot between game sessions, so it is still there after a restart.

```lua
local page = vh.page("Spot")
local function me() return vh.native("PLAYER::PLAYER_PED_ID") end

page:action("Save this spot", function()
  local p = vh.native("ENTITY::GET_ENTITY_COORDS", me(), true)
  vh.store.set("spot", {x = p.x, y = p.y, z = p.z, h = vh.native("ENTITY::GET_ENTITY_HEADING", me())})
  vh.notify("Spot saved")
end)

page:action("Go to the spot", function()
  local s = vh.store.get("spot")
  if not s then return vh.notify("No spot saved yet") end
  vh.native("ENTITY::SET_ENTITY_COORDS", me(), {x = s.x, y = s.y, z = s.z}, false, false, false, false, -1.0)
  vh.native("ENTITY::SET_ENTITY_HEADING", me(), s.h)
end)
```

## 15. Spawn a vehicle and get in

`vh.find_model` turns a spawn-list name into a model key. The new car goes 5 m in front of the player.

```lua
local function spawn(name)
  local key = vh.find_model(name)
  if not key then return vh.notify("No model called " .. name) end
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 5, z = 0})
  local car = vh.spawn_vehicle(key, at, vh.native("ENTITY::GET_ENTITY_HEADING", me))
  if not car then return vh.notify("The game refused " .. name) end
  vh.native("PED::SET_PED_INTO_VEHICLE", me, car, -1)
end

local page = vh.page("Cars")
for _, name in ipairs({"banshee", "ambulance", "rhode"}) do
  page:action("Spawn " .. name, function() spawn(name) end)
end
```

## 16. Spawn a person beside you

The same with `vh.spawn_ped`. The ped walks off on its own.

```lua
local MODEL = "a_m_y_aa_tourist_casual_mixed_mid_00"

vh.page("People"):action("Spawn a tourist", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 2, y = 2, z = 0})
  local key = vh.find_model(MODEL)
  local ped = key and vh.spawn_ped(key, at, 0.0)
  if not ped then return vh.notify("The game refused the model") end
  vh.native("TASK::TASK_WANDER_STANDARD", ped, 10.0, 10)
end)
```

## 17. Place an object

`vh.spawn_object` puts a prop on the map. This one drops a cone 3 m ahead.

```lua
vh.page("Props"):action("Place a cone", function()
  local key = vh.find_model("prop_am_light_cone_01a")
  if not key then return vh.notify("No cone in the spawn lists") end
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 3, z = 0})
  if not vh.spawn_object(key, at) then vh.notify("The game refused the cone") end
end)
```

## 18. Become someone else for a while

`vh.change_model` swaps the player for a new ped. `vh.back_to_own` brings their own character back. Save first,
since missions expect the player's own character. Don't save from the pause menu until they're back: nothing holds that
save, and it can load with the other lead as the player.

```lua
local page = vh.page("Disguise")

page:action("Become a tourist", function()
  local key = vh.find_model("a_m_y_aa_tourist_casual_mixed_mid_00")
  if not key or not vh.change_model(key) then vh.notify("Can't change now (on foot only)") end
end)
page:action("Be myself again", function()
  if not vh.back_to_own() then vh.notify("You already are") end
end)
```

## 19. Repair the car you're in

Each vehicle native takes the vehicle, which `GET_VEHICLE_PED_IS_USING` gives. It's nil on foot.

```lua
local function myCar()
  return vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
end

vh.hotkey("NUMPAD5", function()
  local car = myCar()
  if not car then return vh.notify("Not in a vehicle") end
  vh.native("VEHICLE::SET_VEHICLE_FIXED", car)
  vh.native("VEHICLE::SET_VEHICLE_ENGINE_HEALTH", car, 1000.0)
  vh.native("VEHICLE::SET_VEHICLE_DIRT_LEVEL", car, 0.0)
  vh.notify("Repaired")
end)
```

## 20. Put the car back on its wheels

Keep the heading and set the other two angles to 0.

```lua
vh.page("Flip"):action("Flip my car", function()
  local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
  if not car then return vh.notify("Not in a vehicle") end
  local r = vh.native("ENTITY::GET_ENTITY_ROTATION", car, 2)
  vh.native("ENTITY::SET_ENTITY_ROTATION", car, {x = 0, y = 0, z = r.z}, 2, true)
end)
```

## 21. Name the car you're in

`vh.model_key` gives the whole 64-bit key, and `vh.model_name` finds its spawn-list name.

```lua
vh.page("What car"):action("What am I driving?", function()
  local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
  if not car then return vh.notify("Not in a vehicle") end
  local key = vh.model_key(car)
  local name = vh.model_name(key)
  vh.notify((name or "Unknown") .. string.format(" (0x%X)", key))
end)
```

## 22. Copy a car's parts to a new one

`vh.vehicle_parts` lists the parts. The copy loses the parts the list lacks, then gets the list.

```lua
local saved

local page = vh.page("Part copier")
page:action("Copy my car", function()
  local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
  if not car then return vh.notify("Not in a vehicle") end
  local parts, full = vh.vehicle_parts(car)
  saved = {model = vh.model_key(car), parts = parts}
  vh.notify(#parts .. " parts copied" .. (full and "" or " (only those set through ViceMenu)"))
end)

page:action("Spawn the copy", function()
  if not saved then return vh.notify("Copy a car first") end
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 4, y = 0, z = 0})
  local copy = vh.spawn_vehicle(saved.model, at, 0.0)
  if not copy then return vh.notify("The game refused the model") end
  local want = {}
  for _, id in ipairs(saved.parts) do want[id] = true end
  for _, id in ipairs((vh.vehicle_parts(copy))) do
    if not want[id] then vh.remove_part(copy, id) end
  end
  for _, id in ipairs(saved.parts) do vh.add_part(copy, id) end
end)
```

## 23. Add a part by its id

Type a part id (decimal or `0x...`) and it goes on the car you're in.

```lua
vh.page("Add a part"):action("Type a part id", function()
  local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
  if not car then return vh.notify("Not in a vehicle") end
  vh.ask_text("Part id", "", function(text)
    local id = math.tointeger(tonumber(text))
    if not id then return vh.notify("Not a number: " .. text) end
    vh.notify(vh.add_part(car, id) and "Part added" or "No such part")
  end)
end)
```

## 24. Give a few weapons

`vh.give_weapon` takes a `WEAPONSPEC_` name or its hash, as ViceMenu's weapon list has them.

```lua
local KIT = {
  "WEAPONSPEC_PISTOL_SERVICE_DEFAULT",
  0xE33BF980,  -- Shotgun
  0xA13BCF8E,  -- Assault Rifle
}

vh.page("Kit"):action("Give my kit", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  for _, weapon in ipairs(KIT) do vh.give_weapon(me, weapon) end
  vh.notify("Kit given")
end)
```

## 25. Never reload

Some settings only last a frame, so the mod sets them each frame while the toggle is on.

```lua
local on = false

vh.page("Ammo"):toggle("Never reload", on, function(v)
  on = v
  if not v then
    vh.native("WEAPON::SET_PED_INFINITE_AMMO_CLIP", vh.native("PLAYER::PLAYER_PED_ID"), false)
  end
end)

vh.on_frame(function()
  if on then vh.native("WEAPON::SET_PED_INFINITE_AMMO_CLIP", vh.native("PLAYER::PLAYER_PED_ID"), true) end
end)

vh.on_unload(function()
  if on then vh.native("WEAPON::SET_PED_INFINITE_AMMO_CLIP", vh.native("PLAYER::PLAYER_PED_ID"), false) end
end)
```

## 26. Set the time of day

`SET_CLOCK_TIME` takes hours, minutes and seconds.

```lua
local hours = {"06:00", "12:00", "18:00", "22:00"}

vh.page("Clock"):choice("Time", hours, 2, function(i)
  local h = tonumber(hours[i]:sub(1, 2))
  vh.native("CLOCK::SET_CLOCK_TIME", h, 0, 0, false)
end)
```

## 27. Stop the clock

`PAUSE_CLOCK` holds the time of day where it is. A reload starts the clock again.

```lua
local stopped = false

vh.page("Clock stop"):toggle("Stop the clock", stopped, function(on)
  stopped = on
  vh.native("CLOCK::PAUSE_CLOCK", on, false)
end)

vh.on_unload(function()
  if stopped then vh.native("CLOCK::PAUSE_CLOCK", false, false) end
end)
```

## 28. Change the weather

The weather natives take a hash of the weather's name. `vh.joaat` makes it. Called like this, the weather changes at
once and stays until you pick "Back to normal". After that it takes about a minute before the game decides again.

```lua
local NAMES = {"Sunny", "Fog", "Heavy rain", "Thunderstorm", "Hurricane"}
local TYPES = {"sunny", "fog", "am_heavyrain", "am_thunder_storm", "hurricane"}

local page = vh.page("Weather")

page:choice("Weather", NAMES, 1, function(i)
  vh.native("MISC::SET_WEATHER_TYPE", vh.joaat(TYPES[i]), true, true, true, 0.0, true, false)
end)

page:action("Back to normal", function()
  vh.native("MISC::CLEAR_WEATHER_TYPE_PERSIST")
  vh.notify("The game picks the weather again in about a minute")
end)
```

## 29. Slow motion

`SET_TIME_SCALE` slows the game. 1.0 is normal speed. The mod sets it each frame while it is slow, so it holds even if
something else sets the speed.

```lua
local scales = {1.0, 0.5, 0.25}
local at = 1

vh.hotkey("NUMPAD0", function()
  at = at % #scales + 1
  if at == 1 then vh.native("MISC::SET_TIME_SCALE", 1.0) end
  vh.notify(string.format("Speed %d%%", scales[at] * 100))
end)

vh.on_frame(function()
  if at ~= 1 then vh.native("MISC::SET_TIME_SCALE", scales[at]) end
end)

vh.on_unload(function()
  if at ~= 1 then vh.native("MISC::SET_TIME_SCALE", 1.0) end
end)
```

## 30. A speedometer

Draw in `vh.on_frame`. What you draw shows for one frame, so draw it every frame.

```lua
vh.on_frame(function()
  local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
  if not car then return end
  local kmh = vh.native("ENTITY::GET_ENTITY_SPEED", car) * 3.6
  vh.draw.rect(0.85, 0.88, 0.12, 0.06, 0x000000A0)
  vh.draw.text(string.format("%d km/h", math.floor(kmh + 0.5)), 0.91, 0.895, 0.03, 0xFFFFFFFF, 1)
end)
```

## 31. The game's clock on screen

`GET_CLOCK_HOURS` and `GET_CLOCK_MINUTES` give the time in the game.

```lua
vh.on_frame(function()
  local h = vh.native("CLOCK::GET_CLOCK_HOURS")
  local m = vh.native("CLOCK::GET_CLOCK_MINUTES")
  vh.draw.text(string.format("%02d:%02d", h, m), 0.98, 0.02, 0.03, 0xFFFFFFFF, 2, 2)
end)
```

## 32. A crosshair

Two short lines in the middle of the screen. Width is a fraction of the window's height.

```lua
local shown = true
vh.hotkey("F13", function() shown = not shown end)

vh.on_frame(function()
  if not shown then return end
  vh.draw.line(0.495, 0.5, 0.505, 0.5, 0.002, 0xFFFFFFC0)
  vh.draw.line(0.5, 0.49, 0.5, 0.51, 0.002, 0xFFFFFFC0)
end)
```

## 33. An arrow that shows your heading

`vh.draw.poly` fills a shape from a list of points. The arrow turns with the player.

```lua
vh.on_frame(function()
  local h = vh.native("ENTITY::GET_ENTITY_HEADING", vh.native("PLAYER::PLAYER_PED_ID"))
  local cx, cy, r = 0.5, 0.08, 0.03
  local function at(a, d) return cx - math.sin(h + a) * d, cy - math.cos(h + a) * d * 1.7 end
  local x1, y1 = at(0, r)
  local x2, y2 = at(2.5, r)
  local x3, y3 = at(-2.5, r)
  vh.draw.poly({x1, y1, x2, y2, x3, y3}, 0xFF8000FF)
end)
```

## 34. A picture from the mod's folder

Load the picture once with `vh.texture`, then draw it each frame. Put `logo.png` in the mod's folder.

```lua
local logo = vh.texture("logo.png")
if not logo then vh.log("logo.png is not in the mod's folder") end

vh.on_frame(function()
  if logo then vh.draw.image(logo, 0.02, 0.02, 0.08, 0, 0.9) end
end)
```

## 35. A banner that fits its text

`vh.text_width` and `vh.text_height` (since 0.32.0) measure text, so the box around it fits. Measure each frame, since the
window can change size.

```lua
local text = "Welcome to Leonida"

vh.on_frame(function()
  local size = 0.035
  local w, h = vh.text_width(text, size), vh.text_height(text, size)
  if w == 0 or not h then return end
  vh.draw.rect(0.5 - w / 2 - 0.01, 0.1, w + 0.02, h + 0.02, 0x101418C0)
  vh.draw.text(text, 0.5, 0.11, size, 0xFFFFFFFF, 1)
end)
```

## 36. A window of widgets on a hotkey

Draw the window each frame while it is open. When it closes, `vh.ui.focus(nil)` gives the keys back to the game. The
box keeps working while the window is closed, until you untick it or the mod reloads.

```lua
local open = false
local s = {god = false, hour = 12}

local function setGod(on)
  vh.native("ENTITY::SET_ENTITY_INVINCIBLE", vh.native("PLAYER::PLAYER_PED_ID"), on)
end

vh.hotkey("F14", function()
  open = not open
  if not open then vh.ui.focus(nil) end
end)

vh.on_frame(function()
  if s.god then setGod(true) end
  if not open then return end
  open = vh.ui.window("Quick tools", 0.05, 0.2, 0.25, function()
    local was = s.god
    s.god = vh.ui.checkbox("Can't be hurt", s.god)
    if was and not s.god then setGod(false) end
    s.hour = vh.ui.slider("Hour", s.hour, 0, 23, 1)
    if vh.ui.button("Set the time") then vh.native("CLOCK::SET_CLOCK_TIME", s.hour, 0, 0, false) end
  end)
  if not open then vh.ui.focus(nil) end
end)

vh.on_unload(function()
  if s.god then setGod(false) end
end)
```

## 37. A settings page in one table

`vh.settings` makes the page, keeps the values and hands them back. Read them where you use them.

```lua
local cfg = vh.settings({
  {key = "clock", label = "Show the clock", default = true},
  {key = "size", label = "Text size", default = 0.03, min = 0.02, max = 0.05, step = 0.01},
  {key = "corner", label = "Corner", default = "Right", options = {"Left", "Right"}},
}, function(key, value) vh.log(key .. " is now " .. tostring(value)) end)

vh.on_frame(function()
  if not cfg.clock then return end
  local text = string.format("%02d:%02d", vh.native("CLOCK::GET_CLOCK_HOURS"), vh.native("CLOCK::GET_CLOCK_MINUTES"))
  local right = cfg.corner == "Right"
  vh.draw.text(text, right and 0.98 or 0.02, 0.02, cfg.size, 0xFFFFFFFF, right and 2 or 0)
end)
```

## 38. Count something across game sessions

`vh.store` writes `store.json` in the mod's folder. Don't call `set` every frame.

```lua
local deaths = vh.store.get("deaths", 0)

vh.on("player_died", function()
  deaths = deaths + 1
  vh.store.set("deaths", deaths)
  vh.notify("Deaths so far: " .. deaths)
end)

vh.page("Deaths"):action("Reset the count", function()
  deaths = 0
  vh.store.delete("deaths")
end)
```

## 39. Save a table as JSON in a file

`vh.json.encode` makes text and `vh.write_file` saves it in the mod's folder. `vh.json.decode` reads it back.

```lua
local page = vh.page("Snapshot")

page:action("Write snapshot.json", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local p = vh.native("ENTITY::GET_ENTITY_COORDS", me, true)
  local data = {time = os.date("%Y-%m-%d %H:%M"), pos = {p.x, p.y, p.z},
                health = vh.native("ENTITY::GET_ENTITY_HEALTH", me)}
  vh.write_file("snapshot.json", vh.json.encode(data))
  vh.notify("Saved")
end)

page:action("Read it back", function()
  local data, why = vh.json.decode(vh.read_file("snapshot.json") or "")
  if not data then return vh.notify("No snapshot: " .. why) end
  vh.notify("Saved at " .. data.time .. " with health " .. data.health)
end)
```

## 40. Read a settings file you edit by hand

A plain `key = value` file is easy to edit in Notepad. Missing keys keep their defaults.

```lua
local cfg = {greeting = "Welcome back", seconds = 5}

local text = vh.read_file("config.txt")
if not text then
  vh.write_file("config.txt", "greeting = Welcome back\nseconds = 5\n")
else
  for key, value in text:gmatch("(%w+)%s*=%s*([^\r\n]*)") do
    if cfg[key] ~= nil then cfg[key] = tonumber(value) or value end
  end
end

vh.after(math.floor(cfg.seconds * 1000), function() vh.notify(cfg.greeting) end)
```

## 41. Log your route to a CSV file

A timer adds a row each second. The file is written when you stop, not each second.

```lua
local rows, timer = {}, nil
local page = vh.page("Route log")

page:action("Start", function()
  if timer then return end
  rows = {"seconds,x,y,z"}
  local start = vh.ticks()
  timer = vh.every(1000, function()
    local p = vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
    rows[#rows + 1] = string.format("%d,%.2f,%.2f,%.2f", (vh.ticks() - start) // 1000, p.x, p.y, p.z)
  end)
end)

page:action("Stop and save", function()
  if not timer then return end
  vh.cancel(timer)
  timer = nil
  vh.write_file("route.csv", table.concat(rows, "\n") .. "\n")
  vh.notify((#rows - 1) .. " rows saved")
end)
```

## 42. Do something later

`vh.after` runs a function once, some milliseconds from now.

```lua
vh.page("Later"):action("Remind me in 10 seconds", function()
  vh.after(10000, function() vh.notify("Ten seconds are up") end)
end)
```

## 43. Repeat until turned off

`vh.every` repeats, and `vh.cancel` stops it. This one repairs your car every 2 seconds.

```lua
local timer

vh.page("Auto repair"):toggle("Repair every 2 s", false, function(on)
  if timer then vh.cancel(timer) timer = nil end
  if not on then return end
  timer = vh.every(2000, function()
    local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
    if car then vh.native("VEHICLE::SET_VEHICLE_FIXED", car) end
  end)
end)
```

## 44. A countdown that waits between steps

`vh.wait` pauses a timer's function and goes on later. The game keeps running meanwhile.

```lua
vh.page("Race start"):action("Count down", function()
  vh.after(0, function()
    for i = 3, 1, -1 do
      vh.notify(tostring(i))
      vh.wait(1000)
    end
    vh.notify("Go!")
  end)
end)
```

## 45. React to the game's events

ViceHook sends events when things happen in the game. `vh.on` gets them in the next frame.

```lua
vh.on("wanted_changed", function(_, v)
  if v.level > v.was then vh.notify("Wanted level " .. v.level) end
end)

vh.on("entered_vehicle", function()
  local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
  if car then vh.native("VEHICLE::SET_VEHICLE_DIRT_LEVEL", car, 0.0) end
end)

vh.on("player_spawned", function() vh.notify("Back on your feet") end)
```

## 46. Talk to other mods with events

`vh.emit` sends a value to every mod and plugin. Start your event names with your mod's name so they don't clash.

```lua
vh.page("Bus"):action("Say hi to other mods", function()
  vh.emit("bus-demo:hello", {from = vh.mod.name, at = vh.ticks()})
end)

vh.on("bus-demo:hello", function(_, v)
  vh.notify(v.from .. " said hi")
end)
```

## 47. Offer functions to other mods

`vh.exports` shares functions, and `vh.import` calls another mod's. Values go across as copies.

```lua
local visits = 0
vh.exports.visit = function() visits = visits + 1 return visits end

vh.page("Exports"):action("Call the bank mod", function()
  local bank = vh.import("bank")
  if not bank then return vh.notify("The bank mod is not installed") end
  vh.notify("The bank has " .. bank.deposit(100))
end)
```

## 48. Put a marker on the map

`vh.marker_add` puts your own marker on the map and minimap. It goes away when the mod reloads.

```lua
local marker
local page = vh.page("Marker")

page:action("Mark this spot", function()
  local p = vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
  if marker then vh.marker_remove(marker) end
  marker = vh.marker_add(p, "objective")
end)
page:action("Remove the mark", function()
  if marker then vh.marker_remove(marker) marker = nil end
end)
```

## 49. A marker that follows your car

`vh.marker_add_for` sticks a marker to an entity, so you can find the car on the map.

```lua
local marker

vh.on("left_vehicle", function()
  local car = vh.native("PLAYER::GET_PLAYERS_LAST_VEHICLE")
  if marker then vh.marker_remove(marker) end
  marker = car and vh.marker_add_for(car, "friendly")
end)

vh.on("entered_vehicle", function()
  if marker then vh.marker_remove(marker) marker = nil end
end)
```

## 50. A tile on the phone

`vh.phone_app_add` puts a tile on the phone's home screen. The game has no name or screen for it, so the mod draws them
itself on the phone's own screen with `vh.phone.show` (see Phone tiles in PLUGINS.md). [examples/phone-app](../examples/phone-app)
does it in a plugin with `phoneScreenShow`, with no UI mod. `vh.phone_app_shown` says how often the phone showed the tile.

```lua
local APP = vh.joaat("cookbookapp")  -- any id no game app has
local ICON = 0x7F76BAFA77B67264      -- APP_ICON_DEFAULT, the game's grey tile picture

vh.phone_app_add(APP, ICON)

vh.page("Phone"):action("How often was it shown?", function()
  vh.notify("Shown " .. (vh.phone_app_shown(APP) or 0) .. " times")
end)
```

Recipe 74 puts a red dot on the tile.

## 51. Do something while a key is held

`vh.key_down` is true while the key is down. Hold Numpad 9 to push the car forward.
Since 0.32.0 the names `SHIFT`, `CTRL`, `ALT` and `LBUTTON` work too.

```lua
vh.on_frame(function()
  if not vh.key_down("NUMPAD9") then return end
  local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
  if car then
    vh.native("VEHICLE::SET_VEHICLE_FORWARD_SPEED", car, vh.native("ENTITY::GET_ENTITY_SPEED", car) + 1.0, false)
  end
end)
```

## 52. See every key

`vh.on_key` gets each key that goes down or up, by its name. This one shows the last key pressed.

```lua
local last = "none"

vh.on_key(function(key, down)
  if down then last = key end
end)

vh.on_frame(function()
  vh.draw.text("Last key: " .. last, 0.02, 0.95, 0.025, 0xFFFFFFFF)
end)
```

## 53. Read the pad

`vh.pad` gives the buttons and sticks, or nil with no pad. This draws a dot where the left stick points.

```lua
vh.on_frame(function()
  local pad = vh.pad()
  if not pad then return end
  vh.draw.rect(0.88, 0.7, 0.08, 0.14, 0x00000080)
  vh.draw.rect(0.92 + pad.lx * 0.035 - 0.004, 0.77 - pad.ly * 0.06 - 0.007, 0.008, 0.014,
               pad.a and 0x2EE6D6FF or 0xFFFFFFFF)
end)
```

## 54. Follow the mouse

`vh.mouse` gives the cursor in 0 to 1 of the window. Each click leaves a dot, up to 20.

```lua
local dots, wasDown = {}, false

vh.on_frame(function()
  local m = vh.mouse()
  if not m or not m.inside then return end
  if m.left and not wasDown and #dots < 20 then dots[#dots + 1] = {m.x, m.y} end
  wasDown = m.left
  for _, d in ipairs(dots) do vh.draw.rect(d[1] - 0.003, d[2] - 0.005, 0.006, 0.01, 0xFF8000FF) end
  vh.draw.rect(m.x - 0.002, m.y - 0.003, 0.004, 0.006, 0xFFFFFFFF)
end)
```

## 55. Keep a key from the game

`vh.block_input` keeps a key from the game for one frame, so call it every frame you need it.

```lua
local block = false

vh.page("Key block"):toggle("Keep Tab from the game", block, function(on) block = on end)

vh.on_frame(function()
  if block then vh.block_input("TAB") end
end)
```

## 56. Read a native's results from a buffer

Some natives write their answers into memory. Give them a `vh.buffer` and read it after. This one asks for the
weather, by its id from natives.h. A weather that isn't in the list shows as a number.

```lua
local WEATHER_STATE = 0xCBD0EB0DF539864D  -- MISC::GET_CURR_WEATHER_STATE
local NAMES = {}
for _, n in ipairs({"am_sunny", "am_clear", "am_fog", "am_heavyrain", "am_thunder_storm", "am_hurricane"}) do
  NAMES[vh.joaat(n)] = n
end

vh.page("Weather now"):action("What is the weather?", function()
  local from, to, mix = vh.buffer(8), vh.buffer(8), vh.buffer(8)
  vh.native(WEATHER_STATE, from, to, mix)
  local a, b = from:u32(0), to:u32(0)
  vh.notify(string.format("%s, turning %d%% into %s", NAMES[a] or string.format("0x%08X", a),
    math.floor(mix:f32(0) * 100), NAMES[b] or string.format("0x%08X", b)))
end)
```

## 57. Catch an error so the mod stays on

An error turns the mod off. A native the running game can't handle is an error too, so `pcall` it when unsure.

```lua
vh.page("Safe call"):action("Read the wanted cap", function()
  local ok, result = pcall(vh.native, "PLAYER::GET_MAX_WANTED_LEVEL")
  if ok then
    vh.notify("Most stars: " .. result)
  else
    vh.notify("This game can't tell: " .. tostring(result))
  end
end)
```

## 58. Keep values through a reload

ViceMenu reloads a mod when you save its files. `vh.keep` holds a value through that, and `vh.kept` gives it back.

```lua
local laps = vh.kept("laps") or 0

vh.page("Laps"):action("Add a lap", function()
  laps = laps + 1
  vh.keep("laps", laps)
  vh.notify("Laps: " .. laps)
end)
```

## 59. Do something once per game run

`vh.session()` changes only when the game starts again, so a reload doesn't repeat the job.

```lua
if vh.kept("greeted") ~= vh.session() then
  vh.keep("greeted", vh.session())
  vh.after(3000, function() vh.notify("Have a good session!") end)
end
```

## 60. Run on older versions too

`vh.has` checks for a function before you use it, so the mod still loads on an older ViceMenu. `vh.has` came in
0.12.0 too, so check that it is there first.

```lua
local page = vh.page("Version check")
page:info("ViceHook " .. vh.version())

if vh.has and vh.has("draw.text") then
  vh.on_frame(function() vh.draw.text("New drawing works", 0.02, 0.5, 0.02, 0xFFFFFFFF) end)
else
  page:info("This ViceMenu can't draw. Update to 0.12.0 for that.")
end
```

## 61. See how long your mod takes

`vh.perf` gives your mod's time per frame in ms. Keep it well under 5 ms.

```lua
vh.page("Timing"):action("Show my time", function()
  local avg, most = vh.perf()
  vh.notify(string.format("%.2f ms a frame, %.2f ms at most", avg, most))
end)
```

## 62. Keep a value on a ped

A ped's blackboard holds values by name. Pass -1 as the last argument. It isn't a time in milliseconds: a value set
with 1000 was still there 45 seconds later, so remove yours when you're done. The `_GET_PED_BLACKBOARD_` getters don't see it.

```lua
local KEY = vh.joaat("my_mod_mood")
local page = vh.page("Blackboard")

page:action("Set it to 2.5", function()
  vh.native("PED::_SET_PED_BLACKBOARD_FLOAT", vh.native("PLAYER::PLAYER_PED_ID"), KEY, 2.5, -1)
end)
page:action("Read it", function()
  vh.notify("Mood: " .. tostring(vh.native("PED::GET_PED_BLACKBOARD_SCRIPT_FLOAT", vh.native("PLAYER::PLAYER_PED_ID"), KEY)))
end)
page:action("Remove it", function()
  vh.native("PED::_REMOVE_PED_BLACKBOARD_FLOAT", vh.native("PLAYER::PLAYER_PED_ID"), KEY)
end)
```

## 63. Delete what you spawned

`vh.delete_entity` deletes a car, a ped or an object. Since 0.31.0. Keep what you spawn in a list, so you only delete
your own.

```lua
local cones = {}
local page = vh.page("My cones")

page:action("Place a cone", function()
  local key = vh.find_model("prop_am_light_cone_01a")
  if not key then return vh.notify("No cone in the spawn lists") end
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 3, z = 0})
  cones[#cones + 1] = vh.spawn_object(key, at)
end)

page:action("Delete my cones", function()
  local gone = 0
  for _, cone in ipairs(cones) do
    if vh.delete_entity(cone) then gone = gone + 1 end
  end
  cones = {}
  vh.notify("Deleted " .. gone .. " cones")
end)
```

## 64. A mission in a few lines

`require("mission")` runs a list of steps and shows the one you're on. Since 0.31.0.

```lua
local mission = require("mission")

vh.page("Mission"):action("Start", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local ahead = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 20, z = 0})
  mission.start{
    title = "Errand",
    mission.reach("Walk to the spot", ahead, 3, {limit = 60000}),
    mission.wait("Hold on", 3000),
    on_done = function() vh.notify("Done!") end,
    on_fail = function(why) vh.notify("Failed: " .. why) end,
  }
end)
```

## 65. See your mod's positions, areas and entities in the world

`require("debugdraw")` draws in the world. This one marks a car, and the 5 m round the spot it was put at. F15 turns it on and off.
Since 0.31.0.

```lua
local dd = require("debugdraw")
local GREEN = 0x5CE07AFF
local spot, car

vh.page("Debug view"):action("Put a car 10 m ahead", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  spot = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 10, z = 0})
  if car then vh.delete_entity(car) end
  local model = vh.find_model("banshee")
  car = model and vh.spawn_vehicle(model, spot, 0)
  dd.show(true)
end)

vh.hotkey("F15", function() dd.show() end)

vh.on_frame(function()
  if not (dd.shown() and spot) then return end
  dd.sphere(spot, 5, GREEN)
  dd.text(spot, "the spot", GREEN)
  dd.entity(car, nil, {box = true})
end)
```

## 66. Send a ped somewhere and know when it gets there

`require("nav")` watches the ped for you. This one walks 30 m, with a marker on the map until it ends. `nav.drive` does the same for a car.
Since 0.31.0.

```lua
local nav = require("nav")
local ped, trip

vh.page("Walker"):action("Send a ped 30 m ahead", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local function ahead(metres)
    return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = metres, z = 0})
  end
  if ped then vh.delete_entity(ped) end
  local model = vh.find_model("a_m_y_aa_tourist_casual_mixed_mid_00")
  ped = model and vh.spawn_ped(model, ahead(3), 0)
  local why
  trip, why = nav.walk(ped, ahead(30), {
    marker = true,
    timeout_ms = 60000,  -- give up after a minute
    on_end = function(_, state, reason)
      vh.notify(state == "arrived" and "There!" or "It didn't get there: " .. (reason or state))
    end,
  })
  if not trip then vh.notify("It can't go: " .. why) end
end)

vh.hotkey("F15", function() if trip then trip:stop() end end)
```

## 67. Show a timer, a bar and a question

`require("hudkit")` has the pieces of a HUD. This one asks first, then gives you a minute to walk 200 m. The bar fills as you go.
F16 asks. Since 0.31.0.

```lua
local hudkit = require("hudkit")
local from, bar, timer

local function stop(text)
  bar:remove()
  timer:remove()
  bar = nil
  hudkit.toast(text)
end

local function place()
  return vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
end

vh.hotkey("F16", function()
  if bar then return end
  hudkit.ask("Walk 200 m in a minute?", function(yes)
    if not yes or bar then return end
    from = place()
    bar = hudkit.bar("Distance", 0)
    timer = hudkit.timer("Time left", 60, function() stop("Too slow") end)
  end)
end)

vh.on_frame(function()
  if not bar then return end
  local at = place()
  local gone = math.sqrt((at.x - from.x) ^ 2 + (at.y - from.y) ^ 2)
  bar:set(gone / 200)
  if gone >= 200 then stop("You made it") end
end)
```

## 68. A bodyguard who fights whoever comes near

`require("npc")` gives you characters that take orders. F15 brings a bodyguard who comes with you and an enemy 25 m ahead. The bodyguard
goes for the enemy when you get within 12 m of it. Since 0.31.0.

```lua
local npc = require("npc")
local guard, enemy
local starting = false
local GUN = 0x29EB8AE0

local function ahead(metres)
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = metres, z = 0})
end

vh.hotkey("F15", function()
  if starting then return end
  starting = true  -- a spawn takes a few frames
  if guard then guard:remove() end
  if enemy then enemy:remove() end
  guard = npc.spawn("s_m_x_aa_privatesecurityhighend_00", ahead(-2), {side = "friend", weapon = GUN})
  enemy = npc.spawn("a_m_y_aa_tourist_casual_mixed_mid_00", ahead(25), {
    side = "enemy", weapon = GUN, near = 12,
    on_near = function(who) if guard then guard:fight(who) end end,
    on_death = function() if guard then guard:follow("player") end end,
  })
  if guard then guard:follow("player") end
  if enemy then enemy:stay() end
  starting = false
end)
```

## 69. Show your HUD only while the player is free

`vh.game_state()` says what is in the way: a loading screen, a fade, a cutscene, a menu and more. This one draws a line of text
while the player is free, and F16 says what is in the way now. Since 0.32.0.

```lua
vh.phone.is_open()  -- starts the watching, so the phone counts too

vh.on_frame(function()
  local s = vh.game_state()
  if s and (s.free or s.reason == "menu" and not s.not_ready) then  -- "menu": a mod's menu is open, and the HUD may stay
    vh.draw.text("Free to go", 0.02, 0.5, 0.02, 0xFFFFFFFF)
  end
end)

vh.hotkey("F16", function()
  local s, why = vh.game_state()
  vh.notify(not s and why or s.free and "You're free" or "Not now: " .. s.reason)
end)
```

## 70. Find what is near the player

`vh.nearby` lists the peds, vehicles or objects within a radius of a point, nearest first. This one names the nearest car, and clears the
cars within 15 m, but not one another mod has tagged. It leaves out what the game has given no script handle, so some traffic can be missed.
Objects have the most to go through, up to 27,500: call it once a frame and keep the list, not in a loop. Since 0.32.0.
To remember something about one of them, use it as a table key: `seen[car] = true`. Since 0.34.0. Before that only `seen[tostring(car)]` works.

```lua
local function here()
  return vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
end

local page = vh.page("Near me")

page:action("Name the nearest car", function()
  local cars, why = vh.nearby("vehicle", here(), 50)
  if not cars then return vh.notify("Can't look: " .. why) end
  if not cars[1] then return vh.notify("No car within 50 m") end
  vh.notify(vh.model_name(vh.model_key(cars[1])) or "A car that is in no list")
end)

page:action("Clear the cars within 15 m", function()
  local gone = 0
  for _, car in ipairs(vh.nearby("vehicle", here(), 15) or {}) do
    if not vh.entity_owner(car) and vh.delete_entity(car) then gone = gone + 1 end
  end
  vh.notify("Cleared " .. gone)
end)
```

## 71. See what the camera looks at

A ray from the camera, 100 m ahead. The place it hits gets a label on the screen. Since 0.32.0.

```lua
local on = false
vh.hotkey("F16", function() on = not on end)

vh.on_frame(function()
  if not on then return end
  local at, turn = vh.native("CAM::GET_GAMEPLAY_CAM_COORD"), vh.native("CAM::GET_GAMEPLAY_CAM_ROT", 2)
  local flat = math.cos(turn.x) * 100  -- the turn is in radians
  local far = {x = at.x - math.sin(turn.z) * flat, y = at.y + math.cos(turn.z) * flat, z = at.z + math.sin(turn.x) * 100}
  local hit = vh.raycast(at, far)  -- goes through the player's own ped
  if not hit then return end
  local x, y = vh.world_to_screen(hit.pos)
  if not x then return end
  local name = hit.entity and (vh.model_name(vh.model_key(hit.entity)) or "an entity") or "the map"
  vh.draw.text(name, x, y, 0.03, 0xFFFFFFFF, 1)
end)
```

From a C++ plugin, in your script's tick:

```cpp
VhRayHit hit;
const Vector3 from = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
const Vector3 to = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(PLAYER::PLAYER_PED_ID(), Vector3{0, 50, 0, 0});
if (raycast(&from, &to, VH_RAY_ALL, PLAYER::PLAYER_PED_ID(), VH_RAY_GLASS_STOPS, &hit) == 1) {
    float x, y;
    if (worldToScreen(&hit.pos, &x, &y)) { /* draw at x, y */ }
}
```

## 72. A menu of every weapon in the game

`vh.weapons` lists the game's weapons with their names. The first time it gives nil and `"pending"` for a few seconds, so ask again.
Since 0.32.0.

```lua
local page = vh.page("Every weapon")

local function fill()  -- false while the list isn't ready
  local list, why = vh.weapons()
  if not list and why == "pending" then return false end
  if not list then
    page:info("No list: " .. why)
    return true
  end
  for _, w in ipairs(list) do
    if w.name ~= "" then
      page:action(w.name, function() vh.give_weapon(vh.native("PLAYER::PLAYER_PED_ID"), w.hash) end)
    end
  end
  return true
end

if not fill() then
  local timer
  timer = vh.every(1000, function()
    if fill() then vh.cancel(timer) end
  end)
end
```

To find one by name, use `vh.find_weapon("Pistol")`. The names follow the game's language, so a mod for everyone is safer with the hash.

## 73. Pose a ped with one call

`vh.bones` changes many bones in the same frame. This one bends both elbows and makes the hands bigger. F16 turns it on and
off. Since 0.32.0.

```lua
local posed = false

vh.hotkey("F16", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  if posed then
    vh.bone_rotation_clear(me)
    vh.bone_transform_clear(me)
    posed = false
    return
  end
  local done, refused = vh.bones(me, {
    {bone = "SKEL_L_FOREARM", rot = {0, 0, 80}},
    {bone = "SKEL_R_FOREARM", rot = {0, 0, 80}},
    {bone = "SKEL_L_HAND", scale = {2, 2, 2}},
    {bone = "SKEL_R_HAND", scale = {2, 2, 2}},
  })
  if not done then return vh.notify("No bones here: " .. refused) end
  posed = done > 0
  vh.notify("Set " .. done .. " bones, refused " .. #refused)
end)
```

## 74. A red dot on your phone tile

`vh.phone_app_badge` puts the red dot on the mod's own tile, as the game does for a new text. The tile gets it 30 seconds
after the mod loads and loses it when the player selects the tile. Since 0.33.0.

```lua
local APP = vh.joaat("cookbookapp")

vh.phone_app_add(APP, 0x7F76BAFA77B67264)
vh.phone.selected_app()  -- the first call starts phone_select

vh.after(30000, function() vh.phone_app_badge(APP, true) end)
vh.on("phone_select", function(_, e)
  if e.home and e.item == 0xE15DE0A1 and e.focused == APP then vh.phone_app_badge(APP, false) end
end)
```

## 75. Send the player a text message

`vh.phone.text` shows the game's own card for a text message. When the player opens the phone while the card is up, the mod's
page is on its screen. Nothing goes in the game's messages. F17 sends it. Since 0.33.0.

```lua
local page = vh.layer_begin()
vh.draw.rect(0, 0, 1, 1, 0x10141CFF)
vh.draw.text("Brian", 0.08, 0.10, 0.05, 0xFFFFFFFF)
vh.draw.text("The boat is ready.", 0.08, 0.20, 0.035, 0xFFFFFFFF)
vh.draw.text("Meet me at the marina.", 0.08, 0.25, 0.035, 0xFFFFFFFF)
vh.layer_end()

local card

vh.hotkey("F17", function()
  local id, why = vh.phone.text("Brian", "The boat is ready.", {seconds = 10, layer = page})
  if not id then return vh.notify("No card: " .. why) end
  card = id
end)

vh.on("phone_card", function(_, v)
  if v.id == card then vh.log("The player read the message") end
end)
```

## 76. Take money out of the bank

$500 from BuckMe checking to the wallet. The bank's balance changes a moment after the call, so the mod waits for it before it
pays the wallet. Checking always keeps $1. The wallet holds $20,000 at most. A pay-in over that stops there and still returns
true, so the mod looks for room before the take-out and again before it pays. If the bank never answers, the button stays off
until the mod is reloaded, so the money isn't taken twice. The $500 is lost if the bank answers after more than 3 seconds, or
if you reload the mod between the two payments. This recipe is not tried in the game yet. Since 0.38.0.

```lua
local busy = false

local function room()
  local w = vh.money("wallet")
  return w and w <= 19500
end

vh.page("Bank"):action("Take out $500", function()
  if busy then return vh.notify("The last one isn't done yet") end
  if not room() then return vh.notify("The wallet has no room for $500, or can't be read now") end
  local before = vh.money("checking")
  if not before then return vh.notify("Checking can't be read now") end
  local ok, why = vh.money_add("checking", -500)
  if not ok then return vh.notify("Not now: " .. why) end
  busy = true
  vh.after(0, function()
    for _ = 1, 30 do  -- up to 3 seconds
      local now = vh.money("checking")
      if now and now <= before - 500 then
        if room() and vh.money_add("wallet", 500) then
          vh.notify("$500 taken out, $" .. now .. " left")
        else
          local back, reason = vh.money_add("checking", 500)  -- the wallet can't take it, so it goes back
          if back then
            vh.notify("The wallet can't take $500, so it goes back to checking")
          else
            vh.log("Bank: the $500 didn't go back to checking: " .. tostring(reason))
            vh.notify("The $500 is lost: neither the wallet nor checking took it")
          end
        end
        busy = false
        return
      end
      vh.wait(100)
    end
    vh.notify("The bank hasn't answered. ViceHook.log says how it ended.")  -- don't send it again: it can still arrive
  end)
end)
```

From a C++ plugin, in your script's tick:

```cpp
const int64_t before = moneyGet(VH_MONEY_CHECKING);
if (moneyAdd(VH_MONEY_CHECKING, -500)) {
    for (int i = 0; i < 30 && moneyGet(VH_MONEY_CHECKING) != before - 500; i++) WAIT(100);
}
```

## 77. Play an animation

Pick the item to play a looping animation on the player. Pick it again to stop. If the animation dictionary is still loading,
the mod tries again on the next timer tick. It also stops the animation when the mod unloads. This recipe is not tried in the
game yet. Since 0.16.0.

```lua
local DICT = "ambient@scenarios@lean@bar@front@dance@rock@med@female_a@average@base"
local CLIP = "base"
local playing = false
local pending = false
local attempt = 0
local owns_playback = false

local function me()
  return vh.native("PLAYER::PLAYER_PED_ID")
end

local function stop()
  playing = false
  pending = false
  attempt = attempt + 1

  if owns_playback then
    owns_playback = false

    if vh.anim.playing(me(), DICT, CLIP) then
      vh.anim.stop(me(), DICT, CLIP)
    end
  end
end

local function play(token)
  if not playing or not pending or token ~= attempt then return end

  local ok, why = vh.anim.play(
    me(), DICT, CLIP, {loop = true}
  )

  if ok then
    pending = false
    owns_playback = true
    return
  end

  if why == "loading" then
    vh.after(0, function() play(token) end)
  else
    playing = false
    pending = false
    vh.notify("No animation: " .. tostring(why))
  end
end

vh.page("Animation"):action("Play animation", function()
  if pending then
    stop()
  elseif owns_playback and vh.anim.playing(me(), DICT, CLIP) then
    stop()
  else
    playing = true
    pending = true
    owns_playback = false
    attempt = attempt + 1
    play(attempt)
  end
end)

vh.on_unload(stop)
```
