- **Taking out added items, awards and prices is safer.** When the last one goes, the game could look past the end of its own
  table for a moment. ViceHook now puts a copy with spare rows in first, and the game's own table back about 2 ms later. An
  item copied from another added item stays when the first one is taken out. If something else changed the record count of a
  table with added rows, or the game loads its item catalogue again during a change, ViceHook writes nothing and ViceHook.log says why. The first add
  of each kind logs how big the game's own table is. Not checked in game yet.
