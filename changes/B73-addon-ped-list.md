- **`catalogGet` lists the add-on peds of the mods you have on.** They come after the game's own peds in `"ped"`, and the new
  kind `"addon-ped"` gives only those. The game keeps no names of its peds. So a ped has its name when a loose file of the mod
  has the same name, and only its key when none has. After a game update, the game's new peds show as add-ons until ViceHook
  knows that build.
- **Too many add-on peds no longer stop the game.** By ViceHook's count about 735 fit, and it keeps 50 more places free
  for the game. That many peds at once is not tried in game yet. A ped pack that doesn't fit is left out whole, and so is
  one ViceHook can't count the room for. A message says so, and `ViceHook.log` says how many peds it has, and how many fit
  when that is known. A mod's list that also brings in the game's own peds is never left out. You get a warning when it
  has too many.
