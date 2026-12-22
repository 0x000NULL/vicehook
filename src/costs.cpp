// B54 S3a: a price the game's store finds for an item. The game keeps what an item costs in one table (the acquire-cost table, a global at game+0xABB9AA8 in build 1.0.2.1): a table object with records from
// the pointer at +0x30 and a u16 count at +0x38, 0x28 bytes each, sorted by the u32 item key at the start of each record, and a second table (records at +0x48, count at +0x50) tried when the first has no
// record. The game's lookup (game+0x1907320, an item key and a variant number) gives the variant's 0x30-byte record out of the record's variants (a pointer at +0x18, a u16 count at +0x20), or null.
// itemPriceAdd makes a record for an item from the record of an item that has one (LIKE): the same 0x28 bytes with the key at +0 and the hash at +0x10 set to the new item, so it shares LIKE's variants (and
// so its price, which is read only). Nothing is touched until a plugin first asks. The game's table is never written: a bigger copy of the first table is published by its two fields (the base first when it
// grows, the count first when it shrinks, with a few spare records after the end). What was published is never freed, because the game may hold pointers into it, so the number of swaps is capped with the
// item table's budget (itemInfoSwapAllowed), and a refused call says so in ViceHook.log. itemPriceRemove and a plugin reload give the game's own table back.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
constexpr uint32_t kRecAt = 0x30, kCountAt = 0x38, kCapAt = 0x3A, kRec2At = 0x48, kCount2At = 0x50, kRec = 0x28, kHashAt = 0x10, kSlack = 8;
using CostFn = uint8_t* (*)(uint32_t item, int variant);

struct Added {
    uint32_t item, like;
};
TableSwap g_swap{"price", kRecAt, kCountAt, kCapAt};
std::vector<Added> g_added;
unsigned g_swaps;

