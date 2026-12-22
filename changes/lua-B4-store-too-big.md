- **`vh.store` keeps the old value when a new one can't be saved.** After a value past 4 MB, `vh.store.get` gave the
  refused value and every later `set` failed too. A `delete` or `clear` that can't be written keeps the values too.
- **`vh.store.get` gives a copy of a table.** A change to it was in the store before `vh.store.set`, and a refused `set`
  still kept it. Call `vh.store.set` after you change the table, or the change is lost. If another part of the mod sets
  the same key, get the table again before you change it.
