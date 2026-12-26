-- Packed City: fills the street round you with people and cars, or empties it, with a live count of both on the screen.
-- The menu has how many. The file edit (files.json) also keeps the game's own people out in the rain.
-- The game takes a lower number of people and cars from a mod, but not a higher one. So Empty uses the game's own
-- setting, and Busy and Packed put in people and cars of their own.

-- What to change: how many people and cars come on top of the game's own. The game has room for about 100 cars that
-- mods and missions made, and for about 120 people of them.
local LEVELS = {
  {name = "Empty", empty = true},
  {name = "Normal"},
  {name = "Busy",   people = 30, cars = 6},
  {name = "Packed", people = 80, cars = 12},
}
local CARS = {"stanier", "primo", "asterope2", "emperor", "intruder", "blista2", "baller2", "granger", "bison", "minivan"}
local RADIUS = 60                          -- metres round you that the count covers
local PEOPLE_NEAR, PEOPLE_FAR = 10, 40     -- metres from you that people appear
local CARS_NEAR, CARS_FAR = 35, 90         -- the same for cars
local HIDDEN = 25                          -- nobody appears closer than this where you can see it
local GONE = 120                           -- metres from you where the mod takes its own away again
local ANYONE = "a_m_y_aa_tourist_casual_mixed_mid_00"  -- when nobody is around to look like

local TAG = "packed-city"
local level, count = 2, false
local people, cars = 0, 0    -- what the count shows
local mine = {people = {}, cars = {}}  -- what the mod made: {body} and {body, driver}
local round = 0              -- goes up when all of them are taken away
local hidden, still = false, false  -- another mod asked for them out of sight first; nobody new comes
local looks, seen = {}, {}   -- models of the people who walk here
local walkers = {}           -- the game's own people on foot, from the last count
local busy, pause_until, turn = false, 0, 0

local function me() return vh.native("PLAYER::PLAYER_PED_ID") end
local function where(e) return vh.native("ENTITY::GET_ENTITY_COORDS", e, true) end
local function there(e) return e ~= nil and vh.native("ENTITY::DOES_ENTITY_EXIST", e) end
local function apart(a, b) return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2) end
local function xyz(b) return {x = b:f32(0), y = b:f32(4), z = b:f32(8)} end

local function around(at, near, far)
  local a, r = math.random() * 2 * math.pi, near + math.random() * (far - near)
  return {x = at.x + math.sin(a) * r, y = at.y + math.cos(a) * r, z = at.z}
end

-- True when somebody who appears at POS would pop up in front of you.
local function pops_up(pos, you) return apart(pos, you) < HIDDEN and vh.world_to_screen(pos) ~= nil end

local function pavement(pos)
  local out = vh.buffer(16)
  if vh.native("PATHFIND::GET_SAFE_COORD_FOR_PED", pos, true, out, 0) then return xyz(out) end
end

local function road(pos)
  local out, heading = vh.buffer(16), vh.buffer(16)
  if vh.native("PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING", pos, out, heading, 1, 3.0, false) then return xyz(out), heading:f32(0) end
end

local function remove(one)
  for _, e in ipairs({one.driver or one.body, one.body}) do
    if there(e) then vh.delete_entity(e) end
  end
end

local function clear()
  round = round + 1
  for _, list in pairs(mine) do
    for i = #list, 1, -1 do remove(list[i]) list[i] = nil end
  end
end

-- Out of sight: nobody sees or touches them. Cars wait high over the road, so the traffic doesn't stop for them.
local function hide(one)
  one.hid = true
  vh.native("ENTITY::FREEZE_ENTITY_POSITION", one.body, true)
  vh.native("ENTITY::SET_ENTITY_COLLISION", one.body, false, false, false)
  vh.native("ENTITY::SET_ENTITY_VISIBLE", one.body, false)
  if one.at then vh.native("ENTITY::SET_ENTITY_COORDS", one.body, {x = one.at.x, y = one.at.y, z = one.at.z + 60}, false, false, false, false, -1.0) end
end

-- Lets somebody walk or drive off, and shows them first when they were out of sight.
local function let_go(one)
  if one.hid then
    one.hid = false
    if one.at then vh.native("ENTITY::SET_ENTITY_COORDS", one.body, one.at, false, false, false, false, -1.0) end
    vh.native("ENTITY::SET_ENTITY_COLLISION", one.body, true, true, false)
    vh.native("ENTITY::FREEZE_ENTITY_POSITION", one.body, false)
    if one.driver then vh.native("VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY", one.body, true, 0, false) end
    for _, e in ipairs({one.body, one.driver}) do vh.native("ENTITY::SET_ENTITY_VISIBLE", e, true) end
  end
  if one.driver then
    vh.native("VEHICLE::SET_VEHICLE_ENGINE_ON", one.body, true, true, false)
    vh.native("TASK::TASK_VEHICLE_DRIVE_WANDER", one.driver, one.body, 12.0, 0x104087, false)  -- drives like the game's own traffic
  else
    vh.native("TASK::TASK_WANDER_STANDARD", one.body, 10.0, 10)
  end
