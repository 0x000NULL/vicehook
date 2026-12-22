- **Reloading plugins no longer crashes the game when a game thread is still in a plugin's hook.** The hook goes out, and the
  thread can still call the game's own function. ViceHook looks at the game's threads before it frees a plugin. One that a
  thread is still in stays in memory until the game closes, and `ViceHook.log` says so. The new copy loads and runs. This
  also covers a VISE or ScriptHook VI plugin whose start failed, and a hook a module takes out. docs/PLUGINS.md has the
  cases ViceHook can't see, and when each reload keeps one more copy.
- **ViceHook's own late hooks leave a plugin's hook on the same function alone.** Bone poses, `pedsDressed` and the pictures
  took it off when their own hook was refused, and that could crash the game. The overlay counted its hook as on when it
  wasn't. Now it says so in `ViceHook.log` and tries again.
- A VISE plugin can use its host's log until its DLL is gone. Before, a call from its DllMain during a reload crashed the
  game.
- Drawing on the phone's screen: a set-up that failed is tried again every 5 seconds, not on every call, and
  `ViceHook.log` gets at most 4 lines about it.
- **A long notice goes onto more lines in its box, up to 6.** The one after a crash ran past the box on one line.
