# Scripts and natives in C++

How a plugin gets a script that runs beside the game, how it calls natives, and what else it can do with the game's own scripts and saves. If you haven't built a plugin yet, start with [Your first C++ plugin](first-plugin.md).

This one shows the game's clock at the top of the screen. A second script says so each time a new hour starts.

```cpp
#include <stdio.h>

#include "natives.h"

static void clockMain() {
    for (;;) {
        char line[16];
        snprintf(line, sizeof(line), "%02d:%02d", CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES());
        drawText(line, 0.5f, 0.02f, 0.03f, 0xFFFFFFFF, 1);
        WAIT(0);  // the overlay is drawn anew each frame, so this one runs each frame
    }
}

static void hourMain() {
    int last = CLOCK::GET_CLOCK_HOURS();
    for (;;) {
        const int now = CLOCK::GET_CLOCK_HOURS();
        if (now != last) {
            char line[48];
            snprintf(line, sizeof(line), "It's %02d o'clock", now);
            showNotification(line);
            last = now;
        }
        WAIT(1000);  // once a second is enough here
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        scriptRegister(module, clockMain);
        scriptRegisterAdditionalThread(module, hourMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);  // ends both
    }
    return TRUE;
}
```

## Scripts

| Export | |
|---|---|
| `scriptRegister(module, main)` | Makes `main` a script. Any thread, `DllMain` included. |
| `scriptRegisterAdditionalThread(module, main)` | One more script for the same plugin, beside the first. Any thread, `DllMain` included. Since 0.11.0. |
| `scriptUnregister(module)` | Ends all of a plugin's scripts. Call it when your DLL unloads. Any thread. |
| `scriptWait(ms)` | Gives the frame back to the game, and goes on after at least `ms` milliseconds. 0 is the next frame. `WAIT(ms)` is the same thing. Only inside a script. |

A script is a loop that never ends and calls `WAIT` every time around. All scripts take turns on the game's own script thread. So:

- **While your script runs, the game stands still.** Long work has to `WAIT(0)` every few hundred items.
- The game ends itself after 30 seconds without a frame. `ViceHook.log` names a script that hasn't waited for 2, 15 and 25 seconds.
- Two scripts of yours never run at the same moment, so they can share variables without a lock.
- `scriptWait` does nothing outside a script: not in a key handler, an event callback or a menu callback.

For really long work, start a thread of your own and have the script pick up the answer. That thread can't call natives.

## Natives

`natives.h` has a C++ function for each native. It uses these four:

| Export | |
|---|---|
| `nativeInit(id)` | Starts a call of the native with this id. |
| `nativePush64(cell)` | Adds one 8-byte argument cell, up to 32. |
| `nativeCall()` | Makes the call and returns up to 16 result cells. They're good until the next call. |
| `nativeExists(id)` | TRUE when the running game has this native. Any thread, once ViceHook has started. Not from `DllMain`. |

You rarely call the first three yourself. `vh::invoke<R>(id, args...)` in `nativecaller.h` does it with types, and [Find a native](natives.md) shows how.

Natives work **only from a script**, or from a callback that this wiki says may call them, such as a menu item's. Anywhere else the call is refused, the answer is zeros, and the log says so once.

When a native crashes on what you gave it, ViceHook catches that. The answer is zeros and the log has the native's id. Since 0.38.0, the line also has the native's name and which mod called it. The game can still hang after such a crash, so fix the call. After three crashes in a row it isn't called again until the game restarts. A native that isn't in this build gives zeros too.

### Give a native a model's key

A model's key has 64 bits, and a `Hash` has 32. `IS_MODEL_VALID`, `REQUEST_MODEL`, `HAS_MODEL_LOADED` and 38 more natives read all 64. Since 0.40.0, `natives.h` has each of them twice: with a `Hash`, and for a 64-bit number, which goes in whole. Your compiler picks the second one when you give it a `uint64_t`:

```cpp part
const uint64_t banshee = 0x4892BE1F9E76DE37;
if (STREAMING::IS_MODEL_VALID(banshee)) {
    STREAMING::REQUEST_MODEL(banshee, FALSE);
    while (!STREAMING::HAS_MODEL_LOADED(banshee)) WAIT(0);
}
```

