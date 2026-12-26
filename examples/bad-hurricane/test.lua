-- Offline tests, against the Lua template's stand-in game. Run from examples/bad-hurricane/:
--   ..\..\build\Release\lua.exe test.lua
if not test then return assert(loadfile("../../template-lua/tools/test.lua"))("test.lua") end
local SET, CLEAR, FLASH, NEXT = "MISC::SET_WEATHER_TYPE", "MISC::CLEAR_WEATHER_TYPE_PERSIST", "MISC::FORCE_LIGHTNING_FLASH", "MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME"
local function run(s) for _ = 1, math.ceil(s * 1000 / fake.frame_ms) do fake.frame() end end
local function weather() local c = fake.called(SET) return c[#c] and c[#c].args[1] & 0xFFFFFFFF end
local function shows(text) for _, d in ipairs(fake.draws) do if d.text == text then return true end end return false end
local function joaat(s)
  local h = 0
  for c in s:gmatch(".") do h = (h + c:byte()) & 0xFFFFFFFF h = (h + (h << 10)) & 0xFFFFFFFF h = h ~ (h >> 6) end
  h = (h + (h << 3)) & 0xFFFFFFFF h = h ~ (h >> 11)
  return (h + (h << 15)) & 0xFFFFFFFF
end

test("nothing happens until you start it", function()
  fake.load("mod") run(10)
  eq(#fake.called(SET), 0, "weather calls") eq(#fake.draws, 0, "draws")
end)
test("the four steps come in order and the hurricane stays", function()
  fake.load("mod") run(0.1) fake.press("END") run(0.1)
  eq(weather(), joaat("am_mixed")) ok(shows("Hurricane warning for all of Leonida"), "the warning is up")
  run(12.2) eq(weather(), joaat("am_heavyrain"))
  run(15.2) eq(weather(), joaat("am_thunder_storm"))
  run(15.2) eq(weather(), joaat("hurricane")) eq(#fake.called(SET), 4, "weather calls")
  run(60) eq(#fake.called(SET), 4, "no more changes") ok(#fake.called(FLASH) >= 5, "lightning")
  eq(#fake.draws, 0, "the warning is gone")
end)
test("ending it gives the weather back and leaves no timer", function()
  fake.load("mod") run(0.1) fake.press("END") run(5) fake.press("END")
  eq(#fake.called(CLEAR), 1) run(90) eq(#fake.called(SET), 1, "weather calls") eq(#fake.called(FLASH), 0)
end)
test("the menu goes straight to the hurricane", function()
  fake.load("mod") fake.select("Bad Hurricane", "Skip to the hurricane")
  eq(weather(), joaat("hurricane"))
end)
test("a hurricane in the game's own forecast warns once", function()
  local next = joaat("sunny")
  fake.natives[NEXT] = function() return next end
  fake.load("mod") run(5) eq(#fake.draws, 0)
  next = 0x2392C7AC run(2.5) ok(shows("A hurricane is on its way"), "the warning is up")
  run(10) eq(#fake.draws, 0, "only once") eq(#fake.called(SET), 0, "it changes nothing")
end)
test("reloading in the storm gives the weather back", function()
  fake.load("mod") fake.press("END") fake.reload() eq(#fake.called(CLEAR), 1)
end)
