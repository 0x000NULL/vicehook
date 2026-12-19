// W20: the peds the game dresses itself (pedsDressed, the ped_dressed event). Every appearance change the game asks for
// goes through one request function, f(ped, request, ...), whether a ped is made, streams in, or a script dresses it
// (seen in game 2026-12-19: w20dbg-eb7fa5d, 138 calls for 128 peds streamed in at a street in 15 s; a plugin's
// outfitApply goes through it too). It's hooked the first time pedsDressed is called; ViceHook's own outfitApply is
// left out. A ped's look saved with outfitSave and put back with outfitApply comes back piece for piece (w20dbg-24dae8d:
// the same 26 pieces before and after).
//
// The request function is read out of the apply-outfit native's handler (_0x33E80177B03DA5B6), not a fixed address:
// handler -> body (vmovaps [rcx], xmm0; call), body -> the shared apply (xor r9d, r9d; vzeroupper; call), the shared
// apply -> the request (mov rdx, rax; vzeroupper; call). Build 1.0.2.1: handler +0x3E82A30, body +0x3EB8F90, apply
// +0x19E4E60, request +0x2778520. A build where they changed says "unavailable".
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <MinHook.h>
#include <windows.h>
#include <cstring>
#include <mutex>
#include <set>
#include <vector>

namespace {
constexpr uint64_t kApplyItemToPed = 0x33E80177B03DA5B6ull;
using RequestFn = uint64_t(__fastcall*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
RequestFn g_request;
int g_state;  // 0 not tried, 1 hooked, -1 unavailable
std::mutex g_lock;
std::set<uint64_t> g_pending;          // ped objects the game asked to dress since the last tick
std::vector<Entity> g_dressed;         // those of the last tick, as handles
thread_local int g_own;                // inside ViceHook's own outfitApply

uint8_t* rel32(uint8_t* insn, int len) { return insn + len + *reinterpret_cast<int32_t*>(insn + len - 4); }
uint8_t* find(uint8_t* from, size_t n, const char* lit, size_t len) {
    for (size_t i = 0; from && i + len <= n; i++)
        if (!memcmp(from + i, lit, len)) return from + i;
    return nullptr;
}
#define FIND(from, n, lit) find(from, n, lit, sizeof(lit) - 1)

uint64_t __fastcall hkRequest(uint64_t ped, uint64_t req, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h) {
    if (ped && !g_own) {
        std::lock_guard<std::mutex> l(g_lock);
        if (g_pending.size() < 4096) g_pending.insert(ped);
    }
    return g_request(ped, req, c, d, e, f, g, h);
}

uint8_t* decode(const char** why) {
    uint8_t* h = static_cast<uint8_t*>(nativeHandler(kApplyItemToPed));
    if (!h) return *why = "the apply-outfit native is not there", nullptr;
    uint8_t* p = FIND(h, 0x80, "\xC5\xF8\x29\x01\xE8");  // vmovaps [rcx], xmm0; call body
    if (!p) return *why = "the apply-outfit native's handler has changed", nullptr;
    uint8_t* body = rel32(p + 4, 5);
    p = FIND(body, 0x100, "\x45\x31\xC9\xC5\xF8\x77\xE8");  // xor r9d, r9d; vzeroupper; call the shared apply
    if (!p) return *why = "the apply-outfit body has changed", nullptr;
    uint8_t* apply = rel32(p + 6, 5);
    p = FIND(apply, 0x80, "\x48\x89\xC2\xC5\xF8\x77\xE8");  // mov rdx, rax; vzeroupper; call the request
    if (!p) return *why = "the shared apply has changed", nullptr;
    return rel32(p + 6, 5);
}

bool ready() {
    if (g_state) return g_state > 0;
    const char* why = "";
    uint8_t* f = patternNeed({P_ENTITY_HANDLE}).empty() ? decode(&why) : (why = "the entity handle function is not found", nullptr);
    MH_STATUS s = MH_UNKNOWN;
    if (f) {
        s = MH_CreateHook(f, reinterpret_cast<void*>(&hkRequest), reinterpret_cast<void**>(&g_request));
        if (s == MH_OK) s = MH_EnableHook(f);
        if (s != MH_OK) MH_RemoveHook(f), why = MH_StatusToString(s);
    }
    g_state = f && s == MH_OK ? 1 : -1;
    vhLog(g_state > 0 ? "pedsDressed: watching the game's appearance requests" : "pedsDressed: unavailable: %s", why);
    return g_state > 0;
}

bool handleOf(uint64_t obj, Entity* out) {
    alignas(16) uint64_t h[2] = {};
    __try {
        reinterpret_cast<void (*)(uint64_t, uint64_t*, int)>(pattern(P_ENTITY_HANDLE).at)(obj, h, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    for (uint64_t c : h)
        if (c == 0 || c == ~0ull || static_cast<uint32_t>(c) == 0xFFFFFFFFu || (c >> 32) == 0xFFFFFFFFu) return false;
    out->a = h[0], out->b = h[1];
    return true;
}
}  // namespace

void pedDressOwn(bool on) { g_own += on ? 1 : -1; }

// Each frame on the game's thread: the peds asked for last frame become handles, and ped_dressed says how many.
void pedDressTick() {
    if (g_state <= 0) return;
    std::set<uint64_t> pending;
    {
        std::lock_guard<std::mutex> l(g_lock);
        pending.swap(g_pending);
    }
    std::vector<Entity> peds;
    for (uint64_t p : pending) {
        Entity e{};
        if (handleOf(p, &e)) peds.push_back(e);
    }
    {
        std::lock_guard<std::mutex> l(g_lock);
        g_dressed.swap(peds);
    }
    if (!g_dressed.empty()) {
        char json[48];
        snprintf(json, sizeof(json), "{\"count\":%zu}", g_dressed.size());
        eventEmit("ped_dressed", json);
    }
}

// The peds the game dressed itself during the last frame, into OUT (at most CAP): their count, or -1 when this build
// can't tell. The first call starts watching, so it gives 0 until the next frame.
VH_API int pedsDressed(Ped* out, int cap) {
    if (cap < 0 || (cap && !out) || !ready()) return -1;
    std::lock_guard<std::mutex> l(g_lock);
    const int n = static_cast<int>(g_dressed.size());
    for (int i = 0; i < n && i < cap; i++) out[i] = g_dressed[i];
    return n;
}
