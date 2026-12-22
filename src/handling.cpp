// W21: one vehicle's handling values, not its model's (docs/PLUGINS.md). A vehicle's handling component points at its
// model's handling data, which every vehicle of the model shares (vehiclehandling.zmt's block _0x6FDD2F18, 0xF8
// bytes; seen in game 2026-12-19, w21dbg-12bfb10 and w21dbg-a28bbb6). A value set on one vehicle gives that vehicle a
// copy of the data to point at, so the others keep the model's. A reload points every vehicle back at the model's.
//
// Nothing is a fixed address: GET_VEHICLE_ESTIMATED_MAX_SPEED's handler (_0x6EAD60F401AD0CBB) reads the vehicle's
// handling the same way, so its code gives the functions and offsets (build 1.0.2.1: body +0x4AABD90; entity ->
// object +0xD35050; object+0x9C the component id; has it +0x42E6B0; the component +0x5056860; component+0x18 the
// handling data; component+0x8C a multiplier on the data's +0x9C, the top speed). A build where they changed says
// "unavailable".
//
// The mass (VH_HANDLING_MASS) isn't in that data: it sits in the car's own physics, component+0x8 -> +0x38 -> +0x22C,
// with its inverse 0x10 further (seen in game 2026-12-19: w21dbg-a28bbb6 found 1565 there for a banshee; w21dbg-cf2be39
// and w21dbg-f1765dc showed that a mass written there changes how the car is pushed and pulls away, and that the game
// puts its own back about 3.5 s into a drive). Those offsets aren't read out of code, so a write needs mass and inverse
// to match first (their product 1), else the mass is "unavailable" for that car. A set mass is written again each frame.
// The speed cap (VH_HANDLING_SPEED_CAP) is in the same physics, +0x244: 150 m/s on every car read so far; held at 8 on
// one banshee it drove at 8.00 m/s at most against the other's 14.8 (w21dbg-67fe8e4). It's read only where the mass
// reads right, and it's held each frame the same way. So is the turn cap (VH_HANDLING_TURN_CAP), +0x248: 2 pi rad/s
// on a banshee; at 0.5 the player at 12 m/s with the stick full left turned it 26 and 30 degrees in 1 s, the other
// 82 and 75 (w21dbg-e90a0c3).
//
// The gear ratios (VH_HANDLING_GEAR_RATIO(n)) are each car's own already: component+0x38 points at them, reverse first,
// and +0x40 holds their count (seen in game 2026-12-20: w21dbg-c7fea6b found -3.06 2.36 1.44 1.1 0.86 0.69 0.58 and 7 on a
// banshee, w21dbg-60cb860 that two banshees have them at different addresses, that the game leaves a written ratio
// alone, and that a car with its forward ratios at 0.6 times gains speed far slower). So they're written in place, the
// car's own ratios kept to put back on reset. Those offsets aren't read out of code either, so the ratios are used only
// where they look right: a count of 2 to 16, reverse below 0, first gear above it.
//
// The tyre grip (VH_HANDLING_GRIP) is each wheel's own, and a car's wheels are its own. They're found the way
// IS_VEHICLE_TYRE_BURST finds them (its handler _0x0522993D57192214 gives its body; the body calls the wheel component
// function with the entity's +0x9C id, then the function that gives a wheel by tag, the tags from 0x1E on). A wheel's
// +0xB08 is its grip, 1 on each of a banshee's four (seen in game 2026-12-20: w21dbg-c79d30a, wheelgrip runs: at half
// the car slid at 17.6 m/s where a stock one slid at 3.1, and took 7.6 m to stop against 4.9). That offset isn't read
// out of code, so a wheel counts only when its grip reads above 0 and below 10. A set grip is written again each frame.
//
// The brake force, the traction bias and the low-speed traction loss (VH_HANDLING_BRAKE_FORCE, VH_HANDLING_TRACTION_BIAS,
// VH_HANDLING_LOW_SPEED_TRACTION_LOSS) are each car's own already. A car has a store of its own copies of its model's
// handling records, made when the car is made (vehicleStoreOf: the component the typed getter P_VEH_STORE gives; its +0x08
// points back at the car), and one of them is the chassis record (vehiclehandling.zmt's _0xEDF48412). It's picked by its
// kind: a record's vtable slot 1 loads its parser descriptor (mov rax, [rip+..]; ret), and the chassis descriptor is the
// one the game's own chassis clone loads (P_CHASSIS_DESC; its +0x68, the kind, is checked once). The values sit at +0xB4
// and +0x100, and the low-speed traction loss at +0x108 (0.45, 0.5 and 0.7 on a banshee; seen in game 2026-12-21,
// w21r3-85de56b: at a tenth of the brake force a banshee took 10.3 m to stop from 13 m/s where a stock one took 5.6, at
// a traction bias of 0.95 it pulled away 4.9 m in 4 s where a stock one did 28.2, and at 3 times the low-speed traction loss
// it was at 3.6 m/s 1 s into a full-throttle start where a stock one was at 8.0). Those offsets aren't read out of code,
// so the record counts only when all three read in range. They're written in place, the car's own kept to put back on reset.
// The steering lock (VH_HANDLING_STEERING_LOCK, +0x8, with its inverse at +0xC, which the record keeps beside it), the
// handbrake force (+0xCC) and the wheel mass (+0x188) are in the same record (0.735 rad, 0.5 and 19 kg on a banshee; seen in
// game 2026-12-21, w29a-951831f: at half the lock a banshee turned 55 degrees in 1 s where a stock one turned 79, at a tenth
// of the handbrake force it went 33 m without stopping where a stock one stopped in 14.5, and with 10 times the wheel mass
// it was at 5.8 m/s 1 s into a pull where a stock one was at 8.2). The brake bias (+0xB8, 0.58 on a banshee) is read live
// by each wheel through the store at the wheel's +0x1168, which is the car's own (front +0xB8, rear 1 less it; rpf-improve,
// static; seen in game 2026-12-21, w29b-f39ac69: at 0.1 a banshee braking from 13 m/s took 7.6 and 7.7 m where it took
// 5.8 and 4.9 stock, and 6.6 at 0.9).
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace {
constexpr uint64_t kMaxSpeed = 0x6EAD60F401AD0CBBull;
constexpr size_t kSize = 0xF8;  // one model's handling data

// The fields of the data, as vehiclehandling.zmt names them (by hash, the file's only names) and where each sits:
// the file's own order, 4 bytes each, the floats from +0x14 to +0xA8 (build 1.0.2.1).
struct Field {
    uint32_t hash;
    uint8_t at;
};
constexpr Field kFields[] = {
    {0x6F4437AB, 0x14}, {0x50FEE6C4, 0x18}, {0x91EB9D8B, 0x1C}, {0x837AB9C8, 0x20}, {0xCDB4D0B9, 0x24}, {0x0D90486E, 0x28},
    {0x90B105F5, 0x2C}, {0xDA10417C, 0x30}, {0x3E403B3C, 0x34}, {0x33C2204F, 0x38}, {0x116E4545, 0x3C}, {0x94F73490, 0x40},
    {0xA09AA589, 0x44}, {0xF4825837, 0x48}, {0xE3474432, 0x4C}, {0x630D3AB6, 0x50}, {0xCD3A36A5, 0x54}, {0x45B3E19E, 0x58},
    {0x138D6563, 0x5C}, {0x50A21068, 0x60}, {0xF3882348, 0x64}, {0xE04CCCD3, 0x68}, {0x8714A694, 0x6C}, {0x81F82D80, 0x70},
    {0x97489747, 0x74}, {0x7DA8B4B1, 0x78}, {0x5C8717D7, 0x7C}, {0xDFFF1519, 0x80}, {0x70AC2122, 0x84}, {0x2247B8D5, 0x88},
    {0x9562EE7A, 0x8C}, {0xEFAB750C, 0x90}, {0x6641AB8B, 0x94}, {0x3AEF1384, 0x98}, {0xB52D7A76, 0x9C}, {0x5C9AB192, 0xA0},
    {0x156E7A10, 0xA4}, {0x589D4EDB, 0xA8},
};

uint8_t* rel32(uint8_t* insn, int len) { return insn + len + *reinterpret_cast<int32_t*>(insn + len - 4); }
uint8_t* find(uint8_t* from, size_t n, const char* bytes, size_t len) {
    for (size_t i = 0; from && i + len <= n; i++)
        if (!memcmp(from + i, bytes, len)) return from + i;
    return nullptr;
}
#define FIND(from, n, lit) find(from, n, lit, sizeof(lit) - 1)

using LookupFn = uint8_t* (*)(const Entity*);
using HasFn = bool (*)(uint32_t);
using CompFn = uint8_t* (*)(uint32_t);
struct Code {
    uint8_t *lookup, *has, *comp;
    uint32_t objId, data;
};
Code g_c;
int g_state;  // 0 not decoded, 1 ready, -1 unavailable
std::mutex g_lock;
struct Copy {
    uint8_t* model;  // the model's data the component pointed at
    uint8_t* mine;   // the vehicle's own copy
};
std::map<uint8_t*, Copy> g_copies;  // by component
struct Held {
    Vehicle car;         // found again each frame: a car that's gone isn't read through its old component
    float value, stock;  // the value set, and the car's own
};
std::map<std::pair<uint8_t*, uint32_t>, Held> g_held;  // by component and field: physics values written again each frame

}  // namespace

