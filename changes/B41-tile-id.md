- **A phone tile whose id a game app has is added too.** `phoneAppAdd` took the game's own tile for the mod's, so the mod's tile never came,
  and `phoneHomeApps` left the game's tile out. ViceHook now looks for its tiles only after the Settings tile, where it puts them.
