- **An entity works as a table key in Lua.** `vh.nearby`, `vh.world` and the other calls give the same key for the same
  entity each time, so `seen[ped]` finds what you kept under it before. A new entity never finds an old one's entry. The
  entry of an entity that is gone stays in your table until you take it out. Tested offline only.
