- **A plugin that fails to start leaves nothing behind.** When a VISE or ScriptHook VI plugin's init returned an
  error, its scripts, keys, events, hooks and menu pages stayed on, and could crash the game later.
- **Shutting a plugin down no longer hangs the game.** A VISE plugin whose shutdown waited for its own thread could
  lock up a reload. Shutdown also runs only once now.
