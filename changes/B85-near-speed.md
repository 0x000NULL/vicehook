- **`worldGetAll` and `worldGetNear` take less time.** A call for the objects took 7 to 21 ms in the game, enough to drop a frame. In an
  offline test of a pool that size it went from 1.96 ms to 0.25 ms. Most of the time went to one `VirtualQuery` call and a copy of the whole
  pool. ViceHook now asks Windows about the pages in use only and reads a few bytes of each entity. The lists are the same as before.
  If part of the pool goes away during a call, the entities in it are left out of that call. ViceHook checks the pages again then, so it
  doesn't run into a fault for each ped or object in it.
  `vh.world` and `vh.nearby` gain from it too. In a game test with 72 objects, a call for the objects took about 0.17 ms.
  Vehicles are not timed yet.
