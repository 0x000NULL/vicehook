-- Weather and time's tests, offline against the Lua template's stand-in game. Run from examples/weather-time/:
--   ..\..\build\Release\lua.exe test.lua
local fake = dofile("../../template-lua/tools/fake-game.lua")
local passed, failed = 0, 0
local function check(what, ok)
  print((ok and "pass " or "FAIL ") .. what)
  if ok then passed = passed + 1 else failed = failed + 1 end
end
local function last(name) local c = fake.called(name) return c[#c] and c[#c].args end
local P = "Weather and time"
local joaat = function(s) return fake.mod_vh.joaat(s) end

fake.load("mod")
fake.frame(2)
check("nothing saved: it leaves the game alone", #fake.calls == 0)

fake.select(P, "Weather")
check("Weather: the next one, by its hash", last("MISC::SET_WEATHER_TYPE")[1] == joaat("am_clear"))
local w = last("MISC::SET_WEATHER_TYPE")
check("set the way ViceMenu sets it, so it stays", w[2] == true and w[3] == true and w[4] == true and w[5] == 0.0 and
  w[6] == true and w[7] == false)
for _ = 1, 3 do fake.select(P, "Weather") end
check("four on: heavy rain", last("MISC::SET_WEATHER_TYPE")[1] == joaat("am_heavyrain"))
fake.select(P, "Hour")
check("Hour: 13:00", last("CLOCK::SET_CLOCK_TIME")[1] == 13 and last("CLOCK::SET_CLOCK_TIME")[2] == 0)
fake.select(P, "Stop the clock")
check("Stop the clock pauses it", last("CLOCK::PAUSE_CLOCK")[1] == true)

fake.restart()
check("after a restart the page shows the picks", fake.item(P, "Weather").value == 5 and
  fake.item(P, "Hour").value == 14 and fake.item(P, "Stop the clock").on == true)
check("nothing is set before the game runs", #fake.calls == 0)
fake.frame(2)
check("then the weather, hour and stopped clock are set again", last("MISC::SET_WEATHER_TYPE")[1] == joaat("am_heavyrain")
  and last("CLOCK::SET_CLOCK_TIME")[1] == 13 and last("CLOCK::PAUSE_CLOCK")[1] == true)

fake.select(P, "Stop the clock")
fake.restart()
fake.frame(2)
check("with the clock running only the weather is set", #fake.called("MISC::SET_WEATHER_TYPE") == 1 and
  #fake.called("CLOCK::SET_CLOCK_TIME") == 0)

fake.select(P, "Forget my picks")
check("Forget my picks: the clock runs and nothing is kept", last("CLOCK::PAUSE_CLOCK")[1] == false and
  fake.files["store.json"] == "{}")
check("and the weather goes back to normal, in about a minute", #fake.called("MISC::CLEAR_WEATHER_TYPE_PERSIST") == 1 and
  fake.last_note():find("in about a minute", 1, true) ~= nil)
fake.restart()
fake.frame(2)
check("so the next load sets nothing", #fake.calls == 0)

fake.select(P, "Weather")
fake.select(P, "Stop the clock")
fake.select(P, "Back to normal")
check("Back to normal: the game picks the weather again, in about a minute",
  #fake.called("MISC::CLEAR_WEATHER_TYPE_PERSIST") == 1 and fake.last_note():find("in about a minute", 1, true) ~= nil)
fake.restart()
fake.frame(2)
check("the next load leaves the weather alone and keeps the clock", #fake.called("MISC::SET_WEATHER_TYPE") == 0 and
  last("CLOCK::PAUSE_CLOCK")[1] == true)
fake.select(P, "Weather")
fake.restart()
fake.frame(2)
check("a new pick is kept again", #fake.called("MISC::SET_WEATHER_TYPE") == 1)

fake.select(P, "Forget my picks")
fake.restart()
fake.select(P, "Hour")
fake.restart()
fake.frame(2)
check("only an hour picked: the next load leaves the weather alone", #fake.called("MISC::SET_WEATHER_TYPE") == 0 and
  fake.item(P, "Hour").value == 14)

fake.files["store.json"] = '{"state":{"weather":99,"hour":5,"stopped":false}}'
fake.restart()
fake.frame(2)
check("a bad saved weather falls back to Sunny", last("MISC::SET_WEATHER_TYPE")[1] == joaat("sunny"))

print(failed == 0 and ("PASS: " .. passed .. " checks") or ("FAIL: " .. failed .. " of " .. (passed + failed)))
os.exit(failed == 0 and 0 or 1)
