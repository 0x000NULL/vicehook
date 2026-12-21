// B38: the police heat records, as game fields (police.heat_tier, police.known_look.appearance, .clothing and .vehicle). After the stars are gone the police keep searching; that "heat" (the red
// heat stars under the minimap, and the icons for what the police know of the player) lives in records of 0xD8 bytes that the game keeps under an ECS component of the player: game+0xC7FF90(entity id)
// gives it, its +0x58 is an outer hash map (a u32 group count, the groups pointer at +0x60; groups of 0x110 bytes, 16 control bytes where 0x80 is empty, then 16 slots of 16 bytes {u32 entity handle,
// pointer at +8 to an inner map header with the same count and pointer}), the inner groups the same size with slots {u32 key, pointer at +8 to a list}, a list {u32 count at +4, an array of record
// pointers at +8}. A live record has the u32 6B1418B5 at +0xD4 and 1 as its second head word; +0xD0 is the heat tier as a hash (DCE6E966, B846A9F9, 79899614, 622EEB4E, 5D81EFFB, 9326A70C are tiers 1
// to 6, 0 is none), +0x10..0x2F the appearance the police know (hair, face, hat, glasses), +0x30..0x3B the clothing (shirt, trousers), +0x70..0x77 the vehicle model they saw and a hash after it.
// All of it was read in game on 1.0.2.1 (larp), and the layout was first described in Kerosene's research notes.
// police.heat_tier: read gives the highest tier of the live records (0 none); write 0 clears the heat of the player's records through the game's own clear (game+0x2AED210: it writes +0xD0 = 0 and sends the
// status event the HUD listens to). The game then drops those records within 100 ms (run b38h17), so nothing of the tier is kept and nothing can be given back: only 0 is taken. The look parts: read 1 when
// any live record has a non-zero word there; write 0 zeroes them (kept), write 1 gives them back, and a plugin reload does too. Those writes are a compare-and-swap of the value read, so memory the game has
// reused since is never written. Only game+0xC7FF90 and the clear are called, after their first bytes are checked; the rest are guarded reads, bounded.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cstring>
#include <vector>

