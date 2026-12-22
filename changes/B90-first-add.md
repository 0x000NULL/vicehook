- **Adding the first item, award or price is safer.** The game could look one row past the end of its own table for a moment.
  ViceHook now puts a copy with spare rows in first, and the bigger table in about 2 ms later. If the game loads its item
  catalogue again in between, the add stops and ViceHook.log says why. Not checked in game yet.
