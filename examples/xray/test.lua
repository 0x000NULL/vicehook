-- Tests the debugdraw library (lua/lib/debugdraw.lua) and the Debug view example offline.
-- From this folder: ..\..\build\Release\lua.exe test.lua
-- The camera is at 0, 0, 0 and looks north with a 90 degree view, so 10 metres ahead the window shows 10 metres to
-- each side and 10 up and down. The numbers below come from that, by hand.
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end
local function near(a, b) return type(a) == "number" and math.abs(a - b) < 1e-6 end
local function at(x, y, z) return {x = x, y = y, z = z} end
local function camera(pitch, yaw, fov)
  fake.natives["CAM::GET_GAMEPLAY_CAM_COORD"] = function() return at(0, 0, 0) end
  fake.natives["CAM::GET_GAMEPLAY_CAM_ROT"] = function() return at(math.rad(pitch or 0), 0, math.rad(yaw or 0)) end
  fake.natives["CAM::GET_GAMEPLAY_CAM_FOV"] = function() return fov or 90 end
end
local dd
local function library(pitch, yaw, w, h)
  fake.reset()
  fake.screen = {w or 1000, h or 1000}
  camera(pitch, yaw)
  fake.load("test-lib")
  dd = fake.mod_vh.exports.debugdraw
  fake.player.pos = at(0, 0, 0)
end
local function lines()
  local n = 0
  for _, d in ipairs(fake.draws) do if d.kind == "line" then n = n + 1 end end
  return n
end
local function clear() for i = #fake.draws, 1, -1 do fake.draws[i] = nil end end
local function isAt(pos, x, y, depth)
  local px, py, pd = dd.project(pos)
  return near(px, x) and near(py, y) and (not depth or near(pd, depth))
end
local function hasLine(x1, y1, x2, y2)
  for _, d in ipairs(fake.draws) do
    if d.kind == "line" and ((near(d.x1, x1) and near(d.y1, y1) and near(d.x2, x2) and near(d.y2, y2))
                             or (near(d.x1, x2) and near(d.y1, y2) and near(d.x2, x1) and near(d.y2, y1))) then
      return true
    end
  end
  return false
end
local function fails(text, fn, ...)
  local ok, err = pcall(fn, ...)
  return not ok and tostring(err):find(text, 1, true) ~= nil
end

-- ---- where a point is ------------------------------------------------------------------------------------------
library()
check("project: straight ahead is the middle, 10 metres away", isAt(at(0, 10, 0), 0.5, 0.5, 10))
check("project: 10 right at 10 ahead is the right edge", isAt(at(10, 10, 0), 1, 0.5, 10))
check("project: 10 up at 10 ahead is the top edge", isAt(at(0, 10, 10), 0.5, 0, 10))
check("project: 5 left and 5 down at 10 ahead is a quarter in from the edges", isAt(at(-5, 10, -5), 0.25, 0.75, 10))
check("project: behind is nil", dd.project(at(0, -10, 0)) == nil)
check("project: works while the drawing is off", not dd.shown())
library(0, 90)
check("yaw 90 looks west", isAt(at(-10, 0, 0), 0.5, 0.5, 10))
check("yaw 90: north is on the right", isAt(at(-10, 10, 0), 1, 0.5))
library(45, 0)
check("pitch 45 looks up", isAt(at(0, 10, 10), 0.5, 0.5, math.sqrt(200)))
library(45, 90)
check("pitch 45 and yaw 90 look up and west", isAt(at(-10, 0, 10), 0.5, 0.5, math.sqrt(200)))
library(0, 0, 2000, 1000)
check("a window twice as wide halves the x offset and keeps y", isAt(at(10, 10, 10), 0.75, 0))
library()
camera(0, 0, 53.13010235415598)  -- half of it has a tangent of 1/2
check("a smaller view makes things bigger", isAt(at(2.5, 10, 2.5), 0.75, 0.25))

