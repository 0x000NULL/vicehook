# Events, sounds and settings in a C++ plugin

How a plugin hears that something happened, talks to Lua mods, plays its own sound files and keeps settings. The plugin below counts how often you were wanted. It keeps the count in a file, so it goes on after a restart.

```cpp
#include <stdio.h>
#include <string.h>

#include "natives.h"

static HMODULE g_module = nullptr;
static wchar_t g_ini[MAX_PATH] = L"";

// MyPlugin.asi's own folder and name, with .ini at the end.
static void findIni() {
    GetModuleFileNameW(g_module, g_ini, MAX_PATH);
    wchar_t* dot = wcsrchr(g_ini, L'.');
    if (dot && wcslen(dot) == 4) wcscpy_s(dot, 5, L".ini");
}

static void onWanted(const char*, const char* json, void*) {
    if (!strstr(json, "\"was\":0")) return;  // {"level":2,"was":0}: only when it starts
    const int times = static_cast<int>(GetPrivateProfileIntW(L"count", L"wanted", 0, g_ini)) + 1;
    wchar_t number[16];
    swprintf_s(number, L"%d", times);
    WritePrivateProfileStringW(L"count", L"wanted", number, g_ini);
    char text[64];
    snprintf(text, sizeof(text), "Wanted %d times so far", times);
    showNotification(text);
}

static void scriptMain() {
    findIni();
    eventSubscribe(g_module, "wanted_changed", onWanted, nullptr);
    for (;;) WAIT(1000);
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

## Send events to Lua mods and other plugins

There is one event bus for everything. C++ plugins, Lua mods and Luau scripts all hear the same events.

| Export | |
|---|---|
| `eventSubscribe(module, name, handler, ctx)` | Calls `handler(name, json, ctx)` for each event with that name. `"*"` is every event. Returns an id, or 0 for a bad name or no handler. Any thread. Since 0.12.0. |
| `eventUnsubscribe(id)` | Stops that one. Any thread. Since 0.12.0. |
| `eventEmit(name, json)` | Sends an event. FALSE for a bad name or text, or when 1,024 events are already waiting. Any thread. Since 0.12.0. |

This sends an event and hears one from a Lua mod:

```cpp part
static bool once = false;
if (!once) {
    once = true;
    eventSubscribe(g_module, "mymod:hello", [](const char*, const char* json, void*) { showNotification(json); }, nullptr);
}
char json[64];
snprintf(json, sizeof(json), "{\"points\":%d}", 10);
eventEmit("myplugin:score", json);
WAIT(5000);
```

The Lua mod on the other side:

```lua
vh.on("myplugin:score", function(name, value) vh.notify("Points: " .. value.points) end)
vh.emit("mymod:hello", {from = "Lua"})
```

In Luau it is `vise.events.on("myplugin:score", function(v) ... end)` and `vise.events.emit`. See [Luau](../luau.md).

- A name is 1 to 128 bytes: letters, digits and `_ : . -`. Put your plugin's name in front, so two mods don't pick the same one. Names that start with `vicehook.` are ViceHook's own.
- The text is up to 32 KB. Write JSON, because a Lua mod gets it as a table. `nullptr` is sent as `null`.
- Events come at the start of the next frame, in the order they were sent. You also hear your own.
- A handler runs on the script thread and can call natives. It can't `WAIT`. Set a flag and do long work in `scriptMain`.
- The two strings are only good during the call. Copy what you want to keep.
- A handler that crashes is taken off, and `ViceHook.log` names your plugin.
- A reload ends your subscriptions. Subscribe in `scriptMain`.

[Timers and events in Lua](lua-timers-and-events.md) has the Lua side.

## Events

These come from ViceHook and ViceMenu. The text is `{}` where the table doesn't say more.

| Event | When | Text |
|---|---|---|
| `player_spawned` | The player has a new character, or is alive again | |
| `player_died` | The player dies | |
| `entered_vehicle`, `left_vehicle` | The player gets in or out of a vehicle | |
| `wanted_changed` | The wanted level changes | `{"level":2,"was":0}` |
| `mission_started`, `mission_ended` | A story mission starts or ends. Game build 1.0.2.1 only. Only comes while somebody subscribes to one of the two by name, `"*"` isn't enough | |
| `save_started`, `save_done` | The game writes its autosave. A save from the pause menu isn't seen | |
| `ped_dressed` | The game dressed people itself in the last frame. Only after a plugin called `pedsDressed` | `{"count":3}` |
| `phone_select` | The player chooses something on the phone. Since 0.26.0. Only after [a call that reads the phone](cpp-phone-and-hud.md#read-the-phone) | `{"focused":ID,"item":N,"home":true}` |
| `wheel_item_chosen` | The player takes an item of `wheelItemAdd` in hand. Since 0.29.2 | `{"key":N}` |
| `menu_opened`, `menu_closed` | ViceMenu opens or closes | |
| `mod_loaded` | ViceMenu loaded a Lua mod | `{"mod":"<folder>"}` |
| `mods_reloading` | ViceMenu starts to load its Lua mods again | |

Since 0.16.0 a tool can also ask ViceMenu for its whole menu. Emit `vicehook.menu.tree` with `{"id":7}`, a number you pick. ViceMenu answers with `vicehook.menu.tree.result`. That has your `id`, the `pages` with their `items` (`label`, `kind` and `value`), and in `open` the title of the page that's open. It stops at about 30,000 bytes, and `more` says how many pages were left out.

There is no event for a new ped or vehicle in the world. You can compare two calls of [`worldGetAll`](cpp-world.md#find-what-is-in-the-world), but it only lists what has a script handle. So some traffic never shows up, and a car can show up later than it was made. To hold a save, see [Know when the game saves](cpp-scripts-and-natives.md#know-when-the-game-saves).

## Play a sound file

A plugin can play its own WAV, MP3, AAC, FLAC and WMA files, up to about 12 minutes long. Windows plays them, not the game. So the game's volume settings don't change them.

| Export | |
|---|---|
| `audioPlay(path, volume, loop)` | Plays a file at a volume of 0 to 1, again and again with `loop`. Returns an id, or 0. It starts once the file is decoded. Any thread. Since 0.14.0. |
| `audioPlayAt(path, pos, range, volume, loop)` | The same at a place in the world. Any thread. Since 0.14.0. |
| `audioMove(id, pos)` | Moves a sound of `audioPlayAt`. FALSE for one of `audioPlay`. Any thread. Since 0.16.0. |
| `audioVolume(id, volume)` | Changes its volume. For a sound at a place it is the volume at that place. Any thread. Since 0.14.0. |
| `audioStop(id)` | Stops it. Any thread. Since 0.14.0. |
| `audioPlaying(id)` | 1 playing or still decoding, 0 done or failed, -1 stopped or never a sound. Any thread. Since 0.14.0. |
| `audioState(id, &samples, &volume)` | How many samples it has played and how loud it is now. Any thread. Since 0.14.0. |
| `audioError(out, cap)` | Why this thread's last `audioPlay` or `audioPlayAt` gave 0. Any thread. Since 0.14.0. |

- A file that isn't a sound gives an id but plays nothing. `audioPlaying` turns 0 and `ViceHook.log` says why.
- Windows N editions need the Media Feature Pack.
- A reload stops every sound.
- Give the whole path. The sample at the top shows how to find your plugin's folder.

## Play a sound at a place

`audioPlayAt` plays a file at a place in the world. It is loudest there and falls in a straight line to silence at `range` metres. It's heard from the game camera. This puts a sound of Windows 10 metres in front of you, and you can walk around it:

```cpp part
static int sound = 0;
const Ped me = PLAYER::PLAYER_PED_ID();
if (!sound) {
    const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me, Vector3{0.0f, 10.0f, 0.0f});
    sound = audioPlayAt(L"C:\\Windows\\Media\\Alarm01.wav", at, 30.0f, 1.0f, TRUE);
    if (!sound) {
        char why[200];
        audioError(why, sizeof(why));
        showNotification(why);
        WAIT(10000);
    }
}
WAIT(0);
```

To make it follow something, call `audioMove(sound, ENTITY::GET_ENTITY_COORDS(car, TRUE))` in each frame.

To play one of the game's own sounds, call the natives under `AUDIO::`. To replace a sound in the game's files, see [Change the game's files](cpp-game-files.md).

## Settings

ViceHook has no storage call for C++. A small `.ini` file beside your `.asi` does the job, with two functions of Windows:

- `GetPrivateProfileIntW` and `GetPrivateProfileStringW` read a value, and give your default when there is none.
- `WritePrivateProfileStringW` writes one. It makes the file when it isn't there.

`GetModuleFileNameW` with your module gives the plugin's path in the mods folder, though ViceHook runs a copy. So `MyPlugin.ini` ends up beside `MyPlugin.asi`, where the player finds it. The plugin at the top does this.

This reads a key the player can change:

```cpp part
wchar_t ini[MAX_PATH];
GetModuleFileNameW(g_module, ini, MAX_PATH);
wcscpy_s(wcsrchr(ini, L'.'), 5, L".ini");
const UINT key = GetPrivateProfileIntW(L"keys", L"open", VK_F10, ini);
char line[64];
snprintf(line, sizeof(line), "My plugin: the key is %u", key);
logLine(line);
WAIT(60000);
```

```ini
[keys]
open=121
```

- Read the file once when `scriptMain` starts, not in every frame.
- Write only when a value changes.
- Don't use the name `MyPlugin.manifest.ini`. That is the [manifest](asi-mods.md#the-manifest).
- To show the settings in ViceMenu, add a [menu page](cpp-menu-pages.md) and write the file when an item changes.

## Write to the log

| Export | |
|---|---|
| `logLine(text)` | Writes a line to `ViceHook.log`. Any thread. Since 0.1.0. |

Start the line with your plugin's name, so a player can find it. [Files and logs](files-and-logs.md) says where the log is.

## Next

- [Events and timers in Lua](lua-timers-and-events.md)
- [Menu pages from C++](cpp-menu-pages.md)
- [Phone apps, map markers and HUD messages](cpp-phone-and-hud.md)
