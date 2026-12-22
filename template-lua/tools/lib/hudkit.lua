-- hudkit: labels, counters, bars, timers, checklists, toasts and yes/no questions. docs/lua-api.md, "Pieces for your HUD".
--
--   local hudkit = require("hudkit")
--   local heat = hudkit.bar("Heat", 0.2, {at = "top right"})
--   heat:set(0.5)
--   hudkit.toast("The alarm is on")
local hudkit = {}
local TOASTS = 5  -- at one place; the oldest goes when there is one more

-- Sizes are parts of the window's height.
local COLORS = {text = 0xF2F2F7FF, dim = 0x9AA0AAFF, accent = 0x3E9AFFFF, good = 0x5CE07AFF, bad = 0xFF5A5AFF,
                box = 0x101418C0, track = 0x303840FF}
local SIZES = {size = 0.022, bar = 0.012, width = 0.3, wrap = 0.7, margin = 0.03, gap = 0.008, pad = 0.01, fade = 0.4}
local PLACES = {["top left"] = {0, 0}, top = {0.5, 0}, ["top right"] = {1, 0},
                left = {0, 0.5}, middle = {0.5, 0.5}, right = {1, 0.5},
                ["bottom left"] = {0, 1}, bottom = {0.5, 1}, ["bottom right"] = {1, 1}}
local KEYS = {"RETURN", "BACK", "ESCAPE"}

local pieces = {}      -- every piece, in the order they were made
local clock, last = 0  -- ms of game time added up, and vh.game_time() at the last frame
local tall = 16 / 9    -- the window's width in window heights
local alpha = 1        -- what the piece being drawn is faded to
local cache, cached = {}, 0
local calls = {}       -- the pieces whose function is to be called this frame, each with the answer

local function finite(n) return n - n == 0 end
local function number(v, what) assert(type(v) == "number" and finite(v), what .. " must be a number") end
local function words(v, what)
  assert(type(v) == "string" or type(v) == "number", what .. " must be text")
  if math.type(v) == "float" and finite(v) and v == math.floor(v) then return string.format("%.0f", v) end
  return tostring(v)
end
local function color(v, what)
  assert(math.type(v) == "integer" and v >= 0 and v <= 0xFFFFFFFF, what .. " must be a colour, 0xRRGGBBAA")
end
local function place(v, what)
  assert(type(v) == "string" and PLACES[v], what .. ' must be a place like "top right", "bottom" or "middle"')
end
local function time(v, what)
  number(v, what)
  assert(math.abs(v) <= 1e9, what .. " must be a billion or less")
end
local function size(v, what)
  number(v, what)
  assert(v >= 0, what .. " must be 0 or more")
end

local theme = {}
for k, v in pairs(COLORS) do theme[k] = v end
for k, v in pairs(SIZES) do theme[k] = v end
-- Checked as it is written, so a wrong value is an error there and not in a later frame.
hudkit.theme = setmetatable({}, {
  __index = theme,
  __newindex = function(_, k, v)
    local what = "hudkit.theme." .. tostring(k)
    assert(theme[k], what .. ": there is no such name")
    if COLORS[k] then color(v, what) else size(v, what) end
    assert(k ~= "size" or v > 0, what .. " must be over 0")
    theme[k] = v
  end,
  __pairs = function() return next, theme, nil end,
})

-- Drawing in window heights from the top left corner.
local function faded(c) return alpha >= 1 and c or (c & 0xFFFFFF00) | math.floor((c & 0xFF) * alpha) end
local function rect(x, y, w, h, c)
  if w > 0 and h > 0 and c & 0xFF > 0 then vh.draw.rect(x / tall, y, w / tall, h, faded(c)) end
end
local function write(text, x, y, c, align) vh.draw.text(text, x / tall, y, theme.size, faded(c), align or 0) end
local function measure(text) return vh.text_width(text, theme.size) * tall end
local function row() return theme.size * 1.35 end

