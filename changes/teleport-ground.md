- **A menu teleport now holds you until the ground is really there.** It has to be loaded and stay at one height for 2 s,
  and it waits 30 s at most. After that you go back to where you were and a notice says so. For 10 s after a landing it
  holds you and your car again if the ground unloads, and puts you back up if you sank into it. Before, you were let
  go after 5 s either way and could fall through.
- **A menu teleport right after a save loads now waits for the game's own scene to end.** The game puts you on the
  save's spot near the end of that scene, so a teleport before that was undone. You stay where
  you are until 3 s after the scene, 35 s at most, and a notice says so. If you load a save while the game is already
  running, a teleport in the few seconds before that scene can still be undone.
