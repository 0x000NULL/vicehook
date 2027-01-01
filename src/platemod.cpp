// The plates module (src/module.h): license plates (vehiclePlateGet, vehiclePlateSet in src/plate.cpp; how it was found: docs/research/plates.md).
//
// The game keeps one render object per entity in a pool (stride 0x530; P_PLATE_POOL is the pool's global). A
// vehicle's plate text is the 8 bytes at +0x508 of its object, and the engine entity that owns the object is the
// pointer at +8. The object comes from the pool when the vehicle is made, with the text zero; about a second later
// the plate setup (P_PLATE_SETUP, build 1.0.2.1 game+0x1293F30: this, a, context; the context's +0x848 is the entity)
// makes a random text ONLY when those 8 bytes are still zero, and draws what is there. So a text put in first is the
// plate. A text put in after the setup ran changes the bytes and not the plate, until bit 0 of the byte at +0x510 is set
// too: then the game takes the text again the next time it draws the car, and clears the bit. Its own native for a new
// random plate (0x627BE048D91DF1C7) sets it the same way, on the script thread and with no lock.
//
// The object of an entity is found with the game's own lookup by the id at entity+0x9C (the call at setup+0x8D), the
// same one the setup uses.
//
// Built twice from this one file: into ViceHook.dll, and as a module file (VH_MODULE_FILE). It uses only what
// src/module.h gives it, nothing of ViceHook's own.
#include "module.h"

#include <cstring>

#include "vh_modhash.h"
#include "vh_version.h"

