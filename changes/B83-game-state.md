- **One call says if the player is free.** `gameState(&known)` in C++ and `vh.game_state()` in Lua give the states that are
  on: loading, faded out, fading, the map, the pause menu, paused, switching character, cutscene, dead, a shop's menu, the
  phone and a mod's menu. A state that can't be told is never given as "no". The map, the pause menu, paused, switching,
  cutscene and shop menu have not been seen on in a test run yet. It can't tell that a mission took the controls away.
