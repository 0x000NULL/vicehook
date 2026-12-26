- **A Lua mod is told when another ViceHook is running.** When a mod needs something the running `ViceHook.dll` doesn't
  have, and that file is another project's, the message names the file. It used to say the mod needs a newer ViceHook,
  and updating didn't help. The Mods page and `ViceHook.log` say the same. Tested outside the game only.
