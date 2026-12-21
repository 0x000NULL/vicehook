// B54 S2b: an award the game knows. The game keeps its awards in one table (a manager the awards lookup reads: records from the pointer at +0x18, a u16 count at +0x20, 0x70 bytes each, sorted by
// the u32 at the start of each record, and the game's lookup returns record + 8). A record holds a list of items (a pointer at +0x20, u16 count and capacity at +0x28) and a second list (a pointer at
// +0x30, u16 count and capacity at +0x38). The game's clothing award 0xA7328FCC is flat: its 14 items are nodes of 0x30 bytes, {the item's hash, a second u32 that items of one kind share, 1, 0, then
// two empty sub lists}, and the second word says where in the wardrobe the item goes. awardAdd makes a new award from a record that gives an item like the one asked for: the same record with its items
// replaced by one node for the new item, whose second word is copied from that item (LIKE), and its second list made of one entry for the new item: the second list holds, for each item, three flags
// (three records of a u32, 1 and 0 that every entry of the award points at the same copy of: run b54s2m), which the grant sets for the item, so the entry's key is the new item and its flags are
// copied from LIKE's entry. awardRemove and a plugin reload give the game's own table back.
// Nothing is touched until a plugin first asks. The game's table is never written: our copy is, and it is swapped in by the two fields (the base first when it grows, the count first when it
// shrinks, with a few spare records after the end). What was published is never freed (a grant may keep pointers into an award's items), so the number of swaps is capped.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
constexpr uint32_t kRecAt = 0x18, kCountAt = 0x20, kRow = 0x70, kSlack = 8;
constexpr uint32_t kNode = 0x30;
using LookupFn = uint8_t* (*)(uint8_t* mgr, uint32_t hash);

struct Added {
    uint32_t key, item, like;
    uint8_t* tree;    // its item node, made once and kept (never freed) while the award is in
    uint8_t* unlock;  // its second list: the one entry at +0 and its three flag records at +0x30, made once like the tree
};
uint8_t* g_origBase;
uint16_t g_origCount;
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
    const std::string why = patternNeed({P_AWARD_LOOKUP, P_AWARD_MGR, P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR});
    if (!why.empty()) return vhLog("%s: unavailable on this build: %s", what, why.c_str()), false;
    return true;
}
uint8_t* manager() {
    uint8_t* m = nullptr;
    rd(pattern(P_AWARD_MGR).at, &m, sizeof(m));
    return m;
}
template <class T> T get(const void* at) { T v{}; rd(at, &v, sizeof(v)); return v; }

bool publish(uint8_t* mgr, uint8_t* arr, uint16_t count, bool grows) {
    return grows ? wr(mgr + kRecAt, &arr, sizeof(arr)) && wr(mgr + kCountAt, &count, sizeof(count)) : wr(mgr + kCountAt, &count, sizeof(count)) && wr(mgr + kRecAt, &arr, sizeof(arr));
}

