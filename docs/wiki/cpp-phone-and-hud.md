# Map markers, HUD messages and phone apps in C++

What a C++ plugin can put on the map, on the game's own HUD and on the in-game phone. The plugin below marks the spot where you press F10 and tells you with the game's own hint box.

```cpp
#include <atomic>

#include "natives.h"

static std::atomic<bool> g_mark{false};

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key == VK_F10 && !wasDown && !isUp) g_mark = true;
}

static void scriptMain() {
    int marker = 0;
    for (;; WAIT(0)) {
        if (!g_mark.exchange(false)) continue;
        if (marker) mapMarkerRemove(marker);
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
        marker = mapMarkerAdd(at, VH_MARKER_OBJECTIVE);
        if (marker) hudHint("Marker", "This spot is on your map now.", 5.0f);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
```

<!-- picture: cpp-marker-hint | the plugin above: a pink dot on the minimap where the player stands and the game's hint box titled "Marker" -->

A reload takes away your markers, labels, phone tiles and pictures. Make them in `scriptMain`, so they come back. A button prompt, an objective or a hint of the game's HUD isn't taken away, so clear those in an [unload handler](hot-reload.md). "Script only" below means it has to be called on the script thread, so not from a key handler or a thread of your own.

## Map markers

| Export | |
|---|---|
| `mapMarkerAdd(pos, style)` | Puts a marker at a place. Returns its id, or 0 when the game made none. Script only. Since 0.10.0. |
| `mapMarkerAddForEntity(entity, style)` | One that ViceHook moves to the entity every frame. When the entity is gone it stays at the last place, so remove it yourself. Script only. Since 0.10.0. |
| `mapMarkerMove(id, pos)` | Moves it. One that followed an entity stops following. Script only. Since 0.10.0. |
| `mapMarkerRemove(id)` | Takes it off the map. Script only. Since 0.10.0. |
| `mapMarkerName(id, label)` | Names it on the map with one of the game's text labels. `label` is the joaat of the label's key, so `CT_CONTACTS` shows "Contacts". Script only. Since 0.10.0. |
| `mapMarkerInfo(id, &info)` | Fills a `VhMarkerInfo` with what the game holds now: `style`, `sprite`, `category` and `scale`. FALSE when it can't. Script only. Since 0.14.0. |

`mapMarkerMove`, `mapMarkerRemove` and `mapMarkerName` give FALSE for an id the first two didn't return.

The style decides how a marker looks and which filter row of the pause map it is under. These four are seen drawn on the map and the minimap:

| Style | What you see |
|---|---|
| `VH_MARKER_WAYPOINT`, or 0 | a green pin |
| `VH_MARKER_FRIENDLY` | a small blue dot |
| `VH_MARKER_OBJECTIVE` | a pink dot |
| `VH_MARKER_SAFEHOUSE` | the safehouse icon, under Safehouses in the map's list |

Any joaat of a `BLIP_STYLE_*` name works as a style, but some make a marker that isn't drawn. `BLIP_STYLE_ENEMY` and `BLIP_STYLE_PLAYER_VISIBLE` did that.

## Change a marker's icon, colour and size

| Export | |
|---|---|
| `mapMarkerSprite(id, sprite)` | Its icon. `sprite` is the joaat of one of the game's `blip_` names, or a sprite from `mapSpriteAdd`. The map then names the marker after the sprite. Script only. Since 0.14.0. |
| `mapMarkerColour(id, colour)` | Its colour: one of the `VH_MARKER_COLOUR_` values, any other blip modifier of the game, or 0 for the style's own. Script only. Since 0.14.0, and it works since 0.17.0. |
| `mapMarkerScale(id, scale)` | Its size, as a multiple of the sprite's own, above 0 and up to 10. It stays when the sprite changes. Script only. Since 0.14.0, and it works since 0.32.0. Before that it returned TRUE and changed nothing. |

