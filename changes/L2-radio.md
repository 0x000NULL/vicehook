- **Lua mods can add a radio station.** `vh.radio.add("my_station", "My Station FM", "music")` makes a station from the music
  in one folder of the mod, and `vh.radio.tune` tunes the player's car to it. `vh.radio.icon`, `vh.radio.now` and
  `vh.radio.remove` go with it. The stations go away with the mod. You can't pick one on the car's radio row yet.
- **Fixed: the car stayed on a plugin's station after the plugin was unloaded.** When a plugin put the car on one of the
  game's stations with `radioStationTune`, the car now gets its own station back when that plugin is unloaded or reloaded.
