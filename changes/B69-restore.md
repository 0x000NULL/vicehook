- **You can put a copy of your saves back from the console.** `saves` lists the copies, and `saves restore N` puts one in at the next
  start, before the game reads your saves. The saves you had are kept as a copy too, so you can undo it. `saves cancel` takes it
  back, and `saves backup` makes a copy now. It works with larp, VODKA, VIctory, foxhound and Kelvaroq. docs/INSTALL.md also has the
  steps by hand.
- **Plugins can use the copies of the saves.** `savesState`, `savesInfo`, `savesList`, `savesBackup`, `savesRestore` and
  `savesCancel` are new exports. docs/PLUGINS.md has an example.
