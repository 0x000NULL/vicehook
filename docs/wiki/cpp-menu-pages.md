# Add menu pages from a C++ plugin

Your plugin can put its own page in ViceMenu without drawing a menu itself. It can also add a row to the game's pause menu, open the game's alert page, and add a tab to the game's Settings screen.

This plugin adds a page called "Quick tools" with one item of each kind you'll use most.

```cpp
#include "natives.h"

static bool g_slow = false;
static int g_speed = 50;

static void healMe(int, int, int, void*) {
    ENTITY::SET_ENTITY_HEALTH(PLAYER::PLAYER_PED_ID(), 200, Entity{}, FALSE, FALSE);
    showNotification("Healed");
}

static void applySpeed() { MISC::SET_TIME_SCALE(g_slow ? g_speed / 100.0f : 1.0f); }

static void slowMotion(int, int, int on, void*) {
    g_slow = on != 0;
    applySpeed();
}

static void setSpeed(int, int, int value, void*) {
    g_speed = value;
    applySpeed();
}

static void setTime(int, int, int choice, void*) {
    const int hours[] = {6, 12, 20, 0};
    CLOCK::SET_CLOCK_TIME(hours[choice], 0, 0, FALSE);
}

// Runs once before a reload unloads the plugin: put back what it changed
static void onUnload() {
    if (g_slow) MISC::SET_TIME_SCALE(1.0f);
}

static void addItem(int page, int kind, const char* label, VhMenuCallback callback, const char* options = nullptr,
                    int link = 0) {
    VhMenuItem item = {};
    item.size = sizeof(item);
    item.kind = kind;
    item.label = label;
    item.options = options;
    item.callback = callback;
    item.link = link;
    if (kind == VH_ITEM_SLIDER) item.value = g_speed, item.min = 10, item.max = 100, item.step = 5;
    menuItemAdd(page, &item);
}

static void scriptMain() {
    for (;;) WAIT(1000);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        scriptRegister(module, scriptMain);
        unloadHandlerRegister(module, onUnload);
        const int world = menuPageAdd(module, "Quick tools: world");
        addItem(world, VH_ITEM_CHOICE, "Time of day", setTime, "Morning\nNoon\nEvening\nMidnight");
        addItem(world, VH_ITEM_TOGGLE, "Slow motion", slowMotion);
        addItem(world, VH_ITEM_SLIDER, "Slow motion speed", setSpeed);
        const int page = menuPageAdd(module, "Quick tools");
        addItem(page, VH_ITEM_INFO, "A page from a plugin", nullptr);
        addItem(page, VH_ITEM_ACTION, "Heal me", healMe);
        addItem(page, VH_ITEM_LINK, "World", nullptr, nullptr, world);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}
```

