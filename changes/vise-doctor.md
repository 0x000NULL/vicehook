- **`install.bat -Doctor` checks a folder that has VISE in it.** It says whose `xinput1_4.dll` and `ViceHook.dll` are there.
  It also names the ViceHook mods in VISE's `plugins` folder, and says which ones ViceHook loads and which ones may not
  start. It changes nothing.
- **`install.bat -Loader` says when the `xinput1_4.dll` it keeps is VISE's.** VISE starts through that file.
- **The log says when VISE may be why a feature is off.** VISE changes some of the same places in the game's code, so
  ViceHook may not find them.
