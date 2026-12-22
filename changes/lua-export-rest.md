- **Lua and Luau: copies have a size limit.** A value passed through an export, an event or the mod's saved data can be
  at most as long as the mod's memory limit as JSON, 64 MB for Lua and 16 MB for Luau. Past it is an error the mod can
  catch. Events and saved data keep their own smaller limits: 32 KiB for an event, 4 MB for `vh.store` and 64 KiB for
  `vise.storage`.
- **Lua and Luau: an export uses its caller's instructions.** A call to another mod's export runs on what is left of the
  caller's limit, so two mods can't keep each other going forever. A Luau script also can't get more by catching the
  error.
- **Lua and Luau: at most 32 export calls inside each other,** over all mods. One more is an error the mod can catch.
- **Lua: the name of an export has to be a string.** A number counts as its text. Anything else is an error the mod can catch.
- **Lua: mods close more safely.** Every mod is off before the first one closes, so a cleanup function can't call into
  another one.
- **Luau exports can pass nil.** An exported function can return `nil, "why"`, and a nil at the end is counted.
- **Luau: a result that can't be copied is an error.** An export that returns something that can't be copied, such as a
  function, is now an error for its caller, and it says which result it was. Before, the caller got nil or nothing.
- **Luau: `vise.on_tick` works inside a tick handler.**
- **Luau: `vise.storage` refuses a value it could not read back.** With tables nested 32 deep, the next load started
  with an empty store and kept the old file as `.json.bad`. `set` now gives `false`.
- **Luau: a store over 64 KiB can shrink.** `vise.storage.remove` now works on it one key at a time.
