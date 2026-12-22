# Wanted control

A Lua mod that keeps your wanted level at zero, has the police ignore you, or clears your stars with Page Down.

Copy the contents of `mod` to `scripts\wanted-control` beside `ViceMenu.asi` (ViceHook and ViceMenu 0.16.0 or newer).
Then pick ViceMenu > Lua mods > Reload Lua mods.

It also tells you when your stars go up, from the `wanted_changed` event
([docs/lua-api.md](../../docs/lua-api.md#events)). When the mods are reloaded it starts with both switches off, and gives
back the game's own most stars and the police.

The test runs offline in the Lua template's stand-in game. From this folder, run
`..\..\build\Release\lua.exe test.lua`, or `lua test.lua` with any Lua 5.4.
