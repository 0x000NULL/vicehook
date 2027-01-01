- **Under a launcher like CNF 2.0, ViceHook now reads the game's own file.** The running game has no file name there, so
  ViceHook takes the file from the launcher's command line, but only when its time stamp and size match the running game.
  Plugins then also run in the frames where the game doesn't ask for the player, and mods can use the fields
  `weather.day_offset` and `weather.time_offset` there. We tested this with our own test program, not on CNF yet.
