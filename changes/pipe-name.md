- **Two games on one PC can each have their own control pipe.** Set `name = ViceHook-2` under `[pipe]` in one game's `ViceHook.ini`.
  `tools/live.py --pipe NAME`, or `VICEHOOK_PIPE` for it and the MCP server, picks the game.
  `tools/live.py` stops before it copies anything when the game on the pipe has another mods folder.