The colours are `RED`, `GREEN`, `LIGHT_BLUE`, `YELLOW`, `GOLD`, `ORANGE`, `PURPLE`, `PINK`, `WHITE` and `GREY`. Use the safehouse style for a marker with an icon: a friendly marker is only a dot on the minimap, whatever its sprite is.

This puts a gold bank icon on the car you are in:

```cpp part
const Ped me = PLAYER::PLAYER_PED_ID();
const Vehicle car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
static int marker = 0;
if (car.valid() && !marker) {
    marker = mapMarkerAddForEntity(car, VH_MARKER_SAFEHOUSE);
    mapMarkerSprite(marker, 0x8A7166BC);  // blip_location_bank
    mapMarkerColour(marker, VH_MARKER_COLOUR_GOLD);
}
WAIT(0);
```

[examples/map-markers](../../examples/map-markers) is a whole mod with markers, in Lua. The calls are the same.

## A route on the map

| Export | |
|---|---|
| `mapRouteAdd(pos, colour)` | Draws a route to a place, like a mission's. Returns its id, or 0 when it made none. Script only. Since next. |
| `mapRouteAddForEntity(entity, colour)` | One to an entity. It is made again when the entity has moved 10 m, every 2 seconds at most, and ends when the entity is gone. Script only. Since next. |
| `mapRouteAddForMarker(marker, colour)` | The same for a map marker: an id from `mapMarkerAdd`, or any blip id. Script only. Since next. |
| `mapRouteInfo(id, &info)` | Fills a `VhRouteInfo`: `state`, `metres` and `shown`. FALSE for a route that is gone. Script only. Since next. |
| `mapRouteRemove(id)` | Takes it off. FALSE for one that is gone already. Script only. Since next. |

The game has room for one route of a mod, so all plugins and Lua mods share one. `mapRouteAdd` gives 0 while another mod's route is on, while the game uses that room itself, for a place at 0, 0, 0, and for an entity or a marker that isn't there. ViceHook.log says so when the room is taken.

A mission can take the room at any time. Then your route is gone, and `mapRouteInfo` says FALSE. ViceHook never touches the player's waypoint or a mission's route.

The HUD shows the distance of your route only while the player has no waypoint and no mission has a route. `metres` is always yours.

The colour is `VH_ROUTE_OBJECTIVE` (or 0), `VH_ROUTE_RED` or `VH_ROUTE_WAYPOINT`. `state` is `VH_ROUTE_WORKING` while the game looks for the way, then `VH_ROUTE_READY`, or `VH_ROUTE_NO_PATH`. `metres` is the length of the way, and 0 until it is ready. A route to something that moves is made again, and then it says `VH_ROUTE_WORKING` and 0 for a moment. `shown` is 0 while the game hides the route, and it can still be 0 for a moment after `VH_ROUTE_READY`.

A route stays on when the player arrives, so remove it then. A reload takes it away, and so does a fault that stops your script.

This marks a place and draws the way to it, until the player is there:

```cpp part
static int marker = 0, route = 0;
if (!marker) {
    marker = mapMarkerAdd(Vector3{-1035.0f, -2730.0f, 20.0f}, VH_MARKER_OBJECTIVE);
    route = mapRouteAddForMarker(marker, VH_ROUTE_OBJECTIVE);
}
VhRouteInfo way{};
if (route && mapRouteInfo(route, &way) && way.state == VH_ROUTE_READY && way.metres < 15) {
    mapRouteRemove(route);
    route = 0;
}
WAIT(0);
```

## Your own map icons

A marker can show a picture you made. The picture has to be in a texture dictionary that your mod streams as a loose file. A PNG beside your plugin doesn't work here.

