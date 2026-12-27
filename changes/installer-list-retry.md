- **The installer tries again when a file is held for a moment.** A virus scanner or a sync program can have
  `ViceHook-installed.json` open just as the installer writes it. The installer said "NOT written" and stopped with an
  error. Now it tries five times within a second first.
