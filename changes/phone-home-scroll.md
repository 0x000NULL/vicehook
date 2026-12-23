- **The phone's home screen scrolls.** It shows four rows of apps and moves to the rest, so the lowest rows are no longer cut
  off. ViceHook edits the screen's layout in memory as the game reads it, and no game file is replaced. `[phone] scroll=0`
  in `ViceHook.ini` keeps the game's own.
- **For plugins:** each phone app (`phoneAppAdd`) takes the next free place, and taking one off keeps the others in order.
