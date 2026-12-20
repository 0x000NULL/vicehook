// W20: the peds the game dresses itself (pedsDressed, the ped_dressed event). A ped waits for its look on one of an
// asset's four waiting lists, f(asset, ped), whichever way the dressing comes: the appearance request (a script's, or
// a plugin's outfitApply) and the engine's own paths that make peds and stream them in (seen in game 2026-12-19:
// w20dbg-eb7fa5d, all four used by peds streamed in at a street; w20-ab3b1b0, a spawned ped that never went through
// the request). The four list adds are hooked the first time pedsDressed is called; ViceHook's own outfitApply is left
// out. A ped's look saved with outfitSave and put back with outfitApply comes back piece for piece (w20dbg-24dae8d:
// the same 26 pieces before and after).
//
// The request function is read out of the apply-outfit native's handler (_0x33E80177B03DA5B6), not a fixed address:
// handler -> body (vmovaps [rcx], xmm0; call), body -> the shared apply (xor r9d, r9d; vzeroupper; call), the shared
// apply -> the request (mov rdx, rax; vzeroupper; call), the request -> its list add (mov rcx, rsi; mov rdx, rdi; mov
// r8d, r15d; call), which picks one of the four lists by the flags (three jne and a jmp, each to a function that starts
// push r15; push r14; push rsi; push rdi; push rbx; sub rsp, 0x20; test rdx, rdx). Build 1.0.2.1: handler +0x3E82A30,
// body +0x3EB8F90, apply +0x19E4E60, request +0x2778520, list add +0x2778A40, the lists +0xF9ECF0, +0xF9EE00,
// +0xF9EEF0, +0xF9F000. A build where they changed says "unavailable".
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <MinHook.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace {
constexpr uint64_t kApplyItemToPed = 0x33E80177B03DA5B6ull;
using ListFn = uint64_t(__fastcall*)(uint64_t, uint64_t, uint64_t, uint64_t);
ListFn g_list[4];
int g_state;  // 0 not tried, 1 hooked, -1 unavailable
std::mutex g_lock;
std::set<uint64_t> g_pending;          // ped objects the game asked to dress since the last tick
std::vector<Entity> g_dressed;         // those of the last tick, as handles
std::map<uint64_t, ULONGLONG> g_own;  // ped objects ViceHook's outfitApply dressed, until when they're left out
// The list add of an outfitApply can come after the apply returns (w20-78ee0cf: the ped showed up again), so a ped
// ViceHook dressed is left out for a short while after, not only during the call.
constexpr ULONGLONG kOwnMs = 3000;

uint8_t* rel32(uint8_t* insn, int len) { return insn + len + *reinterpret_cast<int32_t*>(insn + len - 4); }
uint8_t* find(uint8_t* from, size_t n, const char* lit, size_t len) {
    for (size_t i = 0; from && i + len <= n; i++)
        if (!memcmp(from + i, lit, len)) return from + i;
    return nullptr;
}
#define FIND(from, n, lit) find(from, n, lit, sizeof(lit) - 1)

// a list add: (asset, ped)
template <int I>
uint64_t __fastcall hkList(uint64_t asset, uint64_t ped, uint64_t c, uint64_t d) {
    if (ped) {
        std::lock_guard<std::mutex> l(g_lock);
        auto own = g_own.find(ped);
        const bool mine = own != g_own.end() && GetTickCount64() < own->second;
        if (!mine && g_pending.size() < 4096) g_pending.insert(ped);
    }
    return g_list[I](asset, ped, c, d);
}
void* const kHooks[4] = {(void*)&hkList<0>, (void*)&hkList<1>, (void*)&hkList<2>, (void*)&hkList<3>};

bool decode(uint8_t* lists[4], const char** why) {
    uint8_t* h = static_cast<uint8_t*>(nativeHandler(kApplyItemToPed));
    if (!h) return *why = "the apply-outfit native is not there", false;
    uint8_t* p = FIND(h, 0x80, "\xC5\xF8\x29\x01\xE8");  // vmovaps [rcx], xmm0; call body
    if (!p) return *why = "the apply-outfit native's handler has changed", false;
    uint8_t* body = rel32(p + 4, 5);
    p = FIND(body, 0x100, "\x45\x31\xC9\xC5\xF8\x77\xE8");  // xor r9d, r9d; vzeroupper; call the shared apply
    if (!p) return *why = "the apply-outfit body has changed", false;
    uint8_t* apply = rel32(p + 6, 5);
    p = FIND(apply, 0x80, "\x48\x89\xC2\xC5\xF8\x77\xE8");  // mov rdx, rax; vzeroupper; call the request
    if (!p) return *why = "the shared apply has changed", false;
    uint8_t* request = rel32(p + 6, 5);
    p = FIND(request, 0x200, "\x48\x89\xF1\x48\x89\xFA\x45\x89\xF8\xE8");  // mov rcx, rsi; mov rdx, rdi; mov r8d, r15d; call
    if (!p) return *why = "the appearance request has changed", false;
    uint8_t* add = rel32(p + 9, 5);
    // three jne (0F 85 rel32) and a jmp (E9 rel32), in that order, within the list add's first 0x30 bytes
    int n = 0;
    for (uint8_t* q = add; q < add + 0x30 && n < 4; q++) {
        if (q[0] == 0x0F && q[1] == 0x85 && n < 3) lists[n++] = rel32(q, 6), q += 5;
        else if (q[0] == 0xE9 && n == 3) lists[n++] = rel32(q, 5);
    }
    static const uint8_t kStart[] = {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x85, 0xD2};
    for (int i = 0; i < 4; i++)
        if (i >= n || memcmp(lists[i], kStart, sizeof(kStart))) return *why = "the waiting-list adds have changed", false;
    return true;
}

bool ready() {
    if (g_state) return g_state > 0;
    const char* why = "";
    uint8_t* lists[4] = {};
    bool ok = patternNeed({P_ENTITY_HANDLE}).empty() ? decode(lists, &why) : (why = "the entity handle function is not found", false);
    int hooked = 0;
    for (int i = 0; ok && i < 4; i++, hooked++) {
        MH_STATUS s = MH_CreateHook(lists[i], kHooks[i], reinterpret_cast<void**>(&g_list[i]));
        if (s == MH_OK) s = MH_EnableHook(lists[i]);
        if (s != MH_OK) MH_RemoveHook(lists[i]), why = MH_StatusToString(s), ok = false;
    }
    if (!ok)  // all four or none
        for (int i = 0; i < hooked; i++) MH_DisableHook(lists[i]), MH_RemoveHook(lists[i]);
    g_state = ok ? 1 : -1;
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

// Around ViceHook's own outfitApply of PED: its dressing is left out from now until a short while after.
void pedDressOwn(uint64_t pedA, uint64_t pedB) {
    const Entity ped{pedA, pedB};
    if (!pattern(P_ENTITY_REF).at) return;
    const uint64_t obj = reinterpret_cast<uint64_t (*)(const Entity*)>(pattern(P_ENTITY_REF).at)(&ped);
    if (!obj) return;
    std::lock_guard<std::mutex> l(g_lock);
    const ULONGLONG now = GetTickCount64();
    for (auto it = g_own.begin(); it != g_own.end();) it = it->second < now ? g_own.erase(it) : std::next(it);
    g_own[obj] = now + kOwnMs;
}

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

// ---- B38: what a ped wears, piece by piece (pedWorn, pedWornRemove, pedWornRemoveCategories). A ped's look is an object of
// the game's (found from the ped's entity id by the function the metaped pattern names): a count at +0x160 and, from +0x168,
// the pieces in blocks of three, 0x28 bytes each, whose first qword points to the piece's definition (+0x50 its item, +0x54 its
// category). The removals are the game's own: one takes the pieces of some categories off a ped, one a piece by its item.
// A build whose code differs says "unavailable" in the log, as the other engine patterns do.
namespace {
constexpr uint32_t kEcsOff = 0x9C, kCountOff = 0x160, kBlocksOff = 0x168, kEntrySize = 0x28, kItemOff = 0x50, kCatOff = 0x54;
constexpr uint32_t kMaxPieces = 512;
constexpr int kMaxCategories = 64;
struct Slice {
    const uint32_t* categories;
    uint32_t count;
    uint32_t reserved;
};

// The ped's object, its entity id and its look object: 0 for each that isn't there. False when reading one faulted.
bool lookOf(Ped ped, uint64_t* obj, uint32_t* ecs, uint64_t* meta) {
    *obj = *meta = 0, *ecs = 0;
    __try {
        *obj = reinterpret_cast<uint64_t (*)(const Entity*)>(pattern(P_ENTITY_REF).at)(&ped);
        if (*obj) *ecs = *reinterpret_cast<const uint32_t*>(*obj + kEcsOff);
        if (*ecs) *meta = reinterpret_cast<uint64_t (*)(uint32_t)>(pattern(P_METAPED).at)(*ecs);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The look's pieces into OUT (at most CAP): how many it has, -1 when reading one faulted.
int readPieces(uint64_t meta, VhWornPiece* out, int cap) {
    __try {
        const uint32_t count = *reinterpret_cast<const uint32_t*>(meta + kCountOff);
        if (count > kMaxPieces) return -1;
        for (uint32_t i = 0; i < count; i++) {
            const uint64_t block = *reinterpret_cast<const uint64_t*>(meta + kBlocksOff + uint64_t(i / 3) * 8);
            const uint64_t def = *reinterpret_cast<const uint64_t*>(block + uint64_t(i % 3) * kEntrySize);
            if (static_cast<int>(i) < cap) {
                out[i].item = *reinterpret_cast<const uint32_t*>(def + kItemOff);
                out[i].category = *reinterpret_cast<const uint32_t*>(def + kCatOff);
            }
        }
        return static_cast<int>(count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// A piece's key. The record next to its definition (entry +8) can hold one, as the 12 bytes that start with the piece's item and end in
// 0xFF, in one of its first words; the game's pieces carry a 0x14-byte record of the item, its pack twice and two hashes instead (seen in
// game 2026-12-20), so the key is then made as the game makes it: its key builder (P_ITEM_KEY) on the item, the ped's gender and the piece's
// pack (the record's second word, 0 for the item's default), with every level of detail asked for (byte 10 is 0x0F), which is what the
// game's own equip does. The gender is 1 when the ped's model (the ped object's +0x20) has a value at +0x264 that is neither 0 nor
// 0xF6A70676. false when the builder has no version of the item for this body (it gives a zeroed key) or something can't be read.
constexpr uint32_t kRecordOff = 0x08, kRecordScan = 0x20, kModelOff = 0x20, kGenderOff = 0x264, kGenderOther = 0xF6A70676u;
bool pieceKey(uint64_t ped, uint64_t entry, uint32_t item, uint8_t key[12]) {
    __try {
        const uint64_t record = *reinterpret_cast<const uint64_t*>(entry + kRecordOff);
        if (record >= 0x10000) {
            for (uint32_t at = 0; at <= kRecordScan; at += 4) {
                const uint8_t* k = reinterpret_cast<const uint8_t*>(record + at);
                if (*reinterpret_cast<const uint32_t*>(k) != item || k[11] != 0xFF) continue;
                memcpy(key, k, 12);
                return true;
            }
        }
        const uint64_t model = *reinterpret_cast<const uint64_t*>(ped + kModelOff);
        if (model < 0x10000) return false;
        const uint32_t g = *reinterpret_cast<const uint32_t*>(model + kGenderOff);
        const uint32_t pack = record >= 0x10000 ? *reinterpret_cast<const uint32_t*>(record + 4) : 0;
        alignas(16) uint8_t k[16] = {};
        reinterpret_cast<void (*)(uint8_t*, uint32_t, uint32_t, uint32_t)>(pattern(P_ITEM_KEY).at)(k, item, g != 0 && g != kGenderOther ? 1u : 0u, pack);
        k[10] = 0x0F;
        if (*reinterpret_cast<const uint32_t*>(k) != item || k[11] != 0xFF) return false;
        memcpy(key, k, 12);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The look's pieces with their keys into OUT (at most CAP): how many it has, -1 when reading one faulted.
int readKeys(uint64_t meta, uint64_t ped, VhWornKey* out, int cap) {
    __try {
        const uint32_t count = *reinterpret_cast<const uint32_t*>(meta + kCountOff);
        if (count > kMaxPieces) return -1;
        for (uint32_t i = 0; i < count && static_cast<int>(i) < cap; i++) {
            const uint64_t block = *reinterpret_cast<const uint64_t*>(meta + kBlocksOff + uint64_t(i / 3) * 8);
            const uint64_t entry = block + uint64_t(i % 3) * kEntrySize;
            const uint64_t def = *reinterpret_cast<const uint64_t*>(entry);
            VhWornKey& k = out[i];
            memset(&k, 0, sizeof(k));
            k.item = *reinterpret_cast<const uint32_t*>(def + kItemOff);
            k.category = *reinterpret_cast<const uint32_t*>(def + kCatOff);
            k.hasKey = k.item && pieceKey(ped, entry, k.item, k.key) ? 1 : 0;
        }
        return static_cast<int>(count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool callRemoveItem(uint32_t ecs, uint32_t item) {
    __try {
        reinterpret_cast<void (*)(uint32_t, uint32_t, uint32_t)>(pattern(P_METAPED_REMOVE_ITEM).at)(ecs, item, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool callRemoveCategories(uint64_t obj, const Slice* slice) {
    __try {
        reinterpret_cast<void (*)(uint64_t, const Slice*, void*, uint8_t)>(pattern(P_METAPED_REMOVE).at)(obj, slice, nullptr, 0x1D);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The ped's look objects, or false with the reason in ViceHook.log. Script thread, a build with the patterns in NEED.
bool lookFor(const char* what, Ped ped, std::initializer_list<EnginePattern> need, uint64_t* obj, uint32_t* ecs, uint64_t* meta) {
    if (!onScriptThread()) return vhLog("%s: refused off the script thread", what), false;
    const std::string off = patternNeed(need);
    if (!off.empty()) return vhLog("%s: %s", what, off.c_str()), false;
    if (!ped.valid()) return vhLog("%s: no ped", what), false;
    if (!lookOf(ped, obj, ecs, meta)) return vhLog("%s: reading the ped faulted", what), false;
    if (!*obj) return vhLog("%s: that is not a ped the game knows", what), false;
    if (!*meta) return vhLog("%s: the ped has no look", what), false;
    return true;
}

// The ped's pieces now, looked up again (a removal rebuilds the look): false when it can't be read.
bool piecesNow(Ped ped, std::vector<VhWornPiece>* out) {
    uint64_t obj = 0, meta = 0;
    uint32_t ecs = 0;
    if (!lookOf(ped, &obj, &ecs, &meta) || !meta) return false;
    out->assign(kMaxPieces, VhWornPiece{});
    const int n = readPieces(meta, out->data(), kMaxPieces);
    if (n < 0) return false;
    out->resize(n);
    return true;
}
}  // namespace

VH_API int pedWorn(Ped ped, VhWornPiece* out, int cap) {
    if (cap < 0 || (cap && !out)) return -1;
    uint64_t obj = 0, meta = 0;
    uint32_t ecs = 0;
    if (!lookFor("pedWorn", ped, {P_ENTITY_REF, P_METAPED}, &obj, &ecs, &meta)) return -1;
    const int n = readPieces(meta, out, cap);
    if (n < 0) vhLog("pedWorn: the ped's look couldn't be read");
    return n;
}

VH_API int pedWornKeys(Ped ped, VhWornKey* out, int cap) {
    if (cap < 0 || (cap && !out)) return -1;
    uint64_t obj = 0, meta = 0;
    uint32_t ecs = 0;
    if (!lookFor("pedWornKeys", ped, {P_ENTITY_REF, P_METAPED, P_ITEM_KEY}, &obj, &ecs, &meta)) return -1;
    const int n = readKeys(meta, obj, out, cap);
    if (n < 0) vhLog("pedWornKeys: the ped's look couldn't be read");
    return n;
}

namespace {
// A delegate as the game copies it (32 bytes); an empty one is all zeros.
struct Delegate { const void* ctx; uint64_t invoke, copy, destroy; };
static_assert(sizeof(Delegate) == 32, "the game copies a delegate as 32 bytes");

// Whether the game has the piece's asset loaded: 1 yes, 0 no, -1 the call faulted.
int assetResident(const uint8_t* key16) {
    __try {
        return reinterpret_cast<bool (*)(const uint8_t*)>(pattern(P_ASSET_RESIDENT).at)(key16) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// Asks the game to load it: 1 it took the request, 0 not, -1 the call faulted. The position is read with an aligned load.
int assetRequest(const uint8_t* key16) {
    alignas(16) uint8_t out[16] = {};
    alignas(16) float pos[4] = {};
    alignas(16) Delegate none[2] = {};
    __try {
        reinterpret_cast<void* (*)(uint8_t*, const uint8_t*, uint32_t, const float*, const Delegate*, const Delegate*)>(pattern(P_ASSET_REQUEST).at)(
            out, key16, 0, pos, &none[0], &none[1]);
        return memcmp(out, key16, 12) == 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool wearsItem(Ped ped, uint32_t item) {
    std::vector<VhWornPiece> now;
    if (!piecesNow(ped, &now)) return false;
    for (const VhWornPiece& p : now)
        if (p.item == item) return true;
    return false;
}
}  // namespace

VH_API BOOL pedWornEquip(Ped ped, const uint8_t* key) {
    const char* what = "pedWornEquip";
    if (!key) return vhLog("%s: no key", what), FALSE;
    alignas(16) uint8_t k[16] = {};
    memcpy(k, key, 12);
    uint32_t item = 0;
    memcpy(&item, k, 4);
    if (!item || k[11] != 0xFF) return vhLog("%s: that is not a piece key (it starts with the item and ends in 0xFF)", what), FALSE;
    if (!scriptCanWait()) return vhLog("%s: refused: it waits for the game, so only a script can call it", what), FALSE;
    uint64_t obj = 0, meta = 0;
    uint32_t ecs = 0;
    if (!lookFor(what, ped, {P_ENTITY_REF, P_METAPED, P_ASSET_RESIDENT, P_ASSET_REQUEST}, &obj, &ecs, &meta)) return FALSE;
    if (wearsItem(ped, item)) return TRUE;
    int resident = assetResident(k);
    if (resident < 0) return vhLog("%s: the game's check of the asset faulted", what), FALSE;
    if (!resident) {
        const int r = assetRequest(k);
        if (r < 0) return vhLog("%s: the game's asset request faulted", what), FALSE;
        if (!r) return vhLog("%s: the game took no request for that key (a piece it has no version of for this body?)", what), FALSE;
        for (int frame = 0; frame < 360 && !resident; frame++) {  // up to 6 s at 60 frames a second
            scriptWait(0);
            resident = assetResident(k);
            if (resident < 0) return vhLog("%s: the game's check of the asset faulted", what), FALSE;
        }
        if (!resident) return vhLog("%s: the piece's asset did not load in 6 s", what), FALSE;
    }
    uint64_t lo = 0, hi = 0;
    memcpy(&lo, k, 8), memcpy(&hi, k + 8, 4);
    nativeInit(0x33E80177B03DA5B6ull);  // the game's script command that puts a loaded piece on a ped
    nativePush64(ped.a), nativePush64(ped.b), nativePush64(lo), nativePush64(hi), nativePush64(1);
    const bool took = (nativeCall()[0] & 0xFF) != 0;
    for (int frame = 0; frame < 60; frame++) {
        if (wearsItem(ped, item)) return TRUE;
        scriptWait(0);
    }
    return vhLog("%s: the game's equip command said %d and the ped does not wear 0x%08X", what, took, item), FALSE;
}

VH_API BOOL pedWornRemove(Ped ped, uint32_t item) {
    const char* what = "pedWornRemove";
    if (!scriptCanWait()) return vhLog("%s: refused: it waits for the game, so only a script can call it", what), FALSE;
    uint64_t obj = 0, meta = 0;
    uint32_t ecs = 0;
    if (!lookFor(what, ped, {P_ENTITY_REF, P_METAPED, P_METAPED_REMOVE_ITEM}, &obj, &ecs, &meta)) return FALSE;
    auto wears = [&] {
        std::vector<VhWornPiece> now;
        if (!piecesNow(ped, &now)) return -1;
        for (const VhWornPiece& p : now)
            if (p.item == item) return 1;
        return 0;
    };
    if (wears() != 1) return vhLog("%s: the ped doesn't wear 0x%08X", what, item), FALSE;
    if (!callRemoveItem(ecs, item)) return vhLog("%s: the game's removal faulted", what), FALSE;
    for (int frame = 0; frame < 60; frame++) {  // a second at most: the look is rebuilt in a frame or two
        if (wears() == 0) return TRUE;
        scriptWait(0);
    }
    return vhLog("%s: the game did not take 0x%08X off the ped", what, item), FALSE;
}

VH_API BOOL pedWornRemoveCategories(Ped ped, const uint32_t* categories, int count) {
    const char* what = "pedWornRemoveCategories";
    if (!categories || count < 1 || count > kMaxCategories) return vhLog("%s: 1 to %d categories, not %d", what, kMaxCategories, count), FALSE;
    if (!scriptCanWait()) return vhLog("%s: refused: it waits for the game, so only a script can call it", what), FALSE;
    uint64_t obj = 0, meta = 0;
    uint32_t ecs = 0;
    if (!lookFor(what, ped, {P_ENTITY_REF, P_METAPED, P_METAPED_REMOVE}, &obj, &ecs, &meta)) return FALSE;
    uint32_t cats[kMaxCategories];
    memcpy(cats, categories, sizeof(uint32_t) * count);
    auto wornIn = [&] {  // how many pieces of those categories the ped wears, -1 when it can't be read
        std::vector<VhWornPiece> now;
        if (!piecesNow(ped, &now)) return -1;
        int n = 0;
        for (const VhWornPiece& p : now)
            for (int i = 0; i < count; i++) n += p.category == cats[i];
        return n;
    };
    if (wornIn() < 1) return vhLog("%s: the ped wears nothing of those categories", what), FALSE;
    const Slice slice{cats, static_cast<uint32_t>(count), 0};
    if (!callRemoveCategories(obj, &slice)) return vhLog("%s: the game's removal faulted", what), FALSE;
    for (int frame = 0; frame < 60; frame++) {
        if (wornIn() == 0) return TRUE;
        scriptWait(0);
    }
    return vhLog("%s: the game did not take those categories off the ped", what), FALSE;
}

// ---- B38: a ped's body controls. The game shapes a ped's body with named controls (fat and muscle of each part, breasts, hips),
// each a float in a parameter store. The store is found from the ped's entity id: the id (the ped object's +0x9C) gives an entity
// (ecs_entity); the entity's component of type a (comp_type_a, six candidate slots at +0x18 + type * 6, 0x1E for none, the pointer at
// +0xA0 + slot * 8) holds an object at +8; comp_by_type of that object gives a table whose byte at +0xC0 + type b (comp_type_b)
// says which of its pointers (+0x10 + index * 8, 0xFF for none) is the store. The store's control list is at +0x20 (entries of 12
// bytes: the id, the control's type, 2 bytes, then at +0xA the slot, a u16), its count at +0x50 and the values at +0x68 (a float per
// slot). The body controls are the entries of type 0x2DEEFADD. The game's own set (param_set) writes one value. Each step was read
// in the game's code (game+0xB49660 and game+0x4DB7870, notes in the roadmap work folder); the last steps and the list are confirmed
// by part "body" in game. Build 1.0.2.1.
namespace {
constexpr uint32_t kBodyType = 0x2DEEFADD, kStoreList = 0x20, kStoreCount = 0x50, kStoreValues = 0x68, kEntrySlotAt = 0xA;
constexpr uint32_t kMaxStoreEntries = 50000;

uint64_t componentOf(uint64_t obj, uint8_t type) {
    for (int k = 0; k < 6; k++) {
        const uint8_t slot = *reinterpret_cast<const uint8_t*>(obj + 0x18 + uint64_t(type) * 6 + k);
        if (slot != 0x1E) return *reinterpret_cast<const uint64_t*>(obj + 0xA0 + uint64_t(slot) * 8);
    }
    return 0;
}

bool isPedEntity(Ped ped) {
    nativeInit(0xD225B15A307E896Eull);  // IS_ENTITY_A_PED
    nativePush64(ped.a), nativePush64(ped.b);
    return (nativeCall()[0] & 0xFF) != 0;
}

// The ped's store, 0 when it has none; false when reading one step faulted.
bool storeOf(Ped ped, uint64_t* store) {
    *store = 0;
    __try {
        const uint64_t obj = reinterpret_cast<uint64_t (*)(const Entity*)>(pattern(P_ENTITY_REF).at)(&ped);
        const uint32_t ecs = obj ? *reinterpret_cast<const uint32_t*>(obj + kEcsOff) : 0;
        const uint64_t entity = ecs ? reinterpret_cast<uint64_t (*)(uint32_t)>(pattern(P_ECS_ENTITY).at)(ecs) : 0;
        const uint64_t part = entity ? componentOf(entity, *pattern(P_COMP_TYPE_A).at) : 0;
        const uint64_t inner = part ? *reinterpret_cast<const uint64_t*>(part + 8) : 0;
        const uint64_t table = inner ? reinterpret_cast<uint64_t (*)(uint64_t)>(pattern(P_COMP_BY_TYPE).at)(inner) : 0;
        if (!table) return true;
        const uint8_t index = *reinterpret_cast<const uint8_t*>(table + 0xC0 + *pattern(P_COMP_TYPE_B).at);
        if (index != 0xFF) *store = *reinterpret_cast<const uint64_t*>(table + 0x10 + uint64_t(index) * 8);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The store's body controls into OUT (at most CAP) and how many there are; -1 when the list can't be read. A control named by
// ID (when not 0) is the one looked for: its value goes to *ONE and the count is 1 or 0.
int readControls(uint64_t store, VhBodyControl* out, int cap, uint32_t id = 0, float* one = nullptr) {
    __try {
        const uint64_t list = *reinterpret_cast<const uint64_t*>(store + kStoreList);
        const uint32_t n = *reinterpret_cast<const uint32_t*>(store + kStoreCount);
        const uint64_t values = *reinterpret_cast<const uint64_t*>(store + kStoreValues);
        if (!n) return 0;
        if (n > kMaxStoreEntries || !list || !values) return -1;
        int count = 0;
        for (uint32_t i = 0; i < n; i++) {
            const uint64_t entry = list + uint64_t(i) * 12;
            if (*reinterpret_cast<const uint32_t*>(entry + 4) != kBodyType) continue;
            const uint32_t eid = *reinterpret_cast<const uint32_t*>(entry);
            const float value = *reinterpret_cast<const float*>(values + uint64_t(*reinterpret_cast<const uint16_t*>(entry + kEntrySlotAt)) * 4);
            if (id) {
                if (eid != id) continue;
                if (one) *one = value;
                return 1;
            }
            if (count < cap) out[count] = VhBodyControl{eid, value};
            count++;
        }
        return count;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool callParamSet(uint64_t store, uint32_t id, float value) {
    __try {
        reinterpret_cast<void (*)(uint64_t, uint32_t, float)>(pattern(P_PARAM_SET).at)(store, id, value);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The ped's store, or false with the reason in ViceHook.log. Script thread, a build with the patterns in NEED.
bool bodyFor(const char* what, Ped ped, std::initializer_list<EnginePattern> need, uint64_t* store) {
    if (!onScriptThread()) return vhLog("%s: refused off the script thread", what), false;
    const std::string off = patternNeed(need);
    if (!off.empty()) return vhLog("%s: %s", what, off.c_str()), false;
    if (!ped.valid() || !isPedEntity(ped)) return vhLog("%s: that is not a ped", what), false;
    if (!storeOf(ped, store)) return vhLog("%s: reading the ped faulted", what), false;
    if (!*store) return vhLog("%s: the ped has no body controls", what), false;
    return true;
}
}  // namespace

VH_API int pedBody(Ped ped, VhBodyControl* out, int cap) {
    const char* what = "pedBody";
    if (cap < 0 || (cap && !out)) return -1;
    uint64_t store = 0;
    if (!bodyFor(what, ped, {P_ENTITY_REF, P_ECS_ENTITY, P_COMP_BY_TYPE, P_COMP_TYPE_A, P_COMP_TYPE_B}, &store)) return -1;
    const int n = readControls(store, out, cap);
    if (n < 0) vhLog("%s: the ped's control list can't be read", what);
    return n;
}

VH_API BOOL pedBodySet(Ped ped, uint32_t id, float value) {
    const char* what = "pedBodySet";
    if (!(value >= -10.0f && value <= 10.0f)) return vhLog("%s: a value is a number from -10 to 10, not %g", what, static_cast<double>(value)), FALSE;
    if (!id) return vhLog("%s: no control id", what), FALSE;
    uint64_t store = 0;
    if (!bodyFor(what, ped, {P_ENTITY_REF, P_ECS_ENTITY, P_COMP_BY_TYPE, P_COMP_TYPE_A, P_COMP_TYPE_B, P_PARAM_SET}, &store)) return FALSE;
    float before = 0;
    const int has = readControls(store, nullptr, 0, id, &before);
    if (has < 0) return vhLog("%s: the ped's control list can't be read", what), FALSE;
    if (!has) return vhLog("%s: the ped has no body control 0x%08X", what, id), FALSE;
    if (!callParamSet(store, id, value)) return vhLog("%s: the game's setter faulted", what), FALSE;
    float now = 0;
    if (readControls(store, nullptr, 0, id, &now) != 1) return vhLog("%s: the control can't be read after the set", what), FALSE;
    if (std::fabs(now - value) > 1e-4f * std::max(1.0f, std::fabs(value)))
        return vhLog("%s: the game kept %g for 0x%08X (set %g, was %g)", what, static_cast<double>(now), id, static_cast<double>(value), static_cast<double>(before)), FALSE;
    return TRUE;
}
