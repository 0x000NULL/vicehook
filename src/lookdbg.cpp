// W20 research only, never for main: who calls the game's ped appearance functions (vh-reach's
// work/w20-appearance-research.md, build 1.0.2.1 RVAs). lookDbg(1) hooks them, lookDbg(2) reports the calls since the
// last report by function, caller and whether the ped was the player's, lookDbg(3) by function and caller with how
// many peds, lookDbg(0) unhooks.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <MinHook.h>
#include <intrin.h>
#include <windows.h>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <tuple>

namespace {
using Fn8 = uint64_t(__fastcall*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
constexpr uint32_t kRva[6] = {0x19E4E60, 0x2778520, 0xF9ECF0, 0xF9EE00, 0xF9EEF0, 0xF9F000};
constexpr const char* kName[6] = {"apply19e4e60", "request2778520", "listf9ecf0", "listf9ee00", "listf9eef0", "listf9f000"};
Fn8 g_orig[6];
bool g_on[6];
std::mutex g_lock;
std::map<std::tuple<int, uint32_t, uint64_t>, int> g_calls;  // (function, caller rva, ped) -> calls
uintptr_t g_base = 0;
volatile uint64_t g_player = 0, g_before = 0;

void note(int i, uint64_t ped, void* ret) {
    std::lock_guard<std::mutex> l(g_lock);
    g_calls[{i, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(ret) - g_base), ped}]++;
}
// the four list adds take (asset, ped); the other two (ped, request, ...)
template <int I>
uint64_t __fastcall hk(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, uint64_t h) {
    note(I, I >= 2 ? b : a, _ReturnAddress());
    return g_orig[I](a, b, c, d, e, f, g, h);
}
void* const kHook[6] = {(void*)&hk<0>, (void*)&hk<1>, (void*)&hk<2>, (void*)&hk<3>, (void*)&hk<4>, (void*)&hk<5>};

void refreshPlayer() {
    using RefFn = void*(__fastcall*)(const Entity*);
    if (!pattern(P_ENTITY_REF).at) return;
    nativeInit(0x6471F11FF69D8A77ull);  // PLAYER_PED_ID
    const uint64_t* r = nativeCall();
    const Entity ped{r[0], r[1]};
    const uint64_t now = reinterpret_cast<uint64_t>(reinterpret_cast<RefFn>(pattern(P_ENTITY_REF).at)(&ped));
    if (now != g_player) g_before = g_player;
    g_player = now;
}
}  // namespace

VH_API int lookDbg(int op, char* out, int cap) {
    std::string s;
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    if (op == 1) {
        refreshPlayer();
        for (int i = 0; i < 6; i++) {
            if (g_on[i]) continue;
            void* at = reinterpret_cast<void*>(g_base + kRva[i]);
            MH_STATUS st = MH_CreateHook(at, kHook[i], reinterpret_cast<void**>(&g_orig[i]));
            if (st == MH_OK) st = MH_EnableHook(at);
            g_on[i] = st == MH_OK;
            char b[80];
            snprintf(b, sizeof(b), "%s %s; ", kName[i], g_on[i] ? "hooked" : MH_StatusToString(st));
            s += b;
        }
        char b[60];
        snprintf(b, sizeof(b), "player ped %p", reinterpret_cast<void*>(g_player));
        s += b;
    } else if (op == 2) {
        std::map<std::tuple<int, uint32_t, uint64_t>, int> calls;
        {
            std::lock_guard<std::mutex> l(g_lock);
            calls.swap(g_calls);
        }
        refreshPlayer();  // first, so a ped that took the player's place counts as the player's
        std::map<std::tuple<int, uint32_t, int>, int> by;  // (function, caller, 0 other / 1 the player now / 2 the player before)
        for (auto& [k, n] : calls) {
            const uint64_t ped = std::get<2>(k);
            by[{std::get<0>(k), std::get<1>(k), ped && ped == g_player ? 1 : ped && ped == g_before ? 2 : 0}] += n;
        }
        for (auto& [k, n] : by) {
            char b[96];
            snprintf(b, sizeof(b), "%s from %X%s x%d; ", kName[std::get<0>(k)], std::get<1>(k),
                     std::get<2>(k) == 1 ? " (player)" : std::get<2>(k) == 2 ? " (player before)" : "", n);
            s += b;
        }
        char b[80];
        snprintf(b, sizeof(b), "player ped %p (before %p)", reinterpret_cast<void*>(g_player), reinterpret_cast<void*>(g_before));
        s += b;
    } else if (op == 3) {  // by function and caller: calls and how many peds
        std::map<std::tuple<int, uint32_t, uint64_t>, int> calls;
        {
            std::lock_guard<std::mutex> l(g_lock);
            calls.swap(g_calls);
        }
        std::map<std::pair<int, uint32_t>, std::pair<int, int>> by;
        for (auto& [k, n] : calls) {
            auto& v = by[{std::get<0>(k), std::get<1>(k)}];
            v.first += n, v.second++;
        }
        for (auto& [k, v] : by) {
            char b[96];
            snprintf(b, sizeof(b), "%s from %X x%d, %d peds; ", kName[k.first], k.second, v.first, v.second);
            s += b;
        }
    } else if (op == 0) {
        for (int i = 0; i < 6; i++)
            if (g_on[i]) MH_DisableHook(reinterpret_cast<void*>(g_base + kRva[i])), MH_RemoveHook(reinterpret_cast<void*>(g_base + kRva[i])), g_on[i] = false;
        s = "unhooked";
    }
    if (out && cap > 0) snprintf(out, cap, "%s", s.c_str());
    return static_cast<int>(s.size());
}
