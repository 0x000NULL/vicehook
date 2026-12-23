- **Taking out added items, awards and prices is safer.** When the last one goes, the game could look past the end of its own
  table for a moment. ViceHook now leaves a copy of the game's own rows in, with spare rows after them. The next add doesn't
  wait, unless the game has loaded its item catalogue again. A plugin reload puts that copy in first too, and the game's own
  table back about 2 ms later. An item copied from another added item stays when the first one is taken out. If something else
  changes how many records the table has, or the game loads its item catalogue again during a change, the change stops and
  ViceHook.log says why. The first add of each kind logs how big the game's own table is. Adding and taking out are checked in game.
  A catalogue reload in the middle of one and the plugin reload are not.
