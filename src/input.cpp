// Input: ViceHook's own view of the keyboard and pads, and keeping them from
// the game while a plugin asks (blockGameInput).
//
// VIctory and darner feed the game's pad from GetAsyncKeyState (keyboard
// bindings) and XInputGetState (Xbox pads, and whatever DS4Windows or Steam
// shows as one). larp reads controllers through SDL 3 instead
// (SDL_GetGamepadButton / SDL_GetGamepadAxis), PlayStation pads included,
// which XInput never sees. ViceHook reads both and merges them, so a pad the
// game sees reaches plugins whatever the layer. While blocked, those answer
// "nothing pressed" (all keys; the pad's d-pad, A / cross and B / circle) to
// every caller but ViceHook, which calls the originals.
#define VICEHOOK_BUILDING
#include <windows.h>
#include <intrin.h>  // _ReturnAddress: the plugin that asks (B30)
#include <xinput.h>

#include <algorithm>
#include "hidpad.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "MinHook.h"
#include "core.h"
#include "../sdk/inc/main.h"

static_assert(sizeof(VhPad) == sizeof(XINPUT_GAMEPAD), "VhPad has XINPUT_GAMEPAD's layout");

namespace {

using KeyFn = SHORT(WINAPI*)(int);
using PadFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
KeyFn g_key = GetAsyncKeyState;  // the original once hooked
PadFn g_pad;                     // the original XInputGetState, or null without XInput

std::atomic<uint32_t> g_block;
std::atomic<ULONGLONG> g_blockAt;
std::atomic<uint32_t> g_blockNext;  // asked during the current tick (from any thread)
std::atomic<uint64_t> g_keyBlock[4];  // blockGameKey: one bit per virtual key, for this tick
std::atomic<uint64_t> g_keyBlockNext[4];

constexpr WORD kPadNav = XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_LEFT |
                         XINPUT_GAMEPAD_DPAD_RIGHT | XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B;

// A tick ended in the last half second. The tick time is read first: a tick that ends between the two reads would else be
// later than the clock, and the difference wraps round to a huge number.
bool ticking() {
    const ULONGLONG at = g_blockAt.load();
    return GetTickCount64() - at < 500;
}

bool blocked(uint32_t what) {
    // A block lapses when ticks stop (pause menu, loading): never strand the player.
    return (g_block.load(std::memory_order_relaxed) & what) && ticking();
}
}  // namespace
bool inputBlocked(uint32_t what) { return blocked(what); }
namespace {

// holdGamePad (B77): chosen buttons, triggers and sticks kept from the game. Each owner asks again every frame, so
// one that is unloaded, faults or stops asking has let go by the next. The pad hooks run on the layer's threads and
// read only the atomics here, never the lock.
constexpr uint32_t kHoldButtons = 0xF3FF & ~XINPUT_GAMEPAD_START;
constexpr uint32_t kHoldAll = kHoldButtons | VH_PADMASK_LT | VH_PADMASK_RT | VH_PADMASK_LEFT_STICK | VH_PADMASK_RIGHT_STICK;
struct PadHolder {
    HMODULE module;
    bool unnamed;    // OWNER was null: the name is the module's file name
    std::string owner;
    uint32_t next;   // asked during the current tick
    uint32_t now;    // held since the last tick ended
    uint32_t said;   // what the log last said
    ULONGLONG saidAt;
    ULONGLONG askedAt;
    bool startSaid;
};
std::mutex g_padHoldLock;
std::vector<PadHolder> g_padHolders;      // under g_padHoldLock
std::atomic<bool> g_padHoldersAny;        // so a tick with no holder takes no lock
std::atomic<bool> g_padHoldsOff;          // pad FREE, [input] pad_holds=0
std::atomic<uint32_t> g_padHold;          // VH_PADMASK_* and XINPUT_GAMEPAD_* bits of every owner, for this tick
std::atomic<uint32_t> g_padHoldSeq;       // up by one each time g_padHold changes
std::atomic<uint32_t> g_padKept[XUSER_MAX_COUNT];  // per XInput slot: held back while down, so still held back until let go
uint32_t padHoldNow() {
    const uint32_t h = g_padHold.load(std::memory_order_relaxed);
    return h && ticking() ? h : 0;  // lapses when ticks stop, as blocked() does
}

std::string padMaskText(uint32_t mask) {
    static const struct { uint32_t bit; const char* name; } kNames[] = {
        {XINPUT_GAMEPAD_A, "A"}, {XINPUT_GAMEPAD_B, "B"}, {XINPUT_GAMEPAD_X, "X"}, {XINPUT_GAMEPAD_Y, "Y"},
        {XINPUT_GAMEPAD_BACK, "BACK"}, {XINPUT_GAMEPAD_LEFT_SHOULDER, "LB"}, {XINPUT_GAMEPAD_RIGHT_SHOULDER, "RB"},
        {VH_PADMASK_LT, "LT"}, {VH_PADMASK_RT, "RT"}, {XINPUT_GAMEPAD_LEFT_THUMB, "LS"}, {XINPUT_GAMEPAD_RIGHT_THUMB, "RS"},
        {XINPUT_GAMEPAD_DPAD_UP, "UP"}, {XINPUT_GAMEPAD_DPAD_DOWN, "DOWN"}, {XINPUT_GAMEPAD_DPAD_LEFT, "LEFT"},
        {XINPUT_GAMEPAD_DPAD_RIGHT, "RIGHT"}, {VH_PADMASK_LEFT_STICK, "the left stick"}, {VH_PADMASK_RIGHT_STICK, "the right stick"}};
    std::string s;
    for (const auto& n : kNames)
        if (mask & n.bit) s += (s.empty() ? "" : ", ") + std::string(n.name);
    return s;
}

// The end of a tick: what was asked during it is held until the next one ends.
void padHoldsEndFrame() {
    uint32_t mask = 0;
    if (g_padHoldersAny.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> lock(g_padHoldLock);
        const ULONGLONG now = GetTickCount64();
        for (auto& h : g_padHolders) {
            mask |= h.now = std::exchange(h.next, 0);
            if (h.now == h.said || (h.saidAt && now - h.saidAt < 5000)) continue;  // at most a line every 5 s for each owner
            if (h.now) vhLog("input: %s keeps %s from the game%s", h.owner.c_str(), padMaskText(h.now).c_str(),
                             g_padHoldsOff.load(std::memory_order_relaxed) ? " (ignored: pad holds are off)" : "");
            else vhLog("input: %s keeps nothing on the pad from the game any more", h.owner.c_str());
            h.said = h.now;
            h.saidAt = now;
        }
        g_padHolders.erase(std::remove_if(g_padHolders.begin(), g_padHolders.end(), [&](const PadHolder& h) {
            return !h.now && !h.said && now - h.askedAt >= 5000; }), g_padHolders.end());
        g_padHoldersAny = !g_padHolders.empty();
    }
    if (g_padHoldsOff.load(std::memory_order_relaxed)) mask = 0;
    if (mask != g_padHold.load(std::memory_order_relaxed)) {
        g_padHoldSeq.fetch_add(1, std::memory_order_relaxed);
        g_padHold.store(mask, std::memory_order_relaxed);
    }
}

bool keyBlocked(int vk) {
    return vk > 0 && vk < 256 && (g_keyBlock[vk >> 6].load(std::memory_order_relaxed) >> (vk & 63) & 1) &&
           ticking();
}

// B57: a VISE plugin that reads the keyboard itself (GetAsyncKeyState, Modmee's F5) also sees the keys the pipe or console "key" line
// holds and the keys a [padkeys] pad combo holds, so pad players and test scripts can open it. Only for code of VISE plugins: the
// game, the layers and the other readers get what they got before.
constexpr int kPadKeys = 8;
struct PadKey {
    int vk;
    WORD buttons;
    uint8_t triggers;  // bit 0 LT, bit 1 RT
};
PadKey g_padKeys[kPadKeys];
std::atomic<int> g_padKeyCount{0};
std::atomic<uint64_t> g_padKeyHeld[4];  // one bit per virtual key a combo holds now
std::atomic<ULONGLONG> g_padKeyAt;      // when the pad was read last: scripts stop in the pause menu, and a combo must not stay held
bool padKeyHeld(int vk) {
    return vk > 0 && vk < 256 && (g_padKeyHeld[vk >> 6].load(std::memory_order_relaxed) >> (vk & 63) & 1) &&
           GetTickCount64() - g_padKeyAt.load(std::memory_order_relaxed) < 500;
}
// Code of a VISE plugin: its own module, or a file in a folder below the plugin folder (Modmee's core is loaded from modmee_core\).
bool visePluginCode(const void* code) {
    HMODULE m = moduleOf(code);
    if (!m) return false;
    if (viseIsPlugin(m)) return true;
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(m, path, MAX_PATH);
    const std::wstring& dir = vhDir();
    if (!n || n >= MAX_PATH || _wcsnicmp(path, dir.c_str(), dir.size()) != 0 || path[dir.size()] != L'\\') return false;
    return wcschr(path + dir.size() + 1, L'\\') != nullptr;
}
bool (*g_pluginCode)(const void*) = visePluginCode;
// The first few times a plugin is handed a key, ViceHook.log says which plugin, which key and from where, and whether the game's window is
// in front (a plugin that wants the game in front, like Modmee's editor, ignores a key when it is not).
void saySeen(int vk, const void* caller) {
    static std::atomic<int> said[2];  // the key line, and a [padkeys] combo: each gets its own eight
    if (said[keyPressedNow(vk) ? 0 : 1].fetch_add(1) >= 8) return;
    wchar_t path[MAX_PATH] = L"";
    if (const HMODULE m = moduleOf(caller)) GetModuleFileNameW(m, path, MAX_PATH);
    const wchar_t* name = wcsrchr(path, L'\\');
    char file[260] = "?";
    WideCharToMultiByte(CP_UTF8, 0, name ? name + 1 : path, -1, file, sizeof(file), nullptr, nullptr);
    DWORD pid = 0;
    const HWND front = GetForegroundWindow();
    if (front) GetWindowThreadProcessId(front, &pid);
    vhLog("keys: 0x%02X read as down by %s (%s); the window in front is %s", vk, file, keyPressedNow(vk) ? "the key line" : "a [padkeys] combo",
          pid == GetCurrentProcessId() ? "the game's" : "another program's");
}
SHORT keyFor(int vk, const void* caller) {
    if (blocked(VH_BLOCK_KEYBOARD) || keyBlocked(vk)) return 0;
    const SHORT s = g_key(vk);
    if (s >= 0 && vk > 0 && vk < 256 && (keyPressedNow(vk) || padKeyHeld(vk)) && g_pluginCode(caller)) {
        saySeen(vk, caller);
        return static_cast<SHORT>(0x8001);
    }
    return s;
}
SHORT WINAPI hkKey(int vk) { return keyFor(vk, _ReturnAddress()); }

// padPress (the console's and the pipe's "pad"): buttons held down for a moment, as if on a pad in slot 0. For test
// scripts that drive the game and ViceMenu by pad where no keys file reaches (larp); never sent by ViceHook itself.
std::atomic<WORD> g_press;
std::atomic<ULONGLONG> g_pressUntil;
WORD pressedNow() { return GetTickCount64() < g_pressUntil.load(std::memory_order_relaxed) ? g_press.load(std::memory_order_relaxed) : 0; }
// The sticks padPress holds (LX, LY, RX, RY, XInput's way: up and right positive), 0 when it holds none.
std::atomic<int16_t> g_pressAxes[4];
std::atomic<bool> g_pressHasAxes;
bool axesNow() { return GetTickCount64() < g_pressUntil.load(std::memory_order_relaxed) && g_pressHasAxes.load(std::memory_order_relaxed); }
// How often the layer read the pad while a press was down (XInput slot 0, SDL buttons): said once it is over, so a
// test script can tell a press the game never read from one it read and ignored.
std::atomic<int> g_pressXinputReads, g_pressSdlReads;
std::atomic<bool> g_pressToSay;
// Once a test script has pressed (or said "pad CONNECT"), slot 0 stays a connected pad with nothing pressed: larp
// polls a slot it sees as empty only now and then (2026-12-17: half the 500 ms presses were never read).
std::atomic<bool> g_padPresent;

// Research (B12, 2026-12-20): ViceHook.ini [debug] pad_probe=1 says, at most every 250 ms and 60 times, when the pad the game reads shows A down and
// no ViceHook press holds it: whether the stray accepts seen every 10 s in the pause menu on a second test PC come from this layer.
std::atomic<bool> g_padProbe;
std::atomic<ULONGLONG> g_padProbeAt;
std::atomic<int> g_padProbeSaid;
void padProbeSay(const char* where) {
    if (!g_padProbe.load(std::memory_order_relaxed) || g_padProbeSaid.load(std::memory_order_relaxed) >= 60) return;
    const ULONGLONG now = GetTickCount64();
    ULONGLONG last = g_padProbeAt.load(std::memory_order_relaxed);
    if (now - last < 250 || !g_padProbeAt.compare_exchange_strong(last, now)) return;
    g_padProbeSaid.fetch_add(1, std::memory_order_relaxed);
    vhLog("pad probe: %s reads A down with no ViceHook press held", where);
}

// Takes what is held out of the state the game is about to read. A button or trigger that was down while held stays
// held back until it is let go, so the game never gets half a press. A stick comes back at once: it may never rest at 0.
void padHoldCut(DWORD slot, XINPUT_STATE* state) {
    const uint32_t hold = padHoldNow();
    std::atomic<uint32_t>& keptAt = g_padKept[slot % XUSER_MAX_COUNT];
    const uint32_t was = keptAt.load(std::memory_order_relaxed);
    if (!(hold | was)) return;  // nothing held: the pad's data as it came
    XINPUT_GAMEPAD& g = state->Gamepad;
    const uint32_t down = g.wButtons | (g.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? VH_PADMASK_LT : 0) |
                          (g.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD ? VH_PADMASK_RT : 0);
    const uint32_t kept = (hold | was) & down;
    if (kept != was) keptAt.store(kept, std::memory_order_relaxed);
    const uint32_t cut = hold | kept;
    if (!cut) return;
    g.wButtons &= static_cast<WORD>(~cut);
    if (cut & VH_PADMASK_LT) g.bLeftTrigger = 0;
    if (cut & VH_PADMASK_RT) g.bRightTrigger = 0;
    if (cut & VH_PADMASK_LEFT_STICK) g.sThumbLX = g.sThumbLY = 0;
    if (cut & VH_PADMASK_RIGHT_STICK) g.sThumbRX = g.sThumbRY = 0;
    // The state changed with the hold and not with the pad: another packet number, so a reader that skips a number it
    // knows reads this one.
    state->dwPacketNumber += (g_padHoldSeq.load(std::memory_order_relaxed) << 16) + (hold ? 0 : 0x8000);
}

DWORD WINAPI hkPad(DWORD slot, XINPUT_STATE* state) {
    DWORD r = g_pad(slot, state);
    if (slot == 0 && state) {
        const WORD p = pressedNow();
        if (r == ERROR_SUCCESS && !p && (state->Gamepad.wButtons & XINPUT_GAMEPAD_A)) padProbeSay("XInput slot 0");
        const bool axes = axesNow();
        if (p || axes) g_pressXinputReads.fetch_add(1, std::memory_order_relaxed);
        else padPressSay();
        if (r != ERROR_SUCCESS && (p || axes || g_padPresent.load(std::memory_order_relaxed)))
            memset(state, 0, sizeof(*state)), r = ERROR_SUCCESS;  // no pad there: one now
        if (p || axes) {
            state->Gamepad.wButtons |= p & ~(kPadLT | kPadRT);
            if (p & kPadLT) state->Gamepad.bLeftTrigger = 255;
            if (p & kPadRT) state->Gamepad.bRightTrigger = 255;
            if (axes) {
                state->Gamepad.sThumbLX = g_pressAxes[0].load(std::memory_order_relaxed);
                state->Gamepad.sThumbLY = g_pressAxes[1].load(std::memory_order_relaxed);
                state->Gamepad.sThumbRX = g_pressAxes[2].load(std::memory_order_relaxed);
                state->Gamepad.sThumbRY = g_pressAxes[3].load(std::memory_order_relaxed);
            }
            state->dwPacketNumber = static_cast<DWORD>(GetTickCount64());  // changed state: a new packet number
        }
    }
    if (r == ERROR_SUCCESS && state) padHoldCut(slot, state);
    if (r == ERROR_SUCCESS && state && blocked(VH_BLOCK_PAD_NAV)) state->Gamepad.wButtons &= ~kPadNav;
    return r;
}

// The original is stored before the hook goes live: the layer's own threads may call the target (larp polls
// SDL_GetGamepadButton all the time) the moment it is enabled, and the detour calls through *original.
template <typename F>
bool hook(void* target, void* detour, F* original) {
    if (!target) return false;
    void* tramp = nullptr;
    if (MH_CreateHook(target, detour, &tramp) != MH_OK) return false;
    F before = *original;
    *original = reinterpret_cast<F>(tramp);
    if (MH_EnableHook(target) != MH_OK) {
        *original = before;
        MH_RemoveHook(target);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// SDL 3, when the layer has it loaded (larp and its forks, Nerr: bin\SDL3.dll).
// ViceHook makes no SDL calls of its own. Every SDL gamepad call takes SDL's
// joystick lock, and the layer's input thread can hold that lock for a long
// time: under Nerr, while a Bluetooth DualSense dropped ("read failed"), a read
// from the script thread waited on it, the game's frame waited on the script
// thread, and the title's watchdog ended the game 20 s later. So ViceHook hooks
// the two functions the layer reads its pads with, SDL_GetGamepadButton and
// SDL_GetGamepadAxis, keeps what the layer read, and plugins get each pad as the
// layer last saw it. A pad the layer stops reading (unplugged, SDL shut down) is
// left out after kSdlStaleMs. Without SDL3.dll (VIctory, darner) none of this runs.
// ---------------------------------------------------------------------------
enum : int { kSdlSouth, kSdlEast, kSdlWest, kSdlNorth, kSdlBack, kSdlGuide, kSdlStart, kSdlLeftStick,
             kSdlRightStick, kSdlLeftShoulder, kSdlRightShoulder, kSdlUp, kSdlDown, kSdlLeft, kSdlRight };
enum : int { kSdlLeftX, kSdlLeftY, kSdlRightX, kSdlRightY, kSdlLeftTrigger, kSdlRightTrigger, kSdlAxes };
const struct { int sdl; WORD bit; } kSdlButtons[] = {
    {kSdlSouth, XINPUT_GAMEPAD_A},       {kSdlEast, XINPUT_GAMEPAD_B},
    {kSdlWest, XINPUT_GAMEPAD_X},        {kSdlNorth, XINPUT_GAMEPAD_Y},
    {kSdlBack, XINPUT_GAMEPAD_BACK},     {kSdlStart, XINPUT_GAMEPAD_START},
    {kSdlLeftStick, XINPUT_GAMEPAD_LEFT_THUMB}, {kSdlRightStick, XINPUT_GAMEPAD_RIGHT_THUMB},
    {kSdlLeftShoulder, XINPUT_GAMEPAD_LEFT_SHOULDER}, {kSdlRightShoulder, XINPUT_GAMEPAD_RIGHT_SHOULDER},
    {kSdlUp, XINPUT_GAMEPAD_DPAD_UP},    {kSdlDown, XINPUT_GAMEPAD_DPAD_DOWN},
    {kSdlLeft, XINPUT_GAMEPAD_DPAD_LEFT}, {kSdlRight, XINPUT_GAMEPAD_DPAD_RIGHT},
};

using SdlButtonFn = bool(__cdecl*)(void*, int);
using SdlAxisFn = int16_t(__cdecl*)(void*, int);
SdlButtonFn g_sdlButton;  // the originals' trampolines, called only from the detours (the layer's threads)
SdlAxisFn g_sdlAxis;
HMODULE g_sdlMod;      // the SDL3.dll hooked; another handle (the layer reloaded SDL) is hooked again
void* g_sdlTarget[2];  // the hooked SDL_GetGamepadButton, SDL_GetGamepadAxis
ULONGLONG g_sdlLook;   // next look for SDL3.dll

// What the layer last read from each of its pads. Written by the layer's threads (in the detours), read by the
// script thread: atomics only, no lock, so neither side can ever wait on the other.
constexpr int kSdlMax = 8;
constexpr ULONGLONG kSdlStaleMs = 1000;    // not read for this long: left out
constexpr ULONGLONG kSdlReuseMs = 5000;    // not read for this long: the slot can take another pad
struct SdlSeen {
    std::atomic<void*> pad;
    std::atomic<uint32_t> buttons;  // bit b: SDL button b down
    std::atomic<uint32_t> kept;     // holdGamePad's bits held back until let go, as g_padKept
    std::atomic<int16_t> axes[kSdlAxes];
    std::atomic<ULONGLONG> at;  // GetTickCount64 of the layer's last read
};
SdlSeen g_sdlSeen[kSdlMax];  // static storage: all zero at start
int g_sdlKind[kSdlMax];      // script thread: VH_PAD_PLAYSTATION or VH_PAD_OTHER for each slot's pad, 0 not asked yet
void* g_sdlKindOf[kSdlMax];  // the pad g_sdlKind is for
using SdlTypeFn = int(__cdecl*)(void*);
SdlTypeFn g_sdlType;         // SDL_GetGamepadType, when SDL3.dll has it
int g_padKind;               // getPadKind: the kind of the pad used last
bool g_sdlLive[kSdlMax];     // script thread only: for the log

SdlSeen* sdlSlot(void* pad, ULONGLONG now) {
    if (!pad) return nullptr;
    for (auto& s : g_sdlSeen)
        if (s.pad.load(std::memory_order_relaxed) == pad) return &s;
    for (auto& s : g_sdlSeen) {  // a new pad: an empty slot, or one no pad was read through for a while
        void* old = s.pad.load(std::memory_order_relaxed);
        ULONGLONG at = s.at.load(std::memory_order_relaxed);
        if (old && (at >= now || now - at < kSdlReuseMs)) continue;
        if (!s.pad.compare_exchange_strong(old, pad)) continue;
        s.buttons.store(0, std::memory_order_relaxed);
        s.kept.store(0, std::memory_order_relaxed);
        for (auto& a : s.axes) a.store(0, std::memory_order_relaxed);
        return &s;
    }
    return nullptr;  // more than kSdlMax pads: the rest still reach the game, just not plugins
}

bool sdlNav(int b) { return b == kSdlSouth || b == kSdlEast || (b >= kSdlUp && b <= kSdlRight); }

// padHoldCut for one button or trigger of an SDL pad (S null: more pads than slots): whether the game reads it as up.
bool sdlHeldBack(SdlSeen* s, uint32_t bit, bool down) {
    const uint32_t hold = padHoldNow(), was = s ? s->kept.load(std::memory_order_relaxed) : 0;
    if (!((hold | was) & bit)) return false;
    if (s && down) s->kept.fetch_or(bit, std::memory_order_relaxed);
    if (s && !down) s->kept.fetch_and(~bit, std::memory_order_relaxed);
    return down || (hold & bit);
}
uint32_t sdlHoldBit(int b) {
    for (const auto& k : kSdlButtons)
        if (k.sdl == b) return k.bit;
    return 0;
}

bool __cdecl hkSdlButton(void* pad, int b) {
    bool down = g_sdlButton(pad, b);
    if (down && b == kSdlSouth && !pressedNow()) padProbeSay("SDL");
    if (const WORD p = pressedNow()) {
        g_pressSdlReads.fetch_add(1, std::memory_order_relaxed);
        for (const auto& k : kSdlButtons)
            if (k.sdl == b && (p & k.bit)) down = true;
    } else padPressSay();
    SdlSeen* s = nullptr;
    if (b >= 0 && b < 32) {
        ULONGLONG now = GetTickCount64();
        if ((s = sdlSlot(pad, now)) != nullptr) {
            if (down) s->buttons.fetch_or(1u << b, std::memory_order_relaxed);
            else s->buttons.fetch_and(~(1u << b), std::memory_order_relaxed);
            s->at.store(now, std::memory_order_relaxed);
        }
    }
    if ((g_padHold.load(std::memory_order_relaxed) || (s && s->kept.load(std::memory_order_relaxed))) &&
        sdlHeldBack(s, sdlHoldBit(b), down))
        return false;
    return down && sdlNav(b) && blocked(VH_BLOCK_PAD_NAV) ? false : down;
}

int16_t __cdecl hkSdlAxis(void* pad, int a) {
    int16_t v = g_sdlAxis(pad, a);
    if (const WORD p = pressedNow(); (a == kSdlLeftTrigger && (p & kPadLT)) || (a == kSdlRightTrigger && (p & kPadRT)))
        v = 32767;
    if (a >= kSdlLeftX && a <= kSdlRightY && axesNow()) {  // SDL's Y is down positive, XInput's up
        const int16_t x = g_pressAxes[a].load(std::memory_order_relaxed);
        v = (a == kSdlLeftY || a == kSdlRightY) ? static_cast<int16_t>(x == -32768 ? 32767 : -x) : x;
    }
    SdlSeen* s = nullptr;
    if (a >= 0 && a < kSdlAxes) {
        ULONGLONG now = GetTickCount64();
        if ((s = sdlSlot(pad, now)) != nullptr) {
            s->axes[a].store(v, std::memory_order_relaxed);
            s->at.store(now, std::memory_order_relaxed);
        }
    }
    if (g_padHold.load(std::memory_order_relaxed) || (s && s->kept.load(std::memory_order_relaxed))) {
        if (a == kSdlLeftTrigger || a == kSdlRightTrigger) {
            const bool down = v > XINPUT_GAMEPAD_TRIGGER_THRESHOLD << 7;  // SDL: 0 to 32767
            if (sdlHeldBack(s, a == kSdlLeftTrigger ? VH_PADMASK_LT : VH_PADMASK_RT, down)) return 0;
        } else if (a >= kSdlLeftX && a <= kSdlRightY) {
            if (padHoldNow() & (a <= kSdlLeftY ? VH_PADMASK_LEFT_STICK : VH_PADMASK_RIGHT_STICK)) return 0;
        }
    }
    return v;
}

// Looks for SDL3.dll and hooks it; no SDL function is called. Looked for again every 2 s, so an SDL3.dll the layer
// loads again later (another handle) is hooked again.
void sdlFind(ULONGLONG now) {
    if (now < g_sdlLook) return;
    g_sdlLook = now + 2000;
    HMODULE m = GetModuleHandleW(L"SDL3.dll");
    if (!m || m == g_sdlMod) return;
    g_sdlMod = m;
    void* button = reinterpret_cast<void*>(GetProcAddress(m, "SDL_GetGamepadButton"));
    void* axis = reinterpret_cast<void*>(GetProcAddress(m, "SDL_GetGamepadAxis"));
    g_sdlType = reinterpret_cast<SdlTypeFn>(GetProcAddress(m, "SDL_GetGamepadType"));
    // MinHook still holds the old hooks. One at the same address is dropped first (it writes back the original
    // bytes, which a fresh copy already has); one elsewhere is left alone, as its memory is no longer SDL's.
    for (int i = 0; i < 2; i++)
        if (g_sdlTarget[i] && g_sdlTarget[i] == (i ? axis : button)) MH_RemoveHook(g_sdlTarget[i]);
    g_sdlTarget[0] = g_sdlTarget[1] = nullptr;
    if (!button) {
        vhLog("input: SDL3.dll is loaded but lacks SDL_GetGamepadButton: its pads are not read");
        return;
    }
    if (!hook(button, reinterpret_cast<void*>(&hkSdlButton), &g_sdlButton)) {
        vhLog("input: SDL_GetGamepadButton not hooked: the layer's SDL pads are not read and cannot be blocked");
        return;
    }
    g_sdlTarget[0] = button;
    bool sticks = axis && hook(axis, reinterpret_cast<void*>(&hkSdlAxis), &g_sdlAxis);
    if (sticks) g_sdlTarget[1] = axis;
    vhLog("input: SDL 3 loaded by the layer: the pads it reads are read too, from its own reads%s",
          sticks ? "" : " (SDL_GetGamepadAxis not hooked: no sticks or triggers from them)");
}

SHORT flipY(int16_t v) { return static_cast<SHORT>(v == -32768 ? 32767 : -v); }  // SDL: down positive; XInput: up
BYTE trigger(int16_t v) { return static_cast<BYTE>(v <= 0 ? 0 : v >> 7); }        // 0..32767 to 0..255

// ---------------------------------------------------------------------------
// Every pad, merged: buttons ORed, triggers and each stick from the pad that
// pushes it furthest. Polling an empty XInput slot is slow (about a
// millisecond), so empty slots are only looked at again every two seconds,
// and not all in the same frame.
// ---------------------------------------------------------------------------
XINPUT_STATE g_padState[XUSER_MAX_COUNT];
bool g_padOn[XUSER_MAX_COUNT];
ULONGLONG g_padRetry[XUSER_MAX_COUNT];
ULONGLONG g_padPolled;
XINPUT_GAMEPAD g_merged;
bool g_anyPad;

void stickInto(SHORT& x, SHORT& y, SHORT nx, SHORT ny) {
    if (std::abs(int(nx)) + std::abs(int(ny)) > std::abs(int(x)) + std::abs(int(y))) x = nx, y = ny;
}

void merge(const XINPUT_GAMEPAD& g) {
    g_anyPad = true;
    g_merged.wButtons |= g.wButtons;
    if (g.bLeftTrigger > g_merged.bLeftTrigger) g_merged.bLeftTrigger = g.bLeftTrigger;
    if (g.bRightTrigger > g_merged.bRightTrigger) g_merged.bRightTrigger = g.bRightTrigger;
    stickInto(g_merged.sThumbLX, g_merged.sThumbLY, g.sThumbLX, g.sThumbLY);
    stickInto(g_merged.sThumbRX, g_merged.sThumbRY, g.sThumbRX, g.sThumbRY);
}

PerfStat g_padPerf;  // script thread (perf_log)
void pollPadsNow(ULONGLONG now);

void pollPads() {
    ULONGLONG now = GetTickCount64();
    if (now == g_padPolled) return;
    g_padPolled = now;
    if (!g_perfLog.load(std::memory_order_relaxed)) return pollPadsNow(now);
    const double t = perfMs();
    pollPadsNow(now);
    g_padPerf.add(perfMs() - t);
}

void pollPadsNow(ULONGLONG now) {
    g_merged = {};
    g_anyPad = false;
    const bool pressAxes = axesNow();
    if (const WORD p = pressedNow(); p || pressAxes) {  // a padPress reaches plugins (ViceMenu) as well as the game
        XINPUT_GAMEPAD g{};
        g.wButtons = p & ~(kPadLT | kPadRT);
        g.bLeftTrigger = p & kPadLT ? 255 : 0;
        g.bRightTrigger = p & kPadRT ? 255 : 0;
        if (pressAxes) {
            g.sThumbLX = g_pressAxes[0].load(std::memory_order_relaxed);
            g.sThumbLY = g_pressAxes[1].load(std::memory_order_relaxed);
            g.sThumbRX = g_pressAxes[2].load(std::memory_order_relaxed);
            g.sThumbRY = g_pressAxes[3].load(std::memory_order_relaxed);
        }
        merge(g);
    }
    // An empty slot is asked again 2 s later. Slots that came up empty in the same frame are spread half a second
    // apart: they all go empty together, and asked together they cost one frame about 4 ms every 2 s, a hitch on a
    // steady beat for anyone with no Xbox pad (Kerosene issue #119). After that each keeps its own 2 s beat, so no
    // frame pays for more than one.
    ULONGLONG spread = 0;
    if (g_pad)
        for (DWORD i = 0; i < XUSER_MAX_COUNT; i++) {
            if (!g_padOn[i] && now < g_padRetry[i]) continue;
            g_padOn[i] = g_pad(i, &g_padState[i]) == ERROR_SUCCESS;
            if (!g_padOn[i]) {
                g_padRetry[i] = now + 2000 + spread;
                spread += 500;
            } else {
                merge(g_padState[i].Gamepad);
                const XINPUT_GAMEPAD& x = g_padState[i].Gamepad;
                if (x.wButtons || x.bLeftTrigger > 30 || x.bRightTrigger > 30 || !g_padKind) g_padKind = VH_PAD_XBOX;
            }
        }
    sdlFind(now);
    for (int i = 0; i < kSdlMax; i++) {
        SdlSeen& s = g_sdlSeen[i];
        ULONGLONG at = s.at.load(std::memory_order_relaxed);
        bool live = s.pad.load(std::memory_order_relaxed) && (at >= now || now - at < kSdlStaleMs);
        if (live != g_sdlLive[i]) {
            g_sdlLive[i] = live;
            vhLog(live ? "input: SDL pad %d: the layer reads it" : "input: SDL pad %d: the layer stopped reading it", i + 1);
        }
        if (!live) continue;
        uint32_t bits = s.buttons.load(std::memory_order_relaxed);
        XINPUT_GAMEPAD g{};
        for (auto& b : kSdlButtons)
            if (bits & (1u << b.sdl)) g.wButtons |= b.bit;
        g.sThumbLX = s.axes[kSdlLeftX].load(std::memory_order_relaxed);
        g.sThumbLY = flipY(s.axes[kSdlLeftY].load(std::memory_order_relaxed));
        g.sThumbRX = s.axes[kSdlRightX].load(std::memory_order_relaxed);
        g.sThumbRY = flipY(s.axes[kSdlRightY].load(std::memory_order_relaxed));
        g.bLeftTrigger = trigger(s.axes[kSdlLeftTrigger].load(std::memory_order_relaxed));
        g.bRightTrigger = trigger(s.axes[kSdlRightTrigger].load(std::memory_order_relaxed));
        merge(g);
        void* pad = s.pad.load(std::memory_order_relaxed);
        if (g_sdlKindOf[i] != pad) {  // SDL_GamepadType: 4 to 6 are PlayStation 3, 4 and 5 pads
            const int t = g_sdlType ? g_sdlType(pad) : 0;
            g_sdlKind[i] = t >= 4 && t <= 6 ? VH_PAD_PLAYSTATION : VH_PAD_OTHER;
            g_sdlKindOf[i] = pad;
        }
        if (bits || !g_padKind) g_padKind = g_sdlKind[i];
    }
    // PlayStation pads from their HID reports (src/hidpad.cpp): larp builds that read them without SDL
    XINPUT_GAMEPAD hid[4];
    for (int i = 0, n = hidPadsRead(hid, 4); i < n; i++) {
        merge(hid[i]);
        if (hid[i].wButtons || !g_padKind) g_padKind = VH_PAD_PLAYSTATION;
    }
}


// ---- The mouse: a low-level hook on a thread of its own, with its own message loop (Windows drops a hook whose thread
// doesn't answer in time). It keeps the buttons and the wheel for getMouseState, and eats clicks and wheel turns over
// the game's window while a plugin blocks the mouse (blockGameInput(VH_BLOCK_MOUSE)), so the game doesn't get them.
std::atomic<uint32_t> g_mouseButtons;  // bit 0 left, 1 right, 2 middle: held now
std::atomic<int32_t> g_mouseWheel;     // a running total in WHEEL_DELTA units (120 a notch)
uint32_t g_gameSaw;                    // the buttons whose press the game got: their release always reaches it
bool overGameWindow(POINT pt) {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    RECT cr{};
    if (pid != GetCurrentProcessId() || !GetClientRect(fg, &cr) || !ScreenToClient(fg, &pt)) return false;
    return pt.x >= 0 && pt.y >= 0 && pt.x < cr.right && pt.y < cr.bottom;
}
bool (*g_overGame)(POINT) = overGameWindow;  // a test puts its own here
// A layer holds the cursor for its camera: pinned to a box of a few pixels (larp's keyboard-and-mouse mode: 1x1 at the
// window's centre, put back every 50 ms). AT: where the cursor is.
// A hidden cursor counts too: larp puts its clip back only while its own window is in front, so with another window
// of the game's in front (ViceHook's overlay) the cursor is free but still hidden (M3 under larp, 2026-12-17).
bool cursorHeldNow(POINT* at) {
    RECT c{};
    CURSORINFO ci{sizeof(ci)};
    const bool pinned = GetClipCursor(&c) && c.right - c.left <= 4 && c.bottom - c.top <= 4;
    const bool hidden = GetCursorInfo(&ci) && !(ci.flags & CURSOR_SHOWING);
    return (pinned || hidden) && GetCursorPos(at);
}
bool (*g_held)(POINT*) = cursorHeldNow;  // a test puts its own here
std::atomic<int32_t> g_ptrDx, g_ptrDy;  // VH_BLOCK_MOUSE_POINTER: mouse moves kept from the game, in pixels, not yet applied
std::atomic<ULONGLONG> g_mouseMovedAt;  // B56: the mouse's last move (not one a program made)
LRESULT CALLBACK mouseProc(int code, WPARAM msg, LPARAM l) {
    if (code != HC_ACTION) return CallNextHookEx(nullptr, code, msg, l);
    const auto* m = reinterpret_cast<const MSLLHOOKSTRUCT*>(l);
    if (msg == WM_MOUSEMOVE && !(m->flags & LLMHF_INJECTED)) g_mouseMovedAt.store(GetTickCount64(), std::memory_order_relaxed);
    uint32_t bit = 0;
    bool down = false;
    switch (msg) {
        case WM_LBUTTONDOWN: down = true; [[fallthrough]];
        case WM_LBUTTONUP: bit = 1; break;
        case WM_RBUTTONDOWN: down = true; [[fallthrough]];
        case WM_RBUTTONUP: bit = 2; break;
        case WM_MBUTTONDOWN: down = true; [[fallthrough]];
        case WM_MBUTTONUP: bit = 4; break;
    }
    if (bit) down ? g_mouseButtons.fetch_or(bit) : g_mouseButtons.fetch_and(~bit);
    if (msg == WM_MOUSEWHEEL) g_mouseWheel += static_cast<short>(HIWORD(m->mouseData));
    // A held cursor doesn't move: a move's point is where it would have gone, so the step is from where it is
    if (msg == WM_MOUSEMOVE && blocked(VH_BLOCK_MOUSE_POINTER) && g_held == cursorHeldNow) {  // the log, not under a test
        static ULONGLONG said = 0;
        if (GetTickCount64() - said > 5000) {
            said = GetTickCount64();
            RECT r{};
            POINT c{};
            GetClipCursor(&r), GetCursorPos(&c);
            CURSORINFO ci{sizeof(ci)};
            GetCursorInfo(&ci);
            vhLog("input: pointer: a move to %ld %ld; cursor at %ld %ld (shown %d), clip %ld %ld to %ld %ld; held %d, over the game %d",
                  m->pt.x, m->pt.y, c.x, c.y, (ci.flags & CURSOR_SHOWING) != 0, r.left, r.top, r.right, r.bottom, cursorHeldNow(&c),
                  g_overGame(c));
        }
    }
    if (POINT c{}; msg == WM_MOUSEMOVE && blocked(VH_BLOCK_MOUSE_POINTER) && !stoodDown() && g_held(&c) && g_overGame(c)) {
        g_ptrDx += m->pt.x - c.x, g_ptrDy += m->pt.y - c.y;
        return 1;
    }
    if (!bit && msg != WM_MOUSEWHEEL) return CallNextHookEx(nullptr, code, msg, l);
    const bool eat = blocked(VH_BLOCK_MOUSE | VH_BLOCK_MOUSE_POINTER) && !stoodDown() && g_overGame(m->pt) && !(bit && !down && (g_gameSaw & bit));
    if (eat) return 1;
    if (bit) g_gameSaw = down ? g_gameSaw | bit : g_gameSaw & ~bit;
    return CallNextHookEx(nullptr, code, msg, l);
}
DWORD WINAPI mouseThread(void*) {
    HHOOK h = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, GetModuleHandleW(nullptr), 0);
    if (!h) return vhLog("input: no mouse hook (error %lu): the mouse can't be kept from the game", GetLastError()), 0;
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    UnhookWindowsHookEx(h);
    return 0;
}
}  // namespace

// ---- B56: ViceHook.ini [ui] hide_cursor=1, off by default. The mouse cursor is hidden over the game's window once the
// mouse has been still for 3 s over it, and comes back at the mouse's next move, so a player on a pad
// doesn't see it in play. Windows asks the window under the cursor which cursor to show (WM_SETCURSOR), on that window's
// own thread, so the game's window gets a window procedure of ViceHook's in front of its own: it answers "no cursor"
// while hidden and hands everything else to the game's. Not while a plugin keeps the mouse pointer
// (VH_BLOCK_MOUSE_POINTER, ViceMenu's pointer); a stand-down puts the game's procedure back.
namespace {
constexpr ULONGLONG kCursorStillMs = 3000;
std::atomic<bool> g_hideCursorOn, g_cursorHidden;
std::atomic<WNDPROC> g_gameProc;
bool g_gameProcAnsi;
std::atomic<HWND> g_cursorWnd;          // the window ViceHook's procedure is in front of
std::atomic<ULONGLONG> g_cursorForceUntil;  // the console's "cursor hide MS" (test scripts): hidden until then
std::atomic<int> g_cursorAnswered;  // WM_SETCURSORs answered with no cursor
// A test asks the window's own thread which cursor it shows now: the message is posted (the window's thread may be
// waiting on the asker's), and the answer goes into the VhCursorAnswer its lParam points at.
const UINT kCursorAsk = RegisterWindowMessageW(L"ViceHookCursorAsk");
LRESULT CALLBACK cursorProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_SETCURSOR && LOWORD(l) == HTCLIENT && g_cursorHidden.load(std::memory_order_relaxed))
        return SetCursor(nullptr), g_cursorAnswered.fetch_add(1), TRUE;
    if (m == kCursorAsk && kCursorAsk && l && w == 0x56484341) {  // 'VHCA', so a stray message with that number is ignored
        auto* a = reinterpret_cast<std::atomic<long long>*>(l);
        a[0].store(reinterpret_cast<long long>(GetCursor())), a[1].store(g_cursorAnswered.load()), a[2].store(1);
        return 1;
    }
    const WNDPROC prev = g_gameProc.load();
    if (!prev) return g_gameProcAnsi ? DefWindowProcA(h, m, w, l) : DefWindowProcW(h, m, w, l);
    return g_gameProcAnsi ? CallWindowProcA(prev, h, m, w, l) : CallWindowProcW(prev, h, m, w, l);
}
// The game's window: the largest visible window of this process that isn't ViceHook's overlay or a console. In front
// or not: Windows asks the window under the cursor either way (the second test PC's game sits under another program's window).
HWND gameWindow() {
    struct Best { HWND h; long area; } best{nullptr, 0};
    EnumWindows([](HWND h, LPARAM p) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        wchar_t cls[64] = L"";
        if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !GetClassNameW(h, cls, 64) || !wcscmp(cls, L"ViceHookOverlay") ||
            !wcscmp(cls, L"ConsoleWindowClass"))
            return TRUE;
        RECT r{};
        GetClientRect(h, &r);
        auto* b = reinterpret_cast<Best*>(p);
        if (const long a = (r.right - r.left) * (r.bottom - r.top); a > b->area) *b = {h, a};
        return TRUE;
    }, reinterpret_cast<LPARAM>(&best));
    return best.h;
}
bool putInFront(HWND h) {
    const bool ansi = !IsWindowUnicode(h);
    g_gameProcAnsi = ansi;
    // the game's procedure is kept before ViceHook's goes in, so a message in between still reaches it
    g_gameProc = reinterpret_cast<WNDPROC>(ansi ? GetWindowLongPtrA(h, GWLP_WNDPROC) : GetWindowLongPtrW(h, GWLP_WNDPROC));
    const LONG_PTR was = ansi ? SetWindowLongPtrA(h, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&cursorProc))
                              : SetWindowLongPtrW(h, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&cursorProc));
    if (!was) return vhLog("cursor: hide_cursor=1, but the game's window can't take ViceHook's procedure (error %lu)", GetLastError()), false;
    g_gameProc = reinterpret_cast<WNDPROC>(was);
    g_cursorWnd = h;
    return vhLog("cursor: hide_cursor=1: the cursor hides over the game's window after %llu s without a mouse move", kCursorStillMs / 1000), true;
}
}  // namespace

