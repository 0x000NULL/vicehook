-- Waypoint teleport: takes you, or the vehicle you're in, to the map's waypoint. Page Up, or the item on its page.
-- A waypoint has no height. So it holds you high up until the ground there loads, then puts you on the ground.
local GROUND_Z = 0x9CE61954D5D63565  -- MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD, by id so it takes buffers
local HIGH = 300.0                   -- m: where you wait for the ground
local WAIT_MS = 5000                 -- the longest wait for the ground to load
local busy = false
local undo                           -- set while you hang in the air: lets you go and puts you back

local function put(e, p) vh.native("ENTITY::SET_ENTITY_COORDS", e, p, false, false, false, false, -1.0) end

-- The ground's height under x, y, or nil when the game finds none.
local function groundZ(x, y)
  local z, normal = vh.buffer(8), vh.buffer(32)
  if vh.native(GROUND_Z, {x = x, y = y, z = 1000.0}, z, normal) then return z:f32(0) end
end

local function go()
  if busy then return end
  if not vh.native("HUD::IS_WAYPOINT_ACTIVE") then return vh.notify("No waypoint set") end
  local to = vh.native("MAP::_GET_WAYPOINT_COORDS")
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local mover = vh.native("PED::GET_VEHICLE_PED_IS_USING", me, false) or me
  local from = vh.native("ENTITY::GET_ENTITY_COORDS", mover, true)
  busy = true
  vh.after(0, function()
    local function letGo()
      undo = nil
      vh.native("ENTITY::FREEZE_ENTITY_POSITION", mover, false)
    end
    undo = function()
      letGo()
      put(mover, from)
    end
    local ok, z = pcall(function()
      vh.native("ENTITY::FREEZE_ENTITY_POSITION", mover, true)
      put(mover, {x = to.x, y = to.y, z = HIGH})
      local waited = 0
      while not vh.native("ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY", mover) and waited < WAIT_MS do
        vh.wait(100)
        waited = waited + 100
      end
      return groundZ(to.x, to.y)
    end)
    busy = false
    if not undo then return end  -- a reload put you back meanwhile
    if ok and z then
      letGo()
      put(mover, {x = to.x, y = to.y, z = z + 1.0})
    else
      undo()
      if not ok then vh.log(z) end
      vh.notify(ok and "No ground found there, so you're back where you were" or "That didn't work, see ViceHook.log")
    end
  end)
end

vh.on_unload(function() if undo then undo() end end)

vh.page("Waypoint teleport"):action("Go to the waypoint", go)
vh.hotkey("PAGEUP", go)
