- **A mod loader update that stopped halfway is finished the next time.** If only an older `vicerpf_mods.dll.new` was left in the
  mods folder, the installer left you with no loader. Now it puts in the one from the zip. It keeps a file it doesn't know
  and says so.
- **The installer's note about larp is right when larp has its own mods folder.** It used to say you had no mods folder, after it
  put ViceHook in the one in AppData. Now it names that one, and still says what to do if your build loads no mods.
- **A VODKA that a portable AmericasLauncher names is found every time.** The installer could skip it when it came across VODKA
  first.
