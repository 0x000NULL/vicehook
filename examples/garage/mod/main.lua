-- Garage 1.0.0: vehicles saved by name with their parts, a favourite on a hotkey, and "Keep my last car".
-- Made from ViceHook's Lua mod template; it uses only ViceHook's public Lua API (docs/lua-api.md).

local FILE = "garage.txt"
local FORMAT = 2          -- the save file's version (README.md: "Save file"); older ones are read too
local MAX_NAME = 40
local CHECK_EVERY = 250   -- ms between looks at the player's vehicle
local RESTORE_AFTER = 5000 -- ms after the player is there before the last car comes back

local cars = {}           -- {name, model, parts = {ids}, fav}
local keepLast, last, hotkey = false, nil, "F9"
local keep = {}           -- lines this version doesn't understand: written back as they were
local readOnly = false    -- the file is from a newer Garage: never written over

-- ---- the save file -----------------------------------------------------------------------------------------

local function cleanName(s)
  s = tostring(s or ""):gsub("[%c]", " "):gsub("^%s+", ""):gsub("%s+$", "")
  if #s > MAX_NAME then s = s:sub(1, MAX_NAME):gsub("[\128-\191]*$", ""):gsub("[\192-\255]$", "") end
  return s
end

local function partsText(p)
  if #p == 0 then return "-" end
  local t = {}
  for i, id in ipairs(p) do t[i] = tostring(id) end
  return table.concat(t, ",")
