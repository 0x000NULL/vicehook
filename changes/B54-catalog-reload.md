- **Mods that add items too early while the game loads are now told to wait.** This fixes two faults with added items,
  awards and prices. If a mod added one before the game's item catalogue was loaded, the game could load the catalogue
  again and ViceHook could put a freed table back. The add is now refused until the catalogue is ready, and ViceHook.log
  says so. If the game loads the catalogue again later, ViceHook leaves the new table alone, and the mod has to add its
  items again. The game also no longer tries to free ViceHook's copy of a table when it clears the catalogue. Found by
  reading the code, not seen in game.
