- **The console opens with the key left of 1 on French, German and most other keyboards.** That's
  `²` on a French one and `^` on a German one. Before, ViceHook looked for the US `` ` `` key, which is `ù` or `ö`
  there. A `console_key` line in `ViceHook.ini` works as before. A hotkey or a plugin that already uses that key stops getting it.
  `keyToText` now uses the keyboard layout of the game's window, for every plugin that calls it.
