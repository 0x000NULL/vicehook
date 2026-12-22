// B54 S1: an item the game knows. The game keeps its item info in one table (a manager the global the item factory reads names: records from the pointer at
// +0x58, a u16 count at +0x60, 0x68 bytes each, sorted by the u32 at the start of each record, and the game's lookup returns record + 8). itemInfoAdd
// publishes a bigger copy of that table with one more record, a copy of another item's under a new hash, and itemInfoRemove / a plugin reload give the
// game's own table back. Nothing is touched until a plugin first asks. The game's table is never written: our copy is, and it is swapped in by the two
// fields (the base first when it grows, the count first when it shrinks, with a few spare records after the end so a reader holding the other value stays in range).
// What was published is never freed: the game's inventory items keep a pointer to their record in the table (giveItem on a made item stores one), so a freed copy would leave
// them pointing at freed memory. Each swap leaves one array (about 2.8 MB) allocated until the game closes, so the number of swaps is capped.
// The swap itself (TableSwap below) is shared with the awards (awards.cpp) and the prices (costs.cpp): the three tables belong to one catalogue, which the game loads and clears as a whole.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
constexpr uint32_t kBaseAt = 0x58, kCountAt = 0x60, kCapAt = 0x62, kRecord = 0x68, kSlack = 8, kHashAt = 0x10;
constexpr unsigned kMaxSwaps = 40;  // each leaves an array of the whole table behind
using LookupFn = uint8_t* (*)(uint8_t* mgr, uint32_t hash);

struct Added {
    uint32_t key, clone;
};
TableSwap g_swap{"item", kBaseAt, kCountAt, kCapAt};
std::vector<Added> g_added;
unsigned g_swaps;           // arrays published so far this session