// The first node in the table SRC (COUNT rows) whose item is LIKE: its second word, the row it is in (0x70 bytes) and, when that row's second list has an entry for LIKE (or any entry), the entry's 24 bytes
// and the 36 bytes of flag records it points at (ENTRY and FLAGS, HAS says whether they were read). False when no award gives LIKE.
bool findLike(const uint8_t* src, uint32_t count, uint32_t like, uint32_t* second, uint8_t* row, uint8_t* entry, uint8_t* flags, bool* has) {
    *has = false;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t* r = src + static_cast<uint64_t>(i) * kRow;
        const uint8_t* items = get<const uint8_t*>(r + 0x20);
        const uint32_t n = get<uint16_t>(r + 0x28);
        for (uint32_t k = 0; items && k < n && k < 64; k++)
            if (get<uint32_t>(items + static_cast<uint64_t>(k) * kNode) == like) {
                *second = get<uint32_t>(items + static_cast<uint64_t>(k) * kNode + 4);
                const uint8_t* list = get<const uint8_t*>(r + 0x30);
                const uint32_t m = get<uint16_t>(r + 0x38);
                for (uint32_t e = 0; list && e < m && e < 64 && !*has; e++) {
                    const uint8_t* ent = list + static_cast<uint64_t>(e) * 24;
                    if (get<uint32_t>(ent) != like && e + 1 < m && e < 63) continue;  // the entry for LIKE, else the last one looked at
                    const uint8_t* to = get<const uint8_t*>(ent + 8);
                    *has = to && rd(ent, entry, 24) && rd(to, flags, 36);
                }
                return rd(r, row, kRow);
            }
    }
    return false;
}
// A new array of the rows in SRC (COUNT) with every award in ADD made: the row of an award that gives LIKE, its items replaced by one node, its second list emptied. Null when no award gives an item
// LIKE or memory is short.
uint8_t* build(const uint8_t* src, uint32_t count, std::vector<Added>& add, uint16_t* outCount) {
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> extra;
    for (Added& a : add) {
        uint32_t second = 0;
        uint8_t rowBytes[kRow], entry[24], flags[36];
        bool hasFlags = false;
        if (!findLike(src, count, a.like, &second, rowBytes, entry, flags, &hasFlags)) return nullptr;
        if (!a.tree) a.tree = static_cast<uint8_t*>(calloc(1, 0x40));
        if (!a.tree) return nullptr;
        if (hasFlags && !a.unlock) a.unlock = static_cast<uint8_t*>(calloc(1, 0x80));
        if (hasFlags && !a.unlock) return nullptr;
        const uint32_t one = 1, third = 1;
        memcpy(a.tree, &a.item, 4), memcpy(a.tree + 4, &second, 4), memcpy(a.tree + 8, &third, 4), (void)one;
        std::vector<uint8_t> row(rowBytes, rowBytes + kRow);
        const uint16_t n1 = 1;
        memcpy(row.data(), &a.key, 4), memcpy(row.data() + 8, &a.key, 4);
        memcpy(row.data() + 0x20, &a.tree, sizeof(a.tree)), memcpy(row.data() + 0x28, &n1, 2), memcpy(row.data() + 0x2A, &n1, 2);
        memset(row.data() + 0x30, 0, 12);  // the second list: none unless LIKE's award has one to copy from
        if (hasFlags) {
            uint8_t* fl = a.unlock + 0x30;
            memcpy(fl, flags, 36);
            memcpy(a.unlock, entry, 24), memcpy(a.unlock, &a.item, 4), memcpy(a.unlock + 8, &fl, sizeof(fl));  // LIKE's entry, with the new item's key and our copy of the flags
            memcpy(row.data() + 0x30, &a.unlock, sizeof(a.unlock)), memcpy(row.data() + 0x38, &n1, 2), memcpy(row.data() + 0x3A, &n1, 2);
        }
        extra.push_back({a.key, std::move(row)});
    }
    std::sort(extra.begin(), extra.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    const uint32_t total = count + static_cast<uint32_t>(extra.size());
    if (total > 0xFFFF) return nullptr;
    uint8_t* mem = static_cast<uint8_t*>(calloc(total + kSlack, kRow));
    if (!mem) return nullptr;
    uint32_t o = 0, e = 0;
    for (uint32_t i = 0; i < count || e < extra.size();) {
        uint32_t h = 0xFFFFFFFFu;
        if (i < count && !rd(src + static_cast<uint64_t>(i) * kRow, &h, 4)) return free(mem), nullptr;
        if (e < extra.size() && (i >= count || extra[e].first < h)) memcpy(mem + static_cast<uint64_t>(o++) * kRow, extra[e++].second.data(), kRow);
        else if (i < count && rd(src + static_cast<uint64_t>(i) * kRow, mem + static_cast<uint64_t>(o) * kRow, kRow)) o++, i++;
        else return free(mem), nullptr;
    }
    *outCount = static_cast<uint16_t>(o);
    return mem;
}
}  // namespace

