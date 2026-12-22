- **A Lua mod's or Luau script's saved values are no longer lost when their file can't be read.** ViceLuau used to replace a broken
  `scripts\.data\<script>.json` with an empty one. It now keeps it as `<script>.json.bad` and says so in ViceHook.log. When another program has
  that file, or a Lua mod's `store.json`, open at the first read, `vise.storage` and `vh.store` now give an error and try again on the next
  call. Before, the mod started with an empty store and its next save wiped the file. A Lua mod that reads its store as it loads is loaded
  again when the file can be read within 5 seconds. After that it needs Reload Lua mods. A full disk no longer leaves a Luau script with a
  cut store.
