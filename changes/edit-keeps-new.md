- **Saving an edit to a Lua mod no longer removes what the new version just set.** Text labels, weapon stats, wheel items, phone apps, the
  camera view, bones and time cycle values the mod set went away on each save, and item keys, awards, prices and shop items on every other
  one. The old version's go first now. When the edit doesn't load, they are set again for the version that keeps running.
  An item key the new version adds again stays in the game, so edits no longer use up the 40 item changes the game takes a run. When two mods
  set the same name, an edit of one no longer replaces what the other set last. `vh.text_label_clear`, `vh.phone_app_remove`,
  `vh.wheel_item_remove` and `vh.camera_view_mode_set(-1)` take out only what the mod set itself, so a mod's `vh.on_unload` leaves the other
  mod's alone. An edit that drops an item other items of the same mod were copied from no longer blocks item changes for the mod's other
  items. `vh.item_info_remove` returns `false` while another item of the mod was copied from that one, and `vh.award_add` returns `false`
  for an item the last version made and the edit has not added yet.
