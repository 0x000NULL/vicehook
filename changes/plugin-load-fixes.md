- **A plugin that fails to start leaves nothing behind.** When a VISE or ScriptHook VI plugin's init returned an
  error, its scripts, keys, events, hooks and menu pages stayed on, and could crash the game later.
- **Shutting a plugin down no longer hangs the game.** A VISE plugin whose shutdown waited for its own thread could
  lock up a reload. Shutdown also runs only once now.
- **Reloading during startup waits its turn.** A reload or a plugin fault while plugins were still loading could
  crash the game. It is now done right after loading.
- **Textures made from pixels survive preloading.** `preloadTextures` marked one that was not drawn yet as failed,
  so it never showed.
  None of this is checked in the game yet.
