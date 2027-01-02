- **Under a launcher like CNF 2.0, ViceHook now reads the game's own file.** The running game has no file name there, so
  ViceHook takes the file from the launcher's command line, but only when its time stamp and size match the running game.
  Plugins then also run in the frames where the game doesn't ask for the player. Mods can read and set the fields
  `weather.day_offset` and `weather.time_offset` there, but the launcher has its own code at that place, so setting them may
  do nothing. We tested this with our own test program, and nothing broke on larp. We haven't seen it work on CNF yet.
