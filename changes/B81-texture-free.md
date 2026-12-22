- **Plugins can free a picture they made from pixels.** `freeTexture(id)` lets go of its memory, also on the graphics
  card. Before, every `createTextureFromPixels` stayed until the game closed. A freed id draws nothing, and it is never
  given out again. Checked offline, not in the game.
- **A plugin can hold 512 MB of pictures made from pixels.** Past that `createTextureFromPixels` returns -1, and
  `setTexturePixels` returns `FALSE` and keeps the old picture. The log names the plugin once.
- **A reload gives back the pictures made from pixels.** They stayed in memory after each one. Pictures from files keep
  their id, as before.
