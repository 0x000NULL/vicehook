-- Offline tests, against the Lua template's stand-in game. Run from examples/worst-day/:
--   ..\..\build\Release\lua.exe test.lua
if not test then return assert(loadfile("../../template-lua/tools/test.lua"))("test.lua") end
local ALL = {"packed-city", "year-in-vice-city", "six-stars", "neon-night", "explosion-lab", "bad-hurricane"}
local RENDER, SAFE = "CAM::RENDER_SCRIPT_CAMS", "ENTITY::SET_ENTITY_INVINCIBLE"
local said
local function run(s) for _ = 1, math.ceil(s * 1000 / fake.frame_ms) do fake.frame() end end
local function last(name) local c = fake.called(name) return c[#c] and c[#c].args end
local function shows(text) for _, d in ipairs(fake.draws) do if d.text == text then return true end end return false end
local function count(what) local n = 0 for _, s in ipairs(said) do if s == what then n = n + 1 end end return n end
local function setup(mods)
  said = {}
  for _, m in ipairs(mods) do
    fake.imports[m] = {}
    for _, f in ipairs({"start", "stop", "cars"}) do fake.imports[m][f] = function() said[#said + 1] = m .. " " .. f return true end end
  end
  fake.natives["CAM::CREATE_CAMERA"] = function() return 7 end
  fake.natives["CAM::DOES_CAM_EXIST"] = function(c) return c == 7 end
  fake.load("mod") fake.frame()
end
local function put_back(mods)
  for _, m in ipairs(mods) do
    local at for i = #said, 1, -1 do if said[i]:find(m, 1, true) == 1 then at = said[i] break end end
    eq(at, m .. " stop", "the last thing " .. m .. " heard")
  end
  eq(last(RENDER)[1], false, "camera") eq(#fake.called("CAM::DESTROY_CAM"), 1) eq(last(SAFE)[2], false, "you can be hurt again")
end

test("the whole day in order, then everything off", function()
  setup(ALL) fake.press("PAGEUP") run(1) ok(shows("It was a normal day"), "the first title") eq(last(SAFE)[2], true)
  local order, seen = {}, {}
  run(125)
  for _, s in ipairs(said) do local m = s:match("^(%S+) start$") if m and not seen[m] then seen[m] = true order[#order + 1] = m end end
  eq(table.concat(order, " "), table.concat(ALL, " ")) eq(count("explosion-lab start"), 3, "blasts") eq(count("explosion-lab cars"), 1, "cars")
  put_back(ALL) run(1) eq(#fake.draws, 0)
end)
test("six stars are over when the hurricane comes", function()
  setup(ALL) fake.press("PAGEUP") run(91) eq(count("six-stars stop"), 0) run(3) eq(count("six-stars stop"), 1) eq(count("bad-hurricane start"), 1)
end)
test("the year has its own camera", function()
  setup(ALL) fake.imports["year-in-vice-city"].start = function() fake.mod_vh.native(RENDER, true, false, 0, true, false, 0) return true end
  fake.press("PAGEUP") run(20) eq(last(RENDER)[1], true) local n = #fake.called(RENDER)
  run(2) local all = fake.called(RENDER) eq(#all, n + 2) eq(all[n + 1].args[1], false, "the day's camera") eq(all[n + 2].args[1], true, "then the year's")
  run(21.5) eq(last(RENDER)[1], true)
end)
test("a mod you don't have is left out", function()
  setup({"bad-hurricane"}) fake.press("PAGEUP") run(8) ok(shows("And then the hurricane"), "straight to the hurricane")
  run(30) eq(count("bad-hurricane start"), 1) put_back({"bad-hurricane"})
end)
test("ending it early turns off what ran and nothing else", function()
  setup(ALL) fake.press("PAGEUP") run(10) fake.press("PAGEUP") put_back({"packed-city"}) eq(count("bad-hurricane stop"), 0)
end)
test("an error in another mod doesn't stop the day", function()
  setup(ALL) fake.imports["neon-night"].start = function() error("no") end fake.press("PAGEUP") run(125) eq(count("bad-hurricane start"), 1) put_back({"bad-hurricane"})
end)
test("the camera looks at you", function()
  setup(ALL) fake.press("PAGEUP") run(1.5)
  local c, r = last("CAM::SET_CAM_COORD")[2], last("CAM::SET_CAM_ROT")[2]
  local fx, fy = -math.sin(r.z), math.cos(r.z)  -- where a camera with this heading looks
  ok(fx * -c.x + fy * -c.y > 0.99 * math.sqrt(c.x ^ 2 + c.y ^ 2), "towards you") ok(r.x < 0, "down")
end)
local function away(c) return math.sqrt(c.x ^ 2 + c.y ^ 2 + (c.z - 1) ^ 2) end
test("the camera stays behind you, along the street you face", function()
  setup(ALL) fake.natives["ENTITY::GET_ENTITY_HEADING"] = function() return math.pi / 2 end fake.press("PAGEUP") run(125)
  local seen = 0
  for _, c in ipairs(fake.called("CAM::SET_CAM_COORD")) do
    local p = c.args[2] seen = seen + 1  -- a quarter turn, as the game gives it in radians, looks to -x, so behind you is +x
    ok(p.x > 0.85 * math.sqrt(p.x ^ 2 + p.y ^ 2), "behind you") end
  ok(seen > 1000)
end)
test("the camera comes in front of a wall and goes back slowly", function()
  setup(ALL) fake.press("PAGEUP") run(1) local free = away(last("CAM::SET_CAM_COORD")[2])
  local thing
  fake.ray = function(from, to)
    local part = 4 / math.sqrt((to.x - from.x) ^ 2 + (to.y - from.y) ^ 2 + (to.z - from.z) ^ 2)
    return {pos = {x = from.x + (to.x - from.x) * part, y = from.y + (to.y - from.y) * part, z = from.z + (to.z - from.z) * part}, entity = thing}
  end
  run(0.1) local close = away(last("CAM::SET_CAM_COORD")[2]) ok(math.abs(close - 3.5) < 0.01, "in front of the wall: " .. close)
  fake.ray = nil run(0.5) local back = away(last("CAM::SET_CAM_COORD")[2]) ok(back > close + 0.5 and back < free - 1, "slowly: " .. back)
  run(2.5) ok(math.abs(away(last("CAM::SET_CAM_COORD")[2]) - free) < 0.01, "all the way")
end)
test("somebody walking by doesn't pull the camera in", function()
  setup(ALL) fake.press("PAGEUP") run(1) local free = away(last("CAM::SET_CAM_COORD")[2])
  local ped = fake.mod_vh.native("PLAYER::PLAYER_PED_ID")
  fake.natives["ENTITY::IS_ENTITY_A_PED"] = function() return true end
  fake.ray = function(from) return {pos = {x = from.x, y = from.y - 2, z = from.z}, entity = ped} end
  run(0.5) ok(math.abs(away(last("CAM::SET_CAM_COORD")[2]) - free) < 0.01)
end)
local n, all
local function with_prepare(mods)
  setup(mods or ALL) n, all = 0, 92
  fake.imports["packed-city"].prepare = function(level) eq(level, 4) said[#said + 1] = "packed-city prepare" return true end
  fake.imports["packed-city"].made = function() return n, all end
end
test("the day waits until everybody is there", function()
  with_prepare() fake.press("PAGEUP") for i = 1, 40 do n = i * 2 run(1) end
  ok(shows("Getting ready: 80 of 92")) eq(fake.mod_vh.exports.act(), nil) eq(count("packed-city start"), 0) eq(#fake.called(SAFE), 0) eq(#fake.called(RENDER), 0, "no camera yet")
  n = 92 run(1) ok(shows("It was a normal day")) eq(fake.mod_vh.exports.act(), 1) run(7) eq(count("packed-city start"), 1) eq(count("packed-city prepare"), 1) run(120) put_back(ALL)
end)
test("the day begins at once when they are there already", function() with_prepare() n = 92 fake.press("PAGEUP") run(1) ok(shows("It was a normal day")) end)
test("the day doesn't wait forever", function()
  with_prepare() n = 30 fake.press("PAGEUP") run(9) ok(shows("Getting ready: 30 of 92")) run(2) ok(shows("It was a normal day"), "nobody new for 10 s")
  fake.press("PAGEUP") n = 0 fake.press("PAGEUP") for _ = 1, 85 do n = n + 0.5 run(1) end eq(shows("It was a normal day"), false) run(6) ok(shows("It was a normal day"), "90 s")
end)
test("ending it while it waits takes the hidden people away", function()
  with_prepare() fake.press("PAGEUP") run(3) fake.press("PAGEUP") eq(said[#said], "packed-city stop") eq(count("six-stars stop"), 0) run(20) eq(#fake.draws, 0) eq(#fake.called(RENDER), 0)
end)
test("the title and the camera wait for the cars", function()
  setup(ALL) fake.press("PAGEUP") run(74.5) eq(count("explosion-lab cars"), 1) eq(shows("Nothing was left standing"), false)
  local a = last("CAM::SET_CAM_COORD")[2] run(1) local b = last("CAM::SET_CAM_COORD")[2] eq(a.x, b.x) eq(a.y, b.y)
  run(1) ok(shows("Nothing was left standing")) eq(count("explosion-lab start"), 1)
end)
test("reloading turns it all off", function() setup(ALL) fake.press("PAGEUP") run(10) fake.reload() put_back({"packed-city"}) end)
test("another mod can start it and end it", function() setup(ALL) fake.mod_vh.exports.start() run(1) ok(shows("It was a normal day")) fake.mod_vh.exports.stop() put_back({}) end)
