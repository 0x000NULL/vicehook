- **A mod can put its own picture in the game's UI from a PNG or from pixels, with no texture dictionary.** In Luau it's
  `vise.gameui.picture_load`, `picture_rgba`, `picture_bind` and `picture_release`, for a phone tile's icon for example.
  Up to now they did nothing. C++ plugins have `uiPictureLoad`, `uiPicturePixels`, `uiPictureBind` and
  `uiPictureRelease`. This is tested without the game, not in it yet.
