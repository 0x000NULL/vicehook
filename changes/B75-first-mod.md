- **You can write your first Lua mod with only the ViceHook zip.** `lua.exe` is in it now, so `.\vh.bat test` works without installing Lua. `.\vh.bat deploy`
  finds your mods folder by itself, in the same places as `install.bat`. If ViceHook is in more than one, it lists them and you pick one with `-Mods`.
  Every `vh` error now says what to do next. The steps are in [docs/vh.md](docs/vh.md).
