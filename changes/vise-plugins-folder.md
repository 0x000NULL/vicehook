- **ViceHook loads the ViceHook mods in VISE's plugins folder.** VISE 0.9.8 skips them while ViceHook runs, so they
  didn't start at all. Now they load about 10 seconds after VISE starts. If VISE loads one itself, ViceHook leaves it
  alone and the log says `VISE runs it already`. If VISE loads the same file later, it still starts only once. If the
  same file is in your mods folder too, that one is used, also under another name. If VISE already runs one with the
  same name, yours doesn't load and the log says so. VISE's own plugins stay with VISE, so keep a VISE plugin in only
  one of the two folders. A mod there that crashed the game is set aside at the next start, like one in the mods
  folder. `vise_folder=0` under `[plugins]` in `ViceHook.ini` turns it off. ViceHook
  loading a mod that VISE skipped is tried in the game with a stand-in for VISE, not with VISE itself.
