-- The Lua port's tests (after/hop-lua), offline against the Lua template's stand-in game. Run from examples/ports/:
--   ..\..\build\Release\lua.exe test.lua
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end

fake.load("after/hop-lua")
fake.player.pos = {x = 100, y = -50, z = 12}
fake.frame(2)
check("without the key it does nothing", fake.player.pos.z == 12 and next(fake.hud) == nil)

fake.press("PAGEUP")
fake.frame()
local p = fake.player.pos
check("Page Up lifts the player 3 m and nothing else", p.x == 100 and p.y == -50 and p.z == 15)
local _, tip = next(fake.hud)
check("and says so in the game's tip box", tip and tip.kind == "tip" and tip.text == "Hop: up 3 m" and tip.seconds == 5)

fake.press("PAGEUP")
fake.frame()
check("again: 3 m more", fake.player.pos.z == 18)

print(failed == 0 and ("PASS: " .. passed .. " checks") or ("FAIL: " .. failed .. " of " .. (passed + failed)))
os.exit(failed == 0 and 0 or 1)
