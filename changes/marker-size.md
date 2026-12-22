- **A map marker's size works.** `mapMarkerScale` and `vh.marker_scale` said TRUE and changed nothing: the game's own call
  takes no size for this kind of marker. The size is now written where the map reads it, as a multiple of the icon's own size,
  and it stays when the icon changes. FALSE when it can't be written, also on a game version ViceHook doesn't know. Checked offline, not in the game yet.
