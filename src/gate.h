#pragma once
// The way into every hook a mod sets, a plugin's (hooks.cpp) or a module's (modules.cpp).
//
// MinHook leads the game's function to a gate of 16 bytes, "jmp [to]" with the address behind it, and the gate to the
// mod's detour. Taking a hook out turns the gate to the game's own code and switches MinHook's jump off, but keeps
// MinHook's entry: a thread that is still in the detour calls the original through it, and MH_RemoveHook would free
// that code under it. So a target gets one gate and one entry, and the next hook on it uses them again.
#include <windows.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <utility>

#include <MinHook.h>

#include "../sdk/inc/main.h"
#include "core.h"

struct Gate {
    uint8_t* code = nullptr;
    void* original = nullptr;  // MinHook's way to the game's own code
    uint8_t was[32] = {};      // the target's first bytes from before the hook, as many as could be read
    size_t wasSize = 0;
    bool on = false;
};
inline std::mutex g_gateLock;
inline std::map<void*, Gate> g_gates;  // by target; they stay until the game closes

inline void gateTurn(const Gate& g, void* to) { InterlockedExchangePointer(reinterpret_cast<void* volatile*>(g.code + 8), to); }

inline uint8_t* g_gateSpare;  // from a hook that was refused; under g_gateLock, as gateMake

inline uint8_t* gateMake() {
    if (g_gateSpare) return std::exchange(g_gateSpare, nullptr);
    constexpr size_t kPage = 4096;
    static uint8_t* page;
    static size_t used = kPage;
    if (used == kPage) {
        auto* p = static_cast<uint8_t*>(VirtualAlloc(nullptr, kPage, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!p) return nullptr;
        page = p, used = 0;
    }
    uint8_t* code = page + used;
    used += 16;
    const uint8_t jump[8] = {0xFF, 0x25, 0x02, 0, 0, 0, 0xCC, 0xCC};  // the address is at +8, so it is written in one go
    memcpy(code, jump, sizeof(jump));
    FlushInstructionCache(GetCurrentProcess(), code, sizeof(jump));
    return code;
}

// The target was in a DLL that is gone, and other code is there now. The game's own code never goes.
inline bool gateStale(const void* target, const Gate& g) {
    size_t size = 0;
    const auto* game = static_cast<const uint8_t*>(getGameImage(&size));
    const auto* t = static_cast<const uint8_t*>(target);
    if (game && t >= game && t < game + size) return false;
    uint8_t now[sizeof(g.was)];
    return !g.wasSize || !memRead(target, now, g.wasSize) || memcmp(now, g.was, g.wasSize) != 0;
}

// Hooks the target. MH_ERROR_ALREADY_CREATED when another mod's hook is on it.
inline MH_STATUS gateOpen(void* target, void* detour, void** original) {
    std::lock_guard<std::mutex> lock(g_gateLock);
    auto it = g_gates.find(target);
    if (it != g_gates.end()) {
        if (it->second.on) return MH_ERROR_ALREADY_CREATED;
        if (gateStale(target, it->second)) {
            MH_RemoveHook(target);  // frees the way to the original. That code went with the DLL, so no thread can still need it
            g_gates.erase(it);
            it = g_gates.end();
        }
    }
    if (it == g_gates.end()) {
        Gate g;
        for (size_t n = sizeof(g.was); n && !g.wasSize; n /= 2)
            if (memRead(target, g.was, n)) g.wasSize = n;
        g.code = gateMake();
        if (!g.code) return MH_ERROR_MEMORY_ALLOC;
        if (MH_STATUS s = MH_CreateHook(target, g.code, &g.original); s != MH_OK) {
            g_gateSpare = g.code;
            return s;
        }
        it = g_gates.emplace(target, g).first;
    }
    Gate& g = it->second;
    *original = g.original;
    gateTurn(g, detour);
    uint8_t now[sizeof(g.was)];
    const bool changed = g.wasSize && memRead(target, now, g.wasSize) && memcmp(now, g.was, g.wasSize) != 0;
    MH_STATUS s = MH_EnableHook(target);
    if (s == MH_OK && changed)  // not when it was still on: then they are MinHook's own jump
        vhLog("hooks: the first bytes of %p changed since the last hook on it, by another mod or a patch. This hook goes over them", target);
    if (s == MH_ERROR_ENABLED) s = MH_OK;  // it couldn't be taken out before
    g.on = s == MH_OK;
    if (!g.on) gateTurn(g, g.original);
    return s;
}

// Nothing goes into the detour any more. A thread that is in it can still call the original.
inline MH_STATUS gateClose(void* target) {
    std::lock_guard<std::mutex> lock(g_gateLock);
    auto it = g_gates.find(target);
    if (it == g_gates.end() || !it->second.on) return MH_ERROR_NOT_CREATED;
    gateTurn(it->second, it->second.original);
    it->second.on = false;
    return MH_DisableHook(target);
}
