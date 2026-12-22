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

## Reading the scripts offline (2026-12-19)

vicerpf 0.8.0 reads the scripts without the game:

1. `vicerpf refs-native <game> <native id> --json` lists every call of a native in every script, with its arguments.
2. `vicerpf convert <game>/<path of a .zscript> -o <folder>` writes that script's listing (`.zscript.asm`). Natives in
   it are named by their handler's address, which `data/natives-1794606036.json` maps to a name (its `rva`).

The UI field native `0x635B9DBEC306DF1D` has 5532 calls in 70 scripts, most in `gamemodes.zscript` (2297) and
`shared.zscript` (1546). The inventory natives are called almost only from `shared.zscript` (story000's copy):
`_INVENTORY_GET_ITEM_FROM_COLLECTION_INDEX` 7 times, `_INVENTORY_GET_INVENTORY_ITEM_EQUIPPED_IN_SLOT` 6 times,
`_INVENTORY_EQUIP_ITEM_WITH_GUID` once there and 4 times in `gamemodes.zscript`. `HUD_QUICK_SELECT` (joaat
`0x2C790E9C`) is pushed 5 times in `shared.zscript`, in three functions (0x24DB98, 0x24DDB8, 0x536D05).

78 functions of `shared.zscript` announce 3 or more UI fields and reach an inventory or item database native within
two calls. Most are item screens of other kinds (shops, costs). The ones that also read the item equipped in a slot are
the wheel's best candidates: 0x88F611 (17 fields, item collection and FIT_SLOT), 0x967970 (16, COMPATIBLE_SLOTS and
EQUIPPED_IN_SLOT), 0x95D522 (12, EQUIPPED_IN_SLOT), 0x8379ED (15) and 0x9A91C8 (8). These native names are third-party
guide names, not checked against the code.