void cursorStart() { g_hideCursorOn = true; }
// Script thread, each frame: what the cursor should be, looked at every 100 ms
void cursorTick() {
    if (!g_hideCursorOn.load(std::memory_order_relaxed) || stoodDown()) return;
    static ULONGLONG lastAt;
    const ULONGLONG now = GetTickCount64();
    if (now - lastAt < 100) return;
    lastAt = now;
    if (g_cursorWnd.load() && !IsWindow(g_cursorWnd.load())) g_cursorWnd = nullptr, g_cursorHidden = false;  // the window was made again
    static ULONGLONG lookedAt;
    if (!g_cursorWnd.load() && now - lookedAt >= 1000) {
        lookedAt = now;
        if (HWND found = gameWindow(); found && !putInFront(found)) g_hideCursorOn = false;
    }
    const HWND game = g_cursorWnd.load();
    POINT pt{};
    RECT cr{};
    // the cursor over the game's client area, with no other window on top of it there
    const bool over = game && GetCursorPos(&pt) && GetAncestor(WindowFromPoint(pt), GA_ROOT) == game && ScreenToClient(game, &pt) &&
                      GetClientRect(game, &cr) && pt.x >= 0 && pt.y >= 0 && pt.x < cr.right && pt.y < cr.bottom;
    const bool forced = now < g_cursorForceUntil.load(std::memory_order_relaxed);
    const bool hide = forced || (over && now - g_mouseMovedAt.load(std::memory_order_relaxed) >= kCursorStillMs && !blocked(VH_BLOCK_MOUSE_POINTER));
    if (const HWND w = g_cursorWnd.load(); hide != g_cursorHidden.load() && w) {
        g_cursorHidden = hide;
        // ask the window again now, so the change shows without waiting for a move
        PostMessageW(w, WM_SETCURSOR, reinterpret_cast<WPARAM>(w), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    }
}
bool cursorHiddenNow() { return g_cursorHidden.load(); }
// selftest: ViceHook's procedure put in front of H, and the cursor said hidden or not
bool cursorPutInFrontForTest(HWND h) { return putInFront(h); }
void cursorHideForTest(bool on) { g_cursorHidden = on; }
// The game's procedure back, if ViceHook's is still the one in front (another program may have put its own there since)
void cursorStandDown() {
    g_cursorHidden = false;
    const HWND w = g_cursorWnd.load();
    if (!w || !IsWindow(w)) return;
    const LONG_PTR now = g_gameProcAnsi ? GetWindowLongPtrA(w, GWLP_WNDPROC) : GetWindowLongPtrW(w, GWLP_WNDPROC);
    if (now != reinterpret_cast<LONG_PTR>(&cursorProc) || !g_gameProc.load()) return;
    g_gameProcAnsi ? SetWindowLongPtrA(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_gameProc.load()))
                   : SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_gameProc.load()));
    g_cursorWnd = nullptr;
}
// The console's cursor line (any thread): "cursor" says the state; "cursor hide MS" (0 to 10000) keeps it hidden that
// long, for test scripts that can't move the mouse; "cursor off" puts the game's procedure back for good.
std::string cursorCommand(const std::vector<std::string>& t) {
    if (t.size() >= 2 && (t[1] == "off" || t[1] == "OFF")) {
        g_hideCursorOn = false;
        cursorStandDown();
        return "cursor: hide_cursor off, the game window's own procedure back";
    }
    if (t.size() == 3 && (t[1] == "hide" || t[1] == "HIDE")) {
        const long ms = atol(t[2].c_str());
        if (ms < 0 || ms > 10000) return "cursor hide MS: 0 to 10000";
        g_cursorForceUntil = ms ? GetTickCount64() + ms : 0;
        return "cursor: kept hidden for " + std::to_string(ms) + " ms";
    }
    char s[200];
    const HWND w = g_cursorWnd.load();
    snprintf(s, sizeof(s), "cursor: hide_cursor %s; in front of the game window %p: %s; hidden %d; mouse still %llu ms", g_hideCursorOn.load() ? "on" : "off",
             static_cast<void*>(w), w ? "yes" : "not yet", g_cursorHidden.load() ? 1 : 0,
             static_cast<unsigned long long>(GetTickCount64() - g_mouseMovedAt.load()));
    return s;
}

