// W25 research only, never for main: does the game's own make-way test run, and say yes, for the cars around a car in
// the siren list (vh-reach's work/w25-siren-research.md, build 1.0.2.1 RVAs). sirenDbg(1) hooks the per-car siren test
// 0x2F1690(vehicle) and the pair test 0x513B330(ambient, siren car), sirenDbg(2) reports the calls since the last report
// (calls, how many said yes, how many cars), sirenDbg(3) hands over the cars the pair test said yes for, sirenDbg(0)
// unhooks.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <MinHook.h>
#include <windows.h>
#include <cstdio>
#include <mutex>
#include <set>
#include <string>

namespace {
using Test1 = uint64_t(__fastcall*)(uint64_t);
using Test2 = uint64_t(__fastcall*)(uint64_t, uint64_t);
constexpr uint32_t kTest1 = 0x2F1690, kTest2 = 0x513B330;
Test1 g_o1;
Test2 g_o2;
bool g_on;
std::mutex g_lock;
int g_calls[2], g_yes[2];
std::set<uint64_t> g_cars[2], g_sirens, g_yesCars;  // g_yesCars: ambient cars the pair test said yes for, until op 3 takes them

uint64_t __fastcall h1(uint64_t v) {
    const uint64_t r = g_o1(v);
    std::lock_guard<std::mutex> l(g_lock);
    g_calls[0]++, g_yes[0] += (r & 0xFF) != 0, g_cars[0].insert(v);
    return r;
}
uint64_t __fastcall h2(uint64_t a, uint64_t s) {
    const uint64_t r = g_o2(a, s);
    std::lock_guard<std::mutex> l(g_lock);
    g_calls[1]++, g_yes[1] += (r & 0xFF) != 0, g_cars[1].insert(a), g_sirens.insert(s);
    if (r & 0xFF) g_yesCars.insert(a);
    return r;
}
}  // namespace

VH_API int sirenDbg(int op, char* out, int cap) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(getGameBase());
    std::string s;
    char b[200];
    if (op == 1 && !g_on) {
        MH_STATUS a = MH_CreateHook((void*)(base + kTest1), (void*)&h1, (void**)&g_o1);
        if (a == MH_OK) a = MH_EnableHook((void*)(base + kTest1));
        MH_STATUS c = MH_CreateHook((void*)(base + kTest2), (void*)&h2, (void**)&g_o2);
        if (c == MH_OK) c = MH_EnableHook((void*)(base + kTest2));
        g_on = a == MH_OK && c == MH_OK;
        snprintf(b, sizeof(b), "siren test %s, pair test %s", MH_StatusToString(a), MH_StatusToString(c));
        s = b;
    } else if (op == 2) {
        std::lock_guard<std::mutex> l(g_lock);
        snprintf(b, sizeof(b), "siren test: %d calls, %d yes, %zu cars; pair test: %d calls, %d yes, %zu ambient cars, %zu siren cars", g_calls[0], g_yes[0],
                 g_cars[0].size(), g_calls[1], g_yes[1], g_cars[1].size(), g_sirens.size());
        s = b;
        g_calls[0] = g_calls[1] = g_yes[0] = g_yes[1] = 0;
        g_cars[0].clear(), g_cars[1].clear(), g_sirens.clear();
    } else if (op == 3) {  // the yes cars as raw pointers (uint64) into OUT, CAP bytes; returns how many
        std::lock_guard<std::mutex> l(g_lock);
        int n = 0;
        for (uint64_t a : g_yesCars)
            if (out && (n + 1) * 8 <= cap) reinterpret_cast<uint64_t*>(out)[n++] = a;
        g_yesCars.clear();
        return n;
    } else if (op == 0 && g_on) {
        MH_DisableHook((void*)(base + kTest1)), MH_RemoveHook((void*)(base + kTest1));
        MH_DisableHook((void*)(base + kTest2)), MH_RemoveHook((void*)(base + kTest2));
        g_on = false;
        s = "unhooked";
    }
    if (out && cap > 0) snprintf(out, cap, "%s", s.c_str());
    return static_cast<int>(s.size());
}
