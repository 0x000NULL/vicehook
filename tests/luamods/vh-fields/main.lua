-- ViceHookTest's "fields" part (tests/vhtest.cpp) starts this mod with a "vhfields.start" event. It reads and writes
-- the game fields of B25 from Lua, in the game, and reports each check as a "vhfields.check" event: "1" or "0", a
-- tab, what, a tab, detail.
local function report(what, ok, detail)
  vh.emit("vhfields.check", (ok and "1" or "0") .. "\t" .. what .. "\t" .. tostring(detail or ""))
end

vh.on("vhfields.start", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local ok, what = vh.game_field_info("ped.knock_off_vehicle")
  report("B25 lua: vh.game_field_info confirms ped.knock_off_vehicle", ok, what)
  local was = vh.game_field(me, "ped.knock_off_vehicle")
  vh.native("PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE", me, 1)
  local one = vh.game_field(me, "ped.knock_off_vehicle")
  local set = vh.game_field_set(me, "ped.knock_off_vehicle", 2)
  local two = vh.game_field(me, "ped.knock_off_vehicle")
  vh.game_field_set(me, "ped.knock_off_vehicle", was or 0)
  report("B25 lua: vh.game_field reads what the native set, and vh.game_field_set writes it",
    one == 1 and set and two == 2,
    string.format("was %s, after the native's 1: %s, set 2 %s, then %s", tostring(was), tostring(one), tostring(set), tostring(two)))

  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 8, z = 0})
  local car = vh.spawn_vehicle(0x4892BE1F9E76DE37, at, 0)  -- banshee
  if not car then return report("B25 lua: a car to read", false, "vh.spawn_vehicle gave nil") end
  vh.native("VEHICLE::MODIFY_VEHICLE_TOP_SPEED", car, 20.0)
  local a = vh.game_field(car, "vehicle.top_speed_modifier")
  local wrote = vh.game_field_set(car, "vehicle.top_speed_modifier", 35.5)
  local b = vh.game_field(car, "vehicle.top_speed_modifier")
  local n, why = vh.game_field(car, "ped.knock_off_vehicle")
  report("B25 lua: a car's top speed modifier reads the native's 20 and takes 35.5; a ped field on a car is nil",
    a == 20 and wrote and b == 35.5 and n == nil,
    string.format("%s, set %s, %s; the ped field: %s (%s)", tostring(a), tostring(wrote), tostring(b), tostring(n), tostring(why)))
  vh.emit("vhfields.ready", "")
end)

-- B38: the weather fields belong to no entity, so the entity is nil
vh.on("vhfields.weather", function()
  local names = {"weather.snow_level", "weather.forced_type", "weather.frozen", "weather.change_type", "weather.override_type"}
  local conf, bad = 0, ""
  for _, n in ipairs(names) do
    local ok, what = vh.game_field_info(n)
    if ok then conf = conf + 1 else bad = bad .. n .. ": " .. tostring(what) .. "; " end
  end
  report("B38 lua: vh.game_field_info confirms the five weather fields", conf == 5, conf .. " of 5. " .. bad)
  local before = vh.game_field(nil, "weather.forced_type")
  vh.native("MISC::SET_WEATHER_TYPE", vh.joaat("am_clear"), 1, 1, 0, 0.0, 0, 0)
  local forced = vh.game_field(nil, "weather.forced_type")
  vh.native("MISC::_SET_WEATHER_TYPE_FROZEN", 1)
  local frozen = vh.game_field(nil, "weather.frozen")
  local wrote = vh.game_field_set(nil, "weather.frozen", 0)
  local thawed = vh.game_field(nil, "weather.frozen")
  local snow = vh.game_field(nil, "weather.snow_level")
  local wsnow = vh.game_field_set(nil, "weather.snow_level", 0.5)
  local snow2 = vh.game_field(nil, "weather.snow_level")
  vh.game_field_set(nil, "weather.snow_level", snow or -0.01)
  local wnone = vh.game_field_set(nil, "weather.forced_type", -1)
  local after = vh.game_field(nil, "weather.forced_type")
  report("B38 lua: vh.game_field with no entity reads what the weather natives set and takes writes",
    before ~= nil and forced ~= nil and forced >= 0 and frozen == 1 and wrote and thawed == 0 and wsnow and snow2 == 0.5 and wnone and after == -1,
    string.format("forced before %s, after am_clear %s, frozen %s then %s, snow %s then %s, forced after a write of -1 %s",
      tostring(before), tostring(forced), tostring(frozen), tostring(thawed), tostring(snow), tostring(snow2), tostring(after)))
  vh.emit("vhfields.wready", "")
end)

