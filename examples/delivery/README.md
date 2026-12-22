# Delivery

A Lua mod with a short delivery mission: walk to the parcel, wait while it's loaded, then take it to the drop in 60 seconds. It uses `require("mission")` ([docs/lua-api.md](../../docs/lua-api.md), "Missions"). Since 0.31.0.

Copy the contents of `mod` to `scripts\delivery` beside `ViceMenu.asi`. Then pick ViceMenu > Lua mods > Reload Lua mods. F15 starts and stops it.

The test runs offline in the Lua template's stand-in game. From this folder, run `..\..\build\Release\lua.exe test.lua`.
