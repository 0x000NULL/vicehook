- **ViceHook looks for the game in two more ways, for CNF 2.0.** The new CNF runs as `cnf.exe`, and a player told us that
  ViceHook 0.33.0 started there but didn't find the game. We haven't tested it on CNF, so we can't say yet that it works.
  ViceHook makes no copies of your saves under `cnf.exe`.
- **`install.bat` and `install.sh` find `cnf.exe`.** They tell you what to do when it has no `mods` folder. They don't make
  that folder by themselves. ViceHook's loader, `xinput1_4.dll`, isn't tested on CNF either.
- **ViceHook knows CNF's own keys.** CNF uses F10 and F11 itself. When a mod takes one of them, ViceHook names CNF as the
  other one that has it. A saved game you queued to be put back also waits while `cnf.exe` runs.
