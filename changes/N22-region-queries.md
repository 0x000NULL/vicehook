- **Turned bones ask Windows less.** While a mod held a ped's bone turned or moved, ViceHook called `VirtualQuery` at least
  twice a frame for each bone. It now uses the quick check that `memRead` uses. Not timed in the game yet.
- **`perf_log=1` counts `VirtualQuery` calls.** The `perf: game thread` line in `ViceHook.log` ends with the calls ViceHook made
  in those 10 s, in how many frames, and the most in one frame.
