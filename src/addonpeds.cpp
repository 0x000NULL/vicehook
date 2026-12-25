// The add-on peds: the peds the game has registered that aren't its own (B73). The game keeps every ped model it knows in one
// pool. A mod's ped is in it once the game has read the mod's ped list and found the ped's skeleton.
//
// The pool has 3500 places and the game uses 2714 itself. One ped more than it holds and the game stops on an int3. So before
// the game takes the peds of a list, registerHook counts the places. A mod's list that doesn't fit is left out whole, and so is
// one that comes when the pool can't be read. A list that brings in peds of the game's own always goes through: a game without its
// peds is no better off. The hook is on in every game: nothing says before the game reads a list whether a mod brings one.
//
// The game keeps no names of its peds, only their hashes. A name comes from the loose files vicerpf's mod loader added
// (streamFiles): each ped has a file of its own name. A ped with no such file has no name here, only its key.
#define VICEHOOK_BUILDING
#include "addonpeds.h"

#include <windows.h>

#include <MinHook.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>

#include "../sdk/inc/main.h"
#include "addonnames.h"
#include "core.h"
#include "saferead.h"
#include "stockpeds.h"
#include "ttpf.h"

namespace {
constexpr int kReserve = 50;  // places kept free for the game when a mod's list comes in

bool stock(uint64_t key) { return std::binary_search(std::begin(kStockPeds), std::end(kStockPeds), key); }

void logOnce(const char* why) {
    static std::atomic<const char*> last;
    if (last.exchange(why) != why) vhLog("add-on peds: %s", why);
}

// The pool of ped models, build 1.0.2.1. STATE has a number for each place, and the place is used when all of MASK's bits are
// set in it. The memory of a place that isn't used may not be there.
struct Pool {
    const uint8_t* items;
    uint32_t size, places, used, pad;
    uint64_t pages, firstFree;
    const uint8_t* state;
    uint32_t mask;
};
constexpr uint32_t kItem = 0x2A0;

// Reads the pool's head and each place's state. NULL_POOL: it isn't made yet.
bool readPool(Pool* p, std::vector<uint32_t>* state, bool* nullPool) {
    const uint8_t* at = nullptr;
    *nullPool = false;
    if (!rd(pattern(P_PED_MODEL_POOL).at, &at)) return false;
    if (!at) return *nullPool = true, false;
    if (!rd(at, p) || p->size != kItem || !p->places || p->places > 0x10000 || p->used > p->places || p->mask != 0x1FFFF) return false;
    state->resize(p->places);
    return rd(p->state, state->data(), state->size() * 4);
}
bool isUsed(const Pool& p, uint32_t state) { return !(~state & p.mask); }

// Every ped in the pool now, by its key. A place has the model's key (name64) at +0x60 and again at +0x220, and its type in the
// low 3 bits of +0x99, 6 for a ped. A place counts as used a moment before it is filled, so one whose two keys differ is not in
// yet.
std::set<uint64_t> pedsIn(const Pool& pool, const std::vector<uint32_t>& state) {
    std::set<uint64_t> keys;
    for (uint32_t i = 0; i < pool.places; i++) {
        const uint8_t* item = pool.items + i * static_cast<size_t>(kItem);
        uint64_t key = 0, again = 0;
        uint8_t type = 0;
        if (isUsed(pool, state[i]) && rd(item + 0x60, &key) && key && rd(item + 0x99, &type) && (type & 7) == 6 && rd(item + 0x220, &again) && again == key)
            keys.insert(key);
    }
    return keys;
}

// The names of KEYS that are known, by key. A mod's vicerpf-mod.json may give them. With LOOK it goes through the loader's
// files for a key without a name: at once for a new one, else after 5 seconds, then 10, and so on up to 80. No lock is held
// meanwhile, as the loader may have its own.
std::unordered_map<uint64_t, std::string> namesOf(const std::set<uint64_t>& keys, bool look) {
    static std::mutex lock;
    static std::unordered_map<uint64_t, std::string> known;
    static std::set<uint64_t> asked;  // looked for the last time
    static ULONGLONG at = 0, wait = 5000;
    std::set<uint64_t> missing;
    const auto pack = packModels("peds");
    {
        std::lock_guard<std::mutex> l(lock);
        for (uint64_t key : keys) {
            if (known.count(key)) continue;
            if (const auto it = pack->find(key); it != pack->end()) known.emplace(key, it->second.name);
            else missing.insert(key);
        }
        const bool fresh = std::any_of(missing.begin(), missing.end(), [](uint64_t key) { return !asked.count(key); });
        if (!look || missing.empty() || (!fresh && GetTickCount64() - at < wait)) return known;
        wait = fresh ? 5000 : std::min<ULONGLONG>(wait * 2, 80000);
        at = GetTickCount64();
        asked.insert(missing.begin(), missing.end());
    }
    std::unordered_map<uint64_t, std::string> found;
    const int n = streamFiles(0, nullptr, 0);
    std::vector<VhStreamFile> files(n > 0 ? n : 0);
    const int got = n > 0 ? std::min(streamFiles(0, files.data(), n), n) : 0;
    for (int i = 0; i < got; i++) {
        const std::string name = files[i].name;
        if (name.empty() || std::any_of(name.begin(), name.end(), [](char c) { return c < 0x20 || c > 0x7E; })) continue;
        const uint64_t key = ttpf::name64(name);
        if (!missing.count(key)) continue;
        std::string low = name;  // as mods.json's names, so a hotkey's row keeps its name whichever of the two gave it
        std::transform(low.begin(), low.end(), low.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; });
        found.emplace(key, low);
    }
    std::lock_guard<std::mutex> l(lock);
    known.insert(found.begin(), found.end());
    return known;
}

