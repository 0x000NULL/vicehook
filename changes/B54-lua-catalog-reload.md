- **A Lua mod's added items, awards and prices can come back after the game loads its item catalogue again.** The mod's
  own list still had them, so an edit of the mod left the items out, and `vh.item_info_add` said `true` for an item the
  game no longer had. ViceMenu now asks the game first, and adds the item when the mod asks again or is edited. Tested
  offline, not seen in game.
