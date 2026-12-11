# Garage

A Lua mod for ViceMenu (ViceHook 0.9.0 or newer, GTA VI) that keeps your vehicles.

## Features

- **Save the vehicle you are in** under a name you type: its model and its parts.
  - Parts means the ones set on it through ViceMenu (Looks, where the paint colours and rims are, and Performance) or
    through Garage.
  - There is no limit on how many vehicles you save.
- **The Garage page** (ViceMenu > Lua mods > Garage) lists them. Pick one to:
  - **Spawn** it in front of you, with its parts on, with you in it;
  - **Rename** it;
  - make it the **Favourite**;
  - **Delete** it.
- **F9** spawns the favourite (marked `*`).
- **Keep my last car:** with this on, the vehicle you last got out of comes back where you left it, facing the same
  way, when the game starts again. It comes 5 seconds after you are in the world.
- **Missing models:** a saved vehicle whose model is not in this game is skipped, with a message. It stays in the
  garage, and in the file.

### What it can't save

- Colours and parts the vehicle came with, or that were set in the game's own shops. The game can't read parts back,
  so only parts set through ViceMenu are known.
- Extras, liveries and neon. ViceHook's natives have no way to put them back.

ViceHook's `docs/research/garage.md` has the details.

## Install

1. Install ViceHook 0.9.0 or newer, with its installer.
2. Run ViceHook's installer with this zip: `install.bat -Mod garage-1.0.0.zip`. It puts the mod in
   `scripts\garage\`, beside `ViceMenu.asi`, in every mods folder it finds.
   - Or unzip it into the mods folder yourself. The zip already has the `scripts\garage\` folders.
3. Start the game, or, if it is running, pick **ViceMenu > Lua mods > Reload Lua mods**.

Updating works the same way. Your garage is kept.

## Save file

`scripts\garage\garage.txt`, one line per item:

```
version=2
keep_last=1
hotkey=F9
last=<model> <x> <y> <z> <heading> <parts>
car=<model> <favourite 0/1> <parts> <name>
```

- **The fields:** `model` is the 64-bit model key in hex; `parts` is a comma-separated list of part ids, or `-` for
  none; `heading` is in radians.
- **Changing the hotkey:** set `hotkey=` to a key name as in ViceMenu.ini (F9, NUMPAD7, K...).
- **Versions:**
  - Format 1 (`car=<model> <name>`) is read too.
  - A file from a newer Garage is read but never written over.
  - Lines Garage doesn't understand are kept as they are.

## Develop

`lua tools/test.lua` runs the tests offline against `tools/fake-game.lua`, and
`powershell -File tools\package.ps1` makes the zip. See ViceHook's `template-lua/README.md`.

MIT licence (LICENSE).