Open ViceMenu and go to **Plugins**. Your page is in the list. See [Plugins in ViceMenu](menu-mods.md#plugins).

<!-- picture: cpp-menu-page | ViceMenu > Plugins > Quick tools, with the info line, Heal me and World showing. Setup: the sample plugin from this page in mods -->

## Pages in ViceMenu

These are since 0.12.0 unless the table says so. They work from any thread, so you can add pages in `DllMain`.

| Export | |
|---|---|
| `menuPageAdd(module, title)` | Adds a page and returns its id. The title is 1 to 128 bytes. 0 means the title was bad. |
| `menuItemAdd(page, &item)` | Adds an item to the end of a page and returns its index, from 0. -1 means the page or the item was bad. It copies the item and its texts. |
| `menuItemSet(page, item, value)` | Changes the value of a toggle, choice or slider. It does not run your callback. |
| `menuPageOpen(page)` | Asks the menu to open this page. |
| `menuPageClear(page)` | Takes every item out, so you can fill the page again. The page keeps its id and its place in the list. FALSE for no such page. Since 0.39.0. |
| `menuPageRemove(page)` | Takes the page out. FALSE for no such page. Since 0.39.0. |

Clear and fill a page from your script, not from another thread. A press goes by the item's index, so it could reach the item that has just taken that index.

Fill a `VhMenuItem` for each item. Set `size` to `sizeof(VhMenuItem)`, and set `kind`:

| Kind | What the player gets | Your callback's `value` |
|---|---|---|
| `VH_ITEM_ACTION` | A line to press. | 0 |
| `VH_ITEM_TOGGLE` | On or off. | 0 or 1 |
| `VH_ITEM_CHOICE` | One of the lines in `options`, split by `\n`. | The index of the choice, from 0 |
| `VH_ITEM_SLIDER` | A number from `min` to `max` in steps of `step`. | The number |
| `VH_ITEM_LINK` | Opens the page in `link`. Make that page first. | No callback |
| `VH_ITEM_INFO` | A line to read. | No callback |

A label is 1 to 256 bytes. The options of one choice are up to 4,096 bytes. A page holds up to 2,000 items.

Things to know about the callback:

- It runs on the script thread as your plugin's script, so you can call natives in it.
- Don't call `WAIT` in it. Set a variable and let your script do the long work.
- If it crashes, ViceHook takes the page out and names it in `ViceHook.log`.
- `ctx` is your own pointer. ViceHook gives it back to you and does nothing else with it.

Your pages go away when your plugin unloads. A [hot reload](hot-reload.md) runs `DllMain` again, so they come back.

A menu value isn't saved. Keep it in a file if you want it next time: see [Settings](cpp-events-and-storage.md#settings).

## Draw the pages in your own menu

ViceMenu is one reader of these pages. If you write a menu of your own, it can show every plugin's pages too.

| Export | |
|---|---|
| `menuRegistryVersion()` | A number that changes whenever a page, an item or a value changes. Read the pages again when it does. Any thread. |
| `menuPageList(ids, cap)` | Fills `ids` with the page ids and returns how many pages there are. Any thread. |
| `menuPageInfo(page, title, cap)` | Copies the title and returns the number of items, or -1 for no such page. Any thread. |
| `menuItemInfo(page, item, &out, label, labelCap, options, optionsCap)` | Copies one item and its texts. Returns its kind, or -1. The callback is left out. Set `out.size` first. Any thread. |
| `menuItemUse(page, item, value)` | Does what the player using the item does: sets the value and runs the callback. FALSE for a link or an info line. Call it from your script. |
| `menuTakeOpen()` | The page a plugin asked to open with `menuPageOpen`, once, or 0. Any thread. |

## Add a row to the pause menu

Since 0.28.1. Your plugin can have its own row in the game's pause menu, below Settings. There's room for 4 rows from all plugins together. Since 0.37.0 each row has a name of its own in the game's list. Before that all of them had the name of the Settings row, and with two rows Down on a controller didn't reach the second one.

| Export | |
|---|---|
| `pauseRowAdd(label, text, fn, ctx)` | Adds a row and returns its id, or 0 with the reason in `ViceHook.log`. The label is 1 to 127 bytes and the text up to 511. |
| `pauseRowRemove(id)` | Takes the row out. |
| `pauseRowInfo(id, &info)` | Fills a `VhPauseRowInfo`: whether rows are ready, the row is in the list, it has the focus, how often it was picked, and whether its page is open. |
| `pauseRowPass(id, pass)` | With TRUE, a pick goes on to the game, which opens Settings, and your page does not open. FALSE goes back to the page. Since 0.29.2. |

When the player picks the row, `fn(id, ctx)` runs and the game's alert page opens. It has your label as the heading, your text as the body and a Back button.

`fn` runs on the game's UI thread, not the script thread. Don't call natives in it. Set a flag and let your script act on it.

The game reads the pause menu's layout when the pause menu first opens in a run. Add the row in [`ViceHookOnLoad`](asi-mods.md#a-plugin-that-uses-vicehookonload) to have it from the start.

This plugin adds a row that heals the player:

```cpp
#include <atomic>

#include "natives.h"

static std::atomic<bool> g_heal{false};

// Runs on the game's UI thread: set a flag, and call no natives.
static void onPick(int, void*) { g_heal = true; }

static void scriptMain() {
    for (;;) {
        if (g_heal.exchange(false)) {
            const Ped me = PLAYER::PLAYER_PED_ID();
            ENTITY::SET_ENTITY_HEALTH(me, PED::GET_PED_MAX_HEALTH(me), Entity{}, FALSE, FALSE);
            showNotification("Healed");
        }
        WAIT(0);
    }
}

extern "C" __declspec(dllexport) void ViceHookOnLoad() {
    pauseRowAdd("Heal me", "You are healed when you go back to the game.", onPick, nullptr);
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

## The game's alert page

Since 0.29.2. This is the game's own full page with a heading, a text and up to 4 buttons. It shows over the game and over the pause menu.

| Export | |
|---|---|
| `alertOpen(heading, body, buttons)` | Opens a page and returns its id, or 0 with the reason in the log. The heading is 1 to 127 bytes and the body 1 to 4,095, with line breaks allowed. `buttons` has one label per line, 1 to 4 lines of 1 to 63 bytes. Null gives one Back button. |
| `alertUpdate(id, heading, body, buttons)` | Changes a page. A null heading or null buttons keeps what it has. The body is always needed. If a press closed the page, it shows again. |
| `alertPoll(id)` | The button that was pressed last, 1 to 4, and clears it. 0 for none, -1 for no such page. |
| `alertState(id)` | -1 for no such page. Else bit 0 is set while the game holds the page, and bit 1 while a press waits for `alertPoll`. |
| `alertClose(id)` | Closes the page and frees its id. |

A press closes the page, but its id stays until you call `alertClose`. 8 pages can be open at once from all plugins. When all 8 are in use, `alertOpen` takes over the oldest one that was pressed and read.

Nothing calls into your plugin. Ask from your script:

```cpp part
const int page = alertOpen("Reset the car?", "This puts your last car back where you left it.", "Reset\nKeep");
int pressed = 0;
while (page && (pressed = alertPoll(page)) == 0) WAIT(0);
if (page) alertClose(page);
if (pressed == 1) showNotification("Reset");
```

## A tab in the game's Settings screen

Since 0.29.2. Your tab comes after the game's own tabs.

Up to 0.37.0, a tab from a mod also stops some of the game's own rows. Pressing A on a row that opens a controller page does nothing until the game starts again without the tab. We found that in the code and haven't seen it in the game yet.

| Export | |
|---|---|
| `settingsSectionAdd(label)` | Adds a tab and returns its id, or 0 with the reason in the log. The label is 1 to 63 bytes. Up to 4 tabs from all plugins. |
| `settingsSectionRemove(id)` | Takes the tab out with its rows. |
| `settingsRowAdd(section, label, fn, ctx)` | Adds a row to your tab and returns its id, or 0. Up to 16 rows from all plugins. `fn(id, ctx)` runs when the player picks it. |
| `settingsRowRemove(id)` | Takes the row out. |

A tab shows the next time the Settings screen opens, and a row the next time its tab is shown. Add them in `ViceHookOnLoad` to have them from the start.

`fn` runs on the game's UI thread, so keep it short and don't call natives in it. A row is only a line to pick. It has no on/off or slider of its own.

## Limits

- Pause rows, alert pages and Settings tabs need code ViceHook finds in the game. Ask `getHookFeature("pauseRowAdd")`, `getHookFeature("alertOpen")` or `getHookFeature("settingsSectionAdd")` before you count on them. Since 0.37.0 the first two say 0 when rows or pages are off. Before that they always said 1. See [Versions and features](cpp-compatibility.md#versions-and-features).
- If another loader starts your plugin before ViceHook is ready, `getHookFeature` says 0 for these at first. Since 0.38.0 a pause row you add that early waits, and goes in when ViceHook is ready. `pauseRowInfo` says `ready` then. An alert page or a Settings tab gives 0, so ask again later. Up to 0.37.0, one early `pauseRowAdd` turned pause rows off for every mod until the game restarted.
- While VISE runs, pause rows and alert pages are off. See [ViceHook and VISE together](vise-together.md#what-doesnt-work).
- Labels are UTF-8. Pause rows and Settings rows can't have control characters such as a line break.
- Everything a plugin added goes when the plugin unloads.

## Next

- [Read keys and the pad](cpp-input.md)
- [Events, sound and settings files](cpp-events-and-storage.md)
- [Make a menu in Lua](lua-menu.md)
