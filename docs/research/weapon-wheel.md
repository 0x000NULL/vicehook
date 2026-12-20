# The weapon wheel (W26 research notes)

What the game's weapon wheel is made of, as far as it has been read in game (larp, Xbox Series build 1.0.2.1,
2026-12-19). These are notes toward a plugin item in the wheel; nothing in ViceHook uses them yet.

## How it opens

Holding LB (pad) opens it: `pad LB 5000` through the control pipe, after a short LB tap if the idle camera is on.
It shows two tabs, WEAPONS and ITEMS (RB switches), eight slots in a ring, the name of the focused one in the middle
("UNARMED / IN HAND"), and two quick items bottom left (X and Y).

The screen is UI data in `data.rpf/data/ui/ui_content.rpf/hud_quick_select/` (`screens/hud_quick_select_host.zmt`,
`controls/subscreen_weapons.zmt`, `controls/inventory_tile_large.zmt`, `inventory_tile_small.zmt`). Its bindings read
from a data root named `WeaponWheelRoot` (`WeaponWheelRoot._dropPromptVisibility` and the like), and its buttons send
script events on the `HUD_QUICK_SELECT` channel (ToInventoryScreen, Drop, DropLoot, QuickUseLeft, QuickUseRight,
ItemUse, EnterModifyMode, ToggleStatsVisibility, CHANGE_WEAR_STYLE).

## Who fills it

A game script, as with the phone's home screen: script thread 7 announced 19 to 22 UI fields with
`_0x635B9DBEC306DF1D(address of a field)` in the moment the wheel opened (`trace 0x635B9DBEC306DF1D`), and none
while it stayed open.

Among them, one object holds the slots as an array with a stride of 0x18 bytes:

```
+0x00  u32 0xC51A15B8          the same in every element
+0x08  type of the reference   0xE8CD6AF48 for the five slots seen
+0x10  the slot's object
```

Each slot object has one type (0xEA7A66940 in that run) and reads:

```
+0x00  type
+0x08  u32 slot number, twice  (1 to 5 in the five announced)
+0x10  u64 the item in it      0 for an empty slot; three different 64-bit keys for the pistol, the fist and the knife
+0x18  flag bytes              e.g. 01 01 01 00 / 01 01 00 01
```

The element after the fifth slot held another type, the number 3 and an object of its own: a candidate for the
focused or selected slot.

## Which key is which (offline, 2026-12-19)

The fist's key, `0xBF0B00687D670C91`, is the name64 of `weapon_unarmed` (vicerpf hash; MurmurHash3 x64, as entry
names are hashed). The pistol's and the knife's keys (`0xC3FBBA8E28F828C8`, `0x0C1172252AB59C12`) are the name64 of no
weapon in `packs.rpf/packs/base/data/weapons/weapon_metadata.rpf` (all 112 names hashed) and are found by no
`vicerpf refs`. So an item the player owns most likely sits in the slot by a runtime instance id, and unarmed, which is
no inventory item, by its weapon's name. The next step in game: write the name64 of a weapon the player doesn't own
(`vicerpf hash name64 weapon_tool_binoculars`) into an empty slot's +0x10, open the wheel and see whether it shows that
weapon's name and icon.

## Writing a key into a slot (in game, 2026-12-19)

I wrote the bat's key (`weapon_melee_bat`, `0x29D1281C37302C3F`) into the empty slot 1 object's +0x10 twice:

1. With the wheel closed. Opening the wheel put the key back to 0, and the wheel looked the same as before.
2. With the wheel open, during a held LB. The key stayed in memory, but the wheel didn't change.

So the wheel rebuilds these slot objects from the inventory each time it opens, and it doesn't draw from them while
open. A key poked into a slot object adds nothing. A plugin's item has to go in where the wheel reads from: the
player's inventory, or the list the script builds the slots from.

## Not known yet

- Which 64-bit key is which item, and whether the UI takes a name and an icon from the key (a weapon's info) or from
  more fields of the slot object.
- Slots 6 to 8: they were not announced in the traced open (a slot that didn't change may not be announced again).
- What the script does with a chosen slot whose key isn't a weapon the player has, and how the choice is sent: the
  HUD_QUICK_SELECT channel, a field the script reads, or both.
- Whether the ITEMS tab is a second array of the same kind.

The phone's tiles (src/flow.cpp, phoneAppAdd) were added the same way: a tile object made with the VM's newobj and
put in the script's own list once the script had filled it, then the field announced again.
