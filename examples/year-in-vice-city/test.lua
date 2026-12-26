-- Offline tests, against the Lua template's stand-in game. Run from examples/year-in-vice-city/:
--   ..\..\build\Release\lua.exe test.lua
if not test then return assert(loadfile("../../template-lua/tools/test.lua"))("test.lua") end
local SEASON, SET, BACK = "MISC::VI_SET_WEATHER_SEASON", "CLOCK::SET_CLOCK_TIME", "MISC::CLEAR_WEATHER_TYPE_PERSIST"
local world
local function run(s) for _ = 1, math.ceil(s * 1000 / fake.frame_ms) do fake.frame() end end
local function last(name) local c = fake.called(name) return c[#c] and c[#c].args end
local function shows(text) for _, d in ipairs(fake.draws) do if d.text == text then return true end end return false end
local function setup()
  world = {["weather.season"] = 2, ["weather.season_part"] = 1, ["weather.snow_level"] = -0.01}
  setmetatable(fake.fields, {__index = function(_, k) if k == nil then return world end end})
  fake.natives["CAM::CREATE_CAMERA"] = function() return 7 end
  fake.natives["CAM::DOES_CAM_EXIST"] = function(c) return c == 7 end
  fake.natives["CLOCK::GET_CLOCK_HOURS"] = function() return 14 end
  fake.natives["CLOCK::GET_CLOCK_MINUTES"] = function() return 25 end
  fake.load("mod")
end
local function put_back()
  eq(last(SEASON)[1], 0x91F6D955, "season") eq(last(SEASON)[2], 0x968B63D3, "part")
  eq(last(SET)[1], 14, "hour") eq(last(SET)[2], 25, "minute") eq(world["weather.snow_level"], -0.01, "snow")
  eq(#fake.called(BACK), 1, "weather") eq(last("CAM::RENDER_SCRIPT_CAMS")[1], false, "camera")
  eq(#fake.called("CAM::DESTROY_CAM"), 1, "camera gone")
end

test("eight parts in order, then everything goes back", function()
  setup() fake.press("HOME") run(0.1)
  eq(last(SEASON)[1], 0x3EAC282A) eq(world["weather.snow_level"], 1.0, "snow") ok(shows("Early winter"), "the name is up")
  run(12) eq(world["weather.snow_level"], -0.01, "no snow in spring") ok(shows("Early spring"), "spring")
  run(37) eq(#fake.called(SEASON), 9, "eight parts and back") put_back()
  run(1) eq(#fake.draws, 0)
end)
test("the clock stays in the day", function()
  setup() fake.press("HOME") run(47)
  for _, c in ipairs(fake.called(SET)) do ok(c.args[1] >= 9 and c.args[1] < 17, "hour " .. c.args[1]) end
end)
test("ending it early puts everything back", function() setup() fake.press("HOME") run(3) fake.press("HOME") put_back() end)
test("reloading puts everything back", function() setup() fake.press("HOME") run(3) fake.reload() put_back() end)
test("without the season it says so and changes nothing", function()
  setup() world["weather.season"] = nil fake.press("HOME") run(1)
  ok(fake.last_note():find("No tour", 1, true), "a note") eq(#fake.called(SEASON), 0) eq(#fake.called("CAM::CREATE_CAMERA"), 0)
end)
test("the haze can be off", function()
  setup() fake.select("A Year in Vice City", "White haze in winter") fake.press("HOME") run(1) eq(world["weather.snow_level"], -0.01)
end)