namespace {

constexpr size_t kText = 0x508, kOwner = 8, kLen = 8, kEntityId = 0x9C, kCtxEntity = 0x848, kLookupCall = 0x8D;
constexpr size_t kAgain = 0x510, kAgainCleared = 0x22D;  // the byte with the bit, and where the setup clears it at its end
constexpr uint8_t kClearsAgain[] = {0x80, 0xA7, 0x10, 0x05, 0x00, 0x00, 0xFE};  // and byte [rdi+0x510], 0xFE
constexpr DWORD kSetupMs = 100;  // the longest a set waits for setups that run now

using SetupFn = uint8_t(__fastcall*)(void* self, void* a, void* ctx);
using RecordFn = uint8_t*(__fastcall*)(uint32_t id);

// Texts waiting for a car whose object isn't made yet or whose setup hasn't run
struct Want {
    uint64_t entity;
    char text[kLen];
};
Want g_want[16];
volatile LONG g_wants;
SRWLOCK g_lock = SRWLOCK_INIT;
SetupFn g_setup;
bool g_hooked;
ULONGLONG g_hookTried;
const ModuleHost* g_host;
uint8_t* g_setupAt;       // the game's plate setup, once hooked
bool g_again;             // the setup clears the bit where build 1.0.2.1 does: a drawn plate can be changed
volatile LONG g_inSetup;  // threads inside hkSetup

extern const ModuleInfo kInfo;

// An entity's render object, or null when it has none (the id isn't known, or the object isn't this entity's)
uint8_t* recordOf(uint8_t* entity) {
    if (!entity || !g_setupAt) return nullptr;
    __try {
        uint8_t* call = g_setupAt + kLookupCall;
        int32_t d;
        memcpy(&d, call + 1, 4);
        uint8_t* rec = reinterpret_cast<RecordFn>(call + 5 + d)(*reinterpret_cast<uint32_t*>(entity + kEntityId));
        if (!rec || (*reinterpret_cast<uint64_t*>(rec + kOwner) & ~0xFull) != (reinterpret_cast<uint64_t>(entity) & ~0xFull)) return nullptr;
        return rec;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool textOf(const uint8_t* rec, char* out) {
    __try {
        memcpy(out, rec + kText, kLen);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Writes TEXT when the object's 8 bytes are still zero: false when they aren't (the plate was set up) or can't be written
bool putIfEmpty(uint8_t* rec, const char* text) {
    __try {
        uint64_t now;
        memcpy(&now, rec + kText, 8);
        if (now) return false;
        memcpy(rec + kText, text, kLen);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Writes TEXT over a plate that is set up, and with DRAW has the game draw it again. A setup that runs now may have taken the
// old text and clears the bit at its end, so the bit waits for it; one that starts later takes the new text anyway. False
// when that setup doesn't end in time: the plate may keep the old text.
bool putAgain(uint8_t* rec, const char* text, bool draw) {
    if (!g_again) return false;
    __try {
        LONG64 t;
        memcpy(&t, text, sizeof(t));
        InterlockedExchange64(reinterpret_cast<volatile LONG64*>(rec + kText), t);
        if (!draw) return true;
        const ULONGLONG until = GetTickCount64() + kSetupMs;
        while (g_inSetup > 0) {
            if (GetTickCount64() >= until) return g_host->log("plates: a plate setup ran for over %lu ms, the new text may not show", kSetupMs), false;
            Sleep(0);
        }
        InterlockedOr8(reinterpret_cast<volatile char*>(rec + kAgain), 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uint64_t ctxEntity(void* ctx) {
    __try {
        return *reinterpret_cast<uint64_t*>(static_cast<uint8_t*>(ctx) + kCtxEntity);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool takeWantLocked(uint64_t entity, char* text) {
    for (LONG i = 0; i < g_wants; i++) {
        if (g_want[i].entity != entity) continue;
        memcpy(text, g_want[i].text, kLen);
        g_want[i] = g_want[--g_wants];
        return true;
    }
    return false;
}

void addWant(uint64_t entity, const char* text) {
    AcquireSRWLockExclusive(&g_lock);
    LONG at = g_wants;
    for (LONG i = 0; i < g_wants; i++)
        if (g_want[i].entity == entity) at = i;
    if (at == g_wants && g_wants == 16) at = 0;  // full: the oldest goes
    else if (at == g_wants) g_wants++;
    g_want[at].entity = entity;
    memcpy(g_want[at].text, text, kLen);
    ReleaseSRWLockExclusive(&g_lock);
}

void giveWanted(void* ctx) {
    if (!g_wants) return;
    const uint64_t entity = ctxEntity(ctx);
    if (!entity) return;
    uint8_t* rec = recordOf(reinterpret_cast<uint8_t*>(entity));
    if (!rec) return;
    char text[kLen];
    AcquireSRWLockExclusive(&g_lock);
    if (takeWantLocked(entity, text)) putIfEmpty(rec, text);
    ReleaseSRWLockExclusive(&g_lock);
}

uint8_t __fastcall hkSetup(void* self, void* a, void* ctx) {
    InterlockedIncrement(&g_inSetup);
    __try {
        giveWanted(ctx);
        return g_setup(self, a, ctx);
    } __finally {
        InterlockedDecrement(&g_inSetup);
    }
}

bool ready() {
    if (g_hooked) return true;
    uint8_t* f = g_host->pattern("plate_setup");
    if (!f || !g_host->pattern("vehicle_pool") || !g_host->pattern("entity_handle") || g_host->stoodDown()) return false;
    const ULONGLONG now = GetTickCount64();
    if (g_hookTried && now - g_hookTried < 5000) return false;  // MinHook may not run yet: tried again later
    g_hookTried = now;
    if (f[kLookupCall] != 0xE8) return g_host->log("plates: the plate setup's lookup call isn't where it was in build 1.0.2.1 (+0x%zX)", kLookupCall), false;
    g_setupAt = f;
    if (!g_host->hook(&kInfo, f, reinterpret_cast<void*>(&hkSetup), reinterpret_cast<void**>(&g_setup), &g_inSetup)) return false;
    uint8_t clears[sizeof(kClearsAgain)];
    g_again = g_host->memRead(f + kAgainCleared, clears, sizeof(clears)) && !memcmp(clears, kClearsAgain, sizeof(clears));
    g_hooked = true;
    g_host->log(g_again ? "plates: ready" : "plates: ready for new cars; a drawn plate can't be changed on this build");
    return true;
}

// TEXT as the 8 plate characters: upper case, A to Z, 0 to 9 and space, padded with spaces on the right; false for 0 or more than 8 characters
bool normalise(const char* text, char* out) {
    if (!text) return false;
    const size_t n = strlen(text);
    if (n == 0 || n > kLen) return false;
    memset(out, ' ', kLen);
    for (size_t i = 0; i < n; i++) {
        char c = text[i];
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) return false;
        out[i] = c;
    }
    return true;
}

uint8_t* entityOf(uint64_t a, uint64_t b) { return reinterpret_cast<uint8_t*>(g_host->vehiclePointer(a, b)); }

BOOL plateGet(uint64_t a, uint64_t b, char* out, int cap) {
    if (!out || cap < static_cast<int>(kLen) + 1) return FALSE;
    out[0] = 0;
    if (!ready()) return FALSE;
    uint8_t* rec = recordOf(entityOf(a, b));
    if (!rec || !textOf(rec, out)) return FALSE;
    out[kLen] = 0;
    for (size_t i = 0; i < kLen; i++)
        if (out[i] == 0) out[i] = ' ';
    return TRUE;
}

BOOL plateSet(uint64_t a, uint64_t b, const char* text, BOOL draw) {
    char t[kLen];
    if (!normalise(text, t) || !ready()) return FALSE;
    uint8_t* e = entityOf(a, b);
    if (!e) return FALSE;
    uint8_t* rec = recordOf(e);
    if (rec) {
        // A text still waiting for this car goes, so the setup can't put it in after this one. putAgain waits for setups that
        // run, and those take the lock, so it is called without it.
        AcquireSRWLockExclusive(&g_lock);
        char old[kLen];
        takeWantLocked(reinterpret_cast<uint64_t>(e), old);
        const bool fresh = putIfEmpty(rec, t);
        ReleaseSRWLockExclusive(&g_lock);
        return fresh || putAgain(rec, t, draw != FALSE) ? TRUE : FALSE;
    }
    addWant(reinterpret_cast<uint64_t>(e), t);  // the object isn't made yet: the setup finds the entry
    return TRUE;
}

// The same copy can be started again after its stop, when the one meant to follow it didn't start
BOOL start(const ModuleHost* host) {
    g_host = host;
    g_hooked = false;
    g_hookTried = 0;
    g_wants = 0;
    return TRUE;  // the setup is hooked at the first plate call, as before
}

void stop() {
    if (g_hooked) g_host->unhook(&kInfo, g_setupAt);
    g_hooked = false;
    g_wants = 0;
}

const PlateTable kTable = {plateGet, plateSet};

#ifndef VH_MODULE_BUILD
#define VH_MODULE_BUILD "built in"
#endif
const ModuleInfo kInfo = {sizeof(ModuleInfo), VH_VERSION_MAJOR << 16 | VH_VERSION_MINOR << 8 | VH_VERSION_PATCH,
                          VH_MODULE_HASH, "plates", VH_MODULE_BUILD, start, stop, &kTable};

}  // namespace

#ifdef VH_MODULE_FILE
extern "C" __declspec(dllexport) const ModuleInfo* ViceModule() { return &kInfo; }
#else
const ModuleInfo* platesModule() { return &kInfo; }
#endif
