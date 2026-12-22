-- nav: send a ped or a car somewhere and know when it gets there. docs/lua-api.md, "Getting a ped or a car somewhere".
--
--   local nav = require("nav")
--   local trip, why = nav.walk(ped, {x = 100, y = 200, z = 30}, {on_end = function(trip, state) vh.notify(state) end})
--   if not trip then vh.notify(why) end
--   ...
--   if trip:arrived() then ... end
--
-- One timer checks every trip four times a second. It watches where the ped or the car is and asks nothing about the task.
local nav = {}
local Trip = {}
Trip.__index = Trip

local CHECK_MS = 250
local TRAFFIC = 0x104087  -- the style that drives like the game's own traffic, docs/DRIVING.md
local DEFAULTS = {
  walk = {radius = 2, height = 10, stuck_ms = 6000, retries = 2, moved = 1},
  drive = {radius = 8, height = 10, stuck_ms = 15000, retries = 2, moved = 3},
}
local SHARED = {radius = "number", height = "number", stuck_ms = "number", retries = "number", timeout_ms = "number", on_stuck = "function",
                on_end = "function"}
local ONLY = {walk = {run = "boolean"}, drive = {speed = "number", style = "number", offroad = "boolean"}}
local WHOLE = {style = true, retries = true}
local ZERO_IS_FINE = {retries = true, style = true}

local trips = {}  -- the ones that are going, the oldest first
local timer       -- vh.every's id while there are trips
local closing     -- true from the mod's unload to its next frame, which only comes when a reload failed
local replacing = {}  -- the peds whose old trip is being ended for a new one

local function finite(n) return n - n == 0 end
local function vector(v, what)
  assert(type(v) == "table" and type(v.x) == "number" and type(v.y) == "number" and type(v.z) == "number"
         and finite(v.x) and finite(v.y) and finite(v.z), what .. " must be {x, y, z}")
end
local function metres(v, what)
  assert(type(v) == "number" and finite(v) and v > 0, what .. " must be a number above 0")
end
-- False for nil, as a failed spawn gives, and for one that is deleted. Anything else that is no entity is an error.
local function exists(e, what)
  if e == nil then return false end
  local ok, there = pcall(vh.native, "ENTITY::DOES_ENTITY_EXIST", e)
  assert(ok, what .. " must be an entity")
  return there
end
local function flat(a, b) return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2) end
local function distance(a, b) return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2 + (a.z - b.z) ^ 2) end
local function where(e) return vh.native("ENTITY::GET_ENTITY_COORDS", e, true) end

-- opts with the defaults filled in. A wrong one is an error with the function's name.
local function options(kind, opts)
  local name = "nav." .. kind .. ": "
  assert(opts == nil or type(opts) == "table", name .. "opts must be a table")
  local o = {}
  for k, v in pairs(DEFAULTS[kind]) do o[k] = v end
  for k, v in pairs(opts or {}) do
    local want = SHARED[k] or ONLY[kind][k]
    if k == "marker" then
      assert(type(v) == "boolean" or type(v) == "string" or math.type(v) == "integer", name .. "marker must be true or a marker style")
    else
      assert(want, name .. "there is no option " .. tostring(k))
      assert(type(v) == want, name .. k .. " must be a " .. want)
    end
    if want == "number" then
      assert(finite(v) and v >= 0 and (v > 0 or ZERO_IS_FINE[k]), name .. k .. " must be a number above 0")
      if WHOLE[k] then
        v = math.tointeger(v)
        assert(v, name .. k .. " must be a whole number")
      end
    end
    o[k] = v
  end
  return o
end

-- Why the ped can't go on, or nil. Asked again after every callback of the mod, which can delete the ped or take it out of the car.
local function loss(ped, vehicle)
  if not vh.native("ENTITY::DOES_ENTITY_EXIST", ped) then return "gone" end
  if vh.native("ENTITY::IS_ENTITY_DEAD", ped) then return "dead" end
  if vehicle and not (vh.native("ENTITY::DOES_ENTITY_EXIST", vehicle)
                      and vh.native("VEHICLE::GET_PED_IN_VEHICLE_SEAT", vehicle, -1) == ped) then
    return "left the vehicle"
  end