1. Make a white picture on a clear background. The map tints an icon with its marker's colour.
2. Put it in a texture dictionary, `mymod_icons.ztd`, with vicerpf. `vicerpf mod pack --loose` writes the loose file.
3. The file goes in `loose\<your mod>\stream\` in the mods folder. In a mod package it is `data/stream/mymod_icons.ztd`. [How to package a mod](../PACKAGE.md) has both.
4. The player needs vicerpf's mod loader, 0.2.1 or newer. It reads the loose file.
5. Load the dictionary in your script, make a sprite of the picture, and give it to a marker:

```cpp part
static int marker = 0;
static bool done = false;
if (!done) {
    const int state = pictureDictionaryLoad("mymod_icons");  // 1 loaded, 0 still loading, -1 no such dictionary
    if (state == -1) {
        logLine("My plugin: the game has no mymod_icons. Is vicerpf's mod loader installed?");
        done = true;
    } else if (state == 1) {
        const uint32_t star = mapSpriteAdd("mymod_icons", "star");
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
        if (star) marker = mapMarkerAdd(at, VH_MARKER_SAFEHOUSE);
        if (marker) {
            mapMarkerSprite(marker, star);
            mapMarkerColour(marker, VH_MARKER_COLOUR_PURPLE);
        }
        done = true;
    }
}
WAIT(0);
```

<!-- picture: cpp-own-map-icon | the pause map with one marker that shows a mod's own white star tinted purple, next to a stock bank icon -->

| Export | |
|---|---|
| `pictureDictionaryLoad(dictionary)` | Asks the game for a dictionary: 1 loaded, 0 still loading (ask again on a later frame), -1 none of that name. It stays loaded until a reload. Script only. Since 0.20.0. |
| `mapSpriteAdd(dictionary, texture)` | Makes a map sprite from one picture of a loaded dictionary, for `mapMarkerSprite`. 0 when it can't, and ViceHook.log says why. Script only. Since 0.20.0. |
| `mapSpriteSwap(sprite, dictionary, texture)` | Shows your picture in place of one of the game's own sprites, everywhere the game uses it. The `~BLIP_...~` icons in texts change too. `sprite` is the joaat of its `blip_` name. Script only. Since 0.20.0. FALSE for a sprite the game doesn't have, and for the 44 without a picture of their own, such as `blip_emoji_halo`. Before, about one sprite in four didn't change. Since 0.32.0, it is meant to cover the rest. We checked 3 of them in the game. |
| `mapSpriteRestore(sprite)` | Gives the game's sprite back. 0 takes back every sprite, the added ones too. Script only. Since 0.20.0. |
| `uiPictureSwap(key, dictionary, texture)` | Shows your picture in place of one in the game's UI, such as a stock phone icon or a radio tile. `key` is the picture's name64. Script only. Since 0.20.0. |
| `uiPictureRestore(key)` | Gives the UI picture back. 0 gives all of them back. Script only. Since 0.20.0. |
| `uiPictureLoad(utf8Path, name)` | Loads a PNG, a JPEG or another file Windows knows as a picture for the game's UI. No dictionary needed. The path is a full one. Returns the picture's key, the name64 of `name`, for `phoneAppAdd`'s icon and other places that take a UI picture. 0 when it can't, and ViceHook.log says why. The same name again replaces it. Script only. Since next, not in the game yet. |
| `uiPicturePixels(name, w, h, rgba)` | The same from pixels, 4 bytes each: R, G, B and A, with straight alpha. ViceHook copies them. A side is 1 to 4096. Script only. Since next. |
| `uiPictureBind(key, picture)` | Shows a loaded picture where the game shows its UI picture `key`. 0 for `picture` gives the game's back, and so does `uiPictureRestore`. Any thread. Since next. |
| `uiPictureRelease(key)` | Lets a loaded picture go. What is on screen stays until its screen is made again. A plugin reload releases them all. Any thread. Since next. |

Some of the game's sprites draw the same picture. `blip_store_food_burgershot` and `blip_store_food_peewees` both draw `blip_store_food_takeaway`. A swap changes all of those, and the last swap of a picture shows. Since 0.32.0 a swap takes the picture from the sprite's own record. Before, about one sprite in four didn't change.

For 347 sprites, such as `blip_location_bank`, the pause map draws another sprite in its place. For all but 3 of them that one has the same picture, so a swap covers both. The game's files and code say so. We haven't seen it in the game yet.

Before 0.28.1 the pause map drew a bank icon for an added sprite. The minimap was right.

The game's UI keeps a picture it has already made. Close and open the phone or the map to see a swap. The phone's wallpaper is one of these pictures too. Its key is `0xc58e8a5d46542b25` on game build 1.0.2.1.

## The objective line, hints and subtitles

These use the game's own HUD, so they look like the game's. All of them are script only. Text can't hold control characters such as a new line.

| Export | |
|---|---|
| `hudObjective(text, ms)` | The objective line, up to 255 bytes, for up to 60,000 ms. 0 leaves it up. FALSE while the game shows an objective of its own, which is never replaced. Script only. Since 0.14.0. |
| `hudObjectiveClear()` | Takes away words `hudObjective` put there. Script only. Since 0.14.0. |
| `hudObjectiveGet(out, cap)` | Copies what the line says now. Returns the length, or -1 when it can't be read. Script only. Since 0.14.0. |
| `hudHint(title, body, seconds)` | The game's hint box, up to 60 seconds. `title` can be `nullptr`. Up to 255 bytes each. Returns an id, or 0. Script only. Since 0.14.0. |
| `hudHintClear(id)` | Takes a hint down early. Script only. Since 0.14.0. |
| `hudMessageStatus(id)` | What the game says about a hint now. It reads hints only. Script only. Since 0.14.0. |
| `hudSubtitle(text, ms)` | A subtitle, up to 511 bytes, for 1 to 30,000 ms. Returns a handle, or 0. Script only. Since 0.14.0. |
| `hudSubtitleClear(handle)` | Takes a subtitle down early. Script only. Since 0.14.0. |
| `hudSubtitleCount()` | How many subtitles the game has given out since it started, or -1. Script only. Since 0.14.0. |
| `hudNotice(kind, text, seconds)` | A one-line message: `VH_NOTICE_TIP` or `VH_NOTICE_TOAST`. Up to 255 bytes and 60 seconds. Returns an id, or 0. Script only. Since 0.14.0. |
| `hudNoticeClear(kind, id)` | Takes a notice down early. Script only. Since 0.14.0. |

For a message that doesn't depend on the game's HUD, use [showNotification](cpp-drawing.md#a-message-in-the-corner).

## Text cards

`hudTextCard` shows the game's own card for a text message. It is only shown: nothing goes in the game's messages, and nothing in the save. Since 0.33.0, build 1.0.2.1.

```cpp part
int page = layerBegin(0);
drawRect(0, 0, 1, 1, 0x10141CFF);
layerEnd();
int card = hudTextCard("Brian", "Come over when you can.", 0, 8.0f, page);
```

| Export | |
|---|---|
| `hudTextCard(sender, text, picture, seconds, layer)` | Shows the card and gives its id, 0 when it can't. Script thread only. Since 0.33.0. |
| `hudTextCardStatus(id)` | The game's number for its state. Script thread only. Since 0.33.0. |
| `hudTextCardOpened(id)` | Whether the player opened the phone on it. Script thread only. Since 0.33.0. |
| `hudTextCardClear(id)` | Takes the card or its page down. Script thread only. Since 0.33.0. |

- When the player opens the phone while the card is up, `page` becomes the phone's screen, as with `phoneScreenShow`, and the card is taken down. The page comes off when the phone closes, when an item of the phone is chosen, or with `hudTextCardClear(card)`. The phone then shows the layer it had before, if there was one.
- The event `phone_card` comes with `{"id":card}`. `hudTextCardOpened(card)` says the same for the last 16 cards.
- `picture` is the name64 of a texture's name, 0 for none. A contact's own is what `PED::_0xDA5A36CE85898F68` returns for the hash of the character's name.
- The game puts its cards in a line and can hold one back, so an id is no promise that the card was seen. `hudTextCardStatus(card)` is the game's own number for its state. 6 is gone.
- The card has no button prompt. The game's home screen stays under the page and still gets the buttons.
- It was made from the game's scripts.

Lua: `vh.phone.text(sender, text, {picture =, seconds =, layer =})` and `vh.on("phone_card", fn)`.

## Ask the player with a button prompt

| Export | |
|---|---|
| `hudPrompt(text)` | The game's button prompt: A on a pad, E on the keyboard. It stays until you delete it. Returns a handle, or 0. Script only. Since 0.14.0. |
| `hudPromptFor(text, action)` | The same on another button. `action` is the joaat of `INPUT_CONTEXT_B`, `_X` or `_Y`. Script only. Since 0.16.0. |
| `hudPromptPressed(handle)` | TRUE when the player pressed it since the game's last update. Ask every frame. Script only. Since 0.14.0. |
| `hudPromptShown(handle)` | Whether the game still has it. Script only. Since 0.14.0. |
| `hudPromptDelete(handle)` | Takes it away. Script only. Since 0.14.0. |

Two prompts on two buttons make a choice:

```cpp part
const int yes = hudPrompt("Fix the car");
const int no = hudPromptFor("Leave it", 0x3B24C470);  // INPUT_CONTEXT_B
while (yes && no) {
    WAIT(0);
    if (hudPromptPressed(yes)) {
        hudSubtitle("Fixed.", 3000);
        break;
    }
    if (hudPromptPressed(no)) break;
}
hudPromptDelete(yes);
hudPromptDelete(no);
WAIT(5000);
```

## Change a text of the game

| Export | |
|---|---|
| `textLabelSet(label, text)` | Gives a text label your words wherever the game shows it, its own labels too. `label` is the joaat of the label's key. Up to 511 bytes. Up to 1,024 labels for all plugins together. Since 0.38.0. It was 896 since 0.32.0, and 256 before. It can change while it shows. Any thread. Since 0.16.0. |
| `textLabelClear(label)` | Gives the game's own text back. Any thread. Since 0.16.0. |
| `textLabelGet(label, out, cap)` | Copies the text the game would show for a label now. Returns its length, or 0 for a label the game doesn't have. Any thread. Since 0.16.0. |

One label more than fits is refused, and `ViceHook.log` says so once. Your labels go when your plugin reloads. `[text] labels=0` in `ViceHook.ini` refuses every label (since 0.32.0).

## A phone app with its own screen

A plugin can add a tile to the home screen of the in-game phone and draw the app behind it. No UI mod and no game file is needed.

The game only names and opens its own apps. So your plugin does three things: it adds the tile, it watches which tile has focus, and it draws the app on the phone's screen when the tile is chosen. This whole plugin does that. It needs ViceHook 0.26.0 or newer:

```cpp
#include <stdlib.h>
#include <string.h>

