- **ViceMenu no longer deletes `memory_mb` from ViceMenu.ini.** The first save of any setting removed the line under `[lua]`, so Lua mods were
  back to 64 MB at the next start. Taking the line out while the game runs now also goes back to 64 MB.
