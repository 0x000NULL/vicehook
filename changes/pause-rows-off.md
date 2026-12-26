- **A mod's first pause menu row no longer looks added when rows are off.** `pauseRowAdd` gave the first row an id even if
  ViceHook couldn't add rows in that game. Only the second one was refused. Now it gives 0 from the first one on.
- `getHookFeature("pauseRowAdd")` and `getHookFeature("alertOpen")` say 0 when rows or alert pages are off. They always said
  1 before. In Lua, `vh.pause.row_add` and `vh.alert.open` give nil and say that they're off.
- `ViceHook.log` says when another mod's jump is on a place in the game's code that ViceHook needs.