-- B38 batch 2: five more weather fields
vh.on("vhfields.weather2", function()
  local names = {"weather.stay_after_change", "weather.releasing", "weather.hold_until", "weather.scripted_type", "weather.day_offset"}
  local conf, bad = 0, ""
  for _, n in ipairs(names) do
    local ok, what = vh.game_field_info(n)
    if ok then conf = conf + 1 else bad = bad .. n .. ": " .. tostring(what) .. "; " end
  end
  report("B38 lua: vh.game_field_info confirms the five more weather fields", conf == 5, conf .. " of 5. " .. bad)
  local day = vh.game_field(nil, "weather.day_offset")
  local hold = vh.game_field(nil, "weather.hold_until")
  local stay = vh.game_field(nil, "weather.stay_after_change")
  local rel = vh.game_field(nil, "weather.releasing")
  local wd = vh.game_field_set(nil, "weather.day_offset", (day or 0) + 1)
  local day2 = vh.game_field(nil, "weather.day_offset")
  vh.game_field_set(nil, "weather.day_offset", day or 0)
  local wh = vh.game_field_set(nil, "weather.hold_until", 4321)
  local hold2 = vh.game_field(nil, "weather.hold_until")
  vh.game_field_set(nil, "weather.hold_until", hold or 0)
  local ws = vh.game_field_set(nil, "weather.stay_after_change", 0)
  local stay2 = vh.game_field(nil, "weather.stay_after_change")
  vh.game_field_set(nil, "weather.stay_after_change", stay or 0)
  report("B38 lua: vh.game_field reads the five more weather fields and takes writes with no entity",
    day ~= nil and hold ~= nil and stay ~= nil and rel ~= nil and wd and day2 == day + 1 and wh and hold2 == 4321 and ws and stay2 == 0,
    string.format("day offset %s then %s, hold %s then %s, stay %s then %s, releasing %s",
      tostring(day), tostring(day2), tostring(hold), tostring(hold2), tostring(stay), tostring(stay2), tostring(rel)))
  vh.emit("vhfields.w2ready", "")
end)

-- B38 batch 3: the time offset and the season fields
vh.on("vhfields.weather3", function()
  local names = {"weather.time_offset", "weather.season_count", "weather.season", "weather.season_part"}
  local conf, bad = 0, ""
  for _, n in ipairs(names) do
    local ok, what = vh.game_field_info(n)
    if ok then conf = conf + 1 else bad = bad .. n .. ": " .. tostring(what) .. "; " end
  end
  report("B38 lua: vh.game_field_info confirms the four more weather fields", conf == 4, conf .. " of 4. " .. bad)
  local off = vh.game_field(nil, "weather.time_offset")
  local count = vh.game_field(nil, "weather.season_count")
  local season = vh.game_field(nil, "weather.season")
  local part = vh.game_field(nil, "weather.season_part")
  local wo = vh.game_field_set(nil, "weather.time_offset", 0.5)
  local off2 = vh.game_field(nil, "weather.time_offset")
  vh.game_field_set(nil, "weather.time_offset", off or 0)
  local wp = vh.game_field_set(nil, "weather.season_part", 1)
  local part2 = vh.game_field(nil, "weather.season_part")
  vh.game_field_set(nil, "weather.season_part", part or 0)
  report("B38 lua: vh.game_field reads the four more weather fields and takes writes with no entity",
    off ~= nil and count == 4 and season ~= nil and part ~= nil and wo and off2 == 0.5 and wp and part2 == 1,
    string.format("time offset %s then %s, seasons %s, season %s, part %s then %s",
      tostring(off), tostring(off2), tostring(count), tostring(season), tostring(part), tostring(part2)))
  vh.emit("vhfields.w3ready", "")
end)

