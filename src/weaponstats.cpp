// Weapon stats (weaponStatGet, weaponStatSet, weaponStatClear, docs/PLUGINS.md): a weapon type's aim numbers, plain floats in the stats block the
// game reads them from. A change is to the weapon TYPE, for everyone who holds it (the player and every ped), until it is given back or the game
// restarts.
//
// The game's getters read each number the same way: the weapon object's +0x28 is the item definition (the lookup by weapon hash, build 1.0.2.1
// game+0x81790), its +0x28 again, then +0x68 is the stats block, and the number is a float at an offset in it (AccuracySpread +0x24,
// RecoilAccuracyMax +0x50, RecoilErrorTime +0x54, RecoilRecoveryRate +0x58). The three hops and each offset are read out of the bytes of the
// getters (the patterns P_WSTAT_*, found by the field's name hash that the getter passes on). That the block is reached from the definition by
// the weapon's hash, and that a write holds and takes effect on the next shot, is from Kerosene's research (Gamen0ut, pull request #242, tested in
// game 2026-12-16). Every read and write is under SEH.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

namespace {

struct Stat {
    const char* name;
    EnginePattern getter;
    int hopAt[3];   // where the three hops are in the pattern's bytes (the getters differ in length before the chain)
    int offsetAt;   // and the offset of the number
    uint32_t offset;
};
// The spread getter loads the weapon object from rsi (48 8B 46 28), the others from rcx (48 8B 41 28)
Stat g_stats[] = {
    {"accuracy_spread", P_WSTAT_SPREAD, {3, 20, 24}, 29, 0},
    {"recoil_accuracy_max", P_WSTAT_RMAX, {3, 23, 27}, 32, 0},
    {"recoil_error_time", P_WSTAT_RERR, {3, 23, 27}, 32, 0},
    {"recoil_recovery_rate", P_WSTAT_RREC, {3, 23, 27}, 32, 0},
};
constexpr int kStats = 4;
constexpr float kMax = 100.0f;

bool g_decoded = false, g_ok = false;
uint32_t g_hop[3];
std::string g_why;
std::mutex g_lock;
std::map<std::pair<uint32_t, int>, float> g_original;  // (weapon, stat) -> what the game had before the first write

bool decode() {
    if (g_decoded) return g_ok;
    g_decoded = true;
    if (std::string off = patternNeed({P_ITEM_DEF_BY_HASH, P_WSTAT_SPREAD, P_WSTAT_RMAX, P_WSTAT_RERR, P_WSTAT_RREC}); !off.empty()) return g_why = off, false;
    for (int i = 0; i < kStats; i++) {
        const uint8_t* p = pattern(g_stats[i].getter).at;
        const uint32_t hops[3] = {p[g_stats[i].hopAt[0]], p[g_stats[i].hopAt[1]], p[g_stats[i].hopAt[2]]};
        if (i == 0) memcpy(g_hop, hops, sizeof(g_hop));
        if (memcmp(g_hop, hops, sizeof(g_hop)) != 0 || g_hop[0] != 0x28 || g_hop[1] != 0x28 || g_hop[2] != 0x68) return g_why = "the stat getters read the stats block another way", false;
        g_stats[i].offset = p[g_stats[i].offsetAt];
        if (g_stats[i].offset < 0x10 || g_stats[i].offset > 0x100) return g_why = "a stat getter reads a number from somewhere unexpected", false;
    }
    g_ok = true;
    return true;
}

// The stats block of a weapon, or 0. The lookup by hash, then the two hops; each pointer checked.
uint8_t* statsOf(uint32_t weapon, bool* faulted) {
    __try {
        auto* def = reinterpret_cast<uint8_t* (*)(uint32_t)>(pattern(P_ITEM_DEF_BY_HASH).at)(weapon);
        if (reinterpret_cast<uintptr_t>(def) < 0x10000) return nullptr;
        auto* hop = *reinterpret_cast<uint8_t**>(def + g_hop[1]);
        if (reinterpret_cast<uintptr_t>(hop) < 0x10000) return nullptr;
        auto* stats = *reinterpret_cast<uint8_t**>(hop + g_hop[2]);
        return reinterpret_cast<uintptr_t>(stats) < 0x10000 ? nullptr : stats;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *faulted = true;
        return nullptr;
    }
}
bool readF(const uint8_t* at, float* v) {
    __try {
        *v = *reinterpret_cast<const float*>(at);
        return std::isfinite(*v);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool writeF(uint8_t* at, float v) {
    __try {
        *reinterpret_cast<volatile float*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
int statIndex(const char* name) {
    if (!name) return -1;
    for (int i = 0; i < kStats; i++)
        if (strcmp(g_stats[i].name, name) == 0) return i;
    return -1;
}
// The number's address and the stat's index for a weapon and a name, or null with the reason in the log.
uint8_t* statAt(const char* what, uint32_t weapon, const char* name, int* index) {
    if (!onScriptThread()) return vhLog("%s: refused off the script thread", what), nullptr;
    if (!decode()) return vhLog("%s: %s", what, g_why.c_str()), nullptr;
    *index = statIndex(name);
    if (*index < 0) return vhLog("%s: no stat named %s (accuracy_spread, recoil_accuracy_max, recoil_error_time, recoil_recovery_rate)", what, name ? name : "(null)"), nullptr;
    bool faulted = false;
    uint8_t* stats = statsOf(weapon, &faulted);
    if (!stats) return vhLog("%s: %s", what, faulted ? "reading the weapon's definition faulted" : "the game has no weapon with that hash"), nullptr;
    return stats + g_stats[*index].offset;
}

}  // namespace

// On reload: every number this ViceHook changed goes back.
void weaponStatsDrop() {
    std::lock_guard<std::mutex> lock(g_lock);
    if (g_original.empty() || !g_ok) return g_original.clear();
    for (const auto& [key, orig] : g_original) {
        bool faulted = false;
        if (uint8_t* stats = statsOf(key.first, &faulted)) writeF(stats + g_stats[key.second].offset, orig);
    }
    g_original.clear();
}

VH_API BOOL weaponStatGet(uint32_t weapon, const char* stat, float* value) {
    if (!value) return FALSE;
    int index = 0;
    uint8_t* at = statAt("weaponStatGet", weapon, stat, &index);
    return at && readF(at, value) ? TRUE : FALSE;
}

VH_API BOOL weaponStatSet(uint32_t weapon, const char* stat, float value) {
    if (!(value >= 0.0f && value <= kMax)) return vhLog("weaponStatSet: a stat is a number from 0 to %g, not %g", static_cast<double>(kMax), static_cast<double>(value)), FALSE;
    int index = 0;
    uint8_t* at = statAt("weaponStatSet", weapon, stat, &index);
    if (!at) return FALSE;
    float now = 0;
    if (!readF(at, &now)) return vhLog("weaponStatSet: the number can't be read"), FALSE;
    std::lock_guard<std::mutex> lock(g_lock);
    g_original.emplace(std::make_pair(weapon, index), now);  // the game's own value, kept from the first write
    if (!writeF(at, value)) return vhLog("weaponStatSet: writing the number faulted"), FALSE;
    float back = 0;
    return readF(at, &back) && back == value ? TRUE : FALSE;
}

VH_API BOOL weaponStatClear(uint32_t weapon, const char* stat) {
    if (!onScriptThread()) return FALSE;
    std::lock_guard<std::mutex> lock(g_lock);
    if (!g_ok && !decode()) return FALSE;
    const int only = stat ? statIndex(stat) : -1;
    if (stat && only < 0) return FALSE;
    bool any = false;
    for (auto it = g_original.begin(); it != g_original.end();) {
        if ((weapon && it->first.first != weapon) || (only >= 0 && it->first.second != only)) { ++it; continue; }
        bool faulted = false;
        if (uint8_t* stats = statsOf(it->first.first, &faulted)) writeF(stats + g_stats[it->first.second].offset, it->second);
        it = g_original.erase(it), any = true;
    }
    return any ? TRUE : FALSE;
}