// The first 8 of KEYS for the log, by name where it is known.
std::string someOf(const std::set<uint64_t>& keys, bool look) {
    std::string some;
    const auto names = namesOf(keys, look);
    int shown = 0;
    for (uint64_t key : keys) {
        if (shown++ == 8) return some + " and more";
        char hex[24];
        snprintf(hex, sizeof(hex), "0x%016llX", static_cast<unsigned long long>(key));
        const auto it = names.find(key);
        some += (some.empty() ? "" : ", ") + (it == names.end() ? hex : it->second);
    }
    return some;
}

// What the game's function gets: the peds as the list's file has them. The game frees them by CAPACITY.
struct PedList {
    const uint8_t* records;
    uint16_t count, capacity;
};
constexpr uint32_t kRecord = 0x180;  // the size of one, its key is at +0

using RegisterFn = void* (*)(const PedList* list, void* b, void* c, void* d);
RegisterFn g_register = nullptr;
std::mutex g_lock;                    // for the four below, held only to count
std::map<uint64_t, int> g_coming;     // the mods' peds in the lists the game is taking right now, and in how many lists each is
std::set<std::string> g_told;         // what was said in this run: which of the lines, and the sum of the list's keys
std::vector<std::string> g_say;       // for the screen
std::set<uint64_t> g_leftOut;         // the peds of the packs left out, until the next frame logs their names

