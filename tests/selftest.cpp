// Offline checks, no game code runs:
//   selftest.exe                                   the console's argument parser and the name table
//   selftest.exe <path>\game_scarlett_master.exe   also the native scan against a game dump (maps
//                                                  the exe as an image, binds natives by id as in game)
#include "../src/core.cpp"
#include "../src/shoplist.h"
#include "../src/modfiles.h"
#include "../src/bonetable.h"
#include "../src/labeltable.h"
#include "../src/ttpf.h"
#include "../src/pauselayout.h"
#include "../src/phonelayout.h"
#include "callorder.h"
#include "gaps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <thread>

// t_failNew = n: this thread's n-th operator new from here throws, once. 0: none does. -1: every one does until it is 0 again.
static thread_local int t_failNew;
void* operator new(size_t n) {
    if (t_failNew && (t_failNew < 0 || !--t_failNew)) throw std::bad_alloc();
    if (void* p = malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { free(p); }

namespace {

int g_failed;

// %TEMP%\vh-selftest-<pid>\name: two selftests at once (worktrees side by side) must not share a file.
std::wstring scratch(const wchar_t* name) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"vh-selftest-" + std::to_wstring(GetCurrentProcessId());
    static bool swept = false;  // earlier runs' folders, whose process is gone (this run's copies of ViceHook.dll stay loaded)
    for (std::error_code e; !swept; swept = true)
        for (auto& d : std::filesystem::directory_iterator(tmp, e)) {
            const std::wstring n = d.path().filename().wstring();
            if (n.rfind(L"vh-selftest-", 0) != 0) continue;
            HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, wcstoul(n.c_str() + 12, nullptr, 10));
            const bool running = p && WaitForSingleObject(p, 0) == WAIT_TIMEOUT;
            if (p) CloseHandle(p);
            if (!running) std::filesystem::remove_all(d.path(), e);
        }
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\" + name;
}

void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}

// Makes a piece of the mapped exe writable, as a private copy. That needs memory, so it can fail: say so, don't write to it.
bool writableCopy(void* at, size_t n, DWORD* old) {
    if (VirtualProtect(at, n, PAGE_WRITECOPY, old)) return true;
    printf("  can't make %zu bytes at %p writable: error %lu\n", n, at, GetLastError());
    return false;
}

uint64_t f32(float f) {
    uint32_t b;
    memcpy(&b, &f, 4);
    return b;
}

// For the length of a test: this thread is the script thread, as a plugin's fiber or keyboard handler would be.
struct OnScriptThread {
    DWORD was = g_tickThread;
    OnScriptThread() { g_tickThread = GetCurrentThreadId(); }
    ~OnScriptThread() { g_tickThread = was; }
};

// f(), or -99 when it faults: a missing guard is then a FAIL and not the end of the selftest.
template <class F> int guarded(F f) {
    __try {
        return f();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -99;
    }
}

void fakeWatcher(uint64_t, const uint64_t* args, int argc, const uint64_t* ret);

// The lists behind shopItemAdd (src/shoplist.h) on made-up shop records.
void shopListTests() {
    using namespace shoplist;
    struct Record {
        uint32_t key = 7, before = 0x1111;
        const Pair* list = nullptr;
        uint16_t count = 0, capacity = 9;
        uint32_t after = 0x2222;
    };
    static_assert(offsetof(Record, list) == kListAt && offsetof(Record, count) == kCountAt && offsetof(Record, capacity) == 0x12 && kCapacityAt == 0x12 && sizeof(Record) == 24, "a shop's record");
    auto is = [](const Pair* at, std::initializer_list<uint32_t> items) {  // the items at AT, each under category item + 1000
        size_t i = 0;
        bool ok = true;
        for (uint32_t k : items) ok = ok && at[i].item == k && at[i].category == k + 1000, i++;
        return ok;
    };
    auto pair = [](uint32_t k) { return Pair{k, k + 1000}; };
    auto out = [](ShopLists& l, uint32_t shop, uint32_t item, uint32_t category) {  // remove, with "absent" for an item that isn't there
        bool found = false;
        const std::string why = l.remove(shop, item, category, &found);
        return why.empty() && !found ? std::string("absent") : why;
    };
    auto says = [](const std::string& why, const char* part) { return why.find(part) != std::string::npos; };
    const char *lost = "loaded its shop lists again", *unwritable = "could not be swapped in", *odd = "capacity is smaller", *unreadable = "could not be read";
    const std::vector<Pair> own = {pair(1), pair(2)};
    Record r;
    r.list = own.data(), r.count = 2;
    auto* at = reinterpret_cast<uint8_t*>(&r);
    auto here = [&](uint32_t k) { return k == 7 ? at : nullptr; };
    // SAFE: what the first change shows a reader during its wait, and the capacity in every wait
    int waits = 0;
    bool safe = false;
    ShopLists t(here, 500, [&] {
        if (!waits++) safe = r.count == 2 && r.list != own.data() && is(r.list, {1, 2});
        safe = safe && !r.capacity;
    });

    expect(t.add(7, pair(3)).empty() && r.count == 3 && is(r.list, {1, 2, 3}) && r.list != own.data() && waits == 1 && safe,
           "B90: a shop's first change: the new list is in before its count, with a wait between, as the game's own has no spare room");
    // The fault: the list grew in place, so the old one was freed while a reader could still hold it
    const Pair* held = r.list;
    std::vector<const Pair*> seen = {held};
    bool added = true, fresh = true, room = true;
    for (uint32_t k = 4; k < 204; k++) {
        added = added && t.add(7, pair(k)).empty() && r.count == k;
        fresh = fresh && std::find(seen.begin(), seen.end(), r.list) == seen.end();
        room = room && !r.list[r.count].item && !r.list[r.count + kSpare - 1].item;
        seen.push_back(r.list);
    }
    bool kept = true;
    for (size_t i = 0; i < seen.size(); i++) kept = kept && is(seen[i], {1, 2, 3}) && seen[i][i + 2].item == i + 3 && !seen[i][i + 3].item;
    expect(added && fresh && kept && is(held, {1, 2, 3}), "B90: a reader that holds a shop's old list over 200 more adds still reads its pairs");
    // The first list has room for 67, so the 68th item waits, and then every 65th
    expect(room && waits == 4, "B90: every list has 64 spare pairs after its end, so only one add in 65 needs a wait");
    uint32_t ownCount = 0, ownCapacity = 0;
    expect(!r.capacity && t.own(7, &ownCount, &ownCapacity) && ownCount == 2 && ownCapacity == 9 && !t.own(8, &ownCount, &ownCapacity), "B90: a shop's capacity is 0 while a list made here is in, so a clear doesn't free it");
    const unsigned made = t.made();
    expect(made == 201 && t.add(7, pair(50)).empty() && t.made() == made && r.count == 203, "B90: a pair that is in the list already makes no new list");
    expect(out(t, 7, 999, 0) == "absent" && out(t, 7, 50, 1) == "absent" && t.made() == made, "B90: nor does one that isn't there to take out");
    expect(out(t, 7, 1, 1001).empty() && r.count == 202 && is(r.list, {2, 3}) && is(held, {1, 2, 3}), "B90: one of the game's own items out, the old lists as they were");
    expect(t.drop() == 0 && r.list == own.data() && r.count == 2 && waits == 5 && safe && !t.changed(7), "B90: a drop gives the shop the game's own list back, its capacity after the wait");
    expect(is(own.data(), {1, 2}) && r.before == 0x1111 && r.after == 0x2222 && r.capacity == 9, "B90: with its capacity, and the game's own list and the rest of the record are never written");

    // Fewer items than the game's own list, and the cap
    waits = 0;
    ShopLists u(here, 2, [&] { waits++; });
    expect(out(u, 7, 1, 0).empty() && r.count == 1 && is(r.list, {2}) && u.add(7, pair(1)).empty() && is(r.list, {2, 1}) && r.list != own.data(), "B90: a shorter list");
    const Pair* two = r.list;
    expect(out(u, 7, 1, 0).empty() && u.made() == 2 && says(u.add(7, pair(8)), "as many changes") && is(r.list, {2}) && r.count == 1, "B90: at the cap an add is refused and the list stays");
    expect(u.add(7, pair(1)).empty() && r.list == two && r.count == 2 && out(u, 7, 1, 0).empty() && u.made() == 2, "B90: the same item in and out again uses the lists made before, also at the cap");
    expect(out(u, 7, 2, 0).empty() && r.count == 0 && u.made() == 3, "B90: at the cap an item can still be taken out");
    expect(u.drop() == 0 && r.list == own.data() && r.count == 2 && waits == 0, "B90: a drop works at the cap, and lists with room enough need no wait");
    ShopLists v(here, 1, [] {});
    expect(v.add(7, pair(3)).empty() && out(v, 7, 3, 0).empty() && r.list == own.data() && r.count == 2 && r.capacity == 9 && !v.changed(7) && v.made() == 1,
           "B90: what was added can be taken out at the cap: the game's own list goes back");

    // A reader between its two reads while several changes go by. HELD has every list with its room and every count that were in since the last wait: the
    // largest count must fit the smallest room.
    {
        const std::vector<Pair> three = {pair(1), pair(2), pair(3)};
        Record q;
        q.list = three.data(), q.count = 3;
        uint32_t room = 3, most = 3;
        int n = 0;
        auto roomNow = [&] {  // of the list that is in, not from the count: in an add's wait that is still the old one
            uint32_t k = 0;
            while (q.list != three.data() && q.list[k].item) k++;
            return q.list == three.data() ? 3u : k + kSpare;
        };
        bool fits = true;
        auto see = [&] {
            room = std::min(room, roomNow()), most = std::max<uint32_t>(most, q.count);
            fits = fits && most <= room;
        };
        ShopLists z([&](uint32_t) { return reinterpret_cast<uint8_t*>(&q); }, 999, [&] {
            n++, see();
            room = roomNow(), most = q.count;
        });
        // One of the game's out, two in: the last add makes the count larger than the game's own list
        fits = fits && out(z, 7, 1, 0).empty(), see();
        fits = fits && z.add(7, pair(4)).empty(), see();
        const int before = n;
        fits = fits && z.add(7, pair(5)).empty(), see();
        expect(fits && before == 0 && n == 1 && q.count == 4, "B90: one item out and two in: a wait before the count is larger than the game's own list");
        // The count was 4 a moment ago when the game's own list of 3 goes back
        fits = fits && out(z, 7, 5, 0).empty(), see();
        fits = fits && out(z, 7, 4, 0).empty(), see();
        const int then = n;
        fits = fits && z.drop() == 0, see();
        expect(fits && then == 1 && n == 2 && q.list == three.data() && q.count == 3, "B90: a drop after a longer list waits, also when the count now is small enough");
        // Many in a row, up and down
        for (uint32_t k = 10; k < 160; k++) fits = fits && z.add(7, pair(k)).empty(), see();
        for (uint32_t k = 10; k < 160; k++) fits = fits && out(z, 7, k, 0).empty(), see();
        expect(fits && q.list == three.data() && q.count == 3 && !z.changed(7), "B90: 150 items in and out again: no count ever larger than a list a reader may hold");

        // A count something else wrote: a reader may hold that one too
        int sleeps = 0;
        bool write = false;
        ShopLists f([&](uint32_t) { return reinterpret_cast<uint8_t*>(&q); }, 99, [&] {
            sleeps++;
            if (write) q.count = 9, write = false;
        });
        out(f, 7, 3, 0), q.count = 9;
        expect(!sleeps && f.add(7, pair(3)).empty() && sleeps == 1 && q.list == three.data() && q.count == 3, "B90: after a count from something else there is a wait before the game's own list goes back");
        f.add(7, pair(4)), sleeps = 0, write = true;
        expect(f.drop() == 0 && sleeps == 1 && q.list == three.data() && q.count == 3, "B90: a count something else writes in a drop's wait is put right");
    }

    // A write that fails: the list's pointer is at the end of a page that can only be read for a while, the count at the start of the next one
    {
        const std::vector<Pair> three = {pair(1), pair(2), pair(3)};
        auto* pages = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        uint8_t* rec = pages + 0x1000 - kCountAt;
        auto list = [&] { return *reinterpret_cast<const Pair**>(rec + kListAt); };
        auto count = [&] { return *reinterpret_cast<uint16_t*>(rec + kCountAt); };
        auto lock = [&](bool on) { DWORD old = 0; VirtualProtect(pages, 0x1000, on ? PAGE_READONLY : PAGE_READWRITE, &old); };
        *reinterpret_cast<const Pair**>(rec + kListAt) = three.data(), *reinterpret_cast<uint16_t*>(rec + kCountAt) = 3;
        int sleeps = 0;
        ShopLists f([&](uint32_t) { return rec; }, 99, [&] { sleeps++; });
        bool ok = f.add(7, pair(4)).empty() && sleeps == 1;
        const Pair* four = list();
        lock(true);
        ok = ok && says(out(f, 7, 4, 0), unwritable) && list() == four && count() == 4 && sleeps == 1;
        const bool left = f.drop() == 1 && f.changed(7) && list() == four && count() == 4;
        lock(false), sleeps = 0;
        expect(ok && left, "B90: a list that can't be written: the old one stays with its count, and a drop still knows the shop");
        expect(out(f, 7, 4, 0).empty() && sleeps == 1 && list() == three.data() && count() == 3, "B90: the next try waits again: a reader may hold the count that was put back");
        // The first change of a shop: its capacity is 0 for a moment and has to come back
        auto capacity = [&] { return *reinterpret_cast<uint16_t*>(rec + kCapacityAt); };
        *reinterpret_cast<uint16_t*>(rec + kCapacityAt) = 5;
        lock(true);
        expect(says(f.add(7, pair(6)), unwritable) && !f.changed(7) && list() == three.data() && count() == 3 && capacity() == 5, "B90: a first change that can't be written leaves the game's list, count and capacity");
        lock(false);
        expect(f.add(7, pair(6)).empty() && !capacity() && out(f, 7, 6, 0).empty() && list() == three.data() && capacity() == 5, "B90: and the next try works");
        *reinterpret_cast<uint16_t*>(rec + kCapacityAt) = 2;
        expect(says(f.add(7, pair(6)), odd) && says(out(f, 7, 1, 0), odd) && list() == three.data() && count() == 3 && capacity() == 2, "B90: a capacity smaller than the count: not the known layout, so nothing is written");
        // The first swap of a change works and the second one doesn't
        *reinterpret_cast<uint16_t*>(rec + kCapacityAt) = 5;
        ShopLists h([&](uint32_t) { return rec; }, 99, [&] { lock(true); });
        expect(says(h.add(7, pair(6)), unwritable) && list() != three.data() && is(list(), {1, 2, 3}) && count() == 3 && !capacity() && h.changed(7),
               "B90: a change that stops halfway and can't be put back: our list with the old count, and the shop stays known");
        lock(false);
        expect(h.drop() == 0 && list() == three.data() && count() == 3 && capacity() == 5 && !h.changed(7), "B90: so a drop gives the game's own list back");
        lock(false);
        VirtualFree(pages, 0, MEM_RELEASE);
    }

    // The game's own list in with a smaller count: the record goes away in the wait of a drop, and comes back as it was
    {
        std::vector<Pair> many;
        for (uint32_t k = 1; k <= 200; k++) many.push_back(pair(k));
        Record q;
        q.list = many.data(), q.count = 200, q.capacity = 210;
        bool away = false, leaves = false;
        ShopLists b([&](uint32_t) { return away ? nullptr : reinterpret_cast<uint8_t*>(&q); }, 999, [&] { away = away || leaves; });
        bool ok = true;
        for (uint32_t k = 11; k <= 200; k++) ok = ok && out(b, 7, k, 0).empty();
        ok = ok && q.count == 10 && q.list != many.data();
        leaves = true;
        ok = ok && b.drop() == 1 && b.changed(7) && q.list == many.data() && q.count == 10;
        away = leaves = false;
        expect(ok && b.drop() == 0 && !b.changed(7) && q.list == many.data() && q.count == 200 && q.capacity == 210, "B90: a drop that stops halfway is finished by the next one, with the game's own count");
        // The same, but the game loads its lists again meanwhile and the new one is in the old one's place
        ok = true;
        for (uint32_t k = 200; k > 100; k--) ok = ok && out(b, 7, k, 0).empty();
        leaves = true;
        ok = ok && b.drop() == 1 && q.list == many.data() && q.count == 100;
        away = leaves = false, q.count = 200;
        expect(ok && b.add(7, pair(300)).empty() && q.count == 201 && q.list[200].item == 300 && b.drop() == 0 && q.list == many.data() && q.count == 200,
               "B90: a new list in the place of the old one, with its count, is taken as the game made it");

        // A count something else wrote, seen by a call that changes nothing: the wait still comes
        int sleeps = 0;
        const std::vector<Pair> three = {pair(1), pair(2), pair(3)};
        q.list = three.data(), q.count = 3, q.capacity = 3;
        ShopLists c([&](uint32_t) { return reinterpret_cast<uint8_t*>(&q); }, 99, [&] { sleeps++; });
        ok = out(c, 7, 3, 0).empty();
        q.count = 9;
        ok = ok && c.add(7, pair(1)).empty() && q.count == 2 && !sleeps;
        expect(ok && c.drop() == 0 && sleeps == 1 && q.list == three.data() && q.count == 3, "B90: a count from something else is remembered, also by an add with nothing to do");

        // The largest list there can be
        std::vector<Pair> most;
        for (uint32_t k = 1; k < 0xFFFF; k++) most.push_back(pair(k));
        q.list = most.data(), q.count = 0xFFFE, q.capacity = 0xFFFE;
        ShopLists e([&](uint32_t) { return reinterpret_cast<uint8_t*>(&q); }, 99, [] {});
        ok = e.add(7, pair(0xFFFF)).empty() && q.count == 0xFFFF && q.list[0xFFFE].item == 0xFFFF && says(e.add(7, pair(0x10000)), "full") && q.count == 0xFFFF;
        expect(ok && e.drop() == 0 && q.list == most.data() && q.count == 0xFFFE && q.capacity == 0xFFFE, "B90: 65535 pairs fit and one more is refused");
    }

    // The game loaded its lists again
    const std::vector<Pair> other = {pair(5)};
    ShopLists w(here, 9, [] {});
    w.add(7, pair(3));
    r.list = other.data(), r.count = 1;
    expect(w.add(7, pair(6)).empty() && is(r.list, {5, 6}), "B90: the game's new list is taken as it is, and the next change goes in it");
    r.list = own.data(), r.count = 2;
    expect(w.drop() == 1 && r.list == own.data() && r.count == 2, "B90: a drop leaves a list that isn't ours alone");
    bool gone = false;
    ShopLists g([&](uint32_t) { return gone ? nullptr : at; }, 9, [] {});
    g.add(7, pair(3)), gone = true;
    const bool stays = g.drop() == 1 && g.changed(7) && says(g.add(7, pair(4)), unreadable);
    gone = false;
    expect(stays && g.drop() == 0 && !g.changed(7) && r.list == own.data() && r.count == 2, "B90: a shop that is gone stays known, and gets its own list back when it is there again");
    // In a wait: of an add, of a drop, and with the whole catalogue in another place, the old record still holding our list
    r.list = own.data(), r.count = 2;
    ShopLists x(here, 9, [&] { r.list = other.data(), r.count = 1; });
    expect(says(x.add(7, pair(3)), lost) && r.list == other.data() && r.count == 1 && !x.changed(7), "B90: a list the game loads during the wait is left alone");
    r.list = own.data(), r.count = 2;
    bool loads = false;
    r.capacity = 9;
    ShopLists d(here, 9, [&] { if (loads) r.list = other.data(), r.count = 1, r.capacity = 4; });
    d.add(7, pair(3)), loads = true;
    expect(d.drop() == 1 && r.list == other.data() && r.count == 1 && r.capacity == 4 && !d.changed(7), "B90: also in a drop's wait, with the capacity the game gave it");
    r.list = own.data(), r.count = 2;
    Record moved;
    moved.list = other.data(), moved.count = 1;
    bool elsewhere = false;
    ShopLists m([&](uint32_t) { return reinterpret_cast<uint8_t*>(elsewhere ? &moved : &r); }, 9, [&] { elsewhere = true; });
    expect(says(m.add(7, pair(3)), lost) && r.count == 2 && moved.list == other.data() && moved.count == 1 && !m.changed(7), "B90: a record that moved during the wait: nothing more is written to the old one");

    // A shop with no list, one whose list can't be read, and a count something else changed
    Record none;
    auto* noneAt = reinterpret_cast<uint8_t*>(&none);
    ShopLists full([&](uint32_t) { return noneAt; }, 0, [] {});
    expect(says(full.add(8, pair(1)), "as many changes") && !none.list && !none.count && none.capacity == 9 && !full.made(), "B90: a shop with no list at the cap: refused, and nothing is written");
    ShopLists y([&](uint32_t k) { return k == 8 ? noneAt : nullptr; }, 9, [] {});
    expect(y.add(8, pair(1)).empty() && none.count == 1 && is(none.list, {1}) && out(y, 8, 1, 0).empty() && !y.changed(8) && !none.count && !none.capacity && none.list && !none.list[0].item,
           "B90: a shop with no list at all: it has an empty one of ours afterwards, which a clear doesn't free");
    none.list = nullptr, none.count = 4;
    expect(says(y.add(8, pair(1)), unreadable) && says(y.add(9, pair(1)), unreadable) && !none.list && none.count == 4, "B90: a list that can't be read is refused");
    none.count = 0;
    y.add(8, pair(1)), none.count = 9;
    expect(y.add(8, pair(2)).empty() && none.count == 2 && is(none.list, {1, 2}) && y.drop() == 0 && !none.count, "B90: a count something else changed: the next change puts it right");
}

// The exports for the script thread only refuse a call from any other: they change state the tick owns.
void offThreadTests() {
    VhPad pad;
    memset(&pad, 0xAB, sizeof(pad));
    VhFlow fl{1, 1, 1, 1};
    char out[64] = "";
    expect(holdGameSaves(10000) == 0xFFFFFFFFu && !nativeWatch(0x1111, &fakeWatcher) && !setHookKey(VH_KEY_RELOAD, 'R') &&
               !getPadState(&pad) && pad.buttons == 0 && pad.thumbRY == 0,
           "off the script thread: holdGameSaves, nativeWatch, setHookKey and getPadState refuse (pad all zero)");
    expect(!addStoryCash() && !getFlowState(&fl) && !fl.running && !setFlowRunning(TRUE) &&
               getFlowActiveNodes(nullptr, 0) == -1 && flowRun("arm clear", out, sizeof(out)) == 0 &&
               strstr(out, "script thread") && getVehicleParts(Entity{1, 1}, nullptr, 0) == -1 &&
               !addVehiclePart(Entity{1, 1}, 1) && !removeVehiclePart(Entity{1, 1}, 1),
           "off the script thread: the story, flow and vehicle part exports refuse");
}

void parserTests() {
    indexTable();
    auto look = [](const std::string& w, char t, uint64_t out[2]) {
        if (w == "me" && t == 'e') return out[0] = 1, out[1] = 2, true;
        if (w == "$1") return out[0] = 7, out[1] = 8, true;
        return false;
    };
    auto cells = [&](const char* params, const char* line, std::vector<uint64_t> want) {
        std::vector<uint64_t> got;
        std::string err;
        bool ok = consoleArgs(params, consoleTokens(line), 1, look, got, err) && got == want;
        expect(ok, line);
    };
    auto fails = [&](const char* params, const char* line) {
        std::vector<uint64_t> got;
        std::string err;
        bool failed = !consoleArgs(params, consoleTokens(line), 1, look, got, err) && !err.empty();
        expect(failed, (std::string(line) + " is refused: " + err).c_str());
    };
    int even = 0;
    for (unsigned i = 0; i < 8; i++) even += consoleScratch(i) % 16 == 0;
    expect(even == 8, "the console's &0 to &7 start on a 16-byte boundary");
    cells("iii", "SET_CLOCK_TIME 12 0 0", {12, 0, 0});
    cells("iii", "SET_CLOCK_TIME(12, 0, 0)", {12, 0, 0});
    cells("i", "X -1", {0xFFFFFFFFull});
    cells("h", "X \"adder\"", {0xB779A091ull});
    cells("h", "X 0xB779A091", {0xB779A091ull});
    cells("h", "X 0x6B13B6B43F959856", {0x6B13B6B43F959856ull});  // a 64-bit model key stays whole
    cells("i", "X 0x6B13B6B43F959856", {0x3F959856ull});
    cells("f", "X 1.5", {f32(1.5f)});
    cells("f", "X 2", {f32(2.f)});
    cells("eb", "X me false", {1, 2, 0});
    cells("eb", "X 0 on", {0, 0, 1});
    cells("e", "X 1f:2a", {0x1f, 0x2a});
    cells("vf", "X 1 2 3 4", {f32(1.f) | f32(2.f) << 32, f32(3.f), f32(4.f)});
    cells("vf", "X $1 2", {7, 8, f32(2.f)});
    cells("a", "X 0x7FFFFFFFFFFFFFFF", {0x7FFFFFFFFFFFFFFFull});
    cells("a", "X 1.5f", {f32(1.5f)});
    fails("ii", "X 1");
    fails("i", "X 1 2");
    fails("f", "X abc");
    fails("v", "X 1 2");
    fails("e", "X somebody");
    uint64_t c[3] = {5, 1, 0xFFFFFFFF};
    expect(formatCells("ibi", c, 3) == "5, true, -1", "formatCells ibi");
    uint64_t key = 0x6B13B6B43F959856ull;
    expect(formatCells("h", &key, 1) == "0x6B13B6B43F959856", "formatCells shows a 64-bit model key whole");
    expect(formatCells("i", c, 3) == "5, 1, 0xFFFFFFFF", "formatCells: cells that don't fit the types show raw");
    expect(!mapMarkerMove(5, Vector3{}) && !mapMarkerRemove(5) && !mapMarkerName(5, 1), "map markers: FALSE for an id mapMarkerAdd did not give (no native is called)");
    auto n = nativeByName("SET_ENTITY_COORDS");
    expect(n && n->id == 0xF9F5FD94F97BC258ull && std::string(n->params) == "evbbbbf", "name table: SET_ENTITY_COORDS");
    auto un = nativeByName("_0XF8D9720AB9633C40");  // the console upper-cases what is typed
    expect(un && un->id == 0xF8D9720AB9633C40ull, "name table: a native that has a name now still answers to its _0x name");
    auto ours = nativeByName("VI_ADD_VEHICLE_PART");
    expect(ours && ours == un && std::string(ours->confidence) == "verified-descriptive", "name table: a name of ours (data/native-names.json) is the same native, with its confidence");
    auto sunset = nativeByName("VI_GET_SUNSET_TIME");
    expect(sunset && sunset == nativeByName("GET_TV_VOLUME") && sunset->id == 0xCEA3CA9CBC0E6009ull, "name table: a native whose name was wrong still answers to its old name");
    auto wild = nativeByName("_0X1B9107B9A2DDFF65");
    auto siren = nativeByName("SET_VEHICLE_SIREN");
    expect(wild && siren && wild == siren && std::string(siren->params) == "eb", "name table: SET_VEHICLE_SIREN and its old _0x name are one native");
    expect(cellsOf("v") == 2 && cellsOf("") == 0 && cellsOf("c4") == 4 && cellsOf("i") == 1, "cellsOf");
}

__declspec(noinline) void fakeNative(NativeContext* c) { c->ret[0] = c->args[0] + 1; }

int g_watchCalls;
uint64_t g_watchArg, g_watchRet;
void fakeWatcher(uint64_t, const uint64_t* args, int argc, const uint64_t* ret) {
    g_watchCalls++, g_watchArg = argc ? args[0] : 0, g_watchRet = ret[0];
}

// The tracer's thunk and hook on a stand-in handler: counts, dedups, skips our own calls.
// Writes its first argument, and that plus 1, where its second points.
__declspec(noinline) void fakeFill(NativeContext* c) {
    auto out = reinterpret_cast<uint64_t*>(c->args[1]);
    out[0] = c->args[0], out[1] = c->args[0] + 1;
    c->ret[0] = 1;
}

// Windows' flush and rename, seen for the files of the test of a mod's own .ini (B87)
struct OwnFlush {
    static inline std::string order;  // f a flush, m a rename
    static inline DWORD error = 0;    // the flush fails with it
    static inline decltype(&FlushFileBuffers) flush = nullptr;
    static inline decltype(&MoveFileExW) move = nullptr;
    static BOOL WINAPI onFlush(HANDLE h) {
        wchar_t path[1024] = L"";
        const DWORD n = GetFinalPathNameByHandleW(h, path, 1024, 0);
        if (!n || n >= 1024 || !wcsstr(path, L"ownflush.ini.")) return flush(h);
        order += 'f';
        if (error) return SetLastError(error), FALSE;
        return flush(h);
    }
    static BOOL WINAPI onMove(const wchar_t* from, const wchar_t* to, DWORD flags) {
        if (from && wcsstr(from, L"ownflush.ini.")) order += 'm';
        return move(from, to, flags);
    }
    static bool on(bool yes) {
        void* const f = reinterpret_cast<void*>(&FlushFileBuffers);
        void* const m = reinterpret_cast<void*>(&MoveFileExW);
        if (!yes) return MH_RemoveHook(f) == MH_OK && MH_RemoveHook(m) == MH_OK;
        MH_Initialize();
        return MH_CreateHook(f, reinterpret_cast<void*>(&onFlush), reinterpret_cast<void**>(&flush)) == MH_OK &&
               MH_CreateHook(m, reinterpret_cast<void*>(&onMove), reinterpret_cast<void**>(&move)) == MH_OK &&
               MH_EnableHook(f) == MH_OK && MH_EnableHook(m) == MH_OK;
    }
};

void tracerTests() {
    OnScriptThread here;
    g_dir = scratch(L"vh-tracetest");
    CreateDirectoryW(g_dir.c_str(), nullptr);
    std::wstring log = g_dir + L"\\ViceTrace.log";
    DeleteFileW(log.c_str());
    MH_Initialize();
    g_natives[0x1111] = reinterpret_cast<void*>(&fakeNative);
    expect(traceNatives("0x1111").find("tracing 1 natives") == 0, "trace a native by id");
    void (*volatile call)(NativeContext*) = &fakeNative;
    auto run = [&](uint64_t arg) {
        uint64_t args[1] = {arg}, ret[4] = {};
        NativeContext c{args, ret, 1, 1};
        call(&c);
        return ret[0];
    };
    expect(run(41) == 42 && run(41) == 42 && run(7) == 8, "traced handler still works");
    t_ours = true;
    run(99);
    t_ours = false;
    expect(traceStop().find("stopped tracing 1") == 0, "untrace");
    expect(run(5) == 6, "handler works after untrace");
    std::string text;
    if (FILE* f = _wfopen(log.c_str(), L"r")) {
        char b[512];
        while (fgets(b, sizeof(b), f)) text += b;
        fclose(f);
    }
    auto count = [&](const char* s) {
        size_t n = 0;
        for (size_t at = text.find(s); at != std::string::npos; at = text.find(s, at + 1)) n++;
        return n;
    };
    expect(count("_0x0000000000001111(41) -> 42") == 1, "a call is logged once with its argument and result");
    expect(count("_0x0000000000001111(7) -> 8") == 1, "a different call is logged");
    expect(count("(99)") == 0 && count("(5)") == 0, "our own calls and calls after untrace are not logged");
    expect(count("called 3 times") == 1, "the total counts the game's calls only");
    // nativeWatch on the same stand-in
    expect(nativeWatch(0x1111, &fakeWatcher) && nativeWatch(0x1111, &fakeWatcher) && run(20) == 21 && g_watchCalls == 1 &&
           g_watchArg == 20 && g_watchRet == 21, "nativeWatch: the watcher gets a game call's argument and result, once");
    t_ours = true;
    run(1);
    t_ours = false;
    expect(g_watchCalls == 1, "nativeWatch: our own calls are not shown");
    traceNatives("0x1111");
    run(30);
    traceStop();
    expect(run(31) == 32 && g_watchCalls == 3, "nativeWatch: tracing and untracing the native leaves it watched");
    expect(!nativeWatch(0x2222, &fakeWatcher) && !nativeWatch(0x1111, nullptr), "nativeWatch: FALSE for an unknown native or no watcher");
    // phoneAppAdd: the app list's shape check on a stand-in list of two boxed tiles, and the refusals without a game
    {
        uint64_t tiles[2][4] = {{0x1000, 0xDE4C1007, 0, 0x100}, {0x1000, 0xA4FEB6F7, 0, 0x100}};
        uint64_t boxes[2][2] = {{0x2000, reinterpret_cast<uint64_t>(tiles[0])}, {0x2000, reinterpret_cast<uint64_t>(tiles[1])}};
        uint64_t data[5 + 16] = {0, 16}, list[3] = {0x3000, reinterpret_cast<uint64_t>(data), (7ull << 32) | 2};
        data[5] = reinterpret_cast<uint64_t>(boxes[0]), data[6] = reinterpret_cast<uint64_t>(boxes[1]);
        uint32_t last = 0;
        expect(phoneListCount(reinterpret_cast<uint64_t>(list), &last) == 2 && last == 0xA4FEB6F7, "phone apps: a list of boxed tiles is read, with its last id");
        boxes[1][0] = 0x2008;
        expect(!phoneListCount(reinterpret_cast<uint64_t>(list), nullptr), "phone apps: boxes of two types are not the app list");
        boxes[1][0] = 0x2000, list[2] = 17;
        expect(!phoneListCount(reinterpret_cast<uint64_t>(list), nullptr) && !phoneListCount(8, nullptr), "phone apps: a count above the room, or no pointer, is not the app list");
        expect(!phoneAppAdd(0, 1) && !phoneAppRemove(5) && phoneAppShown(5) == -1, "phone apps: FALSE for id 0 and for removing an id that was not added; -1 shown");
        const std::string badge = phoneBadgeSelfTest();
        expect(badge.empty(), ("phone badge: " + badge).c_str());
    }
    // The phone's home screen made to scroll: the edit on a small layout of the same shape, and what must be left alone
    {
        using namespace phonelayout;
        Tokens t{{kVersion, {}, std::string("\1\0", 2)}};
        put(t, {open("UIScreen"), open("Children"), open("Item", 1), type("rage__fwuiWrapPanel"), open("LayoutParams"), number(kFloat, "leftMargin", 64), number(kFloat, "rightMargin", 64)});
        word(t, "widthContentMode", "CONTENT_MODE_AUTO");
        put(t, {close(), open("BehaviorSet"), open("Behaviors"), open("Item", 1), type("uiScreenNavigationBehavior"), close(), close(), close()});
        put(t, {open("SpecializedLayoutParams", 1), type("rage__WrapPanelParams"), number(kFloat, "padding", 32), number(kInt, "rounding", 0), close()});
        put(t, {open("DependencyLayoutParams", 1), type("rage__GridChildParams"), number(kInt, "row", 4), close()});
        word(t, "Name", "WPAN_AppList");
        put(t, {close(), close(), close()});
        const std::vector<uint8_t> in = phonelayout::write(t);
        std::vector<uint8_t> out, again;
        Tokens back;
        expect(phonelayout::read(in.data(), in.size(), back) && phonelayout::write(back) == in, "phone scroll: a layout is read and written back as it was");
        const char* why = makeScroll(in.data(), in.size(), out);
        expect(!why && phonelayout::read(out.data(), out.size(), back), "phone scroll: the edited layout reads as one");
        size_t viewer = 0, panel = 0;
        for (size_t i = 0; i < back.size(); i++) {
            if (back[i].type == kString && back[i].value == "rage__fwuiScrollViewer") viewer = i - 1;
            if (back[i].type == kString && back[i].value == "rage__fwuiWrapPanel") panel = i - 1;
        }
        expect(viewer && panel > viewer && panel < past(back, viewer) && child(back, viewer, "DependencyLayoutParams") && !child(back, panel, "DependencyLayoutParams") &&
                   child(back, viewer, "BehaviorSet") && child(back, panel, "SpecializedLayoutParams") && child(back, panel, "Name"),
               "phone scroll: the panel is in a scroll viewer that has its place in the grid, and keeps its own settings and name");
        double wide = 0;  // as wide as the viewer (800) the game lays the phone out for ever and freezes
        for (size_t i = panel; i < past(back, panel); i++)
            if (back[i].type == kFloat && (back[i].name == "leftMargin" || back[i].name == "rightMargin" || back[i].name == "width")) {
                double v;
                memcpy(&v, back[i].value.data(), 8), wide += v;
            }
        expect(wide > 700 && wide < 799, "phone scroll: the panel is narrower than its viewer");
        expect(makeScroll(out.data(), out.size(), again) == kScrollsAlready && again.empty(), "phone scroll: a layout that scrolls already is left alone, and said to scroll");
        Tokens wider = t;
        for (Token& k : wider)
            if (k.name == "rightMargin") k = number(kFloat, "rightMargin", 32);
        const std::vector<uint8_t> other = phonelayout::write(wider);
        expect(makeScroll(other.data(), other.size(), again) && again.empty(), "phone scroll: a panel of another size is left alone");
        bool cut = true;
        for (size_t n = 0; n < in.size(); n++) cut &= makeScroll(in.data(), n, again) && again.empty();
        expect(cut, "phone scroll: a file cut short anywhere is left alone");
        expect(!maybeHome(in.data(), in.size()) && !maybeHome(nullptr, 9000), "phone scroll: a small file or none is not the home screen");
    }
    watchersDrop();
    expect(run(2) == 3 && g_watchCalls == 3, "nativeWatch: a reload forgets the watcher, and the handler still works");
    g_natives.erase(0x1111);
    // A native with a pointer argument (EVENTS_UI_PEEK_MESSAGE: hash, any -> bool): what it wrote there is logged,
    // and a call is distinct by that, not by where the buffer is.
    constexpr uint64_t kPeek = 0x0D8086C86FDC8EFCull;
    g_natives[kPeek] = reinterpret_cast<void*>(&fakeFill);
    void (*volatile fill)(NativeContext*) = &fakeFill;
    expect(traceNatives("EVENTS_UI_PEEK_MESSAGE").find("tracing 1 natives") == 0, "trace a native by name");
    uint64_t bufA[4] = {}, bufB[4] = {};
    for (auto [buf, value] : {std::pair<uint64_t*, uint64_t>{bufA, 0x111111}, {bufB, 0x111111}, {bufA, 0x222222}}) {
        uint64_t args[2] = {value, reinterpret_cast<uint64_t>(buf)}, ret[4] = {};
        NativeContext c{args, ret, 2, 1};
        fill(&c);
    }
    traceStop();
    text.clear();
    if (FILE* f = _wfopen(log.c_str(), L"r")) {
        char b[512];
        while (fgets(b, sizeof(b), f)) text += b;
        fclose(f);
    }
    expect(count("*arg1 = 0x111111, 0x111112, 0, 0") == 1,
           "what a pointer argument points to after the call is logged, once for two buffers with the same answer");
    expect(count("*arg1 = 0x222222, 0x222223, 0, 0") == 1, "another answer in the same buffer is a distinct call");
    g_natives.erase(kPeek);
}

int g_saveCalls, g_autoCalls, g_autoArgc = -1;
uint64_t g_saveAnswer = 1, g_autoAnswer = 1;
__declspec(noinline) void fakeQueueSave(NativeContext* c) { g_saveCalls++, c->ret[0] = g_saveAnswer; }
__declspec(noinline) void fakeAutosave(NativeContext* c) { g_autoCalls++, g_autoArgc = c->argc, c->ret[0] = g_autoAnswer; }

// holdGameSaves on a stand-in for _QUEUE_SAVEGAME_OPERATION: a game call is held, ours is not, and a held save is
// queued at the first tick the hold is off (again the tick after if the game refuses it).
void saveHoldTests() {
    OnScriptThread here;
    g_natives[0x25B9A814D864F969ull] = reinterpret_cast<void*>(&fakeQueueSave);
    g_natives[0xC558FB942845F764ull] = reinterpret_cast<void*>(&fakeAutosave);
    expect(holdGameSaves(0) == 0 && g_saveCalls == 0, "no hold: nothing hooked, nothing waiting");
    expect(holdGameSaves(10000) == 0, "hold: the native is hooked");
    void (*volatile call)(NativeContext*) = &fakeQueueSave;
    auto game = [&](uint64_t op) {
        uint64_t args[1] = {op}, ret[4] = {};
        NativeContext c{args, ret, 1, 1};
        call(&c);
        return ret[0];
    };
    expect(game(1) == 1 && g_saveCalls == 0, "held: the game's call says queued and doesn't run");
    t_ours = true;
    game(0);
    t_ours = false;
    expect(g_saveCalls == 1, "a plugin's own call is never held");
    expect(game(7) == 1 && g_saveCalls == 2, "an op the game refuses anyway goes through");
    expect(holdGameSaves(10000) == 2, "the held save is reported (bit 1)");
    traceTick();
    expect(g_saveCalls == 2, "still held: nothing queued at the tick");
    traceNatives("0x25B9A814D864F969");
    traceStop();
    expect(game(1) == 1 && g_saveCalls == 2, "untracing keeps the hold's hook");
    g_saveAnswer = 0;
    holdGameSaves(0);
    traceTick();
    expect(g_saveCalls == 3 && holdGameSaves(0) == 2, "released: queued at the tick; the game refused, so it waits");
    g_saveAnswer = 1;
    traceTick();
    expect(g_saveCalls == 4 && holdGameSaves(0) == 0, "queued again the next tick, and nothing waits");
    expect(game(1) == 1 && g_saveCalls == 5, "no hold: the game's call runs");

    // The free-roam autosave, _0xC558FB942845F764 (no arguments): held as bit 2, made again at release, dropped on ask.
    void (*volatile autoCall)(NativeContext*) = &fakeAutosave;
    auto autosave = [&] {
        uint64_t ret[4] = {};
        NativeContext c{nullptr, ret, 0, 1};
        autoCall(&c);
        return ret[0];
    };
    expect(autosave() == 1 && g_autoCalls == 1, "no hold: the game's autosave runs");
    holdGameSaves(10000);
    expect(autosave() == 1 && g_autoCalls == 1 && holdGameSaves(10000) == 4, "held: bit 2, it doesn't run");
    expect(game(2) == 1 && g_saveCalls == 6 && holdGameSaves(10000) == 4, "the queue's op 2 isn't taken for the autosave");
    holdGameSaves(0);
    traceTick();
    expect(g_autoCalls == 2 && g_autoArgc == 0 && holdGameSaves(0) == 0, "released: made once, with no arguments");
    holdGameSaves(10000);
    autosave();
    game(0);
    dropHeldSaves(4);
    expect(holdGameSaves(0) == 1, "dropped: only op 0 still waits");
    traceTick();
    expect(g_autoCalls == 2 && g_saveCalls == 7 && holdGameSaves(0) == 0, "the dropped autosave isn't made; op 0 is");
    holdGameSaves(10000);
    game(0), game(1), autosave();
    dropHeldSaves(0), dropHeldSaves(~7u);
    const bool allKept = holdGameSaves(10000) == 7;
    dropHeldSaves(~0u);
    const bool noneLeft = holdGameSaves(0) == 0;
    traceTick();
    expect(allKept && noneLeft && g_autoCalls == 2 && g_saveCalls == 7, "dropHeldSaves: 0 and unknown bits drop nothing; every bit drops all three");
    // Refused again and again: retried each tick, then dropped (the give-up time shortened for the test).
    saveGiveUpForTest(300);
    holdGameSaves(10000);
    autosave();
    g_autoAnswer = 0;
    holdGameSaves(0);
    traceTick();
    traceTick();
    expect(g_autoCalls == 4 && holdGameSaves(0) == 4, "refused: tried each tick, still waiting");
    Sleep(350);
    traceTick();
    expect(g_autoCalls == 5 && holdGameSaves(0) == 0, "refused past the give-up time: dropped");
    g_autoAnswer = 1;
    saveGiveUpForTest(10000);
    traceNatives("0xC558FB942845F764");
    traceStop();
    holdGameSaves(10000);
    expect(autosave() == 1 && g_autoCalls == 5 && holdGameSaves(0) == 4, "untracing keeps the autosave's hook");
    traceTick();
    expect(g_autoCalls == 6, "and it is made at release");
    // Dropped while the game refuses it: not tried again, and the next refused save gets the whole give-up time.
    saveGiveUpForTest(300);
    g_autoAnswer = 0;
    holdGameSaves(10000);
    autosave();
    holdGameSaves(0);
    traceTick();
    dropHeldSaves(4);
    traceTick();
    const bool dropped = g_autoCalls == 7 && holdGameSaves(0) == 0;
    Sleep(350);
    holdGameSaves(10000);
    autosave();
    holdGameSaves(0);
    traceTick();
    expect(dropped && g_autoCalls == 8 && holdGameSaves(0) == 4, "dropHeldSaves: a refused save isn't tried again, and the next one starts its own give-up time");
    dropHeldSaves(4);
    g_autoAnswer = 1;
    saveGiveUpForTest(10000);
    expect(autosaveRunning() == -1, "autosaveRunning: -1 before the engine pattern is found");
}

int g_pauseSaves, g_pauseLoads;
__declspec(noinline) uint8_t fakePauseSave(uint32_t kind) { return (kind ? g_pauseLoads : g_pauseSaves)++, static_cast<uint8_t>(kind + 1); }

// holdPauseSave on a stand-in for the game's function: Save (kind 0) is refused while held, Load (kind 1) never is, and the
// hold's time stands still while no tick runs, as in the pause menu.
void pauseSaveTests() {
    OnScriptThread here;
    uint8_t (*volatile pick)(uint32_t) = &fakePauseSave;
    static int job = 0;
    expect(holdPauseSave(0, nullptr) && pauseSavesRefused() == 0, "B92: letting go with no hold is fine");
    expect(!holdPauseSave(1000, "no"), "B92: no hold when the engine pattern is not found");
    // Another plugin has its hook on the function first. No hold until it lets go, and then one without a restart
    void* const fn = reinterpret_cast<void*>(&fakePauseSave);
    static uint8_t (*theirs)(uint32_t);
    uint8_t (*const their)(uint32_t) = [](uint32_t kind) { return static_cast<uint8_t>(theirs(kind) + 10); };
    expect(gateOpen(fn, reinterpret_cast<void*>(their), reinterpret_cast<void**>(&theirs)) == MH_OK, "B92: another plugin hooks the stand-in");
    expect(!pauseSaveHookForTest(fn, &job) && !holdPauseSave(1000, "no") && !holdPauseSave(1000, "no"), "B92: no hold while another plugin's hook is on");
    expect(pick(0) == 11 && g_pauseSaves == 1 && pauseSavesRefused() == 0, "B92: the other plugin's hook still works");
    expect(gateClose(fn) == MH_OK && holdPauseSave(1000, nullptr) && holdPauseSave(0, nullptr), "B92: the hold works once the other plugin's hook is out");
    g_pauseSaves = 0;
    expect(pick(0) == 1 && g_pauseSaves == 1, "B92: no hold: Save goes to the game");
    traceTick();
    expect(holdPauseSave(100, "Not saved: a test"), "B92: the hold goes on");
    expect(pick(0) == 0 && g_pauseSaves == 1 && pauseSavesRefused() == 1, "B92: held: Save is refused and the game doesn't see it");
    Sleep(150);
    expect(pick(0) == 0 && pauseSavesRefused() == 2, "B92: no tick ran, as in the pause menu: held past its time");
    expect(pick(1) == 2 && g_pauseLoads == 1 && pauseSavesRefused() == 2, "B92: Load goes to the game while held");
    traceTick();
    expect(pick(0) == 1 && g_pauseSaves == 2, "B92: a tick past its time: the hold has lapsed");
    holdPauseSave(60000, nullptr);
    watchersDrop();  // a reload shortens the hold, it doesn't end it
    expect(pick(0) == 0 && pauseSavesRefused() == 3, "B92: a reload keeps the hold for the holder to renew");
    expect(holdPauseSave(0, nullptr) && pick(0) == 1 && g_pauseSaves == 3 && pauseSavesRefused() == 3, "B92: let go: Save goes to the game");

    // The line that says why: our own copy, cut at a whole character, and gone with the hold
    const std::wstring plain = L"Not saved: a mod holds saves now";
    {
        std::string mine = "Not saved: mine";
        holdPauseSave(60000, mine.c_str());
        mine.assign(mine.size(), 'x');  // the plugin's string changed or freed
    }
    pick(0);
    expect(overlayHeldLineForTest() == L"Not saved: mine", "B92: the line is a copy of the holder's text");
    holdPauseSave(0, nullptr);
    expect(overlayHeldLineForTest().empty(), "B92: let go: the line goes away");
    for (const char* none : {static_cast<const char*>(nullptr), ""}) {
        holdPauseSave(60000, none);
        pick(0);
        expect(overlayHeldLineForTest() == plain, "B92: null or empty text gives the plain line");
        holdPauseSave(0, nullptr);
    }
    std::string longText = "a";
    for (int i = 0; i < 200; i++) longText += "\xC3\xA9";  // two bytes each, from an odd place: 191 bytes end inside or after one
    for (int shift = 0; shift < 2; shift++) {
        holdPauseSave(60000, longText.c_str() + shift);
        pick(0);
        const std::wstring line = overlayHeldLineForTest();
        expect(line.size() == (shift ? 95u : 96u) && line.back() == L'\u00E9', "B92: long text is cut at a whole character");
    }
    holdPauseSave(50, "Not saved: short");
    traceTick();
    pick(0);
    expect(overlayHeldLineForTest() == L"Not saved: short", "B92: the line shows while the hold runs");
    Sleep(80);
    traceTick();
    expect(overlayHeldLineForTest().empty(), "B92: the hold ran out: the line goes away");
    holdPauseSave(60000, "Not saved: a plugin's");
    pick(0);
    watchersDrop();
    expect(overlayHeldLineForTest().empty(), "B92: the plugin is unloaded: its line goes away");
    pick(0);
    expect(overlayHeldLineForTest() == plain, "B92: a save refused after that shows the plain line, not the old plugin's");
    holdPauseSave(0, nullptr);
}

bool g_faultNow;
int g_flakyCalls;
__declspec(noinline) void flakyNative(NativeContext* c) {
    g_flakyCalls++;
    if (g_faultNow) *static_cast<volatile int*>(nullptr) = 1;
    c->ret[0] = 7;
}

void fakeBlipAdd(NativeContext* c) { c->ret[0] = 5; }
void fakeRemoveBlip(NativeContext* c) { *reinterpret_cast<uint64_t*>(c->args[0]) = 0; }

// Issue #58: the map-marker exports refuse calls off the script thread, also for an id they gave.
void markerThreadTests() {
    g_tickThread = GetCurrentThreadId();
    static Script standIn{nullptr, nullptr};
    g_current = &standIn;
    g_natives[0x09692FFDAAB262ACull] = reinterpret_cast<void*>(&fakeBlipAdd);     // BLIP_ADD_FOR_COORDS
    g_natives[0xB8555AB50D3C3625ull] = reinterpret_cast<void*>(&fakeRemoveBlip);  // REMOVE_BLIP
    const int id = mapMarkerAdd(Vector3{}, 0);
    expect(id == 5, "map markers: mapMarkerAdd on the script thread");
    bool refused = false;
    std::thread([&] {
        refused = !mapMarkerAdd(Vector3{}, 0) && !mapMarkerAddForEntity(Entity{1, 1}, 0) &&
                  !mapMarkerMove(id, Vector3{}) && !mapMarkerName(id, 1) && !mapMarkerRemove(id);
    }).join();
    expect(refused, "map markers: 0/FALSE off the script thread, also for an id mapMarkerAdd gave");
    expect(mapMarkerName(id, 1) && mapMarkerRemove(id), "map markers: the marker is still there on the script thread");
    g_natives.erase(0x09692FFDAAB262ACull);
    g_natives.erase(0xB8555AB50D3C3625ull);
    g_current = nullptr;
    g_tickThread = 0;
}

// N59: mapMarkerAddForEntity makes a marker that belongs to the entity, so nothing of ours moves it. Where the game gives none it is a
// marker at a place that ViceHook moves. The made-up game: entity 1 is the player, 2 has a marker of its own, the game makes none for 3, the rest are plain.
struct EntityBlips {
    std::set<uint64_t> there;  // the entities that exist
    std::vector<uint64_t> asked;  // BLIP_ADD_FOR_ENTITY's arguments, the last time
    int owned = 0, places = 0, moves = 0, removed = 0;
    std::vector<uint64_t> dressed;  // the name, sprite and modifier calls: marker, value
    uint64_t lastRemoved = 0, placeStyle = 0;
    bool noPlace = false;  // BLIP_ADD_FOR_COORDS gives no marker
};
EntityBlips g_eb;
void markerEntityTests() {
    OnScriptThread on;
    static Script standIn{nullptr, nullptr};
    Script* const wasScript = std::exchange(g_current, &standIn);
    const std::pair<uint64_t, Handler> fakes[] = {
        {0x6471F11FF69D8A77ull, [](NativeContext* c) { c->ret[0] = 1, c->ret[1] = 7; }},                             // PLAYER_PED_ID
        {0xD1F0E9882BD42914ull, [](NativeContext* c) { c->ret[0] = g_eb.there.count(c->args[0]); }},                 // DOES_ENTITY_EXIST
        {0x6C660BB25792A0F9ull, [](NativeContext* c) { const float at[4] = {7, 8, 9}; memcpy(c->ret, at, 16); }},    // GET_ENTITY_COORDS
        {0x4292902F92D3BE57ull, [](NativeContext* c) { c->ret[0] = c->args[0] == 2 && c->args[2] == 0xEA2BE367 ? 900 : 0; }},  // GET_BLIP_FROM_ENTITY
        {0x2591839EDC08B3D0ull, [](NativeContext* c) {                                                               // BLIP_ADD_FOR_ENTITY
            g_eb.asked.assign(c->args, c->args + c->argc);
            c->ret[0] = c->args[1] == 3 ? 0 : 100 + ++g_eb.owned;
        }},
        {0x09692FFDAAB262ACull, [](NativeContext* c) { g_eb.placeStyle = c->args[0], c->ret[0] = g_eb.noPlace ? 0 : 200 + ++g_eb.places; }},  // BLIP_ADD_FOR_COORDS
        {0xDDBB343E2839E45Eull, [](NativeContext* c) { g_eb.dressed.insert(g_eb.dressed.end(), {c->args[0], c->args[1]}); }},  // the name
        {0xF812ADA38B08B2CDull, [](NativeContext* c) { g_eb.dressed.insert(g_eb.dressed.end(), {c->args[0], c->args[1]}); }},  // SET_BLIP_SPRITE
        {0x40E921D099D2C9B5ull, [](NativeContext* c) { g_eb.dressed.insert(g_eb.dressed.end(), {c->args[0], c->args[1]}), c->ret[0] = 1; }},  // BLIP_ADD_MODIFIER
        {0x1DC2B631B0098B0Aull, [](NativeContext* c) { g_eb.moves++, c->ret[0] = 1; }},                              // SET_BLIP_COORDS
        {0xB8555AB50D3C3625ull, [](NativeContext* c) { g_eb.removed++, g_eb.lastRemoved = std::exchange(*reinterpret_cast<uint64_t*>(c->args[0]), 0); }}};  // REMOVE_BLIP
    for (auto& [id, fn] : fakes) g_natives[id] = reinterpret_cast<void*>(fn);
    g_eb = {};
    g_eb.there = {1, 2, 3, 4, 5};

    const int car = mapMarkerAddForEntity(Entity{4, 7}, VH_MARKER_FRIENDLY);
    mapMarkersTick();
    expect(car == 101 && g_eb.asked == std::vector<uint64_t>{VH_MARKER_FRIENDLY, 4, 7, 0xEA2BE367, 0, 0, 0, 0} && !g_eb.places && !g_eb.moves,
           "marker on an entity: the game's own, with the key its scripts use, and ViceHook doesn't move it");
    const int pin = mapMarkerAddForEntity(Entity{5, 7}, 0);
    expect(pin == 102 && g_eb.asked[0] == VH_MARKER_WAYPOINT, "marker on an entity: style 0 is the pin");
    expect(mapMarkerName(car, 1) && mapMarkerRemove(car) && g_eb.removed == 1 && g_eb.lastRemoved == 101 && !mapMarkerRemove(car),
           "marker on an entity: the other calls take its id, and a removed one is not ours any more");
    g_eb.there.erase(5), mapMarkersTick();
    expect(!mapMarkerMove(pin, Vector3{}) && !mapMarkerRemove(pin) && g_eb.removed == 1, "marker on an entity: gone with the entity, and its id is not ours any more");

    const int owned = g_eb.owned;
    g_eb.moves = 0;
    const int player = mapMarkerAddForEntity(Entity{1, 7}, 0), mission = mapMarkerAddForEntity(Entity{2, 7}, 0);
    const bool notAsked = g_eb.owned == owned;
    g_eb.asked.clear();
    const int refused = mapMarkerAddForEntity(Entity{3, 7}, 0);
    mapMarkersTick();
    expect(player == 201 && mission == 202 && notAsked && refused == 203 && !g_eb.asked.empty() && g_eb.moves == 3,
           "marker on an entity: the player, one that has a marker already and one the game makes none for get a marker ViceHook moves");
    g_eb.there.erase(3), g_eb.moves = 0, mapMarkersTick();
    expect(g_eb.removed == 2 && g_eb.moves == 2 && !mapMarkerRemove(refused) && mapMarkerRemove(player) && mapMarkerRemove(mission),
           "marker on an entity: one that ViceHook moves is taken off the map with its entity too");
    expect(!mapMarkerAddForEntity(Entity{6, 7}, 0) && !mapMarkerAddForEntity(Entity{}, 0), "marker on an entity: 0 for one that isn't there");
    g_natives.erase(0x2591839EDC08B3D0ull);  // a game without the native
    const int old = mapMarkerAddForEntity(Entity{4, 7}, 0);
    expect(old == 204, "marker on an entity: a game without the native gets the kind ViceHook moves");
    g_natives[0x2591839EDC08B3D0ull] = reinterpret_cast<void*>(fakes[4].second);

    // mapMarkerMove: the game doesn't move a marker of an entity, so one at the place takes over, under the same id
    const int put = mapMarkerAddForEntity(Entity{4, 7}, VH_MARKER_SAFEHOUSE);
    mapMarkerName(put, 11), mapMarkerSprite(put, 22), mapMarkerName(put, 33), mapMarkerColour(put, 44);
    g_eb.dressed.clear(), g_eb.moves = 0, g_eb.noPlace = true;
    int removed = g_eb.removed;
    expect(put == 103 && !mapMarkerMove(put, Vector3{1, 2, 3}) && g_eb.removed == removed && g_eb.dressed.empty(), "marker on an entity: it stays as it was when the game makes none at the place");
    g_eb.noPlace = false;
    expect(mapMarkerMove(put, Vector3{1, 2, 3}) && !g_eb.moves && g_eb.lastRemoved == 103 && g_eb.places == 5 && g_eb.placeStyle == VH_MARKER_SAFEHOUSE &&
               g_eb.dressed == std::vector<uint64_t>{205, 22, 205, 33, 205, 44},
           "marker on an entity: moved, it's one at the place with the same style, icon, name and colour");
    g_eb.there.erase(4), g_eb.dressed.clear();
    mapMarkersTick();  // OLD goes with its entity, PUT stays
    expect(mapMarkerMove(put, Vector3{4, 5, 6}) && g_eb.moves == 1 && g_eb.places == 5 && mapMarkerSprite(put, 55) && g_eb.dressed == std::vector<uint64_t>{205, 55},
           "marker on an entity: a moved one stays when the entity goes, and its first id still works");
    expect(!mapMarkerRemove(old) && mapMarkerRemove(put) && g_eb.lastRemoved == 205 && !mapMarkerRemove(put), "marker on an entity: a moved one is removed under its first id");

    g_eb.there.insert(5);
    const int last = mapMarkerAddForEntity(Entity{5, 7}, 0);
    removed = g_eb.removed;
    mapMarkersDrop();
    expect(last && g_eb.removed == removed + 1 && !mapMarkerRemove(last), "marker on an entity: a reload takes it off the map");
    for (auto& [id, fn] : fakes) g_natives.erase(id);
    g_current = wasScript;
}

// B15: a marker's size is written to the blip's record, times the sprite's own, and again when the game writes a sprite's own size there.
uint8_t g_blips[3][0x150];
float g_spriteOwn = 1.5f;  // the size the made-up game gives the next sprite
bool g_spriteQueued;
void markerSizeTests() {
    OnScriptThread on;
    static Script standIn{nullptr, nullptr};
    Script* const wasScript = std::exchange(g_current, &standIn);
    const uint32_t wasBuild = std::exchange(g_build, 1794606036u);
    static constexpr int kId = 0x105;  // slot 1
    static struct { uint64_t entries; uint32_t stride, count; } pool;
    static void* poolAt = &pool;
    pool = {reinterpret_cast<uint64_t>(&g_blips[0]), 0x150, 3};
    void* const wasPool = std::exchange(const_cast<PatternResult&>(pattern(P_BLIP_POOL)).at, reinterpret_cast<uint8_t*>(&poolAt));
    memset(g_blips, 0, sizeof(g_blips));
    const auto put = [](float x, float y) { memcpy(g_blips[1] + 0xE8, &x, 4), memcpy(g_blips[1] + 0xEC, &y, 4); };
    const auto is = [](float x, float y) {
        float f[2];
        memcpy(f, g_blips[1] + 0xE8, 8);
        return fabsf(f[0] - x) < 1e-5f && fabsf(f[1] - y) < 1e-5f;
    };
    memcpy(g_blips[1] + 0x140, &kId, 4);
    put(0.8f, 0.5f);
    g_natives[0x09692FFDAAB262ACull] = reinterpret_cast<void*>(static_cast<Handler>([](NativeContext* c) { c->ret[0] = kId; }));  // BLIP_ADD_FOR_COORDS
    g_natives[0xB8555AB50D3C3625ull] = reinterpret_cast<void*>(&fakeRemoveBlip);                                                 // REMOVE_BLIP
    g_natives[0xF812ADA38B08B2CDull] = reinterpret_cast<void*>(static_cast<Handler>([](NativeContext*) {                          // SET_BLIP_SPRITE
        g_spriteQueued = true;  // the game does it later, on its own
    }));
    const auto gameSetsSprite = [&] {
        if (std::exchange(g_spriteQueued, false)) put(g_spriteOwn, g_spriteOwn);
    };
    const int id = mapMarkerAdd(Vector3{}, 0);
    put(0, 0);
    expect(!mapMarkerScale(id, 2) && is(0, 0), "marker size: FALSE for a marker the game has given no size yet");
    put(0.8f, 0.5f), mapMarkersTick();
    expect(id == kId && is(0.8f, 0.5f), "marker size: a marker without one keeps the sprite's own");
    expect(getHookFeature("mapMarkerScale") == 1 && mapMarkerScale(id, 1.5f) && is(1.2f, 0.75f), "marker size: 1.5 times the sprite's own is written");
    VhMarkerInfo info{};
    expect(mapMarkerInfo(id, &info) && fabsf(info.scale - 1.2f) < 1e-5f, "marker size: mapMarkerInfo reads the size the game draws with");
    mapMarkersTick(), mapMarkersTick();
    expect(is(1.2f, 0.75f) && mapMarkerScale(id, 2) && is(1.6f, 1.0f), "marker size: it doesn't grow by itself, and a second size counts from the sprite's own");
    const bool sprite = mapMarkerSprite(id, 7) != FALSE;
    mapMarkersTick();
    expect(sprite && is(1.6f, 1.0f), "marker size: it stays while the game hasn't set the new sprite yet");
    gameSetsSprite(), mapMarkersTick();
    expect(is(3, 3), "marker size: another sprite gets the same multiple of its own size");
    put(0.5f, 0.5f), mapMarkersTick();
    expect(is(1, 1), "marker size: written again after the game sets a sprite of a style or a modifier");
    expect(mapMarkerScale(id, 1) && is(0.5f, 0.5f), "marker size: 1 is the sprite's own size");
    expect(!mapMarkerScale(id, 0) && !mapMarkerScale(id, 10.5f) && !mapMarkerScale(id, NAN) && !mapMarkerScale(id + 1, 2) && is(0.5f, 0.5f),
           "marker size: FALSE for a size out of range or a marker that isn't ours, and nothing is written");
    put(1, 1), mapMarkersTick();  // a new marker has 1.0 until the game sets its sprite
    expect(mapMarkerScale(id, 2) && is(2, 2), "marker size: taken before the game has set the first sprite");
    put(0.8f, 0.5f), mapMarkersTick();
    expect(is(1.6f, 1.0f), "marker size: then counted from the first sprite's own size");
    g_spriteOwn = 0.5f;
    expect(mapMarkerSprite(id, 8) && mapMarkerScale(id, 3) && is(2.4f, 1.5f), "marker size: another size while a new sprite waits");
    gameSetsSprite(), mapMarkersTick();
    expect(is(1.5f, 1.5f), "marker size: the new sprite gets the last size asked for");
    const auto refused = [&](const char* what) { expect(!mapMarkerScale(id, 2) && !memcmp(g_blips[1] + 0xE8, g_blips[0], 8), what); };
    put(0, 0);
    refused("marker size: FALSE when what stands there isn't a size");
    put(101, 101);
    expect(!mapMarkerScale(id, 2) && is(101, 101), "marker size: FALSE when what stands there is too big for a size");
    put(0.5f, 0.5f), mapMarkersTick();
    expect(mapMarkerScale(id, 2) && is(1, 1), "marker size: a refused value is not kept as the sprite's own size");
    put(1, 2), mapMarkersTick();  // the first is still what was written, the second is new
    expect(is(1, 4), "marker size: when the game wrote only one of the two numbers, the other isn't made bigger again");
    put(3, 3);
    const auto kept = [&](const char* what) { expect(!mapMarkerScale(id, 2) && is(3, 3), what); };
    g_blips[1][0x14A] = 1;
    kept("marker size: FALSE for a marker the game removed");
    g_blips[1][0x14A] = 0;
    g_blips[1][0x141] = 9;
    kept("marker size: FALSE when another blip has the place");
    memcpy(g_blips[1] + 0x140, &kId, 4), pool.stride = 0x158;
    kept("marker size: FALSE when the pool's records have another length");
    pool.stride = 0x150, pool.count = 1;
    kept("marker size: FALSE when the pool has no such place");
    pool.count = 3, g_build = 1;
    kept("marker size: FALSE on a game build ViceHook doesn't know");
    expect(getHookFeature("mapMarkerScale") == 0, "marker size: getHookFeature says 0 there");
    g_build = 1794606036u;
    expect(mapMarkerScale(id, 2) && is(6, 6) && mapMarkerRemove(id), "marker size: it works again after a refusal");
    put(1, 1), mapMarkersTick();
    expect(is(1, 1), "marker size: nothing is written for a marker that was removed");
    for (uint64_t n : {0x09692FFDAAB262ACull, 0xB8555AB50D3C3625ull, 0xF812ADA38B08B2CDull}) g_natives.erase(n);
    const_cast<PatternResult&>(pattern(P_BLIP_POOL)).at = static_cast<uint8_t*>(wasPool);
    g_build = wasBuild, g_current = wasScript;
}

// N46: the game's route manager with its four slots, made up, and the six natives doing what the game's do: a start copies the
// request and turns the slot's bit on, a stop flips the bit whatever the slot holds.
struct RouteGame {
    static constexpr uint32_t kSize = 0x2FB90;
    alignas(16) uint8_t manager[0x40];
    std::vector<uint8_t> slots = std::vector<uint8_t>(4 * kSize);
    int starts = 0, stops = 0;
    bool aligned = true, asked = true;  // every point was aligned, every request was as the missions'
    bool working = false, path = true, refuses = false;
    Vector3 entity{}, marker{};  // 0, 0, 0: gone
    uint32_t blip = 0;  // the only blip there is, 0: any id is the marker
    uint8_t* slot(int i) { return slots.data() + i * kSize + 0x2F990; }
    uint8_t& bits() { return manager[0x0C]; }
    void take(int i, float x, uint32_t thread) {  // as a mission does
        const float at[3] = {x, 1, 1};
        slot(i)[0] = 1, memcpy(slot(i) + 0x10, at, 12), memcpy(slot(i) + 0x24, &thread, 4), bits() |= 1 << i;
    }
    float x(int i) { float f; memcpy(&f, slot(i) + 0x10, 4); return f; }
};
RouteGame* g_routes;

void routeTests() {
    OnScriptThread on;
    static Script standIn{nullptr, nullptr};
    Script* const wasScript = std::exchange(g_current, &standIn);
    const uint32_t wasBuild = std::exchange(g_build, 1794606036u);
    const uint32_t wasMove = g_routeMoveMs;
    RouteGame game;
    g_routes = &game;
    memset(game.manager, 0, sizeof(game.manager));
    const uint8_t* slots = game.slots.data();
    memcpy(game.manager + 0x30, &slots, 8);
    static void* managerAt;
    managerAt = game.manager;
    uint8_t* const wasManager = std::exchange(const_cast<PatternResult&>(pattern(P_ROUTE_MANAGER)).at, reinterpret_cast<uint8_t*>(&managerAt));
    const std::pair<uint64_t, Handler> fakes[] = {
        {0x4099BB3CF947ADCEull, [](NativeContext* c) {  // start
            RouteGame& g = *g_routes;
            const uint8_t* r = *reinterpret_cast<const uint8_t**>(c->args[0]);
            const uint8_t* target = *reinterpret_cast<const uint8_t* const*>(r + 0x30);
            const uint8_t* type = *reinterpret_cast<const uint8_t* const*>(target);
            uint32_t flags;
            memcpy(&flags, r + 0x20, 4);
            g.starts++;
            g.aligned = g.aligned && !(reinterpret_cast<uint64_t>(target + 8) & 15);
            g.asked = g.asked && r[8] == 2 && flags == 17 && r[0x0C] == 1 && *reinterpret_cast<const uint64_t*>(type + 0x10) == 0x97EAD593B2EF6F44ull;
            float p[3];
            memcpy(p, target + 8, 12);
            if (g.refuses || (!p[0] && !p[1] && !p[2])) return;
            uint8_t* s = g.slot(r[8]);
            const uint32_t thread = 77;
            s[0] = 1, memcpy(s + 0x10, p, 12), memcpy(s + 0x20, r + 0x1C, 4), memcpy(s + 0x24, &thread, 4);
            g.bits() |= 1 << r[8];
        }},
        {0xFD65655FBAC675BEull, [](NativeContext* c) {  // stop
            g_routes->stops++, g_routes->bits() ^= 1 << c->args[0];
            memset(g_routes->slot(static_cast<int>(c->args[0])), 0, 0x28);
        }},
        {0x985F76BAEAD4B959ull, [](NativeContext* c) { c->ret[0] = g_routes->working; }},
        {0xA62271C0366ECBA9ull, [](NativeContext* c) { c->ret[0] = g_routes->path; }},
        {0x8831E3130CC3E2F3ull, [](NativeContext* c) { const float m = 321.5f; memcpy(c->ret, &m, 4); }},
        {0x684259FCDFE3CE68ull, [](NativeContext* c) {  // GET_BLIP_COORDS
            const Vector3 at = !g_routes->blip || g_routes->blip == c->args[0] ? g_routes->marker : Vector3{};
            memcpy(c->ret, &at, sizeof(at));
        }},
        {0xD1F0E9882BD42914ull, [](NativeContext* c) { c->ret[0] = g_routes->entity.x != 0; }},                          // DOES_ENTITY_EXIST
        {0x6C660BB25792A0F9ull, [](NativeContext* c) { memcpy(c->ret, &g_routes->entity, sizeof(Vector3)); }}};          // GET_ENTITY_COORDS
    for (auto& [n, fn] : fakes) g_natives[n] = reinterpret_cast<void*>(fn);

    // The player's waypoint in slot 0 and a mission's route in slot 1: neither may change in any of this
    game.take(0, 500, 5), game.take(1, 600, 6);
    const std::vector<uint8_t> before = game.slots;
    const auto othersAsWere = [&] {
        for (size_t i = 0; i < before.size(); i++)
            if (i / RouteGame::kSize != 2 && before[i] != game.slots[i]) return false;
        return (game.bits() & 0xFB) == 3;
    };
    const auto none = [&] { return game.bits() == 3 && !game.slot(2)[0]; };
    const Vector3 there{10, 20, 30};
    VhRouteInfo info{};

    expect(getHookFeature("mapRouteAdd") == 1, "map route: getHookFeature says 1 when the game has what it needs");
    const int id = mapRouteAdd(there, 0);
    uint32_t colour;
    memcpy(&colour, game.slot(2) + 0x20, 4);
    expect(id && game.starts == 1 && game.bits() == 7 && game.x(2) == 10 && colour == VH_ROUTE_OBJECTIVE && game.aligned && game.asked,
           "map route: it goes in slot 2 in the missions' colour, with an aligned place");
    expect(!mapRouteAdd(there, 0) && game.starts == 1, "map route: a second one is refused while one is on, and the game isn't asked");
    game.working = true;
    expect(mapRouteInfo(id, &info) && info.state == VH_ROUTE_WORKING && !info.shown, "map route: working while the game looks for the way");
    game.working = false, game.path = false;
    expect(mapRouteInfo(id, &info) && info.state == VH_ROUTE_WORKING, "map route: no path right after the start still says working");
    Sleep(1050);
    expect(mapRouteInfo(id, &info) && info.state == VH_ROUTE_NO_PATH && info.metres == 0, "map route: no path a second later says so");
    game.path = true, game.slots[2 * RouteGame::kSize + 0x2FA49] = 1;
    expect(mapRouteInfo(id, &info) && info.state == VH_ROUTE_READY && info.metres == 321.5f && info.shown == 1, "map route: ready, with its metres and shown");
    game.slots[2 * RouteGame::kSize + 0x2FA49] = 0;
    expect(!mapRouteInfo(id + 1, &info) && !mapRouteInfo(0, &info) && !mapRouteInfo(id, nullptr) && !mapRouteRemove(id + 1) && !mapRouteRemove(0) && !game.stops,
           "map route: FALSE for another id, for 0 and for no place to write to");
    bool refused = false;
    std::thread([&] {
        VhRouteInfo i{};
        refused = !mapRouteAdd(there, 0) && !mapRouteAddForEntity(Entity{1, 1}, 0) && !mapRouteAddForMarker(5, 0) && !mapRouteInfo(id, &i) && !mapRouteRemove(id);
    }).join();
    expect(refused && !game.stops && game.starts == 1, "map route: 0/FALSE off the script thread, and the game isn't asked");
    const bool first = mapRouteRemove(id) != FALSE;
    expect(first && none() && !mapRouteRemove(id) && !mapRouteInfo(id, &info) && game.stops == 1 && none(),
           "map route: removed twice, the game is told once and the slot's bit stays off");

    // A target that goes
    game.entity = {40, 1, 1};
    const int e = mapRouteAddForEntity(Entity{1, 1}, VH_ROUTE_RED);
    game.entity = {};
    mapRoutesTick(), mapRoutesTick();
    expect(e && e != id && none() && game.stops == 2 && !mapRouteRemove(e) && game.stops == 2, "map route: the entity is deleted: taken off once, and remove after it does nothing");
    game.marker = {50, 1, 1};
    const int m = mapRouteAddForMarker(5, 0);
    game.marker = {};
    mapRoutesTick(), mapRoutesTick();
    expect(m && none() && game.stops == 3 && !mapRouteRemove(m) && game.stops == 3, "map route: the marker is removed: the same");
    expect(!mapRouteAddForEntity(Entity{1, 1}, 0) && !mapRouteAddForMarker(5, 0) && !mapRouteAddForMarker(0, 0) && !mapRouteAddForEntity(Entity{}, 0) && game.starts == 3,
           "map route: 0 for an entity or a marker that isn't there, and the game isn't asked");

    // A target that moves
    game.entity = {100, 1, 1};
    const int moving = mapRouteAddForEntity(Entity{1, 1}, 0);
    game.entity.x = 109, g_routeMoveMs = 0, mapRoutesTick();
    const bool still = game.starts == 4;
    game.entity.x = 111, g_routeMoveMs = 60000, mapRoutesTick();
    const bool waits = game.starts == 4;
    g_routeMoveMs = 0, mapRoutesTick();
    expect(still && waits && game.starts == 5 && game.stops == 4 && game.bits() == 7 && game.x(2) == 111 && mapRouteInfo(moving, &info),
           "map route: made again when the entity moved over 10 m, not sooner than the pause between, with the same id");
    game.entity.x = 200, game.refuses = true, mapRoutesTick();
    expect(none() && game.stops == 5 && !mapRouteInfo(moving, &info), "map route: when the game refuses the new one, the route is gone and the slot's bit is off");
    expect(!mapRouteAdd(there, 0) && none(), "map route: 0 when the game makes none");
    game.refuses = false, g_routeMoveMs = wasMove;

    // The game uses the slot
    const int starts = game.starts, stops = game.stops;
    game.take(2, 700, 7);
    expect(!mapRouteAdd(there, 0) && game.starts == starts && game.x(2) == 700, "map route: 0 while a mission has the slot, and its route stays");
    memset(game.slot(2), 0, 0x28);
    const int stray = mapRouteAdd(there, 0);
    expect(stray && game.starts == starts + 1 && mapRouteRemove(stray) && none(), "map route: a script left the empty slot's bit on: a route starts, and the bit is off after it");
    game.bits() = 7, game.refuses = true;
    expect(!mapRouteAdd(there, 0) && game.bits() == 7 && game.stops == stops + 1, "map route: the same with a start the game refuses: 0, and no stop");
    game.bits() = 3, game.refuses = false, game.starts = starts, game.stops = stops;
    const auto taken = [&](auto after) {  // a mission takes the slot from our route
        const int r = mapRouteAdd(there, 0);
        game.take(2, 700, 7);
        const bool gone = r && !mapRouteInfo(r, &info);
        after(r);
        const bool kept = gone && game.stops == stops && game.x(2) == 700 && game.bits() == 7 && !mapRouteInfo(r, &info);
        memset(game.slot(2), 0, 0x28), game.bits() = 3;
        return kept;
    };
    expect(taken([](int) { mapRoutesTick(); }), "map route: a mission takes the slot: let go without a stop, the mission's route stays");
    expect(taken([](int r) { mapRouteRemove(r); }), "map route: the same when the mod removes it before the next frame");
    expect(taken([](int) { mapRoutesDrop(); }), "map route: the same when the plugins unload before the next frame");
    const int same = mapRouteAdd(there, 0);
    const uint32_t other = 78;
    memcpy(game.slot(2) + 0x24, &other, 4), mapRoutesTick();
    expect(same && game.stops == stops && game.bits() == 7, "map route: a route to the same place by another script is not ours either");
    memset(game.slot(2), 0, 0x28), game.bits() = 3;
    const int ended = mapRouteAdd(there, 0);
    memset(game.slot(2), 0, 0x28), game.bits() = 3;  // the game ended it by itself
    expect(ended && !mapRouteRemove(ended) && game.stops == stops && none(), "map route: no stop for a slot the game has emptied, so its bit isn't turned on");

    // Unloading with a route on
    expect(mapRouteAdd(there, 0) && (mapRoutesDrop(), none()) && game.stops == stops + 1, "map route: the plugins unload: taken off");
    mapRoutesDrop(), mapRoutesTick();
    expect(none() && game.stops == stops + 1, "map route: unloaded twice, the game is told once");

    // The plugin's script is stopped with a route on
    static Script plugin{reinterpret_cast<HMODULE>(0x1000), nullptr};
    g_current = &plugin;
    const int left = mapRouteAdd(there, 0), stops2 = game.stops;
    scriptUnregister(reinterpret_cast<HMODULE>(0x2000)), mapRoutesTick();
    const bool stays = left && mapRouteInfo(left, &info) && game.stops == stops2;
    scriptUnregister(plugin.module);
    const bool later = game.stops == stops2;  // it can be called off the script thread, so the next frame asks the game
    mapRoutesTick(), mapRoutesTick();
    expect(stays && later && none() && game.stops == stops2 + 1 && !mapRouteInfo(left, &info), "map route: its plugin's script is stopped: taken off once on the next frame, not when another's is");
    const int next = mapRouteAdd(there, 0);
    mapRoutesTick();
    expect(next && mapRouteInfo(next, &info) && mapRouteRemove(next) && none(), "map route: and there is room for the next one");
    g_current = &standIn;

    // A marker taken off its entity has another number in the game: the route goes on to it under the caller's id
    const std::pair<uint64_t, Handler> markers[] = {
        {0x6471F11FF69D8A77ull, [](NativeContext* c) { c->ret[0] = 9, c->ret[1] = 9; }},        // PLAYER_PED_ID
        {0x4292902F92D3BE57ull, [](NativeContext* c) { c->ret[0] = 0; }},                       // GET_BLIP_FROM_ENTITY
        {0x2591839EDC08B3D0ull, [](NativeContext* c) { c->ret[0] = g_routes->blip = 301; }},    // BLIP_ADD_FOR_ENTITY
        {0x09692FFDAAB262ACull, [](NativeContext* c) { c->ret[0] = g_routes->blip = 302; }},    // BLIP_ADD_FOR_COORDS
        {0xB8555AB50D3C3625ull, [](NativeContext* c) { *reinterpret_cast<uint64_t*>(c->args[0]) = 0; }}};  // REMOVE_BLIP
    for (auto& [n, fn] : markers) g_natives[n] = reinterpret_cast<void*>(fn);
    game.entity = game.marker = {60, 1, 1};
    const int pin = mapMarkerAddForEntity(Entity{1, 1}, 0), toPin = mapRouteAddForMarker(pin, 0);
    game.marker = {80, 1, 1}, g_routeMoveMs = 0;
    const bool pinMoved = mapMarkerMove(pin, game.marker);
    mapRoutesTick();
    expect(pin == 301 && toPin && pinMoved && game.x(2) == 80 && mapRouteInfo(toPin, &info) && mapRouteRemove(toPin), "map route: it goes on to a marker that mapMarkerMove took off its entity");
    const int again = mapRouteAddForMarker(pin, 0);
    expect(again && mapRouteRemove(again) && mapMarkerRemove(pin) && !mapRouteAddForMarker(pin, 0), "map route: that marker's id takes a new route too, until it is removed");
    for (auto& [n, fn] : markers) g_natives.erase(n);
    g_routeMoveMs = wasMove, game.blip = 0, game.entity = game.marker = {};

    const int before2 = game.starts;
    expect(!mapRouteAdd(Vector3{NAN, 1, 1}, 0) && !mapRouteAdd(Vector3{1, INFINITY, 1}, 0) && game.starts == before2, "map route: NaN and infinity are refused, and the game isn't asked");
    expect(!mapRouteAdd(Vector3{}, 0) && none(), "map route: 0 for the place 0, 0, 0");
    g_build = 1;
    expect(!mapRouteAdd(there, 0) && getHookFeature("mapRouteAdd") == 0, "map route: 0 on a game build ViceHook doesn't know, and getHookFeature says 0");
    g_build = 1794606036u;
    managerAt = nullptr;
    expect(!mapRouteAdd(there, 0) && none(), "map route: 0 when the game has no route manager yet");
    expect(othersAsWere() && game.aligned && game.asked, "map route: the waypoint and the mission's slot are byte for byte as they were");

    for (auto& [n, fn] : fakes) g_natives.erase(n);
    const_cast<PatternResult&>(pattern(P_ROUTE_MANAGER)).at = wasManager;
    g_build = wasBuild, g_current = wasScript, g_routes = nullptr;
}

int g_finiteCalls;     // natives that finiteTests' calls reached
Vector3 g_finiteMoved;  // where the marker was put last

// NaN and infinity: each call that hands a number to the game refuses them in every place, asks the game nothing and logs it once.
// WORKS: with good numbers the call succeeds here; the others need the game, so for them the log line is what tells.
void finiteTests() {
    OnScriptThread on;
    static Script standIn{nullptr, nullptr};
    Script* const before = std::exchange(g_current, &standIn);
    const std::pair<uint64_t, Handler> fakes[] = {
        {0x09692FFDAAB262ACull, [](NativeContext* c) { g_finiteCalls++, c->ret[0] = 5; }},                                        // BLIP_ADD_FOR_COORDS
        {0x1DC2B631B0098B0Aull, [](NativeContext* c) { g_finiteCalls++, memcpy(&g_finiteMoved, c->args + 1, 12), c->ret[0] = 1; }},  // SET_BLIP_COORDS
        {0xD1F0E9882BD42914ull, [](NativeContext* c) { c->ret[0] = 1; }},                                                          // DOES_ENTITY_EXIST
        {0x6C660BB25792A0F9ull, [](NativeContext* c) { const float at[4] = {7, 8, 9}; memcpy(c->ret, at, 16); }},                  // GET_ENTITY_COORDS
        {0x0B7E27F3006D85F6ull, [](NativeContext*) { g_finiteCalls++; }},  // the two that timecycleSet calls
        {0x3AB3C0C80248B363ull, [](NativeContext*) { g_finiteCalls++; }},
        {0xB8555AB50D3C3625ull, &fakeRemoveBlip}};
    for (auto& [id, fn] : fakes) g_natives[id] = reinterpret_cast<void*>(fn);
    const int marker = mapMarkerAddForEntity(Entity{1, 1}, 0);

    static Entity made;
    static int marked;
    marked = marker;
    struct Row { const char* name; int numbers; bool works; bool (*call)(const float*); };
    const Row rows[] = {
        {"spawnObject", 3, false, [](const float* v) { return spawnObject(1, Vector3{v[0], v[1], v[2]}, &made) != FALSE; }},
        {"spawnPed", 4, false, [](const float* v) { return spawnPed(1, Vector3{v[0], v[1], v[2]}, v[3], &made) != FALSE; }},
        {"spawnVehicle", 4, false, [](const float* v) { return spawnVehicle(1, Vector3{v[0], v[1], v[2]}, v[3], &made) != FALSE; }},
        {"timecycleSet", 1, true, [](const float* v) { return timecycleSet(1, v[0]) != FALSE; }},
        {"timecycleVarSet", 1, false, [](const float* v) { return timecycleVarSet(1, v[0]) != FALSE; }},
        {"mapMarkerAdd", 3, true, [](const float* v) { return mapMarkerAdd(Vector3{v[0], v[1], v[2]}, 0) != 0; }},
        {"mapMarkerMove", 3, true, [](const float* v) { return mapMarkerMove(marked, Vector3{v[0], v[1], v[2]}) != FALSE; }},
        {"gameFieldSet", 1, false, [](const float* v) { return gameFieldSet(Entity{}, "weather.snow_level", v[0]) != FALSE; }},
        {"animSceneMake", 4, false, [](const float* v) { return animSceneMake(1, v) != 0; }},
        {"animSceneSet", 1, false, [](const float* v) { return animSceneSet(1, 1, VH_SCENE_FLOAT, v[0]) != FALSE; }},
        {"animSceneSet", 1, false, [](const float* v) { return animSceneSet(1, 1, VH_SCENE_INT, v[0]) != FALSE; }},
    };
    auto said = [](const char* name) {
        const std::string line = std::string(name) + ": a number is NaN or infinite, refused";
        std::lock_guard<std::mutex> lock(g_logLock);
        return std::count_if(g_logHistory.begin(), g_logHistory.end(), [&](const auto& l) { return l.second.find(line) != std::string::npos; });
    };
    // The marker follows an entity until a move that is taken: a refused one leaves it following
    auto follows = [] { return g_finiteMoved = Vector3{}, mapMarkersTick(), g_finiteMoved.x == 7 && g_finiteMoved.z == 9; };
    const bool before1 = marker == 5 && follows();
    bool after1 = false;
    for (const Row& r : rows) {
        auto forget = [] { std::lock_guard<std::mutex> lock(g_notFiniteLock); g_notFinite.clear(); };
        const int calls = g_finiteCalls;
        bool refused = true, once = true;  // each number alone: refused, one line, and none for the same again
        for (float bad : {NAN, INFINITY, -INFINITY})
            for (int i = 0; i < r.numbers; i++) {
                float v[4] = {1, 1, 1, 1};
                v[i] = bad;
                forget();
                const auto lines = said(r.name);
                refused = refused && !r.call(v) && said(r.name) == lines + 1;
                once = once && !r.call(v) && said(r.name) == lines + 1;
            }
        const bool quiet = g_finiteCalls == calls;
        if (!strcmp(r.name, "mapMarkerMove")) after1 = follows();
        forget();
        const auto lines = said(r.name);
        const float good[4] = {1, 1, 1, 1};
        const bool taken = r.call(good) == r.works && said(r.name) == lines && (!r.works || g_finiteCalls > calls);
        expect(refused && quiet && once && taken, (std::string(r.name) + ": NaN and infinity are refused in every place, the game isn't asked, and the log says it once").c_str());
    }
    expect(before1 && after1 && !follows(), "mapMarkerMove: a refused place leaves the marker following its entity; a good one ends that");
    { std::lock_guard<std::mutex> lock(g_notFiniteLock); g_notFinite.clear(); }
    const auto big = said("gameFieldSet"), bigScene = said("animSceneSet");
    expect(!gameFieldSet(Entity{}, "weather.snow_level", 1e300) && !animSceneSet(1, 1, VH_SCENE_FLOAT, 1e300) && said("gameFieldSet") == big + 1 &&
               said("animSceneSet") == bigScene + 1,
           "gameFieldSet, animSceneSet: a number too large for a float is refused, as it would become infinity");
    mapMarkerRemove(marker);
    for (auto& [id, fn] : fakes) g_natives.erase(id);
    g_current = before;
}

// B85: a made-up entity pool, 64 slots of 0x110 bytes. It starts 0xC8 into a page, so slot 14 has its type in page 0 and
// its place in page 1, slot 20 is all in page 1, and slot 44's place starts in page 2 and ends in page 3.
struct FakePool {  // the game's header
    uint64_t storage;
    uint32_t stride, capacity, used, reserved;
    uint64_t pages, freeHead, slots;
    uint32_t mask, pad;
};
constexpr uint32_t kPoolStride = 0x110, kPoolSlots = 64;
uint64_t g_poolStorage;
Vector3 g_poolAt[kPoolSlots];
int g_poolLookups, g_poolBadMode;
float g_coordsOff;    // what GET_ENTITY_COORDS adds to x
bool g_coordsNone;    // it answers 0,0,0
bool g_coordsAsks;    // it calls worldGetNear itself, as a plugin's hook on it can
int g_coordsGot;      // what that gave
void fakeEntityHandle(uint64_t entity, uint64_t* out, int mode) {
    g_poolLookups++;
    if (mode != 0) g_poolBadMode++;
    const uint64_t slot = (entity - g_poolStorage) / kPoolStride;
    if (slot != 7) out[0] = 0x1000 + slot, out[1] = 0x55;  // slot 7 has no handle
}
void fakeEntityCoords(NativeContext* c) {
    Vector3 v = g_poolAt[(c->args[0] - 0x1000) % kPoolSlots];
    v.x += g_coordsOff;
    Entity e;
    if (g_coordsAsks) g_coordsGot = worldGetNear(VH_WORLD_PEDS, &v, 20, &e, 1);
    if (g_coordsNone || static_cast<uint32_t>(c->args[2]) != 1) v = Vector3{};
    memcpy(c->ret, &v, 16);
}

void worldNearTests() {
    uint8_t* pages = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x5000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    uint8_t* items = pages + 0xC8;
    g_poolStorage = reinterpret_cast<uint64_t>(items);
    static uint32_t flags[kPoolSlots];
    static FakePool pool;
    static FakePool* global = &pool;
    pool = FakePool{g_poolStorage, kPoolStride, kPoolSlots, 14, 0, 0, 0, reinterpret_cast<uint64_t>(flags), 0x1FFFF, 0};
    const Vector3 p{-1000, -2000, 30};
    auto put = [&](int slot, float dx, float dy, float dz) {
        const Vector3 v{p.x + dx, p.y + dy, p.z + dz};
        const int16_t cell[2] = {static_cast<int16_t>(std::floor(v.x / 32)), static_cast<int16_t>(std::floor(v.y / 32))};
        const float f[3] = {v.x - 32.f * cell[0], v.y - 32.f * cell[1], v.z};
        memcpy(items + slot * kPoolStride + 0x70, f, 12), memcpy(items + slot * kPoolStride + 0x7C, cell, 4);
        g_poolAt[slot] = v, flags[slot] = 0x1FFFF;
    };
    auto types = [&](uint8_t t) {
        for (uint32_t i = 0; i < kPoolSlots; i++) items[i * kPoolStride + 0x30] = i == 6 ? 9 : t;
    };
    put(2, 1, 0, 0), put(3, 8, 0, 0), put(5, 0, -12, 0), put(6, 1, 0, 0), put(7, 1, 0, 0), put(8, 1, 0, 0), put(9, -4, 0, 0);
    put(10, 30, 0, 0), put(11, 2, 0, 30), put(12, 0, 8, 0), put(13, 0, 20, 0), put(14, 16, 0, 0), put(20, 1, 0, 0), put(44, -10, 0, 0);
    flags[8] = 0x1FFFE;  // a free slot
    const float nan = NAN;
    memcpy(items + 2 * kPoolStride + 0x70, &nan, 4);

    auto set = [](EnginePattern e, void* at) { const_cast<PatternResult&>(pattern(e)).at = static_cast<uint8_t*>(at); };
    for (EnginePattern e : {P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL}) set(e, &global);
    set(P_ENTITY_HANDLE, reinterpret_cast<void*>(&fakeEntityHandle));
    g_natives[0x6C660BB25792A0F9ull] = reinterpret_cast<void*>(&fakeEntityCoords);
    g_tickThread = GetCurrentThreadId();
    static Script standIn{nullptr, nullptr};
    g_current = &standIn;

    Entity out[kPoolSlots];
    auto ask = [&](int kind, float radius) {  // the slots listed, in order; "-1" for a refusal
        const int n = worldGetNear(kind, &p, radius, out, kPoolSlots);
        std::string s = n < 0 ? "-1" : "";
        for (int i = 0; i < n; i++) s += (i ? " " : "") + std::to_string(out[i].a - 0x1000);
        return s;
    };
    types(4);
    expect(ask(VH_WORLD_OBJECTS, 20) == "20 9 3 12 44 5 14 13",
           "worldGetNear: nearest first, a tie by slot, the edge in; not what is too far, high above, free, of another type, without a handle or at nan");
    g_poolLookups = 0;
    ask(VH_WORLD_OBJECTS, 20);
    expect(g_poolLookups == 9 && g_poolBadMode == 0, "worldGetNear: handles are looked up (mode 0) for what is in the radius only");
    expect(ask(VH_WORLD_OBJECTS, 40) == "20 9 3 12 44 5 14 13 10 11", "worldGetNear: a wider radius has the far and the high one");
    expect(ask(VH_WORLD_OBJECTS, 0.5f).empty(), "worldGetNear: 0 when nothing is near");
    out[1] = Entity{1, 2};
    expect(worldGetNear(VH_WORLD_OBJECTS, &p, 20, out, 1) == 8 && out[0].a == 0x1000 + 20 && out[1].a == 1 && out[1].b == 2,
           "worldGetNear: cap 1 gives the nearest and the whole count");
    expect(worldGetNear(VH_WORLD_OBJECTS, &p, 20, nullptr, 0) == 8, "worldGetNear: cap 0 counts");

    // The check against GET_ENTITY_COORDS, until it agreed once
    g_coordsNone = true;
    expect(ask(VH_WORLD_VEHICLES, 20) == "6 20 9 3 12 44 5 14 13", "worldGetNear: goes on while the native has no answer");
    g_coordsNone = false, g_coordsOff = 5;
    expect(ask(VH_WORLD_VEHICLES, 20) == "-1", "worldGetNear: -1 when the places don't agree with the native");
    g_coordsOff = 0;
    expect(ask(VH_WORLD_VEHICLES, 20) == "6 20 9 3 12 44 5 14 13", "worldGetNear: lists again once they agree");
    g_coordsOff = 5;
    expect(ask(VH_WORLD_VEHICLES, 20) == "6 20 9 3 12 44 5 14 13", "worldGetNear: and doesn't ask after that");
    g_coordsOff = 0;

    types(3), g_coordsAsks = true;
    expect(ask(VH_WORLD_PEDS, 20) == "20 9 3 12 44 5 14 13" && g_coordsGot == -1, "worldGetNear: peds; -1 for a call from inside the check");
    types(4), g_coordsAsks = false;
    expect(ask(VH_WORLD_PEDS, 20).empty(), "worldGetNear: no peds when none has a ped's type");

    // Part of the storage can't be read: what the calls above listed there must not be listed again
    DWORD old;
    VirtualProtect(pages + 0x1000, 0x1000, PAGE_NOACCESS, &old), VirtualProtect(pages + 0x3000, 0x1000, PAGE_READONLY, &old);
    expect(ask(VH_WORLD_OBJECTS, 20) == "9 3 12 44 5 13", "worldGetNear: leaves out an object whose place can't be read, not one read in two pieces");
    expect(ask(VH_WORLD_VEHICLES, 20) == "6 9 3 12 44 5 13", "worldGetNear: the same for vehicles");
    expect(worldGetAll(VH_WORLD_OBJECTS, out, kPoolSlots) == 10 && worldGetAll(VH_WORLD_VEHICLES, out, kPoolSlots) == 12,
           "worldGetAll: lists what it did: objects whose type can be read, and every vehicle");
    VirtualProtect(pages + 0x1000, 0x1000, PAGE_READWRITE, &old), VirtualProtect(pages + 0x3000, 0x1000, PAGE_READWRITE, &old);
    expect(ask(VH_WORLD_OBJECTS, 20) == "20 9 3 12 44 5 14 13", "worldGetNear: lists them again when it can be read");

    const Vector3 bad{NAN, 0, 0};
    const int k = VH_WORLD_OBJECTS;
    expect(worldGetNear(-1, &p, 20, out, 1) == -1 && worldGetNear(VH_WORLD_PICKUPS, &p, 20, out, 1) == -1 && worldGetNear(9, &p, 20, out, 1) == -1 &&
               worldGetNear(k, &p, 20, out, -1) == -1 && worldGetNear(k, &p, 20, nullptr, 1) == -1 && worldGetNear(k, nullptr, 20, out, 1) == -1 &&
               worldGetNear(k, &bad, 20, out, 1) == -1 && worldGetNear(k, &p, 0, out, 1) == -1 && worldGetNear(k, &p, -1, out, 1) == -1 &&
               worldGetNear(k, &p, NAN, out, 1) == -1 && worldGetNear(k, &p, INFINITY, out, 1) == -1,
           "worldGetNear: -1 for a bad argument");
    int other = 0;
    std::thread([&] { other = worldGetNear(k, &p, 20, out, 1); }).join();
    expect(other == -1, "worldGetNear: -1 off the script thread");
    pool.stride = 0x70;
    expect(ask(k, 20) == "-1", "worldGetNear: -1 when an entity is too small to hold a place");
    pool.stride = kPoolStride;
    const bool on = getHookFeature("worldGetNear") == 1;
    set(P_ENTITY_HANDLE, nullptr);
    expect(on && getHookFeature("worldGetNear") == 0 && ask(k, 20) == "-1", "worldGetNear: off when a pattern isn't found");

    for (EnginePattern e : {P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL}) set(e, nullptr);
    g_natives.erase(0x6C660BB25792A0F9ull);
    g_current = nullptr;
    g_tickThread = 0;
    VirtualFree(pages, 0, MEM_RELEASE);
}

// How worldGetNear and worldGetAll used to read a pool: a copy of the whole storage, in one read or region by region.
// Kept here to compare: the new way has to list the same.
struct OldPool {
    FakePool h{};
    std::vector<uint32_t> flags;
    std::vector<uint8_t> items;
    std::vector<std::pair<size_t, size_t>> readable;  // [from, to) offsets into items
    double copied = 0;                                // ms the copy took

    bool take(const FakePool& pool) {
        h = pool;
        flags.resize(h.capacity), items.resize(static_cast<size_t>(h.capacity) * h.stride), readable.clear();
        if (!memRead(reinterpret_cast<void*>(h.slots), flags.data(), flags.size() * 4)) return false;
        if (memRead(reinterpret_cast<void*>(h.storage), items.data(), items.size())) return readable.push_back({0, items.size()}), true;
        for (uint64_t a = h.storage, end = a + items.size(); a < end;) {
            MEMORY_BASIC_INFORMATION mi{};
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi))) break;
            const uint64_t to = std::min<uint64_t>(end, reinterpret_cast<uint64_t>(mi.BaseAddress) + mi.RegionSize);
            if (mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
                memRead(reinterpret_cast<void*>(a), items.data() + (a - h.storage), to - a))
                readable.push_back({a - h.storage, to - h.storage});
            a = to;
        }
        return true;
    }
    bool has(size_t off, size_t n) const {
        const size_t end = off + n;
        for (const auto& r : readable)
            if (off >= r.first && off < r.second && (off = r.second) >= end) return true;
        return false;
    }
    bool listed(int kind, uint32_t i) const {
        const size_t at = static_cast<size_t>(i) * h.stride + 0x30;
        return (flags[i] & h.mask) == h.mask && (kind == VH_WORLD_VEHICLES || (has(at, 1) && items[at] == (kind == VH_WORLD_PEDS ? 3 : 4)));
    }
};
FakePool g_bigPool;
void bigPoolHandle(uint64_t entity, uint64_t* out, int) {  // two slots of eleven have no handle
    const uint64_t slot = (entity - g_bigPool.storage) / g_bigPool.stride;
    if (slot % 11 > 1) out[0] = 0x1000 + slot, out[1] = 0x55;
}
std::vector<uint64_t> oldAll(const OldPool& c, int kind) {
    std::vector<uint64_t> out;
    for (uint32_t i = 0; i < c.h.capacity; i++) {
        uint64_t e[2] = {};
        if (c.listed(kind, i)) bigPoolHandle(c.h.storage + static_cast<uint64_t>(i) * c.h.stride, e, 0);
        if (e[0]) out.push_back(e[0]);
    }
    return out;
}
std::vector<uint64_t> oldNear(const OldPool& c, int kind, const Vector3& p, float radius) {
    std::vector<std::pair<double, uint64_t>> hits;  // the handle has the slot in it, so a tie is by slot
    for (uint32_t i = 0; i < c.h.capacity; i++) {
        const size_t at = static_cast<size_t>(i) * c.h.stride + 0x70;
        if (!c.listed(kind, i) || !c.has(at, 0x10)) continue;
        float f[3];
        int16_t cell[2];
        memcpy(f, &c.items[at], 12), memcpy(cell, &c.items[at + 0xC], 4);
        const double x = f[0] + 32.0 * cell[0] - p.x, y = f[1] + 32.0 * cell[1] - p.y, z = static_cast<double>(f[2]) - p.z, d2 = x * x + y * y + z * z;
        uint64_t e[2] = {};
        if (d2 <= static_cast<double>(radius) * radius) bigPoolHandle(c.h.storage + static_cast<uint64_t>(i) * c.h.stride, e, 0);
        if (e[0]) hits.push_back({d2, e[0]});
    }
    std::sort(hits.begin(), hits.end());
    std::vector<uint64_t> out;
    for (const auto& hit : hits) out.push_back(hit.second);
    return out;
}

// Pools made up at random, with pages that can't be read: the lists are the old way's. Then the time both take for a pool
// of the objects' size. Runs after worldNearTests: the places have agreed with GET_ENTITY_COORDS there.
void poolReadTests() {
    constexpr size_t kPageSize = 0x1000, kRoom = 28000 * 0x110;
    OnScriptThread on;
    static Script standIn{nullptr, nullptr};
    Script* const wasScript = std::exchange(g_current, &standIn);
    static FakePool* global = &g_bigPool;
    auto set = [](EnginePattern e, void* at) { const_cast<PatternResult&>(pattern(e)).at = static_cast<uint8_t*>(at); };
    for (EnginePattern e : {P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL}) set(e, &global);
    set(P_ENTITY_HANDLE, reinterpret_cast<void*>(&bigPoolHandle));
    uint32_t seed = 85;
    auto random = [&](uint32_t below) { return seed = seed * 1664525 + 1013904223, (seed >> 8) % below; };
    const Vector3 p{-1000, -2000, 30};
    static Entity out[28000];
    std::vector<uint32_t> flags;
    // a pool of CAPACITY at START, USED of 100 slots in use, the places within about REACH cells of P
    auto fill = [&](uint8_t* start, uint32_t stride, uint32_t capacity, uint32_t used, int reach) {
        flags.assign(capacity, 0);
        uint32_t count = 0;
        for (uint32_t i = 0; i < capacity; i++) {
            uint8_t* e = start + static_cast<size_t>(i) * stride;
            const bool in = random(100) < used;
            flags[i] = in ? 0x1FFFF | random(4) << 20 : random(3) ? 0 : 0x1FFFE;
            count += in;
            e[0x30] = static_cast<uint8_t>(random(10) ? random(3) + 2 : random(256));
            float f[3] = {random(3200) / 100.f, random(3200) / 100.f, random(6000) / 100.f};
            if (!random(20)) f[random(3)] = random(2) ? NAN : INFINITY;
            const int16_t cell[2] = {static_cast<int16_t>(-32 + static_cast<int>(random(2 * reach + 1)) - reach),
                                     static_cast<int16_t>(-63 + static_cast<int>(random(2 * reach + 1)) - reach)};
            memcpy(e + 0x70, f, 12), memcpy(e + 0x7C, cell, 4);
        }
        g_bigPool = FakePool{reinterpret_cast<uint64_t>(start), stride, capacity, count, 0, 0, 0, reinterpret_cast<uint64_t>(flags.data()), 0x1FFFF, 0};
    };
    auto same = [&](const std::vector<uint64_t>& want, int n) {
        bool ok = n == static_cast<int>(want.size());
        for (int i = 0; ok && i < n; i++) ok = out[i].a == want[i] && out[i].b == 0x55;
        return ok;
    };
    int wrongNear = 0, wrongAll = 0, wrongPages = 0, outOfSet = 0, outRead = 0, outAsked = 0, listed = 0, whole = 0, parts = 0, guards = 0, guardsLeft = 0;
    for (int round = 0; round < 120; round++) {
        auto* m = static_cast<uint8_t*>(VirtualAlloc(nullptr, kRoom, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!m) return expect(false, "pool read: no memory for the test");
        static const uint32_t kStride[] = {0x80, 0x110, 0x2A8, 0xFF0, 0x1A30};
        const uint32_t stride = kStride[random(5)], capacity = 1 + random(600);
        fill(m + random(0x1000) / 8 * 8, stride, capacity, 10 + random(90), 2);
        std::vector<uint8_t*> guarded;
        if (round % 4) {  // some pages no one can read, some that can only be read, some given back, some guard pages
            for (uint8_t* at = m; at < m + static_cast<size_t>(capacity + 1) * stride + kPageSize; at += kPageSize) {
                DWORD old;
                const uint32_t what = random(24);
                if (what == 0) VirtualProtect(at, kPageSize, PAGE_NOACCESS, &old);
                if (what == 1) VirtualProtect(at, kPageSize, PAGE_READONLY, &old);
                if (what == 2) VirtualFree(at, kPageSize, MEM_DECOMMIT);
                if (what == 3 && VirtualProtect(at, kPageSize, PAGE_READWRITE | PAGE_GUARD, &old)) guarded.push_back(at);
            }
        }
        if (round % 3 == 0) SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));  // then the quick check knows none
        if (round % 12 == 0) {  // no page was changed here, so only the trim can make it ask VirtualQuery
            uint8_t one = 1;
            const uint32_t before = g_regionQueries;
            memPagesCheck((static_cast<uintptr_t>(g_bigPool.storage) + 0x30) / kPageSize * kPageSize, &one, 1, true);
            outOfSet++, outRead += one, outAsked += g_regionQueries != before;
        }
        std::vector<uint8_t> quick((static_cast<size_t>(capacity) * stride) / kPageSize + 1, 1), slow = quick;
        memPagesCheck(reinterpret_cast<uintptr_t>(m), quick.data(), quick.size(), true);
        memPagesCheck(reinterpret_cast<uintptr_t>(m), slow.data(), slow.size(), false);
        wrongPages += quick != slow;
        for (int kind = VH_WORLD_PEDS; kind <= VH_WORLD_OBJECTS; kind++) {
            const float radius = 5.f + random(80);
            const int near_ = worldGetNear(kind, &p, radius, out, 28000);
            OldPool was;
            was.take(g_bigPool);
            const auto want = oldNear(was, kind, p, radius);
            wrongNear += !same(want, near_), listed += static_cast<int>(want.size());
            wrongAll += !same(oldAll(was, kind), worldGetAll(kind, out, 28000));
            (was.readable.size() == 1 && was.readable[0].second == was.items.size() ? whole : parts)++;
        }
        for (uint8_t* at : guarded) {
            MEMORY_BASIC_INFORMATION mi{};
            guards++, guardsLeft += VirtualQuery(at, &mi, sizeof(mi)) && (mi.Protect & PAGE_GUARD);
        }
        VirtualFree(m, 0, MEM_RELEASE);
    }
    char line[300];
    snprintf(line, sizeof(line), " (%d lists: %d of a pool read whole, %d of one with pages missing, %d entities listed)", whole + parts, whole, parts, listed);
    expect(!wrongNear && whole > 30 && parts > 100 && listed > 1000, (std::string("worldGetNear: the same list as a copy of the whole pool gives") + line).c_str());
    expect(!wrongAll, "worldGetAll: the same list too");
    expect(!wrongPages, "memPagesCheck: the quick way and VirtualQuery alone say the same of each page");
    expect(outRead == outOfSet && outAsked > 0, "memPagesCheck: a page out of the working set is asked about with VirtualQuery, and can be read");
    expect(guards > 20 && guardsLeft == guards, "worldGetNear, worldGetAll: a guard page in the pool is still one after");

    // The objects' pool as it was in the game: 27,500 slots of 0x110 bytes, about 4,700 in use, a few within 20 m. It is in a
    // region of 256 MB, all of it in use, as the game's heaps are big: VirtualQuery goes through all of it
    constexpr size_t kRegion = 256u << 20;
    auto* m = static_cast<uint8_t*>(VirtualAlloc(nullptr, kRegion, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!m) return expect(false, "pool read: no memory for the timing");
    for (size_t i = 0; i < kRegion; i += kPageSize) m[i] = 1;
    fill(m + 0xC8, 0x110, 27500, 17, 12);
    LARGE_INTEGER hz;
    QueryPerformanceFrequency(&hz);
    auto ms = [&] {
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        return 1000.0 * t.QuadPart / hz.QuadPart;
    };
    std::vector<uint8_t> other(96 << 20);
    std::vector<double> oldMs, newMs, allMs;
    int differ = 0, unasked = 0;
    OldPool kept;
    for (int i = 0; i < 21; i++) {
        // Other memory is written before each call, so the pool isn't in the processor's cache, as in a frame of the game
        auto cool = [&] { for (size_t k = 0; k < other.size(); k += 64) other[k]++; };
        cool();
        double t = ms();
        kept.take(g_bigPool);
        const auto want = oldNear(kept, VH_WORLD_OBJECTS, p, 20);
        oldMs.push_back(ms() - t);
        cool();
        const uint32_t asked = g_regionQueries;
        t = ms();
        const int n = worldGetNear(VH_WORLD_OBJECTS, &p, 20, out, 28000);
        newMs.push_back(ms() - t);
        differ += !same(want, n), unasked += g_regionQueries == asked;
        cool();
        t = ms();
        worldGetAll(VH_WORLD_OBJECTS, nullptr, 0);
        allMs.push_back(ms() - t);
    }
    for (auto* v : {&oldMs, &newMs, &allMs}) std::sort(v->begin(), v->end());
    snprintf(line, sizeof(line), "worldGetNear: 27,500 objects, %u used: %.3f ms (%.3f to %.3f), the old way %.3f ms (%.3f to %.3f); worldGetAll %.3f ms",
             g_bigPool.used, newMs[10], newMs[0], newMs[20], oldMs[10], oldMs[0], oldMs[20], allMs[10]);
    // The quickest of each: another program can slow any one call. The time itself is only printed: a slow PC isn't a bug
    expect(!differ && newMs[0] < oldMs[0], line);
    expect(unasked > 0, "worldGetNear: a pool in use is read with no VirtualQuery");
    VirtualFree(m, 0, MEM_RELEASE);
    for (EnginePattern e : {P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL, P_ENTITY_HANDLE}) set(e, nullptr);
    g_current = wasScript;
}

// The pool's storage goes away while a call walks it. The stand-in for the game's handle function takes the pages: it runs
// in the middle of the walk, as the game's own threads can.
uint8_t* g_goingPool;
int g_goingFaults;
LONG CALLBACK goingFault(EXCEPTION_POINTERS* e) {
    const EXCEPTION_RECORD& r = *e->ExceptionRecord;
    const auto from = reinterpret_cast<uintptr_t>(g_goingPool);
    if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.ExceptionInformation[1] >= from && r.ExceptionInformation[1] < from + 0x9000) g_goingFaults++;
    return EXCEPTION_CONTINUE_SEARCH;
}
void goingHandle(uint64_t entity, uint64_t* out, int) {
    const uint64_t slot = (entity - g_bigPool.storage) / g_bigPool.stride, page = (entity + 0x30 - reinterpret_cast<uint64_t>(g_goingPool)) / 0x1000;
    DWORD old;
    if (slot == 0) VirtualProtect(g_goingPool + 0x2000, 0x2000, PAGE_NOACCESS, &old);
    if (page == 5) VirtualProtect(g_goingPool + 0x6000, 0x2000, PAGE_NOACCESS, &old);
    out[0] = 0x1000 + slot, out[1] = 0x55;
}
void poolGoesTests() {
    constexpr uint32_t kSlots = 128;  // 0x110 bytes each, from 0xC8 on: pages 0 to 8, about 15 slots a page
    auto* m = g_goingPool = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x9000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!m) return expect(false, "pool goes: no memory for the test");
    OnScriptThread on;
    static Script standIn{nullptr, nullptr};
    Script* const wasScript = std::exchange(g_current, &standIn);
    static FakePool* global = &g_bigPool;
    auto set = [](EnginePattern e, void* at) { const_cast<PatternResult&>(pattern(e)).at = static_cast<uint8_t*>(at); };
    for (EnginePattern e : {P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL}) set(e, &global);
    set(P_ENTITY_HANDLE, reinterpret_cast<void*>(&goingHandle));
    static uint32_t flags[kSlots];
    std::fill(flags, flags + kSlots, 0x1FFFFu);
    for (uint32_t i = 0; i < kSlots; i++) m[0xC8 + i * kPoolStride + 0x30] = 4;  // all are objects at 0,0,0, so a tie is by slot
    g_bigPool = FakePool{reinterpret_cast<uint64_t>(m + 0xC8), kPoolStride, kSlots, kSlots, 0, 0, 0, reinterpret_cast<uint64_t>(flags), 0x1FFFF, 0};
    const Vector3 p{0, 0, 0};
    Entity out[kSlots];
    void* const handler = AddVectoredExceptionHandler(1, &goingFault);
    auto walk = [&](bool near_, int kind) { return near_ ? worldGetNear(kind, &p, 20, out, kSlots) : worldGetAll(kind, out, kSlots); };
    // The slots that have none of the bytes the call reads in pages 2, 3, 6 and 7, in order. Pages 2 and 3 go together, and
    // the check after the first fault finds both. Pages 6 and 7 go later: a fault for each
    auto right = [&](bool near_, int kind) {
        std::vector<uint64_t> want;
        for (uint32_t i = 0; i < kSlots; i++) {
            const uint32_t e = 0xC8 + i * kPoolStride;
            auto gone = [&](uint32_t at) { const uint32_t page = (e + at) / 0x1000; return page == 2 || page == 3 || page == 6 || page == 7; };
            if (!(kind != VH_WORLD_VEHICLES && gone(0x30)) && !(near_ && (gone(0x70) || gone(0x7F)))) want.push_back(0x1000 + i);
        }
        g_goingFaults = 0;
        const int n = walk(near_, kind), faults = g_goingFaults;
        bool ok = n == static_cast<int>(want.size()) && n > 50 && n < 80 && faults == 3;
        for (int i = 0; ok && i < n; i++) ok = out[i].a == want[i];
        if (!ok) printf("  pool goes: near %d, kind %d: %d listed, %d wanted, %d faults\n", near_, kind, n, static_cast<int>(want.size()), faults);
        DWORD old;
        VirtualProtect(m, 0x9000, PAGE_READWRITE, &old);
        return ok;
    };
    expect(right(false, VH_WORLD_OBJECTS), "worldGetAll: pages that go away during the walk are left out, with 3 faults, not one for each slot");
    expect(right(true, VH_WORLD_OBJECTS), "worldGetNear: the same");
    expect(right(true, VH_WORLD_VEHICLES), "worldGetNear: the same for vehicles");
    set(P_ENTITY_HANDLE, reinterpret_cast<void*>(&bigPoolHandle));
    g_goingFaults = 0;
    const int all = walk(false, VH_WORLD_OBJECTS), near_ = walk(true, VH_WORLD_OBJECTS);
    expect(all == near_ && all > 100 && g_goingFaults == 0, "worldGetAll, worldGetNear: the next call has the pages again");
    if (handler) RemoveVectoredExceptionHandler(handler);
    VirtualFree(m, 0, MEM_RELEASE);
    for (EnginePattern e : {P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL, P_ENTITY_HANDLE}) set(e, nullptr);
    g_current = wasScript;
}

// B86: raycast and worldToScreen over fake natives
std::vector<uint64_t> g_probeCells;
uint32_t g_rayHandle = 3, g_rayState = 2, g_rayStruck = 1;
bool g_rayRead, g_rayArgsRight;
void fakeProbe(NativeContext* c) {
    g_probeCells.assign(c->args, c->args + c->argc);
    c->ret[0] = g_rayHandle;
}
void fakeRayResult(NativeContext* c) {
    g_rayRead = true;
    g_rayArgsRight = c->argc == 6 && c->args[0] == 3 && c->args[2] % 16 == 0 && c->args[3] % 16 == 0 && c->args[4] % 16 == 0 && c->args[5] == 1;
    c->ret[0] = g_rayState;
    if (!g_rayArgsRight || g_rayState != 2) return;  // as the game: nothing is written unless it is done
    *reinterpret_cast<uint32_t*>(c->args[1]) = g_rayStruck;
    if (!g_rayStruck) return;
    const float end[4] = {1, 2, 3, 9}, normal[4] = {0, 0, 1, 9};
    const uint64_t entity[2] = {7, 8};
    memcpy(reinterpret_cast<void*>(c->args[2]), end, 16);
    memcpy(reinterpret_cast<void*>(c->args[3]), normal, 16);
    memcpy(reinterpret_cast<void*>(c->args[4]), entity, 16);
}
bool g_onScreen = true;
void fakeToScreen(NativeContext* c) {
    *reinterpret_cast<float*>(c->args[2]) = g_onScreen ? 0.25f : -1.f;
    *reinterpret_cast<float*>(c->args[3]) = g_onScreen ? 0.75f : -1.f;
    c->ret[0] = g_onScreen;
}
// gravitySet and the rest, on stand-ins for the game's functions that lead to each other the way the game's do, and a car pool of three slots.
float g_gravityIs = 9.8f, g_gravityCars = 1.f;
int g_gravityCalls, g_gravityResets;
bool g_gravityFaults;
void fakeGravitySet(const float* v) {
    g_gravityCalls++;
    if (g_gravityFaults) RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, nullptr);
    g_gravityIs = v[0] || v[1] ? -1.f : -v[2], g_gravityCars = g_gravityIs / 9.8f;  // the game's own gives the cars their share as well
}
void fakeGravityReset() { g_gravityResets++, g_gravityIs = 9.8f, g_gravityCars = 1.f; }
void fakeGravityCars(float share) { g_gravityCars = share; }
void gravityTests() {
    HMODULE self = g_self;
    g_self = GetModuleHandleW(nullptr);
    g_tickThread = GetCurrentThreadId();
    const HMODULE mine = g_self, other = GetModuleHandleW(L"kernel32.dll");
    expect(getHookFeature("gravitySet") == 0 && !gravitySet(mine, 3.f) && !gravityReset(mine) && gravityGet() == 0, "gravity: off when the patterns aren't found");

    auto* code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x4000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    uint8_t *set = code, *reset = code + 0x1000, *cars = code + 0x2000, *car = code + 0x3000;
    auto jumpTo = [](uint8_t* at, void* f) { at[0] = 0x48, at[1] = 0xB8, memcpy(at + 2, &f, 8), at[10] = 0xFF, at[11] = 0xE0; };
    auto link = [](uint8_t* from, uint8_t* to) { const int32_t d = static_cast<int32_t>(to - from - 4); memcpy(from, &d, 4); };
    jumpTo(set, reinterpret_cast<void*>(&fakeGravitySet)), jumpTo(reset, reinterpret_cast<void*>(&fakeGravityReset));
    jumpTo(cars, reinterpret_cast<void*>(&fakeGravityCars));
    link(reset + 0x16, set), link(set + 0xC1, cars), link(cars + 0x74, car);
    constexpr uint32_t kSize = 0x460;
    static uint8_t bodies[3 * kSize];
    uint32_t slots[3] = {0x80000000u, 0, 0x80000000u};  // the second is free
    auto model = [&](int i, uint64_t v) { memcpy(bodies + i * kSize + 8, &v, 8); };
    model(0, 0x10000), model(1, 0), model(2, 0x20003);
    uint8_t pool[0x40]{};
    auto put = [&](int at, auto v) { memcpy(pool + at, &v, sizeof(v)); };
    put(0, &bodies[0]), put(8, kSize), put(0xC, uint32_t{3}), put(0x28, &slots[0]), put(0x30, 0x80000000u);
    uint8_t* poolAt = pool;
    auto place = [](EnginePattern e, void* at) { const_cast<PatternResult&>(pattern(e)).at = static_cast<uint8_t*>(at); };
    place(P_GRAVITY_SET, set), place(P_GRAVITY_RESET, reset), place(P_GRAVITY_STRENGTH, &g_gravityIs), place(P_GRAVITY_CARS, cars);
    place(P_GRAVITY_CAR_POOL, &poolAt), place(P_GRAVITY_CAR, car);

    expect(getHookFeature("gravitySet") == 1 && getHookFeature("gravityGet") == 1 && gravityGet() == 9.8f, "gravity: on with them");
    expect(!gravitySet(nullptr, 3.f) && !gravitySet(mine, 1.5f) && !gravitySet(mine, 9.9f) && !gravitySet(mine, 0) && !gravitySet(mine, -3.f) &&
               !gravitySet(mine, NAN) && !gravitySet(mine, INFINITY) && !g_gravityCalls,
           "gravity: no module, or a strength outside 1.6 to 9.8, changes nothing");
    BOOL off = TRUE;
    std::thread([&] { off = gravitySet(mine, 3.f) || gravityReset(mine); }).join();
    expect(!off && !g_gravityCalls && !g_gravityResets, "gravity: refused off the script thread");
    expect(gravitySet(mine, 3.f) && gravityGet() == 3.f && g_gravityCalls == 1, "gravity: 3.0 goes in, straight down");
    expect(g_gravityCars == 1.f, "gravity: and the cars keep their normal share, so it doesn't count twice for them");
    gravityTick();
    expect(g_gravityCalls == 1, "gravity: once it is in, the tick leaves it alone");
    expect(!gravityReset(other) && gravityGet() == 3.f, "gravity: a plugin that doesn't hold it can't put it back");
    gravityDrop(other);
    expect(gravityGet() == 3.f, "gravity: another plugin's end leaves it");
    expect(gravitySet(other, 6.f) && gravityGet() == 6.f && !gravityReset(mine), "gravity: the last plugin that sets it holds it");
    gravityDrop(mine);
    expect(gravityGet() == 6.f, "gravity: the end of the one before it leaves it");
    gravityDrop(other);
    expect(gravityGet() == 9.8f && g_gravityResets == 1, "gravity: the holder's end puts the game's own back");
    gravityDrop(other);
    expect(g_gravityResets == 1 && !gravityReset(other), "gravity: only once");
    expect(gravitySet(mine, 1.6f) && gravityReset(mine) && gravityGet() == 9.8f && g_gravityResets == 2, "gravity: gravityReset puts it back");
    expect(gravitySet(other, 3.f) && gravitySet(mine, 9.8f) && gravityGet() == 9.8f && g_gravityResets == 3 && !gravityReset(other),
           "gravity: 9.8 puts the game's own back whoever set it last, and the one before can't undo that");

    g_gravityCalls = 0, model(2, 3);  // taken, and only flag bits where its model goes
    expect(gravitySet(mine, 3.f) && !g_gravityCalls && gravityGet() == 9.8f, "gravity: waits while a car has no model yet");
    gravityTick();
    expect(!g_gravityCalls, "gravity: and goes on waiting");
    model(2, 0x20003), gravityTick();
    expect(g_gravityCalls == 1 && gravityGet() == 3.f, "gravity: goes in once the car has one");
    model(0, 0), gravityDrop(mine);
    expect(gravityGet() == 3.f, "gravity: going back waits for the car too");
    model(0, 0x10000), gravityTick();
    expect(gravityGet() == 9.8f, "gravity: and then it goes back, with the plugin gone");
    poolAt = nullptr, g_gravityCalls = 0;
    expect(gravitySet(mine, 3.f) && !g_gravityCalls, "gravity: waits while the game has no car pool");
    poolAt = pool, put(0xC, uint32_t{0x20001}), gravityTick();
    expect(!g_gravityCalls, "gravity: a pool larger than the game's index can hold isn't walked");
    put(0xC, uint32_t{3}), g_gravityFaults = true;
    for (int i = 0; i < 5; i++) gravityTick();
    expect(g_gravityCalls == 3 && gravityGet() == 9.8f, "gravity: given up after three faults in the game's function");
    g_gravityCalls = 0;
    expect(gravitySet(mine, 3.f) && g_gravityCalls == 1, "gravity: a new call tries again");
    for (int i = 0; i < 5; i++) gravityTick();
    g_gravityFaults = false;
    gravityDrop(mine), g_gravityIs = 3.f;  // nobody holds it, and it isn't the game's own: as when going back was given up
    expect(!gravityReset(mine) && gravityGet() == 3.f && gravitySet(mine, 9.8f) && gravityGet() == 9.8f, "gravity: 9.8 also works when nobody holds it");
    gravityDrop(mine);

    link(set + 0xC1, car);
    expect(getHookFeature("gravitySet") == 0 && !gravitySet(mine, 3.f) && gravityGet() == 0, "gravity: off when the game's functions don't lead to each other as they did");
    for (EnginePattern e : {P_GRAVITY_SET, P_GRAVITY_RESET, P_GRAVITY_STRENGTH, P_GRAVITY_CARS, P_GRAVITY_CAR_POOL, P_GRAVITY_CAR}) place(e, nullptr);
    VirtualFree(code, 0, MEM_RELEASE);
    g_self = self;
}
void raycastTests() {
    HMODULE self = g_self;
    g_self = GetModuleHandleW(nullptr);  // this exe exports ViceHook's functions as well
    expect(getHookFeature("raycast") == 0 && getHookFeature("worldToScreen") == 0, "raycast: feature 0 without the natives");
    g_tickThread = GetCurrentThreadId();
    static Script standIn{nullptr, nullptr};
    g_current = &standIn;
    g_natives[0x5CE1AA79C886F927ull] = reinterpret_cast<void*>(&fakeProbe);      // START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE
    g_natives[0xAEF704E212175383ull] = reinterpret_cast<void*>(&fakeRayResult);  // GET_SHAPE_TEST_RESULT
    g_natives[0x3374F13934AF2850ull] = reinterpret_cast<void*>(&fakeToScreen);   // GET_SCREEN_COORD_FROM_WORLD_COORD
    expect(getHookFeature("raycast") == 1 && getHookFeature("worldToScreen") == 1, "raycast: feature 1 with the natives");
    const Vector3 from{1, 2, 3, 0}, to{4, 5, 6, 0};
    const Entity ped{11, 12};
    auto zero = [](const VhRayHit& h) { const VhRayHit none{}; return !memcmp(&h, &none, sizeof h); };
    VhRayHit h;
    memset(&h, 0x55, sizeof h);
    expect(raycast(&from, &to, VH_RAY_ALL, ped, VH_RAY_THROUGH_GLASS, &h) == 1 && h.pos.x == 1 && h.pos.y == 2 && h.pos.z == 3 &&
               h.normal.x == 0 && h.normal.z == 1 && h.entity.a == 7 && h.entity.b == 8, "raycast: a hit fills the point, normal and entity");
    expect(g_rayArgsRight, "raycast: the result is read by its handle, into 16-byte aligned memory, entities only");
    float a[4] = {}, b[4] = {};
    if (g_probeCells.size() == 8) memcpy(a, &g_probeCells[0], 16), memcpy(b, &g_probeCells[2], 16);
    expect(g_probeCells.size() == 8 && a[0] == 1 && a[1] == 2 && a[2] == 3 && b[0] == 4 && b[1] == 5 && b[2] == 6 &&
               static_cast<uint32_t>(g_probeCells[4]) == 0xFFFFFFFFu && g_probeCells[5] == 11 && g_probeCells[6] == 12 && g_probeCells[7] == 7,
           "raycast: the ray gets from, to, flags, the ignored entity and options");
    expect(raycast(&from, &to, VH_RAY_ALL, Entity{}, VH_RAY_GLASS_STOPS, nullptr) == 1, "raycast: a null hit gives only the answer");
    g_rayStruck = 0;
    memset(&h, 0x55, sizeof h);
    expect(raycast(&from, &to, VH_RAY_ALL, ped, 4, &h) == 0 && zero(h), "raycast: 0 and all zeros for a miss");
    g_rayStruck = 1;
    for (uint32_t state : {0u, 1u}) {
        g_rayState = state;
        memset(&h, 0x55, sizeof h);
        expect(raycast(&from, &to, VH_RAY_ALL, ped, 4, &h) == -1 && zero(h), "raycast: -1, not a miss, when the game gives no result");
    }
    g_rayState = 2, g_rayHandle = 0, g_rayRead = false;
    expect(raycast(&from, &to, VH_RAY_ALL, ped, 4, &h) == -1 && !g_rayRead, "raycast: -1 when no result slot is free, and nothing is read");
    g_rayHandle = 3;
    expect(raycast(nullptr, &to, VH_RAY_ALL, ped, 4, &h) == -1 && raycast(&from, nullptr, VH_RAY_ALL, ped, 4, &h) == -1, "raycast: -1 for a null point");
    const Vector3 bad{0, NAN, 0, 0}, endless{0, 0, INFINITY, 0};
    g_probeCells.clear();
    expect(raycast(&bad, &to, VH_RAY_ALL, ped, 4, &h) == -1 && raycast(&from, &endless, VH_RAY_ALL, ped, 4, &h) == -1 && g_probeCells.empty(),
           "raycast: -1 for a point that isn't finite, and the game isn't asked");

    float x = 0, y = 0;
    expect(worldToScreen(&from, &x, &y) && x == 0.25f && y == 0.75f, "worldToScreen: x and y of a point on the screen");
    g_onScreen = false;
    expect(!worldToScreen(&from, &x, &y) && x == -1 && y == -1, "worldToScreen: FALSE and -1, -1 off the screen");
    g_onScreen = true;
    expect(!worldToScreen(nullptr, &x, &y) && worldToScreen(&from, nullptr, nullptr), "worldToScreen: a null point is FALSE, null outputs are fine");
    expect(!worldToScreen(&bad, &x, &y) && x == -1 && y == -1, "worldToScreen: FALSE for a point that isn't finite");

    int ray = 1;
    BOOL seen = TRUE;
    g_rayRead = false;
    memset(&h, 0x55, sizeof h), x = y = 0;
    std::thread([&] { ray = raycast(&from, &to, VH_RAY_ALL, ped, 4, &h), seen = worldToScreen(&from, &x, &y); }).join();
    expect(ray == -1 && !seen && x == -1 && y == -1 && zero(h) && !g_rayRead, "raycast, worldToScreen: -1 and FALSE off the script thread");
    for (uint64_t id : {0x5CE1AA79C886F927ull, 0xAEF704E212175383ull, 0x3374F13934AF2850ull}) g_natives.erase(id);
    g_self = self;
    g_current = nullptr;
    g_tickThread = 0;
}

bool g_fakeBat;  // W26: the bat is in the fake wheel
int g_fakeTakes;
void fakeWheelPed(NativeContext* c) { c->ret[0] = 1, c->ret[1] = 1; }
void fakeWheelInventory(NativeContext* c) { c->ret[0] = 7; }
void fakeWheelSlotCount(NativeContext* c) { c->ret[0] = g_fakeBat && static_cast<uint32_t>(c->args[2]) == 0x1D2757A5; }
void fakeWheelInSlot(NativeContext* c) {
    uint64_t* out = reinterpret_cast<uint64_t*>(c->args[4]);
    out[1] = 0xABC, out[2] = 0x29E48687;
}
void fakeWheelTake(NativeContext*) { g_fakeTakes++, g_fakeBat = false; }
int g_fakeHeld;  // the count by GUID: the bat still owned, put away outside the wheel's slots
void fakeWheelHasWeapon(NativeContext* c) { c->ret[0] = 0; }  // HAS_PED_GOT_WEAPON: no
void fakeWheelCountByGuid(NativeContext* c) { c->ret[0] = reinterpret_cast<uint64_t*>(c->args[1])[1] == 0xABC ? g_fakeHeld : 0; }

// B105: a slow take gets FALSE after 2 s, and stays known until the game's state says it has ended: no second one before that
uint32_t g_fakeTakeState;
void fakeTakeState(NativeContext* c) { c->ret[0] = c->args[1] == 655360 ? g_fakeTakeState : 0; }
void takeTests() {
    g_natives[0x370F26D5ED02CF31ull] = reinterpret_cast<void*>(&fakeTakeState);
    g_tickThread = GetCurrentThreadId();
    static Script standIn{nullptr, nullptr};
    g_current = &standIn;
    auto looks = [](int n) { while (n--) takeTick(); };
    g_fakeTakeState = 3;
    const uint32_t slow = takeStart(7, 655360, 0, 0, 0x7BCB8955, 108, 2);
    looks(40);
    expect(!takeAnswer(slow) && !takeBusy().empty(), "takeItem: no answer while the game works on it, and no second take");
    Sleep(2100);
    looks(1);
    const bool late = takeAnswer(slow) == -1 && !takeBusy().empty();
    looks(40);
    expect(late && takeAnswer(slow) == -1 && !takeBusy().empty(), "takeItem: a slow take is FALSE after 2 s, and no second one starts while it can still land");
    g_fakeTakeState = 5;
    looks(1);
    expect(takeAnswer(slow) == -1 && takeBusy().empty(), "takeItem: the next take can start once the slow one has ended");
    const uint32_t quick = takeStart(7, 655360, 0, 0, 0x7BCB8955, 108, 2);
    looks(1);
    const uint32_t next = takeStart(7, 655360, 0, 0, 0x7BCB8955, 106, 2);
    expect(quick != next && takeAnswer(quick) == 1 && !takeAnswer(next), "takeItem: a take's answer stays readable when the next one has started");
    g_fakeTakeState = 6;
    looks(1);
    expect(takeAnswer(next) == -1 && takeBusy().empty(), "takeItem: one that the game failed is FALSE and over");
    g_natives.erase(0x370F26D5ED02CF31ull);
    g_current = nullptr;
    g_tickThread = 0;
}

// W26: wheelItemRemove off a script fiber can't wait to see the item go, so it isn't TRUE: ViceHook's script takes it
void wheelRemoveTests() {
    const std::pair<uint64_t, void (*)(NativeContext*)> fakes[] = {
        {0x6471F11FF69D8A77ull, &fakeWheelPed}, {0x5C09919CEC2DCB5Dull, &fakeWheelInventory},
        {0x60C53ABAFCC11B47ull, &fakeWheelSlotCount}, {0x4DA0A53541FEDA8Eull, &fakeWheelInSlot}, {0x6E7EEB7AAE3C48EAull, &fakeWheelTake},
        {0xFDC7DDEE3681F2DCull, &fakeWheelCountByGuid}, {0x770BD74372134FD0ull, &fakeWheelHasWeapon}};
    for (const auto& f : fakes) g_natives[f.first] = reinterpret_cast<void*>(f.second);
    g_tickThread = GetCurrentThreadId();
    static Script standIn{nullptr, nullptr};  // the script thread with no fiber, as an unload handler or asScript
    g_current = &standIn;
    g_fakeBat = true;
    wheelItemForTest(0x29E48687);
    expect(wheelItemHas(0x29E48687), "wheel items: wheelItemHas finds the bat in the wheel");
    bool offThread = true;
    std::thread([&] { offThread = wheelItemRemove(0x29E48687) || wheelItemHas(0x29E48687); }).join();
    expect(!offThread && wheelTakesForTest() == 0, "wheel items: FALSE off the script thread, and nothing is taken");
    expect(!wheelItemRemove(0x29E48687) && g_fakeTakes == 0 && g_fakeBat && wheelTakesForTest() == 1,
           "wheel items: wheelItemRemove off a fiber is FALSE while the item is still there; ViceHook's script takes it");
    expect(!wheelItemRemove(0x29E48687) && wheelTakesForTest() == 1, "wheel items: a second remove is FALSE and asks nothing more");
    wheelItemsDrop();
    expect(g_fakeTakes == 1 && !g_fakeBat && wheelTakesForTest() == 0, "wheel items: the reload takes out what was waiting");
    // put away outside the wheel's slots, the item is still the player's by the GUID last seen there
    g_fakeBat = true;
    wheelItemForTest(0x29E48687);
    const bool seen = wheelItemHas(0x29E48687);
    g_fakeBat = false, g_fakeHeld = 1;
    const bool held = wheelItemHas(0x29E48687);
    g_fakeHeld = 0;
    expect(seen && held && !wheelItemHas(0x29E48687), "wheel items: put away out of the slots it's still had, by its GUID; gone, it isn't");
    wheelItemsDrop();
    for (const auto& f : fakes) g_natives.erase(f.first);
    g_current = nullptr;
    g_tickThread = 0;
    // the re-give: a miss of one read (the item put away) isn't one; 3 s missing in a row is
    ULONGLONG miss = 0;
    const bool blip = wheelRegiveDue(miss, false, 10000) || wheelRegiveDue(miss, false, 10250) || wheelRegiveDue(miss, true, 10500);
    expect(!blip && miss == 0, "wheel items: an item out of the wheel for a moment isn't given again");
    const bool early = wheelRegiveDue(miss, false, 20000) || wheelRegiveDue(miss, false, 22999);
    expect(!early && wheelRegiveDue(miss, false, 23000), "wheel items: an item gone for 3 s in a row is given again");
    // B89: what a take-out from checking may be, and how a bank transaction ended
    expect(bankTakeWhy(1, 2300, 2299).empty() && bankTakeWhy(1, 2, 1).empty() && !bankTakeWhy(1, 2300, 2300).empty() && !bankTakeWhy(1, 2300, 2301).empty() &&
               !bankTakeWhy(1, 1, 1).empty(),
           "bank: a take-out leaves $1 in checking");
    expect(!bankTakeWhy(1, 2300, 0).empty() && !bankTakeWhy(1, 2300, -5).empty() && !bankTakeWhy(0, 0, 1).empty() && !bankTakeWhy(2, 90000, 5).empty() &&
               !bankTakeWhy(8, 90000, 5).empty(),
           "bank: no take-out of nothing, from an account that isn't open, or from more than one cash stack");
    expect(bankStep(5, false, 2300, -100, 2200, 90) == BANK_DONE && bankStep(6, false, 2300, -100, 2300, 90) == BANK_FAILED && bankStep(0, false, 2300, -100, 2200, 90) == BANK_DONE,
           "bank: a transaction is over at state 5 or 6, or when the game no longer knows it and the balance fits");
    expect(bankStep(0, false, 2300, -100, 2300, 90) == BANK_WAIT && bankStep(4, false, 2300, -100, 2300, 90) == BANK_WAIT && bankStep(4, false, 2300, -100, 2200, 90) == BANK_WAIT &&
               bankStep(0, false, 2300, -100, 2300, 2000) == BANK_UNSEEN && bankStep(1, false, 2300, -100, 2300, 9000) == BANK_SLOW,
           "bank: one still queued stays on its way however long it takes, and one the game doesn't know is given up after 2 s");
    expect(bankStep(0, true, 2300, -100, 2200, 9000) == BANK_DONE && bankStep(0, true, 2300, -100, 2300, 90) == BANK_WAIT && bankStep(0, true, 2300, -100, 2250, 2000) == BANK_OVER &&
               bankStep(4, true, 2300, -100, 2300, 9000) == BANK_SLOW && bankStep(6, true, 2300, -100, 2300, 9000) == BANK_FAILED,
           "bank: one the game knew and then forgot is over: done when the balance fits, else not called unsent");
    // B105: the stack a take comes out of, and when it counts as done
    {
        const int64_t three[] = {9, 3, 5};
        expect(takeStackFrom(three, 3, 3) == 1 && takeStackFrom(three, 3, 4) == 2 && takeStackFrom(three, 3, 9) == 0 && takeStackFrom(three, 3, 10) == -1 && takeStackFrom(three, 0, 1) == -1,
               "takeItem: the smallest stack that has enough, and none when no single one has");
        expect(takeStep(5, false, 5, 2, 3, 90, 2) == BANK_DONE && takeStep(5, true, 5, 2, 2, 90, 2) == BANK_DONE && takeStep(6, true, 5, 2, 5, 90, 2) == BANK_FAILED &&
                   takeStep(0, true, 5, 2, 3, 90, 2) == BANK_DONE,
               "takeItem: the game's state says it is done, also when a shot changed the count too");
        expect(takeStep(0, false, 5, 2, 3, 90, 2) == BANK_WAIT && takeStep(3, true, 5, 2, 3, 90, 2) == BANK_WAIT && takeStep(0, false, 5, 2, 5, 9000, 100) == BANK_UNSEEN &&
                   takeStep(0, true, 5, 2, 4, 9000, 100) == BANK_OVER,
               "takeItem: a count that fits before the game knows the take isn't an answer");
        expect(takeStep(1, true, 5, 2, 5, 9000, 2) == BANK_WAIT && takeStep(0, true, 5, 2, 5, 9000, 2) == BANK_WAIT && takeStep(4, true, 5, 2, 5, 9000, 100) == BANK_SLOW,
               "takeItem: one long frame alone doesn't end the wait");
    }
    // the choose event: a change of hand to a registered item, not the first look and not ViceHook's own give
    uint32_t hand = 0;
    expect(!wheelChosen(hand, 0x29E48687, true, 9000) && hand == 0x29E48687, "wheel items: the first look at the hand isn't a choice");
    expect(!wheelChosen(hand, 0x5595784F, false, 9000) && wheelChosen(hand, 0x29E48687, true, 9000),
           "wheel items: Unarmed to the registered item is a choice");
    expect(!wheelChosen(hand, 0x29E48687, true, 9000), "wheel items: still holding it isn't another choice");
    wheelChosen(hand, 0x5595784F, false, 9000);
    expect(!wheelChosen(hand, 0x29E48687, true, 500), "wheel items: in hand by ViceHook's own give isn't a choice");
}

// What a Lua host's .asi exports (menu/luahost.h): this program stands in for one in cutoffTests
const char* g_runningMod;
extern "C" __declspec(dllexport) const char* vicehookRunningMod() { return g_runningMod; }

// Issue #9: a native that faults 3 plugin calls in a row is not called again; the console's calls
// neither count nor are cut off.
void cutoffTests() {
    g_tickThread = GetCurrentThreadId();
    static Script standIn{nullptr, nullptr};
    g_current = &standIn;  // a script is running (nativeCall also notes its module for the crash report)
    g_natives[0x2222] = reinterpret_cast<void*>(&flakyNative);
    auto call = [](bool counted) {
        nativeInit(0x2222);
        return (counted ? nativeCall() : nativeCallUncounted())[0];
    };
    g_faultNow = true;
    call(true), call(true);
    expect(nativeLastFault() == static_cast<int>(EXCEPTION_ACCESS_VIOLATION), "a fault is caught and reported");
    {
        std::vector<std::pair<uint64_t, std::string>> said;
        logHistory(0, &said);
        bool where = false;
        for (auto& l : said) where |= l.second.find("native 0x0000000000002222: faulted (0xC0000005) at ") != std::string::npos &&
                                      l.second.find(", writing 0x0") != std::string::npos;
        expect(where, "a fault's log line says where it was and the address written");
    }
    {   // N51: the line names the native and the mod, once for each pair, and a Lua host says which of its mods runs
        g_natives[0xB8F41C8FCC445A9Full] = reinterpret_cast<void*>(&flakyNative);
        auto lines = [](const char* part) {
            std::vector<std::pair<uint64_t, std::string>> said;
            logHistory(0, &said);
            int n = 0;
            for (auto& l : said) n += l.second.find("native 0xB8F41C8FCC445A9F: faulted (0xC0000005) at ") != std::string::npos &&
                                      l.second.find(part) != std::string::npos;
            return n;
        };
        auto from = [](HMODULE module, const char* mod) {
            Script s{module, nullptr};
            g_current = &s;
            g_runningMod = mod;
            for (int i = 0; i < 2; i++) nativeInit(0xB8F41C8FCC445A9Full), nativeCallUncounted();
            g_runningMod = nullptr;
            g_current = &standIn;
        };
        from(nullptr, "nobody asks for this");
        expect(lines(". A script called it (VI_GET_DOOR_ID_FROM_NAME_HASH). ViceHook caught it, but the game may hang now") == 1 && lines("") == 1,
               "a fault's log line: the native's name, and a script when the plugin isn't known");
        from(GetModuleHandleW(L"kernel32.dll"), "nobody asks for this");
        expect(lines(". KERNEL32.DLL called it (") + lines(". kernel32.dll called it (") == 1 && lines("") == 2,
               "a fault's log line: another plugin's fault in the same native gets a line of its own, with its file");
        from(GetModuleHandleW(nullptr), "doors");
        from(GetModuleHandleW(nullptr), "houses");
        from(GetModuleHandleW(nullptr), "doors");
        expect(lines(". doors in ") == 1 && lines(". houses in ") == 1 && lines("") == 4,
               "a fault's log line: a Lua host's plugin is asked which mod runs, and each mod is said once");
        const std::string longName(400, 'x');
        from(GetModuleHandleW(nullptr), longName.c_str());
        from(GetModuleHandleW(nullptr), reinterpret_cast<const char*>(1));  // a bad pointer from the plugin
        expect(lines((". " + std::string(127, 'x') + " in ").c_str()) == 1 && lines("") == 6,
               "a fault's log line: a long name is cut and a bad one is left out");
        g_natives.erase(0xB8F41C8FCC445A9Full);
    }
    g_faultNow = false;
    expect(call(true) == 7, "a success after two faults: still called");
    g_faultNow = true;
    call(true), call(true);
    for (int i = 0; i < 5; i++) call(false);
    g_faultNow = false;
    expect(call(true) == 7, "the console's faults don't count");
    g_faultNow = true;
    call(true), call(true), call(true);
    g_faultNow = false;
    int before = g_flakyCalls;
    expect(call(true) == 0 && g_flakyCalls == before, "after 3 faults in a row it is not called again");
    expect(call(false) == 7, "the console still reaches it");
    // Whose file a call is for: inside a native it can be another plugin's hook or watcher, so nobody's; after it, faulted or not, the script's
    static HMODULE inside;
    Script plugin{reinterpret_cast<HMODULE>(0x10000), nullptr};
    g_current = &plugin;
    g_natives[0x3333] = reinterpret_cast<void*>(+[](NativeContext*) { inside = callbackModule(); });
    inside = plugin.module;
    nativeInit(0x3333), nativeCall();
    const bool nobody = !inside && callbackModule() == plugin.module;
    g_faultNow = true;
    call(false);
    g_faultNow = false;
    expect(nobody && callbackModule() == plugin.module, "own ini: a call from inside a native is no plugin's, and the script's own are again after it");
    g_natives.erase(0x3333);
    g_natives.erase(0x2222);
    g_current = nullptr;
    g_tickThread = 0;
}

// blockGameKey through the real GetAsyncKeyState hook, with a stand-in key reader that holds Up (no key is pressed):
// what the game reads (any caller of GetAsyncKeyState) against what ViceHook reads (keyDownRaw).
SHORT WINAPI upHeld(int vk) { return vk == VK_UP ? static_cast<SHORT>(0x8000) : 0; }
SHORT WINAPI shiftHeld(int vk) { return vk == VK_SHIFT ? static_cast<SHORT>(0x8000) : 0; }
SHORT WINAPI ctrlHeld(int vk) { return vk == VK_CONTROL ? static_cast<SHORT>(0x8000) : 0; }

// keyToText with SOURCE as the held keys: "<length>:<text>".
std::string typed(SHORT(WINAPI* source)(int), DWORD vk, int cap = 8) {
    char b[8] = "?";
    inputKeySourceForTest(source);
    return std::to_string(keyToText(vk, b, cap)) + ":" + b;
}

void inputTests() {
    inputStart();  // hooks GetAsyncKeyState in this process, as in the game's
    inputKeySourceForTest(&upHeld);
    auto game = [](int vk) { return GetAsyncKeyState(vk) < 0; };
    inputEndFrame();
    expect(game(VK_UP) && keyDownRaw(VK_UP), "no block: the game sees Up held");
    blockGameKey(VK_UP);
    blockGameKey(VK_RETURN);
    inputEndFrame();  // the frame the menu asked it in
    expect(!game(VK_UP) && keyDownRaw(VK_UP), "Up blocked: the game sees nothing, ViceHook still sees Up held");
    inputEndFrame();  // a frame with no block asked (the menu closed)
    expect(game(VK_UP), "the block lapses the next frame: the game sees Up again");
    blockGameKey(VK_RETURN);
    inputEndFrame();
    expect(game(VK_UP), "a block on another key leaves Up to the game");
    {   // B57: a VISE plugin that polls GetAsyncKeyState also reads the keys a key line holds and the keys a [padkeys] combo holds
        inputKeySourceForTest(+[](int) -> SHORT { return 0; });  // no real key is down
        const auto plugin = +[](const void*) { return true; };
        const auto other = +[](const void*) { return false; };
        expect(inputKeyForTest(VK_F5, nullptr, plugin) >= 0, "B57: F5 up: a VISE plugin reads it up");
        keyPress(VK_F5, 5000);
        expect(inputKeyForTest(VK_F5, nullptr, plugin) < 0, "B57: a key line's F5 reads down for a VISE plugin");
        expect(inputKeyForTest(VK_F5, nullptr, other) >= 0 && inputKeyForTest(VK_F6, nullptr, plugin) >= 0,
               "B57: not for any other caller, and not for another key");
        expect(inputKeyForTest(VK_F5, reinterpret_cast<const void*>(&inputTests), nullptr) >= 0, "B57: the code of this program is not a VISE plugin's");
        keyPress(VK_F5, 1);  // the press is over
        Sleep(20);
        expect(inputKeyForTest(VK_F5, nullptr, plugin) >= 0, "B57: the press ends with its time");
        inputPadKeysClear();
        inputPadKeyAdd(VK_F5, XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_Y, 0);
        inputPadKeyAdd(VK_F6, 0, 2);  // RT
        inputPadKeysUpdate(XINPUT_GAMEPAD_LEFT_SHOULDER, 0);
        expect(inputKeyForTest(VK_F5, nullptr, plugin) >= 0, "B57: half a combo holds nothing");
        inputPadKeysUpdate(XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_Y | XINPUT_GAMEPAD_A, 0);
        expect(inputKeyForTest(VK_F5, nullptr, plugin) < 0 && inputKeyForTest(VK_F5, nullptr, other) >= 0, "B57: LB+Y reads as F5 for a VISE plugin only");
        inputPadKeysUpdate(0, 2);
        expect(inputKeyForTest(VK_F6, nullptr, plugin) < 0 && inputKeyForTest(VK_F5, nullptr, plugin) >= 0, "B57: RT reads as F6, and F5 lets go with the combo");
        blockGameInput(VH_BLOCK_KEYBOARD);
        inputEndFrame();
        expect(inputKeyForTest(VK_F6, nullptr, plugin) >= 0, "B57: a keyboard block withholds it too");
        inputEndFrame();
        inputPadKeysUpdate(0, 2);
        Sleep(520);
        expect(inputKeyForTest(VK_F6, nullptr, plugin) >= 0, "B57: a combo is not held once the pad stops being read (the pause menu)");
        inputPadKeysClear();
        inputKeyForTest(VK_F5, nullptr, nullptr);  // the default test of the caller back
        inputKeySourceForTest(&upHeld);
    }
    {   // The mouse hook: buttons and wheel kept; VH_BLOCK_MOUSE eats clicks and wheel over the game's window, but not a
        // release whose press the game got
        auto over = +[](POINT) { return true; };
        MSLLHOOKSTRUCT m{};
        VhMouse ms{sizeof(VhMouse)};
        getMouseState(&ms);
        const int32_t wheel0 = ms.wheel;
        inputEndFrame(), inputEndFrame();
        const bool pressThrough = mouseHookForTest(WM_LBUTTONDOWN, &m, over) == 0;
        blockGameInput(VH_BLOCK_MOUSE);
        inputEndFrame();
        const bool releaseThrough = mouseHookForTest(WM_LBUTTONUP, &m, over) == 0;
        const bool rightEaten = mouseHookForTest(WM_RBUTTONDOWN, &m, over) == 1;
        getMouseState(&ms);
        const bool rightSeen = (ms.buttons & 2) != 0;
        const bool rightUpEaten = mouseHookForTest(WM_RBUTTONUP, &m, over) == 1;
        m.mouseData = MAKELONG(0, WHEEL_DELTA);
        const bool wheelEaten = mouseHookForTest(WM_MOUSEWHEEL, &m, over) == 1;
        const bool notOver = mouseHookForTest(WM_MBUTTONDOWN, &m, +[](POINT) { return false; }) == 0;
        mouseHookForTest(WM_MBUTTONUP, &m, over);
        getMouseState(&ms);
        expect(pressThrough && releaseThrough && rightEaten && rightSeen && rightUpEaten && wheelEaten && notOver &&
                   ms.wheel == wheel0 + WHEEL_DELTA && ms.buttons == 0 && !getMouseState(nullptr),
               "mouse: VH_BLOCK_MOUSE eats clicks and the wheel over the game, not a release the game saw pressed; getMouseState sees them all");
        inputEndFrame(), inputEndFrame();
        expect(mouseHookForTest(WM_LBUTTONDOWN, &m, over) == 0, "mouse: the block lapses the next frame");
        {   // B30: an owner under another one gets no buttons and no wheel, and has them back once it is on top
            const int mine = inputOwnerPush(GetModuleHandleW(nullptr), "selftest", 0);
            getMouseState(&ms);
            const bool top = ms.buttons == 1 && ms.wheel == wheel0 + WHEEL_DELTA;
            const int above = inputOwnerPush(GetModuleHandleW(L"user32.dll"), "a menu", 0);
            getMouseState(&ms);
            const bool under = ms.buttons == 0 && ms.wheel == 0;
            inputOwnerPop(above);
            getMouseState(&ms);
            expect(top && under && ms.buttons == 1 && ms.wheel == wheel0 + WHEEL_DELTA, "getMouseState: no buttons and no wheel for an input owner under another one");
            inputOwnerPop(mine);
            {   // a plugin function that ends in the call: the return address is in ViceHook (here this program), which runs that plugin
                OnScriptThread on;
                Script plugin{GetModuleHandleW(L"ucrtbase.dll"), nullptr};
                const int its = inputOwnerPush(plugin.module, "a plugin", 0), menu = inputOwnerPush(GetModuleHandleW(L"user32.dll"), "a menu", 0);
                Script* const before = std::exchange(g_current, &plugin);
                getMouseState(&ms);
                g_current = before;
                const bool none = ms.buttons == 0 && ms.wheel == 0;
                getMouseState(&ms);
                expect(its > 0 && menu > 0 && none && ms.buttons == 1, "getMouseState: a tail call counts as the running script's plugin, so it gets no buttons under another owner");
                inputOwnerPop(menu), inputOwnerPop(its);
            }
            VhMouse small{sizeof(VhMouse) - 1};
            small.x = 0.5f, small.y = 0.25f, small.buttons = 77, small.wheel = 88, small.inside = 99;
            expect(!getMouseState(&small) && small.x == 0.5f && small.y == 0.25f && small.buttons == 77 && small.wheel == 88 && small.inside == 99,
                   "getMouseState: a struct that is too small is refused and not written");
        }
        mouseHookForTest(WM_LBUTTONUP, &m, over);
        // VH_BLOCK_MOUSE_POINTER: under a layer holding the cursor at 640 360, a move to 650 355 is kept from the game and
        // moves getMouseState's own pointer 10 right and 5 up from the centre; not held, moves reach the game
        auto held = +[](POINT* c) { return c->x = 640, c->y = 360, true; };
        auto free = +[](POINT* c) { return c->x = 640, c->y = 360, false; };
        float px = 0, py = 0;
        pointerStep(false, 1000, 500, &px, &py);
        blockGameInput(VH_BLOCK_MOUSE_POINTER);
        inputEndFrame();
        m.pt = {650, 355};
        const bool moveEaten = mouseHookForTest(WM_MOUSEMOVE, &m, over, held) == 1;
        const bool freeThrough = mouseHookForTest(WM_MOUSEMOVE, &m, over, free) == 0;
        const bool clickEaten = mouseHookForTest(WM_LBUTTONDOWN, &m, over, held) == 1;
        mouseHookForTest(WM_LBUTTONUP, &m, over, held);
        const bool stepped = pointerStep(true, 1000, 500, &px, &py) && std::fabs(px - 0.51f) < 1e-4f && std::fabs(py - 0.49f) < 1e-4f;
        const bool offDrops = !pointerStep(false, 1000, 500, &px, &py);
        inputEndFrame(), inputEndFrame();
        const bool lapsed = mouseHookForTest(WM_MOUSEMOVE, &m, over, held) == 0;
        expect(moveEaten && freeThrough && clickEaten && stepped && offDrops && lapsed,
               "mouse: VH_BLOCK_MOUSE_POINTER keeps moves of a held cursor from the game and moves the pointer by them; a free cursor's moves reach the game");
    }
    {
        const int kind = getPadKind();  // 0 on a machine with no pad, else the kind seen last
        expect(kind >= 0 && kind <= VH_PAD_OTHER, "getPadKind is 0 or a VH_PAD_ kind");
    }
    std::thread([] { blockGameKey(VK_UP); }).join();
    inputEndFrame();
    expect(!game(VK_UP), "a block asked from another thread holds for the frame");
    inputEndFrame();
    // keyToText (the console's typing), in this machine's layout: what a letter or digit types is checked only under
    // US English (AZERTY's 7 types an e with a grave, a Cyrillic layout's A another letter).
    if (LOWORD(GetKeyboardLayout(0)) == 0x0409) {
        expect(typed(&upHeld, 'A') == "1:a" && typed(&shiftHeld, 'A') == "1:A" && typed(&upHeld, '7') == "1:7",
               "keyToText: a key types its character, with Shift its capital");
        expect(typed(&upHeld, 'A', 1) == "1:" && keyToText('A', nullptr, 0) == 1,
               "keyToText: the text is cut to the buffer, the length is whole");
    } else {
        printf("skip  keyToText letters and digits: the keyboard layout is not US English\n");
    }
    expect(typed(&upHeld, VK_F1) == "0:" && typed(&upHeld, VK_RETURN) == "0:" && typed(&ctrlHeld, 'C') == "0:" &&
               typed(&upHeld, VK_GAMEPAD_A) == "0:",
           "keyToText: F1, Enter, Ctrl+C and a pad button type nothing");
    expect(typed(&upHeld, 300, 8) == "0:", "keyToText: a VK above 255 types nothing");
    char cut[8];
    copyUtf8(cut, 2, "\xC3\xA9");  // é: two bytes, room for one
    bool whole = !cut[0];
    copyUtf8(cut, 3, "\xC3\xA9");
    whole = whole && !strcmp(cut, "\xC3\xA9");
    copyUtf8(cut, 4, "a\xE4\xB8\xAD");  // a and a three-byte Chinese character, room for three bytes
    whole = whole && !strcmp(cut, "a");
    expect(whole, "keyToText's cut: never half a UTF-8 character");
}

ULONGLONG g_padNow, g_padAsked[XUSER_MAX_COUNT], g_padGap;
int g_padFrameAsks;
DWORD WINAPI noPad(DWORD slot, _XINPUT_STATE*) {
    g_padFrameAsks++;
    if (g_padAsked[slot]) g_padGap = (std::max)(g_padGap, g_padNow - g_padAsked[slot]);
    g_padAsked[slot] = g_padNow;
    return ERROR_DEVICE_NOT_CONNECTED;
}

// Issue #57: with no pad plugged in, the empty slots are asked one per frame at most (each costs about a
// millisecond), and each is still asked often enough that a pad plugged in is seen within 3.5 s.
void padSpreadTests() {
    auto old = inputPadSourceForTest(&noPad);
    const ULONGLONG start = GetTickCount64() + 10000, frame = 33;  // past any retry time a real poll left behind
    int worst = 0, frames = 0;
    for (g_padNow = start; g_padNow < start + 10000; g_padNow += frame, frames++) {
        g_padFrameAsks = 0;
        inputPadPollForTest(g_padNow);
        if (frames) worst = (std::max)(worst, g_padFrameAsks);
    }
    inputPadSourceForTest(old);
    bool all = true;
    for (ULONGLONG at : g_padAsked) all = all && at + 3500 + frame > g_padNow;
    expect(worst == 1, "pads: after the first frame no frame asks more than one empty slot");
    expect(all && g_padGap <= 3500 + frame, "pads: each empty slot is asked again within 3.5 s");
}

int g_upDowns, g_upUps, g_otherKeys;  // what the handler got: Up's presses, its releases, any other key
void countKeys(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) { ++(key != VK_UP ? g_otherKeys : isUpNow ? g_upUps : g_upDowns); }
SHORT WINAPI noneHeld(int) { return 0; }
SHORT WINAPI allHeld(int) { return static_cast<SHORT>(0x8000); }
int g_modifier;  // the one modifierHeld says is held
SHORT WINAPI modifierHeld(int vk) { return vk == g_modifier ? static_cast<SHORT>(0x8000) : 0; }
int g_insertDowns, g_insertUps;
void countInsert(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) { if (key == VK_INSERT) ++(isUpNow ? g_insertUps : g_insertDowns); }

// B84: keyIsDown, and the releases the key poll sends when the console opens. The keys, the pads and the game's focus are
// stand-ins, so neither the keyboard nor the window in front matters.
void keyIsDownTests() {
    printf("\n## Is a key held (B84)\n\n");
    const auto oldPad = inputPadSourceForTest(+[](DWORD, _XINPUT_STATE*) -> DWORD { return ERROR_DEVICE_NOT_CONNECTED; });
    const HKL oldLayout = g_consoleKeyLayout;
    const bool oldAuto = g_consoleKeyAuto.exchange(false);  // the console's key stays put, whatever window is in front
    const int oldConsole = g_hookKeys[VH_KEY_CONSOLE].exchange(VK_OEM_3), oldReload = g_hookKeys[VH_KEY_RELOAD];
    auto press = [](int vk) { keyPress(vk, 0), pollKeyboard(), pollKeyboard(); };  // down in one poll, up in the next
    inputEndFrame(), inputEndFrame();
    inputFocusForTest(1);
    inputKeySourceForTest(&upHeld);
    expect(keyDownRaw(VK_UP), "keyIsDown: setup: the stand-in keyboard holds Up");
    expect(keyIsDown(VK_UP) && !keyIsDown(VK_DOWN), "keyIsDown: Up is held and Down isn't");
    BOOL there = FALSE;
    std::thread([&there] { there = keyIsDown(VK_UP); }).join();
    expect(there, "keyIsDown: the same from another thread");
    inputKeySourceForTest(&noneHeld);
    expect(!keyIsDown(VK_UP), "keyIsDown: FALSE once Up is let go");
    inputKeySourceForTest(&upHeld);

    inputFocusForTest(0);
    expect(!keyIsDown(VK_UP) && keyDownRaw(VK_UP), "keyIsDown: FALSE while another program is in front, with Up held");
    keyPress(VK_F6, 5000);
    const bool line = keyIsDown(VK_F6) && keyIsDown(VK_F6);
    keyPress(VK_F6, 0);
    pollKeyboard(), pollKeyboard();
    expect(line && !keyIsDown(VK_F6), "keyIsDown: a key line's press reads as held for its time, with no focus");
    inputFocusForTest(1);

    blockGameKey(VK_UP);
    inputEndFrame();
    expect(keyIsDown(VK_UP) && GetAsyncKeyState(VK_UP) >= 0, "keyIsDown: a key kept from the game still reads as held, where GetAsyncKeyState says up");
    inputEndFrame();
    blockGameInput(VH_BLOCK_KEYBOARD);
    inputEndFrame();
    expect(keyIsDown(VK_UP) && GetAsyncKeyState(VK_UP) >= 0, "keyIsDown: the same with the whole keyboard kept from the game");
    inputEndFrame();

    inputKeySourceForTest(&allHeld);
    keyPress(255, 5000);
    expect(keyIsDown(1) && keyIsDown(VK_OEM_CLEAR) && !keyIsDown(0) && !keyIsDown(-1) && !keyIsDown(255) && !keyIsDown(256) && !keyIsDown(9999),
           "keyIsDown: codes 1 to 254 only, with every key held");
    keyPress(255, 0);
    expect(!keyIsDown(VK_GAMEPAD_A), "keyIsDown: a pad button never comes from the keyboard");
    inputKeySourceForTest(&upHeld);

    HMODULE self = GetModuleHandleW(nullptr), menu = GetModuleHandleW(L"user32.dll");
    const int mine = inputOwnerPush(self, "selftest", 0);
    const bool top = keyIsDown(VK_UP);
    const int over = inputOwnerPush(menu, "a menu", 0);
    const bool under = keyIsDown(VK_UP);
    inputOwnerPop(over);
    expect(mine > 0 && over > 0 && top && !under && keyIsDown(VK_UP), "keyIsDown: FALSE for a plugin whose input owner is under another one");
    inputOwnerPop(mine);
    {   // a plugin function that ends in the call: the return address is in ViceHook (here this program), which runs that plugin
        OnScriptThread on;
        Script plugin{GetModuleHandleW(L"ucrtbase.dll"), nullptr};
        const int its = inputOwnerPush(plugin.module, "a plugin", 0), above = inputOwnerPush(menu, "a menu", 0);
        padPress(XINPUT_GAMEPAD_A, 5000);
        Sleep(20);  // the pads are read once per step of the clock (up to 16 ms)
        VhPad pad{}, free{};
        Script* const before = std::exchange(g_current, &plugin);
        const bool key = keyIsDown(VK_UP);
        getPadState(&pad);
        g_current = before;
        const bool keyFree = keyIsDown(VK_UP);
        getPadState(&free);
        padPress(0, 0);
        expect(its > 0 && above > 0 && !key && keyFree, "keyIsDown: a tail call counts as the running script's plugin, so it is FALSE under another owner");
        expect(!pad.buttons && free.buttons & XINPUT_GAMEPAD_A, "getPadState: a tail call counts as the running script's plugin, so it sees nothing pressed under another owner");
        inputOwnerPop(above), inputOwnerPop(its);
        Sleep(20), pollKeyboard();
    }

    g_stoodDown = true;
    const bool off = !keyIsDown(VK_UP);
    g_stoodDown = false;
    expect(off, "keyIsDown: FALSE once ViceHook has stood down");

    Sleep(20);  // the pads are read once per step of the clock (up to 16 ms)
    padPress(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_UP | kPadRT, 5000);
    pollKeyboard();
    const bool held = keyIsDown(VK_GAMEPAD_A) && keyIsDown(VK_GAMEPAD_DPAD_UP) && keyIsDown(VK_GAMEPAD_RIGHT_TRIGGER) && !keyIsDown(VK_GAMEPAD_B) && !keyIsDown(VK_GAMEPAD_LEFT_TRIGGER);
    padPress(0, 0);
    Sleep(20);
    pollKeyboard();
    expect(held && !keyIsDown(VK_GAMEPAD_RIGHT_TRIGGER) && !keyIsDown(VK_GAMEPAD_A) && !keyIsDown(VK_GAMEPAD_DPAD_UP), "keyIsDown: pad buttons and a trigger, held and let go");
    inputPadHeldUpdate(1u << (VK_GAMEPAD_RIGHT_TRIGGER - VK_GAMEPAD_A));
    const bool trigger = keyIsDown(VK_GAMEPAD_RIGHT_TRIGGER);
    Sleep(520);
    expect(trigger && !keyIsDown(VK_GAMEPAD_RIGHT_TRIGGER), "keyIsDown: a pad button is not held once no frame runs (the pause menu)");

    // The console. Up goes down for the handler, the console opens over it, Up is let go or stays held in there.
    inputKeySourceForTest(&noneHeld);
    pollKeyboard();
    keyboardHandlerRegister(&countKeys);
    g_upDowns = g_upUps = g_otherKeys = 0;
    auto got = [](int downs, int ups) {
        const bool ok = g_upDowns == downs && g_upUps == ups && !g_otherKeys;
        if (!ok) printf("  Up: %d press(es), %d release(s); other keys: %d\n", g_upDowns, g_upUps, g_otherKeys);
        return ok;
    };
    inputKeySourceForTest(&upHeld);
    pollKeyboard();
    expect(got(1, 0), "key handlers: Up's press");
    keyPress(VK_OEM_3, 0);
    pollKeyboard();
    expect(consoleOpen() && got(1, 1), "key handlers: a held key gets its release in the poll that opens the console");
    expect(!keyIsDown(VK_UP) && keyDownRaw(VK_UP), "keyIsDown: FALSE while the console is open, with Up held");
    pollKeyboard();
    inputKeySourceForTest(&noneHeld);
    pollKeyboard();
    press('A'), press(VK_BACK);
    expect(got(1, 1), "key handlers: Up let go in the console sends no second release, and a key typed there sends nothing");
    press(VK_OEM_3);
    expect(!consoleOpen() && got(1, 1), "key handlers: nothing when the console closes");

    inputKeySourceForTest(&upHeld);
    pollKeyboard();
    press(VK_OEM_3), press(VK_OEM_3);
    expect(!consoleOpen() && got(2, 2) && keyIsDown(VK_UP),
           "key handlers: a key still held when the console closes gets no new press, and keyIsDown says held at once");
    inputKeySourceForTest(&noneHeld);
    pollKeyboard();
    expect(got(2, 2), "key handlers: that key's release isn't sent twice");

    inputKeySourceForTest(&upHeld);
    pollKeyboard();
    g_hookKeys[VH_KEY_RELOAD] = VK_UP;  // setHookKey while it is held
    inputKeySourceForTest(&noneHeld);
    pollKeyboard();
    expect(got(3, 3), "key handlers: a key that becomes ViceHook's own while held still gets its release");

    // N55: a menu that waits for a key sees the two as well, and they do nothing else meanwhile
    auto others = [](int n) {  // presses and releases of the two that the handler got
        const bool ok = g_upDowns == 3 && g_upUps == 3 && g_otherKeys == n;
        if (!ok) printf("  Up: %d press(es), %d release(s); other keys: %d\n", g_upDowns, g_upUps, g_otherKeys);
        return ok;
    };
    g_hookKeys[VH_KEY_RELOAD] = VK_INSERT;
    g_reload = false;
    passHookKeys(1000);
    press(VK_OEM_3), press(VK_INSERT);
    expect(!consoleOpen() && !g_reload && others(4), "passHookKeys: both keys go to the handlers, no console and no reload");
    passHookKeys(0);
    press(VK_INSERT);
    expect(g_reload && others(4), "passHookKeys: 0 ends it, and the reload key reloads again");
    g_reload = false;
    passHookKeys(60000);
    expect(g_hookKeysPassed <= GetTickCount64() + 1000, "passHookKeys: a second at most, so a menu that stops asking gives them back");
    g_hookKeysPassed = GetTickCount64();  // it ran out
    press(VK_OEM_3);
    expect(consoleOpen() && others(4), "passHookKeys: once it ran out the console key opens the console");
    passHookKeys(1000);
    press(VK_OEM_3);
    expect(!consoleOpen() && others(4), "passHookKeys: an open console keeps its keys");
    passHookKeys(0);
    keyboardHandlerUnregister(&countKeys);

    // #110: with Shift, Ctrl or Alt the reload key is a key like any other
    keyboardHandlerRegister(&countInsert);
    g_insertDowns = g_insertUps = 0;
    auto insert = [](int downs, int ups) {
        const bool ok = g_insertDowns == downs && g_insertUps == ups;
        if (!ok) printf("  Insert: %d press(es), %d release(s)\n", g_insertDowns, g_insertUps);
        return ok;
    };
    int sent = 0;
    for (const auto& m : {std::pair{VK_SHIFT, "Shift"}, std::pair{VK_CONTROL, "Ctrl"}, std::pair{VK_MENU, "Alt"}}) {
        g_modifier = m.first;
        inputKeySourceForTest(&modifierHeld);
        pollKeyboard();
        press(VK_INSERT);
        ++sent;
        expect(!g_reload && insert(sent, sent),
               (std::string("reload key: ") + m.second + "+Insert reloads nothing, and the handlers get its press and release").c_str());
        g_reload = false;
        inputKeySourceForTest(&noneHeld);
        pollKeyboard();
    }
    press(VK_INSERT);
    expect(g_reload && insert(sent, sent), "reload key: Insert alone still reloads, and the handlers don't get it");
    g_reload = false;
    {  // the pipe's and the console's key line press the two together
        std::string text;
        bool ok = false;
        expect(consolePress("key SHIFT INSERT 5000", &text, &ok) && ok, "key line: takes SHIFT and INSERT");
        pollKeyboard();
        keyPress(VK_SHIFT, 0), keyPress(VK_INSERT, 0), pollKeyboard(), pollKeyboard();
        ++sent;
        expect(!g_reload && insert(sent, sent), "key line: SHIFT INSERT reloads nothing, and the handlers get Insert");
        g_reload = false;
        keyPress(VK_SHIFT, 0), keyPress(VK_INSERT, 0), pollKeyboard();  // both over before a slow frame's poll
        expect(!g_reload && insert(sent + 1, sent), "key line: SHIFT INSERT in a slow frame reloads nothing, and the handlers get Insert");
        g_reload = false;
        pollKeyboard();
        ++sent;
    }
    g_hookKeys[VH_KEY_RELOAD] = 0;  // reload_key=none
    press(VK_INSERT);
    ++sent;
    expect(!g_reload && insert(sent, sent), "reload key: with none, Insert alone reloads nothing and reaches the handlers");
    g_hookKeys[VH_KEY_RELOAD] = VK_SHIFT;  // reload_key=0x10
    press(VK_SHIFT);
    expect(g_reload, "reload key: Shift as the reload key isn't held with itself");
    g_reload = false;
    keyboardHandlerUnregister(&countInsert);

    g_hookKeys[VH_KEY_CONSOLE] = oldConsole, g_hookKeys[VH_KEY_RELOAD] = oldReload;
    g_consoleKeyAuto = oldAuto, g_consoleKeyLayout = oldLayout;
    inputPadSourceForTest(oldPad);
    inputFocusForTest(-1);
    inputKeySourceForTest(&upHeld);  // as inputTests leaves it
}

// ViceHook.ini with [keys] console_key and reload_key by key name and [debug] perf_log,
// read as start() reads it, from a folder of its own; then what setHookKey writes, read back.
void hookIniTests() {
    OnScriptThread here;
    bool names = true;
    for (int vk = 1; vk < 255; vk++)
        if (keyFromText(keyIniText(vk)) != vk) names = false, printf("  vk 0x%02X -> %s\n", vk, keyIniText(vk).c_str());
    expect(names, "ViceHook.ini: every key, as setHookKey writes it, reads back as that key");
    expect(keyFromText(" insert\r") == VK_INSERT && keyFromText("PAGE DOWN") == VK_NEXT && keyFromText("num 5") == VK_NUMPAD5 &&
               keyFromText("0x2D") == VK_INSERT && keyFromText("0") == 0 && keyFromText("0x30") == '0' &&
               keyFromText("none") == 0 && keyFromText("Off") == 0 && keyFromText("") == 0 && keyFromText("banana") == -1 &&
               keyFromText("0x1FF") == -1,
           "ViceHook.ini: key names in any case, 0xNN, none, off or 0 (no key); anything else is "
           "not a key");
    g_dir = scratch(L"vh-initest");
    CreateDirectoryW(g_dir.c_str(), nullptr);
    auto start = [](const std::string& text) {  // the file, then a start with the defaults reading it
        if (FILE* f = _wfopen(hookIniPath().c_str(), L"wb")) fwrite(text.data(), 1, text.size(), f), fclose(f);
        g_hookKeys[VH_KEY_CONSOLE] = VK_OEM_3, g_hookKeys[VH_KEY_RELOAD] = VK_INSERT, g_perfLog = false;
        g_consoleKeyAuto = true, g_consoleKeyLayout = GetKeyboardLayout(0);  // as if already worked out, so ` on any PC
        g_reloadKeyAuto = true;
        loadHookKeys();
        loadDebug();
    };
    start("[keys]\r\nconsole_key=F12\r\nreload_key=Page Down\r\n[debug]\r\nperf_log=1\r\n");
    expect(getHookKey(VH_KEY_CONSOLE) == VK_F12 && getHookKey(VH_KEY_RELOAD) == VK_NEXT && g_perfLog && getHookKey(2) == -1,
           "ViceHook.ini: both keys and perf_log read");
    start("[keys]\r\nconsole_key=banana\r\nreload_key=`\r\n");
    expect(getHookKey(VH_KEY_CONSOLE) == VK_OEM_3 && getHookKey(VH_KEY_RELOAD) == 0 && !g_perfLog,
           "ViceHook.ini: a key it doesn't know keeps the default, and a key both name stays the console's");
    // The log names the key that is really kept: ² on a French keyboard, not `
    auto logged = [](const std::string& line) {
        std::lock_guard<std::mutex> lock(g_logLock);
        return std::any_of(g_logHistory.begin(), g_logHistory.end(), [&line](const auto& l) { return l.second == line; });
    };
    g_consoleKeyAuto = true, g_hookKeys[VH_KEY_RELOAD] = VK_INSERT;
    consoleKeyFollow(VK_OEM_7, 0xB2);
    if (FILE* f = _wfopen(hookIniPath().c_str(), L"wb")) fputs("[keys]\r\nconsole_key=plum\r\nreload_key=pear\r\n", f), fclose(f);
    loadHookKeys();
    expect(getHookKey(VH_KEY_CONSOLE) == VK_OEM_7 && logged("ViceHook.ini: console_key = plum is not a key ViceHook knows; keeping \xC2\xB2") &&
               logged("ViceHook.ini: reload_key = pear is not a key ViceHook knows; keeping Insert"),
           "ViceHook.ini: the log names the key kept in place of a bad one, the keyboard's own for the console");
    g_consoleKeyChar = 0;
    start("\xEF\xBB\xBF; ViceHook.ini\r\n[keys]\r\nreload_key=F7\r\n");
    expect(getHookKey(VH_KEY_RELOAD) == VK_F7,
           "ViceHook.ini: saved with a UTF-8 BOM, its keys are read when a comment line comes first");
    {   // setHookKey changes its own line and nothing else of the player's file; a refused key writes nothing
        auto file = [] {
            std::string s;
            if (FILE* f = _wfopen(hookIniPath().c_str(), L"rb")) {
                char b[1024];
                s.assign(b, fread(b, 1, sizeof(b), f));
                fclose(f);
            }
            return s;
        };
        const std::string head = "; my notes\r\n[keys]\r\nconsole_key=", tail = "\r\nreload_key=F7\r\nmine=1\r\n\r\n[pipe]\r\nname=game2\r\n[debug]\r\nperf_log=1\r\n";
        start(head + "F12" + tail);
        const bool refused = !setHookKey(VH_KEY_CONSOLE, VK_F7) && !setHookKey(VH_KEY_CONSOLE, VK_LBUTTON) && !setHookKey(-1, VK_F5) &&
                             file() == head + "F12" + tail && getHookKey(VH_KEY_CONSOLE) == VK_F12;
        const bool set = setHookKey(VH_KEY_CONSOLE, VK_F9);
        const std::string now = file();
        if (now != head + "F9" + tail) printf("  ViceHook.ini holds: %s\n", now.c_str());
        expect(refused && set && now == head + "F9" + tail, "setHookKey: only its own line of ViceHook.ini changes, and a refused key writes nothing");
    }
    {   // N55: resetHookKeys takes its two lines out and leaves the rest of the player's file alone
        auto file = [] {
            std::string s;
            if (FILE* f = _wfopen(hookIniPath().c_str(), L"rb")) {
                char b[1024];
                s.assign(b, fread(b, 1, sizeof(b), f));
                fclose(f);
            }
            return s;
        };
        char name[16] = "";
        const std::string rest = "mine=1\r\n\r\n[pipe]\r\nname=game2\r\n";
        start("; my notes\r\n[keys]\r\nconsole_key=F12\r\nreload_key=\r\n" + rest);
        const bool before = getHookKey(VH_KEY_CONSOLE) == VK_F12 && getHookKey(VH_KEY_RELOAD) == 0 &&
                            getHookKeyName(VH_KEY_CONSOLE, name, sizeof(name)) == 3 && std::string(name) == "F12";
        const bool reset = resetHookKeys();
        if (file() != "; my notes\r\n[keys]\r\n" + rest) printf("  ViceHook.ini holds: %s\n", file().c_str());
        expect(before && reset && file() == "; my notes\r\n[keys]\r\n" + rest && getHookKey(VH_KEY_RELOAD) == VK_INSERT &&
                   getHookKey(VH_KEY_CONSOLE) == getHookKeyDefault(VH_KEY_CONSOLE) && g_consoleKeyAuto && g_reloadKeyAuto,
               "resetHookKeys: both lines go, one with no key after it too, the rest of the file stays, and both keys are the defaults");
        DeleteFileW(hookIniPath().c_str());
        expect(resetHookKeys() && GetFileAttributesW(hookIniPath().c_str()) == INVALID_FILE_ATTRIBUTES,
               "resetHookKeys: with no ViceHook.ini it writes none");
        consoleKeyFollow(VK_OEM_7, 0xB2);
        expect(getHookKeyName(VH_KEY_CONSOLE, name, sizeof(name)) == 2 && std::string(name) == "\xC2\xB2" &&
                   getHookKeyName(2, name, sizeof(name)) == 0 && !name[0] && getHookKeyName(VH_KEY_RELOAD, nullptr, 0) == 6 &&
                   getHookKeyDefault(2) == -1,
               "getHookKeyName: as the keyboard prints it; getHookKeyDefault: -1 for a key there isn't");
    }
    start("");
    expect(setHookKey(VH_KEY_RELOAD, '0') && !setHookKey(VH_KEY_CONSOLE, '0') && !setHookKey(VH_KEY_RELOAD, VK_LBUTTON) &&
               !setHookKey(VH_KEY_RELOAD, VK_GAMEPAD_A) && !setHookKey(2, VK_F5) && setHookKey(VH_KEY_CONSOLE, 0),
           "setHookKey: a keyboard key or none; not a mouse or pad button, nor the other one's key");
    std::string text;
    if (FILE* f = _wfopen(hookIniPath().c_str(), L"rb")) {
        char b[256];
        text.assign(b, fread(b, 1, sizeof(b), f));
        fclose(f);
    }
    bool wrote = text.find("reload_key=0x30\r\n") != std::string::npos && text.find("console_key=none\r\n") != std::string::npos;
    if (!wrote) printf("  ViceHook.ini holds: %s\n", text.c_str());
    start(text);
    expect(wrote && getHookKey(VH_KEY_RELOAD) == '0' && getHookKey(VH_KEY_CONSOLE) == 0,
           "setHookKey: written to ViceHook.ini as reload_key=0x30 (the 0 key), console_key=none, and read back at the next "
           "start");

    // B80: a key set in the file or by setHookKey stays; with neither, it follows the keyboard.
    bool kept = true;
    for (const char* text : {"[keys]\r\nconsole_key=`\r\n", "[keys]\r\nconsole_key=F12\r\n", "[keys]\r\nconsole_key=none\r\n"}) {
        start(text);
        const int was = getHookKey(VH_KEY_CONSOLE);
        consoleKeyFollow(VK_OEM_7, 0xB2);
        kept = kept && getHookKey(VH_KEY_CONSOLE) == was;
    }
    expect(kept, "console key: `, F12 or none in ViceHook.ini stays that on a French keyboard");
    start("[keys]\r\nreload_key=0xDE\r\n");
    consoleKeyFollow(VK_OEM_7, 0xB2);
    expect(getHookKey(VH_KEY_CONSOLE) == VK_OEM_3 && getHookKey(VH_KEY_RELOAD) == VK_OEM_7,
           "console key: a reload_key on the key left of 1 keeps it, and the console stays on `");
    start("");
    consoleKeyFollow(VK_OEM_7, 0xB2);
    const bool followed = getHookKey(VH_KEY_CONSOLE) == VK_OEM_7 && hookKeyText(VH_KEY_CONSOLE) == "\xC2\xB2";
    const bool set = setHookKey(VH_KEY_CONSOLE, VK_F9);
    consoleKeyFollow(VK_OEM_5, L'^');
    expect(followed && set && getHookKey(VH_KEY_CONSOLE) == VK_F9 && hookKeyText(VH_KEY_CONSOLE) == "F9",
           "console key: named as the keyboard prints it, and a key a plugin sets with setHookKey stays");

    // VISE opens its menu with Insert: the reload key makes room, but only when nobody picked it.
    start("");
    reloadKeyForVise();
    expect(getHookKey(VH_KEY_RELOAD) == VK_INSERT, "reload key: Insert without VISE");
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring core = g_dir + L"\\vise_core.dll";  // any DLL does: only its name is looked for
    HMODULE vise = CopyFileW((std::wstring(sys) + L"\\version.dll").c_str(), core.c_str(), FALSE) ? LoadLibraryW(core.c_str())
                                                                                                  : nullptr;
    reloadKeyForVise();  // as the tick does, when VISE loads after ViceHook
    expect(vise && getHookKey(VH_KEY_RELOAD) == 0 &&
               logged("VISE is here and opens its menu with Insert, so plugin reload has no key now. To pick one, set "
                      "reload_key under [keys] in ViceHook.ini. The console's reload still works"),
           "reload key: none once VISE is loaded, and the log says how to pick one");
    start("[keys]\r\nreload_key=pear\r\n");
    reloadKeyForVise();
    expect(vise && getHookKey(VH_KEY_RELOAD) == 0, "reload key: a bad name in ViceHook.ini counts as no key picked");
    start("[keys]\r\nreload_key=Insert\r\n");
    reloadKeyForVise();
    const bool fromIni = getHookKey(VH_KEY_RELOAD) == VK_INSERT;
    start("[keys]\r\nreload_key=F7\r\n");
    reloadKeyForVise();
    const bool other = getHookKey(VH_KEY_RELOAD) == VK_F7;
    start("");
    const bool picked = setHookKey(VH_KEY_RELOAD, VK_INSERT);
    reloadKeyForVise();
    expect(vise && fromIni && other && picked && getHookKey(VH_KEY_RELOAD) == VK_INSERT,
           "reload key: one set in ViceHook.ini or by a plugin stays with VISE there, Insert too");
    expect(getHookKeyDefault(VH_KEY_RELOAD) == 0 && resetHookKeys() && getHookKey(VH_KEY_RELOAD) == 0,
           "reload key: with VISE there its default is none, and resetHookKeys gives it that");
    const bool said = patternNeed({P_PIN}) == "off: engine pattern pin not found in this game (see ViceHook.log). VISE is here and may have changed it";
    if (vise) FreeLibrary(vise);
    expect(vise && said && patternNeed({P_PIN}) == "off: engine pattern pin not found in this game (see ViceHook.log)",
           "a pattern that isn't found: the line names VISE while it's loaded, and only then");
    DeleteFileW(core.c_str());
    DeleteFileW(hookIniPath().c_str());
    RemoveDirectoryW(g_dir.c_str());
    g_hookKeys[VH_KEY_CONSOLE] = VK_OEM_3, g_hookKeys[VH_KEY_RELOAD] = VK_INSERT, g_perfLog = false;
    g_consoleKeyAuto = true, g_consoleKeyLayout = nullptr, g_consoleKeyChar = 0;
    g_reloadKeyAuto = true;
    memset(g_keyWas, 0, sizeof(g_keyWas));  // setHookKey and resetHookKeys mark their keys as held: no key poll ran here to see them up
}

// The virtual key Windows' own layout file (kbdfr.dll and the like) gives a scan code. Reading the file leaves the
// layouts of whoever is signed in alone, which LoadKeyboardLayout would not.
int layoutKey(const wchar_t* dll, int scan) {
    struct Tables { void* skip[6]; const USHORT* vk; BYTE count; };  // KBDTABLES, kbd.h
    HMODULE m = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto get = m ? reinterpret_cast<const Tables* (*)()>(GetProcAddress(m, "KbdLayerDescriptor")) : nullptr;
    const Tables* t = get ? get() : nullptr;
    const int vk = t && scan < t->count ? t->vk[scan] & 0xFF : -1;
    if (m) FreeLibrary(m);
    return vk;
}

// B80: a press of the key left of 1 (scan code 0x29) opens the console on each keyboard, through the real key poll. The
// presses are ViceHook's own (keyPress), never the keyboard's.
void consoleKeyTests() {
    printf("\n## Console key on each keyboard (B80)\n\n");
    auto press = [](int vk) { keyPress(vk, 0), pollKeyboard(), pollKeyboard(); };  // down in one poll, up in the next
    // Leaves the console closed with an empty line. A key that types nothing on this PC closed it with text on the line.
    auto clear = [&](int key) {
        if (!consoleOpen()) press(key);
        for (int i = 0; i < 4; ++i) press(VK_BACK);
        press(key);
    };
    const struct { const wchar_t* dll; const char* name; int vk; } kLayouts[] = {
        {L"kbdus.dll", "US", VK_OEM_3}, {L"kbdfr.dll", "French", VK_OEM_7}, {L"kbdgr.dll", "German", VK_OEM_5},
        {L"kbduk.dll", "UK", VK_OEM_8}, {L"kbdit.dll", "Italian", VK_OEM_5}};
    for (const auto& k : kLayouts) {
        const int left = layoutKey(k.dll, 0x29);
        consoleKeyFollow(left, L'x');
        press(left);
        const bool opened = consoleOpen();
        press(left);
        const bool closed = !consoleOpen();
        printf("  %s: scan 0x29 is key 0x%02X, opened %d, closed %d\n", k.name, left, opened, closed);
        expect(left == k.vk && opened && closed, (std::string("console key: the key left of 1 opens and closes the console on a ") + k.name + " keyboard").c_str());
    }
    consoleKeyFollow('0', L'0');  // Hungarian: 0 is left of 1
    expect(getHookKey(VH_KEY_CONSOLE) == VK_OEM_3, "console key: a keyboard with a digit left of 1 keeps VK_OEM_3");

    // What the key types comes from this PC's layout, so the check asks keyToText and not for one character.
    consoleKeyFollow(VK_OEM_5, L'\\');
    char a[32], sign[32];
    keyToText('A', a, sizeof(a));
    const int n = keyToText(VK_OEM_5, sign, sizeof(sign));
    press(VK_OEM_5), press('A'), press(VK_OEM_5);
    const std::string typed = consoleInput(), want = n > 0 ? std::string(a) + sign : "";
    printf("  typed: %s\n", typed.c_str());
    clear(VK_OEM_5);
    // The key's name isn't enough: VK_OEM_3 is ; on a Czech keyboard and ' on a Brazilian one
    consoleKeyFollow(VK_OEM_3, L';');
    const bool named = hookKeyText(VH_KEY_CONSOLE) == ";";
    const bool types = keyToText(VK_OEM_3, sign, sizeof(sign)) > 0;
    press(VK_OEM_3);
    const std::string emptyHelp = consoleKeysHelp();
    press('A'), press(VK_OEM_3);
    const std::string czech = consoleInput(), textHelp = consoleKeysHelp();
    clear(VK_OEM_3);
    printf("  typed: %s\n  header, empty line: %s\n  header, with text: %s\n", czech.c_str(), emptyHelp.c_str(), textHelp.c_str());
    // On a US-International keyboard VK_OEM_3 is a dead key: it types nothing, so it closes the console
    expect(named && czech == (types ? std::string(a) + sign : "") && !consoleOpen(), "console key: VK_OEM_3 with another character than ` is named by it and types it too");
    auto ends = [](const std::string& s, const std::string& end) { return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0; };
    expect(ends(emptyHelp, "   ; or Esc closes") && ends(textHelp, types ? "scroll   Esc closes" : "   ; or Esc closes"),
           "console header: names the console's key while it closes, and only Esc once that key types");
    expect(typed == want && !consoleOpen(), "console key: types its own character once the line has text, and closes an empty one");
    consoleKeyFollow(VK_OEM_3, L'`');
    press(VK_OEM_3), press('A'), press(VK_OEM_3);
    const bool usCloses = !consoleOpen();
    clear(VK_OEM_3);
    expect(usCloses && !consoleOpen(), "console key: ` still closes the console with text on the line");
    // A UK keyboard's ` is on another key. VK_OEM_5 stands in for it where it types something, so not on a German PC.
    if (n > 0) {
        consoleKeyFollow(VK_OEM_5, L'`');
        press(VK_OEM_5), press('A'), press(VK_OEM_5);
        expect(!consoleOpen(), "console key: a ` on another key than VK_OEM_3, as on a UK keyboard, closes it with text on the line too");
        if (consoleOpen()) press(VK_ESCAPE);
        clear(VK_OEM_5);
    } else {
        printf("  skipped: VK_OEM_5 types nothing on this PC, so it can't stand in for a UK keyboard's key\n");
    }

    // Each layout this PC has loaded, asked live as the window's is, against its own layout file. Only those: loading one
    // more would change the keyboards of whoever is signed in. A switch while the game runs needs the game.
    HKL loaded[32];
    const int count = GetKeyboardLayoutList(32, loaded);
    int same = 0, looked = 0;
    for (int i = 0; i < count; i++) {
        wchar_t id[80], dll[64] = {};
        DWORD size = sizeof(dll);
        if (HIWORD(loaded[i]) >> 12 == 0xF) continue;  // a variant's handle holds no layout ID
        swprintf(id, 80, L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\%08X", HIWORD(loaded[i]));
        if (RegGetValueW(HKEY_LOCAL_MACHINE, id, L"Layout File", RRF_RT_REG_SZ, nullptr, dll, &size)) continue;
        wchar_t ch = 0;
        const int left = keyLeftOf1(loaded[i], &ch), file = layoutKey(dll, 0x29);
        if (left == VK_OEM_AUTO || left == VK_OEM_ENLW) continue;  // a Japanese keyboard's input method key: kbdjpn.dll says VK_OEM_3
        g_hookKeys[VH_KEY_CONSOLE] = 0, g_consoleKeyLayout = nullptr;
        consoleKeyFollow(loaded[i]);
        const int live = getHookKey(VH_KEY_CONSOLE);
        const std::string name = hookKeyText(VH_KEY_CONSOLE);
        consoleKeyFollow(file, ch);  // what a press on that keyboard is
        printf("  %ls: live 0x%02X, its file 0x%02X, console key %s\n", dll, left, file, name.c_str());
        looked++, same += left == file && ch && live == getHookKey(VH_KEY_CONSOLE) && name == hookKeyText(VH_KEY_CONSOLE);
    }
    if (looked) expect(same == looked, "console key: Windows' live answer for each loaded layout is the key in its layout file");
    else printf("skip  console key: no loaded layout has a file to check against\n");

    // The console types with the layout its key follows, not with this thread's: one that isn't loaded types nothing
    g_consoleKeyLayout = GetKeyboardLayout(0);
    const int here = keyToText('A', a, sizeof(a));
    g_consoleKeyLayout = reinterpret_cast<HKL>(0x12345678);
    const int other = keyToText('A', a, sizeof(a));
    expect(here > 0 && other == 0, "keyToText: types with the layout of the game's window");
    g_consoleKeyLayout = nullptr;
    consoleKeyFollow(VK_OEM_3, L'`');
}

}  // namespace

void buildTests() {
    auto pdb = [](const char* p) { return isGamePdbName(p, strlen(p)); };
    expect(pdb("D:\\b\\game_scarlett_master.pdb") && pdb("game_win64_master.pdb") && pdb("/x/GAME_PROSPERO_MASTER.PDB"),
           "the game's PDB name is known for any platform (Xbox, a PC build, any case or separator)");
    expect(!pdb("game__master.pdb") && !pdb("victory.pdb") && !pdb("x\\mygame_win64_master.pdb") &&
               !pdb("game_win64_master.pdb.bak"),
           "other PDB names are not taken for the game");
    g_build = 1794606036;
    expect(knownBuild() && std::string(knownBuild()->name) == "Xbox Series 1.0.2.1" && storyLayoutKnown(),
           "Xbox Series 1.0.2.1 is a known build with the story tools");
    char name[64] = "x";
    expect(getGameBuildName(name, sizeof(name)) == 19 && std::string(name) == "Xbox Series 1.0.2.1", name);
    g_build = 1;
    expect(!knownBuild() && !storyLayoutKnown() && getGameBuildName(name, sizeof(name)) == 0 && !name[0],
           "an unknown build: no name, no story tools");
    VhFlow fl{1, 1, 1, 1};
    expect(!getFlowState(&fl) && !fl.running && !fl.ticking && !fl.busy && !fl.activeNodes && !getFlowState(nullptr) &&
               getFlowActiveNodes(nullptr, 0) == -1 && !setFlowRunning(TRUE) && !setFlowRunning(FALSE),
           "an unknown build: the flow exports say they can't read it (FALSE, all zero, -1)");
    HMODULE self = g_self;
    g_self = GetModuleHandleW(nullptr);  // this exe exports ViceHook's functions as well
    g_build = 1794606036;
    expect(getHookFeature("getHookVersion") == 1 && getHookFeature("noSuchExport") == -1 && getHookFeature("") == -1 &&
               getHookFeature(nullptr) == -1,
           "getHookFeature: 1 for an export that needs nothing more, -1 for a name that is not an export");
    expect(getHookFeature("spawnPed") == 0 && getHookFeature("addStoryCash") == 0,
           "getHookFeature: 0 for spawning and story cash while their engine functions are not found");
    expect(getHookFeature("itemCount") == 1 && itemCount(Ped{}, 0x279FB9DF) == -1,
           "itemCount: there on a known build; -1 for no ped, with no native called");
    auto set = [&](EnginePattern p, bool on) {  // patterns.cpp's results are read-only outside it
        const_cast<PatternResult&>(pattern(p)).at = on ? reinterpret_cast<uint8_t*>(&self) : nullptr;
    };
    {
        // shops' item lists against a made-up catalogue: two shop records, the gun counter's with two pairs
        static uint32_t gunList[4] = {0x01B42DD9, 0x5E35092A, 0x3FD1CE52, 0x11A918CA}, otherList[2] = {0x8788AFD2, 0x1234};
        static uint8_t recs[48] = {}, mgr[0x40] = {}, *mgrPtr = mgr;
        auto put = [](uint8_t* at, auto v) { memcpy(at, &v, sizeof(v)); };
        put(recs, 0x10u), put(recs + 8, otherList), put(recs + 0x10, uint16_t{1});
        put(recs + 24, 0x15812A9Bu), put(recs + 32, gunList), put(recs + 40, uint16_t{2});
        put(mgr + 0x20, recs), put(mgr + 0x28, uint16_t{2});
        const_cast<PatternResult&>(pattern(P_SHOP_CATALOG)).at = reinterpret_cast<uint8_t*>(&mgrPtr);
        static bool loaded = true;  // what the game's own "is the catalogue loaded" says
        static uint8_t root[0xC88] = {};
        const_cast<PatternResult&>(pattern(P_CATALOG_READY)).at = reinterpret_cast<uint8_t*>(static_cast<CatalogReadyFn>([](uint8_t* r) { return r == root && loaded; }));
        const_cast<PatternResult&>(pattern(P_ITEM_INFO_MGR)).at = root + 0xC80;
        static uint8_t clear[0x1C] = {};  // the game's clear, of which only its test of the capacity is read
        const uint8_t test[6] = {0x66, 0x83, 0x7C, 0x1E, 0x12, 0x00};
        memcpy(clear + 0x16, test, 6);
        const_cast<PatternResult&>(pattern(P_SHOP_CAPACITY)).at = clear;
        expect(shopItemAdd(0x15812A9B, 0xF591E1D5, 0x11A918CA) == FALSE && shopItems(0x15812A9B, nullptr, 0) == -1,
               "shopItemAdd, shopItems: refused off the script thread");
        OnScriptThread on;
        uint32_t got[8] = {};
        const int before = shopItems(0x15812A9B, got, 4);
        expect(before == 2 && got[0] == 0x01B42DD9 && got[3] == 0x11A918CA && shopItems(0xBAD, got, 4) == -1,
               "shopItems: a shop's (item, category) pairs; -1 for a shop the catalogue hasn't");
        const bool added = shopItemAdd(0x15812A9B, 0xF591E1D5, 0x11A918CA) && shopItemAdd(0x15812A9B, 0xF591E1D5, 0x11A918CA);
        const int after = shopItems(0x15812A9B, got, 4);
        uint32_t* now = nullptr;
        memcpy(&now, recs + 32, 8);
        expect(added && after == 3 && got[4] == 0xF591E1D5 && got[5] == 0x11A918CA && now != gunList && gunList[2] == 0x3FD1CE52,
               "shopItemAdd: the pair is in the list once (added twice), in a list of ViceHook's own; the game's untouched");
        expect(shopItemRemove(0x15812A9B, 0x01B42DD9, 0) && shopItems(0x15812A9B, got, 4) == 2 && got[0] == 0x3FD1CE52 &&
                   !shopItemRemove(0x15812A9B, 0x01B42DD9, 0) && !shopItemAdd(0xBAD, 1, 2),
               "shopItemRemove: under any category with 0; FALSE when it isn't there, or for no such shop");
        shopItemsDrop();
        memcpy(&now, recs + 32, 8);
        expect(now == gunList && shopItems(0x15812A9B, got, 4) == 2 && got[0] == 0x01B42DD9, "shopItemsDrop (a reload): the game's list back");
        // the game's clear frees a record's list when the u16 at +0x12 (its room) isn't 0, and a load makes the records again
        const uint32_t kGun = 0x15812A9B, kItem = 0xF591E1D5, kCat = 0x11A918CA;
        static uint32_t fresh[2] = {0xAAAA0001, 0xAAAA0002};
        auto fill = [&](uint8_t* rec, uint32_t key, uint32_t* list, uint16_t count, uint16_t cap) { put(rec, key), put(rec + 8, list), put(rec + 0x10, count), put(rec + 0x12, cap); };
        auto has = [](const uint8_t* rec, const uint32_t* list, uint16_t count, uint16_t cap) {
            uint32_t* l;
            uint16_t n, c;
            memcpy(&l, rec + 8, 8), memcpy(&n, rec + 0x10, 2), memcpy(&c, rec + 0x12, 2);
            return l == list && n == count && c == cap;
        };
        auto room = [](const uint8_t* rec) {
            uint16_t c;
            memcpy(&c, rec + 0x12, 2);
            return c;
        };
        uint8_t* gun = recs + 24;
        fill(gun, kGun, gunList, 2, 4);
        expect(shopItemAdd(kGun, kItem, kCat) && room(gun) == 0 && shopItemAdd(kGun, kItem, 0x77) && room(gun) == 0 && shopItems(kGun, got, 4) == 4,
               "shop lists: the list's room is 0 while ours is in, so the game's clear doesn't free it");
        shopItemsDrop();
        expect(has(gun, gunList, 2, 4), "shop lists: the game's list goes back with its count and room");
        expect(shopItemRemove(kGun, 0x01B42DD9, 0) && shopItemRemove(kGun, 0x3FD1CE52, 0) && shopItems(kGun, got, 4) == 0 && room(gun) == 0, "shop lists: a shop emptied by a mod");
        shopItemsDrop();
        expect(has(gun, gunList, 2, 4), "shop lists: an emptied shop gets the game's list back");
        loaded = false;
        expect(!shopItemAdd(kGun, kItem, kCat) && !shopItemRemove(kGun, 0x01B42DD9, 0) && has(gun, gunList, 2, 4), "shop lists: a change while the item catalogue loads is refused, nothing written");
        loaded = true;
        shopItemsDrop(), fill(gun, kGun, gunList, 2, 4);
        // loaded again at the same address, with a list of its own
        expect(shopItemAdd(kGun, kItem, kCat), "shop lists: ours in before the first reload");
        fill(gun, kGun, fresh, 1, 1);
        expect(shopItemAdd(kGun, kItem, 0x77) && shopItems(kGun, got, 4) == 2 && got[0] == 0xAAAA0001 && got[2] == kItem && got[3] == 0x77, "shop lists: after a reload the next add starts from the game's new list");
        shopItemsDrop();
        expect(has(gun, fresh, 1, 1), "shop lists: after a reload and an add the new list goes back, not the old one");
        fill(gun, kGun, gunList, 2, 4);
        expect(shopItemAdd(kGun, kItem, kCat), "shop lists: ours in before the second reload");
        fill(gun, kGun, fresh, 1, 1);
        shopItemsDrop();
        expect(has(gun, fresh, 1, 1), "shop lists: a drop after a reload leaves the game's new list alone");
        // loaded again somewhere else: the old records are freed memory
        fill(gun, kGun, gunList, 2, 4);
        expect(shopItemAdd(kGun, kItem, kCat), "shop lists: ours in before the records move");
        static uint8_t moved[24] = {}, dead[48];
        fill(moved, kGun, fresh, 1, 1), put(mgr + 0x20, moved), put(mgr + 0x28, uint16_t{1});
        memset(recs, 0xDD, sizeof(recs)), memset(dead, 0xDD, sizeof(dead));
        shopItemsDrop();
        expect(!memcmp(recs, dead, sizeof(recs)) && has(moved, fresh, 1, 1), "shop lists: a drop writes nothing through a record the game freed");
        // cleared and not loaded again
        expect(shopItemAdd(kGun, kItem, kCat), "shop lists: ours in before the clear");
        mgrPtr = nullptr, memset(moved, 0xDD, sizeof(moved));
        shopItemsDrop();
        expect(!memcmp(moved, dead, sizeof(moved)), "shop lists: a drop with no catalogue loaded writes nothing");
        // what can't be read or written. Memory that goes between the check and the copy needs the game's own thread, so it isn't made here
        auto reset = [&] {
            mgrPtr = mgr, loaded = true, put(mgr + 0x20, recs), put(mgr + 0x28, uint16_t{2});
            fill(recs, 0x10, otherList, 1, 1), fill(gun, kGun, gunList, 2, 4);
        };
        auto only = [&](uint8_t* rec) { put(mgr + 0x20, rec), put(mgr + 0x28, uint16_t{1}); };
        auto add = [&] { return guarded([&] { return shopItemAdd(kGun, kItem, kCat); }); };
        auto remove = [&] { return guarded([&] { return shopItemRemove(kGun, 0x01B42DD9, 0); }); };
        auto drop = [&] { return guarded([] { return shopItemsDrop(), 1; }); };
        std::vector<std::pair<uint64_t, std::string>> lines;
        uint64_t seen = logHistory(0, &lines);
        auto said = [&](const char* text) {  // in the log since the last time it was asked
            lines.clear();
            seen = logHistory(seen, &lines);
            return std::any_of(lines.begin(), lines.end(), [&](const auto& l) { return l.second.find(text) != std::string::npos; });
        };
        auto* page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        DWORD old = 0;
        reset(), only(page), fill(page, kGun, gunList, 2, 4);
        VirtualProtect(page, 0x1000, PAGE_READONLY, &old);
        int a = add(), r = remove();
        expect(a == 0 && r == 0 && has(page, gunList, 2, 4) && said("the shop's list could not be swapped in"), "shop lists: a record that can't be written refuses an add and a remove, and the log says so");
        VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
        drop(), fill(page, kGun, gunList, 2, 4);
        a = add();
        VirtualProtect(page, 0x1000, PAGE_READONLY, &old);
        r = drop();
        expect(a == 1 && r == 1 && room(page) == 0 && said("shop lists: 1 left as they are on the reload"), "shop lists: a drop that can't write the record doesn't fault, the room stays 0, and the log says so");
        VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
        fill(page, kGun, fresh, 1, 1);
        expect(drop() == 1 && has(page, fresh, 1, 1), "shop lists: that shop is forgotten after the failed drop");
        uint8_t* split = page + 0x1000 - 0x10;  // key and list on the first page, count and room on the second
        only(split), fill(split, kGun, gunList, 2, 4);
        VirtualProtect(page, 0x1000, PAGE_READONLY, &old);
        a = add();
        expect(a == 0 && has(split, gunList, 2, 4), "shop lists: an add whose list can't be written gives the count and the room back");
        r = remove();
        expect(r == 0 && has(split, gunList, 2, 4), "shop lists: a remove whose list can't be written gives the count and the room back");
        VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
        drop(), reset();
        a = add();
        VirtualProtect(page, 0x1000, PAGE_NOACCESS, &old);
        uint8_t held[24];
        memcpy(held, gun, 24);
        for (int i = 0; i < 2; i++) {
            if (i) only(page);
            else const_cast<PatternResult&>(pattern(P_SHOP_CATALOG)).at = page;
            const int n = guarded([&] { return shopItems(kGun, got, 4); }), b = add();
            r = remove();
            expect(a == 1 && n == -1 && b == 0 && r == 0 && !memcmp(held, gun, 24), i ? "shop lists: records that can't be read: -1, and changes are refused" : "shop lists: a manager that can't be read: -1, and changes are refused");
            if (i) r = drop();
            const_cast<PatternResult&>(pattern(P_SHOP_CATALOG)).at = reinterpret_cast<uint8_t*>(&mgrPtr);
        }
        expect(r == 1 && !memcmp(held, gun, 24), "shop lists: a drop with records that can't be read writes nothing");
        VirtualFree(page, 0, MEM_RELEASE);
        // the catalogue not loaded
        drop(), reset(), said("");
        a = add(), memcpy(held, gun, 24), loaded = false;
        expect(a == 1 && shopItems(kGun, got, 4) == -1, "shopItems: -1 while the item catalogue loads");
        expect(!shopItemAdd(kGun, kItem, 0x77) && !shopItemRemove(kGun, kItem, kCat) && !memcmp(held, gun, 24), "shop lists: a change refused while ours is in leaves the record as it is");
        loaded = true;
        expect(shopItems(kGun, got, 4) == 3 && got[4] == kItem && got[5] == kCat, "shop lists: ours is still in after the refused change");
        loaded = false;
        expect(drop() == 1 && !memcmp(held, gun, 24) && said("shop lists: 1 left as they are on the reload"), "shop lists: a drop while the item catalogue loads writes nothing, and the log says so");
        loaded = true, fill(gun, kGun, fresh, 1, 1);
        expect(drop() == 1 && has(gun, fresh, 1, 1), "shop lists: that shop is forgotten after the drop");
        reset();
        expect(shopItemAdd(0x10, kItem, kCat) && shopItemAdd(kGun, kItem, kCat) && room(recs) == 0 && room(gun) == 0, "shop lists: two shops changed at once");
        shopItemsDrop();
        expect(has(recs, otherList, 1, 1) && has(gun, gunList, 2, 4), "shop lists: a drop gives both shops their lists back");
        a = add(), said(""), fill(gun, kGun, fresh, 1, 1);
        expect(a == 1 && !shopItemRemove(kGun, kItem, kCat) && has(gun, fresh, 1, 1) && said("shop 0x15812A9B: the game has loaded its item catalogue again"),
               "shop lists: after a reload the added item isn't there to remove, and the log says why");
        // a build where the capacity is somewhere else, or something isn't found
        reset(), clear[0x1A] = 0x10;
        expect(!shopItemAdd(kGun, kItem, kCat) && !shopItemRemove(kGun, 0x01B42DD9, 0) && has(gun, gunList, 2, 4) && said("where ViceHook writes it") && getHookFeature("shopItemAdd") == 0 && getHookFeature("shopItems") == 1,
               "shop lists: changes are off when the game's clear doesn't read the room where ViceHook writes it; reading a list still works");
        clear[0x1A] = 0x12;
        bool features = getHookFeature("shopItemAdd") == 1 && getHookFeature("shopItemRemove") == 1 && getHookFeature("shopItems") == 1;
        for (EnginePattern p : {P_SHOP_CATALOG, P_CATALOG_READY, P_ITEM_INFO_MGR, P_SHOP_CAPACITY}) {
            uint8_t* was = pattern(p).at;
            const_cast<PatternResult&>(pattern(p)).at = nullptr;
            features = features && getHookFeature("shopItemAdd") == 0 && getHookFeature("shopItemRemove") == 0 && getHookFeature("shopItems") == (p == P_SHOP_CAPACITY);
            features = features && !shopItemAdd(kGun, kItem, kCat) && has(gun, gunList, 2, 4);
            const_cast<PatternResult&>(pattern(p)).at = was;
        }
        expect(features, "getHookFeature: the shop calls are off without each pattern they need, and an add is refused");
        reset();
        {
            // Another item in and out each time until the session's lists are used up (0x111 stays in, so the game's own list isn't due back): an add then says why in the log
            unsigned rounds = 0;
            shopItemAdd(0x15812A9B, 0x111, 0x222);
            while (rounds <= shoplist::kMaxLists && shopItemAdd(0x15812A9B, 0x1000 + rounds, 0x222) && shopItemRemove(0x15812A9B, 0x1000 + rounds, 0)) rounds++;
            const int full = shopItems(0x15812A9B, nullptr, 0);
            const BOOL more = shopItemAdd(0x15812A9B, 0xF591E1D5, 0x11A918CA);
            std::vector<std::pair<uint64_t, std::string>> all;
            logHistory(0, &all);
            expect(!more && rounds > 1000 && rounds < shoplist::kMaxLists && !all.empty() && all.back().second.find("shopItemAdd: item 0xF591E1D5 not added to shop 0x15812A9B: this session has made as many changes") == 0 &&
                       shopItems(0x15812A9B, nullptr, 0) == full,
                   "B90: shopItemAdd at the cap: FALSE, the reason in the log, and the list as it was");
            shopItemsDrop();
            expect(shopItems(0x15812A9B, got, 4) == 2 && got[0] == 0x01B42DD9, "B90: shopItemsDrop at the cap: the game's list back");
        }
        for (EnginePattern p : {P_SHOP_CATALOG, P_CATALOG_READY, P_ITEM_INFO_MGR, P_SHOP_CAPACITY}) const_cast<PatternResult&>(pattern(p)).at = nullptr;
    }
    {
        // single time-cycle variables against a made-up table (3 rows), manager and push function
        static uint8_t rows[24 * 3] = {}, manager[0x2480 + 16] = {}, *table = rows;
        static std::vector<std::vector<float>> pushed;  // each push: place, value, second value of each row
        static int prio = 0;
        for (int i = 0; i < 3; i++) memcpy(rows + i * 24, &i, 4);
        const uint32_t names[] = {0x87B26548, 0xE23A8279, 0x8843F21C};  // light_dir_mult, postfx_exposure, sky_moon_col_r
        for (int i = 0; i < 3; i++) memcpy(rows + i * 24 + 4, &names[i], 4);
        reinterpret_cast<float*>(manager + 0x2480)[1] = 0.25f;
        struct Push { static void call(void* mod, float strength, int p) {
            const int n = *reinterpret_cast<int32_t*>(static_cast<uint8_t*>(mod) + 4);
            const float* r = *reinterpret_cast<float**>(static_cast<uint8_t*>(mod) + 8);
            std::vector<float> v;
            for (int k = 0; k < n * 3; k++) v.push_back(k % 3 ? r[k] : static_cast<float>(reinterpret_cast<const int32_t*>(r)[k]));
            v.push_back(strength), pushed.push_back(v), prio = p;
        } };
        auto at = [](EnginePattern p, void* where) { const_cast<PatternResult&>(pattern(p)).at = static_cast<uint8_t*>(where); };
        float got = -1;
        expect(!timecycleVarGet(names[1], &got) && !timecycleVarSet(names[1], 1.f), "timecycleVar: FALSE while the patterns are missing");
        at(P_TC_VARS, &table), at(P_TC_MANAGER, manager), at(P_TC_PUSH, reinterpret_cast<void*>(&Push::call));
        expect(timecycleVarGet(names[1], &got) && got == 0.25f && !timecycleVarGet(0x12345678u, &got),
               "timecycleVarGet: this frame's value by the variable's place; FALSE for a name the table hasn't");
        timecycleTick();
        expect(pushed.empty(), "timecycleTick: nothing listed while nothing is set");
        expect(timecycleVarSet(names[1], -3.f) && timecycleVarSet(names[2], 0.5f) && timecycleVarSet(names[1], -2.f) &&
                   !timecycleVarSet(0x12345678u, 1.f), "timecycleVarSet: TRUE for known names, a second set replaces the first");
        expect(!timecycleVarSet(names[1], NAN) && !timecycleVarSet(names[1], INFINITY) && !timecycleVarSet(names[0], NAN),
               "timecycleVarSet: FALSE for NaN and infinity (the next check: the value that was set stays, and no row is added)");
        timecycleTick();
        expect(pushed.size() == 1 && pushed[0] == std::vector<float>{1, -2.f, -2.f, 2, 0.5f, 0.5f, 1.f} && prio == -1,
               "timecycleTick: one modifier, a row per set variable (place, the value twice), strength 1");
        timecycleVarClear(names[1]), timecycleTick();
        expect(pushed.size() == 2 && pushed[1] == std::vector<float>{2, 0.5f, 0.5f, 1.f}, "timecycleVarClear: that variable only");
        timecycleVarsDrop(), timecycleTick();
        expect(pushed.size() == 2, "timecycleVarsDrop (a reload): none listed after");
        for (EnginePattern p : {P_TC_VARS, P_TC_MANAGER, P_TC_PUSH}) at(p, nullptr);
    }
    set(P_PIN, true), set(P_UNPIN, true);
    bool spawn = getHookFeature("spawnVehicle") == 1;
    set(P_NEWOBJ, true), set(P_YOUNG_SPACE, true);
    const bool phone = getHookFeature("phoneAppAdd") == 1;
    g_build = 1;
    for (EnginePattern p : {P_SCRIPT_CALL, P_YOUNG_SPACE, P_OLD_SPACE}) set(p, true);
    expect(getHookFeature("itemCount") == 0 && itemCount(Ped{1, 1}, 0x279FB9DF) == -1, "itemCount: 0 and -1 on an unknown build");
    expect(getHookFeature("takeItem") == 0 && !takeItem(Ped{1, 1}, 0x279FB9DF, 1) && !takeItem(Ped{1, 1}, 0x7C407083, 1) && !takeItem(Ped{1, 1}, 0x279FB9DF, 0) && !takeItem(Ped{}, 0x279FB9DF, 1),
           "takeItem: off on an unknown build; FALSE for cash, a count of 0 and no ped");
    expect(getHookFeature("itemAwardGrant") == 0 && itemAwardGrant(0xA7328FCC) == 0, "itemAwardGrant: off on an unknown build, and 0 off the script thread");
    expect(sizeof(VhPhoneCall) == 52, "VhPhoneCall is 52 bytes, the reserved fields included");
    VhPhoneCall call;
    memset(&call, 0x5A, sizeof(call));
    const VhPhoneCall callWas = call;
    expect(getHookFeature("phoneCall") == 0 && phoneCall(&call) == -1 && phoneCall(nullptr) == -1 && !memcmp(&call, &callWas, sizeof(call)),
           "phoneCall: off and -1 on an unknown build, and OUT left alone");
    expect(streamFiles(0, nullptr, 0) == -1 && streamFiles(VH_STREAM_CLIP_DICTIONARY, nullptr, 0) == -1, "streamFiles: -1 without vicerpf_mods.dll");
    expect(spawn && getHookFeature("getFlowState") == 0,
           "getHookFeature: spawning once pin and unpin are found; the flow not on a build whose programs are unknown");
    expect(phone && getHookFeature("spawnVehicle") == 0 && getHookFeature("giveWeapon") == 0 &&
               getHookFeature("phoneAppAdd") == 0 && !phoneAppAdd(0x1234, 0),
           "an unknown build: spawning, giving a weapon and phone tiles are off with every pattern found (their layouts "
           "were read from 1.0.2.1)");
    for (int p = 0; p < P_COUNT; p++) set(EnginePattern(p), false);
    {  // the first row found out that rows can't work, but still got an id: only the second one was refused
        pauseHooksForTest();
        const int first = pauseRowAdd("Row", nullptr, nullptr, nullptr), second = pauseRowAdd("Row", nullptr, nullptr, nullptr);
        expect(first == 0 && second == 0 && getHookFeature("pauseRowAdd") == 0 && getHookFeature("pauseRowRemove") == 0,
               "pauseRowAdd: 0 for the first row too when the game's places for it aren't found, and getHookFeature says 0");
        expect(alertOpen("Heading", "Body", nullptr) == 0 && getHookFeature("alertOpen") == 0,
               "alertOpen: 0 when the game's places for it aren't found, and getHookFeature says 0");
        // A plugin that another loader started asks before the game was searched: that says nothing about the places
        pauseHooksForTest(false);
        const int early = pauseRowAdd("Row", nullptr, nullptr, nullptr);
        VhPauseRowInfo in{};
        const bool waits = early > 0 && pauseRowInfo(early, &in) && !in.ready && alertOpen("Heading", "Body", nullptr) == 0;
        for (int p = 0; p < P_COUNT; p++) set(EnginePattern(p), true);
        expect(waits && getHookFeature("pauseRowAdd") == 1 && getHookFeature("alertOpen") == 1,
               "pauseRowAdd: a row added before the game was searched waits, and rows stay on for every mod");
        for (int p = 0; p < P_COUNT; p++) set(EnginePattern(p), false);
        pauseStart();
        expect(getHookFeature("pauseRowAdd") == 0 && pauseRowAdd("Row", nullptr, nullptr, nullptr) == 0 && pauseRowInfo(early, &in) && !in.ready,
               "pauseRowAdd: once the search is done and found no places, the waiting row isn't ready and the next one gets 0");
        pauseRowRemove(early);
        pauseHooksForTest();
    }
    {  // A on the Settings screen, over a made-up one: kind 1 is a row of the game's own, "VHR0" one of ours
        static alignas(8) uint8_t screen[0x1C00];
        static uint32_t kind, at;
        static int game;
        kind = 1, at = 0, game = 0;
        *reinterpret_cast<uint32_t*>(screen + 0x1B70) = 5;
        auto press = [] {
            settingsSelectForTest(screen, [](void* s) { game += s == screen; },
                                  [](void* source, uint32_t row, uint32_t* k, uint32_t* v) { *k = kind, *v = 3, at = source == screen + 0x1008 ? row : 0; });
        };
        press();
        const bool passed = game == 1 && at == 5;
        kind = 0x56485230;
        press();
        expect(passed && game == 1, "Settings screen: A on one of the game's own rows goes on to the game, A on a plugin's row does not");
    }
    g_self = self;
    g_build = 0;
    {  // a made-up remap: an id that moved binds under its old id; one this build still has, or one gone, does not
        auto saved = g_natives;
        int a, b, c;
        g_natives = {{0x20, &a}, {0x30, &b}, {0x40, &c}};
        const NativeRemap remap[] = {{0x10, 0x20}, {0x30, 0x40}, {0x50, 0x60}};
        const size_t n = applyNativeRemap(remap, 3);
        expect(n == 1 && nativeHandler(0x10) == &a && nativeHandler(0x30) == &b && !nativeHandler(0x50) &&
                   nativeHandler(0x20) == &a,
               "native remap: a moved id binds under its old id; a kept one keeps its own handler; a gone one stays unbound");
        g_natives = saved;
    }
    {  // the natives' lock after a fault: a made-up lock of the game's shape (owner id in the top half, count at +0x10)
        alignas(8) static uint8_t lock[0x20];
        auto set = [](uint32_t owner, uint32_t count) {
            *reinterpret_cast<uint64_t*>(lock) = static_cast<uint64_t>(owner) << 32 | 1;
            *reinterpret_cast<uint32_t*>(lock + 0x10) = count;
        };
        auto unlock = [](uint8_t* l) {  // as the game's: one hold less, and free (owner -1) at none
            if (--*reinterpret_cast<uint32_t*>(l + 0x10) == 0) *reinterpret_cast<uint64_t*>(l) = 0xFFFFFFFF00000000ull;
        };
        set(7, 2);
        const int freed = nativeLockReleaseWith(lock, 0x10, 7, 0, unlock);
        const bool free = *reinterpret_cast<uint64_t*>(lock) >> 32 == 0xFFFFFFFF;
        set(7, 3);
        const int kept = nativeLockReleaseWith(lock, 0x10, 7, 1, unlock);
        const uint32_t left = *reinterpret_cast<uint32_t*>(lock + 0x10);
        set(9, 2);
        const int other = nativeLockReleaseWith(lock, 0x10, 7, 0, unlock);
        expect(freed == 2 && free && kept == 2 && left == 1 && other == 0,
               "natives' lock after a fault: this thread's new holds are given back, its earlier one kept, another's never");
    }
    {  // vicerpf's chunks.json (texture encode), as it writes it
        const std::string json = "{\n  \"chunks\": [\n    {\n      \"codec\": \"zlib\",\n      \"file\": \"140994560.bin\",\n"
                                 "      \"levels\": [\n        3,\n        4\n      ],\n      \"offset\": 140994560,\n      \"size\": 131072,\n"
                                 "      \"start\": 0,\n      \"stored\": 87269,\n      \"word\": 2007\n    },\n    {\n      \"codec\": \"bcpack\",\n"
                                 "      \"file\": \"141081856.bin\",\n      \"levels\": [\n        2\n      ],\n      \"offset\": 141081856,\n"
                                 "      \"size\": 262144,\n      \"start\": 131072,\n      \"stored\": 258762,\n      \"word\": 2008\n    }\n  ],\n"
                                 "  \"key\": \"b779c132fe254f7d\"\n}\n";
        auto c = textureChunksParse(json);
        expect(c.size() == 2 && c[0].offset == 140994560 && c[0].stored == 87269 && c[0].size == 131072 && c[0].file == "140994560.bin" &&
                   c[1].offset == 141081856 && c[1].stored == 258762 && c[1].size == 262144 && c[1].file == "141081856.bin" &&
                   textureChunksParse("{}").empty(),
               "texture chunks: each piece's offset, stored size, size and file read from vicerpf's chunks.json");
    }
    {  // texture swaps: a read of a swapped piece is handed on as a memory read of the swap's bytes, nothing else is
        struct Req { uint64_t options; void* dest; uint64_t page; uint32_t destSize; const void* source; uint64_t offset;
                     uint32_t sourceSize, mid; uint64_t tag; const char* name; };
        static_assert(sizeof(Req) == 0x48, "the game's read request");
        const HMODULE owner = reinterpret_cast<HMODULE>(0x1234);
        std::vector<uint8_t> ours(8192, 0x5A);
        const int id = textureSwapAddFor(owner, "ttdb_vehicles_loose_1_1.ttpf", 0x1ff83900, 3108, 8192, ours.data());
        uint8_t dest[16];
        Req zlib{1, dest, 0, 8192, reinterpret_cast<void*>(0x9999), 0x1ff83900, 3108, 0, 0, nullptr}, copy{};
        auto got = static_cast<const Req*>(textureSwapForTest(&zlib, &copy));
        const bool swapped = got == &copy && got->options == (1ull << 22) && got->dest == dest && got->destSize == 8192 &&
                             got->sourceSize == 8192 && got->offset == 0 && static_cast<const uint8_t*>(got->source)[8191] == 0x5A;
        Req other = zlib;
        other.destSize = 4096;
        const bool otherKept = textureSwapForTest(&other, &copy) == &other;
        Req page = zlib;
        page.options |= 1ull << 21;
        const bool pageKept = textureSwapForTest(&page, &copy) == &page;
        textureFileForTest(reinterpret_cast<void*>(0x9999), "h:\\game\\data\\ttdb\\vehicles\\ttdb_vehicles_loose_1_1.ttpf");
        textureFileForTest(reinterpret_cast<void*>(0x8888), "h:\\game\\data\\ttdb\\maps\\ttdb_maps_1_1.ttpf");
        const bool knownFile = textureSwapForTest(&zlib, &copy) == &copy;
        Req elsewhere = zlib;
        elsewhere.source = reinterpret_cast<void*>(0x8888);
        const bool otherFileKept = textureSwapForTest(&elsewhere, &copy) == &elsewhere;
        texturesDrop(owner);
        const bool dropped = textureSwapForTest(&zlib, &copy) == &zlib;
        expect(id > 0 && swapped && otherKept && pageKept && knownFile && otherFileKept && dropped,
               "texture swap: a matching read becomes a memory read of ours into the same place; another size, a page "
               "destination, the same piece of another store file and a dropped plugin's swap leave the read alone");

        // textureSwapRemove: only that swap goes, and only once
        std::vector<uint8_t> second(8192, 0x3C);
        const int one = textureSwapAddFor(owner, "ttdb_vehicles_loose_1_1.ttpf", 0x1ff83900, 3108, 8192, ours.data());
        const int two = textureSwapAddFor(owner, nullptr, 0x20000000, 3108, 8192, second.data());
        Req next = zlib;
        next.offset = 0x20000000;
        const bool bothOn = textureSwapForTest(&zlib, &copy) == &copy && textureSwapForTest(&next, &copy) == &copy;
        const bool counted = textureSwapReads(one) == 1 && textureSwapReads(two) == 1 && textureSwapReads(0) == -1;
        const bool wrong = textureSwapRemove(0) || textureSwapRemove(two + 100);
        const bool gone = textureSwapRemove(one) && textureSwapReads(one) == -1 && textureSwapForTest(&zlib, &copy) == &zlib;
        const bool stays = textureSwapForTest(&next, &copy) == &copy && static_cast<const uint8_t*>(copy.source)[0] == 0x3C && textureSwapReads(two) == 2;
        const bool again = textureSwapRemove(one);
        expect(one > 0 && two > one && bothOn && counted && !wrong && gone && stays && !again && textureSwapRemove(two) && textureSwapReads(two) == -1,
               "textureSwapRemove: the game reads its own texture again, another swap stays, and a second remove or an unknown id is FALSE");
    }
    {  // padPress: slot 0 reads as a pad with the buttons down for the time given, even with no pad there
        auto none = [](DWORD, XINPUT_STATE*) -> DWORD { return ERROR_DEVICE_NOT_CONNECTED; };
        DWORD(WINAPI * noneW)(DWORD, XINPUT_STATE*) = none;
        XINPUT_STATE s{};
        const DWORD before = inputPadHookForTest(0, &s, reinterpret_cast<void*>(noneW));
        padPress(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_DOWN, 300);
        const DWORD during = inputPadHookForTest(0, &s, reinterpret_cast<void*>(noneW));
        const WORD buttons = s.Gamepad.wButtons;
        XINPUT_STATE s1{};
        const DWORD other = inputPadHookForTest(1, &s1, reinterpret_cast<void*>(noneW));
        Sleep(400);
        XINPUT_STATE s2{};
        const DWORD after = inputPadHookForTest(0, &s2, reinterpret_cast<void*>(noneW));
        expect(before == ERROR_DEVICE_NOT_CONNECTED && during == ERROR_SUCCESS &&
                   buttons == (XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_DOWN) && other == ERROR_DEVICE_NOT_CONNECTED &&
                   after == ERROR_SUCCESS && s2.Gamepad.wButtons == 0,
               "pad press: slot 0 reads A and down for 300 ms with no pad there, then a pad with nothing pressed (so the "
               "layer keeps polling it); other slots never");
        padPressSay();
        std::vector<std::pair<uint64_t, std::string>> said;
        logHistory(0, &said);
        bool readOnce = false;
        for (auto& l : said) readOnce |= l.second.find("pad press over: the layer read XInput slot 0 1 times and SDL buttons 0 times") != std::string::npos;
        expect(readOnce, "pad press: once over, the log says how often the layer read the pad meanwhile (once here)");
        std::string said2;
        bool ok2 = false;
        expect(consolePress("pad LT RT 200", &said2, &ok2) && ok2, "pad LT RT: answered");
        XINPUT_STATE st{};
        inputPadHookForTest(0, &st, reinterpret_cast<void*>(noneW));
        expect(st.Gamepad.bLeftTrigger == 255 && st.Gamepad.bRightTrigger == 255 && st.Gamepad.wButtons == 0,
               "pad LT RT: both triggers read fully down, and no button with them");
        Sleep(300);
        padPressSay();
        // sticks: LX=-1 full left, LY=0.5 half up, with RT; a bad value is refused
        expect(consolePress("pad LX=-1 LY=0.5 RT 200", &said2, &ok2) && ok2, "pad LX= LY= RT: answered");
        XINPUT_STATE sx{};
        const DWORD stick = inputPadHookForTest(0, &sx, reinterpret_cast<void*>(noneW));
        expect(stick == ERROR_SUCCESS && sx.Gamepad.sThumbLX == -32768 && sx.Gamepad.sThumbLY == 16383 && sx.Gamepad.sThumbRX == 0 &&
                   sx.Gamepad.bRightTrigger == 255 && sx.Gamepad.wButtons == 0,
               "pad LX=-1 LY=0.5 RT: the left stick reads full left and half up, the throttle down, no button");
        Sleep(300);
        padPressSay();
        XINPUT_STATE sy{};
        inputPadHookForTest(0, &sy, reinterpret_cast<void*>(noneW));
        bool okBad = true;
        consolePress("pad LX=2", &said2, &okBad);
        expect(sy.Gamepad.sThumbLX == 0 && !okBad && said2.find("-1 to 1") != std::string::npos,
               "pad sticks: back at rest once the time is up, and LX=2 is refused");
        std::string view;
        bool viewOk = false;
        const bool viewAnswered = consolePress("view", &view, &viewOk);  // before the message is built from VIEW
        expect(viewAnswered && viewOk && view.rfind("view: ", 0) == 0,
               ("view: answered on the pipe's own thread, one line saying whether pads reach the game (" + view + ")").c_str());
        expect(consolePress("pad connect", &said2, &ok2) && ok2 && said2.find("connected pad") != std::string::npos,
               "pad CONNECT: answered, slot 0 a connected pad from then on");
        keyPress(VK_F4, 200);
        const bool held = keyPressedNow(VK_F4) && !keyPressedNow(VK_F5) && padPressedNow() == 0;
        Sleep(300);
        expect(held && !keyPressedNow(VK_F4) && !keyPressedNow(0) && !keyPressedNow(300),
               "key press: F4 reads as down for 200 ms, then not; other keys never");
        keyPress(VK_F6, 50);
        Sleep(120);  // the press is over before any poll looked
        const bool late = keyPressedPoll(VK_F6), then = keyPressedPoll(VK_F6);
        expect(late && !then, "key press: one no poll saw in time reads as down to the next poll once, then up");
    }
    expect(!antiCheatLoaded(), "no anti-cheat module in this process");
    char want[64];  // this file's defaults: not a release, no commit
    snprintf(want, sizeof(want), "%d.%d.%d dev unknown", kHookVersion >> 16, (kHookVersion >> 8) & 0xFF,
             kHookVersion & 0xFF);
    expect(getHookBuild(name, sizeof(name)) == static_cast<int>(strlen(want)) && strcmp(name, want) == 0, name);
}

namespace {
// B82: the tick from the lock call inside PLAYER_PED_ID, on a stand-in for the game's image: only the pages the handler
// reaches are there, at their own distances, so its bytes run as they are in the game.
constexpr size_t kStandSize = 0xAAE0000, kStandFn = 0x4504480;
constexpr uint8_t kPedBytes[0x59] = {
    0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x37, 0x48, 0x8D, 0x3D, 0x49, 0x00, 0x5D, 0x06,
    0x48, 0x89, 0xF9, 0xE8, 0xA1, 0x06, 0xB0, 0xFB, 0x48, 0x8D, 0x5C, 0x24, 0x20, 0x48, 0x89, 0xD9, 0xE8, 0x94, 0xE4, 0xC6, 0x00, 0xC5, 0xF8,
    0x10, 0x03, 0x48, 0x8B, 0x46, 0x08, 0x48, 0x89, 0xF9, 0xC5, 0xF8, 0x11, 0x00, 0x48, 0x83, 0xC4, 0x30, 0x5B, 0x5F, 0x5E, 0xE9, 0xE9, 0x95,
    0x89, 0x00, 0x48, 0x8B, 0x06, 0x48, 0xB9, 0x77, 0x8A, 0x9D, 0xF6, 0x1F, 0xF1, 0x71, 0x64, 0x48, 0x89, 0x08, 0xEB, 0xB7};
uint8_t* g_stand;
std::atomic<int> g_locks, g_unlocks, g_standTicks, g_others, g_badLock, g_callers;
Handler g_standOwn;  // tests: called from inside a tick
bool g_standAc;      // tests: an anti-cheat is found during the next tick
void standLock(void* lock) { g_locks++; if (lock != g_stand + 0xAAD44E0) g_badLock++; }
void standFetch(uint64_t* out) { out[0] = 0x1111, out[1] = 0x2222; }
void standUnlock(void* lock) { g_unlocks++; if (lock != g_stand + 0xAAD44E0) g_badLock++; }
void standOther(void* lock) { g_others++; standLock(lock); }  // another mod's code, put on the call before us
void standFrame(NativeContext* c) {  // GET_FRAME_COUNT: each onTick asks it once; no new frame, so nothing else runs
    g_standTicks++;
    c->ret[0] = static_cast<uint64_t>(g_lastFrame);
    if (std::exchange(g_standAc, false)) standDown(L"(the selftest's)");
    if (g_standOwn) {  // a plugin's own call, and the game's, from inside a tick
        uint64_t args[4]{}, ret[4]{};
        NativeContext in{args, ret, 0, 1};
        g_standOwn(&in);
        reinterpret_cast<Handler>(g_stand + kStandFn)(&in);
    }
}
bool standCall(void* fn, int argc = 0) {  // one call, and whether its answer is the handler's
    uint64_t args[4]{}, ret[4]{};
    NativeContext c{args, ret, argc, 1};
    reinterpret_cast<Handler>(fn)(&c);
    return ret[0] == 0x1111 && ret[1] == 0x2222 && args[0] == (argc < 0 ? kPlayerPedId : 0);
}
bool standTicks(int n = 3) {  // N game calls: N ticks, N locks and N unlocks
    const int t = g_standTicks, l = g_locks, u = g_unlocks;
    bool ok = true;
    for (int i = 0; i < n; i++) ok = standCall(g_stand + kStandFn) && ok;
    return ok && g_standTicks == t + n && g_locks == l + n && g_unlocks == u + n;
}
void standIni(const char* text) {
    if (FILE* f = _wfopen(hookIniPath().c_str(), L"wb")) fputs(text, f), fclose(f);
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, hookIniPath().c_str());  // Windows' own copy of it dropped
}
// An undo while the start is still in setCall: the call is written, and the start's closing VirtualProtect is held until
// the undo has opened the page too (g_cutAt 1) or has written and wants to close it (2), or is back. Every turn hits it.
decltype(&VirtualProtect) g_realProtect;
uint8_t* g_cutCall;  // null: nothing is held
int g_cutAt, g_cutStart, g_cutUndo;
DWORD g_cutStarter;
HANDLE g_cutWritten, g_cutGo, g_cutClosed;
bool g_cutLate;  // someone waited until the time ran out
BOOL WINAPI cutProtect(void* p, SIZE_T n, DWORD to, DWORD* was) {
    if (!g_cutCall || p != g_cutCall || n != 5) return g_realProtect(p, n, to, was);
    if (GetCurrentThreadId() == g_cutStarter) {
        if (++g_cutStart != 2) return g_realProtect(p, n, to, was);
        SetEvent(g_cutWritten);
        if (WaitForSingleObject(g_cutGo, 5000) != WAIT_OBJECT_0) g_cutLate = true;
        const BOOL ok = g_realProtect(p, n, to, was);
        SetEvent(g_cutClosed);
        return ok;
    }
    const bool cut = ++g_cutUndo == g_cutAt;
    const BOOL ok = cut && g_cutAt == 2 ? TRUE : g_realProtect(p, n, to, was);
    if (!cut) return ok;
    SetEvent(g_cutGo);
    if (WaitForSingleObject(g_cutClosed, 5000) != WAIT_OBJECT_0) g_cutLate = true;
    return g_cutAt == 2 ? g_realProtect(p, n, to, was) : ok;
}
int cutUndo(bool unload) {  // -1: it faulted
    __try {
        return unload ? DllMain(nullptr, DLL_PROCESS_DETACH, nullptr), 3 : tickCallUndo();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
void tickCallTests() {
    g_stand = static_cast<uint8_t*>(VirtualAlloc(nullptr, kStandSize, MEM_RESERVE, PAGE_NOACCESS));
    uint8_t* fn = g_stand + kStandFn;
    for (size_t at : {size_t(0x4B40), kStandFn, size_t(0x5172940), size_t(0x4D9DAB0), size_t(0xAAD44E0)})
        VirtualAlloc(g_stand + (at & ~size_t(0xFFF)), 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    farJump(g_stand + 0x4B40, reinterpret_cast<const void*>(&standLock));
    farJump(g_stand + 0x5172940, reinterpret_cast<const void*>(&standFetch));
    farJump(g_stand + 0x4D9DAB0, reinterpret_cast<const void*>(&standUnlock));
    memcpy(fn, kPedBytes, sizeof(kPedBytes));
    DWORD old;
    VirtualProtect(fn, 0x59, PAGE_EXECUTE_READ, &old);  // as the game's code is

    const std::wstring dir = g_dir;
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_dir = std::wstring(temp) + L"vh-b82-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(g_dir.c_str(), nullptr);
    const Handler frame = g_frameCount;
    const bool stood = g_stoodDown;
    const ULONGLONG ac = g_acCheckedAt;
    g_frameCount = &standFrame, g_stoodDown = false, g_acCheckedAt = GetTickCount64();
    MH_Initialize();
    MH_STATUS st = MH_OK;
    auto start = [&](bool on = true) { g_acCheckedAt = GetTickCount64(); return tickHook(fn, kPedBytes, g_stand, kStandSize, on, &st); };
    auto same = [&] { return memcmp(fn, kPedBytes, sizeof(kPedBytes)) == 0; };
    auto poke = [&](size_t at, uint8_t v) { DWORD o; VirtualProtect(fn, 0x59, PAGE_EXECUTE_READWRITE, &o); fn[at] = v; VirtualProtect(fn, 0x59, o, &o); };

    standIni("");
    expect(standTicks(0) && standCall(fn) && standCall(fn, -1) && !g_standTicks, "B82: the stand-in handler answers, and its own id for a negative argc, with no hook on");
    const char* why = start();
    int diff = 0, outside = 0;
    for (size_t i = 0; i < sizeof(kPedBytes); i++) if (fn[i] != kPedBytes[i]) diff++, outside += i < 0x1B || i > 0x1E;
    expect(!why && diff && !outside, "B82: the tick goes in on the lock call; only that call's 4 bytes differ, bytes 0 to 26 are the file's");
    expect(standTicks(), "B82: every game call ticks once, locks once, unlocks once and gets its answer");
    {
        void* orig = nullptr;
        uint8_t was[32];
        memcpy(was, fn, 32);
        std::vector<std::pair<uint64_t, std::string>> lines;
        const uint64_t before = logHistory(0, &lines);
        const int id = hookInstall(GetModuleHandleW(nullptr), fn, reinterpret_cast<void*>(&standOther), &orig, nullptr, 0);
        const int inside = hookInstall(GetModuleHandleW(nullptr), fn + 7, reinterpret_cast<void*>(&standOther), &orig, nullptr, 0);  // after its first instructions, before the call
        const int last = tickTarget(fn + 0x58) && !tickTarget(fn + 0x59) && !tickTarget(fn - 1);
        const bool untouched = memcmp(was, fn, 32) == 0;
        if (id) hookRemove(id);
        if (inside) hookRemove(inside);
        lines.clear();
        logHistory(before, &lines);
        int said = 0;
        for (auto& l : lines) said += l.second.find("asked for a hook on PLAYER_PED_ID: refused") != std::string::npos;
        expect(!id && !inside && last && !orig && untouched && standTicks(), "B82: a plugin can't hook PLAYER_PED_ID, at its start or further in: the tick runs inside it, so every reload would keep an old copy");
        expect(said == 2, "B82: ViceHook.log says each time that the hook on PLAYER_PED_ID was refused");
    }
    {
        MEMORY_BASIC_INFORMATION mb{};
        VirtualQuery(fn, &mb, sizeof(mb));
        expect(mb.Protect == PAGE_EXECUTE_READ, "B82: the code page has its protection back");
        const int t = g_standTicks;
        const bool id = standCall(fn, -1);
        bool ownOk = standCall(g_origPlayerPedId) && standCall(g_origPlayerPedId, -1);
        std::thread([&] { ownOk = standCall(g_origPlayerPedId) && ownOk; }).join();
        expect(id && ownOk && g_standTicks == t, "B82: no tick from a call with a negative argc, nor from a plugin's own call, on this thread or another");
        g_standOwn = g_origPlayerPedId;
        const bool in = standCall(fn);
        g_standOwn = nullptr;
        expect(in && g_standTicks == t + 1, "B82: a plugin's call and a game call from inside a tick don't start a second one");
        DWORD64 base = 0, at = reinterpret_cast<DWORD64>(callTarget(fn + 0x1A));
        const auto* a = RtlLookupFunctionEntry(at + 0x16, &base, nullptr);
        const auto* b = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(g_origPlayerPedId) + 0x20, &base, nullptr);
        expect(a && b && a != b && base == at, "B82: Windows knows how to unwind the stub and the handler's copy");
    }
    expect(tickCallUndo() == 1 && same() && !standTicks(1) && tickCallUndo() == 0, "B82: undo puts every byte back, no more ticks, and a second undo does nothing");
    expect(!start(false) && same() && !standTicks(1) && standCall(g_origPlayerPedId) && tickCallUndo() == 0, "B82: tick_drill makes it and leaves the call alone");

    bool fine = !start() && standTicks() && g_way == kLockCall;
    {  // which way the ticks came: g_lastFrame is the frame now, so nothing of a tick's own work runs
        const Handler timer = g_origGameTimer, thread = g_thisThread;
        const int64_t chosen = g_chosen, last = g_lastFrame;
        static int64_t s_thread;
        g_origGameTimer = [](NativeContext*) {};
        g_thisThread = [](NativeContext* c) { c->ret[0] = static_cast<uint64_t>(s_thread); };
        g_lastFrame = 5, g_pedSeen = 4, g_pedFrames = 0, g_chosen = s_thread = 7;
        uint64_t args[4]{}, ret[4]{};
        NativeContext c{args, ret, 0, 1};
        const int t = g_standTicks;
        hkGameTimer(&c);
        fine = fine && g_way == kGameTimer && g_standTicks == t + 1 && !g_pedFrames;
        fine = fine && standTicks() && g_way == kLockCall && g_pedFrames == 1;
        g_pedSeen = 4, s_thread = 8;  // another script's thread, not the one that ticks
        fine = fine && standTicks() && g_pedFrames == 1;
        g_origGameTimer = timer, g_thisThread = thread, g_chosen = chosen, g_lastFrame = last;
        expect(fine, "B82: a tick knows if it came from the lock call or from GET_GAME_TIMER, and PLAYER_PED_ID coming by later in that frame is noted once");
        const ULONGLONG now = GetTickCount64();
        g_reportStart = now, g_reports = g_ticks = 0, g_reportFrame = 0, g_pedFrames = 6;
        for (Way w : {kLockCall, kLockCall, kLockCall, kFirstBytes, kFirstBytes, kGameTimer}) g_way = w, report(now, 1);
        fine = !g_reports && g_tickFrom[kLockCall] == 3 && g_tickFrom[kFirstBytes] == 2 && g_tickFrom[kGameTimer] == 1;
        g_way = kLockCall, report(now + 10000, 7);
        std::vector<std::pair<uint64_t, std::string>> said;
        logHistory(0, &said);
        bool line = false;
        for (auto& l : said) line |= l.second.find("in 7 frames 4 from the lock call, 2 from the first bytes, 1 from GET_GAME_TIMER; PLAYER_PED_ID came by in 6") != std::string::npos;
        fine = fine && line && g_reports == 1 && !g_tickFrom[0] && !g_tickFrom[1] && !g_tickFrom[2] && !g_pedFrames && g_reportFrame == 7;
        g_reportStart = 0, g_reports = g_ticks = 0, g_reportFrame = 0, g_pedSeen = -1, g_way = kLockCall;
        expect(fine && tickCallUndo() == 1 && same(), "B82: the script ticks line counts the ticks by the way they came, and starts again after it");
    }

    // everything of ours comes off
    fine = !start() && standTicks();
    g_standAc = true;
    fine = fine && standCall(fn) && g_stoodDown && same() && !standTicks(1) && tickCallUndo() == 0;
    g_stoodDown = false;
    expect(fine, "B82: an anti-cheat found during a tick: that call still gets its answer, every byte is back, no more ticks");
    standIni("[debug]\r\ntick_entry=1\r\n");
    fine = start() && fn[0] == 0xE9 && standTicks();
    g_standAc = true;
    fine = fine && standCall(fn) && g_stoodDown && same() && !standTicks(1);
    g_stoodDown = false;
    MH_RemoveHook(fn);
    standIni("");
    expect(fine, "B82: the same with the tick on the first bytes");
    fine = !start() && standTicks();
    DllMain(nullptr, DLL_PROCESS_DETACH, nullptr);
    fine = fine && same() && !standTicks(1) && tickCallUndo() == 0 && !start();
    DllMain(nullptr, DLL_PROCESS_DETACH, &fine);  // the process ends: nothing is written
    expect(fine && standTicks() && tickCallUndo() == 1 && same(), "B82: ViceHook unloaded: every byte is back; at the end of the process nothing is touched");

    // another mod's jump on the first bytes
    volatile int64_t* n = countJumpIn(fn, kPedBytes);
    bool ok = n && fn[0] == 0xE9 && !start() && standTicks() && *n == 3 && countJumpOn(fn) == n;
    ok = ok && setFirst8(fn, kPedBytes) && standTicks() && *n == 3 && !countJumpOn(fn);
    expect(ok && tickCallUndo() == 1 && same(), "B82: another mod's jump there before us: both run, and we go on ticking when it is taken out");
    ok = !start() && (n = countJumpIn(fn, kPedBytes)) != nullptr && standTicks() && *n == 3 && setFirst8(fn, kPedBytes) && standTicks() && *n == 3;
    ok = ok && (n = countJumpIn(fn, kPedBytes)) != nullptr && tickCallUndo() == 1 && !standTicks(1) && *n == 1 && setFirst8(fn, kPedBytes);
    expect(ok && same(), "B82: the same with its jump put in after us, and our undo leaves its jump alone");
    {
        void* tr = nullptr;
        static Handler s_next;
        static int s_calls;
        const Handler hk = [](NativeContext* c) { s_calls++; s_next(c); };
        ok = MH_CreateHook(fn, reinterpret_cast<void*>(hk), &tr) == MH_OK && MH_EnableHook(fn) == MH_OK;
        s_next = reinterpret_cast<Handler>(tr);
        ok = ok && !start() && standTicks() && s_calls == 3 && MH_DisableHook(fn) == MH_OK && standTicks() && s_calls == 3;
        MH_RemoveHook(fn);
        expect(ok && tickCallUndo() == 1 && same(), "B82: the same with a MinHook hook of another mod's on it");
        uint8_t far14[14];
        uint8_t* t = stubNear(fn);
        memcpy(t, kPedBytes, 14), farJump(t + 14, fn + 14);
        farJump(far14, t);
        VirtualProtect(fn, 0x59, PAGE_EXECUTE_READWRITE, &old), memcpy(fn, far14, 14), VirtualProtect(fn, 0x59, old, &old);
        ok = !start() && standTicks() && tickCallUndo() == 1 && memcmp(fn, far14, 14) == 0;
        VirtualProtect(fn, 0x59, PAGE_EXECUTE_READWRITE, &old), memcpy(fn, kPedBytes, 14), VirtualProtect(fn, 0x59, old, &old);
        expect(ok && same(), "B82: the same with a 14-byte jump on it");
    }

    // the call itself changed by another mod
    uint8_t* other = stubNear(fn);
    farJump(other, reinterpret_cast<const void*>(&standOther));
    // what WHY has to say; the old hook ticks, the call stays as that mod left it
    auto theirsStays = [&](const char* says, const uint8_t* to) {
        why = start();
        const bool good = why && strstr(why, says) && st == MH_OK && fn[0] == 0xE9 && callTarget(fn + 0x1A) == to && standTicks() && g_way == kFirstBytes;
        MH_DisableHook(fn), MH_RemoveHook(fn);
        return good && tickCallUndo() == 0 && callTarget(fn + 0x1A) == to;
    };
    ok = setCall(fn + 0x1A, g_stand + 0x4B40, other) && theirsStays("changed the call itself", other) && g_others == 3;
    expect(ok, "B82: a call that went elsewhere already is never touched: the tick is on the first bytes, and that mod's code still runs once a call");
    ok = setCall(fn + 0x1A, other, g_stand + 0x4B40) && same() && !start();
    uint8_t* ours = callTarget(fn + 0x1A);
    uint8_t* theirs = stubNear(fn);  // counts nothing: goes on to what the call went to before it, our stub
    farJump(theirs, ours);
    ok = ok && setCall(fn + 0x1A, ours, theirs) && standTicks() && tickCallUndo() == 2 && callTarget(fn + 0x1A) == theirs && !standTicks(1) && standCall(fn);
    expect(ok, "B82: a call changed after us is left alone by undo, and our stub passes straight through");
    expect(theirsStays("changed the call itself", theirs), "B82: started again over that mod's change: refused, and the tick is on the first bytes");
    ok = setCall(fn + 0x1A, theirs, g_stand + 0x4B40) && same() && !start() && callTarget(fn + 0x1A) != ours && standTicks() && tickCallUndo() == 1;
    expect(ok && same(), "B82: once that mod's change is out, a new start takes a new stub: the old one may still be in use");

    // another mod's jump on the first bytes of the lock itself: those are never compared, and the live lock is called
    farJump(g_stand + 0x4B40, reinterpret_cast<const void*>(&standOther));
    int others = g_others;
    ok = !start() && callTarget(fn + 0x1A) != g_stand + 0x4B40 && standTicks() && g_others == others + 3;
    farJump(g_stand + 0x4B40, reinterpret_cast<const void*>(&standLock));  // taken out, then put back, while we are in
    ok = ok && standTicks() && g_others == others + 3;
    farJump(g_stand + 0x4B40, reinterpret_cast<const void*>(&standOther));
    ok = ok && standTicks() && g_others == others + 6 && tickCallUndo() == 1 && same();
    farJump(g_stand + 0x4B40, reinterpret_cast<const void*>(&standLock));
    expect(ok, "B82: another mod's jump on the lock's first bytes, before us or after us: it runs once a call beside the tick");

    // what is refused, each with the old hook in its place
    auto old_ = [&](const char* what) {
        why = start();
        const bool good = why && st == MH_OK && fn[0] == 0xE9 && callTarget(fn + 0x1A) == g_stand + 0x4B40 && standTicks() && g_way == kFirstBytes && standCall(g_origPlayerPedId);
        const int t = g_standTicks;
        const bool quiet = standCall(g_origPlayerPedId) && g_standTicks == t && standCall(fn, -1) && g_standTicks == t;
        MH_DisableHook(fn), MH_RemoveHook(fn);
        printf("     (%s)\n", why ? why : "none");
        expect(good && quiet && tickCallUndo() == 0, what);
    };
    standIni("[debug]\r\ntick_entry=1\r\n");
    old_("B82: [debug] tick_entry=1 has the tick on the first bytes, as before");
    expect(same(), "B82: and that hook taken out leaves the function as it was");
    standIni("");
    uint8_t file[0x59];
    int refused = 0;
    for (size_t i = 0; i < 0x59; i++) {  // one changed byte, the distances' included
        memcpy(file, kPedBytes, 0x59), file[i] ^= 1;
        Handler own = nullptr;
        const char* w = tickCallStart(fn, file, g_stand, kStandSize, &tickEntry, true, &own);
        if (!w) tickCallUndo();
        refused += w && !own && same() ? 1 : 0;
    }
    expect(refused == 0x59, "B82: a file that differs in any one byte is refused, and nothing is written");
    refused = 0;
    for (size_t i = 0x0E; i < 0x59; i++) {
        poke(i, static_cast<uint8_t>(kPedBytes[i] ^ 1));
        Handler own = nullptr;
        refused += tickCallStart(fn, kPedBytes, g_stand, kStandSize, &tickEntry, true, &own) && !own ? 1 : 0;
        tickCallUndo();
        poke(i, kPedBytes[i]);
    }
    expect(refused == 0x59 - 0x0E && same(), "B82: memory that differs from the file in any byte from +0E on is refused, the call's own included");
    {
        Handler own = nullptr;
        expect(tickCallStart(fn, nullptr, g_stand, kStandSize, &tickEntry, true, &own) && !own && same(), "B82: a file that can't be read is refused");
    }
    poke(0x1F, 0x49);  // the call moved by another mod, and a byte beside it changed too; then that byte alone
    ok = setCall(fn + 0x1A, g_stand + 0x4B40, other);
    why = start();
    ok = ok && why && strstr(why, "changed the call itself") && fn[0] == 0xE9 && callTarget(fn + 0x1A) == other;
    MH_DisableHook(fn), MH_RemoveHook(fn);
    ok = ok && setCall(fn + 0x1A, other, g_stand + 0x4B40);
    why = start();
    ok = ok && why && strstr(why, "around the call") && fn[0] == 0xE9 && fn[0x1F] == 0x49 && callTarget(fn + 0x1A) == g_stand + 0x4B40;
    MH_DisableHook(fn), MH_RemoveHook(fn);
    poke(0x1F, 0x48);
    expect(ok && tickCallUndo() == 0 && same(), "B82: the reason names the call when it was moved, and the function around it when only that changed");
    memcpy(file, kPedBytes, 0x59), file[0x58] = 0xB6;
    why = tickHook(fn, file, g_stand, kStandSize, true, &st);
    expect(why && st == MH_OK && fn[0] == 0xE9 && standTicks() && MH_DisableHook(fn) == MH_OK && MH_RemoveHook(fn) == MH_OK && same(),
           "B82: a changed shape has the tick on the first bytes instead");

    // B82: undo while the start is writing
    g_cutWritten = CreateEventW(nullptr, FALSE, FALSE, nullptr), g_cutGo = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_cutClosed = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    void* protect = reinterpret_cast<void*>(&VirtualProtect);
    ok = MH_CreateHook(protect, reinterpret_cast<void*>(&cutProtect), reinterpret_cast<void**>(&g_realProtect)) == MH_OK && MH_EnableHook(protect) == MH_OK;
    expect(ok, "B82: VirtualProtect can be held for the next checks");
    auto cut = [&](int at, bool unload, const char* what) {
        g_cutAt = at, g_cutStart = g_cutUndo = 0, g_cutLate = false, g_cutStarter = GetCurrentThreadId();
        int undone = -2;
        bool quiet = false;
        std::thread undo([&] {
            WaitForSingleObject(g_cutWritten, 5000);
            const int t = g_standTicks;
            const bool live = standCall(fn) && g_standTicks == t + 1;  // the call is in, and ticks
            undone = cutUndo(unload);
            quiet = live && standCall(fn) && g_standTicks == t + 1;    // the start is still held: no tick after the undo
            SetEvent(g_cutGo);
        });
        g_cutCall = fn + 0x1A;
        const char* w = start();
        undo.join();
        g_cutCall = nullptr;
        ResetEvent(g_cutGo), ResetEvent(g_cutClosed);
        MEMORY_BASIC_INFORMATION mb{};
        VirtualQuery(fn, &mb, sizeof(mb));
        const bool back = same(), shut = mb.Protect == PAGE_EXECUTE_READ, none = !standTicks(1) && standCall(fn);
        const int again = tickCallUndo();
        printf("     (undo %d%s, its VirtualProtects %d, start %s, call %s, page 0x%lX, %s%s)\n", undone, undone == -1 ? ": it FAULTED" : "", g_cutUndo,
               w ? w : "ok", back ? "back" : "NOT back", mb.Protect, quiet && none ? "no tick after" : "TICKS after", g_cutLate ? ", someone WAITED" : "");
        expect(undone == 3 && !g_cutUndo && !w && back && shut && quiet && none && !again && !g_cutLate, what);
        if (!back) setCall(fn + 0x1A, callTarget(fn + 0x1A), g_stand + 0x4B40);
        VirtualProtect(fn, 0x59, PAGE_EXECUTE_READ, &old);
    };
    cut(1, false, "B82: undo while the start is writing: the page is closed before the undo's write");
    cut(2, false, "B82: undo while the start is writing: the page is closed after the undo's write");
    cut(1, true, "B82: ViceHook unloaded while the start is writing: the unload doesn't wait, and the start takes the call out");
    MH_DisableHook(protect), MH_RemoveHook(protect);
    CloseHandle(g_cutWritten), CloseHandle(g_cutGo), CloseHandle(g_cutClosed);
    ok = !start() && standTicks() && tickCallUndo() == 1 && same();
    expect(ok, "B82: and after that it goes in and out as before");

    // in and out, many times, with threads in it all the while
    std::atomic<bool> stop{false}, bad{false};
    std::vector<std::thread> threads;
    g_callers = 0;
    const int l0 = g_locks - g_unlocks;  // before the threads: one of them may hold the lock
    for (int i = 0; i < 3; i++)
        threads.emplace_back([&] { while (!stop) { if (!standCall(fn)) bad = true; g_callers++; } });
    int turns = 0, ticked = 0;
    for (; turns < 3000; turns++) {
        if (start()) break;
        // the thread that is ticking may be off its core for a while, and no other one ticks until it is done
        const int t = g_standTicks;
        const ULONGLONG end = GetTickCount64() + 5000;
        while (g_standTicks == t && !bad && GetTickCount64() < end) YieldProcessor();
        ticked += g_standTicks > t;
        if (tickCallUndo() != 1) break;
    }
    int jumps = 0;  // the tests' own jump, put on and taken off while the same threads run through it
    fine = !start();
    for (; jumps < 100 && countJumpIn(fn, kPedBytes) && setFirst8(fn, kPedBytes); jumps++) {}
    fine = fine && tickCallUndo() == 1;
    stop = true;
    for (auto& t : threads) t.join();
    expect(fine && jumps == 100 && !bad && same(), "B82: the tests' counting jump goes on and off 100 times under three running threads");
    printf("     (%d turns, %d with a tick seen, %d calls)\n", turns, ticked, g_callers.load());
    expect(turns == 3000 && ticked == turns && !bad && same() && g_locks - g_unlocks == l0 && !g_badLock,
           "B82: 3000 times in and out with three threads calling: every call answered, the lock given back each time");

    standIni("[debug]\r\ntick_call_drill=1\r\n");
    why = start();
    n = countJumpOn(fn);
    expect(!why && n && standTicks() && *n == 3 && tickCallUndo() == 1 && setFirst8(fn, kPedBytes) && same(), "B82: [debug] tick_call_drill=1 puts a counting jump on before our tick");
    DeleteFileW(hookIniPath().c_str());
    RemoveDirectoryW(g_dir.c_str());
    g_dir = dir, g_frameCount = frame, g_stoodDown = stood, g_acCheckedAt = ac;
}
// B107: the tick from the lock call inside IS_THREAD_EXIT_REQUESTED too, on the same stand-in: the elected script's thread
// asks that in every frame, and calls PLAYER_PED_ID in three frames of four. Whole ticks run, with no plugin loaded.
constexpr size_t kStandExit = 0x4460600;
constexpr uint8_t kExitBytes[0x4D] = {
    0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x2C, 0x48, 0x8D, 0x3D, 0xCA, 0x3E, 0x67, 0x06, 0x48,
    0x89, 0xF9, 0xE8, 0x22, 0x45, 0xBA, 0xFB, 0xE8, 0x2D, 0x18, 0xB0, 0x00, 0x48, 0x8B, 0x4E, 0x08, 0x0F, 0xB6, 0xC0, 0x48, 0x89, 0x01, 0x48,
    0x89, 0xF9, 0x48, 0x83, 0xC4, 0x28, 0x5F, 0x5E, 0xE9, 0x75, 0xD4, 0x93, 0x00, 0x48, 0x8B, 0x06, 0x48, 0xB9, 0xEA, 0x09, 0xB1, 0x61, 0x41,
    0x04, 0xF8, 0x1C, 0x48, 0x89, 0x08, 0xEB, 0xC2};
bool g_exitSaid;  // what the game says: this script was asked to end
int64_t g_exitFrame, g_exitThread;
bool standExitBody() { return g_exitSaid; }
bool exitCall(void* fn, int argc = 0) {  // one call, and whether its answer is the handler's
    uint64_t args[4]{}, ret[4]{0xEE};
    NativeContext c{args, ret, argc, 1};
    reinterpret_cast<Handler>(fn)(&c);
    return ret[0] == static_cast<uint64_t>(g_exitSaid) && args[0] == (argc < 0 ? kThreadExitAsked : 0);
}
void exitTickTests() {
    uint8_t *fn = g_stand + kStandExit, *ped = g_stand + kStandFn;
    for (size_t at : {kStandExit, size_t(0x4F61E50)}) VirtualAlloc(g_stand + (at & ~size_t(0xFFF)), 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    farJump(g_stand + 0x4F61E50, reinterpret_cast<const void*>(&standExitBody));
    memcpy(fn, kExitBytes, sizeof(kExitBytes));
    DWORD old;
    VirtualProtect(fn, sizeof(kExitBytes), PAGE_EXECUTE_READ, &old);
    const std::wstring dir = g_dir;
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_dir = std::wstring(temp) + L"vh-b107-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(g_dir.c_str(), nullptr);
    const Handler frame = g_frameCount, thread = g_thisThread;
    const int64_t chosen = g_chosen, seen = g_chosenSeen, last = g_lastFrame;
    const bool stood = g_stoodDown, ticked = g_everTicked, loaded = g_loadedOnce;
    const ULONGLONG ac = g_acCheckedAt;
    void* const fiber = g_tickFiber;
    g_frameCount = [](NativeContext* c) { c->ret[0] = static_cast<uint64_t>(g_exitFrame); };
    g_thisThread = [](NativeContext* c) { c->ret[0] = static_cast<uint64_t>(g_exitThread); };
    g_exitFrame = 1000, g_exitThread = g_chosen = 7, g_chosenSeen = 1000, g_stoodDown = g_loadedOnce = false;
    auto same = [&] { return memcmp(fn, kExitBytes, sizeof(kExitBytes)) == 0; };
    auto ini = [&](const char* text) { standIni(text), iniSwitchesReload(); };
    bool right = true;
    // N frames of a script that asks the exit check first and calls PLAYER_PED_ID in all but every fourth; how many got no tick
    auto frames = [&](int n) {
        int missed = 0;
        for (int i = 0; i < n; i++) {
            g_exitFrame++, g_acCheckedAt = GetTickCount64();
            right = exitCall(fn) && right;
            if (i % 4 != 3) right = standCall(ped) && right;
            right = exitCall(fn) && right;
            missed += g_lastFrame != g_exitFrame;
        }
        return missed;
    };
    ini("");
    MH_STATUS st = MH_OK;
    std::thread([&] {
        bool ok = !tickHook(ped, kPedBytes, g_stand, kStandSize, true, &st) && frames(40) == 10;
        expect(ok && right, "B107: a script that skips PLAYER_PED_ID in one frame of four misses those ticks without the second source");
        ok = !exitTickHook(fn, kExitBytes, g_stand, kStandSize, true);
        int diff = 0, outside = 0;
        for (size_t i = 0; i < sizeof(kExitBytes); i++) if (fn[i] != kExitBytes[i]) diff++, outside += i < 0x1A || i > 0x1D;
        expect(ok && diff && !outside, "B107: it goes in on the lock call inside IS_THREAD_EXIT_REQUESTED; only that call's 4 bytes differ");
        for (int& n : g_tickFrom) n = 0;
        g_ticks = g_pedFrames = 0, g_reportStart = GetTickCount64(), g_reportFrame = g_exitFrame, g_reports = 0;
        const int64_t before = g_exitFrame;
        ok = frames(40) == 0 && g_ticks == 40 && g_tickFrom[kExitCheck] == 40 && g_pedFrames == 30;
        expect(ok && right && g_exitFrame == before + 40, "B107: with it every frame gets one tick, and PLAYER_PED_ID coming by after it is still counted");
        ini("[plugins]\r\nevery_frame=0\r\n");
        ok = frames(40) == 10;
        std::vector<std::pair<uint64_t, std::string>> said;
        logHistory(0, &said);
        bool line = false;
        for (auto& l : said) line |= l.second.find("[plugins] every_frame=0") != std::string::npos;
        g_reportStart -= 10000, frames(1);
        said.clear(), logHistory(0, &said);
        bool counts = false;
        for (auto& l : said) counts |= l.second.find("in 81 frames 31 from the lock call, 0 from the first bytes, 0 from GET_GAME_TIMER; PLAYER_PED_ID came by in 61; 40 ticks from IS_THREAD_EXIT_REQUESTED, 10 frames missed") != std::string::npos;
        expect(ok && right && line, "B107: [plugins] every_frame=0 has the old ticks back while the game runs, and the log says so");
        expect(counts, "B107: the script ticks line counts these ticks and the frames missed");
        ini("");
        expect(frames(40) == 0 && right, "B107: and with the line gone every frame ticks again");
        // frames that take too long: 30 ms each, and PLAYER_PED_ID in only one of four
        auto slow = [&] {
            int missed = 0;
            for (int i = 0; i < 40; i++) {
                g_exitFrame++, g_acCheckedAt = GetTickCount64();
                right = exitCall(fn) && right;
                Sleep(30);
                if (i % 4 == 0) right = standCall(ped) && right;
                right = exitCall(fn) && right;
                missed += g_lastFrame != g_exitFrame;
            }
            return missed;
        };
        const int most = g_ticks;
        ok = slow() == 0;
        const int with = g_ticks - most;
        ini("[plugins]\r\nevery_frame=0\r\n");
        ok = ok && slow() == 30;
        ini("");
        expect(ok && right && with == 40 && g_chosen == 7, "B107: slow frames with PLAYER_PED_ID in one of four: each gets one tick, and 30 of 40 get none with every_frame=0");

        // [debug] tick_miss_drill=1: 100 frames that call PLAYER_PED_ID twice and tick from GET_GAME_TIMER too, one in five has to go without
        auto drilled = [&](const char* text) {
            ini(text);
            int missed = 0;
            for (int i = 0; i < 100; i++) {
                g_exitFrame++, g_acCheckedAt = GetTickCount64();
                right = standCall(ped) && right;
                uint64_t a[4]{}, r[4]{};
                NativeContext c{a, r, 0, 1};
                tickFrom(&c, kGameTimer, _AddressOfReturnAddress());
                right = exitCall(fn) && standCall(ped) && right;
                missed += g_lastFrame != g_exitFrame;
            }
            return missed;
        };
        auto drillSaid = [&] {
            said.clear(), logHistory(0, &said);
            int n = 0;
            for (auto& l : said) n += l.second.find("TEST DRILL ON (ViceHook.ini [debug] tick_miss_drill=1)") != std::string::npos;
            return n;
        };
        ok = drilled("") == 0 && drilled("[debug]\r\ntick_miss_drill=0\r\n") == 0 && drillSaid() == 0;
        expect(ok && right, "B107: with tick_miss_drill out or 0 no frame is missed and the log has no word of it");
        ok = drilled("[debug]\r\ntick_miss_drill=1\r\n[plugins]\r\nevery_frame=0\r\n") == 20 && drillSaid() == 1;
        expect(ok && right, "B107: tick_miss_drill=1 with every_frame=0 leaves exactly 20 frames of 100 without a tick, and warns in the log");
        g_ticks = g_pedFrames = 0, g_reportStart = GetTickCount64(), g_reportFrame = g_exitFrame, g_reports = 0;
        for (int& n : g_tickFrom) n = 0;
        ok = drilled("[debug]\r\ntick_miss_drill=1\r\n") == 0 && drillSaid() == 2 && g_tickFrom[kExitCheck] == 20 && g_tickFrom[kLockCall] == 80 && g_pedFrames == 80;
        expect(ok && right, "B107: tick_miss_drill=1 alone: IS_THREAD_EXIT_REQUESTED fills those 20, one tick each");
        expect(drilled("") == 0 && drillSaid() == 2 && right, "B107: and with the line gone nothing is missed again");

        // who doesn't tick
        g_exitFrame++, g_exitThread = 8;
        ok = exitCall(fn) && g_lastFrame != g_exitFrame && g_chosen == 7;
        g_exitThread = 7, g_exitSaid = true;
        ok = ok && exitCall(fn) && g_lastFrame != g_exitFrame;
        g_exitSaid = false;
        ok = ok && exitCall(fn, -1) && exitCall(reinterpret_cast<void*>(g_exitAsked)) && g_lastFrame != g_exitFrame;
        expect(ok && exitCall(fn) && g_lastFrame == g_exitFrame, "B107: no tick from another script's thread, from a script that was asked to end, for a negative argc or from the game's own code asked by us");
        g_chosen = -1, g_electStart = -1, g_seen.clear();
        ok = true;
        for (int i = 0; i < 200; i++) g_exitFrame++, ok = exitCall(fn) && ok;
        expect(ok && g_chosen == -1 && g_seen.empty(), "B107: the exit check takes no part in the election");
        g_chosen = 7, g_chosenSeen = g_exitFrame;
        for (int i = 0; i < 200; i++) g_exitFrame++, exitCall(fn);
        g_exitThread = 8, g_exitFrame++;
        ok = standCall(ped) && g_chosen == 7;
        g_exitThread = 7;
        expect(ok, "B107: the elected script stays elected while it only comes by there");
        g_exitFrame++, g_reload = true;
        ok = exitCall(fn) && g_lastFrame != g_exitFrame && g_reload && standCall(ped) && g_lastFrame == g_exitFrame;
        g_reload = false;
        expect(ok, "B107: while a reload waits, the tick is PLAYER_PED_ID's");
        ConvertFiberToThread();
    }).join();
    DWORD64 base = 0, at = reinterpret_cast<DWORD64>(callTarget(fn + 0x19));
    const auto* a = RtlLookupFunctionEntry(at + 0x16, &base, nullptr);
    const auto* b = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(g_exitAsked) + 0x20, &base, nullptr);
    expect(a && b && a != b && base == at, "B107: Windows knows how to unwind this stub and copy too");
    expect(tickCallUndo(kTickExit) == 1 && same() && tickCallUndo(kTickExit) == 0 && callTarget(ped + 0x1A) != g_stand + 0x4B40 && tickCallUndo() == 1,
           "B107: each of the two comes out by itself, and every byte is back");
    int refused = 0;
    uint8_t file[sizeof(kExitBytes)];
    for (size_t i = 0; i < sizeof(file); i++) {
        memcpy(file, kExitBytes, sizeof(file)), file[i] ^= 1;
        const Handler was = g_exitAsked;
        refused += exitTickHook(fn, file, g_stand, kStandSize, true) && g_exitAsked == was && same() ? 1 : 0;
        tickCallUndo(kTickExit);
    }
    expect(refused == sizeof(file), "B107: a file that differs in any one byte is refused, and nothing is written");
    // [plugins] every_frame=0 at the start, and a stand-down between the two hooks: the game's code stays the game's
    {
        const Handler was = g_exitAsked;
        ini("[plugins]\r\nevery_frame=0\r\n");
        const char* off = exitTickHook(fn, kExitBytes, g_stand, kStandSize, true);
        expect(off && strstr(off, "every_frame=0") && same() && g_exitAsked == was && !tickCallUndo(kTickExit),
               "B107: with every_frame=0 at the start nothing is changed in the game, and the reason says so");
        ini("");
        g_stoodDown = true;
        const char* stoodDownNow = exitTickHook(fn, kExitBytes, g_stand, kStandSize, true);
        g_stoodDown = false;
        expect(stoodDownNow && same() && !tickCallUndo(kTickExit), "B107: after a stand-down it doesn't stay in");
    }
    // a plugin that expects the game's bytes there, our call among them
    {
        bool ok = !exitTickHook(fn, kExitBytes, g_stand, kStandSize, true) && !same();
        for (size_t from = 0; from < sizeof(kExitBytes); from++)
            for (size_t n = 1; n <= 64 && from + n <= sizeof(kExitBytes); n++) ok = hookBytesSame(fn + from, kExitBytes + from, n) && ok;
        expect(ok, "B107: a plugin's expected bytes fit with the tick in, wherever they start and end");
        ok = true;
        for (size_t i = 0; i < 64; i++) {
            memcpy(file, kExitBytes, sizeof(file)), file[i] ^= 1;
            ok = !hookBytesSame(fn, file, 64) && ok;
        }
        expect(ok && tickCallUndo(kTickExit) == 1 && hookBytesSame(fn, kExitBytes, 64), "B107: and any other byte doesn't");
    }
    // an anti-cheat found in this tick, and ViceHook unloaded: both calls come out
    {
        bool ok = !tickHook(ped, kPedBytes, g_stand, kStandSize, true, &st) && !exitTickHook(fn, kExitBytes, g_stand, kStandSize, true);
        standDown(L"(the selftest's)");
        ok = ok && g_stoodDown && same() && memcmp(ped, kPedBytes, sizeof(kPedBytes)) == 0;
        g_stoodDown = false;
        ok = ok && !tickHook(ped, kPedBytes, g_stand, kStandSize, true, &st) && !exitTickHook(fn, kExitBytes, g_stand, kStandSize, true);
        DllMain(nullptr, DLL_PROCESS_DETACH, nullptr);
        expect(ok && same() && memcmp(ped, kPedBytes, sizeof(kPedBytes)) == 0, "B107: standing down and unloading take both out");
    }
    DeleteFileW(hookIniPath().c_str());
    RemoveDirectoryW(g_dir.c_str());
    g_dir = dir, iniSwitchesReload();
    g_frameCount = frame, g_thisThread = thread, g_chosen = chosen, g_chosenSeen = seen, g_lastFrame = last, g_loadedOnce = loaded;
    g_stoodDown = stood, g_everTicked = ticked, g_acCheckedAt = ac, g_tickFiber = fiber, g_electStart = -1, g_seen.clear();
    g_reportStart = 0, g_reports = g_ticks = g_pedFrames = 0, g_reportFrame = 0, g_pedSeen = -1, g_way = kLockCall;
    for (int& n : g_tickFrom) n = 0;
}
// B32: a tag stays while its entity is there. The tick asks the game about each tag once a second, and that call needs a
// script current: without one it is refused, answers 0, and every tag goes. Whole ticks run here, on a thread of their
// own (runScripts makes its thread a fiber), with no plugin loaded and one made-up native.
void entityOwnerTickTests() {
    static bool s_there;
    static int s_asked;
    constexpr uint64_t kExists = 0xD1F0E9882BD42914ull;  // DOES_ENTITY_EXIST
    const auto natives = g_natives;
    g_natives[kExists] = reinterpret_cast<void*>(+[](NativeContext* c) { s_asked++, c->ret[0] = s_there; });
    const Handler frame = g_frameCount, thread = g_thisThread;
    const int64_t chosen = g_chosen, seen = g_chosenSeen, last = g_lastFrame;
    const bool stood = g_stoodDown, ticked = g_everTicked;
    const ULONGLONG ac = g_acCheckedAt;
    void* const fiber = g_tickFiber;
    static int64_t s_frame;
    s_frame = 100;
    g_frameCount = [](NativeContext* c) { c->ret[0] = static_cast<uint64_t>(s_frame); };
    g_thisThread = [](NativeContext* c) { c->ret[0] = 7; };
    g_chosen = 7, g_chosenSeen = 100, g_stoodDown = false;
    auto tick = [&] { g_acCheckedAt = GetTickCount64(), s_frame++, s_asked = 0, onTick(); };
    auto owner = [&] {
        OnScriptThread on;
        char out[32] = "";
        asScriptOf(nullptr, [](void* p) { entityOwnerGet(Entity{0x123, 0x456}, static_cast<char*>(p), 32); }, out);
        return std::string(out);
    };
    bool set = false, ran = false, kept = false, gone = false;
    std::thread([&] {
        s_there = true;
        {
            OnScriptThread on;
            asScriptOf(nullptr, [](void* p) { *static_cast<bool*>(p) = entityOwnerSet(Entity{0x123, 0x456}, "selftest"); }, &set);
        }
        Sleep(1100);  // the tags are looked at once a second
        tick();
        ran = g_lastFrame == s_frame && s_asked == 1;
        kept = owner() == "selftest";
        s_there = false;
        Sleep(1100);
        tick();
        s_there = true;  // so only the tick can have dropped it, not the read
        gone = owner().empty();
        ConvertFiberToThread();
    }).join();
    expect(set && ran && kept, "B32: a tag is still there after the tick's look, which reaches the game");
    expect(gone, "B32: the entity gone, the tick drops its tag");
    g_natives = natives;
    g_frameCount = frame, g_thisThread = thread, g_chosen = chosen, g_chosenSeen = seen, g_lastFrame = last;
    g_stoodDown = stood, g_everTicked = ticked, g_acCheckedAt = ac, g_tickFiber = fiber;
}
}  // namespace

// What loadPlugins says a plugin that fails with Windows error 127 needs: hookImports on SpawnLab.asi, built beside
// this exe, against the ViceHook.dll built with it, mapped as an image resource (nothing in either runs). It imports
// some functions from it, and none is missing; against kernel32.dll every one is, each named. ViceMenu.asi delay-loads
// ViceHook.dll, so nothing in its import table can fail its load.
void importTests() {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe, wcsrchr(exe, L'\\') + 1);
    HMODULE vh = LoadLibraryExW((dir + L"ViceHook.dll").c_str(), nullptr,
                                LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!vh) {
        printf("skip plugin imports: no ViceHook.dll beside this exe\n");
        return;
    }
    auto host = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(vh) & ~uintptr_t(3));
    auto other = reinterpret_cast<uint8_t*>(GetModuleHandleW(L"kernel32.dll"));
    char none[64];
    expect(hookImports((dir + L"ViceMenu.asi").c_str(), host, none, sizeof(none)) == 0,
           "ViceMenu.asi delay-loads ViceHook.dll: its import table names nothing from it");
    int total = 0;
    for (const wchar_t* asi : {L"SpawnLab.asi"}) {
        char missing[4096], all[4096], what[160];
        int n = hookImports((dir + asi).c_str(), host, missing, sizeof(missing));
        int again = hookImports((dir + asi).c_str(), other, all, sizeof(all));
        int named = *all ? 1 + static_cast<int>(std::count(all, all + strlen(all), ',')) : 0;
        snprintf(what, sizeof(what), "%ls imports %d functions from ViceHook.dll, missing: %s; against kernel32.dll: %d",
                 asi, n, *missing ? missing : "none", named);
        expect(n >= 0 && !*missing && again == n && named == n, what);
        total += n;
    }
    expect(total > 0, "SpawnLab.asi imports from ViceHook.dll");
    FreeLibrary(vh);
}

// Two ViceHooks in one process: copies of the ViceHook.dll built beside this exe, loaded for real. A renamed copy loads
// first, before any ViceHook.dll, so only its name keeps it off. The first ViceHook.dll then runs (its start thread
// waits for a game that never comes), and one from another folder stays off and says so in the first one's log, with
// the plugin beside it that doesn't load. Each off copy has a log of its own. This exe, standing in for a running copy,
// warns about each copy once. It runs last: the copies stay loaded until the process ends.
void twoCopiesTests() {
    const auto npos = std::wstring::npos;
    g_self = GetModuleHandleW(nullptr);  // this exe exports ViceHook's functions as well
    expect(warnOtherHooks() == 0, "no other ViceHook in this process");
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    // VISE's own ViceHook.dll beside a running copy: named once, with no advice about the file. Its stand-in stays loaded.
    const std::wstring vises = std::wstring(exe).substr(0, std::wstring(exe).rfind(L'\\')) + L"\\oldhostvh_vise.dll";
    const bool stand = LoadLibraryW(vises.c_str()) != nullptr;
    const int seen = warnOtherHooks();
    std::string said;
    {
        std::lock_guard<std::mutex> lock(g_logLock);
        for (auto& l : g_logHistory)
            if (l.second.find("oldhostvh_vise.dll") != std::string::npos) said += l.second + "\n";
    }
    expect(stand && seen == 1 && warnOtherHooks() == 0 && said.rfind("VISE's ViceHook.dll (", 0) == 0 &&
               said.find("keeps running") != std::string::npos && said.find("remove") == std::string::npos,
           "VISE's ViceHook.dll loaded second: one log line, with no advice about the file");
    std::wstring built = std::wstring(exe).substr(0, std::wstring(exe).rfind(L'\\')) + L"\\ViceHook.dll";
    std::wstring dir = scratch(L"vh-twocopies");
    const std::wstring dlls[] = {dir + L"\\ViceHook.dll", dir + L"\\ViceHook - Copy.dll", dir + L"\\bin\\ViceHook.dll"};
    const std::wstring logs[] = {dir + L"\\ViceHook.log", dir + L"\\ViceHook - Copy.log",
                                 dir + L"\\bin\\ViceHook.dll.log"};  // an off copy's log is never a ViceHook.log
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW((dir + L"\\bin").c_str(), nullptr);
    if (FILE* f = _wfopen((dir + L"\\bin\\Other.asi").c_str(), L"wb")) fclose(f);  // only its name is read
    for (int i = 0; i < 3; i++) {
        DeleteFileW(logs[i].c_str());  // so an earlier run's log can't pass for this one's
        if (!CopyFileW(built.c_str(), dlls[i].c_str(), FALSE)) {
            printf("skip two ViceHooks in one process: %ls not copied (error %lu)\n", built.c_str(), GetLastError());
            return;
        }
    }
    HMODULE h[3];
    for (int i : {1, 0, 2}) h[i] = LoadLibraryW(dlls[i].c_str());  // the renamed copy first
    auto text = [](const std::wstring& path) {  // the log is UTF-8, as %TEMP% may hold any character
        std::string s;
        if (FILE* f = _wfsopen(path.c_str(), L"r", _SH_DENYNO)) {
            char b[1024];
            while (fgets(b, sizeof(b), f)) s += b;
            fclose(f);
        }
        std::wstring w(s.size(), L'\0');
        w.resize(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(),
                                     static_cast<int>(w.size())));
        return w;
    };
    std::wstring running;
    // The second ViceHook.dll's thread adds two lines to the first one's log, the plugins beside it last. The renamed
    // copy's thread may have looked before the first one loaded, so its line is not expected.
    const std::wstring lost = L"ViceHook does not load the plugins beside it (Other.asi): move them to " + dir + L"\n";
    for (int tries = 0; tries < 60; tries++) {
        running = text(logs[0]);
        if (running.find(lost) != npos && text(logs[2]).find(lost) != npos && text(logs[1]).find(L"stays off: ") != npos)
            break;  // each log has its own writer thread
        Sleep(50);
    }
    char build[64] = "";
    if (auto get = h[0] ? reinterpret_cast<int (*)(char*, int)>(GetProcAddress(h[0], "getHookBuild")) : nullptr)
        get(build, sizeof(build));
    std::string head = build;  // "0.9.1 dev 1a2b3c4", and the log's "ViceHook 0.9.1 (dev 1a2b3c4) in <folder>"
    head.insert(head.find(' ') + 1, "(");
    std::wstring firstLine = L"ViceHook " + std::wstring(head.begin(), head.end()) + L") in " + dir + L"\n";
    expect(h[0] && h[1] && h[2] && running.find(firstLine) == 15 && running.find(L"this copy (") == npos,
           "two ViceHooks: the first ViceHook.dll runs, and its log's first line names its build");
    const std::wstring off = L"stays off: plugins use only the first ViceHook loaded as ViceHook.dll (";
    expect(text(logs[1]).find(off + L"none loaded yet)") != npos,
           "two ViceHooks: a renamed copy that loads before any ViceHook.dll stays off, with its own log");
    expect(text(logs[2]).find(off + dlls[0] + L")") != npos,
           "two ViceHooks: a ViceHook.dll from another folder stays off, with its own log");
    expect(running.find(L"bin\\ViceHook.dll, ") != npos,
           "two ViceHooks: the second ViceHook.dll says so in the first one's log");
    expect(running.find(lost) != npos && text(logs[2]).find(lost) != npos,
           "two ViceHooks: both logs name the plugin beside the second one, which doesn't load, and where it goes");
    expect(warnOtherHooks() == 3 && warnOtherHooks() == 0, "two ViceHooks: the scan finds the other three, once each");
}

// The event bus (events.cpp): what eventEmit takes, delivery on eventsTick in order, "*", unsubscribing, a faulting
// handler dropped, a plugin's subscriptions dropped on reload, the queue's limit. No game: eventsTick(false).
std::vector<std::string> g_got;
void onEvent(const char* name, const char* json, void* ctx) {
    g_got.push_back(std::string(static_cast<const char*>(ctx)) + " " + name + " " + json);
}
void onEventFault(const char*, const char*, void*) { *static_cast<volatile int*>(nullptr) = 1; }
void eventTests() {
    HMODULE a = reinterpret_cast<HMODULE>(0x1000), b = reinterpret_cast<HMODULE>(0x2000);
    expect(eventEmit("nobody", "{}") == TRUE, "events: an emit with nobody listening is fine (and kept nowhere)");
    const int one = eventSubscribe(a, "ping", onEvent, const_cast<char*>("a"));
    const int all = eventSubscribe(b, "*", onEvent, const_cast<char*>("b"));
    expect(one > 0 && all > one, "events: subscribe gives ids over 0");
    expect(!eventSubscribe(a, "bad name", onEvent, nullptr) && !eventSubscribe(a, "", onEvent, nullptr) &&
               !eventSubscribe(a, "ok", nullptr, nullptr) && !eventSubscribe(a, std::string(129, 'x').c_str(), onEvent, nullptr),
           "events: a name with a space, an empty or 129-byte name, a null handler are refused");
    expect(eventSubscribe(a, std::string(128, 'x').c_str(), onEvent, nullptr) > 0, "events: a 128-byte name is taken");
    expect(!eventEmit("bad name", "{}") && !eventEmit("ok", "\xFF\xFE") && !eventEmit("ok", std::string(32 * 1024 + 1, ' ').c_str()),
           "events: a bad name, text that isn't UTF-8, a payload over 32 KiB are refused");
    expect(eventEmit("ping", "{\"n\":1}") && eventEmit("pong", nullptr) && eventEmit("ping", std::string(32 * 1024, ' ').c_str()),
           "events: emits queued (a 32 KiB payload is taken)");
    expect(g_got.empty(), "events: nothing is delivered before the tick");
    eventsTick(false);
    expect(g_got.size() == 5 && g_got[0] == "a ping {\"n\":1}" && g_got[1] == "b ping {\"n\":1}" && g_got[2] == "b pong null" &&
               g_got[3].rfind("a ping  ", 0) == 0 && g_got[3].size() == 7 + 32 * 1024,
           "events: delivered at the tick, in order, to the name's and to \"*\" subscribers; null is \"null\"");
    g_got.clear();
    // The mission check searches the heaps: only a subscriber naming a mission event starts it, never "*" alone
    expect(!eventsWantMission(), "events: \"*\" and other names don't start the mission check");
    const int mission = eventSubscribe(a, "mission_ended", onEvent, nullptr);
    expect(eventsWantMission(), "events: a mission_ended subscriber starts the mission check");
    expect(eventUnsubscribe(mission) && !eventsWantMission(), "events: unsubscribed, the mission check stops");
    expect(eventUnsubscribe(one) && !eventUnsubscribe(one), "events: unsubscribe once");
    const int bad = eventSubscribe(a, "ping", onEventFault, nullptr);
    eventEmit("ping", "1"), eventEmit("ping", "2");
    eventsTick(false);
    expect(g_got.size() == 2 && g_got[1] == "b ping 2" && !eventUnsubscribe(bad),
           "events: a handler that faults is unsubscribed, the others go on");
    g_got.clear();
    eventsDrop(b);
    eventEmit("ping", "3");
    eventsTick(false);
    expect(g_got.empty(), "events: a plugin's subscriptions go when it is unloaded");
    eventSubscribe(b, "*", onEvent, const_cast<char*>("b"));
    int taken = 0;
    for (int i = 0; i < 1100; i++) taken += eventEmit("flood", "{}");
    eventsTick(false);
    expect(taken == 1024 && g_got.size() == 1024, "events: at most 1024 wait for one tick, the rest are refused");
    eventsDrop(a), eventsDrop(b);
    g_got.clear();
}

// memRead and memWrite on good and bad memory: nothing crashes, bad ones say FALSE.
// The control pipe: off, nothing listens; on, a client sends console lines and gets one JSON line back for each.
std::string pipeAsk(const wchar_t* name, const std::string& lines, int replies) {
    HANDLE h = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 100 && h == INVALID_HANDLE_VALUE; i++) {
        h = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) Sleep(20);
    }
    if (h == INVALID_HANDLE_VALUE) return "no pipe";
    DWORD n;
    WriteFile(h, lines.data(), static_cast<DWORD>(lines.size()), &n, nullptr);
    std::string got;
    char b[4096];
    while (std::count(got.begin(), got.end(), '\n') < replies && ReadFile(h, b, sizeof(b), &n, nullptr) && n) got.append(b, n);
    CloseHandle(h);
    return got;
}
void pipeTests() {
    const std::wstring pipeName = L"\\\\.\\pipe\\ViceHook-selftest-" + std::to_wstring(GetCurrentProcessId());
    const wchar_t* name = pipeName.c_str();
    expect(pipeAsk(name, "help\n", 1) == "no pipe", "pipe: nothing listens while it is off");
    pipeStart(name);
    std::string got;
    std::thread client([&] { got = pipeAsk(name, "find PLAYER_PED_ID\nfind NO_SUCH_NATIVE_X\nnosuchcommand 1\n", 3); });
    for (int i = 0; i < 300 && got.empty(); i++) pipeRun(), Sleep(10);
    client.join();
    printf("  %s", got.c_str());
    const size_t a = got.find('\n'), b = got.find('\n', a + 1);
    const std::string first = got.substr(0, a), third = b == std::string::npos ? "" : got.substr(b + 1);
    expect(first.rfind("{\"ok\":true,\"lines\":[", 0) == 0 && first.find("PLAYER_PED_ID") != std::string::npos,
           "pipe: a console line in, its output as one JSON line out");
    expect(third.rfind("{\"ok\":false", 0) == 0, "pipe: an unknown command answers ok false");
    // pad and key answer with no tick at all, as when the pause menu holds the scripts
    got = pipeAsk(name, "key F7 300\npad A 300\nkey NOSUCHKEY\n", 3);
    const bool held = keyPressedNow(VK_F7) && (padPressedNow() & XINPUT_GAMEPAD_A);
    printf("  %s", got.c_str());
    expect(held && got.find("{\"ok\":true,\"lines\":[\"key: pressed for 300 ms\"]}\n{\"ok\":true,\"lines\":[\"pad: pressed for 300 ms\"]}\n{\"ok\":false") == 0,
           "pipe: pad and key are answered and pressed with no script tick (the pause menu)");
    // An oversized line is discarded through its newline, its tail never run as a command, and the next line on the same
    // connection still runs. More than one length: the pipe is read 4096 bytes at a time, and where a read ends matters.
    keyPressedPoll(VK_F8);
    bool tooLong = true;
    for (size_t len : {4097u, 8192u, 8193u, 12288u, 16384u, 40000u}) {
        got = pipeAsk(name, std::string(len, 'a') + "key F8 300\nkey F7 50\n", 2);
        const bool good = got == "{\"ok\":false,\"lines\":[\"a line is at most 4096 bytes\"]}\n{\"ok\":true,\"lines\":[\"key: pressed for 50 ms\"]}\n";
        if (!good) printf("  %zu bytes: %s", len, got.c_str());
        tooLong = tooLong && good;
    }
    expect(tooLong && !keyPressedPoll(VK_F8), "pipe: an oversized line is rejected without executing its tail, and the following line still runs");
    // A program that sends its lines and closes without reading: the first line waits for a script until the program is
    // gone, so its answer can't be written, and the lines behind it still run.
    keyPressedPoll(VK_F8);
    got = pipeAsk(name, "find PLAYER_PED_ID\nfind PLAYER_PED_ID\nkey F8 300\n", 0);
    bool behind = false;
    for (int i = 0; i < 300 && !behind; i++) Sleep(10), pipeRun(), behind = keyPressedPoll(VK_F8);
    expect(got.empty() && behind, "pipe: every line of a program that closes without reading the answers still runs");
    // a line for the scripts while none runs (the pause menu) is answered unrun after 10 s, and the pipe still takes pad
    const ULONGLONG t0 = GetTickCount64();
    got = pipeAsk(name, "find PLAYER_PED_ID\npad B 100\n", 2);
    const ULONGLONG took = GetTickCount64() - t0;
    printf("  %s  (%llu ms)\n", got.c_str(), took);
    expect(got.find("{\"ok\":false,\"lines\":[\"not run: no script ran it within 10 s") == 0 &&
               got.find("\n{\"ok\":true,\"lines\":[\"pad: pressed for 100 ms\"]}") != std::string::npos && took >= 9500 && took < 15000,
           "pipe: a line no script takes (the pause menu) is answered unrun after 10 s, and pad still gets through");
    pipeRun();  // nothing left queued from it
    // two games on one PC, each with its own name
    const std::wstring was = g_dir;
    g_dir = scratch(L"vh-pipename");
    CreateDirectoryW(g_dir.c_str(), nullptr);
    auto named = [](const std::string& text) {
        if (FILE* f = _wfopen(hookIniPath().c_str(), L"wb")) fwrite(text.data(), 1, text.size(), f), fclose(f);
        return pipeNameSetting(hookIniPath());
    };
    const std::wstring standard = L"\\\\.\\pipe\\ViceHook";
    expect(named("") == standard && named("[pipe]\r\non = 1\r\n") == standard, "pipe: named ViceHook when the ini gives no name");
    expect(named("[pipe]\r\non = 1\r\nname = game-2_b.x\r\n") == L"\\\\.\\pipe\\game-2_b.x", "pipe: [pipe] name names it");
    expect(named("[pipe]\r\nname = a b\r\n") == standard && named("[pipe]\r\nname = ..\\x\r\n") == standard &&
               named("[pipe]\r\nname =\r\n") == standard && named("[pipe]\r\nname = ..\r\n") == standard &&
               named("[pipe]\r\nname = " + std::string(65, 'a') + "\r\n") == standard &&
               named("[pipe]\r\nname = " + std::string(64, 'a') + "\r\n") == L"\\\\.\\pipe\\" + std::wstring(64, L'a'),
           "pipe: a name with a space or a backslash, an empty one, only dots or one over 64 characters is not used");
    auto logged = [](const std::string& what) {
        std::vector<std::pair<uint64_t, std::string>> lines;
        logHistory(0, &lines);
        return std::any_of(lines.begin(), lines.end(), [&](auto& l) { return l.second.find(what) != std::string::npos; });
    };
    std::string wide = "\xFF\xFE";  // UTF-16, the ini kind with every character
    for (wchar_t c : std::wstring(L"[pipe]\r\nname = game\x2013" L"2\r\n")) wide += static_cast<char>(c & 0xFF), wide += static_cast<char>(c >> 8);
    expect(named(wide) == standard && logged("[pipe] name = game\xE2\x80\x93" "2 is not a pipe name"),
           "pipe: a name with a dash that isn't - is refused, and the log's line shows it");
    // a name another program has, with room for more on it: said in the log, and that program's pipe is not joined
    const std::wstring second = pipeName + L"-2";
    const HANDLE other = CreateNamedPipeW(second.c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE, 4, 4096, 4096, 0, nullptr);
    pipeStart(second);
    const std::string taken = std::string(second.begin(), second.end()) + " could not be made (5): another program has that name";
    for (int i = 0; i < 100 && !logged(taken); i++) Sleep(20);
    got = pipeAsk(name, "key F7 1\n", 1);
    expect(other != INVALID_HANDLE_VALUE && logged(taken) && got.rfind("{\"ok\":true", 0) == 0,
           "pipe: a name another program has is said in the log, and the first pipe still answers");
    CloseHandle(other);
    pipeStart(second);  // free now: two pipes, each with its own name
    expect(pipeAsk(second.c_str(), "key F7 1\n", 1).rfind("{\"ok\":true", 0) == 0 && pipeAsk(name, "key F7 1\n", 1).rfind("{\"ok\":true", 0) == 0,
           "pipe: two pipes with their own names both answer");
    DeleteFileW(hookIniPath().c_str());
    RemoveDirectoryW(g_dir.c_str());
    g_dir = was;
}

// where and log, the console lines tools/mcp.py uses (lua needs the game's Lua host: checked in game)
void consoleLineTests() {
    const std::wstring was = g_dir;
    g_dir = scratch(L"vh-logtest");
    CreateDirectoryW(g_dir.c_str(), nullptr);
    if (FILE* f = _wfopen((g_dir + L"\\ViceHook.log").c_str(), L"wb")) {
        fputs("[1] ViceHook started\r\n[2] an apple\r\n[3] a pear\r\n[4] apple pie\r\n[5] the end\r\n", f);
        fclose(f);
    }
    auto text = [](const std::string& line) {
        std::string all;
        for (auto& l : consoleRunCaptured(line)) all += (l.second ? "!" : "") + l.first + "|";
        return all;
    };
    bool named = true;  // the crash report tells the player to type the file's name, so it has to arrive as typed
    for (const char* n : {"Foo.asi", "Foo (1).asi", "Foo, Bar.asi", "Two  spaces [x].asi", "on.asi"})
        for (const std::string& l : {std::string("mods on ") + n, std::string("mods on \"") + n + "\"", std::string(" MODS  On   ") + n + " "})
            named = named && text(l) == std::string("!") + n + " isn't set aside|";
    expect(named && text("mods on").find("!mods, mods on FILE") == 0 && text("mods off Foo.asi").find("!mods, mods on FILE") == 0,
           "console: mods on takes a file name with brackets, commas and double spaces, with or without quotes");
    expect(text("mods safe") == "!mods safe on, or mods safe off|" && text("mods safe maybe") == "!mods safe on, or mods safe off|" &&
               text("culprit maybe").find("!culprit, culprit start") == 0,
           "console: mods safe and culprit print how to use them when a word is wrong");
    const std::string where = text("where");
    expect(where.find("mods folder: ") == 0 && where.find("vh-logtest|log: ") != std::string::npos &&
               where.find("vh-logtest\\ViceHook.log|") != std::string::npos,
           "console where: the mods folder and the log's path");
    expect(text("log 2") == "[4] apple pie|[5] the end|", "console log 2: the last two lines, oldest first");
    expect(text("log 5 apple") == "[2] an apple|[4] apple pie|", "console log 5 apple: only the lines with apple");
    expect(text("log apple pie") == "[4] apple pie|", "console log TEXT: the text may hold spaces, N defaults to 20");
    expect(text("log 0").rfind("!log [N", 0) == 0, "console log 0: refused, with what it takes");
    // lua [@MOD] CODE: the payload the Lua host gets (the host itself is checked in game)
    std::string mod, err;
    expect(consoleLuaPayload("lua return 1", 7, &mod, &err) == "{\"id\":7,\"code\":\"return 1\"}" && mod.empty(),
           "console lua CODE: the code as it is, no mod");
    expect(consoleLuaPayload("lua @clock-hud print(x)", 8, &mod, &err) == "{\"id\":8,\"code\":\"print(x)\",\"mod\":\"clock-hud\"}" &&
               mod == "clock-hud",
           "console lua @MOD CODE: the mod's name goes with it");
    expect(consoleLuaPayload("lua @a.b_c b64:cmV0dXJuIDE=", 9, &mod, &err) == "{\"id\":9,\"code\":\"return 1\",\"mod\":\"a.b_c\"}",
           "console lua @MOD b64:...: @MOD comes before the base64");
    expect(consoleLuaPayload("lua @my mod x", 1, &mod, &err).empty() == false && mod == "my",
           "console lua @MOD: the name ends at the first space");
    expect(consoleLuaPayload("lua @bad/name x", 1, &mod, &err).empty() && err.find("MOD is a mod's folder name") != std::string::npos &&
               consoleLuaPayload("lua @", 1, &mod, &err).empty() && consoleLuaPayload("lua @ok", 1, &mod, &err).empty() &&
               err.rfind("lua [@MOD] CODE", 0) == 0,
           "console lua @MOD: a bad name, no name and no code are refused, with why");
    expect(consoleLuaPayload("lua " + std::string(33 * 1024, 'x'), 1, &mod, &err).empty() && err.find("32 KiB") != std::string::npos,
           "console lua: code over 32 KiB is refused");
    // menu: the plugin menu pages as JSON, a page a line
    const int page = menuPageAdd(GetModuleHandleW(nullptr), "Console \"test\"");
    VhMenuItem tog{sizeof(VhMenuItem), VH_ITEM_TOGGLE, "God mode", nullptr, 1}, ch{sizeof(VhMenuItem), VH_ITEM_CHOICE, "Weather", "Sunny\nRain", 1};
    VhMenuItem sl{sizeof(VhMenuItem), VH_ITEM_SLIDER, "Speed", nullptr, 3, 0, 10, 1};
    menuItemAdd(page, &tog), menuItemAdd(page, &ch), menuItemAdd(page, &sl);
    const std::vector<std::string> pages = consoleMenuLines();
    const std::string want = "{\"page\":" + std::to_string(page) + ",\"title\":\"Console \\\"test\\\"\",\"items\":[" +
                             "{\"label\":\"God mode\",\"kind\":\"toggle\",\"value\":1}," +
                             "{\"label\":\"Weather\",\"kind\":\"choice\",\"value\":1,\"options\":\"Sunny\\nRain\"}," +
                             "{\"label\":\"Speed\",\"kind\":\"slider\",\"value\":3,\"min\":0,\"max\":10,\"step\":1}]}";
    expect(page > 0 && !pages.empty() && pages.back() == want, "console menu: a page and its items as one JSON line");
    DeleteFileW((g_dir + L"\\ViceHook.log").c_str());
    RemoveDirectoryW(g_dir.c_str());
    g_dir = was;
}

// The pages memRead and memWrite must refuse whatever way they ask Windows about them.
void memoryPageTests() {
    constexpr size_t kPage = 4096, kPages = 40;
    const uint64_t value = 0x1122334455667788;
    uint64_t got = 0;
    DWORD old;
    auto* m = static_cast<uint8_t*>(VirtualAlloc(nullptr, kPages * kPage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    expect(memRead(m + kPage, &got, 8) && got == 0, "memory: a page never touched reads as zeros");
    got = 1;
    expect(memRead(m + 3 * kPage - 4, &got, 8) && got == 0, "memory: so does a read over two of them");
    memset(m, 0x5A, kPages * kPage);
    uint8_t* const bad = m + 20 * kPage;
    auto protectOf = [](const void* p) {
        MEMORY_BASIC_INFORMATION mi{};
        return VirtualQuery(p, &mi, sizeof(mi)) ? mi.Protect : 0;
    };
    std::vector<uint8_t> big(kPages * kPage);
    // Refused: a read (when READS says so) and a write on the page, over its start, over its end, and in a copy too
    // long for the quick look. A refused copy changes nothing, on the good page either.
    auto refused = [&](bool reads, bool writes) {
        const DWORD was = protectOf(bad);
        bool ok = true;
        for (uint8_t* p : {bad, bad + 100, bad - 4, bad + kPage - 4}) {
            got = 7;
            if (reads) ok = ok && !memRead(p, &got, 8) && got == 7;
            if (writes) ok = ok && !memWrite(p, &value, 8);
        }
        if (reads) ok = ok && !memRead(m, big.data(), big.size());
        if (writes) ok = ok && !memWrite(m, big.data(), big.size());
        ok = ok && protectOf(bad) == was;
        uint64_t before = 0, after = 0;
        memcpy(&before, bad - 8, 8), memcpy(&after, bad + kPage, 8);
        return ok && before == 0x5A5A5A5A5A5A5A5A && after == before && m[0] == 0x5A;
    };
    VirtualProtect(bad, kPage, PAGE_READWRITE | PAGE_GUARD, &old);
    expect(refused(true, true) && (protectOf(bad) & PAGE_GUARD), "memory: a guard page is refused, and is still a guard page after");
    VirtualProtect(bad, kPage, PAGE_NOACCESS, &old);
    expect(refused(true, true), "memory: a no-access page is refused, from the pages on both sides too");
    for (DWORD p : {PAGE_READONLY, PAGE_EXECUTE_READ, PAGE_EXECUTE_READWRITE}) {
        VirtualProtect(bad, kPage, p, &old);
        got = 0;
        const bool read = memRead(bad, &got, 8) && got == 0x5A5A5A5A5A5A5A5A;  // in the working set now
        char what[120];
        snprintf(what, sizeof(what), "memory: a page with protection 0x%lX is read, and never written", p);
        expect(read && refused(false, true), what);
    }
    // 16 and 17 pages are the two sides of the quick look's limit: BAD (read-only) is the last page, then just past it.
    // The read touches all of them first. A refused write leaves every good page before BAD as it was.
    VirtualProtect(bad, kPage, PAGE_READONLY, &old);
    std::vector<uint8_t> other(17 * kPage, 0xA5);
    for (size_t n : {size_t{16}, size_t{17}}) {
        uint8_t* const from = bad - (n - 1) * kPage;
        char what[120];
        snprintf(what, sizeof(what), "memory: %zu pages that end on a read-only one are read, and none of them written", n);
        bool ok = memRead(from, big.data(), n * kPage) && !memWrite(from, other.data(), n * kPage);
        for (size_t i = 0; i < n * kPage; ++i) ok = ok && from[i] == 0x5A;
        expect(ok, what);
        snprintf(what, sizeof(what), "memory: %zu good pages are written and read back", n);
        ok = memWrite(from - kPage, other.data(), n * kPage) && memRead(from - kPage, big.data(), n * kPage) &&
             !memcmp(big.data(), other.data(), n * kPage);
        expect(ok && bad[0] == 0x5A, what);
        memset(from - kPage, 0x5A, n * kPage);
    }
    // Addresses no program can have: in the kernel, not canonical, and a range that wraps past the last address.
    bool none = true;
    for (uintptr_t a : {uintptr_t{0xFFFFF80000000000}, uintptr_t{0xFFFF800000001000}, uintptr_t{0x0000800000000000},
                        uintptr_t{0x8000000000000000}, uintptr_t{0x1234567800001000}, UINTPTR_MAX - 3, UINTPTR_MAX - 7}) {
        got = 7;
        none = none && !memRead(reinterpret_cast<void*>(a), &got, 8) && got == 7 && !memWrite(reinterpret_cast<void*>(a), &value, 8);
    }
    expect(none, "memory: kernel, non-canonical and wrapping addresses are refused");
    VirtualProtect(bad, kPage, PAGE_READWRITE, &old);
    expect(memWrite(bad - 4, &value, 8) && memRead(bad - 4, &got, 8) && got == value, "memory: a write over two good pages arrives");
    expect(memRead(m, big.data(), big.size()) && !memcmp(big.data(), m, big.size()), "memory: 40 pages in one read");
    VirtualFree(bad, kPage, MEM_DECOMMIT);
    expect(!memRead(bad, &got, 8) && !memRead(bad - 4, &got, 8) && !memWrite(bad - 4, &value, 8), "memory: a page given back is refused");
    VirtualFree(m, 0, MEM_RELEASE);
    // Copy on write: writable, and the write stays in this view.
    HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, kPage, nullptr);
    auto* view = h ? static_cast<uint8_t*>(MapViewOfFile(h, FILE_MAP_WRITE, 0, 0, 0)) : nullptr;
    auto* copy = h ? static_cast<uint8_t*>(MapViewOfFile(h, FILE_MAP_COPY, 0, 0, 0)) : nullptr;
    expect(view && copy && memRead(copy, &got, 8) && got == 0 && memWrite(copy, &value, 8) && memRead(copy, &got, 8) && got == value &&
               memRead(view, &got, 8) && got == 0,
           "memory: a copy-on-write page is written, and only in its own view");
    // The section is writable, this view of it isn't.
    auto* look = h ? static_cast<uint8_t*>(MapViewOfFile(h, FILE_MAP_READ, 0, 0, 0)) : nullptr;
    expect(look && view && memWrite(view, &value, 8) && *reinterpret_cast<volatile uint64_t*>(look) == value && memRead(look, &got, 8) &&
               got == value && !memWrite(look, big.data(), 8) && memRead(view, &got, 8) && got == value,
           "memory: a read-only view of a writable section is read, and never written");
    if (look) UnmapViewOfFile(look);
    if (view) UnmapViewOfFile(view);
    if (copy) UnmapViewOfFile(copy);
    if (h) CloseHandle(h);
}

// N22: the check bone poses use each frame, and the VirtualQuery count in the perf log.
void regionQueryTests() {
    constexpr size_t kPage = 4096;
    uint64_t got = 0;
    DWORD old;
    auto* m = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4 * kPage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!m) return expect(false, "queries: no memory for the test");
    uint32_t was = g_regionQueries;
    expect(memRead(m, &got, 8) && g_regionQueries - was == 1, "queries: a page never touched is asked about once, and counted");
    // Windows may take a page out of the working set at any moment, so one clean try of ten is enough.
    bool none = false;
    for (int i = 0; i < 10 && !none; i++) {
        memset(m, 1, 4 * kPage);
        was = g_regionQueries;
        none = memReadable(m, 8) && memReadable(m + 2 * kPage - 4, 0x70) && memRead(m, &got, 8) && g_regionQueries == was;
    }
    expect(none, "queries: pages in use are checked with no VirtualQuery");
    VirtualProtect(m + kPage, kPage, PAGE_READONLY, &old);
    expect(memReadable(m + kPage - 4, 8), "queries: memory over two regions that can both be read is readable");
    // the same the long way: more pages than the quick look takes, in three regions
    auto* wide = static_cast<uint8_t*>(VirtualAlloc(nullptr, 20 * kPage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (wide) VirtualProtect(wide + 5 * kPage, kPage, PAGE_READONLY, &old);
    was = g_regionQueries;
    expect(wide && memReadable(wide, 20 * kPage) && g_regionQueries - was == 3, "queries: 20 pages in three regions take three calls");
    if (wide) VirtualFree(wide, 0, MEM_RELEASE);
    VirtualProtect(m + kPage, kPage, PAGE_READWRITE | PAGE_GUARD, &old);
    MEMORY_BASIC_INFORMATION mi{};
    expect(!memReadable(m + kPage, 8) && !memReadable(m + kPage - 4, 8) && VirtualQuery(m + kPage, &mi, sizeof(mi)) && (mi.Protect & PAGE_GUARD),
           "queries: a guard page is not readable, and is still a guard page after");
    VirtualFree(m, 0, MEM_RELEASE);
    expect(!memReadable(m, 8) && !memReadable(nullptr, 8), "queries: freed memory and null are not readable");

    // The log line: what was counted before the first timed frame is left out.
    const TickPerf before = g_tickPerf;
    g_tickPerf = TickPerf();
    g_regionQueries = 7;
    tickPerf(1, 1, 1, 1);
    g_regionQueries = 3;
    tickPerf(2, 2, 2, 2);
    tickPerf(3, 3, 3, 3);
    g_regionQueries = 5;
    tickPerf(10001, 10001, 10001, 10002);
    std::vector<std::pair<uint64_t, std::string>> lines;
    logHistory(0, &lines);
    const std::string last = lines.empty() ? "" : lines.back().second;
    expect(last.find("perf: game thread, 10 s, 4 frames") != std::string::npos &&
               last.find("; VirtualQuery 8 calls, in 2 frames, most 5 in one") != std::string::npos && g_tickPerf.queries.n == 0 &&
               g_tickPerf.queryFrames == 0 && g_regionQueries == 0,
           ("queries: the perf log has the calls, the frames with one and the most in a frame: " + last).c_str());
    g_tickPerf = before;
}

// A small read or write in a 64 MB region is at least 10 times faster than VirtualQuery, which was asked every time
// before. The times are printed, not checked: a slow PC isn't a bug. The best of many short batches, so a busy PC passes.
void memorySpeedTest() {
    constexpr size_t kSize = 64u << 20;
    constexpr int kReads = 500;
    auto* m = static_cast<uint8_t*>(VirtualAlloc(nullptr, kSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!m) return expect(false, "memory: no 64 MB for the speed test");
    for (size_t i = 0; i < kSize; i += 4096) m[i] = 1;
    LARGE_INTEGER hz, t0, t1;
    QueryPerformanceFrequency(&hz);
    double best[3] = {1e9, 1e9, 1e9};  // read, write, and VirtualQuery alone to compare
    bool ok = true;
    for (int batch = 0; batch < 200; ++batch) {
        for (int kind = 0; kind < 3; ++kind) {
            if (kind == 2 && batch >= 5) continue;
            const int n = kind == 2 ? 20 : kReads;
            uint64_t v = 1;
            MEMORY_BASIC_INFORMATION mi;
            QueryPerformanceCounter(&t0);
            for (int i = 0; i < n; ++i) {
                uint8_t* p = m + static_cast<size_t>(i) * 4096 + 64;  // near the start: the most region left to walk
                if (kind == 0) ok = memRead(p, &v, 8) && ok;
                else if (kind == 1) ok = memWrite(p, &v, 8) && ok;
                else ok = VirtualQuery(p, &mi, sizeof(mi)) && ok;
            }
            QueryPerformanceCounter(&t1);
            best[kind] = std::min(best[kind], static_cast<double>(t1.QuadPart - t0.QuadPart) * 1e6 / static_cast<double>(hz.QuadPart) / n);
        }
    }
    VirtualFree(m, 0, MEM_RELEASE);
    char what[200];
    snprintf(what, sizeof(what), "memory: a small copy in a 64 MB region is 10 times faster than VirtualQuery (read %.3f us, write %.3f us, VirtualQuery alone %.1f us)", best[0], best[1], best[2]);
    expect(ok && best[0] * 10 < best[2] && best[1] * 10 < best[2], what);
}

void memoryTests() {
    int value = 1234, got = 0;
    expect(memRead(&value, &got, sizeof(got)) && got == 1234, "memory: memRead reads a valid address");
    expect(!memRead(nullptr, &got, 4) && !memRead(reinterpret_cast<void*>(0x10), &got, 4), "memory: null and a low address are refused");
    void* freed = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    VirtualFree(freed, 0, MEM_RELEASE);
    expect(!memRead(freed, &got, 4) && !memWrite(freed, &value, 4), "memory: freed memory is refused, read and write");
    auto* two = static_cast<uint8_t*>(VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD old;
    VirtualProtect(two + 4096, 4096, PAGE_NOACCESS, &old);
    expect(memRead(two + 4092, &got, 4) && !memRead(two + 4094, &got, 4), "memory: a read that runs into a no-access page is refused");
    VirtualProtect(two + 4096, 4096, PAGE_READONLY, &old);
    expect(memRead(two + 4096, &got, 4) && !memWrite(two + 4096, &value, 4), "memory: read-only pages are read, not written");
    expect(memWrite(two, &value, 4) && *reinterpret_cast<int*>(two) == 1234, "memory: memWrite writes a writable page");
    expect(!memWrite(reinterpret_cast<void*>(&memoryTests), &value, 4), "memory: code is never written");
    expect(!memRead(two, nullptr, 4) && !memRead(two, &got, 0), "memory: no output buffer or no size is refused");
    VirtualFree(two, 0, MEM_RELEASE);
    memoryPageTests();
    memorySpeedTest();
    regionQueryTests();
}

// What build 1.0.2.1 has, for the exe checks and the report.
// The engine patterns' addresses before patterns.cpp replaced them.
const uint32_t kPatternWas[P_COUNT] = {0x381A110, 0x205D410, 0x3DE1F10, 0x7CD470, 0xABCE178, 0xABCE1E8, 0x78B2680, 0x27993D0, 0x11FC930, 0xAB3CD80, 0x2EDE700, 0x11FC840, 0xABB6918, 0xABBE8C8, 0xABBE2E8, 0x2A6520, 0x5897A00, 0x3338D40, 0x44CD584, 0x44BC7A0, 0x44F2520, 0x27F76F0, 0x27F7D40, 0xAB83DC8, 0x237EA50, 0x5A7A130, 0x237F0E0, 0x29E8D30, 0x508D30, 0x7BC6828, 0x37580D0, 0xB85CF0, 0x2EB7360, 0x2EB6CA0, 0x129270, 0xAB7ED20, 0xAB468C0, 0x52A9890, 0xAEB590, 0xABB8E50, 0x526E340, 0x4E258A0, 0x4DA5740, 0x4DA5A80, 0x1A2FED0, 0x4037A10, 0x1CC3750, 0x1293F30,
                                          0xAB5CDF8, 0x19843AC, 0x4FD4560,
                                          0xAB46408, 0xAB461CC, 0xAB461B0, 0xAB461D0, 0xAB46418,
                                          0xAB461C5, 0xAB461C6, 0xAB461C8, 0xAB461E8, 0xAB46140,
                                          0xAB46144, 0xAB46540, 0xAB46548, 0xAB4654C,
                                          0xA94B7A8, 0xFE83B0, 0x27AB720, 0x19E50C0,
                                          0x1AAC8D0, 0x1AACA00, 0x1614CBB,
                                          0x4D9FA40, 0x4F95310, 0x4DB7870, 0xABC3B18, 0xA95DF30,
                                          0x5056860, 0x50572A0,
                                          0x4062610, 0x16B3200, 0x57E5AB0, 0x591110, 0x22BEE30, 0x593240, 0x53D54B0, 0x23598B0,
                                          0x2358900, 0x2358620, 0x6310470, 0x6317300, 0x6317340, 0x6318160, 0x61A2C90, 0x61A38E0, 0x9DF920,
                                          0x1A67930, 0xAA00F0, 0x4224439, 0x19E4DD0, 0x7A0E80,
                                          0x81790, 0xC91A15, 0xB1D72C, 0xC918BC, 0xC9182C,
                                          0xABBE940, 0x65FB960, 0x4D9F7C0, 0x4EC2D10, 0x5299A50, 0xB1ED80, 0xABB75A0, 0xC7FF90, 0x2AED210, 0x312600, 0xABB81F8, 0x1907320, 0xABB9AA8,
                                          0x52D3CD0, 0x57B4581, 0x57A93D2, 0x57B1B5C, 0x14A5010,
                                          0x23A5590, 0x23A5790, 0x1943A10, 0x6DC9BC0,
                                          0x239D470, 0x239E120, 0x239E1F0, 0x239C710, 0x230F020, 0x5A0ECA0, 0x23ACCD0, 0x23ACD20, 0x98C4848,
                                          0x5B7D380, 0xABBE2E0, 0xABBE2E1, 0x7446278, 0x7453ED0,
                                          0x28BBCF0, 0x78CB770,
                                          0xA922F30, 0xAB83EC0, 0x32E4E20, 0x32E4A80, 0xA4B9C40, 0xA9E90E0, 0x1831070,
                                          0x59B2640, 0x59B2620, 0x6DD5D7C, 0x1CA5040, 0x99AAD98, 0x11D9480,
                                          0x7BC7E88, 0x4C07E40, 0x36A3B0};
// The exe functions flow.cpp calls directly (kScriptCall, kNewObj): int3 padding, then their first 16 bytes.
const struct { uint32_t rva; uint8_t head[16]; const char* what; } kFns[] = {
    {0x3DE1F10, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B},
     "script_call 0x3DE1F10 starts as in build 1.0.2.1"},
    {0x7CD470, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8D, 0x5C, 0x24, 0x28, 0x48, 0x89, 0xCE, 0x48},
     "newobj helper 0x7CD470 starts as in build 1.0.2.1"},
};
bool fnAsWas(uint32_t rva, const uint8_t* head, size_t size) {
    return rva + 16 <= size && g_base[rva - 1] == 0xCC && memcmp(g_base + rva, head, 16) == 0;
}
// flow jump's GC check (kTlsHeap, kHeapCollections): the allocator's mov rcx, [r14+0x1470] and the collection's two
// inc qword [rsi+0x3978].
bool heapAsWas(size_t size = SIZE_MAX) {
    const uint8_t heap[] = {0x49, 0x8B, 0x8E, 0x70, 0x14, 0, 0}, count[] = {0x48, 0xFF, 0x86, 0x78, 0x39, 0, 0};
    return 0x5369279 + 7 <= size && memcmp(g_base + 0x5369279, heap, 7) == 0 && memcmp(g_base + 0x3E1B20D, count, 7) == 0 &&
           memcmp(g_base + 0x3E1B347, count, 7) == 0;
}

// selftest.exe --report <exe> [natives.json] [ids.tsv]: what a game exe has that ViceHook needs, against build 1.0.2.1. It reports
// and asserts nothing: the first step for a new build (docs/NEW-BUILD.md, tools/newbuild.ps1). ids.tsv gets each native
// found, "id<TAB>handler offset", for tools/restamp.py.
int report(const wchar_t* exe, const wchar_t* json, const wchar_t* ids) {
    HMODULE m = LoadLibraryExW(exe, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!m) { printf("cannot map %ls (error %lu)\n", exe, GetLastError()); return 2; }
    g_base = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(m) & ~uintptr_t{3});  // an image mapping's handle is base + 2
    size_t size = 0;
    if (ntOf(g_base)->Signature == IMAGE_NT_SIGNATURE) size = ntOf(g_base)->OptionalHeader.SizeOfImage;
    g_build = size ? ntOf(g_base)->FileHeader.TimeDateStamp : 0;
    printf("# Build report\n\nexe: %ls\n", exe);
    const BuildInfo* known = knownBuild();
    printf("build stamp: %u (%s)\n", g_build, known ? known->name : "not a build ViceHook knows");
    const bool game = size && namesGamePdb(g_base);
    printf("PDB name: %s\n", game ? "game_scarlett_master.pdb" : "not the game's: ViceHook would not take this module for the game");
    const size_t n = game ? scanNatives() : 0;
    printf("natives found: %zu\n", n);
    if (ids)
        if (FILE* f = _wfopen(ids, L"wb")) {
            for (auto& [id, handler] : g_natives)
                fprintf(f, "0x%016llX\t0x%X\n", static_cast<unsigned long long>(id),
                        static_cast<uint32_t>(static_cast<uint8_t*>(handler) - g_base));
            fclose(f);
        }

    // Natives against the table of 1.0.2.1: by id, the same handler offset, moved, added or gone.
    std::map<uint64_t, std::pair<std::string, uint32_t>> was;
    if (FILE* f = _wfopen(json, L"rb")) {
        std::string text;
        char buf[65536];
        for (size_t got; (got = fread(buf, 1, sizeof(buf), f)) > 0;) text.append(buf, got);
        fclose(f);
        const std::string key = "\": {\"rva\": \"";
        for (size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + 1)) {
            const size_t open = text.rfind('"', at - 1);
            const char* p = text.c_str() + at + key.size();
            char* end;
            const uint32_t rva = static_cast<uint32_t>(strtoul(p, &end, 16));
            const char* id = strstr(end, "\"id\": \"");
            if (open == std::string::npos || !id) break;
            was[strtoull(id + 7, nullptr, 16)] = {text.substr(open + 1, at - open - 1), rva};
        }
    }
    if (was.empty()) {
        printf("\nnative table %ls: not read, so no comparison\n", json);
    } else {
        std::vector<std::string> moved, added, gone;
        size_t same = 0;
        char line[160];
        for (auto& [id, handler] : g_natives) {
            const uint32_t rva = static_cast<uint32_t>(static_cast<uint8_t*>(handler) - g_base);
            auto it = was.find(id);
            if (it == was.end()) {
                snprintf(line, sizeof(line), "0x%016llX at +0x%X", static_cast<unsigned long long>(id), rva);
                added.push_back(line);
            } else if (it->second.second == rva) {
                same++;
            } else {
                snprintf(line, sizeof(line), "%s 0x%016llX: +0x%X, was +0x%X", it->second.first.c_str(),
                         static_cast<unsigned long long>(id), rva, it->second.second);
                moved.push_back(line);
            }
        }
        for (auto& [id, e] : was)
            if (!g_natives.count(id)) {
                snprintf(line, sizeof(line), "%s 0x%016llX (was +0x%X)", e.first.c_str(), static_cast<unsigned long long>(id),
                         e.second);
                gone.push_back(line);
            }
        std::sort(moved.begin(), moved.end()), std::sort(added.begin(), added.end()), std::sort(gone.begin(), gone.end());
        printf("\n## Natives against build 1.0.2.1 (%zu in its table)\n\nat the same place: %zu\nmoved: %zu\nnew: %zu\n"
               "not found: %zu\n", was.size(), same, moved.size(), added.size(), gone.size());
        for (auto* list : {&moved, &added, &gone}) {
            const char* what = list == &moved ? "moved" : list == &added ? "new" : "not found";
            for (size_t i = 0; i < list->size() && i < 20; i++) printf("  %s: %s\n", what, (*list)[i].c_str());
            if (list->size() > 20) printf("  %s: and %zu more\n", what, list->size() - 20);
        }
    }

    printf("\n## Engine patterns\n\n");
    if (game) {
        patternsResolve(g_base);
        char pats[256];
        getPatterns(pats, sizeof(pats));
        printf("%s\n", pats);
        for (int i = 0; i < P_COUNT; i++) {
            const PatternResult& r = pattern(static_cast<EnginePattern>(i));
            const unsigned long long at = r.at ? static_cast<unsigned long long>(r.at - g_base) : 0;
            printf("  %s: %d match%s%s", r.name, r.matches, r.matches == 1 ? "" : "es", r.at ? "" : "\n");
            if (r.at) printf(", +0x%llX (%s)\n", at, at == kPatternWas[i] ? "as in 1.0.2.1" : "moved since 1.0.2.1");
        }
    } else {
        printf("not searched: not the game\n");
    }

    printf("\n## Fixed offsets (only right for build 1.0.2.1)\n\n");
    for (auto& fn : kFns)
        printf("  %s: %s\n", fn.what, game && fnAsWas(fn.rva, fn.head, size) ? "yes" : "NO");
    printf("  VM heap at TLS +0x1470 and collections at +0x3978 (flow jump): %s\n", game && heapAsWas(size) ? "yes" : "NO");
    if (game) {
        VehPartsCode d{};
        const char* why = "";
        const bool ok = vehPartsDecode(static_cast<uint8_t*>(nativeHandler(0xF8D9720AB9633C40ull)),
                                       static_cast<uint8_t*>(nativeHandler(0xBAF45734DD937C4Eull)), &d, &why);
        printf("  vehicle parts read from the add-a-part native: %s%s\n", ok ? "yes" : "NO: ", ok ? "" : why);
    }
    printf("  story tools (flow, cash, tasktypes): %s\n",
           storyLayoutKnown() ? "on, this build's script layout is known" : "off until this build gets a row in kBuilds");

    printf("\n## Anti-cheat files beside the exe\n\n");
    std::wstring dir = exe;
    dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    int found = 0;
    for (const wchar_t* ac : kAntiCheat)
        if (GetFileAttributesW((dir + ac).c_str()) != INVALID_FILE_ATTRIBUTES) printf("  %ls: ViceHook stays off when it loads\n", ac), found++;
    if (!found) printf("none\n");
    return 0;
}

// Sound (audio.cpp): the distance rule, the refusals, and a real play at volume 0 when this machine has a sound device
void audioTests() {
    expect(audioGain(0, 20) == 1 && audioGain(5, 20) == 0.75f && audioGain(10, 20) == 0.5f && audioGain(20, 20) == 0 &&
               audioGain(40, 20) == 0,
           "audio: play_at's volume falls in a straight line to silence at its range");
    expect(audioGain(NAN, 20) == 0 && audioGain(INFINITY, 20) == 0 && audioGain(INFINITY, INFINITY) == 0 && audioGain(5, INFINITY) == 1,
           "audio: a distance that is NaN or infinite is silent");
    char why[128] = "";
    const int none = audioPlay(L"C:\\no\\such\\file.wav", 1, FALSE);
    audioError(why, sizeof(why));
    expect(none == 0 && !strcmp(why, "no such file"), "audio: a file that isn't there gives 0, and audioError says why");
    expect(audioPlay(nullptr, 1, FALSE) == 0 && audioStop(12345) == FALSE && audioVolume(12345, 1) == FALSE &&
               audioPlaying(12345) == -1 && audioState(12345, nullptr, nullptr) == FALSE && audioMove(12345, Vector3{}) == FALSE,
           "audio: no path, and an id that isn't a sound, are refused");
    const std::wstring wav = scratch(L"tone.wav");
    if (FILE* f = _wfopen(wav.c_str(), L"wb")) {  // 0.2 s of 440 Hz, 22,050 Hz mono 16-bit
        std::vector<int16_t> pcm(4410);
        for (size_t i = 0; i < pcm.size(); i++) pcm[i] = static_cast<int16_t>(8000 * sin(6.283185307 * 440 * i / 22050.0));
        const uint32_t data = static_cast<uint32_t>(pcm.size() * 2), riff = 36 + data, fmtLen = 16, rate = 22050, bps = 44100;
        const uint16_t tag = 1, ch = 1, align = 2, bits = 16;
        fwrite("RIFF", 1, 4, f), fwrite(&riff, 4, 1, f), fwrite("WAVEfmt ", 1, 8, f), fwrite(&fmtLen, 4, 1, f);
        fwrite(&tag, 2, 1, f), fwrite(&ch, 2, 1, f), fwrite(&rate, 4, 1, f), fwrite(&bps, 4, 1, f);
        fwrite(&align, 2, 1, f), fwrite(&bits, 2, 1, f), fwrite("data", 1, 4, f), fwrite(&data, 4, 1, f);
        fwrite(pcm.data(), 2, pcm.size(), f), fclose(f);
    }
    const Vector3 there{10, 0, 0};
    expect(audioPlayAt(wav.c_str(), there, 0, 1, FALSE) == 0, "audio: audioPlayAt with a range of 0 is refused");
    const int id = audioPlay(wav.c_str(), 0, FALSE);
    if (!id) {  // a CI runner without a sound device
        audioError(why, sizeof(why));
        printf("skip audio: a real play (%s)\n", why);
        DeleteFileW(wav.c_str());
        return;
    }
    uint64_t played = 0;
    float vol = -1;
    for (int i = 0; i < 100 && played == 0; i++) Sleep(20), audioState(id, &played, &vol);
    expect(played > 0 && vol == 0, "audio: a WAV decodes and plays (samples played)");
    for (int i = 0; i < 100 && audioPlaying(id) == 1; i++) Sleep(20);
    expect(audioPlaying(id) == 0, "audio: a sound played once is done after it");
    auto volumeSet = [&](int sound, float v) {  // what audioState says after it; the sound is over or silent, so nothing is heard
        float now = -1;
        return audioVolume(sound, v) && audioState(sound, nullptr, &now) ? now : -1.f;
    };
    expect(volumeSet(id, 0.25f) == 0.25f && volumeSet(id, 7) == 1 && volumeSet(id, -3) == 0, "audio: audioVolume is kept from 0 to 1");
    expect(volumeSet(id, 0.25f) == 0.25f && volumeSet(id, NAN) == 0 && volumeSet(id, INFINITY) == 1 && volumeSet(id, -INFINITY) == 0,
           "audio: audioVolume with a NaN is 0, with an infinity it is 1 or 0");
    const int nanId = audioPlay(wav.c_str(), NAN, FALSE);
    float nanVol = -1;
    expect(nanId > 0 && audioState(nanId, nullptr, &nanVol) && nanVol == 0 && audioStop(nanId), "audio: audioPlay with a NaN volume plays at 0");
    const int at = audioPlayAt(wav.c_str(), there, 20, 1, TRUE);
    float atVol = -1;
    audioState(at, nullptr, &atVol);
    expect(at > 0 && atVol == 0, "audio: audioPlayAt is silent until the frame places it");
    expect(volumeSet(at, 0.5f) == 0, "audio: audioVolume on a sound at a place isn't heard before the frame places it");
    expect(audioMove(at, Vector3{1, 2, 3}) && !audioMove(id, there), "audio: audioMove moves a sound at a place, not another");
    {   // The frame places it: the camera is at 0 0 0. The volume is too low to hear
        OnScriptThread on;
        static Script standIn{nullptr, nullptr};
        Script* const before = std::exchange(g_current, &standIn);
        g_natives[0xF467A691A6ACDFDFull] = reinterpret_cast<void*>(+[](NativeContext* c) { memset(c->ret, 0, 16); });  // GET_GAMEPLAY_CAM_COORD
        auto heardAt = [&](Vector3 pos) {
            float now = -1;
            audioMove(at, pos), audioTick();
            return audioState(at, nullptr, &now) ? now : -1.f;
        };
        audioVolume(at, 1e-4f);
        const float quarter = heardAt(Vector3{0, 5, 0});
        printf("  heard 5 m away of 20, at volume 0.0001: %g\n", quarter);
        expect(std::abs(quarter - 0.75e-4f) < 1e-9f, "audio: the frame gives a sound at a place its volume times the distance's part");
        bool silent = true;
        for (float bad : {NAN, INFINITY, -INFINITY})
            for (Vector3 pos : {Vector3{bad, 0, 0}, Vector3{0, bad, 0}, Vector3{0, 0, bad}}) silent = silent && heardAt(pos) == 0 && heardAt(Vector3{}) == 1e-4f;
        expect(silent, "audio: a place that is NaN or infinite is silent, and a good one after it is heard again");
        g_natives.erase(0xF467A691A6ACDFDFull);
        g_current = before;
    }
    expect(audioStop(at) && audioPlaying(at) == -1 && audioStop(id), "audio: audioStop stops it");
    expect(!audioVolume(at, 1) && !audioVolume(id, 1), "audio: audioVolume refuses a stopped sound");
    DeleteFileW(wav.c_str());
}

// hudPromptFor: a bad text or no button is refused before anything reaches the game (no game here)
void promptTests() {
    expect(hudPromptFor("Yes", 0) == 0 && hudPromptFor(nullptr, 0x3B24C470) == 0 && hudPromptFor("", 0x3B24C470) == 0,
           "hudPromptFor: no button, or no text, is refused");
}

// B77: holdGamePad. Chosen pad buttons, triggers and sticks kept from the game, in XInput and in SDL's reads, for as
// long as their owner asks every frame; getPadState still sees them.
namespace padhold {
XINPUT_GAMEPAD pad;  // what the stand-in pad has down
DWORD packet;
DWORD WINAPI xinput(DWORD, XINPUT_STATE* s) {
    s->dwPacketNumber = packet;
    s->Gamepad = pad;
    return ERROR_SUCCESS;
}
XINPUT_STATE read(DWORD slot = 1) {
    XINPUT_STATE s{};
    inputPadHookForTest(slot, &s, reinterpret_cast<void*>(&xinput));
    return s;
}
bool same(const XINPUT_GAMEPAD& a, const XINPUT_GAMEPAD& b) {
    return a.wButtons == b.wButtons && a.bLeftTrigger == b.bLeftTrigger && a.bRightTrigger == b.bRightTrigger &&
           a.sThumbLX == b.sThumbLX && a.sThumbLY == b.sThumbLY && a.sThumbRX == b.sThumbRX && a.sThumbRY == b.sThumbRY;
}
uint32_t sdlDown;       // bit b: SDL button b
int16_t sdlAxes[6];     // left x, y, right x, y, triggers
bool __cdecl sdlButton(void*, int b) { return sdlDown >> b & 1; }
int16_t __cdecl sdlAxis(void*, int a) { return sdlAxes[a]; }
char sdlPad;            // its address stands for an SDL pad
bool button(int b) { return inputSdlButtonForTest(&sdlPad, b, &sdlButton); }
int16_t axis(int a) { return inputSdlAxisForTest(&sdlPad, a, &sdlAxis); }
}  // namespace padhold
void padHoldTests() {
    using namespace padhold;
    printf("\n## Pad holds (B77)\n\n");
    HMODULE a = GetModuleHandleW(L"kernel32.dll"), b = GetModuleHandleW(L"user32.dll");
    const XINPUT_GAMEPAD all{0xF3FF, 200, 201, 1000, -2000, 3000, -4000};
    const auto frame = [&](uint32_t maskA, uint32_t maskB = 0) {
        if (maskA) holdGamePad(a, nullptr, maskA);
        if (maskB) holdGamePad(b, "other mod", maskB);
        inputEndFrame();
    };
    const auto letGo = [&] {  // no hold, and nothing down on either pad: nothing is kept back
        frame(0);
        pad = {}, sdlDown = 0;
        for (auto& v : sdlAxes) v = 0;
        read();
        for (int i = 0; i < 15; i++) button(i);
        for (int i = 0; i < 6; i++) axis(i);
    };
    // pipeTests' "pad B 100" can still be down here: every SDL pad reads it, so B would rightly stay kept back
    const WORD left = padPressedNow();
    for (int i = 0; i < 600 && padPressedNow(); i++) Sleep(10);
    printf("  buttons an earlier test still pressed at the start: %04X\n", left);
    expect(!padPressedNow(), "pad hold: no earlier test's press is still down");
    letGo();

    pad = all, packet = 77;
    XINPUT_STATE s = read();
    expect(same(s.Gamepad, all) && s.dwPacketNumber == 77, "pad hold: with nothing held the pad's data and packet number go through untouched");

    // SDL's order: A B X Y BACK guide START LS RS LB RB UP DOWN LEFT RIGHT
    const struct { uint32_t bit; int sdl; } kBits[] = {
        {XINPUT_GAMEPAD_A, 0}, {XINPUT_GAMEPAD_B, 1}, {XINPUT_GAMEPAD_X, 2}, {XINPUT_GAMEPAD_Y, 3}, {XINPUT_GAMEPAD_BACK, 4},
        {XINPUT_GAMEPAD_LEFT_THUMB, 7}, {XINPUT_GAMEPAD_RIGHT_THUMB, 8}, {XINPUT_GAMEPAD_LEFT_SHOULDER, 9},
        {XINPUT_GAMEPAD_RIGHT_SHOULDER, 10}, {XINPUT_GAMEPAD_DPAD_UP, 11}, {XINPUT_GAMEPAD_DPAD_DOWN, 12},
        {XINPUT_GAMEPAD_DPAD_LEFT, 13}, {XINPUT_GAMEPAD_DPAD_RIGHT, 14}};
    int xOk = 0, sdlOk = 0;
    for (const auto& k : kBits) {
        letGo();
        pad = all;
        sdlDown = 0x7FFF;
        frame(k.bit);
        XINPUT_GAMEPAD want = all;
        want.wButtons &= static_cast<WORD>(~k.bit);
        xOk += same(read().Gamepad, want);
        uint32_t got = 0;
        for (int i = 0; i < 15; i++) got |= button(i) << i;
        sdlOk += got == (0x7FFFu & ~(1u << k.sdl));
    }
    printf("  alone: %d of 13 buttons through XInput, %d through SDL\n", xOk, sdlOk);
    expect(xOk == 13 && sdlOk == 13, "pad hold: each of the 13 buttons alone, and only that one, in XInput and in SDL's reads");

    const auto sticks = [&](uint32_t mask, XINPUT_GAMEPAD want, uint32_t axesHeld) {
        letGo();
        pad = all;
        for (int i = 0; i < 6; i++) sdlAxes[i] = static_cast<int16_t>(20000 + i);
        frame(mask);
        bool ok = same(read().Gamepad, want);
        for (int i = 0; i < 6; i++) ok &= axis(i) == (axesHeld >> i & 1 ? 0 : 20000 + i);
        return ok;
    };
    XINPUT_GAMEPAD lt = all, rt = all, ls = all, rs = all;
    lt.bLeftTrigger = 0, rt.bRightTrigger = 0, ls.sThumbLX = ls.sThumbLY = 0, rs.sThumbRX = rs.sThumbRY = 0;
    expect(sticks(VH_PADMASK_LT, lt, 1 << 4) && sticks(VH_PADMASK_RT, rt, 1 << 5) && sticks(VH_PADMASK_LEFT_STICK, ls, 3) &&
               sticks(VH_PADMASK_RIGHT_STICK, rs, 12), "pad hold: each trigger and each stick alone, in XInput and in SDL's reads");

    letGo();
    frame(XINPUT_GAMEPAD_A | VH_PADMASK_RT, XINPUT_GAMEPAD_B | VH_PADMASK_RT);
    pad = all;
    const XINPUT_GAMEPAD both = read().Gamepad;
    pad = {};
    read();
    frame(0, XINPUT_GAMEPAD_B | VH_PADMASK_RT);
    pad = all;
    const XINPUT_GAMEPAD one = read().Gamepad;
    expect(both.wButtons == (0xF3FF & ~(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B)) && !both.bRightTrigger &&
               one.wButtons == (0xF3FF & ~XINPUT_GAMEPAD_B) && !one.bRightTrigger && one.bLeftTrigger == 200,
           "pad hold: two owners add up, and the one that stops asking gives back only its own bits");

    letGo();
    frame(XINPUT_GAMEPAD_A | VH_PADMASK_RIGHT_STICK);
    const uint32_t held = padHoldForTest();
    inputEndFrame();  // its owner is gone: unloaded, faulted, or just not asking
    pad = all;
    expect(held == (XINPUT_GAMEPAD_A | VH_PADMASK_RIGHT_STICK) && padHoldForTest() == 0 && same(read().Gamepad, all),
           "pad hold: one frame with no call and it is over, so a plugin that is gone leaves nothing held");
    letGo();
    frame(XINPUT_GAMEPAD_A);
    const uint32_t running = padHoldForTest();
    Sleep(600);  // the ticks stop too
    pad = all;
    expect(running == XINPUT_GAMEPAD_A && padHoldForTest() == 0 && same(read().Gamepad, all), "pad hold: it lapses when ViceHook's ticks stop for half a second");

    letGo();
    frame(XINPUT_GAMEPAD_A | VH_PADMASK_RT | VH_PADMASK_RIGHT_STICK);
    pad = all, sdlDown = 1, sdlAxes[2] = 9000, sdlAxes[5] = 30000;
    read(), button(0), axis(5);
    frame(0);
    const XINPUT_GAMEPAD still = read().Gamepad;
    const bool sdlStill = !button(0) && axis(5) == 0 && axis(2) == 9000;
    pad.wButtons = 0, pad.bRightTrigger = 0, sdlDown = 0, sdlAxes[5] = 0;
    read(), button(0), axis(5);
    pad = all, sdlDown = 1, sdlAxes[5] = 30000;
    const bool sdlAgain = button(0) && axis(5) == 30000;
    expect(!(still.wButtons & XINPUT_GAMEPAD_A) && !still.bRightTrigger && still.sThumbRX == 3000 && sdlStill,
           "pad hold: a button and a trigger still down when the hold ends stay held back until let go; a stick comes back at once");
    expect(same(read().Gamepad, all) && sdlAgain, "pad hold: the next press after that reaches the game");

    letGo();
    pad = all, packet = 100;
    frame(XINPUT_GAMEPAD_A);
    const DWORD p1 = read().dwPacketNumber, p1b = read().dwPacketNumber;
    frame(XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B);
    const DWORD p2 = read().dwPacketNumber;
    frame(0);
    const DWORD p3 = read().dwPacketNumber;
    pad = {}, packet = 101;
    const DWORD p4 = read().dwPacketNumber;
    expect(p1 != 100 && p1 == p1b && p2 != p1 && p3 != p2 && p3 != 100 && p4 == 101,
           "pad hold: the packet number changes with the hold and stays while the hold stays, then is the pad's own again");

    letGo();
    const BOOL start = holdGamePad(a, nullptr, XINPUT_GAMEPAD_START), mixed = holdGamePad(a, nullptr, XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_Y),
               again = holdGamePad(a, nullptr, XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_Y), zero = holdGamePad(a, nullptr, 0),
               bad1 = holdGamePad(a, nullptr, 0x0400 | XINPUT_GAMEPAD_A), bad2 = holdGamePad(a, nullptr, 0x0800),
               bad3 = holdGamePad(a, nullptr, 1 << 20);
    inputEndFrame();
    pad = all;
    std::vector<std::pair<uint64_t, std::string>> said;
    logHistory(0, &said);
    int startLines = 0, holdLines = 0;
    for (auto& l : said) {
        startLines += l.second.find("asked to keep START from the game") != std::string::npos;
        holdLines += l.second.find("input: other mod keeps ") != std::string::npos && l.second.find("keeps nothing") == std::string::npos;
    }
    expect(!start && mixed && again && !zero && read().Gamepad.wButtons == (0xF3FF & ~XINPUT_GAMEPAD_Y) && startLines == 1,
           "pad hold: START always gets through, the rest of its mask is held, and the log says so once");
    expect(!bad1 && !bad2 && !bad3 && padHoldForTest() == XINPUT_GAMEPAD_Y, "pad hold: a mask with an unknown bit is refused and holds nothing");
    expect(holdLines == 1, "pad hold: the log names an owner and what it holds, one line for a hold that goes on");

    letGo();
    pad = {}, pad.wButtons = XINPUT_GAMEPAD_A;
    std::string line;
    bool ok = false;
    frame(XINPUT_GAMEPAD_A | VH_PADMASK_RIGHT_STICK, XINPUT_GAMEPAD_LEFT_SHOULDER);
    consolePress("pad HOLDS", &line, &ok);
    printf("  %s\n", line.c_str());
    const bool listed = ok && line.find("other mod keeps LB") != std::string::npos && line.find("keeps A, the right stick") != std::string::npos;
    consolePress("pad FREE", &line, &ok);
    frame(XINPUT_GAMEPAD_A);
    pad = {};
    read();
    pad.wButtons = XINPUT_GAMEPAD_A;
    const bool freed = ok && padHoldForTest() == 0 && read().Gamepad.wButtons == XINPUT_GAMEPAD_A;
    consolePress("pad KEEP", &line, &ok);
    frame(XINPUT_GAMEPAD_A);
    expect(listed && freed && ok && read().Gamepad.wButtons == 0,
           "pad HOLDS lists who keeps what, pad FREE gives the game the whole pad and pad KEEP the holds back");

    letGo();
    pad = all;
    blockGameInput(VH_BLOCK_PAD_NAV);
    frame(0);
    const WORD nav = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN | XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT;
    s = read();
    printf("  VH_BLOCK_PAD_NAV alone leaves buttons %04X\n", s.Gamepad.wButtons);
    expect(!(s.Gamepad.wButtons & nav) && s.Gamepad.wButtons & XINPUT_GAMEPAD_LEFT_SHOULDER && s.Gamepad.bRightTrigger == 201 && s.Gamepad.sThumbRX == 3000,
           "pad hold: blockGameInput's pad block works as before beside it");
    letGo();
    pad = all;
    expect(same(read().Gamepad, all), "pad hold: nothing is left held at the end");
    pad = {};

    // what plugins read: a stick pushed through the pipe, alone and while both sticks and RS are held
    OnScriptThread script;  // getPadState refuses any other thread
    void* const noPad = reinterpret_cast<void*>(+[](DWORD, XINPUT_STATE*) -> DWORD { return ERROR_DEVICE_NOT_CONNECTED; });
    consolePress("pad RX=1 RS 4000", &line, &ok);
    XINPUT_STATE before{}, game{};
    inputPadHookForTest(0, &before, noPad);
    expect(ok && before.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_THUMB && before.Gamepad.sThumbRX > 30000, "pad hold: with nothing held the game reads pad RX=1 RS");
    holdGamePad(a, nullptr, VH_PADMASK_RIGHT_STICK | XINPUT_GAMEPAD_RIGHT_THUMB);
    inputEndFrame();
    inputPadPollForTest(GetTickCount64());
    VhPad mine{};
    const BOOL got = getPadState(&mine);
    inputPadHookForTest(0, &game, noPad);
    printf("  pad RX=1 RS held from the game: a plugin reads %04X and %d, the game %04X and %d\n", mine.buttons, mine.thumbRX, game.Gamepad.wButtons, game.Gamepad.sThumbRX);
    expect(ok && got && mine.buttons & XINPUT_GAMEPAD_RIGHT_THUMB && mine.thumbRX > 30000 && !(game.Gamepad.wButtons & XINPUT_GAMEPAD_RIGHT_THUMB) &&
               !game.Gamepad.sThumbRX, "pad hold: getPadState still sees the held stick and button, the game doesn't");
    inputEndFrame();
    for (int i = 0; i < 600 && padPressedNow(); i++) Sleep(10);
    padPressSay();
    inputPadPollForTest(GetTickCount64());
}

// B13: whether the picture froze, from the times of the Presents (what the part radiotime says in game)
void presentGapTests() {
    auto times = [](double stop, double from, double hitch) {  // 60 a second for 4 s, none for STOP ms after FROM, one early gap of HITCH
        std::vector<double> at;
        for (double t = 0; t < 4000; t += 16) {
            if (t > from && t < from + stop) continue;
            if (t > 500 && t < 500 + hitch) continue;
            at.push_back(t);
        }
        return at;
    };
    const PresentGaps smooth = presentGaps(times(0, 0, 0), 1500, 1501), froze = presentGaps(times(677, 1500, 0), 1500, 2170);
    const PresentGaps later = presentGaps(times(300, 1800, 0), 1500, 1501), rough = presentGaps(times(200, 1500, 400), 1500, 1690);
    std::vector<double> cut = times(0, 0, 0);
    while (cut.back() > 2000) cut.pop_back();
    printf("  presentGaps: %s\n", froze.says.c_str());
    expect(smooth.verdict == PresentGaps::NoFreeze && smooth.during == 16 && froze.verdict == PresentGaps::Froze && froze.during >= 677 && froze.during < 710 && froze.normal == 16 && froze.lead >= 0 && froze.tail >= 0 &&
               froze.lead + froze.tail > froze.during - 671 && froze.lead + froze.tail < froze.during - 669,
           "present gaps: a call that holds the game for 670 ms is a freeze of that length, a short one is none");
    const PresentGaps soon = presentGaps(times(549, 1600, 0), 1489, 1490), blip = presentGaps(times(30, 1800, 0), 1500, 1501);
    const PresentGaps both = presentGaps(times(549, 1500, 0), 1500, 1501);
    printf("  presentGaps: %s\n", soon.says.c_str());
    expect(later.verdict == PresentGaps::NotMeasured && later.after >= 300 && later.during == 16 && soon.verdict == PresentGaps::NotMeasured && soon.after >= 549 && soon.during == 16,
           "present gaps: a stall that begins 110 ms or 300 ms after the call is told apart from the call's own, and is no pass");
    expect(blip.verdict == PresentGaps::NoFreeze && blip.after > 16 && blip.after < 50 && both.verdict == PresentGaps::Froze,
           "present gaps: a later gap under the limit is no matter, and a freeze in the call is still one");
    expect(rough.verdict == PresentGaps::NotMeasured && presentGaps({}, 1500, 1501).verdict == PresentGaps::NotMeasured &&
               presentGaps(cut, 1500, 1501).verdict == PresentGaps::NotMeasured,
           "present gaps: no Presents before or after the call, or as much stutter before it, is not measured");
    auto calm = [](std::vector<double> at) { return presentCalm(at.data(), static_cast<int>(at.size())); };
    auto every = [](double gap, int n, double hitch, int where) {  // N Presents GAP ms apart, the one at WHERE late by HITCH
        std::vector<double> at;
        for (int i = 0; i < n; i++) at.push_back(i * gap + (i >= where ? hitch : 0));
        return at;
    };
    expect(!calm({}).calm && !calm(every(16, 100, 0, 0)).calm && !calm(every(100, 35, 0, 0)).calm && calm(every(16, 300, 0, 0)).calm && calm(every(100, 50, 0, 0)).calm,
           "present gaps: calm needs 3 s of Presents and 40 gaps");
    const PresentCalm slow = calm(every(58.7, 200, 183, 180)), later15 = calm(every(58.7, 200, 183, 100)), skipped = calm(every(16.7, 300, 16.7, 250));
    expect(!slow.calm && slow.longest > 241 && later15.calm && later15.first > 100 && later15.normal > 58 && later15.normal < 59 && skipped.calm && !calm(every(16.7, 300, 60, 250)).calm,
           "present gaps: a scene at 17 frames a second with a 240 ms hitch (run 3) is calm once the hitch is 3 s old");
}
// radioStationTune(0) ends only the caller's own tune, and an unload ends its plugin's. On a made-up radio manager and
// car radio. The second plugin is ucrtbase.dll: its bsearch calls the function for us, so the call comes from there.
void radioTuneTests() {
    static uint8_t mgr[0x980], radio[0x400], request[0x18], stock[0x368], own[0x368], stockRec[0x10], ownRec[0x10];
    static uint8_t* mgrPtr = mgr;
    struct Emitter { static uint8_t* call(uint8_t*) { return radio; } };
    auto store = [](uint8_t* to, auto v) { memcpy(to, &v, sizeof(v)); };
    store(stockRec + 8, 0x1234u), store(ownRec + 8, 0x5678u);
    store(stock + 0x360, &stockRec[0]), store(own + 0x360, &ownRec[0]);
    store(mgr + 0x40, &own[0]), store(mgr + 0x48, &stock[0]), store(mgr + 0x840, 2);
    store(radio + 0x294, 1u), store(radio + 0x298, &request[0]), store(request, &own[0]);
    auto asked = [] { uint8_t* s = nullptr; return memcpy(&s, request, 8), s; };
    auto at = [](EnginePattern p, void* where) { const_cast<PatternResult&>(pattern(p)).at = static_cast<uint8_t*>(where); };
    at(P_RADIO_MANAGER, &mgrPtr), at(P_RADIO_BUILD, mgr), at(P_RADIO_EMITTER, reinterpret_cast<void*>(&Emitter::call));
    OnScriptThread on;
    const HMODULE self = GetModuleHandleW(nullptr), crt = LoadLibraryW(L"ucrtbase.dll"), hook = g_self;
    static Script standIn{self, nullptr};
    standIn.fiber = &standIn;  // a script that may wait
    g_current = &standIn;
    using Search = void* (*)(const void*, const void*, size_t, size_t, int (*)(const void*, const void*));
    const auto search = reinterpret_cast<Search>(GetProcAddress(crt, "bsearch"));
    auto otherTunes = [&](uint32_t station) {
        search(reinterpret_cast<const void*>(static_cast<uintptr_t>(station)), request, 1, 1,
               reinterpret_cast<int (*)(const void*, const void*)>(&radioStationTune));
    };
    expect(radioStationTune(0x1234) && asked() == stock && radioStationTune(0) && asked() == own,
           "radioStationTune: 0 ends the caller's own tune");
    expect(!radioStationTune(0x9999) && asked() == own, "radioStationTune: FALSE for no such station");
    radioStationTune(0x1234), otherTunes(0x1234);
    expect(radioStationTune(0) && asked() == stock, "radioStationTune: 0 leaves a newer tune of another plugin alone");
    otherTunes(0);
    expect(asked() == own, "radioStationTune: the plugin that tuned last ends it");
    otherTunes(0x1234);
    radioDrop(self);
    expect(asked() == stock, "radioDrop: another plugin's unload leaves the tune alone");
    radioDrop(crt);
    expect(asked() == own, "radioDrop: the unload of the plugin that tuned gives the car its own station back");
    otherTunes(0x1234);
    expect(!radioStationTune(0x9999) && asked() == stock && radioStationTune(0) && asked() == stock,
           "radioStationTune: a failed tune leaves another plugin's tune, and its owner, alone");
    expect(radioStationTune(0x1234) && (otherTunes(0), asked() == stock) && !radioStationTune(0x9999) && asked() == own,
           "radioStationTune: a tune over another plugin's takes it over, and a failed one then ends it");
    g_self = crt;  // now the call from ucrtbase.dll looks like a plugin's tail call: its return address is in ViceHook
    otherTunes(0x1234);
    g_self = hook;
    expect(asked() == stock && radioStationTune(0) && asked() == own,
           "radioStationTune: a tail call counts as the running script's plugin");
    otherTunes(0);
    g_current = nullptr;
    for (EnginePattern p : {P_RADIO_MANAGER, P_RADIO_BUILD, P_RADIO_EMITTER}) at(p, nullptr);
}

// A plugin's station on made-up radio structures: radioStationIcon changes the icon of that station and nothing else.
void radioIconTests() {
    constexpr uint32_t kSymphonyFm = 0x52D5C2C4, kGameStation = 0x1234;
    constexpr uint64_t kSymphonyIcon = 0xAABBCCDD11223344ull, kIcon = 0x8877665544332211ull;
    static uint8_t mgr[0x980], symphony[0x660], other[0x660], symphonyRec[0x200], otherRec[0x200], made[3][0x660], code[0x20];
    static uint8_t gameList[2 * 0x18];
    static uint8_t* mgrPtr = mgr;
    static int makes;
    struct Engine {
        static uint8_t* emitter(uint8_t*) { return nullptr; }
        static void* alloc(size_t n) { return makes < 3 && n == sizeof(made[0]) ? made[makes++] : nullptr; }
        static void build(void* object, const void* record) { memcpy(static_cast<uint8_t*>(object) + 0x360, &record, 8); }
    };
    auto store = [](uint8_t* to, auto v) { memcpy(to, &v, sizeof(v)); };
    store(symphonyRec + 8, kSymphonyFm), store(otherRec + 8, kGameStation);
    store(symphony + 0x360, &symphonyRec[0]), store(other + 0x360, &otherRec[0]);
    store(gameList, kGameStation), store(gameList + 8, uint64_t{0x77});
    store(gameList + 0x18, kSymphonyFm), store(gameList + 0x20, kSymphonyIcon);
    store(mgr + 0x08, &gameList[0]), store(mgr + 0x10, uint16_t{2}), store(mgr + 0x12, uint16_t{2});
    store(mgr + 0x40, &other[0]), store(mgr + 0x48, &symphony[0]), store(mgr + 0x840, 2);
    // the two calls P_RADIO_BUILD finds: the distance to the allocator at +6, to the station's maker at +25
    store(code + 6, static_cast<int32_t>(reinterpret_cast<uint8_t*>(&Engine::alloc) - (code + 10)));
    store(code + 25, static_cast<int32_t>(reinterpret_cast<uint8_t*>(&Engine::build) - (code + 29)));
    auto at = [](EnginePattern p, void* where) { const_cast<PatternResult&>(pattern(p)).at = static_cast<uint8_t*>(where); };
    at(P_RADIO_MANAGER, &mgrPtr), at(P_RADIO_BUILD, code), at(P_RADIO_EMITTER, reinterpret_cast<void*>(&Engine::emitter));
    static Script standIn{nullptr, nullptr};
    standIn.fiber = &standIn;  // a script that may wait
    {
        OnScriptThread on;
        g_current = &standIn;
        const uint32_t a = radioStationAdd("vh_test_a", "A", nullptr), b = radioStationAdd("vh_test_b", "B", nullptr);
        auto list = [] {  // the wheel's list as it is now: its entries, 0x18 bytes each
            uint8_t* p = nullptr;
            uint16_t n = 0;
            memcpy(&p, mgr + 0x08, 8), memcpy(&n, mgr + 0x10, 2);
            return std::vector<uint8_t>(p, p + n * 0x18);
        };
        auto icon = [&](int i) { uint64_t v = 0; return memcpy(&v, list().data() + i * 0x18 + 8, 8), v; };
        const std::vector<uint8_t> first = list();
        expect(a && b && a != b && first.size() == 4 * 0x18 && !memcmp(first.data(), gameList, sizeof(gameList)) && icon(2) == kSymphonyIcon && icon(3) == kSymphonyIcon,
               "radioStationAdd: two stations after the game's own, each with Symphony FM's icon at first");
        std::vector<uint8_t> want = first;
        memcpy(want.data() + 2 * 0x18 + 8, &kIcon, 8);
        expect(radioStationIcon(a, kIcon) && list() == want, "radioStationIcon: all 64 bits of that station's icon, and no other byte of the wheel's list");
        expect(!radioStationIcon(kGameStation, 1) && !radioStationIcon(kSymphonyFm, 1) && !radioStationIcon(0x9999, 1) && !radioStationIcon(0, 1) && list() == want,
               "radioStationIcon: FALSE for the game's stations and for none, with the list as it was");
        g_current = nullptr;
        expect(!radioStationIcon(a, 1) && list() == want, "radioStationIcon: FALSE outside a script");
        g_current = &standIn;
        expect(radioStationRemove(a) && !radioStationIcon(a, 1) && list().size() == 3 * 0x18 && icon(2) == kSymphonyIcon,
               "radioStationIcon: FALSE for a station taken out, and the one that moved up keeps its icon");
        expect(radioStationIcon(b, kIcon) && icon(2) == kIcon && icon(1) == kSymphonyIcon, "radioStationIcon: finds a station that moved up in the list");
        g_current = nullptr;
        radioDrop(GetModuleHandleW(L"kernel32.dll"));
        const bool stays = list().size() == 3 * 0x18;
        radioDrop(GetModuleHandleW(nullptr));
        int32_t count = 0;
        memcpy(&count, mgr + 0x840, 4);
        expect(stays && count == 2 && list() == std::vector<uint8_t>(gameList, gameList + sizeof(gameList)),
               "radioDrop: a plugin's unload takes its own stations out, and the game's list reads as at first");
        // a plugin function that ends in the call: the return address is in ViceHook (here this program), which runs that plugin
        standIn.module = GetModuleHandleW(L"ucrtbase.dll");
        g_current = &standIn;
        const uint32_t c = radioStationAdd("vh_test_c", "C", nullptr);
        g_current = nullptr;
        const bool added = c && list().size() == 3 * 0x18;
        radioDrop(standIn.module);
        expect(added && list().size() == 2 * 0x18, "radioStationAdd: a tail call counts as the running script's plugin, so its unload takes the station out");
        radioDrop(GetModuleHandleW(nullptr));
        standIn.module = nullptr;
    }
    for (EnginePattern p : {P_RADIO_MANAGER, P_RADIO_BUILD, P_RADIO_EMITTER}) at(p, nullptr);
}

// The game's picture lookups made up: what each was asked for last.
struct PictureAsk {
    void* provider;
    uint32_t use;
    uint64_t dictionary;  // the store's key for the UI store lookup
    uint32_t texture;
    const void* rect;
    bool operator==(const PictureAsk& o) const {
        return provider == o.provider && use == o.use && dictionary == o.dictionary && texture == o.texture && rect == o.rect;
    }
} g_txdAsk, g_storeAsk;
uint8_t g_bankRecord[0x70], g_shopRecord[0x70], g_foodRecord[0x70], g_garageRecord[0x70], g_emojiRecord[0x70], g_defaultRecord[0x70];
__declspec(noinline) void* __fastcall fakeTxdImage(void* provider, uint32_t use, uint64_t dictionary, uint32_t texture, const void* rect) {
    g_txdAsk = {provider, use, dictionary, texture, rect};
    return &g_txdAsk;
}
__declspec(noinline) void* __fastcall fakeStoreImage(void* self, const uint8_t* args, uint64_t key, const void* rect) {
    g_storeAsk = {self, *reinterpret_cast<const uint32_t*>(args + 0x10), key, 0, rect};
    return &g_storeAsk;
}
__declspec(noinline) void* __fastcall fakeSpriteRecord(uint32_t sprite) {
    volatile uint32_t asked = sprite;
    switch (asked) {
        case 0x8A7166BC: return g_bankRecord;  // joaat("blip_location_bank")
        case 0xA1B2C3D4: return g_shopRecord;
        case 0xA1B2C3D5: return g_foodRecord;
        case 0x0BADF00D: return g_garageRecord;
        case 0xEFC64107: return g_emojiRecord;
        default: return g_defaultRecord;
    }
}
bool g_txdSlow;                       // the dictionary "slow" is still loading
std::vector<uint64_t> g_txdReleased;  // what SET_STREAMED_TEXTURE_DICT_AS_NO_LONGER_NEEDED got
void fakeTxdExists(NativeContext* c) { c->ret[0] = c->args[0] == ttpf::name64("mine") || c->args[0] == ttpf::name64("slow"); }
void fakeTxdLoaded(NativeContext* c) { c->ret[0] = c->args[0] == ttpf::name64("mine") || !g_txdSlow; }
void fakeTxdRelease(NativeContext* c) { g_txdReleased.push_back(c->args[0]); }

// A mod's pictures for the game's own: the swaps change the lookup of that sprite or picture only, and restoring gives it back.
void pictureSwapTests() {
    constexpr uint64_t kBlips = 0x6D1CC0F2D54799BBull, kPhoneIcon = 0x1111222233334444ull, kTile = 0x5555666677778888ull;
    constexpr uint32_t kShop = 0xA1B2C3D4, kGarage = 0x0BADF00D, kBank = 0x8A7166BC;
    constexpr uint32_t kFood = 0xA1B2C3D5, kEmoji = 0xEFC64107, kUnknown = 0x12345, kTakeaway = 0x849B1D6F, kPlain = 0x5EEDBEEF;
    const uint64_t mine = ttpf::name64("mine");
    constexpr uint32_t gold = 0x4D12DEE9, blue = 0x8A5573EA;  // joaat("gold"), joaat("blue")
    auto at = [](EnginePattern p, void* where) { const_cast<PatternResult&>(pattern(p)).at = static_cast<uint8_t*>(where); };
    void* (__fastcall *volatile txd)(void*, uint32_t, uint64_t, uint32_t, const void*) = &fakeTxdImage;
    void* (__fastcall *volatile store)(void*, const uint8_t*, uint64_t, const void*) = &fakeStoreImage;
    void* (__fastcall *volatile record)(uint32_t) = &fakeSpriteRecord;
    // the shop and the food sprite draw one picture that has neither's name; the emoji has none
    auto recordOf = [&](uint8_t* r, uint64_t d, uint32_t t) { memset(r, 0, 0x70), memcpy(r + 0x10, &d, 8), memcpy(r + 0x1C, &t, 4); };
    recordOf(g_bankRecord, kBlips, kBank), recordOf(g_shopRecord, kBlips, kTakeaway), recordOf(g_foodRecord, kBlips, kTakeaway);
    recordOf(g_garageRecord, kBlips, kGarage), recordOf(g_emojiRecord, 0, 0), recordOf(g_defaultRecord, kBlips, kPlain);
    static int provider, rect;
    alignas(8) uint8_t self[0x20] = {}, args[0x14] = {};
    void* const itsProvider = &provider;
    memcpy(self + 0x18, &itsProvider, 8), args[0x10] = 9;
    // what the game draws for a sprite: the picture its record names
    auto drawn = [&](uint32_t s) { return s == kShop || s == kFood ? kTakeaway : s; };
    auto picture = [&](uint64_t d, uint32_t t) { g_txdAsk = {}; txd(&provider, 5, d, t, &rect); return g_txdAsk; };
    auto own = [&](uint32_t s) { return picture(kBlips, drawn(s)) == PictureAsk{&provider, 5, kBlips, drawn(s), &rect}; };       // the game's own
    auto swapped = [&](uint32_t s, uint32_t t) { return picture(kBlips, drawn(s)) == PictureAsk{&provider, 5, mine, t, &rect}; };  // the mod's
    auto uiOwn = [&](uint64_t key) {
        g_txdAsk = g_storeAsk = {};
        return store(self, args, key, &rect) == &g_storeAsk && g_storeAsk == PictureAsk{self, 9, key, 0, &rect} && !g_txdAsk.dictionary;
    };
    auto uiSwapped = [&](uint64_t key, uint32_t t) {
        g_txdAsk = g_storeAsk = {};
        return store(self, args, key, &rect) == &g_txdAsk && g_txdAsk == PictureAsk{&provider, 9, mine, t, &rect} && !g_storeAsk.dictionary;
    };
    constexpr uint64_t kNatives[] = {0x883D2D2F45FE9C4Dull, 0x4B9BA7B224E42F80ull, 0xEAF6001B418DA6E2ull, 0x089D534D7DCD0C82ull};
    void (*const fakes[])(NativeContext*) = {&fakeTxdExists, &fakeNative, &fakeTxdLoaded, &fakeTxdRelease};
    for (int i = 0; i < 4; i++) g_natives[kNatives[i]] = reinterpret_cast<void*>(fakes[i]);
    MH_Initialize();
    OnScriptThread on;
    static Script standIn{nullptr, nullptr};
    g_current = &standIn;
    expect(!mapSpriteSwap(kShop, "mine", "gold") && !uiPictureSwap(kPhoneIcon, "mine", "gold"), "picture swaps: FALSE while the game's lookups aren't found");
    at(P_TXD_IMAGE, reinterpret_cast<void*>(&fakeTxdImage)), at(P_UI_STORE_IMAGE, reinterpret_cast<void*>(&fakeStoreImage));
    at(P_SPRITE_RECORD, reinterpret_cast<void*>(&fakeSpriteRecord));
    g_txdSlow = true;
    expect(!mapSpriteSwap(0, "mine", "gold") && !mapSpriteSwap(kShop, "none", "gold") && !mapSpriteSwap(kShop, nullptr, "gold") && !mapSpriteSwap(kShop, "mine", "") &&
               !mapSpriteSwap(kShop, "slow", "gold") && own(kShop),
           "mapSpriteSwap: FALSE for sprite 0, a dictionary the game hasn't or is still loading, and no texture");
    expect(!uiPictureSwap(0, "mine", "gold") && !uiPictureSwap(kTile, "none", "gold") && !uiPictureSwap(kTile, "mine", nullptr) && !uiPictureSwap(kTile, "slow", "gold") && uiOwn(kTile),
           "uiPictureSwap: FALSE for key 0, a dictionary the game hasn't or is still loading, and no texture");
    bool off = false;
    std::thread([&] { off = !mapSpriteSwap(kShop, "mine", "gold") && !uiPictureSwap(kTile, "mine", "gold"); }).join();
    expect(off && own(kShop) && uiOwn(kTile), "picture swaps: FALSE off the script thread");

    expect(mapSpriteSwap(kShop, "mine", "gold") && swapped(kShop, gold) && own(kGarage), "mapSpriteSwap: that sprite is the mod's texture, another one is still the game's");
    expect(picture(kBlips, kShop) == PictureAsk{&provider, 5, kBlips, kShop, &rect} && picture(mine, kTakeaway) == PictureAsk{&provider, 5, mine, kTakeaway, &rect},
           "mapSpriteSwap: a picture with the sprite's own name, and one of the same name in another dictionary, are left alone");
    expect(!mapSpriteSwap(kUnknown, "mine", "blue") && !mapSpriteSwap(kEmoji, "mine", "blue") && picture(kBlips, kPlain) == PictureAsk{&provider, 5, kBlips, kPlain, &rect} &&
               picture(0, 0) == PictureAsk{&provider, 5, 0, 0, &rect} && swapped(kShop, gold),
           "mapSpriteSwap: FALSE for a sprite the game doesn't have and one without a picture, and nothing changes");
    expect(mapSpriteSwap(kFood, "mine", "blue") && swapped(kShop, blue), "mapSpriteSwap: of two sprites with one picture the last swap shows");
    expect(mapSpriteSwap(kShop, "mine", "gold") && swapped(kFood, gold), "mapSpriteSwap: the first of the two swapped again is the last swap");
    mapSpriteSwap(kFood, "mine", "blue");
    mapSpriteRestore(kFood);
    expect(swapped(kShop, gold), "mapSpriteRestore: the swap before it of the same picture is back");
    mapSpriteSwap(kFood, "mine", "blue"), mapSpriteRestore(kShop);
    expect(swapped(kFood, blue), "mapSpriteRestore: an older swap of the same picture goes and the last one stays");
    mapSpriteRestore(kFood);
    expect(own(kShop) && mapSpriteSwap(kShop, "mine", "gold"), "mapSpriteRestore: with both given back the game's own picture is back");
    expect(mapSpriteSwap(kShop, "mine", "blue") && swapped(kShop, blue), "mapSpriteSwap: a second swap of the sprite takes the first one's place");
    expect(mapSpriteSwap(kGarage, "mine", "gold") && uiOwn(kPhoneIcon) && uiOwn(kTile), "mapSpriteSwap: the UI store's pictures are left alone");
    mapSpriteRestore(kShop);
    expect(own(kShop) && swapped(kGarage, gold), "mapSpriteRestore: gives that sprite back and no other");
    mapSpriteRestore(0x12345);
    expect(swapped(kGarage, gold), "mapSpriteRestore: a sprite nobody swapped changes nothing");

    expect(uiPictureSwap(kPhoneIcon, "mine", "gold") && uiSwapped(kPhoneIcon, gold) && uiOwn(kTile),
           "uiPictureSwap: that key is the mod's texture, with the store's own provider and use; another one is still the game's");
    expect(uiPictureSwap(kTile, "mine", "blue") && uiSwapped(kTile, blue), "uiPictureSwap: a second key");
    uiPictureRestore(kPhoneIcon);
    expect(uiOwn(kPhoneIcon) && uiSwapped(kTile, blue), "uiPictureRestore: gives that key back and no other");
    mapSpriteRestore(0);
    expect(own(kGarage) && uiSwapped(kTile, blue), "mapSpriteRestore: 0 gives every sprite back, and no UI picture");
    mapSpriteSwap(kShop, "mine", "gold"), uiPictureSwap(kPhoneIcon, "mine", "gold");
    uiPictureRestore(0);
    expect(uiOwn(kTile) && uiOwn(kPhoneIcon) && swapped(kShop, gold), "uiPictureRestore: 0 gives every UI picture back, and no sprite");

    // a sprite of the mod's own, its record a copy of the bank's
    const uint32_t added = mapSpriteAdd("mine", "gold");
    const auto* rec = static_cast<const uint8_t*>(record(added));
    expect(added && rec && rec != g_bankRecord && !memcmp(rec + 0x10, &mine, 8) && !memcmp(rec + 0x1C, &gold, 4) && swapped(added, gold) && record(kBank) == g_bankRecord &&
               !memcmp(g_bankRecord + 0x10, &kBlips, 8),
           "mapSpriteAdd: its record names the mod's texture, and the bank's record is as it was");
    const auto addedPicture = [&] { return picture(mine, gold); };
    expect(mapSpriteSwap(added, "mine", "blue") && addedPicture() == PictureAsk{&provider, 5, mine, blue, &rect}, "mapSpriteSwap: a sprite of mapSpriteAdd takes another picture");
    expect(mapSpriteAdd("mine", "gold") == added && addedPicture() == PictureAsk{&provider, 5, mine, gold, &rect}, "mapSpriteAdd: the same sprite again has its own picture, not the swap's");
    mapSpriteSwap(added, "mine", "blue");
    mapSpriteRestore(added);
    expect(addedPicture() == PictureAsk{&provider, 5, mine, gold, &rect}, "mapSpriteRestore: and has its own again");
    memcpy(g_bankRecord + 0x24, &kBank, 4);
    expect(!mapSpriteSwap(kGarage, "mine", "gold") && own(kGarage), "mapSpriteSwap: FALSE when the bank's record isn't laid out as expected");
    memset(g_bankRecord + 0x24, 0, 4);
    uiPictureSwap(kTile, "mine", "gold"), g_txdReleased.clear();
    picturesDrop();
    std::sort(g_txdReleased.begin(), g_txdReleased.end());
    std::vector<uint64_t> both{mine, ttpf::name64("slow")};
    std::sort(both.begin(), both.end());
    expect(own(kShop) && uiOwn(kTile) && record(added) == g_defaultRecord && g_txdReleased == both, "picturesDrop: gives all back and lets each dictionary go once");
    picturesDrop();
    expect(g_txdReleased == both, "picture swaps: a second reload has none to let go");

    g_current = nullptr;
    for (uint64_t id : kNatives) g_natives.erase(id);
    for (EnginePattern p : {P_TXD_IMAGE, P_UI_STORE_IMAGE, P_SPRITE_RECORD}) at(p, nullptr);
}

// gameState: the bits of a made-up reading, what a thread gets from a fresh one and from none, and a menu's bit. The
// natives themselves need the game.
void gameStateTests() {
    printf("\n## Is the player free (B83)\n\n");
    uint32_t known = 0;
    GameRead r;
    expect(gameStateBits(r, &known) == VH_STATE_NOT_READY && known == VH_STATE_NOT_READY,
           "game state: nothing told is not ready, and no other state is known");
    r.loading = r.fadedOut = r.fading = r.switching = r.cutscene = r.dead = r.shopMenu = r.menu = 0, r.player = 1;
    const uint32_t kTold = VH_STATE_LOADING | VH_STATE_FADED_OUT | VH_STATE_FADING | VH_STATE_SWITCHING | VH_STATE_CUTSCENE | VH_STATE_DEAD |
                           VH_STATE_SHOP_MENU | VH_STATE_MENU | VH_STATE_NOT_READY;
    expect(gameStateBits(r, &known) == 0 && known == kTold && gameStateBits(r, nullptr) == 0,
           "game state: free with the pause menu, the map and the phone left out of what is known");
    GameRead no = r;
    no.player = 0;
    expect(gameStateBits(no, nullptr) == VH_STATE_NOT_READY, "game state: no player in the world isn't free");
    no = r, no.fadedOut = no.fading = -1;
    expect(gameStateBits(no, &known) == VH_STATE_NOT_READY && !(known & (VH_STATE_FADED_OUT | VH_STATE_FADING)),
           "game state: fades that can't be told aren't free");
    no = r, no.loading = -1;
    expect(gameStateBits(no, nullptr) == VH_STATE_NOT_READY, "game state: loading that can't be told isn't free");
    static const struct { int GameRead::*field; uint32_t bit; } kEach[] = {
        {&GameRead::loading, VH_STATE_LOADING},     {&GameRead::fadedOut, VH_STATE_FADED_OUT},    {&GameRead::fading, VH_STATE_FADING},
        {&GameRead::map, VH_STATE_MAP},             {&GameRead::pauseMenu, VH_STATE_PAUSE_MENU},  {&GameRead::paused, VH_STATE_PAUSED},
        {&GameRead::switching, VH_STATE_SWITCHING}, {&GameRead::cutscene, VH_STATE_CUTSCENE},     {&GameRead::dead, VH_STATE_DEAD},
        {&GameRead::shopMenu, VH_STATE_SHOP_MENU},  {&GameRead::phone, VH_STATE_PHONE},           {&GameRead::menu, VH_STATE_MENU}};
    bool each = true;
    uint32_t last = 0;
    for (const auto& e : kEach) {
        GameRead one = r;
        one.*e.field = 1;
        each = each && gameStateBits(one, &known) == e.bit && (known & e.bit) && e.bit > last;
        last = e.bit;
    }
    expect(each && VH_STATE_NOT_READY > last, "game state: each state has its own bit, in the order to show them in");

    // Nobody has ticked here, so there is no reading yet
    expect(gameState(&known) & VH_STATE_NOT_READY && !(known & VH_STATE_CUTSCENE) && known & VH_STATE_MENU && gameStateWanted(),
           "game state: with no reading a thread is told not ready, and the tick reads from now on");
    r.cutscene = 1;
    gameStateSet(r);
    expect(gameState(&known) == VH_STATE_CUTSCENE && known == kTold, "game state: any thread gets the frame's reading");
    const int owner = inputOwnerPush(GetModuleHandleW(L"user32.dll"), "A menu", 0);
    gameStateSet(r);  // a fresh reading: a busy PC can take over 250 ms to get here
    expect(gameState(nullptr) == (VH_STATE_CUTSCENE | VH_STATE_MENU), "game state: a menu that holds the input counts at once");
    inputOwnerPop(owner);
    gameStateSet(r);
    expect(gameState(nullptr) == VH_STATE_CUTSCENE, "game state: and stops counting when it closes");
    Sleep(300);
    expect(gameState(&known) == VH_STATE_NOT_READY && !(known & VH_STATE_CUTSCENE), "game state: a reading of 300 ms ago says nothing about now");
    expect(phoneScreenState() == -1, "game state: the phone can't be told before it is watched");
}

// A pause row with no function still belongs to the plugin that added it, so its unload takes the row out.
void pauseOwnerTest() {
    pauseHooksForTest(false);  // no game here: a row waits, however long this takes
    const int id = pauseRowAdd("no function", nullptr, nullptr, nullptr);
    pauseDrop(GetModuleHandleW(L"kernel32.dll"));
    VhPauseRowInfo info;
    expect(id > 0 && pauseRowInfo(id, &info), "pause row: another plugin's unload leaves it in");
    pauseDrop(GetModuleHandleW(nullptr));
    expect(id > 0 && !pauseRowInfo(id, &info), "pause row: one with no function goes when its plugin is unloaded");
    pauseHooksForTest();
}

// The pause menu's layout file in small: a list of 7 rows, Settings the 6th, or of 8 with larp's own after it. Each row has a name, a link,
// a picture's path and a text, as the real ones do.
phonelayout::Tokens pauseLayout(int rows, const char* sixth = "PREFAB_List_Item_Settings", const char* text = "PM_INDX_SET") {
    using namespace phonelayout;
    Tokens t{{kVersion, {}, std::string("\1\0", 2)}};
    put(t, {open("UIScreen"), open("Children"), open("Item", 1), type("rage__fwuiStackPanel")});
    word(t, "Name", "SP_List");
    t.push_back(open("Children"));
    for (int i = 0; i < rows; i++) {
        const std::string n = std::to_string(i);
        put(t, {open("Item", 1), type("uiPrefab"), number(kFloat, "height", 60 + i)});
        word(t, "Link", ("to_" + n).c_str());
        word(t, "Name", i == 5 ? sixth : i == 6 && rows == 8 ? "PREFAB_List_Item_LarpSettings" : ("Row_" + n).c_str());
        put(t, {open("Children"), open("Item", 1), type("uiText")});
        word(t, "Name", "TXT_Label");
        word(t, "Text", i == 5 ? text : ("PM_INDX_" + n).c_str());
        put(t, {close(), close(), close()});
    }
    put(t, {close(), close(), close(), close()});
    return t;
}
std::vector<std::string> rowNames(const phonelayout::Tokens& t) {  // the names of the rows of the list that has Settings, in order
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i].type != phonelayout::kStruct || t[i].name != "Children") continue;
        std::vector<std::string> names;
        bool settings = false;
        for (size_t k = i + 1; k < phonelayout::past(t, i) - 1; k = phonelayout::past(t, k)) {
            const size_t n = phonelayout::child(t, k, "Name");
            names.push_back(n ? t[n + 1].value.c_str() : "");
            settings |= names.back() == pauselayout::kSettingsName;
        }
        if (settings) return names;
    }
    return {};
}
// IN edited for the slots 0 to N-1: the list has the copies after Settings, each is Settings but for its name, and taking them out gives IN again
bool copiesRight(const std::vector<uint8_t>& in, int n) {
    using namespace phonelayout;
    const int slots[] = {0, 1, 2, 3};
    std::vector<uint8_t> out, again;
    Tokens was, now;
    if (pauselayout::addRows(in.data(), in.size(), slots, n, out) || !phonelayout::read(in.data(), in.size(), was) || !phonelayout::read(out.data(), out.size(), now)) return false;
    std::vector<std::string> names = rowNames(was);
    for (int i = 0; i < n; i++) names.insert(names.begin() + 6 + i, "ViceHook_Row_" + std::to_string(i + 1));
    if (rowNames(now) != names) return false;
    size_t row = 0;  // the Settings row: the element whose own Name says so
    for (size_t i = 0; i < now.size() && !row; i++)
        if (now[i].type == kStruct && now[i].name == "Item" && child(now, i, "Name") && pauselayout::says(now, child(now, i, "Name") + 1, pauselayout::kSettingsName)) row = i;
    const size_t len = past(now, row) - row, name = child(now, row, "Name") + 1 - row;
    for (int c = 1; c <= n; c++)
        for (size_t k = 0; k < len; k++) {
            const Token &a = now[row + k], &b = now[row + c * len + k];
            if (a.type != b.type || a.name != b.name || (a.value == b.value) == (k == name)) return false;
        }
    now.erase(now.begin() + row + len, now.begin() + row + (n + 1) * len);
    return phonelayout::write(now) == in && pauselayout::addRows(out.data(), out.size(), slots, 1, again) && again.empty();  // never twice
}
// What the game's own functions stand in for: the reader is made on a stream of the file, whole or its first bytes, and keeps what it would read
struct FakeGameRead {
    int first = 4096;                // bytes in the game's buffer when the reader is made
    std::vector<uint8_t> larp;       // larp's version of the file, in a stream of its own; empty without larp
    std::vector<uint8_t> got;        // the bytes the reader gets
    bool sameStream = false, streamKept = true;
    int readers = 0;
} g_fakeRead;
void* fakeReader(void*, void* stream, void*) {
    auto& s = *static_cast<pauselayout::Stream*>(stream);
    g_fakeRead.readers++;
    if (s.filled > g_fakeRead.first) g_fakeRead.got.assign(s.buffer, s.buffer + s.filled);  // all of it is there, no refill
    return stream;
}
uint64_t fakeGameRead(void* hook, void*, const uint8_t* buf, int size, uint64_t, uint64_t) {
    const std::vector<uint8_t>& l = g_fakeRead.larp;
    std::vector<uint8_t> room(buf, buf + (size < g_fakeRead.first ? size : g_fakeRead.first));
    pauselayout::Stream s{nullptr, 7, l.empty() ? room.data() : l.data(), 0, 4, static_cast<int>(l.empty() ? room.size() : l.size()), static_cast<int>(l.empty() ? room.size() : l.size()), 0};
    const pauselayout::Stream was = s;
    g_fakeRead.got.assign(l.empty() ? buf : l.data(), l.empty() ? buf + size : l.data() + l.size());
    g_fakeRead.sameStream = reinterpret_cast<void* (*)(void*, void*, void*)>(hook)(nullptr, &s, nullptr) == &s;
    g_fakeRead.streamKept = !memcmp(&s, &was, sizeof(s));
    return 0;
}

void pauseLayoutTests(const char* realFile) {
    using namespace pauselayout;
    const std::vector<uint8_t> game = phonelayout::write(pauseLayout(7)), larp = phonelayout::write(pauseLayout(8));
    bool right = true;
    for (int n = 1; n <= 4; n++) right = right && copiesRight(game, n) && copiesRight(larp, n);
    expect(right, "pause layout: 1 to 4 rows go in after Settings, each a copy of it with only the name changed, in the game's list and in larp's");
    const int slots[] = {1, 3};
    std::vector<uint8_t> out;
    phonelayout::Tokens t;
    expect(!addRows(game.data(), game.size(), slots, 2, out) && phonelayout::read(out.data(), out.size(), t) && rowNames(t)[6] == "ViceHook_Row_2" && rowNames(t)[7] == "ViceHook_Row_4",
           "pause layout: a row is named by its slot");
    bool left = true;
    auto leaves = [&](const std::vector<uint8_t>& f) { return out.clear(), addRows(f.data(), f.size(), slots, 1, out) && out.empty(); };
    for (size_t n = 0; n < game.size(); n++) left = left && leaves({game.begin(), game.begin() + n});
    expect(left, "pause layout: a file cut short anywhere is left alone");
    phonelayout::Tokens two = pauseLayout(7), more = pauseLayout(7);
    two.insert(two.end(), more.begin(), more.end());
    expect(leaves(phonelayout::write(pauseLayout(6))) && leaves(phonelayout::write(pauseLayout(9))) && leaves(phonelayout::write(pauseLayout(7, "PREFAB_List_Item_Other"))) &&
               leaves(phonelayout::write(pauseLayout(7, "PREFAB_List_Item_Settings", "PM_INDX_OTHER"))) && leaves(phonelayout::write(two)) && leaves({'P', 'S', 'I', 'N', 0, 0}),
           "pause layout: a list of 6 or 9, another name or text, two such lists and another kind of file are left alone");

    // From the file reader's hook to the reader: without larp, with it, and rows that come and go between two openings
    pauseHooksForTest(false);
    auto opened = [&](const std::vector<uint8_t>& withLarp) {
        g_fakeRead = {}, g_fakeRead.first = 64, g_fakeRead.larp = withLarp;
        pauseReadForTest(fakeGameRead, fakeReader, game.data(), static_cast<int>(game.size()));
        phonelayout::Tokens k;
        return phonelayout::read(g_fakeRead.got.data(), g_fakeRead.got.size(), k) ? rowNames(k) : std::vector<std::string>{};
    };
    using Names = std::vector<std::string>;
    const Names gameRows = rowNames(pauseLayout(7)), larpRows = rowNames(pauseLayout(8));
    auto with = [](Names v, std::initializer_list<const char*> ours) { return v.insert(v.begin() + 6, ours.begin(), ours.end()), v; };
    bool none = opened({}) == gameRows && g_fakeRead.got == game && g_fakeRead.sameStream && g_fakeRead.streamKept;
    none = none && opened(larp) == larpRows && g_fakeRead.got == larp && g_fakeRead.sameStream && g_fakeRead.streamKept;
    expect(none, "pause layout: with no mod's row the file goes through untouched, larp's version too");
    int ids[4] = {pauseRowAdd("One", nullptr, nullptr, nullptr)};
    bool added = ids[0] > 0;
    const bool one = opened({}) == with(gameRows, {"ViceHook_Row_1"}) && !g_fakeRead.sameStream && g_fakeRead.streamKept;
    expect(one, "pause layout: without larp the game's own stream stays as it is, and its reader gets ours");
    expect(opened(larp) == with(larpRows, {"ViceHook_Row_1"}) && g_fakeRead.sameStream && !g_fakeRead.streamKept && opened(larp) == with(larpRows, {"ViceHook_Row_1"}),
           "pause layout: with larp its row stays, and the stream is still larp's, so larp can free it");
    ids[1] = pauseRowAdd("Two", nullptr, nullptr, nullptr);
    added = added && ids[1] > 0;
    bool turns = opened(larp) == with(larpRows, {"ViceHook_Row_1", "ViceHook_Row_2"});
    pauseRowRemove(ids[0]);
    turns = turns && opened({}) == with(gameRows, {"ViceHook_Row_2"});
    for (int i : {0, 2, 3}) ids[i] = pauseRowAdd("More", nullptr, nullptr, nullptr), added = added && ids[i] > 0;
    turns = turns && opened(larp) == with(larpRows, {"ViceHook_Row_1", "ViceHook_Row_2", "ViceHook_Row_3", "ViceHook_Row_4"});
    for (int id : ids) pauseRowRemove(id);
    turns = turns && opened(larp) == larpRows && opened({}) == gameRows && g_fakeRead.got == game;
    expect(turns, "pause layout: each opening has the rows there are then, added and removed, at two openings in a row");
    ids[0] = pauseRowAdd("One", nullptr, nullptr, nullptr);
    expect(added && ids[0] > 0, "pause layout: every row of this test was added");  // without one a file goes through untouched, which looks right below
    std::vector<uint8_t> odd = larp;
    odd[odd.size() / 2] ^= 0xFF, odd.resize(odd.size() - 3);
    opened(odd);
    bool safe = g_fakeRead.got == odd && g_fakeRead.sameStream && g_fakeRead.streamKept;
    odd.assign(game.begin(), game.begin() + 60), odd[40] ^= 1;  // the first bytes in the game's buffer, not as the file has them
    opened(odd);
    safe = safe && g_fakeRead.sameStream && g_fakeRead.streamKept;
    expect(safe && g_fakeRead.readers == 1, "pause layout: a version we don't know goes on to the game as it came");
    pauseRowRemove(ids[0]);
    pauseHooksForTest();

    // The game's own file, on a PC that has it: VH_PAUSE_LAYOUT is its path. It is never in the repo.
    std::vector<uint8_t> real;
    if (FILE* f = realFile ? fopen(realFile, "rb") : nullptr) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) real.insert(real.end(), b, b + n);
        fclose(f);
    }
    if (real.empty()) return void(printf("  pause layout: the game's own file is not here (VH_PAUSE_LAYOUT), so it is not tried\n"));
    std::vector<uint8_t> withLarp;  // larp's row, near enough: Settings again with another name
    const int slot = 0;
    addRows(real.data(), real.size(), &slot, 1, withLarp);
    const char ours[] = "\x0F\0\0\0ViceHook_Row_1", theirs[] = "\x1E\0\0\0PREFAB_List_Item_LarpSettings";
    const auto at = std::search(withLarp.begin(), withLarp.end(), ours, ours + sizeof(ours));
    expect(at != withLarp.end(), "pause layout, the game's own file: a row went in");
    if (at == withLarp.end()) return;
    withLarp.insert(withLarp.erase(at, at + sizeof(ours)), theirs, theirs + sizeof(theirs));
    bool all = true, cut = true;
    for (int n = 1; n <= 4; n++) all = all && copiesRight(real, n) && copiesRight(withLarp, n);
    expect(all, "pause layout, the game's own file: 1 to 4 rows go in, with 7 rows of the game's and with 8 as under larp");
    for (size_t n = 0; n < real.size(); n += 997) cut = cut && leaves({real.begin(), real.begin() + n});
    expect(cut, "pause layout, the game's own file: cut short it is left alone");
}

// The pause list as the game builds it: row widgets that each hold a text. Our rows have names of their own and the Settings row's label.
struct FakeWidget {
    alignas(8) uint8_t b[0x200] = {};
    FakeWidget* kid[12] = {};
    template <class T> T& at(size_t o) { return *reinterpret_cast<T*>(b + o); }
    void kids(int n) { at<uint32_t>(0x16C) = static_cast<uint32_t>(n), at<void*>(0x170) = kid; }
};
int g_fakeRowVt, g_fakeTextVt, g_fakePanelVt;
void* fakeIsPanel(void* w) { return *static_cast<void**>(w) == &g_fakeTextVt ? nullptr : w; }
uint32_t nameHash(std::string t, bool lower) {
    uint32_t h = 0;
    for (char c : t) h += static_cast<uint8_t>(lower ? tolower(c) : c), h += h << 10, h ^= h >> 6;
    return h += h << 3, h ^= h >> 11, h + (h << 15);
}
struct FakePauseList {
    static constexpr uint32_t kSettingsText = 0x2226FB22;  // the label of PM_INDX_SET
    FakeWidget root, holder, row[12], text[12];  // holder: what a row's +0x78 leads to in the game, with no list in it
    int n = 0;
    explicit FakePauseList(std::initializer_list<const char*> added, bool lower = true) {
        root.at<void*>(0) = &g_fakePanelVt, holder.at<uint32_t>(0x16C) = 32762;
        for (int i = 0; i < 5; i++) put(0x1000u + static_cast<uint32_t>(i), 0x2000u + static_cast<uint32_t>(i));
        put(nameHash("PREFAB_List_Item_Settings", lower), kSettingsText);
        for (const char* a : added) put(nameHash(a, lower), strncmp(a, "ViceHook", 8) ? 0x53860577 : kSettingsText);
    }
    void put(uint32_t name, uint32_t label) {
        root.kid[n] = &row[n], row[n].kid[0] = &text[n], row[n].kids(1);
        row[n].at<void*>(0x78) = &holder, row[n].at<uint32_t>(0x80) = 0xA0u + static_cast<uint32_t>(n), row[n].at<uint32_t>(0x84) = 0xB0u + static_cast<uint32_t>(n);
        row[n].at<void*>(0) = &g_fakeRowVt, text[n].at<void*>(0) = &g_fakeTextVt;
        row[n].at<uint32_t>(0x134) = name, text[n].at<uint32_t>(0x198) = label;
        root.kids(++n);
    }
    uint32_t label(int i) { return text[i].at<uint32_t>(0x198); }
    int walk() { return pauseListForTest(&root, &g_fakeRowVt, &g_fakeTextVt, fakeIsPanel); }
    int pressed(int i) { return pauseRowOfForTest(&row[i], &g_fakeRowVt); }  // whose row it is when it gets the focus
};

// N49: our rows are known by their names, whatever stands beside them in the game's list
void pauseNameTests() {
    constexpr uint32_t kOurs = 0x56485031;  // the label of slot 0
    pauseHooksForTest(false);  // no game here: the rows wait
    int ids[4];
    for (int& id : ids) id = pauseRowAdd("Row", nullptr, nullptr, nullptr);
    for (const bool lower : {true, false}) {
        FakePauseList list({"ViceHook_Row_1", "ViceHook_Row_2", "ViceHook_Row_3", "ViceHook_Row_4", "PREFAB_List_Item_LarpSettings"}, lower);
        bool each = list.walk() == 4 && list.walk() == 4;  // built just now, and seen again
        for (int i = 0; i < 4; i++) each = each && list.label(6 + i) == kOurs + i && list.pressed(6 + i) == i;
        expect(each, lower ? "pause rows: each of four rows gets its own label, and its press" : "pause rows: the names' hash as written is known too");
        expect(list.label(5) == FakePauseList::kSettingsText && list.pressed(5) == -1 && list.pressed(0) == -1 && list.label(10) == 0x53860577 && list.pressed(10) == -1 &&
                   pauseRowOfForTest(&list.text[6], &g_fakeRowVt) == -1 && pauseRowOfForTest(nullptr, &g_fakeRowVt) == -1,
               "pause rows: Settings, the game's other rows and larp's keep their labels and presses");
    }
    FakePauseList told({"ViceHook_Row_1"});
    told.walk();
    char want[96];
    snprintf(want, sizeof(want), " 56485031/%08X/000000A6/000000B6", nameHash("ViceHook_Row_1", true));
    const std::string line = pauseFocusForTest(&told.row[5], &told.row[6], &told.root, &g_fakeRowVt, &g_fakeTextVt, fakeIsPanel);
    expect(line.rfind("pauserow rows: rowgains 3 rowlosses 1 left 2226FB22 row 7 of 7: 00002000/00001000/000000A0/000000B0 ", 0) == 0 && line.size() > strlen(want) &&
               line.compare(line.size() - strlen(want), std::string::npos, want) == 0,
           "pause rows: \"pauserow rows\" gives the label, name and IDs of each row, which has the focus and which lost it");
    FakePauseList other({"ViceHook_Row_1"});
    bool none = true;  // no list yet, a row of another list, a list that can't be read
    for (void* list : {static_cast<void*>(nullptr), static_cast<void*>(&other.root), reinterpret_cast<void*>(8)})
        none = none && pauseFocusForTest(nullptr, &told.row[6], list, &g_fakeRowVt, &g_fakeTextVt, fakeIsPanel) == "pauserow rows: rowgains 3 rowlosses 0 left 00000000 row 0 of 0:";
    expect(none, "pause rows: \"pauserow rows\" tells of no list but the one the row is in");
    // The list on screen was built with four rows, and then a mod's row goes and another comes
    FakePauseList open({"ViceHook_Row_1", "ViceHook_Row_2", "ViceHook_Row_3", "ViceHook_Row_4"});
    pauseRowRemove(ids[0]);
    const bool gone = open.walk() == 3 && open.label(6) == FakePauseList::kSettingsText && open.label(7) == kOurs + 1;
    ids[0] = pauseRowAdd("Another", nullptr, nullptr, nullptr);
    expect(gone && open.walk() == 4 && open.label(6) == kOurs, "pause rows: with the menu open a row taken out takes no other row's place, and a new one gets its own");
    FakePauseList few({"ViceHook_Row_3"});  // built before the others came
    expect(few.walk() == 1 && few.label(6) == kOurs + 2 && few.pressed(6) == 2, "pause rows: a list built with one row has that one, not the first slot's");
    for (int id : ids) pauseRowRemove(id);
    expect(open.walk() == 0, "pause rows: none is left when every mod has gone");
    pauseHooksForTest();
}

void inputOwnerTests() {
    printf("\n## Input owners (B30)\n\n");
    HMODULE kerosene = GetModuleHandleW(L"kernel32.dll"), menu = GetModuleHandleW(L"user32.dll"), other = GetModuleHandleW(L"ntdll.dll");
    char name[64] = "x";
    expect(inputOwnerTop(name, sizeof(name)) == 0 && !name[0] && inputOwnersBlock() == 0 && !inputOwnerWithheld(menu),
           "input owners: none at first: the game has input, nothing blocked or held back");
    const int k = inputOwnerPush(kerosene, "Kerosene", VH_BLOCK_KEYBOARD | VH_BLOCK_MOUSE);
    const int m = inputOwnerPush(menu, "ViceMenu", VH_BLOCK_PAD_NAV);
    expect(k > 0 && m > k && inputOwnerTop(name, sizeof(name)) == m && strcmp(name, "ViceMenu") == 0 && inputOwnerIsTop(m) &&
               !inputOwnerIsTop(k) && inputOwnersBlock() == VH_BLOCK_PAD_NAV,
           "input owners: the last pushed is on top, and the game loses what it asks");
    expect(inputOwnerWithheld(kerosene) && !inputOwnerWithheld(menu) && !inputOwnerWithheld(other) && !inputOwnerWithheld(nullptr),
           "input owners: the owner under it is held back; the top one and a plugin with no owner aren't");
    expect(inputOwnerPop(m) && !inputOwnerPop(m) && inputOwnerIsTop(k) && inputOwnersBlock() == (VH_BLOCK_KEYBOARD | VH_BLOCK_MOUSE) &&
               !inputOwnerWithheld(kerosene),
           "input owners: closing the top hands input back to the one under it (popped twice: FALSE)");
    const int m2 = inputOwnerPush(menu, "ViceMenu", 0), p = inputOwnerPush(menu, "ViceMenu popup", VH_BLOCK_KEYBOARD);
    expect(inputOwnerPop(k) && inputOwnerIsTop(p) && !inputOwnerIsTop(m2) && !inputOwnerWithheld(menu),
           "input owners: one taken out from under the others; a plugin with its popup on top keeps its input (it asks inputOwnerIsTop)");
    expect(inputOwnerPush(menu, "", 0) == 0 && inputOwnerPush(menu, nullptr, 0) == 0 && inputOwnerPush(menu, std::string(101, 'a').c_str(), 0) == 0,
           "input owners: no name, or one over 100 bytes, is refused");
    inputOwnersDrop(menu);
    expect(inputOwnerTop(name, sizeof(name)) == 0, "input owners: an unloaded plugin's owners go");
    expect(!inputOwnerIsTop(0) && !inputOwnerIsTop(-1) && !inputOwnerIsTop(p) && !inputOwnerIsTop(m2), "input owners: with no owner left no id is on top, 0 and the old ones too");
    int many = 0;
    for (int i = 0; i < 70; i++) many += inputOwnerPush(other, "many", 0) > 0;
    expect(many == 64, "input owners: at most 64");
    inputOwnersDrop(other);
}

// B26: key claims. Two owners of the same keys conflict, a combo matches in any order, ViceHook's console key is
// known, the page's text lists the claims, and release and a reload's drop take claims away.
void keyClaimTests() {
    printf("\n## Key claims (B26)\n\n");
    HMODULE a = GetModuleHandleW(L"kernel32.dll"), b = GetModuleHandleW(L"user32.dll");
    const int f7[] = {VK_F7}, altP[] = {VK_MENU, 'P'}, pAlt[] = {'P', VK_MENU}, tick[] = {VK_OEM_3}, bad[] = {0x1FF};
    const int one = inputClaim(a, "plugin-a.asi", f7, 1, "spawn a car");
    const int two = inputClaim(b, nullptr, f7, 1, "open my menu");
    char with[300] = "";
    const int n2 = inputConflicts(two, with, sizeof(with));
    printf("  F7 twice: %d conflict(s): %s\n", n2, with);
    expect(one > 0 && two > one && n2 == 1 && strcmp(with, "plugin-a.asi: spawn a car") == 0,
           "key claims: a second owner of F7 conflicts with the first, by name and label");
    const int c1 = inputClaim(a, "lua:patrol", altP, 2, "duty"), c2 = inputClaim(b, "lua:other", pAlt, 2, "other duty");
    const int nc = inputConflicts(c2, with, sizeof(with));
    expect(c1 > 0 && nc == 1 && strstr(with, "lua:patrol: duty"), "key claims: Alt+P and P+Alt are the same combo");
    const int t = inputClaim(a, "plugin-a.asi", tick, 1, "my console");
    const int nt = inputConflicts(t, with, sizeof(with));
    expect(nt == 1 && strcmp(with, "ViceHook: the console") == 0, "key claims: ViceHook's console key is known");
    static char text[8192];
    inputClaimsText(text, sizeof(text));
    printf("%s", text);
    const char* f7head = "F7: spawn a car (plugin-a.asi), also ";
    const char* f7line = strstr(text, f7head);
    expect(f7line && _strnicmp(f7line + strlen(f7head), "user32.dll: open my menu\n", 25) == 0 &&
               strstr(text, "F7: open my menu (") && strstr(text, "), also plugin-a.asi: spawn a car\n") &&
               strstr(text, "Alt+P: duty (lua:patrol)") && strstr(text, "--\n`: the console (ViceHook)\nInsert: reload plugins (ViceHook)\n--\n") &&
               strstr(text, "F10: its menu (larp)\n") && strstr(text, "F10: its performance overlay (CNF)\n") && strstr(text, "F11: its settings (CNF)\n") &&
               strstr(text, "F10: its settings menu (EngineHook)\n"),
           "key claims: the page's text has each claim with who else has its keys, ViceHook's keys, then the runners'");
    consoleKeyFollow(VK_OEM_7, 0xB2);
    const int quote[] = {VK_OEM_7};
    const int same = inputClaim(nullptr, "lua:patrol", quote, 1, "whistle");
    inputClaimsText(text, sizeof(text));
    inputRelease(same);
    expect(strstr(text, "--\n\xC2\xB2: the console (ViceHook)\nInsert: reload") && strstr(text, "\xC2\xB2: whistle (lua:patrol), also ViceHook: the console\n"),
           "key claims: the console's key is named as the keyboard prints it, like \xC2\xB2 on a French one");
    consoleKeyFollow(VK_OEM_3, L'`');
    inputRelease(0), inputRelease(-1), inputRelease(999999);
    expect(inputConflicts(two, with, sizeof(with)) == 1 && inputConflicts(c2, nullptr, 0) == 1, "key claims: releasing an id nobody has takes no claim away");
    inputRelease(one);
    inputRelease(one);
    expect(inputConflicts(two, with, sizeof(with)) == 0 && inputConflicts(one, with, sizeof(with)) == -1,
           "key claims: a released claim conflicts with nothing and is gone, and releasing it again takes no other one away");
    inputClaimsDrop(b);
    expect(inputConflicts(two, nullptr, 0) == -1 && inputConflicts(c2, nullptr, 0) == -1 && inputConflicts(c1, nullptr, 0) == 0,
           "key claims: a reload drops the unloaded module's claims only");
    expect(!inputClaim(a, "x", bad, 1, "bad") && !inputClaim(a, "x", f7, 0, "none") && !inputClaim(a, "x", nullptr, 1, "null"),
           "key claims: a key past 254, no keys and null are refused");
    inputClaimsDrop(a);
}

// A script that doesn't wait: named at 2 s, 15 s and 25 s, once each per run, with the time left before the game's own
// watchdog ends it 30 s after its last frame (B50)
// B90: the last removal and the give-back of a catalogue table, and the checks right before a swap, on a made-up catalogue: HOLDER is the game's global, a table object has its array at +0x58, the count at +0x60 and the capacity
// at +0x62, a row is 8 bytes (key, value).
struct FakeTable {
    alignas(8) uint8_t mgr[0x80] = {};
    void put(uint8_t* base, uint16_t count, uint16_t cap) { memcpy(mgr + 0x58, &base, 8), memcpy(mgr + 0x60, &count, 2), memcpy(mgr + 0x62, &cap, 2); }
    uint8_t* base() const { uint8_t* b; return memcpy(&b, mgr + 0x58, 8), b; }
    uint16_t count() const { uint16_t n; return memcpy(&n, mgr + 0x60, 2), n; }
    uint16_t cap() const { uint16_t n; return memcpy(&n, mgr + 0x62, 2), n; }
    bool is(const uint8_t* b, uint16_t n, uint16_t c) const { return base() == b && count() == n && cap() == c; }
};
FakeTable g_fake, g_fakeNew;
uint8_t* g_fakeHolder;
int g_fakeWaits, g_fakeAddWaits;
bool g_fakeReady = true;
struct { uint8_t* base; uint16_t count, cap; } g_fakeSeen;  // what was in during the wait

// itemInfoAdd and itemInfoRemove themselves, with a made-up catalogue at the addresses the patterns would have found
uint8_t* g_catalog[0x1A0];  // the item table's global is at +0xC80
uint8_t* fakeItemLookup(uint8_t* mgr, uint32_t key) {
    uint8_t* base;
    uint16_t n;
    memcpy(&base, mgr + 0x58, 8), memcpy(&n, mgr + 0x60, 2);
    for (uint16_t i = 0; i < n; i++)
        if (uint32_t k; memcpy(&k, base + i * 0x68, 4), k == key) return base + i * 0x68 + 8;
    return nullptr;
}
bool fakeCatalogReady(uint8_t* root) { return g_fakeReady && root == reinterpret_cast<uint8_t*>(g_catalog); }
// speechRead (N50): the four objects are separate memory, as in the game, and the "game's calls" check what they are given.
namespace speechtest {
uint8_t g_ped[0x100], g_entity[0x40], g_sound[0x300], g_wave[0xB00], g_next[0xB00];
int g_calls, g_changes, g_length, g_position;
bool g_hasEntity, g_hasSound, g_plays, g_fault, g_wrong;
uint8_t* g_goes;  // a wave that is freed while it is read
void* entity(uint32_t id) {
    g_calls++;
    if (id != 0x60007) g_wrong = true;
    if (g_fault) *static_cast<volatile int*>(nullptr) = 1;
    return g_hasEntity ? g_entity : nullptr;
}
const uint8_t* sound(void* speech, int preparing) {
    if (speech != g_entity || preparing) g_wrong = true;
    return g_hasSound ? g_sound : nullptr;
}
bool times(const uint8_t* s, int* length, int* position) {
    if (s != g_sound) g_wrong = true;
    if (g_changes) {  // the next line starts while this one is read
        g_changes--;
        uint64_t handle;
        memcpy(&handle, g_wave + 0x1C8, 8), handle++;
        memcpy(g_wave + 0x1C8, &handle, 8);
    }
    if (g_goes) VirtualFree(g_goes, 0, MEM_RELEASE);
    g_goes = nullptr;
    *length = g_length, *position = g_position;
    return g_plays;
}
uint32_t joaat(const char* text, bool finish) {
    uint32_t h = 0;
    for (; *text; text++) h += static_cast<uint8_t>(*text), h += h << 10, h ^= h >> 6;
    if (finish) h += h << 3, h ^= h >> 11, h += h << 15;
    return h;
}
}  // namespace speechtest
void speechTests() {
    using namespace speechtest;
    auto put32 = [](uint8_t* p, uint32_t v) { memcpy(p, &v, 4); };
    auto put64 = [](uint8_t* p, uint64_t v) { memcpy(p, &v, 8); };
    const SpeechCalls calls{entity, sound, times};
    VhPedSpeech s{};
    put32(g_ped + 0x9C, 0x60007);
    expect(speechRead(g_ped, calls, &s) == 0, "speech: a ped with no speech entity is silent");
    g_hasEntity = true;
    expect(speechRead(g_ped, calls, &s) == 0, "speech: a ped with no speech sound is silent");
    g_hasSound = true;
    expect(speechRead(g_ped, calls, &s) == 0, "speech: a sound without a wave is silence");
    put64(g_sound + 0x1C8, reinterpret_cast<uint64_t>(g_wave));
    g_length = g_position = -1;
    expect(speechRead(g_ped, calls, &s) == 0, "speech: a sound that doesn't play is silence");
    g_plays = true, g_length = 1800, g_position = 350;
    put64(g_wave + 0x1C8, 0x1122334455667788ull);
    put32(g_wave + 0xA30, 0xAAAA0001), put32(g_wave + 0xA38, 0xBBBB0002), put32(g_wave + 0xA3C, joaat("generic_hi", false));
    const int talks = speechRead(g_ped, calls, &s);
    expect(talks == 1 && s.line == joaat("generic_hi", true) && s.line == 0x125114D5 && s.recording == 0xBBBB0002 && s.voice == 0xAAAA0001 && s.play == 0x55667788 && s.position == 350 && s.length == 1800,
           "speech: a talking ped's line, recording, voice, play, position and length");
    g_position = 0;
    expect(speechRead(g_ped, calls, &s) == 1 && s.position == 0, "speech: a line that is about to be heard counts, at 0 ms");
    g_length = 0;
    expect(speechRead(g_ped, calls, &s) == 0, "speech: a line with no length is silence");
    g_length = 1800, g_changes = 1, g_calls = 0;
    expect(speechRead(g_ped, calls, &s) == 1 && g_calls == 2 && s.play == 0x55667789, "speech: a line that changed while it was read is read again");
    g_changes = 100, g_calls = 0, s = {};
    expect(speechRead(g_ped, calls, &s) == 0 && g_calls == 3 && !s.line && !s.length, "speech: one that keeps changing gives nothing after three tries");
    g_changes = 0, g_calls = 0;
    g_goes = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    put64(g_sound + 0x1C8, reinterpret_cast<uint64_t>(g_goes));
    expect(speechRead(g_ped, calls, &s) == 0 && g_calls == 3 && !g_goes && !s.line, "speech: a wave that is freed under the read means the line changed, not that a call faulted");
    put64(g_sound + 0x1C8, reinterpret_cast<uint64_t>(g_wave)), g_calls = 0;
    expect(speechRead(g_ped, calls, &s) == 1 && g_calls == 1, "speech: and the next line is read again");
    s = {}, g_calls = 0;
    put32(g_ped + 0x9C, 0x40007);
    expect(speechRead(g_ped, calls, &s) == -1 && g_calls == 0, "speech: a car is no ped, and none of the game's calls is made for it");
    put32(g_ped + 0x9C, 0x60007);
    g_fault = true;
    expect(speechRead(g_ped, calls, &s) == -2, "speech: a fault in one of the game's calls is caught");
    g_fault = false;
    expect(!g_wrong, "speech: each of the game's calls got the object the one before gave, and no line that is still being prepared was asked for");
    s.line = 5;
    expect(pedSpeech(Ped{}, nullptr) == -1 && pedSpeech(Ped{}, &s) == -1 && !s.line, "speech: no place for the answer, or no ped, is refused and leaves nothing behind");
}

void itemCopyTests() {
    OnScriptThread on;
    const EnginePattern used[] = {P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR, P_CATALOG_READY, P_ITEM_CAPACITY};
    void* const at[] = {reinterpret_cast<void*>(&fakeItemLookup), &g_catalog[0xC80 / 8], reinterpret_cast<void*>(&fakeCatalogReady), &g_catalog[0]};
    PatternResult was[4];
    for (int i = 0; i < 4; i++) {
        PatternResult& p = const_cast<PatternResult&>(pattern(used[i]));
        was[i] = p, p.at = static_cast<uint8_t*>(at[i]);
    }
    static uint8_t rows[2 * 0x68];
    const uint32_t keys[2] = {100, 200};
    for (int i = 0; i < 2; i++) memset(rows + i * 0x68, 0x11 * (i + 1), 0x68), memcpy(rows + i * 0x68, &keys[i], 4), memcpy(rows + i * 0x68 + 0x10, &keys[i], 4);
    g_fake.put(rows, 2, 2), g_catalog[0xC80 / 8] = g_fake.mgr;
    auto is = [](uint32_t key, uint8_t fill) {  // the row of KEY: both hashes are its own, the rest is FILL
        const uint8_t* info = fakeItemLookup(g_fake.mgr, key);
        uint32_t k = 0;
        if (info) memcpy(&k, info + 8, 4);
        return info && k == key && info[-4] == fill && info[0x5F] == fill;
    };
    expect(itemInfoAdd(150, 100) && itemInfoAdd(170, 150) && g_fake.count() == 4 && is(150, 0x11) && is(170, 0x11), "B90: an item copied from an added one is in");
    expect(itemInfoRemove(150) && !itemInfoHas(150) && is(170, 0x11), "B90: it stays whole when the one it was copied from is taken out");
    expect(itemInfoAdd(180, 200) && is(170, 0x11) && is(180, 0x22) && g_fake.count() == 4, "B90: and the next add goes through");
    expect(itemInfoRemove(180) && itemInfoRemove(170) && g_fake.count() == 2 && !g_fake.cap() && g_fake.base() != rows && is(100, 0x11) && is(200, 0x22) && !itemInfoRemove(170),
           "B90: with the last one out a copy of the game's own rows is in");
    void (*const realWait)() = std::exchange(g_swapWait, [] { g_fakeWaits++; });
    g_fakeWaits = 0;
    expect(itemInfoAdd(150, 100) && !g_fakeWaits && is(150, 0x11) && g_fake.count() == 3, "B90: the next item goes in with no wait");
    g_swapWait = realWait;
    itemInfoDrop();
    expect(g_fake.is(rows, 2, 2) && !itemInfoHas(150), "B90: a plugin reload gives the game's own table back");
    // the first add stopped after the clean copy went in: the catalogue starts to load during the wait
    g_swapWait = [] { g_fakeReady = false; };
    expect(!itemInfoAdd(150, 100) && !itemInfoHas(150) && g_fake.count() == 2 && !g_fake.cap() && g_fake.base() != rows && is(100, 0x11) && is(200, 0x22), "B90: a first item stopped during its wait is not in, and the game's items are");
    g_swapWait = realWait;
    expect(!itemInfoAdd(150, 100) && !itemInfoRemove(150), "B90: it can't be added while the catalogue loads, and there is nothing to take out");
    g_fakeReady = true;
    expect(itemInfoAdd(150, 100) && is(150, 0x11) && g_fake.count() == 3, "B90: it goes in once the catalogue is loaded");
    itemInfoDrop();
    expect(g_fake.is(rows, 2, 2), "B90: and a reload gives the game's own table back after that too");
    g_swapWait = [] { g_fakeReady = false; };
    expect(!itemInfoAdd(150, 100) && g_fake.base() != rows, "B90: a first item is stopped again");
    g_swapWait = realWait, g_fakeReady = true;
    itemInfoDrop();
    expect(g_fake.is(rows, 2, 2), "B90: a reload right after a stopped add gives the game's own table back");
    expect(itemInfoAdd(150, 100) && itemInfoRemove(150) && g_fake.base() != rows, "B90: an item was in and is out");
    itemInfoDrop();
    expect(g_fake.is(rows, 2, 2), "B90: a reload with none in gives the game's own table back");
    for (int i = 0; i < 4; i++) const_cast<PatternResult&>(pattern(used[i])) = was[i];
}

void tableBackTests() {
    constexpr uint32_t kRow = 8;
    const CatalogReadyFn yes = [](uint8_t*) { return true; }, no = [](uint8_t*) { return false; }, yesNow = [](uint8_t*) { return g_fakeReady; };
    uint8_t root[8] = {};
    uint32_t game[3][2] = {{10, 1}, {20, 2}, {30, 3}}, fresh[2][2] = {{10, 7}, {40, 8}};
    uint8_t *own = reinterpret_cast<uint8_t*>(game), *other = reinterpret_cast<uint8_t*>(fresh);
    auto row = [&](uint32_t key, uint32_t value) {
        TableRow r{key, std::vector<uint8_t>(kRow)};
        memcpy(r.bytes.data(), &key, 4), memcpy(r.bytes.data() + 4, &value, 4);
        return r;
    };
    auto holds = [](const uint8_t* arr, std::initializer_list<uint32_t> want) { return arr && !memcmp(arr, want.begin(), want.size() * 4); };
    void (*const realWait)() = g_swapWait;
    const auto look = [] { g_fakeWaits++, g_fakeSeen = {g_fake.base(), g_fake.count(), g_fake.cap()}; };
    TableSwap s;
    auto start = [&] {
        g_fake.put(own, 3, 5), g_fakeHolder = g_fake.mgr, g_fakeWaits = 0, g_fakeSeen = {}, g_swapWait = look;
        s = TableSwap{"item", 0x58, 0x60, 0x62};
    };
    const auto addLook = [] { g_fakeAddWaits++, g_fakeSeen = {g_fake.base(), g_fake.count(), g_fake.cap()}; };
    auto add = [&](std::vector<TableRow> rows, void (*wait)() = nullptr) {  // as itemInfoAdd does it; WAIT is called in place of the first add's wait
        uint16_t n = 0;
        uint8_t* mgr = swapManager(&g_fakeHolder);
        if (!swapBeginAt(s, mgr, yes, root).empty()) return false;
        uint8_t* arr = tableMerge(s.origBase, s.origCount, kRow, std::move(rows), 8, &n);
        void (*const was)() = std::exchange(g_swapWait, wait ? wait : +addLook);
        const bool in = arr && swapPutAt(s, &g_fakeHolder, mgr, arr, n, true, kRow, yesNow, root).empty();
        g_swapWait = was;
        return in;
    };
    auto out = [&] { return swapOut(s, &g_fakeHolder, g_fake.mgr, kRow); };    // the last one is taken out
    auto back = [&] { return swapBack(s, &g_fakeHolder, g_fake.mgr, kRow); };  // a plugin reload

    uint16_t n = 0;
    expect(holds(tableMerge(own, 3, kRow, {row(25, 9), row(5, 4), row(35, 6)}, 2, &n), {5, 4, 10, 1, 20, 2, 25, 9, 30, 3, 35, 6, 35, 6, 35, 6}) && n == 6, "B90: a merged table has the added rows by their keys, and its last row again in the spare ones");
    // 25 is a copy of 5, an added row. 5 is taken out: 25 keeps its bytes
    expect(holds(tableMerge(own, 3, kRow, {row(25, 4)}, 1, &n), {10, 1, 20, 2, 25, 4, 30, 3, 30, 3}) && n == 4, "B90: a kept row needs nothing of the row it was copied from");
    std::vector<uint8_t> big(0xFFFFu * kRow);
    expect(!tableMerge(big.data(), 0xFFFF, kRow, {row(1, 1)}, 1, &n) && !tableMerge(nullptr, 3, kRow, {}, 1, &n), "B90: no table over 65,535 rows, and none from rows that can't be read");

    // the last one out: a clean copy with spare rows, which stays in, and no wait. A reload gives the game's own array back after a wait
    start();
    expect(add({row(15, 9), row(25, 9)}) && g_fake.count() == 5 && g_fake.cap() == 0, "B90: two rows are in");
    expect(out().empty() && g_fake.is(s.clean, 3, 0) && s.ours == s.clean && s.clean != own && !g_fakeWaits, "B90: the last one out: a clean copy is in with the game's count, and there is no wait");
    expect(holds(g_fake.base(), {10, 1, 20, 2, 30, 3, 30, 3, 30, 3}), "B90: it has the game's rows, then the last one again, so a reader with the old count finds whole rows");
    const uint8_t* clean = s.clean;
    g_fakeAddWaits = 0;
    expect(add({row(15, 9)}) && !g_fakeAddWaits && g_fake.count() == 4 && g_fake.base() != clean && out().empty() && g_fake.is(clean, 3, 0) && !g_fakeWaits, "B90: the next add grows from it with no wait, and the same copy goes in again");
    expect(back().empty() && g_fake.is(own, 3, 5) && !s.ours && g_fakeWaits == 1 && g_fakeSeen.base == clean && g_fakeSeen.count == 3 && !g_fakeSeen.cap,
           "B90: a reload with the clean copy in gives the game's own array, count and capacity back after one wait");
    expect(add({row(15, 9)}) && back().empty() && g_fake.is(own, 3, 5) && !s.ours && s.clean == clean && g_fakeWaits == 2 && g_fakeSeen.base == clean && g_fakeSeen.count == 3 && !g_fakeSeen.cap,
           "B90: a reload with a row in puts the clean copy in for the wait, then the game's own array, count and capacity");
    game[1][1] = 22;
    expect(add({row(15, 9)}) && out().empty() && s.clean != clean && holds(s.clean, {10, 1, 20, 22, 30, 3}) && g_fake.is(s.clean, 3, 0), "B90: a new clean copy once the game's rows changed");
    game[1][1] = 2;
    expect(back().empty() && g_fake.is(own, 3, 5) && g_fakeWaits == 3, "B90: and the game's own array still goes back");
    expect(!out().empty() && !back().empty() && g_fake.is(own, 3, 5) && g_fakeWaits == 3, "B90: nothing to take out or give back when nothing of ours is in");

    // the first add: the clean copy with the game's count goes in, and the bigger table after the wait
    start(), g_fakeAddWaits = 0;
    expect(add({row(15, 9)}) && g_fakeAddWaits == 1 && g_fakeSeen.base == s.clean && g_fakeSeen.base != own && g_fakeSeen.count == 3 && !g_fakeSeen.cap && holds(s.clean, {10, 1, 20, 2, 30, 3, 30, 3, 30, 3}),
           "B90: a first add waits with a clean copy in: the game's rows and count, and the last row again after them for a reader that takes the new count");
    expect(g_fake.base() == s.ours && s.ours != s.clean && g_fake.count() == 4 && !g_fake.cap() && holds(g_fake.base(), {10, 1, 15, 9, 20, 2, 30, 3, 30, 3}), "B90: then the bigger table is in");
    expect(add({row(15, 9), row(25, 9)}) && g_fakeAddWaits == 1 && g_fake.count() == 5, "B90: a second add needs no wait: our table has spare rows");
    clean = s.clean;
    expect(back().empty() && add({row(15, 9)}) && g_fakeAddWaits == 2 && s.clean == clean && back().empty() && g_fake.is(own, 3, 5), "B90: a first add after a reload waits again, with the same clean copy");
    // the game's own item array is full (27,114 records, room for 27,114, seen on 1.0.2.1). Here the memory right after the last row can't be read, so a read past the end fails.
    start(), g_fakeAddWaits = 0;
    auto* pages = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x2000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    DWORD old = 0;
    expect(pages && VirtualProtect(pages + 0x1000, 0x1000, PAGE_NOACCESS, &old), "B90: a page that can't be read is behind the full table");
    if (pages) {
        uint8_t* full = pages + 0x1000 - 3 * kRow;
        memcpy(full, own, 3 * kRow), g_fake.put(full, 3, 3);
        expect(add({row(35, 9)}) && g_fakeAddWaits == 1 && g_fakeSeen.base == s.clean && g_fakeSeen.count == 3 && !g_fakeSeen.cap && holds(s.clean, {10, 1, 20, 2, 30, 3, 30, 3, 30, 3}),
               "B90: a first add to a full table waits with the clean copy in, and the count is still the game's");
        expect(g_fake.count() == 4 && !g_fake.cap() && g_fake.base() != full && holds(g_fake.base(), {10, 1, 20, 2, 30, 3, 35, 9, 35, 9}), "B90: then the bigger table is in, with the new row last");
        clean = s.clean;
        expect(back().empty() && g_fakeWaits == 1 && s.clean == clean && g_fakeSeen.base == clean && g_fake.is(full, 3, 3), "B90: the full table goes back with its own count and capacity, after the same clean copy");
        expect(add({row(35, 9)}) && VirtualProtect(pages, 0x1000, PAGE_NOACCESS, &old) && out().empty() && g_fake.is(full, 3, 3) && !s.ours && g_fakeWaits == 1,
               "B90: when no clean copy can be made, the last one out puts the game's own table back at once");
        VirtualFree(pages, 0, MEM_RELEASE);
    }
    // what can happen during that wait
    start();
    expect(!add({row(15, 9)}, [] { g_fakeHolder = g_fakeNew.mgr; }) && g_fake.is(s.clean, 3, 0) && !s.ours && !s.origBase, "B90: a table object replaced during a first add's wait: nothing more is written");
    start();
    g_fakeNew.put(other, 2, 2);
    expect(!add({row(15, 9)}, [] { g_fake.put(g_fakeNew.base(), 2, 2); }) && g_fake.is(other, 2, 2) && !s.ours, "B90: a new array in the same table object during it is left alone");
    start();
    expect(!add({row(15, 9)}, [] { g_fakeReady = false; }) && g_fake.is(s.clean, 3, 0) && s.ours == s.clean, "B90: the catalogue starts to load during it: the bigger table stays out");
    g_fakeReady = true, g_fakeAddWaits = 0;
    expect(add({row(15, 9)}) && !g_fakeAddWaits && g_fake.count() == 4 && g_fake.base() != s.clean, "B90: the next add grows from the clean copy at once");
    expect(back().empty() && g_fake.is(own, 3, 5), "B90: and the game's own table still goes back");
    start();
    expect(!add({row(15, 9)}, [] { g_fake.put(g_fake.base(), 2, 0); }) && g_fake.is(s.clean, 2, 0) && !add({row(15, 9)}) && g_fake.is(s.clean, 2, 0), "B90: a count changed during it is left as it is, and no later add writes");
    expect(back().empty() && g_fake.is(own, 3, 5), "B90: and a reload of the plugins gives the game's own table back");
    // what can happen while the clean copy stays in after the last removal
    start();
    expect(add({row(15, 9)}) && out().empty(), "B90: the last one is out");
    g_fake.put(s.clean, 4, 0);
    expect(!add({row(15, 9)}) && g_fake.is(s.clean, 4, 0) && back().empty() && g_fake.is(own, 3, 5), "B90: something else adds to the clean copy: no later add writes, and a reload gives the game's own table back");
    start();
    expect(add({row(15, 9)}) && out().empty(), "B90: the last one is out again");
    g_fake.put(other, 2, 2);
    expect(back().empty() && g_fake.is(other, 2, 2) && !s.ours && !g_fakeWaits, "B90: the game loads a new array over the clean copy: a reload leaves it alone");
    start(), g_fakeAddWaits = 0;
    expect(add({row(15, 9)}) && out().empty(), "B90: the last one is out once more");
    g_fake.put(other, 2, 2);
    expect(add({row(15, 9)}) && g_fakeAddWaits == 2 && g_fake.count() == 3 && holds(g_fake.base(), {10, 7, 15, 9, 40, 8}) && back().empty() && g_fake.is(other, 2, 2),
           "B90: and an add starts from the new array, with a wait");

    // something else changed the row count
    start();
    expect(add({row(15, 9)}) && g_fake.count() == 4, "B90: one row is in");
    uint8_t* ours = g_fake.base();
    g_fake.put(ours, 5, 0);
    expect(!add({row(15, 9), row(25, 9)}) && g_fake.is(ours, 5, 0), "B90: no add when something else changed the count, and nothing is written");
    expect(swapPutAt(s, &g_fakeHolder, g_fake.mgr, own, 3, false, kRow, nullptr, nullptr).find("something else changed the item table: it has 5 records, and it had 4") == 0 && g_fake.is(ours, 5, 0),
           "B90: no smaller table either, and the reason has both counts");
    expect(out().find("something else changed") == 0 && g_fake.is(ours, 5, 0) && !g_fakeWaits, "B90: the last one stays in too");
    expect(back().empty() && g_fake.is(own, 3, 5), "B90: a reload still gives the game's own table back");
    start();
    expect(swapBeginAt(s, g_fake.mgr, yes, root).empty(), "B90: an add began");
    g_fake.put(own, 2, 5);
    expect(!swapPutAt(s, &g_fakeHolder, g_fake.mgr, other, 4, true, kRow, yes, root).empty() && g_fake.is(own, 2, 5), "B90: a first add whose table lost a row meanwhile writes nothing");

    // the game loads its catalogue again: a new table object, and the old one is freed
    start();
    expect(swapBeginAt(s, g_fake.mgr, yes, root).empty(), "B90: an add began before the reload");
    g_fakeNew.put(other, 2, 2), g_fakeHolder = g_fakeNew.mgr;
    expect(swapPutAt(s, &g_fakeHolder, g_fake.mgr, own, 4, true, kRow, yes, root).find("loaded its item catalogue again") != std::string::npos && g_fake.is(own, 3, 5) && g_fakeNew.is(other, 2, 2),
           "B90: a table object replaced while the new array was made: neither is written");
    g_fakeHolder = g_fake.mgr;
    expect(swapPutAt(s, &g_fakeHolder, g_fake.mgr, other, 4, true, kRow, no, root).find("loading again") != std::string::npos && g_fake.is(own, 3, 5), "B90: an add asks again whether the catalogue is loaded");
    expect(add({row(15, 9)}), "B90: a row is in before the reload");
    ours = g_fake.base(), g_fakeHolder = g_fakeNew.mgr;
    expect(!swapPutAt(s, &g_fakeHolder, g_fake.mgr, own, 3, false, kRow, nullptr, nullptr).empty() && !out().empty() && g_fake.is(ours, 4, 0) && !g_fakeWaits, "B90: no removal writes to the old table object");
    g_fakeHolder = nullptr;
    expect(!back().empty() && g_fake.is(ours, 4, 0), "B90: nor does a reload of the plugins, with no table object there");
    // the same during the wait
    g_fakeHolder = g_fake.mgr;
    g_swapWait = [] { g_fakeWaits++, g_fakeHolder = g_fakeNew.mgr; };
    expect(back().empty() && g_fakeWaits == 1 && g_fake.is(s.clean, 3, 0) && g_fakeNew.is(other, 2, 2) && !s.ours && !s.origBase, "B90: replaced during the wait: nothing more is written, and the saved values are forgotten");
    start();
    g_swapWait = [] { g_fake.put(g_fakeNew.base(), 2, 2); };
    expect(add({row(15, 9)}) && back().empty() && g_fake.is(other, 2, 2) && !s.ours, "B90: a new array in the same table object during the wait is left alone");
    start();
    expect(add({row(15, 9)}), "B90: a row is in");
    g_fake.put(other, 2, 2);
    expect(back().empty() && g_fake.is(other, 2, 2) && !s.ours && !g_fakeWaits, "B90: a reload leaves a table the game loaded alone");

    start();
    expect(add({row(15, 9)}) && swapSizes(s) == "the game's own item table has 3 records and room for 5" && swapSizes(s).empty(), "B90: the game's own count and capacity are told once");
    expect(back().empty() && add({row(15, 9)}) && swapSizes(s).empty(), "B90: and not again after a give-back");
    g_swapWait = realWait;
    LARGE_INTEGER hz, from, to;
    QueryPerformanceFrequency(&hz), QueryPerformanceCounter(&from);
    const bool gone = back().empty() && g_fake.is(own, 3, 5);
    QueryPerformanceCounter(&to);
    const double ms = 1000.0 * static_cast<double>(to.QuadPart - from.QuadPart) / static_cast<double>(hz.QuadPart);
    expect(gone && ms >= 2 && ms < 1000, "B90: the give-back with the real wait");
    itemCopyTests();
}

void stallTests() {
    HMODULE k = GetModuleHandleW(L"kernel32.dll");
    int st = 0;
    const std::string early = stallWarning(k, 1500, &st), first = stallWarning(k, 2100, &st), again = stallWarning(k, 9000, &st),
                      second = stallWarning(k, 15600, &st), between = stallWarning(k, 24000, &st),
                      third = stallWarning(k, 25100, &st), after = stallWarning(k, 40000, &st);
    printf("  %s\n  %s\n  %s\n", first.c_str(), second.c_str(), third.c_str());
    expect(early.empty() && _strnicmp(first.c_str(), "a script of kernel32.dll has run 2.1 s without waiting", 54) == 0 &&
               first.find("30 s after its last frame") != std::string::npos && again.empty() &&
               second.find("still hasn't waited after 15.6 s: the game ends itself in about 14 s") != std::string::npos &&
               between.empty() && third.find("after 25.1 s: the game ends itself in about 5 s") != std::string::npos &&
               after.empty(),
           "a script that doesn't wait is named in the log at 2 s, 15 s and 25 s, once each, with the time left");
}

// src/bonetable.h with made-up skeletons: what pedBonesSet writes and what the pose hooks read of it.
static void boneTableTests() {
    static BoneTable table;
    struct Made : BoneLookup {
        std::map<uint64_t, const void*> peds;  // a ped's skeleton, null: none now. A ped that isn't in here is gone
        uint64_t shape = 1;
        uint8_t rows[1024] = {};  // a bone's record is the byte at its tag
        void* entity(const Entity& ped) override {
            const auto it = peds.find(ped.a);
            return it == peds.end() ? nullptr : &it->second;
        }
        const void* skeleton(void* at, uint64_t* s) override { return *s = shape, *static_cast<const void**>(at); }
        const void* record(const Entity&, const void*, int tag) override { return tag < 1000 ? rows + tag : nullptr; }
    };
    static Made look;
    static int skelA, skelB, skelC;
    const HMODULE one = reinterpret_cast<HMODULE>(0x1000ull), two = reinterpret_cast<HMODULE>(0x2000ull);
    const Ped a{1, 1}, b{2, 1};
    look.peds[a.a] = &skelA, look.peds[b.a] = &skelB;
    auto turns = [&](int first, int n, float x) {  // N bones from tag FIRST, each turned by X
        std::vector<BoneChange> c(n);
        for (int i = 0; i < n; i++) c[i].tag = first + i, c[i].set = kBoneRot, c[i].q[0] = x, c[i].record = look.rows + first + i;
        return c;
    };
    auto put = [&](Ped ped, const void* skel, std::vector<BoneChange>& c, HMODULE owner) {
        return table.apply(ped, skel, look.shape, c.data(), static_cast<int>(c.size()), owner);
    };
    auto shown = [&](const void* skel) {  // the bones the pose hook would find for SKEL
        std::vector<BoneView::Bone> out;
        int view = 0;
        const BoneView::Group* g = nullptr;
        if (const BoneView* v = table.acquire(skel, &view, &g)) {
            out.assign(v->bones + g->first, v->bones + g->first + g->count);
            table.release(view);
        }
        return out;
    };

    expect(table.used() == 0 && shown(&skelA).empty(), "bone table: empty, no skeleton has an entry");
    auto many = turns(1, 300, 0.25f), others = turns(1, 212, 0.5f);
    const int manyDone = put(a, &skelA, many, one), othersDone = put(b, &skelB, others, one);
    auto seenA = shown(&skelA), seenB = shown(&skelB);
    const bool sorted = std::is_sorted(seenA.begin(), seenA.end(), [](const auto& x, const auto& y) { return x.record < y.record; });
    const bool ownA = std::all_of(seenA.begin(), seenA.end(), [](const auto& x) { return x.q[0] == 0.25f && x.parts == kBoneRot; }),
               ownB = std::all_of(seenB.begin(), seenB.end(), [](const auto& x) { return x.q[0] == 0.5f; });
    expect(manyDone == 300 && othersDone == 212 && table.used() == kMaxBones && seenA.size() == 300 && seenB.size() == 212 && sorted && ownA && ownB &&
               shown(&skelC).empty(),
           "bone table: 512 bones on two skeletons, each skeleton with its own in the order of their records; another skeleton has none");
    auto mixed = turns(5, 3, 0.75f);
    mixed[1].tag = 900, mixed[1].record = look.rows + 900;
    const int mixedDone = put(a, &skelA, mixed, one);
    seenA = shown(&skelA);
    const auto at = [&](int tag) {
        const auto it = std::find_if(seenA.begin(), seenA.end(), [&](const auto& x) { return x.record == look.rows + tag; });
        return it == seenA.end() ? -1.f : it->q[0];
    };
    expect(mixedDone == 2 && mixed[0].done && !mixed[1].done && mixed[2].done && table.used() == kMaxBones && at(5) == 0.75f && at(7) == 0.75f &&
               at(6) == 0.25f && at(900) == -1.f,
           "bone table: the 513th bone is refused and marked, and the two of that call that were set already change");

    // the slot of a bone taken off is free in the next call, and a bone set again after a clear in one call stays
    std::vector<BoneChange> swap(2);
    swap[0].tag = 5, swap[0].clear = kBoneRot | kBoneXform;
    swap[1].tag = 7, swap[1].clear = kBoneRot;
    const int swapDone = put(a, &skelA, swap, one);
    auto fresh = turns(900, 2, 1.f);
    const int freshDone = put(a, &skelA, fresh, one);
    seenA = shown(&skelA);
    expect(swapDone == 2 && freshDone == 2 && at(5) == -1.f && at(7) == -1.f && at(900) == 1.f && at(901) == 1.f && table.used() == kMaxBones,
           "bone table: two bones cleared in one call make room for two others");

    // a ped without a skeleton keeps its bones, a new model is looked at again, and a ped that is gone gives its slots back
    look.peds[a.a] = nullptr;
    table.tick(look);
    const bool away = shown(&skelA).empty() && table.used() == kMaxBones && shown(&skelB).size() == 212;
    look.peds[a.a] = &skelC, look.shape = 2;
    table.tick(look);
    const bool back = shown(&skelC).size() == 300 && shown(&skelA).empty();
    look.peds.erase(a.a);
    table.tick(look);
    const bool gone = shown(&skelC).empty() && table.used() == 212;
    look.peds[a.a] = &skelA;
    auto room = turns(1, 300, 0.25f);
    expect(away && back && gone && put(a, &skelA, room, one) == 300,
           "bone table: bones wait while their ped has no skeleton, go on with its next one, and their slots are free once the ped is gone");

    // a turn and a transform of two plugins on one bone, and what goes when one of them is switched off
    table.dropAll();
    auto turn = turns(5, 1, 0.75f);
    std::vector<BoneChange> move(1);
    move[0].tag = 5, move[0].set = kBoneXform, move[0].pos[1] = 0.5f, move[0].scale[2] = 2.f, move[0].record = look.rows + 5;
    put(a, &skelA, turn, one), put(a, &skelA, move, two);
    seenA = shown(&skelA);
    const bool both = seenA.size() == 1 && seenA[0].parts == (kBoneRot | kBoneXform) && seenA[0].pos[1] == 0.5f && seenA[0].scale[2] == 2.f && at(5) == 0.75f;
    table.dropOwner(one);
    seenA = shown(&skelA);
    const bool left = seenA.size() == 1 && seenA[0].parts == kBoneXform;
    table.dropOwner(two);
    expect(both && left && table.used() == 0 && shown(&skelA).empty(), "bone table: a plugin that is switched off loses its own part of a bone, not another's");
    auto first = turns(1, 3, 1.f), second = turns(1, 3, 1.f);
    put(a, &skelA, first, one), put(b, &skelB, second, one);
    table.clear(a, 2, kBoneXform);
    const bool kept = shown(&skelA).size() == 3;
    table.clear(a, 2, kBoneRot);
    const bool less = shown(&skelA).size() == 2;
    table.clear(a, 0, kBoneRot);
    expect(kept && less && shown(&skelA).empty() && shown(&skelB).size() == 3, "bone table: a clear takes that part of that bone, and with tag 0 of all of that ped's");

    // a pose thread that reads while a call is made sees the old bones or the new ones
    int viewOld = 0, viewNew = 0;
    const BoneView::Group *gOld = nullptr, *gNew = nullptr;
    const BoneView* vOld = table.acquire(&skelB, &viewOld, &gOld);
    auto next = turns(1, 3, 2.f);
    put(b, &skelB, next, one);
    const BoneView* vNew = table.acquire(&skelB, &viewNew, &gNew);
    auto third = turns(1, 3, 3.f), last = turns(1, 3, 4.f);
    put(b, &skelB, third, one);  // the last view that nothing reads
    put(b, &skelB, last, one);   // both others are read: the tick shows it
    const bool held = vOld && vNew && vOld->bones[gOld->first].q[0] == 1.f && vNew->bones[gNew->first].q[0] == 2.f && shown(&skelB)[0].q[0] == 3.f;
    if (vOld) table.release(viewOld);
    if (vNew) table.release(viewNew);
    table.tick(look);
    expect(held && shown(&skelB).size() == 3 && shown(&skelB)[0].q[0] == 4.f,
           "bone table: a view that is being read stays as it is, and a change that found none free shows with the next tick");
    std::atomic<bool> stop{false};
    std::atomic<int> torn{0}, reads{0};
    auto reader = [&] {
        while (!stop) {
            const auto s = shown(&skelB);
            reads++;
            if (s.size() != 40 || std::any_of(s.begin(), s.end(), [&](const auto& x) { return x.q[0] != s[0].q[0]; })) torn++;
        }
    };
    auto start = turns(1, 40, 0.f);
    put(b, &skelB, start, one);
    std::thread r1(reader), r2(reader);
    for (int i = 1; i <= 2000 || (reads < 2000 && i < 2000000); i++) {
        auto c = turns(1, 40, static_cast<float>(i));
        put(b, &skelB, c, one);
    }
    stop = true;
    r1.join(), r2.join();
    printf("  %d reads during the changes\n", reads.load());
    expect(torn == 0 && reads > 0, "bone table: two threads that read all the time never see half of a call");
    table.dropAll();
}

// src/labeltable.h: what textLabelSet writes and what the game's text lookup gets.
static void labelTableTests() {
    static LabelTable table;
    const HMODULE one = reinterpret_cast<HMODULE>(0x1000ull), two = reinterpret_cast<HMODULE>(0x2000ull);
    constexpr int kTheirs = kLabels - kLabelsKept;
    auto hash = [](int i) { return 0x10000000u + static_cast<uint32_t>(i) * 7919u; };
    auto text = [&](uint32_t h) {
        TextEntry* e = table.find(h);
        return e ? std::string(e->text.load()) : std::string("-");
    };
    auto fill = [&](int from, int n, HMODULE owner, bool own) {  // how many were taken
        int took = 0;
        for (int i = from; i < from + n; i++) took += table.set(owner, own, hash(i), ("text " + std::to_string(i)).c_str()) == LabelTable::kSet;
        return took;
    };
    auto right = [&](int from, int n) {
        for (int i = from; i < from + n; i++)
            if (text(hash(i)) != "text " + std::to_string(i)) return false;
        return true;
    };
    expect(!table.find(hash(1)) && !table.find(0) && table.asked(hash(1)) == 0, "label table: empty, nothing is found, and label 0 never is");
    const int halfOne = fill(0, kTheirs / 2, one, false), halfTwo = fill(kTheirs / 2, kTheirs - kTheirs / 2, two, false);
    const bool refused = table.set(one, false, hash(5000), "x") == LabelTable::kFull && !table.find(hash(5000));
    const bool changed = table.set(one, false, hash(3), "changed") == LabelTable::kSet && text(hash(3)) == "changed" &&
                         table.set(one, false, hash(3), "text 3") == LabelTable::kSet;
    expect(kTheirs == 1024 && halfOne + halfTwo == kTheirs && refused && changed, "label table: plugins get 1,024 labels, the next is refused, and one that is set can still change");
    const int own = fill(kTheirs, kLabelsKept - 1, nullptr, true) + fill(kLabels - 1, 1, two, true);  // the last as a plugin's radio station
    expect(own == kLabelsKept && right(0, kLabels) && table.set(nullptr, true, hash(5000), "x") == LabelTable::kFull,
           "label table: ViceHook's own 128 still fit, each of the 1,152 labels has its own text, and the next is refused");
    expect(!table.find(hash(0) + 4096) && !table.find(hash(0) + 1), "label table: a label that was not set isn't found, also one whose low bits are those of one that was");
    table.clear(hash(7));
    const bool reused = !table.find(hash(7)) && fill(5000, 1, one, false) == 1 && right(5000, 1) && table.set(one, false, hash(5001), "x") == LabelTable::kFull;
    expect(reused, "label table: one cleared makes room for one");
    table.dropOwner(two);
    expect(right(0, 7) && right(8, kTheirs / 2 - 8) && right(5000, 1) && !table.find(hash(kTheirs / 2)) && !table.find(hash(kTheirs - 1)) &&
               !table.find(hash(kLabels - 1)) && right(kTheirs, kLabelsKept - 1),
           "label table: a plugin that is switched off loses its labels and its radio names, the others stay");
    table.dropOwner(one);
    const int again = fill(0, kTheirs + 5, one, false);
    expect(again == kTheirs, "label table: the count of plugins' labels is right after that, 1,024 fit again");
    table.dropAll();
    expect(!table.find(hash(0)) && !table.find(hash(kTheirs)), "label table: all of them dropped");

    // the text a reader still holds: it stays through two changes and after a clear, until the other free slots were used
    table.set(one, false, 0x11, "first");
    TextEntry* entry = table.find(0x11);
    const char* shown = entry ? entry->text.load() : "";
    table.set(one, false, 0x11, "second"), table.set(one, false, 0x11, "third");
    uint8_t record[0x20] = {};
    const char* handed = nullptr;
    const bool gave = entry && reinterpret_cast<bool (*)(const TextEntry*, int, void*)>(const_cast<void*>(entry->vtable[1]))(entry, 0, record);
    memcpy(&handed, record + 0x18, sizeof(handed));
    expect(gave && !strcmp(shown, "first") && table.find(0x11) == entry && handed && !strcmp(handed, "third"),
           "label table: two quick changes leave the text that was shown, and the entry hands out the last one at +0x18");
    table.clear(0x11);
    const int rest = fill(0, kTheirs, one, false) + fill(kTheirs, kLabelsKept - 1, nullptr, true);
    const bool untouched = !strcmp(handed ? handed : "", "third");
    const bool then = table.set(nullptr, true, 0x12, "new") == LabelTable::kSet && table.find(0x12) == entry;
    expect(rest == kLabels - 1 && untouched && then, "label table: a cleared slot is used after all the others that are free");
    TextEntry *cleared1 = table.find(hash(20)), *cleared2 = table.find(hash(10));
    table.clear(hash(20)), table.clear(hash(10));
    fill(6000, 2, one, false);
    expect(cleared1 && cleared2 && table.find(hash(6000)) == cleared1 && table.find(hash(6001)) == cleared2, "label table: of two cleared slots the one cleared first goes first");

    uint32_t asked = 0;
    table.find(hash(6000), &asked), table.find(hash(6000), &asked);
    const std::string longest(kTextMax - 1, 'a');
    expect(asked == 2 && table.asked(hash(6000)) == 2 && table.asked(hash(6001)) == 0 && table.set(one, false, hash(6000), longest.c_str()) == LabelTable::kSet &&
               text(hash(6000)) == longest && table.set(one, false, hash(6000), (longest + "a").c_str()) == LabelTable::kTooLong && text(hash(6000)) == longest,
           "label table: the game's look-ups are counted, 511 bytes fit, and a longer text changes nothing");
    table.dropAll();
}

// ViceHook.ini [text] labels=0 and [phone] tiles=0: each turns off its own call, says so once, and is read again after a reload.
static void switchTests() {
    const std::wstring wasDir = g_dir;
    const HMODULE self = g_self;
    const auto build = g_build;
    g_dir = scratch(L"vh-switchtest");
    CreateDirectoryW(g_dir.c_str(), nullptr);
    g_self = GetModuleHandleW(nullptr), g_build = 1794606036;
    static uint8_t there;
    const EnginePattern need[] = {P_TEXT_LOOKUP, P_TEXT_OF_LABEL, P_NEWOBJ, P_YOUNG_SPACE};
    std::vector<uint8_t*> was;
    for (EnginePattern p : need) was.push_back(pattern(p).at), const_cast<PatternResult&>(pattern(p)).at = &there;
    auto start = [](const char* text) {  // the file, then a plugin reload
        if (FILE* f = _wfopen(hookIniPath().c_str(), L"wb")) fputs(text, f), fclose(f);
        iniSwitchesReload();
    };
    auto said = [](const char* line) {
        std::lock_guard<std::mutex> lock(g_logLock);
        return std::count_if(g_logHistory.begin(), g_logHistory.end(), [line](const auto& l) { return l.second.rfind(line, 0) == 0; });
    };
    const char *noLabels = "text labels: off ([text] labels=0", *noTiles = "phone: tiles from plugins are off ([phone] tiles=0";
    auto labels = [] { return getHookFeature("textLabelSet"); };
    auto tiles = [] { return getHookFeature("phoneAppAdd") == getHookFeature("phoneAppBadge") ? getHookFeature("phoneAppAdd") : -1; };
    const auto labels0 = said(noLabels), tiles0 = said(noTiles);
    start("");
    expect(labels() == 1 && tiles() == 1 && said(noLabels) == labels0 && said(noTiles) == tiles0, "switches: with neither key in ViceHook.ini labels and tiles are on, and the log says nothing");
    start("[phone]\r\nread=0\r\n[text]\r\nlabels=1\r\n");
    expect(labels() == 1 && tiles() == 1, "switches: [phone] read=0 leaves tiles on");
    start("[text]\r\nlabels=0\r\n");
    const bool noText = !textLabelSet(0x2226FB22, "x") && !textLabelSetFor(nullptr, 0x2226FB23, "x", true) && !textLabelSet(0x2226FB24, "x");
    const bool textSaid = said(noLabels) == labels0 + 1;  // counted before getHookFeature, which reads the switch too: the refused calls said it
    expect(noText && textSaid && labels() == 0 && getHookFeature("textLabelGet") == 1 && tiles() == 1 && said(noLabels) == labels0 + 1 && said(noTiles) == tiles0,
           "switches: [text] labels=0 refuses a plugin's text and ViceHook's own, says so once, and tiles stay on");
    start("[phone]\r\ntiles=0\r\n");
    const bool noTile = !phoneAppAdd(0x1234, 1) && !phoneAppAdd(0x1235, 1);
    const bool tileSaid = said(noTiles) == tiles0 + 1;  // the same
    expect(noTile && tileSaid && tiles() == 0 && labels() == 1 && said(noTiles) == tiles0 + 1 && said(noLabels) == labels0 + 1,
           "switches: [phone] tiles=0 refuses a tile, says so once, and labels stay on");
    if (FILE* f = _wfopen(hookIniPath().c_str(), L"wb")) fputs("[phone]\r\ntiles=1\r\n", f), fclose(f);
    const bool still = tiles() == 0;
    iniSwitchesReload();
    expect(still && tiles() == 1, "switches: a changed key counts after the next plugin reload");
    DeleteFileW(hookIniPath().c_str());
    iniSwitchesReload();
    for (size_t i = 0; i < was.size(); i++) const_cast<PatternResult&>(pattern(need[i])).at = was[i];

    // pedBonesSet without the game: the result of each entry is written, also when nothing can be done
    VhBonePose pose[2] = {};
    for (VhBonePose& p : pose) p.tag = 0x5226, p.flags = VH_BONE_ROTATION, p.result = 7;
    const int off = pedBonesSet(Ped{1, 1}, pose, 2, sizeof(VhBonePose));
    const bool cleared = !pose[0].result && !pose[1].result;
    OnScriptThread on;
    expect(off == -1 && cleared && pedBonesSet(Ped{1, 1}, pose, 2, sizeof(VhBonePose)) == -1 && getHookFeature("pedBonesSet") == 0 &&
               pedBonesSet(Ped{1, 1}, nullptr, 2, sizeof(VhBonePose)) == 0 && pedBonesSet(Ped{1, 1}, pose, 0, sizeof(VhBonePose)) == 0 &&
               pedBonesSet(Ped{1, 1}, pose, 2, sizeof(VhBonePose) - 4) == 0 && pedBonesSet(Ped{1, 1}, pose, 2, sizeof(VhBonePose) + 2) == 0,
           "pedBonesSet: -1 off the script thread and without the pose patterns, 0 for no list, no entries or a wrong stride");
    std::vector<VhBonePose> many(1025);
    for (VhBonePose& p : many) p.result = 7;
    const int over = pedBonesSet(Ped{1, 1}, many.data(), 1025, sizeof(VhBonePose));
    const bool kept = std::all_of(many.begin(), many.end(), [](const VhBonePose& p) { return p.result == 7; });
    expect(over == 0 && kept && pedBonesSet(Ped{1, 1}, many.data(), 1024, sizeof(VhBonePose)) == -1 && !many[1023].result && many[1024].result == 7,
           "pedBonesSet: 1,024 entries are taken, with more it gives 0 and writes to none");
    g_self = self, g_build = build;
    RemoveDirectoryW(g_dir.c_str());
    g_dir = wasDir;
}

// The game's text lookup made up, for the hook to go in: never called, only its first bytes are looked at.
__declspec(noinline) const char* __fastcall fakeTextLookup(void* self, uint32_t hash, uint64_t* out) {
    volatile uint32_t asked = hash;
    for (int i = 0; i < 4; i++) out[i] = asked * 3ull + i;
    return asked ? static_cast<const char*>(self) + asked : nullptr;
}
// ViceHook puts the text lookup's hook in at its start, so the first label set in play puts none in: that stops every
// thread. The hook stays in for the rest of this program: run after the tests that need labels refused.
static void labelHookTests() {
    const std::wstring wasDir = g_dir;
    const HMODULE self = g_self;
    const auto build = g_build;
    g_dir = scratch(L"vh-labelhook");
    CreateDirectoryW(g_dir.c_str(), nullptr);
    g_self = GetModuleHandleW(nullptr), g_build = 1794606036;
    MH_Initialize();
    const char* (__fastcall *volatile lookup)(void*, uint32_t, uint64_t*) = &fakeTextLookup;
    uint8_t* const code = reinterpret_cast<uint8_t*>(lookup);
    PatternResult& found = const_cast<PatternResult&>(pattern(P_TEXT_LOOKUP));
    uint8_t* const was = found.at;
    found.at = code;
    auto bytes = [&] { return std::vector<uint8_t>(code, code + 16); };
    auto ready = [] {
        std::lock_guard<std::mutex> lock(g_logLock);
        return std::count_if(g_logHistory.begin(), g_logHistory.end(), [](const auto& l) { return l.second.rfind("text labels: ready", 0) == 0; });
    };
    auto ini = [](const char* text) {
        if (FILE* f = _wfopen(hookIniPath().c_str(), L"wb")) fputs(text, f), fclose(f);
        iniSwitchesReload();
    };
    const auto game = bytes();
    const auto ready0 = ready();
    ini("[text]\r\nlabels=0\r\n");
    textLabelsStart();
    expect(bytes() == game && ready() == ready0, "text labels: labels=0 keeps the hook out of the game's text lookup at the start");
    ini("");
    textLabelsStart();
    const auto hooked = bytes();
    expect(hooked != game && ready() == ready0 + 1, "text labels: the start puts the hook in with no label set");
    const bool set = textLabelSetFor(nullptr, 0x2226FB22, "x", true);
    textLabelsStart();
    expect(set && bytes() == hooked && ready() == ready0 + 1, "text labels: after the start the first label puts no hook in");
    textLabelClearFor(0x2226FB22);
    {  // a plugin function that ends in the call: the return address is in ViceHook (here this program), which runs that plugin
        OnScriptThread on;
        Script plugin{GetModuleHandleW(L"ucrtbase.dll"), nullptr};
        Script* const before = std::exchange(g_current, &plugin);
        const bool mine = textLabelSet(0x2226FB22, "x");
        g_current = before;
        // the game's look-up of it, which the hook answers and counts: a label that is gone has no count
        if (mine) reinterpret_cast<void*(__fastcall*)(uint64_t*, uint32_t, uint8_t, uint64_t*)>(code)(nullptr, 0x2226FB22, 0, nullptr);
        const bool there = textLabelAsked(0x2226FB22) == 1;
        textLabelsDrop(plugin.module);
        expect(mine && there && !textLabelAsked(0x2226FB22), "textLabelSet: a tail call counts as the running script's plugin, so its unload takes the label back");
        textLabelClearFor(0x2226FB22);
    }
    DeleteFileW(hookIniPath().c_str());
    iniSwitchesReload();
    found.at = was, g_self = self, g_build = build;
    RemoveDirectoryW(g_dir.c_str());
    g_dir = wasDir;
}

// An anim scene on a made-up script engine: animSceneBind finds the scene's bind method by its name hash and gives it the entry
// and the ped. The engine is a program with the scene's type, the object's vtable and the table of the game's own methods.
constexpr uint32_t kSceneHashes[16] = {0x903552FE, 0x152D01D0, 0xC5177966, 0xD1C980A8, 0x5EC0ED81, 0xD54B0BF6, 0x21CAE173, 0xB1F0B127,
                                       0x2678B63B, 0x44293574, 0x2DED4D7A, 0x990AC877, 0x9F72484A, 0x0267B6DB, 0x10A7CDD7, 0x8CECD385};
constexpr int kSceneBind = 5;  // 0xD54B0BF6
struct SceneCall { uint64_t* cells; uint64_t* ret; };
std::vector<std::pair<int, std::vector<uint64_t>>> g_sceneCalls;  // each method called: its place in kSceneHashes, 5 cells
uint64_t g_sceneReply;
bool g_sceneFault;
template <int M> void sceneMethod(SceneCall* c) {
    g_sceneCalls.push_back({M, std::vector<uint64_t>(c->cells, c->cells + 5)});
    int* volatile nowhere = nullptr;
    if (g_sceneFault) *nowhere = 1;
    c->ret[0] = g_sceneReply;
}
template <int... M> std::vector<uint64_t> sceneMethods(std::integer_sequence<int, M...>) { return {reinterpret_cast<uint64_t>(&sceneMethod<M>)...}; }
uint64_t g_sceneStrong[4][2];  // the strong handles: where each one's object is, bit 56 set
int g_scenePins;
void fakePin(uint64_t* holder, uint64_t object) { holder[0] = 2 << 4 | 1, g_sceneStrong[2][0] = object | 1ull << 56, g_scenePins++; }
void fakeUnpin(uint64_t* holder, void*) { holder[0] = 0, g_sceneStrong[2][0] = 0, g_scenePins--; }
uint64_t g_sceneObject[2][8];  // the scene's object, and where it is after it moved
void fakeMakeScene(NativeContext* c) { c->ret[0] = c->args[0] == 0x1234 ? reinterpret_cast<uint64_t>(g_sceneObject[0]) : 0; }

// vhGameBlock: BLOCK is this thread's made-up game block, in the self-test's own TLS slot
extern "C" unsigned long _tls_index;     // this program's own TLS slot
thread_local uint8_t t_gameBlock[0x3000];  // zero but while animSceneTests runs

uint32_t gameIdAt(uint32_t ownerOff);  // src/vehparts.cpp

void gameBlockTests(uint8_t* block) {
    const int own = static_cast<int>(_tls_index), before = gameSlotForTest(-1);
    // The lookup reads 128 slots, more than this program has, and what lies past the end of the list can look like a game block.
    // So this thread gets a list of 128 with only its own slot filled, until the end of this test.
    static void* only[128];
    void** const list = reinterpret_cast<void**>(__readgsqword(0x58));
    only[own] = list[own];
    __writegsqword(0x58, reinterpret_cast<uint64_t>(only));
    expect(vhGameBlock() == block && gameSlotForTest(own) == own, "vhGameBlock: finds the slot whose block has the script context");
    bool found = true;
    for (int wrong = 0; wrong < 128; wrong += 9)
        if (wrong != own) gameSlotForTest(wrong), found = vhGameBlock() == block && gameSlotForTest(own) == own && found;
    expect(found, "vhGameBlock: a slot that doesn't answer is looked for again");
    uint8_t* other = block;
    int kept = -1;
    std::thread([&] { other = vhGameBlock(), kept = gameSlotForTest(own); }).join();
    expect(!other && kept == own, "vhGameBlock: null on a thread without a script context, and the slot stays");
    LARGE_INTEGER hz, t0, t1;
    QueryPerformanceFrequency(&hz);
    auto lookup = [](void*) { return vhGameBlock(); };
    auto query = [](void* slots) {  // what the lookup did before it checked: one query, one read
        MEMORY_BASIC_INFORMATION mi;
        return regionQuery(slots, &mi) ? static_cast<uint8_t**>(slots)[_tls_index] : nullptr;
    };
    void* const slots = reinterpret_cast<void*>(__readgsqword(0x58));
    auto cost = [&](uint8_t* (*call)(void*), int n, double* us) {  // the memory queries of one call, and the best time of one over 20 batches
        bool same = true;
        const uint64_t from = g_regionQueries.load();
        *us = 1e9;
        for (int batch = 0; batch < 20; batch++) {
            QueryPerformanceCounter(&t0);
            uint8_t* const first = call(slots);
            for (int i = 1; i < n; i++) same = call(slots) == first && same;
            QueryPerformanceCounter(&t1);
            *us = std::min(*us, static_cast<double>(t1.QuadPart - t0.QuadPart) * 1e6 / static_cast<double>(hz.QuadPart) / n);
        }
        return same ? static_cast<double>(g_regionQueries.load() - from) / (20.0 * n) : -1.0;
    };
    double hit = 0, miss = 0, bare = 0, thread = 0;
    const double bareAsks = cost(query, 500, &bare), hitAsks = cost(lookup, 500, &hit);
    const double threadAsks = cost([](void*) { return vhThreadBlock(); }, 500, &thread);  // what each native call does
    uint64_t context = 0;
    memcpy(&context, block + 0x1478, 8), memset(block + 0x1478, 0, 8);
    expect(!vhGameBlock(), "vhGameBlock: null while no block has a script context");
    expect(vhThreadBlock() == block, "vhThreadBlock: the block, also without a script context");
    const double missAsks = cost(lookup, 5, &miss);  // in the second after that search
    memcpy(block + 0x1478, &context, 8);
    char what[260];
    snprintf(what, sizeof(what), "vhGameBlock: no memory query a call, and one search a second when no block has a context (%.2f, %.3f us; one query takes %.2f us; with no context %.2f, %.2f us)", hitAsks, hit, bare, missAsks, miss);
    expect(bareAsks == 1 && hitAsks == 0 && missAsks < 10 && vhGameBlock() == block, what);
    snprintf(what, sizeof(what), "vhThreadBlock: no memory query a call (%.2f, %.3f us)", threadAsks, thread);
    expect(threadAsks == 0, what);
    // a slot whose entry in the list can't be read: a reserved page above the list
    void* page = nullptr;
    const uint64_t above = (reinterpret_cast<uint64_t>(only) + 0x1FFFF) & ~0xFFFFull;
    for (uint64_t at = above; !page && at < above + (1ull << 33); at += 0x10000) page = VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_RESERVE, PAGE_NOACCESS);
    if (page) gameSlotForTest(static_cast<int>((reinterpret_cast<uint64_t>(page) - reinterpret_cast<uint64_t>(only)) / 8));
    const bool refused = page && !vhThreadBlock();
    expect(refused && vhGameBlock() == block && gameSlotForTest(own) == own, "vhThreadBlock: null for a slot that can't be read, and vhGameBlock finds the right one again");
    const int spare = own ? 0 : 1;  // a slot whose block itself can't be read, then one that has no block
    only[spare] = page, gameSlotForTest(spare);
    const bool noId = page && gameIdAt(0x10) == 0xFFFFFFFF;
    only[spare] = nullptr;
    const bool noBlock = gameIdAt(0x10) == 0xFFFFFFFF;
    const uint32_t id = 0x1234;
    uint32_t was = 0;
    memcpy(&was, block + 0x10, 4), memcpy(block + 0x10, &id, 4), gameSlotForTest(own);
    const bool read = gameIdAt(0x10) == id;
    memcpy(block + 0x10, &was, 4);
    expect(noId && noBlock && read, "natives' lock: the thread's id is read from its block, and is -1 when the block can't be read or isn't there");
    if (page) VirtualFree(page, 0, MEM_RELEASE);
    gameSlotForTest(own ? 0 : 1);  // the wrong slot, and a search that finds none
    memset(block + 0x1478, 0, 8);
    const bool none = !vhGameBlock();
    memcpy(block + 0x1478, &context, 8);
    Sleep(1100);
    expect(none && vhGameBlock() == block, "vhGameBlock: a second after a search that found none it looks again");
    __writegsqword(0x58, reinterpret_cast<uint64_t>(list));
    gameSlotForTest(before);
}

// spawn.cpp's wait for a create native's task, with animSceneTests' made-up game block: a made-up task, held by fakePin and fakeUnpin
void spawnTaskTests() {
    alignas(16) static uint64_t task[8], other[8];
    static uint64_t record[2];
    const auto set = [](uint64_t* t, uint64_t status) {
        memset(t, 0, sizeof(task));
        t[0] = reinterpret_cast<uint64_t>(&record[0]), t[1] = 7, t[2] = status << 16, t[5] = 0x1122, t[6] = 0x3344;
    };
    const auto lines = [](const char* text) {
        std::lock_guard<std::mutex> lock(g_logLock);
        return std::count_if(g_logHistory.begin(), g_logHistory.end(), [text](const auto& l) { return l.second.find(text) != std::string::npos; });
    };
    const uint64_t at = reinterpret_cast<uint64_t>(&task[0]);
    const int pins = g_scenePins;
    const uint64_t slot = g_sceneStrong[2][0];
    Entity out{};
    set(task, 5);
    expect(spawnFinishForTest(at, &out) && out.a == 0x1122 && out.b == 0x3344 && g_scenePins == pins && !spawnHeldForTest(), "spawn: a done task (5) gives its entity and is let go");
    for (uint64_t status : {6, 7}) {
        set(task, status);
        const char* const said = status == 7 ? "spawntest: the game turned it down (status 7)" : "spawntest: the game cancelled it (status 6)";
        const auto was = lines(said);
        expect(!spawnFinishForTest(at, &out) && !out.valid() && g_scenePins == pins && !spawnHeldForTest() && lines(said) == was + 1,
               status == 7 ? "spawn: a failed task (7) is let go at once and the log says so" : "spawn: a cancelled task (6) is let go at once and the log says so");
    }
    for (uint64_t status : {5, 6, 7}) {
        set(task, 3);
        const bool gaveUp = !spawnFinishForTest(at, &out) && g_scenePins == pins + 1 && spawnHeldForTest() == 1;
        spawnSweepTick();
        const bool kept = g_scenePins == pins + 1 && spawnHeldForTest() == 1;  // never while it runs
        task[2] = status << 16;
        spawnSweepTick();
        expect(gaveUp && kept && g_scenePins == pins && !spawnHeldForTest(), ("spawn: a task that took too long is held while it runs and let go once it ends with " + std::to_string(status)).c_str());
    }
    set(task, 3), set(other, 5);
    spawnFinishForTest(at, &out);
    other[1] = 8, g_sceneStrong[2][0] = reinterpret_cast<uint64_t>(&other[0]) | 1ull << 56;  // the same handle, another script's task
    spawnSweepTick();
    expect(g_scenePins == pins + 1 && !spawnHeldForTest(), "spawn: a handle that is somebody else's now is forgotten, not let go");
    g_scenePins = pins, g_sceneStrong[2][0] = slot;

    constexpr uint64_t kValid = 0xF848F103C6D37271ull;
    void* const was = nativeHandler(kValid);
    g_natives[kValid] = reinterpret_cast<void*>(static_cast<Handler>([](NativeContext* c) { c->ret[0] = c->args[0] == 0x4892BE1F9E76DE37ull; }));
    const auto refused = lines("spawntest: refused: the game has no model 0x");
    const bool known = spawnKnowsModelForTest(0x4892BE1F9E76DE37ull), unknown = spawnKnowsModelForTest(0x9E76DE37ull);
    expect(known && !unknown && lines("spawntest: refused: the game has no model 0x") == refused + 1 && lines("the game has no model 0x000000009E76DE37") == 1,
           "spawn: a model the game doesn't know is refused with its key, and a known one goes on");
    g_natives[kValid] = reinterpret_cast<void*>(static_cast<Handler>([](NativeContext*) { RaiseException(0xE0000001, 0, 0, nullptr); }));
    const bool faulted = spawnKnowsModelForTest(1);
    g_natives.erase(kValid);
    const bool missing = spawnKnowsModelForTest(1);
    expect(faulted && missing && lines("spawntest: refused: the game has no model 0x") == refused + 1, "spawn: when the model check can't answer, the spawn goes on");
    if (was) g_natives[kValid] = was;
}

void animSceneTests() {
    constexpr uint32_t kToken = 101, kFirst = 5, kMethods = 17;
    static uint8_t program[0x280], module[0x38], types[3 * 136], context[8], heap[0x1620], objectType[0x88], methods[kMethods * 32], own[16][0x28];
    static uint64_t range[3], vtable[kFirst + kMethods], ownTable[16], contextVtable[5];
    static uint64_t* ownTablePtr = ownTable;
    static uint64_t interfaces[2] = {0x7, uint64_t{kFirst} << 32 | kToken};  // {type token, its first vtable slot}
    struct Engine { static void* programOf(void*) { return program; } };
    auto store = [](uint8_t* to, auto v) { memcpy(to, &v, sizeof(v)); };
    const std::vector<uint64_t> code = sceneMethods(std::make_integer_sequence<int, 16>());
    for (int m = 0; m < 16; m++) {
        const uint16_t slot = static_cast<uint16_t>(15 - m);  // not in the order of the names
        uint8_t* e = methods + (m + 1) * 32;
        store(e, kSceneHashes[m]), store(e + 0x10, uint16_t{0x410}), store(e + 0x12, slot);
        vtable[kFirst + slot] = 0xFFull << 32 | m;  // 0xFF: one of the game's own methods, by its number
        store(own[m] + 0x20, code[m]), ownTable[m] = reinterpret_cast<uint64_t>(own[m]);
    }
    store(methods, kSceneHashes[kSceneBind]), store(methods + 0x12, uint16_t{15});  // the bind's name without the flags: not the bind
    store(types + 136 + 0x10, 0x4672013ED3CDCAC8ull), store(types + 136 + 0x28, &methods[0]), store(types + 136 + 0x30, kMethods);
    store(module + 0x30, &types[0]);
    range[0] = reinterpret_cast<uint64_t>(module), range[2] = uint64_t{kToken + 2} << 32 | (kToken - 1);
    store(program + 0x144, 1u), store(program + 0x148, &range[0]);
    contextVtable[4] = reinterpret_cast<uint64_t>(&Engine::programOf);
    store(context, &contextVtable[0]);
    store(heap + 0x1610, &g_sceneStrong[0]), store(heap + 0x161C, static_cast<uint32_t>(sizeof(g_sceneStrong[0])));
    store(objectType + 0x58, &vtable[0]), store(objectType + 0x60, &interfaces[0]);
    store(objectType + 0x7E, static_cast<uint16_t>(kFirst + kMethods)), store(objectType + 0x80, uint16_t{2});
    g_sceneObject[0][0] = g_sceneObject[1][0] = reinterpret_cast<uint64_t>(objectType);

    auto at = [](EnginePattern p, void* where) { return std::exchange(const_cast<PatternResult&>(pattern(p)).at, static_cast<uint8_t*>(where)); };
    void* const was[3] = {at(P_PIN, reinterpret_cast<void*>(&fakePin)), at(P_UNPIN, reinterpret_cast<void*>(&fakeUnpin)), at(P_SCENE_METHODS, &ownTablePtr)};
    g_natives[0x6E60C14FB1196778ull] = reinterpret_cast<void*>(&fakeMakeScene);
    uint8_t* const base = g_base;
    g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));  // the game's image: this program's
    // The game's block is found through a slot of this thread's TLS: here the self-test's own block, with t_gameBlock where the two pointers are
    uint8_t* const block = reinterpret_cast<uint8_t**>(__readgsqword(0x58))[_tls_index];
    const bool room = block + 0x1470 >= t_gameBlock && block + 0x1480 <= t_gameBlock + sizeof(t_gameBlock);
    expect(room, "anim scenes: the made-up game block is in the self-test's own TLS");
    if (room) {
        store(block + 0x1470, &heap[0]), store(block + 0x1478, &context[0]);
        OnScriptThread on;
        static Script standIn{nullptr, nullptr};
        Script* const before = std::exchange(g_current, &standIn);
        const Entity ped{0x1122334455667788ull, 0x99AABBCCDDEEFF00ull};
        auto object = [](int i) { return reinterpret_cast<uint64_t>(g_sceneObject[i]); };
        auto bound = [&](int i) {  // one call since the last look: the bind, on the object at place I
            const auto calls = std::exchange(g_sceneCalls, {});
            return calls.size() == 1 && calls[0].first == kSceneBind && calls[0].second == std::vector<uint64_t>{object(i), 0xCAFE0001u, ped.a, ped.b, 0};
        };
        const int id = animSceneMake(0x1234, nullptr);
        expect(id > 0 && g_scenePins == 1 && g_sceneCalls.empty() && !animSceneMake(0x9999, nullptr), "animSceneMake: a scene held by its strong handle, and 0 for one the game doesn't make");
        const float nowhere[4] = {1, 2, 3, NAN};
        expect(!animSceneMake(0x1234, nowhere) && g_scenePins == 1 && !animSceneSet(id, 1, VH_SCENE_FLOAT, NAN) && !animSceneSet(id, 1, VH_SCENE_BOOL, NAN) &&
                   g_sceneCalls.empty() && animSceneSet(id, 1, VH_SCENE_FLOAT, 0.5) && std::exchange(g_sceneCalls, {}).size() == 1,
               "anim scenes: an origin or a value that is NaN calls nothing of the scene; a good value calls its method");
        g_sceneReply = 0;
        expect(animSceneBind(id, 0xCAFE0001, ped) && bound(0), "animSceneBind: the bind method gets the object, the entry and the ped's whole handle");
        g_sceneReply = 1;
        expect(!animSceneBind(id, 0xCAFE0001, ped) && bound(0), "animSceneBind: FALSE when the scene doesn't take the ped (the method gives 1)");
        g_sceneReply = 0, g_sceneFault = true;
        expect(!animSceneBind(id, 0xCAFE0001, ped) && bound(0), "animSceneBind: FALSE when the game's code faults");
        g_sceneFault = false;
        g_sceneStrong[2][0] = object(1) | 1ull << 56;
        expect(animSceneBind(id, 0xCAFE0001, ped) && bound(1), "animSceneBind: follows the object when the game has moved it");
        expect(!animSceneBind(id + 1, 0xCAFE0001, ped) && !animSceneBind(0, 0xCAFE0001, ped) && g_sceneCalls.empty(), "animSceneBind: FALSE for no such scene, and nothing is called");
        const uint64_t held = std::exchange(g_sceneStrong[2][0], 0);
        expect(!animSceneBind(id, 0xCAFE0001, ped) && g_sceneCalls.empty(), "animSceneBind: FALSE once the game has let the object go");
        g_sceneStrong[2][0] = held;
        auto said = [](const char* line) {
            std::lock_guard<std::mutex> lock(g_logLock);
            return std::count_if(g_logHistory.begin(), g_logHistory.end(), [line](const auto& l) { return l.second == line; });
        };
        const char* const off = "animSceneState: refused off the script thread";
        const auto lines = said(off);
        bool refused = false;
        std::string called;  // the calls that weren't refused, or reached the scene
        std::thread([&] {  // it has the script context too, as a game thread can: only the thread is wrong
            t_gameBlock[0] = 0;  // Windows makes the thread's block at the first use
            memcpy(reinterpret_cast<uint8_t**>(__readgsqword(0x58))[_tls_index] + 0x1470, block + 0x1470, 16);
            refused = !animSceneMake(0x1234, nullptr) && !animSceneBind(id, 0xCAFE0001, ped) && g_sceneCalls.empty();
            uint32_t state = 7;
            double value = 7;
            auto check = [&](const char* name, bool no) { if (!no || g_scenePins != 1 || !g_sceneCalls.empty()) called += std::string(" ") + name, g_sceneCalls.clear(); };
            check("Start", !animSceneStart(id));
            check("Enter", !animSceneEnter(id, ped, 0xCAFE0001));
            check("State", animSceneState(id, &state) == -1 && state == 0 && animSceneState(id, nullptr) == -1);
            check("Set", !animSceneSet(id, 1, VH_SCENE_INT, 2));
            check("Get", !animSceneGet(id, 1, VH_SCENE_INT, &value) && value == 0);
            check("Release", !animSceneRelease(id));
        }).join();
        expect(refused && g_scenePins == 1, "animSceneMake and animSceneBind: 0 and FALSE off the script thread, and nothing is called");
        expect(called.empty(), ("animSceneStart, Enter, State, Set, Get and Release: refused off the script thread, and the scene stays" + (called.empty() ? called : ":" + called)).c_str());
        expect(said(off) == lines + 1, "anim scenes: the log says a refused call once");
        double got = 7;
        const bool works = animSceneStart(id) && animSceneState(id, nullptr) == 0 && animSceneSet(id, 1, VH_SCENE_INT, 2) && animSceneGet(id, 1, VH_SCENE_INT, &got);
        expect(works && !got && std::exchange(g_sceneCalls, {}).size() == 6, "anim scenes: on the script thread the same calls reach the scene");
        gameBlockTests(block);
        spawnTaskTests();
        expect(animSceneRelease(id) && !g_scenePins && !animSceneBind(id, 0xCAFE0001, ped) && !animSceneRelease(id) && g_sceneCalls.empty(),
               "animSceneRelease: lets the object go, and the scene can't be bound after it");
        const int left = animSceneMake(0x1234, nullptr);
        g_current = nullptr;  // a plugin's unload: the script thread, with no script running
        const bool held1 = left > 0 && g_scenePins == 1;
        animScenesDrop(GetModuleHandleW(nullptr));
        expect(held1 && !g_scenePins && !animSceneRelease(left) && !g_scenePins, "anim scenes: a plugin's unload lets its scenes go with no script running, and a release after it gives FALSE");
        g_current = &standIn;
        const int last = animSceneMake(0x1234, nullptr);
        g_current = nullptr;
        expect(last > 0 && g_scenePins == 1 && animSceneRelease(last) && !g_scenePins, "animSceneRelease: works on the script thread with no script running, as in an unload handler");
        // a plugin function that ends in the call: the return address is in ViceHook (here this program), which runs that plugin
        standIn.module = GetModuleHandleW(L"ucrtbase.dll");
        g_current = &standIn;
        const int tail = animSceneMake(0x1234, nullptr);
        g_current = nullptr;
        const bool held2 = tail > 0 && g_scenePins == 1;
        animScenesDrop(standIn.module);
        expect(held2 && !g_scenePins, "animSceneMake: a tail call counts as the running script's plugin, so its unload lets the scene go");
        animSceneRelease(tail);
        standIn.module = nullptr;
        g_current = before;
        memset(block + 0x1470, 0, 16);
    }
    g_base = base;
    g_natives.erase(0x6E60C14FB1196778ull);
    at(P_PIN, was[0]), at(P_UNPIN, was[1]), at(P_SCENE_METHODS, was[2]);
}

// The phonecall part's rule for a dialed call (tests/callorder.h), on made-up calls: the two right ways, and wrong ones
void callOrderTests() {
    const auto step = [](int state, int handle, int end = 0) {
        CallStep s = {state == VH_CALL_ENDED || state == VH_CALL_NONE ? 0 : 1, {}};
        s.call.state = state, s.call.contact = 0x1234, s.call.direction = VH_CALL_OUTGOING, s.call.end = end;
        s.call.handle = handle, s.call.phase = handle ? 1 : -1;
        return s;
    };
    const CallStep dial = step(VH_CALL_DIALING, 0), object = step(VH_CALL_DIALING, 1), talk = step(VH_CALL_TALKING, 1);
    const CallStep heard = step(VH_CALL_ENDED, 1, VH_CALL_HEARD), hungUp = step(VH_CALL_ENDED, 1, VH_CALL_HUNG_UP);
    const CallStep nobody = step(VH_CALL_ENDED, 0, VH_CALL_NOT_ANSWERED), none = step(VH_CALL_NONE, 0);
    CallStep unread = none, other = talk, in = talk, early = talk, answered = heard;
    unread.answer = -1, other.call.contact = 0x5678, in.call.direction = VH_CALL_INCOMING, early.call.end = VH_CALL_HEARD, answered.answer = 1;
    const CallOrder right = CallOrder::Right, wrong = CallOrder::Wrong, unclear = CallOrder::Unclear;
    const struct { const char* name; CallOrder want; std::vector<CallStep> steps; } kCalls[] = {
        {"nobody answers", right, {dial, nobody}},
        {"nobody answers, unread after the end", right, {dial, nobody, unread, nobody}},
        {"answered, the object comes late", right, {dial, object, object, talk, talk, heard}},
        {"answered, the object is there at once", right, {object, talk, heard}},
        {"answered, then hung up", right, {dial, object, talk, hungUp}},
        {"still talking", CallOrder::StillTalking, {dial, object, talk}},
        {"no step", wrong, {}},
        {"still dialing", wrong, {dial}},
        {"still dialing with an object", wrong, {dial, object}},
        {"talking first", wrong, {talk, heard}},
        {"ended first", wrong, {nobody}},
        {"talking, then dialing", wrong, {dial, talk, object, heard}},
        {"a call after the end", wrong, {dial, nobody, dial}},
        {"an object after the end", wrong, {dial, nobody, step(VH_CALL_ENDED, 1, VH_CALL_NOT_ANSWERED)}},
        {"gone without an end", wrong, {dial, none}},
        {"none after the end", wrong, {dial, nobody, none}},
        {"talking without an object", wrong, {dial, step(VH_CALL_TALKING, 0), heard}},
        {"the handle goes back to 0", wrong, {dial, object, step(VH_CALL_TALKING, 0), heard}},
        {"the handle is 0 at the end", wrong, {dial, object, talk, step(VH_CALL_ENDED, 0, VH_CALL_HEARD)}},
        {"an object, ended before anyone answered", unclear, {dial, object, step(VH_CALL_ENDED, 1, VH_CALL_NOT_ANSWERED)}},
        {"an object, heard without talking", wrong, {dial, object, heard}},
        {"answered, but the end says nobody did", wrong, {dial, object, talk, step(VH_CALL_ENDED, 1, VH_CALL_NOT_ANSWERED)}},
        {"nobody answers, but the end says heard", wrong, {dial, step(VH_CALL_ENDED, 0, VH_CALL_HEARD)}},
        {"ended, but not how", wrong, {dial, object, talk, step(VH_CALL_ENDED, 1)}},
        {"an end while talking", wrong, {dial, object, early, heard}},
        {"another contact", wrong, {dial, object, other, heard}},
        {"incoming", wrong, {dial, object, in, heard}},
        {"ringing", wrong, {dial, step(VH_CALL_RINGING, 1), talk, heard}},
        {"unread in the middle", unclear, {dial, unread, dial, nobody}},
        {"unread in the middle, then another contact", wrong, {dial, object, unread, other, heard}},
        {"still on after it ended", wrong, {dial, object, talk, answered}},
    };
    std::string bad;
    for (const auto& c : kCalls) {
        std::string why;
        if (judgeCall(c.steps, 0x1234, why) != c.want) bad += (bad.empty() ? "" : "; ") + std::string(c.name) + " (" + why + ")";
    }
    expect(bad.empty(), ("the phonecall part's rule takes both right ways, refuses the wrong orders and calls the unclear ones unclear" + (bad.empty() ? std::string() : ": " + bad)).c_str());
}

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps every line before it
    if (argc >= 3 && wcscmp(argv[1], L"--report") == 0)
        return report(argv[2], argc >= 4 ? argv[3] : L"data\\natives-1794606036.json", argc >= 5 ? argv[4] : nullptr);
    buildTests();
    hookIniTests();
    boneTableTests();
    labelTableTests();
    switchTests();
    consoleKeyTests();
    parserTests();
    offThreadTests();
    tracerTests();
    saveHoldTests();
    pauseSaveTests();
    inputTests();    padSpreadTests();    cutoffTests();    markerThreadTests();    markerEntityTests();    markerSizeTests();    routeTests();    finiteTests();    worldNearTests();    poolReadTests();    poolGoesTests();    raycastTests();    gravityTests();    wheelRemoveTests();
    takeTests();
    keyIsDownTests();
    eventTests();
    memoryTests();
    speechTests();
    pipeTests();
    keyClaimTests();
    pauseOwnerTest();
    pauseNameTests();
    pauseLayoutTests(getenv("VH_PAUSE_LAYOUT"));
    inputOwnerTests();
    presentGapTests();
    radioTuneTests();
    radioIconTests();
    pictureSwapTests();
    shopListTests();
    padHoldTests();
    gameStateTests();
    stallTests();
    consoleLineTests();
    audioTests();
    promptTests();
    {  // B49 (#89): currentFiber() reads the fiber through the TEB, and on Windows it agrees with the macro, in a thread
       // made a fiber and inside a second fiber (a thread of its own, so this thread stays as the other tests want it)
        struct T {
            void* main = nullptr;
            void* other = nullptr;
            bool asMain = false, inOther = false;
        } t;
        HANDLE h = CreateThread(nullptr, 0, [](LPVOID p) -> DWORD {
            T& t = *static_cast<T*>(p);
            t.main = ConvertThreadToFiber(nullptr);
            t.asMain = t.main && currentFiber() == t.main && currentFiber() == GetCurrentFiber();
            t.other = CreateFiber(0, [](LPVOID p) {
                T& t = *static_cast<T*>(p);
                t.inOther = currentFiber() == t.other && currentFiber() == GetCurrentFiber();
                SwitchToFiber(t.main);
            }, &t);
            if (t.other) SwitchToFiber(t.other), DeleteFiber(t.other);
            ConvertFiberToThread();
            return 0;
        }, &t, 0, nullptr);
        if (h) WaitForSingleObject(h, 5000), CloseHandle(h);
        expect(t.asMain && t.inOther, "B49: currentFiber() is the running fiber, in a thread made a fiber and in a second fiber");
    }
    // B54: a session allows 40 swaps of the item table; the 41st is refused (the call logs why)
    {
        unsigned allowed = 0;
        for (unsigned swaps = 0; swaps < 60; swaps++) allowed += itemInfoSwapAllowed(swaps);
        expect(allowed == 40 && itemInfoSwapAllowed(39) && !itemInfoSwapAllowed(40) && !itemInfoSwapAllowed(41), "B54: 40 item table swaps are allowed and the 41st is refused");
    }
    // B54: the swap of a catalogue table, on a made-up table object: no add while the catalogue loads, the capacity 0 while our array is in and back after, and a table the game replaced is left alone
    {
        alignas(8) uint8_t mgr[0x80] = {}, root[8] = {};
        uint8_t game[4], ours[4], ours2[4], fresh[4];
        auto put = [&](uint8_t* base, uint16_t count, uint16_t cap) { memcpy(mgr + 0x58, &base, 8), memcpy(mgr + 0x60, &count, 2), memcpy(mgr + 0x62, &cap, 2); };
        auto is = [&](uint8_t* base, uint16_t count, uint16_t cap) {
            uint8_t* b;
            uint16_t n, c;
            memcpy(&b, mgr + 0x58, 8), memcpy(&n, mgr + 0x60, 2), memcpy(&c, mgr + 0x62, 2);
            return b == base && n == count && c == cap;
        };
        const CatalogReadyFn yes = [](uint8_t*) { return true; }, no = [](uint8_t*) { return false; };
        TableSwap s{"item", 0x58, 0x60, 0x62};
        put(game, 100, 120);
        const std::string why = swapBeginAt(s, mgr, no, root);
        expect(why.find("still loading") != std::string::npos && !s.origBase && !swapPublish(s, mgr, ours, 101, true) && is(game, 100, 120), "B54: an add while the item catalogue loads is refused, nothing saved or written");
        expect(!catalogReadyAt(nullptr, root) && !catalogReadyAt(yes, nullptr) && catalogReadyAt(yes, root), "B54: the catalogue is not ready without the game's test or its root");
        expect(swapBeginAt(s, mgr, yes, root).empty() && swapPublish(s, mgr, ours, 101, true) && is(ours, 101, 0), "B54: our array goes in with a capacity of 0");
        expect(swapBeginAt(s, mgr, yes, root).empty() && s.origBase == game && s.origCap == 120 && swapPublish(s, mgr, ours2, 102, true) && is(ours2, 102, 0), "B54: a second add keeps the game's own values and the 0");
        expect(swapPublish(s, mgr, s.origBase, s.origCount, false) && is(game, 100, 120) && !s.ours, "B54: the game's array comes back with its count and capacity");
        // the game clears the catalogue and loads it again while ours is in
        expect(swapBeginAt(s, mgr, yes, root).empty() && swapPublish(s, mgr, ours, 101, true), "B54: ours in before the reload");
        put(fresh, 90, 95);
        TableSwap t = s;
        expect(!swapPublish(t, mgr, t.origBase, t.origCount, false) && is(fresh, 90, 95) && !t.origBase && !t.ours, "B54: a table the game replaced is not written, and the saved values are forgotten");
        t = s;
        expect(swapLost(t, mgr) && !t.origBase && !swapLost(t, mgr) && is(fresh, 90, 95), "B54: the replaced table is noticed once");
        t = s;
        expect(swapLost(t, nullptr) && !t.origBase, "B54: a table object that is gone counts as replaced");
        expect(swapBeginAt(s, mgr, yes, root).empty() && s.origBase == fresh && s.origCount == 90 && s.origCap == 95 && !s.ours, "B54: the next add starts from the table the game loaded");
        // begun, not published (a refused add), then a reload: the values saved then are not used either
        put(game, 100, 120);
        expect(!swapPublish(s, mgr, ours, 91, true) && is(game, 100, 120), "B54: a table replaced between the save and the swap is not written");
        expect(swapBeginAt(s, mgr, yes, root).empty() && s.origBase == game, "B54: an add after a refused one saves the table again");
        TableSwap u{"item", 0x58, 0x60, 0x62};
        put(game, 100, 50);
        expect(!swapBeginAt(u, mgr, yes, root).empty() && !u.origBase, "B54: a capacity below the count is refused: the field is not what it was");
    }
    tableBackTests();
    // Before any search (or after one that found nothing) every feature that needs an engine pattern is off, and says
    // which pattern.
    expect(patternNeed({P_PIN, P_UNPIN}) == "off: engine pattern pin, unpin not found in this game (see ViceHook.log)",
           "no patterns resolved: spawning and pin are off, with the reason");
    {
        char pats[256];
        getPatterns(pats, sizeof(pats));
        expect(std::string(pats).rfind("0 of 160 engine patterns resolved; not found: pin, unpin, script_call", 0) == 0, pats);
        char cut[8] = {'x', 'x', 'x', 'x', 'x', 'x', 'x', 'x'}, one[2] = {'x', 'x'}, none[1] = {'x'};
        const int whole = getPatterns(nullptr, 0);
        expect(whole > 255 && getPatterns(nullptr, 100) == whole && getPatterns(cut, 5) == whole && !strcmp(cut, "0 of") && cut[5] == 'x' &&
                   getPatterns(one, 1) == whole && !one[0] && one[1] == 'x' && getPatterns(none, 0) == whole && getPatterns(none, -1) == whole && none[0] == 'x',
               "getPatterns: gives the whole length, cuts to the buffer and writes nothing past it");
    }
    {  // text labels with the game's text lookup not found: refused, nothing read, nothing hooked
        char text[16] = "x";
        expect(!textLabelSet(0x2226FB22, "Settings") && textLabelGet(0x2226FB22, text, sizeof(text)) == 0 && !text[0] &&
                   textLabelAsked(0x2226FB22) == 0,
               "text labels: off until text_lookup and text_of_label are found");
        expect(!textLabelSet(0, "x") && !textLabelSet(0x2226FB22, nullptr), "text labels: no label 0, no null text");
    }
    labelHookTests();
    {  // W12: a sprite record of the mod's own, from blip_location_bank's: "blips" and its joaat swapped, the vtable kept
        uint8_t rec[0x70] = {};
        const uint64_t blips = 0x6D1CC0F2D54799BBull, mine = 0x1122334455667788ull;
        memcpy(rec, &blips, 8);  // a vtable that happens to hold the same bytes is not touched
        memcpy(rec + 0x10, &blips, 8);
        const uint32_t bank = 0x8A7166BC, tail = 0x22C21F9A, bg = 0x5DAB3933, tex = 0xCAFEF00D;
        memcpy(rec + 0x1C, &bank, 4);
        memcpy(rec + 0x54, &bg, 4), memcpy(rec + 0x5C, &tail, 4);  // as blip_location_bank's record has them (B43)
        int d = 0, t = 0;
        uint64_t v0 = 0, v10 = 0;
        uint32_t v1c = 0, v54 = 0, v5c = 0;
        const bool ok = spriteRecordRewrite(rec, sizeof(rec), mine, tex, &d, &t);
        memcpy(&v0, rec, 8), memcpy(&v10, rec + 0x10, 8), memcpy(&v1c, rec + 0x1C, 4), memcpy(&v54, rec + 0x54, 4), memcpy(&v5c, rec + 0x5C, 4);
        expect(ok && d == 1 && t == 1 && v0 == blips && v10 == mine && v1c == tex, "W12: the sprite record's dictionary and texture swapped");
        expect(v5c == 0 && v54 == bg, "B43: the record names no other sprite for the pause map (0, as most of the game's), the background kept");
        // a texture of the mod's named after one of the game's sprites, here the tail itself: its joaat stays out of +0x5C
        memcpy(rec + 0x10, &blips, 8), memcpy(rec + 0x1C, &bank, 4), memcpy(rec + 0x5C, &tail, 4);
        const bool named = spriteRecordRewrite(rec, sizeof(rec), mine, tail, &d, &t);
        memcpy(&v1c, rec + 0x1C, 4), memcpy(&v5c, rec + 0x5C, 4);
        expect(named && v1c == tail && v5c == 0, "a mod's texture named after a game sprite: the pause map isn't sent to that sprite");
        uint8_t two[0x70] = {};
        memcpy(two + 0x10, &blips, 8), memcpy(two + 0x20, &blips, 8), memcpy(two + 0x2C, &bank, 4);
        expect(!spriteRecordRewrite(two, sizeof(two), mine, tex, &d, &t) && d == 2 && t == 1, "W12: a record with \"blips\" twice is refused");
        uint8_t none[0x70] = {};
        expect(!spriteRecordRewrite(none, sizeof(none), mine, tex, &d, &t) && d == 0 && t == 0, "W12: a record without them is refused");
    }
    {  // W21: the handling functions and offsets read out of GET_VEHICLE_ESTIMATED_MAX_SPEED's handler, as build 1.0.2.1 has
       // it (handler +0x4A866B0, body +0x4AABD90; their bytes copied at the same distance apart)
        static const uint8_t handler[] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x38, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xce, 0x78, 0x45, 0x48, 0x8d, 0x3d, 0x1a, 0xde, 0x04, 0x06, 0x48, 0x89, 0xf9, 0xe8, 0x72, 0xe4, 0x57, 0xfb, 0x48, 0x8b, 0x06, 0x48, 0x8d, 0x4c, 0x24, 0x20, 0xc5, 0xf8, 0x10, 0x00, 0xc5, 0xf8, 0x29, 0x01, 0xe8, 0xad, 0x56, 0x02, 0x00, 0x48, 0x8b, 0x46, 0x08, 0x48, 0x89, 0xf9, 0x48, 0xc7, 0x00, 0x00, 0x00, 0x00};
        static const uint8_t body[] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x48, 0x48, 0x8b, 0x01, 0x48, 0x8b, 0x49, 0x08, 0x48, 0x89, 0x44, 0x24, 0x20, 0x48, 0x89, 0x4c, 0x24, 0x28, 0x48, 0x85, 0xc0, 0x0f, 0x84, 0x89, 0x00, 0x00, 0x00, 0x48, 0x8d, 0x4c, 0x24, 0x20, 0xe8, 0x96, 0x92, 0x28, 0xfc, 0x48, 0x85, 0xc0, 0x74, 0x7a, 0x8b, 0xb8, 0x9c, 0x00, 0x00, 0x00, 0x48, 0x89, 0xc6, 0x89, 0xf9, 0xe8, 0xe1, 0x28, 0x98, 0xfb, 0x84, 0xc0, 0x74, 0x2b, 0x89, 0xf9, 0xe8, 0x86, 0xaa, 0x5a, 0x00, 0x48, 0x8b, 0x48, 0x18, 0x48, 0x85, 0xc9, 0x74, 0x34, 0xc5, 0xfa, 0x10, 0x80, 0x8c, 0x00, 0x00, 0x00, 0xc5, 0xfa, 0x59, 0x81, 0x9c, 0x00, 0x00, 0x00, 0x48, 0x83, 0xc4, 0x48, 0x5f, 0x5e, 0xe9, 0xe2, 0x58, 0x8d, 0x00, 0x48, 0x8d};
        constexpr size_t kBody = 0x4AABD90 - 0x4A866B0;
        std::vector<uint8_t> code(kBody + sizeof(body));
        memcpy(code.data(), handler, sizeof(handler));
        memcpy(code.data() + kBody, body, sizeof(body));
        uint8_t* base = code.data() - 0x4A866B0;  // where the exe would be, for the expected addresses
        uint32_t objId = 0, data = 0;
        uint8_t *lookup = nullptr, *has = nullptr, *comp = nullptr;
        const char* why = "";
        const bool ok = handlingDecode(code.data(), &objId, &data, &lookup, &has, &comp, &why);
        expect(ok && objId == 0x9C && data == 0x18 && lookup == base + 0xD35050 && has == base + 0x42E6B0 && comp == base + 0x5056860,
               "W21: the vehicle handling code is read out of the max-speed native");
        code[kBody + 0x5E] ^= 0xFF;  // the multiply on the data's top speed gone: refused
        expect(!handlingDecode(code.data(), &objId, &data, &lookup, &has, &comp, &why), "W21: a changed handling layout is refused");
        expect(!handlingDecode(nullptr, &objId, &data, &lookup, &has, &comp, &why), "W21: no handler: refused");
    }
    {  // W21: a held mass is written again when the game puts back only half of it, and let go once the car is gone or its
       // handle leads elsewhere (a slot reused): nothing is written through a component that isn't the car's any more
        struct Fake {
            alignas(16) uint8_t obj[0x100] = {}, comp[0x100] = {}, a[0x80] = {}, phys[0x300] = {};
        };
        static Fake car;
        static bool alive;
        static const Vehicle v{0x1111, 0x2222};
        *reinterpret_cast<uint32_t*>(car.obj + 0x9C) = 7;
        *reinterpret_cast<uint8_t**>(car.comp + 0x8) = car.a;
        *reinterpret_cast<uint8_t**>(car.a + 0x38) = car.phys;
        float* m = reinterpret_cast<float*>(car.phys + 0x22C);
        auto stock = [&] { m[0] = 1565.f, m[4] = 1.f / 1565.f, m[6] = 150.f, m[7] = 6.28319f; };  // +0x22C, +0x23C, +0x244, +0x248
        stock();
        using LookupFn = uint8_t* (*)(const Entity*);
        using HasFn = bool (*)(uint32_t);
        using CompFn = uint8_t* (*)(uint32_t);
        LookupFn lookup = [](const Entity* e) -> uint8_t* { return alive && *e == v ? car.obj : nullptr; };
        HasFn hasFn = [](uint32_t id) { return id == 7; };
        CompFn compFn = [](uint32_t id) -> uint8_t* { return id == 7 ? car.comp : nullptr; };
        alive = true;
        handlingFakeForTest(reinterpret_cast<uint8_t*>(lookup), reinterpret_cast<uint8_t*>(hasFn), reinterpret_cast<uint8_t*>(compFn), 0x9C, 0x18,
                            [](uint64_t a, uint64_t b) { return alive && a == v.a && b == v.b; });
        OnScriptThread on;
        const BOOL set = vehicleHandlingSet(v, VH_HANDLING_MASS, 6260.f), capSet = vehicleHandlingSet(v, VH_HANDLING_TURN_CAP, 0.5f);
        const bool written = m[0] == 6260.f && fabsf(m[4] * 6260.f - 1.f) < 1e-4f && m[7] == 0.5f;
        m[0] = 1564.6f, m[7] = 6.28319f;  // the game puts back its mass (not the inverse) and its turn cap
        handlingTick();
        const bool heldAgain = m[0] == 6260.f && fabsf(m[4] * 6260.f - 1.f) < 1e-4f && m[7] == 0.5f;
        // the game's mass setter, hooked in game, hands the held mass for this car's archetype (the mass less 0x4C)
        uint8_t* arch = car.phys + 0x22C - 0x4C;
        const bool setterHeld = handlingMassForTest(arch, 1565.f) == 6260.f && handlingMassForTest(car.a, 1565.f) == 1565.f;
        alive = false;  // the car deleted: DOES_ENTITY_EXIST false, its handle leads nowhere
        stock();
        handlingTick();
        handlingTick();
        const bool letGo = m[0] == 1565.f && m[7] == 6.28319f && handlingMassForTest(arch, 1565.f) == 1565.f;
        alive = true;  // the slot in use again (the fake handle answers again): the hold is gone for good
        handlingTick();
        const bool staysGone = m[0] == 1565.f && m[7] == 6.28319f;
        expect(set && capSet && written && heldAgain && setterHeld && letGo && staysGone,
               "W21: a held mass and turn cap are written again when the game puts back its own (the mass without its "
               "inverse), and let go for good once the car is gone, so nothing is written through its old component");
        handlingFakeForTest(nullptr, nullptr, nullptr, 0, 0, nullptr);
    }
    {  // W21: a car's own gear ratios set in place, the count read only, a gear past the count refused, reset puts the car's
       // own back, and once the car is gone its old array is never written
        struct Fake {
            alignas(16) uint8_t obj[0x100] = {}, comp[0x100] = {};
            float ratios[7] = {-3.06f, 2.36f, 1.44f, 1.1f, 0.86f, 0.69f, 0.58f};
        };
        static Fake car;
        static bool alive;
        static const Vehicle v{0x3333, 0x4444};
        *reinterpret_cast<uint32_t*>(car.obj + 0x9C) = 9;
        *reinterpret_cast<float**>(car.comp + 0x38) = car.ratios;
        *reinterpret_cast<uint32_t*>(car.comp + 0x40) = 7, *reinterpret_cast<uint32_t*>(car.comp + 0x44) = 7;
        using LookupFn = uint8_t* (*)(const Entity*);
        using HasFn = bool (*)(uint32_t);
        using CompFn = uint8_t* (*)(uint32_t);
        LookupFn lookup = [](const Entity* e) -> uint8_t* { return alive && *e == v ? car.obj : nullptr; };
        HasFn hasFn = [](uint32_t id) { return id == 9; };
        CompFn compFn = [](uint32_t id) -> uint8_t* { return id == 9 ? car.comp : nullptr; };
        alive = true;
        handlingFakeForTest(reinterpret_cast<uint8_t*>(lookup), reinterpret_cast<uint8_t*>(hasFn), reinterpret_cast<uint8_t*>(compFn), 0x9C, 0x18,
                            [](uint64_t a, uint64_t b) { return alive && a == v.a && b == v.b; });
        OnScriptThread on;
        float count = 0, rev = 0, top = 0, past = -9;
        const bool read = vehicleHandlingGet(v, VH_HANDLING_GEAR_COUNT, &count) && count == 7.f && vehicleHandlingGet(v, VH_HANDLING_GEAR_RATIO(0), &rev) &&
                          rev == -3.06f && vehicleHandlingGet(v, VH_HANDLING_GEAR_RATIO(6), &top) && top == 0.58f &&
                          !vehicleHandlingGet(v, VH_HANDLING_GEAR_RATIO(7), &past) && past == -9.f;
        const bool refused = !vehicleHandlingSet(v, VH_HANDLING_GEAR_COUNT, 5.f) && !vehicleHandlingSet(v, VH_HANDLING_GEAR_RATIO(7), 1.f) &&
                             !vehicleHandlingSet(v, VH_HANDLING_GEAR_RATIO(1), 0.f) && !vehicleHandlingSet(v, VH_HANDLING_GEAR_RATIO(1), 150.f) &&
                             car.ratios[1] == 2.36f;
        const bool set = vehicleHandlingSet(v, VH_HANDLING_GEAR_RATIO(1), 1.4f) && vehicleHandlingSet(v, VH_HANDLING_GEAR_RATIO(1), 1.2f) &&
                         car.ratios[1] == 1.2f;
        handlingTick();
        vehicleHandlingReset(v);
        const bool back = car.ratios[1] == 2.36f;  // the car's own, not the 1.4 set in between
        vehicleHandlingSet(v, VH_HANDLING_GEAR_RATIO(2), 1.f);
        alive = false;  // the car deleted: its hold goes on the next tick
        handlingTick();
        car.ratios[2] = 5.f;  // the memory reused by someone else
        alive = true;
        vehicleHandlingReset(Vehicle{});
        const bool untouched = car.ratios[2] == 5.f;
        car.ratios[2] = 1.44f;
        car.ratios[0] = 3.f;  // reverse not below 0: not the gear list, so nothing is read or written
        const bool odd = !vehicleHandlingGet(v, VH_HANDLING_GEAR_COUNT, &count) && !vehicleHandlingSet(v, VH_HANDLING_GEAR_RATIO(1), 1.f);
        car.ratios[0] = -3.06f;
        expect(read && refused && set && back && untouched && odd,
               "W21: a car's gear ratios are set in place and the count is read only, a gear past the count is refused, reset "
               "puts the car's own back, and a car that's gone never has its old ratios written");
        handlingFakeForTest(nullptr, nullptr, nullptr, 0, 0, nullptr);
    }
    {  // W25: vehicleSirenTraffic refuses off the script thread and for no vehicle, before any native is called
        const bool off = !vehicleSirenTraffic(Vehicle{0x3333, 0x4444}, TRUE);
        OnScriptThread on;
        expect(off && !vehicleSirenTraffic(Vehicle{}, TRUE), "W25: vehicleSirenTraffic refuses off the script thread and a null vehicle");
    }
    {  // W21: the chassis record picked out of a car's store by its descriptor: two records, each with a vtable whose slot 1 is
       // mov rax, [rip+..]; ret, loading another descriptor; the store's +0x08 back at the object (tag bits in the low 4)
        alignas(16) static uint8_t code[2][16], obj[16], comp[0x40], recs[2][0x200];
        static uint8_t descs[2][0x80];
        static const void* vt[2][2];
        static uint8_t* list[2];
        for (int i = 0; i < 2; i++) {
            const uint8_t f[8] = {0x48, 0x8B, 0x05, 0x01, 0x00, 0x00, 0x00, 0xC3};  // the global just after the ret
            memcpy(code[i], f, 8);
            uint8_t* d = descs[i];
            memcpy(code[i] + 8, &d, 8);
            vt[i][1] = code[i];
            const void* v = vt[i];
            memcpy(recs[i], &v, 8);
            const float vals[3] = {0.45f, 0.5f, 0.7f};
            memcpy(recs[i] + 0xB4, &vals[0], 4), memcpy(recs[i] + 0x100, &vals[1], 4), memcpy(recs[i] + 0x108, &vals[2], 4);
            const float lock[2] = {0.735f, 1.f / 0.735f}, hand = 0.5f, wheel = 19.f;  // the steering lock and its inverse, handbrake, wheel mass
            memcpy(recs[i] + 0x8, lock, 8), memcpy(recs[i] + 0xCC, &hand, 4), memcpy(recs[i] + 0x188, &wheel, 4);
            list[i] = recs[i];
        }
        const uint64_t owner = reinterpret_cast<uint64_t>(obj) | 3;
        const int32_t n = 2;
        uint8_t** l = list;
        memcpy(comp + 8, &owner, 8), memcpy(comp + 0x24, &n, 4), memcpy(comp + 0x28, &l, 8);
        uint8_t* store = comp + 0x10;
        const bool picked = handlingChassisForTest(store, obj, descs[1]) == recs[1] && handlingChassisForTest(store, obj, descs[0]) == recs[0];
        const bool otherCar = !handlingChassisForTest(store, obj + 16, descs[1]);
        const float bad = 1.5f;  // a traction bias past 1: not the record ViceHook knows
        memcpy(recs[1] + 0x100, &bad, 4);
        const bool odd = !handlingChassisForTest(store, obj, descs[1]);
        handlingChassisForTest(store, obj, nullptr);
        expect(picked && otherCar && odd, "W21: the chassis record is picked out of a car's store by its descriptor, only for that car, and only when its values read in range");
    }
    {  // W21: the wheel functions read out of IS_VEHICLE_TYRE_BURST's handler (its shape in build 1.0.2.1, the calls'
       // targets in a small buffer): vmovaps [rcx], xmm0; call body. In the body, mov ecx, [rax+0x9C]; call the wheel
       // component; then mov rcx, rax; call the wheel by tag, which starts by taking 0x1E from the tag
        std::vector<uint8_t> code(0x200, 0x90);
        auto call = [&](size_t at, size_t to) { int32_t r = static_cast<int32_t>(to - (at + 5)); code[at] = 0xE8, memcpy(&code[at + 1], &r, 4); };
        const uint8_t vmov[] = {0xC5, 0xF8, 0x29, 0x01};
        memcpy(&code[0x10], vmov, 4), call(0x14, 0x40);
        const uint8_t movEcx[] = {0x8B, 0x88, 0x9C, 0x00, 0x00, 0x00};
        memcpy(&code[0x50], movEcx, 6), call(0x56, 0x100);
        const uint8_t movRcx[] = {0x48, 0x89, 0xC1};
        memcpy(&code[0x68], movRcx, 3), call(0x6B, 0x140);
        const uint8_t of[] = {0x41, 0x89, 0xD0, 0x41, 0x8D, 0x40, 0xE2};
        memcpy(&code[0x140], of, 7);
        uint8_t *wc = nullptr, *wo = nullptr;
        const char* why = "";
        const bool ok = wheelsDecode(code.data(), &wc, &wo, &why) && wc == code.data() + 0x100 && wo == code.data() + 0x140;
        code[0x146] = 0xE0;  // the wheel-by-tag function no longer takes 0x1E: refused
        const bool refused = !wheelsDecode(code.data(), &wc, &wo, &why) && !wheelsDecode(nullptr, &wc, &wo, &why);
        expect(ok && refused, "W21: the wheel functions are read out of the tyre-burst native, and a changed one is refused");
    }
    {  // W21: a car's grip read from its first wheel, set on all four and held each frame, refused out of range or on a
       // wheel that doesn't read right, put back on reset, and let go once the car is gone
        struct Fake {
            alignas(16) uint8_t obj[0x100] = {}, comp[0x100] = {}, w[0x100] = {};
            alignas(16) uint8_t wheel[4][0xC00] = {};
        };
        static Fake car;
        static bool alive;
        static const Vehicle v{0x5555, 0x6666};
        *reinterpret_cast<uint32_t*>(car.obj + 0x9C) = 11;
        float* grip[4];
        for (int i = 0; i < 4; i++) grip[i] = reinterpret_cast<float*>(car.wheel[i] + 0xB08), *grip[i] = 1.f;
        using LookupFn = uint8_t* (*)(const Entity*);
        using HasFn = bool (*)(uint32_t);
        using CompFn = uint8_t* (*)(uint32_t);
        using WheelOfFn = uint8_t* (*)(uint8_t*, uint32_t);
        LookupFn lookup = [](const Entity* e) -> uint8_t* { return alive && *e == v ? car.obj : nullptr; };
        HasFn hasFn = [](uint32_t id) { return id == 11; };
        CompFn compFn = [](uint32_t id) -> uint8_t* { return id == 11 ? car.comp : nullptr; };
        CompFn wheelComp = [](uint32_t id) -> uint8_t* { return id == 11 ? car.w : nullptr; };
        WheelOfFn wheelOf = [](uint8_t* w, uint32_t tag) -> uint8_t* { return w == car.w && tag >= 0x1E && tag <= 0x21 ? car.wheel[tag - 0x1E] : nullptr; };
        alive = true;
        handlingFakeForTest(reinterpret_cast<uint8_t*>(lookup), reinterpret_cast<uint8_t*>(hasFn), reinterpret_cast<uint8_t*>(compFn), 0x9C, 0x18,
                            [](uint64_t a, uint64_t b) { return alive && a == v.a && b == v.b; });
        handlingWheelsFakeForTest(reinterpret_cast<uint8_t*>(wheelComp), reinterpret_cast<uint8_t*>(wheelOf));
        OnScriptThread on;
        float got = 0;
        const bool read = vehicleHandlingGet(v, VH_HANDLING_GRIP, &got) && got == 1.f;
        uint8_t* ws[8] = {};
        const bool listed = handlingWheels(v, ws) == 4 && ws[0] == car.wheel[0] && ws[3] == car.wheel[3];
        const bool refused = !vehicleHandlingSet(v, VH_HANDLING_GRIP, 0.f) && !vehicleHandlingSet(v, VH_HANDLING_GRIP, 10.f) && *grip[0] == 1.f;
        const bool set = vehicleHandlingSet(v, VH_HANDLING_GRIP, 0.5f) && *grip[0] == 0.5f && *grip[1] == 0.5f && *grip[2] == 0.5f && *grip[3] == 0.5f;
        *grip[2] = 1.f;  // the game puts one back
        handlingTick();
        const bool held = *grip[2] == 0.5f;
        vehicleHandlingReset(v);
        const bool back = *grip[0] == 1.f && *grip[1] == 1.f && *grip[2] == 1.f && *grip[3] == 1.f;
        vehicleHandlingSet(v, VH_HANDLING_GRIP, 0.5f);
        alive = false;  // the car deleted
        handlingTick();
        for (float* g : grip) *g = 1.f;
        alive = true;
        handlingTick();
        const bool letGo = *grip[0] == 1.f && *grip[3] == 1.f;
        *grip[1] = 50.f;  // a wheel that doesn't read as grip: nothing read or written
        const bool odd = !vehicleHandlingGet(v, VH_HANDLING_GRIP, &got) && !vehicleHandlingSet(v, VH_HANDLING_GRIP, 0.5f) && *grip[0] == 1.f;
        *grip[1] = 1.f;
        expect(read && listed && refused && set && held && back && letGo && odd,
               "W21: a car's wheels are listed and its grip read from the first, set on every wheel and held each frame, refused out of range or "
               "on a wheel that doesn't read right, put back on reset, and let go once the car is gone");
        handlingWheelsFakeForTest(nullptr, nullptr);
        handlingFakeForTest(nullptr, nullptr, nullptr, 0, 0, nullptr);
    }
    {  // B56: skip_intro presses A on pad slot 0 (what the game's pad read then sees) until the game's scripts run, and
       // stops then; slot 0 is left connected or not as it was before (an earlier check here left it connected)
        static std::atomic<int> polls;
        static std::atomic<bool> sawA;
        polls = 0, sawA = false;
        XINPUT_STATE before{};
        const DWORD r0 = inputPadHookForTest(0, &before, reinterpret_cast<void*>(+[](DWORD, XINPUT_STATE*) -> DWORD { return ERROR_DEVICE_NOT_CONNECTED; }));
        auto started = []() -> bool {  // the "scripts ran" signal comes after three looks; each look checks the pad
            XINPUT_STATE st{};
            if (inputPadHookForTest(0, &st, reinterpret_cast<void*>(+[](DWORD, XINPUT_STATE*) -> DWORD { return ERROR_DEVICE_NOT_CONNECTED; })) == ERROR_SUCCESS &&
                (st.Gamepad.wButtons & XINPUT_GAMEPAD_A))
                sawA = true;
            return ++polls > 3;
        };
        const int presses = introSkipRunForTest(started, 10, 5000);
        Sleep(400);  // the last press over
        XINPUT_STATE after{};
        const DWORD r = inputPadHookForTest(0, &after, reinterpret_cast<void*>(+[](DWORD, XINPUT_STATE*) -> DWORD { return ERROR_DEVICE_NOT_CONNECTED; }));
        const int none = introSkipRunForTest([]() { return true; }, 10, 5000);  // already started: no press
        expect(presses == 3 && sawA && r == r0 && !(after.Gamepad.wButtons & XINPUT_GAMEPAD_A) && none == 0,
               "B56: skip_intro presses A on the first pad until the game's scripts run, then stops, and leaves the pad "
               "connected or not as it was");
    }
    {  // B56: hide_cursor's window procedure in front of a window's own: WM_SETCURSOR answered "no cursor" (TRUE, the
       // window's own procedure not asked) only while hidden, everything else passed on, and the window's own put back on
       // a stand-down
        static int asked;
        WNDCLASSW wc{};
        wc.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
            if (m == WM_SETCURSOR || m == WM_USER + 7) asked++;
            return m == WM_USER + 7 ? 77 : DefWindowProcW(h, m, w, l);
        };
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"VhB56Test";
        RegisterClassW(&wc);
        HWND h = CreateWindowW(L"VhB56Test", L"b56", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);
        const LONG_PTR own = GetWindowLongPtrW(h, GWLP_WNDPROC);
        const bool inFront = h && cursorPutInFrontForTest(h) && GetWindowLongPtrW(h, GWLP_WNDPROC) != own;
        const LPARAM client = MAKELPARAM(HTCLIENT, WM_MOUSEMOVE);
        asked = 0;
        cursorHideForTest(true);
        const LRESULT hiddenAnswer = SendMessageW(h, WM_SETCURSOR, reinterpret_cast<WPARAM>(h), client);
        const int askedHidden = asked;
        const LRESULT other = SendMessageW(h, WM_USER + 7, 0, 0);  // anything else still reaches the window's own
        cursorHideForTest(false);
        asked = 0;
        SendMessageW(h, WM_SETCURSOR, reinterpret_cast<WPARAM>(h), client);
        const int askedShown = asked;
        cursorStandDown();
        const bool back = GetWindowLongPtrW(h, GWLP_WNDPROC) == own;
        DestroyWindow(h);
        UnregisterClassW(L"VhB56Test", wc.hInstance);
        expect(inFront && hiddenAnswer == TRUE && askedHidden == 0 && other == 77 && askedShown == 1 && back,
               "B56: hide_cursor answers the window's WM_SETCURSOR with no cursor only while hidden, passes everything else to "
               "the window's own procedure, and a stand-down puts the window's own back");
    }
    {  // W21: the game's mass setter patched on a copy of its bytes: one 5-byte jump to the stub, the 3 bytes after it kept,
       // the original back on restore; refused when not 8-byte aligned or when another program already changed it
        static const uint8_t setter[21] = {0xC5, 0xFA, 0x11, 0x49, 0x4C, 0xE9, 0x06, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC,
                                           0xCC, 0xCC, 0xCC, 0xC5, 0xFA, 0x10, 0x41, 0x4C};
        uint8_t* block = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
        uint8_t *f = block + 0x40, *stub = block + 0x400, *odd = block + 0x84, *taken = block + 0x100;
        memcpy(f, setter, sizeof(setter)), memcpy(odd, setter, sizeof(setter)), memcpy(taken, setter, sizeof(setter));
        taken[0] = 0xE9;  // someone else's jump already there
        const char* why = handlingPatchForTest(f, stub);
        int32_t rel = 0;
        memcpy(&rel, f + 1, 4);
        const bool patched = !why && f[0] == 0xE9 && f + 5 + rel == stub && !memcmp(f + 5, setter + 5, 3) && !memcmp(f + 8, setter + 8, 13) &&
                             stub[0] == 0xFF && stub[1] == 0x25;
        handlingUnpatchForTest();
        const bool restored = !memcmp(f, setter, sizeof(setter));
        const char* whyOdd = handlingPatchForTest(odd, stub);
        const char* whyTaken = handlingPatchForTest(taken, stub);
        const bool refused = whyOdd && strstr(whyOdd, "aligned") && !memcmp(odd, setter, sizeof(setter)) && whyTaken &&
                             strstr(whyTaken, "another program") && taken[0] == 0xE9 && !memcmp(taken + 1, setter + 1, 20);
        expect(patched && restored && refused,
               "W21: the mass setter patch is one 5-byte jump to the stub with the bytes after it kept, comes off as it was, "
               "and isn't made at an address that's not 8-byte aligned or on a setter another program already changed");
        VirtualFree(block, 0, MEM_RELEASE);
    }
    {  // B21: ViceHook.log's writer thread: lines come out in order and soon, and handing one over doesn't wait for the disk
        const std::wstring path = scratch(L"logwriter.log");
        FILE* f = _wfsopen(path.c_str(), L"w", _SH_DENYNO);
        static LogWriter w;  // its thread outlives this block
        w.start(f);
        const ULONGLONG t0 = GetTickCount64();
        for (int i = 0; i < 20000; i++) w.add("line " + std::to_string(i));
        const ULONGLONG handed = GetTickCount64() - t0;
        std::string text;
        for (int k = 0; k < 100 && std::count(text.begin(), text.end(), '\n') < 20000; k++) {
            Sleep(20);
            text.clear();
            if (FILE* r = _wfsopen(path.c_str(), L"r", _SH_DENYNO)) {
                char b[4096];
                for (size_t n; (n = fread(b, 1, sizeof(b), r)) > 0;) text.append(b, n);
                fclose(r);
            }
        }
        const bool inOrder = text.rfind("line 0\nline 1\n", 0) == 0 && text.find("line 19999\n") != std::string::npos &&
                             text.find("line 9999\nline 10000\n") != std::string::npos;
        char d[160];
        snprintf(d, sizeof(d), "log writer: 20000 lines handed over in %llu ms, all in the file in order within 2 s", handed);
        expect(inOrder && w.waiting() == 0, d);
    }
    {   // B87: a mod's own .ini and log. No thread here: step gives the time, a look at the files is 500 ms apart
        static std::string told;
        ModFiles f([](const std::string& s) { told += s + "\n"; }, false);
        auto write = [](const std::wstring& path, const std::string& s) {
            FILE* o = _wfsopen(path.c_str(), L"wb", _SH_DENYNO);
            return o && fwrite(s.data(), 1, s.size(), o) == s.size() && fclose(o) == 0;
        };
        auto text = [](const std::wstring& path) {
            std::string s;
            if (FILE* r = _wfsopen(path.c_str(), L"rb", _SH_DENYNO)) {
                char b[4096];
                for (size_t n; (n = fread(b, 1, sizeof(b), r)) > 0;) s.append(b, n);
                fclose(r);
            }
            return s;
        };
        auto there = [](const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; };
        auto value = [&f](const std::wstring& path, const char* key) { std::string s; return f.get(path, "car", key, &s) ? s : std::string("none"); };
        auto set = [&f](const std::wstring& path, const char* key, const std::string& v) { return f.set(path, "car", key, &v); };
        const ULONGLONG began = GetTickCount64();
        ULONGLONG now = began + 1000;
        auto look = [&] { f.step(now += 600); };
        // A save Windows refuses once is tried again 5 s later, as it should be: said here with its error, then waited for
        auto saveNow = [&] {
            told.clear(), look();
            if (f.keysWaiting()) printf("INFO own ini: the first save waits, %llu ms in: %s", GetTickCount64() - began,
                                           told.empty() ? "the file changed, or it was not due yet\n" : told.c_str());
            for (int i = 0; i < 20 && f.keysWaiting(); i++) look();
        };
        const std::wstring none = scratch(L"ownnone.ini"), ini = scratch(L"own.ini"), wide = scratch(L"ownwide.ini"), held = scratch(L"ownheld.ini");
        if (!write(ini, "x")) {
            printf("SETUP own files: %%TEMP%% can't be written, not checked\n");
        } else {
            DeleteFileW(none.c_str());
            const bool missing = value(none, "speed") == "none" && f.version(none) == 0;
            look(), look(), look();
            expect(missing && f.version(none) == 0 && !there(none), "own ini: no file gives no value, and reading makes none");

            const std::string first = "\xEF\xBB\xBF; mine\r\n\r\n[Car]\r\nspeed = 60 ; km/h\r\nbad line\r\ngrip=1\r\n";
            write(ini, first);
            const bool read = value(ini, "SPEED") == "60" && set(ini, "speed", "80") && value(ini, "speed") == "80" && text(ini) == first;
            saveNow();
            std::string want = first;
            want.replace(want.find("60"), 2, "80");
            const bool saved = text(ini) == want && f.keysWaiting() == 0;
            look(), look(), look();
            expect(read && saved && f.version(ini) == 0,
                   "own ini: a set counts at once, is saved after, changes that value only, and is no outside change");

            // The new text is on the disk before it takes the old file's place, and a flush that fails leaves the old file
            {
                const std::wstring flushed = scratch(L"ownflush.ini");
                write(flushed, "[car]\r\na=1\r\n");
                OwnFlush::order.clear(), OwnFlush::error = 0;
                const bool on = OwnFlush::on(true) && value(flushed, "a") == "1" && set(flushed, "a", "2");
                saveNow();
                const std::string did = OwnFlush::order;  // fm; more letters when Windows refused a step and it was tried again
                const bool before = did.rfind('f', 0) == 0 && text(flushed) == "[car]\r\na=2\r\n";
                if (!before) printf("INFO own ini: flushes and renames came as \"%s\"\n", did.c_str());
                OwnFlush::error = ERROR_IO_DEVICE, set(flushed, "a", "3");
                look();
                const bool stays = text(flushed) == "[car]\r\na=2\r\n" && value(flushed, "a") == "3" && f.keysWaiting() == 1;
                OwnFlush::error = ERROR_INVALID_FUNCTION;
                for (int i = 0; i < 20 && f.keysWaiting(); i++) look();
                const bool later = text(flushed) == "[car]\r\na=3\r\n" && !f.keysWaiting();
                expect(on && before && stays && later && OwnFlush::on(false),
                       "own ini: a save is flushed before the rename, waits when the flush fails, and goes on where a drive has none");
                DeleteFileW(flushed.c_str());
                told.clear();
            }

            want.replace(want.find("80"), 2, "95.5");
            write(ini, want);
            look();
            const bool early = value(ini, "speed") == "80" && f.version(ini) == 0;
            look();
            expect(early && value(ini, "speed") == "95.5" && f.version(ini) == 1, "own ini: a change made outside is read once it has held for two looks");

            set(ini, "speed", "100");
            write(ini, want + "doors=4\r\n");
            for (int i = 0; i < 4; i++) look();
            want.replace(want.find("95.5"), 4, "100");
            expect(text(ini) == want + "doors=4\r\n" && value(ini, "doors") == "4" && value(ini, "speed") == "100" && f.version(ini) == 2 && !f.keysWaiting(),
                   "own ini: a key set while the file is changed outside: both are there after");

            write(ini, "");
            look(), look();
            const bool kept = value(ini, "speed") == "100";
            write(ini, "[car]\nspeed=5\n");
            look(), look();
            expect(kept && value(ini, "speed") == "5", "own ini: a file emptied to be written again keeps its values until the text is there");

            write(wide, std::string("\xFF\xFE[\0c\0a\0r\0]\0", 12));
            told.clear();
            const bool refused = value(wide, "speed") == "none" && !set(wide, "speed", "1") && told.find("not UTF-8") != std::string::npos;
            look(), look();
            expect(refused && text(wide).size() == 12, "own ini: a UTF-16 file is refused, said in the log, and left as it is");

            write(held, "[car]\r\nspeed=1\r\n");
            value(held, "speed");
            HANDLE h = CreateFileW(held.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            told.clear();
            const bool taken = h != INVALID_HANDLE_VALUE && set(held, "speed", "2");
            look();
            const bool waits = f.keysWaiting() == 1 && value(held, "speed") == "2" && told.find("can't be written") != std::string::npos;
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
            const bool old = text(held) == "[car]\r\nspeed=1\r\n";
            f.step(now += 6000);
            expect(taken && waits && old && text(held) == "[car]\r\nspeed=2\r\n" && !f.keysWaiting() &&
                       !there(held + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp"),
                   "own ini: a file another program holds is saved once it lets go");

            // Half written: not read until it holds, and a reload that reads it at once doesn't save over it
            const std::wstring half = scratch(L"ownhalf.ini");
            const std::string whole = "[car]\r\nspeed=7\r\ndoors=4\r\n";
            write(half, "[car]\r\nspeed=1\r\n");
            value(half, "speed");
            write(half, "[car]\r\nsp"), look();
            write(half, "[car]\r\nspeed=7\r\ndo"), look();
            const bool growing = value(half, "speed") == "1" && f.version(half) == 0;
            write(half, whole), look(), look();
            expect(growing && value(half, "speed") == "7" && value(half, "doors") == "4" && f.version(half) == 1,
                   "own ini: a file that is still growing is not read until it holds");
            set(half, "speed", "9");
            write(half, "[car]\r\nsp");
            f.reread();
            const bool left = text(half) == "[car]\r\nsp" && f.keysWaiting() == 1;
            write(half, whole);
            for (int i = 0; i < 4; i++) look();
            expect(left && text(half) == "[car]\r\nspeed=9\r\ndoors=4\r\n" && !f.keysWaiting(),
                   "own ini: a reload doesn't save over a file it has only just seen change");
            DeleteFileW(half.c_str());

            // A mod manager's link: the file it leads to is read and saved, and the link stays
            const std::wstring real = scratch(L"ownreal.ini"), link = scratch(L"ownlink.ini");
            DeleteFileW(link.c_str());
            write(real, "[car]\r\nspeed=1\r\n");
            if (!CreateSymbolicLinkW(link.c_str(), real.c_str(), SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE)) {
                printf("SETUP own ini: Windows makes no link here (error %lu), not checked\n", GetLastError());
            } else {
                const bool through = value(link, "speed") == "1" && set(link, "speed", "2");
                look();
                const bool savedThere = text(real) == "[car]\r\nspeed=2\r\n" && !f.keysWaiting() && (GetFileAttributesW(link.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT);
                write(real, "[car]\r\nspeed=33\r\n");
                look(), look();
                expect(through && savedThere && value(link, "speed") == "33", "own ini: a link's file is read and saved, and the link stays a link");
            }
            DeleteFileW(link.c_str()), DeleteFileW(real.c_str());

            // As the game crashes nothing goes to ViceHook.log: the crash may have come inside its lock
            write(held, "[car]\r\nspeed=1\r\n");
            look(), look();
            h = CreateFileW(held.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            set(held, "speed", "3");
            told.clear();
            f.flushNow();
            const bool silent = told.empty() && f.keysWaiting() == 1;
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
            f.flushNow();
            expect(silent && text(held) == "[car]\r\nspeed=3\r\n" && !f.keysWaiting(), "own ini: a crash writes what waits and says nothing in the log");

            const std::wstring log = scratch(L"own.log"), full = scratch(L"ownfull.log"), old1 = scratch(L"ownfull.old.log"), busy = scratch(L"ownbusy.log");
            for (auto& p : {log, full, old1, busy}) DeleteFileW(p.c_str());
            f.log(log, "one"), f.log(log, "two\r\n");
            const bool notYet = !there(log);
            look();
            const std::string lines = text(log);
            expect(notYet && lines.size() == 2 * (26 + 3 + 2) && lines[0] == '[' && lines.substr(24, 7) == "] one\r\n" && lines.substr(31 + 24) == "] two\r\n",
                   "own log: each line has the date and time and one line end");

            const std::string pad(1000, 'x');
            int in = 0, out = 0;
            for (int round = 0; round < 3; round++) {
                for (int i = 0; i < 900; i++) (f.log(full, pad + std::to_string(round)) ? in : out)++;
                look();
            }
            f.log(full, "newest");
            look();
            const std::string a = text(full), b = text(old1);
            expect(in == 2700 && !out && a.size() <= ModFiles::kMaxLog && b.size() <= ModFiles::kMaxLog && b.size() > 900000 &&
                       a.size() > 14 && a.substr(a.size() - 10) == "] newest\r\n",
                   "own log: at 1 MB the file becomes .old.log, the newest line is in the new one");
            in = out = 0;
            for (int i = 0; i < 1100; i++) (f.log(full, pad) ? in : out)++;
            look();
            expect(in > 900 && out > 0 && text(full).find("] (" + std::to_string(out) + " line(s) left out)\r\n") != std::string::npos,
                   "own log: lines over 1 MB in memory are refused, and the file says how many");

            f.log(busy, "1");
            look();
            h = CreateFileW(busy.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            f.log(busy, "2");
            look();
            f.log(busy, "3");
            look();
            const size_t waiting = f.linesWaiting();
            if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
            look();
            const std::string all = text(busy);
            expect(h != INVALID_HANDLE_VALUE && waiting == 2 && all.size() == 3 * 29 && all[26] == '1' && all[29 + 26] == '2' && all[58 + 26] == '3',
                   "own log: lines for a file another program holds wait and come in order");

            // A line over the limit by itself, as the first one: refused, and the next ones still land
            const std::wstring big = scratch(L"ownbig.log"), stuck = scratch(L"ownstuck.log"), stuckOld = scratch(L"ownstuck.old.log");
            for (auto& p : {big, stuck, stuckOld}) DeleteFileW(p.c_str());
            const bool tooLong = !f.log(big, std::string(ModFiles::kMaxLog, 'x')) && f.log(big, "ok");
            look();
            expect(tooLong && text(big).size() == 26 + 2 + 2 && f.log(big, "more"), "own log: a line over 1 MB is refused, and the next one is written");
            look();

            // A folder has the old log's name, so the full log can't move: it keeps its size, and says what it left out later
            CreateDirectoryW(stuckOld.c_str(), nullptr);
            write(stuck, std::string(ModFiles::kMaxLog - 10, 'x'));
            told.clear();
            f.log(stuck, "a"), look();
            f.log(stuck, "b"), look();
            const bool limit = text(stuck).size() == ModFiles::kMaxLog - 10 && told.find("can't become its .old.log") != std::string::npos;
            RemoveDirectoryW(stuckOld.c_str());
            f.log(stuck, "c"), look();
            const std::string after = text(stuck);
            expect(limit && after.find("] (2 line(s) left out)\r\n") != std::string::npos && after.size() > 5 && after.substr(after.size() - 5) == "] c\r\n",
                   "own log: a full file that can't move stays at its size, and the lost lines are counted");
            for (auto& p : {big, stuck, stuckOld}) DeleteFileW(p.c_str());

            // With its thread: 20,000 lines while it is held, so none of them can have waited for the disk
            static ModFiles* w = new ModFiles([](const std::string&) {});  // its thread outlives this block
            const std::wstring many = scratch(L"ownmany.log");
            DeleteFileW(many.c_str());
            w->hold(true);
            int handed = 0;
            for (int i = 0; i < 20000; i++) handed += w->log(many, "line " + std::to_string(i));
            const bool all20k = handed == 20000 && w->linesWaiting() == 20000 && !there(many);
            w->hold(false);
            std::string got;
            for (int k = 0; k < 250 && (std::count(got.begin(), got.end(), '\n') < 20000 || !w->writer()); k++) Sleep(20), got = text(many);
            size_t at = 0;
            int inOrder = 0;
            for (; inOrder < 20000; inOrder++) {
                const std::string line = "] line " + std::to_string(inOrder) + "\r\n";
                if (at + 24 > got.size() || got.compare(at + 24, line.size(), line) != 0) break;
                at += 24 + line.size();
            }
            expect(all20k && inOrder == 20000 && at == got.size() && w->writer() && w->writer() != GetCurrentThreadId(),
                   "own log: 20000 lines are taken while the writer is held, then written in order by its own thread");
            for (auto& p : {log, full, old1, busy, many, ini, wide, held}) DeleteFileW(p.c_str());

            // The exports that take a path
            char path[1024] = "", buf[8] = "";
            const std::wstring viaPath = scratch(L"ownvia.ini"), viaLog = scratch(L"ownvia.log");
            DeleteFileW(viaPath.c_str()), DeleteFileW(viaLog.c_str());
            WideCharToMultiByte(CP_UTF8, 0, viaPath.c_str(), -1, path, sizeof(path), nullptr, nullptr);
            std::string slashes = path;
            std::replace(slashes.begin(), slashes.end(), '\\', '/');
            const bool wrote = configSetIn(path, "car", "name", "caf\xC3\xA9s") && configGetStringIn(slashes.c_str(), "CAR", "NAME", nullptr, buf, 5) == 6 &&
                               !strcmp(buf, "caf") && configGetStringIn(path, "car", "none", "def", buf, sizeof(buf)) == 3 && !strcmp(buf, "def") &&
                               configGetStringIn(path, "car", "none", nullptr, buf, sizeof(buf)) == -1 && configVersionIn(path) == 0;
            WideCharToMultiByte(CP_UTF8, 0, viaLog.c_str(), -1, path, sizeof(path), nullptr, nullptr);
            const bool logged = modLogIn(path, "hello") && !configSetIn(path, "car", "a", "1");
            modFilesReread();
            expect(wrote && logged && text(viaPath) == "[car]\r\nname=caf\xC3\xA9s\r\n" && text(viaLog).substr(24) == "] hello\r\n",
                   "own files by path: one file for both slashes, text cut at a whole character, -1 for no key and no default");
            DeleteFileW(viaPath.c_str()), DeleteFileW(viaLog.c_str());
        }
        expect(ModFiles::pathOk(L"C:\\mods\\my.mod.ini", L".ini") && ModFiles::pathOk(L"C:\\a..b\\c..d.ini", L".ini") && !ModFiles::pathOk(L"C:\\mods\\ViceHook.ini", L".ini") &&
                   !ModFiles::pathOk(L"C:\\mods\\vicemenu.INI", L".ini") && !ModFiles::pathOk(L"C:\\mods\\a.manifest.ini", L".ini") &&
                   !ModFiles::pathOk(L"C:\\mods\\ViceHook.log", L".log") && !ModFiles::pathOk(L"mods\\a.ini", L".ini") &&
                   !ModFiles::pathOk(L"C:\\mods\\..\\a.ini", L".ini") && !ModFiles::pathOk(L"C:\\mods\\a.txt", L".ini") &&
                   !ModFiles::pathOk(L"C:\\mods\\a.ini:b.ini", L".ini") && !ModFiles::pathOk(L"C:\\mods\\.ini", L".ini"),
               "own files: ViceHook's files, manifests, other endings and paths that aren't full are refused");
        expect(!configSet("car", "a", "1") && configGetInt("car", "a", 7) == 7 && configGetFloat("car", "a", .5f) == .5f && configGetBool("car", "a", TRUE) == TRUE &&
                   configVersion() == 0 && !modLog("x") && !configSet("car", nullptr, "1") && !modLog(nullptr),
               "own files: a call that comes from no plugin gets its defaults");
    }
    {
        // B25 with no game's natives bound (a stand-in): every field says unavailable with a reason, and get and set
        // fail cleanly; an unknown name is -1
        char why[160] = "";
        double v = 7;
        const int info = gameFieldInfo("vehicle.top_speed_modifier", why, sizeof(why));
        printf("  vehicle.top_speed_modifier with no game: %d, %s\n", info, why);
        double snow = 7;
        expect(gameFieldInfo("weather.snow_level", why, sizeof(why)) == 0 && strstr(why, "unavailable: ") == why &&
                   !gameFieldGet(Entity{}, "weather.snow_level", &snow) && snow == 7 && !gameFieldSet(Entity{}, "weather.frozen", 1),
               "weather fields on a stand-in: unavailable with the reason, get and set FALSE");
        expect(info == 0 && strstr(why, "unavailable: ") == why && strlen(why) > 13 &&
                   !gameFieldGet(Entity{1, 0}, "vehicle.top_speed_modifier", &v) && v == 7 &&
                   !gameFieldSet(Entity{1, 0}, "ped.knock_off_vehicle", 1) &&
                   gameFieldInfo("vehicle.nothing", why, sizeof(why)) == -1 && gameFieldInfo(nullptr, nullptr, 0) == -1,
               "game fields on a stand-in: unavailable with the reason, get and set FALSE, an unknown name -1");
        double heat = 7;
        expect(gameFieldInfo("police.heat_tier", why, sizeof(why)) == 0 && strstr(why, "unavailable: ") == why && !gameFieldGet(Entity{}, "police.heat_tier", &heat) && heat == 7 &&
                   !gameFieldSet(Entity{}, "police.heat_tier", 0) && !gameFieldSet(Entity{}, "police.known_look.appearance", 0),
               "police heat fields on a stand-in: unavailable with the reason, get and set FALSE");
    }
    {   // W23: the parts vehiclePlateSet takes off, from the game's files: a fixed text, a banshee's, a fleet number; not a plate style, nor the empty fleet number
        const bool texts = platePartHasText(0x4B5BDF84) && platePartHasText(0x0177429F) && platePartHasText(0x809D287E);
        expect(texts && !platePartHasText(0x65BFE5E1) && !platePartHasText(0x2D08D0F8) && !platePartHasText(0x7DAF0CCB) && !platePartHasText(0) && !platePartHasText(~0u),
               "plates: a part with a text of its own is known by its id, a plate style isn't one");
    }
    {   // W28: paintNearest needs no game: the table is ViceHook's own
        uint32_t part = 0, colour = 0;
        float dist = -1.f;
        const bool exact = paintNearest(1, 0xB31B37, &part, &colour, &dist) && part == 0xC2526BAEu && colour == 0xB31B37u && dist < 0.01f;
        uint32_t gp = 0, gc = 0;
        float gd = -1.f;
        const bool green = paintNearest(1, 0x00FF00, &gp, &gc, &gd) && ((gc >> 8) & 255) > ((gc >> 16) & 255) + 40 && ((gc >> 8) & 255) > (gc & 255) + 40 && gd > 1.f;
        uint32_t keep = 77;
        float keepD = 5.f;
        const bool slots = !paintNearest(0, 0, &keep, nullptr, &keepD) && !paintNearest(6, 0, &keep, nullptr, &keepD) && keep == 77 && keepD == 5.f && paintNearest(5, 0x808080, nullptr, nullptr, nullptr);
        printf("  paintNearest: Pink in Paint 1 -> part %08X colour %06X distance %.3f; pure green -> %06X at %.1f\n", part, colour, dist, gc, gd);
        expect(exact && green && slots, "paintNearest with no game: Pink is found exactly, green gets a green one with a distance, slots 0 and 6 are refused");
    }
    {   // no memory for the scan's tables: start() stays off with a line, where the exception ended the game
        uint8_t* const base = g_base;
        g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        g_natives[1] = nullptr;
        size_t n = 7;
        t_failNew = 1;
        const bool off = !scanNativesOrOff(&n);
        t_failNew = 0;
        std::vector<std::pair<uint64_t, std::string>> said;
        logHistory(0, &said);
        expect(off && !n && g_natives.empty() && !said.empty() && said.back().second == "out of memory while looking for the game's natives: ViceHook stays off",
               "no memory for the native scan: nothing is bound, and the log says ViceHook stays off");
        // memory stays gone: vhLog throws too, and the line is written to the file without it
        FILE* const log = g_log;
        g_log = nullptr;
        tmpfile_s(&g_log);
        n = 7;
        t_failNew = -1;
        const bool gone = !scanNativesOrOff(&n);
        t_failNew = 0;
        char line[128] = "";
        if (g_log) rewind(g_log), fgets(line, sizeof(line), g_log), fclose(g_log);
        g_log = log;
        expect(gone && !n && g_natives.empty() && !strcmp(line, "out of memory while looking for the game's natives: ViceHook stays off\n"),
               "no memory for the scan or for the log line: ViceHook stays off and the line is still in the file");
        expect(scanNativesOrOff(&n), "with memory again the scan runs");
        g_natives.clear();
        g_base = base;
    }
    if (argc >= 2) {
        // #87: under a layer the first scan can be of the layer's own exe, before the game is mapped. That scan maps
        // the exe's file; the game's scan must map the game's file, not read the game's offsets in the exe's
        g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        const size_t own = scanNatives();
        printf("  #87: this exe first: %zu natives\n", own);
        g_natives.clear();
        const HMODULE mapped = LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (!mapped) return printf("FAIL cannot map %ls: error %lu\n", argv[1], GetLastError()), 2;  // checked before the - 2: null - 2 is no small number
        g_base = reinterpret_cast<uint8_t*>(mapped) - 2;
        g_imageFile = argv[1];  // the clean copy a patched handler is matched on (an image resource has no module name)
        size_t n = scanNatives();
        auto rva = [](uint64_t id) {
            auto it = g_natives.find(id);
            return it == g_natives.end() ? 0ull : static_cast<unsigned long long>(static_cast<uint8_t*>(it->second) - g_base);
        };
        printf("build %u, natives %zu, PLAYER_PED_ID +0x%llX, GET_FRAME_COUNT +0x%llX\n",
               ntOf(g_base)->FileHeader.TimeDateStamp, n, rva(kPlayerPedId), rva(kGetFrameCount));
        expect(n == 6820 && rva(kPlayerPedId) == 0x4504480 && rva(kGetFrameCount) == 0x3E85700 &&
                   rva(0xF9F5FD94F97BC258ull) == 0x3C13760,  // SET_ENTITY_COORDS
               "native scan");
        expect(namesGamePdb(g_base), "the game is known by its PDB name");
        {  // #75: another program writes a jump over a handler's first bytes; the scan still binds it there
            const uint64_t ids[4] = {kPlayerPedId, kGetFrameCount, kThisThread, 0x582C0998B0981713ull};  // and GET_GAME_TIMER
            uint8_t* at[4];
            uint8_t saved[4][16];
            DWORD old = 0;
            bool patched = true;
            for (int i = 0; i < 4; i++) {
                at[i] = static_cast<uint8_t*>(g_natives[ids[i]]);
                patched = patched && at[i] && writableCopy(at[i], 16, &old);  // writing to a page that stays read-only is a crash
            }
            for (int i = 0; patched && i < 4; i++) {
                memcpy(saved[i], at[i], 16);
                at[i][0] = 0xE9;  // jmp rel32, as a detour writes it, then filler over what the scan looks at
                memset(at[i] + 1, 0xCC, 15);
            }
            g_natives.clear();
            const size_t again = scanNatives();
            bool same = true;
            for (int i = 0; i < 4; i++) same = same && g_natives.count(ids[i]) && g_natives[ids[i]] == at[i];
            char d[160];
            snprintf(d, sizeof(d), "patched %d; natives %zu (was %zu), %zu through a patch", patched, again, n, g_nativesThroughDetour);
            expect(patched && again == n && same && g_nativesThroughDetour == 4,
                   "#75: four handlers with a jump over their first bytes still bind, at their own addresses");
            puts(d);
            for (int i = 0; patched && i < 4; i++) memcpy(at[i], saved[i], 16);
            g_natives.clear();
            scanNatives();
        }
        {   // memory runs out halfway: the clean copy is unmapped and no half table is left
            t_failNew = 5000;
            const bool off = !scanNativesOrOff(&n), mid = !t_failNew;
            t_failNew = 0;
            const bool empty = g_natives.empty() && !g_clean && !g_cleanFor;
            expect(off && mid && empty && scanNativesOrOff(&n) && n == 6820, "no memory halfway through the native scan: nothing stays bound or mapped, and a new scan finds them all");
        }
        {  // #93: the clean copy the #75 scan used is unmapped once the scan ends, so the game's file is mapped as an image
           // once: a mod that scans memory for the game found the extra read-only copy first and couldn't patch it
            wchar_t want[MAX_PATH * 2] = L"", got[MAX_PATH * 2];
            K32GetMappedFileNameW(GetCurrentProcess(), g_base, want, MAX_PATH * 2);
            int views = 0;
            MEMORY_BASIC_INFORMATION mb{};
            for (uint8_t* p = nullptr; VirtualQuery(p, &mb, sizeof(mb)); p = static_cast<uint8_t*>(mb.BaseAddress) + mb.RegionSize)
                if (mb.Type == MEM_IMAGE && mb.BaseAddress == mb.AllocationBase && *want &&
                    K32GetMappedFileNameW(GetCurrentProcess(), mb.BaseAddress, got, MAX_PATH * 2) && !_wcsicmp(got, want))
                    views++;
            printf("  #93: the game file is mapped as an image %d time(s)\n", views);
            expect(views == 1, "#93: after a scan that used the game file's clean copy, the game file is mapped as an image once");
        }
        {
            int n = -1, none = -1;
            uint8_t* at = static_cast<uint8_t*>(patternFind("80 3D ?? ?? ?? ?? 00 74 03 31 C0 C3 48 8B 0D ? ? ? ? B0 01 83 79 08 01 74 EE C3", &n));
            size_t size = 0;
            uint8_t* image = static_cast<uint8_t*>(getGameImage(&size));
            expect(n == 1 && at && image == g_base && at > image && at < image + size && !patternFind("C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3 C3", &none) && none == 0,
                   "patternFind: the autosave check once, inside getGameImage's range; a pattern that isn't there gives null and 0");
            expect(!patternFind("48 8B", nullptr) && !patternFind("ZZ 8B 05 00 00", nullptr) && !patternFind(nullptr, nullptr),
                   "patternFind: under 4 fixed bytes, a bad hex byte, null are refused");
        }
        expect(!namesGamePdb(reinterpret_cast<uint8_t*>(GetModuleHandleW(L"kernel32.dll"))),
               "another module is not taken for the game");
        // The natives "flow pass" calls by id (Discovery bit, stats bus pass and result), at their handlers in
        // natcalls.json of build 1.0.2.1.
        expect(rva(0xF7049FB4CE6EA969ull) == 0x3CD8A00 && rva(0xB3482A05B38622A2ull) == 0x44643D0 &&
                   rva(0xD247C0815238CA93ull) == 0x4464380,
               "flow pass natives F704 / B348 / D247 bound as in build 1.0.2.1");
        for (auto& fn : kFns)
            expect(g_base[fn.rva - 1] == 0xCC && memcmp(g_base + fn.rva, fn.head, 16) == 0, fn.what);
        // The engine patterns (patterns.cpp): each matches exactly once in this exe, at the address the code called
        // or read before they replaced it.
        ULONGLONG t0 = GetTickCount64();
        patternsResolve(g_base);
        printf("patterns searched in %llu ms\n", GetTickCount64() - t0);
        for (int i = 0; i < P_COUNT; i++) {
            const PatternResult& r = pattern(static_cast<EnginePattern>(i));
            unsigned long long at = r.at ? static_cast<unsigned long long>(r.at - g_base) : 0;
            char what[128];
            snprintf(what, sizeof(what), "pattern %s: %d match, game+0x%llX (1.0.2.1 address 0x%X)", r.name, r.matches, at,
                     kPatternWas[i]);
            expect(r.matches == 1 && at == kPatternWas[i], what);
            printf("  %s\n", what);
        }
        {
            HMODULE was = std::exchange(g_self, GetModuleHandleW(nullptr));
            expect(getHookFeature("gravitySet") == 1, "gravity: the game's four functions lead to each other the way ViceHook expects");
            const float* strength = reinterpret_cast<const float*>(pattern(P_GRAVITY_STRENGTH).at);
            printf("  gravity in the image: %.2f\n", *strength);
            g_self = was;
        }
        char pats[256];
        getPatterns(pats, sizeof(pats));
        expect(strcmp(pats, "160 of 160 engine patterns resolved") == 0 && patternNeed({P_PIN, P_UNPIN}).empty(), pats);
        SpeechCalls speech{};
        expect(speechCalls(&speech) && reinterpret_cast<uint8_t*>(speech.entity) == g_base + 0x5009180 && reinterpret_cast<const uint8_t*>(speech.sound) == g_base + 0x51DC3C0 &&
                   reinterpret_cast<const uint8_t*>(speech.times) == g_base + 0x36A3B0 && getHookFeature("pedSpeech") == 1,
               "speech: the calls read from the game's speech native are the ones of 1.0.2.1");
        {  // The same search in the game as a layer leaves it in memory: its loads from gs:[0x58] are other code there.
           // ped_register had such a load in its bytes, so it matched here and not in the running game.
            const char* kOldPedRegister = "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 48 C5 F8 29 74 24 30 66 83 79 08 00 "
                                          "0F 84 ? ? ? ? 65 48 8B 04 25 58 00 00 00";
            int inFile = -1, inMemory = -1;
            patternFind(kOldPedRegister, &inFile);
            std::vector<std::pair<uint8_t*, std::array<uint8_t, 9>>> loads;
            bool written = true;
            auto nt = ntOf(g_base);
            auto sec = IMAGE_FIRST_SECTION(nt);
            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
                if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
                uint8_t *p = g_base + sec->VirtualAddress, *hi = p + sec->Misc.VirtualSize;
                for (; written && p + 9 <= hi; p++) {
                    if (p[0] != 0x65 || (p[1] != 0x48 && p[1] != 0x4C) || p[2] != 0x8B || (p[3] & 0xC7) != 0x04 || memcmp(p + 4, "\x25\x58\0\0\0", 5)) continue;
                    std::array<uint8_t, 9> was;
                    memcpy(was.data(), p, 9);
                    DWORD old = 0;
                    if (!(written = writableCopy(p, 9, &old))) break;
                    memset(p, 0xCC, 9);
                    loads.push_back({p, was});
                    p += 8;
                }
            }
            patternFind(kOldPedRegister, &inMemory);
            patternsResolve(g_base);
            std::string lost;
            for (int i = 0; i < P_COUNT; i++) {
                const PatternResult& r = pattern(static_cast<EnginePattern>(i));
                if (r.matches != 1 || r.at != g_base + kPatternWas[i]) lost += std::string(lost.empty() ? "" : ", ") + r.name;
            }
            for (auto& [at, was] : loads) memcpy(at, was.data(), 9);
            patternsResolve(g_base);
            printf("  %zu loads from gs:[0x58] changed; the old ped_register: %d match in the file, %d after; lost: %s\n",
                   loads.size(), inFile, inMemory, lost.empty() ? "none" : lost.c_str());
            expect(written && loads.size() > 1000 && inFile == 1 && inMemory == 0,
                   "gs loads changed as a layer does it: the old ped_register pattern is gone");
            expect(written && lost.empty(), ("gs loads changed as a layer does it: every pattern still matches once, at its address; lost: " + lost).c_str());
            getPatterns(pats, sizeof(pats));
            expect(strcmp(pats, "160 of 160 engine patterns resolved") == 0, "the loads are put back");
        }
        expect(autosaveRunning() == 0, "autosaveRunning reads the job global: no job in the exe on disk, so 0");
        // gameState's plain fields (B83): a second instruction in the code names the same address, and a thread can tell both
        {
            auto target = [](const char* bytes, int disp) -> uint8_t* {
                int n = 0;
                uint8_t* m = static_cast<uint8_t*>(patternFind(bytes, &n));
                if (n != 1) return nullptr;
                int32_t to;
                memcpy(&to, m + disp, 4);
                return m + disp + 4 + to;
            };
            expect(pattern(P_PAUSE_REQUEST).at && target("08 0D ? ? ? ? C3 CC CC CC CC CC CC CC CC CC F6 D1 20 0D ? ? ? ? C3", 20) == pattern(P_PAUSE_REQUEST).at,
                   "game state: the pause request is set and cleared at one address");
            expect(pattern(P_LOADING_SCREEN).at &&
                       target("56 48 83 EC 20 8B 05 ? ? ? ? 39 C8 75 06 48 83 C4 20 5E C3 89 CE 89 C1 89 F2 E8 ? ? ? ? 89 35 ? ? ? ? EB E7", 34) ==
                           pattern(P_LOADING_SCREEN).at,
                   "game state: the loading screen's dword is compared and written at one address");
            uint32_t known = 0;
            const uint32_t on = gameState(&known), plain = VH_STATE_LOADING | VH_STATE_PAUSED;
            expect((known & plain) == plain && !(on & plain) && on & VH_STATE_NOT_READY && !(known & (VH_STATE_MAP | VH_STATE_PAUSE_MENU)),
                   "game state: with no frame a thread still tells loading and paused (both 0 in the exe on disk), not the screens");
        }
        {  // pause rows and alert pages: every place found, then with another mod's jump over five of them
            HMODULE self = g_self;
            g_self = GetModuleHandleW(nullptr);  // getHookFeature looks the export up in this exe
            pauseHooksForTest();
            const bool can = getHookFeature("pauseRowAdd") == 1 && getHookFeature("alertOpen") == 1;
            // the exe is mapped read only, so MinHook refuses it: a hook that fails is tried again later, and the row waits
            const int row = pauseRowAdd("Row", nullptr, nullptr, nullptr);
            const bool waits = row > 0 && getHookFeature("pauseRowAdd") == 1 && pauseRowRemove(row);
            expect(can && waits, "pause rows: on with every place found, and a row whose hook fails for now keeps its id");
            const EnginePattern jumped[] = {P_UI_PARSE_ARRAY, P_UI_ATTACH, P_UI_SEND, P_UI_ROUTE, P_ALERT_BUTTON};
            constexpr int kJumped = static_cast<int>(sizeof(jumped) / sizeof(jumped[0]));
            uint8_t* at[kJumped];
            uint8_t was[kJumped][5];
            DWORD old = 0;
            bool wrote = true;
            for (int i = 0; i < kJumped; i++) {
                at[i] = pattern(jumped[i]).at;
                wrote = wrote && at[i] && VirtualProtect(at[i], 5, PAGE_WRITECOPY, &old);
                if (!wrote) break;
                memcpy(was[i], at[i], 5);
                at[i][0] = 0xE9;
                memset(at[i] + 1, 0x11, 4);
            }
            expect(wrote, "pause rows: the five places can be written in this copy of the exe");
            if (wrote) {
                uint64_t seq = logHistory(~0ull, nullptr);
                patternsResolve(g_base);
                std::vector<std::pair<uint64_t, std::string>> lines;
                logHistory(seq, &lines);
                int said = 0, missing = 0;
                for (auto& l : lines) {
                    if (l.second.find("; off: ") == std::string::npos) continue;
                    missing++;
                    for (EnginePattern p : jumped)
                        if (l.second.find(std::string("pattern ") + pattern(p).name + ": not found (a jump is there now, another mod may have put it there)") == 0) said++;
                }
                expect(said == kJumped && missing == kJumped, "patterns: five places with another mod's jump on them are named so in the log, and no other place is lost");
                pauseHooksForTest();
                expect(getHookFeature("pauseRowAdd") == 0 && getHookFeature("alertOpen") == 0 &&
                           pauseRowAdd("Row", nullptr, nullptr, nullptr) == 0 && alertOpen("Heading", "Body", nullptr) == 0,
                       "pause rows and alert pages: off with another mod's jump on their places, from the first row on");
                for (int i = 0; i < kJumped; i++) memcpy(at[i], was[i], 5);
                patternsResolve(g_base);
                pauseHooksForTest();
                getPatterns(pats, sizeof(pats));
                expect(strcmp(pats, "160 of 160 engine patterns resolved") == 0 && getHookFeature("pauseRowAdd") == 1, "pause rows: on again with the places as they were");
            }
            g_self = self;
        }
        // Vehicle parts (src/vehparts.cpp): what the add-a-part native's code says, as read by hand from build 1.0.2.1.
        {
            VehPartsCode d{};
            const char* why = "";
            bool ok = vehPartsDecode(static_cast<uint8_t*>(nativeHandler(0xF8D9720AB9633C40ull)),
                                     static_cast<uint8_t*>(nativeHandler(0xBAF45734DD937C4Eull)), &d, &why);
            auto at = [](uint8_t* p) { return static_cast<unsigned long long>(p - g_base); };
            char what[256];
            snprintf(what, sizeof(what),
                     "vehicle parts decoded (%s): lock +0x%llX lookup +0x%llX id +0x%X comp +0x%llX catalogue +0x%llX "
                     "base +0x%llX apply +0x%llX list +0x%X/+0x%X waiting +0x%X/+0x%X",
                     why, at(d.lock), at(d.lookup), d.objId, at(d.comp), at(d.catalogue), at(d.recordBase), at(d.apply),
                     d.count, d.list, d.pendingAdd, d.pendingRemove);
            printf("  %s\n", what);
            expect(ok && at(d.lock) == 0xAAD44E0 && at(d.lockFn) == 0x4B40 && at(d.unlockFn) == 0x4D9DAB0 &&
                       at(d.lookup) == 0xD35050 && d.objId == 0x9C && at(d.comp) == 0x4E68150 &&
                       at(d.catalogue) == 0xAB83EB8 && at(d.apply) == 0x3D1E560 && d.count == 0x304 &&
                       d.list == 0x308 && d.pendingAdd == 0x288 && d.pendingRemove == 0x290 && at(d.remove) == 0x3D1E200,
                   what);
            const char* none = "";
            expect(!vehPartsDecode(static_cast<uint8_t*>(nativeHandler(0xF9F5FD94F97BC258ull)),
                                   static_cast<uint8_t*>(nativeHandler(0xBAF45734DD937C4Eull)), &d, &none) && *none,
                   "vehicle parts: another native's handler is refused, with the reason");
        }
        {
            // B25: each named field read out of its native's code, at the addresses seen in 1.0.2.1's disassembly
            struct { const char* name; uint32_t offset; unsigned long long getter, lookup; } want[] = {
                {"vehicle.top_speed_modifier", 0x460, 0x4DB7A10, 0xD35050},
                {"vehicle.siren.state", 0x60, 0x4E9DBE0, 0xD35050},
                {"ped.knock_off_vehicle", 0xB08, 0x1B61240, 0x526E340},
                // B38: a vehicle's gearbox and engine, from the typed component getters (no native reads them)
                {"vehicle.gearbox.gear_count", 0xE4, 0x5056860, 0xD35050}, {"vehicle.gearbox.current_gear", 0xD4, 0x5056860, 0xD35050},
                {"vehicle.gearbox.target_gear", 0xDC, 0x5056860, 0xD35050}, {"vehicle.gearbox.first_forward_gear", 0xF8, 0x5056860, 0xD35050},
                {"vehicle.gearbox.reverse_gear", 0xF4, 0x5056860, 0xD35050}, {"vehicle.gearbox.final_drive", 0x88, 0x5056860, 0xD35050},
                {"vehicle.gearbox.cvt", 0x105, 0x5056860, 0xD35050}, {"vehicle.engine.speed", 0x34, 0x50572A0, 0xD35050},
                {"vehicle.engine.idle_speed", 0x74, 0x50572A0, 0xD35050}, {"vehicle.engine.redline_speed", 0x70, 0x50572A0, 0xD35050},
            };
            for (auto& w : want) {
                uint32_t off = 0;
                uint8_t *getter = nullptr, *lookup = nullptr;
                const char* why = "";
                const bool ok = gameFieldDecode(w.name, &off, &getter, &lookup, &why);
                char what[200];
                snprintf(what, sizeof(what), "game field %s decoded (%s): +0x%X of the component from +0x%llX, object from +0x%llX",
                         w.name, why, off, static_cast<unsigned long long>(getter - g_base), static_cast<unsigned long long>(lookup - g_base));
                expect(ok && off == w.offset && static_cast<unsigned long long>(getter - g_base) == w.getter &&
                           static_cast<unsigned long long>(lookup - g_base) == w.lookup, what);
            }
            // B38: the weather fields are globals, found by the code that uses them (patterns.cpp), no entity
            struct { const char* name; unsigned long long global; uint32_t offset; } world[] = {
                {"weather.snow_level", 0xAB46408}, {"weather.forced_type", 0xAB461CC}, {"weather.frozen", 0xAB461D0},
                {"weather.change_type", 0xAB461B0}, {"weather.override_type", 0xAB46418},
                {"weather.stay_after_change", 0xAB461C5}, {"weather.releasing", 0xAB461C6}, {"weather.hold_until", 0xAB461C8},
                {"weather.scripted_type", 0xAB461E8}, {"weather.day_offset", 0xAB46140},
                {"weather.time_offset", 0xAB46144}, {"weather.season_count", 0xAB46540}, {"weather.season", 0xAB46548},
                {"weather.season_part", 0xAB4654C},
                {"relationship.value", 0xA94B7A8, 0x17C}, {"relationship.range_high", 0xA94B7A8, 0x188},
                {"relationship.range_low", 0xA94B7A8, 0x18C}, {"relationship.blocked", 0xA94B7A8, 0x191},
                // the weapon carry limits: the offset read out of the code the pattern finds (the setters, the room check)
                {"inventory.weapon_carry_limit.long", 0x1AAC8D0, 0x234}, {"inventory.weapon_carry_limit.short", 0x1AACA00, 0x238},
                {"inventory.weapon_carry_limit.third", 0x1614CBB, 0x244},
            };
            for (auto& w : world) {
                uint32_t off = 0;
                uint8_t *getter = nullptr, *lookup = nullptr;
                const char* why = "";
                const bool ok = gameFieldDecode(w.name, &off, &getter, &lookup, &why);
                char what[200];
                snprintf(what, sizeof(what), "game field %s decoded (%s): the global at +0x%llX", w.name, why,
                         static_cast<unsigned long long>(getter - g_base));
                expect(ok && !lookup && off == w.offset && static_cast<unsigned long long>(getter - g_base) == w.global, what);
            }
            uint32_t off = 0;
            uint8_t *getter = nullptr, *lookup = nullptr;
            const char* why = "";
            expect(!gameFieldDecode("vehicle.no_such_field", &off, &getter, &lookup, &why) && *why,
                   "game fields: a name that isn't one is refused, with the reason");
            {
                // B38/B45: the camera call's byte rules on a made-up call: a patch goes in only over the bytes it expects, a restore too, and a
                // call whose four bytes straddle two aligned stores is refused
                auto* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
                bool ok = mem != nullptr;
                if (ok) {
                    uint8_t* call = mem + 0x40;  // the four bytes at +0x41 to +0x44: inside one aligned 8-byte store
                    const uint8_t code[5] = {0xE8, 0x11, 0x22, 0x33, 0x44};
                    memcpy(call, code, 5);
                    const bool first = camViewPatchRelForTest(call, 0x44332211, 0x00001000);
                    int32_t now = 0;
                    memcpy(&now, call + 1, 4);
                    const bool foreign = camViewPatchRelForTest(call, 0x44332211, 0x00002000);  // the bytes are not those any more
                    int32_t still = 0;
                    memcpy(&still, call + 1, 4);
                    const bool back = camViewPatchRelForTest(call, 0x00001000, 0x44332211);
                    int32_t restored = 0;
                    memcpy(&restored, call + 1, 4);
                    uint8_t* straddle = mem + 0x80 + 6;  // the four bytes at +7 to +10 of an aligned 8: two stores
                    memcpy(straddle, code, 5);
                    const bool split = camViewPatchRelForTest(straddle, 0x44332211, 0x00001000);
                    uint8_t* notCall = mem + 0xC0;
                    const uint8_t data[5] = {0x90, 0x11, 0x22, 0x33, 0x44};
                    memcpy(notCall, data, 5);
                    const bool nop = camViewPatchRelForTest(notCall, 0x44332211, 0x00001000);
                    ok = first && now == 0x00001000 && !foreign && still == 0x00001000 && back && restored == 0x44332211 && !split && !nop;
                    VirtualFree(mem, 0, MEM_RELEASE);
                }
                expect(ok, "camera view mode: the call's byte rules (a patch over the expected bytes, none over bytes that are not ours, a restore the same, no store across two, no change to a byte that is not a call)");
            }
            expect(gameFn("uilog.objective.set") == pattern(P_OBJECTIVE_SET).at && gameFn("uilog.objective.set") &&
                       !gameFn("uilog.no_such_fn") && !gameFn(nullptr),
                   "game functions by name: uilog.objective.set is the objective pattern, an unknown name is null");
        }
        // flow jump's GC check (kTlsHeap, kHeapCollections): the allocator's mov rcx, [r14+0x1470] and the collection's
        // two inc qword [rsi+0x3978].
        expect(heapAsWas(), "VM heap at TLS +0x1470 and its collection count at +0x3978 as in build 1.0.2.1");
        {
            uint32_t owner = 0, count = 0;
            const bool read = nativeLockOffsets(g_base + 0x4B40, &owner, &count);
            char what[128];
            snprintf(what, sizeof(what), "the natives' lock function says: owner id at game block +0x%X, count at +0x%X", owner, count);
            expect(read && owner == 0x1454 && count == 0x10, what);
        }
    }
    {
        const std::string bad = flowReaderSelfTest();
        expect(bad.empty(), ("flow's guarded reader keeps a region for the frame and still refuses what was freed, made PAGE_NOACCESS or "
                             "is a guard page" + (bad.empty() ? std::string() : ": " + bad)).c_str());
    }
    {
        const std::string bad = textCardSelfTest();
        expect(bad.empty(), ("a text card knows when the phone opens and closes, and whose layer its page covers" + (bad.empty() ? std::string() : ": " + bad)).c_str());
    }
    tickCallTests();
    exitTickTests();
    entityOwnerTickTests();
    {
        const std::string bad = phoneObjectsSelfTest();
        expect(bad.empty(), ("the phone's id sets are read with a cap, and bad ones are refused" + (bad.empty() ? std::string() : ": " + bad)).c_str());
    }
    {
        const std::string bad = callStateSelfTest();
        expect(bad.empty(), ("phoneCall follows made-up calls from start to end and refuses bad pointers" + (bad.empty() ? std::string() : ": " + bad)).c_str());
    }
    callOrderTests();
    importTests();
    animSceneTests();
    twoCopiesTests();  // last: it leaves ViceHook copies loaded
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
