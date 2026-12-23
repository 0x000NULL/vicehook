- **The overlay can be drawn in an HDR picture.** With `[overlay] in_frame=1` ViceHook now converts the overlay to the
  game's HDR10 or scRGB picture. Before, it had the wrong brightness on scRGB, and on HDR10 it stayed in its own window.
  `hdr_white` under `[overlay]` sets its white in nits. With no line it uses the translation layer's own value when that
  is set as an environment variable, else 150. A plugin's blur is not drawn on HDR10.
  With `in_frame=0`, the default, nothing changes. With `in_frame=1` ViceHook now watches the swap chain as soon as its
  overlay starts, with HDR on or off, to see which kind of HDR the game sets. With HDR off the picture is drawn as before.
  `presentRegister`, `captureScreen`, `phoneScreenShow` and `phoneScreenOpen` must not be called from `DllMain`.
  With HDR off it's checked in the game: outside the overlay's own drawing every pixel stayed the same. HDR is tested
  offline on a software renderer only. It has not run in a game with HDR yet.
