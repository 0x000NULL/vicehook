-- Lookout: two armed enemies guard a spot 30 m ahead of you, and a friend comes with you and fights them.
local npc = require("npc")

local ENEMY, FRIEND, GUN = "a_m_y_aa_tourist_casual_mixed_mid_00", "s_m_x_aa_privatesecurityhighend_00", 0x29EB8AE0
local enemies, friend
local starting = false

local function ahead(metres)
  return vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", vh.native("PLAYER::PLAYER_PED_ID"), {x = 0, y = metres, z = 0})
end

local function clear()
  if enemies then enemies:clear() end
  if friend then friend:remove() end
  enemies, friend = nil, nil
end

-- The friend goes for an enemy as soon as you come within 20 m of one, and comes back to you when both are down.
local function seen(who)
  vh.notify(who.name .. " is close")
  if friend and friend:order() ~= "fight" then friend:fight(who) end
end
local function down(who, reason)
  vh.notify(who.name .. (reason == "dead" and " is down" or " is gone"))
  if not enemies or not friend then return end
  for _, enemy in ipairs(enemies:members()) do
    if enemy:alive() then return friend:fight(enemy) end
  end
  friend:follow("player")
end

local function start()
  local spot = ahead(30)
  local options = {side = "enemy", weapon = GUN, near = 20, on_near = seen, on_death = down}
  local made, why = {}, nil
  for i, name in ipairs({"Lookout 1", "Lookout 2"}) do
    options.name = name
    made[i], why = npc.spawn(ENEMY, {x = spot.x + i * 2, y = spot.y, z = spot.z}, options)
  end
  enemies = npc.group(made)
  if enemies:alive() == 0 then return vh.notify("No lookouts: " .. why) end
  friend, why = npc.spawn(FRIEND, ahead(-2), {name = "Your friend", side = "friend", weapon = GUN, on_death = down})
  enemies:guard(spot, 15)
  if friend then friend:follow("player") else vh.notify("You are on your own: " .. why) end
end

local function toggle()
  if starting then return end  -- a spawn takes a few frames
  if enemies then return clear() end
  starting = true
  start()
  if enemies:alive() == 0 then clear() end
  starting = false
end

vh.page(vh.mod.name):action("Start or stop the lookouts", toggle)
vh.hotkey("F15", toggle)

vh.on_frame(function()
  if enemies and not starting then vh.draw.text(enemies:alive() .. " lookouts left", 0.02, 0.33, 0.028, 0xFFFFFFFF) end
end)
-- The library removes everyone when the mod reloads or closes.
