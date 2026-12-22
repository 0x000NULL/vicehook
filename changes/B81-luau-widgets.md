- **Buttons in a Luau script's window work past the first one.** In a `vise.ui` window only the first button, checkbox
  or slider saw a click. Now the one under the mouse gets it, and only that one. A slider follows the mouse until you let
  go. A click on a window with buttons no longer reaches the game. Checked offline, not in the game.
- **`vise.ui.same_line` puts widgets side by side.** The second one was drawn over the first. It now goes to the right of
  it, or in a new row if there is no room.
- **`vise.ui.canvas_update` works without a stride, and canvases are given back.** It did nothing without one. A buffer
  that is too small gives `false`. `canvas_destroy` frees the pixels, and so does the end of the script. `canvas_draw`
  takes the opacity from its last argument, `a`.
- **`vise.ui` follows a change of window size.** It kept the size from its first use. Colours and clip boxes a script
  leaves on are put back after each call.
- **`vh.ui.same_line` gives a click to one widget.** A click on the right one also pressed the left one. A row holds two
  widgets, and a third one starts a new row. It was drawn over the second.
- **The press that opens a `vh.ui` window is not a click in it.** The mouse, a pad's A or Enter also pressed what came up
  under the mouse or the highlighted row. Now it counts once you let go and press again.
