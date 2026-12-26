- **ViceHook copies your saves on Coroq by itself.** You don't need a `folder=` line in `ViceHook.ini` for it any more. It
  finds Coroq's own data folder, or the one you picked in Coroq's settings. It only reads that folder. If there are no saves
  in it, ViceHook makes no copy and says so in `ViceHook.log`. Tested with made-up folders, not tried in the game.