The lead this gives: the wheel's eight slots may be the player inventory's equip slots, and a slot's key an item's GUID
in that inventory (which fits the pistol's and knife's keys matching no weapon name). If so, a plugin's item would go
into the wheel by equipping an inventory item into a slot (`_INVENTORY_EQUIP_ITEM_WITH_GUID`), not by writing UI data.
`0xE4DF46D5` is the joaat of `default`: the scripts pass it to the inventory natives in about 200 functions, so it
names the inventory (the player's default one), not a slot. In `gamemodes.zscript` the three functions that use
`HUD_QUICK_SELECT` (0x26BEDC, 0x26D862, 0x27B5B0) read the vehicle the player is in and its decorators, which fits the
trunk's weapon screen (`subscreen_weapons_trunk`) rather than the wheel. Many calls go through `callvirt`, so the
static call graph doesn't link the quick-select code to the candidates.

Still to check, in game: trace the inventory natives while the wheel opens, to see which of them thread 7 calls and
with which slot. The other two constants (`0x9FD13851`, `0x7A78C04D`) have no name found yet.

## What the wheel reads when it opens (in game, 2026-12-20)

A trace of the inventory natives (`trace INVENTORY_*`, `trace _INVENTORY_*`) while LB opened the wheel showed thread 7,
in the same moment it announced its UI fields:

1. `INVENTORY_GET_CHILDREN_IN_SLOT_COUNT(inventory, parent, 0x7A78C04D)` returns 5. The parent is one item of the
   player's inventory (its GUID starts `0xBF370DB0`), and `0x7A78C04D` is one of its slots.
2. `_INVENTORY_GET_INVENTORY_ITEM_EQUIPPED_IN_SLOT(inventory, parent, 0x7A78C04D, index, out)` for index 0 to 4, each
   true, each filling `out` with one item's GUID.
3. `_INVENTORY_GET_FULL_INVENTORY_ITEM_DATA` for each, then `INVENTORY_GET_CHILDREN_IN_SLOT_COUNT` on three more slots
   (`0x1D2757A5`, `0x2AE8F328`, `0xB0D77466`) and on `0x9FD13851`, all 0.

So the wheel's items are the items equipped in slot `0x7A78C04D` of that parent item, in their order there. That's why
writing a key into the UI's slot object did nothing: the wheel builds those objects from this list each time it opens.
`0x7A78C04D` and `0x9FD13851` are the constants the offline reading found beside `_INVENTORY_GET_INVENTORY_ITEM_EQUIPPED_IN_SLOT`.

The way in for a plugin's item: put an inventory item into slot `0x7A78C04D` of that parent
(`_INVENTORY_EQUIP_ITEM_WITH_GUID` is the candidate), then see whether the wheel shows it and what choosing it does.

## A weapon given in game (2026-12-20)

`vh.give_weapon(PLAYER_PED_ID, "weapon_melee_bat")` (ViceMenu's Lua, which uses giveItem) gave the bat while the
inventory natives were traced. Then LB opened the wheel:

- The fist's tile showed "1 / 2" with LT and RT beside it: the bat sits in that tile as a second item to cycle to.
- Slot `0x7A78C04D` of the parent still held 5 items. Slot `0x1D2757A5` of the same parent, empty before, now held
  one: the bat (GUID `0xF21DCC757B46792F`, item `0x29E48687`). So `0x7A78C04D` holds the tiles, and the other slots the
  wheel asks about hold more items for a tile.
- No script called `_INVENTORY_EQUIP_ITEM_WITH_GUID`: the give put the bat in its slot by itself.
- The ITEMS tab is another parent (`0xBF370DAC...`) and slot `0xC4DE1C03`, which held 6 items.
- The wheel's script ran on thread 8 this time, not 7: thread numbers change between boots.

So a weapon a plugin gives is in the wheel already. An item of the plugin's own (not a weapon) would need an item the
game knows (an item database entry) placed in one of these slots: that is the open part of W26.

## Where the slots come from (offline, 2026-12-20)

The item database is `pack/story000/story000.rpf/data/itemdatabase/catalog_sp.rpf/catalog_sp.zmt`
(`vicerpf convert` writes it as XML, 58 MB). Its hashes are written as little-endian bytes there, so `0x7A78C04D` reads
`4dc0787a`.

- A container item, key `0x08CF90A4`, lists four slots in one array: `0x1D2757A5`, `0x2AE8F328`, `0x7A78C04D` and
  `0xB0D77466`. They are exactly the four slots the wheel asks about when it opens. So that item is the wheel's parent,
  `0x7A78C04D` holds its tiles and the other three hold more items in a tile.
- Every item has an entry with its key (the bat's is `0x29E48687`), a group and a list of the slots it fits, each a
  slot hash and a count. The bat's lists `0xD7E2D44A`, not one of the wheel's four, yet the give put it in
  `0x1D2757A5`: so giving a weapon picks the wheel slot by more than that list.
- `persistentcharacterinventorymetadata.zmt` names none of these slots.

The catalog is plain game data, and vicerpf rebuilds archives, so an item of a plugin's own would be a catalog entry
added by a mod package, then given or equipped into one of the wheel's slots. Not tried yet: whether the game takes an
added entry, what draws its name and icon, and what choosing it does.

## Adding an item to the catalog (2026-12-20): not possible with vicerpf 0.8.0 yet

The test: copy the records of key `0x5595784F` (Unarmed, the fists: first taken for the pistol, whose key is `0x7F0243FE`) under a new key, `0x21BEDAE7` (joaat `vh_wheel_test`), in a
mod folder at `pack/story000/story000.rpf/data/itemdatabase/catalog_sp.rpf/catalog_sp.zmt.xml`, and pack it for the mod
loader. An item has two records: a definition (type `0x101`, in table `_0xC53812FF`, 27,114 items) and a record with a
texture dictionary and ids (type `0x106`, in table `_0x50B297C8`, 22,412 items), likely its name and icon.

`vicerpf mod check` refuses it before anything is built:

- A copy inserted next to its source shifts the items after it ("holds 1 items, the entry's 2: items cannot be
  removed"), so new items go at the end of a table.
- At the end, both tables refuse any new item: "every item of this array holds arrays or references of its own
  (non-empty), so none can be copied yet". That holds even when the copy's own arrays are all empty.

So an item of a plugin's own waits on vicerpf learning to add such items. Nothing was written into the game's archives.

## A new catalog item in game (2026-12-20)

vicerpf's V36 build added the item: the two records of `0x5595784F` (Unarmed) copied whole under `0x21BEDAE7`, each at its sorted place
(the tables are sorted by key), packed for the mod loader as a rebuilt `pack/story000/story000.rpf` and put in larp's
mods folder. The loader served it.

- `ITEMDATABASE_FILLOUT_ITEM_INFO 0x21BEDAE7 &0 0` is true and fills Unarmed's data under the new key;
  `_ITEMDATABASE_IS_KEY_VALID` is true. Unarmed and the two keys either side of the new one read their own data,
  and a made-up key reads false. So the game takes an added catalog item.
- Giving it (`vh.give_weapon(ped, 0x21BEDAE7)`) returned true and logged "gave", but
  `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` then reads 0 for it (1 for Unarmed), and the wheel's slots didn't
  change. The item is known but the weapon give didn't put it in the inventory, most likely because a weapon item also
  needs weapon data that a catalog copy doesn't add. Also, ViceMenu's give said it gave an item that never arrived.

Next: copy an item that isn't a weapon (one in the ITEMS tab), and add it with an inventory native instead of the
weapon give.

## What an item of the wheel needs (offline, from vicerpf's refs, 2026-12-20)

- Each item's `_0x7A5C560D` is its class, a key in catalog_sp's first table (1,499 classes). The class lists the
  slots in `_0x8EA5D8A6`, so the four wheel slots come from the class, not from the item record.
- All 126 items whose class has the wheel's slots are in group "weapon". No consumable or tool has them. Class
  `0x5C94FFA2` has the wheel's four plus ten item slots: Football `0x300AEA9F`, Basketball `0x665A20B5`, Wheee Disc
  `0x48281305`, Tennis Racket `0x7B806ACE`, Easter Egg `0xB77A8708`, two golf clubs, Volleyball and Mini Football. Easter
  Egg has the fewest records, so it's the template to copy.
- A working copy needs: the item record and the record with its icon (`Dict` and `ID`) in catalog_sp; the class
  (reused); one `_0xBC92474A` record in `packs.rpf/packs/base/data/weapons/weapon_metadata.rpf/weapon_sports_american_football/weaponinfo.zmt`
  pointing at the shared one; its name in `idb_weapon.zldbmt` (13 languages); and one key in `catalog_unlocks_sp.zmt`.
- The weapon info is the hard part: packs.rpf (4.8 GB) has no mount in any loader log, so it takes a rebuilt
  packs.rpf. A copy shows the template's icon; a new icon would need a texture added to that dictionary.

## The Easter Egg copy, first run (2026-12-20)

vicerpf's package copied Easter Egg (`0xB77A8708`) as `0xC00C2F64` (joaat `vh_test_egg`) with all five pieces: the two
catalog records and the unlock entry as loose files under `story000:`, the name "VH Test Egg" as 13 loose language
archives under `platform:/data/lang`, and the weapon-info record in a rebuilt `packs.rpf` through the loader's `rpf\`
route.

The game crashed about 16 s into the boot: an unhandled breakpoint (0x80000003) in the game image. The loader had
served `packs.rpf` through `rpf\` and the game read it. The last thing it served was the loose
`platform:/data/lang/american_final.rpf`. That makes two crashes right after a loose read through `platform:`: vicerpf's
V39 test crashed right after the game's own, unchanged `weapon_metadata.rpf` was served loose there. So the loose
`platform:` route itself is the suspect, not the egg's records. larp then hung writing its crash dump.

Next form: the same egg without the language archives (no name label), to test the give, the inventory count and the
wheel.

## The Easter Egg copy, second run (the second PC, 2026-12-20)

With nothing loose through `platform:` (packs.rpf and data.rpf rebuilt, the catalog parts loose under `story000:`) the
game booted cleanly and stayed up.

- The item database knows `0xC00C2F64`: `ITEMDATABASE_FILLOUT_ITEM_INFO` fills class `0x5C94FFA2` and group
  `0xE68A4A98`, the same as Easter Egg. Its neighbours read their own data, and a made-up key is false.
- `vh.give_weapon(ped, 0xC00C2F64)` returned true. At that moment the game read an inventory item whose key is
  `0xC00C2F64`, GUID `0xBC5BC323F237EBFD` (`INVENTORY_GET_INVENTORY_ITEM`, thread 6). So the give made an inventory
  record for the new item.
- `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` still reads 0 for it, and also 0 for Easter Egg (not owned).
  Unarmed reads 1. That native may count something narrower than "held", for example items in a slot.
- The wheel didn't open: in the second PC's save the player sits with a phone in hand, and LB does nothing then. So the
  picture says nothing about the wheel.

What would settle it: the count by GUID (`_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_GUID` with `0xBC5BC323F237EBFD`), the
wheel's slot reads after the give (the same trace as on 2026-12-20, with the wheel actually open), and a save where the
player stands, as on the main PC.

## The Easter Egg copy, third run (the second PC, 2026-12-20)

The same build and package as the second run, with the player stood up from the penthouse stool first and every step
in one script, so the wheel's slots could be read before and after the give and while LB held the wheel open.

- Before the give, slot `0x7A78C04D` of the wheel's parent item (GUID `0xBF370DB056C8D3CB`) held 5 tiles: Unarmed
  `0x5595784F` and four others. Slots `0x1D2757A5`, `0x2AE8F328` and `0xB0D77466` were empty.
- `vh.give_weapon` of `0xC00C2F64` returned true. The game made an inventory item for it with GUID
  `0xAF11F93F4DDB1839`, a new GUID each run.
- The count by GUID (`_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_GUID`) reads 1 for it. The count by item id still reads
  0, so that native doesn't count this kind of item. It reads 0 for Easter Egg too, and 1 for Unarmed.
- After the give, slot `0x1D2757A5` of the parent held one item: the new one (`0xAF11F93F4DDB1839`, item
  `0xC00C2F64`). That's the slot a given bat went to before: the second item of the first tile.
- With LB held, the game's own wheel code read all four slots of the parent (thread 8, 20 slot counts and 36 slot
  reads). Its read of slot `0x1D2757A5` returned the new item. So the wheel's own code sees the plugin's item, in
  the same place as a given weapon.
- Neither picture showed the wheel. The player stood in the penthouse, and the frame was taken 1.5 s after the 5 s
  hold started. Whether the wheel draws the item, with what name and icon, still needs a picture with the wheel on
  screen.

## The wheel on screen with the copy (2026-12-20)

On the main PC, with the same package: the player stood up, the copy given, then LB held twice, with window pictures
at 0.6, 1.2, 2, 3 and 4.2 s into each hold. Every picture from 0.6 s on shows the wheel. Its first tile, Unarmed,
reads "1 / 2" with LT and RT beside it, as it did with the bat. Our item is the second entry of that tile. The
pistol, knife and binoculars tiles are as before. What the second entry shows (its name and icon) needs RT pressed
while LB holds the wheel, which is the next run.

## The copy taken away at the session start (2026-12-20)

A second boot to press RT on that tile. This time the stool scene took the player back after the stand-up, so the
first LB hold showed no wheel. When the scene let go, the game showed "Unowned vehicles, weapons, or items that weren't
stored during your last session were lost.", and from then on the Unarmed tile no longer read "1 / 2". RT and LT
inside the held wheel then changed nothing that showed.

So the game clears items it counts as unowned or not stored once the loaded session starts, and the copy given before
that was one of them. In the earlier boot the stand-up held and the copy stayed. A plugin's item must be given after
that point, or be made an owned, stored item, or it is lost the same way. The next run gives the copy after the notice,
then presses RT.

## RT on the copy crashes the game (2026-12-20)

Given after the session start, the copy stayed: a Lua read of slot `0x1D2757A5` showed it (GUID `0xF55B1B59E72848D8`,
item `0xC00C2F64`), and the held wheel showed Unarmed's "1 / 2" again. The first RT press moved the tile to the copy,
and the game stopped at once on an access violation reading `0x2700100010` at the game image's `+0x1A87E61`.

That code walks a list of 24-byte entries (count at `+0x10` of its object, array at `+8`). For each entry with a
non-zero `+0x10` it reads a 32-bit value through the pointer at `+8`. One entry's pointer was `0x2700100010`, which
looks like two packed small numbers rather than an address. So a field of the copied record that the game uses as a
pointer was never turned into one: the copy is fine as long as the wheel only lists it, and breaks when the wheel
shows it. The next step is on the copy itself: which field of the Easter Egg record holds that list, and whether the
copy points it at the original's data or leaves it unresolved.

## The copy shown in the wheel (2026-12-20)

The crash was in vicerpf's copy: it put the copied records at a 16-byte boundary inside a typed block, 8 bytes past
its last whole 24-byte record, and the game walks a typed block one record at a time. vicerpf 5523ce2 starts new
records a whole record on. With the rebuilt catalog files, given after the session start:

- the copy is in slot `0x1D2757A5` before and after (GUID `0x489FA1D3089DF66F`)
- RT moves the Unarmed tile to "2 / 2", and the wheel shows "EASTER EGG", "IN HAND", the egg's icon, and "DROP" on B
- the next RT goes back to "1 / 2", Unarmed; no crash, and the game closed cleanly

So a plugin's own catalog item shows in the wheel as an entry of a tile. It shows the original's name and icon, since
the copy keeps the original's label and icon fields; its own name and icon need those fields pointed at the plugin's
own label and picture.

## Its own icon, not yet its own name (2026-12-20)

A copy whose three picture entries point at textures of our own (added to `ttdb_ui.ttpf` by vicerpf, served loose
through `g:`), and whose `0xAB4B056D` entry points at a label of ours, "VH Test Egg":

- the wheel tile shows our grey picture, so the tile draws the picture of the `0x88AA32FB` entry
- the name above it still reads "EASTER EGG", so the wheel's name doesn't come from the `0xAB4B056D` entry. We took
  that one for a label entry, but it's a picture entry: in the game's `catalog_sp.zmt` it only sits in `textures` lists.
  The label types there are `0x73186832`, `0x1E32A1BB` and `0x00DCA6E6`
- letting LB go with the copy picked closes the wheel. Nothing shows in the player's hand, and the game's scripts call
  no inventory or current-weapon native for it (traced): picking an entry happens in the game's own code, so a choose
  event has to watch the item the game marks as in hand, not a native call

## Its own name (2026-12-21)

The wheel's script (thread 7) fills the focused item's UI data and item info by its own key
(`_ITEMDATABASE_FILLOUT_UI_DATA`, `ITEMDATABASE_FILLOUT_ITEM_INFO`), then hands a label to `_0x2383CE86E9D52467`, which
shows it. For the copy that label was the Easter Egg's `0xB77A8708`, not the copy's `0xC00C2F64`. The label comes from
the item's UI record: its `_0xC9B8217D` array holds two entries, of types `0x73186832` and `0x1E32A1BB`, each with
one label hash in a pool of labels. vicerpf showed that hash type as hex and didn't copy it, so the copy kept the
egg's two pool entries.

With vicerpf's fix (the label shown as a hash, and a copy given its own pool entries) and the copy's two labels set to
`0xC00C2F64`, the wheel asked for `0xC00C2F64` and showed "VH TEST EGG" (the package's lang entry), with "IN HAND" and the
copy's own icon. So a copy's name is its two UI labels plus a text for them, from the package's lang table or from
`textLabelSet` at runtime.

## Putting it away and choosing it (2026-12-21)

Outdoors, with a Lua mod's bat added by `vh.wheel_item_add` (in the penthouse the bat never went in hand):

- `GET_CURRENT_PED_WEAPON` gives the key of what's in hand: `0x29E48687` for the bat, `0x5595784F` (Unarmed) with
  nothing (vh-world's w26dbg-8cf53a0 first).
- A give puts the item in the player's hand.
- Putting the bat away (the wheel opened with it in hand, RT to Unarmed, LB let go) drops it: it leaves the wheel's
  slots, its GUID no longer counts, and `HAS_PED_GOT_WEAPON` says false. So the game treats a given item as one it may
  drop, as it does at the session start.
- ViceHook gives it back 3 s later, and then puts back what the player held (`SET_CURRENT_PED_WEAPON`), so the item is
  in the wheel again but not in hand. While the player holds something else this repeats every few seconds.
- RT onto the bat in the wheel and LB let go put it in hand, and `wheel_item_chosen` came with its key. It came once
  more when the game itself put the bat in hand after a move outdoors, and never for ViceHook's own gives.

Not done: giving the item as one the game keeps, so it isn't dropped when put away.

## Finding the item again and taking it away (2026-12-20)

One boot with the Easter Egg copy, given after the session start:

- The wheel parent's slot `0x1D2757A5` gives the copy back: `INVENTORY_GET_CHILDREN_IN_SLOT_COUNT` and
  `_INVENTORY_GET_INVENTORY_ITEM_EQUIPPED_IN_SLOT` fill a 64-byte record with its GUID at +8 and its key in the low 32
  bits of +16. The count by that GUID reads 1. A second give makes a new GUID, so it is read fresh each time.
- `INVENTORY_GET_GUID_FROM_ITEMID` faults (0xC0000005 writing address 1) for the copy's key, so it isn't used.
- `_REMOVE_WEAPON_FROM_PED_BY_GUID` with the player, the GUID as `{0x80000000, GUID}` and the reason
  `joaat("Default")` takes it out: the slot reads empty after, and the next give puts it back.

`wheelItemAdd`, `wheelItemRemove` and `wheelItemHas` (sdk/inc/main.h) are built on these. ViceHook's own script gives
an item again when the slot no longer holds it, which covers the session-start cleanup.

## Not known yet

- Which 64-bit key is which item, and whether the UI takes a name and an icon from the key (a weapon's info) or from
  more fields of the slot object.
- Slots 6 to 8: they were not announced in the traced open (a slot that didn't change may not be announced again).
- What the script does with a chosen slot whose key isn't a weapon the player has, and how the choice is sent: the
  HUD_QUICK_SELECT channel, a field the script reads, or both.
- Whether the ITEMS tab is a second array of the same kind.

The phone's tiles (src/flow.cpp, phoneAppAdd) were added the same way: a tile object made with the VM's newobj and
put in the script's own list once the script had filled it, then the field announced again.
