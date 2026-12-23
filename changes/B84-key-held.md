- **A C++ plugin can ask whether a key is held.** `keyIsDown(VK_SHIFT)` is TRUE while the key is held, from any thread, for keyboard keys,
  mouse buttons and pad buttons. It still reads a key the plugin keeps from the game.
- **A key let go while the console is open no longer stays held for mods.** Plugins and Lua mods get the release of every held key when
  the console opens, so a mod that acts on key-up does so then. A key still held when it closes counts again at its next press.
  `keyIsDown` reads such a key as held at once.
- **Lua and ViceMenu.ini know more key names.** `SHIFT`, `CTRL`, `ALT`, `LBUTTON`, `RBUTTON` and `MBUTTON` work as key names,
  as in `vh.key_down("SHIFT")`. A ViceMenu hotkey still can't be one of them alone.
  None of this is checked in the game yet.