-- The text in lines no wider than room, and the widest one's width.
local function wrap(text, room)
  if text == "" then return {}, 0 end
  local had = cache[text]
  if had and had.room == room and had.size == theme.size and had.tall == tall then return had.lines, had.width end
  local lines, width = {}, 0
  for part in (text .. "\n"):gmatch("(.-)\n") do
    local line
    for space, word in part:gmatch("(%s*)(%S+)") do
      local more = line and line .. space .. word or word
      if line and measure(more) > room then
        lines[#lines + 1] = line
        more = word
      end
      line = more
    end
    lines[#lines + 1] = line or ""
  end
  for _, line in ipairs(lines) do width = math.max(width, measure(line)) end
  if width > 0 then  -- 0 until the window is found
    if cached >= 200 then cache, cached = {}, 0 end
    if not cache[text] then cached = cached + 1 end
    cache[text] = {lines = lines, width = width, room = room, size = theme.size, tall = tall}
  end
  return lines, width
end

-- The piece's words on the left with a value on the right of the first line.
local function head(p, room, value)
  room = math.min(room, math.max(p.width or theme.width, theme.wrap))
  local side = value and measure(value) + theme.gap * 2 or 0
  local lines, width = wrap(p.words, math.max(room - side, theme.size))
  p.lines, p.value = lines, value
  return width + side, math.max(#lines, value and 1 or 0) * row()
end
local function paintHead(p, x, y, w, c)
  local down = (row() - theme.size) / 2
  for i, line in ipairs(p.lines) do write(line, x, y + (i - 1) * row() + down, theme.text) end
  if p.value then write(p.value, x + w, y + down, c or p.tint or theme.text, 2) end
end

-- What every piece can do.
local function kind(name)
  local k = {name = name}
  k.__index = k
  function k:show() self.on = true end
  function k:hide() self.on = false end
  function k:shown() return self.on and not self.gone end
  function k:remove() self.gone, self.fn = true, nil end
  function k:text(text) self.words = words(text, name .. ":text: text") end
  function k:color(c)
    color(c, name .. ":color: color")
    self.tint = c
  end
  function k:move(at)
    place(at, name .. ":move: at")
    self.at = at
  end
  return k
end

local function make(k, text, opts, at, more)
  local fn = "hudkit." .. k.name
  assert(opts == nil or type(opts) == "table", fn .. ": opts must be a table")
  opts = opts or {}
  for name in pairs(opts) do
    assert(name == "at" or name == "color" or name == "width" or (more and more[name]),
           fn .. ": there is no option " .. tostring(name))
  end
  if opts.at ~= nil then place(opts.at, fn .. ": at") end
  if opts.color ~= nil then color(opts.color, fn .. ": color") end
  if opts.width ~= nil then size(opts.width, fn .. ": width") end
  local p = setmetatable({words = words(text, fn .. ": text"), at = opts.at or at, tint = opts.color, width = opts.width,
                          on = true}, k)
  pieces[#pieces + 1] = p
  return p
end

local Label = kind("label")
function Label:measure(room)
  local lines, width = wrap(self.words, math.min(room, self.width or theme.wrap))
  self.lines = lines
  return math.max(width, self.width or 0), #lines * row()
end
function Label:paint(x, y, w)
  local across = PLACES[self.at][1]
  for i, line in ipairs(self.lines) do
    write(line, x + w * across, y + (i - 1) * row() + (row() - theme.size) / 2, self.tint or theme.text,
          across == 0 and 0 or across == 1 and 2 or 1)
  end
end
function hudkit.label(text, opts) return make(Label, text, opts, "right") end

local Counter = kind("counter")
function Counter:set(value) self.shows = words(value, "counter:set: value") end
function Counter:measure(room)
  local w, h = head(self, room, self.shows)
  return math.max(w, self.width or theme.width), h
end
function Counter:paint(x, y, w) paintHead(self, x, y, w) end
function hudkit.counter(text, value, opts)
  local shows = words(value, "hudkit.counter: value")
  local p = make(Counter, text, opts, "right")
  p.shows = shows
  return p
end

local Bar = kind("bar")
-- A share worked out from nothing (0 / 0) is an empty bar.
local function share(v, what)
  assert(type(v) == "number", what .. " must be a number")
  return v ~= v and 0 or math.min(math.max(v, 0), 1)
end
function Bar:set(value) self.full = share(value, "bar:set: value") end
function Bar:measure(room)
  local w, h = head(self, room)
  return math.max(w, self.width or theme.width), h + theme.bar
end
function Bar:paint(x, y, w)
  paintHead(self, x, y, w)
  y = y + #self.lines * row()
  rect(x, y, w, theme.bar, theme.track)
  rect(x, y, w * self.full, theme.bar, self.tint or theme.accent)
end
function hudkit.bar(text, value, opts)
  local full = share(value, "hudkit.bar: value")
  local p = make(Bar, text, opts, "right")
  p.full = full
  return p
end

local Timer = kind("timer")
function Timer:seconds() return self.ms / 1000 end
function Timer:add(seconds)
  time(seconds, "timer:add: seconds")
  self.ms = math.max(self.ms + seconds * 1000, 0)
end
function Timer:stop() self.stopped = true end
function Timer:start() self.stopped = false end
function Timer:measure(room)
  local s = self.down and math.ceil(self.ms / 1000) or math.floor(self.ms / 1000)
  local shows = s >= 3600 and string.format("%d:%02d:%02d", s // 3600, s // 60 % 60, s % 60)
                or string.format("%d:%02d", s // 60, s % 60)
  local w, h = head(self, room, shows)
  return math.max(w, self.width or theme.width), h
end
function Timer:paint(x, y, w)
  paintHead(self, x, y, w, self.down and self.ms <= 10000 and theme.bad or nil)
end
function hudkit.timer(text, seconds, fn, opts)
  if seconds ~= nil then
    time(seconds, "hudkit.timer: seconds")
    assert(seconds > 0, "hudkit.timer: seconds must be over 0")
  end
  assert(fn == nil or type(fn) == "function", "hudkit.timer: fn must be a function")
  assert(seconds or not fn, "hudkit.timer: a timer with no seconds counts up and never calls fn")
  local p = make(Timer, text, opts, "right")
  p.down, p.ms, p.fn = seconds ~= nil, (seconds or 0) * 1000, fn
  return p
end

local Checklist = kind("checklist")
function Checklist:add(text)
  self.items[#self.items + 1] = {words = words(text, "checklist:add: text"), done = false}
  return #self.items
end
local function item(p, i, what)
  return assert(math.type(i) == "integer" and p.items[i], what .. ": i must be the number of an item")
end
function Checklist:check(i, on) item(self, i, "checklist:check").done = on ~= false end
function Checklist:ticked(i) return item(self, i, "checklist:ticked").done end
function Checklist:done()
  for _, item in ipairs(self.items) do if not item.done then return false end end
  return true
end
function Checklist:measure(room)
  local w, h = head(self, room)
  local wide = self.width or theme.width
  local indent = theme.size + theme.gap
  for _, it in ipairs(self.items) do
    local width
    it.lines, width = wrap(it.words, math.min(room, math.max(wide, theme.wrap)) - indent)
    w, h = math.max(w, width + indent), h + #it.lines * row()
  end
  return math.max(w, wide), h
end
function Checklist:paint(x, y, w)
  paintHead(self, x, y, w)
  y = y + #self.lines * row()
  local side, down = theme.size * 0.7, (row() - theme.size) / 2
  for _, item in ipairs(self.items) do
    local top = y + (row() - side) / 2
    rect(x, top, side, side, item.done and (self.tint or theme.good) or theme.track)
    for i, line in ipairs(item.lines) do
      write(line, x + theme.size + theme.gap, y + (i - 1) * row() + down, item.done and theme.dim or theme.text)
    end
    y = y + #item.lines * row()
  end
end
function hudkit.checklist(text, items, opts)
  assert(type(items) == "table", "hudkit.checklist: items must be a list of texts")
  local list = {}
  for i, item in ipairs(items) do list[i] = {words = words(item, "hudkit.checklist: item " .. i), done = false} end
  local p = make(Checklist, text, opts, "right")
  p.items = list
  return p
end

local Toast = kind("toast")
Toast.measure, Toast.paint = Label.measure, Label.paint
function hudkit.toast(text, seconds, opts)
  if seconds ~= nil then
    number(seconds, "hudkit.toast: seconds")
    assert(seconds > 0, "hudkit.toast: seconds must be over 0")
  end
  local p = make(Toast, text, opts, "top")
  p.ends = clock + (seconds or 4) * 1000
  local same, oldest = 0, nil
  for _, other in ipairs(pieces) do
    if other.name == "toast" and not other.gone and other.at == p.at then same, oldest = same + 1, oldest or other end
  end
  if same > TOASTS then oldest.gone = true end
  return p
end

local Ask = kind("ask")
function Ask:measure(room)
  local pad = vh.pad()
  local yes, no = "A", "B"
  if pad and pad.kind == "playstation" then yes, no = "Cross", "Circle" end
  self.keys = pad and string.format("[Enter / %s] %s     [Backspace / %s] %s", yes, self.yes, no, self.no)
              or string.format("[Enter] %s     [Backspace] %s", self.yes, self.no)
  room = math.min(room, math.max(self.width or 0, theme.wrap))
  local width
  self.lines, width = wrap(self.words, room)
  self.choices = wrap(self.keys, room)
  for _, line in ipairs(self.choices) do width = math.max(width, measure(line)) end
  return math.max(width, self.width or 0), (#self.lines + #self.choices) * row() + theme.gap
end
function Ask:paint(x, y, w)
  y = y + (row() - theme.size) / 2
  for _, line in ipairs(self.lines) do
    write(line, x + w / 2, y, self.tint or theme.text, 1)
    y = y + row()
  end
  y = y + theme.gap
  for _, line in ipairs(self.choices) do
    write(line, x + w / 2, y, theme.dim, 1)
    y = y + row()
  end
end
function hudkit.ask(text, fn, opts)
  assert(type(fn) == "function", "hudkit.ask: fn must be a function")
  local yes = words(type(opts) == "table" and opts.yes or "Yes", "hudkit.ask: yes")
  local no = words(type(opts) == "table" and opts.no or "No", "hudkit.ask: no")
  local p = make(Ask, text, opts, "bottom", {yes = true, no = true})
  p.fn, p.yes, p.no = fn, yes, no
  return p
end

function hudkit.clear()
  calls = {}
  for _, p in ipairs(pieces) do p.gone = true end
end

-- The question's keys. owner is its place in the stack of who has input: a menu opened over it gets the keys, and the
-- question waits. asked is the question that has them. ready: they have all been up since it came on.
local owner, asked, ready
local function answer(question)
  if question and not owner then owner = vh.input_owner("hudkit", "") end
  if not owner then return end
  if question ~= asked then asked, ready = question, false end
  if not vh.input_is_top(owner) then
    ready = false
    if not question then vh.input_owner_close(owner) owner = nil end
    return
  end
  local pad = vh.pad() or {}
  local yes, no = vh.key_pressed("RETURN"), vh.key_pressed("BACK") or vh.key_pressed("ESCAPE")
  local up = not (yes or no or pad.a or pad.b)
  for _, key in ipairs(KEYS) do up = up and not vh.key_down(key) end
  if not question and up then
    vh.input_owner_close(owner)
    owner = nil
    return
  end
  for _, key in ipairs(KEYS) do vh.block_input(key) end
  vh.block_input("pad")
  if not question then return end
  if not ready then
    ready = up
  elseif yes or no or pad.a or pad.b then
    question.gone = true
    return not (no or pad.b)
  end
end

local function frame()
  local now = vh.game_time()
  local step = last and math.max(now - last, 0) or 0  -- back in time: another save was loaded
  clock, last = clock + step, now

  local kept, question = {}, nil
  for _, p in ipairs(pieces) do
    if p.name == "timer" and not p.gone and not p.stopped then
      p.ms = p.ms + (p.down and -step or step)
      if p.down and p.ms <= 0 then
        p.ms, p.gone = 0, true
        if p.fn then calls[#calls + 1] = {p} end
      end
    elseif p.name == "toast" and p.ends <= clock then
      p.gone = true
    end
    if p.name == "ask" and p:shown() and not question then question = p end
  end
  local said = answer(question)
  if said ~= nil then calls[#calls + 1] = {question, said} end

  local w, h = vh.screen()
  tall = w and h and w > 0 and h > 0 and w / h or 16 / 9
  local stacks = {}
  local room = math.max(tall - 2 * (theme.margin + theme.pad), theme.size)
  for _, p in ipairs(pieces) do
    if not p.gone then
      kept[#kept + 1] = p
      if p.on and (p.name ~= "ask" or p == question) then
        local s = stacks[p.at] or {high = -theme.gap}
        stacks[p.at] = s
        p.w, p.h = p:measure(room)
        p.w, p.h = math.min(p.w, room) + 2 * theme.pad, p.h + 2 * theme.pad
        s.high = s.high + p.h + theme.gap
        s[#s + 1] = p
      end
    end
  end
  pieces = kept
  for at, s in pairs(stacks) do
    local across, down = PLACES[at][1], PLACES[at][2]
    local y = theme.margin + (1 - 2 * theme.margin - s.high) * down
    -- From the bottom the first piece is the lowest one
    local from, to, by = 1, #s, 1
    if down == 1 then from, to, by = #s, 1, -1 end
    for i = from, to, by do
      local p = s[i]
      local x = theme.margin + (tall - 2 * theme.margin - p.w) * across
      alpha = p.name == "toast" and theme.fade > 0 and math.min((p.ends - clock) / (theme.fade * 1000), 1) or 1
      rect(x, y, p.w, p.h, theme.box)
      p:paint(x + theme.pad, y + theme.pad, p.w - 2 * theme.pad)
      y = y + p.h + theme.gap
    end
  end
  alpha = 1

  while calls[1] do
    local call = table.remove(calls, 1)
    local fn = call[1].fn  -- nil: a function before it removed the piece
    if fn then fn(call[2]) end
  end
end

vh.on_frame(frame)

return hudkit