// ---- B56: ViceHook.ini [ui] skip_intro=1, off by default. The one start-up screen that waits for a press is the dark
// "ACCOUNT PICKER (Y) / PLAYER (A)" screen (larp and VODKA, 2026-12-20: with no press the boot stayed on it 2 minutes;
// after A, the painted loading scene and the loading art run into the world by themselves). So from ViceHook's start
// until the game's scripts first run, A is pressed on pad slot 0 every 2 s, the same way the console's "pad" does: into
// the game's own pad reads, so the window doesn't have to be in front. Never Y. It gives up after 3 minutes.
namespace {
// The presses: A every EVERY ms while STARTED() is false, for at most LIMIT ms. Gives the number of presses.
int introSkipRun(bool (*started)(), DWORD every, ULONGLONG limit) {
    const ULONGLONG start = GetTickCount64();
    const bool padWas = g_padPresent.load();
    int presses = 0;
    while (!started() && !stoodDown() && GetTickCount64() - start < limit) {
        padPress(XINPUT_GAMEPAD_A, 300, nullptr);
        presses++;
        Sleep(every);
    }
    if (!padWas) g_padPresent = false;  // a pad that wasn't there before isn't left connected
    return presses;
}
DWORD WINAPI introSkipThread(void*) {
    const ULONGLONG start = GetTickCount64();
    const int presses = introSkipRun(scriptsStarted, 2000, 180000);
    vhLog("skip_intro: pressed A %d times over %llu s, %s", presses, (GetTickCount64() - start) / 1000,
          scriptsStarted() ? "until the game's scripts ran" : stoodDown() ? "until a stand-down" : "and gave up (no game script ran in 3 minutes)");
    return 0;
}
}  // namespace
// selftest: the presses with its own "started" and times
int introSkipRunForTest(bool (*started)(), DWORD every, ULONGLONG limit) { return introSkipRun(started, every, limit); }
void introSkipStart() {
    if (HANDLE t = CreateThread(nullptr, 0, introSkipThread, nullptr, 0, nullptr)) CloseHandle(t);
    vhLog("skip_intro: A pressed every 2 s until the game's scripts run (ViceHook.ini [ui] skip_intro=1)");
}