end
local REFUSED = {gone = "no such ped", dead = "the ped is dead", ["left the vehicle"] = "not driving that vehicle"}

-- Gives the ped its task, at the start and again when it is stuck.
local function send(t)
  local o = t.opts
  if t.vehicle then
    vh.native("TASK::TASK_VEHICLE_DRIVE_TO_COORD", t.ped, t.vehicle, t.pos, o.speed or 15, 0, 0, o.style or TRAFFIC, o.radius, -1.0)
  else
    vh.native("TASK::TASK_GO_TO_COORD_ANY_MEANS", t.ped, t.pos, o.run and 2.0 or 1.0, nil, false, 0, -1.0)
  end
  t.spot, t.since = where(t.vehicle or t.ped), vh.game_time()
end

-- Ends a trip, once. quiet: on_end does not run, for a reload.
local function finish(t, state, reason, quiet)
  if t.now ~= "going" then return false end
  t.now, t.reason = state, reason
  for i, other in ipairs(trips) do
    if other == t then table.remove(trips, i) break end
  end
  if #trips == 0 and timer then
    vh.cancel(timer)
    timer = nil
  end
  if t.marker then vh.marker_remove(t.marker) end
  t.marker = nil
  -- An arrived ped keeps its task, a replaced one gets a new one, and a mod's own on_unload may have deleted the ped
  if (state == "gave_up" or (state == "stopped" and reason ~= "replaced")) and vh.native("ENTITY::DOES_ENTITY_EXIST", t.ped) then
    vh.native("TASK::CLEAR_PED_TASKS", t.ped, true, false)
  end
  if t.opts.on_end and not quiet then t.opts.on_end(t, state, reason) end
  return true
end

local function check(t)
  local o, now = t.opts, vh.game_time()
  local why = loss(t.ped, t.vehicle)
  if why then return finish(t, "lost", why) end
  local at = where(t.vehicle or t.ped)
  if flat(at, t.pos) <= o.radius and math.abs(at.z - t.pos.z) <= o.height then return finish(t, "arrived") end
  if o.timeout_ms and now - t.began >= o.timeout_ms then return finish(t, "gave_up", "timeout") end
  if distance(at, t.spot) >= o.moved then
    t.spot, t.since = at, now
  elseif now - t.since >= o.stuck_ms then
    if t.tries > o.retries then return finish(t, "gave_up", "stuck") end
    t.tries = t.tries + 1
    if o.on_stuck then
      t.spot, t.since = at, math.huge  -- the timer comes round while on_stuck waits: that is not stuck again. send sets the time
      o.on_stuck(t, t.tries)
      if t.now ~= "going" then return end  -- on_stuck can stop the trip
      why = loss(t.ped, t.vehicle)
      if why then return finish(t, "lost", why) end
    end
    send(t)
  end
end

local function tick()
  for _, t in ipairs({table.unpack(trips)}) do  -- a copy: a trip that ends leaves the list, and on_end can add one
    if t.now == "going" then check(t) end
  end
end

