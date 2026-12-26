// Ammo (pedAmmo, pedAmmoSet, docs/PLUGINS.md): the rounds a ped's weapons hold, read and written in the game's own ammo records.
//
// The ammo natives can't be trusted on 1.0.2.1 (the ones that remove ammo did nothing and one faulted: Kerosene's issue #115), so this reads the
// records the game keeps. The game makes a weapon object for each weapon a ped has out on it, from a lock-free pool whose global is found by the
// allocator's code (P_AMMO_POOL: the pool's storage at +0, its element size at +8 and its capacity at +0xC, 0x11D0 and 450 in build 1.0.2.1) and
// puts the weapon's class pointer at +0x350 in the slot (P_AMMO_VT is that class's vtable). From that class pointer: the weapon's hash is a u32
// at +0xE90, a pointer to the ammo record minus 0x10 is at +0x11A8, and the owner (a component of the ped) is at +0x11C8, with the ped's object
// in the pointer at owner - 0x70. The record holds the magazine size at -0xC, the rounds in the magazine at -4 and the total (the magazine
// and the spare rounds; the HUD shows rounds / total - rounds) at +0. A 16-bit copy of the total sits in the high half of the u32 at +0x1198.
// That layout is Kerosene's research (Gamen0ut, pull request #120, 2026-12-12); where the pool is found and that the walk needs no scan is
// ViceHook's own (read in game on 2026-12-20: second test PC, b38aa to b38ad). Only a weapon the game has an object for is listed: one a ped carries
// without one (not out on the body) isn't. Every read and write is under SEH; a write is a compare-and-swap of the value just read.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cstring>

