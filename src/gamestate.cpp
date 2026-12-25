// Is the player free (gameState; docs/PLUGINS.md "Is the player free").
//
// Loading, the fades, the character switch, the cutscene and the shop menu come from natives, the map and the pause menu
// from the game's list of screens, so the tick reads them once a frame at its start, and every caller on any thread gets
// that reading. It starts with the first call. With the pause menu up no tick runs: the reading goes stale, and only
// loading and paused, plain fields of the game, can still be told.
//
// A state that can't be told is left out of KNOWN. It is never given as "no".
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "../sdk/inc/natives.h"
#include "core.h"

#include <atomic>
#include <mutex>

namespace {

constexpr ULONGLONG kFreshMs = 250;        // a reading older than this says nothing about now
constexpr int kShopMenuBool = 1721729530;  // the shop library sets it on the player while a rack's menu is up

std::atomic<bool> g_wanted{false};  // someone asked: the tick reads from now on
std::mutex g_lock;
GameRead g_read;         // the last frame's
ULONGLONG g_readAt = 0;  // 0: none yet

// One of the game's own screens, by its name's hash: 1 open, 0 not, -1 without the pattern or when the check faults. It
// searches the game's list of screens with no lock, so it is for the tick only (gameScreenOpen, below, has one more caller).
constexpr uint32_t kScreenPause = 0x01C46AD2, kScreenMap = 0x8646B488;  // "pause_menu", "map"
int screenOpen(uint32_t name) {  // no C++ objects here (__try)
    uint8_t* const fn = pattern(P_UI_APP_OPEN).at;
    if (!fn) return -1;
    __try {
        return reinterpret_cast<bool (*)(uint32_t)>(fn)(name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// A plain field of the game: 1 not 0, 0, or -1 without its pattern. Any thread.
template <typename T> int fieldOn(EnginePattern p) {
    const uint8_t* const at = pattern(p).at;
    return at ? *reinterpret_cast<const volatile T*>(at) != 0 : -1;
}
int loadingNow() { return fieldOn<uint32_t>(P_LOADING_SCREEN); }
// Paused by a script, by a black or loading screen, or by request (the pause menu's is one). "No" needs all three.
int pausedNow() {
    int all = 0;
    for (EnginePattern p : {P_PAUSED_SCRIPT, P_PAUSED_SCREEN, P_PAUSE_REQUEST}) {
        const int one = fieldOn<uint8_t>(p);
        if (one > 0) return 1;
        if (one < 0) all = -1;
    }
    return all;
}

// A native's answer, right after its call: -1 when it is missing, faulted or was cut off, since its 0 says nothing then.
int answer(BOOL v) { return nativeAnswered() ? v != FALSE : -1; }

GameRead readGame() {
    GameRead r;
    r.loading = answer(DLC::GET_IS_LOADING_SCREEN_ACTIVE());
    const int in = answer(CAM::IS_SCREEN_FADED_IN()), out = answer(CAM::IS_SCREEN_FADED_OUT());
    const int fadingIn = answer(CAM::IS_SCREEN_FADING_IN()), fadingOut = answer(CAM::IS_SCREEN_FADING_OUT());
    const bool all = in >= 0 && out >= 0 && fadingIn >= 0 && fadingOut >= 0;
    // all four are 0 before the game's fades are set up
    if (all && (in || out || fadingIn || fadingOut)) r.fadedOut = out, r.fading = fadingIn || fadingOut;
    r.map = screenOpen(kScreenMap);
    r.pauseMenu = screenOpen(kScreenPause);
    r.paused = pausedNow();
    r.switching = answer(STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS());
    r.cutscene = answer(AUDIO::_0x5729033625EDA6F2());
    r.phone = phoneScreenState();
    const Ped ped = PLAYER::PLAYER_PED_ID();
    r.player = ped.valid();
    if (ped.valid()) {
        r.dead = answer(PED::IS_PED_DEAD_OR_DYING(ped, TRUE));
        r.shopMenu = answer(PED::_GET_PED_BLACKBOARD_BOOL(ped, kShopMenuBool));
    }
    return r;
}

// The last reading into OUT, when it is of now.
bool freshRead(GameRead* out) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_readAt || GetTickCount64() - g_readAt >= kFreshMs) return false;
    *out = g_read;
    return true;
}

}  // namespace

int gameScreenOpen(uint32_t name) { return screenOpen(name); }
int gamePausedNow() { return pausedNow(); }
int gameLoadingNow() { return loadingNow(); }

uint32_t gameStateBits(const GameRead& r, uint32_t* known) {
    uint32_t on = 0, told = 0;
    auto put = [&](int v, uint32_t bit) {
        if (v < 0) return;
        told |= bit;
        if (v) on |= bit;
    };
    put(r.loading, VH_STATE_LOADING);
    put(r.fadedOut, VH_STATE_FADED_OUT);
    put(r.fading, VH_STATE_FADING);
    put(r.map, VH_STATE_MAP);
    put(r.pauseMenu, VH_STATE_PAUSE_MENU);
    put(r.paused, VH_STATE_PAUSED);
    put(r.switching, VH_STATE_SWITCHING);
    put(r.cutscene, VH_STATE_CUTSCENE);
    put(r.dead, VH_STATE_DEAD);
    put(r.shopMenu, VH_STATE_SHOP_MENU);
    put(r.phone, VH_STATE_PHONE);
    put(r.menu, VH_STATE_MENU);
    // Without these three nothing says the player is in the world, so it must not read as free.
    put(r.loading < 0 || r.fadedOut < 0 || r.player != 1, VH_STATE_NOT_READY);
    if (known) *known = told;
    return on;
}

void gameStateSet(const GameRead& r) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_read = r;
    g_readAt = GetTickCount64();
}

bool gameStateWanted() { return g_wanted.load(std::memory_order_relaxed); }

void gameStateTick() { gameStateSet(readGame()); }

VH_API uint32_t gameState(uint32_t* known) {
    GameRead r;
    if (!stoodDown()) {
        g_wanted = true;
        if (!freshRead(&r)) {
            if (scriptCanCall()) {  // the first call, from a script: no need to wait a frame
                r = readGame();
                gameStateSet(r);
            } else {
                r.loading = loadingNow();
                r.paused = pausedNow();
            }
        }
        r.menu = inputOwnerTop(nullptr, 0) != 0;  // ViceMenu holds one while it is open, as other menus do
    }
    return gameStateBits(r, known);
}
