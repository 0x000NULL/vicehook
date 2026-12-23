- **Safe mode starts the game with every plugin and Lua mod off.** Hold F8 while the game starts, or set `mode=1`
  under `[safe]` in `ViceHook.ini`. No mod file is changed. `safe_key` picks another key.
- **`culprit start` in the console finds the mod behind a problem.** Each start leaves out half of the mods that could be
  at fault. Answer `culprit good` or `culprit bad`. A crash with a crash report counts as bad by itself. After a hang,
  hold F8 at the next start and type `culprit bad`. At the end it names the mod and leaves it out.
  If only a crash or a hang points at a mod, that mod runs once more before it is named.
  If you remove or switch off a mod it is looking at, or ViceHook sets one aside, the search stops and says so.
  Safe mode from `ViceHook.ini` is tested in the game. F8 and `culprit` are not yet.
