- **Safe mode starts the game with every mod off.** Hold F8 while the game starts, or set `mode=1` under `[safe]` in
  `ViceHook.ini`. No plugin and no Lua mod is loaded, and no mod file is changed. `safe_key` picks another key.
- **`culprit start` in the console finds the mod behind a problem.** Each start leaves out half of the mods that could be
  at fault. Answer `culprit good` or `culprit bad`, and a crash counts as bad by itself. At the end it names the mod and
  leaves it out.
