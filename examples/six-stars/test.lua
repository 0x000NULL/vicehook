-- Offline tests, against the Lua template's stand-in game. Run from examples/six-stars/:
--   ..\..\build\Release\lua.exe test.lua
if not test then return assert(loadfile("../../template-lua/tools/test.lua"))("test.lua") end
local CAP, RAISE, CLEAR, MAX = "PLAYER::_SET_MAX_WANTED_LEVEL_2", "PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL", "PLAYER::CLEAR_PLAYER_WANTED_LEVEL", "PLAYER::SET_MAX_WANTED_LEVEL"
local score
local function run(s) for _ = 1, math.ceil(s * 1000 / fake.frame_ms) do fake.frame() end end
local function last(name) local c = fake.called(name) return c[#c] and c[#c].args end
local function setup() score = 0
  fake.natives["PLAYER::IS_PLAYER_BEING_ARRESTED"] = function() return false end
  fake.natives[RAISE] = function() score = 17011 end
  fake.natives["LAW::GET_WANTED_SCORE"] = function() return score end
  fake.natives["PLAYER::GET_PLAYER_WANTED_LEVEL"] = function() return score > 0 and 5 or 0 end
  fake.load("mod") fake.frame() end
local function put_back() eq(last(CAP)[1], 17010, "cap") eq(last(MAX)[1], 5, "most stars") eq(#fake.called(CLEAR), 1, "cleared") end

test("the cap goes up before the raise, and is held", function()
  setup() fake.press("PAGEDOWN") local order = {}
  for _, c in ipairs(fake.calls) do if c.name == CAP or c.name == RAISE then order[#order + 1] = c.name end end
  eq(order[1], CAP) eq(order[2], RAISE) eq(last(RAISE)[2], 6)
  run(5.1) ok(#fake.called(CAP) >= 5, "held") eq(#fake.called(MAX), 0, "SET_MAX_WANTED_LEVEL only at the end")
end)
test("ending it puts everything back", function() setup() fake.press("PAGEDOWN") run(7.2) fake.press("PAGEDOWN") put_back() ok(fake.last_note():find("You lasted 7 seconds", 1, true), fake.last_note()) run(3) eq(last(CAP)[1], 17010) end)
test("dying ends it", function() setup() fake.press("PAGEDOWN") run(3) fake.game_states.dead = true run(1.1) put_back() end)
test("an arrest ends it", function() setup() fake.press("PAGEDOWN") run(3) fake.natives["PLAYER::IS_PLAYER_BEING_ARRESTED"] = function() return true end run(1.1) put_back() end)
test("one failed call doesn't stop the clean-up", function()
  setup() fake.press("PAGEDOWN") fake.natives[CLEAR] = function() error("no") end fake.press("PAGEDOWN") eq(last(CAP)[1], 17010) eq(last(MAX)[1], 5)
end)
test("reloading puts everything back", function() setup() fake.press("PAGEDOWN") run(2) fake.reload() put_back() end)
