- **Anim scenes give a place back when the game drops the scene itself.** Before, the place stayed taken until the mod released
  it, and every call on it wrote a log line. Scenes are also off on a game build ViceHook doesn't know, and `animSceneSet` refuses
  a whole number that doesn't fit in 32 bits instead of cutting it.
