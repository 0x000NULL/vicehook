- **`animSceneMake` and `animSceneBind` are refused off the script thread.** They give 0 and FALSE there, and
  ViceHook.log says so. ViceHook also looks for the game's thread data again when the place it found before no longer
  has a script context. Checked offline, not in the game yet.
