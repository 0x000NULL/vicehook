# Garage (examples/garage): which natives it uses, and what is left out

Garage 1.0.0 is the example Lua mod. It uses only the public Lua API (docs/lua-api.md) and natives that are in
`sdk/inc/natives.h` (NATIVES). This note lists:

- each native it calls, with its line in natives.h and how well that native was checked;
- the parts of "save the vehicle" that need a native NATIVES does not have. Those parts are left out.

Written 2026-12-11. Garage was tested offline against `tools/fake-game.lua` (16 tests). It has not been run in the
game yet.

## Natives and API functions Garage uses

| What for | Native / API | natives.h | Confidence there |
|---|---|---|---|
| The player | `PLAYER::PLAYER_PED_ID` | 4902 | verified-medium |
| The vehicle the player is in (saving; noticing they got out) | `PED::GET_VEHICLE_PED_IS_USING` | 3505 | corroborated; ViceMenu uses it for every vehicle feature since 0.2 |
| Where the vehicle was left | `ENTITY::GET_ENTITY_COORDS` | 990 | verified-medium |
| Which way it faced | `ENTITY::GET_ENTITY_HEADING` | 994 | corroborated (it returns radians: seen in game 2026-12-11) |
| 5 m in front of the player | `ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS` | 1036 | verified-high |
| The last car still exists | `ENTITY::DOES_ENTITY_EXIST` | 966 | corroborated |
| Put the player in the spawned car | `PED::SET_PED_INTO_VEHICLE` | 3775 | corroborated; ViceMenu's "Put me in spawned vehicles" uses it (menu.cpp:374) |
| The model | `vh.model_key`: `GET_ENTITY_MODEL`, read as a 64-bit key | 1006 | corroborated; ViceMenu's garage uses it since 0.6 |
| Spawn | `vh.spawn_vehicle`: the SDK's `spawnVehicle` | (SDK, not a native) | in game since 0.3 |
| Parts | `vh.vehicle_parts` / `vh.add_part`: `_0xF8D9720AB9633C40` | 13674 | unnamed; in game since 0.6 (Looks), 0.8 (Performance) |

## Left out, with the reason

1. **Reading colours the vehicle already had.**
   - `VEHICLE::GET_VEHICLE_COLOURS` (natives.h:7066, inferred-medium) takes two out-pointers (`Any`), and the Lua API
     passes no pointers.
   - The larger gap: NATIVES has no `SET_VEHICLE_COLOURS`, so a colour that was read could not be put back.
   - In this game, paint is a look part: adding a paint part replaced the paint in game (menu.cpp:419-420). So Garage
     saves colours as the paint parts set through ViceMenu's Looks page or `vh.add_part`.
   - Still unknown: whether a vehicle's factory colours can be read as part ids.
2. **Parts the vehicle came with, or that were set outside ViceMenu** (the game's own shops).
   - There is no native that reads a part back: `_0x5F92584040AFFA8B(vehicle, slot)` (natives.h:10272) answered -1
     for every slot tried in game (menu.cpp:421).
   - So `vh.vehicle_parts` only knows the parts set while ViceMenu ran, on the last vehicle they were set on.
   - Garage saves those. A vehicle saved without them comes back with its model's own parts.
3. **Extras, liveries and neon.**
   - `VEHICLE::IS_VEHICLE_EXTRA_TURNED_ON` (natives.h:7126) reads an extra, but NATIVES has no `SET_VEHICLE_EXTRA`.
   - It has no livery native, and no neon setter: `SUPPRESS_NEONS_ON_VEHICLE` (natives.h:7402) only hides them.
   - `SET_VEHICLE_MOD_KIT` (natives.h:7360) exists with no `SET_VEHICLE_MOD`.
   - None of these can be saved and put back.
4. **Damage, dirt and fuel:** not asked for, and not saved.

## Unknown until it runs in game

- **Whether "Keep my last car" puts the vehicle on the ground.** It spawns the car at the saved position with
  `spawnVehicle`, 5 s after the player is there. If the ground has not loaded there yet, the car could drop through.
- **Reload Lua mods:** "Keep my last car" also brings the car back on a reload, because the mod starts again. If the
  first copy is still there, there are two.
- **The F9 default.** Nothing in ViceMenu uses F9. The game's own use of F9 is not checked: ViceMenu does not keep the
  key from the game.
