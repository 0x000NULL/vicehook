# Unlock Doors: walk through doors the map keeps locked

One plugin, `UnlockDoors.asi`. Turn it on, walk up to a locked door, and it unlocks. You open it yourself. It is off
until you turn it on, and it does nothing on doors that aren't locked.

Story mode only. Tried in the game with larp on one PC and ViceHook 0.37.0, on one locked door. With the mod on the player
walked in, with it off the door stopped them. After a save load it unlocked the door again. When the test locked the door
the way a mission does, the mod left it alone. In an earlier test six locked doors took the same unlock, and the player
walked through one.

Not tried yet: VODKA and VIctory, a real mission or cutscene, car doors and gates, more than one door at a time, and Alt+U
itself (the test used another key).

## Use it

1. Copy `UnlockDoors.asi` to the mods folder. You need ViceHook 0.32.0 or newer.
2. Press Alt+U in the game to turn it on, or use the Unlock Doors page in ViceMenu.
3. Stand in front of a locked door, close to it.
4. Press Alt+U again to turn it off. Every door it unlocked is locked again.

To change the key or have it on from the start, put `UnlockDoors.ini` beside the `.asi`. Set `alt = 0` for a key without
Alt. A change counts from the next start or reload.

## What it leaves alone

- **Missions and cutscenes.** It gives every door back when one starts, and does nothing until it is over.
- **Doors the game's scripts use.** It sees which doors they ask for and doesn't touch those.
- **Doors that a script or another mod put there.** Only doors of the map.
- **Your save.** It writes nothing there. Loading a save locks the doors again.

## Limits

- Only doors. A building with no door stays closed, and a room behind a door can be empty.
- It locks a door again when you are 60 m away, but not while you are inside a building.
- At most 32 doors are unlocked at one time. It looks at 200 different doors in one game, then at no new ones until the
  game starts again, because the game has a fixed number of places for doors.
- It never moves a door, so it doesn't close one that stands open.
- After a plugin reload it doesn't know which doors the scripts asked for before that. `UnlockDoors.log` says so.

## Build it

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
build\Release\doors_test.exe
```

The last line runs the tests, with no game. From a release zip, add `-DVICEHOOK_SDK=<the zip's SDK folder>` to the first.

## How it works

- `src/doors.h` decides which door to unlock and when to give it back. It knows nothing of the game, so
  `tests/doors_test.cpp` runs it against a made-up world.
- `src/plugin.cpp` asks the game. Four times a second `raycast` looks 2.5 m ahead of the player, and the game gives the
  door id of what it hit.
- A door has two slots that can lock or unlock it, and the second one wins. The plugin writes only the first, so a
  mission's own lock in the second still holds. Giving a door back clears what the plugin wrote.
- `nativeWatch` shows the plugin which doors the game's scripts ask for by name or write to.
- `gameState` and `getFlowState` say when a mission, a cutscene or a loading screen is on.

MIT, as the rest of the repository.
