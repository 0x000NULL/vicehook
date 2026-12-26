-- A Year in Vice City: all four seasons in under a minute, with the sun moving in each part of a season, from a camera above you.
-- HOME or ViceMenu > Lua mods > A Year in Vice City starts it and ends it. Everything goes back after.

-- What to change
local PART_S = 6             -- seconds for each of the eight parts
local FROM_H, TO_H = 9, 17   -- the hours of the day that go by in each part. At night the picture can't get bright fast enough
local HEIGHT, BACK = 45, 30  -- metres the camera is above you and behind you
local TURN = 12              -- degrees the camera turns in each part
local KEY = "HOME"
local settings = {snow = true}  -- a white haze in winter. This version of the game shows no snow on the ground

-- The seasons of the game's weather schedule: weather.season is the place in this list less one. Each has an early and
-- a late part. The numbers are the names the game's files use for them.
local SEASONS = {
  {name = "Winter", id = 0x3EAC282A, parts = {0xB0DCB669, 0xD74C17E3}, weather = {"am_clear", "am_mixed"}, snow = 1},
  {name = "Spring", id = 0x6A4FDBC9, parts = {0x011CFBC6, 0x6F9D6D8A}, weather = {"am_mixed", "am_clear"}},
  {name = "Summer", id = 0x91F6D955, parts = {0xE402EEEA, 0x968B63D3}, weather = {"sunny", "am_thunder_storm"}},
  {name = "Autumn", id = 0x6C51F409, parts = {0xB0F34E0C, 0x2F8A57A0}, weather = {"am_heavyrain", "am_mixed"}},
}
local CAMERA = vh.joaat("DEFAULT_SCRIPTED_CAMERA")

local tour = nil  -- the tour that runs: {began, part, part_ms, cam, spot, heading, was}

local function set_season(season, part)
  vh.native("MISC::VI_SET_WEATHER_SEASON", SEASONS[season].id, SEASONS[season].parts[part])
end

local function stop()
  if not tour then return false end
  local t = tour
  tour = nil
  local function try(f, ...)  -- one that fails doesn't stop the rest
    local good, why = pcall(f, ...)
    if not good then vh.log("put back: " .. tostring(why)) end
  end
  try(vh.native, "CAM::RENDER_SCRIPT_CAMS", false, false, 0, true, false, 0)
  try(vh.native, "CAM::DESTROY_CAM", t.cam, false)
  try(set_season, t.was.season + 1, t.was.part + 1)
  if t.was.snow then try(vh.game_field_set, nil, "weather.snow_level", t.was.snow) end
  try(vh.native, "CLOCK::SET_CLOCK_TIME", t.was.h, t.was.m, 0, false)
  try(vh.native, "MISC::CLEAR_WEATHER_TYPE_PERSIST")
  return true
end

-- SECONDS is how long each part takes. Without it, PART_S.
local function start(seconds)
  stop()
  local season, part = vh.game_field(nil, "weather.season"), vh.game_field(nil, "weather.season_part")
  if not season or not part then return false, "this ViceHook can't read the season of this game version" end
  local ped = vh.native("PLAYER::PLAYER_PED_ID")
  local cam = vh.native("CAM::CREATE_CAMERA", CAMERA, false)
  if not vh.native("CAM::DOES_CAM_EXIST", cam) then return false, "the game gave no camera" end
  tour = {
    began = vh.ticks(), part = 0, part_ms = (seconds or PART_S) * 1000, cam = cam,
    spot = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", ped, {x = 0, y = -BACK, z = HEIGHT}),
    heading = vh.native("ENTITY::GET_ENTITY_HEADING", ped),
    was = {season = math.floor(season), part = math.floor(part), snow = vh.game_field(nil, "weather.snow_level"),
           h = vh.native("CLOCK::GET_CLOCK_HOURS"), m = vh.native("CLOCK::GET_CLOCK_MINUTES")},
  }
  vh.native("CAM::SET_CAM_COORD", cam, tour.spot, true)
  vh.native("CAM::SET_CAM_FOV", cam, 55.0)
  vh.native("CAM::SET_CAM_ACTIVE", cam, true)
  vh.native("CAM::RENDER_SCRIPT_CAMS", true, false, 0, true, false, 0)
  return true
end

local function toggle()
  if stop() then return end
  local ok, why = start()
  if not ok then vh.notify("No tour: " .. why) end
end

vh.on_frame(function()
  local t = tour
  if not t then return end
  local done = (vh.ticks() - t.began) / t.part_ms  -- in parts: 2.5 is halfway through the third
  if done >= 2 * #SEASONS then return stop() end
  local part = math.floor(done) + 1
  local season, half = (part + 1) // 2, (part - 1) % 2 + 1
  local s = SEASONS[season]
  if part ~= t.part then
    t.part = part
    set_season(season, half)
    vh.native("MISC::SET_WEATHER_TYPE", vh.joaat(s.weather[half]), true, true, true, 0.0, true, false)
    if t.was.snow then
      vh.game_field_set(nil, "weather.snow_level", settings.snow and s.snow and s.snow + 0.0 or t.was.snow)
    end
  end
  local minute = math.floor((FROM_H + (TO_H - FROM_H) * (done % 1)) * 60)
  vh.native("CLOCK::SET_CLOCK_TIME", minute // 60, minute % 60, 0, false)
  vh.native("CAM::SET_CAM_ROT", t.cam, {x = math.rad(-14), y = 0, z = t.heading + math.rad(TURN) * (done - #SEASONS)}, 2, true)

  -- The season's name, and the year as a bar with eight parts
  vh.draw.gradient(0, 0.78, 1, 0.22, 0x00000000, 0x000000B0)
  vh.draw.text((half == 1 and "Early " or "Late ") .. s.name:lower(), 0.5, 0.85, 0.05, 0xFFFFFFFF, 1, 2)
  vh.draw.text(string.format("%02d:%02d", minute // 60, minute % 60), 0.5, 0.905, 0.025, 0xFFFFFFB0, 1, 2)
  vh.draw.rect(0.3, 0.945, 0.4, 0.004, 0xFFFFFF40)
  vh.draw.rect(0.3, 0.945, 0.4 * done / (2 * #SEASONS), 0.004, 0xFF4FA3FF)
end)

local page = vh.page("A Year in Vice City")
page:action("Start or end the year (" .. KEY .. ")", toggle)
page:toggle("White haze in winter", settings.snow, function(on) settings.snow = on end)
vh.hotkey(KEY, toggle)
vh.on_unload(stop)

-- For other mods: vh.import("year-in-vice-city").start()
vh.exports.start, vh.exports.stop = start, stop
