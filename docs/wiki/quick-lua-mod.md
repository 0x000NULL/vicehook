# Lua quick start

Paste one short script, reload, and a Banshee with your own plate stands in front of you. You need ViceHook 0.21.0 or newer with ViceMenu, and Notepad. If you don't have them yet, [install ViceHook](install.md) first and pick ViceMenu when it asks.

## 1. Make the file

1. Open the mods folder. That's the folder with `ViceMenu.asi` in it. [Launchers](launchers.md) says where it is for yours.
2. Open the folder `scripts` in it. If there is none, make it.
3. In `scripts`, make a folder named `my-car`.
4. In `my-car`, make a text file named `main.lua`.

Notepad can leave you with `main.lua.txt`. In File Explorer, turn on View > Show > File name extensions and check that the name is `main.lua`.

## 2. Paste the script

Put this in `main.lua` and save it:

```lua
vh.page("Plates"):action("A banshee with my plate", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, {x = 0, y = 5, z = 0})
  local car = vh.spawn_vehicle(vh.find_model("banshee"), at, 0.0)
  if not car then return vh.notify("The game refused the model") end
  if not vh.vehicle_plate_set(car, "VICE 1") then vh.notify("The plate didn't take") end
  vh.after(2000, function() vh.notify("The plate reads " .. tostring(vh.vehicle_plate(car))) end)
end)
```

## 3. Reload Lua mods

1. In the game, load your story save and stand outside with some room in front of you.
2. Press F4. ViceMenu opens. The up and down arrows move and Enter picks.
3. Go to Main > Lua mods and pick **Reload Lua mods**.

A message says how many mods run, like "Lua mods: 2 of 2 running". The Lua mods page now has a row for your mod.

## 4. See it

Open your mod's row and pick **A banshee with my plate**. The car shows up 5 metres in front of you. Two seconds later a message says "The plate reads VICE 1".

## 5. Make it yours

Change `VICE 1` to your own text and save the file. A plate takes 1 to 8 letters from A to Z, digits and spaces. The mod loads again by itself. Pick the item again and the next car has your plate.

You only need **Reload Lua mods** when you add a new folder.

## Was this tried in the game?

The script was, on December 22, 2026, with larp. The car came and the plate read VICE 1. A test script ran it, so nobody has gone through the steps on this page by hand yet.

## When it doesn't show

| What you see | What to do |
|---|---|
| F4 opens nothing | ViceMenu isn't running. Go through [Install ViceHook](install.md) again. |
| Your mod isn't on the Lua mods page | The path must be `scripts\my-car\main.lua`, with `scripts` next to `ViceMenu.asi`. Then pick **Reload Lua mods** again. |
| The row says `off` | A part of the script is missing. Copy it again, all 8 lines, and save. |
| "The game refused the model" | Go outside, wait a few seconds and pick it again. |

## Next

- [Your first Lua mod](first-lua-mod.md) explains the code and adds a hotkey, a speedometer and a name.
- [Vehicles in Lua](lua-vehicles.md) has paint, parts and wheels.
- [The cookbook](../cookbook.md) has short mods to copy from.
- [Neon Night](../../examples/neon-night/README.md) turns the city into a wet neon night, and [its guide](../../examples/neon-night/GUIDE.md) builds a small version in four steps.
- [A Year in Vice City](../../examples/year-in-vice-city/README.md) shows the four seasons from a camera above you. [Its guide](../../examples/year-in-vice-city/GUIDE.md) takes five steps.
