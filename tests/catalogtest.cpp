// catalogtest FAKEVICERPF.EXE: catalogGet (src/catalog.cpp) against a stand-in vicerpf.exe that writes the eight
// catalogue files (tests/fakevicerpf.cpp), in a folder of its own under %TEMP%: an unknown kind refused, 0 while the
// files are made, then each kind's JSON; names from the game's text where it has one (a stand-in textLabelGet that
// answers in German), vicerpf's name where it hasn't, none for parts; quotes kept as JSON; the cached files read on the
// next start with no vicerpf run; made again when the weapons in them are empty (vicerpf 0.9.5 to 0.9.7 wrote none);
// and a vicerpf that fails gives -1 with its reason. thumbGet (src/thumbs.cpp) against
// the stand-in's `catalog glb` (a red box): refusals, -2 then a texture of the box (the first one made is texture 0), the picture cached and read again with
// vicerpf failing, and vicerpf's own error line for a key it doesn't have. The add-on cars (src/addoncars.cpp) are read from
// a made-up car list: the game's own cars, empty places and broken items left out. Its two hooks go on made-up functions: with
// the pool full a new car is left out and a known one goes through, a car that isn't in the list isn't taken out, and both
// hooks are on or neither. The add-on peds (src/addonpeds.cpp) are read from a made-up pool of 3500 places, with names from
// made-up loose files. A ped pack that doesn't fit is left out whole, and the game's own list never is.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "../src/addoncars.h"
#include "../src/addonpeds.h"
#include "../src/core.h"
#include "../src/stockcars.h"
#include "../src/stockpeds.h"
#include "../src/addonnames.h"
#include "../src/ttpf.h"

#include <windows.h>
#include <MinHook.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

static std::wstring g_dir;
const std::wstring& vhDir() { return g_dir; }
static std::string g_logged;
// While on: at each log line and each look at the loader's files, another thread must get through addonPedsTick, or a lock is held.
static bool g_lockWatch = false;
static int g_lockSeen = 0, g_lockTries = 0;
static void lockProbe() {
    if (!g_lockWatch) return;
    g_lockWatch = false, g_lockTries++;
    auto done = std::make_shared<std::atomic<bool>>(false);
    std::thread([done] { addonPedsTick(), *done = true; }).detach();
    for (int i = 0; i < 200 && !*done; i++) Sleep(10);
    g_lockSeen += !*done, g_lockWatch = true;
}
std::wstring modFile(const std::wstring& relative) { return vhDir() + L"\\" + relative; }
void vhLog(const char* fmt, ...) {
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    g_logged += std::string(line) + "\n";
    printf("%s\n", line);
    lockProbe();
}
void copyUtf8(char* out, int cap, const char* s) {
    if (!out || cap <= 0) return;
    snprintf(out, cap, "%s", s);
}
VH_API uint32_t getGameVersion() { return 1794606036u; }
// the game's text, as a German game would give it: Kozlov Hind and the '72 Deviant have text, the second weapon none
VH_API int textLabelGet(uint32_t label, char* out, int cap) {
    const char* t = label == 0x01B42DD9u ? "Kozlov Hind (Gewehr)" : label == 0x4135760Fu ? "'72 Deviant" : label == 0x17B2EB72u ? "a part's text" : "";
    snprintf(out, cap, "%s", t);
    return static_cast<int>(strlen(t));
}

// the game's car list, made up: the two globals, the list, its offsets and its items (as src/addoncars.cpp says)
static struct {
    uint8_t *list = nullptr, *items = nullptr;  // what the game's two globals hold
    uint8_t head[0x20] = {}, item[8 * 0x50] = {}, record[8][0x10] = {};
    uint32_t offsets[8] = {};
    bool missing = false;  // the pattern didn't match
} g_cars;
// the game's car pool and its two functions, made up: 4 places, and code that jumps to a function here
static struct {
    uint8_t *pool = nullptr, *in = nullptr, *out = nullptr;
    uint8_t head[0x30] = {}, place[4 * 0x70] = {};
    int ins = 0, outs = 0;
} g_pool;
// the game's ped pool, made up, with the game's look-up and the function that takes a list; the loader's loose files
constexpr uint32_t kPedPlaces = 3500, kPedItem = 0x2A0;
static struct {
    uint8_t *pool = nullptr, *in = nullptr;
    uint8_t head[0x38] = {};
    std::vector<uint8_t> item;
    std::vector<uint32_t> state;
    int calls = 0, got = -1;  // the game's function: how often, and the last count it saw
    std::function<void()> during;  // runs once inside the game's function
    bool listBack = false;         // the game's function gives back the list it got
    std::vector<std::string> files;
    int asked = 0;
    EnginePattern missing = P_COUNT;  // the pattern whose bytes aren't in this game
} g_peds;
VH_API int streamFiles(uint32_t, VhStreamFile* out, int cap) {
    g_peds.asked++;
    lockProbe();
    for (int i = 0; out && i < cap && i < static_cast<int>(g_peds.files.size()); i++) snprintf(out[i].name, sizeof(out[i].name), "%s", g_peds.files[i].c_str());
    return g_peds.files.empty() ? -1 : static_cast<int>(g_peds.files.size());
}
static std::string g_said;
static int g_saidCount = 0;
VH_API void showNotification(const char* s) { g_said = s, g_saidCount++; }
const PatternResult& pattern(EnginePattern p) {
    static PatternResult r;
    if (p == P_VEH_REGISTER) return r = {"", g_pool.in, 1};
    if (p == P_VEH_UNREGISTER) return r = {"", g_pool.out, 1};
    if (p == P_PED_REGISTER) return r = {"", g_peds.in, 1};
    if (p == P_PED_MODEL_POOL) return r = {"", reinterpret_cast<uint8_t*>(&g_peds.pool), 1};
    if (p == P_VEH_POOL) return r = {"", reinterpret_cast<uint8_t*>(&g_pool.pool), 1};
    return r = {"", reinterpret_cast<uint8_t*>(p == P_VEH_CATALOG ? &g_cars.list : &g_cars.items), 1};
}
std::string patternNeed(std::initializer_list<EnginePattern> need) {
    return g_cars.missing || std::count(need.begin(), need.end(), g_peds.missing) ? "off" : "";
}
static void carCount(uint32_t n) { memcpy(g_cars.head + 0x14, &n, 4); }
// place AT (1 to 7; place 0's offset would be 0, an empty one) of the list is a car with this name, and KEY or the name's own
static void carPut(uint32_t at, const char* name, uint64_t key = 0) {
    uint8_t *item = g_cars.item + at * 0x50, *record = g_cars.record[at];
    if (!key) key = ttpf::name64(name);
    memcpy(item + 0x10, &record, 8), memcpy(item + 0x20, &key, 8), memcpy(record + 8, &name, 8);
    g_cars.offsets[at] = at * 0x50;
}
static std::string carNames() {
    std::string s;
    for (auto& c : addonCars()) s += c.name + (c.key == ttpf::name64(c.name) ? " " : "? ");
    return s;
}

