-- Explosion Lab: every explosion type in the game, with its damage and its size, on a row of parked cars.
-- NUMPAD0 or ViceMenu > Lua mods > Explosion Lab sets it off.

-- What to change
local KEY = "NUMPAD0"
local CAR, CARS = "banshee", 6   -- the cars in the row, and how many
local AHEAD = 30                 -- metres from you to the row
local SLOW, SLOW_S = 0.25, 2.5   -- slow motion: the speed, and for how many real seconds

-- Damage in the middle, damage at the edge and the radius in metres, from the game's explosion.zmt.
local TYPES = {
  {200, 75, 6}, {200, 75, 3}, {30, 4, 2}, {60, 9, 6}, {50, 5, 5}, {600, 60, 7},  -- 0 to 5
  {750, 75, 9}, {750, 75, 8.5}, {0.03, 0.03, 3}, {100, 100, 1.5}, {0, 0, 3}, {600, 60, 7},  -- 6 to 11
  {200, 50, 2}, {0.15, 0.075, 3}, {0.15, 0.075, 3}, {150, 100, 3}, {75, 50, 1.5}, {750, 250, 9},  -- 12 to 17
  {30, 4, 2.5}, {200, 20, 2}, {0, 0, 1}, {50, 15, 3}, {500, 75, 5}, {500, 75, 5},  -- 18 to 23
  {50, 75, 3}, {500, 75, 6}, {500, 25, 9}, {750, 75, 7.5}, {50, 70, 2}, {500, 75, 6},  -- 24 to 29
  {0, 0, 0.5}, {480, 75, 6}, {200, 50, 2}, {500, 75, 5}, {0, 0, 0.5}, {500, 30, 4},  -- 30 to 35
  {100, 100, 0.5}, {0, 0, 1}, {500, 50, 7}, {500, 50, 10}, {3000, 300, 5}, {500, 75, 1.5},  -- 36 to 41
  {500, 75, 4.5}, {750, 75, 10}, {250, 25, 6.01}, {600, 60, 6}, {0, 0, 1.5}, {0, 0, 1.5},  -- 42 to 47
  {0, 0, 1.5}, {0, 0, 1}, {300, 30, 6}, {750, 75, 9}, {0.03, 0.03, 1.5}, {0.5, 0, 15},  -- 48 to 53
  {500, 75, 3}, {200, 50, 7.5}, {500, 50, 7.5}, {0, 0, 0.5}, {125, 25, 1}, {30, 4, 2},  -- 54 to 59
  {25, 10, 1}, {600, 60, 7}, {0, 0, 3}, {0, 0, 3}, {150, 50, 3}, {75, 50, 1.5},  -- 60 to 65
  {30, 4, 1.25}, {0, 0, 1.5},  -- 66 to 67
  {3000, 600, 20},  -- 68, the one files.json adds. Without that edit the game sets off a plain explosion for it
}

-- Where each blast goes: x metres to the right, y metres ahead, and seconds after the first. At most 16 can burn at once.
local PATTERNS = {
  {name = "One", at = {{0, AHEAD, 0}}},
  {name = "A line", at = {}},
  {name = "A ring", at = {}},
}
for i = 0, 7 do PATTERNS[2].at[i + 1] = {0, AHEAD + i * 8, i * 0.2} end
for i = 0, 11 do
  local a = i * math.pi / 6
  PATTERNS[3].at[i + 1] = {math.sin(a) * 25, math.cos(a) * 25, i * 0.12}
end

local picked, size, pattern, slow = 43, 1.0, 1, true
local cars, timers = {}, {}
local slow_until = nil
local where = nil  -- the last blast, to put its fires out

local function ahead(x, y, z)
  return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), {x = x, y = y, z = z or 0})
end

local function normal_speed()
  if not slow_until then return end
  slow_until = nil
  vh.native("MISC::SET_TIME_SCALE", 1.0)
end

-- All of it can be left out: the type, the pattern (1 to 3), the size (0.01 to 20, it changes the radius and not the
-- damage) and slow motion.
local function blast(kind, shape, scale, slowly)
  kind, shape, scale = kind or picked, PATTERNS[shape or pattern], (scale or size) + 0.0
  if slowly == nil then slowly = slow end
  if not TYPES[kind + 1] or not shape or scale < 0.01 or scale > 20 then return false end
  for _, p in ipairs(shape.at) do
    local at = ahead(p[1], p[2])  -- now, so the pattern stays where it was when you turn
    timers[#timers + 1] = vh.after(math.floor(p[3] * 1000), function()
      -- (place, type, size, with sound, unseen, camera shake)
      vh.native("FIRE::ADD_EXPLOSION", at, kind, scale, true, false, 1.0)
      where = at
    end)
  end
  if slowly then slow_until = vh.ticks() + SLOW_S * 1000 end
  return true
end

local function clear()
  for _, id in ipairs(timers) do vh.cancel(id) end
  timers = {}
  normal_speed()
  for _, car in ipairs(cars) do
    if vh.native("ENTITY::DOES_ENTITY_EXIST", car) then vh.delete_entity(car) end
  end
  cars = {}
  if where then vh.native("FIRE::STOP_FIRE_IN_RANGE", where, 80.0) where = nil end
end

-- In timers, because a spawn waits a few frames for the game. One car every 0.2 s, not all in one frame.
local function row()
  clear()
  local model = vh.find_model(CAR)
  if not model then vh.notify("This game has no " .. CAR) return false end
  local heading, this = vh.native("ENTITY::GET_ENTITY_HEADING", vh.native("PLAYER::PLAYER_PED_ID")), cars
  for i = 1, CARS do
    local spot = ahead((i - (CARS + 1) / 2) * 4, AHEAD, 0.5)
    timers[i] = vh.after((i - 1) * 200, function()
      local car = vh.spawn_vehicle(model, spot, heading)
      if not car then return vh.log("Explosion Lab: no room for car " .. i) end
      if this ~= cars then return vh.delete_entity(car) end  -- cleaned up while this one was loading
      cars[#cars + 1] = car
    end)
  end
  return true
end

vh.on_frame(function()
  if not slow_until then return end
  if vh.ticks() >= slow_until then return normal_speed() end
  vh.native("MISC::SET_TIME_SCALE", SLOW)
end)

local names, sizes, shapes = {}, {0.5, 1, 2, 5, 10}, {}
for i, t in ipairs(TYPES) do names[i] = string.format("%d: %g damage, %g m", i - 1, t[1], t[3]) end
for i, p in ipairs(PATTERNS) do shapes[i] = p.name end
local page = vh.page("Explosion Lab")
page:action("Set it off (" .. KEY .. ")", function() blast() end)
page:choice("Type", names, picked + 1, function(i) picked = i - 1 end)
page:choice("Size", {"half", "normal", "2 times", "5 times", "10 times"}, 2, function(i) size = sizes[i] end)
page:choice("Pattern", shapes, pattern, function(i) pattern = i end)
page:toggle("Slow motion", slow, function(on) slow = on end)
page:action("Park a row of cars", row)
page:action("Clean up", clear)
page:info("Type 68 needs the file edit. Size changes the radius, not the damage.")
vh.hotkey(KEY, function() blast() end)
vh.on_unload(clear)

-- For other mods: vh.import("explosion-lab").start(68, 2)
vh.exports.start, vh.exports.stop, vh.exports.cars = blast, clear, row
