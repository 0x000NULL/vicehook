- **Rust plugins can set a `gameField` value.** `gameFieldGet` and `gameFieldSet` were declared with a pointer where they take a
  64-bit float, so the value a Rust plugin set never reached ViceHook. `animSceneSet` and `animSceneGet` had the same mistake.
  They take `f64` now. A Rust plugin that cast a pointer to call one of them has to change that line before it builds again.
