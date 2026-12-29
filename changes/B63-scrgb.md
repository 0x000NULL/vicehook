- **The overlay has the right brightness on a 16-bit HDR picture.** With `[overlay] in_frame=1` and a 16-bit back buffer (scRGB),
  menus and messages were too dark and their colours were off. ViceHook now converts its picture, with the white at
  `[overlay] hdr_nits` when the screen is in HDR. `frameshot` can save such a frame too. `presenttest` has the check. We have no
  HDR screen, so we did not see this in the game.
