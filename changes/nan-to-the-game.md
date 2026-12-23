- **A bad number doesn't reach the game.** A NaN (the result of 0 divided by 0) or an infinity went on to the game from the spawn calls,
  `timecycleSet`, `timecycleVarSet`, `mapMarkerAdd`, `mapMarkerMove`, `gameFieldSet`, `animSceneMake`, `animSceneSet` and the blends of
  `vh.anim.play` and `vh.anim.stop`. They give FALSE or 0 now and change nothing. `ViceHook.log` says it once for each function of the hook. A
  picture, a box or a text with a NaN isn't drawn.
  Not checked in the game yet.
