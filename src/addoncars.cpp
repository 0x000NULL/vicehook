// The add-on cars: the cars the game has registered that aren't its own (B73). The game keeps one list of every car it
// knows, its catalogue. A mod's car is in it once the game has read the car's files, so nothing has to be told to ViceHook.
#define VICEHOOK_BUILDING
#include "addoncars.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>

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
std::string text(const uint8_t* at) {
    char s[64];
    for (size_t i = 0; i < sizeof(s); i++) {  // a byte at a time: the text may end right before a page that isn't there
        if (!rd(at + i, &s[i])) return "";
        if (!s[i]) return s;
        if (s[i] < 0x20 || s[i] > 0x7E) return "";
    }
    return "";
}

void logOnce(const char* why) {
    static std::atomic<const char*> last;
    if (last.exchange(why) != why) vhLog("add-on cars: %s", why);
}
}  // namespace

// Build 1.0.2.1: the catalogue has its count at +0x14 and its offsets at +0x18. An item is the items' base + its offset (0: an
// empty place), with the car's record at +0x10 and its key (name64) at +0x20. The record has a pointer to the name at +8.
std::vector<AddonCar> addonCars() {
    std::vector<AddonCar> cars;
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
        AddonCar car;
        if (!offset || !rd(item + 0x20, &car.key) || std::binary_search(std::begin(kStockCars), std::end(kStockCars), car.key)) continue;
        if (!rd(item + 0x10, &record) || !record || !rd(record + 8, &name) || !name) continue;
        car.name = text(name);
        // The key is the name's hash. Where it isn't, this is no car, or the game was changing it as it was read.
        if (!car.name.empty() && ttpf::name64(car.name) == car.key) cars.push_back(std::move(car));
    }
    std::sort(cars.begin(), cars.end(), [](const AddonCar& a, const AddonCar& b) { return a.name < b.name; });
    return cars;
}