- **Keep the key in a `uint64_t`.** In a `Hash` it loses its upper half, and the game doesn't know that model.
- **Before that,** the key was cut to 32 bits on the way in. `vh::invoke<BOOL>(id, key)` passes it whole in every version.
- **What a native gives back didn't change.** `ENTITY::GET_ENTITY_MODEL` still gives half of the key.
- To make something from a key, use [`spawnVehicle` and the others](cpp-world.md#spawn-things). They load the model for you.

## Saves

| Export | |
|---|---|
| `holdGameSaves(ms)` | Keeps the game from saving for `ms` more milliseconds. 0 lets it save. Returns what is waiting: 1 and 2 are story saves, 4 is the autosave, 0xFFFFFFFF means it can't hold. Script only. Since 0.9.1. |
| `dropHeldSaves(bits)` | Forgets the waiting saves in `bits`, so they aren't made later. Any thread. Since 0.9.1. |
| `holdPauseSave(ms, why)` | Refuses the pause menu's Save for `ms` more milliseconds. 0 lets go. FALSE when the game's save function wasn't found, or while another plugin has hooked it. Script only. Since 0.32.0. |
| `pauseSavesRefused()` | How many pause menu saves were refused since the game started. Any thread. Since 0.32.0. |
| `autosaveRunning()` | 1 while the autosave is waiting or being written, 0 when not, -1 when ViceHook can't tell. Any thread. Since 0.9.1. |

### Know when the game saves

ViceHook sends the event `save_started` when the game's autosave starts and `save_done` when it is finished. Both have `{}` as their text. A save from the pause menu sends neither.

```cpp part
eventSubscribe(g_module, "save_started", [](const char*, const char*, void*) { showNotification("Autosaving"); }, nullptr);
eventSubscribe(g_module, "save_done", [](const char*, const char*, void*) { showNotification("Autosave done"); }, nullptr);
```

`g_module` is the `HMODULE` your `DllMain` got. `save_started` comes a moment after the save began, so it's too late to stop that save there. To stop one, hold saves before it. [Events](cpp-events-and-storage.md#events) has the rest about events.

### Hold the game's saves

Hold saves when a save made right now would be a bad one, for example while the player is another ped.

- **How long:** for the milliseconds you give, counted from the call. Each call sets a new end time. So call it every frame with a short time, like 1000. If your script stops, the hold ends by itself.
- **What is held:** the autosave and the story's own saves. A save from the pause menu isn't. For that one, [refuse it](#refuse-a-save-from-the-pause-menu).
- **What happens to a held save:** it isn't lost. ViceHook makes it at the end of the first tick after the hold ends. Two autosaves asked for during one hold become one. If the game refuses it, ViceHook tries again each tick and drops it after 10 seconds.

```cpp part
const ULONGLONG end = GetTickCount64() + 30000;
while (GetTickCount64() < end) {
    holdGameSaves(1000);  // again each frame: it ends a second after the last call
    WAIT(0);
}
const uint32_t waiting = holdGameSaves(0);  // let go: a save that waited is made now
if (waiting != 0xFFFFFFFFu && waiting & 4) showNotification("The autosave waited for you");
```

If the reason for a waiting save is gone, call `dropHeldSaves(waiting)` right after, and it isn't made.

There's one hold for everyone and the last call wins. ViceMenu uses it while [Change model](menu-player.md) is on, so don't call it then.

### Refuse a save from the pause menu

A save made while your plugin has the game in a state that can't be loaded again is a broken save. Refuse the pause menu's Save for that time, and hold the game's own saves too. Since 0.32.0.

```cpp part
const ULONGLONG raceEnd = GetTickCount64() + 30000;
while (GetTickCount64() < raceEnd) {
    holdGameSaves(1000);  // the autosave waits, and is made when the race ends
    holdPauseSave(1000, "Not saved: end the race first");
    WAIT(0);
}
```

- A refused save is **not** made later. The game leaves its save screen, and your text shows as one line at the bottom left.
- Keep the text under about 55 characters. ViceHook copies it, and null gives a plain line. The line stays 8 seconds, or until the hold ends or the plugins reload.
- Call it every frame. The time runs only while scripts run. Both holds end by themselves about a second after the last call.
- A save screen that was already open when the hold began isn't refused. Load still works.
- ViceMenu uses this one too while Change model is on, so don't call it then.

### Copies of the saves

ViceHook copies the player's saves at startup, and can put a copy back at the next start. [Files and logs](files-and-logs.md#copies-of-your-saves) has the player's side. A plugin can list the copies and ask for both.

| Export | |
|---|---|
| `savesList(out, cap)` | The copies, one JSON object per line, the newest first. Since 0.32.0. |
| `savesBackup()` | Makes a copy now. Since 0.32.0. |
| `savesRestore(id)` | Checks a copy and queues it for the next start. `id` is from the list. Since 0.32.0. |
| `savesCancel()` | Takes the queued one back. Since 0.32.0. |
| `savesState()` | What goes on now, as a `VH_SAVES_` value. Since 0.32.0. |
| `savesInfo(out, cap)` | The save folder, the queued id and what the last call did, each on its own line. Since 0.32.0. |

```cpp part
char list[8192];
savesList(list, sizeof(list));
if (savesRestore("20261222-183005"))  // an id from the list; 0: savesInfo says why
    while (savesState() == VH_SAVES_BUSY) WAIT(100);
if (savesState() == VH_SAVES_PENDING) showNotification("The copy goes in when the game starts again");
```

| State | |
|---|---|
| `VH_SAVES_OFF` | The save folder isn't known |
| `VH_SAVES_IDLE` | Nothing goes on |
| `VH_SAVES_BUSY` | Copying, checking or cleaning up |
| `VH_SAVES_PENDING` | A copy goes in at the next start |
| `VH_SAVES_FINISHING` | A start put a copy in, or stopped halfway, and the old saves aren't kept as a copy yet. It's too late to cancel |
| `VH_SAVES_ASKING` | A copy is queued, but the saves are more than a day newer than that, or the PC's clock was set back. The next start changes nothing. Ask the player, then call `savesRestore` with the same id, or `savesCancel` |

- **Ask the player before you call `savesRestore`.** It replaces all their saves.
- The saves of the running game don't change.
- Each call reads the queue file and the dates of the saves, so don't call `savesState` in every frame.
- ViceMenu's [Save backups](menu-mods.md#save-backups) page uses these calls. The restore is tested in the game on larp only.

## Is the player free

| Export | |
|---|---|
| `gameState(&known)` | What stands between the player and the game, as bits. 0 when none of the states below is on. Any thread. Since 0.32.0. |

```cpp part
phoneScreenOpen();  // once, when your plugin starts: the phone can be told from the first time it opens after that
uint32_t known = 0;
const uint32_t state = gameState(&known);
if (state == 0) showNotification("The player is free");
if ((state & ~(VH_STATE_PHONE | VH_STATE_MENU)) == 0) drawText("My HUD", 0.02f, 0.95f, 0.025f, 0xFFFFFFFF, 0);
```

Each state is a bit. The lowest bit that is set is the best one to show as the reason.

| Bit | On while |
|---|---|
| `VH_STATE_LOADING` | a loading screen is up |
| `VH_STATE_FADED_OUT` | the picture is black |
| `VH_STATE_FADING` | the picture fades in or out |
| `VH_STATE_MAP` | the map is open |
| `VH_STATE_PAUSE_MENU` | the pause menu is open |
| `VH_STATE_PAUSED` | the game is paused by anything |
| `VH_STATE_SWITCHING` | the game switches between its characters |
| `VH_STATE_CUTSCENE` | a cutscene plays |
| `VH_STATE_DEAD` | the player is dead or dying |
| `VH_STATE_SHOP_MENU` | the menu of a shop's rack is open |
| `VH_STATE_PHONE` | the phone is open. Call `phoneScreenOpen()` once first |
| `VH_STATE_MENU` | a mod's menu holds the input with `inputOwnerPush`. ViceMenu does while it is open |
| `VH_STATE_NOT_READY` | nothing says yet that the player is in the world |

- `known` gets the bits that can be told now. A bit that is missing from it means "can't tell". Pass null if you don't need it.
- With the pause menu up no script runs. A thread of your own gets `VH_STATE_PAUSED` and `VH_STATE_NOT_READY` there once the last frame is 250 ms old. It can't tell the map or the pause menu then.
- The switching, cutscene and shop menu bits come from reading the game's code. We haven't checked them in a test run yet.
- It can't say that a mission took the controls away, or that the player stands in a shop with no menu open.
- The first call starts the reading, once a frame.

Lua has [`vh.game_state()`](lua-timers-and-events.md) with a field for each state.

## Watch the game's own calls

| Export | |
|---|---|
| `nativeWatch(id, watcher)` | Calls `watcher` after each call the game's scripts make to that native, with its arguments and its answer. Script only. FALSE when it can't. Since 0.10.0. |

This counts how often the game's scripts ask for the hour:

```cpp
#include <stdio.h>

#include <atomic>

#include "natives.h"

static std::atomic<int> g_calls{0};

// Runs on the game's threads, several at once. Note what you need and return.
static void onHour(uint64_t, const uint64_t*, int, const uint64_t*) { ++g_calls; }

static void scriptMain() {
    const BOOL ok = nativeWatch(0x3D4E6E6637D30DF7ull, onHour);  // CLOCK::GET_CLOCK_HOURS
    for (;;) {
        char line[64];
        snprintf(line, sizeof(line), ok ? "Asked for the hour %d times" : "Can't watch it (%d)", g_calls.load());
        drawText(line, 0.02f, 0.05f, 0.022f, 0xFFFFFFFF, 0);
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

- A pointer argument points at the game's buffer, and the native has filled it by then. Read it, and don't write to it.
- No natives and no waiting in a watcher. A watcher that crashes is taken out.
- Up to four watchers for one native. `PLAYER_PED_ID` can't be watched.
- Calls by ViceHook and by plugins aren't shown.
- A reload forgets every watcher, so register from your script and not from `DllMain`.

To look at many natives at once, use [the call tracer](call-tracer.md).

## The game's running scripts

These work in story mode on build 1.0.2.1. All since 0.19.0.

| Export | |
|---|---|
| `scriptList(ids, hashes, cap)` | The running scripts: their thread ids and the 32-bit hash of each script's name. Returns how many are running, or -1 when it can't tell. `hashes` can be null. Script only. |
| `scriptStatics(threadId, module)` | Where a running script keeps its statics. `module` 0 is the script's own, or give the hash of a program it uses. NULL when it isn't running. Any thread, but read the memory from a script, because it changes. |
| `scriptFunctionCall(program, offset, args, argc, ret, retc)` | Calls a function inside a game script by its place in the code. `program` is the hash of a program that the game script ViceHook runs in uses, and any other gives FALSE. Up to 64 argument cells and 16 result cells. Script only. |
| `scriptNativeAs(threadId, native, args, argc, ret, retc)` | Runs one native as if that game script called it. FALSE when that script isn't running or the native crashed. Up to 32 argument cells and 4 result cells. Script only. |

```cpp part
uint32_t ids[256], hashes[256];
const int running = scriptList(ids, hashes, 256);
for (int i = 0; i < running && i < 256; ++i)
    if (const uint64_t* statics = static_cast<const uint64_t*>(scriptStatics(ids[i], 0)))
        if (statics[0] == 1) logLine("found one");
WAIT(1000);
```

`scriptFunctionCall` is the risky one. If the function crashes or doesn't come back, ViceHook refuses all later calls and you have to restart the game. Offsets change with every game build.

## The story

Build 1.0.2.1 only. Ask [`gameStoryKnown`](cpp-compatibility.md#versions-and-features) first. Work on a copy of your save.

| Export | |
|---|---|
| `getFlowState(out)` | Is the story's flow running, is it ticking, is a jump busy, and how many steps are active. FALSE when it can't be read right now. Script only. Since 0.10.0. |
| `getFlowActiveNodes(out, cap)` | The ids of the active steps. Returns how many, or -1. `out` can be null to count. Script only. Since 0.10.0. |
| `setFlowRunning(run)` | Stops the story's flow, or starts a flow it stopped itself. FALSE while a jump runs, or for a start during a mission. The log says why. Script only. Since 0.10.0. |
| `flowRun(line, out, cap)` | Runs one `flow` line of the console and gives you what it prints. Returns 1 when there was no error. Script only. Since 0.6.0. |
| `addStoryCash()` | Runs the story's own cash cheat: $250,000 more. Script only. Since 0.5.0. For other amounts use [`moneyAdd`](cpp-world.md#money). |

`ticking` is FALSE during a mission. `getFlowState` searches the game's memory each time, so ask a few times a second and not every frame. [The flow command](console-flow.md) explains what the flow is.

## Next

- [Keys, pad and mouse](cpp-input.md)
- [Events, sound and settings](cpp-events-and-storage.md): one plugin can call another.
- [Reload plugins while the game runs](hot-reload.md)
