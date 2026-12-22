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
// hooks are on or neither.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "../src/addoncars.h"
#include "../src/core.h"
#include "../src/stockcars.h"
#include "../src/ttpf.h"

#include <windows.h>
#include <MinHook.h>
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static std::wstring g_dir;
const std::wstring& vhDir() { return g_dir; }
void vhLog(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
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
static std::string g_said;
VH_API void showNotification(const char* s) { g_said = s; }
const PatternResult& pattern(EnginePattern p) {
    static PatternResult r;
    if (p == P_VEH_REGISTER) return r = {"", g_pool.in, 1};
    if (p == P_VEH_UNREGISTER) return r = {"", g_pool.out, 1};
    if (p == P_VEH_POOL) return r = {"", reinterpret_cast<uint8_t*>(&g_pool.pool), 1};
    return r = {"", reinterpret_cast<uint8_t*>(p == P_VEH_CATALOG ? &g_cars.list : &g_cars.items), 1};
}
std::string patternNeed(std::initializer_list<EnginePattern>) { return g_cars.missing ? "off" : ""; }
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
    const std::wstring root = again || fails || emptied ? std::wstring(argv[3]) : std::wstring(tmp) + L"vh-catalogtest-" + std::to_wstring(GetCurrentProcessId());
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
