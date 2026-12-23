- **`vise_plugin_shutdown` and `shvi_plugin_unload` can call natives.** Before, ViceHook refused every native a plugin
  called there during a reload, so a plugin could not delete what it had made. A ViceHook unload handler already could.
