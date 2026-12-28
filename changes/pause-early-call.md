- **A plugin that starts before ViceHook no longer turns pause rows off for every mod.** When another loader started a
  plugin first and it called `pauseRowAdd`, ViceHook hadn't searched the game yet and took that for a game it doesn't
  know. Rows then stayed off until a restart. Now that row waits and goes in when ViceHook is ready. This is tested
  without the game, not in it yet.
