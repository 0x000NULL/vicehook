- **`install.bat -Uninstall` removes the files you turned off too.** If a file was off during an update, uninstall used to leave
  ViceHook there and lose its list. Now it takes out every file it installed, on or off, and the menu you had before you
  switched. A file you changed is still kept, and the list keeps it until it is gone.
- **The installer's list of files survives a stopped install.** It used to write over `ViceHook-installed.json`, so a stop
  halfway left half a list. Now it writes a new file and swaps it in. If a list can't be read, uninstall says so and removes
  nothing. If a list can't be written, the installer says so, goes on to the next mods folder and exits with an error.
