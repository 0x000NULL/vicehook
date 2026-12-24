-- ViceHookTest's "padholdlua" part (tests/vhtest.cpp) presses the pad through the control pipe and measures the game. This
-- mod does the holding: a "vhpadhold.start" event names what to hold ("rstick", "rt", "lb rs"), and it calls vh.block_pad
-- with that every frame until the next one. An empty name lets go, and "vhpadhold.saw" then says what happened during the
-- hold: "1" or "0" for the press in vh.pad, a tab, the frames held, a tab, what vh.block_pad answered when it wasn't true.
local held, saw, frames, wrong = nil, false, 0, ""

local function down(p, name)
  if name == "rstick" then return math.abs(p.rx) > 0.6 end
  if name == "rt" then return p.rt > 0.78 end
  return p[name] == true
end

vh.on("vhpadhold.start", function(_, names)
  if held then vh.emit("vhpadhold.saw", (saw and "1" or "0") .. "\t" .. frames .. "\t" .. wrong) end
  held, saw, frames, wrong = nil, false, 0, ""
  for name in tostring(names):gmatch("%a+") do
    held = held or {}
    held[#held + 1] = name
  end
end)

vh.on_frame(function()
  if not held then return end
  local ok, why = vh.block_pad(table.unpack(held))
  if ok ~= true then wrong = tostring(ok) .. " " .. tostring(why) end
  frames = frames + 1
  local p = vh.pad()
  if not p then return end
  local all = true
  for _, name in ipairs(held) do all = all and down(p, name) end
  saw = saw or all
end)

-- The part has the mod reload while it holds: a change to one of its .lua files does it. The new copy holds nothing.
vh.on("vhpadhold.reload", function() vh.write_file("touched.lua", "-- " .. vh.ticks()) end)
vh.on_unload(function(why) vh.emit("vhpadhold.unloaded", why) end)
local loads = (vh.kept("loads") or 0) + 1
vh.keep("loads", loads)
vh.on("vhpadhold.ask", function() vh.emit("vhpadhold.hello", "loads " .. loads) end)
vh.emit("vhpadhold.hello", "loads " .. loads)
