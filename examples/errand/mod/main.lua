-- Errand: a driver takes a car to your waypoint, and you see how far it still has to go.
local nav = require("nav")

local CAR, DRIVER = "banshee", "a_m_y_aa_tourist_casual_mixed_mid_00"
local LONGEST = 5 * 60000  -- ms: a car that drives in circles would never end the trip
local car, driver, trip
local starting = false

local function player() return vh.native("PLAYER::PLAYER_PED_ID") end
local function ahead(metres)
  return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", player(), {x = 0, y = metres, z = 0})
end

-- The mod made the car and the driver, so the mod removes them.
local function clear()
  if driver then vh.delete_entity(driver) end
  if car then vh.delete_entity(car) end
  car, driver, trip = nil, nil, nil
end

local WHY = {stuck = "it got stuck", timeout = "it took too long", dead = "the driver died", gone = "the driver is gone"}
local function ended(_, state, reason)
  if state == "arrived" then vh.notify("The car is there!")
  elseif state == "stopped" then vh.notify("Errand stopped")
  else vh.notify("The car didn't get there: " .. (WHY[reason] or "the driver " .. reason)) end
  clear()
end

local function start()
  local road = nav.road(ahead(10))
  if not road then return vh.notify("Go near a road first") end
  local carModel, driverModel = vh.find_model(CAR), vh.find_model(DRIVER)
  car = carModel and vh.spawn_vehicle(carModel, road.pos, road.heading)
  driver = car and driverModel and vh.spawn_ped(driverModel, road.pos, road.heading)
  if not driver then
    clear()
    return vh.notify("The car or its driver didn't spawn")
  end
  vh.native("PED::SET_PED_INTO_VEHICLE", driver, car, -1)
  local waypoint, why = nav.waypoint()
  trip, why = nav.drive(driver, car, waypoint or ahead(150), {marker = true, timeout_ms = LONGEST, on_end = ended})
  if trip then return vh.notify(waypoint and "The car drives to your waypoint" or "The car drives up the road") end
  clear()
  -- Roads are loaded near the player only
  vh.notify(why == "no road near there" and "No road there. Set a waypoint nearer to you" or "The car can't start: " .. why)
end

local function toggle()
  if trip then return trip:stop() end
  if starting then return end  -- a spawn takes a few frames
  starting = true
  start()
  starting = false
end

vh.page(vh.mod.name):action("Start or stop the errand", toggle)
vh.hotkey("F15", toggle)

vh.on_frame(function()
  local left = trip and trip:left()
  if left then vh.draw.text(string.format("The car has %d m to go", math.floor(left)), 0.02, 0.33, 0.028, 0xFFFFFFFF) end
end)

vh.on_unload(clear)
