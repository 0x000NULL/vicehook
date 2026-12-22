- **`vh.settings` checks its numbers.** An endless `min`, `max` or `step` is an error that names the setting. A `step`
  that makes more than 10000 steps still loads, and the page shows every second one, every third one and so on.
- **The fake game runs timers when the real one does.** A `vh.after(0)` made while the mod loads, or in a menu item or a
  key handler, runs in the frame after the next one. A test that expects it after one `fake.frame()` needs
  `fake.frame(2)`.
