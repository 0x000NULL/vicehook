- **A mod's drawing no longer blinks while a spawn waits.** `vh.spawn_ped`, `vh.spawn_vehicle` and ViceHook's other calls
  that wait for the game took everything the mod drew off the screen until they were done. Now the mod's last whole picture
  stays up. It stands still for that time. Tested offline only.
