-- mission: a mission as a list of steps. One runs at a time in a mod. docs/lua-api.md, "Missions".
--
--   local mission = require("mission")
--   mission.start{
--     title = "Delivery",
--     mission.reach("Go to the pier", {x = 0, y = 0, z = 0}, 5),
--     mission.wait("Wait for the boat", 3000),
--     on_done = function() vh.notify("Done") end,
--   }
local mission = {}
local current  -- the running mission, or nil
local closing  -- true from the mod's unload to its next frame, which only comes when a reload failed

-- A step: done() is asked every frame, and true moves on. opts: start(), stop() and limit (ms of game time).
function mission.step(text, done, opts)
  assert(type(text) == "string", "mission.step: the text must be a string")
  assert(type(done) == "function", "mission.step: done must be a function")
  local step = {text = text, done = done}
  for k, v in pairs(opts or {}) do step[k] = v end
  return step
end

-- Done when the player is within radius metres of pos on the map, and at most opts.height metres (10) above or below it.
-- The place is on the map while the step runs.
function mission.reach(text, pos, radius, opts)
  assert(pos and pos.x and pos.y and pos.z, "mission.reach: pos must be {x, y, z}")
  radius = radius or 3
  local height = opts and opts.height or 10
  local marker
  local step = mission.step(text, function()
    local me = vh.native("PLAYER::PLAYER_PED_ID")
    local at = vh.native("ENTITY::GET_ENTITY_COORDS", me, true)
    local x, y, z = at.x - pos.x, at.y - pos.y, at.z - pos.z
    return x * x + y * y <= radius * radius and math.abs(z) <= height
  end, opts)
  local start, stop = step.start, step.stop
  step.start = function()
    marker = vh.marker_add(pos, "objective")
    if start then start() end
  end
  step.stop = function()
    if marker then vh.marker_remove(marker) end
    marker = nil
    if stop then stop() end
  end
  return step
end

-- Done after ms of game time (it doesn't count while the game is paused).
function mission.wait(text, ms, opts)
  local till
  local step = mission.step(text, function() return vh.game_time() >= till end, opts)
  local start = step.start
  step.start = function()
    till = vh.game_time() + ms
    if start then start() end
  end
  return step
end

local Mission = {}
Mission.__index = Mission

local function enter(m, i)
  m.index, m.left = i, false
  local step = m.steps[i]
  m.till = step.limit and vh.game_time() + step.limit or nil
  if step.start then step.start() end
end

-- Calls the running step's stop(), once: stop() may itself stop the mission or start another.
local function leave(m)
  if m.left then return end
  m.left = true
  local step = m.steps[m.index]
  if step.stop then step.stop() end
end

-- Ends the step that runs, then calls the mission's own function, if it has one.
local function finish(m, callback, ...)
  if current ~= m then return false end
  current = nil
  leave(m)
  if callback then callback(...) end
  return true
end

function Mission:running() return current == self end
-- Ends it without on_done or on_fail.
function Mission:stop() return finish(self) end
-- Ends it as failed: on_fail(why).
function Mission:fail(why) return finish(self, self.on_fail, why or "failed") end

-- Starts the mission: spec is the steps in order, with title, on_done() and on_fail(why). One already running stops.
function mission.start(spec)
  assert(type(spec) == "table" and #spec > 0, "mission.start: give at least one step")
  for i = 1, #spec do
    assert(type(spec[i]) == "table" and type(spec[i].done) == "function", "mission.start: step " .. i ..
      " is not a step, make it with mission.step, mission.reach or mission.wait")
  end
  local m = setmetatable({steps = {table.unpack(spec)}, title = spec.title, on_done = spec.on_done, on_fail = spec.on_fail}, Mission)
  if current then current:stop() end
  assert(not current, "mission.start: the stop() of the step that ran started another mission, so this one can't start")
  current = m
  if closing then m.index, m.left = 1, true  -- not started, so it has no stop() to call. The next frame starts it
  else enter(m, 1) end
  return m
end

function mission.current() return current end

vh.on_frame(function()
  local m, held = current, closing
  closing = nil
  if not m then return end
  if held then return enter(m, 1) end
  local step = m.steps[m.index]
  if m.till and vh.game_time() >= m.till then return m:fail("out of time") end
  if step.done(step) then
    leave(m)
    if current ~= m then return end  -- done() or stop() stopped or replaced it
    if m.index < #m.steps then return enter(m, m.index + 1) end
    current = nil
    if m.on_done then m.on_done() end
    return
  end
  if current ~= m then return end
  if m.title then vh.draw.text(m.title, 0.02, 0.30, 0.022, 0xFFD24AFF) end
  local left = m.till and string.format("  (%d s)", math.ceil((m.till - vh.game_time()) / 1000)) or ""
  vh.draw.text(step.text .. left, 0.02, 0.33, 0.028, 0xFFFFFFFF)
end)

vh.on("player_died", function()
  if current then current:fail("you died") end
end)

-- The mod closes: the running step's stop() puts back what the step changed. A mission started from here on waits for the
-- next frame, as its own stop() would never be called. That frame comes when the new version of the mod fails to load,
-- since this one then runs on.
vh.on_unload(function()
  closing = true
  if current then current:stop() end
end)

return mission
