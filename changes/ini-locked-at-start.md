- **ViceMenu no longer wipes your settings when ViceMenu.ini can't be read at start.** When another program had the file open, ViceMenu took it
  for a first start and could save the defaults over your settings, garage and hotkeys. It now tries for 3 seconds, then starts with the
  defaults, saves nothing and keeps trying. ViceHook.log says when it can't read the file and when it can again.
