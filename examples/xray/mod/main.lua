-- Shows what a mod can't see in the game: places, areas and entities. F15 turns the drawing on and off.
local dd = require("debugdraw")
local GREEN, RED, BLUE, WHITE = 0x5CE07AFF, 0xFF5A5AFF, 0x5AA0FFFF, 0xFFFFFFFF
local AREA = 5  -- metres
local ped, car

local function player() return vh.native("PLAYER::PLAYER_PED_ID") end
local function place(entity) return vh.native("ENTITY::GET_ENTITY_COORDS", entity, true) end
local function beside(x, y)
  return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", player(), {x = x, y = y, z = 0})
end

local function toggle() vh.notify(dd.show() and "Debug view on" or "Debug view off") end

local function clear()
  if ped then vh.delete_entity(ped) end
  if car then vh.delete_entity(car) end
  ped, car = nil, nil
end

local function spawn()
  clear()
  local pedModel, carModel = vh.find_model("a_m_y_aa_tourist_casual_mixed_mid_00"), vh.find_model("banshee")
  local heading = vh.native("ENTITY::GET_ENTITY_HEADING", player())
  if pedModel then ped = vh.spawn_ped(pedModel, beside(-2, 8), heading) end
  if carModel then car = vh.spawn_vehicle(carModel, beside(3, 10), heading) end
  dd.show(true)
end

vh.on_frame(function()
  if not dd.shown() then return end
  local me = place(player())
  local inside = false
  for _, e in ipairs({ped or false, car or false}) do
    if e and vh.native("ENTITY::DOES_ENTITY_EXIST", e) then
      local at = place(e)
      dd.entity(e, nil, {box = true})
      dd.line(me, at, WHITE)
      if e == car then
        local x, y, z = at.x - me.x, at.y - me.y, at.z - me.z
        inside = x * x + y * y + z * z <= AREA * AREA
      end
    end
  end
  dd.sphere(me, AREA, inside and GREEN or RED)
  -- the world's x and y directions
  local east, north = {x = me.x + 3, y = me.y, z = me.z}, {x = me.x, y = me.y + 3, z = me.z}
  dd.line(me, east, RED, 0.004)
  dd.text(east, "x", RED)
  dd.line(me, north, BLUE, 0.004)
  dd.text(north, "y", BLUE)
end)

local page = vh.page(vh.mod.name)
page:action("Turn the drawing on or off", toggle)
page:action("Spawn a ped and a car to look at", spawn)
page:action("Delete them", clear)
vh.hotkey("F15", toggle)
vh.on_unload(clear)