// Whether the game may take LIST. The mod's new peds of a list it may take are in *ADDED and in g_coming.
bool roomFor(const PedList& list, std::set<uint64_t>* added) {
    std::set<uint64_t> all;
    uint64_t sum = 0;  // names the pack
    for (uint32_t i = 0; i < list.count; i++) {
        uint64_t key = 0;
        if (!rd(list.records + i * static_cast<size_t>(kRecord), &key)) return logOnce("a ped list can't be read, it is not checked"), true;
        if (all.insert(key).second) sum += key;
    }
    const bool stockIn = std::any_of(all.begin(), all.end(), stock);
    char line[500] = "", say[192] = "";
    bool ok = true;
    {
        std::lock_guard<std::mutex> l(g_lock);
        Pool pool{};
        std::vector<uint32_t> state;
        bool nullPool = false;
        const char* which = "";
        if (!readPool(&pool, &state, &nullPool)) {
            for (uint64_t key : all)
                if (!stock(key)) added->insert(key);
            if (stockIn) {
                which = "own, not read";
                snprintf(line, sizeof(line), "the game's ped models can't be read, so a list with its own peds is not checked. Peds in it: %zu", all.size());
            } else {
                which = "not read", ok = false;
                snprintf(say, sizeof(say), "An add-on ped pack was left out. ViceHook can't tell how much room the game has.");
                snprintf(line, sizeof(line), "a ped pack was left out whole, as the game's ped models can't be read and it may not fit. Peds in it: %zu", all.size());
            }
        } else {
            const std::set<uint64_t> in = pedsIn(pool, state);
            bool own = false;  // it brings in peds of the game's own
            for (uint64_t key : all)
                if (!in.count(key)) stock(key) ? void(own = true) : void(added->insert(key));
            // The places that are free, less those kept, those for the game's own peds that aren't in yet, and those for the other
            // lists the game is taking now.
            const int used = std::max(static_cast<int>(pool.used), static_cast<int>(std::count_if(state.begin(), state.end(), [&](uint32_t s) { return isUsed(pool, s); })));
            int coming = 0;
            for (uint64_t key : kStockPeds) coming += !in.count(key);
            for (const auto& [key, lists] : g_coming) coming += !in.count(key) && !added->count(key);
            const int room = std::max(static_cast<int>(pool.places) - used - coming - kReserve, 0), need = static_cast<int>(added->size());
            char room2[160];
            snprintf(room2, sizeof(room2), "The game has room for %d (%u places, %d used, %d for other peds still to come, %d kept free)", room, pool.places, used,
                     coming, kReserve);
            if (added->empty()) {
                if (!own) return true;  // all are in already
                which = "own";
                snprintf(line, sizeof(line), "the game takes its own peds. Peds in the list: %zu", all.size());
            } else if (need <= room) {
                which = "fits";
                snprintf(line, sizeof(line), "the game takes a ped pack. New peds in it: %d. %s", need, room2);
            } else if (own) {
                which = "too many";
                snprintf(say, sizeof(say), "WARNING: a mod's ped list has more add-on peds than the game has room for. The game may stop.");
                snprintf(line, sizeof(line), "WARNING: a ped list with the game's own peds has too many add-on peds, %d. %s. It goes through, as the game "
                         "needs its own peds, but the game may stop now. Use fewer add-on peds", need, room2);
            } else {
                which = "no room", ok = false;
                snprintf(say, sizeof(say), "An add-on ped pack was left out. It has %d new ped%s and the game has room for %d.", need, need == 1 ? "" : "s", room);
                snprintf(line, sizeof(line), "a ped pack was left out whole. New peds in it: %d. %s", need, room2);
            }
        }
        if (ok)
            for (uint64_t key : *added) g_coming[key]++;
        if (!g_told.insert(which + std::to_string(sum)).second) return ok;  // said before in this run
        if (say[0]) g_say.push_back(say);
        if (!ok) g_leftOut.insert(added->begin(), added->end());
    }
    if (added->empty()) vhLog("add-on peds: %s", line);
    else vhLog("add-on peds: %s. The new ones: %s", line, someOf(*added, false).c_str());
    return ok;
}

