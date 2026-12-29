-- Find my car's tests, offline against the Lua template's stand-in game. Run from examples/find-my-car/:
--   ..\..\build\Release\lua.exe test.lua
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end
local P = "Find my car"
local function none() return fake.route == nil and next(fake.markers) == nil end
local function second() fake.frame(math.ceil(1000 / fake.frame_ms)) end

fake.load("mod")
fake.natives["PLAYER::GET_PLAYERS_LAST_VEHICLE"] = function() return nil end
fake.select(P, "Show the way")
check("no car: it says so, and draws nothing", none() and fake.last_note() == "There is no car to find")

local car = fake.vehicle(5, {x = 300, y = 400, z = 0})
fake.natives["PLAYER::GET_PLAYERS_LAST_VEHICLE"] = function() return car end
fake.player.pos = {x = 0, y = 0, z = 0}
fake.select(P, "Show the way")
check("a marker on the car and a route to the marker", fake.route and fake.markers[fake.route.marker].entity == car)
fake.route.state = "working"
second()
check("nothing is said while the game looks for the way", fake.last_note() == "There is no car to find")
fake.route.state = nil
second()
check("then how far it is", fake.last_note() == "Your car is 500 m away")
local notes = #fake.notes
second()
check("said once", #fake.notes == notes and fake.route ~= nil)
fake.player.pos = {x = 295, y = 400, z = 0}
second()
check("beside the car, both are taken off", none())

fake.player.pos = {x = 0, y = 0, z = 0}
fake.select(P, "Show the way")
fake.select(P, "Stop")
check("Stop takes both off", none())
fake.select(P, "Show the way")
fake.event("entered_vehicle", "{}")
fake.frame()
check("getting in a vehicle does too", none())
fake.select(P, "Show the way")
fake.route = nil
second()
check("a route the game took: the marker goes too", none())
fake.select(P, "Show the way")
car.deleted = true
second()
check("the car is deleted: the route ends, and the marker goes too", none())
car.deleted = nil
fake.route_busy = true
fake.select(P, "Show the way")
check("no room for a route: it says so, and no marker stays", none() and fake.last_note() == "No route now: a mission or another mod has one")
fake.route_busy = nil
fake.select(P, "Show the way")
fake.route.state = "no_path"
second()
check("no way there: it says so", fake.last_note() == "The game finds no way there")

print(failed == 0 and ("PASS: " .. passed .. " checks") or ("FAIL: " .. failed .. " of " .. (passed + failed)))
os.exit(failed == 0 and 0 or 1)
