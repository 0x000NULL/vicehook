- **`vh.settings` checks its numbers.** An endless `min`, `max` or `step`, or a `step` that makes more than 10000 steps,
  is an error that names the setting.
- **The fake game runs timers when the real one does.** A `vh.after(0)` made while the mod loads, or in a menu item or a
  key handler, runs in the frame after the next one. A test that expects it after one `fake.frame()` needs
  `fake.frame(2)`.
