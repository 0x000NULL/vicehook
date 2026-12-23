- **A mod can close the pause menu.** `pauseMenuClose` does it from the function of your pause row, or from a thread of your
  own. 1 means the close was sent, not that the menu has closed. It refuses while a save or a load runs, while the game
  loads, and with Save Game or Load Game, the map, Settings, Help or Progress on top. In Lua, `vh.pause.row_close(id, true)`
  makes a pick of your row close the menu.
