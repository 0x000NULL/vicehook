// The add-on cars: the cars the game has registered that aren't its own (B73). The game keeps one list of every car it
// knows, its catalogue. A mod's car is in it once the game has read the car's files, so nothing has to be told to ViceHook.
//
// The game has places for 350 cars and uses 327 itself. One car more and it stops on an int3, so a car that finds no place is
// left out (registerHook). The game takes every car out again when a session ends, and its search for the car has no end when
// the car isn't there, so a car that was left out must not get that far (unregisterHook). Both hooks are on, or neither.
#define VICEHOOK_BUILDING
#include "addoncars.h"

#include <windows.h>

#include <MinHook.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>
#include <mutex>
#include <set>

#include "../sdk/inc/main.h"
#include "core.h"
#include "stockcars.h"
#include "ttpf.h"

namespace {
bool rd(const void* at, void* out, size_t n) {
    __try {
        memcpy(out, at, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(const uint8_t* at, T* out) { return rd(static_cast<const void*>(at), out, sizeof(T)); }

// The name at AT, at most 63 plain letters; empty when it can't be read, has no end by then or has other bytes in it.
// ANY: up to 255 letters of any kind.
std::string text(const uint8_t* at, bool any = false) {
    std::string s;
    for (size_t i = 0; i < (any ? 256u : 64u); i++) {  // a byte at a time: the text may end right before a page that isn't there
        uint8_t c = 0;
        if (!rd(at + i, &c)) return "";
        if (!c) return s;
        if (!any && (c < 0x20 || c > 0x7E)) return "";
        s += static_cast<char>(c);
    }
    return "";
}

void logOnce(const char* why) {
    static std::atomic<const char*> last;
    if (last.exchange(why) != why) vhLog("add-on cars: %s", why);
}

using RegisterFn = void* (*)(uint8_t* record);
using UnregisterFn = uint64_t (*)(uint8_t* record);
RegisterFn g_register = nullptr;
UnregisterFn g_unregister = nullptr;
std::mutex g_leftLock;
std::set<std::string> g_left;  // the cars left out in this run, by name
std::atomic<bool> g_leftNew{false};
std::atomic<int> g_room{0};    // the places the game's own cars leave

std::string recordName(const uint8_t* record) {
    const uint8_t* name = nullptr;
    return record && rd(record + 8, &name) && name ? text(name, true) : "";
}
std::string shown(std::string name) {  // for the log
    for (char& c : name)
        if (c < 0x20 || c > 0x7E) c = '?';
    return name;
}

// True when the game's pool of car models is full and none of them is KEY's. Build 1.0.2.1: the pool has its places at +0, a
// place's size at +8, their number at +0xC and the first free one in the low half of +0x20 (0x1FFFE: none). A model's key is
// at +0x60. False too when any of it can't be read or makes no sense: the game then does what it always did.
bool noPlace(uint64_t key) {
    const uint8_t *pool = nullptr, *places = nullptr;
    uint32_t size = 0, count = 0, firstFree = 0;
    if (!rd(pattern(P_VEH_POOL).at, &pool) || !pool || !rd(pool + 0x20, &firstFree) || firstFree != 0x1FFFE) return false;
    if (!rd(pool, &places) || !places || !rd(pool + 8, &size) || !rd(pool + 0xC, &count)) return false;
    if (size < 0x68 || size > 0x10000 || !count || count > 0x10000) return false;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t have = 0;
        if (!rd(places + static_cast<uint64_t>(i) * size + 0x60, &have) || have == key) return false;  // the game loads this one again in its own place
    }
    g_room = std::max(0, static_cast<int>(count) - static_cast<int>(std::size(kStockCars)));
    return true;
}

// The game puts a car in: RECORD is the car as its file has it. A null answer makes the game go on with the next car.
void* registerHook(uint8_t* record) {
    const std::string name = recordName(record);
    if (name.empty() || !noPlace(ttpf::name64(name))) return g_register(record);
    std::lock_guard<std::mutex> l(g_leftLock);
    if (g_left.insert(name).second) {
        vhLog("add-on cars: %s left out, the game has no place left for another car", shown(name).c_str());
        g_leftNew = true;
    }
    return nullptr;
}

// Whether the game would find KEY in its catalogue, as an item with a record. True too when that can't be told.
bool inCatalogue(uint64_t key) {
    const uint8_t *catalogue = nullptr, *items = nullptr, *offsets = nullptr;
    uint32_t count = 0;
    if (!rd(pattern(P_VEH_CATALOG).at, &catalogue) || !rd(pattern(P_VEH_ITEMS).at, &items) || !catalogue || !items) return true;
    if (!rd(catalogue + 0x14, &count) || !rd(catalogue + 0x18, &offsets) || count > 4096) return true;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t offset = 0;
        uint64_t have = 0;
        uint8_t hasRecord = 0;
        if (!rd(offsets + i * 4ull, &offset)) return true;
        if (!offset) continue;
        if (!rd(items + offset + 0x20, &have) || !rd(items + offset + 0x19, &hasRecord)) return true;
        if (have == key) return hasRecord != 0;
    }
    return false;
}

// The game takes a car out, looked up by its name's key. When standDown() takes the hooks off, a session with cars left out
// can still stop the game when it ends.
uint64_t unregisterHook(uint8_t* record) {
    const std::string name = recordName(record);
    if (name.empty() || inCatalogue(ttpf::name64(name))) return g_unregister(record);
    vhLog("add-on cars: %s is not in the game's car list, nothing to take out", shown(name).c_str());
    return 0;
}
}  // namespace

bool addonCarsStart() {
    std::string why = patternNeed({P_VEH_REGISTER, P_VEH_UNREGISTER, P_VEH_POOL, P_VEH_CATALOG, P_VEH_ITEMS});
    uint8_t *in = pattern(P_VEH_REGISTER).at, *out = pattern(P_VEH_UNREGISTER).at, mov[3] = {};
    if (!why.empty()) {
        why = "not found: " + why;
    } else if (!rd(in + 0x86, &mov) || mov[0] != 0x48 || mov[1] != 0x8B || mov[2] != 0x0D) {  // mov rcx, [pool]
        why = "the car pool is not read where build 1.0.2.1 reads it";
    } else {
        MH_STATUS s = MH_CreateHook(in, reinterpret_cast<void*>(registerHook), reinterpret_cast<void**>(&g_register));
        const bool made = s == MH_OK;
        if (made) s = MH_CreateHook(out, reinterpret_cast<void*>(unregisterHook), reinterpret_cast<void**>(&g_unregister));
        const bool both = made && s == MH_OK;
        if (both) s = MH_EnableHook(out);  // this one first: it does no harm alone
        if (both && s == MH_OK) s = MH_EnableHook(in);
        if (s != MH_OK) {
            why = MH_StatusToString(s);
            if (made) MH_RemoveHook(in);  // takes the hook off first when it is on
            if (both) MH_RemoveHook(out);
        }
    }
    vhLog(why.empty() ? "add-on cars: a car the game has no place for is left out" : "add-on cars: too many of them still stop the game: %s", why.c_str());
    return why.empty();
}

void addonCarsTick() {
    if (!g_leftNew.exchange(false)) return;
    std::lock_guard<std::mutex> l(g_leftLock);
    char msg[128];
    snprintf(msg, sizeof(msg), "%zu add-on car%s left out. The game has room for %d.", g_left.size(), g_left.size() == 1 ? " was" : "s were", g_room.load());
    vhLog("add-on cars: %s", msg);
    showNotification(msg);
}

// Build 1.0.2.1: the catalogue has its count at +0x14 and its offsets at +0x18. An item is the items' base + its offset (0: an
// empty place), with the car's record at +0x10 and its key (name64) at +0x20. The record has a pointer to the name at +8.
std::vector<AddonModel> addonCars() {
    std::vector<AddonModel> cars;
    if (!patternNeed({P_VEH_CATALOG, P_VEH_ITEMS}).empty()) return logOnce("off, the game's car list was not found on this build"), cars;
    const uint8_t *catalogue = nullptr, *items = nullptr, *offsets = nullptr;
    uint32_t count = 0;
    if (!rd(pattern(P_VEH_CATALOG).at, &catalogue) || !rd(pattern(P_VEH_ITEMS).at, &items) || !catalogue || !items)
        return cars;  // not made yet: the game is still starting
    if (!rd(catalogue + 0x14, &count) || !rd(catalogue + 0x18, &offsets)) return logOnce("the game's car list can't be read"), cars;
    if (count > 4096) return logOnce("the game's car list has an impossible length, not read"), cars;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t offset = 0;
        if (!rd(offsets + i * 4ull, &offset)) return logOnce("the game's car list can't be read"), cars;
        const uint8_t *item = items + offset, *record = nullptr, *name = nullptr;
        AddonModel car;
        if (!offset || !rd(item + 0x20, &car.key) || std::binary_search(std::begin(kStockCars), std::end(kStockCars), car.key)) continue;
        if (!rd(item + 0x10, &record) || !record || !rd(record + 8, &name) || !name) continue;
        car.name = text(name);
        // The key is the name's hash. Where it isn't, this is no car, or the game was changing it as it was read.
        if (!car.name.empty() && ttpf::name64(car.name) == car.key) cars.push_back(std::move(car));
    }
    std::sort(cars.begin(), cars.end(), [](const AddonModel& a, const AddonModel& b) { return a.name < b.name; });
    return cars;
}
