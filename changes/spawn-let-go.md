- **The game could close when you loaded a save after a mod's spawn had failed.** When the game turned a spawn down, ViceHook
  kept hold of it, and the game closes itself at the next load then. ViceHook now lets go of it. This goes for objects,
  peds, vehicles, weapons and items.
- **A spawn of a model the game doesn't have fails at once**, not after a few seconds. ViceHook.log says
  `refused: the game has no model 0x...`. When the game turns a spawn down, it says `the game turned it down (status 7)`.
  A save you load while a spawn is still running isn't covered yet, and a plugin you reload in the middle of one isn't either.
