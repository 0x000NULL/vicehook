// Offline check of module swaps (src/modules.cpp), no game: the plates module over a stand-in for the game's plate setup.
//   moduletest.exe <folder with first, second, oldversion, othertable, faults and testmodule .asi>
#include "../src/core.cpp"

#include "../src/modguard.h"
#include "../src/module.h"
#include "hold.h"

#include <cctype>
#include <functional>

namespace {
int g_failed;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}

// ---- The stand-in game: two vehicles in a pool, a plate record for each, and the plate setup --------------------------
constexpr uint32_t kStride = 0x100;
struct Pool {  // PoolHeader in src/spawn.cpp
    uint64_t storage;
    uint32_t stride, capacity, used, reserved;
    uint64_t pages, freeHead, slots;
    uint32_t mask, pad;
};
alignas(16) uint8_t g_cars[2][kStride];
uint8_t g_record[2][0x530];
uint8_t g_ctx[2][0x850];
uint32_t g_flags[2] = {1, 1};
Pool g_pool;
uint64_t g_poolAt;
volatile LONG g_setupRuns;
bool g_noRecord;  // the record isn't made yet
uint8_t* g_page;
char g_shown[2][9];  // what is drawn on each car's plate
Hold* g_beforeClear;  // holds the setup after it drew the text and before it clears the bit
constexpr uint8_t kAgainOff[] = {0x80, 0xA7, 0x10, 0x05, 0x00, 0x00, 0xFE};  // and byte [rdi+0x510], 0xFE: the end of the game's setup

uint8_t setupBody(void* hold, void*, void* ctx) {  // HOLD: a Hold to stay in, or null
    if (hold) static_cast<Hold*>(hold)->stay();
    InterlockedIncrement(&g_setupRuns);
    for (int i = 0; i < 2; i++) {
        if (ctx != g_ctx[i]) continue;
        uint64_t now;
        memcpy(&now, g_record[i] + 0x508, 8);
        if (!now) memcpy(g_record[i] + 0x508, "AH3  76Y", 8);
        memcpy(g_shown[i], g_record[i] + 0x508, 8);
        if (g_beforeClear) g_beforeClear->stay();
        g_record[i][0x510] &= 0xFE;
    }
    return 1;
}
void drawCar(int i) {  // the game's draw takes the text again only when the bit says so
    if (!(g_record[i][0x510] & 1)) return;
    memcpy(g_shown[i], g_record[i] + 0x508, 8);
    g_record[i][0x510] &= 0xFE;
}
uint8_t* lookup(uint32_t id) { return g_noRecord || id < 1 || id > 2 ? nullptr : g_record[id - 1]; }
void handleOf(uint64_t entity, uint64_t* out, int) { out[0] = 0x1000 + (entity - g_pool.storage) / kStride, out[1] = 0x77; }

void jumpTo(uint8_t* at, void* to) {  // mov rax, TO; jmp rax
    at[0] = 0x48, at[1] = 0xB8;
    memcpy(at + 2, &to, 8);
    at[10] = 0xFF, at[11] = 0xE0;
}
void put(EnginePattern p, void* at) { const_cast<PatternResult&>(pattern(p)).at = static_cast<uint8_t*>(at); }

bool makeGame() {
    g_page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!g_page) return false;
    memset(g_page, 0xCC, 0x1000);
    jumpTo(g_page, reinterpret_cast<void*>(&setupBody));
    g_page[0x8D] = 0xE8;  // the setup's call of the record lookup
    const int32_t d = 0x100 - (0x8D + 5);
    memcpy(g_page + 0x8E, &d, 4);
    jumpTo(g_page + 0x100, reinterpret_cast<void*>(&lookup));
    memcpy(g_page + 0x22D, kAgainOff, sizeof(kAgainOff));
    for (uint32_t i = 0; i < 2; i++) {
        const uint32_t id = i + 1;
        const uint64_t car = reinterpret_cast<uint64_t>(g_cars[i]);
        memcpy(g_cars[i] + 0x9C, &id, 4);
        memcpy(g_record[i] + 8, &car, 8);
        memcpy(g_ctx[i] + 0x848, &car, 8);
    }
    g_pool = {reinterpret_cast<uint64_t>(g_cars), kStride, 2, 2, 0, 0, 0, reinterpret_cast<uint64_t>(g_flags), 1, 0};
    g_poolAt = reinterpret_cast<uint64_t>(&g_pool);
    put(P_PLATE_SETUP, g_page);
    put(P_VEHICLE_POOL, &g_poolAt);
    put(P_ENTITY_HANDLE, reinterpret_cast<void*>(&handleOf));
    return true;
}

