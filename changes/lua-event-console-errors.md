- **Fixed two crashes from Lua values.** An event with a payload that a mod has no memory left for closed the game, and so did
  a console line with a value whose `__tostring` fails. The mod is turned off now, and the console shows the error.
