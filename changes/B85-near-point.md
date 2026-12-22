- **What is near a point.** `worldGetNear` lists the peds, vehicles or objects within a radius, nearest first, and Lua has it as
  `vh.nearby(kind, pos, radius)`. `vh.world(kind)` lists all of a kind. What they give goes straight into `vh.delete_entity`. They list
  only what the game has given a script handle: what a mod spawns has one, but some traffic and nearly all of the world's own objects
  don't, and the docs of `worldGetAll` say so now too. docs/cookbook.md recipe 70 names the nearest car.
