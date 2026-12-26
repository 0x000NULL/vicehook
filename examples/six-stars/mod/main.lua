-- Six Stars: the wanted level the game never gives you, and a clock that counts how long you last.
-- PAGEDOWN or ViceMenu > Lua mods > Six Stars starts it and ends it.
-- The game's files stop sending units above five stars. The file edit (files.json) makes them count six too.

-- What to change
local KEY = "PAGEDOWN"

-- The game keeps a wanted score, and the stars come from it. Six stars start at 17011 and the score stops at 17010.
local STOCK_CAP, CAP = 17010, 20000

local run = nil               -- {began}
local best = vh.store.get("best", 0)

local function me() return vh.native("PLAYER::PLAYER_PED_ID") end

local function stop()
  if not run then return false end
  run = nil
  -- One failed call must not leave the rest of it on.
  pcall(vh.native, "PLAYER::CLEAR_PLAYER_WANTED_LEVEL", me())
  pcall(vh.native, "PLAYER::SET_MAX_WANTED_LEVEL", 5)
  pcall(vh.native, "PLAYER::_SET_MAX_WANTED_LEVEL_2", STOCK_CAP)
  return true
end

local function start()
  stop()
  run = {began = vh.ticks()}
  vh.native("PLAYER::_SET_MAX_WANTED_LEVEL_2", CAP)
  vh.native("PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL", me(), 6)
  return true
end

local function finish()
  local s = math.floor((vh.ticks() - run.began) / 1000)
  if s > best then best = s vh.store.set("best", s) end
  stop()
  vh.notify("You lasted " .. s .. " seconds. Best: " .. best .. ".")
end

local function toggle() if run then finish() else start() end end

vh.every(1000, function()
  if not run then return end
  if vh.game_state().dead or vh.native("PLAYER::IS_PLAYER_BEING_ARRESTED", me(), true) then return finish() end
  vh.native("PLAYER::_SET_MAX_WANTED_LEVEL_2", CAP)               -- the game's scripts can put the cap back
  vh.native("PLAYER::REPORT_POLICE_SPOTTED_PLAYER", me(), 0)     -- they always know where you are
end)

vh.on_frame(function()
  if not run then return end
  local s = (vh.ticks() - run.began) // 1000
  vh.draw.text(string.format("%d:%02d", s // 60, s % 60), 0.5, 0.105, 0.03, 0xFFFFFFFF, 1, 2)
end)

local page = vh.page("Six Stars")
page:action("Start or end six stars (" .. KEY .. ")", toggle)
vh.hotkey(KEY, toggle)
vh.on_unload(stop)

-- For other mods: vh.import("six-stars").start()
vh.exports.start, vh.exports.stop = start, stop
