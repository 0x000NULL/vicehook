- **`catalogGet` lists the add-on cars of the mods you have on.** They come after the game's own cars in `"vehicle"`, and the
  new kind `"addon-vehicle"` gives only those. It reads the game's own list of cars, so it needs no vicerpf and no list from the
  mod. Each one has the model's name, not a shown name yet. After a game update, the game's new cars show as add-ons until
  ViceHook knows that build.
- **ViceMenu lists the add-on cars too.** They are on Spawn, Vehicles, Add-on cars, and in search, favourites and the garage.
  The row is only there while the game has one.
- **Lua mods can list the vehicles with `vh.vehicles()`.** It gives each one's name, key and whether a mod added it.
  `vh.find_model` and `vh.model_name` know the add-on cars too.
- **Too many add-on cars no longer stop the game.** The game has room for 23. ViceHook leaves the rest out, says how many on
  screen and writes their names to `ViceHook.log`.
