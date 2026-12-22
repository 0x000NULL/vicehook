- **Lua and Luau: copies have a size limit.** A value passed through an export, an event or the mod's saved data can be
  at most as long as the mod's memory limit as JSON, 64 MB for Lua and 16 MB for Luau. Past it is an error the mod can
  catch.
- **Lua and Luau: an export uses its caller's instructions.** A call to another mod's export runs on what is left of the
  caller's limit, so two mods can't keep each other going forever. A Luau script also can't get more by catching the
  error.
- **Lua and Luau: at most 32 export calls inside each other,** over all mods. One more is an error the mod can catch.
- **Lua: the name of an export has to be a string.** Anything else is an error the mod can catch.
- **Lua: mods close more safely.** Every mod is off before the first one closes, so a cleanup function can't call into
  another one.
- **Luau exports can pass nil.** An exported function can return `nil, "why"`, and a nil at the end is counted.