// Gives the game an award that puts ITEM in the player's wardrobe where LIKE goes: NEWKEY is the joaat of the new award's id, ITEM the key of an item the game's item table has (one of its own or one
// itemInfoAdd made), LIKE the key of an item some award of the game gives (the clothing piece ITEM was copied from, say). Grant it with itemAwardGrant. Script thread.
VH_API BOOL awardAdd(uint32_t newKey, uint32_t item, uint32_t like) {
    const char* what = "awardAdd";
    if (!newKey || !item || !like) return vhLog("%s: a key can't be 0", what), FALSE;
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what)) return FALSE;
    uint8_t* mgr = manager();
    if (!mgr) return vhLog("%s: the awards manager is not there yet", what), FALSE;
    const LookupFn look = reinterpret_cast<LookupFn>(pattern(P_AWARD_LOOKUP).at);
    if (!itemInfoSwapAllowed(g_swaps)) return vhLog("%s: refused: %u table swaps this session already (each keeps an array of the whole table)", what, g_swaps), FALSE;
    if (callLookup(look, mgr, newKey)) return vhLog("%s: the game already has award 0x%08X", what, newKey), FALSE;
    if (!itemInfoHas(item)) return vhLog("%s: the game's item table has no item 0x%08X", what, item), FALSE;
    uint8_t* base = nullptr;
    uint16_t count = 0;
    if (!rd(mgr + kRecAt, &base, sizeof(base)) || !rd(mgr + kCountAt, &count, sizeof(count)) || !base || !count) return vhLog("%s: the awards table could not be read", what), FALSE;
    if (!g_origBase) g_origBase = base, g_origCount = count;
    std::vector<Added> add = g_added;
    add.push_back({newKey, item, like, nullptr, nullptr});
    uint16_t n = 0;
    uint8_t* arr = build(g_origBase, g_origCount, add, &n);
    if (!arr) return free(add.back().tree), free(add.back().unlock), vhLog("%s: could not make the new table (no award of the game gives item 0x%08X, or memory)", what, like), FALSE;
    if (!publish(mgr, arr, n, true)) return free(arr), free(add.back().tree), free(add.back().unlock), vhLog("%s: the table could not be swapped in", what), FALSE;
    g_swaps++;
    g_added = add;
    vhLog("%s: award 0x%08X now in the game's table, putting item 0x%08X in the wardrobe where 0x%08X goes (%u records, were %u)", what, newKey, item, like, n, g_origCount);
    return callLookup(look, mgr, newKey) != nullptr;
}

// Takes out an award awardAdd made, putting the game's own table back when none is left.
VH_API BOOL awardRemove(uint32_t key) {
    const char* what = "awardRemove";
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what)) return FALSE;
    auto it = std::find_if(g_added.begin(), g_added.end(), [&](const Added& a) { return a.key == key; });
    if (it == g_added.end()) return vhLog("%s: 0x%08X was not added by awardAdd", what, key), FALSE;
    uint8_t* mgr = manager();
    if (!mgr) return FALSE;
    if (!itemInfoSwapAllowed(g_swaps) && g_added.size() > 1) return vhLog("%s: refused: %u table swaps this session already (the last award can still be taken out)", what, g_swaps), FALSE;
    std::vector<Added> keep = g_added;
    keep.erase(keep.begin() + (it - g_added.begin()));
    uint16_t n = g_origCount;  // the awards kept already have their trees: build() makes none
    uint8_t* arr = keep.empty() ? g_origBase : build(g_origBase, g_origCount, keep, &n);
    if (!arr) return vhLog("%s: could not make the smaller table", what), FALSE;
    if (!publish(mgr, arr, n, false)) {
        if (arr != g_origBase) free(arr);
        return vhLog("%s: the table could not be swapped in", what), FALSE;
    }
    if (arr != g_origBase) g_swaps++;
    g_added = keep;
    vhLog("%s: 0x%08X is out; the table has %u records%s", what, key, n, keep.empty() ? " (the game's own again)" : "");
    if (keep.empty()) g_origBase = nullptr, g_origCount = 0;
    return TRUE;
}

// Whether the game's own lookup finds an award key now (the game's table or one made by awardAdd). Script thread; FALSE on an unknown build.
VH_API BOOL awardHas(uint32_t key) {
    if (!key || !onScriptThread() || !patternNeed({P_AWARD_LOOKUP, P_AWARD_MGR}).empty()) return FALSE;
    uint8_t* mgr = manager();
    return mgr && callLookup(reinterpret_cast<LookupFn>(pattern(P_AWARD_LOOKUP).at), mgr, key) != nullptr;
}

// On reload: the game's own table back. Our arrays and item trees stay allocated.
void awardDrop() {
    if (g_origBase && patternNeed({P_AWARD_MGR}).empty())
        if (uint8_t* mgr = manager()) publish(mgr, g_origBase, g_origCount, false);
    g_added.clear(), g_origBase = nullptr, g_origCount = 0;
}
