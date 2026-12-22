- **Shop lists a mod changed are now safe when the game loads its item catalogue again.** ViceHook kept the address of
  the old list and could write it into the new catalogue on a plugin reload, or write to freed memory. It now looks the
  shop up again each time and leaves the game's new list alone. The mod has to make its changes again, and ViceHook.log
  says so at the next change or reload. `shopItemAdd` and `shopItemRemove` are now refused while the catalogue is still
  loading. The game also no longer tries to free ViceHook's copy of a list when it clears the catalogue. Found by reading
  the code, not tested in game.
