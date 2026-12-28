# The game's functions, fields and memory in C++

This page is for a plugin that needs more than natives: values inside the game by name, engine functions by name, hooks on game code, and safe reads and writes of memory.

This plugin shows the engine speed and the gear of the car you drive. Press K to write 1.0 to the game's snow level and K again to give it back to the weather. The number is stored and reads back, but we haven't seen it change the picture in build 1.0.2.1.

```cpp
#include <atomic>
#include <cstdio>

#include "natives.h"

static HMODULE g_module;
static std::atomic<bool> g_toggle{false};
static bool g_snow = false;

// Runs before a reload unloads the plugin: the snow level follows the weather again.
static void onUnload() {
    if (g_snow) gameFieldSet(Entity{}, "weather.snow_level", -0.01);
}

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key == 'K' && !wasDown && !isUp) g_toggle = true;
}

static void drawEngine() {
    const Vehicle car = PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE);
    double speed = 0, gear = 0, first = 0;
    if (!gameFieldGet(car, "vehicle.engine.speed", &speed)) return;  // on foot, or not in this game build
    if (!gameFieldGet(car, "vehicle.gearbox.current_gear", &gear)) return;
    if (!gameFieldGet(car, "vehicle.gearbox.first_forward_gear", &first)) return;
    char text[64];
    if (gear < first) snprintf(text, sizeof(text), "%.0f rpm  R", speed * 9.549);
    else snprintf(text, sizeof(text), "%.0f rpm  %d", speed * 9.549, static_cast<int>(gear - first) + 1);
    drawText(text, 0.05f, 0.60f, 0.03f, 0xFFFFFFFF, 0);
}

static void scriptMain() {
    unloadHandlerRegister(g_module, onUnload);
    for (;;) {
        if (g_toggle.exchange(false)) {
            g_snow = !g_snow;
            if (!gameFieldSet(Entity{}, "weather.snow_level", g_snow ? 1.0 : -0.01)) {
                char why[200];
                gameFieldInfo("weather.snow_level", why, sizeof(why));
                showNotification(why);
            }
        }
        drawEngine();
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
```

Try natives first. A native keeps its id across game updates, and the game does its own checks in it. See [natives](natives.md).

## Read and change a game field by name

A field is one value inside the game, such as a car's engine speed. An offset you write down yourself breaks with the next game update. A name doesn't: ViceHook reads where the field is out of the game's own code, and checks the bytes around it.

| Export | |
|---|---|
| `gameFieldGet(e, name, value)` | Reads a field into a double. FALSE when this game build doesn't have it, or `e` is the wrong kind of entity. Script only. Since 0.20.0. |
| `gameFieldSet(e, name, value)` | Writes it. FALSE for the same reasons. Script only. Since 0.20.0. |
| `gameFieldInfo(name, out, cap)` | Says what a field is. 1 when it works here, 0 with the reason when it doesn't, -1 for a name ViceHook doesn't know. Any thread. Since 0.20.0. |

