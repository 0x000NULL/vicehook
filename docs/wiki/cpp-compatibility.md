# Compatibility, versions and updates in C++

This page is for a plugin that has to run on more than one ViceHook and more than one game build. It shows how to check what works, how the update check goes, and how plugins made for VISE and ScriptHook VI run here.

This plugin shows a message with the ViceHook build, the game build and if three functions work here. Put it in when someone says your mod does nothing.

```cpp
#include <cstdio>
#include <string>

#include "main.h"

static const char* const kNeeded[] = {"spawnVehicle", "vehicleHandlingSet", "animSceneMake"};

static void scriptMain() {
    WAIT(5000);  // the answers are only right once the game runs
    char hook[80] = "", game[80] = "";
    getHookBuild(hook, sizeof(hook));
    getGameBuildName(game, sizeof(game));
    std::string text = std::string("ViceHook ") + hook + "\nGame: " + (game[0] ? game : "a build ViceHook doesn't know");
    for (const char* name : kNeeded) {
        const int works = getHookFeature(name);
        text += std::string("\n") + name + (works == 1 ? ": works" : works == 0 ? ": can't work here" : ": not in this ViceHook");
    }
    logLine(text.c_str());
    showNotification(text.c_str());
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

## Versions and features

Every function on this page takes any thread. The ones that give you text write UTF-8 into `out`, cut it to `cap` bytes, and return the whole length.

| Export | |
|---|---|
| `getHookFeature(name)` | If a function works in this game. 1 it works, 0 this ViceHook has it but it can't work here, -1 this ViceHook doesn't have it. Since 0.12.0. |
| `getHookVersion()` | ViceHook's version as a number, `0xMMmmpp`. 0.29.2 is `0x001D02`. |
| `getHookBuild(out, cap)` | The version, how it was built and the commit, like `0.9.1 release 1a2b3c4`. It has `dev` in place of `release` for a build someone made themselves. Since 0.9.1. |
| `getGameVersion()` | The build stamp of the game's program. 1794606036 is Xbox Series 1.0.2.1. |
| `getGameBuildName(out, cap)` | The build's name, like `Xbox Series 1.0.2.1`. Empty for a build ViceHook doesn't know. Since 0.9.1. |
| `gameStoryKnown()` | If ViceHook knows the story scripts of this build. The [story functions](cpp-scripts-and-natives.md#the-story) and story cash need that. Since 0.9.1. |

Ask `getHookFeature` from your script, once the game runs. Before ViceHook has searched the game, you get 0 for the functions that need something from it.

Don't use `getHookVersion` to decide if one function is there. Ask `getHookFeature`. Another project's build can report its own number. `getHookBuild` doesn't prove that a file is ours either. For that, see [check your download](check-your-download.md).

If your plugin can't run at all on an old ViceHook, ask for the oldest version you need: `getHookVersion() >= 0x000C00` is 0.12.0 or newer. Don't refuse newer ones.

### Run on an older ViceHook too

If your plugin calls a function that the player's ViceHook doesn't have, Windows refuses to load it (error 127). Since 0.9.1 the log and a message in the game name the missing functions.

There are two ways around that:

- Say what you need in the [manifest](asi-mods.md#the-manifest). The player gets a plain reason.
- Look the function up when you run, and do without it when it isn't there:

```cpp part
using HandlingSet = decltype(&vehicleHandlingSet);
const auto set = reinterpret_cast<HandlingSet>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "vehicleHandlingSet"));
if (set) set(PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE), VH_HANDLING_MASS, 3000.0f);
else showNotification("This part needs a newer ViceHook.");
```

The first release of every function is in [sdk/abi/exports.txt](../../sdk/abi/exports.txt).

## What stays the same

[sdk/abi/exports.txt](../../sdk/abi/exports.txt) lists every function ViceHook gives a plugin, with its first release and its declaration. A line is never removed or changed. A plugin built for 0.1.0 still loads.

[STABILITY.md](../../STABILITY.md) has the whole promise, also for structs, constants, native names and Lua. In short:

- A function keeps its name, its arguments and what it does.
- A function we retire works for at least 12 months more.
- We can't promise that a new game build works. A function that can't work there still exists, and `getHookFeature` gives 0.

If you change ViceHook itself, this checks the list against your build:

```bat
python tools/abi.py check build\Release\ViceHook.dll
```

After you add a function, run `python tools/sync.py`. It adds the line and updates the files made from `main.h`.

## Information for a bug report

All of these take any thread too.

| Export | |
|---|---|
| `supportBundle(outPath, cap)` | Makes `ViceHook-support-<date>-<time>.zip` beside `ViceHook.dll` and gives you its path. FALSE when it can't write it. Since 0.21.0. |
| `getLogPath(out, cap)` | The full path of `ViceHook.log`. Since 0.9.0. |
| `getLayerName(out, cap)` | What runs the game, like `larp`, and the files it uses. Since 0.9.0. |
| `getPatterns(out, cap)` | How many of the engine functions ViceHook looks for it found, and the names of the missing ones. Since 0.9.0. |
| `getNativeCount()` | How many natives ViceHook found in this game. Since 0.9.0. |
| `setPerfLog(on)` | TRUE writes timings to the log every 10 seconds: ViceHook's and the plugins' share of a frame, and the overlay. Since 0.9.1. Since 0.32.0 the line also counts ViceHook's own `VirtualQuery` calls. |

To see what a feature costs, call `setPerfLog(TRUE)`, use the feature for 20 seconds, call `setPerfLog(FALSE)` and read the `perf: game thread` lines.

The support zip has the versions, the list of mods, the logs, the last crash report and the settings files. The player's Windows folder shows as `%USERPROFILE%` in them. Nothing is sent. The player attaches the file to the [bug report](report-a-bug.md).

### The plugins that are loaded

| Export | |
|---|---|
| `getPluginCount()` | How many `.asi` files ViceHook tried at the last load, loaded or not. Since 0.9.0. |
| `getPluginInfo(index, name, cap, error)` | The file name of one, and why it didn't load. Returns the name's length, or -1 past the end. Since 0.9.0. |
| `getPluginTime(index, most)` | How many ms of a frame it takes, averaged over about a second. `most` is the worst frame of the last 2 seconds and can be null. -1 when it isn't loaded. Since 0.12.0. |
| `getPluginNeeds(index, out, cap)` | What its manifest asks for that isn't there. Since 0.32.0 it gives the reason for every plugin that isn't loaded. 0 when nothing is missing. Since 0.21.0. |
| `turnPluginOn(file)` | Turns a plugin that was [set aside](asi-mods.md#set-aside-after-a-crash) back on, by its file name. The next plugin load tries it. 1; 2 when it's on for this run only, because `ViceHook-setaside.txt` can't be written; 0 when it wasn't set aside. Any thread. Since 0.32.0. |
| `getModAside(id, why, cap)` | If ViceHook leaves a mod out, by its file (`Foo.asi`) or a Lua mod's folder (`scripts\foo`). 1 is set aside, 2 off for this start only, 0 it may run. The reason goes into `why`. Any thread. Since 0.32.0. |

`error` is 0 for a plugin that loaded. It's `VH_PLUGIN_SWITCHED_OFF` after [three crashes](asi-mods.md#when-a-plugin-crashes), `VH_PLUGIN_NEEDS` when its manifest asks for something that is missing or it needs a game restart, and a Windows error number otherwise. Since 0.32.0 there are two more: `VH_PLUGIN_SET_ASIDE` for a plugin that is set aside after a crash, and `VH_PLUGIN_HELD` for one that [safe mode](add-mods.md#safe-mode) or the [search for a bad mod](add-mods.md#find-the-mod-behind-a-problem) leaves out of this start.

```cpp part
for (int i = 0; i < getPluginCount(); i++) {
    char name[128], line[200];
    uint32_t error = 0;
    getPluginInfo(i, name, sizeof(name), &error);
    snprintf(line, sizeof(line), "%s: error %u, %.2f ms a frame", name, error, getPluginTime(i, nullptr));
    logLine(line);
}
```

A plugin that takes more than 5 ms of a frame is named once in `ViceHook.log`.

## The conformance plugin

`ViceHookConformance.asi` checks a `ViceHook.dll` in the game: is every function there, and do a set of them do what they should. Use it on your own build of ViceHook, or on another project's. It's a zip of its own on each [release page](https://github.com/0x000NULL/vicehook/releases) since 0.12.0.

1. Put `ViceHookConformance.asi` in the mods folder, beside `ViceHook.dll`.
2. Start the game and load into story mode.
3. Open `ViceHook-conformance.txt` beside the plugin. `ViceHook.log` has the same lines.
4. Read the last line. It's `RESULT: PASS` or `RESULT: FAIL`. Each check above it has a `PASS` or `FAIL` line of its own.
5. Delete the plugin from the mods folder.

It changes nothing in the game. Our results are in [COMPAT.md](../COMPAT.md#the-conformance-plugin).

## The update check

Since 0.21.0. It's off until the player says yes. While it's off, ViceHook doesn't go online for it at all.

With a yes, ViceHook asks GitHub for the newest release of itself and of each plugin that names a repository. It asks about 15 seconds after the game starts, and when a menu calls `updatesCheck`. This is the whole request:

```text
GET https://api.github.com/repos/OWNER/REPO/releases/latest
User-Agent: ViceHook
```

Nothing is downloaded and nothing is installed. If something is newer, the player gets one message. If GitHub doesn't answer, there's one line in `ViceHook.log`.

To have your plugin checked, put these in its [manifest](asi-mods.md#the-manifest):

```ini
[plugin]
version = 1.2.0
github = owner/repo
asset = MyPlugin-
```

- `version` is the version of this file. Raise it with each release.
- `github` is your repository. Without `version` and `github`, the plugin isn't checked.
- `asset` is how the name of your release file starts. ViceHook takes the first file that starts like that and isn't a `.sha256`.

### For a menu

ViceMenu already asks the player and shows the list. These are for a menu of your own. All of them take any thread, since 0.21.0.

| Export | |
|---|---|
| `updatesState()` | The player's answer: 1 yes, 0 no, -1 not asked yet. |
| `updatesAnswer(yes)` | Saves the answer. Only call it when the player picked one. A yes lets ViceHook go online. |
| `updatesCheck()` | Asks GitHub now. FALSE when the answer isn't yes, a check is running, or the last one was under a minute ago. |
| `updatesStatus(requests)` | 0 no check yet, 1 one is running, 2 done. `requests` gets how many requests ViceHook has made since it started. |
| `updatesList(out, cap)` | What the last check found: ViceHook first, then the plugins that name a repository. Returns how many there are. |

```cpp part
static VhUpdate list[32];
const int count = updatesList(list, 32);
for (int i = 0; i < count && i < 32; i++) {
    char line[400];
    if (list[i].newer) snprintf(line, sizeof(line), "%s: %s is out, you have %s", list[i].name, list[i].latest, list[i].current);
    else snprintf(line, sizeof(line), "%s: %s", list[i].name, list[i].answered ? "up to date" : "GitHub gave no answer");
    logLine(line);
}
```

A `VhUpdate` also has the release page (`url`), the file's name (`file`) and its SHA-256 as GitHub gives it (`sha256`), so the player can check what they download.

What the player sees is on [Update check](menu-mods.md#update-check). The setting is in [ViceHook.ini](vicehook-ini.md#updates), and the console has [`updates`](console.md#updates). An answer that an older ViceMenu saved (`checkUpdates` in `ViceMenu.ini`) is taken over once.

## VISE plugins

Since 0.13.0. A VISE plugin is an `.asi` that exports `vise_plugin_init`. Put it in the mods folder like any other plugin. ViceHook gives it VISE's plugin interface, version 1.10, and `ViceHook.log` names the plugin, its version and its author. Up to 0.35.0 it was version 1.8. Version 1.10 is there since next. A plugin built for an older version still runs. A plugin that needs a newer one stops by itself, and the log says which version ViceHook has.

| Part of the interface | What it does here |
|---|---|
| `log`, `read_log` | Go to `ViceHook.log`. `read_log` gives the last 512 lines, all as level info. |
| `register_tick`, `register_hud` | Each plugin has a script of its own. It runs the ticks and then the HUD callbacks, every frame. |
| The HUD's draw table | Draws on the overlay, in pixels of the game window. Round corners are square. There's one font, and every text weight looks the same. |
| Gradients and clips in the draw table | `draw_rect_gradient`, `push_clip_rect` and `pop_clip_rect`. Up to 16 clips can be open at once, and one more cuts nothing. Clips you leave open are closed after your HUD callback. Since next. We tried these in the game with our own test plugin. |
| Canvases in the draw table | `create_canvas`, `update_canvas`, `draw_canvas` and `destroy_canvas`: pictures the plugin makes from its own pixels. The pixels are RGBA, with the color not multiplied by the alpha. A stride of 0 means no gap between rows. VISE's header says neither, so this is how ViceHook reads them. A new canvas is see-through until its first update. A plugin can have 64 canvases, up to 4096 pixels a side and 128 MiB in all. Tinted copies count too. `create_canvas` answers 0 when it can't, and the other two answer 1 for done and 0 for not. They go when the plugin unloads. Since next. We tried these in the game with our own test plugin. |
| `invoke_native`, `resolve_native_name` | Natives by id, with up to 32 argument cells and 4 results. A name works with or without its namespace. Call them from a tick, a HUD callback or a script of the plugin. Anywhere else you get `VISE_ERR_UNAVAILABLE`. |
| `subscribe_event`, `unsubscribe_event`, `emit_event` | ViceHook's [events](cpp-events-and-storage.md#events), shared with C++ plugins and Lua mods. An event arrives on the next tick. `VISE_EVENT_EMIT_EXCLUDE_SELF` works. |
| `register_script`, `unregister_script`, `script_wait` | ViceHook scripts, up to 64. `script_wait` takes 0 to 60000 ms. In a HUD callback it answers `VISE_ERR_UNAVAILABLE`. |
| `register_key`, `unregister_key` | ViceHook's keyboard handlers. |
| `register_hook`, `unregister_hook` | [Hooks](cpp-engine.md#hook-a-game-function) on the game. The bytes you expect are checked first. |
| `is_menu_open` | 1 while ViceMenu or another plugin holds the keyboard. |
| `target_image` | The game's image, its build stamp and the build's name. |
| The menu table of `vise-menu.asi` | Its pages, actions and switches show in ViceMenu under Plugins. An item's description isn't shown. An item can't be taken away again: that answers `VISE_ERR_NOT_SUPPORTED`. Since 0.14.0. |

These answer `VISE_ERR_NOT_SUPPORTED`: `register_ui`, the pause menu entries and `invoke_interface`. ViceHook doesn't call `vise_plugin_start_early`, and the `vise.anim_pose.v1` functions aren't here.

Since 0.29.2, a VISE plugin that asks Windows for a key itself, with `GetAsyncKeyState`, also sees a key from the console's `key` line and from a pad combo under `[padkeys]` in [ViceHook.ini](vicehook-ini.md).

ViceHook runs at most 16 VISE plugins at once. One more isn't started, and the log says there's no room. On a reload, ViceHook calls the plugin's `vise_plugin_shutdown` and then takes away everything it registered. Since 0.32.0 that function can call natives. It can't wait: no frame passes in it, so a loop that waits for the game to change never ends. It doesn't run when the game exits.

A callback that crashes is dropped, and it counts toward the three crashes that switch a plugin off.

VISE's Luau scripts need `ViceLuau.asi`. See [Luau](../luau.md).

## ScriptHook VI plugins

Since 0.13.0. A ScriptHook VI plugin is an `.asi` that exports `shvi_plugin_load`. Put it in the mods folder. It gets the interface at version 1.14.

- Scripts, ticks and keys run as ViceHook's scripts and keyboard handlers. The ticks of each plugin run in a script of its own, every frame. There's room for 64 scripts, and for 16 plugins with ticks.
- Natives go by id, or by name the way these plugins write them: `0x5649` in the top 16 bits and the joaat hash of the lower-case name below.
- `input_block`, `notify`, `texture_load` and `draw_image` use ViceHook's input block, messages and overlay. `notify` shows every message for the same time, also when you ask for another. `draw_image` takes the color's alpha as the opacity.
- `ped_create` spawns a ped as [`spawnPed`](cpp-world.md#spawn-things) does.
- `game_image`, `game_find`, `game_hook` and `game_unhook` find and hook game code as [the C++ functions](cpp-engine.md) do. `game_call` calls a function with up to 12 arguments.
- `is_blocked` is 1 once ViceHook saw an anti-cheat module. ViceHook is for story mode only.

These aren't there. They answer `SHVI_E_UNSUPPORTED`, or null for a pointer:

- `global_ptr`, `static_ptr` and `entity_ptr`
- `world_get_all`
- The present callbacks
- Calls into the game's own scripts and their objects, and `game_call` with `SHVI_CALL_SCRIPT_HEAP`
- Contexts and tasks
- The subtitle and the help box

On a reload, ViceHook calls the plugin's `shvi_plugin_unload`. Since 0.32.0 that function can call natives. It can't wait: no frame passes in it, so a loop that waits for the game to change never ends. It doesn't run when the game exits.

A plugin that exports both `vise_plugin_init` and `shvi_plugin_load` starts once, as a VISE plugin.

To move a plugin's source to ViceHook, see [Move a mod to ViceHook](porting.md).

## Next

- [How an .asi mod is loaded](asi-mods.md)
- [Package and share your mod](package-and-share.md)
- [What works on which game build](../COMPAT.md)
