- **Luau scripts can add radio stations, set values for a ped's animations and load the game's texture dictionaries.** The
  stations are `vise.gameui.radio.station_add`, `tile_set` and `station_remove`. They have a name and a picture, but no sound.
  The values are `set_` and `get_` with `bool`, `float`, `int` and `hash` in `vise.anim.graph`. `vise.gameui.texture_set` and
  `vise.gameui.phone.overlay_set` work now too. Up to now all of these did nothing. This is tested without the game, not in it yet.