// The game takes the peds of a list. With a count of 0 it goes straight to its end, so a pack that is left out changes nothing.
void* registerHook(const PedList* list, void* b, void* c, void* d) {
    PedList copy{};
    std::set<uint64_t> added;
    if (!rd(list, &copy, 12) || !copy.count) return g_register(list, b, c, d);
    if (!roomFor(copy, &added)) {
        copy.count = 0;
        void* result = g_register(&copy, b, c, d);
        return result == &copy ? const_cast<PedList*>(list) : result;
    }
    void* result = g_register(list, b, c, d);
    std::lock_guard<std::mutex> l(g_lock);
    for (uint64_t key : added) {
        const auto it = g_coming.find(key);
        if (it != g_coming.end() && !--it->second) g_coming.erase(it);
    }
    return result;
}
}  // namespace

bool addonPedsStart() {
    std::string why = patternNeed({P_PED_REGISTER, P_PED_MODEL_POOL}), before = "none";
    // Where the function takes a ped's key: lea rbx, [rdi*3]; shl rbx, 7; mov r14, [rax+rbx]. So a record is 0x180 bytes, key first.
    // With another layout the game's own peds would look like a mod's and be left out.
    uint8_t* at = pattern(P_PED_REGISTER).at;
    uint8_t step[4] = {}, key[8] = {};
    if (why.empty() && (!rd(at + 0x4D, &step) || memcmp(step, "\x48\x8D\x1C\x7F", 4) || !rd(at + 0x59, &key) || memcmp(key, "\x48\xC1\xE3\x07\x4C\x8B\x34\x18", 8)))
        why = "a ped list is not read as build 1.0.2.1 reads it";
    if (why.empty()) {
        Pool pool{};  // a hook that comes after the game read its peds guards nothing, so the log says what was there
        std::vector<uint32_t> state;
        bool nullPool = false;
        if (readPool(&pool, &state, &nullPool)) before = pool.used ? std::to_string(pool.used) : "none";
        else if (!nullPool) before = "not known";
        MH_STATUS s = MH_CreateHook(at, reinterpret_cast<void*>(registerHook), reinterpret_cast<void**>(&g_register));
        const bool made = s == MH_OK;
        if (made) s = MH_EnableHook(at);
        if (s != MH_OK) {
            why = MH_StatusToString(s);
            if (made) MH_RemoveHook(at);
        }
    }
    if (why.empty()) vhLog("add-on peds: a pack the game has no room for is left out. Peds the game had before: %s", before.c_str());
    else vhLog("add-on peds: %s. No hook made, too many add-on peds still stop the game", why.c_str());
    return why.empty();
}

void addonPedsTick() {
    std::vector<std::string> say;
    std::set<uint64_t> left;
    {
        std::lock_guard<std::mutex> l(g_lock);
        say.swap(g_say), left.swap(g_leftOut);
    }
    for (const std::string& one : say) showNotification(one.c_str());
    if (left.empty()) return;
    const auto names = namesOf(left, true);
    if (std::any_of(left.begin(), left.end(), [&](uint64_t key) { return names.count(key); }))
        vhLog("add-on peds: left out: %s", someOf(left, false).c_str());
}

std::vector<AddonModel> addonPeds() {
    std::vector<AddonModel> peds;
    if (!patternNeed({P_PED_MODEL_POOL, P_PED_REGISTER}).empty()) return peds;  // addonPedsStart logged why
    Pool pool{};
    std::vector<uint32_t> state;
    bool nullPool = false;
    if (!readPool(&pool, &state, &nullPool)) return nullPool ? void() : logOnce("the game's ped models can't be read"), peds;
    std::set<uint64_t> keys;
    for (uint64_t key : pedsIn(pool, state))
        if (!stock(key)) keys.insert(key);
    if (keys.empty()) return peds;
    const auto names = namesOf(keys, true);
    for (uint64_t key : keys) {
        const auto it = names.find(key);
        peds.push_back({key, it == names.end() ? "" : it->second});
    }
    std::sort(peds.begin(), peds.end(), [](const AddonModel& a, const AddonModel& b) {
        return a.name.empty() != b.name.empty() ? b.name.empty() : a.name != b.name ? a.name < b.name : a.key < b.key;
    });
    return peds;
}
