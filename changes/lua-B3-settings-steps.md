- **`vh.settings` no longer offers a number past `max`.** With min 0, max 10 and step 4 it offered 12, and the mod went back
  to the default at the next load. A step of 0 or less is an error now.
