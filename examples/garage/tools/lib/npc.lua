-- npc: a cast of characters. Spawn them, give each one order at a time, and know when one dies, arrives or meets the player.
-- docs/lua-api.md, "A cast of characters".
--
--   local npc = require("npc")
--   local rico, why = npc.spawn("s_m_x_aa_privatesecurityhighend_00", pos, {name = "Rico", side = "friend"})
--   if not rico then return vh.notify(why) end
--   rico:follow("player")
--   ...
--   rico:guard({x = 100, y = 200, z = 30})
--
-- One timer looks after every character twice a second. Walking to a place goes through the nav library.
local nav = require("nav")

local npc = {}
local Character, Group = {}, {}
Character.__index, Group.__index = Character, Group

local CHECK_MS = 500
local BEHIND, BESIDE = 8, 4     -- metres: a follower runs from the first and stops at the second
local FOLLOW_AGAIN_MS = 5000    -- a follower still behind gets its task again
local FIGHT_AGAIN_MS = 15000    -- how long a fight may take to start before the task is given again
local POST = 3                  -- metres from its post that a guard may be, on the ground
local POST_HEIGHT = 10          -- and up or down, as nav.walk counts it. It goes for whom a guard fights too
local POST_AGAIN_MS = 10000     -- after a guard couldn't get back
local GONE = 60                 -- metres from the player where one that leaves is deleted
local AGAIN = 1.5               -- times the radius: where a guard lets go, and where on_near can come again
local RING = 2                  -- metres between the members of a group that go to one place
local SIDES = {friend = true, neutral = true, enemy = true}
local OPTIONS = {name = "string", heading = "number", side = "string", near = "number", on_death = "function", on_arrive = "function",
                 on_give_up = "function", on_near = "function"}

local cast = {}  -- every character whose ped may still be there, the oldest first
local timer      -- vh.every's id while there are characters
local seen       -- game time at the last check: the same again means paused
local closing    -- true from the mod's unload to its next frame, which only comes when a reload failed

local function finite(n) return n - n == 0 end
local function vector(v, what)
  assert(type(v) == "table" and type(v.x) == "number" and type(v.y) == "number" and type(v.z) == "number"
         and finite(v.x) and finite(v.y) and finite(v.z), what .. " must be {x, y, z}")
end
local function metres(v, what)
  assert(type(v) == "number" and finite(v) and v > 0, what .. " must be a number above 0")
end
local function player() return vh.native("PLAYER::PLAYER_PED_ID") end
local function there(e) return e ~= nil and vh.native("ENTITY::DOES_ENTITY_EXIST", e) end
local function living(e) return there(e) and not vh.native("ENTITY::IS_ENTITY_DEAD", e) end
local function where(e) return vh.native("ENTITY::GET_ENTITY_COORDS", e, true) end
local function distance(a, b) return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2 + (a.z - b.z) ^ 2) end
local function clearTask(who) vh.native("TASK::CLEAR_PED_TASKS", who.ped, true, false) end
local function stand(who) vh.native("TASK::TASK_STAND_STILL", who.ped, -1) end

-- A target is "player", a character or an entity. The player's ped is asked for each time, a new model makes a new one.
local function pedOf(target)
  if target == "player" then return player() end
  if getmetatable(target) == Character then return target.ped end
  return target
end
local function checkTarget(target, what)
  if target == nil or target == "player" or getmetatable(target) == Character then return end
  assert(pcall(vh.native, "ENTITY::DOES_ENTITY_EXIST", target), what .. " must be a character, an entity or \"player\"")
end

local function forget(who)
  for i, other in ipairs(cast) do
    if other == who then table.remove(cast, i) break end
  end
  if #cast == 0 and timer then
    vh.cancel(timer)
    timer = nil
  end
end

-- Ends what the character is doing. The trip is taken off first, so its on_end below does nothing.
local function drop(who)
  local trip = who.trip
  who.trip, who.job, who.doing = nil, nil, "none"
  if trip then trip:stop() end
end

-- nav.walk for a go or a guard. done(state, reason) comes when it ended by itself.
local function walk(who, pos, opts, done)
  local o = {}
  for k, v in pairs(opts or {}) do o[k] = v end
  local trip, why
  o.on_end = function(ended, state, reason)
    if who.trip ~= ended then return end
    who.trip = nil
    done(state, reason)
  end
  trip, why = nav.walk(who.ped, pos, o)
  who.trip = trip
  return trip, why
end

