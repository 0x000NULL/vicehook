-- Worst Day in Vice City: six mods one after the other in about two minutes, with a title for each. Made for a video.
-- PAGEUP or ViceMenu > Lua mods > Worst Day in Vice City starts it and ends it.
-- It runs the other example mods through vh.import, and leaves out the ones you don't have.

-- What to change. Each act has its length in seconds, its title, and the camera: how far away it is, how high, and the
-- two angles it moves between. 0 is behind you as you stood at the start, 90 is on your right and -90 on your left. An
-- act without a camera has its own. "keep" leaves the mod on until the end, "ends" turns one off that was kept.
-- "before" is made before the day begins, "first" at the start of the act.
local ACTS = {
  {s = 7,  title = "It was a normal day", camera = {9, 2, -25, 15}},
  {s = 14, title = "Then everyone came out", mod = "packed-city", args = {4}, before = "prepare", camera = {20, 7, 15, -10}, keep = true},
  {s = 21, title = "The seasons lost count", mod = "year-in-vice-city", args = {2.5}},
  {s = 14, title = "Six stars", mod = "six-stars", camera = {13, 3.5, 15, -15}, keep = true},
  {s = 18, title = "The lights came on", mod = "neon-night", args = {1}, camera = {9, 1.8, -20, 20}, keep = true},
  {s = 18, title = "Nothing was left standing", mod = "explosion-lab", args = {68, 2, 1, true}, first = "cars", again = 6, camera = {14, 4.5, -12, 12}},
  {s = 22, title = "And then the hurricane", mod = "bad-hurricane", ends = "six-stars", args = {4}, camera = {12, 2.5, 20, -20}},
}
local END_S, END_TITLE, END_LINE = 6, "WORST DAY IN VICE CITY", "Made with ViceHook and vicerpf"
local TITLE_S = 4
local FIRST_WAIT = 2  -- seconds from an act's "first" to the act itself, so the cars are there. The screen can blink then
local WAIT_S, STUCK_S = 90, 10  -- the day begins after this long, or this long without anybody new, also when not all are there
local KEY = "PAGEUP"
local settings = {camera = true, safe = true}
local NEAREST = 1.5  -- metres: a wall never pushes the camera closer to you than this
local CAMERA = vh.joaat("DEFAULT_SCRIPTED_CAMERA")

local show = nil  -- the show that runs: {act, began, next, cam, on, safe, facing, pull}, or {waits, ...} before the day

local function call(act, name, ...)
  local other = vh.import(act.mod)
  if not other or not other[name] then return false end
  local ok, done, why = pcall(other[name], ...)
  if not ok or done == false then vh.log("Worst Day: " .. act.mod .. " " .. name .. ": " .. tostring(ok and why or done)) end
  return ok and done ~= false
end

-- Only calls when it changes: the year has a camera of its own.
local function camera_on(on)
  if show.on == on then return end
  show.on = on
  if show.cam then vh.native("CAM::RENDER_SCRIPT_CAMS", on, false, 0, true, false, 0) end
end

local function stop()
  if not show then return false end
  for i = #ACTS, 1, -1 do
    if ACTS[i].mod and (i <= show.act or ACTS[i] == show.waits) then call(ACTS[i], "stop") end
  end
  camera_on(false)
  if show.cam then vh.native("CAM::DESTROY_CAM", show.cam, false) end
  if show.safe then vh.native("ENTITY::SET_ENTITY_INVINCIBLE", show.safe, false) end
  show = nil
  return true
end

local function begin(n)
  local last, act = ACTS[show.act], ACTS[n]
  if last and last.mod and not last.keep then call(last, "stop") end
  show.act, show.began, show.next, show.pull = n, vh.ticks(), nil, 1
  vh.native("PED::CLEAR_PED_BLOOD_DAMAGE", vh.native("PLAYER::PLAYER_PED_ID"))
  if not act then return end
  if act.ends and vh.import(act.ends) then call({mod = act.ends}, "stop") end  -- standing still for a minute gets you arrested
  camera_on(act.camera ~= nil)  -- before the start: the year turns its own camera on
  if act.first then
    call(act, act.first)
    show.next = show.began + FIRST_WAIT * 1000
  elseif act.mod then
    call(act, "start", table.unpack(act.args or {}))
  end
end

-- The next act whose mod is here.
local function following(n)
  repeat n = n + 1 until not ACTS[n] or not ACTS[n].mod or vh.import(ACTS[n].mod)
  return n
end

local function first_act()
  show = {act = 0, seen = vh.ticks(), pull = 1}
  show.facing = vh.native("ENTITY::GET_ENTITY_HEADING", vh.native("PLAYER::PLAYER_PED_ID"))  -- radians
  if settings.camera then
    local cam = vh.native("CAM::CREATE_CAMERA", CAMERA, false)
    if vh.native("CAM::DOES_CAM_EXIST", cam) then
      show.cam = cam
      vh.native("CAM::SET_CAM_FOV", cam, 50.0)
      vh.native("CAM::SET_CAM_ACTIVE", cam, true)
    end
  end
  if settings.safe then
    show.safe = vh.native("PLAYER::PLAYER_PED_ID")
    vh.native("ENTITY::SET_ENTITY_INVINCIBLE", show.safe, true)
  end
  begin(following(0))
