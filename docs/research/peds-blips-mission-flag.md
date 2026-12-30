# Peds, blips and the mission flag: natives tried in game (2026-12-13)

What a plugin (sixM, a multiplayer plugin built on the SDK) saw from these natives in one session: VODKA (larp),
game build 1.0.2.1, Proton Experimental, with the console and the tracer. Reported by its author
(NicolaiVdS). Nothing here was read from the game's code, except the part that says so. The confidence column is the
NativeDB's, as in `sdk/inc/natives.h`: this note does not change it (the database is included unchanged, see
NOTICE.md).

| Native | natives.h | Confidence there | In game |
|---|---|---|---|
| `TASK_GO_TO_COORD_ANY_MEANS` `0x8705C177A43BB734` | 6368 | corroborated | works as named (below) |
| `SET_BLOCKING_OF_NON_TEMPORARY_EVENTS` `0x9268240B607556B2` | 3681 | corroborated | no fault; the peds did not flee |
| `SET_ENTITY_COORDS` `0xF9F5FD94F97BC258` on a ped | 1150 | verified-medium | takes the spot under the ped's feet (below) |
| `_BLIP_ADD_FOR_STYLE` `0x3D69D139C1A6C206` | 2415 | guide | returns a marker id; nothing drawn yet (below) |
| `SET_MISSION_FLAG` `0xA57D0A7C46C570F5` | 2528 | inferred-medium | no visible effect |

## Sending a ped somewhere

`TASK_GO_TO_COORD_ANY_MEANS(ped, target, moveRatio, null entity, 0, 0, -1.0f)`: the ped goes to `target` with its
walk or run animation (move ratio 1.0 or 2.0). Called about twice a second on spawned peds for minutes,
without a fault.

`SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, TRUE)` on the same peds: no fault, and they did not flee from what went on
around them. Whether they would have fled without it was not compared.

## Placing a ped

`SET_ENTITY_COORDS` on a ped takes the position under its feet, while `GET_ENTITY_COORDS` of a ped gives a point about
1 m higher: a ped placed at another ped's `GET_ENTITY_COORDS` floats about 1 m above the ground. Take about 1 m off z
when placing one ped where another stands. (The exact offset was not measured.)

## Blips

- The tracer showed the game's own scripts calling `_BLIP_ADD_FOR_STYLE` 6 times while
  a save loaded: 5 times with style `0xC8A4C90E`, once with `0x6CD4A9AF`. What the two styles are is not known.
- A plugin's call with `0xC8A4C90E` returned a marker id (22275).
- `SET_BLIP_COORDS` on that id alone drew no marker on the map. What else the game's scripts set before a marker
  shows was not traced.

### What draws a marker (2026-12-15, VODKA, from ViceMenu's self-test)

- `BLIP_ADD_FOR_COORDS(style, position)` draws one on the map and the minimap at once. `SET_BLIP_COORDS` then moves it.
- A style is the joaat of its name in lowercase. The names are in the game's data (150 of them, `BLIP_STYLE_*`, in
  the text tables of `data.rpf`). Seen drawn: `BLIP_STYLE_WAYPOINT` (a green pin), `BLIP_STYLE_FRIENDLY` (a small
  blue dot), `BLIP_STYLE_OBJECTIVE` (a pink dot), `BLIP_STYLE_SAFEHOUSE` (the safehouse icon, which the map names
  "Safehouse"). A marker id but nothing drawn: `BLIP_STYLE_ENEMY`, `BLIP_STYLE_PLAYER_VISIBLE`,
  `BLIP_STYLE_PLAYER_STEALTH`, `BLIP_STYLE_PARTNER_TOGETHER`, and the two styles of the trace above
  (`0x6CD4A9AF` is `BLIP_STYLE_CASH_TYPE_STASH`; `0xC8A4C90E` is none of the 150 names).
- `REMOVE_BLIP` takes a pointer to the id and zeroes it: the marker left the map, `DOES_BLIP_EXIST` turned false and
  `GET_BLIP_COORDS` gave 0, 0, 0. `_CLEAR_BLIP(id)` returned false and changed nothing.
- `VI_SET_BLIP_LABEL(id, label)` (`_0xDDBB343E2839E45E`) names a marker: with joaat `CT_CONTACTS` the
  map showed "Contacts" on it. `_0xB8122E322D15FD34(id, true, colour)` returned false
  and changed nothing for `COLOR_YELLOW`, `COLOR_RED` and `COLOR_PURPLE` on the waypoint, friendly, objective and
  safehouse styles.
- `BLIP_ADD_FOR_ENTITY(style, entity, 0, 0, a zero vector, false)` returned 0 for a ped from `spawnPed`. The next
  section says why.

### Why BLIP_ADD_FOR_ENTITY gave 0 (read in the game's code, 2026-12-27, build 1.0.2.1)

The third argument is a key. It says which of the entity's marker slots to use, and the call returns 0 for a key the
game doesn't know. We passed 0. The game's scripts pass `0xEA2BE367` in most calls:

`BLIP_ADD_FOR_ENTITY(style, entity, 0xEA2BE367, 0, a zero vector, true)`

This gives a marker that the game moves with the entity (tried in the game 2026-12-28). A ped was put 30 m away and
its marker went with it, with no call from us. When the ped was deleted, its marker was gone too. It works on a car as
well. Key 0 still gave 0.

`mapMarkerAddForEntity` uses it since ViceHook 0.39.0, with false as the last argument. The game's scripts pass true
there, and then not everyone in the same car has to get a marker. Two kinds of entity still get a marker at a place that
ViceHook moves every frame: the player, and an entity that already has a marker under this key.

A ped who had just died got the game's own kind too (tried in the game 2026-12-30). Not tried: a ped who has been dead for
longer, and what happens to a marker that was there before the ped died.

### A marker's colour

`mapMarkerColour` (`vh.marker_colour` in Lua) sets it, and works since ViceHook 0.17.0. It puts one of the game's own
blip modifiers that set a colour on the marker. The colours are the `VH_MARKER_COLOUR_*` values in `sdk/inc/main.h`.

## The mission flag

`SET_MISSION_FLAG(TRUE)`, later `SET_MISSION_FLAG(FALSE)`: no visible effect on the missions on the map in either
state. Its name is inferred; this neither confirms nor refutes it.

## Not known

- Which create cell, if any, makes a ped hidden when it is spawned (`spawnPed` shows it itself: docs/SPAWNING.md).
- If `BLIP_ADD_FOR_ENTITY` gives a marker with the key above, and when the styles that drew nothing are drawn.
