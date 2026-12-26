-- Offline tests, against the Lua template's stand-in game. Run from examples/explosion-lab/:
--   ..\..\build\Release\lua.exe test.lua
if not test then return assert(loadfile("../../template-lua/tools/test.lua"))("test.lua") end
local BOOM, SPEED, FIRE = "FIRE::ADD_EXPLOSION", "MISC::SET_TIME_SCALE", "FIRE::STOP_FIRE_IN_RANGE"
local function run(s) for _ = 1, math.ceil(s * 1000 / fake.frame_ms) do fake.frame() end end
local function last(name) local c = fake.called(name) return c[#c] and c[#c].args end
local function cars()
  local n = 0
  for _, e in ipairs(fake.entities) do if e.kind == "vehicle" then n = n + 1 end end
  return n
end
local function setup()
  fake.natives["ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS"] = function(_, o) return {x = 100 + o.x, y = 200 + o.y, z = 5 + o.z} end
  fake.natives["ENTITY::DOES_ENTITY_EXIST"] = function(e) return e ~= nil and not e.deleted end
  fake.models[1] = {name = "banshee", kind = "vehicle"}
  fake.load("mod") fake.frame()
end

test("one blast ahead, slow, then normal speed again", function()
  setup() fake.press("NUMPAD0") run(0.2)
  eq(#fake.called(BOOM), 1) eq(last(BOOM)[1].y, 230) eq(last(BOOM)[2], 43) eq(last(BOOM)[3], 1.0) eq(last(SPEED)[1], 0.25)
  run(3) eq(last(SPEED)[1], 1.0) local n = #fake.called(SPEED) run(1) eq(#fake.called(SPEED), n, "no more calls")
end)
test("the menu picks the type and the pattern", function()
  setup() fake.select("Explosion Lab", "Type") fake.select("Explosion Lab", "Pattern") fake.press("NUMPAD0") run(3)
  eq(#fake.called(BOOM), 8) eq(last(BOOM)[2], 44)
end)
test("no pattern has more than 16 blasts", function()
  setup() for _ = 1, 2 do fake.select("Explosion Lab", "Pattern") end fake.press("NUMPAD0") run(3) eq(#fake.called(BOOM), 12)
end)
test("the row of cars comes and goes", function()
  setup() fake.select("Explosion Lab", "Park a row of cars") run(0.1) eq(cars(), 1, "one at a time") run(1.5) eq(cars(), 6)
  fake.press("NUMPAD0") run(0.2) fake.select("Explosion Lab", "Clean up")
  eq(cars(), 0) eq(last(SPEED)[1], 1.0) eq(#fake.called(FIRE), 1)
end)
test("cleaning up early leaves no cars and makes no more", function()
  setup() fake.select("Explosion Lab", "Park a row of cars") run(0.5) ok(cars() > 0) fake.select("Explosion Lab", "Clean up") run(2) eq(cars(), 0)
end)
test("reloading stops blasts still to come", function()
  setup() fake.select("Explosion Lab", "Pattern") fake.press("NUMPAD0") run(0.1) fake.reload() local n = #fake.called(BOOM) run(3)
  eq(#fake.called(BOOM), n) eq(last(SPEED)[1], 1.0)
end)