// For selftest: the hook's message handling without a real mouse, and where the game's window is
LRESULT mouseHookForTest(WPARAM msg, MSLLHOOKSTRUCT* m, bool (*over)(POINT), bool (*held)(POINT*)) {
    auto was = g_overGame;
    auto wasHeld = g_held;
    g_overGame = over;
    if (held) g_held = held;
    LRESULT r = mouseProc(HC_ACTION, msg, reinterpret_cast<LPARAM>(m));
    g_overGame = was, g_held = wasHeld;
    return r;
}
// VH_BLOCK_MOUSE_POINTER under a layer holding the cursor (ACTIVE): a pointer the kept moves move, from the centre of a
// W by H client area, into X and Y (0 to 1). False, the kept moves dropped, when not active.
// shortcut: the pointer's place is kept without a lock, so one thread at a time should ask (ViceMenu's tick does)
bool pointerStep(bool active, LONG w, LONG h, float* x, float* y) {
    static bool on = false;
    static float px = 0.5f, py = 0.5f;
    if (!active || w <= 0 || h <= 0) return on = false, g_ptrDx = 0, g_ptrDy = 0, false;
    if (!on) on = true, px = py = 0.5f;
    px = std::clamp(px + static_cast<float>(g_ptrDx.exchange(0)) / w, 0.f, 1.f);
    py = std::clamp(py + static_cast<float>(g_ptrDy.exchange(0)) / h, 0.f, 1.f);
    *x = px, *y = py;
    return true;
}

