-- ViceHookTest's "near" part (tests/vhtest.cpp) sends "vhnear.start". For each kind the mod spawns three, 4, 8 and 12 m
-- from a point beside the player (40 m up for the cars, so nothing pushes them), in the order 8, 12, 4 m, and freezes
-- them. vh.nearby has to list them nearest first. Then it deletes the middle one, as the entity from the list, and lists again. It answers "vhnear.result".
local function there(e) return e ~= nil and vh.native("ENTITY::DOES_ENTITY_EXIST", e) == true end
local function metres(a, b) return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2 + (a.z - b.z) ^ 2) end
local function place(list, e)
  for i, other in ipairs(list or {}) do if other == e then return i end end
  return 0
end

local MODELS = {ped = 0x11CE72690BB236BC, vehicle = 0x4892BE1F9E76DE37, object = 0x8F8AD1211E7CA63B}
local SPAWN = {ped = vh.spawn_ped, vehicle = vh.spawn_vehicle, object = vh.spawn_object}

vh.on("vhnear.start", function()
  vh.after(0, function()
    local r = {}
    local me = vh.native("ENTITY::GET_ENTITY_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), true)
    local p = {x = me.x + 15, y = me.y, z = me.z + 3}
    for _, kind in ipairs({"ped", "vehicle", "object"}) do
      p.z = me.z + (kind == "vehicle" and 40 or 3)
      local spots = {{x = p.x + 4, y = p.y, z = p.z}, {x = p.x, y = p.y + 8, z = p.z}, {x = p.x, y = p.y - 12, z = p.z}}
      local e = {}
      for _, i in ipairs({2, 3, 1}) do
        e[i] = SPAWN[kind](MODELS[kind], spots[i], 0) or nil
        if e[i] then
          vh.native("ENTITY::FREEZE_ENTITY_POSITION", e[i], true)
          vh.native("ENTITY::SET_ENTITY_COORDS_NO_OFFSET", e[i], spots[i], false, false, false, 0.0)
        end
      end
      vh.wait(500)
      local ok = true
      for i = 1, 3 do ok = ok and there(e[i]) and metres(vh.native("ENTITY::GET_ENTITY_COORDS", e[i], true), spots[i]) <= 1 end
      r[kind .. "_there"] = ok
      if ok then
        local list, why = vh.nearby(kind, p, 20)
        local a, b, c = place(list, e[1]), place(list, e[2]), place(list, e[3])
        r[kind .. "_places"] = string.format("%d %d %d of %d %s", a, b, c, list and #list or -1, tostring(why))
        r[kind .. "_order"] = a > 0 and a < b and b < c
        local all = vh.world(kind)
        r[kind .. "_world"] = place(all, e[1]) > 0 and place(all, e[2]) > 0 and place(all, e[3]) > 0
        r[kind .. "_deleted"] = b > 0 and vh.delete_entity(list[b])
        for _ = 1, 50 do
          if not there(e[2]) then break end
          vh.wait(100)
        end
        list = vh.nearby(kind, p, 20)
        a, b, c = place(list, e[1]), place(list, e[2]), place(list, e[3])
        r[kind .. "_after"] = a > 0 and a < c and b == 0
      end
      for i = 1, 3 do vh.delete_entity(e[i]) end
      vh.wait(500)
    end
    r.errors = not pcall(vh.nearby, "ped", p, 0) and not pcall(vh.nearby, "pickup", p, 1) and not pcall(vh.world, "car")
    vh.emit("vhnear.result", r)
  end)
end)
