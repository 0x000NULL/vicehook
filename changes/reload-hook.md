- **Taking out a plugin's hook no longer crashes a thread that is still in it.** The hook goes out, and the thread can still call
  the game's own function. If it is still in there when the plugin is reloaded, the plugin's old copy stays in memory until the
  game closes, and `ViceHook.log` says so. This also covers a VISE or ScriptHook VI plugin whose start failed, and a hook a module takes out.
- A VISE plugin can use its host's log until its DLL is gone. Before, a call from its DllMain during a reload crashed the game.