Vehicle car(int i) {
    Vehicle v{};
    v.a = 0x1000 + static_cast<uint64_t>(i), v.b = 0x77;
    return v;
}
void newCars() {
    for (auto& r : g_record) memset(r + 0x508, 0, 9);  // the text and the byte with the draw bit
}
// INBODY holds the thread in the game's setup, INDETOUR in the test module's detour before its counter goes up
void runSetup(int i, Hold* inBody = nullptr, Hold* inDetour = nullptr) {
    reinterpret_cast<uint8_t (*)(void*, void*, void*)>(g_page)(inBody, inDetour, g_ctx[i]);
}

// Plates do their whole job: a text put in before the setup stays, one for a record not made yet gets there through the
// hook, a car without one gets the game's own, and none of them asks for another drawing. Of a text that waits for the record
// and one put in after it, the later one stays.
bool platesWork() {
    newCars();
    char a[16] = {}, b[16] = {};
    const bool put1 = vehiclePlateSet(car(0), "kt7  42z") != 0 && !g_record[0][0x510];
    runSetup(0), runSetup(1);
    const bool own = vehiclePlateGet(car(0), a, sizeof(a)) && !strcmp(a, "KT7  42Z") && vehiclePlateGet(car(1), b, sizeof(b)) && !strcmp(b, "AH3  76Y");
    newCars();
    g_noRecord = true;
    const bool put2 = vehiclePlateSet(car(1), "LATE") != 0;
    g_noRecord = false;
    runSetup(1);
    const bool late = vehiclePlateGet(car(1), b, sizeof(b)) && !strcmp(b, "LATE    ");
    newCars();
    g_noRecord = true;
    const bool put3 = vehiclePlateSet(car(1), "FIRST") != 0;
    g_noRecord = false;
    const bool put4 = vehiclePlateSet(car(1), "LATEST") != 0 && !g_record[1][0x510];
    runSetup(1);
    char c[16] = {};
    const bool latest = vehiclePlateGet(car(1), c, sizeof(c)) && !strcmp(c, "LATEST  ") && !strcmp(g_shown[1], "LATEST  ");
    if (!put1 || !own || !put2 || !late) printf("     set %d, read %d ('%s'), set early %d, read %d ('%s')\n", put1, own, a, put2, late, b);
    if (!put3 || !put4 || !latest) printf("     set early %d, set again %d, read %d ('%s', drawn '%s')\n", put3, put4, latest, c, g_shown[1]);
    return put1 && own && put2 && late && put3 && put4 && latest;
}

