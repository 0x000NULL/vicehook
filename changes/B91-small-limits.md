- **Mods can change up to 512 bones at once, and many in one call.** It was 64. The new `pedBonesSet`, and `vh.bones` in Lua, set, clear and
  check many bones of one ped, and they all change in the same frame. A bent bone also gives its place back when its ped is gone. A ped that has
  no skeleton for a moment keeps its bends. Some bones can't be bent yet: in a game test it did 18 of 20. Bones a plugin set go back when ViceHook turns that plugin off after faults.
- **A Lua mod that bent a ped's root bone no longer takes other mods' bones off when it stops.** `vh.bone_rotation_clear` and
  `vh.bone_transform_clear` with that bone (tag 0) did the same.
- **Mods can change up to 896 of the game's texts.** It was 256. ViceHook keeps another 128 for its own pause rows and radio names, so a mod that
  uses many can't take those. When the room is used up, ViceHook.log says so once. Two quick changes of one text no longer write
  over the text the game is still showing.
- **Two more switches in ViceHook.ini.** `[text] labels=0` stops all changes of the game's texts, ViceHook's own rows and radio names too.
  `[phone] tiles=0` stops tiles on the phone's home screen.
