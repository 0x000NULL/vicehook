- **Fixed a crash when a Lua export's arguments or results can't be copied.** That happened when the other mod had no
  memory left for them, or when a result's `__len` failed. The calling mod now gets an error naming the export.
