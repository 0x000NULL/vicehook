# Debug view

A Lua mod that draws in the world: a box and a label on a ped and a car, a 5 metre area round you and the world's x
and y directions. It uses `require("debugdraw")` ([docs/lua-api.md](../../docs/lua-api.md), "Drawing in the world").
Since 0.31.0.

Copy the contents of `mod` to `scripts\xray` beside `ViceMenu.asi`. Then pick ViceMenu > Lua mods > Reload Lua mods.
F15 turns the drawing on and off. The mod's page spawns the ped and the car. The area is red, and green when the car is
in it.

The test runs offline in the Lua template's stand-in game. From this folder, run `..\..\build\Release\lua.exe test.lua`.
