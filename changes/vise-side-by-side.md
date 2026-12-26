- **Insert no longer reloads your plugins while VISE runs.** VISE opens its menu with Insert, so one press did both.
  With VISE there, plugin reload has no key unless you set `reload_key` in `ViceHook.ini` or picked one in a menu. A key you
  set always stays, also Insert. The console's `reload` still works.
- **ViceHook says which mods didn't start when VISE's own `ViceHook.dll` runs.** The log gave the wrong advice.
  Now it names the mods that didn't start and VISE's folder to try them in. A message on screen says it once per start.
  `vise_message=0` under `[ui]` in `ViceHook.ini` turns the message off.
