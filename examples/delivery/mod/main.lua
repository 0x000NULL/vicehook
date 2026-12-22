-- A small delivery mission, made with the mission library (require("mission")). F15 starts it and stops it.
local mission = require("mission")

local function player() return vh.native("PLAYER::PLAYER_PED_ID") end

-- A place some metres ahead of the player, so the mission works wherever it starts.
local function ahead(metres)
  return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", player(), {x = 0, y = metres, z = 0})
end

local run

local function start()
  run = mission.start{
    title = "Delivery",
    mission.reach("Pick up the parcel", ahead(15), 3),
    mission.wait("Wait while it's loaded", 3000),
    mission.reach("Take it to the drop", ahead(40), 3, {limit = 60000}),
    on_done = function() vh.notify("Delivered!") end,
    on_fail = function(why) vh.notify("Delivery failed: " .. why) end,
  }
end

local function toggle()
  if run and run:running() then run:stop() else start() end
end

vh.page(vh.mod.name):action("Start or stop the delivery", toggle)
vh.hotkey("F15", toggle)
