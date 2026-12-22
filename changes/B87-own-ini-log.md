- **A mod has its own .ini and log without writing the code for it.** A plugin calls `configGetInt`, `configGetFloat`,
  `configGetBool`, `configGetString` and `configSet` for `<plugin>.ini`, and `modLog` for `<plugin>.log`, both beside its
  .asi. A set changes one key and keeps comments and order. `configVersion` says when the player edited the file. A log
  over 1 MB becomes `<plugin>.old.log`. No call waits for the disk after the .ini's first read. Lua mods have
  `vh.config.get`, `vh.config.set` (`config.ini`) and `vh.log_file` (`mod.log`) in their own folder. Checked offline, not
  in the game yet.
