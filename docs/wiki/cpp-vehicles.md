# Change vehicles in C++

This page has the functions for one vehicle at a time: its parts and paint, how it drives, its wheels, pedals and plate, and radio stations of your own.

This plugin makes a sports car with your plate, your paint and more grip. Press J.

```cpp
#include <atomic>

#include "natives.h"

static std::atomic<bool> g_go{false};

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key == 'J' && !wasDown && !isUp) g_go = true;
}

static void makeCar() {
    const uint64_t kBanshee = 0x4892BE1F9E76DE37ull;
    const Ped me = PLAYER::PLAYER_PED_ID();
    const Vector3 place = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me, Vector3{0.0f, 5.0f, 0.0f});
    Vehicle car;
    if (!spawnVehicle(kBanshee, place, 0.0f, &car)) {
        showNotification("No car: see ViceHook.log");
        return;
    }
    vehiclePlateSet(car, "MY   MOD");  // also later, while you drive it
    vehiclePaintNearest(car, 1, 0xFF6A00, nullptr, nullptr, nullptr);
    vehicleHandlingSet(car, VH_HANDLING_GRIP, 1.5f);
    ENTITY::SET_VEHICLE_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&car));  // the game may clear it away again later
    showNotification("Your car is here");
}

static void scriptMain() {
    for (;;) {
        if (g_go.exchange(false)) makeCar();
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        keyboardHandlerRegister(onKey);
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
```

