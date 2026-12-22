- **Asking the game for the ground's height works from Lua, Luau and the console.** The cookbook's waypoint teleport said
  "No ground found there" every time. Memory from `vh.buffer`, a `buf` argument of `vise.native.call` and the console's `&0`
  to `&7` now start on a 16-byte boundary. Natives that write a vector failed before, and
  `PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING` could crash the game. Put vectors at offsets that divide by 16.
