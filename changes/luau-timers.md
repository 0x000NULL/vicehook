- **Fixed Luau timers that start themselves again.** A timer with 0 ms that started itself again could run many times in one frame and slow the game. It now runs once a frame. Also, a script that used `vise.timer.after` a lot kept using more memory, because a timer that had run was never let go.
- **`vise.storage.get` gives a copy.** Before, changing a table it gave you also changed the store, and the file only got it with the next `set` or `remove`. Now the change stays out of the store until you call `vise.storage.set`.
  Not checked in the game yet.