// Reads the functions and offsets out of the max-speed native's handler at H. False, with WHY, when it isn't the shape.
bool handlingDecode(uint8_t* h, uint32_t* objId, uint32_t* data, uint8_t** lookup, uint8_t** has, uint8_t** comp, const char** why) {
    *why = "the max-speed native is not there";
    if (!h) return false;
    *why = "the max-speed native's handler has changed";
    uint8_t* p = FIND(h, 0x50, "\xC5\xF8\x29\x01\xE8");  // vmovaps [rcx], xmm0; call body
    if (!p) return false;
    uint8_t* body = rel32(p + 4, 5);
    *why = "the max-speed function has changed";
    p = FIND(body, 0x30, "\x48\x8D\x4C\x24\x20\xE8");  // lea rcx, [rsp+0x20]; call lookup
    if (!p) return false;
    *lookup = rel32(p + 5, 5);
    p = FIND(body, 0x50, "\x8B\xB8");  // mov edi, [rax + id]
    if (!p) return false;
    *objId = *reinterpret_cast<uint32_t*>(p + 2);
    p = FIND(body, 0x60, "\x89\xF9\xE8");  // mov ecx, edi; call has
    if (!p) return false;
    *has = rel32(p + 2, 5);
    p = FIND(p + 7, 0x20, "\x89\xF9\xE8");  // mov ecx, edi; call component
    if (!p) return false;
    *comp = rel32(p + 2, 5);
    p = FIND(p + 7, 0x10, "\x48\x8B\x48");  // mov rcx, [rax + data]
    if (!p) return false;
    *data = p[3];
    if (!FIND(body, 0x80, "\xC5\xFA\x59\x81\x9C\x00\x00\x00")) return *why = "the handling data's layout has changed", false;  // vmulss [rcx+0x9C]
    return true;
}