- **A write is the raw value.** The game's own checks don't run, so a wrong number can break things or crash the game.
- The game writes some fields again itself. Set those each frame while you want your value.
- ViceHook doesn't put a field back when your plugin unloads. Do it in an [unload handler](hot-reload.md).
- A field of the world belongs to no entity. Pass `Entity{}`.
- Lua has the same fields: see [game fields in Lua](lua-game.md#game-fields).

### Vehicle fields

Pass the vehicle.

| Field | Since | What it is |
|---|---|---|
| `vehicle.top_speed_modifier` | 0.20.0 | A float. What `MODIFY_VEHICLE_TOP_SPEED` sets, without the native's limit |
| `vehicle.siren.state` | 0.20.0 | A byte. The game counts the siren as on when `state & 0x38` isn't 0 |
| `vehicle.gearbox.gear_count` | 0.28.1 | How many gears the gearbox has |
| `vehicle.gearbox.first_forward_gear` | 0.28.1 | The number of first gear. Gears count from 0 and reverse is below the first forward gear |
| `vehicle.gearbox.reverse_gear` | 0.28.1 | The number of reverse, or -1 when there is none |
| `vehicle.gearbox.current_gear` | 0.28.1 | The gear it's in |
| `vehicle.gearbox.target_gear` | 0.28.1 | The gear the automatic gearbox is changing to. It can be -1 when it isn't changing |
| `vehicle.gearbox.final_drive` | 0.28.1 | A float. The final drive ratio |
| `vehicle.gearbox.cvt` | 0.28.1 | 1 for a gearbox with no fixed gears |
| `vehicle.engine.speed` | 0.28.1 | A float. The engine's speed in radians a second. Times 9.549 is rpm. The game sets it every frame |
| `vehicle.engine.idle_speed` | 0.28.1 | The same unit, at idle |
| `vehicle.engine.redline_speed` | 0.28.1 | The same unit, at the redline |

A write to `current_gear` changes the number only. The game's gearbox isn't told.

### Ped fields

Pass the ped.

| Field | Since | What it is |
|---|---|---|
| `ped.knock_off_vehicle` | 0.20.0 | 0 to 4. What `SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE` sets. Use the native for 4, because it does more than set the number |
| `ped.locomotion.low_0` to `low_3` | 0.29.2 | Floats in metres a second. The low speed of each of the ped's four speed bands |
| `ped.locomotion.high_0` to `high_3` | 0.29.2 | The high speed of each band |

The game blends the low and high speed of a band by the ped's fitness. Band 3 should be the sprint, but we haven't tried each band in the game. A ped without movement of its own gives FALSE, and so does a car. The four bands are this ped's own copy, so other peds keep their speed. A value held for half a second in the test. The game may work a band out again when the ped changes how it moves, so set it each frame to hold it.

### Weather and season fields

Pass `Entity{}`. A weather type is a number: its place in the game's weather list, or -1 for none.

| Field | Since | What it is |
|---|---|---|
| `weather.snow_level` | 0.28.1 | A float, 0 to 1. The level `GET_SNOW_LEVEL` gives. What you write is stored and reads back, but we haven't seen it change the picture in build 1.0.2.1. -0.01 lets it follow the weather, as the game does |
| `weather.forced_type` | 0.28.1 | The weather that is forced and kept. While one is, the game doesn't run its weather cycle. After `CLEAR_WEATHER_TYPE_PERSIST` it becomes -1 a little later, not at once |
| `weather.frozen` | 0.28.1 | 1 when the weather is frozen. The game then skips its weather update |
| `weather.change_type` | 0.28.1 | The weather a timed change is going to |
| `weather.stay_after_change` | 0.28.1 | 1 when a timed change becomes the forced weather at its end. `SET_WEATHER_TYPE` with a time always sets it to 1 |
| `weather.releasing` | 0.28.1 | 1 after a timed change made with the unnamed native `_0xB271E5BC174BBA1F`, 0 after any other |
| `weather.override_type` | 0.28.1 | The override weather. `CLEAR_OVERRIDE_WEATHER` makes it -1 |
| `weather.hold_until` | 0.28.1 | A time in seconds, 0 for none. It stayed 0 in the tests |
| `weather.scripted_type` | 0.28.1 | The first type of a change by `SET_CURR_WEATHER_STATE` |
| `weather.day_offset` | 0.28.1 | The weather schedule's offset in days |
| `weather.time_offset` | 0.28.1 | A float. The schedule's offset as a part of a day |
| `weather.season_count` | 0.28.1 | How many seasons there are |
| `weather.season` | 0.28.1 | The season now, 0 winter to 3 autumn |
| `weather.season_part` | 0.28.1 | 0 early, 1 late |

### Relationship, police and inventory fields

Pass `Entity{}`.

| Field | Since | What it is |
|---|---|---|
| `relationship.value` | 0.28.1 | Jason and Lucia's relationship, 0 to 100 |
| `relationship.range_low`, `relationship.range_high` | 0.28.1 | The range the story allows now. The game's own call ignores a value outside it |
| `relationship.blocked` | 0.28.1 | 1 when the game ignores a new value |
| `police.heat_tier` | 0.29.2 | The heat that stays after the stars are gone, 0 (none) to 6 |
| `police.known_look.appearance` | 0.29.2 | 1 when the police know the player's face, hair, hat or glasses |
| `police.known_look.clothing` | 0.29.2 | 1 when they know the shirt and trousers |
| `police.known_look.vehicle` | 0.29.2 | 1 when they know the vehicle |
| `inventory.weapon_carry_limit.long` | 0.28.1 | How many long guns the player has room for |
| `inventory.weapon_carry_limit.short` | 0.28.1 | The same for handguns |
| `inventory.weapon_carry_limit.third` | 0.28.1 | The same for a third limited kind |

- The relationship fields don't exist until the story has started. A write doesn't check the range or the block.
- `police.heat_tier` only takes 0. That clears the heat, and it can't be given back. The game can bring the heat and the stars back within seconds. We saw that in a test with ViceHook 0.32.0 and don't know why yet.
- A 0 in a `known_look` field hides that icon. A 1 gives it back, and so does a plugin reload. Once the heat is cleared they read 0. While the heat is up the game shows and hides a gun icon and the ammo beside them by itself. These fields don't change that.
- The carry limits take 0 to 50, and need a player in the world. The game's own are 2 long guns, 2 handguns and 1 of the third kind. A lower number takes no weapon away. Raising them did not let the player carry more in our test. Each weapon has a fixed place on the body.

## Call an engine function by name

| Export | |
|---|---|
| `gameFn(name)` | The address of an engine function or global, or null when this game build doesn't have it. Any thread. Since 0.20.0. |

ViceHook finds each one by its bytes when the game starts, and [ViceHook.log](files-and-logs.md#vicehooklog) lists them. These are the names:

| Area | Names |
|---|---|
| HUD | `uilog.objective.set`, `uilog.objective.clear`, `uilog.hint.builder`, `uilog.subtitle.add`, `uilog.subtitle.remove`, `uilog.subtitle.data`, `uilog.notice.tip_ctor`, `uilog.notice.toast_ctor`, `uilog.notice.card_ctor`, `uilog.prompt.lookup`, `uilog.prompt.set_text` |
| Text | `text.label.lookup`, `text.label.of` |
| World | `world.pool.peds`, `world.pool.vehicles`, `world.pool.objects`, `world.pool.blips`, `entity.handle`, `entity.ref`, `pickup.resolve`, `ped.skeleton` |
| Items and money | `item.definition`, `item.lookup`, `inventory.local`, `inventory.for_each`, `inventory.ready`, `money.pay_credit`, `money.pay_out`, `shop.catalog` |
| Picture and scripts | `timecycle.vars`, `timecycle.manager`, `timecycle.push`, `script.call` |

You get an address only. What the function takes and gives back is yours to know, and a wrong call crashes the game. ViceHook already has a safe call for most of these: [HUD and phone](cpp-phone-and-hud.md), [the world and items](cpp-world.md) and [the story and scripts](cpp-scripts-and-natives.md).

## Hook a game function

A hook sends calls of a game function to yours first. ViceHook makes it with MinHook, so your plugin doesn't need a hook library.

| Export | |
|---|---|
| `patternFind(pattern, count)` | The first place in the game's code that matches bytes such as `"48 8B 05 ? ? ? ? C3"`, or null. `?` is any byte. A pattern has at least 4 fixed bytes and at most 256 in all. `count` gets the number of matches up to 16, and can be null. Any thread. Since 0.12.0. |
| `hookInstall(module, target, detour, original, expected, expectedSize)` | Hooks the function at `target`. `original` gets a pointer that calls the function as it was. Returns the hook's id, or 0. Any thread. Since 0.12.0. |
| `hookRemove(id)` | Takes a hook out. The function's own bytes come back. Any thread. Since 0.12.0. |

This one counts how often the game calls one of its functions and shows the count.

```cpp
#include <atomic>
#include <cstdio>

#include "main.h"

static HMODULE g_module;
static std::atomic<unsigned> g_calls{0};
using GameFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
static GameFn g_original;

static uint64_t detour(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    g_calls++;  // game threads run this: keep it short, and call no natives here
    return g_original(a, b, c, d);
}

static void scriptMain() {
    int matches = 0;
    void* target = patternFind("41 57 41 56 41 54 56 57 53 48 83 EC 38 48 89 D7 8B 05 ? ? ? ?", &matches);
    const uint8_t expected[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54};
    int hook = 0;
    if (target && matches == 1)
        hook = hookInstall(g_module, target, reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_original),
                           expected, sizeof(expected));
    if (!hook) {
        showNotification("No hook: this game build has other code");
        return;
    }
    for (;;) {
        char text[64];
        snprintf(text, sizeof(text), "%u calls", g_calls.load());
        drawText(text, 0.05f, 0.65f, 0.03f, 0xFFFFFFFF, 0);
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}
```

- Give `expected`: up to 64 bytes the function has to start with. When they differ, ViceHook makes no hook and says so in the log. That's how a plugin stays safe in a game build it doesn't know. Null and 0 skip the check.
- Check that a pattern matches once. Two matches mean it isn't exact enough.
- `hookInstall` gives 0 when the bytes differ, something is null, the code can't be hooked, ViceHook has stood down, or another plugin already hooked that function through ViceHook. There is one hook per function. [The log says who has it](#when-two-mods-hook-the-same-function).
- It always gives 0 for the native `PLAYER_PED_ID`, because ViceHook runs your scripts from inside it. Since 0.31.0 the log says so. To do something every frame, use a script with `WAIT(0)`.
- A reload takes your hooks out before your DLL goes. Since 0.32.0, a game thread that is in your detour at that moment can go on: `original` still works, and the old DLL stays in memory. [Hot reload](hot-reload.md#a-thread-in-your-hook) says what that costs and when ViceHook can't see it.
- Your detour has to have the function's own parameters and return type.
- ViceHook takes your hooks out before it unloads your plugin. So a [reload](hot-reload.md) is safe.
- To see the game's calls of one native, you don't need a hook. Use [nativeWatch](cpp-scripts-and-natives.md#watch-the-games-own-calls).

### When two mods hook the same function

The first plugin gets the function. The second gets 0 from `hookInstall`, so that part of it doesn't work. Since 0.38.0, `ViceHook.log` names both, once for each function:

| The log says | What it means |
|---|---|
| `b.asi can't hook game+0x12AB340: a.asi has hooked it already` | `a.asi` asked first. It says `the same plugin` when `b.asi` has the hook itself |
| `b.asi can't hook game+0x12AB340: ViceHook itself has hooked it` | ViceHook needs that function for one of its own features |
| `... the bytes there are not the ones it expects (they are a jump into a.asi)` | `a.asi` changed the function itself, without `hookInstall` |
| `... (another game build, or something changed them)` | The bytes differ and there's no jump to another file. Most often the game was updated |
| `b.asi hooked game+0x12AB340, which starts with a jump into a.asi already` | It worked, because `b.asi` gave no expected bytes. `a.asi` still gets the call when `b.asi` calls `original` |

Any other text after the address is MinHook's own reason, like `MH_ERROR_UNSUPPORTED_FUNCTION`. `memory some module allocated` means the jump goes to memory that isn't in any file, so there's no name to give. ViceHook doesn't see a change another mod makes after your hook is in.

## Read and write memory without a crash

| Export | |
|---|---|
| `memRead(address, out, size)` | Copies memory. FALSE, and no crash, when any of it can't be read. Any thread. Since 0.12.0. |
| `memWrite(address, in, size)` | Writes memory that can already be written. FALSE for code, read-only memory, and once ViceHook has stood down. Any thread. Since 0.12.0. |
| `getGameImage(size)` | Where the game's program starts in memory, and its size. Any thread. Since 0.12.0. |
| `getGameBase()` | The start alone, for any ViceHook. Since 0.1.0. |
| `gameImageSet(base, size)` | Only for a launcher that loads the game itself. It tells ViceHook where the game is. Any thread. Since 0.17.0. |

```cpp part
size_t size = 0;
uint8_t* image = static_cast<uint8_t*>(getGameImage(&size));
uint16_t magic = 0;
if (image && memRead(image, &magic, sizeof(magic)) && magic == 0x5A4D)
    logLine("the game's program is in memory");
```

- One call takes at most 64 MB.
- Don't take `GetModuleHandle(nullptr)` for the game. Under larp the process is larp's own program and the game is loaded inside it.
- A launcher calls `gameImageSet` once: after it loads ViceHook.dll, and before the first of the game's code runs. The image has to be at least 64 MB. A FALSE has its reason in the log.

## Next

- [You don't need to write this yourself](already-built-in.md)
- [Which game builds and versions a plugin works on](cpp-compatibility.md)
- [Natives](natives.md)
- [Scripts and natives in C++](cpp-scripts-and-natives.md)
