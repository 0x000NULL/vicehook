- **A pause menu row without a function goes when its plugin is unloaded.** Each reload left the old row in before, so
  after four reloads `pauseRowAdd` had no room left. Rows, Settings tabs and alert pages added in the last statement of
  `ViceHookOnLoad` belong to their plugin now too.
  Not checked in the game yet.
