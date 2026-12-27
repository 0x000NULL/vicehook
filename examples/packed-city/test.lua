-- Offline tests, against the Lua template's stand-in game. Run from examples/packed-city/:
--   ..\..\build\Release\lua.exe test.lua
if not test then return assert(loadfile("../../template-lua/tools/test.lua"))("test.lua") end
local PED, WANDER, DRIVE = "PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME", "TASK::TASK_WANDER_STANDARD", "TASK::TASK_VEHICLE_DRIVE_WANDER"
local function run(s) for _ = 1, math.ceil(s * 1000 / fake.frame_ms) do fake.frame() end end
local function shows(text) for _, d in ipairs(fake.draws) do if d.text == text then return true end end return false end
local function pick(n) for _ = 1, n do fake.select("Packed City", "The city is") end end
local function own(kind) local n = 0 for _, e in ipairs(fake.entities) do if e.kind == kind and fake.entity_tags[e] == "packed-city" then n = n + 1 end end return n end
local function ped(model, x)
  local e = fake.vehicle(model, {x = x, y = 0, z = 0})
  e.kind = "ped"
  return e
end
local pavement
local function setup()
  pavement = true
  for key, m in pairs({[1] = "a_m_y_aa_tourist_casual_mixed_mid_00", [2] = "a_f_y_beach_00", [3] = "s_m_y_cop_00", [4] = "a_f_m_aa_nudist_nude_00"}) do
    fake.models[key] = {name = m, kind = "ped"}
  end
  for i, m in ipairs({"stanier", "primo", "asterope2", "emperor", "intruder", "blista2", "baller2", "granger", "bison", "minivan"}) do
    fake.models[100 + i] = {name = m, kind = "vehicle"}
  end
  local function put(at, out) out:set_f32(0, at.x) out:set_f32(4, at.y) out:set_f32(8, at.z) end
  fake.natives["PATHFIND::GET_SAFE_COORD_FOR_PED"] = function(at, _, out) if pavement then put(at, out) end return pavement end
  fake.natives["PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING"] = function(at, out, heading) put(at, out) heading:set_f32(0, 1.5) return true end
  fake.natives["PED::IS_PED_HUMAN"] = function() return true end
  fake.natives["PED::IS_PED_ON_FOOT"] = function() return true end
  fake.load("mod") fake.frame()
end