To make cars, see [Spawn things](cpp-world.md#spawn-things). For a list of every vehicle, part and paint with its name, see [the catalogues](cpp-game-files.md#catalogues).

"Script only" in the tables means call it from your script, not from a thread of your own or a key handler.

## Parts

Every look in GTA VI is a part with a 32-bit id: paint, rims, window tint, neon, liveries, body parts and performance parts.

| Export | |
|---|---|
| `getVehicleParts(vehicle, out, cap)` | Lists the parts a vehicle has now and returns how many, which can be more than `cap`, or -1 when it can't tell. Script only. Since 0.9.0. |
| `addVehiclePart(vehicle, part)` | Puts a part on, in place of the one in its slot. FALSE when the id is not a part. Script only. Since 0.9.0. |
| `removeVehiclePart(vehicle, part)` | Takes a part off. FALSE when the id is not a part. Script only. Since 0.9.0. |
| `vehicleModFits(vehicle, part)` | 1 when the car's model lists the part, or no model lists it. 0 when only other models do. -1 when it can't tell. Script only. Since 0.21.0. |
| `vehiclePartValue(part, field, &value)` | What a wheel part is worth: `VH_PART_RIM_SIZE`, `VH_PART_WHEEL_SIZE`, `VH_PART_WHEEL_WIDTH`, or another field of a camber, spacing or offset part by its hash. FALSE when the part has no such value. Any thread. Since 0.21.0. |

- A change shows a frame later.
- `addVehiclePart` and `removeVehiclePart` also take the presets that the game's own natives refuse, like a paint or a neon kit.
- `addVehiclePart` doesn't check that a part fits. Ask `vehicleModFits` first. A 0 there doesn't mean the part can't go on. Some cars wear parts their own model doesn't list.
- `vehicleModFits` and `vehiclePartValue` read the catalogues, so they need [vicerpf](cpp-game-files.md#what-you-need). The first call starts making them. Until they are made you get -1 and FALSE, so ask again a few seconds later.
- The rim size is the rim's share of the whole wheel, 0.5 to 0.9 on the game's rim parts. The wheel size and width are changes from the car's own wheel. They are the game's numbers, not metres: a step of 1.2 made a Banshee's wheels almost 3 times as wide.

## Paint

The game has no paint by RGB. A paint is a part that stands for one color of the game's palette.

| Export | |
|---|---|
| `paintNearest(slot, rgb, &part, &colour, &distance)` | Finds the paint nearest to `rgb` (`0xRRGGBB`) and changes nothing. Any thread. Since 0.27.0. |
| `vehiclePaintNearest(vehicle, slot, rgb, &part, &colour, &distance)` | Finds it and puts it on the car. Script only. Since 0.27.0. |

`slot` is 1 to 5, the same as Paint 1 to Paint 5 in ViceMenu. Slot 1 is the body. `part`, `colour` and `distance` tell you what it found, and each can be null. A distance of 0 is the same color. About 2 is the least an eye can see, and 100 is black against white.

An exact color of your own is a new palette entry in a vicerpf mod. [Paint](../PAINT.md) has the steps.

## Handling

| Export | |
|---|---|
| `vehicleHandlingSet(vehicle, field, value)` | Changes one number for this car only. Other cars of the model keep theirs. FALSE for a value out of range, a gear the car doesn't have, or no such vehicle. Script only. Since 0.22.0. |
| `vehicleHandlingGet(vehicle, field, &value)` | Reads one number. Script only. Since 0.22.0. |
| `vehicleHandlingReset(vehicle)` | Puts the car back on its own numbers. A null vehicle resets every car. Script only. Since 0.22.0. |

A plugin reload resets every car too. The numbers for a stock Banshee are in the table so you have something to start from.

| Field | What it does | Banshee | You can set | Since |
|---|---|---|---|---|
| `VH_HANDLING_MASS` | Mass in kg. A heavier car pulls away slower and is pushed less. | 1565 | Over 1 | 0.22.0 |
| `VH_HANDLING_TOP_SPEED` | The speed the game's AI drivers aim for, in m/s. It does not cap the car. | 74.35 | | 0.22.0 |
| `VH_HANDLING_SPEED_CAP` | The car's real top speed, in m/s. | 150 | Over 0 | 0.24.0 |
| `VH_HANDLING_TURN_CAP` | How fast the car can turn, in radians a second. | 6.28 | Over 0 | 0.27.0 |
| `VH_HANDLING_UPSHIFT` | When the gearbox shifts up. Lower shifts sooner and gains speed slower. | 0.9 | | 0.29.2 |
| `VH_HANDLING_GEAR_COUNT` | How many gears, with reverse. | 7 | Read only | 0.29.2 |
| `VH_HANDLING_GEAR_RATIO(n)` | The ratio of gear n. Gear 0 is reverse. Higher pulls harder and runs out of revs sooner. | -3.06 to 0.58 | Not 0, under 100 either way | 0.29.2 |
| `VH_HANDLING_GRIP` | Tyre grip. Lower slides more and stops later. | 1 | Over 0, under 10 | 0.29.2 |
| `VH_HANDLING_BRAKE_FORCE` | How hard the brakes are. | 0.45 | Over 0, under 10 | 0.29.2 |
| `VH_HANDLING_BRAKE_BIAS` | How the brakes are split front to back. | 0.58 | 0 to 1 | 0.30.0 |
| `VH_HANDLING_HANDBRAKE_FORCE` | How hard the handbrake is. | 0.5 | Over 0, under 10 | 0.29.2 |
| `VH_HANDLING_TRACTION_BIAS` | How the grip is split front to back. | 0.5 | 0 to 1 | 0.29.2 |
| `VH_HANDLING_LOW_SPEED_TRACTION_LOSS` | How much the wheels spin when you pull away. | 0.7 | Over 0, under 10 | 0.29.2 |
| `VH_HANDLING_STEERING_LOCK` | How far the front wheels turn, in radians. | 0.735 | Over 0, under 1.571 | 0.29.2 |
| `VH_HANDLING_WHEEL_MASS` | The mass of each wheel in kg. Heavier wheels pull away slower. | 19 | Over 0, under 1000 | 0.29.2 |

What some of them did to a Banshee in the game:

| Change | Stock | Changed |
|---|---|---|
| Speed cap 8 | | No faster than 8 m/s |
| Grip 0.5, stopping from 13 m/s | 4.9 m | 7.6 m |
| Brake force at a tenth, stopping from 13 m/s | 5.6 m | 10.3 m |
| Brake bias 0.1, stopping from 13 m/s | 5.4 m | 7.6 m |
| Handbrake at a tenth, from 13 m/s | Stopped in 14.5 m | Still rolling after 33 m |
| Forward gears at 0.6 times, speed after 3 s | 18.6 m/s | 14.3 m/s |
| Upshift 1.35, speed after 4 s | 20 m/s | About 16 m/s |
| Traction bias 0.95, distance in 4 s | 28.2 m | 4.9 m |
| Low speed traction loss at 3 times, speed after 1 s | 8.0 m/s | 3.6 m/s |
| Wheel mass at 10 times, speed after 1 s | 8.2 m/s | 5.8 m/s |
| Steering lock at half, turn in 1 s at 12 m/s | 79 degrees | 55 degrees |
| Turn cap 0.5, steered fully left | | About 28 degrees a second |

The other fields of the game's `vehiclehandling.zmt` work too, by their hash in that file. The game reads most of those only for its speed estimate and its AI drivers. `vehicleHandlingSet` returns FALSE for a field it doesn't know.

## Wheels, pedals and sirens

| Export | |
|---|---|
| `vehicleWheels(vehicle, out, cap)` | Fills a `VhWheel` for each wheel and returns how many the car has, or -1. The front wheels come first. It only reads. Script only. Since 0.29.2. |
| `vehiclePedal(vehicle, pedal, value, ms)` | Presses `VH_PEDAL_GAS` or `VH_PEDAL_BRAKE` by 0 to 1, for 1 to 200 ms, whoever is driving. For that time it replaces what the driver does with that pedal. Send it again each frame to hold it. Script only. Since 0.29.2. |
| `vehicleSirenTraffic(vehicle, on)` | Traffic treats the car as if its siren were on. `IS_VEHICLE_SIREN_ON` still says no. FALSE for no such vehicle. Script only. Since 0.29.2. |

`VhWheel` has the tyre's `radius` in metres, `rotationSpeed` in radians a second, `load` in newtons, `driveShare` (how much of the engine's drive the wheel gets) and `driven`. `rotationSpeed` times `radius` is the speed over the ground. So a wheel that spins shows here:

```cpp part
VhWheel wheels[8];
const Vehicle car = PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE);
const int count = car.valid() ? vehicleWheels(car, wheels, 8) : 0;
for (int i = 0; i < count && i < 8; i++) {
    const float ground = fabsf(wheels[i].rotationSpeed * wheels[i].radius);
    if (ground > ENTITY::GET_ENTITY_SPEED(car) + 5.0f) drawText("wheelspin", 0.45f, 0.80f, 0.03f, 0xFFB347FF, 0);
}
```

`vehicleSirenTraffic` makes no sound and no light. Cars close ahead stopped for it in our tests. They did not clearly pull over to the side. A plugin reload turns it off for every car.

## The license plate

| Export | |
|---|---|
| `vehiclePlateGet(vehicle, out, cap)` | Reads the 8 characters. `out` needs room for 9. FALSE when the plate isn't there yet. Script only. Since 0.21.0. |
| `vehiclePlateSet(vehicle, text)` | Writes 1 to 8 of A to Z, 0 to 9 and space. Lower case turns into upper case, and a short text gets spaces after it. FALSE for any other text, a vehicle that is gone, a part with a plate text that stays on, or a game build ViceHook doesn't know. Script only. Since 0.21.0. |

Since next you can set the plate of any car at any time. Before that it only worked right after `spawnVehicle`, before the game drew the plate. The game's own plates have two blanks in the middle, under the logo, like `AH3  76Y`.

Some cars have a part with a plate text of its own, like the fleet number of a police car. `vehiclePlateSet` takes that part off, so the number on the car goes too. A car you just spawned may not have that part yet, so set the text again two seconds later. The part can stay off when the game saves the car.

Don't set a plate every frame. The game can miss a text that comes right after another one.

The style of the plate is a part. Put another one on with `addVehiclePart`. The [plate notes](../research/plates.md) have the ids.

## Your own radio station

Since 0.24.0. `radioStationNow` is script only. The others only work in `scriptMain` or another function you gave to `scriptRegister`, not in a key handler or a menu callback. Your station is on the radio wheel, and plays the sound files in a folder one after another.

| Export | |
|---|---|
| `radioStationAdd(id, name, folder)` | Adds a station and returns its hash, or 0 with the reason in `ViceHook.log`. It plays WAV, MP3, FLAC, WMA, M4A and AAC files, in the order of their names. |
| `radioStationRemove(station)` | Takes it away. |
| `radioStationIcon(station, icon)` | Gives it a picture from the game's UI, by its 64-bit key. Without this it has the icon of Symphony FM. |
| `radioStationTune(station)` | Puts the player's car radio on a station, the game's or yours. 0 lets the car choose again. |
| `radioStationNow()` | The station that is picked, on or off. 0 for none. |

```cpp part
const uint32_t station = radioStationAdd("my_station", "My Station", L"C:\\Music\\My Station");
if (station) radioStationTune(station);
```

The files play while the radio is on. Before 0.28.1 they could also play with it off. A plugin's stations go when it unloads. A car that was on one of them gets its own station back. Since 0.31.0, that's also so for a car the plugin tuned to a station that isn't its own. A reload counts as an unload.

## Next

- [Spawn vehicles and peds](cpp-world.md#spawn-things)
- [Catalogues of vehicles, parts and paints](cpp-game-files.md)
- [Driving in GTA VI](../DRIVING.md)
