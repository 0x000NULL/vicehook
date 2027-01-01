- **ViceHook looks for the game in two more ways, for CNF 2.0.** The new CNF runs as `cnf.exe`, and a player told us that
  ViceHook 0.33.0 started there but didn't find the game. ViceHook makes no copies of your saves under `cnf.exe`. The
  release notes of 0.40.1 on GitHub say what we tried on CNF.
- **`install.bat` and `install.sh` find `cnf.exe`.** They tell you what to do when it has no `mods` folder. They don't make
  that folder by themselves.
- **ViceHook knows CNF's own keys.** CNF uses F10 and F11 itself. When a mod takes one of them, ViceHook names CNF as the
  other one that has it. A saved game you queued to be put back also waits while `cnf.exe` runs.
