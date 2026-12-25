-- ViceHookTest's "pauseclose" part (tests/vhtest.cpp): a pause row that closes the menu when it is picked. The part asks for
-- the row with "vhpauseclose.ask" once its own row is out of the menu, and the first ask adds it.
local id, why
local on, off = false, nil

vh.on("vhpauseclose.ask", function()
  if not id then
    id, why = vh.pause.row_add("N48 Lua row", "N48: this page only opens when the row does not close the menu.", function()
      vh.emit("vhpauseclose.picked", "picked")
    end)
    if id then on, off = vh.pause.row_close(id, true) end
  end
  vh.emit("vhpauseclose.ready", id and (id .. " " .. tostring(on) .. " " .. tostring(off)) or ("0 " .. tostring(why)))
end)
