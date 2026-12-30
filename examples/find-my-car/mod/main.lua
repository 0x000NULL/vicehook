-- Find my car: marks the last car you drove and draws the way to it, until you're beside it or in a vehicle.
local NEAR = 15  -- metres
local mark, route, told

local function stop()
  if route then vh.route_remove(route) end
  if mark then vh.marker_remove(mark) end
  mark, route, told = nil, nil, false
end

local function start()
  stop()
  local car = vh.native("PLAYER::GET_PLAYERS_LAST_VEHICLE")
  mark = car and vh.marker_add_for(car, "friendly")
  if not mark then return vh.notify("There is no car to find") end
  route = vh.route_add(mark)
  if not route then
    stop()
    vh.notify("No route now: a mission or another mod has one")
  end
end

local page = vh.page("Find my car")
page:action("Show the way", start)
page:action("Stop", stop)

vh.on("entered_vehicle", stop)
vh.every(500, function()
  if not route then return end
  local way = vh.route_info(route)
  if not way then return stop() end  -- the car is gone, or a mission took the route's place
  if way.state == "no_path" and not told then
    told = true
    vh.notify("The game finds no way there")
  elseif way.state == "ready" then
    if way.metres < NEAR then return stop() end
    if not told then
      told = true
      vh.notify(string.format("Your car is %.0f m away", way.metres))
    end
  end
end)
