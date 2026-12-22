-- debugdraw: lines, boxes, spheres and labels in the world. docs/lua-api.md, "Drawing in the world".
--
--   local dd = require("debugdraw")
--   dd.show(true)  -- it starts off
--   vh.on_frame(function()
--     dd.sphere({x = 0, y = 0, z = 0}, 5)
--     dd.text({x = 0, y = 0, z = 1}, "the shop")
--   end)
local debugdraw = {}
local COLOR = 0xFFD24AFF
local NEAR = 0.1  -- metres in front of the camera where a line is cut
local on = false
local cam         -- this frame's camera: nil until something asks for it, false when there is none
local me          -- this frame's player position

local function finite(n) return n - n == 0 end
local function number(v, what) assert(type(v) == "number", what .. " must be a number") end
local function vector(v, what)
  assert(type(v) == "table" and type(v.x) == "number" and type(v.y) == "number" and type(v.z) == "number",
         what .. " must be {x, y, z}")
end

-- The camera's place, its three directions and its scale on the screen, read once a frame.
local function camera()
  if cam ~= nil then return cam end
  cam = false
  local w, h = vh.screen()
  if not (w and h and w > 0 and h > 0) then return cam end
  local fov = vh.native("CAM::GET_GAMEPLAY_CAM_FOV")
  if not (fov > 0 and fov < 180) then return cam end
  local at, turn = vh.native("CAM::GET_GAMEPLAY_CAM_COORD"), vh.native("CAM::GET_GAMEPLAY_CAM_ROT", 2)
  local p, y = turn.x, turn.z  -- radians, only the field of view is in degrees
  local sp, cp, sy, cy = math.sin(p), math.cos(p), math.sin(y), math.cos(y)
  local t = 2 * math.tan(math.rad(fov) / 2)
  cam = {x = at.x, y = at.y, z = at.z, rx = cy, ry = sy, ux = sy * sp, uy = -cy * sp, uz = cp,
         fx = -sy * cp, fy = cy * cp, fz = sp, sx = t * w / h, sy = t}
  return cam
end

-- A point as the camera c sees it: metres to the right, up and ahead.
local function view(c, p)
  local x, y, z = p.x - c.x, p.y - c.y, p.z - c.z
  return x * c.rx + y * c.ry, x * c.ux + y * c.uy + z * c.uz, x * c.fx + y * c.fy + z * c.fz
end

local function toScreen(c, r, u, d) return 0.5 + r / (d * c.sx), 0.5 - u / (d * c.sy) end

-- A line between two points from view(), cut at NEAR. false when none of it is in the window.
local function segment(c, r1, u1, d1, r2, u2, d2, color, width)
  if not (finite(r1 + u1 + d1) and finite(r2 + u2 + d2)) or (d1 < NEAR and d2 < NEAR) then return false end
  if d1 < NEAR then
    local k = (NEAR - d1) / (d2 - d1)
    r1, u1, d1 = r1 + (r2 - r1) * k, u1 + (u2 - u1) * k, NEAR
  elseif d2 < NEAR then
    local k = (NEAR - d2) / (d1 - d2)
    r2, u2, d2 = r2 + (r1 - r2) * k, u2 + (u1 - u2) * k, NEAR
  end
  local x1, y1 = toScreen(c, r1, u1, d1)
  local x2, y2 = toScreen(c, r2, u2, d2)
  if (x1 < 0 and x2 < 0) or (x1 > 1 and x2 > 1) or (y1 < 0 and y2 < 0) or (y1 > 1 and y2 > 1) then return false end
  vh.draw.line(x1, y1, x2, y2, width, color)
  return true
end

local function draw(c, a, b, color, width)
  local r1, u1, d1 = view(c, a)
  local r2, u2, d2 = view(c, b)
  return segment(c, r1, u1, d1, r2, u2, d2, color, width)
end

