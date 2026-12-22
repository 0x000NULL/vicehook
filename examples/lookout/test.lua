-- Offline test of examples/lookout and the npc library, in the Lua template's stand-in game.
-- From this folder: ..\..\build\Release\lua.exe test.lua
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end
local function at(x, y, z) return {x = x, y = y, z = z or 0} end
local function fails(text, fn, ...)
  local ok, err = pcall(fn, ...)
  return not ok and tostring(err):find(text, 1, true) ~= nil
end
local function refused(why, got, reason) return not got and reason == why end

local npc, nav, vh, events, fighting
local GO, WALK, CLEAR = "TASK::TASK_GO_TO_ENTITY", "TASK::TASK_GO_TO_COORD_ANY_MEANS", "TASK::CLEAR_PED_TASKS"
local STAND, COMBAT, WANDER = "TASK::TASK_STAND_STILL", "TASK::TASK_COMBAT_PED", "TASK::TASK_WANDER_STANDARD"
local GROUP = "PED::SET_PED_RELATIONSHIP_GROUP_HASH"
local function calls(name) return #fake.called(name) end
local function last(name) local c = fake.called(name) return c[#c].args end
local function event(name) return function(who, reason) events[#events + 1] = name .. " " .. who.name .. " " .. tostring(reason) end end
local function heard() local s = table.concat(events, ", ") events = {} return s end
local function play(ms, paused)
  for _ = 1, ms // 50 do
    if not paused then fake.game_time = fake.game_time + 50 end
    fake.frame()
  end
end
local function natives()
  fighting = {}
  fake.natives["PED::IS_PED_IN_COMBAT"] = function(ped) return fighting[ped] or false end
  fake.natives["PED::GET_PED_RELATIONSHIP_GROUP_HASH"] = function(ped) return ped == fake.player and 111 or 222 end
end
local function fresh()
  fake.reset()
  fake.frame_ms = 50
  events = {}
  natives()
  fake.load("test-lib")
  vh = fake.mod_vh
  npc, nav = vh.exports.npc, vh.exports.nav
  fake.models[1] = {name = "someone", kind = "ped"}
  fake.models[2] = {name = "van", kind = "vehicle"}
end
local function spawn(name, pos, more)
  local o = {name = name, on_death = event("death"), on_arrive = event("arrive"), on_give_up = event("give up"), on_near = event("near")}
  for k, v in pairs(more or {}) do o[k] = v end
  return assert(npc.spawn("someone", pos, o))
end

-- spawn
fresh()
check("a model name and a place are checked", fails("npc.spawn: model must be", npc.spawn, nil, at(0, 0))
      and fails("npc.spawn: pos must be {x, y, z}", npc.spawn, "someone", {1, 2, 3}))
check("options are checked", fails("npc.spawn: there is no option colour", npc.spawn, "someone", at(0, 0), {colour = 1})
      and fails("npc.spawn: name must be a string", npc.spawn, "someone", at(0, 0), {name = 1})
      and fails("npc.spawn: side must be", npc.spawn, "someone", at(0, 0), {side = "foe"})
      and fails("npc.spawn: near must be a number above 0", npc.spawn, "someone", at(0, 0), {near = 0})
      and fails("npc.spawn: weapon must be", npc.spawn, "someone", at(0, 0), {weapon = true}))
check("an unknown model gives nil and why", refused("no such model", npc.spawn("nobody", at(0, 0))))
check("a model that is no ped gives nil and why", refused("the model is no ped", npc.spawn("van", at(0, 0))))
fake.refuse[1] = true
check("a model the game refuses gives nil and why", refused("the game refused the model", npc.spawn("someone", at(0, 0))))
fake.refuse[1] = nil
check("no timer runs with no characters", #fake.timers == 0)
local a = spawn("A", at(50, 0), {side = "friend", weapon = 7})
check("a character has its ped, name, place and side", a.ped and a.name == "A" and a:alive() and a:pos().x == 50 and a:side() == "friend"
      and a:order() == "none")
check("a friend gets the player's group", last(GROUP)[1] == a.ped and last(GROUP)[2] == 111)
check("the weapon is given", #fake.weapons == 1 and fake.weapons[1].ped == a.ped and fake.weapons[1].key == 7)
a:side("enemy")
check("an enemy gets its own group back", last(GROUP)[2] == 222 and a:side() == "enemy")
check("a wrong side is an error", fails("side: it must be", a.side, a, "foe"))
local b = assert(npc.spawn(1, at(60, 0)))
check("a model key works, and the defaults", b.name == "npc" and b:side() == "neutral" and b.ped ~= a.ped)
check("one timer for all", #fake.timers == 1)
check("remove deletes the ped once", b:remove() and b.ped.deleted and not b:remove() and not b:alive() and b:pos() == nil)
check("an order to a removed one is refused", refused("no such ped", b:stay()) and refused("no such ped", b:go(at(0, 0)))
      and refused("no such ped", b:leave()))
a:remove()
check("the timer goes with the last one, with no event", #fake.timers == 0 and heard() == "")

-- stay and go
fresh()
a = spawn("A", at(50, 0))
check("stay", a:stay() and a:order() == "stay" and last(STAND)[1] == a.ped)
check("go checks its arguments", fails("go: pos must be", a.go, a, nil) and fails("go: use on_arrive", a.go, a, at(0, 0), {on_end = print})
      and fails("there is no option colour", a.go, a, at(0, 0), {colour = 1}))
check("go", a:go(at(80, 0), {run = true}) and a:order() == "go" and calls(WALK) == 1)
play(1000)
check("no event on the way", heard() == "")
a.ped.pos = at(79, 0)
play(1000)
check("it arrives once and stays", heard() == "arrive A nil" and a:order() == "stay" and last(STAND)[1] == a.ped)
a:go(at(20, 0))
play(30000)
check("it gives up and stays", heard() == "give up A stuck" and a:order() == "stay")
a:go(at(20, 0))
a:go(at(10, 0))
a:stay()
a.ped.pos = at(10, 0)
play(1000)
check("a new order ends the old one with no event", heard() == "" and a:order() == "stay")
a.on_arrive = function(who) who:go(at(40, 0)) end
a:go(at(10, 0))
play(1000)
check("on_arrive can give the next order", a:order() == "go")
nav.walk(a.ped, at(0, 0))
check("a trip the mod gives the ped ends the order", a:order() == "none")

-- follow
fresh()
fake.player.pos = at(0, 0)
a = spawn("A", at(30, 0))
check("follow checks its target", refused("no such target", a:follow(nil)) and refused("no such target", a:follow(a))
      and fails("follow: target must be", a.follow, a, "someone") and fails("follow: target must be", a.follow, a, {}))
check("a refused order leaves the old one", a:stay() and not a:follow(nil) and a:order() == "stay")
check("follow the player from far away", a:follow("player") and calls(GO) == 1 and last(GO)[2] == fake.player)
play(3000)
check("the task is given once", calls(GO) == 1)
play(3000)
check("and again when it is still behind", calls(GO) == 2)
local stands = calls(STAND)
a.ped.pos = at(3, 0)
play(1000)
check("it stops beside the target", calls(STAND) == stands + 1 and heard() == "near A nil")
a.ped.pos = at(6, 0)
play(1000)
check("it stands between 4 and 8 m", calls(GO) == 2 and calls(STAND) == stands + 1)
fake.player.pos = at(20, 0)
play(500)
check("it comes along when the target goes", calls(GO) == 3)
fake.player.pos = at(6, 0)
play(500)
check("on_near comes again after the player was away", heard() == "near A nil")
fake.player.pos = at(60, 0)
fighting[a.ped] = true
play(6000)
check("it finishes a fight first", calls(GO) == 3)
fighting[a.ped] = nil
local other = fake.vehicle(5, at(100, 0))
check("follow an entity", a:follow(other) and last(GO)[2] == other)
other.deleted = true
play(500)
check("it stays when the target is gone", a:order() == "stay")

-- pause
local before = calls(GO)
a:follow("player")
play(20000, true)
check("nothing happens while the game is paused", calls(GO) == before + 1)

-- fight and guard
fresh()
fake.player.pos = at(500, 0)
a = spawn("A", at(0, 0), {side = "friend"})
b = spawn("B", at(10, 0))
check("fight checks its target", refused("no such target", a:fight(nil)) and refused("no such target", a:fight(a))
      and refused("no such target", a:fight(fake.vehicle(5, at(1, 1)))))
check("fight", a:fight(b) and a:order() == "fight" and last(COMBAT)[1] == a.ped and last(COMBAT)[2] == b.ped)
play(14000)
check("it has 15 s to start", calls(COMBAT) == 1)
play(2000)
check("then the task is given again", calls(COMBAT) == 2)
fighting[a.ped] = true
play(40000)
check("not while it fights", calls(COMBAT) == 2)
b.ped.dead = true
play(500)
check("the target's death is heard and the fighter stays", heard() == "death B dead" and a:order() == "stay" and not b:alive())
play(5000)
check("a death comes once and the ped stays", heard() == "" and not b.ped.deleted)
check("an order to a dead one is refused", refused("the ped is dead", b:follow("player")))
check("a dead one can be removed", b:remove() and b.ped.deleted)

fighting = {}
b = spawn("B", at(10, 0))
check("guard checks its arguments", fails("guard: pos must be", a.guard, a) and fails("guard: radius must be", a.guard, a, at(0, 0), -1))
check("guard", a:guard(at(0, 0)) and a:order() == "guard" and last(STAND)[1] == a.ped)
play(3000)
check("a friend's guard leaves a neutral one alone", calls(COMBAT) == 2)
b:side("enemy")
play(500)
check("and fights an enemy near its post", calls(COMBAT) == 3 and last(COMBAT)[2] == b.ped)
b.ped.pos = at(20, 0)
play(500)
stands = calls(STAND)
b.ped.pos = at(40, 0)
a.ped.pos = at(18, 0)
local walks = calls(WALK)
play(500)
check("it lets go at 1.5 times the radius and walks back", calls(STAND) == stands + 1 and calls(WALK) == walks + 1 and a:order() == "guard")
a.ped.pos = at(1, 0)
play(1000)
check("it stands at its post again, with no event", calls(STAND) == stands + 2 and heard() == "" and a:order() == "guard")
a.ped.pos = at(60, 0)
walks = calls(WALK)
play(19500)
local tries = calls(WALK) - walks
play(5000)
check("a guard that can't get back rests", tries == 3 and calls(WALK) == walks + 3)
play(8000)
check("and tries again", calls(WALK) == walks + 4 and heard() == "")
a:remove()
b:guard(at(40, 0), 10)
fake.player.pos = at(35, 0)
play(500)
check("an enemy's guard fights the player", last(COMBAT)[1] == b.ped and last(COMBAT)[2] == fake.player)
local neutral = spawn("N", at(41, 0))
neutral:guard(at(40, 0))
local fights = calls(COMBAT)
play(1000)
check("a neutral guard fights no one", calls(COMBAT) == fights)

-- a guard's post, and sides that change in a fight
fresh()
fake.player.pos = at(500, 0)
a = spawn("A", at(0, 0), {side = "friend"})
a:guard(at(0, 0, 4))
play(10000)
check("a post 4 m above the ground is reached", calls(WALK) <= 1 and calls(STAND) <= 2 and a:order() == "guard")
walks = calls(WALK)
a:guard(at(0, 0, 12))
play(1000)
check("one 12 m above it is not", calls(WALK) > walks)
a:remove()
b = spawn("B", at(0, 0), {side = "enemy"})
b:guard(at(0, 0))
fake.player.pos = at(5, 0)
play(1000)
check("the guard is on the player", last(COMBAT)[1] == b.ped and last(COMBAT)[2] == fake.player)
b:side("friend")
fights, stands = calls(COMBAT), calls(STAND)
play(20000)
check("a guard that changes sides lets the player go", calls(COMBAT) == fights and calls(STAND) == stands + 1 and b:order() == "guard")
a = spawn("A", at(5, 0), {side = "enemy"})
play(1000)
check("the guard is on the enemy", calls(COMBAT) == fights + 1 and last(COMBAT)[2] == a.ped)
a:side("neutral")
fights, stands = calls(COMBAT), calls(STAND)
play(20000)
check("a guard lets one go that becomes neutral", calls(COMBAT) == fights and calls(STAND) == stands + 1)
a:side("enemy")
play(1000)
check("and is on it again as an enemy", calls(COMBAT) == fights + 1)
a:leave()
fights = calls(COMBAT)
play(20000)
check("a guard lets one go that leaves", calls(COMBAT) == fights)

-- radius counts on the ground, with 10 m up or down
fresh()
fake.player.pos = at(500, 0)
a = spawn("A", at(0, 0), {side = "friend"})
a:guard(at(0, 0, 6), 5)
b = spawn("B", at(1, 0), {side = "enemy"})
play(1000)
check("a guard under its post fights the enemy beside it", calls(COMBAT) == 1 and last(COMBAT)[1] == a.ped and last(COMBAT)[2] == b.ped)
b.ped.pos = at(7, 0)
fights, stands = calls(COMBAT), calls(STAND)
play(1000)
check("and is still on it at 1.4 times the radius", fights == 1 and calls(STAND) == stands)
b.ped.pos = at(8, 0)
play(1000)
check("and lets go at 1.6 times", fights == 1 and calls(STAND) == stands + 1)
b.ped.pos = at(1, 0, 17)
fights = calls(COMBAT)
play(20000)
check("one 11 m above the post is left alone", calls(COMBAT) == fights)
b.ped.pos = at(1, 0, 15)
play(1000)
fights, stands = calls(COMBAT), calls(STAND)
b.ped.pos = at(1, 0, 20)
play(1000)
check("one it fights may go 14 m above the post", calls(STAND) == stands)
b.ped.pos = at(1, 0, 22)
play(1000)
check("and is let go at 16 m", calls(COMBAT) == fights and calls(STAND) == stands + 1)

-- the ped has a trip of the mod's own, and its on_end gives an order
fresh()
a = spawn("A", at(0, 0))
nav.walk(a.ped, at(90, 0), {on_end = function() a:stay() end})
check("go counts over an order that the end of an older trip gave", a:go(at(50, 0)) and a:order() == "go")
a:guard(at(0, 0))
nav.walk(a.ped, at(90, 0), {on_end = function() a:stay() end})
a.ped.pos = at(30, 0)
play(500)
check("so does a guard's walk back to its post", a:order() == "guard" and last(WALK)[2].x == 0)

-- a wrong option to go
fresh()
a = spawn("A", at(0, 0))
a:follow("player")
check("go with no place, or with its own on_end, is an error and the old order goes on", fails("go: pos must be", a.go, a, nil)
      and fails("go: use on_arrive", a.go, a, at(50, 0), {on_end = print}) and a:order() == "follow")
check("go with a wrong option is an error, and the order is none", fails("there is no option colour", a.go, a, at(50, 0), {colour = 1})
      and a:order() == "none")
play(1000)
check("and it takes orders after that", a:go(at(50, 0)) and a:order() == "go")

-- every callback may remove, spawn, clear and give orders
local CAUSE = {
  on_death = function(who) who.ped.dead = true end,
  on_arrive = function(who) who:go(at(20, 0)) who.ped.pos = at(20, 0) end,
  on_give_up = function(who) who:go(at(20, 0)) end,
  on_near = function(who) fake.player.pos = at(2, 0) end,
}
local DEED = {
  remove = function(who) who:remove() end,
  spawn = function(_, name) assert(npc.spawn("someone", at(90, 0), {name = name})):follow("player") end,
  clear = function(_, _, group) group:clear() end,
  order = function(who, _, group)
    for _, one in ipairs(group:members()) do one:stay() end
    who:follow("player")
  end,
}
for _, on in ipairs({"on_death", "on_arrive", "on_give_up", "on_near"}) do
  for _, deed in ipairs({"remove", "spawn", "clear", "order"}) do
    fresh()
    fake.player.pos = at(500, 0)
    local times, other, group = 0, spawn("other", at(60, 0)), nil
    other:go(at(400, 0))
    local one = spawn("one", at(0, 0), {[on] = function(who)
      times = times + 1
      DEED[deed](who, "new", group)
    end})
    group = npc.group({one, other})
    CAUSE[on](one)
    play(25000)
    local right = times == 1
    if deed == "remove" then right = right and one.ped.deleted and not other.ped.deleted
    elseif deed == "spawn" then right = right and #fake.spawned == 3
    elseif deed == "clear" then right = right and one.ped.deleted and other.ped.deleted
    else right = right and other:order() == "stay" and one:order() == (on == "on_death" and "none" or "follow") end
    fake.reload()
    local left = 0
    for _, ped in ipairs(fake.spawned) do left = left + (ped.deleted and 0 or 1) end
    check(on .. " may " .. deed .. ": it comes once and a reload leaves no ped", right and left == 0)
  end
end

-- leave, gone
fresh()
fake.player.pos = at(0, 0)
a = spawn("A", at(10, 0))
check("leave", a:leave() and a:order() == "leave" and last(WANDER)[1] == a.ped)
play(1000)
check("it is still there near the player", not a.ped.deleted)
a.ped.pos = at(70, 0)
play(500)
check("it is deleted far away with no death", a.ped.deleted and heard() == "" and #fake.timers == 0)
a = spawn("A", at(10, 0))
a.ped.deleted = true
play(500)
check("a ped the game took is gone", heard() == "death A gone" and #fake.timers == 0 and a:pos() == nil)

-- a callback that removes others in the same check
a, b = spawn("A", at(100, 0)), spawn("B", at(110, 0))
a.on_death = function() b:remove() end
a.ped.dead, b.ped.dead = true, true
play(500)
check("a callback can remove another character", heard() == "" and b.ped.deleted)

-- groups
fresh()
a, b = spawn("A", at(0, 0)), spawn("B", at(5, 0))
local c = spawn("C", at(9, 0))
check("a group takes characters only", fails("npc.group: it takes a list", npc.group, {1}) and fails("npc.group: it takes a list", npc.group, a))
local group = npc.group({a, nil, b, c})
check("a failed spawn in the list is skipped", #group:members() == 3 and group:alive() == 3)
check("an order to all", group:follow("player") == 3 and b:order() == "follow" and group:stay() == 3)
walks = calls(WALK)
check("go to one place", group:go(at(100, 100)) == 3 and calls(WALK) == walks + 3)
local spots = {}
for i = 1, 3 do spots[i] = fake.called(WALK)[walks + i].args[2] end
local function apart(p, q) return math.sqrt((p.x - q.x) ^ 2 + (p.y - q.y) ^ 2) end
check("the first at the place, the others beside it", apart(spots[1], at(100, 100)) < 0.01 and math.abs(apart(spots[2], spots[1]) - 2) < 0.01
      and math.abs(apart(spots[3], spots[1]) - 2) < 0.01 and apart(spots[2], spots[3]) > 1.9)
check("a side for all", not pcall(group.side, group, "foe") and (group:side("enemy") or true) and c:side() == "enemy")
b.ped.dead = true
check("the dead don't count", group:alive() == 2 and group:guard(at(0, 0), 10) == 2 and a:order() == "guard")
group:clear()
check("clear removes them all, the dead too", a.ped.deleted and b.ped.deleted and c.ped.deleted and #group:members() == 0 and #fake.timers == 0)
check("an empty group", group:stay() == 0 and group:go(at(0, 0)) == 0 and npc.group({}):alive() == 0)

-- reload
fresh()
a, b = spawn("A", at(0, 0)), spawn("B", at(5, 0))
a:go(at(50, 0))
b.ped.dead = true
fake.reload()
check("a reload removes everyone with no event", a.ped.deleted and b.ped.deleted and heard() == "")
check("nothing can be made or ordered while it closes", refused("the mod is closing", npc.spawn("someone", at(0, 0))) and refused("the mod is closing", a:stay()))

-- the example
fake.reset()
fake.frame_ms = 50
natives()
fake.models[1] = {name = "a_m_y_aa_tourist_casual_mixed_mid_00", kind = "ped"}
fake.models[2] = {name = "s_m_x_aa_privatesecurityhighend_00", kind = "ped"}
fake.player.pos = at(0, 0)
fake.load("mod")
local function press() fake.press("F15") fake.frame(20) end
local function peds()
  local t = {}
  for _, e in ipairs(fake.spawned) do if not e.deleted then t[#t + 1] = e end end
  return t
end
press()
local all = peds()
check("lookout: three peds, all armed", #all == 3 and #fake.weapons == 3)
play(1000)
check("lookout: they leave you alone from 30 m", calls(COMBAT) == 0)
fake.player.pos = at(0, 18)
play(1000)
check("lookout: near them the fight starts", fake.noted("Lookout 1 is close") and calls(COMBAT) >= 3)
all[1].dead = true
play(500)
check("lookout: your friend goes for the second one", last(COMBAT)[1] == all[3] and last(COMBAT)[2] == all[2])
all[2].dead = true
all[3].pos = at(0, 40)
play(1000)
check("lookout: your friend comes back when both are down", fake.noted("Lookout 1 is down") and fake.noted("Lookout 2 is down")
      and last(GO)[1] == all[3])
press()
check("lookout: F15 again removes them", #peds() == 0)
press()
fake.reload()
check("lookout: a reload removes them", #peds() == 0)

print(string.format("%s: %d passed, %d failed", failed == 0 and "PASS" or "FAIL", passed, failed))
os.exit(failed == 0 and 0 or 1)
