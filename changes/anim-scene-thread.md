- **The other anim scene calls are refused off the script thread too.** `animSceneStart`, `animSceneEnter`,
  `animSceneSet`, `animSceneGet` and `animSceneRelease` give FALSE there and `animSceneState` gives -1. ViceHook.log
  says it once for each. A plugin's scenes still go when it is unloaded or switched off. Checked offline, not in the game yet.