#include "natives.h"

static const uint32_t kApp = 0x4D594150;             // any id no game app has
static const uint64_t kIcon = 0x7F76BAFA77B67264ull;  // the game's grey placeholder icon
static HMODULE g_module = nullptr;
static bool g_open = false;                           // our tile was chosen

// The event comes on the script thread, so a plain bool is fine.
static void onSelect(const char*, const char* json, void*) {
    const char* id = strstr(json, "\"focused\":");
    const bool home = strstr(json, "\"home\":true") != nullptr;
    if (id && home && strtoul(id + 10, nullptr, 10) == kApp) g_open = true;
}

static int makeName() {
    const int layer = layerBegin(0);
    drawRect(0.35f, 0.85f, 0.30f, 0.055f, 0x2A5CAADC);
    drawText("My app", 0.5f, 0.864f, 0.025f, 0xFFFFFFFF, 1);
    layerEnd();
    return layer;
}

static int makeScreen() {
    const int layer = layerBegin(0);
    drawRect(0.0f, 0.0f, 1.0f, 1.0f, 0x16202CFF);
    drawText("My app", 0.08f, 0.05f, 0.05f, 0xFFFFFFFF, 0);
    drawText("Hello from a plugin.", 0.08f, 0.22f, 0.03f, 0xE0E6F0FF, 0);
    layerEnd();
    return layer;
}