namespace {
constexpr uint32_t kTag = 0x6B1418B5u, kTiers[6] = {0xDCE6E966u, 0xB846A9F9u, 0x79899614u, 0x622EEB4Eu, 0x5D81EFFBu, 0x9326A70Cu};
constexpr size_t kTierAt = 0xD0, kTagAt = 0xD4, kFace = 0x10, kFaceWords = 8, kOutfit = 0x30, kOutfitWords = 3, kCar = 0x70, kCarWords = 2;
constexpr int kMaxRecords = 16, kMaxGroups = 32;

struct Part { size_t at; int words; };
constexpr Part kParts[4] = {{kTierAt, 1}, {kFace, 8}, {kOutfit, 3}, {kCar, 2}};  // tier, appearance, clothing, vehicle

struct Rec {
    uint8_t* at;
    uint32_t handle, key;
};
struct Kept {
    uint8_t* at;
    int part;
    uint32_t was[8];
};
std::vector<Kept> g_kept;

template <class T> T get(const void* at) {
    T v{};
    __try { memcpy(&v, at, sizeof(v)); } __except (EXCEPTION_EXECUTE_HANDLER) { v = T{}; }
    return v;
}
bool readBytes(const void* at, void* out, size_t n) {
    __try { memcpy(out, at, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool cas32(uint8_t* at, uint32_t want, uint32_t put) {
    __try {
        return static_cast<uint32_t>(InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(at), static_cast<LONG>(put), static_cast<LONG>(want))) == want;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
int tierIndex(uint32_t h) {
    for (int i = 0; i < 6; i++)
        if (kTiers[i] == h) return i + 1;
    return 0;
}
uint8_t* playerObject() {
    nativeInit(0x6471F11FF69D8A77ull);  // PLAYER_PED_ID
    const uint64_t* pr = nativeCall();
    const Entity p{pr[0], pr[1]};
    __try { return reinterpret_cast<uint8_t* (*)(const Entity*)>(pattern(P_ENTITY_REF).at)(&p); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
uint8_t* heatComponent(uint8_t* playerObj) {
    if (!playerObj) return nullptr;
    const uint32_t id = get<uint32_t>(playerObj + 0x9C);
    if (!id) return nullptr;
    __try { return reinterpret_cast<uint8_t* (*)(uint32_t)>(pattern(P_HEAT_COMP).at)(id); } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
}
// The live records of the player's heat component, up to kMaxRecords.
std::vector<Rec> liveRecords(uint8_t* comp) {
    std::vector<Rec> out;
    const uint32_t outerN = get<uint32_t>(comp + 0x58);
    uint8_t* outer = get<uint8_t*>(comp + 0x60);
    for (uint32_t g = 0; outer && g < outerN && g < kMaxGroups; g++) {
        uint8_t* grp = outer + static_cast<uint64_t>(g) * 0x110;
        uint8_t ctl[16];
        if (!readBytes(grp, ctl, 16)) break;
        for (int i = 0; i < 16; i++) {
            if (ctl[i] == 0x80) continue;
            uint8_t* slot = grp + 0x10 + i * 16;
            const uint32_t handle = get<uint32_t>(slot);
            uint8_t* inner = get<uint8_t*>(slot + 8);
            const uint32_t innerN = inner ? get<uint32_t>(inner) : 0;
            uint8_t* igroups = inner ? get<uint8_t*>(inner + 8) : nullptr;
            for (uint32_t ig = 0; igroups && ig < innerN && ig < kMaxGroups; ig++) {
                uint8_t* igrp = igroups + static_cast<uint64_t>(ig) * 0x110;
                uint8_t ictl[16];
                if (!readBytes(igrp, ictl, 16)) break;
                for (int j = 0; j < 16; j++) {
                    if (ictl[j] == 0x80) continue;
                    uint8_t* islot = igrp + 0x10 + j * 16;
                    const uint32_t key = get<uint32_t>(islot);
                    uint8_t* list = get<uint8_t*>(islot + 8);
                    const uint32_t n = list ? get<uint32_t>(list + 4) : 0;
                    uint8_t* arr = list ? get<uint8_t*>(list + 8) : nullptr;
                    for (uint32_t k = 0; arr && k < n && k < 8 && static_cast<int>(out.size()) < kMaxRecords; k++) {
                        uint8_t* rec = get<uint8_t*>(arr + k * 8ull);
                        if (rec && get<uint32_t>(rec + kTagAt) == kTag && get<uint32_t>(rec + 4) == 1) out.push_back({rec, handle, key});
                    }
                }
            }
        }
    }
    return out;
}
bool clearBytesOk() {
    static const int want[] = {0x48, 0x83, 0xEC, 0x38, 0x41, 0x8B, 0x81, 0xD0, 0x00, 0x00, 0x00, 0x41, 0xC7, 0x81, 0xD0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xC6, 0x44, 0x24, 0x28, 0x00, 0x89, 0x44, 0x24, 0x20, 0xE8};
    const uint8_t* f = pattern(P_HEAT_CLEAR).at;
    if (!f) return false;
    __try {
        for (size_t i = 0; i < sizeof(want) / sizeof(int); i++)
            if (f[i] != static_cast<uint8_t>(want[i])) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool engineClear(uint8_t* playerObj, const Rec& r) {
    __try {
        reinterpret_cast<void (*)(uint8_t*, uint8_t*, uint32_t, uint8_t*)>(pattern(P_HEAT_CLEAR).at)(playerObj, playerObj, r.key, r.at);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
const Kept* keptFor(uint8_t* at, int part) {
    for (const Kept& k : g_kept)
        if (k.at == at && k.part == part) return &k;
    return nullptr;
}
bool anyWord(uint8_t* rec, const Part& p) {
    for (int w = 0; w < p.words; w++)
        if (get<uint32_t>(rec + p.at + w * 4) != 0) return true;
    return false;
}
// Writes the kept words of PART back into R when it still holds what was written (zeros): false when it doesn't.
void giveBack(const Kept& k) {
    if (get<uint32_t>(k.at + kTagAt) != kTag) return;  // the memory is not a live heat record any more
    const Part& p = kParts[k.part];
    for (int w = 0; w < p.words; w++)
        if (k.was[w]) cas32(k.at + p.at + w * 4, 0, k.was[w]);
}
}  // namespace

// The fields' decode check: the two game functions are there and their first bytes are what was read in build 1.0.2.1.
bool heatFieldsAvailable(const char** why) {
    *why = "the heat component function is not in this build";
    if (!patternNeed({P_HEAT_COMP, P_ENTITY_REF}).empty()) return false;
    *why = "the heat clear function is not in this build";
    if (!pattern(P_HEAT_CLEAR).at) return false;
    *why = "the heat clear function's first bytes are not the ones read in build 1.0.2.1";
    return clearBytesOk();
}

// WHICH: 0 police.heat_tier, 1 police.known_look.appearance, 2 .clothing, 3 .vehicle. Script thread. False when the heat component can't be reached now.
bool heatFieldGet(int which, double* v) {
    if (which < 0 || which > 3 || !onScriptThread()) return false;
    uint8_t* comp = heatComponent(playerObject());
    if (!comp) return false;
    const std::vector<Rec> recs = liveRecords(comp);
    double best = 0;
    for (const Rec& r : recs) {
        if (which == 0) best = std::max<double>(best, tierIndex(get<uint32_t>(r.at + kTierAt)));
        else if (anyWord(r.at, kParts[which])) best = 1;
    }
    *v = best;
    return true;
}

bool heatFieldSet(int which, double value) {
    // the tier takes 0 only (the game's clear can't be undone); the looks take 0 (hide) and 1 (give back)
    if (which < 0 || which > 3 || !onScriptThread() || !(value >= 0 && value <= (which ? 1 : 0))) return false;
    uint8_t* obj = playerObject();
    uint8_t* comp = heatComponent(obj);
    if (!comp) return false;
    const std::vector<Rec> recs = liveRecords(comp);
    if (which == 0) {
        if (!clearBytesOk()) return false;
        // only the records the player owns (the outer handle is the player's slot in the ped pool) go through the game's clear, so the HUD hears of it
        const uint32_t slot = get<uint32_t>(obj + 0x9C) & 0x1FFFF;
        int cleared = 0;
        for (const Rec& r : recs) {
            if ((r.handle & 0x1FFFF) != slot || get<uint32_t>(r.at + kTierAt) == 0 || !engineClear(obj, r)) continue;
            cleared++;
            // the game drops the record soon after: a look kept from it has nowhere to go back to, so it is forgotten here and never written back
            for (size_t i = 0; i < g_kept.size();) {
                if (g_kept[i].at == r.at) g_kept.erase(g_kept.begin() + static_cast<long>(i));
                else i++;
            }
        }
        if (cleared) vhLog("police heat: %d record(s) cleared by the game's own clear", cleared);
        return true;
    }
    const Part& part = kParts[which];
    if (value == 0) {
        int done = 0;
        for (const Rec& r : recs) {
            if (!anyWord(r.at, part)) continue;
            Kept k{r.at, which, {}};
            for (int w = 0; w < part.words; w++) k.was[w] = get<uint32_t>(r.at + part.at + w * 4);
            if (!keptFor(r.at, which)) g_kept.push_back(k);
            for (int w = 0; w < part.words; w++)
                if (k.was[w] && get<uint32_t>(r.at + part.at + w * 4) == k.was[w]) cas32(r.at + part.at + w * 4, k.was[w], 0);
            done++;
        }
        if (done) vhLog("police heat: %d record(s) hidden (%s)", done, which == 1 ? "appearance" : which == 2 ? "clothing" : "vehicle");
    } else {
        for (size_t i = 0; i < g_kept.size();) {
            if (g_kept[i].part == which) giveBack(g_kept[i]), g_kept.erase(g_kept.begin() + static_cast<long>(i));
            else i++;
        }
    }
    return true;
}

// On reload: what was kept goes back where it can (a record that is gone or reused is left alone).
void heatFieldsDrop() {
    if (g_kept.empty() || !patternNeed({P_HEAT_COMP}).empty()) return g_kept.clear();
    for (const Kept& k : g_kept) giveBack(k);
    g_kept.clear();
}