// A plate the game has drawn takes a new text at its next draw, the other bits beside it stay, and a text that isn't valid changes nothing
bool drawnPlateChanges() {
    newCars();
    runSetup(0), runSetup(1);
    g_record[0][0x510] = 0xA4;
    const bool set = vehiclePlateSet(car(0), "new  123") != 0;
    const bool before = !strcmp(g_shown[0], "AH3  76Y");
    drawCar(0), drawCar(1);
    char t[16] = {};
    const bool read = vehiclePlateGet(car(0), t, sizeof(t)) && !strcmp(t, "NEW  123");
    const bool drawn = !strcmp(g_shown[0], "NEW  123") && !strcmp(g_shown[1], "AH3  76Y") && g_record[0][0x510] == 0xA4;
    const bool bad = !vehiclePlateSet(car(0), "AB-12") && !(g_record[0][0x510] & 1) && vehiclePlateGet(car(0), t, sizeof(t)) && !strcmp(t, "NEW  123");
    if (!set || !before || !read || !drawn || !bad)
        printf("     set %d, old one until the draw %d, read %d ('%s'), drawn %d ('%s', '%s', byte %02X), a bad text refused %d\n", set, before, read, t, drawn, g_shown[0], g_shown[1],
               g_record[0][0x510], bad);
    g_record[0][0x510] = 0;
    return set && before && read && drawn && bad;
}
// A game whose setup doesn't end that way: the text of a drawn plate stays as it was, and a new car's still works
bool otherBuildRefuses() {
    newCars();
    runSetup(0);
    char t[16] = {};
    const bool refused = !vehiclePlateSet(car(0), "NEW  123") && !(g_record[0][0x510] & 1) && vehiclePlateGet(car(0), t, sizeof(t)) && !strcmp(t, "AH3  76Y");
    if (!refused) printf("     not refused, it reads '%s'\n", t);
    return refused && platesWork();
}

