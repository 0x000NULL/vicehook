- **You can put a copy of your saves back from the console.** `saves` lists the copies, and `saves restore` with its number or name puts one in at the next
  start, before the game reads your saves. The saves you had are kept as a copy too, so you can undo it. `saves cancel` takes it
  back, and `saves backup` makes a copy now. Close every other runner first. If you play on for more than a
  day before that start, it asks you again and changes nothing. docs/INSTALL.md says when a restore waits, and it has the steps by
  hand. Tested in the game on larp only.
- **Plugins can use the copies of the saves.** `savesState`, `savesInfo`, `savesList`, `savesBackup`, `savesRestore` and
  `savesCancel` are new exports. docs/PLUGINS.md has an example.