end

local function free_road(at) return #(vh.nearby("vehicle", at, 8) or {}) == 0 end

-- Makes something for the list, and takes it away again when all of them went while the game was loading it.
local function make(list, spawn, model, at, heading)
  local before = round
  local e = model and spawn(model, at, heading)
  if not e then pause_until = vh.ticks() + 1000 return end  -- the game has no room now
  vh.entity_owner(e, TAG)
  if round ~= before then vh.delete_entity(e) return end
  local one = {body = e, at = list == mine.cars and at or nil}
  if hidden then hide(one) end
  list[#list + 1] = one
  return one
end

local function add_person(you)
  local at = pavement(around(you, PEOPLE_NEAR, PEOPLE_FAR))
  if not at and #walkers > 0 then  -- no pavement, as on a beach: next to somebody who walks there
    local w = walkers[math.random(#walkers)]
    if there(w) then at = around(where(w), 1, 2) end
  end
  local far = at and apart(at, you)
  if not far or far < PEOPLE_NEAR or far > PEOPLE_FAR + 10 or not hidden and pops_up(at, you) then return end
  local one = make(mine.people, vh.spawn_ped, looks[math.random(math.max(#looks, 1))] or vh.find_model(ANYONE), at, math.random() * 6.28)
  if one then
    one.ready = true
    if not hidden then let_go(one) end
  end
end

local function add_car(you)
  local at, heading = road(around(you, CARS_NEAR, CARS_FAR))
  if not at or apart(at, you) < CARS_NEAR or apart(at, you) > CARS_FAR + 10 then return end
  if not free_road(at) then return end
  for _, c in ipairs(mine.cars) do if c.hid and apart(c.at, at) < 8 then return end end
  local one = make(mine.cars, vh.spawn_vehicle, vh.find_model(CARS[math.random(#CARS)]), {x = at.x, y = at.y, z = at.z + 0.5}, heading)
  if not one then return end
  local before = round
  local driver = vh.spawn_ped(looks[math.random(math.max(#looks, 1))] or vh.find_model(ANYONE), {x = at.x, y = at.y, z = at.z + 2}, heading)
  if driver then vh.entity_owner(driver, TAG) end
  if not driver or round ~= before or not there(one.body) then  -- no car without a driver in the middle of the road
    if driver then vh.delete_entity(driver) end
    for i, c in ipairs(mine.cars) do if c == one then table.remove(mine.cars, i) break end end
    if there(one.body) then vh.delete_entity(one.body) end
    if not driver then pause_until = vh.ticks() + 1000 end
    return
  end
  one.driver = driver
  vh.native("PED::SET_PED_INTO_VEHICLE", driver, one.body, -1)
  one.ready = true
  if hidden then vh.native("ENTITY::SET_ENTITY_VISIBLE", driver, false) else let_go(one) end
end

-- One at a time: a spawn waits for the game, about half a second. No mod draws in that time.
vh.every(50, function()
  local l = LEVELS[level]
  if busy or still or not l.people or vh.ticks() < pause_until then return end
  local more_people, more_cars = #mine.people < l.people, #mine.cars < l.cars
  if not more_people and not more_cars then return end
  busy = true
  turn = turn + 1
  local car = more_cars and (not more_people or turn % 5 == 0)  -- a car after every four people
  local good, why = pcall(car and add_car or add_person, where(me()))
  busy = false
  if not good then
    vh.log("Packed City: " .. tostring(why))
    pause_until = vh.ticks() + 5000
  end
end)

-- Names with a_ are people on the street. So no police, and nobody from the story.
local function street_name(e)
  local name = vh.model_name(vh.model_key(e))
  return name and name:find("^a_") and name
end

-- Empty: the game's own people and drivers go while you don't see them, ten a round. Nobody from a mission, and no parked car.
local function send_away(p, v)
  local left = 10
  local function free(e)
    return e ~= me() and vh.entity_owner(e) == nil and street_name(e) and not vh.native("ENTITY::IS_ENTITY_A_MISSION_ENTITY", e)
  end
  local function unseen(e) return vh.world_to_screen(where(e)) == nil end
  for _, car in ipairs(v or {}) do
    if left > 0 and vh.entity_owner(car) == nil and not vh.native("ENTITY::IS_ENTITY_A_MISSION_ENTITY", car) and unseen(car) then
      local inside, all_free = {}, true
      for seat = -1, 6 do
        local e = vh.native("VEHICLE::GET_PED_IN_VEHICLE_SEAT", car, seat)
        if there(e) then
          inside[#inside + 1] = e
          all_free = all_free and free(e)
        end
      end
      if #inside > 0 and all_free then
        for _, e in ipairs(inside) do vh.delete_entity(e) end
        vh.delete_entity(car)
        left = left - 1
      end
    end
  end
  for _, e in ipairs(p or {}) do
    if left > 0 and there(e) and free(e) and vh.native("PED::IS_PED_ON_FOOT", e) and unseen(e) then
      vh.delete_entity(e)
      left = left - 1
    end
  end
end

-- Twice a second: the count, who walks here, and what is too far away to keep.
local function look_round()
  if not count and level == 2 then return end
  local you = where(me())
  local p, v = vh.nearby("ped", you, RADIUS), vh.nearby("vehicle", you, RADIUS)
  if p then people = math.max(#p - 1, 0) end  -- you are one of them
  if v then cars = #v end
  if LEVELS[level].empty then return send_away(p, v) end
  if not LEVELS[level].people then return end
  walkers = {}
  for _, e in ipairs(p or {}) do
    if e ~= me() and vh.entity_owner(e) == nil and vh.native("PED::IS_PED_HUMAN", e) and vh.native("PED::IS_PED_ON_FOOT", e) then
      walkers[#walkers + 1] = e
      local key, name = vh.model_key(e), street_name(e)
      if name and not seen[key] and not name:find("nud") then
        seen[key] = true
        looks[#looks + 1] = key
      end
    end
  end
  for _, list in pairs(mine) do
    for i = #list, 1, -1 do
      if not there(list[i].body) then remove(table.remove(list, i))
      elseif apart(where(list[i].body), you) > GONE then remove(table.remove(list, i)) end
    end
  end
end
vh.every(500, look_round)

-- These hold for one frame, so the game is normal again as soon as the mod stops calling them.
local EMPTY = {
  "PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME", "PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME",
  "PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME", "VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME",
  "VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME", "VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME",
}

vh.on_frame(function()
  local l = LEVELS[level]
  if l.empty then for _, name in ipairs(EMPTY) do vh.native(name, 0.0) end end
  if not count then return end
  vh.draw.rect(0.015, 0.03, 0.17, 0.085, 0x101418C0)
  vh.draw.text(l.name .. " city", 0.025, 0.038, 0.02, 0xFF4FA3FF, 0, 2)
  vh.draw.text(people .. " people", 0.025, 0.064, 0.022, 0xFFFFFFFF)
  vh.draw.text(cars .. " vehicles", 0.105, 0.064, 0.022, 0xFFFFFFFF)
  vh.draw.text("within " .. RADIUS .. " m", 0.025, 0.09, 0.015, 0xFFFFFF90)
end)

local function set(n)
  if n < level or hidden then clear() end
  level, pause_until, hidden, still = n, 0, false, false
  look_round()
end

local names = {}
for i, l in ipairs(LEVELS) do names[i] = l.name end
local page = vh.page("Packed City")
page:choice("The city is", names, level, set)
page:toggle("Show the count", count, function(on) count = on look_round() end)
vh.on_unload(clear)

-- For other mods: vh.import("packed-city").start(4) and .stop()
function vh.exports.start(n)
  n = n or #LEVELS
  if not LEVELS[n] then return false end
  count = true
  if not hidden or n ~= level then set(n) return true end
  hidden, still = false, true  -- they are here already: all of them at once, and nobody new comes
  for _, one in ipairs(mine.people) do if one.hid and there(one.body) then let_go(one) end end
  for i = #mine.cars, 1, -1 do
    local one = mine.cars[i]
    if one.ready and one.hid and there(one.body) then
      if free_road(one.at) then let_go(one) else remove(table.remove(mine.cars, i)) end
    end
  end
  look_round()
  return true
end
-- Makes the people and cars of a level where nobody sees them. start with the same level then shows them all at once, and
-- the screen doesn't blink. made() says how many of them there are and how many it will be.
function vh.exports.prepare(n)
  n = n or #LEVELS
  if not LEVELS[n] or not LEVELS[n].people then return false end
  if hidden and level == n then return true end
  clear()
  set(n)
  count, hidden = false, true
  return true
end
function vh.exports.made()
  local l = LEVELS[level]
  return #mine.people + #mine.cars, (l.people or 0) + (l.cars or 0)
end
function vh.exports.stop() count = false set(2) end