local function attack(who, job, target)
  job.foe, job.again = target, vh.game_time() + FIGHT_AGAIN_MS
  vh.native("TASK::TASK_COMBAT_PED", who.ped, pedOf(target), 0, 16, 0, 0)
end
local function keepFighting(who, job, now)
  if vh.native("PED::IS_PED_IN_COMBAT", who.ped, nil) then job.again = now + FIGHT_AGAIN_MS
  elseif now >= job.again then attack(who, job, job.foe) end
end

-- Whether the target is one that a guard fights. The mod can change a side at any time.
local function against(who, target)
  if target == "player" then return who.is == "enemy" end
  return who.is ~= "neutral" and target.is ~= "neutral" and target.is ~= who.is and target.doing ~= "leave"
end

-- Metres on the ground from a guard's post. More than height up or down is never near it.
local function fromPost(job, at, height)
  if math.abs(at.z - job.pos.z) > (height or POST_HEIGHT) then return math.huge end
  return distance({x = at.x, y = at.y, z = job.pos.z}, job.pos)
end

-- The nearest one of the other side within the guard's radius of its post, or nil
local function intruder(who, job)
  local best, nearest = nil, job.radius
  local function look(target)
    if not against(who, target) then return end
    local ped = pedOf(target)
    if not living(ped) then return end
    local d = fromPost(job, where(ped))
    if d <= nearest then best, nearest = target, d end
  end
  look("player")
  for _, other in ipairs(cast) do look(other) end
  return best
end

local function toPost(who, job)
  local trip = walk(who, job.pos, {run = true, radius = POST - 1, height = POST_HEIGHT}, function(state)
    if state == "arrived" then stand(who)
    elseif state == "gave_up" then job.wait = vh.game_time() + POST_AGAIN_MS
    elseif state == "stopped" then drop(who) end
  end)
  if not trip then job.wait = vh.game_time() + POST_AGAIN_MS
  else who.doing, who.job = "guard", job end  -- as in go: the end of an older trip may have given an order
end

local WORK = {}
function WORK.follow(who, job, now)
  local target = pedOf(job.target)
  if not there(target) then return who:stay() end
  if vh.native("PED::IS_PED_IN_COMBAT", who.ped, nil) then
    job.again = nil
    return
  end
  local d = distance(where(who.ped), where(target))
  if d > BEHIND and (not job.again or now >= job.again) then
    job.again = now + FOLLOW_AGAIN_MS
    vh.native("TASK::TASK_GO_TO_ENTITY", who.ped, target, -1, 3.0, 3.0)
  elseif d < BESIDE and job.again then
    job.again = nil
    clearTask(who)
    stand(who)
  end
end
function WORK.fight(who, job, now)
  if not living(pedOf(job.foe)) then return who:stay() end
  keepFighting(who, job, now)
end
function WORK.guard(who, job, now)
  if job.foe then
    local foe = pedOf(job.foe)
    if living(foe) and against(who, job.foe) and fromPost(job, where(foe), POST_HEIGHT * AGAIN) <= job.radius * AGAIN then
      return keepFighting(who, job, now)
    end
    job.foe, job.wait = nil, nil
    clearTask(who)
    stand(who)
  end
  local foe = intruder(who, job)
  if foe then
    local trip = who.trip
    who.trip = nil
    if trip then trip:stop() end
    return attack(who, job, foe)
  end
  if not who.trip and now >= (job.wait or 0) and fromPost(job, where(who.ped)) > POST then toPost(who, job) end
end
function WORK.leave(who)
  if distance(where(who.ped), where(player())) > GONE then who:remove() end
end

local function look(who, now)
  if who.over then return end  -- dead, and its ped stays until remove()
  local gone = not there(who.ped)
  if gone or vh.native("ENTITY::IS_ENTITY_DEAD", who.ped) then
    local leaving = who.doing == "leave"
    who.over = true
    drop(who)
    if gone then forget(who) end
    if who.on_death and not leaving then who:on_death(gone and "gone" or "dead") end
    return
  end
  local work = WORK[who.doing]
  if work then work(who, who.job, now) end
  if not who.on_near or not who:alive() then return end
  local me = player()
  if not there(me) then return end
  local d = distance(where(who.ped), where(me))
  if d <= who.near and not who.met then
    who.met = true
    who:on_near()
  elseif d > who.near * AGAIN then who.met = nil end
end

local function tick()
  local now = vh.game_time()
  if now == seen then return end
  seen = now
  for _, who in ipairs({table.unpack(cast)}) do
    if not who.removed then look(who, now) end
  end
end