static void scriptMain() {
    if (!phoneAppAdd(kApp, kIcon)) {
        showNotification("My app: this game build can't add a phone app");
        return;
    }
    eventSubscribe(g_module, "phone_select", onSelect, nullptr);
    const int name = makeName(), screen = makeScreen();
    int up = 0;
    for (;; WAIT(0)) {
        const bool focus = phoneFocusedApp() == kApp && phoneScreenOpen();
        if (!focus) g_open = false;  // the focus moved or the phone closed
        const int want = !focus ? 0 : g_open ? screen : name;
        if (want != up) phoneScreenShow(want), up = want;
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) g_module = module, scriptRegister(module, scriptMain);
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
```

<!-- picture: cpp-phone-app | the in-game phone open twice: left the home screen with the extra tile in focus and "My app" under it, right the plugin's own screen -->

[examples/phone-app](../../examples/phone-app) is a bigger one, ready to build. It draws the name in the place and shape of the game's own.

### The tile

| Export | |
|---|---|
| `phoneAppAdd(id, icon)` | Adds a tile after the game's own. `id` is a number no game app uses. `icon` is the name64 of a picture's name in the game. Adding an id again changes its icon. Script only. Since 0.10.0. |
| `phoneAppRemove(id)` | Takes it off. Any thread. Since 0.10.0. |
| `phoneAppBadge(id, on)` | Turns the red dot on your own tile on or off, without adding the tile again. FALSE for a tile you didn't add. Any thread. Since 0.33.0. |
| `phoneAppShown(id)` | How many times it was put on the phone, once each time the phone opens. -1 for an id you didn't add. Any thread. Since 0.10.0. |

- A tile shows the next time the phone opens.
- Each new app takes the next free place after the ones added before it, so mods don't fight over a place. Two mods with the same `id` share one tile. Make yours the joaat of your mod's name.
- You get up to 14 tiles, all plugins and mods together. The home screen holds 24 with the game's own, which are 10 or more, and shows four rows of four and scrolls to the rest. More than that can crash the game.
- The 15th is refused. `phoneAppAdd` returns FALSE and nothing is logged.
- `[phone] tiles=0` in `ViceHook.ini` turns tiles off. Every `phoneAppAdd` returns FALSE then, and `ViceHook.log` says so once. Since 0.32.0.
- `[phone] scroll=0` in `ViceHook.ini` keeps the game's own home screen. It doesn't scroll, so the lowest rows can be cut off. Since 0.33.0.
- When `phoneAppShown` is still 0 after the phone was opened, the tile is not there. That happens when the game's list isn't as ViceHook expects, and `ViceHook.log` says so once.
- The red dot stays until you change it, take the tile off or the plugins reload. An open phone gets it within a moment. Now and then it only shows the next time the phone opens. The dot has no number, and a game app's tile isn't yours to change.
- Your tile is still added when a game app has the same `id`, since 0.33.0. Before that it stayed away. `phoneFocusedApp` and `phone_select` give only the `id`, so they can't tell the two apart. Pick another `id` then.
- For your own picture on the tile, use a stock icon's key and answer that key with [`uiPictureSwap`](#your-own-map-icons). Every tile with that icon changes.

### The screen

| Export | |
|---|---|
| `phoneScreenShow(layer)` | Draws a [layer](cpp-drawing.md#keep-a-panel-in-a-layer) over the phone's screen while the phone is open. 0 takes your layer off again. FALSE when the layer isn't there or the phone can't be drawn on. Any thread. Since 0.24.0. |
| `phoneScreenOpen()` | Whether the phone is open. The first call starts the looking, so it is FALSE until the phone has been seen after it. Any thread. Since 0.24.0. |

The screen is a picture of 512 x 1024. x and y run from 0 to 1 across it and down it, and a text size of 0.03 is 30 pixels. Record the layer again to change what it shows. There is one layer at a time for all plugins, and the last one shown wins. `phoneScreenShow(0)` takes off only your own layer, and your layer comes off when you free it or your plugin is unloaded. It returns TRUE too when there was nothing of yours to take off. Since 0.33.0. Before that, 0 took off any plugin's layer.

Don't make `phoneScreenShow` the last statement of a thread's main function, a present callback, a native watcher or a function put in with `hookInstall`. The compiler can make that call a jump, and ViceHook can't tell whose layer it is then: it stays on after an unload, and any plugin's 0 takes it off.

ViceHook doesn't handle Back for your app. Take the drawing away yourself, as the sample does when the focus moves or the phone closes.

## Read the phone

| Export | |
|---|---|
| `phoneFocusedApp()` | The id of the tile that last had focus. It stays while the phone is in an app. 0 when none was seen. The first call has to be on the script thread, later ones can be on any. Since 0.26.0. |
| `phoneHomeApps(out, cap)` | The ids of the game's own tiles, up to `cap`. An id is the joaat of a name such as `camera`. Tiles from `phoneAppAdd` are left out. Returns how many there are, 0 until the phone was opened, -1 when it can't be read. Script only for the first call. Since 0.26.0. |
| `phoneHomeStatus(ids, flags, cap)` | The same with each tile's flags. `VH_PHONE_TILE_BADGE` is the red badge. Script only for the first call. Since 0.27.0. |
| `phoneHomeGeneration()` | A counter that changes when the home screen is made again or a badge changes. Script only for the first call. Since 0.28.1. |
| `phoneThreads(out, cap)` | The player's text message threads, newest first, as `VhPhoneThread`. Returns how many there are. Script only. Since 0.29.2. |
| `phoneMessages(thread, out, cap)` | The keys of a thread's messages, oldest first. -1 when there is no such thread. Script only. Since 0.29.2. |
| `phoneMessageState(message)` | A message's flags, or -1. Script only. Since 0.29.2. |
| `phoneContacts(out, cap)` | The contacts, as `VhPhoneContact`. `contact` is the joaat of the name. Script only. Since 0.29.2. |
| `phoneSims(out, cap)` | The SIMs, as `VhPhoneSim`. Each lead's phone has its own. Script only. Since 0.29.2. |
| `phoneSimThreads(sim, out, cap)` | The threads on one SIM's phone, newest first. Script only. Since 0.29.2. |
| `phoneReminders(out, cap)` | The reminders on the home screen, as `VhPhoneReminder`, as the phone last showed them. 0 until the phone was opened. Script only for the first call. Since 0.30.0. |
| `phoneCall(out)` | The call on the phone: 1 while there is one, 0 when there isn't, -1 when it can't be read. Fills a `VhPhoneCall`, which may be null. [More](#the-call-on-the-phone). Script only. Since 0.32.0. |

- Call these with `cap` 0 to count first.
- `phoneThreads` has the threads of both leads. The Messages app shows only those of the lead you play.
- `phoneFocusedApp`, `phoneReminders` and the three `phoneHome` calls start looking at the first call. Make it in `scriptMain`, before the phone opens. After a reload, call again.
- ViceHook raises the event `phone_select` with `{"focused":ID,"item":N,"home":true}` when the player chooses something on the phone. `home` is true when a tile of the home screen had focus last. It comes only after the looking has started.
- A script's phone press may do nothing when nobody has touched the pad for a while. `phoneScreenOpen()` starts looking at its first call and is false until the phone was drawn. Call it once before the press and look again about a second later. If it's still false, ask the player to press a button on the pad and try again.
- `[phone] read=0` in `ViceHook.ini` turns the home screen part off.
- The message, contact, SIM and reminder calls work on game build 1.0.2.1 only. The message, contact and SIM calls give -1 before the story is loaded.

What the structs hold:

| Struct | Fields |
|---|---|
| `VhPhoneThread` | `thread`, `messages` (how many), `newest` (the newest message's key, 0 for none), `unread` (how many, -1 when it can't be read) |
| `VhPhoneContact` | `contact`, `simCount` (up to 8), `sims` (the first 4 SIMs it is on) |
| `VhPhoneSim` | `sim`, `lead` (the joaat of `player_jason` or `player_lucia`, 0 when not known), `newest` (the newest thread, 0 for none) |
| `VhPhoneReminder` | `source` (a thread, a social media account or a news item), `title` and `action` (text labels, `action` is 0 for none), `kind` (`VH_REMINDER_TEXT`, `VH_REMINDER_SOCIAL`, `VH_REMINDER_NEWS`, or 0 when not known) |

A message's key is a text label, so `textLabelGet` gives its text. Its flags are:

| Bits | Meaning |
|---|---|
| `0xFF000` | `0x1000` unread, `0x2000` read |
| `0xFF0` | `0x10` no reply due, `0x20` waiting for a reply, `0x40` replied |
| `0xF` | the reply the player picked, 1 to 3 |
| `0xF00000` | `0x400000` for a message that asks for a reply |

This writes the newest message to the log:

```cpp part
VhPhoneThread newest{};
char text[512];
if (phoneThreads(&newest, 1) > 0 && newest.newest && textLabelGet(newest.newest, text, sizeof(text))) {
    char line[640];
    snprintf(line, sizeof(line), "Newest text, %d unread in its thread: %s", newest.unread, text);
    logLine(line);
}
WAIT(10000);
```

### The call on the phone

`phoneCall` tells you about the call. It only reads: it doesn't start, answer or end one. Since 0.32.0, on game build 1.0.2.1.

```cpp part
VhPhoneCall call{};
if (phoneCall(&call) == 1 && call.state == VH_CALL_TALKING) drawText("On the phone", 0.02f, 0.95f, 0.025f, 0xFFFFFFFF, 0);
```

| Field | What it holds |
|---|---|
| `state` | `VH_CALL_NONE`, `VH_CALL_RINGING`, `VH_CALL_DIALING`, `VH_CALL_TALKING` or `VH_CALL_ENDED` |
| `contact` | Who, as in `phoneContacts` |
| `direction` | `VH_CALL_INCOMING` or `VH_CALL_OUTGOING` |
| `end` | How it ended: `VH_CALL_HEARD` (to the end), `VH_CALL_NOT_ANSWERED` (declined, or nobody answered) or `VH_CALL_HUNG_UP`. 0 until then |
| `set`, `conversation` | What is said |
| `handle`, `phase`, `flags` | The game's own values |

- An ended call stays there until the next one starts.
- The first answer starts the watching, which then follows every tick. So an end between two of your reads is usually still told. When the game moves its call data in between, an end can be missed.
- When one call replaces another, the old one is ended for one tick and the new one shows on the next.
- A call the game has queued reads as no call until it starts.
- While the phone dials and the game has no call yet, `handle`, `set` and `conversation` are 0. The game can still make a call for a contact who had none waiting. It did after about 11 seconds in both of our tests.
- We have seen dialing, talking and `VH_CALL_HEARD` in the game. Ringing, incoming calls and the other two ends come from the game's scripts, and we haven't seen them yet.

## Next

- [Draw on the screen](cpp-drawing.md) has the calls a phone screen is drawn with.
- [Events, sounds and settings](cpp-events-and-storage.md) has the event list.
- [Peds, weapons, money and the world](cpp-world.md) has the things to put markers on.
