// A stand-in "plates" module for tests/moduletest.cpp, never for the game: vehiclePlateSet stays in the Hold the vehicle's
// first half points at (a call in flight), vehiclePlateGet gives TESTMOD, and a thread that brings a Hold in the setup's second
// argument stays in the hook before the counter goes up. The environment variable VH_TESTMOD makes it misbehave: "no" (start
// says no), "leave" (stop leaves its hook in), "stopfaults" (stop leaves it in and faults).
#include "../src/module.h"
#include "hold.h"

#include <cstring>

#include "vh_modhash.h"
#include "vh_version.h"

namespace {
extern const ModuleInfo kInfo;
using SetupFn = uint8_t(__fastcall*)(void*, void*, void*);
SetupFn g_setup;
volatile LONG g_inside;

uint8_t __fastcall detour(void* self, void* a, void* ctx) {
    if (a) static_cast<Hold*>(a)->stay();
    InterlockedIncrement(&g_inside);
    const uint8_t r = g_setup(self, a, ctx);
    InterlockedDecrement(&g_inside);
    return r;
}

bool mode(const char* want) {
    char b[32] = "";
    GetEnvironmentVariableA("VH_TESTMOD", b, sizeof(b));
    return !strcmp(b, want);
}

BOOL get(uint64_t, uint64_t, char* out, int cap) {
    if (!out || cap < 8) return FALSE;
    memcpy(out, "TESTMOD", 8);
    return TRUE;
}
BOOL set(uint64_t a, uint64_t, const char*, BOOL) {
    reinterpret_cast<Hold*>(a)->stay();
    return TRUE;
}

BOOL start(const ModuleHost* host) {
    if (mode("no")) return FALSE;
    uint8_t* f = host->pattern("plate_setup");
    if ((mode("leave") || mode("stopfaults")) &&
        (!f || !host->hook(&kInfo, f, reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_setup), &g_inside)))
        return FALSE;
    return TRUE;
}
void stop() {
    if (!mode("stopfaults")) return;
    int* volatile nowhere = nullptr;
    *nowhere = 1;
}

const PlateTable kTable = {get, set};
const ModuleInfo kInfo = {sizeof(ModuleInfo), VH_VERSION_MAJOR << 16 | VH_VERSION_MINOR << 8 | VH_VERSION_PATCH,
                          VH_MODULE_HASH, "plates", "test module", start, stop, &kTable};
}  // namespace

extern "C" __declspec(dllexport) const ModuleInfo* ViceModule() { return &kInfo; }
