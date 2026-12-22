-- A short job with its own HUD. F16 asks if you want to start: get in a vehicle, reach 100 km/h and stop again before the
-- time is up.
local hudkit = require("hudkit")
local SECONDS, FAST, REWARD = 120, 100, 500
hudkit.theme.accent = 0xFFD24AFF
local question, timer, speed, list  -- the pieces while they are up
local total                         -- the counter, from the first job on
local earned = 0

local function clear()
  if not timer then return end
  timer:remove()
  speed:remove()
  list:remove()
  timer, speed, list = nil, nil, nil
end

local function late()
  clear()
  hudkit.toast("Too late", 4, {color = hudkit.theme.bad})
end

local function start()
  clear()
  total = total or hudkit.counter("Earned", "$" .. earned)
  timer = hudkit.timer("Getaway", SECONDS, late)
  speed = hudkit.bar("Speed", 0)
  list = hudkit.checklist("", {"Get in a vehicle", "Reach " .. FAST .. " km/h", "Stop the vehicle"})
end

local function ask()
  if question and question:shown() then return end
  question = hudkit.ask("Start the getaway?", function(yes) if yes then start() end end)
end

vh.on_frame(function()
  if not timer then return end
  local car = vh.native("PED::GET_VEHICLE_PED_IS_USING", vh.native("PLAYER::PLAYER_PED_ID"), false)
  local kmh = car and vh.native("ENTITY::GET_ENTITY_SPEED", car) * 3.6 or 0
  speed:set(kmh / FAST)
  if car then list:check(1) end
  if kmh >= FAST then list:check(2) end
  if list:ticked(2) and car and kmh < 1 then
    clear()
    earned = earned + REWARD
    total:set("$" .. earned)
    hudkit.toast("You got away", 4, {color = hudkit.theme.good})
  end
end)

local page = vh.page(vh.mod.name)
page:action("Start the getaway", ask)
page:action("Give up", clear)
vh.hotkey("F16", ask)