// Reads the wheel functions out of IS_VEHICLE_TYRE_BURST's handler at H. False, with WHY, when it isn't the shape.
bool wheelsDecode(uint8_t* h, uint8_t** wheelComp, uint8_t** wheelOf, const char** why) {
    *why = "the tyre-burst native is not there";
    if (!h) return false;
    *why = "the tyre-burst native's handler has changed";
    uint8_t* p = FIND(h, 0x60, "\xC5\xF8\x29\x01\xE8");  // vmovaps [rcx], xmm0; call body
    if (!p) return false;
    uint8_t* body = rel32(p + 4, 5);
    *why = "the tyre-burst function has changed";
    p = FIND(body, 0x60, "\x8B\x88\x9C\x00\x00\x00\xE8");  // mov ecx, [rax + 0x9C]; call wheel component
    if (!p) return false;
    *wheelComp = rel32(p + 6, 5);
    p = FIND(p + 11, 0x30, "\x48\x89\xC1\xE8");  // mov rcx, rax; call wheel by tag
    if (!p) return false;
    *wheelOf = rel32(p + 3, 5);
    if (memcmp(*wheelOf, "\x41\x89\xD0\x41\x8D\x40\xE2", 7)) return *why = "the wheel-by-tag function has changed", false;  // tags from 0x1E
    return true;
}