test("normal leaves the game alone", function() setup() run(2) eq(#fake.called(PED), 0) eq(#fake.spawned, 0) eq(#fake.draws, 0) end)
test("empty is set every frame and makes nobody", function()
  setup() pick(3) local n = #fake.called(PED) fake.frame(10) local c = fake.called(PED)
  eq(#c - n, 10) eq(c[#c].args[1], 0.0) eq(#fake.spawned, 0)
  pick(1) n = #fake.called(PED) fake.frame(10) eq(#fake.called(PED), n, "normal again")
end)
test("packed puts in 80 people who walk and 12 cars with drivers", function()
  setup() pick(2) run(30)
  eq(own("vehicle"), 12) eq(own("ped"), 80 + 12) eq(#fake.called(WANDER), 80) eq(#fake.called(DRIVE), 12) eq(#fake.called("PED::SET_PED_INTO_VEHICLE"), 12)
  eq(#fake.called(PED), 0, "the game's own number stays") run(5) eq(own("ped"), 92, "no more than that")
end)
test("busy has fewer, and going down takes them away", function()
  setup() pick(1) run(20) eq(own("vehicle"), 6) eq(own("ped"), 36) pick(1) run(20) eq(own("ped"), 92)
  fake.mod_vh.exports.start(3) eq(own("ped"), 0) run(20) eq(own("ped"), 36)
  fake.mod_vh.exports.stop() eq(#fake.entities, 0) run(5) eq(#fake.entities, 0) eq(#fake.draws, 0)
end)
test("they look like the people on the street, never police", function()
  setup() for i = 1, 4 do ped(i, i) end run(1) pick(2) run(20)
  local had = {} for _, e in ipairs(fake.spawned) do had[e.model] = true end
  ok(had[1] and had[2], "both") ok(not had[3], "police") ok(not had[4], "nude")
end)
test("nobody appears in front of you up close", function()
  setup() fake.to_screen = function() return 0.5, 0.5 end pick(2) run(30)
  for _, e in ipairs(fake.spawned) do ok(math.sqrt(e.pos.x ^ 2 + e.pos.y ^ 2) >= 25, "too close") end eq(own("ped"), 92)
end)
test("where there is no pavement they come beside somebody", function()
  setup() pavement = false ped(2, 30) pick(1) run(20) eq(own("ped"), 36)
end)
test("with nobody around and no pavement there are only cars", function() setup() pavement = false pick(1) run(20) eq(own("vehicle"), 6) eq(own("ped"), 6) end)
test("a full game is asked again once a second, not every frame", function()
  setup() local n = 0 for i = 1, 2 do fake.refuse[i] = true end fake.mod_vh.spawn_ped = function() n = n + 1 end
  pick(2) run(10) ok(n >= 5 and n <= 11, n .. " times") eq(own("vehicle"), 0, "no car without a driver")
end)
test("who is far away goes and somebody else comes", function()
  setup() pick(1) run(20) local e = fake.spawned[1] e.pos.x = 500 run(3) ok(e.deleted, "gone") eq(own("ped"), 36)
end)
test("the count leaves you out and anything far away", function()
  setup()
  for i = 1, 3 do fake.vehicle(101, {x = i * 5, y = 0, z = 0}) end
  fake.vehicle(101, {x = 900, y = 0, z = 0})
  fake.select("Packed City", "Show the count") fake.frame(60)
  ok(shows("3 vehicles"), "vehicles") ok(shows("0 people"), "people")
end)
test("another mod can start it, and a level that is not there is refused", function()
  setup() eq(fake.mod_vh.exports.start(9), false) eq(fake.mod_vh.exports.start(), true) run(1) ok(shows("Packed city")) ok(own("ped") > 0)
end)
local function made() return fake.mod_vh.exports.made() end
local function last_visible()
  local v = {}
  for _, c in ipairs(fake.called("ENTITY::SET_ENTITY_VISIBLE")) do v[c.args[1]] = c.args[2] end
  local on, off = 0, 0
  for _, b in pairs(v) do if b then on = on + 1 else off = off + 1 end end
  return on, off
end
test("prepared ones are out of sight and stand still until start shows them all at once", function()
  setup() local x = fake.mod_vh.exports
  eq(x.prepare(1), false) eq(x.prepare(9), false) eq(x.prepare(4), true) run(30)
  local n, all = made() eq(n, 92) eq(all, 92) eq(#fake.called(WANDER), 0) eq(#fake.called(DRIVE), 0) eq(#fake.draws, 0)
  local on, off = last_visible() eq(on, 0) eq(off, 104)
  for _, e in ipairs(fake.entities) do if e.kind == "vehicle" then ok(e.pos.z > 50, "over the road") end end
  eq(x.prepare(4), true, "again is fine") eq((made()), 92)
  local spawned = #fake.spawned eq(x.start(4), true) on, off = last_visible()
  eq(off, 0) eq(on, 104) eq(#fake.called(WANDER), 80) eq(#fake.called(DRIVE), 12)
  for _, e in ipairs(fake.entities) do ok(e.pos.z < 5, "back on the road") end
  fake.spawned[1].pos.x = 500 run(5) eq(#fake.spawned, spawned, "nobody new comes") ok(shows("Packed city"))
  x.stop() eq(#fake.entities, 0) x.start(4) run(30) eq(own("ped"), 92, "the normal way works again")
end)
test("a car that stands where a hidden one waits stays, and the hidden one goes", function()
  setup() local x = fake.mod_vh.exports x.prepare(3) run(20) eq(own("vehicle"), 6)
  local c for _, e in ipairs(fake.entities) do if e.kind == "vehicle" then c = e break end end
  local other = fake.vehicle(101, {x = c.pos.x, y = c.pos.y, z = 0})  -- on the spot: the other hidden ones are 8 m or more away
  x.start(3) ok(c.deleted, "the hidden one") ok(not other.deleted, "the other one") eq(own("vehicle"), 5) eq(own("ped"), 35)
end)
test("stopping while they are out of sight takes them all away", function()
  setup() local x = fake.mod_vh.exports x.prepare(4) run(3) ok(own("ped") > 0) x.stop() eq(#fake.entities, 0) run(3) eq(#fake.entities, 0)
end)
test("start before all are made shows who is there", function()
  setup() local x = fake.mod_vh.exports x.prepare(4) run(3) local n = #fake.spawned x.start(4) local on, off = last_visible()
  ok(on > 0) eq(off, 0) run(3) ok(#fake.spawned <= n + 2, "nobody new")
end)
test("empty takes away street people and drivers you don't see, and leaves the rest", function()
  setup()
  local mission, driver
  fake.natives["ENTITY::IS_ENTITY_A_MISSION_ENTITY"] = function(e) return e == mission end
  local walker, cop, seen_one = ped(1, 10), ped(3, 12), ped(2, 14) mission = ped(1, 16)
  local parked, car = fake.vehicle(101, {x = 20, y = 0, z = 0}), fake.vehicle(102, {x = 30, y = 0, z = 0}) driver = ped(2, 30)
  fake.natives["VEHICLE::GET_PED_IN_VEHICLE_SEAT"] = function(v, seat) if v == car and seat == -1 then return driver end end
  fake.natives["PED::IS_PED_ON_FOOT"] = function(e) return e ~= driver end
  fake.to_screen = function(p) if p.x == 14 then return 0.5, 0.5 end end
  pick(3) run(2)
  ok(walker.deleted, "walker") ok(car.deleted and driver.deleted, "car with a driver")
  ok(not cop.deleted and not seen_one.deleted and not mission.deleted and not parked.deleted, "the rest stays")
end)
test("reloading takes them all away", function() setup() pick(2) run(10) ok(own("ped") > 0) fake.reload() eq(#fake.entities, 0) end)
