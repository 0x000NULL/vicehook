-- ViceHookTest's "luakept" part (tests/vhtest.cpp) writes stage.lua beside this file, and the host reloads the mod each
-- time. With no stage.lua the mod sets nothing. With one it sets eight things, says as "vhkept.ran" what each call
-- answered, and then, when the stage says so, fails: a save whose main.lua is fine to read but breaks when it runs.
local found, s = pcall(require, "stage")
if not found then
  vh.emit("vhkept.ran", "stage 0: " .. tostring(s))
  return
end
local ped = vh.native("PLAYER::PLAYER_PED_ID")
local said = {}
local function set(name, ok, why)
  said[#said + 1] = name .. " " .. tostring(ok) .. (why and " (" .. tostring(why) .. ")" or "")
end
set("label", vh.text_label(0x2226FB22, "KEPT " .. s.stage))
set("stat", vh.weapon_stat_set(0x298D4E30, "accuracy_spread", s.stat))
set("wheel", vh.wheel_item_add(0x29E48687))
set("view", vh.camera_view_mode_set(2))
set("bone", vh.bone_rotation(ped, 0xD1AB, 0, 0, s.bone_z))
set("item", vh.item_info_add(s.item, s.like))
set("price", vh.item_price_add(s.item, s.like))
set("shop", vh.shop_item_add(0x15812A9B, 0xF591E1D5, 0x11A918CA))
vh.emit("vhkept.ran", "stage " .. s.stage .. ": " .. table.concat(said, ", "))
if s.fail then error("vh-kept: this save fails after its sets, as the part asks") end
