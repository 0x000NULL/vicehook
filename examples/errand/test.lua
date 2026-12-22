-- Offline test of examples/errand and the nav library, in the Lua template's stand-in game.
-- From this folder: ..\..\build\Release\lua.exe test.lua
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end
local function at(x, y, z) return {x = x, y = y, z = z or 0} end
local function fails(text, fn, ...)
  local ok, err = pcall(fn, ...)
  return not ok and tostring(err):find(text, 1, true) ~= nil
end

local nav, mission, vh, ped, car, driver, node, ends
local WALK, DRIVE, CLEAR = "TASK::TASK_GO_TO_COORD_ANY_MEANS", "TASK::TASK_VEHICLE_DRIVE_TO_COORD", "TASK::CLEAR_PED_TASKS"
local function calls(name) return #fake.called(name) end
local function last(name) local c = fake.called(name) return c[#c].args end
local function markers() local n = 0 for _ in pairs(fake.markers) do n = n + 1 end return n end
local function put(buffer, v) buffer:set_f32(0, v.x) buffer:set_f32(4, v.y) buffer:set_f32(8, v.z) end
local function ended(_, state, reason) ends[#ends + 1] = state .. " " .. tostring(reason) end
local function is(trip, state, reason) local s, r = trip:state() return s == state and r == reason end
-- ms of play, and of game time unless it is paused
local function play(ms, paused)
  for _ = 1, ms // 50 do
    if not paused then fake.game_time = fake.game_time + 50 end
    fake.frame()
  end
end
local function roads()
  node = at(100, 0)
  fake.natives["PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING"] = function(_, out, heading)
    if not node then return false end
    put(out, node)
    heading:set_f32(0, 1.5)
    return true
  end
end
local function fresh()
  fake.reset()
  fake.frame_ms = 50
  fake.load("test-lib")
  vh = fake.mod_vh
  nav, mission = vh.exports.nav, vh.exports.mission
  fake.models[1], fake.models[2] = {name = "someone", kind = "ped"}, {name = "banshee", kind = "vehicle"}
  ped, driver, car = vh.spawn_ped(1, at(0, 0), 0), vh.spawn_ped(1, at(0, 10), 0), vh.spawn_vehicle(2, at(0, 10), 0)
  vh.native("PED::SET_PED_INTO_VEHICLE", driver, car, -1)
  roads()
  ends = {}
end

-- 1. the task
fresh()
local trip = nav.walk(ped, at(50, 0), {marker = true, on_end = ended})
local a = last(WALK)
check("walk: one task, at a walk", calls(WALK) == 1 and a[1] == ped and a[2].x == 50 and a[3] == 1.0 and a[4] == nil and a[7] == -1.0)
check("walk: noise and fights are ignored", last("PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS")[2] == true)
check("walk: it is going, with a marker", is(trip, "going") and not trip:arrived() and trip:left() == 50 and markers() == 1)
local other = nav.walk(driver, at(50, 0), {run = true})
check("walk: run", last(WALK)[3] == 2.0 and other:stop())
-- 2. arriving
ped.pos = at(47.9, 0)
play(500)
check("walk: outside the radius it is still going", is(trip, "going"))
ped.pos = at(48.1, 0, 5)
local before = calls(CLEAR)
play(1000)
check("walk: inside it, arrived", trip:arrived() and is(trip, "arrived") and #ends == 1 and ends[1] == "arrived nil")
check("walk: the marker is gone and the task is left alone", markers() == 0 and calls(CLEAR) == before)
check("walk: the timer stops with the last trip", #fake.timers == 0)
check("stop: after the end it does nothing", trip:stop() == false and trip:arrived() and #ends == 1)
-- 3. another floor
fresh()
ped.pos = at(50, 0, -20)
trip = nav.walk(ped, at(50, 0))
play(1000)
check("walk: 20 m below is not there", is(trip, "going"))
trip = nav.walk(ped, at(50, 0), {height = 25})
play(500)
check("walk: height lets it", trip:arrived())
-- 4. stuck
fresh()
local tries = {}
trip = nav.walk(ped, at(50, 0), {on_end = ended, on_stuck = function(t, n) tries[#tries + 1] = n check("on_stuck: gets the trip", t:state() == "going") end})
play(5900)
check("stuck: nothing before 6 s", calls(WALK) == 1)
play(400)
check("stuck: the task again after 6 s", calls(WALK) == 2)
play(6000)
check("stuck: and after 12 s", calls(WALK) == 3 and is(trip, "going"))
play(6500)
check("stuck: gave up after 18 s", is(trip, "gave_up", "stuck") and ends[1] == "gave_up stuck" and #ends == 1 and calls(WALK) == 3 and calls(CLEAR) == 1)
check("on_stuck: before tries 2 and 3", #tries == 2 and tries[1] == 2 and tries[2] == 3)
fresh()
trip = nav.walk(ped, at(50, 0), {retries = 0, stuck_ms = 1000})
play(1500)
check("stuck: no retries", is(trip, "gave_up", "stuck") and calls(WALK) == 1)
trip = nav.walk(ped, at(50, 0), {stuck_ms = 1000, on_stuck = function(t) t:stop() end})
play(3000)
check("on_stuck: can stop the trip", is(trip, "stopped") and calls(WALK) == 2)
for _, case in ipairs({{"gone", function() vh.delete_entity(driver) end}, {"dead", function() driver.dead = true end},
                       {"left the vehicle", function() car.driver = nil end}, {"left the vehicle", function() vh.delete_entity(car) end}}) do
  fresh()
  trip = nav.drive(driver, car, at(100, 0), {stuck_ms = 1000, marker = true, on_stuck = case[2], on_end = ended})
  play(1500)
  check("on_stuck: no new task when it is " .. case[1], calls(DRIVE) == 1 and is(trip, "lost", case[1]) and #ends == 1 and markers() == 0)
end
fresh()
local started, when = fake.game_time, {}
trip = nav.walk(ped, at(50, 0), {on_stuck = function(_, n)
  when[#when + 1] = fake.game_time - started
  vh.wait(n == 2 and 2000 or 9000)  -- the second one is longer than stuck_ms
end, on_end = ended})
play(8500)
check("on_stuck: a wait in it uses up no try", #when == 1 and calls(WALK) == 2 and is(trip, "going"))
play(14000)
check("on_stuck: and not when it is longer than stuck_ms", #when == 2 and when[2] >= 14000 and calls(WALK) == 2 and is(trip, "going"))
play(1000)
check("on_stuck: the task comes after the wait", calls(WALK) == 3 and is(trip, "going"))
play(6500)
check("on_stuck: then it gives up as before", is(trip, "gave_up", "stuck") and #ends == 1 and calls(WALK) == 3)
-- 5. paused
fresh()
trip = nav.walk(ped, at(50, 0), {timeout_ms = 5000})
play(30000, true)
check("pause: no time goes by", is(trip, "going") and calls(WALK) == 1)
-- 6. moving, but not to there
trip = nav.drive(driver, car, at(100, 5), {timeout_ms = 40000, on_end = ended})
for _ = 1, 39 do car.pos = at(car.pos.x - 4, 10) play(1000) end
check("drive: a car moving away is not stuck", is(trip, "going") and calls(DRIVE) == 1)
car.pos = at(-500, 10)
play(1500)
check("drive: timeout_ms ends it", is(trip, "gave_up", "timeout") and ends[1] == "gave_up timeout")
-- 7. lost
for _, case in ipairs({{"dead", function() driver.dead = true end}, {"gone", function() vh.delete_entity(driver) end},
                       {"left the vehicle", function() car.driver = nil end}, {"left the vehicle", function() vh.delete_entity(car) end}}) do
  fresh()
  trip = nav.drive(driver, car, at(100, 0), {on_end = ended, marker = "objective"})
  case[2]()
  play(300)
  check("lost: " .. case[1], is(trip, "lost", case[1]) and ends[1] == "lost " .. case[1] and #ends == 1 and markers() == 0 and calls(CLEAR) == 0)
end
fresh()
trip = nav.walk(ped, at(5, 0))
vh.delete_entity(ped)
check("left: nil when the ped is gone", trip:left() == nil)
-- 8. roads
fresh()
node = at(120, 0, 3)
trip = nav.drive(driver, car, at(100, 0, 90))
a = last(DRIVE)
check("drive: to the road, like traffic", a[1] == driver and a[2] == car and a[3].x == 120 and a[3].z == 3 and a[4] == 15 and a[7] == 0x104087
      and a[8] == 8 and a[9] == -1.0)
car.pos = at(113, 0, 3)
play(300)
check("drive: arrived at the road", trip:arrived())
nav.drive(driver, car, at(300, 0), {offroad = true, speed = 5, style = 1, radius = 3})
a = last(DRIVE)
check("drive: offroad takes the place as it is", a[3].x == 300 and a[4] == 5 and a[7] == 1 and a[8] == 3)
local r = nav.road(at(100, 0))
check("road: its place and heading", r.pos.x == 120 and r.pos.z == 3 and r.heading == 1.5)
check("road: past max it is nil", nav.road(at(100, 0), 19) == nil and nav.road(at(300, 0)) == nil)
node = nil
local n, none, why = calls(DRIVE), nav.drive(driver, car, at(100, 0))
check("drive: no road", none == nil and why == "no road near there" and calls(DRIVE) == n and nav.road(at(100, 0)) == nil)
-- the waypoint
check("waypoint: none", nav.waypoint() == nil)
fake.natives["HUD::IS_WAYPOINT_ACTIVE"] = function() return true end
fake.natives["MAP::_GET_WAYPOINT_COORDS"] = function() return at(7, 8, 9) end
check("waypoint: its place", nav.waypoint().x == 7 and nav.waypoint().z == 9)
-- pavement, on its own
fake.natives["PATHFIND::GET_SAFE_COORD_FOR_PED"] = function(_, _, out) put(out, at(30, 4, 1)) return true end
check("pavement: a place, or nil past max", nav.pavement(at(0, 0)).y == 4 and nav.pavement(at(0, 0), 20) == nil)
fake.natives["PATHFIND::GET_SAFE_COORD_FOR_PED"] = function() return false end
check("pavement: none", nav.pavement(at(0, 0)) == nil)
check("pavement: wrong arguments", fails("nav.pavement: pos must be {x, y, z}", nav.pavement, 5) and fails("nav.pavement: max", nav.pavement, at(0, 0), "far"))
-- 9. two trips
fresh()
trip = nav.walk(ped, at(50, 0), {on_end = ended, marker = true})
other = nav.walk(ped, at(0, 50), {marker = true})
check("same ped: the old trip is replaced", is(trip, "stopped", "replaced") and ends[1] == "stopped replaced" and is(other, "going")
      and markers() == 1 and calls(CLEAR) == 0)
check("stop: true once, and the task is cleared", other:stop() == true and other:stop() == false and calls(CLEAR) == 1 and markers() == 0)
local chained, refused
trip = nav.walk(ped, at(1, 0), {on_end = function() chained = nav.walk(ped, at(90, 0)) end})
play(300)
check("on_end: can start the next trip", trip:arrived() and is(chained, "going") and #fake.timers == 1)
trip = nav.walk(ped, at(50, 0), {on_end = function() chained, refused = nav.walk(ped, at(90, 0)) end})
other = nav.walk(ped, at(0, 50))
check("on_end: a replaced trip can't push out the new one", chained == nil and refused == "another trip is starting" and is(other, "going"))
other:stop()
trip = nav.walk(ped, at(50, 0), {on_end = function() error("a mod's mistake") end})
check("on_end: its error reaches the mod", fails("a mod's mistake", nav.walk, ped, at(0, 50), {marker = true}) and markers() == 0)
trip = nav.walk(ped, at(0, 50))
check("on_end: and the ped can go again", is(trip, "going"))
for _, case in ipairs({{"no such ped", function() vh.delete_entity(driver) vh.delete_entity(car) end}, {"the ped is dead", function() driver.dead = true end},
                       {"not driving that vehicle", function() car.driver = nil end}, {"not driving that vehicle", function() vh.delete_entity(car) end}}) do
  fresh()
  trip = nav.drive(driver, car, at(100, 0), {on_end = function() ends[#ends + 1] = "end" case[2]() end})
  other, refused = nav.drive(driver, car, at(200, 0), {marker = true, on_end = ended})
  play(500)
  check("on_end: the next trip doesn't start, " .. case[1], other == nil and refused == case[1] and calls(DRIVE) == 1 and #ends == 1
        and markers() == 0 and #fake.timers == 0)
end
-- The first on_end starts a trip that ends another ped's, and only then one for its own ped
fresh()
nav.walk(ped, at(50, 0), {on_end = function() nav.drive(driver, car, at(300, 0), {offroad = true}) chained, refused = nav.walk(ped, at(60, 0)) end})
nav.drive(driver, car, at(100, 0))
other = nav.walk(ped, at(70, 0))
check("on_end: two trips for one ped never go at once", chained == nil and refused == "another trip is starting" and is(other, "going"))
-- 10. reload
fresh()
trip = nav.walk(ped, at(50, 0), {on_end = ended, marker = true})
local late, lateWhy
vh.on_unload(function() vh.delete_entity(driver) end)
local gone = nav.walk(driver, at(50, 0))
local old = nav
fake.reload()
late, lateWhy = old.walk(ped, at(50, 0))
check("reload: the task is cleared and the marker is gone", is(trip, "stopped") and calls(CLEAR) == 1 and last(CLEAR)[1] == ped and markers() == 0)
check("reload: on_end does not run", #ends == 0 and is(gone, "stopped"))
check("reload: nothing starts while the mod closes", late == nil and lateWhy == "the mod is closing")
-- 11. wrong input, and what can happen in play
fresh()
check("walk: no ped", select(2, nav.walk(nil, at(1, 1))) == "no such ped")
check("walk: not an entity", fails("nav.walk: ped must be an entity", nav.walk, 5, at(1, 1)))
check("walk: a car", fails("nav.walk: ped must be a ped", nav.walk, car, at(1, 1)))
check("walk: a bad place", fails("nav.walk: pos must be {x, y, z}", nav.walk, ped, {1, 2, 3}) and fails("nav.walk: pos", nav.walk, ped, at(0 / 0, 1)))
check("walk: bad options", fails("nav.walk: opts must be a table", nav.walk, ped, at(1, 1), 5)
      and fails("nav.walk: there is no option speed", nav.walk, ped, at(1, 1), {speed = 5})
      and fails("nav.walk: radius must be a number above 0", nav.walk, ped, at(1, 1), {radius = 0})
      and fails("nav.walk: retries must be a whole number", nav.walk, ped, at(1, 1), {retries = 1.5})
      and fails("nav.walk: run must be a boolean", nav.walk, ped, at(1, 1), {run = 1})
      and fails("nav.walk: on_end must be a function", nav.walk, ped, at(1, 1), {on_end = "x"})
      and fails("nav.walk: marker", nav.walk, ped, at(1, 1), {marker = {}}))
check("drive: not a vehicle", fails("nav.drive: vehicle must be an entity", nav.drive, driver, 5, at(1, 1))
      and fails("nav.drive: vehicle must be a vehicle", nav.drive, driver, ped, at(1, 1))
      and fails("nav.drive: pos must be {x, y, z}", nav.drive, driver, car)
      and fails("nav.drive: there is no option run", nav.drive, driver, car, at(1, 1), {run = true}))
check("drive: no vehicle", select(2, nav.drive(driver, nil, at(1, 1))) == "no such vehicle")
check("drive: not the driver", select(2, nav.drive(ped, car, at(1, 1))) == "not driving that vehicle")
check("road: wrong arguments", fails("nav.road: pos must be {x, y, z}", nav.road) and fails("nav.road: max must be", nav.road, at(1, 1), 0))
check("wrong input starts nothing", calls(WALK) == 0 and calls(DRIVE) == 0 and #fake.timers == 0 and markers() == 0)
ped.dead = true
check("walk: a dead ped", select(2, nav.walk(ped, at(1, 1))) == "the ped is dead")
-- 12. in a mission
fresh()
trip = nav.drive(driver, car, at(100, 0))
mission.start{title = "Meet", mission.step("Wait for the car", function() return trip:arrived() end)}
play(500)
local stepBefore = mission.current() ~= nil
car.pos = at(100, 0)
play(1000)
check("mission: a step waits for the trip", stepBefore and trip:arrived() and mission.current() == nil)

-- the example mod
local function errand()
  fake.reset()
  fake.frame_ms = 50
  fake.screen = {1000, 1000}
  fake.models[1], fake.models[2] = {name = "a_m_y_aa_tourist_casual_mixed_mid_00", kind = "ped"}, {name = "banshee", kind = "vehicle"}
  roads()
  -- A road straight up the y axis, 5 m to the side and 300 m long
  fake.natives["PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING"] = function(pos, out, heading)
    if not node then return false end
    put(out, at(5, math.max(-300, math.min(300, pos.y))))
    heading:set_f32(0, 0)
    return true
  end
  fake.load("mod")
  fake.frame(3)
end
local function press() fake.press("F15") fake.frame(5) end
errand()
press()
a = last(DRIVE)
car, driver = a[2], a[1]
check("errand: a car with a driver goes up the road", car.kind == "vehicle" and driver.kind == "ped" and a[3].x == 5 and a[3].y == 150
      and fake.noted("The car drives up the road") and markers() == 1)
fake.draws = {}
fake.frame()
check("errand: the metres left", fake.draws[1] and fake.draws[1].text:find("m to go", 1, true) ~= nil)
car.pos = at(5, 150)
play(300)
check("errand: there", fake.noted("The car is there!") and car.deleted and driver.deleted and markers() == 0)
fake.natives["HUD::IS_WAYPOINT_ACTIVE"] = function() return true end
fake.natives["MAP::_GET_WAYPOINT_COORDS"] = function() return at(9, 200, 0) end
press()
car, driver = last(DRIVE)[2], last(DRIVE)[1]
check("errand: to the waypoint", last(DRIVE)[3].y == 200 and fake.noted("The car drives to your waypoint"))
press()
check("errand: the key stops it", fake.noted("Errand stopped") and car.deleted and driver.deleted)
fake.natives["MAP::_GET_WAYPOINT_COORDS"] = function() return at(900, 0, 0) end
press()
check("errand: a waypoint too far away", fake.noted("No road there. Set a waypoint nearer to you") and markers() == 0)
fake.natives["MAP::_GET_WAYPOINT_COORDS"] = function() return at(9, 200, 0) end
press()
car, driver = last(DRIVE)[2], last(DRIVE)[1]
play(50000)
check("errand: stuck", fake.noted("The car didn't get there: it got stuck") and car.deleted)
press()
car, driver = last(DRIVE)[2], last(DRIVE)[1]
for i = 1, 310 do car.pos = at(20 * math.cos(i), 20 * math.sin(i)) play(1000) end
check("errand: a car that drives in circles", fake.noted("The car didn't get there: it took too long") and car.deleted and driver.deleted)
press()
car, driver = last(DRIVE)[2], last(DRIVE)[1]
fake.reload()
check("errand: a reload removes both", car.deleted and driver.deleted and markers() == 0)
node = nil
fake.frame(3)
press()
check("errand: no road near the player", fake.noted("Go near a road first"))

print(string.format("%s: %d passed, %d failed", failed == 0 and "PASS" or "FAIL", passed, failed))
os.exit(failed == 0 and 0 or 1)
