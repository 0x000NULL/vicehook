- **Gravity in ViceMenu's World page goes through a new call.** The choice did nothing before, because the game's own
  function for it does nothing. The steps are Normal, Low, Very low and Moon. Cars get lighter than objects do. Normal
  gravity comes back with Normal, and when ViceMenu is switched off or reloaded. A Gravity setting saved by an older
  version isn't used.
- **C++ mods can set the gravity.** `gravitySet` takes 1.6 to 9.8 m/s2, `gravityReset` puts 9.8 back and `gravityGet`
  reads it.
