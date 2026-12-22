- **Mods can keep data in the player's story saves.** A plugin calls `saveDataSet` and `saveDataGet`, and what it set comes
  back when that save loads. A New Game starts empty. The `story_started` event says when a story's data is ready. It is
  off by default: put `mod_data=1` under `[saves]` in ViceHook.ini. The data is in files of ViceHook's own, and the save
  itself is not changed. Tested offline, and only the save log it builds on has run in the game. Not tested in the game
  yet: data across a load, a New Game, a retry of a mission and Restart Mission, and loading such a save without
  ViceHook.
