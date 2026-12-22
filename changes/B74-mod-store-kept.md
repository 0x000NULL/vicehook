- **Updating a mod keeps what you saved in it.** A mod's zip could carry a `store.json` of its own, and it replaced yours. Now the one
  in the mod's folder stays, from `install.bat`, the in-game Mods page and `vh deploy`. For mod makers: `tools\vicemod.ps1` and
  `vh package` leave your own `store.json` out of the zip.
