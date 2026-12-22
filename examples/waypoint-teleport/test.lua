-- Waypoint teleport's tests, offline against the Lua template's stand-in game. Run from examples/waypoint-teleport/:
--   ..\..\build\Release\lua.exe test.lua
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end
local GROUND = 0x9CE61954D5D63565
local PAGE, ITEM = "Waypoint teleport", "Go to the waypoint"

fake.load("mod")
fake.select(PAGE, ITEM)
check("no waypoint: it says so and nothing moves", fake.last_note() == "No waypoint set" and fake.player.pos.x == 0)

fake.natives["HUD::IS_WAYPOINT_ACTIVE"] = function() return true end
fake.natives["MAP::_GET_WAYPOINT_COORDS"] = function() return {x = 100, y = 200, z = 0} end
local asked
fake.natives_by_id[GROUND] = function(at, z) asked = at z:set_f32(0, 35.5) return true end
fake.collision = false
fake.press("PAGEUP")
fake.frame(2)
check("Page Up: held 300 m up and frozen while the ground loads",
  fake.player.pos.x == 100 and fake.player.pos.z == 300 and fake.player.frozen == true)
fake.frame(30)
check("it waits while the ground hasn't loaded", fake.player.pos.z == 300 and asked == nil)
fake.collision = true
fake.frame(10)
check("then it stands 1 m over the ground, free to move",
  fake.player.pos.y == 200 and fake.player.pos.z == 36.5 and fake.player.frozen == false)
check("the ground was looked for from above the waypoint", asked.x == 100 and asked.y == 200 and asked.z == 1000)

local car = fake.vehicle(5, {x = 1, y = 2, z = 3})
fake.enter(car)
fake.player.pos = {x = 1, y = 2, z = 3}
fake.select(PAGE, ITEM)
fake.frame(3)
check("in a vehicle: the vehicle goes, with you in it", car.pos.x == 100 and car.pos.z == 36.5 and fake.player.pos.x == 1)

fake.natives_by_id[GROUND] = function() return false end
car.pos = {x = 7, y = 8, z = 9}
fake.select(PAGE, ITEM)
fake.frame(3)
check("no ground there: back where it was, and it says so",
  car.pos.x == 7 and car.pos.z == 9 and car.frozen == false and fake.last_note():find("No ground", 1, true) ~= nil)

fake.natives_by_id[GROUND] = function(_, z) z:set_f32(0, 10) return true end
fake.collision = false
fake.select(PAGE, ITEM)
fake.select(PAGE, ITEM)
fake.frame(200)
check("a second press while it waits does nothing", #fake.called("MAP::_GET_WAYPOINT_COORDS") == 4)
check("still no ground after 3 s: it keeps waiting", car.pos.z == 300)
fake.frame(200)
check("after 5 s it stops waiting and uses what it finds", car.pos.z == 11 and car.frozen == false)

-- Whatever stops it in the air, the player is let go and back at the start.
local COLLISION, COORDS = "ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY", "ENTITY::SET_ENTITY_COORDS"
local function inTheAir()
  fake.reset()
  fake.natives["HUD::IS_WAYPOINT_ACTIVE"] = function() return true end
  fake.natives["MAP::_GET_WAYPOINT_COORDS"] = function() return {x = 100, y = 200, z = 0} end
  fake.natives_by_id[GROUND] = function(_, z) z:set_f32(0, 35.5) return true end
  fake.natives[COLLISION] = function() return false end
  fake.load("mod")
  fake.player.pos = {x = 1, y = 2, z = 3}
  fake.select(PAGE, ITEM)
  fake.frame(3)
  return fake.player.frozen == true and fake.player.pos.z == 300
end
local function backAndFree()
  local p = fake.player
  return not p.frozen and p.pos.x == 1 and p.pos.y == 2 and p.pos.z == 3
end

local up = inTheAir()
fake.natives[COLLISION] = function() error("no such native") end
local ran = pcall(fake.frame, 60)
check("an error while it waits: let go, back at the start, and it says so",
  up and ran and backAndFree() and (fake.last_note() or ""):find("ViceHook.log", 1, true) ~= nil)
fake.natives[COLLISION] = function() return true end
pcall(fake.select, PAGE, ITEM)
pcall(fake.frame, 60)
check("after that error it still works", fake.player.pos.z == 36.5 and not fake.player.frozen)

up = inTheAir()
fake.reload()
check("a reload while it waits: let go, back at the start", up and backAndFree())
fake.frame(600)
check("and it stays there", backAndFree())

up = inTheAir()
for i = #fake.unloadFns, 1, -1 do fake.unloadFns[i]("reload") end  -- the new files don't load: the old mod goes on
ran = pcall(fake.frame, 600)
check("a reload that fails: let go, back at the start, and it stays there", up and ran and backAndFree())
fake.natives[COLLISION] = function() return true end
pcall(fake.select, PAGE, ITEM)
pcall(fake.frame, 60)
check("and the old mod still works", fake.player.pos.z == 36.5 and not fake.player.frozen)

for _, ground in ipairs({true, false}) do
  inTheAir()
  if not ground then fake.natives_by_id[GROUND] = function() return false end end
  fake.natives[COORDS] = function() error("no such native") end
  fake.natives[COLLISION] = function() return true end
  pcall(fake.frame, 60)
  check("the last move fails, " .. (ground and "ground" or "no ground") .. ": still let go", not fake.player.frozen)
end

print(failed == 0 and ("PASS: " .. passed .. " checks") or ("FAIL: " .. failed .. " of " .. (passed + failed)))
os.exit(failed == 0 and 0 or 1)
