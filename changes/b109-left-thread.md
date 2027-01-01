- **A plugin that leaves its own thread running no longer crashes the game when it's reloaded or switched off.** ViceHook
  ends that thread when it comes back into the plugin. `ViceHook.log` and a message on screen name the plugin, so its
  author can fix it. If something else still calls into a plugin that is gone, `ViceHook-crash.txt` names it too. Not
  tried in the game yet.
