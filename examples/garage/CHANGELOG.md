# Changelog

## 1.0.0 (2026-12-11)

- Save the vehicle you are in under a name: its model and the parts set on it through ViceMenu (Looks, which include
  the paint colours and rims, and Performance parts) or Garage. No limit on how many.
- The Garage page lists them; each one can be spawned, renamed, made the favourite or deleted.
- F9 spawns the favourite.
- "Keep my last car": the vehicle you last got out of comes back where you left it when the game starts again.
- A vehicle whose model is not in this game is skipped with a message and stays in the garage.
- Save file format 2, with a version line; format 1 files (name and model only) are read too. A file from a newer
  Garage is read and never written over. Lines it does not understand are kept.
