- **Reloading plugins no longer crashes the game when a game thread is still in a plugin's hook.** The hook goes out, and the
  thread can still call the game's own function. ViceHook looks at the game's threads before it frees a plugin. One that a
  thread is still in stays in memory until the game closes, and `ViceHook.log` says so. The new copy loads and runs. This
  also covers a VISE or ScriptHook VI plugin whose start failed, and a hook a module takes out. docs/PLUGINS.md has the
  cases ViceHook can't see, and what a hook on `PLAYER_PED_ID` costs.
- A VISE plugin can use its host's log until its DLL is gone. Before, a call from its DllMain during a reload crashed the
  game.