bool rd(const void* at, void* out, size_t n) {
    __try {
        memcpy(out, at, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool wr(void* at, const void* in, size_t n) {
    __try {
        memcpy(at, in, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uint8_t* callLookup(LookupFn f, uint8_t* mgr, uint32_t hash) {
    __try {
        return f(mgr, hash);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
bool ready(const char* what, bool adding) {
    const std::string why = adding ? patternNeed({P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR, P_CATALOG_READY, P_ITEM_CAPACITY}) : patternNeed({P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR});
    if (!why.empty()) return vhLog("%s: unavailable on this build: %s", what, why.c_str()), false;
    return true;
}
uint8_t* manager() {
    uint8_t* m = nullptr;
    rd(pattern(P_ITEM_INFO_MGR).at, &m, sizeof(m));
    return m;
}
// A new array of the records in SRC (COUNT) with every key in ADDED made from its clone's record. Null when a clone is gone or memory is short.
uint8_t* build(uint8_t* mgr, const uint8_t* src, uint32_t count, const std::vector<Added>& add, uint16_t* outCount) {
    const LookupFn look = reinterpret_cast<LookupFn>(pattern(P_ITEM_INFO_LOOKUP).at);
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> extra;
    for (const Added& a : add) {
        const uint8_t* info = callLookup(look, mgr, a.clone);
        if (!info) return nullptr;
        std::vector<uint8_t> rec(kRecord);
        if (!rd(info - 8, rec.data(), kRecord)) return nullptr;
        memcpy(rec.data(), &a.key, 4), memcpy(rec.data() + kHashAt, &a.key, 4);
        extra.push_back({a.key, std::move(rec)});
    }
    std::sort(extra.begin(), extra.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    const uint32_t total = count + static_cast<uint32_t>(extra.size());
    if (total > 0xFFFF) return nullptr;
    uint8_t* mem = static_cast<uint8_t*>(calloc(total + kSlack, kRecord));
    if (!mem) return nullptr;
    uint32_t o = 0, e = 0;
    for (uint32_t i = 0; i < count || e < extra.size();) {
        uint32_t h = 0xFFFFFFFFu;
        if (i < count && !rd(src + static_cast<uint64_t>(i) * kRecord, &h, 4)) return free(mem), nullptr;
        if (e < extra.size() && (i >= count || extra[e].first < h)) memcpy(mem + static_cast<uint64_t>(o++) * kRecord, extra[e++].second.data(), kRecord);
        else if (i < count && rd(src + static_cast<uint64_t>(i) * kRecord, mem + static_cast<uint64_t>(o) * kRecord, kRecord)) o++, i++;
        else return free(mem), nullptr;
    }
    *outCount = static_cast<uint16_t>(o);
    return mem;
}
}  // namespace

// Whether the catalogue at ROOT is loaded, by the game's own test FN. A pure read; false when there is no root or it faults.
bool catalogReadyAt(CatalogReadyFn fn, uint8_t* root) {
    __try {
        return fn && root && fn(root);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void swapForget(TableSwap& s) { s.origBase = s.ours = nullptr, s.origCount = s.origCap = 0; }

// Whether our array was in and the table at MGR no longer has it: the game cleared its catalogue and loaded it again, and the array we kept as "the game's own" was freed with the old one or belongs to nothing.
// The saved values are forgotten and nothing is written. A manager that is gone or can't be read counts as that too.
bool swapLost(TableSwap& s, uint8_t* mgr) {
    if (!s.ours) return false;
    uint8_t* base = nullptr;
    if (mgr && rd(mgr + s.ptrAt, &base, sizeof(base)) && base == s.ours) return false;
    vhLog("%s table: the game has loaded its item catalogue again, so what was added to the old table is gone; add it again", s.name);
    swapForget(s);
    return true;
}

// Before an add: "" when the table at MGR can take one, else why not (nothing is saved or written then). With nothing of ours in, the table's present values are saved as the game's own, fresh each time:
// what an earlier add left behind is never trusted. READY and ROOT are the game's test and the catalogue it is asked about.
std::string swapBeginAt(TableSwap& s, uint8_t* mgr, CatalogReadyFn ready, uint8_t* root) {
    if (!catalogReadyAt(ready, root)) return "the game's item catalogue is still loading; try again once the game is loaded";
    if (s.ours && !swapLost(s, mgr)) return "";
    uint8_t* base = nullptr;
    uint16_t count = 0, cap = 0;
    if (!mgr || !rd(mgr + s.ptrAt, &base, sizeof(base)) || !rd(mgr + s.countAt, &count, sizeof(count)) || !rd(mgr + s.capAt, &cap, sizeof(cap)) || !base || !count) return std::string("the ") + s.name + " table could not be read";
    if (cap && cap < count) return std::string("the ") + s.name + " table is not laid out as expected (room for " + std::to_string(cap) + " records, but it has " + std::to_string(count) + ")";
    s.origBase = base, s.origCount = count, s.origCap = cap;
    return "";
}
// The catalogue is one object: the four table pointers sit in it, the item table's at +0xC80 (catalog_ready reads it there).
std::string swapBegin(TableSwap& s, uint8_t* mgr) { return swapBeginAt(s, mgr, reinterpret_cast<CatalogReadyFn>(pattern(P_CATALOG_READY).at), pattern(P_ITEM_INFO_MGR).at - 0xC80); }

// Puts ARR (COUNT records) in the table at MGR in place of what is there. GROWS: the pointer is written before the count, else the count before the pointer. The table's capacity is 0 while ours is in: the
// game's clear frees an array only when its capacity isn't 0, and ours isn't the game's to free (nothing else in the game reads it, B54). ARR is s.origBase to put the game's own back, and its capacity goes
// back last. False with nothing changed when the table has neither our array nor the one saved, or can't be written.
bool swapPublish(TableSwap& s, uint8_t* mgr, uint8_t* arr, uint16_t count, bool grows) {
    if (swapLost(s, mgr)) return false;
    uint8_t* base = nullptr;
    uint16_t was = 0, wasCap = 0;
    if (!mgr || !arr || !rd(mgr + s.ptrAt, &base, sizeof(base)) || !rd(mgr + s.countAt, &was, sizeof(was)) || !rd(mgr + s.capAt, &wasCap, sizeof(wasCap))) return false;
    if (!s.origBase || base != (s.ours ? s.ours : s.origBase)) return swapForget(s), false;
    const bool back = arr == s.origBase;
    const uint16_t none = 0;
    const bool ok = wr(mgr + s.capAt, &none, sizeof(none)) &&
                    (grows ? wr(mgr + s.ptrAt, &arr, sizeof(arr)) && wr(mgr + s.countAt, &count, sizeof(count)) : wr(mgr + s.countAt, &count, sizeof(count)) && wr(mgr + s.ptrAt, &arr, sizeof(arr))) &&
                    (!back || wr(mgr + s.capAt, &s.origCap, sizeof(s.origCap)));
    if (!ok) {
        wr(mgr + s.countAt, &was, sizeof(was)), wr(mgr + s.ptrAt, &base, sizeof(base)), wr(mgr + s.capAt, &wasCap, sizeof(wasCap));
        return false;
    }
    s.ours = back ? nullptr : arr;  // the array it replaces stays allocated (see the top)
    return true;
}

// Whether another table swap is allowed after SWAPS (kMaxSwaps in all): the 41st is refused.
bool itemInfoSwapAllowed(unsigned swaps) { return swaps < kMaxSwaps; }

// Gives the game an item by copying another's record: NEWKEY is the joaat of the new item's id, CLONEKEY the one it is copied from (an item the game has). Script thread.
VH_API BOOL itemInfoAdd(uint32_t newKey, uint32_t cloneKey) {
    const char* what = "itemInfoAdd";
    if (!newKey || !cloneKey) return vhLog("%s: a key can't be 0", what), FALSE;
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what, true)) return FALSE;
    uint8_t* mgr = manager();
    if (const std::string why = swapBegin(g_swap, mgr); !why.empty()) return vhLog("%s: refused: %s", what, why.c_str()), FALSE;
    if (!g_swap.ours) g_added.clear();  // the game loaded its catalogue again: what was added went with the old table
    const LookupFn look = reinterpret_cast<LookupFn>(pattern(P_ITEM_INFO_LOOKUP).at);
    if (!itemInfoSwapAllowed(g_swaps)) return vhLog("%s: refused: %u table swaps this session already (each keeps an array of the whole table)", what, g_swaps), FALSE;
    if (callLookup(look, mgr, newKey)) return vhLog("%s: the game already has item 0x%08X", what, newKey), FALSE;
    if (!callLookup(look, mgr, cloneKey)) return vhLog("%s: the game has no item 0x%08X to copy", what, cloneKey), FALSE;
    std::vector<Added> add = g_added;
    add.push_back({newKey, cloneKey});
    uint16_t n = 0;
    uint8_t* arr = build(mgr, g_swap.origBase, g_swap.origCount, add, &n);
    if (!arr) return vhLog("%s: could not make the new table (a copied item is gone, or memory)", what), FALSE;
    if (!swapPublish(g_swap, mgr, arr, n, true)) return free(arr), vhLog("%s: the table could not be swapped in", what), FALSE;
    g_swaps++;
    g_added = add;
    vhLog("%s: item 0x%08X now in the game's table as a copy of 0x%08X (%u records, were %u)", what, newKey, cloneKey, n, g_swap.origCount);
    return callLookup(look, mgr, newKey) != nullptr;
}

// Takes out an item itemInfoAdd made, putting the game's own table back when none is left.
VH_API BOOL itemInfoRemove(uint32_t key) {
    const char* what = "itemInfoRemove";
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what, false)) return FALSE;
    uint8_t* mgr = manager();
    swapLost(g_swap, mgr);
    if (!g_swap.ours) g_added.clear();
    auto it = std::find_if(g_added.begin(), g_added.end(), [&](const Added& a) { return a.key == key; });
    if (it == g_added.end()) return vhLog("%s: 0x%08X was not added by itemInfoAdd", what, key), FALSE;
    if (!itemInfoSwapAllowed(g_swaps) && g_added.size() > 1) return vhLog("%s: refused: %u table swaps this session already (the last item can still be taken out)", what, g_swaps), FALSE;
    std::vector<Added> keep = g_added;
    keep.erase(keep.begin() + (it - g_added.begin()));
    uint16_t n = g_swap.origCount;
    uint8_t* arr = keep.empty() ? g_swap.origBase : build(mgr, g_swap.origBase, g_swap.origCount, keep, &n);
    if (!arr) return vhLog("%s: could not make the smaller table", what), FALSE;
    if (!swapPublish(g_swap, mgr, arr, n, false)) {
        if (!keep.empty()) free(arr);
        return vhLog("%s: the table could not be swapped in", what), FALSE;
    }
    if (!keep.empty()) g_swaps++;
    g_added = keep;
    vhLog("%s: 0x%08X is out; the table has %u records%s", what, key, n, keep.empty() ? " (the game's own again)" : "");
    return TRUE;
}

// Whether the game's own lookup finds an item key now (the game's table or one made by itemInfoAdd). Script thread; FALSE on an unknown build.
VH_API BOOL itemInfoHas(uint32_t key) {
    if (!key || !onScriptThread() || !patternNeed({P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR}).empty()) return FALSE;
    uint8_t* mgr = manager();
    return mgr && callLookup(reinterpret_cast<LookupFn>(pattern(P_ITEM_INFO_LOOKUP).at), mgr, key) != nullptr;
}

// On reload: the game's own table back. Our arrays stay allocated: items the game made from them point into them.
void itemInfoDrop() {
    if (g_swap.ours) swapPublish(g_swap, manager(), g_swap.origBase, g_swap.origCount, false);
    swapForget(g_swap), g_added.clear();
}
