// Hooks for plugins (hookInstall, hookRemove; docs/PLUGINS.md): an inline detour by MinHook on any function, with the
// bytes the plugin expects there checked first. Refused while ViceHook stands down. A plugin's hooks are taken out when
// it is unloaded, before its DLL goes; the way to the original stays (gate.h).
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "gate.h"

#include <MinHook.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

namespace {
struct Hook {
    int id;
    HMODULE module;
    void* target;
};
std::mutex g_lock;
std::vector<Hook> g_hooks;
std::vector<HMODULE> g_had;  // the modules that ever had a hook, until hooksHad asks
int g_nextId = 1;

// The hook is out; the way to the original stays, for a thread that is still in the detour (gate.h)
bool removeLocked(std::vector<Hook>::iterator it) {
    bool ok = gateClose(it->target) == MH_OK;
    if (!ok) vhLog("hooks: the hook on %p could not be removed", it->target);
    g_hooks.erase(it);
    return ok;
}
}  // namespace

void hooksDrop(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_lock);
    for (auto it = g_hooks.begin(); it != g_hooks.end();) {
        if (it->module != module) { ++it; continue; }
        removeLocked(it);
        it = g_hooks.begin();
    }
}

// Whether MODULE ever had a hook, also one it took out itself. Asked once, as the module goes.
bool hooksHad(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_lock);
    auto it = std::find(g_had.begin(), g_had.end(), module);
    if (it == g_had.end()) return false;
    g_had.erase(it);
    return true;
}

VH_API int hookInstall(HMODULE module, void* target, void* detour, void** original, const void* expected, int expectedSize) {
    if (stoodDown() || !target || !detour || !original || expectedSize < 0 || expectedSize > 64 || (expectedSize && !expected))
        return 0;
    // The tick runs inside PLAYER_PED_ID, so inside a plugin's detour on it: a reload, which runs in the tick, always
    // finds that thread there, and each one would keep one more old copy of the plugin in memory. Its first bytes are the
    // game's now, so MinHook alone wouldn't refuse it.
    if (tickTarget(target)) {
        vhLog("hooks: module %p asked for a hook on PLAYER_PED_ID: refused, ViceHook's own tick runs inside it, so every plugin reload would keep an old copy in memory", module);
        return 0;
    }
    if (expectedSize) {
        uint8_t have[64];
        if (!memRead(target, have, static_cast<size_t>(expectedSize)) || memcmp(have, expected, static_cast<size_t>(expectedSize))) {
            vhLog("hooks: the bytes at %p are not the ones module %p expects: not hooked", target, module);
            return 0;
        }
    }
    std::lock_guard<std::mutex> lock(g_lock);
    for (auto& h : g_hooks)
        if (h.target == target) return 0;  // one hook per function
    if (gateOpen(target, detour, original) != MH_OK) return 0;
    g_hooks.push_back({g_nextId++, module, target});
    if (std::find(g_had.begin(), g_had.end(), module) == g_had.end()) g_had.push_back(module);
    return g_hooks.back().id;
}

VH_API BOOL hookRemove(int id) {
    std::lock_guard<std::mutex> lock(g_lock);
    auto it = std::find_if(g_hooks.begin(), g_hooks.end(), [&](const Hook& h) { return h.id == id; });
    return it != g_hooks.end() && removeLocked(it) ? TRUE : FALSE;
}