int catalogPartFits(uint64_t model, uint32_t part);
bool catalogPartValue(uint32_t part, uint32_t field, float* out);

// a stand-in for the overlay's texture store: the last picture handed over
static int g_textures = 0, g_tw = 0, g_th = 0;
static std::vector<uint32_t> g_px;
VH_API int createTextureFromPixels(const uint32_t* bgra, int width, int height) {
    g_tw = width, g_th = height, g_px.assign(bgra, bgra + static_cast<size_t>(width) * height);
    return g_textures++;  // from 0, as the overlay's are: try 1 in game showed 0 is a texture
}

static int g_fail = 0;
#define CHECK(c)                                                            \
    do {                                                                    \
        if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } \
    } while (0)

static void* carIn(uint8_t* record) { return g_pool.ins++, record; }
static uint64_t carOut(uint8_t*) { return g_pool.outs++, 7; }
// The hooks, on the car list as main left it: "deviant" at place 1 and "vrcar1" at place 3.
static void hookTests() {
    auto code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    CHECK(code && MH_Initialize() == MH_OK);
    auto jump = [](uint8_t* at, void* to) { memcpy(at, "\x48\xB8", 2), memcpy(at + 2, &to, 8), memcpy(at + 10, "\xFF\xE0", 2); };  // mov rax, to; jmp rax
    memset(code, 0xCC, 4096);
    jump(code, reinterpret_cast<void*>(carIn)), jump(code + 0x200, reinterpret_cast<void*>(carOut));
    memcpy(code + 0x86, "\x48\x8B\x0D", 3);
    g_pool.in = code, g_pool.out = code + 0x200;
    auto in = [](uint8_t* record) { return reinterpret_cast<void* (*)(uint8_t*)>(g_pool.in)(record); };
    auto out = [](uint8_t* record) { return reinterpret_cast<uint64_t (*)(uint8_t*)>(g_pool.out)(record); };
    uint8_t *places = g_pool.place, *pool = g_pool.head;
    const uint32_t size = 0x70, count = 4;
    uint32_t firstFree = 0x1FFFE;
    memcpy(pool, &places, 8), memcpy(pool + 8, &size, 4), memcpy(pool + 0xC, &count, 4), memcpy(pool + 0x20, &firstFree, 4);
    const char* have[] = {"deviant", "banshee", "vrcar1", "zcar"};
    for (int i = 0; i < 4; i++) {
        const uint64_t key = ttpf::name64(have[i]);
        memcpy(places + i * size + 0x60, &key, 8);
    }
    g_pool.pool = pool;
    uint8_t fresh[0x10] = {}, known[0x10] = {}, bad[0x10] = {};
    const char *freshName = "newcar", *knownName = "VRCAR1";
    memcpy(fresh + 8, &freshName, 8), memcpy(known + 8, &knownName, 8);

    // neither hook: a pattern missing, another instruction where the pool is read, a second function that can't be hooked
    auto neither = [&] { return !addonCarsStart() && code[0] == 0x48 && code[0x200] == 0x48; };
    g_cars.missing = true;
    CHECK(neither());
    g_cars.missing = false, code[0x88] = 0x15;
    CHECK(neither());
    code[0x88] = 0x0D, g_pool.out = g_cars.item;
    CHECK(neither());
    g_pool.out = code + 0x200;
    CHECK(in(fresh) == fresh && g_pool.ins == 1);

    CHECK(addonCarsStart() && code[0] == 0xE9 && code[0x200] == 0xE9);
    CHECK(in(fresh) == nullptr && g_pool.ins == 1);  // no place
    CHECK(in(known) == known && g_pool.ins == 2);    // a known car is loaded again in its own place
    CHECK(in(bad) == bad && g_pool.ins == 3);        // no name: the game's own way
    addonCarsTick();
    CHECK(g_said == "1 add-on car was left out. The game has room for 0.");
    g_said.clear();
    CHECK(in(fresh) == nullptr);  // the next session: the same car isn't said again
    addonCarsTick();
    CHECK(g_said.empty());
    const char* other = "new\ncar2";
    memcpy(bad + 8, &other, 8);
    CHECK(in(bad) == nullptr);
    addonCarsTick();
    CHECK(g_said.rfind("2 add-on cars were left out.", 0) == 0);
    firstFree = 3, memcpy(pool + 0x20, &firstFree, 4);
    CHECK(in(fresh) == fresh && g_pool.ins == 4);  // a free place
    firstFree = 0x1FFFE, memcpy(pool + 0x20, &firstFree, 4);
    const uint32_t none = 0;
    memcpy(pool + 8, &none, 4);
    CHECK(in(fresh) == fresh && g_pool.ins == 5);  // a pool that makes no sense
    g_pool.pool = nullptr;
    CHECK(in(fresh) == fresh && g_pool.ins == 6);

    uint8_t* flag = g_cars.item + 3 * 0x50 + 0x19;
    *flag = 1;
    CHECK(out(fresh) == 7 && g_pool.outs == 1);  // main left an item that can't be read at place 6: no telling
    g_cars.offsets[6] = 0, g_pool.outs = 0;
    CHECK(out(known) == 7 && g_pool.outs == 1);
    CHECK(out(fresh) == 0 && g_pool.outs == 1);  // never got in
    *flag = 0;
    CHECK(out(known) == 0 && g_pool.outs == 1);  // in the list with no record: the game would read address 0x10
    *flag = 1;
    g_cars.list = nullptr;
    CHECK(out(fresh) == 7 && g_pool.outs == 2);  // no telling: the game's own way
    g_cars.list = g_cars.head;
    MH_DisableHook(MH_ALL_HOOKS), MH_Uninitialize();
}

