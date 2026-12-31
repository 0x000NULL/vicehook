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

  -- N72: banshee's key, and the key of prop_am_light_cone_01a, which has its top bit set and is negative in Lua
  local car_ok, cone_ok = vh.native("STREAMING::IS_MODEL_VALID", 0x4892BE1F9E76DE37), vh.native("STREAMING::IS_MODEL_VALID", 0x8F8AD1211E7CA63B)
  local half, wrong = vh.native("STREAMING::IS_MODEL_VALID", 0x9E76DE37), vh.native("STREAMING::IS_MODEL_VALID", 0x4892BE1F9E76DE38)
  report("N72 lua: IS_MODEL_VALID says true for a model's whole key, and false for half of it and for a wrong one",
    car_ok and cone_ok and not half and not wrong,
    string.format("banshee %s, cone %s, half %s, wrong %s", tostring(car_ok), tostring(cone_ok), tostring(half), tostring(wrong)))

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

  -- N72: REQUEST_MODEL gets a whole key too: a light cone, a barrel, a work light or a ped. The game has to load the model it asks for, and it wasn't loaded before.
  vh.after(0, function()
    local key
    for _, k in ipairs({0x8F8AD1211E7CA63B, 0xA547D832EDF2E103, 0xA89682D298317E30, 0x05FE32FB3876D61D}) do
      if not vh.native("STREAMING::HAS_MODEL_LOADED", k) then key = k break end
    end
    if not key then
      report("N72 lua: a model that isn't loaded yet, to ask for", false, "all of them were loaded: nothing was tested")
      return vh.emit("vhfields.ready", "")
    end
    vh.wait(1000)
    local early = vh.native("STREAMING::HAS_MODEL_LOADED", key)
    vh.native("STREAMING::REQUEST_MODEL", key, false)
    local t, loaded = vh.game_time(), false
    while not loaded and vh.game_time() - t < 10000 do
      vh.wait(0)
      loaded = vh.native("STREAMING::HAS_MODEL_LOADED", key)
    end
    report("N72 lua: REQUEST_MODEL loads a model by its whole key", not early and loaded,
      string.format("key %X, loaded a second before the call %s, after it %s, %d ms", key, tostring(early), tostring(loaded), vh.game_time() - t))
    vh.native("STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED", key)
    vh.emit("vhfields.ready", "")
  end)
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

