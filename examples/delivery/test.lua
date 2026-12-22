-- Delivery's tests, and the mission library's, offline against the Lua template's stand-in game. Run from examples/delivery/:
--   ..\..\build\Release\lua.exe test.lua
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end
local function texts()
  local t = {}
  for _, d in ipairs(fake.draws) do if d.kind == "text" then t[#t + 1] = d.text end end
  return table.concat(t, "|")
end
local function markers() local n = 0 for _ in pairs(fake.markers) do n = n + 1 end return n end
local function go(x, y) fake.player.pos = {x = x, y = y, z = 0} fake.frame() end
local function seconds(s) fake.game_time = fake.game_time + s * 1000 fake.frame() end

local function fresh()
  fake.reset()
  fake.load("mod")
  fake.player.pos = {x = 0, y = 0, z = 0}
  fake.player.heading = 0
  fake.press("F15")
  fake.frame()
end

fresh()
check("F15 starts it: the first step and one marker", texts() == "Delivery|Pick up the parcel" and markers() == 1)
go(0, 15)
fake.frame()
check("at the parcel: the next step, its marker gone", texts() == "Delivery|Wait while it's loaded" and markers() == 0)
seconds(3)
fake.frame()
check("after 3 s: the drop, with its time and marker", texts() == "Delivery|Take it to the drop  (60 s)" and markers() == 1)
go(0, 40)
check("at the drop: done, nothing drawn or marked", fake.last_note() == "Delivered!" and markers() == 0)
fake.frame()
check("done: the text is gone", texts() == "")

fresh()
go(0, 15)
seconds(3)
fake.frame()
seconds(61)
check("out of time fails it and takes the marker", fake.last_note() == "Delivery failed: out of time" and markers() == 0)

fresh()
fake.event("player_died", "{}")
fake.frame()
check("dying fails it", fake.last_note() == "Delivery failed: you died" and markers() == 0)

fresh()
local before = #fake.notes
fake.press("F15")
fake.frame()
check("F15 again stops it quietly", markers() == 0 and texts() == "" and #fake.notes == before)

-- The library by itself, through the test-lib mod. LOG has the calls in order.
local log
local function lib()
  fake.reset()
  fake.load("test-lib")
  fake.player.pos, log = {x = 0, y = 0, z = 0}, {}
  return fake.mod_vh.exports.mission
end
local function say(what) return function(why) log[#log + 1] = why and what .. " " .. why or what end end
local function said() return table.concat(log, ", ") end
local function now() return true end
local function never() return false end
local function at(x, y, z) fake.player.pos = {x = x, y = y, z = z} fake.frame() end
-- One place 5 m wide at (100, 0, 20): whether standing at X, Y, Z reaches it
local function reached(x, y, z, opts)
  local mission = lib()
  local m = mission.start{mission.reach("Go", {x = 100, y = 0, z = 20}, 5, opts)}
  at(x, y, z)
  return not m:running()
end

check("reach: just inside the radius", reached(104.9, 0, 20) and reached(100, -4.9, 20))
check("reach: just outside the radius", not reached(105.1, 0, 20) and not reached(100, -5.1, 20) and not reached(104, 4, 20))
check("reach: on a slope, up to 10 m above or below", reached(104, 0, 29.9) and reached(104, 0, 10.1))
check("reach: not from a floor over 10 m above or below", not reached(100, 0, 30.1) and not reached(100, 0, 9.9))
check("reach: opts.height", reached(100, 0, 22.9, {height = 3}) and not reached(100, 0, 23.1, {height = 3}))

local function hooks(name, more)
  local o = {start = say(name .. " start"), stop = say(name .. " stop")}
  for k, v in pairs(more or {}) do o[k] = v end
  return o
end
local far = {x = 500, y = 0, z = 0}

local mission = lib()
mission.start{
  mission.step("one", now, hooks("one")),
  mission.reach("two", {x = 9, y = 0, z = 0}, 3, hooks("two")),
  mission.wait("three", 1000, hooks("three")),
  on_done = say("done"),
}
fake.frame()
at(9, 0, 0)
seconds(1)
check("opts.start and opts.stop run once for each step, in order",
  said() == "one start, one stop, two start, two stop, three start, three stop, done")

mission = lib()
local a = mission.start{mission.reach("a", far, 3, hooks("a")), on_done = say("a done"), on_fail = say("a fail")}
local b = mission.start{title = "B", mission.reach("b", far, 3, hooks("b"))}
fake.frame()
check("start while one runs stops it first, without on_done or on_fail",
  said() == "a start, a stop, b start" and not a:running() and mission.current() == b and markers() == 1 and texts() == "B|b")
check("stop and fail on one that is over do nothing", not a:stop() and not a:fail("x") and said() == "a start, a stop, b start")

-- done() ends or replaces the mission. DONE gets the mission and the library; drawn has the texts of that frame
local drawn
local function fromDone(done)
  local mission, m = lib()
  m = mission.start{mission.step("one", function() return done(m, mission) end, hooks("one")),
    mission.reach("two", far, 3, hooks("two")), on_done = say("done"), on_fail = say("fail")}
  fake.frame()
  drawn = texts()
  fake.frame()
  return mission.current()
end
check("done() stops it: the next step doesn't start",
  not fromDone(function(m) m:stop() return true end) and said() == "one start, one stop" and markers() == 0 and texts() == "")
check("done() stops it and returns false: nothing is drawn",
  not fromDone(function(m) m:stop() end) and said() == "one start, one stop" and drawn == "")
check("done() fails it", not fromDone(function(m) m:fail("no") return true end) and said() == "one start, one stop, fail no")
local c = fromDone(function(_, mission) mission.start{title = "C", mission.reach("c", far, 3, hooks("c"))} return true end)
check("done() starts another: that one runs",
  c and c.title == "C" and said() == "one start, one stop, c start" and markers() == 1 and texts() == "C|c")

-- The same from stop(), when the step is over. LAST: it is the mission's last step
local function fromStop(stop, last)
  local mission, m = lib()
  m = mission.start{
    mission.step("one", now, {stop = function() log[#log + 1] = "one stop" stop(m, mission) end}),
    not last and mission.reach("two", far, 3, hooks("two")) or nil, on_done = say("done"), on_fail = say("fail")}
  fake.frame()
  fake.frame()
  return mission.current()
end
check("stop() stops it: called once, and the next step doesn't start",
  not fromStop(function(m) m:stop() end) and said() == "one stop" and markers() == 0 and texts() == "")
check("stop() of the last step stops it: no on_done", not fromStop(function(m) m:stop() end, true) and said() == "one stop")
check("stop() fails it: called once, then on_fail",
  not fromStop(function(m) m:fail("no") end) and said() == "one stop, fail no" and markers() == 0)
local function startC(_, mission) mission.start{title = "C", mission.reach("c", far, 3, hooks("c"))} end
c = fromStop(startC)
check("stop() starts another: that one runs", c and c.title == "C" and said() == "one stop, c start" and markers() == 1 and texts() == "C|c")
c = fromStop(startC, true)
check("stop() of the last step starts another: that one runs", c and c.title == "C" and said() == "one stop, c start" and markers() == 1)

mission = lib()
mission.start{mission.step("a", never, {stop = function() startC(nil, mission) end})}
local ok, why = pcall(mission.start, {title = "D", mission.reach("d", far, 3, hooks("d"))})
fake.frame()
check("start: an error when the old step's stop() started another, which runs on",
  not ok and why:find("started another mission", 1, true) and mission.current().title == "C" and said() == "c start" and markers() == 1)

mission = lib()
a = mission.start{mission.step("a", never, hooks("a"))}
ok, why = pcall(mission.start, {mission.step("one", now), "walk there"})
check("start: a step that isn't a table is named", not ok and why:find("step 2 is not a step", 1, true))
ok, why = pcall(mission.start, {5})
check("start: a number is named too", not ok and why:find("step 1 is not a step", 1, true))
ok, why = pcall(mission.start, {{text = "one"}, mission.step("two", now)})
check("start: a step with no done is named", not ok and why:find("step 1 is not a step", 1, true))
check("start: no steps is an error", not pcall(mission.start, {title = "none"}))
check("start: after these errors the old mission runs on", mission.current() == a and said() == "a start")

mission = lib()
mission.start{mission.step("a", never, hooks("a")), on_done = say("done"), on_fail = say("fail")}
fake.reload()
check("a reload calls the running step's stop()", said() == "a start, a stop")
log = {}
fake.reload()
check("a reload with no mission calls nothing", said() == "")

mission = lib()
ok, why = nil, nil
mission.start{mission.step("a", never, {stop = function()
  ok, why = pcall(mission.start, {mission.reach("b", {x = 5, y = 0, z = 0}), mission.step("c", never, hooks("c"))})
end})}
fake.reload()
check("a reload: a mission that the step's stop() starts never begins", ok == true and said() == "" and markers() == 0)

-- What the host does before it loads an edited main.lua. When that fails to load, the old version runs on
local function unload() for i = #fake.unloadFns, 1, -1 do fake.unloadFns[i]("reload") end end

fresh()
unload()
check("a failed reload stops the mission", markers() == 0)
ok = pcall(fake.press, "F15")  -- in the same frame as the reload
fake.frame()
fake.frame()
check("a failed reload: F15 starts the mission again", ok and texts() == "Delivery|Pick up the parcel" and markers() == 1)
fake.press("F15")
fake.frame()
check("a failed reload: F15 stops it again", texts() == "" and markers() == 0)

-- The mod's own vh.on_unload, set before the require, so it runs after the library's
mission = lib()
table.insert(fake.unloadFns, 1, function() mission.start{mission.reach("late", far, 3, hooks("late"))} end)
unload()
check("a mission started after the library's unload waits", said() == "" and markers() == 0)
fake.frame()
check("a failed reload: it starts on the next frame", said() == "late start" and markers() == 1)
mission.current():stop()
check("a failed reload: its stop() is called", said() == "late start, late stop" and markers() == 0)
mission = lib()
table.insert(fake.unloadFns, 1, function() mission.start{mission.reach("late", far, 3, hooks("late"))} end)
fake.reload()
fake.frame()
check("a reload that works: it never starts, so no stop() is missed", said() == "" and markers() == 0)

print(string.format("%s: %d passed, %d failed", failed == 0 and "PASS" or "FAIL", passed, failed))
os.exit(failed == 0 and 0 or 1)
