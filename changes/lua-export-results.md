- **Fixed a crash when a Lua export returns very many values.** Thousands of values now come back whole. If there are
  more than Lua can hold, the calling mod gets an error naming the mod and the export.
