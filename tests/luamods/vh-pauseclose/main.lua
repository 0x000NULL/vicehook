-- ViceHookTest's "pauseclose" part (tests/vhtest.cpp): a pause row that closes the menu when it is picked. The row is added
-- as the mod loads, before the pause menu opens for the first time. The part asks for the row's id with "vhpauseclose.ask".
local id, why = vh.pause.row_add("N48 Lua row", "N48: this page only opens when the row does not close the menu.", function()
  vh.emit("vhpauseclose.picked", "picked")
end)
local on, off = false, nil
if id then on, off = vh.pause.row_close(id, true) end

vh.on("vhpauseclose.ask", function()
  vh.emit("vhpauseclose.ready", id and (id .. " " .. tostring(on) .. " " .. tostring(off)) or ("0 " .. tostring(why)))
end)
