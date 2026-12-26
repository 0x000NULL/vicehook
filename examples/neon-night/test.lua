-- Offline tests, against the Lua template's stand-in game. Run from examples/neon-night/:
--   ..\..\build\Release\lua.exe test.lua
if not test then return assert(loadfile("../../template-lua/tools/test.lua"))("test.lua") end
local NAMES = {postfx_color_grading_enabled = 0, postfx_color_grading_shadows_gain_r = 1, postfx_color_grading_shadows_gain_b = 1,
  postfx_color_grading_highlights_gain_r = 1, postfx_color_grading_highlights_gain_g = 1, postfx_color_grading_highlights_gain_b = 1,
  postfx_color_grading_global_saturation_a = 1, postfx_color_grading_global_contrast_a = 1, postfx_color_grading_global_gain_r = 1,
  postfx_color_grading_global_gain_g = 1, postfx_intensity_bloom = 0.15, global_emissive_scale = 1, postfx_vignette_intensity = 0.3,
  postfx_lens_flares_intensity = 1, postfx_noise = 0, minimum_wetness = 0, postfx_exposure = 0.5}
local CLOCK = "CLOCK::SET_CLOCK_TIME"
local function last(name) local c = fake.called(name) return c[#c] and c[#c].args end
local function joaat(s)
  local h = 0
  for c in s:gmatch(".") do h = (h + c:byte()) & 0xFFFFFFFF h = (h + (h << 10)) & 0xFFFFFFFF h = h ~ (h >> 6) end
  h = (h + (h << 3)) & 0xFFFFFFFF h = h ~ (h >> 11)
  return (h + (h << 15)) & 0xFFFFFFFF
end
local function held() local n = 0 for _ in pairs(fake.timecycle_set) do n = n + 1 end return n end
local function setup()
  for name, v in pairs(NAMES) do fake.game_timecycle[joaat(name)] = v end
  fake.natives["CLOCK::GET_CLOCK_HOURS"] = function() return 9 end
  fake.natives["CLOCK::GET_CLOCK_MINUTES"] = function() return 40 end
  fake.load("mod") fake.frame()
end

test("on sets the look and the night, off gives both back", function()
  setup() eq(held(), 0) fake.press("DELETE")
  eq(held(), 10, "settings") eq(fake.timecycle_set[joaat("minimum_wetness")], 0.9) eq(last(CLOCK)[1], 20) eq(last("CLOCK::PAUSE_CLOCK")[1], true)
  fake.press("DELETE") eq(held(), 0) eq(last(CLOCK)[1], 9) eq(last(CLOCK)[2], 40) eq(last("CLOCK::PAUSE_CLOCK")[1], false)
end)
test("every setting is a name the game has", function()
  setup() for i = 1, 3 do fake.select("Neon Night", "Look") fake.press("DELETE") fake.press("DELETE") end eq(#fake.logs, 0, "logs")
end)
test("another look while it is on replaces the first and keeps the old time", function()
  setup() fake.press("DELETE") fake.select("Neon Night", "Look")
  eq(fake.timecycle_set[joaat("global_emissive_scale")], nil, "the first look is gone") ok(held() > 0, "the next is on")
  fake.press("DELETE") eq(last(CLOCK)[1], 9)
end)
test("reloading gives it back", function() setup() fake.press("DELETE") fake.reload() eq(last(CLOCK)[1], 9) eq(last("CLOCK::PAUSE_CLOCK")[1], false) end)
test("a dark look gets more light, on top of what the hour has", function()
  setup() fake.press("DELETE") fake.frame(60) eq(fake.timecycle_set[joaat("postfx_exposure")], 1.5)
  fake.select("Neon Night", "Look") fake.frame(60) eq(fake.timecycle_set[joaat("postfx_exposure")], nil, "the sunset is bright enough")
  fake.select("Neon Night", "Look") fake.press("DELETE") fake.frame(60) eq(held(), 0, "off before the light came")
end)
