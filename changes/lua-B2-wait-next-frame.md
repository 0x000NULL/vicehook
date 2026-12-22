- **`vh.wait(0)` and `vh.after(0)` always wait for the next frame.** The first `vh.wait(0)` in a timer went on in the
  same frame. So did a `vh.after(0)` called in a menu item, a hotkey, or an event or key handler.
