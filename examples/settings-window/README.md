# Settings window example

A Lua mod with a settings window made with `vh.ui`: a checkbox, a slider, a text box, a list and a button. F8 opens
it. Use it with the mouse, the arrow keys and Enter, or the pad's d-pad and A. Escape or B closes it. The values are
kept with `vh.store`.

To install it, copy `mod` to `scripts\settings-window` beside `ViceMenu.asi` (ViceHook and ViceMenu 0.12.0 or
newer).

Its tests run offline against the Lua template's stand-in game:

```
..\..\build\Release\lua.exe test.lua
```