local function begin(kind, ped, vehicle, pos, o)
  for _, other in ipairs(replacing) do
    if other == ped then return nil, "another trip is starting" end
  end
  local marker = o.marker and vh.marker_add(pos, o.marker ~= true and o.marker or nil) or nil
  for _, old in ipairs({table.unpack(trips)}) do
    if old.ped == ped then
      replacing[#replacing + 1] = ped
      local ok, err = pcall(finish, old, "stopped", "replaced")
      for i, other in ipairs(replacing) do
        if other == ped then table.remove(replacing, i) break end
      end
      if not ok then
        if marker then vh.marker_remove(marker) end
        error(err, 0)
      end
    end
  end
  local why = loss(ped, vehicle)
  if why then
    if marker then vh.marker_remove(marker) end
    return nil, REFUSED[why]
  end
  local t = setmetatable({kind = kind, ped = ped, vehicle = vehicle, pos = {x = pos.x, y = pos.y, z = pos.z}, opts = o, now = "going", tries = 1,
                          began = vh.game_time(), marker = marker}, Trip)
  vh.native("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", ped, true)
  send(t)
  trips[#trips + 1] = t
  timer = timer or vh.every(CHECK_MS, tick)
  return t
end

-- What stops a ped from starting, or nil.
local function unfit(ped, what)
  if not exists(ped, what) then return "no such ped" end
  assert(vh.native("ENTITY::IS_ENTITY_A_PED", ped), what .. " must be a ped")
  if vh.native("ENTITY::IS_ENTITY_DEAD", ped) then return "the ped is dead" end
end

-- Sends a ped on foot. -> the trip, or nil and why
function nav.walk(ped, pos, opts)
  vector(pos, "nav.walk: pos")
  local o = options("walk", opts)
  local why = unfit(ped, "nav.walk: ped") or (closing and "the mod is closing")
  if why then return nil, why end
  return begin("walk", ped, nil, pos, o)
end

-- Sends a ped in the driver's seat to the road nearest pos, or to pos itself with offroad. -> the trip, or nil and why
function nav.drive(ped, vehicle, pos, opts)
  vector(pos, "nav.drive: pos")
  local o = options("drive", opts)
  local why = unfit(ped, "nav.drive: ped")
  if why then return nil, why end
  if not exists(vehicle, "nav.drive: vehicle") then return nil, "no such vehicle" end
  assert(vh.native("ENTITY::IS_ENTITY_A_VEHICLE", vehicle), "nav.drive: vehicle must be a vehicle")
  if vh.native("VEHICLE::GET_PED_IN_VEHICLE_SEAT", vehicle, -1) ~= ped then return nil, "not driving that vehicle" end
  if closing then return nil, "the mod is closing" end
  if not o.offroad then
    local road = nav.road(pos)
    if not road then return nil, "no road near there" end
    pos = road.pos
  end
  return begin("drive", ped, vehicle, pos, o)
end

-- The road nearest pos: {pos = {x, y, z}, heading = radians}. nil when none is within max metres (100) on the ground.
function nav.road(pos, max)
  vector(pos, "nav.road: pos")
  max = max or 100
  metres(max, "nav.road: max")
  local out, heading = vh.buffer(16), vh.buffer(16)
  if not vh.native("PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING", pos, out, heading, 1, 3.0, false) then return nil end
  local at = {x = out:f32(0), y = out:f32(4), z = out:f32(8)}
  if flat(at, pos) > max then return nil end
  return {pos = at, heading = heading:f32(0)}
end

-- A place near pos where a ped can stand: {x, y, z}. nil when the game gives none within max metres (50).
function nav.pavement(pos, max)
  vector(pos, "nav.pavement: pos")
  max = max or 50
  metres(max, "nav.pavement: max")
  local out = vh.buffer(16)
  if not vh.native("PATHFIND::GET_SAFE_COORD_FOR_PED", pos, true, out, 0) then return nil end
  local at = {x = out:f32(0), y = out:f32(4), z = out:f32(8)}
  if flat(at, pos) > max then return nil end
  return at
end

-- The player's waypoint on the map: {x, y, z}, or nil. Its z is not the ground's.
function nav.waypoint()
  if not vh.native("HUD::IS_WAYPOINT_ACTIVE") then return nil end
  local at = vh.native("MAP::_GET_WAYPOINT_COORDS")
  return {x = at.x, y = at.y, z = at.z}
end

-- "going", "arrived", "gave_up", "lost" or "stopped", then the reason or nil
function Trip:state() return self.now, self.reason end
function Trip:arrived() return self.now == "arrived" end
-- Metres to go in a straight line, or nil when the ped is gone.
function Trip:left()
  if not vh.native("ENTITY::DOES_ENTITY_EXIST", self.ped) then return nil end
  return distance(where(self.ped), self.pos)
end
-- Ends the trip and clears the ped's task. True if it was going.
function Trip:stop() return finish(self, "stopped") end

vh.on_frame(function() closing = nil end)
vh.on_unload(function()
  closing = true
  for _, t in ipairs({table.unpack(trips)}) do finish(t, "stopped", nil, true) end
end)

return nav
