- **`mapSpriteSwap` and `vh.map_sprite_swap` are changed to cover all of the game's map sprites that have a picture.** This is not checked
  in the game yet. For 433 of 1,565 the swap said it worked and changed nothing. A name the game doesn't have gives `false` now, with a line in
  ViceHook.log. Sprites that draw the same picture change together.
