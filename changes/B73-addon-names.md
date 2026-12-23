- **Mods can give their add-on cars and peds a name to show.** Put `"cars": [{"name": "my_car", "shown": "My Car"}]` or the same
  in `"peds"` in the mod's `vicerpf-mod.json`. ViceMenu's lists and search, `catalogGet` and the new `shown` field of
  `vh.vehicles()` and `vh.peds()` use it. Spawning goes by the model's name as before. A ped listed there also has its model's
  name instead of only its key.
