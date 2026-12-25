- **620 more natives have names.** They cover peds, players, vehicles, tasks, the camera, weapons, sound, video and more. The
  names come from the game's code and scripts, and none of them was run in the game yet. 58 have the name GTA V gave the
  same native. The other 562 are new names that start with `VI_`, because the real name isn't known, and they are marked
  `inferred-descriptive`. The natives page has a line on what each one does. The old `_0x` names still work.
  `docs/NATIVE-NAMES.md` says how a name is checked.
- **Four natives take one more argument than the headers said.** Two pointers were down as one entity. They are
  `GET_SHAPE_TEST_RESULT_INCLUDING_MATERIAL` and three `VI_` natives that take a stored game time apart. Code that calls
  them by the old `_0x` name has to pass the two pointers now.
