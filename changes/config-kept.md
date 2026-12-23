- **Updating a Lua mod keeps your `config.ini`.** A new version's zip replaced the one in the mod's folder. Now yours stays, from `install.bat`,
  the in-game Mods page and `vh deploy`. For mod makers: `vh package`, `tools\vicemod.ps1` and the Lua template's `package.ps1` leave
  `store.json` out of the zip, and `vh deploy` says which file it kept.
  The Mods page part is not checked in the game yet.
