- **A refused `clipBegin` no longer breaks the clip around it.** When a number in the box is not finite, it clips nothing,
  and its `clipEnd` closes only itself. Before, that `clipEnd` closed the clip around it, which could be another
  plugin's.
  Not checked in the game yet.
