// B54 S1: an item the game knows. The game keeps its item info in one table (a manager the global the item factory reads names: records from the pointer at
// +0x58, a u16 count at +0x60, 0x68 bytes each, sorted by the u32 at the start of each record, and the game's lookup returns record + 8). itemInfoAdd
// publishes a bigger copy of that table with one more record, a copy of another item's under a new hash, and itemInfoRemove takes it out. A plugin
// reload gives the game's own table back. Nothing is touched until a plugin first asks. The game's table is never written: our copy is, and it is swapped in by the two
// fields (the base first when it grows, the count first when it shrinks, with a few spare records after the end so a reader holding the other value stays in range; each is a copy of the last record, so such a reader finds a whole one).
// What was published is never freed: the game's inventory items keep a pointer to their record in the table (giveItem on a made item stores one), so a freed copy would leave
// them pointing at freed memory. Each swap leaves one array (about 2.8 MB) allocated until the game closes, so the number of swaps is capped.
// The clean copy below is one more, made again only when the game's rows changed.
// The game's own array may have no row to spare, so a clean copy with spare rows goes in between it and ours: for about 2 ms on the first add (swapPutAt) and on a plugin reload (swapBack). When the last
// added record is taken out in play (swapOut) the clean copy stays in until a reload: the game has code that walks the whole table and may still use the longer count.
// The swap itself (TableSwap below) is shared with the awards (awards.cpp) and the prices (costs.cpp): the three tables belong to one catalogue, which the game loads and clears as a whole.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

