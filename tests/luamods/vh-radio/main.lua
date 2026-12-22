-- ViceHookTest's "luaradio" part (tests/vhtest.cpp) drives this mod. It writes a tone into music\ and sends
-- "vhradio.start", "vhradio.tune", "vhradio.now" and "vhradio.remove" events. Each answer is a "vhradio.check" event
-- ("1" or "0", a tab, what, a tab, detail), and "vhradio.ready" ends it. The part also saves stage.lua: with stage 1
-- the mod adds its station as it loads, and with stage 2 it does that and then fails on purpose.
local ID, NAME = "vh_radio_lua_test", "ViceHook Lua FM"
local found, s = pcall(require, "stage")
local stage = found and type(s) == "table" and s.stage or 0
local station

local function report(what, ok, detail)
  vh.emit("vhradio.check", (ok and "1" or "0") .. "\t" .. what .. "\t" .. tostring(detail or ""))
end
local function ready() vh.emit("vhradio.ready", tostring(station or 0)) end

vh.on("vhradio.start", function()
  local none, why = vh.radio.add("vh_radio_none", "None FM", "no_such_folder")
  report("L2 lua radio: a folder that isn't there gives nil and why", none == nil and type(why) == "string", tostring(none) .. ": " .. tostring(why))
  local let_in, said = pcall(vh.radio.add, "vh_radio_none", "None FM", "..")
  report("L2 lua radio: a folder outside the mod is refused", let_in == false, tostring(said))
  station, why = vh.radio.add(ID, NAME, "music")
  report("L2 lua radio: vh.radio.add gives a station", station ~= nil, tostring(station) .. ": " .. tostring(why))
  if station then
    report("L2 lua radio: vh.radio.icon takes the station and a picture", vh.radio.icon(station, "app_icon_default") == true)
    report("L2 lua radio: vh.radio.tune takes the station", vh.radio.tune(station) == true)
  end
  ready()
end)

vh.on("vhradio.tune", function()
  report("L2 lua radio: after a reload the mod tunes its station again by id", vh.radio.tune(ID) == true)
  ready()
end)

vh.on("vhradio.now", function()
  local now = vh.radio.now()
  report("L2 lua radio: vh.radio.now is the mod's station", station ~= nil and now == station, tostring(now) .. ", the mod's " .. tostring(station))
  ready()
end)

vh.on("vhradio.remove", function()
  local first, second = vh.radio.remove(station), vh.radio.remove(station)
  report("L2 lua radio: vh.radio.remove is true once, then false", first == true and second == false, tostring(first) .. ", " .. tostring(second))
  ready()
end)

local why
if stage > 0 then station, why = vh.radio.add(ID, NAME, "music") end
vh.emit("vhradio.ran", "stage " .. stage .. ": " .. tostring(station) .. " " .. tostring(why or ""))
if stage == 2 then error("vh-radio fails here on purpose") end