namespace {

constexpr uint64_t kClassOff = 0x350;  // from a slot's start to the weapon's class pointer
constexpr uint32_t kHashOff = 0xE90, kCountOff = 0x1198, kRecOff = 0x11A8, kOwnerOff = 0x11C8;  // from the class pointer
constexpr uint64_t kEntityBack = 0x70;                                                          // from the owner back to the pointer to the ped's object
constexpr uint32_t kMaxSlots = 4096, kMinSize = 0x1000, kMaxSize = 0x10000;
constexpr int32_t kMaxTotal = 100000;

bool rd(const void* at, void* out, size_t n) {
    __try {
        memcpy(out, at, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool cas(volatile uint32_t* at, uint32_t was, uint32_t now) {
    __try {
        return InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(at), static_cast<LONG>(now), static_cast<LONG>(was)) == static_cast<LONG>(was);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct Pool {
    uint8_t* storage = nullptr;
    uint32_t size = 0, cap = 0;
    uint64_t vt = 0;
};
// The pool from the allocator's global, with its header checked.
bool poolOf(Pool* p) {
    uint64_t pool = 0;
    if (!rd(pattern(P_AMMO_POOL).at, &pool, 8) || !pool) return false;
    uint64_t storage = 0;
    uint32_t size = 0, cap = 0;
    if (!rd(reinterpret_cast<void*>(pool), &storage, 8) || !rd(reinterpret_cast<void*>(pool + 8), &size, 4) || !rd(reinterpret_cast<void*>(pool + 0xC), &cap, 4)) return false;
    if (!storage || size < kMinSize || size > kMaxSize || cap == 0 || cap > kMaxSlots) return false;
    p->storage = reinterpret_cast<uint8_t*>(storage), p->size = size, p->cap = cap, p->vt = reinterpret_cast<uint64_t>(pattern(P_AMMO_VT).at);
    return true;
}

struct Weapon {
    uint8_t* object;  // the class pointer's address
    uint32_t hash;
    uint8_t* record;
    int32_t size, rounds, total;
};
// Slot I as a weapon of the ped whose object is PED: false when the slot isn't a weapon object of it, or has no record that reads like one.
bool weaponAt(const Pool& p, uint32_t i, uint64_t ped, Weapon* w) {
    uint8_t* o = p.storage + static_cast<uint64_t>(i) * p.size + kClassOff;
    uint64_t cls = 0, owner = 0, recPtr = 0, entity = 0;
    if (!rd(o, &cls, 8) || cls != p.vt) return false;
    if (!rd(o + kOwnerOff, &owner, 8) || !owner || !rd(reinterpret_cast<void*>(owner - kEntityBack), &entity, 8) || entity != ped) return false;
    if (!rd(o + kRecOff, &recPtr, 8) || !recPtr) return false;
    uint8_t* rec = reinterpret_cast<uint8_t*>(recPtr + 0x10);
    int32_t size = 0, rounds = 0, total = 0;
    uint32_t hash = 0;
    if (!rd(o + kHashOff, &hash, 4) || !hash || !rd(rec - 0xC, &size, 4) || !rd(rec - 4, &rounds, 4) || !rd(rec, &total, 4)) return false;
    if (size < 0 || size > kMaxTotal || rounds < 0 || total < rounds || total > kMaxTotal) return false;  // not an ammo record
    *w = {o, hash, rec, size, rounds, total};
    return true;
}

// The ped's object (what the game's handle lookup gives), or 0.
uint64_t objectOf(Ped ped) {
    __try {
        return reinterpret_cast<uint64_t (*)(const Entity*)>(pattern(P_ENTITY_REF).at)(&ped);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool ready(const char* what, Pool* p, uint64_t* ped, Ped handle) {
    if (!onScriptThread()) return vhLog("%s: refused off the script thread", what), false;
    if (std::string off = patternNeed({P_ENTITY_REF, P_AMMO_POOL, P_AMMO_VT}); !off.empty()) return vhLog("%s: %s", what, off.c_str()), false;
    if (!poolOf(p)) return vhLog("%s: the game's weapon pool isn't where it was (a game build ViceHook doesn't know)", what), false;
    *ped = objectOf(handle);
    return *ped != 0;
}

}  // namespace

VH_API int pedAmmo(Ped ped, VhAmmo* out, int cap) {
    Pool pool;
    uint64_t obj = 0;
    if (cap < 0 || (cap > 0 && !out) || !ready("pedAmmo", &pool, &obj, ped)) return -1;
    int n = 0;
    for (uint32_t i = 0; i < pool.cap; i++) {
        Weapon w;
        if (!weaponAt(pool, i, obj, &w)) continue;
        if (n < cap) out[n] = {w.hash, w.size, w.rounds, w.total};
        n++;
    }
    return n;
}

VH_API BOOL pedAmmoSet(Ped ped, uint32_t weapon, int rounds, int total) {
    if (!weapon || rounds < 0 || total < rounds || total > kMaxTotal) return vhLog("pedAmmoSet: rounds and total must be 0 <= rounds <= total <= %d", kMaxTotal), FALSE;
    Pool pool;
    uint64_t obj = 0;
    if (!ready("pedAmmoSet", &pool, &obj, ped)) return FALSE;
    for (uint32_t i = 0; i < pool.cap; i++) {
        Weapon w;
        if (!weaponAt(pool, i, obj, &w) || w.hash != weapon) continue;
        if (rounds > w.size && rounds > w.rounds) return vhLog("pedAmmoSet: %d rounds don't fit a magazine of %d", rounds, w.size), FALSE;
        auto mag = reinterpret_cast<volatile uint32_t*>(w.record - 4);
        auto tot = reinterpret_cast<volatile uint32_t*>(w.record);
        // never let the rounds in the magazine pass the total, whichever way both go: a rising total first, a falling one after the rounds
        bool a, b;
        if (total >= w.total) a = cas(tot, static_cast<uint32_t>(w.total), static_cast<uint32_t>(total)), b = a && cas(mag, static_cast<uint32_t>(w.rounds), static_cast<uint32_t>(rounds));
        else b = cas(mag, static_cast<uint32_t>(w.rounds), static_cast<uint32_t>(rounds)), a = b && cas(tot, static_cast<uint32_t>(w.total), static_cast<uint32_t>(total));
        if (!a || !b) return vhLog("pedAmmoSet: the weapon's ammo changed meanwhile or can't be written"), FALSE;
        uint32_t d = 0;  // the 16-bit copy of the total, when it is there
        if (rd(w.object + kCountOff, &d, 4) && (d >> 16) == (static_cast<uint32_t>(w.total) & 0xFFFF))
            cas(reinterpret_cast<volatile uint32_t*>(w.object + kCountOff), d, (d & 0xFFFF) | (static_cast<uint32_t>(total) << 16));
        int32_t nowRounds = -1, nowTotal = -1;
        return rd(w.record - 4, &nowRounds, 4) && rd(w.record, &nowTotal, 4) && nowRounds == rounds && nowTotal == total ? TRUE : FALSE;
    }
    return vhLog("pedAmmoSet: the ped has no weapon object of that weapon (only a weapon out on the body has one)"), FALSE;
}
