- **Items, prices and text labels check more of the game's code first.** After a game update that changes the size of an
  item or price record, or the way the game asks for a label's text, `itemInfoAdd`, `itemPriceAdd` and `textLabelSet` are
  off and the log names what was not found.
- **An item or a price that doesn't work no longer stays in the game's table.** `itemInfoAdd` and `itemPriceAdd` said FALSE
  when the game couldn't find the new entry, but left the changed table in place. Now the table from before goes back.
