- **`worldGetAll` and `worldGetNear` take less time.** A call for the objects took 7 to 21 ms in the game, enough to drop a frame. In an
  offline test of a pool that size it went from 3.3 ms to 0.4 ms. Most of the time went to one `VirtualQuery` call and a copy of the whole
  pool. ViceHook now asks Windows about the pages in use only and reads a few bytes of each entity. The lists are the same as before.
  `vh.world` and `vh.nearby` gain from it too. Not timed in the game yet.
