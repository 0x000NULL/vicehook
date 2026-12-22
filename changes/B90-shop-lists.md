- **`shopItemAdd` and `shopItemRemove` no longer free a list the game may still be reading.** A changed list is now a new one, and the old one stays until the game closes.
  While a changed list is in, the shop's capacity is 0, so the game doesn't free ViceHook's list when it clears its catalogue.
  A session has room for 4096 lists over all shops; after that `shopItemAdd` returns FALSE when it needs a new one and ViceHook.log says why. `shopItemRemove` still works.
  When a shop's list has the game's own pairs in their order again, the game's own goes back and no new list is needed. When the game loads its shop lists again, the earlier
  changes are gone and the next one goes in the new list; a plugin reload no longer writes to the old one.
