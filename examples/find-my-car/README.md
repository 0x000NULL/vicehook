# Find my car

A Lua mod that marks the last car you drove and draws the way to it on the map. It stops when you're beside the car or get in a vehicle.
We have seen a mod's line in the game from a car. We have not seen it on foot yet, and this mod itself has only run offline.

It needs ViceHook and ViceMenu with `vh.route_add`. Copy the contents of `mod` to `scripts\find-my-car` beside `ViceMenu.asi`.
Then pick ViceMenu > Lua mods > Reload Lua mods, and Show the way on the mod's page.

It uses `vh.marker_add_for`, `vh.route_add` and `vh.route_info` ([docs/wiki/lua-game.md](../../docs/wiki/lua-game.md#a-route-on-the-map)).

The test runs offline in the Lua template's stand-in game. From this folder, run
`..\..\build\Release\lua.exe test.lua`, or `lua test.lua` with any Lua 5.4.
