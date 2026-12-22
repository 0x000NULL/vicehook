-- Tests the hudkit library (lua/lib/hudkit.lua) and the Getaway example offline.
-- From this folder: ..\..\build\Release\lua.exe test.lua
-- Positions are checked in window heights. A letter is half its size wide times the window's width here (the stand-in
-- game's text_width), and the window is 1000 x 1000 unless a test says another size.
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end
local function near(a, b) return type(a) == "number" and math.abs(a - b) < 1e-6 end

local kit
local tall = 1
local function library(w, h)
  fake.reset()
  fake.screen = {w or 1000, h or 1000}
  tall = (w or 1000) / (h or 1000)
  fake.game_time = 0
  fake.load("test-lib")
  kit = fake.mod_vh.exports.hudkit
end
local function after(ms)  -- one frame, that much game time later
  fake.game_time = fake.game_time + ms
  fake.frame()
end
local function all(kind)
  local list = {}
  for _, d in ipairs(fake.draws) do if d.kind == kind then list[#list + 1] = d end end
  return list
end
local function text(words)
  for _, d in ipairs(fake.draws) do if d.kind == "text" and d.text == words then return d end end
end
local function boxes(color)  -- as left, top, right, bottom in window heights
  local list = {}
  for _, d in ipairs(all("rect")) do
    if d.color == (color or 0x101418C0) then
      list[#list + 1] = {l = d.x * tall, t = d.y, r = (d.x + d.w) * tall, b = d.y + d.h}
    end
  end
  return list
end
local function tap(key)  -- down for one frame, then up
  fake.key(key, true)
  fake.frame()
  fake.key(key, false)
end
local function blocked(what)
  for _, b in ipairs(fake.blocked) do if b == what then return true end end
  return false
end
local function refused(want, f, ...)
  local ok, why = pcall(f, ...)
  if ok or not tostring(why):find(want, 1, true) then print("     got: " .. tostring(why)) end
  return not ok and tostring(why):find(want, 1, true) ~= nil
end

-- ---- places ---------------------------------------------------------------------------------------------------
library()
fake.frame()
check("nothing is drawn with no pieces", #fake.draws == 0)

for _, window in ipairs({{1024, 768, "4:3"}, {1920, 1080, "16:9"}, {3440, 1440, "21:9"}, {1080, 1920, "a tall window"}}) do
  library(window[1], window[2])
  local good, width = true, nil
  for _, at in ipairs({"top left", "top", "top right", "left", "middle", "right", "bottom left", "bottom", "bottom right"}) do
    local bar = kit.bar("Heat", 0.5, {at = at})
    fake.frame()
    local b = boxes()[1]
    local x = at:find("left") and b.l or at:find("right") and tall - b.r or b.l - (tall - b.r) + 0.03
    local y = at:find("top") and b.t or at:find("bottom") and 1 - b.b or b.t - (1 - b.b) + 0.03
    good = good and #boxes() == 1 and near(x, 0.03) and near(y, 0.03)
    width = b.r - b.l
    bar:remove()
  end
  check(window[3] .. ": the nine places keep the same margin, in window heights", good)
  check(window[3] .. ": a bar is as wide for its height as in any window", near(width, 0.32))
end

library()
local a, b, c = kit.bar("a", 0), kit.bar("b", 0), kit.bar("c", 0)
for _, p in ipairs({a, b, c}) do p:move("top left") end
fake.frame()
local high = 0.022 * 1.35 + 0.012 + 0.02  -- the words, the bar and the space round them
check("stack: from the top the first piece is the highest one",
      near(boxes()[1].t, 0.03) and near(boxes()[1].b, 0.03 + high) and near(boxes()[2].t, 0.03 + high + 0.008)
      and text("a").y < text("b").y and text("b").y < text("c").y)
b:hide()
fake.frame()
check("stack: a hidden piece leaves no hole", #boxes() == 2 and not text("b") and near(boxes()[2].t, 0.03 + high + 0.008)
      and b:shown() == false)
b:show()
for _, p in ipairs({a, b, c}) do p:move("bottom left") end
fake.frame()
check("stack: from the bottom the first piece is the lowest one", text("a").y > text("b").y and text("b").y > text("c").y
      and near(boxes()[3].b, 0.97))
for _, p in ipairs({a, b, c}) do p:move("middle") end
fake.frame()
check("stack: the middle one is centred", near(boxes()[1].t, 1 - boxes()[3].b) and b:shown())
b:remove()
b:show()
fake.frame()
check("remove: it is gone, and show does not bring it back", #boxes() == 2 and b:shown() == false)
kit.clear()
fake.frame()
check("clear: all of them are gone", #fake.draws == 0)

-- ---- the pieces -----------------------------------------------------------------------------------------------
library()
local bar = kit.bar("Heat", 0.25, {at = "top left"})
fake.frame()
local track, full = boxes(0x303840FF)[1], boxes(0x3E9AFFFF)[1]
check("bar: a quarter of the track is filled", near(track.r - track.l, 0.3) and near(full.r - full.l, 0.075) and near(full.l, track.l))
bar:set(7)
fake.frame()
check("bar: over 1 is full", near(boxes(0x3E9AFFFF)[1].r, track.r))
bar:set(0 / 0)
fake.frame()
check("bar: 0 / 0 and 0 are empty", #boxes(0x3E9AFFFF) == 0 and #boxes(0x303840FF) == 1)
bar:set(1)
bar:color(0xFF0000FF)
bar:text("Heat now")
fake.frame()
check("bar: its own colour and new words", #boxes(0xFF0000FF) == 1 and text("Heat now") ~= nil and not text("Heat"))

library()
local counter = kit.counter("Kills", 3.0, {at = "top left"})
fake.frame()
check("counter: words on the left, the value on the right", text("Kills").align == 0 and text("3").align == 2
      and near(text("3").x, 0.34))
counter:set("4 / 10")
fake.frame()
check("counter: set", text("4 / 10") ~= nil and not text("3"))
kit.clear()
local label = kit.label("one two three four", {at = "top right", width = 0.1})
fake.frame()
check("label: too long for its width, it goes on more lines, at the right edge",
      #all("text") == 3 and text("one two") and text("three") and text("four") and all("text")[1].align == 2
      and near(all("text")[1].x, 0.96))
label:text("a\n\nb")
fake.frame()
check("label: a line break and an empty line", text("a") and text("b") and near(text("b").y - text("a").y, 2 * 0.022 * 1.35))
library(1920, 1080)
kit.bar(("word "):rep(60), 0.5, {at = "top left"})
fake.frame()
check("bar: long words go on more lines at the theme's wrap", #boxes() == 1 and boxes()[1].r - boxes()[1].l <= 0.7 + 2 * 0.01 + 1e-6
      and #all("text") > 1)
library()
kit.label(("long words "):rep(60), {at = "top", width = 5})
fake.frame()
check("label: it never leaves the window", boxes()[1].l > 0.029 and boxes()[1].r < 0.971)

library()
local list = kit.checklist("Job", {"Get in", "Drive"}, {at = "left"})
fake.frame()
check("checklist: its words and its items, none ticked", text("Job") and text("Get in").color == 0xF2F2F7FF
      and #boxes(0x303840FF) == 2 and #boxes(0x5CE07AFF) == 0 and not list:done())
list:check(1)
fake.frame()
check("checklist: one ticked", #boxes(0x5CE07AFF) == 1 and #boxes(0x303840FF) == 1 and text("Get in").color == 0x9AA0AAFF
      and list:ticked(1) and not list:ticked(2) and not list:done())
list:check(2)
check("checklist: all done", list:done())
check("checklist: add gives the new item's number", list:add("Stop") == 3 and not list:done())
list:check(1, false)
check("checklist: an item can be unticked", not list:ticked(1))

-- ---- time -----------------------------------------------------------------------------------------------------
library()
local ended = 0
local timer = kit.timer("Time", 90, function() ended = ended + 1 end, {at = "top left"})
after(0)
check("timer: starts at 1:30", text("1:30") ~= nil)
after(1000)
check("timer: a second later", text("1:29") ~= nil)
for _ = 1, 50 do after(0) end
check("timer: game time stands still in a pause, and so does it", text("1:29") ~= nil and near(timer:seconds(), 89))
fake.game_time = 0
fake.frame()
check("timer: game time that went back takes nothing", near(timer:seconds(), 89))
timer:stop()
after(5000)
check("timer: stopped", near(timer:seconds(), 89))
timer:start()
timer:add(-80)
after(0)
check("timer: the last ten seconds are red", text("0:09").color == 0xFF5A5AFF)
timer:add(1)
after(9900)
check("timer: it does not show 0:00 before the end", text("0:01") ~= nil and ended == 0)
after(100)
check("timer: at the end it is gone and the function is called", ended == 1 and #fake.draws == 0 and not timer:shown())
after(5000)
check("timer: only once", ended == 1)
kit.timer("Never", 1, function() ended = ended + 1 end):remove()
after(2000)
check("timer: a removed one calls nothing", ended == 1)
local up = kit.timer("Up", nil, nil, {at = "top left"})
after(3725000)
check("timer: with no seconds it counts up, with hours", text("1:02:05") ~= nil and near(up:seconds(), 3725))
kit.clear()
local second = 0
local function count() second = second + 1 end
kit.timer("a", 1, kit.clear)
kit.timer("b", 1, count)
after(1000)
after(1)
check("timer: clear in one function stops the one that ended with it", second == 0)
local other
kit.timer("a", 1, function() other:remove() end)
other = kit.timer("b", 1, count)
after(1000)
after(1)
check("timer: remove in one function stops the one that ended with it", second == 0)
kit.timer("a", 1, count)
kit.timer("b", 1, count)
after(1000)
check("timer: two that end together both call their function", second == 2)
local again
kit.timer("a", 1, function() again = kit.label("made in the function") end)
after(1000)
after(1)
check("timer: a piece made in the function stays", again:shown() and text("made in the function") ~= nil)

library()
kit.toast("Hello", 2)
after(0)
check("toast: at the top, in full", text("Hello") and near(boxes()[1].t, 0.03) and text("Hello").color == 0xF2F2F7FF)
after(1800)
check("toast: fades at the end", text("Hello").color == 0xF2F2F77F)
after(200)
check("toast: gone", #fake.draws == 0)
for i = 1, 7 do kit.toast("t" .. i) end
kit.toast("low", 4, {at = "bottom"})
after(0)
check("toast: five at one place, the oldest go", not text("t2") and text("t3") and text("t7") and text("low"))
after(4000)
check("toast: four seconds when the mod says nothing", #fake.draws == 0)

-- ---- the question ---------------------------------------------------------------------------------------------
local said
local function answered(yes) said = yes end
local function question(...)
  library()
  said = nil
  local q = kit.ask("Start?", answered, ...)
  fake.frame()
  fake.frame()
  return q
end
question()
check("ask: the keys are under it", text("Start?") and text("[Enter] Yes     [Backspace] No") and said == nil)
check("ask: the game does not get the keys", blocked("RETURN") and blocked("BACK") and blocked("ESCAPE") and blocked("pad"))
tap("RETURN")
check("ask: Enter is yes, and it is gone", said == true and not text("Start?"))
fake.frame(2)
check("ask: the keys go back to the game", #fake.owners == 0 and not blocked("RETURN"))
question()
tap("BACK")
check("ask: Backspace is no", said == false)
question()
tap("ESCAPE")
check("ask: Esc is no", said == false)
question({yes = "Go", no = "Stay", at = "middle"})
check("ask: its own words", text("[Enter] Go     [Backspace] Stay") ~= nil)

library()
said = nil
fake.pad_state = {kind = "playstation", a = true}
kit.ask("Start?", answered)
fake.frame(3)
check("ask: a button held from before is not an answer", said == nil and text("[Enter / Cross] Yes     [Backspace / Circle] No"))
fake.pad_state = {kind = "playstation"}
fake.frame()
fake.pad_state = {kind = "playstation", a = true}
fake.frame()
check("ask: let go and pressed again it is", said == true)
fake.frame()
check("ask: the held button stays from the game", blocked("pad"))
fake.pad_state = {kind = "playstation"}
fake.frame(2)
check("ask: until it is up", not blocked("pad") and #fake.owners == 0)

local q = question()
table.insert(fake.owners, {name = "a menu"})
tap("RETURN")
check("ask: under a menu it waits", said == nil and q:shown())
table.remove(fake.owners)
fake.frame()
tap("RETURN")
check("ask: the menu closed, it is answered", said == true)
q = question()
q:hide()
fake.frame(2)
tap("RETURN")
check("ask: a hidden one takes no key", said == nil and #fake.owners == 0 and not blocked("RETURN"))
question()
local later
kit.ask("Sure?", function(yes) later = yes end)
fake.frame()
check("ask: a second question waits", text("Start?") and not text("Sure?"))
tap("RETURN")
check("ask: one press answers one", said == true and later == nil)
fake.frame(2)
tap("BACK")
check("ask: then the second one", later == false)
for _, how in ipairs({"clear", "remove"}) do
  q = question()
  kit.timer("a", 1, function() if how == "clear" then kit.clear() else q:remove() end end)
  fake.game_time = fake.game_time + 1000
  tap("RETURN")
  fake.frame()
  check("ask: answered in the frame a timer's function calls " .. how .. ", it calls nothing", said == nil and not text("Start?"))
end
library()
later = nil
kit.ask("Start?", function() kit.ask("Sure?", function(yes) later = yes end) end)
fake.frame(2)
fake.key("RETURN", true)
fake.frame(5)
check("ask: a key still held does not answer the question its function asks", text("Sure?") and later == nil)
fake.key("RETURN", false)
fake.frame()
tap("RETURN")
check("ask: a new press does", later == true)

-- ---- the theme and the errors ---------------------------------------------------------------------------------
library()
kit.theme.accent, kit.theme.size, kit.theme.margin = 0xFF00FFFF, 0.044, 0
kit.bar("Heat", 1, {at = "top left"})
fake.frame()
check("theme: a colour, a size and the margin", #boxes(0xFF00FFFF) == 1 and text("Heat").size == 0.044 and near(boxes()[1].t, 0))
local names = 0
for _ in pairs(kit.theme) do names = names + 1 end
check("theme: its names can be listed", names == 15)
check("theme: a wrong name", refused("hudkit.theme.acent: there is no such name", function() kit.theme.acent = 1 end))
check("theme: a wrong colour", refused("hudkit.theme.text must be a colour", function() kit.theme.text = "red" end))
check("theme: a wrong size", refused("hudkit.theme.gap must be 0 or more", function() kit.theme.gap = -1 end)
      and refused("hudkit.theme.size must be over 0", function() kit.theme.size = 0 end) and kit.theme.size == 0.044)
check("error: a wrong place", refused("hudkit.bar: at must be a place", kit.bar, "a", 0, {at = "topright"}))
check("error: a wrong option", refused("hudkit.label: there is no option colour", kit.label, "a", {colour = 1}))
check("error: opts that are no table", refused("hudkit.ask: opts must be a table", kit.ask, "a", answered, "yes"))
check("error: words that are no text", refused("hudkit.toast: text must be text", kit.toast, nil))
check("error: a bar's value", refused("hudkit.bar: value must be a number", kit.bar, "a", "b"))
local long = kit.timer("a")
check("error: a timer's seconds", refused("hudkit.timer: seconds must be over 0", kit.timer, "a", 0)
      and refused("hudkit.timer: a timer with no seconds", kit.timer, "a", nil, answered)
      and refused("hudkit.timer: seconds must be a billion or less", kit.timer, "a", 1e306)
      and refused("timer:add: seconds must be a billion or less", function() long:add(1e306) end))
long:remove()
check("error: a question with no function", refused("hudkit.ask: fn must be a function", kit.ask, "a"))
check("error: an item that is not there", refused("checklist:check: i must be", function() kit.checklist("a", {"b"}):check(2) end))
fake.frame()
check("error: nothing half made is left", #boxes() == 2)

library()
fake.screen = {nil}
kit.bar("Heat", 1)
kit.ask("Start?", answered)
check("no window yet: no error", pcall(fake.frame, 3))

library()
kit.bar("Heat", 1)
kit.ask("Start?", answered)
fake.frame(2)
fake.reload()
fake.frame()
check("reload: every piece is gone, and so is the question's hold on the keys", #fake.draws == 0 and #fake.owners == 0)

-- ---- the example ----------------------------------------------------------------------------------------------
fake.reset()
fake.game_time = 0
fake.load("mod")
fake.frame(3)
check("example: nothing drawn at load", #fake.draws == 0)
local function start()
  fake.press("F16")
  fake.frame(2)
  tap("RETURN")
  fake.frame(2)
end
fake.press("F16")
fake.frame(2)
tap("BACK")
fake.frame(2)
check("example: F16 and no: nothing starts", #fake.draws == 0)
start()
check("example: F16 and yes: the timer, the speed, the list and the money", text("2:00") and text("Speed")
      and text("Get in a vehicle") and text("$0"))
local speed = 30
fake.enter(fake.vehicle("banshee", {x = 0, y = 0, z = 0}))
fake.natives["ENTITY::GET_ENTITY_SPEED"] = function() return speed end
fake.frame()
speed = 0
fake.frame(2)
check("example: fast in a vehicle and stopped again: the money and a toast", text("$500") and text("You got away") and not text("Speed"))
fake.enter(nil)
after(5000)
start()
after(120000)
fake.frame()
check("example: out of time", text("Too late") and not text("Speed") and text("$500"))
after(5000)
start()
fake.select("Getaway", "Give up")
fake.frame()
check("example: Give up takes the job off the screen", not text("Speed") and text("$500"))

print(string.format("%s: %d passed, %d failed", failed == 0 and "PASS" or "FAIL", passed, failed))
os.exit(failed == 0 and 0 or 1)
