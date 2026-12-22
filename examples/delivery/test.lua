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

print(string.format("%s: %d passed, %d failed", failed == 0 and "PASS" or "FAIL", passed, failed))
os.exit(failed == 0 and 0 or 1)
