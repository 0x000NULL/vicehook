# Getaway

A Lua mod with its own HUD: a question, a timer, a speed bar, a checklist, a counter and a toast. It uses
`require("hudkit")` ([docs/lua-api.md](../../docs/lua-api.md), "Pieces for your HUD"). Since 0.31.0.

Copy the contents of `mod` to `scripts\getaway` beside `ViceMenu.asi`. Then pick ViceMenu > Lua mods > Reload Lua mods.
Press F16 and answer yes with Enter or A. Get in a vehicle, reach 100 km/h and stop it again in two minutes. The money is
only a number on the screen. The mod does not change your save.

The test runs offline in the Lua template's stand-in game. From this folder, run `..\..\build\Release\lua.exe test.lua`.
