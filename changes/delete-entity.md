- **A Lua mod can delete what it spawned.** `vh.delete_entity(entity)` deletes a vehicle, ped or object, and
  `buf:set_entity(offset, entity)` writes a handle into a `vh.buffer` for the other natives that take a pointer to one.
  Before, a mod had no way to give `ENTITY::DELETE_ENTITY` what it needs. Cookbook recipe 62 shows it.
