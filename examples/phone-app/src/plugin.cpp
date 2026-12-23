// PhoneApp: an app of our own on the in-game phone, with no UI mod. The tile comes from phoneAppAdd. The game names and
// opens only the apps of its own table, so this plugin draws the rest itself on the phone's own screen with
// phoneScreenShow: a name under the tile while it has focus, and a screen of its own when the tile is chosen. Moving the
// focus off the tile, or closing the phone, takes the drawing away. (With kOwnScreen false the plugin only publishes
// whether the tile has focus, for a UI mod made by tools/make_mod.py; see the README.)
#include <atomic>
#include <cstring>

#include "natives.h"  // includes main.h, types.h and nativecaller.h

// The game's 32-bit hash of a lower-case name (joaat).
constexpr uint32_t joaat(const char* t) {
    uint32_t h = 0;
    for (; *t; t++) h += static_cast<unsigned char>(*t), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}

constexpr bool kOwnScreen = true;                     // false: leave the name and the screen to a UI mod
constexpr const char* kName = "Example";              // under the tile while it has focus
constexpr uint32_t kApp = joaat("examplephoneapp");   // our app id: any value no game app has
constexpr uint64_t kIcon = 0x7F76BAFA77B67264ull;     // name64 of APP_ICON_DEFAULT, the game's grey placeholder
constexpr uint64_t kPeek = 0x0D8086C86FDC8EFCull;     // EVENTS_UI_PEEK_MESSAGE(channel, out)
constexpr uint32_t kCellphone = joaat("cellphone"), kItemFocused = joaat("item_focused");
constexpr uint32_t kItemSelected = joaat("item_selected"), kTempExitScreen = joaat("temp_exit_screen");
constexpr uint32_t kLaunchFocusedApp = 0xE15DE0A1;    // ITEM_SELECTED's parameter when the home screen's focused tile is chosen

static std::atomic<uint32_t> g_focused{0};  // the id of the phone item that has focus, from the game's own events
static std::atomic<bool> g_chosen{false};   // our tile was chosen and its screen is up until the focus moves

// Game thread, inside the phone script's own peek: a message is 3 cells, {u32 event | u32 index, u32 parameter, ..}.
// Copy and return: never peek or pop the channel yourself, that takes events from the game.
static void onPeek(uint64_t, const uint64_t* args, int argc, const uint64_t* ret) {
    if (argc < 2 || !ret || !(ret[0] & 0xFF) || static_cast<uint32_t>(args[0]) != kCellphone) return;
    uint64_t cell[2];
    __try {
        memcpy(cell, reinterpret_cast<const void*>(args[1]), sizeof(cell));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    const uint32_t event = static_cast<uint32_t>(cell[0]), param = static_cast<uint32_t>(cell[1]);
    if (event == kItemFocused) {
        g_focused = param;
        g_chosen = false;  // any move of the focus ends the app
    } else if (event == kItemSelected && param == kLaunchFocusedApp && g_focused == kApp) {
        g_chosen = true;
    } else if (event == kItemSelected && param == kTempExitScreen) {
        // Sent when the phone closes and when going back from an app; going back is followed by a new ITEM_FOCUSED.
        g_focused = 0;
        g_chosen = false;
    }
}

// The name under the tile, in the place and size of the game's own pill (research: the part phonepill). The phone's
// screen is 512 x 1024; x and y run 0 to 1 across and down it, and a text size of 0.03 is 30 pixels. No rounded
// corners to draw, so the corners are cut with three boxes that do not overlap (they would blend twice).
static int makeName() {
    constexpr uint32_t kPill = 0x2A5CAADC;
    const float w = 0.12f + 0.027f * static_cast<float>(strlen(kName)), h = 0.055f, x = 0.5f - w / 2, y = 0.85f, r = 0.02f, c = 0.012f;
    const int layer = layerBegin(0);
    drawRect(x + r, y, w - 2 * r, h, kPill);
    drawRect(x, y + c, r, h - 2 * c, kPill);
    drawRect(x + w - r, y + c, r, h - 2 * c, kPill);
    drawText(kName, 0.5f, y + 0.014f, 0.025f, 0xFFFFFFFF, 1);
    layerEnd();
    return layer;
}

// Our app's screen: it covers the phone's own, so it has the whole screen to itself until the focus moves.
static int makeScreen() {
    const int layer = layerBegin(0);
    drawRect(0.f, 0.f, 1.f, 1.f, 0x16202CFF);
    drawRect(0.f, 0.f, 1.f, 0.14f, 0x2A5CAAFF);
    drawText(kName, 0.08f, 0.045f, 0.05f, 0xFFFFFFFF, 0);
    drawText("This screen is drawn by the", 0.08f, 0.22f, 0.03f, 0xE0E6F0FF, 0);
    drawText("plugin. The game has no app", 0.08f, 0.26f, 0.03f, 0xE0E6F0FF, 0);
    drawText("for it, and no UI mod is used.", 0.08f, 0.30f, 0.03f, 0xE0E6F0FF, 0);
    drawText("Move the stick to go back.", 0.08f, 0.88f, 0.028f, 0x9FB0C8FF, 0);
    layerEnd();
    return layer;
}

// The red dot on our tile, as on a game app with news. A ViceHook older than the call has none, so it is looked up.
static void setDot(bool on) {
    static const auto badge = reinterpret_cast<decltype(&phoneAppBadge)>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "phoneAppBadge"));
    if (badge) badge(kApp, on);
}

static void scriptMain() {
    // Both are forgotten by a reload, so they are set up here and not in DllMain.
    if (!nativeWatch(kPeek, &onPeek) || !phoneAppAdd(kApp, kIcon)) {
        showNotification("PhoneApp: this ViceHook or game build can't add a phone app");
        return;
    }
    // A value a UI mod can bind to. Names are hashed as written: keep them lower-case, as the mod's paths are.
    Hash box = DATABINDING::_DATABINDING_ADD_DATA_CONTAINER_FROM_PATH_BY_HASH(0, joaat("examplephoneapp"));
    Hash focus = DATABINDING::_DATABINDING_ADD_DATA_BOOL_BY_HASH(static_cast<int>(box), joaat("focus"), FALSE);
    const int name = kOwnScreen ? makeName() : 0, screen = kOwnScreen ? makeScreen() : 0;
    setDot(true);  // until the app is opened
    bool shown = false;
    int up = 0;  // 0 the game's own screen, 1 our name, 2 our screen
    for (;;) {
        if (bool now = g_focused == kApp; now != shown) {
            shown = now;
            DATABINDING::_DATABINDING_WRITE_DATA_BOOL(static_cast<int>(focus), shown);
        }
        if (g_chosen) setDot(false);
        if (kOwnScreen) {
            const int want = shown && phoneScreenOpen() ? (g_chosen ? 2 : 1) : 0;
            if (want != up) phoneScreenShow(want == 2 ? screen : want == 1 ? name : 0), up = want;
        }
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, scriptMain);
    else if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