-- A box's corners, as -1 or 1 on each axis, and the 12 pairs that make its edges.
local CORNERS = {{-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, {-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}}
local EDGES = {{1, 2}, {2, 3}, {3, 4}, {4, 1}, {5, 6}, {6, 7}, {7, 8}, {8, 5}, {1, 5}, {2, 6}, {3, 7}, {4, 8}}

local function edges(c, corners, color)
  local any = false
  for _, e in ipairs(EDGES) do
    if draw(c, corners[e[1]], corners[e[2]], color, 0.002) then any = true end
  end
  return any
end

local function label(c, pos, text, color, size)
  local r, u, d = view(c, pos)
  if not finite(r + u + d) or d < NEAR then return false end
  local x, y = toScreen(c, r, u, d)
  if x < -0.2 or x > 1.2 or y < -0.2 or y > 1.2 then return false end  -- a label's middle can be outside the window
  vh.draw.text(text, x, y - size / 2, size, color, 1)
  return true
end

-- Turns the drawing on or off. No argument flips it. It starts off.
function debugdraw.show(value)
  assert(value == nil or type(value) == "boolean", "debugdraw.show: on must be true, false or nil")
  if value == nil then on = not on else on = value end
  return on
end

function debugdraw.shown() return on end

-- Where pos is in the window (0 to 1) and how many metres ahead. nil behind the camera. Works while off.
function debugdraw.project(pos)
  vector(pos, "debugdraw.project: pos")
  local c = camera()
  if not c then return nil end
  local r, u, d = view(c, pos)
  if not finite(r + u + d) or d < NEAR then return nil end
  local x, y = toScreen(c, r, u, d)
  return x, y, d
end

function debugdraw.line(a, b, color, width)
  if not on then return false end
  color, width = color or COLOR, width or 0.002
  vector(a, "debugdraw.line: a")
  vector(b, "debugdraw.line: b")
  number(color, "debugdraw.line: color")
  number(width, "debugdraw.line: width")
  local c = camera()
  return c and finite(width) and draw(c, a, b, color, width)
end

function debugdraw.box(center, size, color, heading)
  if not on then return false end
  color, heading = color or COLOR, heading or 0
  vector(center, "debugdraw.box: center")
  vector(size, "debugdraw.box: size")
  number(color, "debugdraw.box: color")
  number(heading, "debugdraw.box: heading")
  local c = camera()
  if not c then return false end
  local s, k, corners = math.sin(heading), math.cos(heading), {}
  for i, n in ipairs(CORNERS) do
    local x, y = n[1] * size.x / 2, n[2] * size.y / 2
    corners[i] = {x = center.x + x * k - y * s, y = center.y + x * s + y * k, z = center.z + n[3] * size.z / 2}
  end
  return edges(c, corners, color)
end

local RING = {}
for i = 0, 16 do RING[i] = {math.cos(i * math.pi / 8), math.sin(i * math.pi / 8)} end

function debugdraw.sphere(center, radius, color)
  if not on then return false end
  color = color or COLOR
  vector(center, "debugdraw.sphere: center")
  number(radius, "debugdraw.sphere: radius")
  number(color, "debugdraw.sphere: color")
  local c = camera()
  if not c then return false end
  local x, y, z, any = center.x, center.y, center.z, false
  for ring = 1, 3 do
    local last
    for i = 0, 16 do
      local a, b = RING[i][1] * radius, RING[i][2] * radius
      local p = ring == 1 and {x = x + a, y = y + b, z = z} or ring == 2 and {x = x + a, y = y, z = z + b}
                or {x = x, y = y + a, z = z + b}
      if last and draw(c, last, p, color, 0.002) then any = true end
      last = p
    end
  end
  return any
end

function debugdraw.text(pos, text, color, size)
  if not on then return false end
  color, size = color or COLOR, size or 0.018
  vector(pos, "debugdraw.text: pos")
  assert(type(text) == "string" or type(text) == "number", "debugdraw.text: text must be a string")
  number(color, "debugdraw.text: color")
  number(size, "debugdraw.text: size")
  local c = camera()
  return c and finite(size) and label(c, pos, text, color, size)
end

-- The box for each kind when opts.box is true. A guide: the game doesn't give us a model's size.
local BOX = {ped = {x = 0.6, y = 0.6, z = 1.9}, vehicle = {x = 2.0, y = 4.6, z = 1.5}}

-- A label over an entity: text, or its kind and its distance from the player. opts: color, box and range (metres).
function debugdraw.entity(entity, text, opts)
  if not on then return false end
  opts = opts or {}
  assert(type(opts) == "table", "debugdraw.entity: opts must be a table")
  assert(text == nil or type(text) == "string" or type(text) == "number", "debugdraw.entity: text must be a string")
  local color, range, box = opts.color or COLOR, opts.range or 100, opts.box
  number(color, "debugdraw.entity: color")
  number(range, "debugdraw.entity: range")
  if box and box ~= true then vector(box, "debugdraw.entity: box") end
  if entity == nil or not vh.native("ENTITY::DOES_ENTITY_EXIST", entity) then return false end
  local c = camera()
  if not c then return false end
  me = me or vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
  local at = vh.native("ENTITY::GET_ENTITY_COORDS", entity, true)
  local x, y, z = at.x - me.x, at.y - me.y, at.z - me.z
  local away = math.sqrt(x * x + y * y + z * z)
  if not (away <= range) then return false end
  local kind = vh.native("ENTITY::IS_ENTITY_A_PED", entity) and "ped"
               or vh.native("ENTITY::IS_ENTITY_A_VEHICLE", entity) and "vehicle" or "object"
  if box == true then
    box = BOX[kind]
    assert(box, "debugdraw.entity: an object needs its size, box = {x, y, z}")
  end
  if not text then
    text = string.format("%s %.0f m", kind, away)
    if vh.native("ENTITY::IS_ENTITY_DEAD", entity) then text = text .. " (dead)" end
  end
  local any = false
  if box then
    local corners = {}
    for i, n in ipairs(CORNERS) do
      corners[i] = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", entity,
                             {x = n[1] * box.x / 2, y = n[2] * box.y / 2, z = n[3] * box.z / 2})
    end
    any = edges(c, corners, color)
  end
  local top = (box or BOX[kind] or {z = 0}).z / 2 + 0.25
  return label(c, {x = at.x, y = at.y, z = at.z + top}, text, color, 0.018) or any
end

vh.on_frame(function() cam, me = nil, nil end)

return debugdraw
