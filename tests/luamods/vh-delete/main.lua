-- ViceHookTest's "luadelete" part (tests/vhtest.cpp) sends "vhdelete.start". The mod spawns a ped, a car and a cone, and a
-- second cone it leaves alone as the control. It deletes the first three with vh.delete_entity, waits 1.5 s and answers
-- "vhdelete.result" with what was there before and after. Then it deletes the control, so nothing is left behind, and
-- last asks to delete the player's own ped, which vh.delete_entity has to refuse.
local function there(e) return e ~= nil and vh.native("ENTITY::DOES_ENTITY_EXIST", e) == true end
local function ahead(x, y)
  return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), {x = x, y = y, z = 0})
end

vh.on("vhdelete.start", function()
  vh.after(0, function()
    local made = {
      ped = vh.spawn_ped(0x11CE72690BB236BC, ahead(-3, 5), 0) or nil,
      car = vh.spawn_vehicle(0x4892BE1F9E76DE37, ahead(0, 10), 0) or nil,
      prop = vh.spawn_object(0x8F8AD1211E7CA63B, ahead(3, 5)) or nil,
      control = vh.spawn_object(0x8F8AD1211E7CA63B, ahead(4, 5)) or nil,
    }
    vh.wait(1000)
    local r = {}
    for _, k in ipairs({"ped", "car", "prop", "control"}) do r[k .. "_before"] = there(made[k]) end
    for _, k in ipairs({"ped", "car", "prop"}) do r[k .. "_deleted"] = vh.delete_entity(made[k]) end
    vh.wait(1500)
    for _, k in ipairs({"ped", "car", "prop", "control"}) do r[k .. "_after"] = there(made[k]) end
    r.again = vh.delete_entity(made.car)
    vh.delete_entity(made.control)
    local me = vh.native("PLAYER::PLAYER_PED_ID")
    r.own_before = there(me)
    r.own_deleted = vh.delete_entity(me)
    vh.wait(500)
    r.own_after = there(me)
    vh.emit("vhdelete.result", r)
  end)
end)
