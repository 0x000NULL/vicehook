- **`tools/live.py` ends a test part that hangs behind the pause menu.** An open pause menu stops the game's scripts, so such
  a part waited until its 10 minutes were over. Now `live.py` asks the game if any script still runs once a part has logged
  nothing for 3 minutes. After three times no, the part ends as `NO DONE LINE` with the reason. Tested without the game.
