- **Lua mods can keep single pad buttons from the game.** `vh.block_pad("rs", "lb")` holds them for one frame, so call it
  every frame. It takes the button and trigger names in `vh.pad()`, plus `"lstick"` and `"rstick"`. The rest of the pad
  still reaches the game, and `vh.pad()` sees all of it. START can't be held.
