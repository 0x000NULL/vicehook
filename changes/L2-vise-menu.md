- **A Luau script can have its own pages in ViceMenu, under Plugins.** `vise.menu.sync` makes the pages and
  `vise.menu.poll_cmd` tells the script what the player used. Up to now both did nothing. For C++ plugins there are two new
  exports, `menuPageClear` and `menuPageRemove`. This is tested without the game, not in it yet.