-- B38: the relationship fields
vh.on("vhfields.relationship", function()
  local names = {"relationship.value", "relationship.range_high", "relationship.range_low", "relationship.blocked"}
  local conf, bad = 0, ""
  for _, n in ipairs(names) do
    local ok, what = vh.game_field_info(n)
    if ok then conf = conf + 1 else bad = bad .. n .. ": " .. tostring(what) .. "; " end
  end
  report("B38 lua: vh.game_field_info confirms the four relationship fields", conf == 4, conf .. " of 4. " .. bad)
  local value = vh.game_field(nil, "relationship.value")
  local high = vh.game_field(nil, "relationship.range_high")
  local low = vh.game_field(nil, "relationship.range_low")
  local blocked = vh.game_field(nil, "relationship.blocked")
  local w = vh.game_field_set(nil, "relationship.value", 55)
  local value2 = vh.game_field(nil, "relationship.value")
  vh.game_field_set(nil, "relationship.value", value or 0)
  local value3 = vh.game_field(nil, "relationship.value")
  report("B38 lua: vh.game_field reads the relationship fields with no entity and takes a write",
    value ~= nil and high ~= nil and low ~= nil and blocked ~= nil and low <= high and high <= 100 and w and value2 == 55 and value3 == value,
    string.format("value %s, range %s to %s, blocked %s; written 55 read %s; put back %s",
      tostring(value), tostring(low), tostring(high), tostring(blocked), tostring(value2), tostring(value3)))
  vh.emit("vhfields.rready", "")
end)

-- B38: a ped's body controls
vh.on("vhfields.body", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local list, why = vh.ped_body(me)
  local ok = type(list) == "table" and #list > 0
  local first = ok and list[1] or {}
  local want = (first.value or 0) + 0.1
  local r1 = ok and vh.ped_body_set(me, first.id, want)
  local after = vh.ped_body(me)
  local got = ok and after and after[1] and after[1].value
  if ok then vh.ped_body_set(me, first.id, first.value) end
  local r2 = vh.ped_body_set(me, 0x13572468, 0)
  report("B38 lua: vh.ped_body lists the player's controls as {id, value}, vh.ped_body_set moves one and says false for a control the ped does not have",
    ok and first.id ~= nil and first.id ~= 0 and r1 == true and got ~= nil and math.abs(got - want) < 0.001 and r2 == false,
    string.format("%s controls (%s), first id %s value %s; set %s read %s; unknown id %s",
      tostring(list and #list), tostring(why), tostring(first.id), tostring(first.value), tostring(r1), tostring(got), tostring(r2)))
  vh.emit("vhfields.bready", "")
end)

-- B38: the weapon carry limits
vh.on("vhfields.carry", function()
  local names = {"inventory.weapon_carry_limit.long", "inventory.weapon_carry_limit.short", "inventory.weapon_carry_limit.third"}
  local conf, bad = 0, ""
  for _, n in ipairs(names) do
    local ok, what = vh.game_field_info(n)
    if ok then conf = conf + 1 else bad = bad .. n .. ": " .. tostring(what) .. "; " end
  end
  report("B38 lua: vh.game_field_info confirms the three weapon carry limits", conf == 3, conf .. " of 3. " .. bad)
  local long = vh.game_field(nil, names[1])
  local short = vh.game_field(nil, names[2])
  local third = vh.game_field(nil, names[3])
  local w = vh.game_field_set(nil, names[2], (short or 0) + 1)
  local short2 = vh.game_field(nil, names[2])
  local bad2 = vh.game_field_set(nil, names[2], 99)
  vh.game_field_set(nil, names[2], short or 0)
  local short3 = vh.game_field(nil, names[2])
  report("B38 lua: vh.game_field reads the carry limits with no entity, takes a write and refuses 99",
    long ~= nil and short ~= nil and third ~= nil and w and short2 == short + 1 and not bad2 and short3 == short,
    string.format("long guns %s, handguns %s, third %s; handguns written +1 read %s, 99 taken %s; put back %s",
      tostring(long), tostring(short), tostring(third), tostring(short2), tostring(bad2), tostring(short3)))
  vh.emit("vhfields.cready", "")
end)

-- B38: what a ped wears
vh.on("vhfields.worn", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local list, why = vh.ped_worn(me)
  local ok = type(list) == "table" and #list > 0
  local first = ok and list[1] or {}
  local r1 = vh.ped_worn_remove(me, 0xDEADBEEF)
  local r2 = vh.ped_worn_remove_categories(me, {0xDEADBEEF})
  local again = vh.ped_worn(me)
  report("B38 lua: vh.ped_worn lists the player's pieces as {item, category}, and the removals say false for what isn't worn",
    ok and first.item ~= nil and first.item ~= 0 and first.category ~= nil and first.category ~= 0 and r1 == false and r2 == false and #again == #list,
    string.format("%s pieces, first item %s category %s (%s); remove unknown item %s, unknown category %s; %s pieces after",
      tostring(list and #list), tostring(first.item), tostring(first.category), tostring(why), tostring(r1), tostring(r2), tostring(again and #again)))
  vh.emit("vhfields.wornready", "")
end)