end
local function readParts(s)
  local p = {}
  if s ~= "-" then
    for id in s:gmatch("[^,]+") do
      local n = math.tointeger(tonumber(id))
      if not n then return nil end
      p[#p + 1] = n
    end
  end
  return p
end
local function readModel(s)
  if not s or not s:find("^0[xX]%x+$") then return nil end
  local n = math.tointeger(tonumber(s))
  return n ~= 0 and n or nil
end

local function save()
  if readOnly then return end
  local out = {"# Garage save file (README.md: \"Save file\"). Format " .. FORMAT .. ".", "version=" .. FORMAT,
    "keep_last=" .. (keepLast and 1 or 0), "hotkey=" .. hotkey}
  if last then
    out[#out + 1] = string.format("last=0x%X %.3f %.3f %.3f %.4f %s", last.model, last.x, last.y, last.z, last.heading,
      partsText(last.parts))
  end
  for _, c in ipairs(cars) do
    out[#out + 1] = string.format("car=0x%X %d %s %s", c.model, c.fav and 1 or 0, partsText(c.parts), c.name)
  end
  for _, l in ipairs(keep) do out[#out + 1] = l end
  vh.write_file(FILE, table.concat(out, "\n") .. "\n")
end

local KNOWN = {car = true, last = true, keep_last = true, hotkey = true}

-- Format 1: "car=<model> <name>" (no parts, no favourite, no last car). Format 2 adds them.
local function load()
  local text = vh.read_file(FILE)
  if not text then return end
  local version = tonumber(text:match("^version=(%d+)") or text:match("\nversion=(%d+)")) or 1
  if version > FORMAT then
    readOnly = true
    vh.notify("Garage: " .. FILE .. " is from a newer Garage (format " .. version .. "): read, but not written over")
  end
  local bad = 0
  for line in text:gmatch("[^\r\n]+") do
    local k, v = line:match("^(%w[%w_]*)=(.*)$")
    local ok = true
    if line:find("^#") or k == "version" then
    elseif k == "keep_last" then keepLast = v == "1"
    elseif k == "hotkey" then hotkey = v
    elseif k == "last" then
      local m, x, y, z, h, p = v:match("^(%S+) (%S+) (%S+) (%S+) (%S+) (%S+)$")
      local model, parts = readModel(m), p and readParts(p)
      x, y, z, h = tonumber(x), tonumber(y), tonumber(z), tonumber(h)
      if model and parts and x and y and z and h then
        last = {model = model, x = x, y = y, z = z, heading = h, parts = parts}
      else ok = false end
    elseif k == "car" and version == 1 then
      local m, name = v:match("^(%S+) (.+)$")
      local model = readModel(m)
      if model then cars[#cars + 1] = {model = model, name = cleanName(name), parts = {}, fav = false}
      else ok = false end
    elseif k == "car" then
      local m, fav, p, name = v:match("^(%S+) ([01]) (%S+) (.+)$")
      local model, parts = readModel(m), p and readParts(p)
      if model and parts then cars[#cars + 1] = {model = model, name = cleanName(name), parts = parts, fav = fav == "1"}
      else ok = false end
    else ok = false end
    if not ok then
      keep[#keep + 1] = line
      if not k or KNOWN[k] then bad = bad + 1 end  -- a key of a later Garage is no fault
    end
  end
  if bad > 0 then vh.notify("Garage: " .. bad .. " lines of " .. FILE .. " not understood (kept as they are)") end
end

-- ---- the game ---------------------------------------------------------------------------------------------

local function me() return vh.native("PLAYER::PLAYER_PED_ID") end
local function myVehicle() return vh.native("PED::GET_VEHICLE_PED_IS_USING", me(), false) end

-- Puts a saved vehicle in the world; nil when its model isn't in this game or the game refused it.
local function spawn(car, at, heading, enter)
  local modelName = vh.model_name(car.model)
  if not modelName then
    vh.notify(string.format("Garage: %s (model 0x%X) is not in this game: skipped, kept in the garage", car.name, car.model))
    return nil
  end
  local v = vh.spawn_vehicle(car.model, at, heading)
  if not v then
    vh.notify("Garage: the game refused " .. car.name .. " (ViceHook.log says why)")
    return nil
  end
  for _, id in ipairs(car.parts) do vh.add_part(v, id) end
  if enter then vh.native("PED::SET_PED_INTO_VEHICLE", me(), v, -1) end
  return v
end

local function spawnHere(car)
  local p = me()
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", p, {x = 0, y = 5, z = 0})
  if spawn(car, at, vh.native("ENTITY::GET_ENTITY_HEADING", p), true) then vh.notify("Garage: " .. car.name) end
end

-- ---- the menu ---------------------------------------------------------------------------------------------

local page = vh.page("Garage")
local carPage = vh.page("Vehicle")
local shown            -- the car on carPage
local build

local function label(c)
  local model = vh.model_name(c.model)
  return (c.fav and "* " or "") .. c.name .. (model and " (" .. model .. ")" or " (not in this game)")
end

local function showCar(c)
  shown = c
  carPage:clear()
  carPage:title(c.name)
  carPage:action("Spawn", function() spawnHere(c) end)
  carPage:action("Rename", function()
    vh.ask_text("Rename " .. c.name, c.name, function(text)
      text = cleanName(text)
      if text == "" then return vh.notify("Garage: a name needs a letter") end
      c.name = text
      save()
      build()
      showCar(c)
    end)
  end)
  carPage:toggle("Favourite (" .. hotkey .. " spawns it)", c.fav, function(on)
    for _, o in ipairs(cars) do o.fav = false end
    c.fav = on
    save()
    build()
  end)
  carPage:action("Delete", function()
    for i, o in ipairs(cars) do if o == c then table.remove(cars, i) break end end
    save()
    build()
    vh.back()
    vh.notify("Garage: deleted " .. c.name)
  end)
  carPage:info("Model: " .. (vh.model_name(c.model) or string.format("0x%X, not in this game", c.model)))
  carPage:info("Parts: " .. #c.parts)
  carPage:open()
end

local function saveCurrent()
  local v = myVehicle()
  if not v then return vh.notify("Garage: get in a vehicle first") end
  local model = vh.model_key(v)
  local parts = vh.vehicle_parts(v)
  vh.ask_text("Name this vehicle", vh.model_name(model) or "My vehicle", function(text)
    text = cleanName(text)
    if text == "" then text = vh.model_name(model) or "My vehicle" end
    cars[#cars + 1] = {name = text, model = model, parts = parts, fav = false}
    save()
    build()
    vh.notify(string.format("Garage: saved %s with %d parts", text, #parts))
  end)
end

function build()
  page:clear()
  page:action("Save this vehicle", saveCurrent)
  page:toggle("Keep my last car", keepLast, function(on)
    keepLast = on
    save()
  end)
  if #cars == 0 then page:info("Nothing saved yet") end
  for _, c in ipairs(cars) do page:action(label(c), function() showCar(c) end) end
  page:info("Saved: " .. #cars .. "; " .. hotkey .. " spawns the favourite (*)")
end

-- ---- the favourite, and the last car ----------------------------------------------------------------------

local function spawnFavourite()
  for _, c in ipairs(cars) do if c.fav then return spawnHere(c) end end
  vh.notify("Garage: no favourite yet (Garage > a vehicle > Favourite)")
end

local driving, nextCheck, restoreAt, restored = nil, 0, nil, false
vh.on_frame(function()
  local now = vh.ticks()
  if now < nextCheck then return end
  nextCheck = now + CHECK_EVERY
  local p = me()
  if not p then return end
  if not restored then
    restoreAt = restoreAt or now + RESTORE_AFTER
    if now < restoreAt then return end
    restored = true
    if keepLast and last then
      spawn(last, {x = last.x, y = last.y, z = last.z}, last.heading, false)
    end
  end
  if not keepLast then driving = nil return end
  local v = myVehicle()
  if v then driving = v return end
  if driving and vh.native("ENTITY::DOES_ENTITY_EXIST", driving) then  -- just got out: remember where it stands
    local at = vh.native("ENTITY::GET_ENTITY_COORDS", driving, true)
    last = {model = vh.model_key(driving), x = at.x, y = at.y, z = at.z,
      heading = vh.native("ENTITY::GET_ENTITY_HEADING", driving), parts = vh.vehicle_parts(driving)}
    save()
  end
  driving = nil
end)

load()
build()
if not pcall(vh.hotkey, hotkey, spawnFavourite) then
  vh.notify("Garage: hotkey=" .. hotkey .. " in " .. FILE .. " is not a key name; F9 it is")
  hotkey = "F9"
  vh.hotkey(hotkey, spawnFavourite)
  build()
end