namespace {
bool ready() {
    if (!g_state) {
        const char* why = "";
        if (!layoutsKnown())
            why = "nobody has checked this game build's memory layout", g_state = -1;
        else
            g_state = handlingDecode(static_cast<uint8_t*>(nativeHandler(kMaxSpeed)), &g_c.objId, &g_c.data, &g_c.lookup, &g_c.has, &g_c.comp, &why)
                          ? 1 : -1;
        if (g_state < 0) vhLog("vehicle handling: unavailable: %s", why);
    }
    return g_state > 0;
}
bool (*g_aliveForTest)(uint64_t, uint64_t);  // selftest: stands in for DOES_ENTITY_EXIST
bool carExists(Vehicle v) {
    if (g_aliveForTest) return g_aliveForTest(v.a, v.b);
    nativeInit(0xD1F0E9882BD42914ull);  // DOES_ENTITY_EXIST
    nativePush64(v.a), nativePush64(v.b);
    return (nativeCall()[0] & 0xFF) != 0;
}
uint8_t* componentOf(Vehicle v) {
    uint8_t* obj = reinterpret_cast<LookupFn>(g_c.lookup)(&v);
    if (!obj) return nullptr;
    const uint32_t id = *reinterpret_cast<uint32_t*>(obj + g_c.objId);
    return reinterpret_cast<HasFn>(g_c.has)(id) ? reinterpret_cast<CompFn>(g_c.comp)(id) : nullptr;
}
int offsetOf(uint32_t field) {
    for (const Field& f : kFields)
        if (f.hash == field) return f.at;
    return -1;
}
uint8_t** dataOf(uint8_t* comp) { return reinterpret_cast<uint8_t**>(comp + g_c.data); }
using WheelCompFn = uint8_t* (*)(uint32_t);
using WheelOfFn = uint8_t* (*)(uint8_t*, uint32_t);
constexpr uint64_t kTyreBurst = 0x0522993D57192214ull;
constexpr uint32_t kGripAt = 0xB08, kMaxWheels = 8;
uint8_t *g_wheelComp, *g_wheelOf;
int g_wheelState;  // 0 not decoded, 1 ready, -1 unavailable
bool wheelsReady() {
    if (!g_wheelState) {
        const char* why = "";
        g_wheelState = wheelsDecode(static_cast<uint8_t*>(nativeHandler(kTyreBurst)), &g_wheelComp, &g_wheelOf, &why) ? 1 : -1;
        if (g_wheelState < 0) vhLog("vehicle handling: the grip is unavailable: %s", why);
    }
    return g_wheelState > 0;
}
bool gripOk(float v) { return std::isfinite(v) && v > 0.f && v < 10.f; }
// The car's wheels (up to 8, each once), or 0 when there are none or one's grip doesn't read right
int wheelsOf(Vehicle v, float* out[kMaxWheels]) {
    uint8_t* obj = reinterpret_cast<LookupFn>(g_c.lookup)(&v);
    uint8_t* w = obj ? reinterpret_cast<WheelCompFn>(g_wheelComp)(*reinterpret_cast<uint32_t*>(obj + g_c.objId)) : nullptr;
    if (!w) return 0;
    int n = 0;
    for (uint32_t tag = 0x1E; tag < 0x1E + kMaxWheels; tag++) {
        uint8_t* wheel = reinterpret_cast<WheelOfFn>(g_wheelOf)(w, tag);
        if (!wheel) continue;
        float* g = reinterpret_cast<float*>(wheel + kGripAt);
        if (std::find(out, out + n, g) != out + n) continue;
        if (!gripOk(*g)) return 0;
        out[n++] = g;
    }
    return n;
}
struct Grip {
    Vehicle car;
    float value;
    int count;
    float* at[kMaxWheels];
    float stock[kMaxWheels];
};
std::map<uint8_t*, Grip> g_grips;  // by handling component: cars with a grip set, written again each frame
bool isPhysics(uint32_t field) { return field == VH_HANDLING_MASS || field == VH_HANDLING_SPEED_CAP || field == VH_HANDLING_TURN_CAP; }
// A value in the car's physics (the mass, the speed cap, the turn cap), or null when the pointers, the mass and its inverse, or the
// value don't look right. PAIR: the mass and its inverse must match. Asked once, before the first write; a held value
// is written again without it, as the game can put back its own mass without its inverse in between (seen in game
// 2026-12-20, w21-ab9cc82: the hold was dropped and the car went back to 1564.6 kg).
float* physicsOf(uint8_t* comp, uint32_t field, bool pair = true) {
    uint8_t* a = comp ? *reinterpret_cast<uint8_t**>(comp + 0x8) : nullptr;
    uint8_t* b = a ? *reinterpret_cast<uint8_t**>(a + 0x38) : nullptr;
    float* m = b ? reinterpret_cast<float*>(b + 0x22C) : nullptr;
    if (!m || !(m[0] > 1.f && m[0] < 1e6f) || !(m[4] > 0.f && m[4] < 1.f) || (pair && fabsf(m[0] * m[4] - 1.f) >= 0.01f)) return nullptr;
    if (field == VH_HANDLING_MASS) return m;
    float* cap = reinterpret_cast<float*>(b + (field == VH_HANDLING_TURN_CAP ? 0x248 : 0x244));
    return *cap > 0.f && *cap < 1e4f ? cap : nullptr;
}
bool physicsOk(uint32_t field, float v) { return field == VH_HANDLING_MASS ? v > 1.f && v < 1e6f : v > 0.f && v < 1e4f; }
constexpr uint32_t kMaxGears = 16;
bool isGear(uint32_t field) { return field == VH_HANDLING_GEAR_COUNT || field - VH_HANDLING_GEAR_RATIO(0) < kMaxGears; }
// The car's own gear ratios and their count, or null when they don't look right.
float* gearsOf(uint8_t* comp, uint32_t* count) {
    float* g = comp ? *reinterpret_cast<float**>(comp + 0x38) : nullptr;
    const uint32_t n = comp ? *reinterpret_cast<uint32_t*>(comp + 0x40) : 0;
    if (!g || n < 2 || n > kMaxGears || !(g[0] < 0.f && g[0] > -100.f) || !(g[1] > 0.f && g[1] < 100.f)) return nullptr;
    return *count = n, g;
}
struct Gears {
    Vehicle car;   // a car that's gone is dropped, and its old array never written
    float* at;     // the ratios, as they were found
    uint32_t count;
    float stock[kMaxGears];
};
std::map<uint8_t*, Gears> g_gears;  // by component: cars with a ratio set
// The game sets a car's mass through its physics archetype's setter (build 1.0.2.1: game+0x53808B0, vmovss
// [rcx+0x4C], xmm1, then 1/mass at +0x5C), and with a driver in it does so every frame, after scripts and before the
// physics (seen 2026-12-20: a guard-page trace, w21 research gptrace; massdbg4 read the set mass back 0 of 52 frames).
// So the setter is hooked once a plugin sets a mass, and for a held car's archetype (the mass's address less 0x4C) the
// held mass goes in instead. The table is read on the game's threads: atomics only, the mass written before the address.
constexpr int kArchMax = 32;
std::atomic<uint8_t*> g_arch[kArchMax];
std::atomic<float> g_archMass[kArchMax];
int g_archUsed;  // script thread: how many slots were published last
using InverseFn = void (*)(uint8_t*);
InverseFn g_inverse;  // the setter's own tail: 1/mass from +0x4C to +0x5C
int g_hookState;      // 0 not tried, 1 hooked, -1 unavailable
float massFor(uint8_t* arch, float mass) {
    for (int i = 0; i < kArchMax; i++)
        if (g_arch[i].load(std::memory_order_acquire) == arch) return g_archMass[i].load(std::memory_order_relaxed);
    return mass;
}
// Does what the setter does (the mass to +0x4C, then its tail, the inverse), with the held mass for a held car.
void hkSetMass(uint8_t* arch, float mass) {
    *reinterpret_cast<float*>(arch + 0x4C) = massFor(arch, mass);
    g_inverse(arch);
}
void publishArch(const std::vector<std::pair<uint8_t*, float>>& held) {
    const int n = static_cast<int>(std::min<size_t>(held.size(), kArchMax));
    for (int i = 0; i < n; i++) {
        g_arch[i].store(nullptr, std::memory_order_release);
        g_archMass[i].store(held[i].second, std::memory_order_relaxed);
        g_arch[i].store(held[i].first, std::memory_order_release);
    }
    for (int i = n; i < g_archUsed; i++) g_arch[i].store(nullptr, std::memory_order_release);
    g_archUsed = n;
}
// The setter, 16 bytes then its tail (build 1.0.2.1, game+0x53808B0):
//   +0x00 C5 FA 11 49 4C      vmovss [rcx+0x4C], xmm1     the store the patch replaces
//   +0x05 E9 06 00 00 00      jmp +0x10                   the tail, which the detour calls instead
//   +0x0A CC CC CC CC CC CC   padding
//   +0x10 C5 FA 10 41 4C ...  the tail: 1/[rcx+0x4C] to [rcx+0x5C], ret
// Found by +0x05 on (unique in the exe), so a setter another program has already patched is found and left alone.
constexpr uint8_t kSetterHead[5] = {0xC5, 0xFA, 0x11, 0x49, 0x4C};
uint8_t* findSetMass() {
    uint8_t* base = gameBase();
    if (!base) return nullptr;
    const auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++)
        if (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)
            if (uint8_t* p = FIND(base + sec->VirtualAddress, sec->Misc.VirtualSize,
                                  "\xE9\x06\x00\x00\x00\xCC\xCC\xCC\xCC\xCC\xCC\xC5\xFA\x10\x41\x4C"))
                return p - 5;
    return nullptr;
}
// MinHook can't take the setter (its first instruction is an AVX store, which MinHook's decoder doesn't copy: it said
// MH_ERROR_UNSUPPORTED_FUNCTION in game, w21-e5dab2e). Nor is one needed: the detour does the setter's whole work. So the
// setter's first 5 bytes (that store) become a jump to a stub within 2 GB, which jumps on to hkSetMass. The 5 bytes go
// in with one aligned 8-byte write, so a game thread sees the old instruction or the new, never half of each.
uint8_t* stubNear(uint8_t* f) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity, at = reinterpret_cast<uintptr_t>(f);
    for (uintptr_t a = (at > 0x7FF00000 ? at - 0x7FF00000 : gran) / gran * gran; a < at + 0x7FF00000;) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi))) break;
        if (mi.State == MEM_FREE)
            if (void* p = VirtualAlloc(reinterpret_cast<void*>((a + gran - 1) / gran * gran), 64, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
                return static_cast<uint8_t*>(p);
        a = reinterpret_cast<uintptr_t>(mi.BaseAddress) + std::max<SIZE_T>(mi.RegionSize, gran);
    }
    return nullptr;
}
uint8_t* g_patchedAt;  // the setter, while patched
uint8_t g_original[8];
// Why the setter at F can't be patched to jump to STUB, or null with the 8 bytes to write in NOW: F 8-byte aligned (so
// the 8 bytes sit in one cache line and one page, and one InterlockedExchange64 writes them whole), its first 5 bytes
// still the store (else another program has patched it), and STUB within a 32-bit jump.
const char* planPatch(uint8_t* f, uint8_t* stub, uint8_t now[8]) {
    const uintptr_t a = reinterpret_cast<uintptr_t>(f);
    if (a & 7 || (a & 63) > 56 || (a & 0xFFF) > 0xFF8) return "not 8-byte aligned";
    if (memcmp(f, kSetterHead, 5)) return "its first bytes aren't the game's (another program patched it?)";
    const int64_t rel = reinterpret_cast<int64_t>(stub) - static_cast<int64_t>(a + 5);
    if (rel != static_cast<int32_t>(rel)) return "the jump can't reach";
    memcpy(now, f, 8);
    now[0] = 0xE9;  // jmp stub, in the place of the store; bytes 5..7 (the old jump's first 3) as they were
    const int32_t r = static_cast<int32_t>(rel);
    memcpy(now + 1, &r, 4);
    return nullptr;
}
bool swap8(uint8_t* f, const uint8_t bytes[8]) {
    DWORD old;
    if (!VirtualProtect(f, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(f), *reinterpret_cast<const LONG64*>(bytes));
    VirtualProtect(f, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), f, 8);
    return true;
}
const char* applyPatch(uint8_t* f, uint8_t* stub) {
    uint8_t now[8];
    if (const char* why = planPatch(f, stub, now)) return why;
    static const uint8_t kAbs[6] = {0xFF, 0x25, 0, 0, 0, 0};  // jmp [rip+0], then the address
    const uint64_t to = reinterpret_cast<uint64_t>(&hkSetMass);
    DWORD old;
    VirtualProtect(stub, 14, PAGE_EXECUTE_READWRITE, &old);
    memcpy(stub, kAbs, 6), memcpy(stub + 6, &to, 8);
    VirtualProtect(stub, 14, PAGE_EXECUTE_READ, &old);
    g_inverse = reinterpret_cast<InverseFn>(f + 0x10);
    memcpy(g_original, f, 8);
    if (!swap8(f, now)) return "the setter can't be written";
    g_patchedAt = f;
    return nullptr;
}
// The setter's own bytes back, the same way (anti-cheat stand-down; tests). The stub and ViceHook.dll stay in memory.
void restorePatch() {
    if (g_patchedAt && swap8(g_patchedAt, g_original)) g_patchedAt = nullptr;
}
bool massHook() {
    if (g_hookState) return g_hookState > 0;
    uint8_t* f = findSetMass();
    const char* why = f ? nullptr : "not found";
    uint8_t* stub = why ? nullptr : stubNear(f);
    if (!why && !stub) why = "no memory within 2 GB for a jump";
    HMODULE self = nullptr;  // pinned: the detour is in ViceHook.dll, which must then never unload under the game
    if (!why && !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                    reinterpret_cast<LPCWSTR>(&hkSetMass), &self))
        why = "ViceHook.dll can't be pinned";
    if (!why) why = applyPatch(f, stub);
    g_hookState = why ? -1 : 1;
    if (!why) vhLog("vehicle handling: the game's mass setter hooked at game+0x%llX", (unsigned long long)(f - gameBase()));
    else vhLog("vehicle handling: the game's mass setter not hooked (%s): a set mass is only written each frame", why);
    return !why;
}
void writePhysics(float* p, uint32_t field, float v) {
    p[0] = v;
    if (field == VH_HANDLING_MASS) p[4] = 1.f / v;
}
struct ChassisField {
    uint32_t field, at;
};
constexpr ChassisField kChassis[] = {{VH_HANDLING_BRAKE_FORCE, 0xB4},       {VH_HANDLING_TRACTION_BIAS, 0x100}, {VH_HANDLING_LOW_SPEED_TRACTION_LOSS, 0x108},
                                     {VH_HANDLING_STEERING_LOCK, 0x8},     {VH_HANDLING_HANDBRAKE_FORCE, 0xCC}, {VH_HANDLING_WHEEL_MASS, 0x188},
                                     {VH_HANDLING_BRAKE_BIAS, 0xB8}};
