-- Bad Hurricane: a storm warning on the screen, then the sky goes dark and the hurricane comes in.
-- END or ViceMenu > Lua mods > Bad Hurricane starts it and ends it. With the file edit (files.json) the game's own
-- autumn forecast has hurricane days too, and the warning shows for those by itself.

-- What to change: how long each step lasts, in seconds, and which weather it is.
local STEPS = {
  {weather = "am_mixed",         fade = 8,  lasts = 12, text = "Hurricane warning for all of Leonida"},
  {weather = "am_heavyrain",     fade = 10, lasts = 15, text = "Get off the roads"},
  {weather = "am_thunder_storm", fade = 8,  lasts = 15, text = "Landfall in seconds"},
  {weather = "hurricane",        fade = 6},  -- no "lasts": it stays until you end it
}
local BANNER_S = 8          -- how long a warning is on the screen
local LIGHTNING_S = {4, 11} -- a flash this often in the storm, at random between the two
local KEY = "END"

local HURRICANES = {[vh.joaat("hurricane")] = true, [vh.joaat("am_hurricane")] = true, [vh.joaat("am_hurricane_au")] = true}

local storm = nil           -- the storm that runs: {step = n}
local timers = {}           -- its timers, so ending it leaves none behind
local banner, bannerEnd = nil, 0
local forecast = false      -- the game's own next weather is a hurricane

local function warn(text) banner, bannerEnd = text, vh.ticks() + BANNER_S * 1000 end

local function later(seconds, fn)
  timers[#timers + 1] = vh.after(math.floor(seconds * 1000), fn)
end

local function set_weather(name, fade)
  -- (type, stay, now, reset clouds, seconds to fade, and two switches the game's scripts leave like this)
  if fade > 0 then vh.native("MISC::SET_WEATHER_TYPE", vh.joaat(name), true, false, true, fade, true, false)
  else vh.native("MISC::SET_WEATHER_TYPE", vh.joaat(name), true, true, true, 0.0, true, false) end
end

local function lightning()
  if not storm then return end
  vh.native("MISC::FORCE_LIGHTNING_FLASH")
  later(math.random(LIGHTNING_S[1], LIGHTNING_S[2]), lightning)
end

local function step(n)
  local s = STEPS[n]
  storm.step = n
  set_weather(s.weather, s.fade + 0.0)
  if s.text then warn(s.text) end
  if s.lasts and STEPS[n + 1] then later(s.lasts, function() step(n + 1) end)
  else later(LIGHTNING_S[1], lightning) end
end

local function stop()
  if not storm then return false end
  for _, id in ipairs(timers) do vh.cancel(id) end
  storm, timers, banner = nil, {}, nil
  vh.native("MISC::CLEAR_WEATHER_TYPE_PERSIST")  -- the game's own weather comes back in about a minute
  return true
end

-- AT is the step to start at: 1 the first warning, 4 the storm itself.
local function start(at)
  stop()
  storm = {}
  step(math.max(1, math.min(at or 1, #STEPS)))
  return true
end

local function toggle()
  if stop() then vh.notify("The storm passes. The sky clears in about a minute.") else start() end
end

local page = vh.page("Bad Hurricane")
page:action("Start or end the storm (" .. KEY .. ")", toggle)
page:action("Skip to the hurricane", function() start(#STEPS) end)
vh.hotkey(KEY, toggle)

-- The game's own forecast: warn once when a hurricane is next.
vh.every(2000, function()
  if storm then return end
  local coming = HURRICANES[vh.native("MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME") & 0xFFFFFFFF] == true
  if coming and not forecast then warn("A hurricane is on its way") end
  forecast = coming
end)

vh.on_frame(function()
  if not banner then return end
  if vh.ticks() >= bannerEnd then banner = nil return end
  local on = (vh.ticks() // 500) % 2 == 0
  vh.draw.rect(0, 0.09, 1, 0.075, 0x120306D0)
  vh.draw.rect(0, 0.09, 1, 0.005, on and 0xFF2E3EFF or 0x7A1620FF)
  vh.draw.rect(0, 0.16, 1, 0.005, on and 0xFF2E3EFF or 0x7A1620FF)
  vh.draw.text("NATIONAL WEATHER ALERT", 0.5, 0.099, 0.02, 0xFF6470FF, 1, 2)
  vh.draw.text(banner, 0.5, 0.119, 0.034, 0xFFFFFFFF, 1, 2)
end)

vh.on_unload(stop)

-- For other mods: vh.import("bad-hurricane").start(4)
vh.exports.start, vh.exports.stop = start, stop