void padProbeStart() { g_padProbe = true; }
void inputStart() {
    if (!hook(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetAsyncKeyState")),
              reinterpret_cast<void*>(&hkKey), &g_key))
        vhLog("input: GetAsyncKeyState not hooked, blockGameInput cannot block the keyboard");
    HMODULE x = GetModuleHandleW(L"xinput1_4.dll");
    if (!x) x = LoadLibraryW(L"xinput1_4.dll");
    void* get = x ? reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState")) : nullptr;
    if (!hook(get, reinterpret_cast<void*>(&hkPad), &g_pad)) {
        g_pad = reinterpret_cast<PadFn>(get);
        vhLog("input: XInputGetState %s", get ? "not hooked, pads cannot be blocked" : "missing, no XInput pads");
    }
    sdlFind(GetTickCount64());
    hidPadsStart();
    if (HANDLE t = CreateThread(nullptr, 0, mouseThread, nullptr, 0, nullptr)) CloseHandle(t);
}

VH_API int getPadKind() {
    if (!onScriptThread()) return 0;  // pollPads may hook SDL: the tick's job, as getPadState
    pollPads();
    return g_padKind;
}

VH_API BOOL getMouseState(VhMouse* out) {
    if (!out || out->size < sizeof(VhMouse)) return FALSE;
    const bool withheld = inputOwnerWithheld(callerModule(_ReturnAddress()));  // B30: no clicks for an owner under another
    out->buttons = withheld ? 0 : g_mouseButtons.load(), out->wheel = withheld ? 0 : g_mouseWheel.load();
    out->x = out->y = 0, out->inside = FALSE;
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    RECT cr{};
    POINT p{};
    if (pid != GetCurrentProcessId() || !GetClientRect(fg, &cr) || cr.right <= 0 || cr.bottom <= 0 || !GetCursorPos(&p) ||
        !ScreenToClient(fg, &p))
        return FALSE;
    out->x = static_cast<float>(p.x) / cr.right, out->y = static_cast<float>(p.y) / cr.bottom;
    out->inside = p.x >= 0 && p.y >= 0 && p.x < cr.right && p.y < cr.bottom;
    POINT c{};
    if (pointerStep(blocked(VH_BLOCK_MOUSE_POINTER) && !stoodDown() && g_held(&c), cr.right, cr.bottom, &out->x, &out->y))
        out->inside = TRUE;
    return TRUE;
}

