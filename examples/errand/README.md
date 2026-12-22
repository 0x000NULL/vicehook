# Errand

A Lua mod that sends a car with a driver to your waypoint and tells you when it gets there. With no waypoint it goes to a
road 150 m ahead. It uses `require("nav")` ([docs/lua-api.md](../../docs/lua-api.md), "Getting a ped or a car somewhere").
Since 0.31.0.

Copy the contents of `mod` to `scripts\errand` beside `ViceMenu.asi`. Then pick ViceMenu > Lua mods > Reload Lua mods.
Stand near a road and press F15. A marker shows the target and a line of text shows the metres left. F15 again stops it.
It also stops after 5 minutes of game time.
The mod removes its car and driver at the end.

The game loads roads near you only. If the waypoint is too far away, the mod asks for a nearer one.

The test runs offline in the Lua template's stand-in game. From this folder, run `..\..\build\Release\lua.exe test.lua`.
