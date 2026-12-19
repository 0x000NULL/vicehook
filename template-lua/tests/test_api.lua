-- The stand-in game has every function tools/vh.d.lua (ViceHook's API, for editors) names.
test("the stand-in game covers every vh function", function()
  local here = (debug.getinfo(1, "S").source:match("^@(.*[/\\])") or "./")
  local f = assert(io.open(here .. "../tools/vh.d.lua", "rb"))
  local stubs = f:read("a")
  f:close()
  fake.files["main.lua"] = nil
  local vh
  local dir = os.tmpname():gsub("[^/\\]+$", "") .. "vh-api-check"
  os.execute((package.config:sub(1, 1) == "\\" and 'mkdir "' or 'mkdir -p "') .. dir .. '" 2>' .. (package.config:sub(1, 1) == "\\" and "nul" or "/dev/null"))
  local main = assert(io.open(dir .. "/main.lua", "wb"))
  main:write("")
  main:close()
  fake.load(dir)
  vh = fake.mod_vh
  local missing = {}
  for name in stubs:gmatch("\nfunction vh%.([%w_%.]+)%(") do
    local t = vh
    for part in name:gmatch("[^%.]+") do t = type(t) == "table" and t[part] or nil end
    if type(t) ~= "function" then missing[#missing + 1] = name end
  end
  eq(table.concat(missing, " "), "", "functions the stand-in lacks")
end)
test("bones: names hash to the game's tags, a mod's turn is cleared by tag or for the whole ped", function()
  fake.load("mod")
  local vh = fake.mod_vh
  local me = fake.player
  eq(vh.bone_rotation(me, "skel_l_forearm", 0, 0, 80), true, "turn by name")
  eq(fake.bone_set[me][0xD1AB][3], 80, "SKEL_L_FOREARM is tag 0xD1AB")
  eq(vh.bone_rotation(me, 0x93F1, 10, 0, 0), true, "turn by tag")
  eq(vh.bone_rotation_clear(me, "SKEL_L_UPPERARM"), true, "clear by name")
  eq(vh.bone_rotation_clear(me, "SKEL_L_UPPERARM"), false, "clear again")
  eq(vh.bone_rotation_clear(me), true, "clear the ped")
  fake.bones = {[0xD1AB] = true}
  eq(vh.bone_rotation(me, "SKEL_HEAD", 0, 0, 1), false, "a bone the ped hasn't")
  fails(function() vh.bone_rotation(me, 1.5, 0, 0, 0) end, "not a bone tag")
  fails(function() vh.bone_rotation(me, "SKEL_HEAD", 0, 0) end, "x, y and z")
end)