bool keyDownRaw(int vk) { return g_key(vk) < 0; }

std::atomic<ULONGLONG> g_keyUntil[256];  // keyPress: until when each key reads as down
std::atomic<bool> g_keyOwed[256];    // a press no key poll has seen down yet
void keyPress(int vk, DWORD ms) {
    if (vk > 0 && vk < 256) g_keyOwed[vk] = true, g_keyUntil[vk].store(GetTickCount64() + ms, std::memory_order_relaxed);
}
bool keyPressedNow(int vk) { return vk > 0 && vk < 256 && GetTickCount64() < g_keyUntil[vk].load(std::memory_order_relaxed); }
// For the key poll: a press reads as down until its time is up AND the poll has seen it down once, so a slow script
// tick (longer than the press) can't miss it.
bool keyPressedPoll(int vk) {
    if (vk <= 0 || vk >= 256) return false;
    if (keyPressedNow(vk)) return g_keyOwed[vk] = false, true;
    return g_keyOwed[vk].exchange(false);
}
WORD padPressedNow() { return pressedNow(); }

std::atomic<int> g_focusForTest{-1};
void inputFocusForTest(int focus) { g_focusForTest = focus; }
bool gameHasFocus() {
    if (const int f = g_focusForTest.load(std::memory_order_relaxed); f >= 0) return f != 0;
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId();
}