-- B38: a car's wheels
vh.on("vhfields.wheels", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 8, z = 0})
  local car = vh.spawn_vehicle(0x4892BE1F9E76DE37, at, 0)  -- banshee
  if not car then report("B38 lua: a car to read", false, "vh.spawn_vehicle gave nil") vh.emit("vhfields.wheready", "") return end
  vh.after(1500, function()
    local w, why = vh.vehicle_wheels(car)
    local ok = w ~= nil and #w == 4
    local detail = {}
    for i, x in ipairs(w or {}) do
      ok = ok and x.radius > 0.1 and x.radius < 1.5 and x.load > 1000 and x.load < 10000
      detail[#detail + 1] = string.format("%.2f m %.0f N %.2f", x.radius, x.load, x.drive_share)
    end
    local ped, pwhy = vh.vehicle_wheels(me)
    report("B38 lua: vh.vehicle_wheels lists a banshee's four wheels with a radius and a load", ok, string.format("%s (%s); %s", tostring(w and #w), tostring(why), table.concat(detail, ", ")))
    report("B38 lua: vh.vehicle_wheels on a ped lists no wheel", ped == nil or #ped == 0, tostring(ped and #ped or pwhy))
    vh.emit("vhfields.wheready", "")
  end)
end)

-- B38: a car's pedals
vh.on("vhfields.pedal", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 8, z = 0})
  local car = vh.spawn_vehicle(0x4892BE1F9E76DE37, at, 0)  -- banshee
  if not car then report("B38 lua: a car to read", false, "vh.spawn_vehicle gave nil") vh.emit("vhfields.pready", "") return end
  vh.after(1000, function()
    local a, why = vh.vehicle_pedal(car, "gas", 0.5, 80)
    local b = vh.vehicle_pedal(car, "brake", 0.5)
    report("B38 lua: vh.vehicle_pedal is taken by the game for gas and brake on a spawned car", a == true and b == true, string.format("gas %s (%s), brake %s", tostring(a), tostring(why), tostring(b)))
    local e1 = pcall(vh.vehicle_pedal, car, "clutch", 0.5)
    local e2 = pcall(vh.vehicle_pedal, car, "gas", 1.5)
    local e3 = pcall(vh.vehicle_pedal, car, "gas", 0.5, 0)
    report("B38 lua: a bad pedal, value or time is an error", not e1 and not e2 and not e3, string.format("%s %s %s", tostring(e1), tostring(e2), tostring(e3)))
    vh.emit("vhfields.pready", "")
  end)
end)

-- B38: Jason's and Lucia's attribute ranks (read only)
vh.on("vhfields.physique", function()
  vh.after(0, function()
    local attrs = {0, 1, 14, 29, 30, 31}
    local names = {jason = vh.joaat("jason"), lucia = vh.joaat("lucia")}
    local byName = {}  -- the get native with the joaat of the character's name: what the docs say to use
    local recordHash = {jason = 0x072B3FF4, lucia = 0xD058819F}
    for _, who in ipairs({"jason", "lucia"}) do
      for _, kind in ipairs({"joaat of the name", "the record's character hash"}) do
        local hash = kind == "joaat of the name" and names[who] or recordHash[who]
        local okid, id = pcall(vh.native, 0x0CDE8ACB5D22736D, hash)
        local parts = {}
        for _, a in ipairs(attrs) do
          local ok1, byId = pcall(vh.native, 0x5BEA2E0B99571F5A, okid and id or 0, a)
          local ok2, byHash = pcall(vh.native, 0x5BEA2E0B99571F5A, hash, a)
          parts[#parts + 1] = string.format("%d: id %s hash %s", a, ok1 and tostring(byId) or "err", ok2 and tostring(byHash) or "err")
        end
        if kind == "joaat of the name" then
          byName[who] = {}
          for _, a in ipairs(attrs) do local ok, v = pcall(vh.native, 0x5BEA2E0B99571F5A, hash, a) byName[who][a] = ok and v or nil end
        end
        report("physique: " .. who .. ", " .. kind, true, string.format("hash %X, id %s; %s", hash, okid and tostring(id) or "err", table.concat(parts, "; ")))
        vh.wait(0)
      end
    end
    local me = vh.native("PLAYER::PLAYER_PED_ID")
    local live = {}
    for _, a in ipairs(attrs) do
      local ok, v = pcall(vh.native, "ATTRIBUTE::GET_ATTRIBUTE_RANK", me, a)
      live[#live + 1] = string.format("%d: %s", a, ok and tostring(v) or "err")
    end
    local okm, model = pcall(vh.native, "ENTITY::GET_ENTITY_MODEL", me)
    local function tier(v, set) for _, x in ipairs(set) do if v == x then return true end end return false end
    local weight, muscle = {40, 60, 80, 100}, {40, 60, 80, 90, 100}
    local j, l = byName.jason, byName.lucia
    local ok = j ~= nil and l ~= nil and tier(j[14], weight) and tier(l[14], weight) and tier(j[29], muscle) and tier(l[29], muscle) and (j[30] or 0) > 0 and (l[30] or 0) > 0 and (j[31] or 0) > 0 and (l[31] or 0) > 0
    local function same(a, b) for _, x in ipairs(attrs) do if a == nil or b == nil or a[x] ~= b[x] then return false end end return true end
    local mine = {}
    for i, a in ipairs(attrs) do local okv, v = pcall(vh.native, "ATTRIBUTE::GET_ATTRIBUTE_RANK", me, a) mine[a] = okv and v or nil end
    report("physique: the get native with joaat(name) gives each lead's weight (40, 60, 80 or 100), muscle (40 to 100) and a max health and max stamina above 0, and the player's own ped reads as Jason or Lucia", ok and (same(mine, j) or same(mine, l)),
      string.format("jason weight %s muscle %s max health %s max stamina %s; lucia weight %s muscle %s max health %s max stamina %s; the player's ped is %s", tostring(j and j[14]), tostring(j and j[29]), tostring(j and j[30]), tostring(j and j[31]),
        tostring(l and l[14]), tostring(l and l[29]), tostring(l and l[30]), tostring(l and l[31]), same(mine, j) and "Jason" or same(mine, l) and "Lucia" or "neither"))
    report("physique: the player's own ped (GET_ATTRIBUTE_RANK)", true, string.format("model %s; %s; joaat jason %X lucia %X", okm and string.format("%X", model) or "err", table.concat(live, "; "), names.jason, names.lucia))
    vh.emit("vhfields.sready", "")
  end)
end)

-- B54: an item the game knows (vh.item_info_add / has / remove)
vh.on("vhfields.iteminfo", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local worn = vh.ped_worn(me) or {}
  local clone
  for _, p in ipairs(worn) do
    if vh.item_info_has(p.item) then clone = p.item break end
  end
  report("item info: a worn item the game's table has to copy from", clone ~= nil, clone and string.format("%X", clone) or "none")
  if clone then
    local before = vh.item_info_has("vh_lua_item_b54")
    local made, why = vh.item_info_add("vh_lua_item_b54", clone)
    local found = vh.item_info_has("vh_lua_item_b54")
    local again = vh.item_info_add("vh_lua_item_b54", clone)
    local nosrc = vh.item_info_add("vh_lua_item_b54_b", 0x12345679)
    local foreign = vh.item_info_remove(clone)
    local gone = vh.item_info_remove("vh_lua_item_b54")
    local after = vh.item_info_has("vh_lua_item_b54")
    report("item info: vh.item_info_add makes an item the game's lookup finds, a repeat and a missing source are refused, only this mod's item can be removed", before == false and made == true and found == true and again == false and nosrc == false and foreign == false and gone == true and after == false,
      string.format("before %s, made %s (%s), found %s, again %s, no source %s, foreign remove %s, removed %s, after %s", tostring(before), tostring(made), tostring(why), tostring(found), tostring(again), tostring(nosrc), tostring(foreign), tostring(gone), tostring(after)))
    vh.item_info_add("vh_lua_item_b54_left", clone)  -- left for the mod to close
  end
  vh.emit("vhfields.iready", "")
end)

-- B38: a ped's ammo
vh.on("vhfields.ammo", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local list, why = vh.ped_ammo(me)
  local w = list and list[1]
  local sane = w ~= nil and w.weapon ~= 0 and w.magazine_size > 0 and w.rounds >= 0 and w.total >= w.rounds
  local to_rounds = w and (w.total > w.rounds and w.rounds or w.rounds - 1)
  local set = sane and vh.ped_ammo_set(me, w.weapon, to_rounds, w.total - 1)
  local mid = vh.ped_ammo(me)
  local read = false
  for _, a in ipairs(mid or {}) do if w and a.weapon == w.weapon then read = a.rounds == to_rounds and a.total == w.total - 1 end end
  local back = sane and vh.ped_ammo_set(me, w.weapon, w.rounds, w.total)
  local unknown = vh.ped_ammo_set(me, 0x12345678, 1, 2)
  local bad = pcall(vh.ped_ammo_set, me, w and w.weapon or 1, 5, 4)
  report("B38 lua: vh.ped_ammo lists the player's weapons, vh.ped_ammo_set changes one and puts it back, a weapon with no object is false and a total below the rounds is an error",
    sane and set == true and read and back == true and unknown == false and bad == false,
    string.format("%d weapons (%s); first %s: %s/%s/%s; set %s, read back %s, put back %s, unknown weapon %s, bad numbers an error %s", list and #list or -1, tostring(why), w and string.format("%X", w.weapon) or "nil",
      w and w.magazine_size or "nil", w and w.rounds or "nil", w and w.total or "nil", tostring(set), tostring(read), tostring(back), tostring(unknown), tostring(not bad)))
  vh.emit("vhfields.sready", "")
end)

-- B38: a ped's movement speed bands
local function locoCheck(names, ready)
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local vals, ok = {}, true
  for i, n in ipairs(names) do
    local v, why = vh.game_field(me, n)
    vals[i] = v
    ok = ok and v ~= nil and v >= 0 and v <= 30
  end
  local last = names[#names]
  local was = vals[#vals]
  local set = ok and vh.game_field_set(me, last, was + 0.5)
  local now = vh.game_field(me, last)
  vh.game_field_set(me, last, was or 0)
  local back = vh.game_field(me, last)
  report("B38 lua: ped.locomotion fields read speeds from 0 to 30 m/s through vh.game_field, one takes a write and is put back",
    ok and set == true and now ~= nil and math.abs(now - (was + 0.5)) < 1e-3 and back ~= nil and math.abs(back - was) < 1e-3,
    string.format("%s; set %s, read %s, back %s", table.concat((function() local t = {} for i, v in ipairs(vals) do t[i] = tostring(v) end return t end)(), ", "), tostring(set), tostring(now), tostring(back)))
  vh.emit("vhfields.lready", "")
end
vh.on("vhfields.loco", function() locoCheck({"ped.locomotion.low_0", "ped.locomotion.low_1", "ped.locomotion.low_2", "ped.locomotion.low_3", "ped.locomotion.high_3"}) end)
vh.on("vhfields.loco2", function() locoCheck({"ped.locomotion.high_0", "ped.locomotion.high_1", "ped.locomotion.high_2"}) end)

-- B38: a weapon type's aim numbers
vh.on("vhfields.wstats", function()
  local w = "weapon_assaultrifle"
  local rifle = 0x298D4E30
  local a, why = vh.weapon_stat(rifle, "accuracy_spread")
  local set = a and vh.weapon_stat_set(rifle, "accuracy_spread", a + 0.5)
  local b = vh.weapon_stat(rifle, "accuracy_spread")
  local unknown = vh.weapon_stat(0x12345678, "accuracy_spread")
  local cleared = vh.weapon_stat_clear(rifle, "accuracy_spread")
  local c = vh.weapon_stat(rifle, "accuracy_spread")
  local again = vh.weapon_stat_clear(rifle, "accuracy_spread")
  local bad = pcall(vh.weapon_stat_set, rifle, "accuracy_spread", 101)
  report("B38 lua: vh.weapon_stat reads a weapon's number, vh.weapon_stat_set changes it and the clear gives it back (once); a weapon the game hasn't is nil and a number over 100 is an error",
    a ~= nil and set == true and b ~= nil and math.abs(b - (a + 0.5)) < 0.001 and unknown == nil and cleared == true and c ~= nil and math.abs(c - a) < 0.001 and again == false and bad == false,
    string.format("spread %s (%s), set %s, read %s, unknown weapon %s, cleared %s then %s, a second clear %s, 101 an error %s", tostring(a), tostring(why), tostring(set), tostring(b), tostring(unknown), tostring(cleared), tostring(c), tostring(again), tostring(not bad)))
  vh.emit("vhfields.sready", "")
end)

-- B38: the on-foot camera's view (the C++ part has caught the component by now)
vh.on("vhfields.camview", function()
  local m, why = vh.camera_view_mode()
  local set = vh.camera_view_mode_set(2)
  local m2 = vh.camera_view_mode()
  local back = vh.camera_view_mode_set(-1)
  local bad = pcall(vh.camera_view_mode_set, 1)
  report("B38 lua: vh.camera_view_mode reads 0 or 2, vh.camera_view_mode_set asks for a view and gives it back, and a view that isn't one is an error",
    (m == 0 or m == 2) and set == true and (m2 == 0 or m2 == 2) and back == true and bad == false,
    string.format("view %s (%s); asked for 2: %s, then %s; given back %s; a view of 1 an error %s", tostring(m), tostring(why), tostring(set), tostring(m2), tostring(back), tostring(not bad)))
  vh.emit("vhfields.camready", "")
end)

-- B38: a bone's position and scale
vh.on("vhfields.bonexform", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local a = vh.bone_transform(me, "SKEL_L_FOREARM", 0.05, 0, 0, 1, 1, 1)
  local b = vh.bone_transform(me, 0x1234, 0, 0, 0, 1, 1, 1)
  local c = vh.bone_transform(me, "SKEL_L_FOREARM", 2, 0, 0, 1, 1, 1)
  local d = vh.bone_transform_clear(me, "SKEL_L_FOREARM")
  local e = vh.bone_transform_clear(me, "SKEL_L_FOREARM")
  report("B38 lua: vh.bone_transform sets a bone the ped has, refuses a bone it hasn't and an offset over 1 m, and its clear says false the second time",
    a == true and b == false and c == false and d == true and e == false,
    string.format("set %s, a bone the ped hasn't %s, 2 m %s; clear %s then %s", tostring(a), tostring(b), tostring(c), tostring(d), tostring(e)))
  vh.emit("vhfields.xready", "")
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

-- B38: the police heat fields (no live heat is made here: the part heatfields makes it; the fields read as 0 and take a write that changes nothing)
vh.on("vhfields.heat", function()
  local names = {"police.heat_tier", "police.known_look.appearance", "police.known_look.clothing", "police.known_look.vehicle"}
  local conf, bad = 0, ""
  for _, n in ipairs(names) do
    local ok, what = vh.game_field_info(n)
    if ok then conf = conf + 1 else bad = bad .. n .. ": " .. tostring(what) .. "; " end
  end
  report("B38 lua: vh.game_field_info confirms the four police heat fields", conf == 4, conf .. " of 4. " .. bad)
  local tier = vh.game_field(nil, "police.heat_tier")
  local look = vh.game_field(nil, "police.known_look.appearance")
  local w1 = vh.game_field_set(nil, "police.heat_tier", 0)
  local w2 = vh.game_field_set(nil, "police.known_look.appearance", 1)
  local bad3 = vh.game_field_set(nil, "police.heat_tier", 3)
  local bad7 = vh.game_field_set(nil, "police.heat_tier", 7)
  report("B38 lua: vh.game_field reads the heat fields with no entity, takes a write, and refuses a tier above 0",
    tier ~= nil and look ~= nil and tier >= 0 and tier <= 6 and (look == 0 or look == 1) and w1 and w2 and not bad3 and not bad7,
    string.format("tier %s, appearance %s, writes %s %s, tier 3 %s, tier 7 %s", tostring(tier), tostring(look), tostring(w1), tostring(w2), tostring(bad3), tostring(bad7)))
  vh.emit("vhfields.hready", "")
end)

-- B38: a vehicle's gearbox and engine, on a car made from Lua (the game fields have no native to compare with, so they are read
-- like a gearbox and an engine are)
local function gearCar()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 8, z = 0})
  return vh.spawn_vehicle(0x4892BE1F9E76DE37, at, 0)  -- banshee
end
vh.on("vhfields.gear", function()
  local names = {"vehicle.gearbox.gear_count", "vehicle.gearbox.current_gear", "vehicle.gearbox.target_gear",
    "vehicle.gearbox.first_forward_gear", "vehicle.gearbox.reverse_gear"}
  local conf, bad = 0, ""
  for _, n in ipairs(names) do
    local ok, what = vh.game_field_info(n)
    if ok then conf = conf + 1 else bad = bad .. n .. ": " .. tostring(what) .. "; " end
  end
  report("B38 lua: vh.game_field_info confirms the five gearbox fields", conf == 5, conf .. " of 5. " .. bad)
  local car = gearCar()
  if not car then report("B38 lua: a car to read", false, "vh.spawn_vehicle gave nil") return vh.emit("vhfields.gready", "") end
  local count, now, target, first, rev = vh.game_field(car, names[1]), vh.game_field(car, names[2]), vh.game_field(car, names[3]),
    vh.game_field(car, names[4]), vh.game_field(car, names[5])
  report("B38 lua: vh.game_field reads a car's gearbox like a gearbox (1 to 16 gears, first forward below the count, reverse -1 or below it)",
    count ~= nil and now ~= nil and target ~= nil and first ~= nil and rev ~= nil and count >= 1 and count <= 16 and first >= 0 and first < count
      and rev >= -1 and rev < first and now >= 0 and now < count,
    string.format("%s gears, in gear %s, target %s, first forward %s, reverse %s", tostring(count), tostring(now), tostring(target), tostring(first), tostring(rev)))
  vh.emit("vhfields.gready", "")
end)
vh.on("vhfields.gear2", function()
  local names = {"vehicle.gearbox.final_drive", "vehicle.gearbox.cvt", "vehicle.engine.speed", "vehicle.engine.idle_speed",
    "vehicle.engine.redline_speed"}
  local conf, bad = 0, ""
  for _, n in ipairs(names) do
    local ok, what = vh.game_field_info(n)
    if ok then conf = conf + 1 else bad = bad .. n .. ": " .. tostring(what) .. "; " end
  end
  report("B38 lua: vh.game_field_info confirms the five final drive and engine fields", conf == 5, conf .. " of 5. " .. bad)
  local car = gearCar()
  if not car then report("B38 lua: a car to read", false, "vh.spawn_vehicle gave nil") return vh.emit("vhfields.g2ready", "") end
  local fd, cvt, speed, idle, red = vh.game_field(car, names[1]), vh.game_field(car, names[2]), vh.game_field(car, names[3]),
    vh.game_field(car, names[4]), vh.game_field(car, names[5])
  local rpm = 60 / (2 * math.pi)
  report("B38 lua: vh.game_field reads a car's final drive and engine speeds (idle below redline, both engine speeds)",
    fd ~= nil and cvt ~= nil and speed ~= nil and idle ~= nil and red ~= nil and fd > 0.1 and fd < 50 and (cvt == 0 or cvt == 1)
      and idle * rpm >= 300 and idle * rpm <= 3000 and red * rpm >= 2000 and red * rpm <= 20000 and idle < red,
    string.format("final drive %s, cvt %s, engine %s rad/s, idle %s, redline %s", tostring(fd), tostring(cvt), tostring(speed), tostring(idle), tostring(red)))
  vh.emit("vhfields.g2ready", "")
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

-- B38: what a ped wears, with each piece's key
vh.on("vhfields.wornkey", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local plain = vh.ped_worn(me)
  local list, why = vh.ped_worn_keys(me)
  local ok = type(list) == "table" and #list > 0 and plain and #list == #plain
  local with, bad = 0, 0
  for i, p in ipairs(ok and list or {}) do
    if p.item ~= plain[i].item or p.category ~= plain[i].category then bad = bad + 1 end
    if p.key then
      with = with + 1
      if #p.key ~= 12 or string.unpack("<I4", p.key) ~= p.item or p.key:byte(12) ~= 0xFF then bad = bad + 1 end
    end
  end
  report("B38 lua: vh.ped_worn_keys lists the pieces of vh.ped_worn in order, most with a key (at least half), each a 12-byte string that starts with its item and ends in 0xFF",
    ok and bad == 0 and with * 2 >= #list, string.format("%s pieces (%s), %d with a key, %d bad", tostring(list and #list), tostring(why), with, bad))
  vh.emit("vhfields.wornkeyready", "")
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

-- B41: the phone's text messages. The digest (thread:messages:newest for each thread) goes back with the ready event,
-- for the phonetexts part to compare with what phoneThreads gives.
-- Each call scans the game's memory (about 0.2 s), so one thread a step: all 16 at once ran 2.7 s without a frame.
vh.on("vhfields.phone", function()
  local th, why = vh.phone.threads()
  local rows, agree, i = {}, 0, 0
  local function step()
    i = i + 1
    local t = th and th[i]
    if t then
      local m = vh.phone.messages(t.thread)
      if m and #m == t.messages and (m[#m] or 0) == t.newest then agree = agree + 1 end
      -- the read state too (2b-1): the thread's unread count and its newest message's flags, -1 for none
      local s = vh.phone.message_state(t.newest)
      rows[i] = string.format("%08X:%d:%08X:%d:%X", t.thread, t.messages, t.newest, t.unread or -1, (s and s.flags or -1) & 0xFFFFFFFF)
      return vh.after(0, step)
    end
    local none, noneWhy = vh.phone.messages(0x12345678)
    report("B41 lua: vh.phone.threads lists the threads, vh.phone.messages agrees with each, and a missing thread is nil and a reason",
      th ~= nil and #th > 0 and agree == #th and none == nil and noneWhy == "no such thread",
      string.format("%s threads (%s), %d agree; missing thread: %s %s", tostring(th and #th), tostring(why), agree, tostring(none), tostring(noneWhy)))
    vh.emit("vhfields.phready", table.concat(rows, ","))
  end
  vh.after(0, step)
end)

-- B41: the phone's SIMs (each with its threads) and contacts, as a digest for the phonetexts part to compare with the exports
vh.on("vhfields.sims", function()
  local rows = {}
  local s, why = vh.phone.sims()
  for _, x in ipairs(s or {}) do
    local ts = {}
    for k, v in ipairs(vh.phone.sim_threads(x.sim) or {}) do ts[k] = string.format("%08X", v) end
    rows[#rows + 1] = string.format("%08X:%08X:%08X:%s", x.sim, x.lead or 0, x.newest, table.concat(ts, "+"))
  end
  for _, c in ipairs(vh.phone.contacts() or {}) do
    local ss = {}
    for k, v in ipairs(c.sims) do ss[k] = string.format("%08X", v) end
    rows[#rows + 1] = string.format("%08X:%d:%s", c.contact, c.sim_count, table.concat(ss, "+"))
  end
  local none, noneWhy = vh.phone.sim_threads(0x12345678)
  report("B41 lua: vh.phone.sims and vh.phone.contacts list the SIMs and contacts, and a SIM that isn't there is nil and a reason",
    s ~= nil and #s > 0 and none == nil and noneWhy == "no such SIM",
    string.format("%s SIMs (%s); missing SIM: %s %s", tostring(s and #s), tostring(why), tostring(none), tostring(noneWhy)))
  vh.emit("vhfields.simsready", table.concat(rows, ","))
end)

-- B41: the home screen's reminders card, as a digest (source:title key:action key:kind) for the phonereminders part
vh.on("vhfields.reminders", function()
  local rows = {}
  for i, r in ipairs(vh.phone.reminders() or {}) do
    rows[i] = string.format("%08X:%08X:%08X:%s", r.source, r.title_key, r.action_key or 0, r.kind or "nil")
  end
  vh.emit("vhfields.remready", table.concat(rows, ","))
end)

-- W26: a plugin's item in the weapon wheel, the bat (0x29E48687), which the "wheel" part has taken out again first
vh.on("vhfields.wheel", function()
  local a, why = vh.wheel_item_add(0x29E48687)
  local h1 = vh.wheel_item_has(0x29E48687)
  report("W26 lua: vh.wheel_item_add puts the bat in the wheel", a == true and h1 == true, string.format("add %s (%s), has %s", tostring(a), tostring(why), tostring(h1)))
  local r = vh.wheel_item_remove(0x29E48687)
  local h2 = vh.wheel_item_has(0x29E48687)
  report("W26 lua: vh.wheel_item_remove takes it out", r == true and h2 == false, string.format("remove %s, has %s", tostring(r), tostring(h2)))
  vh.emit("vhfields.wready", "")
end)

-- The ped's blackboard, for the blackboard part: the same round trip from Lua.
vh.on("vhfields.blackboard", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local key = vh.joaat("vhtest_bb_lua")
  vh.native("PED::_SET_PED_BLACKBOARD_FLOAT", me, key, 2.5, -1)
  local got = vh.native("PED::GET_PED_BLACKBOARD_SCRIPT_FLOAT", me, key)
  vh.native("PED::_REMOVE_PED_BLACKBOARD_FLOAT", me, key)
  local after = vh.native("PED::GET_PED_BLACKBOARD_SCRIPT_FLOAT", me, key)
  report("blackboard lua: a float set from Lua reads back and is removed", got == 2.5 and after == 0, string.format("got %s, after %s", tostring(got), tostring(after)))
  vh.emit("vhfields.bbready", "")
end)

-- B12: a row of the mod's own on a Settings tab, for the settingstab part. "vhfields.setrow" adds a tab and a row; the ids go back
-- on "vhfields.setrow.ready" (tab, a tab, row, a tab, why). Each pick of the row says the row's id and the picks so far on
-- "vhfields.setrow.picked", from the mod's tick.
local setrow_picks = 0
vh.on("vhfields.setrow", function()
  local tab, why = vh.settings_tab_add("Lua tab")
  local row, rwhy
  if tab then
    row, rwhy = vh.settings_row_add(tab, "Lua row", function(id)
      setrow_picks = setrow_picks + 1
      vh.emit("vhfields.setrow.picked", id .. "\t" .. setrow_picks)
    end)
  end
  vh.emit("vhfields.setrow.ready", tostring(tab) .. "\t" .. tostring(row) .. "\t" .. tostring(why or rwhy or ""))
end)

-- W8: an anim scene from Lua (vh.anim_scene), for the animscene part: the squat scene made, each kind of variable set and read
-- back once it is loaded, list and has, then released. Each check on "vhfields.check"; "vhfields.sceneready" when done.
vh.on("vhfields.scene", function()
  vh.after(0, function()
    local id, why = vh.anim_scene.make("scripted@activities@gym@squat")
    report("W8 lua: vh.anim_scene.make makes the squat scene", id ~= nil, tostring(id) .. " " .. tostring(why))
    if not id then return vh.emit("vhfields.sceneready", "") end
    local st
    for _ = 1, 300 do
      st = vh.anim_scene.state(id)
      if st and st.loaded then break end
      vh.wait(0)
    end
    report("W8 lua: vh.anim_scene.state says it loaded", st and st.loaded, st and string.format("loaded %s state %X", tostring(st.loaded), st.state) or "nil")
    vh.anim_scene.set_bool(id, 0x5648A011, true)
    vh.anim_scene.set_int(id, 0x5648A012, 7)
    vh.anim_scene.set_float(id, 0x5648A013, 2.5)
    vh.anim_scene.set_hash(id, 0x5648A014, "banshee")
    vh.wait(0)
    local b, i, f, h = vh.anim_scene.get_bool(id, 0x5648A011), vh.anim_scene.get_int(id, 0x5648A012), vh.anim_scene.get_float(id, 0x5648A013),
      vh.anim_scene.get_hash(id, 0x5648A014)
    report("W8 lua: set_bool, set_int, set_float and set_hash read back with get_*", b == true and i == 7 and f == 2.5 and h == vh.joaat("banshee"),
      string.format("%s %s %s %s", tostring(b), tostring(i), tostring(f), tostring(h)))
    local l = vh.anim_scene.list()
    report("W8 lua: list and has know the scene", #l == 1 and l[1] == id and vh.anim_scene.has(id), string.format("list %d, has %s", #l, tostring(vh.anim_scene.has(id))))
    local r1, r2 = vh.anim_scene.release(id), vh.anim_scene.release(id)
    report("W8 lua: release lets it go once, and has says it is gone", r1 == true and r2 == false and not vh.anim_scene.has(id),
      string.format("%s %s has %s", tostring(r1), tostring(r2), tostring(vh.anim_scene.has(id))))
    vh.emit("vhfields.sceneready", "")
  end)
end)

-- B93: the weapon list, one weapon found by the name the plugin sends ({name, hash, count}) and given, and a text's size in font 4 as
-- "height width" on "vhfields.weaponsready", for the weaponlist part to compare with getTextHeight and getTextWidthFont
vh.on("vhfields.weapons", function(_, want)
  local list, why = vh.weapons()
  local good, bad = 0, ""
  for _, w in ipairs(list or {}) do
    if string.format("%08x", w.hash) == w.key and type(w.name) == "string" and type(w.id) == "string" then good = good + 1 else bad = tostring(w.key) end
  end
  report("B93 lua: vh.weapons lists as many weapons as catalogGet, each with its key as a number", list and #list == want.count and good == #list,
    list and string.format("%d listed, %d wanted, %d good %s", #list, want.count, good, bad) or tostring(why))
  local w, no = vh.find_weapon(want.name)
  local upper, byHash = vh.find_weapon(want.name:upper()), vh.find_weapon(want.hash)
  local none, reason = vh.find_weapon("no weapon has this name")
  report("B93 lua: vh.find_weapon finds a weapon by the game's name, in capitals and by hash, and says when there is none",
    w and w.hash == want.hash and upper and upper.hash == want.hash and byHash and byHash.name == want.name and none == nil and reason == "no such weapon",
    string.format("'%s' -> %s %s, none: %s", want.name, w and w.key or "nil", tostring(no), tostring(reason)))
  local gave = w and vh.give_weapon(vh.native("PLAYER::PLAYER_PED_ID"), w.hash)
  report("B93 lua: vh.give_weapon takes the found weapon's hash", gave == true, tostring(gave))
  local h, hw = vh.text_height("Agj\nAgj", 0.05, 4)
  vh.emit("vhfields.weaponsready", h and string.format("%.6f %.6f", h, vh.text_width("Agj", 0.05, 4)) or tostring(hw))
end)

-- B54: the player's wardrobe from Lua (vh.wardrobe), as "count first-key last-key" on "vhfields.wardrobeready", for the animscene
-- part to compare with wardrobeItems
vh.on("vhfields.wardrobe", function()
  local w, why = vh.wardrobe(vh.native("PLAYER::PLAYER_PED_ID"))
  vh.emit("vhfields.wardrobeready", w and string.format("%d %d %d", #w, w[1] or 0, w[#w] or 0) or ("nil " .. tostring(why)))
end)

-- N46: a mod's route on the map (vh.route_*), for the route parts. The event brings the place, a road 150 to 600 m away.
local function settled(id)
  local way
  for _ = 1, 300 do  -- two of these fit in the 30 s the plugin waits
    way = vh.route_info(id)
    if not way or way.state ~= "working" then break end
    vh.wait(0)
  end
  return way
end
local function way_text(id, way)
  return string.format("id %s, %s, %s m, shown %s", tostring(id), way and way.state or "gone", way and math.floor(way.metres) or "no", tostring(way and way.shown))
end

vh.on("vhfields.route", function(_, to)
  vh.after(0, function()
    local id = vh.route_add(to, "red")
    local way = id and settled(id)
    report("N46 lua: vh.route_add draws a route, and vh.route_info gives its length", way ~= nil and way.state == "ready" and way.metres > 100, way_text(id, way))
    local first, second = id and vh.route_remove(id), id and vh.route_remove(id)
    report("N46 lua: vh.route_remove takes it off once", first == true and second == false and vh.route_info(id) == nil,
      string.format("%s, then %s", tostring(first), tostring(second)))
    local mark = vh.marker_add(to, "objective")
    local there = mark and vh.route_add(mark, "red")
    local on = there and settled(there)
    report("N46 lua: vh.route_add draws one to a marker's id", on ~= nil and on.state == "ready" and on.metres > 100, "marker " .. tostring(mark) .. ", " .. way_text(there, on))
    if there then vh.route_remove(there) end
    if mark then vh.marker_remove(mark) end
    vh.emit("vhfields.routeready", "")
  end)
end)
vh.on("vhfields.routekeep", function(_, to)
  vh.after(0, function()
    local id = vh.route_add(to, "red")
    local way = id and settled(id)
    report("N46 lua: a route is on, left there for the reload", way ~= nil and way.state == "ready", way_text(id, way))
    vh.emit("vhfields.routeready", "")
  end)
end)

-- N50: vh.ped_speech on the ped that stands at the place in "vhfields.speechwatch" ({x, y, z}), each frame for 8 s; "vhfields.speech" asks what it saw
local speech
vh.on("vhfields.speechwatch", function(_, at)
  speech = {frames = 0, talked = 0, bad = 0, rose = 0, silent = 0}
  local near, no = vh.nearby("ped", at, 1.5)
  local ped, ends, last = near and near[1], vh.game_time() + 8000, nil
  if not ped then speech.none = no or "no ped at the place" return end
  vh.on_frame(function()
    if vh.game_time() > ends then return end
    speech.frames = speech.frames + 1
    local s, why = vh.ped_speech(ped)
    if s then
      speech.talked = speech.talked + 1
      if s.line == 0 or s.recording == 0 or s.length <= 0 or s.position < 0 then speech.bad = speech.bad + 1 end
      if last and last.play == s.play and s.position > last.position then speech.rose = speech.rose + 1 end
      speech.first = speech.first or s
      last = s
    elseif why then speech.none = why
    else speech.silent = speech.silent + 1 end
  end)
end)
vh.on("vhfields.speech", function()
  local r = speech or {frames = 0, talked = 0, bad = 0, rose = 0, silent = 0}
  local f = r.first
  report("N50 lua: vh.ped_speech gives a talking ped's line with a position that goes up, and nil for a silent one", r.talked > 5 and r.bad == 0 and r.rose > 3 and r.silent > 0,
    string.format("%d frames, %d answers, %d of them bad, the position rose %d times, %d silent; first %s", r.frames, r.talked, r.bad, r.rose, r.silent,
      f and string.format("line %08x recording %08x voice %08x play %d, %d of %d ms", f.line, f.recording, f.voice, f.play, f.position, f.length) or r.none or "none"))
  vh.emit("vhfields.speechready", "")
end)

-- B105: vh.take_item, 1 of the item that "vhfields.take" names ({item = key}), then more than there are
vh.on("vhfields.take", function(_, what)
  vh.after(0, function()
    local me, item = vh.native("PLAYER::PLAYER_PED_ID"), what.item
    local took, why = vh.take_item(me, item)
    report("B105 lua: vh.take_item takes 1 of an item the save has", took == true, string.format("item %s: %s (%s)", tostring(item), tostring(took), tostring(why)))
    local more, no = vh.take_item(me, item, 60000)
    report("B105 lua: vh.take_item doesn't take more than there are", not more, string.format("%s (%s)", tostring(more), tostring(no)))
    vh.emit("vhfields.takeready", "")
  end)
end)