static std::string get(const char* kind);
// place AT of the ped pool holds a ped with this key
static void pedPut(uint32_t at, uint64_t key, uint8_t type = 6) {
    uint8_t* item = g_peds.item.data() + at * kPedItem;
    memcpy(item + 0x60, &key, 8), memcpy(item + 0x220, &key, 8), item[0x99] = type | 0x40;
    g_peds.state[at] = 0x1FFFF;
}
static void pedUsed() {
    const uint32_t n = static_cast<uint32_t>(std::count(g_peds.state.begin(), g_peds.state.end(), 0x1FFFFu));
    memcpy(g_peds.head + 0x10, &n, 4);
}
static std::string pedNames() {
    std::string s;
    for (auto& p : addonPeds()) s += (p.name.empty() ? "-" : p.name) + (p.name.empty() || p.key == ttpf::name64(p.name) ? " " : "? ");
    return s;
}
struct TestPedList { const uint8_t* records; uint16_t count, capacity; };
static void* pedIn(const TestPedList* list) {
    g_peds.calls++, g_peds.got = list->count;
    if (list->count) CHECK(list->capacity == 0x1234);
    if (auto during = std::exchange(g_peds.during, nullptr)) during(), g_peds.got = list->count;
    if (g_peds.listBack) return const_cast<TestPedList*>(list);
    return const_cast<uint8_t*>(list->records);
}
static void pedTests() {
    CHECK(std::size(kStockPeds) == 2714 && std::is_sorted(std::begin(kStockPeds), std::end(kStockPeds)));
    CHECK(std::adjacent_find(std::begin(kStockPeds), std::end(kStockPeds)) == std::end(kStockPeds));
    CHECK(get("addon-ped") == "[]");  // the pool isn't made yet
    g_peds.item.assign(static_cast<size_t>(kPedPlaces) * kPedItem, 0), g_peds.state.assign(kPedPlaces, 5);
    const uint8_t* items = g_peds.item.data();
    const uint32_t *state = g_peds.state.data(), size = kPedItem, places = kPedPlaces, mask = 0x1FFFF;
    uint8_t* head = g_peds.head;
    memcpy(head, &items, 8), memcpy(head + 8, &size, 4), memcpy(head + 0xC, &places, 4), memcpy(head + 0x28, &state, 8), memcpy(head + 0x30, &mask, 4);
    g_peds.pool = head;
    CHECK(get("addon-ped") == "[]");
    // The list: the game's own peds, other models, half filled and free places are left out.
    for (uint32_t i = 0; i < 2714; i++) pedPut(i, kStockPeds[i]);
    const uint64_t mine = ttpf::name64("my_ped"), other = ttpf::name64("other_ped");
    pedPut(3000, mine), pedPut(3001, ttpf::name64("a_car"), 5), pedPut(3002, 0), pedPut(3003, other), pedPut(3004, ttpf::name64("half"));
    memset(g_peds.item.data() + 3004 * kPedItem + 0x220, 0, 8);
    pedPut(3499, ttpf::name64("gone")), g_peds.state[3499] = 0x1FFFE;
    pedUsed();
    CHECK(pedNames() == "- - ");  // no loader, so no names
    char key[17];
    snprintf(key, 17, "%016llx", std::min(mine, other));
    CHECK(get("addon-ped").rfind("[{\"kind\":\"ped\",\"key\":\"" + std::string(key) + "\",\"id\":\"\",\"label\":\"\",\"name\":\"\",\"addon\":true},", 0) == 0);
    g_peds.files = {"some_prop", "my_ped", "gone"};
    const int asked = g_peds.asked;
    CHECK(pedNames() == "- - " && g_peds.asked == asked);  // the files are read again after 5 seconds, or for a new ped
    pedPut(3005, ttpf::name64("zped"));
    CHECK(pedNames() == "my_ped - - ");  // those with a name first
    g_peds.files.push_back("other_ped"), g_peds.files.push_back("ZPed"), g_peds.files.push_back("half");  // listed in lower case
    pedPut(3004, ttpf::name64("half"));
    CHECK(pedNames() == "half my_ped other_ped zped ");
    pedPut(3006, mine);
    CHECK(pedNames() == "half my_ped other_ped zped ");  // each ped once
    const uint8_t* noItems = reinterpret_cast<const uint8_t*>(0x10000);
    memcpy(head, &noItems, 8);
    CHECK(pedNames().empty());  // no memory at the places
    memcpy(head, &items, 8);
    for (uint32_t i = 3000; i < 3007; i++) g_peds.state[i] = 5;
    pedUsed();
    CHECK(pedNames().empty());
    const uint32_t bad = 0x2B0;
    memcpy(head + 8, &bad, 4);
    pedPut(3000, mine);
    CHECK(pedNames().empty());  // an item of another size: another build
    memcpy(head + 8, &size, 4);
    CHECK(pedNames() == "my_ped ");
    g_peds.state[3000] = 5, pedUsed();

    // The hook, with all 2714 of the game's own peds in: 3500 - 2714 - 50 = 736 places for a mod's list.
    auto code = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    CHECK(code && MH_Initialize() == MH_OK);
    auto jump = [](uint8_t* at, void* to) { memcpy(at, "\x48\xB8", 2), memcpy(at + 2, &to, 8), memcpy(at + 10, "\xFF\xE0", 2); };
    memset(code, 0xCC, 4096);
    jump(code, reinterpret_cast<void*>(pedIn));
    g_peds.in = code;
    std::vector<uint8_t> records;
    auto send = [&](const std::vector<uint64_t>& keys) {  // the count the game's function saw
        records.assign(keys.size() * 0x180 + 1, 0);
        for (size_t i = 0; i < keys.size(); i++) memcpy(records.data() + i * 0x180, &keys[i], 8);
        const TestPedList list{records.data(), static_cast<uint16_t>(keys.size()), 0x1234};
        CHECK(reinterpret_cast<void* (*)(const TestPedList*)>(g_peds.in)(&list) == records.data());
        CHECK(list.count == keys.size());  // the caller's own list is never changed
        return g_peds.got;
    };
    auto pack = [](int n, uint64_t from = 1) {
        std::vector<uint64_t> v;
        for (int i = 0; i < n; i++) v.push_back(from + i);
        return v;
    };
    memcpy(code + 0x4D, "\x48\x8D\x1C\x7F", 4), memcpy(code + 0x59, "\x48\xC1\xE3\x07\x4C\x8B\x34\x18", 8);
    // Other bytes at the function or where the pool is made: no hook, no list, and the log says so.
    g_peds.state[3000] = 0x1FFFF, pedUsed();
    CHECK(pedNames() == "my_ped ");
    for (EnginePattern p : {P_PED_REGISTER, P_PED_MODEL_POOL}) {
        g_peds.missing = p, g_logged.clear();
        CHECK(!addonPedsStart() && code[0] == 0x48 && g_logged.find("No hook made") != std::string::npos);
        CHECK(pedNames().empty() && std::count(g_logged.begin(), g_logged.end(), '\n') == 1);  // one line
    }
    g_peds.missing = P_COUNT;
    // The function is there but reads its records another way (a step of 0xC0, or a key that isn't first): no hook.
    for (int moved : {0x50, 0x5C, 0x60}) {
        const uint8_t was = code[moved];
        code[moved] ^= 1, g_logged.clear();
        CHECK(!addonPedsStart() && code[0] == 0x48 && g_logged.find("not read as build 1.0.2.1") != std::string::npos);
        code[moved] = was;
    }
    g_peds.state[3000] = 5, pedUsed();
    CHECK(addonPedsStart() && code[0] == 0xE9 && g_logged.find("left out. Peds the game had before: 2714\n") != std::string::npos);
    g_said.clear();
    CHECK(send({}) == 0 && send(pack(736)) == 736);
    addonPedsTick();
    CHECK(g_said.empty());
    CHECK(send(pack(737)) == 0);  // one too many: the whole pack
    addonPedsTick();
    CHECK(g_said == "An add-on ped pack was left out. It has 737 new peds and the game has room for 736.");
    g_said.clear();
    CHECK(send(pack(737)) == 0);  // the next session: left out again, not said again
    addonPedsTick();
    CHECK(g_said.empty());
    CHECK(send(pack(736)) == 736);  // nothing of the lists before is still counted
    auto mixed = pack(736);
    for (uint32_t i = 0; i < 100; i++) mixed.push_back(kStockPeds[i]), mixed.push_back(1 + i);  // known ones and doubles take no place
    CHECK(send(mixed) == 936);
    // One too many, with peds of the game's own that are in already: the game loses nothing, so the pack is left out.
    mixed.push_back(5000);
    CHECK(send(mixed) == 0);
    // Lists the game takes at the same time. A pack that isn't in yet takes its places; one that is in is counted once.
    int second = -1;
    auto inside = [&](int n, uint64_t from, int placed) {
        g_peds.during = [&, n, from, placed] {
            for (int i = 0; i < placed; i++) pedPut(2720 + i, 1 + i);
            pedUsed();
            const auto keys = pack(n, from);
            std::vector<uint8_t> two(keys.size() * 0x180, 0);
            for (size_t i = 0; i < keys.size(); i++) memcpy(two.data() + i * 0x180, &keys[i], 8);
            const TestPedList list{two.data(), static_cast<uint16_t>(keys.size()), 0x1234};
            reinterpret_cast<void* (*)(const TestPedList*)>(g_peds.in)(&list);
            second = g_peds.got;
        };
        send(pack(400));
        for (int i = 0; i < placed; i++) g_peds.state[2720 + i] = 5;
        pedUsed();
        return second;
    };
    CHECK(inside(336, 5000, 0) == 336 && inside(337, 5000, 0) == 0);
    CHECK(inside(336, 5000, 150) == 336 && inside(337, 5000, 150) == 0);
    CHECK(inside(336, 5000, 400) == 336 && inside(337, 5000, 400) == 0);
    CHECK(inside(736, 1, 0) == 736);  // the same peds in both lists take their places once
    auto now = [&](const std::vector<uint64_t>& keys) {  // a list while the game takes another, the count the game's function saw
        std::vector<uint8_t> two(keys.size() * 0x180, 0);
        for (size_t i = 0; i < keys.size(); i++) memcpy(two.data() + i * 0x180, &keys[i], 8);
        const TestPedList list{two.data(), static_cast<uint16_t>(keys.size()), 0x1234};
        reinterpret_cast<void* (*)(const TestPedList*)>(g_peds.in)(&list);
        return g_peds.got;
    };
    int third = -1;  // a list with the same peds ends: the first one's are still coming
    g_peds.during = [&] { second = now(pack(400)), third = now(pack(337, 5000)); };
    CHECK(send(pack(400)) == 400 && second == 400 && third == 0);
    CHECK(send(pack(736)) == 736);
    for (uint32_t i = 0; i < 700; i++) pedPut(2720 + i, 1 + i);
    pedUsed();
    CHECK(send(pack(736)) == 736 && send(pack(37, 5000)) == 0 && send(pack(36, 5000)) == 36);
    const uint32_t none = 0;  // the game's own count is lower than the places counted
    memcpy(head + 0x10, &none, 4);
    CHECK(send(pack(37, 5000)) == 0 && send(pack(36, 5000)) == 36);
    const uint32_t more = 3490;  // and higher
    memcpy(head + 0x10, &more, 4);
    CHECK(send(pack(1, 6000)) == 0);
    addonPedsTick();
    CHECK(g_said == "An add-on ped pack was left out. It has 1 new ped and the game has room for 0.");
    g_peds.files.push_back("late_ped"), g_logged.clear();  // the next frame logs the names there are
    CHECK(send({ttpf::name64("late_ped")}) == 0 && g_logged.find("late_ped") == std::string::npos);
    addonPedsTick();
    CHECK(g_logged.find("add-on peds: left out: late_ped") != std::string::npos);
    // The game's own list goes through, whatever the pool says. A mod's list before it leaves room for it.
    std::fill(g_peds.state.begin(), g_peds.state.end(), 5), pedUsed();
    const std::vector<uint64_t> own(std::begin(kStockPeds), std::end(kStockPeds));
    g_logged.clear();
    CHECK(send(own) == 2714 && g_logged == "add-on peds: the game takes its own peds. Peds in the list: 2714\n");
    CHECK(send(pack(737)) == 0 && send(pack(736)) == 736 && send(pack(736, 60000)) == 736);
    CHECK(g_logged.find("room for 736 (3500 places, 0 used, 2714 for other peds still to come, 50 kept free)") != std::string::npos);
    for (uint32_t i = 0; i < 2000; i++) pedPut(i, kStockPeds[i]);  // some of the game's own are in, the rest still to come
    pedUsed(), g_logged.clear();
    CHECK(send(pack(737)) == 0 && send(pack(736, 120000)) == 736);  // a pack that was not in the log yet
    CHECK(g_logged.find("room for 736 (3500 places, 2000 used, 714 for other peds still to come, 50 kept free)") != std::string::npos);
    std::fill(g_peds.state.begin(), g_peds.state.end(), 5), pedUsed();
    int during = -1;  // a pack while the game takes its own list
    g_peds.during = [&] {
        for (uint32_t i = 0; i < 1000; i++) pedPut(i, kStockPeds[i]);
        pedUsed();
        uint8_t record[0x180] = {9};
        const TestPedList list{record, 1, 0x1234};
        reinterpret_cast<void* (*)(const TestPedList*)>(g_peds.in)(&list);
        during = g_peds.got;
    };
    CHECK(send(own) == 2714 && during == 1);
    std::fill(g_peds.state.begin(), g_peds.state.end(), 5), pedUsed();
    memcpy(head + 0x10, &more, 4);
    CHECK(send(own) == 2714);
    // A list with peds of the game's own and more of a mod's than fit goes through, with a warning said once.
    pedUsed(), g_said.clear(), g_logged.clear();
    auto both = own;
    for (uint64_t key : pack(736, 7000)) both.push_back(key);
    CHECK(send(both) == 3450 && g_logged.find("the game takes a ped pack. New peds in it: 736") != std::string::npos && g_logged.find("WARNING") == std::string::npos);
    both.push_back(9000);
    CHECK(send(both) == 3451 && g_logged.find("WARNING: a ped list with the game's own peds has too many add-on peds, 737. The game has room for 736") != std::string::npos);
    addonPedsTick();
    CHECK(g_said.find("WARNING: ") == 0);
    g_said.clear(), g_logged.clear();
    CHECK(send(both) == 3451 && g_logged.empty());
    // The mod's peds of such a list count for the lists that come meanwhile, also when the pool couldn't be read for it.
    auto big = own;
    for (uint64_t key : pack(700, 7000)) big.push_back(key);
    g_peds.during = [&] { second = now(pack(36, 5000)), third = now(pack(37, 5000)); };
    CHECK(send(big) == 3414 && second == 36 && third == 0);
    g_peds.pool = nullptr;
    g_peds.during = [&] { g_peds.pool = head, second = now(pack(36, 5000)), third = now(pack(37, 5000)); };
    CHECK(send(big) == 3414 && second == 36 && third == 0);
    // Two packs left out in one frame are both said.
    addonPedsTick(), g_said.clear(), g_saidCount = 0;
    CHECK(send(pack(737, 20000)) == 0 && send(pack(738, 20000)) == 0);
    addonPedsTick();
    CHECK(g_saidCount == 2);
    // The pool can't be read: a mod's pack is left out, the game's own list goes through. Not made yet, another size, no memory.
    const uint8_t* nowhere = reinterpret_cast<const uint8_t*>(0x10000);
    for (int i = 0; i < 3; i++) {
        if (i == 0) g_peds.pool = nullptr;
        if (i == 1) g_peds.pool = head, memcpy(head + 8, &bad, 4);
        if (i == 2) memcpy(head + 8, &size, 4), memcpy(head + 0x28, &nowhere, 8);
        g_said.clear(), g_logged.clear();
        CHECK(send(pack(2, 8000 + i * 10)) == 0 && g_logged.find("left out whole, as the game's ped models can't be read") != std::string::npos);
        addonPedsTick();
        CHECK(g_said == "An add-on ped pack was left out. ViceHook can't tell how much room the game has.");
        CHECK(send(own) == 2714 && send(both) == 3451);
    }
    memcpy(head + 0x28, &state, 8);
    CHECK(send(pack(736)) == 736);  // it can be read again, and nothing is still counted
    // A pack left out because the pool can't be read, then for want of room: both are logged.
    g_peds.pool = nullptr, g_logged.clear();
    CHECK(send(pack(740, 30000)) == 0 && g_logged.find("may not fit") != std::string::npos);
    g_peds.pool = head, g_logged.clear();
    CHECK(send(pack(740, 30000)) == 0 && g_logged.find("New peds in it: 740") != std::string::npos);
    // The caller gets its own list back, never the copy a refused pack goes in with.
    uint8_t none2[0x180] = {};
    memcpy(none2, &mine, 8);
    const TestPedList gone{none2, 1, 0x1234};
    g_peds.pool = nullptr, g_peds.listBack = true;
    CHECK(reinterpret_cast<void* (*)(const TestPedList*)>(g_peds.in)(&gone) == &gone && g_peds.got == 0);
    g_peds.pool = head, g_peds.listBack = false;
    // No lock is held in a log line or in a look at the loader's files.
    addonPedsTick(), g_lockWatch = true;
    CHECK(send(pack(741, 40000)) == 0 && send(pack(5, 40000)) == 5);
    auto ownLess = own;
    ownLess.pop_back();
    CHECK(send(ownLess) == 2713);
    for (uint64_t key : pack(742, 40000)) ownLess.push_back(key);
    CHECK(send(ownLess) == 2713 + 742);
    g_peds.pool = nullptr;
    CHECK(send(ownLess) == 2713 + 742 && send(pack(6, 40000)) == 0);
    g_peds.pool = head, g_lockWatch = false;
    pedPut(3000, 50000);
    g_lockWatch = true;
    CHECK(pedNames() == "- ");
    g_peds.state[3000] = 5;
    CHECK(g_lockSeen == 0 && g_lockTries >= 7);
    g_peds.pool = nullptr;
    g_lockWatch = false;
    MH_DisableHook(MH_ALL_HOOKS), MH_Uninitialize();
    g_peds.files.clear();
}

