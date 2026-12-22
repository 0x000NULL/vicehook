- **`vh.buffer` no longer crashes natives that write a vector.** Its memory now starts on a 16-byte boundary, and so does a
  `buf` argument of `vise.native.call` in a ViceLuau script. `PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING` could crash
  the game before. Put vectors at offsets that divide by 16.