namespace {
constexpr uint32_t kBaseAt = 0x58, kCountAt = 0x60, kCapAt = 0x62, kRecord = 0x68, kSlack = 8, kHashAt = 0x10;
constexpr unsigned kMaxSwaps = 40;  // each leaves an array of the whole table behind
constexpr uint32_t kSpare = 64;     // spare rows after the clean copy's: more than kMaxSwaps adds can make
using LookupFn = uint8_t* (*)(uint8_t* mgr, uint32_t hash);

TableSwap g_swap{"item", kBaseAt, kCountAt, kCapAt};
std::vector<TableRow> g_added;  // with their bytes, so an item stays whole when the one it was copied from is taken out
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
bool same(const void* a, const void* b, size_t n) {
    __try {
        return !memcmp(a, b, n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
const void* holder() { return pattern(P_ITEM_INFO_MGR).at; }
CatalogReadyFn readyFn() { return reinterpret_cast<CatalogReadyFn>(pattern(P_CATALOG_READY).at); }
// The catalogue is one object: the four table pointers sit in it, the item table's at +0xC80 (catalog_ready reads it there).
uint8_t* catalogRoot() { return pattern(P_ITEM_INFO_MGR).at - 0xC80; }
}  // namespace

// Whether the catalogue at ROOT is loaded, by the game's own test FN. A pure read; false when there is no root or it faults.
bool catalogReadyAt(CatalogReadyFn fn, uint8_t* root) {
    __try {
        return fn && root && fn(root);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void swapForget(TableSwap& s) { s.origBase = s.ours = nullptr, s.origCount = s.origCap = s.oursCount = 0; }

// A new array: the COUNT rows of RECORD bytes at SRC with the rows in EXTRA put in by their keys, and SPARE copies of the last row after them (a search still finds the keys in order). Null when SRC can't be read, the count would not fit or memory is short.
uint8_t* tableMerge(const uint8_t* src, uint32_t count, uint32_t record, std::vector<TableRow> extra, uint32_t spare, uint16_t* outCount) {
    std::sort(extra.begin(), extra.end(), [](const TableRow& x, const TableRow& y) { return x.key < y.key; });
    const uint32_t total = count + static_cast<uint32_t>(extra.size());
    if (total > 0xFFFF) return nullptr;
    uint8_t* mem = static_cast<uint8_t*>(calloc(total + spare, record));
    if (!mem) return nullptr;
    uint32_t o = 0, e = 0;
    for (uint32_t i = 0; i < count || e < extra.size();) {
        uint32_t h = 0xFFFFFFFFu;
        if (i < count && !rd(src + static_cast<uint64_t>(i) * record, &h, 4)) return free(mem), nullptr;
        if (e < extra.size() && (i >= count || extra[e].key < h)) memcpy(mem + static_cast<uint64_t>(o++) * record, extra[e++].bytes.data(), record);
        else if (i < count && rd(src + static_cast<uint64_t>(i) * record, mem + static_cast<uint64_t>(o) * record, record)) o++, i++;
        else return free(mem), nullptr;
    }
    for (uint32_t i = 0; o && i < spare; i++) memcpy(mem + static_cast<uint64_t>(o + i) * record, mem + static_cast<uint64_t>(o - 1) * record, record);
    *outCount = static_cast<uint16_t>(o);
    return mem;
}

// The table object the game's global at HOLDER points at now. The game makes a new one when it loads its catalogue again, and frees the old one.
uint8_t* swapManager(const void* holder) {
    uint8_t* m = nullptr;
    if (holder) rd(holder, &m, sizeof(m));
    return m;
}

// Whether our array was in and the table at MGR no longer has it: the game cleared its catalogue and loaded it again, and the array we kept as "the game's own" was freed with the old one or belongs to nothing.
// The saved values are forgotten and nothing is written. A manager that is gone or can't be read counts as that too. The log is told unless only the clean copy was in: then nothing added is lost.
bool swapLost(TableSwap& s, uint8_t* mgr) {
    if (!s.ours) return false;
    uint8_t* base = nullptr;
    if (mgr && rd(mgr + s.ptrAt, &base, sizeof(base)) && base == s.ours) return false;
    if (s.ours != s.clean) vhLog("%s table: the game has loaded its item catalogue again, so what was added to the old table is gone; add it again", s.name);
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
std::string swapBegin(TableSwap& s, uint8_t* mgr) { return swapBeginAt(s, mgr, readyFn(), catalogRoot()); }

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
    s.oursCount = back ? 0 : count;
    return true;
}

void (*g_swapWait)() = [] {  // 2 ms at least: Sleep alone may come back sooner
    LARGE_INTEGER hz{}, from{}, now{};
    QueryPerformanceFrequency(&hz), QueryPerformanceCounter(&from);
    do Sleep(2), QueryPerformanceCounter(&now);
    while ((now.QuadPart - from.QuadPart) * 1000 < 2 * hz.QuadPart);
};

// Right before the writes: "" when HOLDER still points at MGR and the table there has the count it should have, else why not. A table with another array is left to swapPublish.
static std::string swapStale(const TableSwap& s, const void* holder, uint8_t* mgr, bool anyCount) {
    if (!mgr || swapManager(holder) != mgr) return "the game has just loaded its item catalogue again; try again once the game is loaded";
    uint8_t* base = nullptr;
    uint16_t count = 0;
    if (!rd(mgr + s.ptrAt, &base, sizeof(base)) || !rd(mgr + s.countAt, &count, sizeof(count))) return std::string("the ") + s.name + " table could not be read";
    const uint16_t want = s.ours ? s.oursCount : s.origCount;
    if (!anyCount && base == (s.ours ? s.ours : s.origBase) && count != want)
        return std::string("something else changed the ") + s.name + " table: it has " + std::to_string(count) + " records, and it had " + std::to_string(want);
    return "";
}

// Whether s.clean holds the game's rows as they are now, with spare ones after them; made here when it doesn't. False when the rows can't be read or memory is short.
static bool cleanReady(TableSwap& s, uint32_t record) {
    if (!s.clean || s.cleanCount != s.origCount || !same(s.clean, s.origBase, static_cast<size_t>(s.origCount) * record))
        s.clean = tableMerge(s.origBase, s.origCount, record, {}, kSpare, &s.cleanCount);  // an older one stays allocated: a reader may be in it
    return s.clean != nullptr;
}

// swapPublish for one of the catalogue's tables. MGR was read from HOLDER before ARR was made, which takes long enough for the game to load its catalogue again: HOLDER is read again here, and an add asks
// again whether the catalogue is loaded. "" when ARR is in, else why not.
// The first add: a reader that took the game's own array and then our bigger count would read past its end. So the clean copy goes in first with the game's count, and ARR about 2 ms later: long
// enough for a reader to be done with the game's array (a judgement, nothing tells us). When the checks after the wait fail, ARR isn't written and the clean copy stays in: it has the game's rows, the next add
// grows from it unless something else changed the count, and a reload gives the game's own array back.
std::string swapPutAt(TableSwap& s, const void* holder, uint8_t* mgr, uint8_t* arr, uint16_t count, bool grows, uint32_t record, CatalogReadyFn ready, uint8_t* root) {
    const auto check = [&]() -> std::string {
        if (grows && !catalogReadyAt(ready, root)) return "the game's item catalogue is loading again; try again once the game is loaded";
        return swapStale(s, holder, mgr, false);
    };
    const bool first = grows && !s.ours;
    if (first && !cleanReady(s, record)) return std::string("no copy of the ") + s.name + " table could be made (it can't be read, or memory is short)";
    if (std::string why = check(); !why.empty()) return why;
    if (first) {
        if (!swapPublish(s, mgr, s.clean, s.origCount, true)) return "the table could not be swapped in";
        g_swapWait();
        if (std::string why = check(); !why.empty()) {
            if (swapManager(holder) != mgr) swapForget(s);  // the table object with the clean copy in it is gone
            return why;
        }
    }
    return swapPublish(s, mgr, arr, count, grows) ? "" : "the table could not be swapped in";
}
std::string swapPut(TableSwap& s, const void* holder, uint8_t* mgr, uint8_t* arr, uint16_t count, bool grows, uint32_t record) {
    return swapPutAt(s, holder, mgr, arr, count, grows, record, grows ? readyFn() : nullptr, grows ? catalogRoot() : nullptr);
}

// The last added row is taken out: the clean copy goes in and stays. A reader that still holds our count meets its spare rows, however long it takes, and the next add grows from it with no wait. With no memory for
// a clean copy the game's own array goes back at once. "" when what was added is out, else why not, with nothing written.
std::string swapOut(TableSwap& s, const void* holder, uint8_t* mgr, uint32_t record) {
    if (!s.ours) return "nothing of ours is in";
    const bool clean = cleanReady(s, record);
    if (std::string why = swapStale(s, holder, mgr, false); !why.empty()) return why;
    if (swapLost(s, mgr)) return "";  // the game loaded a new table: ours went with the old one
    return swapPublish(s, mgr, clean ? s.clean : s.origBase, s.origCount, false) ? "" : "the table could not be swapped in";
}

// A plugin reload: the game's own array back, also when something else changed the count. A reader that still holds our count would read past the end of the game's array, so the clean copy goes in first (it may be in
// already), and the game's array about 2 ms later. With no memory for a clean copy the game's array goes back at once. "" when ours is out, else why not, with nothing written.
std::string swapBack(TableSwap& s, const void* holder, uint8_t* mgr, uint32_t record) {
    if (!s.ours) return "nothing of ours is in";
    const bool clean = s.ours == s.clean || cleanReady(s, record);
    if (std::string why = swapStale(s, holder, mgr, true); !why.empty()) return why;
    if (swapLost(s, mgr)) return "";  // the game loaded a new table: ours went with the old one
    if (clean) {
        if (!swapPublish(s, mgr, s.clean, s.origCount, false)) return "the table could not be swapped in";
        g_swapWait();
        if (swapManager(holder) != mgr) return vhLog("%s table: the game loaded its item catalogue again while ViceHook gave the old one back", s.name), swapForget(s), "";
    }
    if (swapPublish(s, mgr, s.origBase, s.origCount, false)) return "";
    if (!clean) return "the table could not be swapped in";
    if (s.ours) vhLog("%s table: the game's own array could not be put back: a copy of it stays in", s.name);
    return "";
}

// The game's own count and capacity, for the log: once a session for each table, after its first add. "" from then on.
std::string swapSizes(TableSwap& s) {
    if (std::exchange(s.told, true)) return "";
    return std::string("the game's own ") + s.name + " table has " + std::to_string(s.origCount) + " records and room for " + std::to_string(s.origCap);
}

// Whether another table swap is allowed after SWAPS (kMaxSwaps in all): the 41st is refused.
bool itemInfoSwapAllowed(unsigned swaps) { return swaps < kMaxSwaps; }

// Gives the game an item by copying another's record: NEWKEY is the joaat of the new item's id, CLONEKEY the one it is copied from (an item the game has). Script thread.
VH_API BOOL itemInfoAdd(uint32_t newKey, uint32_t cloneKey) {
    const char* what = "itemInfoAdd";
    if (!newKey || !cloneKey) return vhLog("%s: a key can't be 0", what), FALSE;
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what, true)) return FALSE;
    uint8_t* mgr = swapManager(holder());
    if (const std::string why = swapBegin(g_swap, mgr); !why.empty()) return vhLog("%s: refused: %s", what, why.c_str()), FALSE;
    if (!g_swap.ours) g_added.clear();  // the game loaded its catalogue again: what was added went with the old table
    const LookupFn look = reinterpret_cast<LookupFn>(pattern(P_ITEM_INFO_LOOKUP).at);
    if (!itemInfoSwapAllowed(g_swaps)) return vhLog("%s: refused: %u table swaps this session already (each keeps an array of the whole table)", what, g_swaps), FALSE;
    if (callLookup(look, mgr, newKey)) return vhLog("%s: the game already has item 0x%08X", what, newKey), FALSE;
    const uint8_t* info = callLookup(look, mgr, cloneKey);
    TableRow row{newKey, std::vector<uint8_t>(kRecord)};
    if (!info || !rd(info - 8, row.bytes.data(), kRecord)) return vhLog("%s: the game has no item 0x%08X to copy", what, cloneKey), FALSE;
    memcpy(row.bytes.data(), &newKey, 4), memcpy(row.bytes.data() + kHashAt, &newKey, 4);
    std::vector<TableRow> add = g_added;
    add.push_back(std::move(row));
    uint16_t n = 0;
    uint8_t* arr = tableMerge(g_swap.origBase, g_swap.origCount, kRecord, add, kSlack, &n);
    if (!arr) return vhLog("%s: could not make the new table (it is full, or memory)", what), FALSE;
    if (const std::string why = swapPut(g_swap, holder(), mgr, arr, n, true, kRecord); !why.empty()) return free(arr), vhLog("%s: refused: %s", what, why.c_str()), FALSE;
    if (const std::string line = swapSizes(g_swap); !line.empty()) vhLog("%s: %s", what, line.c_str());
    g_swaps++;
    g_added = add;
    vhLog("%s: item 0x%08X now in the game's table as a copy of 0x%08X (%u records, were %u)", what, newKey, cloneKey, n, g_swap.origCount);
    return callLookup(look, mgr, newKey) != nullptr;
}

// Takes out an item itemInfoAdd made. With none left the clean copy of the game's table is in.
VH_API BOOL itemInfoRemove(uint32_t key) {
    const char* what = "itemInfoRemove";
    if (!onScriptThread()) return vhLog("%s: refused: script thread only", what), FALSE;
    if (!ready(what, false)) return FALSE;
    uint8_t* mgr = swapManager(holder());
    swapLost(g_swap, mgr);
    if (!g_swap.ours) g_added.clear();
    auto it = std::find_if(g_added.begin(), g_added.end(), [&](const TableRow& a) { return a.key == key; });
    if (it == g_added.end()) return vhLog("%s: 0x%08X was not added by itemInfoAdd", what, key), FALSE;
    if (!itemInfoSwapAllowed(g_swaps) && g_added.size() > 1) return vhLog("%s: refused: %u table swaps this session already (the last item can still be taken out)", what, g_swaps), FALSE;
    std::vector<TableRow> keep = g_added;
    keep.erase(keep.begin() + (it - g_added.begin()));
    uint16_t n = g_swap.origCount;
    uint8_t* arr = keep.empty() ? nullptr : tableMerge(g_swap.origBase, g_swap.origCount, kRecord, keep, kSlack, &n);
    if (!arr && !keep.empty()) return vhLog("%s: could not make the smaller table", what), FALSE;
    if (const std::string why = keep.empty() ? swapOut(g_swap, holder(), mgr, kRecord) : swapPut(g_swap, holder(), mgr, arr, n, false, kRecord); !why.empty())
        return free(arr), vhLog("%s: refused: %s", what, why.c_str()), FALSE;
    if (!keep.empty()) g_swaps++;
    g_added = keep;
    vhLog("%s: 0x%08X is out; the table has %u records%s", what, key, n, keep.empty() ? " (none added is left)" : "");
    return TRUE;
}

// Whether the game's own lookup finds an item key now (the game's table or one made by itemInfoAdd). Script thread; FALSE on an unknown build.
VH_API BOOL itemInfoHas(uint32_t key) {
    if (!key || !onScriptThread() || !patternNeed({P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR}).empty()) return FALSE;
    uint8_t* mgr = swapManager(holder());
    return mgr && callLookup(reinterpret_cast<LookupFn>(pattern(P_ITEM_INFO_LOOKUP).at), mgr, key) != nullptr;
}

// On reload: the game's own table back. Our arrays stay allocated: items the game made from them point into them.
void itemInfoDrop() {
    if (g_swap.ours)
        if (const std::string why = swapBack(g_swap, holder(), swapManager(holder()), kRecord); !why.empty()) vhLog("item table: not given back: %s", why.c_str());
    swapForget(g_swap), g_added.clear();
}