static std::string get(const char* kind) {
    int n = 0;
    for (int i = 0; i < 1000 && (n = catalogGet(kind, nullptr, 0)) == 0; i++) Sleep(10);
    if (n <= 0) return "(" + std::to_string(n) + ")";
    std::string s(n + 1, 0);
    CHECK(catalogGet(kind, s.data(), n) == n && s[0] == 0);  // too small for the 0: nothing written
    CHECK(catalogGet(kind, s.data(), n + 1) == n);
    s.resize(n);
    return s;
}

// thumbGet until it answers (not -2), at most 20 s
static int thumb(const char* kind, const char* key, int size) {
    int t = 0;
    for (int i = 0; i < 2000 && (t = thumbGet(kind, key, size)) == -2; i++) Sleep(10);
    return t;
}

// The names from the installed mods' vicerpf-mod.json, on the car "vrcar1" and the peds put in here.
static void nameTests() {
    CreateDirectoryW((g_dir + L"\\vicerpf").c_str(), nullptr);
    const std::wstring path = g_dir + L"\\vicerpf\\mods.json";
    auto write = [&](const std::string& text) {
        FILE* f = nullptr;
        CHECK(!_wfopen_s(&f, path.c_str(), L"wb") && f && fwrite(text.data(), 1, text.size(), f) == text.size() && !fclose(f));
    };
    auto has = [](const char* kind, const std::string& id, const std::string& name) {
        return get(kind).find("\"id\":\"" + id + "\",\"label\":\"\",\"name\":\"" + name + "\",\"addon\":true}") != std::string::npos;
    };
    CHECK(packModels("cars")->empty() && packModels("peds")->empty());  // vicerpf has installed nothing
    g_peds.pool = g_peds.head;
    for (uint32_t i = 3000; i < kPedPlaces; i++) g_peds.state[i] = 5;
    pedPut(3100, ttpf::name64("pack_ped")), pedPut(3101, ttpf::name64("plain_ped")), pedPut(3102, ttpf::name64("nobodys_ped"));
    CHECK(get("addon-ped").find("pack_ped") == std::string::npos && has("addon-vehicle", "vrcar1", "vrcar1"));
    write(R"({"mods": [{"name": "One", "cars": [{"name": "vrcar1", "shown": "Old"}, {"name": "not_in_the_game", "shown": "x"}]},
        {"name": "Two", "cars": [{"name": "VRCAR1", "shown": "  Véhicule R1 ", "class": "?"}],
         "peds": [{"name": "plain_ped"}, 7, {"name": 5, "shown": "x"}, {"shown": "x"}, {"name": "bad name", "shown": "x"}, {"name": "Pack_Ped", "shown": "A \"Big\" Ped"}]},
        {"name": "Three", "cars": {"name": "vrcar1", "shown": "x"}, "peds": "none"}, "no mod"], "deployed": []})");
    CHECK(packModels("cars")->size() == 2 && packModels("peds")->size() == 2);
    CHECK(has("addon-vehicle", "vrcar1", "Véhicule R1") && has("vehicle", "vrcar1", "Véhicule R1"));  // the later mod's
    // a ped with no loose file has its name now; by the name shown, the one nobody names last
    CHECK(has("addon-ped", "pack_ped", "A \\\"Big\\\" Ped") && has("addon-ped", "plain_ped", "plain_ped") && has("ped", "pack_ped", "A \\\"Big\\\" Ped"));
    const std::string peds = get("addon-ped");
    CHECK(peds.find("\"pack_ped\"") < peds.find("\"plain_ped\"") && peds.find("\"plain_ped\"") < peds.find("\"id\":\"\""));
    // a shown name too long is cut between two characters; one with a line break or broken bytes isn't used
    std::string wide, cut;
    for (int i = 0; i < 70; i++) wide += i == 59 ? " " : "é", cut += i < 59 ? "é" : "";  // the 60th is a space
    write("{\"mods\":[{\"cars\":[{\"name\":\"vrcar1\",\"shown\":\"" + wide + "\"}],\"peds\":[{\"name\":\"pack_ped\",\"shown\":\"a\\nb\"},{\"name\":\"plain_ped\",\"shown\":\"a\xFF\"}]}]}");
    CHECK(has("addon-vehicle", "vrcar1", cut) && has("addon-ped", "pack_ped", "pack_ped") && has("addon-ped", "plain_ped", "plain_ped"));
    // a file that is broken: no shown names, said once
    g_logged.clear();
    const std::string big = std::string(17u << 20, ' ') + "{\"mods\":[{\"cars\":[{\"name\":\"vrcar1\",\"shown\":\"Big\"}]}]}";
    for (const std::string& broken : {std::string("{\"mods\":[{\"cars\":["), std::string("[]"), std::string("{\"mods\": 5}"), std::string(" "), big}) {
        g_logged.clear(), write(broken);
        CHECK(has("addon-vehicle", "vrcar1", "vrcar1") && has("addon-vehicle", "vrcar1", "vrcar1"));
        CHECK(g_logged.find("mods.json can't be read") != std::string::npos && g_logged.find("mods.json can't be read") == g_logged.rfind("mods.json can't be read"));
    }
    write("{\"mods\":[{\"cars\":[{\"name\":\"vrcar1\",\"shown\":\"Back\"}]}]}");
    CHECK(has("addon-vehicle", "vrcar1", "Back"));
    CHECK(DeleteFileW(path.c_str()));  // the last mod is uninstalled; what is left in packages isn't read
    CreateDirectoryW((g_dir + L"\\vicerpf\\packages").c_str(), nullptr), CreateDirectoryW((g_dir + L"\\vicerpf\\packages\\One").c_str(), nullptr);
    FILE* f = nullptr;
    CHECK(!_wfopen_s(&f, (g_dir + L"\\vicerpf\\packages\\One\\vicerpf-mod.json").c_str(), L"wb") && f &&
          fputs("{\"name\":\"One\",\"cars\":[{\"name\":\"vrcar1\",\"shown\":\"Left\"}]}", f) >= 0 && !fclose(f));
    CHECK(has("addon-vehicle", "vrcar1", "vrcar1") && packModels("cars")->empty());
    g_peds.pool = nullptr;
}

