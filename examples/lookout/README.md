# Lookout

A Lua mod that puts two armed enemies on guard 30 m ahead of you, and a friend beside you who fights them. It uses
`require("npc")` ([docs/lua-api.md](../../docs/lua-api.md), "A cast of characters"). Since 0.31.0.

Copy the contents of `mod` to `scripts\lookout` beside `ViceMenu.asi`. Then pick ViceMenu > Lua mods > Reload Lua mods.
Stand outdoors with open ground ahead of you and press F15. The lookouts shoot at you and your friend within 15 m of their
spot. A line of text shows how many are left. F15 again removes everyone.

The test runs offline in the Lua template's stand-in game. From this folder, run `..\..\build\Release\lua.exe test.lua`.