// B84: is this key held. Pads are read by the keyboard poll alone, so their keys come from its last look, which counts for
// 500 ms: no poll runs in the pause menu, and a button must not stay held there.
std::atomic<uint32_t> g_padHeld;
std::atomic<ULONGLONG> g_padHeldAt;
void inputPadHeldUpdate(uint32_t held) {
    g_padHeld.store(held, std::memory_order_relaxed);
    g_padHeldAt.store(GetTickCount64(), std::memory_order_relaxed);
}
VH_API BOOL keyIsDown(int vk) {
    if (vk <= 0 || vk >= 255 || stoodDown() || consoleOpen() || inputOwnerWithheld(callerModule(_ReturnAddress()))) return FALSE;
    if (vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT)
        return (g_padHeld.load(std::memory_order_relaxed) >> (vk - VK_GAMEPAD_A) & 1) &&
               GetTickCount64() - g_padHeldAt.load(std::memory_order_relaxed) < 500;
    return keyPressedNow(vk) || (gameHasFocus() && keyDownRaw(vk));
}

void padPressSay() {
    if (!g_pressToSay.load() || GetTickCount64() < g_pressUntil.load() || !g_pressToSay.exchange(false)) return;
    vhLog("pad press over: the layer read XInput slot 0 %d times and SDL buttons %d times while it was down",
          g_pressXinputReads.load(), g_pressSdlReads.load());
}

