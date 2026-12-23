- **The game's fonts and button icons no longer need vicerpf.** `gameAtlas`, `gameAtlasAt`, `gameAtlasSdf` and
  `drawGameText` in C++, and `vh.game_atlas` and `vh.game_atlas_sdf` in Lua, now read them from the player's own game
  files with ViceHook alone. A mod that draws in Pricedown doesn't have to come with vicerpf any more. The calls are the
  same. If ViceHook can't read a file, it tries vicerpf when the player has it, and `ViceHook.log` says which one was
  used. A font also works when only the button icons can't be read.
