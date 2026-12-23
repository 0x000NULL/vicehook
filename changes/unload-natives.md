- **`vise_plugin_shutdown` and `shvi_plugin_unload` can call natives when plugins reload.** Before, ViceHook refused
  every native a plugin called there, so a plugin could not delete what it had made. A ViceHook unload handler already
  could.
  Not checked in the game yet.