static int child(const std::wstring& self, const std::wstring& fake, const std::wstring& root, const wchar_t* mode) {
    std::wstring cmd = L"\"" + self + L"\" \"" + fake + L"\" " + mode + L" \"" + root + L"\"";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(self.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return -1;
    WaitForSingleObject(pi.hProcess, 60000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    return static_cast<int>(code);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { printf("usage: catalogtest FAKEVICERPF.EXE\n"); return 2; }
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const bool again = argc > 3 && !wcscmp(argv[2], L"--cached"), fails = argc > 3 && !wcscmp(argv[2], L"--fails");
    const bool emptied = argc > 3 && !wcscmp(argv[2], L"--emptied");
    const std::wstring root = again || fails || emptied ? std::wstring(argv[3]) : std::wstring(tmp) + L"vh-catalogtest-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64());
    g_dir = root + L"\\mods";
    const std::wstring game = root + L"\\game";
    for (auto& d : {root, g_dir, game}) CreateDirectoryW(d.c_str(), nullptr);
    if (HANDLE h = CreateFileW((game + L"\\game_scarlett_master.exe").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
    const std::wstring exe = root + L"\\vicerpf.exe";
    CHECK(CopyFileW(argv[1], exe.c_str(), FALSE));
    SetEnvironmentVariableW(L"PATH", root.c_str());
    SetEnvironmentVariableW(L"LOCALAPPDATA", root.c_str());
    const std::wstring ini = g_dir + L"\\ViceHook.ini";
    WritePrivateProfileStringW(L"vicerpf", L"exe", exe.c_str(), ini.c_str());
    WritePrivateProfileStringW(L"vicerpf", L"game", game.c_str(), ini.c_str());

    if (again) {  // a new start with the files made: read from the cache, the vicerpf that would fail never run
        SetEnvironmentVariableW(L"FAKE_VICERPF_EXIT", L"1");
        const std::string w = get("weapon");
        CHECK(w.find("Kozlov Hind (Gewehr)") != std::string::npos);
        CHECK(thumb("weapon", "01b42dd9", 64) == 0 && g_tw == 64 && g_th == 64);  // from the cached picture, vicerpf not run
        return g_fail ? 1 : 0;
    }
    if (emptied) {
        CHECK(get("weapon").find("Kozlov Hind (Gewehr)") != std::string::npos);
        return g_fail ? 1 : 0;
    }
    if (fails) {  // no files yet and vicerpf fails: -1, and why
        SetEnvironmentVariableW(L"FAKE_VICERPF_EXIT", L"1");
        CHECK(get("weapon") == "(-1)");
        char why[512] = "";
        CHECK(catalogGetError(why, sizeof(why)) > 0 && strstr(why, "couldn't write the catalogues") && strstr(why, "arg: export"));
        printf("  why: %s\n", why);
        return g_fail ? 1 : 0;
    }
    CHECK(catalogGet("weapons", nullptr, 0) == -1 && catalogGet(nullptr, nullptr, 0) == -1);
    // B73: the add-on cars, before vicerpf has made anything
    CHECK(std::size(kStockCars) == 327 && std::is_sorted(std::begin(kStockCars), std::end(kStockCars)));
    CHECK(std::adjacent_find(std::begin(kStockCars), std::end(kStockCars)) == std::end(kStockCars));
    CHECK(get("addon-vehicle") == "[]");  // the game's globals are still 0
    g_cars.list = g_cars.head, g_cars.items = g_cars.item;
    uint32_t* offsets = g_cars.offsets;
    memcpy(g_cars.head + 0x18, &offsets, 8);
    CHECK(get("addon-vehicle") == "[]");  // an empty list
    carPut(1, "deviant"), carCount(8);    // one of the game's own, the other places empty
    CHECK(carNames().empty());
    carPut(3, "vrcar1");
    CHECK(get("addon-vehicle") == "[{\"kind\":\"vehicle\",\"key\":\"" + [] { char k[17]; snprintf(k, 17, "%016llx", ttpf::name64("vrcar1")); return std::string(k); }() +
                                      "\",\"id\":\"vrcar1\",\"label\":\"\",\"name\":\"vrcar1\",\"addon\":true}]");
    carPut(2, "zcar"), carPut(5, "acar");
    CHECK(carNames() == "acar vrcar1 zcar ");  // by name
    carCount(4);
    CHECK(carNames() == "vrcar1 zcar ");  // no further than the list's own length
    carCount(8);
    carPut(5, "acar", 0x1234);  // a name that isn't the key's
    carPut(4, "a\"car"), carPut(6, "b\ncar");
    CHECK(carNames() == "a\"car vrcar1 zcar " && get("addon-vehicle").find("a\\\"car") != std::string::npos);
    const std::string longName(64, 'x');
    auto page = static_cast<char*>(VirtualAlloc(nullptr, 8192, MEM_RESERVE, PAGE_NOACCESS));
    CHECK(page && VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE));
    memcpy(page + 4090, "noend!", 6), memcpy(page + 4000, "edge", 5);
    carPut(4, longName.c_str()), carPut(5, page + 4090, 0x1234), carPut(6, page + 4000);
    CHECK(carNames() == "edge vrcar1 zcar ");  // a name too long, one that runs into a page that isn't there
    g_cars.offsets[6] = 0x7FFF0000;            // an item that isn't there
    memset(g_cars.item + 5 * 0x50 + 0x10, 0, 8);  // a car with no record
    CHECK(carNames() == "vrcar1 zcar ");
    carCount(0xFFFFFFFF);
    CHECK(carNames().empty());
    carCount(8);
    g_cars.missing = true;
    CHECK(get("addon-vehicle") == "[]");
    g_cars.missing = false;
    g_cars.offsets[2] = 0;
    CHECK(carNames() == "vrcar1 ");
    hookTests();
    pedTests();
    CHECK(catalogGet("weapon", nullptr, 0) == 0);  // the first call starts vicerpf and doesn't wait for it
    const std::string w = get("weapon");
    printf("weapon: %s\n", w.c_str());
    CHECK(w == "[{\"kind\":\"weapon\",\"key\":\"01b42dd9\",\"id\":\"\",\"label\":\"01b42dd9\",\"name\":\"Kozlov Hind (Gewehr)\"},"
               "{\"kind\":\"weapon\",\"key\":\"117c38e9\",\"id\":\"\",\"label\":\"117c38e9\",\"name\":\"\"}]");
    const std::string v = get("vehicle");
    printf("vehicle: %s\n", v.c_str());
    CHECK(v == "[{\"kind\":\"vehicle\",\"key\":\"a6476a758597b199\",\"id\":\"deviant\",\"label\":\"4135760f\",\"name\":\"'72 Deviant\"}," + get("addon-vehicle").substr(1));  // and the add-on car after it
    const std::string p = get("part");
    printf("part: %s\n", p.c_str());
    CHECK(p == "[{\"kind\":\"part\",\"key\":\"00022ae1\",\"id\":\"\",\"label\":\"17b2eb72\",\"name\":\"\",\"slot\":\"45080836\"},"
               "{\"kind\":\"part\",\"key\":\"3459b82d\",\"id\":\"\",\"label\":\"ed96fa1b\",\"name\":\"\",\"slot\":\"39d5e253\"}]");
    // W24: a part named by one model fits that model only; a part no model names fits any; unknown ones can't tell
    const uint64_t deviant = ttpf::name64("deviant"), banshee = ttpf::name64("banshee");
    CHECK(deviant == 0xa6476a758597b199ull);
    CHECK(catalogPartFits(deviant, 0x00022ae1) == 1 && catalogPartFits(banshee, 0x00022ae1) == 0);
    CHECK(catalogPartFits(banshee, 0x3459b82d) == 1 && catalogPartFits(banshee, 0x12345678) == -1 && catalogPartFits(0, 0x00022ae1) == -1);
    float f = -1;
    CHECK(catalogPartValue(0x3459b82d, VH_PART_RIM_SIZE, &f) && fabsf(f - 0.7f) < 1e-6f);
    CHECK(catalogPartValue(0x3459b82d, 0xAF61C6DA, &f) && f == 0.f);
    CHECK(catalogPartValue(0x3459b82d, VH_PART_WHEEL_WIDTH, &f) && fabsf(f - 0.3f) < 1e-6f);  // vicerpf names this member "width", not its hash
    CHECK(!catalogPartValue(0x3459b82d, VH_PART_WHEEL_SIZE, &f) && !catalogPartValue(0x00022ae1, VH_PART_RIM_SIZE, &f));
    CHECK(get("ped") == "[]" && get("shopitem") == "[]");
    g_peds.pool = g_peds.head;  // an add-on ped comes in "ped" too
    pedPut(3000, ttpf::name64("my_ped"));
    CHECK(get("addon-ped").find("\"name\":\"my_ped\",\"addon\":true}]") != std::string::npos && get("ped") == get("addon-ped"));
    g_peds.pool = nullptr;
    nameTests();
    // W19: thumbGet refuses what it can't make, then draws vicerpf's model (a red box) once and keeps it
    CHECK(thumbGet("clothing", "01b42dd9", 64) == -1 && thumbGet("weapon", "01B42DD9", 64) == -1 && thumbGet("weapon", "01b42dd9", 8) == -1 &&
          thumbGet(nullptr, "01b42dd9", 64) == -1 && thumbGet("weapon", nullptr, 64) == -1);
    char refused[300] = "";
    thumbGet("clothing", "01b42dd9", 64);
    CHECK(thumbGetError(refused, sizeof(refused)) > 0 && strstr(refused, "clothing 01b42dd9: no pictures of that kind"));  // a reason for Lua's vh.thumb too
    CHECK(thumbGet("weapon", "01b42dd9", 64) == -2);  // the first call starts it and doesn't wait
    const int tex = thumb("weapon", "01b42dd9", 64);
    int red = 0, clear = 0;
    for (uint32_t px : g_px) red += (px >> 24) == 255 && ((px >> 16) & 255) > 100 && (px & 255) < 40, clear += px == 0;
    printf("thumb: texture %d, %dx%d, %d red and %d clear pixels\n", tex, g_tw, g_th, red, clear);
    CHECK(tex == 0 && g_tw == 64 && g_th == 64 && red > 200 && clear > 200);
    CHECK(thumbGet("weapon", "01b42dd9", 64) == 0 && g_textures == 1);  // the same texture, not made again
    const std::wstring thumbs = root + L"\\ViceHook\\cache\\thumbs\\1794606036\\";
    CHECK(GetFileAttributesW((thumbs + L"weapon-01b42dd9-64.thumb").c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW((thumbs + L"weapon-01b42dd9.glb").c_str()) == INVALID_FILE_ATTRIBUTES);  // the model isn't kept
    CHECK(thumb("ped", "01b42dd9", 64) == 1 && g_textures == 2);  // a ped: vicerpf's model drawn the same way, its own texture
    CHECK(thumb("weapon", "ffffffff", 64) == -1);
    char twhy[300] = "";
    CHECK(thumbGetError(twhy, sizeof(twhy)) > 0 && strstr(twhy, "error: no weapon with key ffffffff"));
    printf("  thumb why: %s\n", twhy);
    const std::wstring cache = root + L"\\ViceHook\\cache\\catalog\\1794606036\\vehicle.json";
    CHECK(GetFileAttributesW(cache.c_str()) != INVALID_FILE_ATTRIBUTES);
    char why[256] = "x";
    CHECK(catalogGetError(why, sizeof(why)) == 0);
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    CHECK(child(self, argv[1], root, L"--cached") == 0);
    const std::wstring weapons = root + L"\\ViceHook\\cache\\catalog\\1794606036\\weapon.json";
    FILE* wf = nullptr;
    CHECK(!_wfopen_s(&wf, weapons.c_str(), L"wb") && wf && fputs("[]", wf) >= 0 && !fclose(wf));
    CHECK(child(self, argv[1], root, L"--emptied") == 0);
    const std::wstring root2 = root + L"-fails";
    CreateDirectoryW(root2.c_str(), nullptr);
    CHECK(child(self, argv[1], root2, L"--fails") == 0);
    printf(g_fail ? "FAIL (%d)\n" : "PASS\n", g_fail);
    return g_fail ? 1 : 0;
}
