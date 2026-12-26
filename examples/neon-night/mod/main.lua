-- Neon Night: a wet night city in strong colours. It changes the picture settings of the game's own time cycle.
-- DELETE or ViceMenu > Lua mods > Neon Night turns it on and off.

-- What to change: each look is a list of time-cycle settings. The game's sunny weather has them at the value in
-- brackets. _r, _g and _b are red, green and blue. light is added to the exposure: 1 is a bit brighter, 0 leaves it.
local LOOKS = {
  {name = "Neon", hour = 20, light = 1.0, set = {
    postfx_color_grading_enabled = 1,                      -- (0) the colours below need it
    postfx_color_grading_shadows_gain_r = 0.95,            -- (1) blue in the dark parts
    postfx_color_grading_shadows_gain_b = 1.35,
    postfx_color_grading_highlights_gain_r = 1.2,          -- (1) pink in the bright parts
    postfx_color_grading_highlights_gain_g = 0.88,
    postfx_color_grading_highlights_gain_b = 1.15,
    postfx_color_grading_global_saturation_a = 1.35,       -- (1)
    postfx_intensity_bloom = 0.45,                         -- (0.15) glow round the lights
    global_emissive_scale = 2.5,                           -- (1) how bright signs and windows are
    minimum_wetness = 0.9,                                 -- (0) wet streets without rain
  }},
  {name = "Sunset 1986", hour = 19, set = {
    postfx_color_grading_enabled = 1,
    postfx_color_grading_global_gain_r = 1.18, postfx_color_grading_global_gain_g = 0.94,
    postfx_color_grading_shadows_gain_r = 1.1, postfx_color_grading_shadows_gain_b = 1.3,
    postfx_color_grading_global_saturation_a = 1.25,
    postfx_intensity_bloom = 0.35, postfx_lens_flares_intensity = 2,
  }},
  {name = "Black and white", hour = 20, light = 1.0, set = {
    postfx_color_grading_enabled = 1,
    postfx_color_grading_global_saturation_a = 0, postfx_color_grading_global_contrast_a = 1.1,
    postfx_vignette_intensity = 0.5, postfx_noise = 0.3, minimum_wetness = 0.9,
  }},
}
local KEY = "DELETE"

local look = nil   -- the look that is on
local was = nil    -- the time before it
local chosen = 1
local timer = nil  -- sets the exposure once the game has the new hour

local function stop()
  if not look then return false end
  if timer then vh.cancel(timer) timer = nil end
  vh.timecycle_var_clear()  -- all of this mod's, so the weather's own values come back
  vh.native("CLOCK::PAUSE_CLOCK", false, false)
  vh.native("CLOCK::SET_CLOCK_TIME", was.h, was.m, 0, false)
  look, was = nil, nil
  return true
end

-- N is the look, 1 to 3. Without it, the one picked in the menu.
local function start(n)
  local new = LOOKS[n or chosen]
  if not new then return false end
  was = was or {h = vh.native("CLOCK::GET_CLOCK_HOURS"), m = vh.native("CLOCK::GET_CLOCK_MINUTES")}
  vh.timecycle_var_clear()
  if timer then vh.cancel(timer) timer = nil end
  for name, value in pairs(new.set) do
    if not vh.timecycle_var_set(name, value) then vh.log("Neon Night: this game has no " .. name) end
  end
  vh.native("CLOCK::SET_CLOCK_TIME", new.hour, 0, 0, false)
  vh.native("CLOCK::PAUSE_CLOCK", true, false)
  look = new
  if new.light then
    timer = vh.after(500, function()
      timer = nil
      local now = vh.timecycle_var("postfx_exposure")
      if now then vh.timecycle_var_set("postfx_exposure", now + new.light) end
    end)
  end
  return true
end

local function toggle() if not stop() then start() end end

local names = {}
for i, l in ipairs(LOOKS) do names[i] = l.name end
local page = vh.page("Neon Night")
page:action("Turn it on or off (" .. KEY .. ")", toggle)
page:choice("Look", names, chosen, function(i)
  chosen = i
  if look then start(i) end
end)
vh.hotkey(KEY, toggle)
vh.on_unload(stop)

-- For other mods: vh.import("neon-night").start(1)
vh.exports.start, vh.exports.stop = start, stop
