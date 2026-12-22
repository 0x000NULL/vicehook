- **Insert lets Lua mods clean up first.** `vh.on_unload` ran when a mod's files changed and on Reload Lua mods, but not when Insert
  reloaded the plugins. So whatever a mod had changed in the game stayed changed. It runs then too now, with `"reload"`.
  ViceLua and ViceLuau do the same.