bool rd(const void* at, void* out, size_t n) {
    __try {
        memcpy(out, at, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> T get(const void* at) { T v{}; rd(at, &v, sizeof(v)); return v; }
uint8_t* callLookup(CostFn f, uint32_t item) {
    __try {
        return f(item, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
bool ready(const char* what, bool adding) {
    const std::string why = adding ? patternNeed({P_COST_LOOKUP, P_COST_MGR, P_ITEM_INFO_MGR, P_CATALOG_READY, P_COST_CAPACITY}) : patternNeed({P_COST_LOOKUP, P_COST_MGR});
    if (!why.empty()) return vhLog("%s: unavailable on this build: %s", what, why.c_str()), false;
    return true;
}
uint8_t* manager() { return get<uint8_t*>(pattern(P_COST_MGR).at); }

// The record of ITEM in the sorted table BASE (COUNT records): its bytes into OUT. False when there is none.
bool findIn(const uint8_t* base, uint32_t count, uint32_t item, uint8_t* out) {
    uint32_t lo = 0, hi = count;
    while (base && lo < hi) {
        const uint32_t mid = (lo + hi) / 2, v = get<uint32_t>(base + static_cast<uint64_t>(mid) * kRec);
        if (v == item) return rd(base + static_cast<uint64_t>(mid) * kRec, out, kRec);
        if (v < item) lo = mid + 1; else hi = mid;
    }
    return false;
}
// A new array of the records in SRC (COUNT) with a record for every item in ADD: LIKE's record with the key and the hash set to the item. Null when a LIKE has no record in either table or memory is short.
uint8_t* build(uint8_t* mgr, const uint8_t* src, uint32_t count, const std::vector<Added>& add, uint16_t* outCount) {
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> extra;
    for (const Added& a : add) {
        uint8_t rec[kRec];
        if (!findIn(src, count, a.like, rec) && !findIn(get<const uint8_t*>(mgr + kRec2At), get<uint16_t>(mgr + kCount2At), a.like, rec)) return nullptr;
        memcpy(rec, &a.item, 4), memcpy(rec + kHashAt, &a.item, 4);
        extra.push_back({a.item, std::vector<uint8_t>(rec, rec + kRec)});
    }
    std::sort(extra.begin(), extra.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    const uint32_t total = count + static_cast<uint32_t>(extra.size());
    if (total > 0xFFFF) return nullptr;
    uint8_t* mem = static_cast<uint8_t*>(calloc(total + kSlack, kRec));
    if (!mem) return nullptr;
    uint32_t o = 0, e = 0;
    for (uint32_t i = 0; i < count || e < extra.size();) {
        uint32_t h = 0xFFFFFFFFu;
        if (i < count && !rd(src + static_cast<uint64_t>(i) * kRec, &h, 4)) return free(mem), nullptr;
        if (e < extra.size() && (i >= count || extra[e].first < h)) memcpy(mem + static_cast<uint64_t>(o++) * kRec, extra[e++].second.data(), kRec);
        else if (i < count && rd(src + static_cast<uint64_t>(i) * kRec, mem + static_cast<uint64_t>(o) * kRec, kRec)) o++, i++;
        else return free(mem), nullptr;
    }
    *outCount = static_cast<uint16_t>(o);
    return mem;
}
}  // namespace

// Gives the store a price for ITEM: ITEM gets the record of LIKE, an item the game's acquire-cost table has, so it costs what LIKE costs (Since 0.29.2). Script thread. TRUE when the game's own
// lookup finds ITEM afterwards; FALSE for a key of 0, an ITEM the game already has a price for, a LIKE it has none for, a build ViceHook can't find the game's code in (getHookFeature "itemPriceAdd"), when
// this session has swapped the table too often already or when it can't swap the table in; ViceHook.log says why. Nothing is touched until the first call.
VH_API BOOL itemPriceAdd(uint32_t item, uint32_t like) {
    const char* what = "itemPriceAdd";
    if (!item || !like) return vhLog("%s: a key can't be 0", what), FALSE;
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what, true)) return FALSE;
    uint8_t* mgr = manager();
    if (const std::string why = swapBegin(g_swap, mgr); !why.empty()) return vhLog("%s: refused: %s", what, why.c_str()), FALSE;
    if (!g_swap.ours) g_added.clear();  // the game loaded its catalogue again: what was added went with the old table
    const CostFn look = reinterpret_cast<CostFn>(pattern(P_COST_LOOKUP).at);
    if (!itemInfoSwapAllowed(g_swaps)) return vhLog("%s: refused: %u table swaps this session already (each keeps an array of the whole table)", what, g_swaps), FALSE;
    if (callLookup(look, item)) return vhLog("%s: the game already has a price for 0x%08X", what, item), FALSE;
    std::vector<Added> add = g_added;
    add.push_back({item, like});
    uint16_t n = 0;
    uint8_t* arr = build(mgr, g_swap.origBase, g_swap.origCount, add, &n);
    if (!arr) return vhLog("%s: could not make the new table (the game has no price for 0x%08X, or memory)", what, like), FALSE;
    if (!swapPublish(g_swap, mgr, arr, n, true)) return free(arr), vhLog("%s: the table could not be swapped in", what), FALSE;
    g_swaps++;
    g_added = add;
    vhLog("%s: item 0x%08X now has the price of 0x%08X (%u records, were %u)", what, item, like, n, g_swap.origCount);
    return callLookup(look, item) != nullptr;
}

// Takes out a price itemPriceAdd made, putting the game's own table back when none is left. FALSE for an item itemPriceAdd didn't make. Script thread.
VH_API BOOL itemPriceRemove(uint32_t item) {
    const char* what = "itemPriceRemove";
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what, false)) return FALSE;
    uint8_t* mgr = manager();
    swapLost(g_swap, mgr);
    if (!g_swap.ours) g_added.clear();
    auto it = std::find_if(g_added.begin(), g_added.end(), [&](const Added& a) { return a.item == item; });
    if (it == g_added.end()) return vhLog("%s: 0x%08X was not added by itemPriceAdd", what, item), FALSE;
    if (!itemInfoSwapAllowed(g_swaps) && g_added.size() > 1) return vhLog("%s: refused: %u table swaps this session already (the last price can still be taken out)", what, g_swaps), FALSE;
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
    vhLog("%s: 0x%08X is out; the table has %u records%s", what, item, n, keep.empty() ? " (the game's own again)" : "");
    return TRUE;
}

// Whether the game's own lookup finds a price for an item now: the game's own prices and the ones itemPriceAdd made. Script thread, FALSE off it and on a build ViceHook can't read.
VH_API BOOL itemPriceHas(uint32_t item) {
    if (!item || !onScriptThread() || !patternNeed({P_COST_LOOKUP, P_COST_MGR}).empty()) return FALSE;
    return manager() && callLookup(reinterpret_cast<CostFn>(pattern(P_COST_LOOKUP).at), item) != nullptr;
}

// On reload: the game's own table back. Our arrays stay allocated.
void costDrop() {
    if (g_swap.ours) swapPublish(g_swap, manager(), g_swap.origBase, g_swap.origCount, false);
    swapForget(g_swap), g_added.clear();
}
