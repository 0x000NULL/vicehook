// B54 S1: an item the game knows. The game keeps its item info in one table (a manager the global the item factory reads names: records from the pointer at
// +0x58, a u16 count at +0x60, 0x68 bytes each, sorted by the u32 at the start of each record, and the game's lookup returns record + 8). itemInfoAdd
// publishes a bigger copy of that table with one more record, a copy of another item's under a new hash, and itemInfoRemove / a plugin reload give the
// game's own table back. Nothing is touched until a plugin first asks. The game's table is never written: our copy is, and it is swapped in by the two
// fields (the base first when it grows, the count first when it shrinks, with a few spare records after the end so a reader holding the other value stays in range).
// What was published is never freed: the game's inventory items keep a pointer to their record in the table (giveItem on a made item stores one), so a freed copy would leave
// them pointing at freed memory. Each swap leaves one array (about 2.8 MB) allocated until the game closes, so the number of swaps is capped.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
constexpr uint32_t kBaseAt = 0x58, kCountAt = 0x60, kRecord = 0x68, kSlack = 8, kHashAt = 0x10;
constexpr unsigned kMaxSwaps = 40;  // each leaves an array of the whole table behind
using LookupFn = uint8_t* (*)(uint8_t* mgr, uint32_t hash);

struct Added {
    uint32_t key, clone;
};
uint8_t* g_origBase;       // the game's own array, kept while ours is published
uint16_t g_origCount;
uint8_t* g_ours;           // our array while published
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
bool ready(const char* what) {
    const std::string why = patternNeed({P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR});
    if (!why.empty()) return vhLog("%s: unavailable on this build: %s", what, why.c_str()), false;
    return true;
}
uint8_t* manager() {
    uint8_t* m = nullptr;
    rd(pattern(P_ITEM_INFO_MGR).at, &m, sizeof(m));
    return m;
}
// Publishes ARR (COUNT records) in place of what the manager points at now. GROWS: the base is written before the count, else the count before the base.
bool publish(uint8_t* mgr, uint8_t* arr, uint16_t count, bool grows) {
    uint8_t* base = nullptr;
    uint16_t now = 0;
    if (!rd(mgr + kBaseAt, &base, sizeof(base)) || !rd(mgr + kCountAt, &now, sizeof(now))) return false;
    if (!(grows ? wr(mgr + kBaseAt, &arr, sizeof(arr)) && wr(mgr + kCountAt, &count, sizeof(count)) : wr(mgr + kCountAt, &count, sizeof(count)) && wr(mgr + kBaseAt, &arr, sizeof(arr))))
        return false;
    g_ours = arr == g_origBase ? nullptr : arr;  // the array it replaces stays allocated (see the top)
    g_swaps += arr != g_origBase;
    return true;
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

// Whether another table swap is allowed after SWAPS (kMaxSwaps in all): the 41st is refused.
bool itemInfoSwapAllowed(unsigned swaps) { return swaps < kMaxSwaps; }

// Gives the game an item by copying another's record: NEWKEY is the joaat of the new item's id, CLONEKEY the one it is copied from (an item the game has). Script thread.
VH_API BOOL itemInfoAdd(uint32_t newKey, uint32_t cloneKey) {
    const char* what = "itemInfoAdd";
    if (!newKey || !cloneKey) return vhLog("%s: a key can't be 0", what), FALSE;
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what)) return FALSE;
    uint8_t* mgr = manager();
    if (!mgr) return vhLog("%s: the item manager is not there yet", what), FALSE;
    const LookupFn look = reinterpret_cast<LookupFn>(pattern(P_ITEM_INFO_LOOKUP).at);
    if (!itemInfoSwapAllowed(g_swaps)) return vhLog("%s: refused: %u table swaps this session already (each keeps an array of the whole table)", what, g_swaps), FALSE;
    if (callLookup(look, mgr, newKey)) return vhLog("%s: the game already has item 0x%08X", what, newKey), FALSE;
    if (!callLookup(look, mgr, cloneKey)) return vhLog("%s: the game has no item 0x%08X to copy", what, cloneKey), FALSE;
    uint8_t* base = nullptr;
    uint16_t count = 0;
    if (!rd(mgr + kBaseAt, &base, sizeof(base)) || !rd(mgr + kCountAt, &count, sizeof(count)) || !base || !count) return vhLog("%s: the item table could not be read", what), FALSE;
    if (!g_origBase) g_origBase = base, g_origCount = count;
    std::vector<Added> add = g_added;
    add.push_back({newKey, cloneKey});
    uint16_t n = 0;
    uint8_t* arr = build(mgr, g_origBase, g_origCount, add, &n);
    if (!arr) return vhLog("%s: could not make the new table (a copied item is gone, or memory)", what), FALSE;
    uint8_t* const oldOurs = g_ours;
    if (!publish(mgr, arr, n, true)) return free(arr), vhLog("%s: the table could not be swapped in", what), FALSE;
    if (!callLookup(look, mgr, newKey)) {  // the table isn't laid out as we think: what was there goes back, and the array stays allocated because the game may have read it
        publish(mgr, base, count, false);
        g_ours = oldOurs;
        if (g_added.empty()) g_origBase = nullptr, g_origCount = 0;
        return vhLog("%s: refused: the game didn't find 0x%08X in the new table, so the table it had before is back", what, newKey), FALSE;
    }
    g_added = add;
    vhLog("%s: item 0x%08X now in the game's table as a copy of 0x%08X (%u records, were %u)", what, newKey, cloneKey, n, g_origCount);
    return TRUE;
}

// Takes out an item itemInfoAdd made, putting the game's own table back when none is left.
VH_API BOOL itemInfoRemove(uint32_t key) {
    const char* what = "itemInfoRemove";
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what)) return FALSE;
    auto it = std::find_if(g_added.begin(), g_added.end(), [&](const Added& a) { return a.key == key; });
    if (it == g_added.end()) return vhLog("%s: 0x%08X was not added by itemInfoAdd", what, key), FALSE;
    uint8_t* mgr = manager();
    if (!mgr) return FALSE;
    if (!itemInfoSwapAllowed(g_swaps) && g_added.size() > 1) return vhLog("%s: refused: %u table swaps this session already (the last item can still be taken out)", what, g_swaps), FALSE;
    std::vector<Added> keep = g_added;
    keep.erase(keep.begin() + (it - g_added.begin()));
    uint16_t n = g_origCount;
    uint8_t* arr = keep.empty() ? g_origBase : build(mgr, g_origBase, g_origCount, keep, &n);
    if (!arr) return vhLog("%s: could not make the smaller table", what), FALSE;
    if (!publish(mgr, arr, n, false)) {
        if (arr != g_origBase) free(arr);
        return vhLog("%s: the table could not be swapped in", what), FALSE;
    }
    g_added = keep;
    vhLog("%s: 0x%08X is out; the table has %u records%s", what, key, n, keep.empty() ? " (the game's own again)" : "");
    if (keep.empty()) g_origBase = nullptr, g_origCount = 0;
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
    if (g_origBase && patternNeed({P_ITEM_INFO_MGR}).empty())
        if (uint8_t* mgr = manager()) publish(mgr, g_origBase, g_origCount, false);
    g_added.clear(), g_origBase = nullptr, g_origCount = 0, g_ours = nullptr;
}
