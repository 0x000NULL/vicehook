-- ViceHookTest's "pausetwo" part (tests/vhtest.cpp): the second mod's row in the pause menu. The part asks for the row with
-- "vhpausetwo.ask", lets its picks go on to the game with "vhpausetwo.pass", and takes the row out with "vhpausetwo.drop".
local id, why
local picks = 0

vh.on("vhpausetwo.ask", function()
  if not id then
    id, why = vh.pause.row_add("ViceHook Lua row", "A page from a Lua mod's row in the pause menu.", function()
      picks = picks + 1
      vh.emit("vhpausetwo.picked", tostring(picks))
    end)
  end
  vh.emit("vhpausetwo.ready", id and tostring(id) or ("0 " .. tostring(why)))
end)

vh.on("vhpausetwo.pass", function()
  vh.emit("vhpausetwo.passes", tostring(id and vh.pause.row_pass(id, true)))
end)

vh.on("vhpausetwo.drop", function()
  local gone = id and vh.pause.row_remove(id)
  id = nil
  vh.emit("vhpausetwo.dropped", tostring(gone))
end)
