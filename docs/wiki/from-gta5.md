# Bring a GTA V mod to GTA VI

What you can move over from a GTA V mod today, step by step, and what you can't yet.

Today that is one thing: a car's handling. You put the values from a `handling.meta` on a car that GTA VI already has. The GTA V car's model, textures and sounds don't come with it.

Only bring over mods you made, or ones whose author says you may.

## What works

| Part of the mod | Today |
|---|---|
| A car's `handling.meta` | Yes, on one GTA VI car at a time |
| Textures (`.ytd`) | Not in a release yet |
| Props and other models (`.ydr`) | Not in a release yet |
| Car models (`.yft`) | Not yet |
| Maps (`.ymap`, `.ytyp`) and collision (`.ybn`) | Not yet |
| Peds, bikes and weapons | Not yet |
| Scripts (`.asi`, `.dll`, `.lua`) | Not converted. [Write it again for ViceHook](porting.md) |

No command converts a whole mod at once.

## What you need

- vicerpf 0.9.9 or newer. ViceHook's installer, 0.31.0 or newer, puts a copy in `%LOCALAPPDATA%\ViceHook\vicerpf`. You can also [download it](https://github.com/0x000NULL/vicerpf/releases/latest).
- Your GTA VI folder, the one with `game_scarlett_master.exe` in it.
- Free space for a changed copy of one game file, about 480 MB. It goes in your mods folder.

The commands below use `D:\Games\GTA VI` for the game and `D:\Games\larp\mods` for the mods folder. Put your own there. Open Command Prompt in the folder with your mod in it: type `cmd` in File Explorer's address bar and press Enter.

Windows doesn't know the word `vicerpf` yet. Type this first, in the same window. It lasts until you close it:

```bat
set "PATH=%LOCALAPPDATA%\ViceHook\vicerpf;%PATH%"
```

If you downloaded vicerpf yourself, use its folder there.

## Put a car's handling on a GTA VI car

1. See what's in the mod. This works on an `.oiv` package, an `.rpf` that isn't encrypted, or a folder:

```text
vicerpf gta5 ls my-car.oiv
```

In 0.9.9 an `.oiv` that also edits one of the game's own files stops with `an <add> without a source`. Unzip it and list the folder instead.

2. Get the `handling.meta` out of the mod. An `.oiv` is a zip, so 7-Zip opens it. If the file is inside an `.rpf`, use the tool you used for GTA V.

3. Convert it. `--to` is the GTA VI car that gets the values:

```text
vicerpf gta5 handling handling.meta --to banshee -o my-handling
```

It lists every value it wrote, and every value it left out with the reason. It skips the `SubHandlingData` block without listing it. If the file has more than one car in it, it names them. Pick one with `--car`.

4. Write the mod's name and version into it:

```text
vicerpf mod init my-handling --name my-handling --author "Your name" --game "D:\Games\GTA VI"
```

5. Check it. This writes nothing:

```text
vicerpf mod check "D:\Games\GTA VI" my-handling
```

You want `0 errors`. If it says a patch `finds nothing in the entry`, that car has no handling of its own under that name. Check the name, or pick another car. Then delete the `my-handling` folder and do steps 3 to 5 again.

6. Make a zip you can share:

```text
vicerpf mod zip my-handling
```

7. Close the game. Put vicerpf's mod loader in your mods folder if it isn't there yet, then install the zip:

```text
vicerpf mod loader --mods "D:\Games\larp\mods"
vicerpf mod install "D:\Games\GTA VI" my-handling-1.0.zip --mods "D:\Games\larp\mods"
```

The first command asks before it downloads the loader. Type `y`. Your game folder isn't changed. Don't delete `vicerpf_mods.dll` while the mod is installed. Without it the game doesn't use your mods.

To take the mod out again:

```text
vicerpf mod uninstall "D:\Games\GTA VI" my-handling --mods "D:\Games\larp\mods"
```

## Which values come over

| GTA V | In GTA VI |
|---|---|
| `fMass` | Same number |
| `fBrakeForce`, `fBrakeBiasFront`, `fHandBrakeForce` | Same number |
| `fTractionBiasFront`, `fLowSpeedTractionLossMult` | Same number |
| `fDriveBiasFront`, `vecInertiaMultiplier` | Same number |
| `fSuspensionUpperLimit`, `fSuspensionLowerLimit`, `fSuspensionRaise` | Same number, on both axles |
| `fSteeringLock` | From degrees to radians |
| `fInitialDriveMaxFlatVel` | Times about 0.407, in meters per second. 120 becomes 48.9. See the limit below |

The rest stays behind. That includes the grip curve, the engine's force, the gears, the drag, the center of mass and the spring force.

## Limits

- We read seven of the values back in the running game: mass, brake force, handbrake force, traction bias, low speed traction loss, steering lock and `fInitialDriveMaxFlatVel`. We checked one other car's top speed value, and it hadn't changed. The rest are written the same way, but we haven't read them back yet.
- We haven't measured how a converted car drives. Don't expect it to feel like it did in GTA V, because the grip and the engine stay GTA VI's.
- `fInitialDriveMaxFlatVel` goes to the speed the game's own drivers aim for. It doesn't cap the car. A plugin can set the real top speed of one car with [`VH_HANDLING_SPEED_CAP`](cpp-vehicles.md#handling).
- Every car in the game that uses those handling values changes, not only yours.
- We ran it under larp only. That run used a loose file from `vicerpf mod pack --loose`, not the `mod install` steps above. We ran those outside the game, and `mod check` found no errors.
- Only files from GTA V Legacy work, not GTA V Enhanced.
- vicerpf can't read encrypted archives.
