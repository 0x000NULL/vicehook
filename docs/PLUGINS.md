# Writing plugins

For most mods a Lua mod is enough. You don't need a compiler for one. See
[Lua mods in the README](../README.md#lua-mods). A C++ plugin is for what Lua can't get to. That's the overlay, raw
engine access or your own threads.

The SDK is `sdk/inc` plus `ViceHook.lib`. Both are in the release zip under `SDK/`.

To start a plugin, copy [template/](../template/). It's also on GitHub as the template repo
[vicehook-plugin-template](https://github.com/0x000NULL/vicehook-plugin-template). It's a CMake project. It builds
`MyPlugin.asi` with its own copy of the SDK. It opens a one-item menu on F12 ("Heal me"). ViceMenu doesn't have a
menu API for C++ plugins, so the template draws its own menu.

[examples/phone-app/](../examples/phone-app/) puts an app of your own on the in-game phone. It is one plugin. It adds
the tile with `phoneAppAdd`, and draws the tile's name and its screen itself with `phoneScreenShow`. It needs no UI mod and no
game files, see [Phone tiles](#phone-tiles).

```cpp
#include "natives.h"   // includes main.h, types.h, nativecaller.h

void scriptMain() {
    for (;;) {
        Ped me = PLAYER::PLAYER_PED_ID();
        Vector3 p = ENTITY::GET_ENTITY_COORDS(me, FALSE);
        char text[64];
        snprintf(text, sizeof(text), "%.1f %.1f %.1f", p.x, p.y, p.z);
        drawRect(0.40f, 0.01f, 0.20f, 0.03f, 0x101418E0);
        drawText(text, 0.50f, 0.014f, 0.018f, 0xFFFFFFFF, 1);
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

Build it as an x64 DLL named `*.asi`. Link it against `ViceHook.lib`.

To test a plugin without the game, run it in vhsim, the plugin simulator ([sdk/sim](../sdk/sim/README.md), `SDK/sim` in
the release zip). It loads the plugin against a stand-in ViceHook.dll, runs its scripts, picks menu items and presses
keys, gives natives the values you set, and writes down each native the plugin calls. The template builds it and runs
its own test in it on every push.

Since 0.9.1, a plugin can export `void ViceHookOnLoad()` (`extern "C"`). ViceHook calls it right after loading the
plugin. It's for work that `DllMain` isn't allowed to do, like starting a process. Don't call natives in it.
`main.h` says which thread it runs on.

## Exports

An export marked "script thread only" runs from a script fiber or a keyboard handler. Called from another thread it
does nothing and returns FALSE, 0 or -1, as `main.h` says for each. The drawing calls take any thread.

| Export | |
|---|---|
| `scriptRegister(module, main)` / `scriptUnregister(module)` | a script's main runs as a fiber on the game's script update thread. Since 0.1.0. |
| `scriptRegisterAdditionalThread(module, main)` | another script for the same module, in its own fiber (Script Hook V's name); `scriptUnregister` ends them all; since 0.11.0 |
| `scriptWait(ms)` / `WAIT(ms)` | give the frame back; resume after `ms` (0 = next frame). A script holds up the whole frame until it waits, so long work (a loop over thousands of items) must wait every few hundred. The game ends itself 30 s after its last frame: its hang watchdog checks once a second that a frame went by, and after 30 checks with none it stops the game on purpose. Any stall counts, so a slow console or pipe line does too. ViceHook can't hold that off. ViceHook.log names a script that hasn't waited at 2 s, 15 s and 25 s, with the time left. Since 0.1.0. |
| `nativeInit(id)`, `nativePush64(cell)`, `nativeCall()` | call a native by its 64-bit id; `natives.h` wraps all 6,829. Since 0.1.0. |
| `nativeExists(id)` | whether the id was found in the running game. Since 0.1.0. |
| `keyboardHandlerRegister(h)` / `Unregister` | key transitions while the game has focus (Script Hook V's signature); pad buttons (also while the game is in plain view behind another program) (XInput, and SDL 3 under larp) arrive as `VK_GAMEPAD_*`. Since 0.1.0. Since next the keys a handler holds as down get their release when ViceHook's console opens, and one still held when it closes gets no new press. |
| `keyIsDown(vk)` | TRUE while that key is held, so a plugin that only asks "is W held" needs no keyboard handler. It takes a virtual-key code from 1 to 254, also a mouse button (`VK_LBUTTON`) or a pad button (`VK_GAMEPAD_A`). It still reads a key or pad button you keep from the game with `blockGameKey` or `holdGamePad`. FALSE while another program is in front, while ViceHook's console is open, for a plugin whose input owner is under another one (`inputOwnerPush`), and for any other code. TRUE also while ViceMenu is open. A pad button also counts while the game is in plain view behind another program. It is as the last frame read it, and FALSE once no frame has run for half a second (the pause menu). A key still held when the console closes reads TRUE again at once. Any thread; since next. [An example](#is-a-key-held) |
| `flowRun(line, out, cap)` | the console's `flow` command (`line` is what follows `flow`); output lines in `out`; 1 when none is an error; build 1.0.2.1, script thread only; since 0.6.0 |
| `getFlowState(&flow)`, `setFlowRunning(run)`, `getFlowActiveNodes(out, cap)` | the story flow without reading `flowRun`'s text: IsRunning, whether the runner ticks (it doesn't while a mission is in progress), whether a jump is busy, the active nodes' count and ids (-1 when it can't tell); StopFlow / StartFlow, refused while a jump runs and, for a start, while the runner doesn't tick unless `setFlowRunning` itself stopped the flow; each call searches the script heaps, so not every frame; build 1.0.2.1, script thread only; since 0.10.0 |
| `getMouseState(&mouse)` | the cursor over the game's window (`x`, `y` 0 to 1, `inside`), the buttons held and a running wheel total; it counts clicks kept from the game too; set `mouse.size` first; any thread; since 0.12.0. `blockGameInput(VH_BLOCK_MOUSE)` keeps clicks and the wheel over the game's window from it for a frame (a release whose press the game got still reaches it); since 0.12.0. `VH_BLOCK_MOUSE_POINTER` does the same, and while a layer pins the hidden cursor for its camera (larp's keyboard and mouse) it keeps mouse moves from the game too and `x`, `y` follow the mouse from the window's centre, for a pointer you draw; since 1.0.0 |
| `getPadState(&pad)` | every pad merged (XInput, and the layer's SDL 3 gamepads under larp): buttons, sticks, triggers, in `XINPUT_GAMEPAD`'s layout; script thread only; since 0.6.0 |
| `getPadKind()` | the kind of pad used last, for button prompts: `VH_PAD_XBOX`, `VH_PAD_PLAYSTATION`, `VH_PAD_OTHER`, 0 before any pad; script thread only; since 0.12.0 |
| `blockGameInput(VH_BLOCK_KEYBOARD \| VH_BLOCK_PAD_NAV)` | keep keys, or the pad's d-pad, A and B, from the game this frame (call it every frame) |
| `blockGameKey(vk)` | keep one key from the game this frame, the others still reach it (call it every frame); since 0.9.0 |
| `holdGamePad(module, owner, mask)` | keep some pad buttons, triggers or sticks from the game this frame, the rest still reach it and `getPadState` sees all of it (call it every frame). Read the pad with `getPadState`: your own `XInputGetState` call gets the cut pad, as the game does. `owner` is the name the log and `pad HOLDS` show, null for the module's file name. START can't be held; `main.h` lists the bits and the limits. Since 0.31.0 |
| `keyToText(vk, buf, n)` | the UTF-8 text a key press types with the Shift, Ctrl and Alt keys held now (what the console inserts), 0 for a key that types nothing; any thread; since 0.10.0. Since 0.31.0 it uses the keyboard layout of the game's window, before that the calling thread's |
| `getNativeCount()`, `getLayerName(buf, n)`, `getLogPath(buf, n)`, `getPatterns(buf, n)` | for a bug report: natives bound, the layer found, `ViceHook.log`'s path, which engine patterns resolved; since 0.9.0 |
| `supportBundle(outPath, cap)` | zips what a bug report needs into `ViceHook-support-<date>-<time>.zip` next to `ViceHook.dll` and gives its path: `info.txt` (versions, layer, runner, plugins, resolved patterns), `mods.txt` (each file under the mods folder with size, date and file version), the logs, the crash report if there is one, and the settings files. The Windows user's profile folder is written as `%USERPROFILE%` in them. Nothing is sent. The console's `bundle` does the same; since 0.21.0 |
| `pluginsReload()`, `getPluginCount()`, `getPluginInfo(i, buf, n, &error)` | reload every plugin as Insert does (any thread; the caller is reloaded too); the `.asi` files of the last load, each with 0 or the Windows error that stopped it; since 0.9.0 |
| `turnPluginOn(file)` | turns a plugin that was set aside after a crash back on, by its file name; the next plugin load tries it ([When a plugin crashes](#when-a-plugin-crashes)). 1; 2 when it's on for this run only, because `ViceHook-setaside.txt` can't be written; 0 when it wasn't set aside. Any thread. Since next |
| `getModAside(id, why, cap)` | whether ViceHook leaves a mod out, by its file (`Foo.asi`) or a Lua mod's folder (`scripts\foo`): 1 set aside, 2 off for this start only (safe mode or the culprit search), 0 it may run. The reason goes into `why`; any thread. Since next |
| `drawRect`, `drawText` | the 2D overlay: coordinates 0..1 of the window, colours `0xRRGGBBAA`; draw every frame. Since 0.1.0. |
| `getTextWidth(text, size)` | how wide `drawText` draws that text at that size, as a fraction of the window's width (0 until the game window is found); it changes with the window's size; any thread; since 0.10.0 |
| `getTextHeight(text, size, font)` | how high `drawText` (or `drawTextFont` in that font) draws that text, as a fraction of the window's height, from the text's `y` to the end of its last line. A line keeps room above and below its letters, so it is more than `size`. `"\n"` starts a line, but in software (Wine) a text is one line and is measured as one. 0 for an empty text, and until ViceHook has found the game window; any thread; since next |
| `createTexture(path)`, `drawImage(id, x, y, w, h, opacity)` | File images or game pictures (see below). Only ids >= 0 are valid. `h <= 0` keeps the aspect ratio. Since 0.2.0. |
| `createTextureFromPixels(bgra, w, h)`, `setTexturePixels(id, bgra, w, h)` | a picture from pixels in memory (premultiplied BGRA, row after row), no file; `setTexturePixels` gives it new ones (any size) from the next frame; up to 8192 a side; any thread; since 0.15.0 |
| `drawTextFont(text, x, y, size, rgba, align, font)` | `drawText` in font 0 Segoe UI SemiBold (drawText's), 1 Impact, 2-4 Bahnschrift (bold condensed, semibold semicondensed, light) or 5 Georgia; any thread; since 0.11.0 |
| `drawPoly(xy, n, rgba)`, `drawLine(x1, y1, x2, y2, width, rgba)` | a filled polygon of 3 to 64 points (even-odd), and a line with flat ends, `width` a fraction of the window's height (0: the thinnest line, half a pixel, or one pixel in software); any thread; since 0.11.0 |
| `beginMask(grid, w, h)`, `endMask()` | what is drawn between them shows only where a `w` x `h` opacity grid (up to 512 x 512, 0 hidden, 255 shown) stretched over the window lets it through; masks nest; any thread; since 0.11.0 |
| `drawImageAdd(id, x, y, w, h, tint)` | adds an image's light to what is under it (a glow): times the tint `0xRRGGBBSS`, `SS` 128 as is; not inside a mask; any thread; since 0.11.0 |
| `createFont(pathOrFamily, weight, italic)`, `getTextWidthFont(text, size, font)` | a font for `drawTextFont`: a `.ttf`, `.otf` or `.ttc` file (relative to ViceHook's folder) or a family installed in Windows by its name, at a weight (100 to 900; 0: the file's own, else 400) and italic; its number is 64 or more (the same one again for the same font), or -1 (`ViceHook.log` says why); up to 64; the file's font is this process's alone. `getTextWidthFont` is `getTextWidth` in any of them. Any thread; since 0.15.0 |
| `getImageInfo(id, &w, &h, &frames, &ms)`, `drawImageFrame(id, frame, x, y, w, h, opacity)` | a GIF of several frames plays when drawn with `drawImage` (and `drawImageAdd`), as browsers play it, from the first time it is drawn; `getImageInfo` gives a picture's size, frames and the length of one play (reading the file's header if it isn't decoded yet); `drawImageFrame` draws one frame, for a plugin that plays it on its own clock. Up to 64 MB of frames are kept. Any thread; since 0.15.0 |
| `preloadTextures(ids, n)`, `releaseTexture(id)` | decode textures on a worker thread before they are first drawn (up to 64 waiting), and free one (its id stays valid: drawn again, it is decoded again); any thread; since 0.11.0 |
| `showNotification(text)` | a message in the corner for a few seconds. Since 0.2.0. |
| `spawnObject(key, pos, &out)`, `spawnVehicle(key, pos, heading, &out)`, `spawnPed(key, pos, heading, &out)` | create an object, vehicle or ped from a 64-bit model key; waits a few frames, so call it from a script fiber. Since 0.3.0. |
| `mapMarkerAdd(pos, style)`, `mapMarkerAddForEntity(entity, style)`, `mapMarkerMove(id, pos)`, `mapMarkerRemove(id)`, `mapMarkerName(id, label)` | a marker of the plugin's own on the map and the minimap, at a position or following an entity (ViceHook moves it every frame); returns the game's marker id, 0 when the game made none. `style` picks the look: `VH_MARKER_WAYPOINT` (a pin, also 0), `VH_MARKER_FRIENDLY` (a blue dot), `VH_MARKER_OBJECTIVE` (a pink dot), `VH_MARKER_SAFEHOUSE`, or the joaat of another blip style name, which may draw nothing. `mapMarkerName` gives one the text of a text label as its name on the map (`label` is the joaat of the label's key). A plugin reload removes them. Script thread only; since 0.10.0 (look them up with `GetProcAddress`) |
| `eventSubscribe(module, name, handler, ctx)`, `eventUnsubscribe(id)`, `eventEmit(name, json)` | the event bus that plugins and Lua mods share. `eventEmit` queues an event, from any thread: a name of 1 to 128 letters, digits and `_ : . -`, and a UTF-8 text up to 32 KiB, JSON by convention. At the start of the next frame, on the script thread, `handler(name, json, ctx)` gets it for every subscription to that name or to `"*"`. A handler may call natives but not wait; one that faults is unsubscribed and named in the log. A reload drops a plugin's subscriptions. ViceHook raises `player_spawned`, `player_died`, `entered_vehicle`, `left_vehicle`, `wanted_changed`, `mission_started`, `mission_ended`, `save_started` and `save_done`, and since 0.29.2 `wheel_item_chosen` `{"key":N}` (the player took an item of `wheelItemAdd`'s in hand); ViceMenu raises `menu_opened`, `menu_closed`, `mod_loaded` and `mods_reloading` (main.h says what each means), and answers `vicehook.menu.tree` `{"id":N}` with `vicehook.menu.tree.result`: `{"id","pages":[{"title","items":[{"label","kind","value"}]}],"open","more"}`, its pages in order up to about 30,000 bytes (`more` counts the pages left out), and the title of the page open now. Since 0.12.0 (look them up with `GetProcAddress`) |
| `menuPageAdd(module, title)`, `menuItemAdd(page, &item)`, `menuItemSet(page, item, value)`, `menuPageOpen(page)` | pages of the plugin's own in ViceMenu > Plugins, without drawing a menu: items that are actions, toggles, choices, sliders, links to the plugin's other pages, or lines to read (`VhMenuItem`, `VH_ITEM_*`). A callback gets the new value on the script thread, as the plugin's script. A reload removes the plugin's pages. The registry is read by `menuRegistryVersion`, `menuPageList`, `menuPageInfo`, `menuItemInfo`, `menuItemUse` and `menuTakeOpen`, so another menu (Kerosene) can show the same pages. Since 0.12.0 |
| `hookInstall(module, target, detour, &original, expected, expectedSize)`, `hookRemove(id)` | an inline detour on any function (MinHook), `original` calling it as it was. With `expected` bytes the hook is made only when the function starts with them, so a plugin can't patch a build it doesn't know. One hook a function; refused while ViceHook stands down, and always on `PLAYER_PED_ID`, because ViceHook's own tick runs inside it (`ViceHook.log` says so). To run code each frame, use a script's own loop with `WAIT(0)`; to get the player's ped, call `PLAYER::PLAYER_PED_ID()`. A reload removes a plugin's hooks before its DLL goes. Since next, a game thread that is in the detour at that moment can go on: `original` still works, and the old DLL stays in memory. [Hot reload](#hot-reload) says what that costs and when it can't be seen. Since 0.12.0 |
| `patternFind(pattern, &count)`, `getGameImage(&size)` | the first match of a byte pattern (`"48 8B 05 ? ? ? ?"`, at least 4 fixed bytes) in the game's code, and how many there are (up to 16); the game image's start and size. Since 0.12.0 |
| `gameFn(name)`, `gameFieldInfo(name, out, cap)`, `gameFieldGet(e, name, &value)`, `gameFieldSet(e, name, value)` | game functions and fields by a name that stays the same from build to build ([Game functions and fields by name](#game-functions-and-fields-by-name)). A field is read out of this build's code the first time it's asked for, so on a build whose code differs it says "unavailable" and why, never a wrong address. Get and set: script thread. Since 0.20.0 |
| `inputClaim(module, owner, keys, count, label)`, `inputRelease(id)`, `inputConflicts(id, out, cap)`, `inputClaimsText(out, cap)` | say which keys or pad combo (1 to 3 virtual-key codes held together) the plugin uses. When another plugin, a Lua mod, ViceMenu, ViceHook or the running runner has the same keys, ViceHook.log says so and ViceMenu's Keys > Keys in use page shows it. It takes no key from anyone. A plugin's claims go when it's unloaded. Any thread. Since 0.20.0 |
| `getPluginTime(index, &most)` | how many ms of a frame the plugin at `index` (as `getPluginInfo`'s) takes: its scripts, keyboard handlers, event handlers and menu callbacks, averaged over about a second, and the most in one frame in the last 2 s. -1 for one that isn't loaded. One over 5 ms is named once in ViceHook.log; the console's `perf` lists them all. Any thread; since 0.12.0 |
| `memRead(address, out, size)`, `memWrite(address, in, size)` | copy memory without crashing on a bad address: FALSE, and nothing copied, when any byte isn't committed, readable memory (a guard or no-access page) or a fault happens anyway. `memWrite` writes only into data pages that are writable as they are, never code, and refuses while ViceHook stands down. At most 64 MB a call; any thread; since 0.12.0 |
| `giveWeapon(ped, key)` | give one weapon (key = joaat of the `WEAPONSPEC_*` name), as the game's weapon cheats do; waits a few frames, script fiber only; since 0.6.0 |
| `unloadHandlerRegister(module, handler)` | `handler` runs on the script thread, where natives work, just before a reload unloads the plugin: it must return within the frame (`scriptWait` returns at once in it); not run when the game exits; since 0.10.0 |
| `getVehicleParts(vehicle, out, cap)`, `addVehiclePart(vehicle, part)`, `removeVehiclePart(vehicle, part)` | the parts a vehicle has now (32-bit ids of the game's part catalogue: paint, rims, neon, body and performance parts; -1 when it can't tell), and put one on or take one off, the ones the game's add and remove natives refuse too; a change shows a frame later; script thread only; since 0.9.0 |
| `holdGameSaves(ms)`, `dropHeldSaves(bits)`, `autosaveRunning()` | keep the game's own saves waiting for `ms` more milliseconds (the free-roam autosave and `_QUEUE_SAVEGAME_OPERATION` ops 0 and 1, not a pause-menu save, see `holdPauseSave`; call it every frame); a save asked for meanwhile is made once the hold ends, unless dropped; whether the autosave is queued or being written (-1 when it can't tell). ViceMenu holds while its Change model is in use, so don't hold then; script thread only; since 0.9.1 |
| `holdPauseSave(ms, why)`, `pauseSavesRefused()` | refuse the pause menu's Save for `ms` more milliseconds (0 lets go), and how many it refused since the game started. A refused save is **not** made later: the game leaves its save screen, and ViceHook's overlay draws `why` as one line at the bottom left. The line stays 8 s, or until the hold ends or the plugins are reloaded. ViceHook copies `why`: keep it under about 55 characters (NULL gives a plain line). Load still works. Call it every frame; the time runs only while scripts run. ViceMenu holds while its Change model is in use, so don't hold then. FALSE when the game's save function wasn't found; script thread only (see [Refuse a save](#refuse-a-save)); since next |
| `nativeWatch(id, watcher)` | `watcher` is called after each call a game script makes to that native, with its arguments and result, on the game thread that made the call (several at once, beside the plugin's own script): it must return at once and call no natives; one that faults is dropped. What the tracer logs, for a plugin (since 0.10.0) |
| `phoneAppAdd(id, icon)`, `phoneAppRemove(id)`, `phoneAppShown(id)` | a tile of the plugin's own on the in-game phone's home screen, after the game's (up to 14, since 0.29.2, six before that; `icon` is the name64 of a tiled texture's name), and how many times it has been put there. The game gives the tile focus and reports `id` in `ITEM_FOCUSED`, but names and opens only its own apps. So the plugin draws the name and the screen itself with `phoneScreenShow`, as [examples/phone-app/](../examples/phone-app/) does (see [Phone tiles](#phone-tiles)). A UI mod (layout files loaded by vicerpf's mod loader) is the other way. A 15th tile is refused: `phoneAppAdd` returns FALSE and nothing is logged. `[phone] tiles=0` in ViceHook.ini refuses every tile (since next). Nothing is added when the game's app list is not as expected (`ViceHook.log` says so once; `phoneAppShown` stays 0); since 0.10.0 |
| `hudObjective(text, ms)`, `hudObjectiveClear()`, `hudObjectiveGet(buf, n)` | the game's own objective line with your words, never over one of the game's, and what the line holds now; script thread only; since 0.14.0 |
| `hudHint(title, body, seconds)`, `hudHintClear(id)`, `hudMessageStatus(id)` | the game's own hint box with your words; script thread only; since 0.14.0 |
| `hudSubtitle(text, ms)`, `hudSubtitleClear(handle)`, `hudSubtitleCount()` | a subtitle line through the game's own subtitle renderer; since 0.14.0 |
| `hudNotice(kind, text, seconds)`, `hudNoticeClear(kind, id)` | a tip or a toast of the game's own HUD with your words; script thread only; since 0.14.0 |
| `hudPrompt(text)`, `hudPromptFor(text, action)`, `hudPromptPressed(h)`, `hudPromptShown(h)`, `hudPromptDelete(h)` | a prompt of the game's own (a button and your label) and whether it was pressed; `hudPromptFor` puts it on another button (`joaat("INPUT_CONTEXT_B")`, `_X`, `_Y`), so several make a choice (since 0.16.0); script thread only; since 0.14.0 |
| `textLabelSet(label, text)`, `textLabelClear(label)`, `textLabelGet(label, out, cap)` | the text the game shows for a text label (its 32-bit hash), the game's own labels too: set it, change it while it shows, give the game's text back; read what the game would show now. Up to 896 labels for all plugins together, 511 bytes each (since next; 256 before): one more is refused, and `ViceHook.log` says so once. A plugin's go when it reloads. `[text] labels=0` in ViceHook.ini refuses every label (since next); any thread; since 0.16.0 |
| `pauseRowAdd(label, text, fn, ctx)`, `pauseRowRemove(id)`, `pauseRowInfo(id, &info)`, `pauseRowPass(id, pass)` | a row of your own in the game's pause menu, below Settings (4 rows in all): picking it runs `fn`, then opens the game's alert page with your label and text. `pauseRowPass(id, TRUE)`, called from `fn` or before, sends the pick on to the game instead: no page, and the game opens Settings (since 0.29.2). It shows from the next time the game reads the pause menu's layout (when the pause menu first opens in a run), so add it from `ViceHookOnLoad` to have it from the start; since 0.28.1 |
| `alertOpen(heading, body, buttons)`, `alertUpdate(id, heading, body, buttons)`, `alertPoll(id)`, `alertState(id)`, `alertClose(id)` | the game's alert page with text of your own, over the game or the pause menu: a heading, a body of up to 4095 bytes and 1 to 4 buttons (one label per line in `buttons`). A press closes the page, and `alertPoll` gives the slot of the last press (1 to 4, 0 for none, -1 for no such page) once; nothing calls into your plugin, so ask from your tick. 8 pages at a time from all plugins; a page goes when its plugin is unloaded; since 0.29.2 |
| `mapMarkerSprite(id, sprite)`, `mapMarkerColour(id, colour)`, `mapMarkerScale(id, scale)`, `mapMarkerInfo(id, &info)` | a marker's icon, colour and size, and what the game holds for it (style, sprite, filter row, size); the filter row comes with the style; since 0.14.0. The colour is a `VH_MARKER_COLOUR_*` (red, green, light blue, yellow, gold, orange, purple, pink, white, grey) and works since 0.17.0. The size is a multiple of the sprite's own (above 0, up to 10) and stays when the sprite changes; it works since next, before that `mapMarkerScale` gave TRUE and changed nothing |
| `worldGetAll(kind, out, cap)` | the peds, vehicles, objects or pickups the game has now (`VH_WORLD_*`), from the game's own entity pools and pickup list, as handles natives take; returns how many (call with `cap` 0 to count). Only what has a script handle is listed: what a mod spawns has one, some traffic and nearly all of the world's own objects don't. Script thread only; since 0.14.0 |
| `worldGetNear(kind, &pos, radius, out, cap)` | the peds, vehicles or objects within `radius` metres of `pos`, nearest first; returns how many there are, which can be more than `cap` (`cap` 1 gives the nearest). 0 is none, -1 a bad argument or a game build without it. The distance is in 3D and the player is in the ped list. Lists only what has a script handle, so "cars near me" can miss some traffic. Objects have the most to go through, up to 27,500: call it once a frame and keep the list, not in a loop. Script thread only; since next |
| `poolCapacity(kind, &used, &max)` | how full the ped, vehicle or object pool is, by the pool's own count. A full pool isn't the limit a script meets first: what a script makes it owns, and on build 1.0.2.1 `spawnVehicle` stopped at 98 cars and `spawnPed` at 120 peds (the ped pool had about 370 of 600 slots free), until each was let go with `SET_VEHICLE_AS_NO_LONGER_NEEDED` or `SET_PED_AS_NO_LONGER_NEEDED` (then 180 cars, the pool at about 655 of 700, and 300 peds without a stop); any thread; since 0.21.0 |
| `scriptSpawnCount(kind, &count, &limit)` | how many peds, vehicles or objects the calling script owns (the mission entities it made) and the limit the game stops it at: 120 peds, 98 vehicles, and 0 for objects (no stop was seen at 200). The player's own ped is not counted. Every plugin runs in the one game script thread ViceHook is in (thread 7 in the test run), so the count is all plugins' spawns together. `spawnVehicle` and `spawnPed` refuse at the limit at once and write the count to ViceHook.log, where before they waited about 18 s and failed. Letting one go (`SET_VEHICLE_AS_NO_LONGER_NEEDED`, `SET_PED_AS_NO_LONGER_NEEDED`) or deleting it takes it off the count. Script thread only; since 0.22.0 |
| `scriptSpawnCounts(out, cap)` | every game script thread that owns a mission entity, as `VhScriptSpawns`: its thread id, its script's name hash, and how many vehicles, peds and objects it owns (the game's own scripts too). Returns how many threads (a cap of 0 only counts), or -1 off a script thread. Script thread only; since 0.22.0 |
| `vehiclePlateGet(vehicle, out, cap)`, `vehiclePlateSet(vehicle, text)` | read the text on a car's license plate and give a car its own. The text is 8 characters; the game's own plates read like `AH3  76Y`, the two blanks in the middle sitting under the plate's logo, and `out` needs room for 9. `vehiclePlateSet` takes 1 to 8 of A to Z, 0 to 9 and space (lower case is made upper, short text is padded with spaces on the right), and only works until the game draws the plate, about a second after the car is made: call it right after `spawnVehicle` returns. For a plate that is drawn already it returns FALSE and the plate stays as it was. The style of the plate is not settable. How it works: [research/plates.md](research/plates.md). Script thread; since 0.21.0 |
| `updatesState()`, `updatesAnswer(yes)`, `updatesCheck()`, `updatesStatus(&requests)`, `updatesList(out, cap)` | the opt-in update check (see Update check above): the answer in `ViceHook.ini`, a pass over GitHub's releases for ViceHook and the plugins whose manifest names a repo, the number of requests made (0 with the check off), and what was found as `VhUpdate` rows (name, current and latest version, release file, full SHA-256, release page). Nothing is downloaded. Any thread; since 0.21.0 |
| `giveItem(ped, item, count)` | give a ped `count` of an inventory item by the joaat of its name, as `giveWeapon` gives a weapon. It is the game's weapon give, so it takes the items the game's weapon table has and turns down a clothing piece or an item `itemInfoAdd` made (give those through an award: `awardAdd`, `itemAwardGrant`); TRUE only when the ped got it, a weapon it hadn't had or more of the item (FALSE when the game turned the give down or the item didn't reach the ped; through 0.19.0 those were TRUE too); script fiber only; since 0.14.0 |
| `itemCount(ped, item)` | how many of an inventory item a ped has, by the joaat of its item id (not its text label's); a clothing piece the player owns (in the wardrobe) counts 1 or more; -1 when it can't be read; script thread; since 0.19.0 |
| `itemAwardGrant(award)` | grants an award (joaat of its name) into the player's inventory the way the game's scripts do: its items come in, its unlocks open, and they stay with the save. Clothing comes this way (one award gives a set of pieces). Its transaction id, or 0 when the game's checks refuse it; script fiber only; since 0.19.0 |
| `shopItems(shop, out, cap)`, `shopItemAdd(shop, item, category)`, `shopItemRemove(shop, item, category)` | a shop's item list as the game answers whether a shop offers an item: read it as (item, category) pairs, put an item in under a category, take one out (category 0: under any). `shop` is a shop key of catalog_shop_sp (the gun counter is 0x15812A9B); changes last until the plugins reload or the game loads its item catalogue again (make them again then; `shopItems` shows whether they are in, and ViceHook.log says so at the next change). While the catalogue is still loading, add and remove are FALSE and `shopItems` is -1. Each new list stays in memory until the game closes, and a session has room for 4096 over all shops. After that `shopItemAdd` returns FALSE when it needs a new one and ViceHook.log says why; taking out still works. The same item in and out again uses the same lists. Example: `shopItemAdd(0x15812A9B, 0xF591E1D5, 0x11A918CA)` puts a gun of another shop on the gun counter; script thread; since 0.19.0 |
| `wheelItemAdd(key)`, `wheelItemRemove(key)`, `wheelItemHas(key)` | an item of the mod's own in the player's weapon wheel, by its catalogue key (a weapon copy the mod's catalogue adds, research/weapon-wheel.md). Add gives it and keeps it there: when the game takes it away, as it does at the session start, ViceHook gives it again. Remove takes it out and is TRUE once it's gone; off a script fiber it's FALSE and ViceHook's own script takes it out a moment later. The plugins' reload takes them out too. An item the player had already is never taken. Add only from a script fiber; the others script thread; since 0.29.2 |
| `animSceneMake(scene, origin)`, `animSceneRelease(id)`, `animSceneBind(id, entry, entity)`, `animSceneStart(id)`, `animSceneEnter(id, ped, entry)`, `animSceneState(id, &state)`, `animSceneSet(id, var, kind, value)`, `animSceneGet(id, var, kind, &value)`, `animSceneList(out, cap)` | the game's anim scenes (`.zas` files), each a state machine with variables of its own that plays peds through its states. `scene` is the joaat of the file's name, as `scripted@activities@gym@squat`, and `origin` is x, y, z and heading, or NULL for the file's own place. `animSceneMake` returns an id, or 0 with the reason in `ViceHook.log`. To play a ped: `animSceneStart`, wait until `animSceneState` has bit 2 (playing; bit 0 is loaded, bit 1 started, -1 no such scene), then `animSceneEnter` walks the ped in under one of the scene's entries, usually `joaat("ped")`. `animSceneBind` puts an entity in before the start, as the game's scripts do, but we have not seen it play a ped. A variable goes by its name's hash and its kind: `VH_SCENE_BOOL`, `VH_SCENE_INT`, `VH_SCENE_FLOAT` or `VH_SCENE_HASH`. ViceHook holds a scene until `animSceneRelease` or until the plugin is unloaded, 16 at most for all plugins together. Script thread only: on another thread every one but `animSceneList` is refused, `animSceneMake` gives 0, `animSceneState` -1 and the others FALSE, and `ViceHook.log` says it once for each. A scene your own thread can't release goes when the plugin is unloaded. Since 0.30.0 |
| `scriptList(ids, hashes, cap)`, `scriptStatics(thread, module)` | the game's running scripts: thread ids and script name hashes (`hashes` may be NULL), how many run; a running script's statics block for one of its programs (`module` 0 for its own, else a program it imports), NULL for a thread that isn't running; build 1.0.2.1, script thread only; since 0.19.0 |
| `scriptFunctionCall(program, offset, args, argc, ret, retc)` | call a function of a program the script ViceHook runs in imports (`program` is its hash), at a code offset; FALSE for a program it doesn't import; build 1.0.2.1, script thread only; since 0.19.0 |
| `scriptNativeAs(thread, native, args, argc, ret, retc)` | run a native as another running script, so the natives that read "this script" (its statics, its id, what it owns) answer for that one; FALSE for a thread that isn't running; build 1.0.2.1, script thread only; since 0.19.0 |
| `streamFiles(type, out, cap)` | the loose streamed files the game registered through vicerpf's mod loader (0.2.2 or newer): name, the game's hashes, streaming index, and whether each replaced a game file or was added; `type` `VH_STREAM_CLIP_DICTIONARY` (67) lists the custom clip dictionaries, 0 every type; -1 without that loader; any thread; since 0.19.0 |
| `vehicleHandlingSet(vehicle, field, value)`, `vehicleHandlingGet(vehicle, field, &value)`, `vehicleHandlingReset(vehicle)` | one car's handling, not its model's. `VH_HANDLING_MASS` is the car's mass in kg (1565 for a banshee): a heavier car pulls away slower and is pushed around less, and the other cars of its model keep theirs. The game sets a car's mass again every frame while someone drives it, so ViceHook hands the game the set mass there too. The other fields are the values of the game's `vehiclehandling.zmt`, by their hash there (the file names them by hash only), and setting one gives the car its own copy of its model's handling. The game reads most of that copy only for its speed estimate and its AI driving tasks: `VH_HANDLING_TOP_SPEED` (74.35 m/s for a banshee) changes `GET_VEHICLE_ESTIMATED_MAX_SPEED` and the speed an AI task given after it aims for, but doesn't cap the car. `VH_HANDLING_UPSHIFT` (hash `0x138D6563` in the file) does change how the car drives: it's the point the gearbox shifts up at, 0.9 for a banshee. Lower, the car shifts up sooner and gains speed slower; at 1.35 it stays in its gear and tops out about 16 m/s in a 4 s pull from standing, where a stock banshee reaches 20. `VH_HANDLING_SPEED_CAP` does: it's the car's own top speed in m/s (150 on every car read so far), held each frame like the mass, and a car capped at 8 drives no faster than 8 m/s. `VH_HANDLING_TURN_CAP` is how fast the car can turn, in radians a second (6.28 for a banshee), held the same way: capped at 0.5, a car steered fully left turns about 28 degrees a second. `VH_HANDLING_GEAR_COUNT` is how many gears the car has, reverse included (7 for a banshee), and can't be set. `VH_HANDLING_GEAR_RATIO(n)` is gear n's ratio, from 0, reverse (-3.06 on a banshee), to the count less 1 (0.58). They're the car's own, so nothing is copied. Lower forward ratios gain speed slower: at 0.6 times a banshee reached 14.3 m/s in 3 s where a stock one reached 18.6. Higher ones pull harder off the line and run out of revs sooner. `VH_HANDLING_GRIP` is the car's tyre grip (1 for a banshee), on each of its wheels: set, it goes on every wheel and is held each frame; read, it's the first wheel's. Lower slides more and stops later: at 0.5 a banshee slid at 17.6 m/s in a turn at 22 m/s where a stock one slid at 3.1, and took 7.6 m to stop from 13 m/s against 4.9. `VH_HANDLING_BRAKE_FORCE` (0.45 for a banshee) and `VH_HANDLING_TRACTION_BIAS` (0.5) are in the car's own copy of its model's chassis record, which every car has, so nothing is copied. A lower brake force stops later: at a tenth a banshee braking from 13 m/s took 10.3 m to stop where a stock one took 5.6. The traction bias is the split of grip front to back, 0 to 1: at 0.95 a banshee barely pulled away, 4.9 m in 4 s where a stock one went 28.2. `VH_HANDLING_LOW_SPEED_TRACTION_LOSS` (0.7), in the same record, is how much the wheels spin pulling away: at 3 times a banshee was at 3.6 m/s 1 s after a full-throttle start where a stock one was at 8.0. `VH_HANDLING_STEERING_LOCK` (0.735 for a banshee) is how far the front wheels turn, in radians: at half a banshee steered fully left at 12 m/s turned 55 degrees in 1 s where a stock one turned 79. `VH_HANDLING_HANDBRAKE_FORCE` (0.5) is the handbrake's strength: at a tenth an empty banshee on the handbrake from 13 m/s went 33 m without stopping where a stock one stopped in 14.5. `VH_HANDLING_WHEEL_MASS` (19) is each wheel's mass in kg: at 10 times a banshee was at 5.8 m/s 1 s after a full-throttle start where a stock one was at 8.2. `VH_HANDLING_BRAKE_BIAS` (0.58) is the split of the brakes front to back, 0 to 1, in the same record: at 0.1 a banshee braking from 13 m/s took 7.6 m to stop where it took 5.4 stock. `vehicleHandlingReset` puts a car (or every one, given a null vehicle) back on its own values, and so does a plugin reload. FALSE for a field ViceHook doesn't know, a mass of 1 kg or less, a cap of 0 or less, a gear past the car's count, a gear ratio of 0 or one of 100 or more either way, setting the gear count, a grip of 0 or less or of 10 or more, a brake force, low-speed traction loss or handbrake force of 0 or less or of 10 or more, a brake bias outside 0 to 1, a steering lock of 0 or less or of a quarter turn (1.571) or more, a wheel mass of 0 or less or of 1000 or more, or a traction bias outside 0 to 1. Script thread; since 0.22.0 (`VH_HANDLING_SPEED_CAP`: since 0.24.0; `VH_HANDLING_TURN_CAP`: since 0.27.0; `VH_HANDLING_UPSHIFT`: since 0.29.2, and its hash works on older ones; the gear fields, `VH_HANDLING_GRIP` and the chassis fields: since 0.29.2; `VH_HANDLING_BRAKE_BIAS`: since 0.30.0) |
| `vehicleSirenTraffic(vehicle, on)` | traffic treats the car as if its siren were on. It puts the car on the game's siren list, the list a real siren joins, so ambient drivers close ahead of it run the game's give-way check for it. In our runs that check said yes only with it on, and the cars it said yes for stopped, but a clean pull-over to the side isn't shown yet. The siren doesn't sound or light, and `IS_VEHICLE_SIREN_ON` stays 0. It's `SET_VEHICLE_ACT_AS_IF_HAS_SIREN_ON`, and a plugin reload turns it off for every car still on. FALSE for no such vehicle. Script thread; since 0.29.2 |
| `catalogGet(kind, out, cap)`, `catalogGetError(out, cap)` | the game's catalogues as JSON: weapons, vehicles, peds, clothing, kits, vehicle parts, paints and shop items, one object each with a `key` that stays the same across runs (8 hex digits for an item or part, 16 for a model), its text `label`, and its `name` in the language the game shows now (`slot` too for parts and paints). vicerpf 0.7.0 or newer reads them from your own game files the first time, a few seconds, and they are kept per game build in `%LOCALAPPDATA%\ViceHook\cache\catalog`; 0 until then. Any thread; since 0.21.0 |
| `paintNearest(slot, rgb, &part, &colour, &distance)`, `vehiclePaintNearest(vehicle, slot, rgb, &part, &colour, &distance)` | paint by RGB, to the nearest colour the game has. The game has no custom RGB: a paint is a part that stands for one palette colour, and a colour of your own is a palette entry added through vicerpf's mod loader (docs/PAINT.md). `slot` is 1 to 5 (Paint 1 to Paint 5; slot 1 colours the body), `rgb` is `0xRRGGBB`; the call finds the paint part of that slot whose colour is nearest (CIE76 delta E) and the second one also puts it on the car. `part`, `colour` (`0xRRGGBB`) and `distance` (0 the same colour, about 2 the least an eye tells apart, 100 black against white) may be null. Slots 1 to 3 hold 250 colours, slot 4 59 and slot 5 21, from build 1.0.2.1's files. `paintNearest` any thread; `vehiclePaintNearest` script thread only; since 0.27.0 |
| `vehicleModFits(vehicle, part)`, `vehiclePartValue(part, field, &out)` | whether a part (an id from `getVehicleParts`, or one from `catalogGet`) suits a car, and what a wheel step is worth. `vehicleModFits` is 1 when the car's own model names the part in its metadata or no model names it (a tyre, a paint), 0 when only other models name it (a roof siren on a banshee; a car can also wear parts that many models name and its own list doesn't, which read 0 too, so 0 means "not in this model's list", not "can't be put on"), and -1 when it can't tell (not a vehicle, a part the catalogue doesn't have, the catalogue not made yet: the first call starts it). A wheel step counts as named, so a rim step fits only the models that offer it. `addVehiclePart` doesn't check this, and `removeVehiclePart` takes off a part `addVehiclePart` put on. `vehiclePartValue` gives a wheel step's value by field: `VH_PART_RIM_SIZE` (the rim's share of the wheel, about 0.5 to 0.9), `VH_PART_WHEEL_SIZE` and `VH_PART_WHEEL_WIDTH` (changes from the car's own size, mostly -0.2 to 0.3, a few up to 1.2; a bigger number is a bigger wheel: in game the 1.2 wheel size step made a banshee's wheels about 2.8 times as wide as stock, so the unit is not metres of radius), and the camber, spacing and offset fields; FALSE when the part has no such value. The numbers are the game's data as it is. Both read the catalogues vicerpf 0.7.0 or newer makes, as `catalogGet` does. `vehicleModFits` on the script thread, `vehiclePartValue` any thread; since 0.21.0 |
| `phoneHomeGeneration()` | a counter that changes each time the phone's home list is rebuilt (the phone was opened again) or one of its tiles changes (a badge came or went), so a plugin can tell a new grid from the same one. 0 and up, -1 when this game build's phone isn't known or the first call isn't on the script thread (it starts the looking, as `phoneHomeApps`). Since 0.28.1. |
| `phoneHomeStatus(ids, flags, cap)` | the game's tiles on the phone's home screen with their flags words, copied together so an id always has its own flags: up to `cap` of each, the order of `phoneHomeApps`, and how many tiles there are (count with `cap` 0). Bit 0 of a flags word (`VH_PHONE_TILE_BADGE`) is the red notification dot on the tile; the other bits are not known. 0 until the phone has been opened, -1 when this game build's phone isn't known or it isn't the script thread (the first call starts the looking, as `phoneHomeApps`). The phone's wallpaper is the UI store picture with key `c58e8a5d46542b25` on build 1.0.2.1, which `uiPictureSwap` answers like any other (set it before the phone is opened). Since 0.27.0. |
| `phoneContacts(out, cap)`, `phoneSims(out, cap)`, `phoneSimThreads(sim, out, cap)` | the phone's contacts and SIMs from the game's own tables; each character's phone has its own SIM. `phoneContacts` copies up to `cap` `VhPhoneContact`s (`contact`, the joaat of the contact's name; `sims`, the first 4 SIMs it is on; `simCount`, how many there are, up to the 8 the game keeps) and gives how many there are (count with `cap` 0). `phoneSims` copies `VhPhoneSim`s the same way (`sim` its id; `lead` the joaat of the character whose phone it is, such as `"player_jason"` or `"player_lucia"` (the test save has a third SIM with no threads, whose name isn't known), 0 when that can't be read; `newest` the newest thread on it). `phoneSimThreads` copies the threads on one SIM's phone, newest first, the order its Messages app lists them in, and is -1 when the SIM isn't one of the phone's. A thread can be on both phones. -1 as `phoneThreads`. The tables are found with the message store and kept until it moves. Script thread, build 1.0.2.1. Since 0.29.2. |
| `phoneReminders(out, cap)` | the reminders card on the phone's home screen as the phone last showed it: up to `cap` `VhPhoneReminder`s (`source`, a message thread's hash, a social media account's id or a news item's id; `title` and `action`, text labels, `action` 0 for none; `kind`, `VH_REMINDER_TEXT`, `VH_REMINDER_SOCIAL`, `VH_REMINDER_NEWS` or 0) and how many there are (count with `cap` 0). The game builds the card each time the phone opens and drops it when it closes, so this is a copy ViceHook takes while the home screen is up: 0 until the phone has been opened, then the copy from the last time it was open. -1 as `phoneHomeApps`; the first call starts the looking. Build 1.0.2.1. Since 0.30.0. |
| `phoneCall(out)` | the call on the phone: 1 while there is one, 0 when there isn't, -1 when it can't be read (`out` is then left alone; it may be null). `out` is a `VhPhoneCall`: `state`, `VH_CALL_NONE`, `VH_CALL_RINGING`, `VH_CALL_DIALING`, `VH_CALL_TALKING` or `VH_CALL_ENDED`; `contact`, as in `phoneContacts`; `direction`, `VH_CALL_INCOMING` or `VH_CALL_OUTGOING`; `end`, how it ended, `VH_CALL_HEARD` (to the end), `VH_CALL_NOT_ANSWERED` (declined, or nobody answered) or `VH_CALL_HUNG_UP`, 0 until then; `set` and `conversation`, what is said; and the game's own `handle`, `phase` and `flags`. An ended call stays there until the next one starts. The first answer starts the watching, which then follows every tick, so an end between two reads is usually still told of. When the game moves its call data in between, ViceHook only looks for it again on the next read, and an end can be missed. When one call replaces another, the old one is ended for one tick and the new one shows on the next. A call the game has queued reads as no call until it starts. While the phone dials and the game has no call yet, `handle`, `set` and `conversation` are 0. The game can still make a call for a contact who had none waiting: it did after about 11 s in both tests. By the game's scripts a dial that never gets a call ends as `VH_CALL_NOT_ANSWERED`. `reserved` is 0 for now. Dialing, talking and `VH_CALL_HEARD` were seen in game; ringing, incoming calls and the other two ends come from the scripts and haven't been seen yet. It only reads, it does not start, answer or end a call. Script thread, build 1.0.2.1. Since next. |
| `phoneMessageState(message)` | a message's flags word as the game keeps it, -1 when the key isn't one of the player's messages or the state can't be read. `flags & 0xFF000` is 0x1000 unread or 0x2000 read; `flags & 0xFF0` the reply state, 0x10 none due, 0x20 waiting for a reply, 0x40 replied; `flags & 0xF` the reply picked, 1 to 3; `flags & 0xF00000` is 0x400000 for a message that asks for a reply. Script thread, build 1.0.2.1. Since 0.29.2. |
| `phoneThreads(out, cap)`, `phoneMessages(thread, out, cap)` | the player's text message threads from the game's own store. `phoneThreads` copies up to `cap` `VhPhoneThread`s (`thread` hash, `messages` count, `newest` key, 0 for an empty thread, and `unread`, how many of its messages the player hasn't read, -1 when the read state can't be read) and gives how many there are (count with `cap` 0). They come newest first, the order the Messages app lists them in. The list holds both leads' phones, and the app shows the threads of the lead you play. `phoneMessages` copies a thread's message keys, oldest first, the same way. A key is the message's text label, so `textLabelGet` gives its text. -1 when the store can't be read (a game build other than 1.0.2.1, before the story has loaded it, or not the script thread), or for `phoneMessages` when there is no such thread. The first call looks through the game's memory for the store, which took under 0.1 s on the test save. Later calls read it where it was found and look again only when it has moved, as after a save loads. Since 0.29.2. |
| `phoneHomeApps(out, cap)`, `phoneFocusedApp()` | reads the phone's home screen. `phoneHomeApps` copies the ids of the game's own tiles (the joaat of names such as `"camera"`; tiles added with `phoneAppAdd` are left out) into `out`, at most `cap`, and returns how many there are, so call it with `cap` 0 to count. 0 until the phone has been opened, -1 when this game build's phone isn't known or it isn't the script thread. `phoneFocusedApp` is the id of the tile that last had focus on the home screen (it stays on it while the phone is in an app), 0 for none. The first call of either starts the looking (script thread): it puts two watchers on the game's UI natives, which stay until the plugins reload; each look costs a few reads of the game's memory. Once it has, the event `phone_select` with `{"focused":id,"item":n,"home":bool}` comes each time the player chooses an item of the phone. Since 0.26.0. |
| `phoneScreenShow(layer)`, `phoneScreenOpen()` | draws a layer you recorded (`layerBegin` and `layerEnd`) on the in-game phone's own screen, over what the game draws there while the phone is open. The screen is 512 x 1024 pixels: `x` and `y` run 0 to 1 across and down it. A colour that isn't opaque lets the game's screen show through. One layer at a time, the last one wins. `phoneScreenShow(0)` gives the game's screen back; it returns FALSE for a layer that isn't there or when the phone can't be drawn on here (ViceHook.log says why). `phoneScreenOpen()` is TRUE while the phone is open, and the first call starts the looking. Since 0.24.0. |
| `thumbGet(kind, key, size)`, `thumbGetError(out, cap)` | a small square picture of a vehicle, a weapon or an animal for a menu or a shop: `kind` is `"vehicle"`, `"weapon"` or `"ped"` (animals so far: for a person vicerpf says why it can't yet, and `thumbGetError` gives that) and `key` the one `catalogGet` gives, `size` 16 to 1024 pixels. vicerpf writes the model from your own game files and ViceHook draws it, three-quarter from the front on a clear background, once; the picture is kept per game build in `%LOCALAPPDATA%\ViceHook\cache\thumbs`. Returns a texture for `drawImage` (0 or more), -2 while it's made (the first call starts it, a few seconds: call again on a later frame), or -1 for another kind, a bad key or a failure, and `thumbGetError` gives the last reason. Peds and clothing come later. Needs vicerpf 0.8.0 or newer (`catalog glb`). Any thread; since 0.22.0 |
| `pictureDictionaryLoad(dictionary)`, `mapSpriteAdd(dictionary, texture)`, `mapSpriteSwap(sprite, dictionary, texture)`, `mapSpriteRestore(sprite)`, `uiPictureSwap(key, dictionary, texture)`, `uiPictureRestore(key)` | a mod's own pictures where the game shows its own: a map sprite of the mod's for `mapMarkerSprite`, one of the game's sprites (and so its `~BLIP_...~` text icon) answered with a mod's picture, and a picture of the game's UI store (a stock phone icon, a radio tile, by its name64 key) answered with one. The pictures are textures of a texture dictionary the mod streams as a loose file through vicerpf's mod loader (`loose\<mod>\stream\<dictionary>.ztd` in the mods folder, made with `vicerpf mod pack --loose`); `pictureDictionaryLoad` asks the game for it and it stays loaded. Some of the game's sprites draw the same picture (`blip_store_food_burgershot` and `blip_store_food_peewees` both draw `blip_store_food_takeaway`): a swap changes all of those, and the last swap of a picture shows. Since next `mapSpriteSwap` takes the picture from the sprite's own record (before, about one sprite in four didn't change), and is FALSE for a sprite the game doesn't have and for the 44 without a picture of their own, such as `blip_emoji_halo`. For 347 sprites, such as `blip_location_bank`, the pause map draws another sprite in its place. For all but 3 of them it has the same picture, so a swap covers both. The game's files and code say so, a game test hasn't shown it yet. A picture already on screen changes when its screen is made again. All undone on reload; script thread; since 0.20.0 |
| `gameAtlas(&texture, &w, &h, &em)`, `gameAtlasGlyph(font, code, &place)`, `gameAtlasIcon(name, &place)`, `gameAtlasFont(i, ...)`, `gameAtlasIconName(i, ...)`, `gameAtlasError(out, cap)` | the game's font glyphs (17 fonts: pricedown, futura_book, the gta_art_deco ones ...) and its 38 pad button icons (`Main_Button_<n>`) in one picture, with each one's place. They're drawn by ViceHook from the outlines in the player's own `gfxfontlib_efigs.gfx` and `input_icons.gfx`, which vicerpf copies out, so it needs vicerpf.exe and the game's folder as the vicerpf mods do. The first call starts it (0 until it's ready, a few seconds). Glyphs are white, 32 px to the em; a glyph's place has its pen point and advance; any thread; since 0.19.0 |
| `gameAtlasAt(font, em, &texture, &w, &h)`, `gameAtlasAtGlyph(atlasFont, em, font, code, &place)`, `gameAtlasAtIcon(em, name, &place)`, `gameAtlasAtError(font, em, out, cap)` | the same at another size, for big text that has to stay sharp: every font and the icons at `em` pixels to the em (8 to 512), or one font alone (`font` by name), e.g. pricedown alone at 180 px. Each is made once, the first time it is asked for, and kept; its places are in its own picture at its size; any thread; since 0.20.0 |
| `gameAtlasSdf(font, &texture, &w, &h, &em, &spread)`, `gameAtlasSdfGlyph(atlasFont, font, code, &place)`, `drawImagePartSdf(texture, sx, sy, sw, sh, x, y, w, h, rgba, spread)` | the game's fonts as one signed distance field picture (every font at 32 px to the em, or one alone at 48), drawn sharp at any size and in any colour with `drawImagePartSdf`. The overlay makes each part at the size it's drawn once, on the CPU, and keeps it (32 MiB at most); any thread; since 0.20.0 |
| `drawImagePart(texture, sx, sy, sw, sh, x, y, w, h, opacity)` | part of a picture: the rectangle `sx, sy, sw, sh` in its pixels, drawn as `drawImage` draws a whole one; for drawing from `gameAtlas`; any thread; since 0.19.0 |
| `pedBoneRotationSet(ped, boneTag, x, y, z)`, `pedBoneRotationClear(ped, boneTag)` | a ped's bone turned on top of its animation every frame (degrees about the bone's own axes, X then Y then Z), and the bones under it follow; it stays until cleared or the plugins reload. `boneTag` is the game's bone tag as `GET_PED_BONE_INDEX` takes it: SKEL_HEAD is 21030, SKEL_R_FOREARM 0xD3AB (`main.h` says how to work one out). `boneTag` 0 in the clear is all of that ped's turns, other plugins' too; for the root bone alone use `pedBonesSet` with `VH_BONE_CLEAR`. Up to 512 bones in all (since next; 64 before). A ped that has no skeleton for a moment keeps its bends, and one that is gone gives its places back; script thread; since 0.20.0 |
| `pedBoneTransformSet(ped, boneTag, tx, ty, tz, sx, sy, sz)`, `pedBoneTransformClear(ped, boneTag)` | a ped's bone moved and scaled on top of its animation every frame: `(tx, ty, tz)` metres are added to its place in its parent's frame and its scale is multiplied by `(sx, sy, sz)`, and the bones under it follow. An offset is at most 1 m each way and a scale 0.1 to 4 (FALSE for more). A bone's turn (`pedBoneRotationSet`) and its transform are separate: each has its own clear (`boneTag` 0 is all of that ped's, other plugins' too; for the root bone alone use `pedBonesSet` with `VH_BONE_CLEAR`). Like the turn it stays until cleared or the plugins reload, up to 512 bones for both (since next; 64 before), script thread. The pose code is hooked only when the first bone is set, so a plugin that never sets one leaves the game's code as it is. **To lift a whole ped** above where the game keeps it, set the same offset on `SKEL_PELVIS` (0xDB88) and on `SKEL_SPINE_ROOT` (0x2D31): the pelvis carries the legs and the spine root the upper body, each only its own half, and `SKEL_ROOT` (0xF936) is refused. In the test +0.4 m on both raised a foot and the head by about 0.4 m, the ped's own coordinates and collision did not move, and clearing both gave the body back. Since 0.28.1 |
| `pedBonesSet(ped, bones, n, stride)` | many bones of one ped in one call, which all change in the same frame. `bones` is `n` entries of `VhBonePose`, at most 1,024 (with more it returns 0 and writes nothing), `stride` is `sizeof(VhBonePose)`. An entry has a bone's `tag` and `flags`: `VH_BONE_ROTATION` takes `rot`, `VH_BONE_TRANSFORM` takes `pos` and `scale`, and `VH_BONE_CLEAR` gives the bone back. The limits are those of the two calls above. The call writes each entry's `result`: 1 done, 0 refused. A refused entry does not stop the others. A clear always counts as done. The room it gives back is there from the next call, not for a later entry of the same one. It returns how many were done. It returns -1 off the script thread, on a build ViceHook can't bend bones in (`getHookFeature("pedBonesSet")` is 0 there), or when the pose hook didn't go in; then nothing changed. When a pattern or the hook is the reason, `ViceHook.log` has a line on it, but not one for each call. The ped is looked up once, so use it to pose a whole body. When a plugin is turned off after faults, its bones go back. Script thread; since next |
| `cameraViewMode()`, `cameraViewModeSet(mode)` | the on-foot camera's view: `cameraViewMode` gives 0 (third person) or 2 (first person), -1 when it can't tell yet (the first call starts catching the camera component and it is there a few frames later), -2 when this build isn't one ViceHook knows or another mod has already changed the game's camera call. `cameraViewModeSet` asks for 0 or 2 every frame until it is given back with -1 (the view goes to third person first and the game's own request is put back); FALSE for any other value or the -2 cases. A plugin that closes or reloads gives it back. Nothing in the game is changed until one of them is called: ViceHook then points the game's one call of its view switch at a small stub of its own only until the camera component is caught, and puts the game's call back (it never changes a call that isn't the game's own, and says in ViceHook.log which module did). Script thread; `getHookFeature("cameraViewMode")` is 1 where ViceHook found the code. Since 0.29.2 |
| `raycast(from, to, flags, ignore, options, hit)` | what is between two points, answered at once: 1 for a hit, 0 for nothing in the way, -1 when the ray could not run (ViceHook.log says why: a point that is null or not finite, outside a script's tick, the native failed, or all 10 of the game's ray results are in use, which the game's own scripts share). `hit` gets `pos`, `normal` and `entity`, the vehicle, ped or object it hit (all zeros for the ground, a building or anything else of the map); it is all zeros unless the answer is 1. `flags` is `VH_RAY_ALL` for everything; what each single bit picks is not measured in this game yet. `ignore` is an entity the ray goes through, usually the player's ped, `Entity{}` for none. `options` is `VH_RAY_GLASS_STOPS` or `VH_RAY_THROUGH_GLASS`. A far ray can miss a building you see, because the world's collision is loaded only near the player. Script thread; `getHookFeature("raycast")` is 0 when the game doesn't have the natives. Since next |
| `worldToScreen(at, x, y)` | where a point of the world is on the screen: `x` and `y` from 0 to 1, from the top left, as the drawing calls take them. FALSE, and -1 in both, when the point is off the screen or behind the camera, or outside a script's tick. A point behind a wall still has a place on the screen, so use `raycast` to know whether it can be seen. Script thread. Since next |
| `vehicleWheels(vehicle, out, cap)` | what a car's wheels are doing, read only: each wheel as `VhWheel` (`radius` in metres, `rotationSpeed` in radians a second, which times the radius is the car's speed over the ground, `load` in newtons, `driveShare` and `driven`), in the game's own order, the front wheels first on a car. Returns how many the car has (0 when it has none or the game's wheels can't be read), or -1 off the script thread or for a bad argument. A standing banshee reads a radius of 0.38 m, a load of about 3600 N on each front wheel and 4100 N on each rear one, and a drive share of 0.5 on each rear wheel. Since 0.29.2 |
| `itemInfoAdd(newKey, cloneKey)`, `itemInfoRemove(key)`, `itemInfoHas(key)` | an item the game knows, made from another item's info: `itemInfoAdd` publishes a copy of the game's item table with one more record, the item `cloneKey` under the key `newKey` (the joaat of its id), so the game's own lookup finds it; `itemInfoRemove` takes one out and a plugin reload gives all back; `itemInfoHas` asks the game's lookup. Nothing is touched until the first call. It does not set the item's model, wardrobe place or price, and `giveItem` turns such an item down: give it through an award (`awardAdd`, `itemAwardGrant`). The tables it publishes stay in memory until the game closes (the game's items point into them), about 2.8 MB a swap, so a session allows 40 swaps. `itemInfoAdd`, `awardAdd` and `itemPriceAdd` say FALSE while the game's item catalogue is still loading, so try again once the game is loaded. If the game loads the catalogue again, what was added is gone: add it again. An item stays when the one it was copied from is taken out. From the first add to the next plugin reload something else may change how many records that table has. ViceHook then changes the table no more until a plugin reload: the call says FALSE and the log says why. The first item, award or price added waits about 2 ms. After the last one is taken out, a copy of the game's own rows stays in until a plugin reload, so the next add doesn't wait. With no memory for that copy, or once the game loads the catalogue again, the game's own table is in, and the next add waits like the first. Script thread. Since 0.29.2 |
| `vehiclePedal(vehicle, pedal, value, ms)` | a short gas or brake input for a car (`VH_PEDAL_GAS`, `VH_PEDAL_BRAKE`), through the game's own driver input path: `value` 0 to 1, `ms` how long it lasts, 1 to 200. It replaces what the driver is doing with that pedal for that long, so to hold a pedal a plugin sends it again each frame. TRUE when the game took it, FALSE for a bad argument, a vehicle with no control component, or a build ViceHook can't find the game's code in (`getHookFeature("vehiclePedal")`). Script thread. The two actions and the way of sending an input are Kerosene's research. Since 0.29.2 |
| `awardAdd(newKey, item, like)`, `awardRemove(key)`, `awardHas(key)` | an award that puts an item in the player's wardrobe, since the game hands out items through awards: `awardAdd` publishes a copy of the game's awards table with one more award, the award of the clothing piece `like` with its list cut down to `item` (a key in the game's item table, one of its own or one `itemInfoAdd` made) and the unlock flags it sets copied for `item`; `itemAwardGrant(newKey)` then gives `item` through the game's own grant. TRUE when the game's own lookup finds `newKey`, FALSE for a key the game has, an `item` or `like` it doesn't have, or a build ViceHook can't read (`getHookFeature("awardAdd")`). `awardRemove` takes out one `awardAdd` made and a plugin reload gives the game's own table back; `awardHas` asks the game. Nothing is touched until the first call, the arrays published are never freed and the number of table swaps in a session is capped. **A made item does not survive a save and a load:** the game drops an item it doesn't know when it loads, and in the test a save made with the item held read 0 after the load even with the mod on, so a plugin grants it again each session (an example follows the table). Script thread. Since 0.29.2 | the game's awards table |
| `pedAmmo(ped, out, cap)`, `pedAmmoSet(ped, weapon, rounds, total)` | the ammo a ped's weapons hold, read and written in the game's own records, which the ammo natives don't reach on 1.0.2.1. `pedAmmo` lists the weapons the ped has out on it as `VhAmmo` (the weapon's hash, as `giveWeapon` takes it, the magazine's size, the rounds in the magazine and the total, which is the magazine and the spare rounds: the HUD shows rounds / total - rounds) and returns how many there are, or -1 when it can't tell (no such ped, a build ViceHook can't find the game's code in: `getHookFeature("pedAmmo")`). **Only a weapon the game has an object for is listed**: one a ped carries but not out on the body isn't. `pedAmmoSet` sets one weapon's rounds and total (0 <= rounds <= total <= 100000, rounds no more than the magazine holds), each changed only if it is still what was read, and is TRUE when both read back; FALSE for a weapon with no object, a number out of range or a value that changed meanwhile. Nothing is given back when the plugin unloads: a set is the ped's ammo from then on. Script thread. The layout of the records is Kerosene's research. Since 0.29.2 |
| `weaponStatGet(weapon, stat, &value)`, `weaponStatSet(weapon, stat, value)`, `weaponStatClear(weapon, stat)` | a weapon type's aim numbers: `accuracy_spread` (how far the bullets scatter), `recoil_accuracy_max` (how wide the aim circle can bloom), `recoil_error_time` and `recoil_recovery_rate` (how the circle recovers), plain floats the game reads from the weapon's stats block. `weapon` is the weapon's hash, as `giveWeapon` takes it. **A change is to the weapon type, for everyone who holds that weapon, the player and every ped,** until `weaponStatClear` (weapon 0 for every weapon, stat null for every stat of it) or the plugins reload gives it back; the game's own value is kept from the first change, and a change takes effect on the next shot. `weaponStatSet` takes 0 to 100 (ViceHook's limit) and is TRUE when it reads back; FALSE for a hash the game has no weapon for, a name that isn't one of the four, or a build ViceHook can't find the game's code in (`getHookFeature("weaponStatGet")`). Script thread. Since 0.29.2 |
| `wardrobeItems(ped, out, cap)` | the items in the player's wardrobe: the 32-bit key of each (as `itemCount` takes it) is written to `out`, at most `cap` of them, in the order the game keeps them, and the call returns how many there are in all (more than `cap` when `out` is short; with `cap` 0 and `out` null it only counts). It covers what the game holds there, including an item a mod granted through an award (`awardAdd`, `itemAwardGrant`). `ped` must be the player's: -1 for another ped, for a `cap` below 0 or a null `out` with a `cap` above 0, off the script thread, on a build ViceHook doesn't know (`getHookFeature("wardrobeItems")`) or when the wardrobe can't be read yet. Read only. Script thread. Since 0.29.2 | the player's inventory (its wardrobe container) |
| `itemPriceAdd(item, like)`, `itemPriceRemove(item)`, `itemPriceHas(item)` | a price the game's store finds for an item: `itemPriceAdd` publishes a copy of the game's acquire-cost table with one more record, the price record of `like` (an item that has one, such as a clothing piece) under the key `item`, so `item` costs what `like` costs and the game's own lookup finds it. `item` is a key the game knows (one of its own or one `itemInfoAdd` made). TRUE when the lookup finds a price afterwards, FALSE for a key of 0, an `item` the game already has a price for, a `like` it has none for, a build ViceHook can't read (`getHookFeature("itemPriceAdd")`) or when this session has swapped the table too often (the item table's budget of 40). `itemPriceRemove` takes out one `itemPriceAdd` made and a plugin reload gives the game's own table back; `itemPriceHas` asks the game. Nothing is touched until the first call and the arrays published are never freed, because the game may point into them. It only makes the price known: the store's list (`shopItemAdd`) and the fit check are separate. Script thread. Since 0.29.2 | the game's acquire-cost table |
| `outfitSave(ped)`, `outfitApply(ped, outfit)`, `outfitRelease(outfit)`, `spawnPedOutfit(model, pos, heading, outfit, &ped)` | save what a ped wears, put it on any ped (the player too), and make a ped in it. `outfitApply` waits for the game to load the outfit (a few frames); `getHookFeature("outfitApply")` is 0 on a build where ViceHook can't find the game's outfit loader. Script fiber only; since 0.14.0 |
| `pedsDressed(out, cap)` | the peds the game dressed itself during the last frame: as it makes them or streams them in, or as its own scripts change them. A ped `outfitApply` dresses isn't counted for 3 s after, as the game finishes that dressing a little later. Call it from a `ped_dressed` handler, or every frame: it only holds the last frame's peds. Returns how many (and fills `out`, at most `cap`), or -1 when this game build can't tell. The first call starts watching, so it gives 0 until the next frame; from then on ViceHook also raises the event `ped_dressed` with `{"count":N}` each frame that has some. Use it with `outfitSave` and `outfitApply` to keep a look on a ped the game redresses: `outfitSave` keeps every piece a ped wears, including pieces no catalogue names, and `outfitApply` of it gives the same pieces back. Script thread; since 0.23.0 |
| `pedWorn(ped, out, cap)`, `pedWornRemove(ped, item)`, `pedWornRemoveCategories(ped, categories, count)` | what a ped wears, piece by piece: `pedWorn` lists the pieces as `VhWornPiece` (an item, the joaat of its id, and a category, the slot it is worn in) and returns how many, or -1 when it can't tell. `pedWornRemove` takes one piece off by its item, `pedWornRemoveCategories` every piece of up to 64 categories, through the game's own removal. TRUE when the pieces are gone from the list within a second, FALSE when the ped doesn't wear them or the game kept them. Script thread. `outfitSave`, `outfitApply` and `outfitRelease` are as before. Since 0.28.1 |
| `pedBody(ped, out, cap)`, `pedBodySet(ped, id, value)` | a ped's body controls, the named values the game shapes a body with (fat and muscle of each part, breasts, hips): `pedBody` lists them as `VhBodyControl` (an id, the joaat of the control's name, and its value now) and returns how many, or -1 when it can't tell; with `cap` 0 it only counts. `pedBodySet` sets one by its id through the game's own setter: TRUE when it reads back as set, FALSE when the ped has no such control, the value is not a number from -10 to 10 (ViceHook's own limit) or the game kept another one. The game puts back a control its animation drives, so a value may not last. Script thread. Since 0.28.1 |
| `pedWornKeys(ped, out, cap)` | the same pieces as `pedWorn`, in the same order, each with the asset key for it (`VhWornKey`: the item, the category, the 12-byte `key`, and `hasKey`). The key is made by the game's own key builder for this ped's body from the piece's item and pack (the high nibble of its byte 8, counting from 0, is the gender). The game's asset requests and its equip command for one piece take such a key; the equip command also wants the piece's asset requested first (in a test it returned 0 without a request). `hasKey` is 1 when there is one (it starts with the item and ends in 0xFF), 0 when the builder has no version of the item for this body and the key is all zero. Returns how many pieces, -1 when it can't tell, and with `cap` 0 it only counts. Script thread. Since 0.29.2 |
| `pedWornEquip(ped, key)` | puts a piece on a ped by its key (`pedWornKeys` gives it, or the game's key builder for that ped's body), as the game's own equip does: it asks the game to load the piece's asset, waits up to 6 s for it, runs the game's equip command and waits up to a second for the piece to show in `pedWorn`'s list. TRUE when the ped wears the piece afterwards (also when it already did, with nothing done), FALSE for a key that isn't one (it starts with the item and ends in 0xFF), a piece the game doesn't load or put on, or no ped. It adds to what the ped wears; `pedWornRemove` and `pedWornRemoveCategories` take pieces off. Script fiber only; `getHookFeature("pedWornEquip")` is 0 on a build where ViceHook can't find the game's code. Since 0.29.2 |
| `timecycleVarGet(var, &value)`, `timecycleVarSet(var, value)`, `timecycleVarClear(var)` | one time-cycle variable by the joaat of its name (`postfx_exposure`, `light_dir_mult`, as in GTA V's timecycle files): this frame's value, or held at a value every frame over the weather and modifiers until cleared (0 clears all) or the plugins reload; since 0.18.0 |
| `timecycleSet(modifier, strength)`, `timecycleClear()` | the game's time-cycle modifier (the look of a place or an effect, by the joaat of its name) at a strength, over the weather; since 0.14.0 |
| `moneyGet(which)`, `moneyAdd(which, amount)` | read the wallet, Jason's stash, BuckMe checking or Family Savings (`VH_MONEY_*`), -1 when it can't be read; pay money into the wallet the way the game pays it in, or take it out (a negative amount), or deposit it into the stash or BuckMe checking (once the save has the account), each a transaction of the game's own. The wallet holds $20,000 at most: a pay-in over that stops there and still returns TRUE. Since next a negative amount also takes money out of BuckMe checking, in a script's tick. It always leaves $1, because the game drops an empty account and then takes no deposit. It is refused during a mission, while another of ViceHook's bank transactions is on its way, and when the game keeps the money in more than one cash stack. Checking has up to four ($15,000, $85,000, $400,000 and $1,500,000), so expect that with more than $15,000 in it. In some frames the game's story can't be read, which is FALSE too: try again the next frame. TRUE means that the game took it, and the balance changes a moment later: read `moneyGet` until it does, and don't send a take-out again. ViceHook.log says how each one ended. Family Savings, and taking out of the stash, are not done yet; build 1.0.2.1; since 0.14.0 |
| `presentRegister(fn, ctx)`, `presentUnregister(id)`, `presentSeen()` | draw with Direct3D 12 in the game's own frame: `fn(info, ctx)` runs once a frame, before the picture goes out, with an open command list whose render target is the back buffer (`VhPresent`: swap chain, queue, device, list, back buffer, its RTV, size, format). Record into the list and return; ViceHook runs it. A callback that faults is removed. 0 when the swap chain can't be hooked; `presentSeen` says whether frames went through the hook in the last 2 s. Called on the thread that presents; register from any thread; since 0.14.0 |
| `captureScreen(path, overlay)`, `captureScreenState(id)` | save the game's frame as a PNG: `path` is UTF-8, absolute or relative to ViceHook's folder, ends in `.png`, in a folder that exists. It takes the frame the game presents next and returns a request id, or 0 when refused (no hooked swap chain, a bad path, 8 waiting). `overlay` FALSE gives the game's picture alone, before the overlay and present callbacks draw; TRUE has them in it. `captureScreenState` says 0 waiting, 1 written, -1 failed (or no frame in 10 s). Any thread; since 0.21.0 |
| `audioPlay(path, volume, loop)`, `audioPlayAt(path, pos, range, volume, loop)`, `audioStop(id)`, `audioVolume(id, volume)`, `audioPlaying(id)`, `audioState(id, &samples, &volume)`, `audioError(buf, n)`, `audioMove(id, pos)` | play a sound file (WAV, MP3, and what else Windows reads: AAC, FLAC, WMA) through Windows, not the game's mixer. `audioPlayAt` plays it at a place in the world, heard from the game camera: full volume there, falling in a straight line to silence `range` metres away. An id, or 0 and `audioError` says why (no such file, no sound in this Windows). A reload stops every sound. `audioMove` moves a sound from `audioPlayAt` to a new place (since 0.16.0). Any thread; since 0.14.0 |
| `addStoryCash()` | run the story cheat `playercash` (since 0.5.0; build 1.0.2.1); from a script fiber |
| `getGameVersion()`, `getHookVersion()`, `getGameBase()`, `logLine()` | the game executable's PE timestamp (`1794606036` is Xbox Series 1.0.2.1), ViceHook's own version as `0xMMmmpp`, the address of the mapped game image (for advanced plugins), and a line written to `ViceHook.log`. Check `getHookVersion()` for the oldest version you need (`getHookVersion() >= 0x000C00` is 0.12.0 or newer) and don't refuse newer ones; to know whether a single function works, ask `getHookFeature`. Any thread. Since 0.1.0. |
| `configGetInt(section, key, def)`, `configGetFloat`, `configGetBool`, `configGetString(section, key, def, out, cap)`, `configSet(section, key, value)`, `configVersion()` | the plugin's own `<plugin>.ini` beside its .asi ([more](#a-plugins-own-settings-and-log)). `configGetString` returns the whole length, -1 for no key and no default. `configSet` with a null value takes the key out; FALSE for a name or value an .ini can't hold. `configVersion` goes up when the file was changed outside the game. Any thread; since next |
| `modLog(text)` | a line with the date and time in `<plugin>.log` beside the .asi, FALSE when too many lines wait. Any thread; since next |
| `configGetStringIn(ini, ...)`, `configSetIn(ini, ...)`, `configVersionIn(ini)`, `modLogIn(log, text)` | the same for a file given by its full path. Any thread; since next |
| `getGameBuildName(buf, n)`, `gameStoryKnown()` | the game build's name, such as `Xbox Series 1.0.2.1` (empty for a build ViceHook doesn't know), and whether ViceHook knows this build's story programs (the flow commands, story cash); since 0.9.1 |
| `getHookFeature(name)` | whether an export works in this game: 1 yes, 0 when this ViceHook has it but it can't work here (an engine function for spawning or the story programs' layout not found, or ViceHook stood down), -1 when `name` is not an export; ask from a script once the game started; any thread; since 0.12.0 |
| `getHookBuild(buf, n)` | this build: `0.9.1 release 1a2b3c4` when `tools/release.ps1` built it (any other build says `dev`), with the commit it was built from; only the SHA-256 on the release page, or the file's attestation ([Verify your download](INSTALL.md#verify-your-download)), proves a file official; since 0.9.1 |
| `getHookKey(which)`, `setHookKey(which, vk)` | ViceHook's own keys, `VH_KEY_CONSOLE` (`` ` `` by default) and `VH_KEY_RELOAD` (Insert by default): the virtual-key code (0: none; -1 for another `which`), and move one (0: no key; not a mouse or pad button, nor the other one's key), written into [`ViceHook.ini`](INSTALL.md#vicehookini); `setHookKey` from the script thread; since 0.9.1 |
| `requestPluginReload()` | the same as `pluginsReload()`; since 0.9.1 |
| `setPerfLog(on)` | the game thread's timings in `ViceHook.log` every 10 s, as `perf_log=1` in `ViceHook.ini` does; since 0.9.1. Since next, the line also has the count of ViceHook's own `VirtualQuery` calls. To see what a feature costs, call `setPerfLog(TRUE)`, use it for 20 s, call `setPerfLog(FALSE)` and read the `perf: game thread` lines |
| `gameInView()` | TRUE while the game is in front (keys reach keyboard handlers only then), or in plain view behind another program (pad buttons still reach them); since 0.9.1, plain view since 0.10.0 |
| `gameState(&known)` | whether the player is free: 0, or `VH_STATE_*` bits for what is in the way; see [Is the player free](#is-the-player-free); since next |

A made item lasts one session. Make the item and the award each time the plugin starts, and grant the award again if the player has none of the item:

```cpp
// on the script thread, once the player is in the world
if (itemInfoAdd(kJacket, kStockJacket) && awardAdd(kJacketAward, kJacket, kStockJacket) && itemCount(playerPed, kJacket) == 0)
    itemAwardGrant(kJacketAward);
```

For built-in pictures, call `createTexture` with `game-preview:v/<key>` for a vehicle or animal photo
or `game-preview:i/<key>` for an icon. Use the texture key from `menu/nativepictures.h` as 16 lowercase hex digits
without `0x`. A return value of `-2` means the store is opening. Retry on a later frame. Treat `-1` as unavailable
and cache only nonnegative ids, including zero. Ordinary file paths never return `-2`.

Any other picture of the game's UI store (`data\ttdb\ui\ttdb_ui.ttpf`: phone wallpapers, icons, vehicle pictures)
loads as it is with `game-picture:<name>`, the texture's name as the game names it (`game-picture:GRID_SML_L_VEH_FLAMINGO`),
or `game-picture:#<key>` with its 16-digit name64 key. It keeps its own size and transparency, halved while a side is
over 2048, and stays loaded until `releaseTexture`. Draw it with `drawImage`. The same `-2` and `-1` rules apply.
A picture stored with chunk codec 4 isn't read yet and gives `-1` when drawn. Since 0.16.0.

## Is a key held

`keyIsDown` says whether a key is held now. This script shows a line of text while Shift and W are both held:

```cpp
void ScriptMain() {
    for (;;) {
        if (keyIsDown(VK_SHIFT) && keyIsDown('W')) drawText("Sprinting", 0.02f, 0.95f, 0.025f, 0xFFFFFFFF, 0);
        WAIT(0);
    }
}
```

A plugin that calls it like this doesn't load on a ViceHook without it. To run on those too, ask for it by name:

```cpp
const auto isDown = reinterpret_cast<BOOL (*)(int)>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "keyIsDown"));
if (isDown && isDown('W')) { /* W is held */ }
```

## Is the player free

`gameState(&known)` says what stands between the player and the game. It returns 0 when none of the states below is on. Since next.

```cpp
phoneScreenOpen();  // once, when your plugin starts: the phone can be told from the first time it opens after that

uint32_t known = 0;
const uint32_t state = gameState(&known);
if (state == 0) startMyScene();                                  // none of the states is on
if ((state & ~(VH_STATE_PHONE | VH_STATE_MENU)) == 0) drawMyHud();  // the phone and menus are fine here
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
| `VH_STATE_PHONE` | the phone is open. Call `phoneScreenOpen()` once first: it can be told from the first time the phone is opened after that |
| `VH_STATE_MENU` | a mod's menu holds the input with `inputOwnerPush`. ViceMenu does while it is open |
| `VH_STATE_NOT_READY` | nothing says yet that the player is in the world |

- `known` gets the bits that can be told now. A bit that is missing from it means "can't tell". Pass null if you don't need it.
- With the pause menu up no script runs. A thread of your own gets `VH_STATE_PAUSED` and `VH_STATE_NOT_READY` there once
  the last frame is 250 ms old. It can't tell the map or the pause menu then.
- The map, pause menu, paused, switching, cutscene and shop menu bits come from reading the game's code. No test run has
  seen them on yet.
- It can't say that a mission took the controls away. It can't say that the player stands in a shop with no menu open.
- Any thread may call it. The first call starts the reading, once a frame.

Lua has [`vh.game_state()`](lua-api.md#timers-and-waiting) with a field for each state.

## Refuse a save

A save made while your plugin has the game in a state that can't be loaded again is a broken save. Refuse the pause menu's
Save for that time, and hold the game's own saves too:

```cpp
void script() {
    for (;;) {
        if (g_modeOn) {
            holdGameSaves(1000);  // the autosave waits, and is made when the mode ends
            holdPauseSave(1000, "Not saved: end the race first");
        }
        scriptWait(0);
    }
}
```

Both holds end by themselves about a second after the mode does. A save screen that was already open when the hold began
isn't refused.

## Phone tiles

A plugin can put up to 14 tiles of its own on the in-game phone's home screen, after the game's. It was six up to 0.28.1. A Lua mod does the same
with `vh.phone_app_add`. The home screen shows 24 tiles, four a row in six rows, and doesn't scroll. The game puts 10 of its own there, so 14 of yours fit. The calls are in [Exports](#exports) and in the phone part of [lua-api.md](lua-api.md).

- `phoneAppAdd(id, icon)` adds a tile and returns TRUE. `id` is a number no game app uses, such as the joaat of a name of
  your own. `icon` is the name64 of a tiled texture's name.
- The 15th tile is refused. `phoneAppAdd` returns FALSE, nothing is drawn and nothing is logged. Adding an `id` you
  already added only changes its icon and returns TRUE. If the game ever has more tiles of its own, fewer of yours are put
  there, and `phoneAppShown` stays 0 for the ones left out.
- `[phone] tiles=0` in ViceHook.ini turns tiles off: every `phoneAppAdd` returns FALSE, and ViceHook.log says so once. Since next.
- `phoneAppRemove(id)` takes a tile off. `phoneAppShown(id)` says how many times the phone has shown it. A Lua mod's tiles go
  when it reloads or is turned off.

The game names and opens only its own apps. No call sets the name in the game's own pill, because the game takes it from its
own app table by `id`. So the plugin draws the name and the screen itself, on the phone's own screen. `phoneFocusedApp()` says
which tile has focus. When the player chooses the tile, the event `phone_select` comes with `{"focused":id,"item":n,"home":bool}`,
and `item` is `E15DE0A1` on the home screen. Record a layer with `layerBegin` and `layerEnd` and show it with
`phoneScreenShow(layer)` (Lua: `vh.phone.show(layer)`). The plugin takes it away itself with `phoneScreenShow(0)`, when the focus
moves or the phone closes. ViceHook has no Back handling for it.

[examples/phone-app/](../examples/phone-app/) does all of this as one plugin, with no UI mod and no game files. It draws a name
under the tile while the tile has focus, in the place of the game's own pill, and a screen of its own when the tile is chosen.
It needs `phoneAppAdd`, `phoneScreenShow`, `phoneScreenOpen` and `nativeWatch` (0.24.0 or newer). It is tested in the game: the
part `phoneapp` walks the focus to the tile, presses A and takes pictures. Its pill is drawn into the phone's screen picture, in
the same place as the game's, and it has been run with the text "Example" only. A UI mod (layout files loaded by vicerpf's mod
loader) is still the other way, and the example keeps it as an option.

There is no call for the phone's text, call or message screens. To read the game's own tiles, their red badges and the
wallpaper, use `phoneHomeApps`, `phoneHomeStatus`, `phoneHomeGeneration` and the `vh.phone` calls. To open one of the game's
apps from code, see "The phone: its pictures, and opening an app" in [lua-api.md](lua-api.md).

## Game functions and fields by name

A plugin that keeps offsets of one game build breaks on the next one. `gameFn` and the `gameField` calls take a name
instead, and ViceHook finds what the name stands for in the running build.

`gameFn(name)` gives an engine function or global, found by its byte pattern, or null when this build doesn't have
it. ViceHook.log lists each pattern at start. The names:

| Area | Names |
|---|---|
| HUD | `uilog.objective.set`, `uilog.objective.clear`, `uilog.hint.builder`, `uilog.subtitle.add`, `uilog.subtitle.remove`, `uilog.subtitle.data`, `uilog.notice.tip_ctor`, `uilog.notice.toast_ctor`, `uilog.prompt.lookup`, `uilog.prompt.set_text` |
| Text | `text.label.lookup`, `text.label.of` |
| World | `world.pool.peds`, `world.pool.vehicles`, `world.pool.objects`, `world.pool.blips`, `entity.handle`, `entity.ref`, `pickup.resolve`, `ped.skeleton` |
| Items and money | `item.definition`, `item.lookup`, `inventory.local`, `inventory.for_each`, `inventory.ready`, `money.pay_credit`, `money.pay_out`, `shop.catalog` |
| Time cycle and scripts | `timecycle.vars`, `timecycle.manager`, `timecycle.push`, `script.call` |

A field is a value in an entity's object. ViceHook reads where it is out of the code of a native that uses it, and
checks the bytes around it. `gameFieldGet(e, name, &value)` reads it into a double and `gameFieldSet` writes it. A
write is the raw field, so the game's own checks for that value don't run. `gameFieldInfo` says what the field is,
or why it's unavailable. Lua has the same as `vh.game_field`, `vh.game_field_set` and `vh.game_field_info`.

A world field belongs to no entity: it is a value in the game's own state, such as the weather. ViceHook finds it by
the bytes of code that uses it, and checks that those bytes occur once in the game. The entity you pass to
`gameFieldGet` and `gameFieldSet` is ignored for these (give `Entity{}`; in Lua, nil). The weather type fields are a
number: the type's place in the game's weather list, or -1 for none.

| Field | Entity | What it is | Read from |
|---|---|---|---|
| `vehicle.top_speed_modifier` | vehicle | a float: what `MODIFY_VEHICLE_TOP_SPEED` sets, without the clamp the native puts on it | `MODIFY_VEHICLE_TOP_SPEED` |
| `vehicle.siren.state` | vehicle | a byte: the siren's state. The game counts the siren on when `(state & 0x38) != 0` | `IS_VEHICLE_SIREN_ON` |
| `ped.knock_off_vehicle` | ped | 0 to 4: what `SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE` sets (bits 0 to 2 of its word). Setting 4 through the native also runs more of the game's code, so use the native for 4 | `SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE` |
| `vehicle.gearbox.gear_count`, `vehicle.gearbox.first_forward_gear`, `vehicle.gearbox.reverse_gear` | vehicle | ints: how many gears the car's gearbox has, which of them is the first forward gear, and which is reverse (-1 when there is none; the gears are numbered from 0 and reverse is below the first forward gear). Since 0.28.1 | the code that finds a vehicle's transmission |
| `vehicle.gearbox.current_gear`, `vehicle.gearbox.target_gear` | vehicle | ints: the gear the car is in and the gear its automatic gearbox is changing to (numbered as above; the target can be -1 when it is not changing). A write is the raw number and the game's own gearbox is not told. Since 0.28.1 | the code that finds a vehicle's transmission |
| `vehicle.gearbox.final_drive`, `vehicle.gearbox.cvt` | vehicle | a float: the final drive ratio; a byte: 1 for a gearbox that has no fixed gears (a CVT). Since 0.28.1 | the code that finds a vehicle's transmission |
| `vehicle.engine.speed`, `vehicle.engine.idle_speed`, `vehicle.engine.redline_speed` | vehicle | floats: the engine's speed now, at idle and at the redline, in radians per second (multiply by 9.549 for rpm). The game sets the speed every frame, so a write holds only until the next one. Since 0.28.1 | the code that finds a vehicle's drive |
| `weather.snow_level` | none | a float: the snow level the game works out each frame, which `GET_SNOW_LEVEL` gives. -0.01 is the game's own, which follows the weather; 0 to 1 sets that much. Since 0.28.1 | the code that works out the snow each frame |
| `weather.forced_type` | none | an int: the weather type that is forced and kept, -1 when none is. `SET_WEATHER_TYPE` with now and kept sets it. `CLEAR_WEATHER_TYPE_PERSIST` starts handing the weather back to the cycle, and the game makes this -1 when that is done, not at once. While one is forced the game doesn't run its weather cycle. Since 0.28.1 | the code that reads the forced and the timed type |
| `weather.frozen` | none | a byte: 1 when the weather is frozen (what `_SET_WEATHER_TYPE_FROZEN` sets). The game then skips its weather update. Since 0.28.1 | the top of the game's weather update |
| `weather.change_type` | none | an int: the type of a timed change in progress, -1 when there is none. `SET_WEATHER_TYPE` over a number of seconds starts one. Since 0.28.1 | the code that reads the forced and the timed type |
| `weather.override_type` | none | an int: the override weather, -1 when none. `CLEAR_OVERRIDE_WEATHER` makes it -1. Since 0.28.1 | the code that clears the override |
| `weather.stay_after_change` | none | a byte: 1 when a timed change becomes the forced weather once it ends. `SET_WEATHER_TYPE` over a number of seconds always sets it to 1, whatever the script asked. Since 0.28.1 | the code that starts a timed change |
| `weather.releasing` | none | a byte: 1 after the game's unnamed weather call `_0xB271E5BC174BBA1F` (a timed change with a second number), 0 after any other timed change. The game reads it where a timed change ends. Since 0.28.1 | the code that starts handing the weather back |
| `weather.hold_until` | none | an int: the game's hold time for the weather slot it is in, 0 for none. It is a time in seconds, from the game's code; it stayed 0 in the tests. Since 0.28.1 | the code that forces a weather now |
| `weather.scripted_type` | none | an int: the first weather type of a scripted change (`SET_CURR_WEATHER_STATE`), -1 when none is in progress. Since 0.28.1 | the code that ends a scripted change |
| `weather.day_offset` | none | an int: the weather schedule's day offset, read where the game works out the schedule's time. Since 0.28.1 | the code that works out the schedule's time |
| `weather.time_offset` | none | a float: the weather schedule's time-of-day offset, a fraction of a day. Since 0.28.1 | the code that works out the schedule's time |
| `weather.season_count` | none | a word: how many seasons the weather has (4 in 1.0.2.1). Since 0.28.1 | the code that sets a season |
| `weather.season` | none | an int: the active season, 0 winter to 3 autumn. The game's own season call (`VI_SET_WEATHER_SEASON`, the name hashes of a season and its part) sets it. Since 0.28.1 | the code that gives the active season's name |
| `weather.season_part` | none | an int: the active part of the season, 0 early or 1 late. Set with the season. Since 0.28.1 | the code that gives the active season's name |
| `relationship.value` | none | an int: Jason and Lucia's relationship, 0 to 100, the value the game's own read gives. Since 0.28.1 | the code that sets the relationship |
| `relationship.range_high`, `relationship.range_low` | none | ints: the range of values the story allows now. The game's own set ignores a value outside it. Since 0.28.1 | the code that sets the relationship |
| `ped.locomotion.low_0` to `low_3`, `ped.locomotion.high_0` to `high_3` | ped | floats in m/s: the four speed bands of a ped's own movement, a low and a high speed for each band (the game blends between them with the ped's fitness, and in the research this is from, band 3 is the sprint). They are the ped's own copy: the game's shared speed tables are not touched. A set held for half a second in the game test; the game may recompute a band when the ped changes how it moves, so a plugin that wants a speed to hold sets it again each frame. Only a ped the game has a locomotion object for; a car is refused. The layout is Kerosene's research. Since 0.29.2 | the code that finds a ped's locomotion object from its entity id |
| `relationship.blocked` | none | a byte: 1 when the game ignores a set of the value. Since 0.28.1 | the code that sets the relationship |
| `police.heat_tier` | none | an int: the police heat that stays after the stars are gone (its icons show under the minimap), as a tier 0 (none) to 6, the highest tier of the player's live heat records. Writing 0 clears the heat through the game's own clear. The game then drops those records, so the heat can't be given back: only 0 is taken and a write above 0 returns FALSE. Since 0.29.2 | the player's police heat component (a nested table of heat records) |
| `police.known_look.appearance`, `police.known_look.clothing`, `police.known_look.vehicle` | none | ints, 0 or 1: 1 while a live heat record holds what the police know of the player's looks (hair, face, hat and glasses; shirt and trousers; the vehicle the police saw). Writing 0 hides it from the heat icons (the words are kept), writing 1 gives it back, and so does a plugin reload. After the tier is cleared the records are gone and these read 0. The game's HUD switches the held weapon's ammo and a gun icon beside these icons on and off by itself while the heat is up; these fields don't cause that and don't change the ammo the game keeps. Since 0.29.2 | the player's police heat component |
| `inventory.weapon_carry_limit.long` | none | an int: how many long guns the player's weapon inventory has room for (2 for Jason and Lucia). `INVENTORY::_SET_LONGARM_CARRY_LIMIT` sets it. Since 0.28.1 | the code that sets the long gun limit |
| `inventory.weapon_carry_limit.short` | none | an int: the same for handguns (2). Since 0.28.1 | the code that sets the handgun limit |
| `inventory.weapon_carry_limit.third` | none | an int: how many weapons of the third, limited kind (1). Since 0.28.1 | the game's room check |

The relationship fields are in an object the game makes when the story starts: before then they read as unavailable (`gameFieldGet` FALSE). A write is the raw field, so the range and the block are not checked.

The carry limits are the three numbers the game's room check counts the weapons the player carries against. They are in the player's own inventory (no entity), so before there is a player they read as unavailable. A write takes 0 to 50 and is the raw number: it takes no weapon away, where the game's own setter does when a limit drops below what is carried. In a test on 2026-12-05 raising them added no place to carry another weapon, because each weapon sits at a fixed place on the body, so a raised limit changes what the room check counts and little else.

More fields get added as plugins need them. Ask on the issue tracker with the native or the game feature it belongs to.

## A plugin's own settings and log

Since next. ViceHook reads and saves `MyPlugin.ini` and writes `MyPlugin.log`, both beside `MyPlugin.asi`. You don't build
a path, parse text or open a file.

```cpp
#include "main.h"

static float g_speed;
static int g_version;

static void readSettings() {
    g_speed = configGetFloat("car", "speed", 60.0f);
    modLog("settings read");
}

static void scriptMain() {
    g_version = configVersion();
    readSettings();
    for (;;) {
        if (configVersion() != g_version) {  // the player edited the file
            g_version = configVersion();
            readSettings();
        }
        if (GetAsyncKeyState(VK_F7) & 1) {
            configSet("car", "speed", "80");
            g_speed = 80.0f;
        }
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

- The .ini is UTF-8 text with `[section]` and `key=value` lines, up to 4 MB. Section and key names ignore case, and the
  last of a doubled key counts. A `;` after a space starts a comment. A `#` does so only at the start of a line. A decimal
  number has a point on every PC.
- A missing file or key, or text that isn't what you asked for, gives your default. Reading never makes a file.
- `configSet` changes that key only: comments, order and the other lines stay. The new value counts at once. It is saved
  within about half a second on ViceHook's own thread, so a key set just before the game closes can be lost.
  The new file is on the disk before it takes the old one's place, so a power cut should not leave an empty one.
- An edit made outside the game is read about a second later, and `configVersion` goes up by one. Keep the values you read
  and read them again when it changes, not each frame. A key you set at that moment is put on the edited text. A very small
  gap is left: an edit saved in the instant ViceHook replaces the file is lost.
- `modLog` adds the date and time and never waits for the disk. At 1 MB the file becomes `MyPlugin.old.log`. Lines wait in
  memory, up to 1 MB. More than that is left out, and the file says how many lines. A single line over 1 MB is refused.
- The support zip takes every `.log` (its last 1 MB) and `.ini` that lies directly in the mods folder, so `MyPlugin.log`
  is in it too. Players post that zip in public: write nothing private in the log.
- A reload (Insert) saves what waits first, so it can take a moment longer when another program holds a file. A file that
  was changed just before the reload is saved about a second later.
- The files are named after the DLL the call comes from. Two plugins with one name in different folders have their own
  files, but `MyPlugin.asi` and `MyPlugin.dll` in one folder share them. A plugin that already writes its own
  `MyPlugin.log` writes to the same file as `modLog`.
- Don't make one of these calls the last statement of a thread's main function, a present callback, a native watcher or a
  function you put in with `hookInstall`. The compiler can turn it into a jump, and then ViceHook can't tell whose call it
  is. Put another statement after it. Scripts, events, menu callbacks, key handlers, and pause and settings rows are fine.
- Not from `DllMain`.
- `configGetStringIn`, `configSetIn`, `configVersionIn` and `modLogIn` take the file's full path instead, for a plugin that
  runs other mods' scripts. ViceHook's, ViceMenu's and manifest files are refused.

## A plugin's manifest

Put `MyPlugin.manifest.ini` beside `MyPlugin.asi` to say what your plugin needs. A player with an older ViceHook, or
without a tool you run, is then told what's missing instead of the plugin failing in some odd way.

```ini
[plugin]
min_vicehook = 0.21.0
exports = textStyleCreate, layerDraw
tools = vicerpf.exe
```

`min_vicehook` is the oldest ViceHook it runs on, `exports` the ViceHook exports it calls, and `tools` the programs it
runs. A tool is found where ViceHook finds vicerpf.exe, in the mods folder, beside ViceHook.dll or on PATH. When
something is missing, ViceHook doesn't load the plugin. ViceHook.log and a notification name the plugin and each
reason, and `getPluginInfo` gives it the error `VH_PLUGIN_NEEDS` (`getPluginNeeds` has the text). `install.bat -Doctor`
checks the same and lists the plugin as a problem.

## The load report

Since next, ViceHook.log lists every plugin after each load, and every Lua mod after them. Each one is Loaded, Refused or
Skipped. Skipped means it was left out on purpose: it is switched off, set aside, off for this start (safe mode or a culprit
search), or waits for a game restart. A refused one has its reason and what to do about it:

```
load report, plugins: 1 loaded, 2 refused, 1 skipped
  Loaded  Garage.asi
  Refused  Radio.asi: it needs bass.dll, which isn't on this PC. Put bass.dll in the mods folder. It usually comes in the mod's own download.
  Refused  Old.asi: it is a 32-bit file, and the game only takes 64-bit ones. Get the 64-bit version of the mod.
  Skipped  Trainer.asi: it is switched off. Switch it on again on the Mods page.
load report, Lua mods: 1 loaded, 0 refused, 0 skipped
  Loaded  hud
```

ViceMenu's Mods page shows the same reason on the plugin's own page. ViceHook reads the plugin's file to find the
missing DLL or function. It does not run the plugin for that. `getPluginNeeds` gives the reason for every plugin that isn't
loaded. A script under `scripts` for ViceLuau or ViceJS is not in the report.

## Update check

Off until you say yes. With it off, ViceHook makes no request of any kind. The answer is `check` under `[updates]` in
`ViceHook.ini` (docs/INSTALL.md): `1` is yes, `0` is no, and no line means you haven't been asked. A menu asks once
(ViceMenu asks the first time you open it) and calls `updatesAnswer` with your answer. The `updates yes` and
`updates no` console lines do the same. An answer ViceMenu saved before (`checkUpdates` in `ViceMenu.ini`) is taken over once.

With yes, about 15 seconds after the game starts, and when a menu calls `updatesCheck` (at most once a minute),
ViceHook asks GitHub for the latest release of ViceHook and of each plugin that names one:

```
GET https://api.github.com/repos/OWNER/REPO/releases/latest
User-Agent: ViceHook
```

That is all that is sent: the request and the user agent, over https, to api.github.com. Nothing is downloaded and
nothing is installed. The answer gives the release's tag and its files' SHA-256, so you can check a file you download
yourself. A newer ViceHook, or newer plugins, show as one notification. `updatesList` gives a menu what was found
(ViceHook first, then each plugin; the full SHA-256 and the release page), and `updates` in the console prints it.
If GitHub doesn't answer, there is one line in `ViceHook.log` and nothing else.

A plugin takes part when its manifest says where its releases are:

```ini
[plugin]
version = 1.2.0
github = owner/repo
asset = MyPlugin-
```

`version` is the version of this file, `github` the repo (`owner/repo`), and `asset` the start of the release file's
name (the first file that starts so, not a `.sha256`). A plugin without `version` and `github` is not checked.

## When a plugin crashes

Since 0.12.0 a fault in a plugin's code stops only that piece: a script that faults ends, a keyboard handler, event
handler or native watcher that faults is dropped, and a menu callback that faults takes its page away. Each is named in
ViceHook.log. The third fault since the plugin loaded switches it off: its scripts end, and its handlers, event
subscriptions, menu pages and hooks go. ViceHook.log and a notification name it, and `getPluginInfo` reports
`VH_PLUGIN_SWITCHED_OFF` for it. The other plugins keep running. Reloading plugins (Insert) tries it again.

Since next a plugin whose own code crashed the game, stopped its script or got it switched off after three faults is set
aside: the next start leaves it out. ViceHook.log, a notification and ViceMenu's Mods page say which one, where in it
and when. For a crash or a stopped script, only an address in the plugin's own .asi counts, never one in the game, in
ViceHook or in another DLL. The three faults count wherever they happen, because ViceHook knows whose handler it called.
Turn it back on with the switch on the Mods page, `mods on MyPlugin.asi` in the console, or `turnPluginOn` from code.
After that the old crash doesn't count again. A new version of the file loads again by itself, so a rebuild needs
nothing. After a stopped script or three faults the game is still running, and reloading plugins then tries the plugin
again and clears its line. So the next start loads it too, unless it faults again. The list is `ViceHook-setaside.txt`
in the mods folder, and no mod file is touched. `getPluginInfo` reports `VH_PLUGIN_SET_ASIDE`, and `getPluginNeeds` has
the reason. ViceMenu, ViceLua, ViceLuau, ViceJS and ViceHook.NET are never left out, because the cause is usually a mod
they run. A crash of the game in one of them is named once at the next start. A stopped script or three faults in one of
them is only in ViceHook.log.

Since next [safe mode](INSTALL.md#safe-mode) loads no plugin, and a [culprit search](INSTALL.md#find-the-mod-behind-a-problem)
leaves out half of them each start. `getPluginInfo` reports `VH_PLUGIN_HELD` for a plugin left out that way.

When the game itself dies of a crash nothing caught, ViceHook writes `ViceHook-crash.txt` beside `ViceHook.dll`: the
exception, the module it happened in with the offset (`MyPlugin.asi+0x1030`), the plugins that were loaded and the
last 16 natives plugins called, with which plugin called each. It stays on your PC. ViceHook sends no crash report anywhere; the only thing it ever sends is the update check above, and that is off unless you turn it on.
The layer's own crash handling runs after it.

## VISE plugins

Since 0.13.0, ViceHook runs plugins written for VISE too. A VISE plugin is an `.asi` that exports
`vise_plugin_init`. Put it in the mods folder like any other plugin. ViceHook gives it a `vise_host_api_v1` table at
ABI 1.8, built from VISE's MIT header (`sdk/compat/vise/vise.h`, with its licence beside it), and ViceHook.log names
the plugin, its version and author. Nothing of this runs when no such plugin is there.

What each function does here:

- `log`, `read_log`: ViceHook.log. `read_log` gives the last 512 lines, each as level info.
- `register_tick`, `register_hud`: each VISE plugin gets a script of its own, which runs its ticks and then its HUD
  callbacks every frame. A tick may call natives. The HUD's draw table is in pixels of the game window and draws with
  the overlay. Rounded corners are square, and every text weight draws in the overlay's one font.
- `invoke_native`, `resolve_native_name`: natives by id on the script thread, up to 32 argument cells and 4 results.
  A name may have its namespace (`PLAYER::PLAYER_PED_ID`) or not.
- `subscribe_event`, `unsubscribe_event`, `emit_event`: ViceHook's event bus, shared with C++ plugins and Lua mods.
  Events are always delivered at the next tick, as `VISE_EVENT_EMIT_DEFERRED` asks. `VISE_EVENT_EMIT_EXCLUDE_SELF`
  works.
- `register_script`, `unregister_script`, `script_wait`: ViceHook script fibers, up to 64.
- `register_key`, `unregister_key`: ViceHook's keyboard handlers.
- `register_hook`, `unregister_hook`: `hookInstall` on the game image, with the expected bytes checked first.
- `is_menu_open`: 1 while ViceMenu, or another plugin, holds the keyboard.
- `target_image`: the game image, its build stamp and ViceHook's name for the build.
- `vise_plugin_shutdown` runs when plugins reload. It doesn't run when the game exits. Since next, it can call natives. It
  can't wait: no frame passes in it, so a loop that waits for the game to change never ends.

Not here yet, and their capability is 0: `register_ui` (VISE's own ImGui tabs) and the pause menu entries. They answer
`VISE_ERR_NOT_SUPPORTED`. So does `invoke_interface`, which takes VISE's own type ids. A fault in a tick, a HUD, a key
handler or an event handler drops that callback and counts against the plugin, as for any plugin.

## ScriptHook VI plugins

Since 0.13.0, ViceHook also runs ScriptHook VI plugins: an `.asi` that exports `shvi_plugin_load`. It gets
a `shvi_api` table at ABI 1.14, from the MIT header VISE wrote for that interface (`sdk/compat/shvi/shvi.h`, with its
licence beside it).

- Scripts, ticks and keys run as ViceHook's scripts and keyboard handlers. Each module's ticks run in a script of its
  own, every frame.
- Natives go by id, or by name as these plugins write them (`0x5649 << 48 | joaat` of the lowercase name), through
  the names in ViceHook's table.
- `input_block`, `notify`, `texture_load` and `draw_image` use ViceHook's input block, notifications and overlay.
  `draw_image` takes the colour's alpha as the opacity.
- `ped_create` is `spawnPed`. `game_image`, `game_find`, `game_hook` and `game_unhook` are `getGameImage`,
  `patternFind`, `hookInstall` and `hookRemove`. `game_call` calls a function with up to 12 arguments.
- `is_blocked` is 1 once an anti-cheat module was seen.
- `shvi_plugin_unload` runs when plugins reload. It doesn't run when the game exits. Since next, it can call natives. It
  can't wait: no frame passes in it, so a loop that waits for the game to change never ends.

Not here yet: `global_ptr`, `world_get_all`, `entity_ptr`, `static_ptr`, the present callbacks, calls into the game's
own scripts and their objects, contexts and tasks, and the subtitle and help box. They answer `SHVI_E_UNSUPPORTED`,
or null for a pointer. So does `game_call` with `SHVI_CALL_SCRIPT_HEAP`.

## vicerpf mods

Since 0.13.0 a plugin can install [vicerpf](https://github.com/0x000NULL/vicerpf) mods: textures, text labels, map
entities and the other game files vicerpf can rebuild. A vicerpf mod is a folder with `vicerpf-mod.json` (`vicerpf
mod init` writes it), or a zip of one. ViceHook runs vicerpf.exe for it. vicerpf rebuilds the archives and texture
stores the mod goes into, under `rpf\` of the mods folder. The first time, ViceHook also puts vicerpf's loader
(`vicerpf_mods.dll`) beside ViceHook.dll, and the layer loads it from the next start.

The game opens its archives and texture stores once, at boot. So a mod is used from the next start: tell the player
to restart when the job is done.

```cpp
int job = rpfModInstall("mods-in-my-menu\\neon-signs");  // a relative path is from ViceHook's folder
// later, from your script (each call returns at once):
switch (rpfModJobState(job)) {
case VH_RPFMOD_DONE:   showNotification("Neon signs installed: restart the game to see them"); break;
case VH_RPFMOD_FAILED: {
    char why[2048];
    rpfModJobOutput(job, why, sizeof(why));  // vicerpf's own message, and ViceHook's
    showNotification(why);
    break;
}
default: break;  // VH_RPFMOD_QUEUED or VH_RPFMOD_RUNNING: a rebuild can take minutes
}
```

- `rpfModInstall(path)` installs or upgrades. `rpfModUninstall(name)` removes a mod by its manifest's name.
  `rpfModList()` gives `vicerpf mod list --json` in its output, one JSON object per line.
- Jobs run one at a time, in the order asked, on a thread of ViceHook's own. vicerpf is all or nothing: a job that
  fails leaves the mods folder as it was.
- A job that can't start still gets an id and fails with the reason: no vicerpf.exe, no game folder, no such path.
- `rpfModInfo` says where ViceHook found vicerpf.exe and the game folder. The console's `rpfmod info`, `rpfmod list`,
  `rpfmod install PATH`, `rpfmod uninstall NAME` and `rpfmod job N` do the same by hand.

Where vicerpf.exe comes from: the release zip carries vicerpf and its loader in `vicerpf\`, and install.bat copies
them to `%LOCALAPPDATA%\ViceHook\vicerpf`. ViceHook looks there, in `vicerpf\` beside ViceHook.dll and on PATH; when it finds more than one copy it asks each for its version and uses the newest, and says which one in ViceHook.log.
`ViceHook.ini` can name both places:

```ini
[vicerpf]
exe=D:\tools\vicerpf\vicerpf.exe
game=D:\Games\GTA VI
```

The game folder is the one with `game_scarlett_master.exe`. Without `game=`, ViceHook uses `VICEHOOK_GAME_DIR`, then
the folder its game pictures come from (beside the game's executable, VODKA's launcher settings, or `LARP_GAME_DIR`,
which VODKA's Linux launcher sets), then the one install.bat asked for.

Limits:
- Replacing a file the game already has open fails. That happens when a mod changes an archive another mod already
  rebuilt. vicerpf leaves everything as it was. Install it again with the game closed (`install.bat -Mod`).
- A rebuild can write many GB. vicerpf rebuilds every archive a mod touches, from every installed mod.
- New models aren't there yet. vicerpf can't import a model, so a mod can replace textures but not add a new prop.
- Not run in the game yet in 0.13.0: the exports were tested against a stand-in vicerpf.exe (`tests/rpfmodtest.cpp`)
  and the real vicerpf 0.4.0 outside the game. The release zip bundles vicerpf 0.9.9 now.

## Copies of the saves

Since next. ViceHook copies the player's saves at startup and can put one back at the next start
([INSTALL.md](INSTALL.md#copies-of-your-saves)). A plugin can list the copies and ask for both:

```cpp
char list[8192];
savesList(list, sizeof(list));        // one JSON object per line, the newest first
if (savesRestore("20261222-183005"))  // an id from the list; 0: savesInfo says why
    while (savesState() == VH_SAVES_BUSY) WAIT(100);
if (savesState() == VH_SAVES_PENDING) { /* it goes in when the game starts again */ }
```

`savesBackup` makes a copy now and `savesCancel` takes a queued one back. `savesInfo` gives the save folder, the queued id
and what the last call did. `savesState` gives `VH_SAVES_FINISHING` after a start that put a copy in, until the old saves are
kept as a copy. It can also mean that a start stopped halfway. It is too late to cancel then. `VH_SAVES_ASKING`
means that a copy is queued, but the saves are more than a day newer than that or the PC's clock was set back. The next start
changes nothing then. Ask the player, and call `savesRestore` with the same id to put it in, or `savesCancel` to drop it.
Each call reads the queue file and the dates of the saves, so don't call `savesState` every frame. The saves of the running game don't change. Ask the player before you call `savesRestore`,
because it replaces all their saves. ViceMenu's Save backups page (Main → Mods) uses these calls. The restore is tested in
the game on larp only.

## Texture swaps

Since 0.25.0. A plugin can change a texture of the game's texture stores (`data\ttdb\...\*.ttpf`) while the
game runs, with no rebuild and no restart. The game reads a store texture's pieces from disk when it streams the
texture in. ViceHook hooks those reads and hands the game the plugin's bytes in place of the file's.

```cpp
// a texture of the banshee's tail lights, magenta: the key is its 64-bit name, the PNG has its size (1024 x 1024)
int id = textureReplace("data/ttdb/vehicles/ttdb_vehicles.ttpf", 0x70fdc96dc6b44b63ull, "C:\\mods\\lights.png");
// later
textureSwapRemove(id);
```

- `textureReplace(store, key, png)` runs vicerpf's `texture encode` (vicerpf 0.8.0 or later), which takes a second
  or more. Call it at load or from a thread of your own, not every frame. It returns an id, or 0 (ViceHook.log says
  why). `vicerpf refs <game> <model>` lists a model's textures and the store each one is in.
- `textureSwapAdd(store, offset, storedSize, size, bytes)` is the same for one piece whose bytes you made yourself.
- `textureSwapReads(id)` says how often the game has read a swap, and -1 once it's gone.
- A swap shows from the next time the game streams that texture in: a model not loaded yet, or one that loads again.
  A texture already in memory keeps its look until the game drops it (about a minute away from it, on larp).
- Removing a swap, or reloading the plugin that made it, gives the game the file's bytes again from the next read.
- A store texture is often shared by many models. Most vehicle textures are, so a swap shows on every model that
  uses it. A model's own textures inside its model file are not in a store, and these calls don't reach them.

## The interface list and the conformance plugin

[sdk/abi/exports.txt](../sdk/abi/exports.txt) lists every export, one per line: its name, the first release that had
it, and its declaration. A line is never removed or changed, so a plugin built against any release still loads.
`python tools/abi.py check build\Release\ViceHook.dll` fails when a listed export is gone from `main.h` or the DLL,
when its declaration changed, or when `main.h` has an export the list lacks. CI and `tools/release.ps1` run it. For a
new export, run `python tools/sync.py`: it adds the line, with `next` as its first release, and writes the other files made
from `main.h`.

The conformance plugin (`ViceHookConformance.asi`, a zip of its own on each release page from 0.12.0) checks a
ViceHook.dll in the game: every listed export is there and a set of them behave as this page says. Any build of the
interface can run it. See [sdk/conformance/README.md](../sdk/conformance/README.md). Results are in
[COMPAT.md](COMPAT.md#the-conformance-plugin).

## Hot reload

Press Insert, or type `reload` in the console. Every plugin gets unloaded and loaded again. Insert is the default,
unless [`ViceHook.ini`](INSTALL.md#vicehookini) moves it. Plugins load from copies in `%TEMP%\ViceHook`. So you can
rebuild an `.asi` straight into the mods folder while the game is running, and then press the reload key.
`GetModuleFileName` still gives a plugin its path in the mods folder.

A plugin that starts its own threads has to stop them in `DLL_PROCESS_DETACH`. If it changed something in the game,
it can put it back in a handler it gives to `unloadHandlerRegister()`. That handler runs on the script thread, where
natives work. It runs right before the reload unloads the plugin. It doesn't run when the game exits.

Since next: a reload can come while a game thread is still in one of a plugin's hooks. Then the plugin's old copy stays
in memory until the game closes. The new copy loads and its hooks run. The old one gets no `DLL_PROCESS_DETACH`, because
the thread may still need what that would free, and `ViceHook.log` names it. So stop your own threads in a handler you
give to `unloadHandlerRegister()` too. If ViceHook could not make its copies in `%TEMP%`, the plugin was loaded from the
mods folder itself. Then it is not loaded again, a message on screen says it needs a game restart, and `getPluginInfo()`
lists it with `VH_PLUGIN_NEEDS`.

- **A hook on a game function that calls `PLAYER_PED_ID`** can have ViceHook's tick inside it, and the reload runs in that tick.
  Then every reload keeps one more old copy of that plugin. A hook on `PLAYER_PED_ID` itself is refused.
- **A VISE plugin** has one of 16 places in its host, and a kept copy keeps its place. With a hook like that one, the plugin
  stops loading at the 16th reload and needs a game restart. `ViceHook.log` says there is no room.
- **The look at the threads stops the game for a moment.** On larp it was up to 2.8 ms with 180 threads.
- **What ViceHook can't see**, so a reload can still crash the game: a hook the plugin set with a library of its own, a
  thread the game has parked in a detour on a stack that no thread is running on, a detour called from a thread that has no
  code of the game further up its stack, a caller that got there without a plain call instruction, a detour more than 2
  MB down a stack, and a copy that stayed in memory whose hook then calls into another plugin that was freed.

A plugin can ask for the same reload with `pluginsReload()`. A mod manager would do that after switching a plugin on
or off. `getPluginCount()` and `getPluginInfo()` list the plugins of the last load. That includes the ones that
failed, and why.

## How the GTA VI script VM differs from GTA V

- Natives don't have name hashes. Each native's handler has its own 64-bit id. It writes the id out when it's
  called with a negative argument count. ViceHook reads those ids from the game's code at startup and binds natives
  by id. So there are no hard-coded addresses. 6,820 of the 6,829 known ids bind on 1.0.2.1.
- Arguments and results are 8-byte cells. An entity is a 16-byte reference (two cells, `Entity` in `types.h`). GTA V
  had an int handle. A `Vector3` is two cells: x and y in one, z in the next.
- A native that writes through a pointer you pass (a float, a vector, an entity) can use 16-byte vector stores. Give
  each such buffer 16-byte alignment, for example `alignas(16) float normal[4];`. A buffer with less faults with
  0xC0000005 (access violation) or not, depending on where the compiler put it on the stack.
  `GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD` did that in ViceMenu on 2026-12-16. `GET_SHAPE_TEST_RESULT` writes its end
  point and normal the same way. `raycast` calls it for you with aligned memory, and your `VhRayHit` can be anywhere.
- Headings are in radians. Model keys are 64-bit.
- `SET_PLAYER_MODEL` does nothing in build 1.0.2.1. It only queues a request in a ring that no code reads. No game
  script calls it. When the game switches between the leads it uses a native the table does not name
  (`_0x0AB768C90340657C`, called as `(GET_PLAYER_INDEX(), ped, FALSE, TRUE, FALSE)`). ViceHook's table names it
  `VI_CHANGE_PLAYER_PED`. So ViceMenu's Change model
  spawns a ped of the model and switches the player into it the same way
  ([research/player-model.md](research/player-model.md)).
- There's no global array. Shared script state is in module statics.
- Driving styles and pilot task arguments, with the ones checked in game: [DRIVING.md](DRIVING.md).
- There are no script drawing natives, because the UI is data-bound. That's why ViceHook has its own overlay. It's
  described below.

### The overlay

The overlay is a click-through layered window over the game, drawn with Direct2D. VIctory runs borderless, so it
shows. It's hidden when there's nothing to draw.

Some setups have no Direct2D DC target. That's Wine, or a DXVK `dxgi.dll` without `DXGID3D10CreateDevice`. There
the same picture is painted in software, with the text drawn by GDI. That's been there since 0.6.0. It came from
Woovie's PR #8, which they tested under Wine.

The rest of this came from ACDevkit's Kerosene build:

- The window has no owner. An owned window made the game grey out as "not responding".
- It covers the game's window in physical pixels, on any monitor.
- It stays on the game while another program is in front, as long as nothing of that program covers the game
  (Discord on a second monitor, for example).
- It's kept out of Lossless Scaling's and Magpie's capture and drawn over their scaled picture.
- It only repaints the part that changed.
- `ViceHook.log` says where the window went, and why when a menu is drawn but not shown.

If the menu shows up in the wrong place, make an empty file named `overlay-legacy-dpi.txt` next to `ViceHook.dll`.
That turns the per-monitor DPI handling off.

### Native names

The names in `natives.h` come from the GTA VI NativeDB (see [NOTICE.md](../NOTICE.md)). Each wrapper has the
entry's confidence. `verified-*` names are checked in game. `corroborated` ones match the code layout. `guide` names
are unchecked. Arguments marked `Any` are unknown.