end

-- How many are there and how many it will be.
local function made(act)
  local ok, n, all = pcall(vh.import(act.mod).made)
  if ok then return n, all end
  return 0, 0
end

local function start()
  stop()
  for _, act in ipairs(ACTS) do
    local other = act.before and vh.import(act.mod)
    if other and other[act.before] and other.made and call(act, act.before, table.unpack(act.args or {})) then
      local n, all = made(act)
      if n < all then
        show = {act = 0, on = false, waits = act, most = n, began = vh.ticks(), grew = vh.ticks()}
        return true
      end
    end
  end
  first_act()
  return true
end

local function wait_frame()
  local now, n, all = vh.ticks(), made(show.waits)
  if n > show.most then show.most, show.grew = n, now end
  if n >= all or now - show.began >= WAIT_S * 1000 or now - show.grew >= STUCK_S * 1000 then return first_act() end
  vh.draw.text("Getting ready: " .. n .. " of " .. all, 0.5, 0.9, 0.03, 0xFFFFFFFF, 1, 2)
end

local function toggle() if not stop() then start() end end

-- The camera swings slowly behind you and looks at you. When a wall is in the way it comes in front of it at once, and
-- goes back out slowly. t is the time in the act, seconds the time since the last frame.
local function move_camera(act, t, seconds)
  local far, high, from, to = table.unpack(act.camera)
  local angle = show.facing + math.rad(from + (to - from) * math.min(1, t / act.s))
  local you = vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
  you.z = you.z + 1
  local x, y, z = math.sin(angle) * far, -math.cos(angle) * far, high - 1
  local function at(part) return {x = you.x + x * part, y = you.y + y * part, z = you.z + z * part} end
  local free, hit = 1, vh.raycast(you, at(1))
  if hit and not (hit.entity and vh.native("ENTITY::IS_ENTITY_A_PED", hit.entity)) then  -- people walk through all the time
    local way = math.sqrt((hit.pos.x - you.x) ^ 2 + (hit.pos.y - you.y) ^ 2 + (hit.pos.z - you.z) ^ 2)
    free = math.max(NEAREST, way - 0.5) / math.sqrt(far ^ 2 + z ^ 2)
  end
  show.pull = math.min(free, show.pull + 0.3 * seconds)
  vh.native("CAM::SET_CAM_COORD", show.cam, at(show.pull), true)
  vh.native("CAM::SET_CAM_ROT", show.cam, {x = -math.atan(z, far), y = 0, z = math.atan(x, -y)}, 2, true)
end

local function fade(t, length)  -- 0 to 255: in over half a second and out over half a second
  return math.floor(math.max(0, math.min(1, t * 2, (length - t) * 2)) * 255)
end

vh.on_frame(function()
  if not show then return end
  if show.waits then return wait_frame() end
  local now, act = vh.ticks(), ACTS[show.act]
  local t = (now - show.began) / 1000
  local seconds = (now - show.seen) / 1000
  show.seen = now
  if not act then  -- the end card
    if t >= END_S then return stop() end
    local a = fade(t, END_S)
    vh.draw.rect(0, 0, 1, 1, a * 200 // 255)
    vh.draw.text(END_TITLE, 0.5, 0.42, 0.075, 0xFF4FA300 | a, 1, 2)
    vh.draw.text(END_LINE, 0.5, 0.52, 0.03, 0xFFFFFF00 | a, 1, 2)
    return
  end
  if t >= act.s then return begin(following(show.act)) end
  if show.next and now >= show.next then
    call(act, "start", table.unpack(act.args or {}))
    show.next = act.again and now + act.again * 1000
  end
  if act.first then t = math.max(0, t - FIRST_WAIT) end  -- the camera and the title wait for the cars
  if show.cam and act.camera then move_camera(act, t, seconds) end
  if t > 0 and t < TITLE_S then
    local a = fade(t, TITLE_S)
    vh.draw.text(act.title, 0.062, 0.602, 0.06, a * 180 // 255, 0, 2)  -- a shadow, then the words
    vh.draw.text(act.title, 0.06, 0.6, 0.06, 0xFFFFFF00 | a, 0, 2)
  end
end)

local page = vh.page("Worst Day in Vice City")
page:action("Start or end the day (" .. KEY .. ")", toggle)
page:toggle("Move the camera", settings.camera, function(on) settings.camera = on end)
page:toggle("Nothing can hurt you", settings.safe, function(on) settings.safe = on end)
vh.hotkey(KEY, toggle)
vh.on_unload(stop)

vh.exports.start, vh.exports.stop = start, stop
function vh.exports.act() return show and not show.waits and show.act or nil end  -- which act runs now, nil when none does