-- A character, or nil and why. model is a name or a model key. It takes a few frames, as vh.spawn_ped does.
function npc.spawn(model, pos, opts)
  assert(type(model) == "string" or math.type(model) == "integer", "npc.spawn: model must be a name or a model key")
  vector(pos, "npc.spawn: pos")
  assert(opts == nil or type(opts) == "table", "npc.spawn: opts must be a table")
  local who = {name = "npc", heading = 0, side = "neutral", near = 5}
  for k, v in pairs(opts or {}) do
    if k == "weapon" then
      assert(type(v) == "string" or math.type(v) == "integer", "npc.spawn: weapon must be a name or a hash")
    else
      assert(OPTIONS[k], "npc.spawn: there is no option " .. tostring(k))
      assert(type(v) == OPTIONS[k], "npc.spawn: " .. k .. " must be a " .. OPTIONS[k])
    end
    who[k] = v
  end
  assert(finite(who.heading), "npc.spawn: heading must be a number")
  assert(SIDES[who.side], "npc.spawn: side must be friend, neutral or enemy")
  metres(who.near, "npc.spawn: near")
  local side, weapon, heading = who.side, who.weapon, who.heading
  who.side, who.weapon, who.heading = nil, nil, nil  -- side is a function of the character
  if closing then return nil, "the mod is closing" end
  local key, kind = model, nil
  if type(model) == "string" then
    key, kind = vh.find_model(model)
    if not key then return nil, "no such model" end
    if kind and kind ~= "ped" then return nil, "the model is no ped" end
  end
  local ped = vh.spawn_ped(key, pos, heading)
  if not ped then return nil, "the game refused the model" end
  if closing then
    vh.delete_entity(ped)
    return nil, "the mod is closing"
  end
  who.ped, who.doing = ped, "none"
  setmetatable(who, Character)
  cast[#cast + 1] = who
  timer = timer or vh.every(CHECK_MS, tick)
  vh.native("ENTITY::SET_ENTITY_AS_MISSION_ENTITY", ped, true, true)
  vh.native("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", ped, true)
  vh.native("PED::SET_PED_KEEP_TASK", ped, true)
  who.own_group = vh.native("PED::GET_PED_RELATIONSHIP_GROUP_HASH", ped)
  who.is = "neutral"
  who:side(side)
  if weapon then
    vh.native("PED::SET_PED_COMBAT_ABILITY", ped, 2)
    vh.native("PED::SET_PED_ACCURACY", ped, 60)
    who.armed = vh.give_weapon(ped, weapon)
  end
  return who
end

function Character:alive() return not self.over and not self.removed and living(self.ped) end
-- {x, y, z}, or nil when the ped is gone
function Character:pos()
  if self.removed or not there(self.ped) then return nil end
  return where(self.ped)
end
function Character:order() return self.doing end

-- "friend", "neutral" or "enemy". With no argument it only gives the side.
function Character:side(side)
  if side == nil then return self.is end
  assert(SIDES[side], "side: it must be friend, neutral or enemy")
  if self:alive() and (side == "friend") ~= (self.is == "friend") then
    local group = self.own_group
    if side == "friend" then group = vh.native("PED::GET_PED_RELATIONSHIP_GROUP_HASH", player()) end
    vh.native("PED::SET_PED_RELATIONSHIP_GROUP_HASH", self.ped, group)
  end
  self.is = side
  return side
end

-- Deletes the ped. No event comes. False when that was done before.
function Character:remove()
  if self.removed then return false end
  drop(self)
  self.removed = true
  forget(self)
  if there(self.ped) then vh.delete_entity(self.ped) end
  return true
end

-- The orders. Each ends the one before it, and gives true, or nil and why.
local function unfit(who)
  if closing then return "the mod is closing" end
  if who.removed or not there(who.ped) then return "no such ped" end
  if not who:alive() then return "the ped is dead" end
end
local function begin(who, doing, job)
  drop(who)
  clearTask(who)
  who.doing, who.job = doing, job
end

function Character:stay()
  local why = unfit(self)
  if why then return nil, why end
  begin(self, "stay")
  stand(self)
  return true
end

-- opts are nav.walk's, without its two callbacks: on_arrive and on_give_up of the character say how it went.
function Character:go(pos, opts)
  vector(pos, "go: pos")
  assert(opts == nil or type(opts) == "table", "go: opts must be a table")
  assert(not opts or (opts.on_end == nil and opts.on_stuck == nil), "go: use on_arrive and on_give_up of npc.spawn")
  local why = unfit(self)
  if why then return nil, why end
  begin(self, "go")
  local ok, trip, no = pcall(walk, self, pos, opts, function(state, reason)
    if state == "lost" then return end  -- the next check sees that it died
    self.doing = state == "stopped" and "none" or "stay"
    if state == "stopped" then return end  -- the mod gave the ped a trip of its own
    stand(self)
    if state == "arrived" then
      if self.on_arrive then self:on_arrive() end
    elseif self.on_give_up then self:on_give_up(reason) end
  end)
  if ok and trip then
    self.doing, self.job = "go", nil  -- the ped's trip before this one may have given an order in its on_end
    return true
  end
  self.doing = "none"
  if not ok then error(trip, 0) end  -- an option nav.walk doesn't take
  return nil, no
end

function Character:follow(target)
  checkTarget(target, "follow: target")
  local why = unfit(self)
  if why then return nil, why end
  if target == self or not there(pedOf(target)) then return nil, "no such target" end
  begin(self, "follow", {target = target})
  stand(self)
  WORK.follow(self, self.job, vh.game_time())
  return true
end

function Character:guard(pos, radius)
  vector(pos, "guard: pos")
  radius = radius or 15
  metres(radius, "guard: radius")
  local why = unfit(self)
  if why then return nil, why end
  begin(self, "guard", {pos = {x = pos.x, y = pos.y, z = pos.z}, radius = radius})
  stand(self)
  WORK.guard(self, self.job, vh.game_time())
  return true
end

function Character:fight(target)
  checkTarget(target, "fight: target")
  local why = unfit(self)
  if why then return nil, why end
  local ped = pedOf(target)
  if target == self or not living(ped) or not vh.native("ENTITY::IS_ENTITY_A_PED", ped) then return nil, "no such target" end
  begin(self, "fight", {})
  attack(self, self.job, target)
  return true
end

-- Walks off, and is deleted once the player is far away. on_death doesn't come any more.
function Character:leave()
  local why = unfit(self)
  if why then return nil, why end
  begin(self, "leave")
  vh.native("TASK::TASK_WANDER_STANDARD", self.ped, 10.0, 10)
  return true
end

-- A group of characters. nil in the list, as a failed spawn gives, is skipped.
function npc.group(list)
  assert(type(list) == "table" and getmetatable(list) ~= Character, "npc.group: it takes a list of characters")
  local places = {}
  for k, who in pairs(list) do
    assert(math.type(k) == "integer" and getmetatable(who) == Character, "npc.group: it takes a list of characters")
    places[#places + 1] = k
  end
  table.sort(places)
  local group = setmetatable({list = {}}, Group)
  for i, k in ipairs(places) do group.list[i] = list[k] end
  return group
end

function Group:members() return {table.unpack(self.list)} end
function Group:alive()
  local n = 0
  for _, who in ipairs(self.list) do
    if who:alive() then n = n + 1 end
  end
  return n
end
-- Deletes them all and empties the group.
function Group:clear()
  for _, who in ipairs(self:members()) do who:remove() end
  self.list = {}
end
function Group:side(side)
  assert(SIDES[side], "side: it must be friend, neutral or enemy")
  for _, who in ipairs(self.list) do who:side(side) end
end

-- An order to all. It gives the number of characters that took it.
for _, order in ipairs({"stay", "follow", "fight", "leave"}) do
  Group[order] = function(self, target)
    local n = 0
    for _, who in ipairs(self:members()) do
      if who[order](who, target) then n = n + 1 end
    end
    return n
  end
end
-- The first one goes to the place itself and the others to a ring round it, so they don't push each other away.
for _, order in ipairs({"go", "guard"}) do
  Group[order] = function(self, pos, more)
    vector(pos, order .. ": pos")
    local fit, n = {}, 0
    for _, who in ipairs(self.list) do
      if who:alive() then fit[#fit + 1] = who end
    end
    local around = #fit - 1
    local radius = math.max(RING, around * RING / (2 * math.pi))
    for i, who in ipairs(fit) do
      local spot = pos
      if i > 1 then
        local a = (i - 2) * 2 * math.pi / around
        spot = {x = pos.x + radius * math.cos(a), y = pos.y + radius * math.sin(a), z = pos.z}
      end
      if who[order](who, spot, more) then n = n + 1 end
    end
    return n
  end
end

vh.on_frame(function() closing = nil end)
vh.on_unload(function()
  closing = true
  for _, who in ipairs({table.unpack(cast)}) do who:remove() end
end)

return npc
