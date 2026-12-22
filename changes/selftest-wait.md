- **For test runs:** the self-tests of ViceMenu and ViceHookTest wait 15 s at every game start again. They took a game start for a
  reload and waited 1 s, so the first teleport could let the player go on ground that hadn't loaded. `settle N` in the word file
  still sets the wait, as in `settle 1 weather1`, and `tools/live.py` writes `settle 1` itself.