void padConnect() { g_padPresent = true; }

void padPress(WORD buttons, DWORD ms, const int16_t* axes) {
    g_padPresent = true;
    padPressSay();  // the one before, if it wasn't said yet
    g_pressXinputReads = 0, g_pressSdlReads = 0;
    g_pressToSay = true;
    g_pressUntil.store(0, std::memory_order_relaxed);
    g_press.store(buttons, std::memory_order_relaxed);
    for (int i = 0; i < 4; i++) g_pressAxes[i].store(axes ? axes[i] : 0, std::memory_order_relaxed);
    g_pressHasAxes.store(axes != nullptr, std::memory_order_relaxed);
    g_pressUntil.store(GetTickCount64() + ms, std::memory_order_relaxed);
}
DWORD inputPadHookForTest(DWORD slot, void* state, void* original) {
    g_pad = reinterpret_cast<PadFn>(original);
    return hkPad(slot, static_cast<XINPUT_STATE*>(state));
}

bool inputSdlButtonForTest(void* pad, int button, bool(__cdecl* original)(void*, int)) {
    g_sdlButton = original;
    return hkSdlButton(pad, button);
}
int16_t inputSdlAxisForTest(void* pad, int axis, int16_t(__cdecl* original)(void*, int)) {
    g_sdlAxis = original;
    return hkSdlAxis(pad, axis);
}
uint32_t padHoldForTest() { return padHoldNow(); }

// selftest.exe: the key reader the hook calls through, so blocking is checked with a key held and no key pressed.
void inputKeySourceForTest(SHORT(WINAPI* fn)(int)) { g_key = fn; }
SHORT inputKeyForTest(int vk, const void* caller, bool (*pluginCode)(const void*)) {  // tests: what a caller at CALLER reads for VK
    g_pluginCode = pluginCode ? pluginCode : visePluginCode;
    return keyFor(vk, caller);
}
void inputPadKeyAdd(int vk, WORD buttons, uint8_t triggers) {
    const int n = g_padKeyCount.load();
    if (n >= kPadKeys || vk <= 0 || vk >= 256 || (!buttons && !triggers)) return;
    g_padKeys[n] = {vk, buttons, triggers};
    g_padKeyCount.store(n + 1);
}
void inputPadKeysClear() {
    g_padKeyCount.store(0);
    for (auto& w : g_padKeyHeld) w.store(0);
}
// Each pad read (the keyboard poll): the keys the combos hold now.
void inputPadKeysUpdate(WORD pad, uint8_t triggers) {
    const int n = g_padKeyCount.load();
    if (!n) return;
    uint64_t held[4] = {};
    for (int i = 0; i < n; i++) {
        const PadKey& k = g_padKeys[i];
        if ((pad & k.buttons) == k.buttons && (triggers & k.triggers) == k.triggers) held[k.vk >> 6] |= uint64_t(1) << (k.vk & 63);
    }
    for (int i = 0; i < 4; i++) g_padKeyHeld[i].store(held[i], std::memory_order_relaxed);
    g_padKeyAt.store(GetTickCount64(), std::memory_order_relaxed);
}
PadSourceForTest inputPadSourceForTest(PadSourceForTest fn) { return std::exchange(g_pad, fn); }
void inputPadPollForTest(ULONGLONG now) { pollPadsNow(now); }

WORD padButtonsRaw() {
    pollPads();
    return g_merged.wButtons;
}

uint8_t padTriggersRaw() {
    pollPads();
    uint8_t t = 0;
    if (g_merged.bLeftTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) t |= 1;
    if (g_merged.bRightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) t |= 2;
    return t;
}

PerfStat inputPerfTake() {
    PerfStat p = g_padPerf;
    g_padPerf = PerfStat();
    return p;
}

void inputEndFrame() {
    g_block = g_blockNext.exchange(0) | inputOwnersBlock();  // B30: as the top input owner asks
    for (int i = 0; i < 4; i++) g_keyBlock[i] = g_keyBlockNext[i].exchange(0);
    padHoldsEndFrame();
    g_blockAt = GetTickCount64();
}

VH_API void blockGameInput(uint32_t what) { g_blockNext.fetch_or(what); }

VH_API void blockGameKey(int vk) {
    if (vk > 0 && vk < 256) g_keyBlockNext[vk >> 6].fetch_or(1ull << (vk & 63));
}

VH_API BOOL holdGamePad(HMODULE module, const char* owner, uint32_t mask) {
    if (mask & ~(kHoldAll | XINPUT_GAMEPAD_START)) return FALSE;  // a bit this ViceHook doesn't know
    const bool unnamed = !owner || !*owner;
    const auto find = [&] {
        return std::find_if(g_padHolders.begin(), g_padHolders.end(), [&](const PadHolder& h) {
            return h.module == module && h.unnamed == unnamed && (unnamed || h.owner == owner); });
    };
    // An unnamed holder goes by its file's name, asked for when it is new or asks again after a pause (another module may
    // be at this address now). Windows' loader lock is taken for that, so never while g_padHoldLock is held: a plugin
    // that calls this from its DllMain holds the two the other way round.
    std::string name = unnamed ? "a plugin" : owner;
    bool askName = false;
    if (unnamed) {
        std::lock_guard<std::mutex> lock(g_padHoldLock);
        const auto it = find();
        askName = it == g_padHolders.end() ? mask != 0 : !it->now && !it->next;
    }
    if (askName) name = inputOwnerName(module, owner);
    std::lock_guard<std::mutex> lock(g_padHoldLock);
    auto it = find();
    if (it == g_padHolders.end()) {
        if (!mask) return FALSE;
        it = g_padHolders.insert(it, PadHolder{module, unnamed, name});
        g_padHoldersAny = true;
    } else if (askName) {
        it->owner = name;
    }
    if (mask) it->askedAt = GetTickCount64();
    if ((mask & XINPUT_GAMEPAD_START) && !it->startSaid) {
        it->startSaid = true;
        vhLog("input: %s asked to keep START from the game: it always gets through, so the pause menu opens", it->owner.c_str());
    }
    it->next |= mask & kHoldAll;
    return mask & kHoldAll ? TRUE : FALSE;
}

void padHoldsFree(bool on) { g_padHoldsOff = on; }

std::string padHoldsText() {
    std::string s;
    std::lock_guard<std::mutex> lock(g_padHoldLock);
    for (const auto& h : g_padHolders)
        if (h.now) s += (s.empty() ? "" : "; ") + h.owner + " keeps " + padMaskText(h.now);
    for (char& c : s)
        if (static_cast<unsigned char>(c) < 32) c = ' ';  // one line on the pipe, whatever a plugin calls itself
    return (s.empty() ? "nothing is kept from the game" : s) + (g_padHoldsOff ? " (ignored: pad holds are off)" : "");
}

VH_API BOOL getPadState(VhPad* out) {
    if (!out) return FALSE;
    if (!onScriptThread()) return memset(out, 0, sizeof(*out)), FALSE;  // pollPads may hook SDL: the tick's job
    pollPads();
    memcpy(out, &g_merged, sizeof(*out));
    // B30: an owner under another sees a pad with nothing pressed or moved
    if (inputOwnerWithheld(callerModule(_ReturnAddress()))) memset(out, 0, sizeof(*out));
    return g_anyPad ? TRUE : FALSE;
}
