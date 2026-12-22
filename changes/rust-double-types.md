- **Rust: the raw calls that take a `double` have the right types.** In the `vicehook` crate's `sys` module `gameFieldSet` took a pointer
  where the C call takes a `double`, so the game got a wrong value. It takes an `f64` now, and `gameFieldGet` takes a `*mut f64`. Code
  that calls one of these two has to pass the new types.