-- ---- lines -----------------------------------------------------------------------------------------------------
library()
dd.show(true)
check("line: drawn, true", dd.line(at(-5, 10, 0), at(5, 10, 0)) == true and lines() == 1 and hasLine(0.25, 0.5, 0.75, 0.5))
check("line: default colour and width", fake.draws[1].color == 0xFFD24AFF and near(fake.draws[1].width, 0.002))
dd.line(at(-5, 10, 0), at(5, 10, 0), 0x112233FF, 0.01)
check("line: its own colour and width", fake.draws[2].color == 0x112233FF and near(fake.draws[2].width, 0.01))
clear()
-- from 10 ahead to 10 behind, 1 to the right: cut 0.1 ahead, where 1 metre right is x = 0.5 + 1 / 0.2 = 5.5
check("line: one end behind the camera is cut", dd.line(at(1, 10, 0), at(1, -10, 0)) and hasLine(0.55, 0.5, 5.5, 0.5))
clear()
check("line: the other end behind is cut the same", dd.line(at(1, -10, 0), at(1, 10, 0)) and hasLine(5.5, 0.5, 0.55, 0.5))
clear()
check("line: all behind draws nothing", dd.line(at(1, -10, 0), at(1, -5, 0)) == false and #fake.draws == 0)
check("line: all outside the window draws nothing", dd.line(at(30, 10, 0), at(40, 10, 0)) == false and #fake.draws == 0)
local nan, inf = 0 / 0, math.huge
check("numbers that aren't finite draw nothing",
      dd.line(at(nan, 10, 0), at(0, 10, 0)) == false and dd.line(at(0, inf, 0), at(0, 10, 0)) == false
      and dd.line(at(0, 10, 0), at(1, 10, 0), nil, nan) == false and dd.box(at(0, 10, nan), at(1, 1, 1)) == false
      and dd.sphere(at(0, 10, 0), inf) == false and dd.text(at(0, inf, 0), "x") == false
      and dd.project(at(nan, 10, 0)) == nil and #fake.draws == 0)

-- ---- boxes, spheres and text -----------------------------------------------------------------------------------
-- a box 10 wide, 10 deep and 10 high, 15 ahead: its near side is 10 ahead, its far side 20
check("box: 12 lines", dd.box(at(0, 15, 0), at(10, 10, 10)) == true and lines() == 12)
check("box: its near side, far side and an edge between", hasLine(0.25, 0.75, 0.75, 0.75) and hasLine(0.375, 0.375, 0.625, 0.375)
      and hasLine(0.75, 0.25, 0.625, 0.375))
clear()
-- 2 wide and 10 deep, turned a quarter: now 10 wide and 2 deep, so 11 ahead its near side is 10 ahead
dd.box(at(0, 11, 0), at(2, 10, 10), nil, math.pi / 2)
check("box: a heading turns it", lines() == 12 and hasLine(0.25, 0.75, 0.75, 0.75))
clear()
-- turned left by the angle with sine 0.6 and cosine 0.8, the corner 1 right and 2 ahead is 0.4 left and 2.2 ahead
dd.box(at(0, 7.8, 0), at(2, 4, 10), nil, math.asin(0.6))
check("box: the turn is to the left, as a heading is", hasLine(0.48, 0.25, 0.48, 0.75))
clear()
check("sphere: three rings of 16 lines", dd.sphere(at(0, 20, 0), 5) == true and lines() == 48)
-- the ring across the view: top at 5 up, 20 ahead; the next point is 22.5 degrees on
check("sphere: the ring across the view", hasLine(0.5, 0.375, 0.5 + 5 * 0.3826834324 / 40, 0.5 - 5 * 0.9238795325 / 40))
clear()
check("text: true, centred on the point", dd.text(at(5, 10, 0), "here") == true and #fake.draws == 1)
local t = fake.draws[1]
check("text: its place, size, colour and alignment", t.text == "here" and near(t.x, 0.75) and near(t.y, 0.5 - 0.009)
      and near(t.size, 0.018) and t.color == 0xFFD24AFF and t.align == 1)
clear()
check("text: behind the camera draws nothing", dd.text(at(0, -5, 0), "x") == false and #fake.draws == 0)

-- ---- off, and what it costs -----------------------------------------------------------------------------------
library()
check("off at first", dd.shown() == false)
fake.calls = {}
local ok = true
for _, name in ipairs({"line", "box", "sphere", "text", "entity"}) do
  ok = ok and dd[name](at(0, 10, 0), at(1, 10, 0), 1) == false and dd[name]("bad", {}, "bad", "bad") == false
       and dd[name]() == false
end
check("off: every drawing function is false, with good and bad arguments", ok)
check("off: no native and no drawing", #fake.calls == 0 and #fake.draws == 0)
check("show() flips, show(true) and show(false) set", dd.show() == true and dd.shown() and dd.show() == false
      and dd.show(true) == true and dd.show(true) == true and dd.show(false) == false and not dd.shown())
dd.show(true)
fake.frame()
fake.calls = {}
for i = 1, 100 do dd.line(at(0, 10, 0), at(i / 100, 10, 0)) end
check("100 lines read the camera once", lines() == 100 and #fake.calls == 3 and #fake.called("CAM::GET_GAMEPLAY_CAM_COORD") == 1
      and #fake.called("CAM::GET_GAMEPLAY_CAM_ROT") == 1 and #fake.called("CAM::GET_GAMEPLAY_CAM_FOV") == 1)
camera(0, 90)
check("the camera stays the same for the rest of the frame", isAt(at(0, 10, 0), 0.5, 0.5))
fake.frame()
check("the next frame reads it again", isAt(at(-10, 0, 0), 0.5, 0.5) and #fake.called("CAM::GET_GAMEPLAY_CAM_COORD") == 2)

-- ---- wrong arguments, while on --------------------------------------------------------------------------------
check("line: a wrong end is an error with its name", fails("debugdraw.line: a must be {x, y, z}", dd.line, 5, at(0, 0, 0))
      and fails("debugdraw.line: b must be {x, y, z}", dd.line, at(0, 0, 0), {x = 1, y = 2}))
check("line: a wrong colour or width is an error", fails("debugdraw.line: color", dd.line, at(0, 0, 0), at(0, 0, 0), "red")
      and fails("debugdraw.line: width", dd.line, at(0, 0, 0), at(0, 0, 0), 1, "wide"))
check("box: wrong arguments", fails("debugdraw.box: center", dd.box) and fails("debugdraw.box: size", dd.box, at(0, 0, 0), 5)
      and fails("debugdraw.box: heading", dd.box, at(0, 0, 0), at(1, 1, 1), 1, "north"))
check("sphere: wrong arguments", fails("debugdraw.sphere: center", dd.sphere) and fails("debugdraw.sphere: radius", dd.sphere, at(0, 0, 0)))
check("text: wrong arguments", fails("debugdraw.text: pos", dd.text) and fails("debugdraw.text: text", dd.text, at(0, 0, 0)))
check("project and show: wrong arguments", fails("debugdraw.project: pos", dd.project) and fails("debugdraw.show: on", dd.show, 1))

-- ---- entities --------------------------------------------------------------------------------------------------
library()
dd.show(true)
fake.models[1], fake.models[2], fake.models[3] = {}, {}, {}
local vh = fake.mod_vh
local ped = vh.spawn_ped(1, at(0, 12, 0), 0)
local car = vh.spawn_vehicle(2, at(0, 30, 0), 0)
local cone = vh.spawn_object(3, at(3, 4, 0), 0)
local function said() return fake.draws[#fake.draws] and fake.draws[#fake.draws].text end
check("entity: a ped's kind and distance", dd.entity(ped) == true and said() == "ped 12 m" and lines() == 0)
check("entity: a vehicle's", dd.entity(car) and said() == "vehicle 30 m")
check("entity: an object's", dd.entity(cone) and said() == "object 5 m")
check("entity: the mod's own text and colour", dd.entity(ped, "Bob", {color = 0xFFFFFFFF}) and said() == "Bob"
      and fake.draws[#fake.draws].color == 0xFFFFFFFF)
ped.dead = true
check("entity: a dead one says so", dd.entity(ped) and said() == "ped 12 m (dead)")
check("entity: but not after the mod's own text", dd.entity(ped, "Bob") and said() == "Bob")
clear()
check("entity: past range draws nothing", dd.entity(car, nil, {range = 29}) == false and #fake.draws == 0)
check("entity: in range it does", dd.entity(car, nil, {range = 31}) == true)
clear()
-- a ped's box is 0.6 wide and deep and 1.9 high: at 12 ahead, the near side is 11.7 ahead
check("entity: a ped's box", dd.entity(ped, nil, {box = true}) and lines() == 12
      and hasLine(0.5 - 0.3 / 23.4, 0.5 - 0.95 / 23.4, 0.5 + 0.3 / 23.4, 0.5 - 0.95 / 23.4))
clear()
-- a vehicle's is 2 wide, 4.6 deep and 1.5 high: at 30 ahead, the near side is 27.7 ahead
check("entity: a vehicle's box", dd.entity(car, nil, {box = true}) and lines() == 12
      and hasLine(0.5 - 1 / 55.4, 0.5 + 0.75 / 55.4, 0.5 + 1 / 55.4, 0.5 + 0.75 / 55.4))
clear()
check("entity: an object's box needs its size", fails("debugdraw.entity: an object needs its size", dd.entity, cone, nil, {box = true}))
check("entity: an object with its size", dd.entity(cone, nil, {box = at(1, 1, 1)}) and lines() == 12)
clear()
check("entity: wrong options", fails("debugdraw.entity: opts", dd.entity, ped, nil, 5)
      and fails("debugdraw.entity: box", dd.entity, ped, nil, {box = 5}) and fails("debugdraw.entity: range", dd.entity, ped, nil, {range = "far"}))
vh.delete_entity(ped)
check("entity: a deleted one or none draws nothing, no error", dd.entity(ped) == false and dd.entity(nil) == false and #fake.draws == 0)

-- ---- no window, and a reload ----------------------------------------------------------------------------------
fake.frame()
fake.screen = {}
check("no window: false and no error", dd.line(at(0, 10, 0), at(1, 10, 0)) == false and dd.box(at(0, 10, 0), at(1, 1, 1)) == false
      and dd.sphere(at(0, 10, 0), 1) == false and dd.text(at(0, 10, 0), "x") == false and dd.entity(car) == false
      and dd.project(at(0, 10, 0)) == nil and #fake.draws == 0)
fake.reload()
dd = fake.mod_vh.exports.debugdraw
check("a reload turns it off", dd.shown() == false)

-- ---- the example ----------------------------------------------------------------------------------------------
fake.reset()
fake.screen = {1000, 1000}
camera()
fake.models[1], fake.models[2] = {name = "a_m_y_aa_tourist_casual_mixed_mid_00", kind = "ped"}, {name = "banshee", kind = "vehicle"}
fake.player.pos = at(0, 10, 0)
fake.load("mod")
fake.frame(3)
check("example: nothing drawn at load", #fake.draws == 0)
fake.press("F15")
fake.frame()
check("example: F15 turns it on: the area and the two directions, and nothing was spawned", lines() == 50 and #fake.draws == 52)
fake.press("F15")
fake.frame()
check("example: F15 turns it off", #fake.draws == 0)
local function area() return fake.draws[#fake.draws - 5].color end  -- the area's last line, before the two directions
fake.select("Debug view", "Spawn a ped and a car to look at")
fake.frame()
-- 50, and for each of the two a box of 12 and a line from the player
check("example: a ped and a car, each with a label, a box and a line", lines() == 76 and #fake.draws == 80)
check("example: the area is red, the car is outside it", area() == 0xFF5A5AFF)
fake.player.pos = at(3, 17, 0)  -- 3 metres from the car
fake.frame()
check("example: the area is green with the car in it", area() == 0x5CE07AFF)
fake.select("Debug view", "Delete them")
fake.frame()
check("example: deleted, nothing of them is left", lines() == 50 and #fake.draws == 52)

print(string.format("%s: %d passed, %d failed", failed == 0 and "PASS" or "FAIL", passed, failed))
os.exit(failed == 0 and 0 or 1)