// ---- Swaps ------------------------------------------------------------------------------------------------------------
std::wstring g_from, g_logPath;
std::string text() {
    std::string all;
    for (const std::string& line : modulesText()) all += line + "\n";
    return all;
}
bool says(const std::string& what) {
    const std::string all = text();
    const bool yes = all.find(what) != std::string::npos;
    if (!yes) printf("     no \"%s\" in:\n%s", what.c_str(), all.c_str());
    return yes;
}
// WHAT with a whole SHA-256 after it: 64 hex digits, not the "?" of a file that couldn't be read
bool saysHash(const std::string& what) {
    const std::string all = text();
    const size_t at = all.find(what + "sha256 ");
    size_t n = 0;
    if (at != std::string::npos)
        for (size_t i = at + what.size() + 7; i < all.size() && isxdigit(static_cast<unsigned char>(all[i])); i++) n++;
    if (n != 64) printf("     no \"%ssha256 \" with 64 hex digits (%zu) in:\n%s", what.c_str(), n, all.c_str());
    return n == 64;
}
std::wstring place() { return g_dir + L"\\ViceHookModules\\plates.asi"; }
bool file(const wchar_t* name) {  // null: no file
    if (!name) return DeleteFileW(place().c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    const bool ok = CopyFileW((g_from + L"\\" + name + L".asi").c_str(), place().c_str(), FALSE) != 0;
    if (!ok) printf("     %ls.asi could not be copied (%lu)\n", name, GetLastError());
    return ok;
}
void swap() {
    if (!moduleSwapAsk("plates")) printf("     the swap was not taken\n");
    modulesTick();
}
bool swapTo(const wchar_t* name) { return file(name) && (swap(), true); }

struct Call {  // vehiclePlateSet of the test module on another thread: it stays inside until hold.out is set
    Hold hold;
    volatile LONG result = -1;
    HANDLE thread = nullptr;
};
DWORD WINAPI callRuns(void* p) {
    Call* c = static_cast<Call*>(p);
    Vehicle v{};
    v.a = reinterpret_cast<uint64_t>(&c->hold), v.b = 1;
    InterlockedExchange(&c->result, vehiclePlateSet(v, "A") ? 1 : 0);
    return 0;
}
bool begin(Call& c) {  // back once the call is inside
    c.thread = CreateThread(nullptr, 0, callRuns, &c, 0, nullptr);
    return c.hold.entered();
}
void finish(HANDLE thread) {
    WaitForSingleObject(thread, 10000);
    CloseHandle(thread);
}
volatile LONG g_closedSeen, g_watching;
DWORD WINAPI watchClosed(void* p) {  // a call made while the swap waits is answered FALSE at once; then the call of P may end
    char t[16];
    while (g_watching) {
        if (!vehiclePlateGet(car(0), t, sizeof(t)) && !getHookFeature("vehiclePlateGet")) {
            InterlockedIncrement(&g_closedSeen);
            static_cast<Call*>(p)->hold.letGo();
        }
        Sleep(1);
    }
    return 0;
}
struct Held {  // a thread in the game's setup, held in the game's own code or in the test module's detour
    Hold hold;
    bool inDetour = false;
    HANDLE thread = nullptr;
};
DWORD WINAPI setupRuns(void* p) {
    Held* h = static_cast<Held*>(p);
    runSetup(0, h->inDetour ? nullptr : &h->hold, h->inDetour ? &h->hold : nullptr);
    return 0;
}
bool begin(Held& h) {  // back once the thread is where it is held
    h.thread = CreateThread(nullptr, 0, setupRuns, &h, 0, nullptr);
    return h.hold.entered();
}

// A set while a setup has drawn the old text and not cleared the bit yet: it has to wait, or the setup clears its bit too
bool drawnPlateWaits() {
    newCars();
    runSetup(0);
    Hold hold;
    g_beforeClear = &hold;
    HANDLE setup = CreateThread(nullptr, 0, [](void*) -> DWORD { return runSetup(0), 0; }, nullptr, 0, nullptr);
    const bool there = hold.entered();
    g_beforeClear = nullptr;
    HANDLE letGo = CreateThread(nullptr, 0, [](void* h) -> DWORD {  // once the new text is in
        for (int i = 0; i < 5000 && memcmp(g_record[0] + 0x508, "WAIT    ", 8) != 0; i++) Sleep(1);
        return static_cast<Hold*>(h)->letGo(), 0;
    }, &hold, 0, nullptr);
    const bool set = vehiclePlateSet(car(0), "WAIT") != 0;
    finish(letGo), finish(setup);
    drawCar(0);
    const bool drawn = !strcmp(g_shown[0], "WAIT    ");
    if (!there || !set || !drawn) printf("     held %d, set %d, drawn '%s'\n", there, set, g_shown[0]);
    return there && set && drawn;
}

// A setup that doesn't end: the set gives up and says so, and leaves the bit alone
bool drawnPlateGivesUp() {
    newCars();
    runSetup(0);
    Hold hold;
    g_beforeClear = &hold;
    HANDLE setup = CreateThread(nullptr, 0, [](void*) -> DWORD { return runSetup(0), 0; }, nullptr, 0, nullptr);
    const bool there = hold.entered();
    g_beforeClear = nullptr;
    const bool refused = !vehiclePlateSet(car(0), "WAIT");
    const bool bit = g_record[0][0x510] & 1;
    hold.letGo();
    finish(setup);
    if (!there || !refused || bit) printf("     held %d, refused %d, the bit %d\n", there, refused, bit);
    return there && refused && !bit;
}

// ---- Parts with a plate text of their own, over a stand-in for the car's list of parts --------------------------------
constexpr uint32_t kFixedText = 0x0177429F, kFleet = 0x809D287E, kStylePart = 0x65BFE5E1;
std::vector<uint32_t> g_parts;
bool g_partsStay, g_partsUnread;
int g_bitAtRemove;  // the draw again bit when a part was taken off: -1 when none was
char g_textAtRemove[9];
int listParts(Vehicle, uint32_t* out, int cap) {
    if (g_partsUnread) return -1;
    for (int i = 0; i < cap && i < static_cast<int>(g_parts.size()); i++) out[i] = g_parts[i];
    return static_cast<int>(g_parts.size());
}
BOOL removePartOf(Vehicle, uint32_t part) {
    g_bitAtRemove = g_record[0][0x510] & 1;
    memcpy(g_textAtRemove, g_record[0] + 0x508, 8);
    if (!g_partsStay) g_parts.erase(std::remove(g_parts.begin(), g_parts.end(), part), g_parts.end());
    return TRUE;
}
bool textPartCase(const char* what, std::vector<uint32_t> on, bool stay, bool unread, bool wantSet, int wantBit, size_t wantLeft, const char* text = "NEW  123") {
    newCars();
    runSetup(0);
    g_parts = std::move(on), g_partsStay = stay, g_partsUnread = unread, g_bitAtRemove = -1, g_record[0][0x510] = 0;
    memset(g_textAtRemove, 0, sizeof(g_textAtRemove));
    const bool set = plateSetWith(car(0), text, listParts, removePartOf) != FALSE;
    const int bit = g_record[0][0x510] & 1;
    g_record[0][0x510] = 0;
    const bool order = g_bitAtRemove == -1 || (g_bitAtRemove == 0 && !strcmp(g_textAtRemove, "NEW  123"));  // the text is in before the part goes
    const bool ok = set == wantSet && bit == wantBit && g_parts.size() == wantLeft && order;
    if (!ok) printf("     %s: set %d, bit %d, parts left %zu, at the removal the bit was %d and the text '%s'\n", what, set, bit, g_parts.size(), g_bitAtRemove, g_textAtRemove);
    return ok;
}
bool textPartsComeOff() {
    bool ok = textPartCase("no text part", {kStylePart}, false, false, true, 1, 1);
    ok &= textPartCase("a fixed text", {kStylePart, kFixedText}, false, false, true, 0, 1);
    ok &= textPartCase("a fixed text and a fleet number", {kFleet, kStylePart, kFixedText}, false, false, true, 0, 1);
    ok &= textPartCase("a part that stays on", {kFleet}, true, false, false, 0, 1);
    ok &= textPartCase("parts that can't be read", {}, false, true, true, 1, 0);
    ok &= textPartCase("a bad text", {kFleet}, false, false, false, 0, 1, "AB-12") && g_bitAtRemove == -1;
    return ok;
}

// The checks of a game that starts with a file in ViceHookModules already, each in a process of its own: NAME is the
// file, or "safe" for the file "first" in safe mode
void bootChecks(const std::wstring& name, const std::function<bool()>& bytesBack) {
    if (name == L"safe") {
        expect(modGuardSafeLook(g_dir + L"\\ViceHook.ini", 'Q', [](int) { return true; }), "safe mode is on by its key");
        modulesStart(g_shadowRoot);
        expect(says("safe mode is on") && says("plates: built in") && says("hooks 0, swaps 0"),
               "safe mode: a file there at the start isn't loaded, and the built-in one runs");
        swap();
        expect(says("last: refused: safe mode is on") && says("plates: built in") && platesWork() && says("hooks 1, swaps 0"),
               "safe mode: a swap to the file is refused too, and plates work");
        return;
    }
    modulesStart(g_shadowRoot);
    if (name == L"first") {
        expect(saysHash("took the built-in one's place: ViceHookModules\\plates.asi, build first, ") && saysHash("plates: ViceHookModules\\plates.asi, build first, ") && says("hooks 0, swaps 0"),
               "a file there at the start takes the built-in one's place, and the log says so");
    } else {
        const std::string why = name == L"faults" ? "refused: start faulted (" : name == L"testmodule" ? "refused: start said no (" : "refused: ";
        expect(says(why) && says("; the built-in one runs") && says("plates: built in") && says("hooks 0, swaps 0") && bytesBack(),
               "a file there at the start that can't run is refused, its hook is out, and the built-in one runs");
    }
    expect(platesWork() && says("hooks 1, swaps 0") && !bytesBack(), "plates work after that start, with one hook");
}

// Runs this program again for bootChecks: a fresh process, where nothing was hooked or loaded before
bool bootWith(const wchar_t* name) {
    wchar_t me[MAX_PATH];
    GetModuleFileNameW(nullptr, me, MAX_PATH);
    std::wstring line = L"\"" + std::wstring(me) + L"\" \"" + g_from + L"\" --boot " + name;
    printf("     a fresh start with %ls.asi in place\n", name);
    fflush(stdout);
    STARTUPINFOW si = {sizeof(si)};
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) return false;
    DWORD code = 99;
    if (WaitForSingleObject(pi.hProcess, 60000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 98), WaitForSingleObject(pi.hProcess, 5000);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
    if (code) printf("     it ended with %lu\n", code);
    return code == 0;
}

int ended() {
    file(nullptr);
    if (g_log) fclose(g_log), g_log = nullptr;
    sweepShadows();
    RemoveDirectoryW((g_dir + L"\\ViceHookModules").c_str());
    RemoveDirectoryW(g_dir.c_str());
    RemoveDirectoryW(g_shadowRoot.c_str());
    if (!g_failed) DeleteFileW(g_logPath.c_str());
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { fprintf(stderr, "usage: moduletest <folder of module files>\n"); return 2; }
    g_from = argv[1];
    const std::wstring boot = argc > 3 && !wcscmp(argv[2], L"--boot") ? argv[3] : L"";
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    // the process ID: another worktree's run at the same time has folders of its own
    const std::wstring tmp = std::wstring(t) + (boot.empty() ? L"" : L"boot-") + std::to_wstring(GetCurrentProcessId()) + L"-";
    g_dir = tmp + L"vh-moduletest-mods";
    g_shadowRoot = tmp + L"vh-moduletest-copies";
    CreateDirectoryW(g_dir.c_str(), nullptr);
    CreateDirectoryW((g_dir + L"\\ViceHookModules").c_str(), nullptr);
    CreateDirectoryW(g_shadowRoot.c_str(), nullptr);
    sweepShadows();
    file(nullptr);
    g_logPath = tmp + L"vh-moduletest.log";
    g_log = _wfsopen(g_logPath.c_str(), L"w", _SH_DENYNO);
    MH_Initialize();
    if (!makeGame()) { printf("FAIL no memory for the stand-in game\n"); return 1; }
    uint8_t before[16], now[16];
    memcpy(before, g_page, sizeof(before));
    const auto bytesBack = [&] { memcpy(now, g_page, sizeof(now)); return !memcmp(before, now, sizeof(now)); };

    if (!boot.empty()) {
        if (!file(boot == L"safe" ? L"first" : boot.c_str())) { printf("FAIL the file to start with is missing\n"); return 1; }
        bootChecks(boot, bytesBack);
        return ended();
    }

    // Step 1: no file
    char got[16];
    expect(!vehiclePlateGet(car(0), got, sizeof(got)) && !vehiclePlateSet(car(0), "A") && !getHookFeature("vehiclePlateGet"),
           "before the modules start the exports answer FALSE");
    modulesStart(g_shadowRoot);
    expect(says("plates: built in") && says("hooks 0, swaps 0"), "no file: the built-in one runs, and nothing is hooked before the first call");
    expect(platesWork() && getHookFeature("vehiclePlateSet") && says("hooks 1, swaps 0") && !bytesBack(), "no file: plates work, with one hook");
    expect(drawnPlateChanges(), "a drawn plate takes a new text at the next draw, the bits beside the flag stay, and a bad text is refused");
    expect(drawnPlateWaits(), "a set while the car's setup runs is not lost");
    expect(drawnPlateGivesUp(), "a set while a setup doesn't end says false");
    expect(textPartsComeOff(), "a part with a plate text comes off after the text is in and with no draw asked for, and one that stays is a false");

    // Steps 2 and 3: swaps while it runs
    expect(swapTo(L"first") && saysHash("plates: ViceHookModules\\plates.asi, build first, ") && says("last: swapped to") &&
               says("0 hooks left by it, the game's own bytes are back at 1 of 1") && bytesBack(),
           "a file takes the built-in one's place: named with its build and hash, and the game's bytes were back in between");
    expect(platesWork() && says("hooks 1, swaps 1"), "plates work from the file, with one hook");
    expect(drawnPlateChanges(), "a drawn plate takes a new text from the file too");
    expect(swapTo(L"second") && saysHash("build second, ") && platesWork() && says("hooks 1, swaps 2"), "a second build takes its place, and plates work");
    expect(!moduleSwapAsk("nosuch") && !moduleSwapAsk(""), "a name that is no module is refused");

    // Step 5: files that don't fit. Each is refused and the old one still serves.
    expect(swapTo(L"oldversion") && says("last: refused: ViceHookModules\\plates.asi is for ViceHook ") && says("build second") && platesWork(),
           "a file for another version is refused, the old one still works");
    expect(swapTo(L"othertable") && says("has the right version but was built from another src/module.h") && says("build second") && platesWork(),
           "a file of the same version with another table is refused, the old one still works");
    expect(swapTo(L"faults") && says("refused: start faulted (") && says("the old one runs again") && says("build second") && says("hooks 0") && bytesBack() && platesWork() && says("hooks 1"),
           "a start that hooks and then faults: its hook comes out, the old one starts again and works");
    SetEnvironmentVariableA("VH_TESTMOD", "no");
    expect(swapTo(L"testmodule") && says("refused: start said no (") && platesWork(), "a start that says no: the old one starts again and works");
    SetEnvironmentVariableA("VH_TESTMOD", nullptr);
    {
        FILE* f = _wfopen(place().c_str(), L"wb");
        if (f) fputs("not a module", f), fclose(f);
        swap();
        expect(f && says("did not load (Windows error ") && platesWork(), "a file that is no DLL is refused, the old one still works");
    }

    // A call in flight during a swap
    expect(swapTo(L"testmodule") && says("build test module") && vehiclePlateGet(car(0), got, sizeof(got)) && !strcmp(got, "TESTMOD"), "the test module serves");
    {
        Call c;
        const bool inside = begin(c);
        g_closedSeen = 0, g_watching = 1;
        HANDLE watch = CreateThread(nullptr, 0, watchClosed, &c, 0, nullptr);
        const bool copied = file(L"first");
        const ULONGLONG t0 = GetTickCount64();
        swap();
        const ULONGLONG took = GetTickCount64() - t0;
        const bool outFirst = c.result == 1;
        g_watching = 0;
        c.hold.letGo();
        finish(watch), finish(c.thread);
        printf("     the swap took %llu ms, %ld calls answered FALSE meanwhile\n", took, g_closedSeen);
        expect(inside && copied && outFirst && says("last: swapped to") && says("build first") && g_closedSeen > 0 && platesWork(),
               "a call inside is waited for and ends as it should; calls made meanwhile answer FALSE");
    }
    {
        Call c;
        expect(swapTo(L"testmodule") && says("build test module"), "the test module serves again");
        const bool inside = begin(c);
        const bool copied = file(L"first");
        swap();
        const bool stillIn = c.result == -1;
        expect(inside && copied && stillIn && says("given up: a call was still inside after 1 second") && says("build test module") &&
                   vehiclePlateGet(car(0), got, sizeof(got)) && !strcmp(got, "TESTMOD"),
               "a call inside for more than a second: the swap is given up, and the old one serves on");
        c.hold.letGo();
        finish(c.thread);
        expect(c.result == 1, "that call ends as it should");
        swap();
        expect(says("build first") && platesWork(), "asked again once the call is out, the swap works");
    }

    // Hooks a module leaves
    SetEnvironmentVariableA("VH_TESTMOD", "leave");
    expect(swapTo(L"testmodule") && says("hooks 1") && !bytesBack() && swapTo(L"second") && says("last stop: 1 hooks left by it, the game's own bytes are back at 1 of 1") && bytesBack() && platesWork(),
           "a hook its stop leaves in is taken out for it");
    SetEnvironmentVariableA("VH_TESTMOD", "stopfaults");
    expect(swapTo(L"testmodule") && says("hooks 1") && swapTo(L"second") && says("last stop: stop faulted, 1 hooks left by it") && bytesBack() && platesWork(),
           "a stop that faults: its hook is taken out and the next one runs");
    SetEnvironmentVariableA("VH_TESTMOD", nullptr);

    // A thread that stays in the game's setup, under the old detour, for longer than a stop waits
    {
        newCars();
        const LONG runs = g_setupRuns;
        Held in;
        const bool inside = begin(in);
        const bool swapped = inside && swapTo(L"first") && says("build first") && says("hooks 0") && bytesBack() && g_setupRuns == runs;
        const bool atOnce = platesWork() && says("hooks 1") && WaitForSingleObject(in.thread, 0) == WAIT_TIMEOUT;
        const LONG before2 = g_setupRuns;
        in.hold.letGo();
        finish(in.thread);
        expect(swapped && atOnce && g_setupRuns == before2 + 1 && platesWork() && says("hooks 1"),
               "a thread stays in the old hook for over a second: the game's bytes are back, the next build hooks at once and works, and the thread ends well");
    }
    // A thread that is in the old detour and not counted yet when its hook comes out: it needs the way to the original later
    for (const bool hookedAgain : {false, true}) {
        SetEnvironmentVariableA("VH_TESTMOD", "leave");
        const bool there = swapTo(L"testmodule") && says("hooks 1");
        SetEnvironmentVariableA("VH_TESTMOD", nullptr);
        const LONG runs = g_setupRuns;
        Held in;
        in.inDetour = true;
        const bool inside = begin(in);
        const bool swapped = inside && swapTo(L"second") && says("build second") && bytesBack() && g_setupRuns == runs;
        const bool works = !hookedAgain || platesWork();
        const bool stillIn = WaitForSingleObject(in.thread, 0) == WAIT_TIMEOUT;
        const LONG before2 = g_setupRuns;
        in.hold.letGo();
        finish(in.thread);
        expect(there && swapped && works && stillIn && g_setupRuns == before2 + 1 && platesWork() && says("hooks 1"),
               hookedAgain ? "a thread that reaches the old hook late, after the next build hooked: both end well"
                           : "a thread that reaches the old hook late, after it was taken out: it ends well");
    }

    // Step 4: 20 swaps with the setup running on another thread all the time
    {
        g_watching = 1;
        HANDLE making = CreateThread(nullptr, 0, [](void*) -> DWORD {
            while (g_watching) runSetup(1), Sleep(1);
            return 0;
        }, nullptr, 0, nullptr);
        int right = 0;
        for (int i = 0; i < 20; i++) {
            const bool taken = swapTo(i % 2 ? L"first" : L"second") && says(i % 2 ? "build first" : "build second") &&
                               says("last stop: 0 hooks left by it, the game's own bytes are back at 1 of 1") && bytesBack();
            newCars();
            right += taken && vehiclePlateSet(car(0), "SWAP") && vehiclePlateGet(car(0), got, sizeof(got)) && !strcmp(got, "SWAP    ") && says("hooks 1");
        }
        g_watching = 0;
        finish(making);
        printf("     %d of 20 right\n", right);
        expect(right == 20, "20 swaps while the setup runs: one hook after each, and the game's own bytes back in each");
    }
    expect(swapTo(nullptr) && says("plates: built in") && says("last: swapped to built in") && bytesBack() && platesWork(), "with the file gone a swap goes back to the built-in one");

    g_page[0x22D] ^= 0xFF;
    expect(swapTo(L"first") && otherBuildRefuses(), "a game whose setup ends another way: a drawn plate is refused and keeps its text, a new car's still works");
    g_page[0x22D] ^= 0xFF;
    expect(swapTo(nullptr) && drawnPlateChanges(), "with the setup as it was, a drawn plate takes a new text again");

    // As the game starts, with the file there already
    expect(bootWith(L"first"), "started with a file: it serves");
    expect(bootWith(L"safe"), "started in safe mode with a file there: the built-in one serves");
    expect(bootWith(L"faults"), "started with a file whose start hooks and then faults: the built-in one serves");
    SetEnvironmentVariableA("VH_TESTMOD", "no");
    expect(bootWith(L"testmodule"), "started with a file whose start says no: the built-in one serves");
    SetEnvironmentVariableA("VH_TESTMOD", nullptr);

    return ended();
}