constexpr int kChassisN = sizeof(kChassis) / sizeof(kChassis[0]), kLock = 3;
constexpr uint32_t kLockInverse = 0xC;
constexpr uint32_t kChassisKind = 0xEDF48412;
int chassisIndex(uint32_t field) {
    for (int i = 0; i < kChassisN; i++)
        if (kChassis[i].field == field) return i;
    return -1;
}
bool chassisOk(int i, float v) {
    if (!std::isfinite(v)) return false;
    if (i == 1 || i == 6) return v >= 0.f && v <= 1.f;  // the traction and brake biases are splits, front to back
    if (i == kLock) return v > 0.f && v < 1.571f;  // radians, under a quarter turn
    if (i == 5) return v > 0.f && v < 1000.f;      // kg
    return v > 0.f && v < 10.f;
}
uint8_t* g_chassisDesc;
int g_chassisState;  // 0 not tried, 1 ready, -1 unavailable
uint32_t descKind(uint8_t* global, uint8_t** desc) {
    __try {
        *desc = *reinterpret_cast<uint8_t**>(global);
        return *desc ? *reinterpret_cast<uint32_t*>(*desc + 0x68) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool chassisReady() {
    if (!g_chassisState) {
        const std::string off = patternNeed({P_VEH_STORE, P_CHASSIS_DESC});
        uint32_t kind = 0;
        if (off.empty()) kind = descKind(pattern(P_CHASSIS_DESC).at, &g_chassisDesc);
        g_chassisState = off.empty() && kind == kChassisKind ? 1 : -1;
        if (g_chassisState < 0) vhLog("vehicle handling: the chassis fields are unavailable: %s", off.empty() ? "the chassis kind isn't 0xEDF48412" : off.c_str());
    }
    return g_chassisState > 0;
}
// The chassis record in the store at STORE, when the store is OBJ's and the record's three values read in range
uint8_t* chassisIn(uint8_t* store, uint8_t* obj) {
    __try {
        if ((*reinterpret_cast<uint64_t*>(store - 8) & ~0xFull) != (reinterpret_cast<uint64_t>(obj) & ~0xFull)) return nullptr;
        const int32_t n = *reinterpret_cast<int32_t*>(store + 0x14);
        uint8_t** recs = *reinterpret_cast<uint8_t***>(store + 0x18);
        for (int32_t i = 0; recs && i < n && i < 64; i++) {
            uint8_t* r = recs[i];
            if (!r) continue;
            const uint8_t* f = (*reinterpret_cast<uint8_t***>(r))[1];
            if (f[0] != 0x48 || f[1] != 0x8B || f[2] != 0x05 || f[7] != 0xC3) continue;  // mov rax, [rip+..]; ret
            if (*reinterpret_cast<uint8_t* const*>(f + 7 + *reinterpret_cast<const int32_t*>(f + 3)) != g_chassisDesc) continue;
            for (int k = 0; k < kChassisN; k++)
                if (!chassisOk(k, *reinterpret_cast<float*>(r + kChassis[k].at))) return nullptr;
            const float* lock = reinterpret_cast<float*>(r + kChassis[kLock].at);
            if (fabsf(lock[0] * *reinterpret_cast<float*>(r + kLockInverse) - 1.f) >= 0.01f) return nullptr;  // the lock and its inverse
            return r;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return nullptr;
}
uint8_t* chassisOf(Vehicle v) {
    uint8_t* obj = reinterpret_cast<LookupFn>(g_c.lookup)(&v);
    uint8_t* store = obj ? vehicleStoreOf(v) : nullptr;
    return store ? chassisIn(store, obj) : nullptr;
}
struct Chassis {
    Vehicle car;  // a car that's gone is dropped, and its old record never written
    float stock[kChassisN];
};
std::map<uint8_t*, Chassis> g_chassis;  // by record: cars with a chassis value set
}  // namespace

VH_API BOOL vehicleHandlingGet(Vehicle vehicle, uint32_t field, float* out) {
    if (const int c = chassisIndex(field); c >= 0) {
        if (!out || !onScriptThread() || !ready() || !chassisReady()) return FALSE;
        const uint8_t* r = chassisOf(vehicle);
        return r ? (memcpy(out, r + kChassis[c].at, 4), TRUE) : FALSE;
    }
    if (field == VH_HANDLING_GRIP) {
        if (!out || !onScriptThread() || !ready() || !wheelsReady()) return FALSE;
        float* w[kMaxWheels];
        return wheelsOf(vehicle, w) ? (*out = *w[0], TRUE) : FALSE;
    }
    if (isGear(field)) {
        if (!out || !onScriptThread() || !ready()) return FALSE;
        uint32_t n = 0;
        const float* g = gearsOf(componentOf(vehicle), &n);
        if (!g) return FALSE;
        if (field == VH_HANDLING_GEAR_COUNT) return *out = static_cast<float>(n), TRUE;
        const uint32_t i = field - VH_HANDLING_GEAR_RATIO(0);
        return i < n ? (*out = g[i], TRUE) : FALSE;
    }
    if (isPhysics(field)) {
        if (!out || !onScriptThread() || !ready()) return FALSE;
        const float* p = physicsOf(componentOf(vehicle), field);
        return p ? (*out = p[0], TRUE) : FALSE;
    }
    const int at = offsetOf(field);
    if (!out || at < 0 || !onScriptThread() || !ready()) return FALSE;
    uint8_t* comp = componentOf(vehicle);
    uint8_t* data = comp ? *dataOf(comp) : nullptr;
    if (!data) return FALSE;
    memcpy(out, data + at, 4);
    return TRUE;
}

VH_API BOOL vehicleHandlingSet(Vehicle vehicle, uint32_t field, float value) {
    if (const int c = chassisIndex(field); c >= 0) {
        if (!chassisOk(c, value)) return vhLog("vehicleHandlingSet: %g is refused for 0x%08X", value, field), FALSE;
        if (!onScriptThread() || !ready() || !chassisReady()) return FALSE;
        uint8_t* r = chassisOf(vehicle);
        if (!r) return vhLog("vehicleHandlingSet: no vehicle with a chassis record ViceHook can read"), FALSE;
        std::lock_guard<std::mutex> lk(g_lock);
        auto it = g_chassis.find(r);
        if (it == g_chassis.end() || it->second.car != vehicle) {  // the car's own values, kept to put back
            Chassis k{vehicle, {}};
            for (int i = 0; i < kChassisN; i++) memcpy(&k.stock[i], r + kChassis[i].at, 4);
            g_chassis[r] = k;
        }
        memcpy(r + kChassis[c].at, &value, 4);
        if (c == kLock) *reinterpret_cast<float*>(r + kLockInverse) = 1.f / value;
        return TRUE;
    }
    if (field == VH_HANDLING_GRIP) {
        if (!gripOk(value)) return vhLog("vehicleHandlingSet: a grip of %g is refused", value), FALSE;
        if (!onScriptThread() || !ready() || !wheelsReady()) return FALSE;
        uint8_t* comp = componentOf(vehicle);
        float* w[kMaxWheels];
        const int n = comp ? wheelsOf(vehicle, w) : 0;
        if (!n) return vhLog("vehicleHandlingSet: no vehicle with wheels ViceHook can read"), FALSE;
        std::lock_guard<std::mutex> lk(g_lock);
        auto it = g_grips.find(comp);
        if (it == g_grips.end()) {  // the car's own grips, kept to put back
            Grip k{vehicle, value, n, {}, {}};
            for (int i = 0; i < n; i++) k.at[i] = w[i], k.stock[i] = *w[i];
            it = g_grips.emplace(comp, k).first;
        }
        it->second.value = value;
        for (int i = 0; i < n; i++) *w[i] = value;
        return TRUE;
    }
    if (isGear(field)) {
        if (field == VH_HANDLING_GEAR_COUNT) return vhLog("vehicleHandlingSet: the gear count can't be set"), FALSE;
        if (!(fabsf(value) > 0.f && fabsf(value) < 100.f)) return vhLog("vehicleHandlingSet: a gear ratio of %g is refused", value), FALSE;
        if (!onScriptThread() || !ready()) return FALSE;
        uint8_t* comp = componentOf(vehicle);
        uint32_t n = 0;
        float* g = gearsOf(comp, &n);
        const uint32_t i = field - VH_HANDLING_GEAR_RATIO(0);
        if (!g) return vhLog("vehicleHandlingSet: no vehicle with gear ratios ViceHook can read"), FALSE;
        if (i >= n) return vhLog("vehicleHandlingSet: gear %u, but the car has %u", i, n), FALSE;
        std::lock_guard<std::mutex> lk(g_lock);
        auto it = g_gears.find(comp);
        if (it == g_gears.end() || it->second.at != g) {  // the car's own ratios, kept to put back
            Gears k{vehicle, g, n, {}};
            memcpy(k.stock, g, n * sizeof(float));
            g_gears[comp] = k;
        }
        g[i] = value;
        return TRUE;
    }
    if (isPhysics(field)) {
        const char* what = field == VH_HANDLING_MASS ? "a mass" : field == VH_HANDLING_SPEED_CAP ? "a speed cap" : "a turn cap";
        if (!physicsOk(field, value)) return vhLog("vehicleHandlingSet: %s of %g is refused", what, value), FALSE;
        if (!onScriptThread() || !ready()) return FALSE;
        uint8_t* comp = componentOf(vehicle);
        float* p = physicsOf(comp, field);
        if (!p) return vhLog("vehicleHandlingSet: no vehicle with %s ViceHook can read", what), FALSE;
        std::lock_guard<std::mutex> g(g_lock);
        auto it = g_held.find({comp, field});
        g_held[{comp, field}] = {vehicle, value, it == g_held.end() ? p[0] : it->second.stock};
        writePhysics(p, field, value);
        if (field == VH_HANDLING_MASS && gameBase()) massHook();
        return TRUE;
    }
    const int at = offsetOf(field);
    if (at < 0) return vhLog("vehicleHandlingSet: 0x%08X is not a handling field ViceHook knows", field), FALSE;
    if (!onScriptThread() || !ready()) return FALSE;
    uint8_t* comp = componentOf(vehicle);
    uint8_t* data = comp ? *dataOf(comp) : nullptr;
    if (!data) return vhLog("vehicleHandlingSet: no vehicle with handling"), FALSE;
    std::lock_guard<std::mutex> g(g_lock);
    auto it = g_copies.find(comp);
    if (it == g_copies.end() || it->second.mine != data) {  // a vehicle of its own: a copy of its model's data
        auto* mine = static_cast<uint8_t*>(_aligned_malloc(kSize, 16));
        if (!mine) return FALSE;
        memcpy(mine, data, kSize);
        g_copies[comp] = {data, mine};
        *dataOf(comp) = mine;
        data = mine;
    }
    memcpy(data + at, &value, 4);
    return TRUE;
}

// The vehicle back on its model's values (a null vehicle: every vehicle). A copy stays allocated: the game may still
// read it this frame.
VH_API void vehicleHandlingReset(Vehicle vehicle) {
    if (!onScriptThread() || !ready()) return;
    uint8_t* only = vehicle.valid() ? componentOf(vehicle) : nullptr;
    if (vehicle.valid() && !only) return;
    std::lock_guard<std::mutex> g(g_lock);
    for (auto it = g_chassis.begin(); it != g_chassis.end();) {
        if (vehicle.valid() && it->second.car != vehicle) { ++it; continue; }
        if (chassisOf(it->second.car) == it->first)  // the car still there, with the same record
            for (int i = 0; i < kChassisN; i++) memcpy(it->first + kChassis[i].at, &it->second.stock[i], 4),
                *reinterpret_cast<float*>(it->first + kLockInverse) = 1.f / it->second.stock[kLock];
        it = g_chassis.erase(it);
    }
    for (auto it = g_held.begin(); it != g_held.end();) {
        if (only && it->first.first != only) { ++it; continue; }
        if (componentOf(it->second.car) == it->first.first)  // the car still there
            if (float* p = physicsOf(it->first.first, it->first.second, false)) writePhysics(p, it->first.second, it->second.stock);
        it = g_held.erase(it);
    }
    for (auto it = g_grips.begin(); it != g_grips.end();) {
        if (only && it->first != only) { ++it; continue; }
        float* w[kMaxWheels];
        const int n = componentOf(it->second.car) == it->first ? wheelsOf(it->second.car, w) : 0;
        for (int i = 0; i < n; i++)  // only the wheels it had, at the places they were
            for (int k = 0; k < it->second.count; k++)
                if (w[i] == it->second.at[k]) *w[i] = it->second.stock[k];
        it = g_grips.erase(it);
    }
    for (auto it = g_gears.begin(); it != g_gears.end();) {
        if (only && it->first != only) { ++it; continue; }
        uint32_t n = 0;
        if (componentOf(it->second.car) == it->first && gearsOf(it->first, &n) == it->second.at && n == it->second.count)
            memcpy(it->second.at, it->second.stock, n * sizeof(float));
        it = g_gears.erase(it);
    }
    for (auto it = g_copies.begin(); it != g_copies.end();) {
        if (only && it->first != only) { ++it; continue; }
        // only when the component still points at our copy: a vehicle gone and its component reused is left alone
        if (*dataOf(it->first) == it->second.mine) *dataOf(it->first) = it->second.model;
        it = g_copies.erase(it);
    }
}

// W25: a car traffic treats as if its siren were on. SET_VEHICLE_ACT_AS_IF_HAS_SIREN_ON (0x313396396BBC68B5) sets bit 0
// of the car's main component +0x10 and puts its id in the game's siren list, where a real siren goes; ambient cars
// close ahead of a car in that list run the game's give-way check for it (docs/research in the roadmap, w25 runs). The
// cars it's on are kept here, script thread only, so a reload turns it off for them.
namespace {
std::vector<Vehicle> g_sirens;
void actAsSiren(Vehicle v, bool on) {
    nativeInit(0x313396396BBC68B5ull);
    nativePush64(v.a), nativePush64(v.b), nativePush64(on ? 1 : 0);
    nativeCall();
}
}  // namespace

VH_API BOOL vehicleSirenTraffic(Vehicle vehicle, BOOL on) {
    if (!onScriptThread() || !vehicle.valid() || !vehiclePointer(vehicle.a, vehicle.b)) return FALSE;
    actAsSiren(vehicle, on != FALSE);
    const auto it = std::find(g_sirens.begin(), g_sirens.end(), vehicle);
    if (on && it == g_sirens.end()) g_sirens.push_back(vehicle);
    if (!on && it != g_sirens.end()) g_sirens.erase(it);
    return TRUE;
}

void handlingDrop() {
    vehicleHandlingReset(Vehicle{});
    for (const Vehicle& v : g_sirens)
        if (vehiclePointer(v.a, v.b)) actAsSiren(v, false);
    g_sirens.clear();
}
void handlingStandDown() { restorePatch(); }  // with every other hook off

// selftest: the patch on a copy of the setter's bytes at F, jumping to STUB; then the bytes back
const char* handlingPatchForTest(uint8_t* f, uint8_t* stub) { return applyPatch(f, stub); }
void handlingUnpatchForTest() { restorePatch(); }

// selftest: the chassis record picked out of the store at STORE for the object OBJ, with DESC the chassis descriptor
uint8_t* handlingChassisForTest(uint8_t* store, uint8_t* obj, uint8_t* desc) {
    g_chassisDesc = desc;
    return chassisIn(store, obj);
}

void handlingFakeForTest(uint8_t* lookup, uint8_t* has, uint8_t* comp, uint32_t objId, uint32_t data, bool (*alive)(uint64_t, uint64_t)) {
    g_c.lookup = lookup, g_c.has = has, g_c.comp = comp, g_c.objId = objId, g_c.data = data;
    g_state = lookup ? 1 : 0, g_aliveForTest = alive;
    std::lock_guard<std::mutex> g(g_lock);
    g_held.clear();
    g_gears.clear();
    g_grips.clear();
    g_chassis.clear();
}  // a reload: every vehicle back on its model's

// Each frame on the game's thread: a set mass or speed cap written again where the game put its own back. A car that's
// gone (its handle no longer leads to the same component, or the value no longer reads) is dropped.
void handlingTick() {
    std::lock_guard<std::mutex> g(g_lock);
    for (auto it = g_chassis.begin(); it != g_chassis.end();)  // a car gone: its record is let go, never written again
        it = carExists(it->second.car) ? std::next(it) : g_chassis.erase(it);
    for (auto it = g_gears.begin(); it != g_gears.end();)  // a car gone: its ratios are let go, never written again
        it = carExists(it->second.car) && componentOf(it->second.car) == it->first ? std::next(it) : g_gears.erase(it);
    for (auto it = g_grips.begin(); it != g_grips.end();) {  // a set grip written again; a car gone is let go
        float* w[kMaxWheels];
        const int n = carExists(it->second.car) && componentOf(it->second.car) == it->first ? wheelsOf(it->second.car, w) : 0;
        if (!n) {
            vhLog("vehicle handling: a held grip let go: the car is gone, has another component or no wheels that read right");
            it = g_grips.erase(it);
            continue;
        }
        for (int i = 0; i < n; i++)
            if (*w[i] != it->second.value) *w[i] = it->second.value;
        ++it;
    }
    if (g_held.empty()) {
        if (g_archUsed) publishArch({});
        return;
    }
    std::vector<std::pair<uint8_t*, float>> masses;
    for (auto it = g_held.begin(); it != g_held.end();) {
        // the car must still exist and its handle lead to the same component before anything is read through it; the
        // physics pointer is read again from the component each frame, never kept
        const bool same = carExists(it->second.car) && componentOf(it->second.car) == it->first.first;
        float* p = same ? physicsOf(it->first.first, it->first.second, false) : nullptr;
        if (!p) {
            vhLog("vehicle handling: a held value (field 0x%08X) let go: %s", it->first.second,
                  same ? "the car's physics no longer reads right" : "the car is gone or has another component");
            it = g_held.erase(it);
            continue;
        }
        if (p[0] != it->second.value) writePhysics(p, it->first.second, it->second.value);
        if (it->first.second == VH_HANDLING_MASS) masses.push_back({reinterpret_cast<uint8_t*>(p) - 0x4C, it->second.value});
        ++it;
    }
    publishArch(masses);
}

float handlingMassForTest(uint8_t* arch, float mass) { return massFor(arch, mass); }
// Read only, script thread: the car's wheel objects (up to 8, each once, as IS_VEHICLE_TYRE_BURST finds them), or 0 when
// the wheels can't be read or one doesn't look like a wheel (its grip outside 0 to 10). For ViceHook's own readers.
int handlingWheels(const Entity& vehicle, uint8_t* out[8]) {
    if (!out || !onScriptThread() || !ready() || !wheelsReady()) return 0;
    float* g[kMaxWheels];
    const int n = wheelsOf(vehicle, g);
    for (int i = 0; i < n; i++) out[i] = reinterpret_cast<uint8_t*>(g[i]) - kGripAt;
    return n;
}
void handlingWheelsFakeForTest(uint8_t* wheelComp, uint8_t* wheelOf) { g_wheelComp = wheelComp, g_wheelOf = wheelOf, g_wheelState = wheelComp ? 1 : 0; }
