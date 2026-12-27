// Gravity (gravitySet, gravityReset, gravityGet, docs/wiki/cpp-world.md): the strength of the world's gravity, through the game's own function.
//
// SET_GRAVITY_LEVEL does nothing on 1.0.2.1: a barrel falls the same on all four levels. The game's physics has a function that takes the
// gravity as a vector (P_GRAVITY_SET, game+0x59B2640). It keeps the strength (P_GRAVITY_STRENGTH) and the direction, gives every car in the car
// physics pool its share (P_GRAVITY_CARS, which calls P_GRAVITY_CAR for each used slot) and sets the limits under which things go to sleep.
// P_GRAVITY_RESET calls it with the game's own value, 9.8. Tried in the game on 2026-12-26: objects follow the strength, but a car got
// about its square, because the game counts it once in the world and once in the car. So P_GRAVITY_CARS is called once more with 1, which
// gives every car, and each one made later, the share it has with normal gravity. That second call hasn't been tried in the game yet.
//
// P_GRAVITY_CAR reads the car's model without a check, so a slot that is taken and has no model yet would fault: then nothing is
// called and the tick tries again in the next frame. The last plugin that set gravity holds it, and it goes back when that plugin does.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cmath>
#include <cstring>
#include <string>

namespace {

constexpr float kNormal = 9.8f, kLowest = 1.6f;
constexpr uint32_t kMaxCars = 0x20000, kCarGravity = 0x448;  // the pool's index mask + 1; where a car keeps its share
constexpr int kMaxFaults = 3;

HMODULE g_holder;       // the plugin whose strength is in, null when it is the game's own
float g_want = kNormal;
bool g_pending;         // g_want isn't in yet
int g_faults, g_waits;

uint8_t* target(EnginePattern p, uint32_t disp) {  // where the call or jump whose rel32 is DISP bytes into P goes
    int32_t d = 0;
    memcpy(&d, pattern(p).at + disp, 4);
    return pattern(p).at + disp + 4 + d;
}

// Empty when the four functions were found and call each other the way they did where this was tried, else what is wrong.
std::string wrongCode() {
    std::string why = patternNeed({P_GRAVITY_SET, P_GRAVITY_RESET, P_GRAVITY_STRENGTH, P_GRAVITY_CARS, P_GRAVITY_CAR_POOL, P_GRAVITY_CAR});
    if (!why.empty()) return why;
    if (target(P_GRAVITY_RESET, 0x16) != pattern(P_GRAVITY_SET).at || target(P_GRAVITY_SET, 0xC1) != pattern(P_GRAVITY_CARS).at ||
        target(P_GRAVITY_CARS, 0x74) != pattern(P_GRAVITY_CAR).at)
        return "the game's gravity code is not the one ViceHook knows";
    return "";
}

// Every car the game's function will visit has a model. The walk is the game's own: a slot is taken when it has all bits of the mask.
bool carsReady() {
    __try {
        const uint8_t* pool = *reinterpret_cast<uint8_t* const*>(pattern(P_GRAVITY_CAR_POOL).at);
        if (!pool) return false;
        const uint8_t* cars = *reinterpret_cast<uint8_t* const*>(pool);
        const uint32_t size = *reinterpret_cast<const uint32_t*>(pool + 8), cap = *reinterpret_cast<const uint32_t*>(pool + 0xC);
        const uint32_t* slots = *reinterpret_cast<uint32_t* const*>(pool + 0x28);
        const uint32_t mask = *reinterpret_cast<const uint32_t*>(pool + 0x30);
        if (cap > kMaxCars || (cap && size <= kCarGravity)) return false;
        if (!cars) return true;
        for (uint32_t i = 0; i < cap; i++)
            if (!(~slots[i] & mask) && !(*reinterpret_cast<const uint64_t*>(cars + static_cast<uint64_t>(i) * size + 8) & ~uint64_t{0xF})) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool callGame(float strength) {
    __try {
        if (strength == kNormal) {
            reinterpret_cast<void (*)()>(pattern(P_GRAVITY_RESET).at)();
        } else {
            alignas(16) const float down[4] = {0, 0, -strength, 0};
            reinterpret_cast<void (*)(const float*)>(pattern(P_GRAVITY_SET).at)(down);
            reinterpret_cast<void (*)(float)>(pattern(P_GRAVITY_CARS).at)(1.0f);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

float strengthNow() {
    __try {
        return *reinterpret_cast<const float*>(pattern(P_GRAVITY_STRENGTH).at);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void tryNow() {
    if (!carsReady()) {
        if (++g_waits == 600) vhLog("gravity: %.1f still waits, the cars aren't ready yet", g_want);
        return;
    }
    if (callGame(g_want)) {
        g_pending = false;
        vhLog("gravity: %.1f m/s2%s", strengthNow(), g_want == kNormal ? ", the game's own" : "");
    } else if (++g_faults >= kMaxFaults) {
        g_pending = false;
        vhLog("gravity: the game's function faulted %d times, %.1f is given up; it is %.1f now", g_faults, g_want, strengthNow());
    }
}

void want(HMODULE holder, float strength) {
    g_holder = holder, g_want = strength, g_pending = true, g_faults = g_waits = 0;
    tryNow();
}

bool ready(const char* what) {
    if (!onScriptThread()) return vhLog("%s: refused off the script thread", what), false;
    if (std::string why = wrongCode(); !why.empty()) return vhLog("%s: %s", what, why.c_str()), false;
    return true;
}

}  // namespace

bool gravityWorks() { return wrongCode().empty(); }

void gravityTick() {
    if (g_pending) tryNow();
}

void gravityDrop(HMODULE module) {
    if (module && g_holder == module) want(nullptr, kNormal);
}

VH_API BOOL gravitySet(HMODULE module, float strength) {
    if (!module || !(strength >= kLowest && strength <= kNormal))
        return vhLog("gravitySet: needs the plugin's module and a strength from %.1f to %.1f", kLowest, kNormal), FALSE;
    if (!ready("gravitySet")) return FALSE;
    want(module, strength);
    return g_pending || std::fabs(strengthNow() - strength) < 0.01f;
}

VH_API BOOL gravityReset(HMODULE module) {
    if (!module || g_holder != module || !ready("gravityReset")) return FALSE;
    want(nullptr, kNormal);
    return g_pending || std::fabs(strengthNow() - kNormal) < 0.01f;
}

VH_API float gravityGet() { return gravityWorks() ? strengthNow() : 0.0f; }
