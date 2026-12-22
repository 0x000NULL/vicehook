- **Luau: a storage value that is too big doesn't block later saves.** `vise.storage.set` gives `false` and the old value
  stays. `remove` and `clear` also give `false` and change nothing when the file can't be written.
