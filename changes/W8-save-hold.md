- **`holdGameSaves` holds nothing when it can't hook both of the game's own saves.** Before, it could hook one, answer as if both
  were held, and let the other save go through. It now returns `0xFFFFFFFF`, so a mod can stop before it changes the player.
