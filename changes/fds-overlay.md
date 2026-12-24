- **ViceHook's menus can now show in Florida Driving Sim on a Mac.** It draws the game with Metal, where ViceHook's window
  and `in_frame=1` don't show. ViceHook now gives its picture to Florida Driving Sim, which draws it over the game. We
  haven't tested this on a Mac. [Linux and Mac](docs/wiki/linux-mac.md#florida-driving-sim) has the steps.
- **The log says which step failed when ViceHook can't draw in the game's frame.** The line "could not hook the swap chain's
  Present" now has the step and the error code.
