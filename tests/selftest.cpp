// Offline checks, no game code runs:
//   selftest.exe                                   the console's argument parser and the name table
//   selftest.exe <path>\game_scarlett_master.exe   also the native scan against a game dump (maps
//                                                  the exe as an image, binds natives by id as in game)
#include "../src/core.cpp"
#include "../src/savedata.h"
#include "../src/savelog.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <thread>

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

void fakeWatcher(uint64_t, const uint64_t* args, int argc, const uint64_t* ret);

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
    expect(autosaveRunning() == -1, "autosaveRunning: -1 before the engine pattern is found");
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
    // the choose event: a change of hand to a registered item, not the first look and not ViceHook's own give
    uint32_t hand = 0;
    expect(!wheelChosen(hand, 0x29E48687, true, 9000) && hand == 0x29E48687, "wheel items: the first look at the hand isn't a choice");
    expect(!wheelChosen(hand, 0x5595784F, false, 9000) && wheelChosen(hand, 0x29E48687, true, 9000),
           "wheel items: Unarmed to the registered item is a choice");
    expect(!wheelChosen(hand, 0x29E48687, true, 9000), "wheel items: still holding it isn't another choice");
    wheelChosen(hand, 0x5595784F, false, 9000);
    expect(!wheelChosen(hand, 0x29E48687, true, 500), "wheel items: in hand by ViceHook's own give isn't a choice");
}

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
    DeleteFileW(hookIniPath().c_str());
    RemoveDirectoryW(g_dir.c_str());
    g_hookKeys[VH_KEY_CONSOLE] = VK_OEM_3, g_hookKeys[VH_KEY_RELOAD] = VK_INSERT, g_perfLog = false;
    g_consoleKeyAuto = true, g_consoleKeyLayout = nullptr, g_consoleKeyChar = 0;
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
        const_cast<PatternResult&>(pattern(P_SHOP_CATALOG)).at = nullptr;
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
    expect(getHookFeature("itemAwardGrant") == 0 && itemAwardGrant(0xA7328FCC) == 0, "itemAwardGrant: off on an unknown build, and 0 off the script thread");
    expect(streamFiles(0, nullptr, 0) == -1 && streamFiles(VH_STREAM_CLIP_DICTIONARY, nullptr, 0) == -1, "streamFiles: -1 without vicerpf_mods.dll");
    expect(spawn && getHookFeature("getFlowState") == 0,
           "getHookFeature: spawning once pin and unpin are found; the flow not on a build whose programs are unknown");
    expect(phone && getHookFeature("spawnVehicle") == 0 && getHookFeature("giveWeapon") == 0 &&
               getHookFeature("phoneAppAdd") == 0 && !phoneAppAdd(0x1234, 0),
           "an unknown build: spawning, giving a weapon and phone tiles are off with every pattern found (their layouts "
           "were read from 1.0.2.1)");
    for (int p = 0; p < P_COUNT; p++) set(EnginePattern(p), false);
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
        expect(!id && !inside && last && !orig && untouched && standTicks(), "B82: a plugin can't hook PLAYER_PED_ID, at its start or further in: the tick runs inside it, so a reload would crash");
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
}

// What build 1.0.2.1 has, for the exe checks and the report.
// The engine patterns' addresses before patterns.cpp replaced them.
const uint32_t kPatternWas[P_COUNT] = {0x381A110, 0x205D410, 0x3DE1F10, 0x7CD470, 0xABCE178, 0xABCE1E8, 0x78B2680, 0x27993D0, 0x11FC930, 0xAB3CD80, 0x2EDE700, 0x11FC840, 0xABB6918, 0xABBE8C8, 0xABBE2E8, 0x2A6520, 0x5897A00, 0x3338D40, 0x44CD584, 0x44BC7A0, 0x44F2520, 0x27F76F0, 0x27F7D40, 0xAB83DC8, 0x237EA50, 0x5A7A130, 0x29E8D30, 0x508D30, 0x7BC6828, 0x37580D0, 0xB85CF0, 0x2EB7360, 0x2EB6CA0, 0x129270, 0xAB7ED20, 0xAB468C0, 0x52A9890, 0xAEB590, 0xABB8E50, 0x526E340, 0x4E258A0, 0x4DA5740, 0x4DA5A80, 0x1A2FED0, 0x4037A10, 0x1CC3750, 0x1293F30,
                                          0xAB5CDF8, 0x19843AC, 0x4FD4560,
                                          0xAB46408, 0xAB461CC, 0xAB461B0, 0xAB461D0, 0xAB46418,
                                          0xAB461C5, 0xAB461C6, 0xAB461C8, 0xAB461E8, 0xAB46140,
                                          0xAB46144, 0xAB46540, 0xAB46548, 0xAB4654C,
                                          0xA94B7A8, 0xFE83B0, 0x27AB720, 0x19E50C0,
                                          0x1AAC8D0, 0x1AACA00, 0x1614CBB,
                                          0x4D9FA40, 0x4F95310, 0x4DB7870, 0xABC3B18, 0xA95DF30,
                                          0x5056860, 0x50572A0,
                                          0x4062610, 0x40786E0, 0x4FB59E0, 0x57E5AB0, 0x591110, 0x22BEE30, 0x593240, 0x53D54B0, 0x23598B0,
                                          0x2358900, 0x2358620, 0x6310470, 0x6317300, 0x6317340, 0x6318160, 0x61A2C90, 0x61A38E0, 0x9DF920,
                                          0x1A67930, 0xAA00F0, 0x4224439, 0x19E4DD0, 0x7A0E80,
                                          0x81790, 0xC91A15, 0xB1D72C, 0xC918BC, 0xC9182C,
                                          0xABBE940, 0x65FB960, 0x4D9F7C0, 0x4EC2D10, 0x5299A50, 0xB1ED80, 0xABB75A0, 0xC7FF90, 0x2AED210, 0x312600, 0xABB81F8, 0x1907320, 0xABB9AA8,
                                          0x52D3CD0, 0x57B4581, 0x57A93D2, 0x57B1B5C,
                                          0x23A5590, 0x23A5790, 0x1943A10, 0x6DC9BC0,
                                          0x239D470, 0x239E120, 0x239E1F0, 0x239C710, 0x230F020, 0x5A0ECA0, 0x23ACCD0, 0x23ACD20, 0x98C4848};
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
    const int at = audioPlayAt(wav.c_str(), there, 20, 1, TRUE);
    float atVol = -1;
    audioState(at, nullptr, &atVol);
    expect(at > 0 && atVol == 0, "audio: audioPlayAt is silent until the frame places it");
    expect(audioMove(at, Vector3{1, 2, 3}) && !audioMove(id, there), "audio: audioMove moves a sound at a place, not another");
    expect(audioStop(at) && audioPlaying(at) == -1 && audioStop(id), "audio: audioStop stops it");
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

// B26: key claims. Two owners of the same keys conflict, a combo matches in any order, ViceHook's console key is
// known, the page's text lists the claims, and release and a reload's drop take claims away.
// A plugin that goes while the car is tuned to one of the game's stations: its unload gives the car its own station back.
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
    static Script standIn{nullptr, nullptr};
    standIn.fiber = &standIn;  // a script that may wait
    g_current = &standIn;
    const HMODULE self = GetModuleHandleW(nullptr);
    expect(radioStationTune(0x1234) && asked() == stock && radioStationTune(0) && asked() == own, "radioStationTune: a game station, and 0 gives the car its own back");
    expect(!radioStationTune(0x9999) && asked() == own, "radioStationTune: FALSE for no such station");
    radioStationTune(0x1234);
    g_current = nullptr;  // an unload runs with no script
    radioDrop(GetModuleHandleW(L"kernel32.dll"));
    expect(asked() == stock, "radioDrop: another plugin's unload leaves the tune alone");
    radioDrop(self);
    expect(asked() == own, "radioDrop: the unload of the plugin that tuned gives the car its own station back");
    for (EnginePattern p : {P_RADIO_MANAGER, P_RADIO_BUILD, P_RADIO_EMITTER}) at(p, nullptr);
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
    int many = 0;
    for (int i = 0; i < 70; i++) many += inputOwnerPush(other, "many", 0) > 0;
    expect(many == 64, "input owners: at most 64");
    inputOwnersDrop(other);
}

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
               strstr(text, "F10: its menu (larp)\n"),
           "key claims: the page's text has each claim with who else has its keys, ViceHook's keys, then the runners'");
    consoleKeyFollow(VK_OEM_7, 0xB2);
    const int quote[] = {VK_OEM_7};
    const int same = inputClaim(nullptr, "lua:patrol", quote, 1, "whistle");
    inputClaimsText(text, sizeof(text));
    inputRelease(same);
    expect(strstr(text, "--\n\xC2\xB2: the console (ViceHook)\nInsert: reload") && strstr(text, "\xC2\xB2: whistle (lua:patrol), also ViceHook: the console\n"),
           "key claims: the console's key is named as the keyboard prints it, like \xC2\xB2 on a French one");
    consoleKeyFollow(VK_OEM_3, L'`');
    inputRelease(one);
    expect(inputConflicts(two, with, sizeof(with)) == 0 && inputConflicts(one, with, sizeof(with)) == -1,
           "key claims: a released claim conflicts with nothing and is gone");
    inputClaimsDrop(b);
    expect(inputConflicts(two, nullptr, 0) == -1 && inputConflicts(c2, nullptr, 0) == -1 && inputConflicts(c1, nullptr, 0) == 0,
           "key claims: a reload drops the unloaded module's claims only");
    expect(!inputClaim(a, "x", bad, 1, "bad") && !inputClaim(a, "x", f7, 0, "none") && !inputClaim(a, "x", nullptr, 1, "null"),
           "key claims: a key past 254, no keys and null are refused");
    inputClaimsDrop(a);
}

// A script that doesn't wait: named at 2 s, 15 s and 25 s, once each per run, with the time left before the game's own
// watchdog ends it 30 s after its last frame (B50)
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

// B64 (savelog.cpp): which mod data belongs to the running story, by lists of what the game does.
void saveSessionTests() {
    using S = SaveSession;
    // a read whose file is there at once
    const auto take = [](S& s, bool ok, const S::Set& set) { const uint32_t read = s.loaded(ok); s.data(read, set); };
    const S::Set a{{"mod", "A"}}, b{{"mod", "B"}};
    {
        S s;
        expect(s.set("mod", "x") == -4 && s.current().empty(), "save data: before a story nothing can be set");
        take(s, true, a);
        expect(s.current().empty(), "save data: a load that was read is not current before the story starts");
        expect(s.start(true) == S::Start::Load && s.current() == a, "save data: load, then start: the save's data");
        s.set("mod", "changed");
        take(s, false, b);
        expect(s.current().at("mod") == "changed", "save data: a refused load changes nothing in the running story");
        take(s, true, b);
        expect(s.start(true) == S::Start::Load && s.current() == b, "save data: a load in a running story takes that save's data");
        expect(s.start(false) == S::Start::NewGame && s.current().empty(), "save data: New Game after a loaded story is empty");
    }
    {
        S s;
        expect(s.start(false) == S::Start::NewGame && s.current().empty(), "save data: a start with no load is a New Game");
        S t;
        take(t, true, a);
        take(t, true, b);
        expect(t.start(true) == S::Start::Load && t.current() == b, "save data: of two loads the last one counts");
        S u;
        take(u, true, a);
        take(u, false, {});
        expect(u.start(true) == S::Start::Unseen && u.current().empty() && u.unreadable(),
               "save data: a load, then a refused one: the last read counts, so no data, and it says so");
        S v;
        take(v, true, {});
        expect(v.start(true) == S::Start::Load && v.current().empty(), "save data: a save made without mod data reads empty");
        S w;
        take(w, true, a);
        expect(w.start(false) == S::Start::NewGame && w.current().empty() && !w.unreadable(), "save data: a load the game refused later on, then New Game: empty");
        expect(w.start(true) == S::Start::Unseen && w.current().empty() && w.unreadable(),
               "save data: and it is gone, a loaded save nobody saw has no data and says so");
    }
    {
        S s;
        bool none = false;
        s.start(false);
        s.set("mod", "1");
        s.picture(S::Picture::Autosave);
        s.set("mod", "2");
        s.picture(S::Picture::Pause);  // the save screen, closed without a save
        s.set("mod", "3");
        S::Set out;
        const auto save = [&](const char* slot) {  // the whole way: the writer is called, the system says yes
            out.clear();
            s.write(slot, &none);
            return s.written(true, &out);
        };
        s.write("SARC0015", &none);
        s.set("mod", "4");  // between the call and the answer
        expect(!none && s.written(true, &out) && out.at("mod") == "1" && !s.written(true, &out),
               "save data: an autosave takes its own picture, not the save screen's, and hands it out once");
        s.write("SARC0015", &none);
        s.set("mod", "5");
        expect(none && s.written(true, &out) && out.at("mod") == "4", "save data: a picture is used once, then the data as it was at the write");
        out.clear();
        s.write("SARC0015", &none);
        expect(!s.written(false, &out) && out.empty() && !s.written(true, &out), "save data: a failed write keeps nothing, and a late answer neither");
        expect(save("SARC0003") && out.at("mod") == "2" && !none, "save data: another slot takes the save screen's picture");
        s.picture(S::Picture::Pause);
        take(s, true, a);
        s.start(true);
        expect(save("SARC0003") && out == a && none, "save data: a picture of the story before is gone after a load");
        s.set("mod", "");
        expect(s.current().empty(), "save data: empty bytes remove a name");
    }
    {
        S s;
        s.start(false);
        s.set("mod", "1");
        s.memoryStart(0);
        s.set("mod", "2");
        expect(!s.memoryRestore(0, true) && s.current().empty() && s.unreadable(), "save data: a memory save that never finished puts nothing back");
        s.memoryDone(0);
        expect(!s.memoryRestore(1, true) && s.current().empty() && s.unreadable() && !s.memoryRestore(9, true) && s.current().empty() && s.unreadable(),
               "save data: a slot that was never made and a bad slot give no data");
        expect(!s.memoryRestore(0, false) && s.current().empty() && !s.inStory(), "save data: a failed retry leaves no story to go by");
        expect(s.memoryRestore(0, true) && s.current().at("mod") == "1" && !s.unreadable(),
               "save data: a mission retry puts the data of the memory save back, and nothing is missing then");
        s.set("mod", "3");
        expect(s.memoryRestore(0, true) && s.current().at("mod") == "1", "save data: and a second retry does too");
    }
}

// A made-up blob 0 of a story save.
std::vector<uint8_t> fakeBlob(uint32_t length, uint8_t seed) {
    std::vector<uint8_t> v(length);
    for (uint32_t i = 0; i < length; i++) v[i] = static_cast<uint8_t>(i * 7 + seed);
    const uint32_t story = 1;
    if (length >= 12) memcpy(v.data() + 8, &story, 4);
    return v;
}

// Every file and folder that is opened or listed while g_opened is set.
thread_local std::vector<std::wstring>* g_opened;
decltype(&CreateFileW) g_createFile;
decltype(&FindFirstFileW) g_findFirst;
HANDLE WINAPI createFileSeen(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD how, DWORD flags, HANDLE like) {
    if (g_opened && name) g_opened->push_back(name);
    return g_createFile(name, access, share, security, how, flags, like);
}
HANDLE WINAPI findFirstSeen(LPCWSTR name, LPWIN32_FIND_DATAW data) {
    if (g_opened && name) g_opened->push_back(name);
    return g_findFirst(name, data);
}

// A run reads its own home and nothing else: the player's folders here hold the same save, and nobody may touch them.
void saveDecoyTests() {
    namespace fs = std::filesystem;
    const std::wstring own = scratch(L"savedecoyown"), decoy = scratch(L"savedecoy");
    const std::vector<uint8_t> blob = fakeBlob(5000, 61), gone = fakeBlob(5000, 62);
    SaveKey key{}, onlyThere{};
    saveKeyOf(blob.data(), blob.size(), &key), saveKeyOf(gone.data(), gone.size(), &onlyThere);
    const auto put = [](const std::wstring& home, const wchar_t* version, const std::vector<uint8_t>& bytes) {
        const std::wstring dir = home + L"\\7952987A\\saves\\1\\title\\SARC0015~0123456789abcdef\\" + version;
        fs::create_directories(dir);
        if (FILE* f = _wfopen((dir + L"\\0").c_str(), L"wb")) fwrite(bytes.data(), 1, bytes.size(), f), fclose(f);
    };
    put(own, L"v1", blob);
    for (const wchar_t* at : {L"\\vodka", L"\\victory\\data", L"\\AppData\\Local\\vodka", L"\\AppData\\Local\\victory\\data"})
        put(decoy + at, L"v1", blob), put(decoy + at, L"v2", gone);

    const wchar_t* const names[] = {L"LARP_DATA_DIR", L"DARNER_DATA_DIR", L"VICTORY_HOME", L"LOCALAPPDATA", L"HOMEGUARD_REAL_LOCAL", L"USERPROFILE"};
    std::optional<std::wstring> was[6];
    for (int i = 0; i < 6; i++) {
        wchar_t v[1024];
        if (const DWORD n = GetEnvironmentVariableW(names[i], v, 1024); n && n < 1024) was[i] = v;
        SetEnvironmentVariableW(names[i], i < 3 ? nullptr : decoy.c_str());
    }
    void* const create = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32"), "CreateFileW"));
    void* const find = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32"), "FindFirstFileW"));
    const bool hooked = MH_CreateHook(create, reinterpret_cast<void*>(&createFileSeen), reinterpret_cast<void**>(&g_createFile)) == MH_OK &&
                        MH_CreateHook(find, reinterpret_cast<void*>(&findFirstSeen), reinterpret_cast<void**>(&g_findFirst)) == MH_OK &&
                        MH_EnableHook(create) == MH_OK && MH_EnableHook(find) == MH_OK;
    // where KEY is, and how many opens and listings were under the decoy and under the run's own home
    struct Seen { SavePlace at; int decoy = 0, own = 0; };
    const auto look = [&](const SaveKey& k) {
        Seen r;
        std::vector<std::wstring> opened;
        g_opened = &opened;
        r.at = savePlaceOf(saveHomes(), "SARC0015", k);
        g_opened = nullptr;
        for (auto& o : opened) r.decoy += o.find(decoy + L"\\") != std::wstring::npos, r.own += o.find(own + L"\\") != std::wstring::npos;
        return r;
    };
    // with no home given this process's LOCALAPPDATA is all there is. It also shows that the two hooks see an open.
    Seen r = look(key);
    expect(hooked && r.decoy > 0 && !r.at.own && !r.at.folder.empty(), "save folder: with no home given, LOCALAPPDATA is looked at and is outside");
    SetEnvironmentVariableW(L"LOCALAPPDATA", nullptr);
    r = look(key);
    expect(!r.decoy && r.at.folder.empty(), "save folder: the player's real folder isn't looked at by another name");
    SetEnvironmentVariableW(L"LOCALAPPDATA", decoy.c_str());
    for (int i = 0; i < 3; i++) {  // VICTORY_HOME's saves are in its data folder
        SetEnvironmentVariableW(names[i], own.c_str());
        if (i == 2) put(own + L"\\data", L"v1", blob);
        r = look(key);
        expect(r.at.own && r.own > 0 && !r.decoy, "save folder: a save in the run's own home, and no other folder is opened");
        r = look(onlyThere);
        expect(!r.at.own && r.at.folder.empty() && r.own > 0 && !r.decoy, "save folder: a save that the run's own home doesn't have, and no other folder is opened");
        SetEnvironmentVariableW(names[i], nullptr);
    }
    MH_RemoveHook(create), MH_RemoveHook(find);
    for (int i = 0; i < 6; i++) SetEnvironmentVariableW(names[i], was[i] ? was[i]->c_str() : nullptr);
    std::error_code e;
    fs::remove_all(own, e), fs::remove_all(decoy, e);
}

void saveKeyAndFolderTests() {
    namespace fs = std::filesystem;
    std::vector<uint8_t> blob = fakeBlob(5000, 3), other = blob;
    SaveKey k{}, k2{};
    expect(saveKeyOf(blob.data(), blob.size(), &k) && saveKeyOf(other.data(), other.size(), &k2) && k == k2, "save key: a copy of a save has the same key");
    other[4990] ^= 1;
    expect(saveKeyOf(other.data(), other.size(), &k2) && !(k == k2), "save key: one other byte in the tag, another key");
    other = blob;
    other[0x21] ^= 1;
    expect(saveKeyOf(other.data(), other.size(), &k2) && !(k == k2), "save key: another time, another key");
    expect(!saveKeyOf(blob.data(), 0x170, &k2) && !saveKeyOf(nullptr, 5000, &k2) && !saveKeyOf(blob.data(), size_t(kSaveBlobMax) + 1, &k2),
           "save key: too short, too long and null are refused");

    expect(pathInside(L"C:\\run\\data\\x", L"c:\\RUN\\data") && !pathInside(L"C:\\run\\data2\\x", L"C:\\run\\data") &&
               !pathInside(L"C:\\run\\data", L"C:\\run\\data") && !pathInside(L"C:\\x", L""),
           "save folder: inside means under the folder, not a name that only starts the same");

    const std::wstring top = scratch(L"savehomes"), own = top + L"\\run\\data", real = top + L"\\real\\data";
    const auto put = [&](const std::wstring& home, const wchar_t* version, const std::vector<uint8_t>& bytes) {
        const fs::path dir = fs::path(home) / L"7952987A\\saves\\0009000000000001\\title\\SARC0015~0123456789abcdef" / version;
        std::error_code e;
        fs::create_directories(dir, e);
        FILE* f = _wfopen((dir / L"0").c_str(), L"wb");
        if (f) fwrite(bytes.data(), 1, bytes.size(), f), fclose(f);
        return dir.wstring();
    };
    const std::vector<uint8_t> second = fakeBlob(5000, 9);
    SaveKey kSecond{}, kGone{};
    saveKeyOf(second.data(), second.size(), &kSecond);
    kGone = k;
    kGone.time++;
    const std::vector<SaveHome> homes{{own, L"test", true}};
    put(own, L"v1", second);
    const std::wstring at = put(own, L"v2", blob);
    fs::create_directories(real);
    SavePlace p = savePlaceOf(homes, "SARC0015", k);
    std::error_code e;
    expect(p.own && fs::equivalent(p.folder, at, e), "save folder: found by its key among a save's versions, inside the run's folder");
    p = savePlaceOf(homes, "SARC0015", kGone);
    expect(!p.own && p.folder.empty(), "save folder: a save that is nowhere is not found, and not called inside");
    expect(saveFolderFind(own, "SARC0014", k).empty() && saveFolderFind(own, "..\\*", k).empty() && saveFolderFind(top + L"\\none", "SARC0015", k).empty(),
           "save folder: another slot, a name that is a path and a missing folder find nothing");
    // v<N>.new is the version the layer is still making. It is never opened: an open file stops the layer's rename, and the save
    // is lost.
    const std::vector<uint8_t> next = fakeBlob(5000, 77);
    SaveKey kNext{};
    saveKeyOf(next.data(), next.size(), &kNext);
    const std::wstring staged = put(own, L"v3.new", next);
    put(own, L"v3", second);
    put(own, L"v", next), put(own, L"v3x", next), put(own, L"vold", next);
    expect(saveFolderFind(own, "SARC0015", kNext).empty(), "save folder: only a finished v<N> is looked at, never v3.new");
    {
        const std::wstring away = staged.substr(0, staged.rfind(L'\\')) + L"\\w3";
        std::atomic<bool> stop{false};
        std::atomic<int> renames{0};
        int refused = 0;
        std::thread layer([&] {
            while (!stop) {
                if (MoveFileExW(staged.c_str(), away.c_str(), 0)) {
                    renames++;
                    while (!MoveFileExW(away.c_str(), staged.c_str(), 0) && !stop) Sleep(0);
                } else refused++;
            }
        });
        // until there were enough renames to hit one: a busy PC gives the other thread little time
        const ULONGLONG until = GetTickCount64() + 20000;
        int searches = 0;
        while (searches < 400 || (renames < 200 && GetTickCount64() < until)) saveFolderFind(own, "SARC0015", kGone), searches++;
        stop = true;
        layer.join();
        printf("  save folder: %d renames of v3.new during %d searches, %d refused\n", renames.load(), searches, refused);
        expect(renames >= 200 && refused == 0, "save folder: a search never stops the layer from renaming v3.new");
    }
    const std::vector<uint8_t> third = fakeBlob(6000, 1);
    SaveKey kThird{};
    saveKeyOf(third.data(), third.size(), &kThird);
    put(real, L"v8", third);
    p = savePlaceOf({{real, L"test", false}}, "SARC0015", kThird);
    expect(!p.own && !p.folder.empty(), "save folder: a save in a folder that isn't the run's own is outside");
    fs::remove_all(top, e);

    saveDecoyTests();
}

// The detours over stand-ins for the game's functions.
uint64_t g_saveArgs[4];
int g_saveHookCalls;
uint64_t __fastcall fakeSaveFn(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    g_saveHookCalls++;
    g_saveArgs[0] = a, g_saveArgs[1] = b, g_saveArgs[2] = c, g_saveArgs[3] = d;
    return 0x1122334455667701ull;
}

void allSaveFns(SaveFn f) {
    for (int h = 0; h < kSaveHooks; h++) saveLogOriginalForTest(static_cast<SaveHook>(h), f);
}
uint64_t callSave(SaveHook h, uint64_t a, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0) { return saveLogCallForTest(h, a, b, c, d); }
bool hasLine(const std::vector<std::string>& lines, const char* what) {
    for (auto& l : lines)
        if (l.find(what) != std::string::npos) return true;
    return false;
}

// As the game's writer: it puts the kind, the time and the tag into blob 0 itself, during the call.
std::vector<uint8_t> g_newBlob;
bool g_writerRefuses, g_writingSeen;
uint64_t __fastcall fakeWriter(uint64_t a, uint64_t, uint64_t, uint64_t) {
    g_writingSeen = saveWriting();
    if (g_writerRefuses) return 0;
    uint8_t* blob;
    memcpy(&blob, reinterpret_cast<uint8_t*>(a) + 0x648, 8);
    memcpy(blob, g_newBlob.data(), g_newBlob.size());
    memcpy(blob + 8, reinterpret_cast<uint8_t*>(a) + 0x2B8, 4);
    return 1;
}
// As the system's answer: the state is set, and the game starts on the next save at once.
uint64_t __fastcall fakeAnswer(uint64_t a, uint64_t, uint64_t, uint64_t) {
    uint8_t* o = reinterpret_cast<uint8_t*>(a);
    uint8_t* blob;
    memcpy(&blob, o + 0x648, 8);
    memset(blob, 0xEE, g_newBlob.size());
    memcpy(o + 0x3D8, "SARC0009", 9);
    const uint32_t ok = 5;
    memcpy(o, &ok, 4);
    return 0;
}

// The game's session, as far as the log reads it.
std::vector<uint8_t> fakeSession(uint32_t state, uint8_t saveLoaded) {
    std::vector<uint8_t> s(0x200);
    memcpy(s.data() + 0x7C, &state, 4);
    s[0x1AC] = saveLoaded;
    return s;
}

// A New Game, as the session tells it. Only a story's saves have data.
void enterStory() {
    const std::vector<uint8_t> session = fakeSession(4, 0);
    saveSignalSetForTest(&fakeSaveFn, &fakeSaveFn, nullptr, true);
    saveSignalCallForTest(kSignalTick, reinterpret_cast<uint64_t>(session.data()), 0, 0, 0);
    saveSignalSetForTest(nullptr, nullptr, nullptr, false);
    expect(hasLine(saveLogDrainForTest(), "rule: a story start"), "save log: the test is in a story");
}

void saveWriterTests() {
    enterStory();
    std::vector<uint8_t> object(0x800), blob = fakeBlob(5000, 21);
    g_newBlob = fakeBlob(5000, 22);
    SaveKey stale{}, fresh{};
    saveKeyOf(blob.data(), blob.size(), &stale);
    saveKeyOf(g_newBlob.data(), g_newBlob.size(), &fresh);
    const uint32_t player = 3, story = 1, length = 5000;
    memcpy(blob.data() + 8, &player, 4);  // left by the save before
    const uint8_t* p = blob.data();
    memcpy(object.data() + 0x648, &p, 8);
    memcpy(object.data() + 0x758, &length, 4);
    memcpy(object.data() + 0x2B8, &story, 4);
    memcpy(object.data() + 0x3D8, "SARC0015", 9);
    const uint64_t o = reinterpret_cast<uint64_t>(object.data());
    const SaveFn w = saveLogOriginalForTest(kSaveWrite, &fakeWriter), d = saveLogOriginalForTest(kSaveWritten, &fakeAnswer);

    // The search stays off the disk from the writer's call to the system's answer
    const std::wstring home = scratch(L"savebusy"), dir = home + L"\\7952987A\\saves\\1\\title\\SARC0015~0123456789abcdef\\v1";
    std::error_code e;
    std::filesystem::create_directories(dir, e);
    if (FILE* f = _wfopen((dir + L"\\0").c_str(), L"wb")) fwrite(g_newBlob.data(), 1, g_newBlob.size(), f), fclose(f);
    const std::vector<SaveHome> homes{{home, L"test", true}};
    expect(!saveWriting() && savePlaceOf(homes, "SARC0015", fresh).own, "save folder: found while no save is being written");
    saveLogDrainForTest();
    callSave(kSaveWrite, o);
    SavePlace at = savePlaceOf(homes, "SARC0015", fresh);
    expect(g_writingSeen && saveWriting() && at.cut && !at.own && at.folder.empty(),
           "save folder: not looked for while the game writes a save");
    std::vector<std::string> lines = saveLogDrainForTest();
    expect(hasLine(lines, "write start") && hasLine(lines, "slot SARC0015, kind 1") && hasLine(lines, "rule: this save had no picture") &&
               !hasLine(lines, saveKeyText(stale).c_str()) && !hasLine(lines, saveKeyText(fresh).c_str()),
           "save log: the writer's lines have slot and kind and no key, the old header is never taken for this save's");
    callSave(kSaveWritten, o);
    lines = saveLogDrainForTest();
    expect(hasLine(lines, "written, state 5, slot SARC0015, kind 1") && hasLine(lines, saveKeyText(fresh).c_str()) &&
               hasLine(lines, "its data goes with this key"),
           "save log: the answer's line has the key the writer made, read before the game goes on");
    at = savePlaceOf(homes, "SARC0015", fresh);
    expect(!saveWriting() && !at.cut && at.own, "save folder: looked for again after the system's answer");

    memcpy(object.data() + 0x3D8, "SARC0015", 9);
    g_writerRefuses = true;
    callSave(kSaveWrite, o);
    g_writerRefuses = false;
    expect(!saveWriting() && hasLine(saveLogDrainForTest(), "rule: the write was not handed over"),
           "save log: a write the game didn't hand over drops its data and holds nothing up");
    callSave(kSaveWrite, o);
    saveLogOriginalForTest(kSaveWritten, &fakeSaveFn);
    const uint32_t failed = 1;
    memcpy(object.data(), &failed, 4);
    callSave(kSaveWritten, o);
    expect(!saveWriting() && hasLine(saveLogDrainForTest(), "rule: the write failed"), "save log: a failed write drops its data");
    std::filesystem::remove_all(home, e);
    saveLogOriginalForTest(kSaveWrite, w);
    saveLogOriginalForTest(kSaveWritten, d);
}

// A held autosave is not made, so it takes no picture; the one made at release does.
void saveLogHeldTests() {
    OnScriptThread here;
    allSaveFns(&fakeSaveFn);
    void (*volatile autoCall)(NativeContext*) = &fakeAutosave;
    const auto autosave = [&] {
        uint64_t ret[4] = {};
        NativeContext c{nullptr, ret, 0, 1};
        autoCall(&c);
    };
    std::vector<uint8_t> object(0x800);
    const uint32_t story = 1;
    memcpy(object.data() + 0x2B8, &story, 4);
    memcpy(object.data() + 0x3D8, "SARC0015", 9);
    const uint64_t o = reinterpret_cast<uint64_t>(object.data());
    const auto write = [&] {
        callSave(kSaveWrite, o);
        callSave(kSaveWritten, o);
        return saveLogDrainForTest();
    };
    write();  // uses up what an earlier test left
    saveLogOnForTest(true);
    saveLogTick();
    enterStory();  // only a story has pictures
    g_autoAnswer = 1;
    const int calls = g_autoCalls;
    holdGameSaves(10000);
    autosave();
    std::vector<std::string> lines = saveLogDrainForTest();
    expect(g_autoCalls == calls && hasLine(lines, "autosave native (0, 0) held by a plugin, not made") && !hasLine(lines, "gave"),
           "save log: a held autosave is logged as held");
    expect(hasLine(write(), "rule: this save had no picture"), "save log: a held autosave takes no picture");
    holdGameSaves(0);
    traceTick();
    expect(g_autoCalls == calls + 1 && hasLine(saveLogDrainForTest(), "autosave native (0, 0) gave 1"), "save log: the autosave made at release is logged");
    holdGameSaves(10000);
    autosave();
    holdGameSaves(0);
    traceTick();
    expect(hasLine(write(), "rule: this save goes with its picture"), "save log: and it takes the picture");
    g_autoAnswer = 0;
    autosave();
    expect(hasLine(write(), "rule: this save had no picture"), "save log: a refused autosave takes no picture");
    g_autoAnswer = 1;
    autosave();
    expect(hasLine(write(), "rule: this save goes with its picture"), "save log: one that runs at once does");
    saveLogOnForTest(false);
    watchersDrop();
}

void saveHookTests() {
    // Off or an unknown build: nothing goes in
    const uint32_t build = g_build;
    g_build = 1;
    void* at[kSaveHooks]{};
    expect(saveLogHooked() == 0 && !saveLogFind(at).empty() && !saveLogInstall().empty() && saveLogHooked() == 0,
           "save log: an unknown game build gets no hook");
    saveLogTick();  // off: it must not touch the natives
    g_build = build;

    allSaveFns(&fakeSaveFn);  // once: the four threads below only call
    const auto passes = [&](SaveHook h, uint64_t a) {
        g_saveHookCalls = 0;
        const uint64_t r = saveLogCallForTest(h, a, 0xAAAABBBBCCCCDDDDull, 3, 0xFFFFFFFFFFFFFFFFull);
        return r == 0x1122334455667701ull && g_saveHookCalls == 1 && g_saveArgs[0] == a && g_saveArgs[1] == 0xAAAABBBBCCCCDDDDull &&
               g_saveArgs[2] == 3 && g_saveArgs[3] == 0xFFFFFFFFFFFFFFFFull;
    };
    bool all = true;
    for (int h = 0; h < kSaveHooks; h++) all = passes(static_cast<SaveHook>(h), 0) && passes(static_cast<SaveHook>(h), 0x10) && all;
    expect(all, "save log: every hook calls the game's function once with its arguments and gives its result, even on a bad pointer");
    saveLogDrainForTest();
    enterStory();

    std::vector<uint8_t> object(0x800), blob = fakeBlob(5000, 5);
    const auto dword = [&](uint32_t off, uint32_t v) { memcpy(object.data() + off, &v, 4); };
    const uint8_t* p = blob.data();
    memcpy(object.data() + 0x648, &p, 8);
    memcpy(object.data() + 0x650, &p, 8);
    memcpy(object.data() + 0x3D8, "SARC0015", 9);
    const char* name = "SARC0003";  // a reader has a pointer to the name, a writer the name itself
    memcpy(object.data() + 0x420, &name, 8);
    dword(0x2B8, 1);
    dword(0x758, 5000);
    dword(0, 5);
    const uint64_t o = reinterpret_cast<uint64_t>(object.data());
    const auto has = &hasLine;
    saveLogCallForTest(kSaveWrite, o, 0, 0, 0);
    saveLogCallForTest(kSaveWritten, o, 0, 0, 0);
    SaveKey k{};
    saveKeyOf(blob.data(), blob.size(), &k);
    std::vector<std::string> lines = saveLogDrainForTest();
    expect(has(lines, "write start") && has(lines, "write end, gave") && has(lines, "written, state 5, slot SARC0015, kind 1") &&
               has(lines, saveKeyText(k).c_str()) && has(lines, "rule: this save had no picture"),
           "save log: a write gives its start, its end and the system's answer, with slot, kind and key");
    dword(0, 7);
    saveLogCallForTest(kSaveRead, o, 0, 0, 0);
    lines = saveLogDrainForTest();
    expect(has(lines, "read, state 7, slot SARC0003") && has(lines, "rule: a story save waits"), "save log: a load gives its slot and waits for the story");
    dword(0, 1);
    name = "Player";
    memcpy(object.data() + 0x420, &name, 8);
    saveLogCallForTest(kSaveRead, o, 0, 0, 0);
    expect(!has(saveLogDrainForTest(), "rule:"), "save log: a refused player save leaves the waiting story save alone");
    name = "SARC0003";
    memcpy(object.data() + 0x420, &name, 8);
    saveLogCallForTest(kSaveRead, o, 0, 0, 0);
    expect(has(saveLogDrainForTest(), "rule: a refused read"), "save log: a refused story save changes nothing");
    for (int i = 0; i < 700; i++) saveLogCallForTest(kSaveMemoryFlag, 0, 1, 0, 0);
    lines = saveLogDrainForTest();
    expect(lines.size() == 513 && has(lines, "savelog SETUP: 188 lines were dropped"),
           "save log: a full log drops lines and counts them, it never waits, and the run is SETUP");
    expect(saveNotReadLine("x") == "savelog SETUP: not read, x" && saveNativesLine(3).rfind("savelog SETUP: 3 of 4", 0) == 0 &&
               saveNativesLine(4).rfind("savelog: 4 of 4", 0) == 0,
           "save log: a signal that can't be read or a native that isn't watched is SETUP");
    // The rule at the hooks, from several threads at once: every line comes out whole
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; t++)
        threads.emplace_back([&] { for (int i = 0; i < 100; i++) saveLogCallForTest(kSaveMemoryFlag, 1, 1, 0, 0); });
    for (auto& t : threads) t.join();
    expect(saveLogDrainForTest().size() == 400, "save log: four threads at once, no line lost under the limit");
}

// As the game's reader when the name's owner is gone once the state is set.
uint64_t __fastcall fakeReader(uint64_t a, uint64_t, uint64_t, uint64_t) {
    const uint64_t gone = 0x10;
    const uint32_t ok = 7;
    memcpy(reinterpret_cast<uint8_t*>(a) + 0x420, &gone, 8);
    memcpy(reinterpret_cast<uint8_t*>(a), &ok, 4);
    return 0;
}
uint32_t g_fakeFront;
uint64_t __fastcall fakeNewGame(uint64_t, uint64_t, uint64_t, uint64_t) { return g_fakeFront = 7, 0; }

// What tells a load from a New Game, over stand-ins.
void saveSignalTests() {
    allSaveFns(&fakeSaveFn);
    saveLogDrainForTest();
    const auto set = [](bool front, bool byte) { saveSignalSetForTest(&fakeSaveFn, &fakeSaveFn, front ? &g_fakeFront : nullptr, byte); };
    set(true, true);
    bool all = true;
    for (int w = 0; w < kSaveSignals; w++)
        for (uint64_t a : {uint64_t{0}, uint64_t{0x10}}) {
            g_saveHookCalls = 0;
            const uint64_t got = saveSignalCallForTest(static_cast<SaveSignal>(w), a, 0xAAAABBBBCCCCDDDDull, 3, ~0ull);
            all = all && got == 0x1122334455667701ull && g_saveHookCalls == 1 && g_saveArgs[0] == a &&
                  g_saveArgs[1] == 0xAAAABBBBCCCCDDDDull && g_saveArgs[2] == 3 && g_saveArgs[3] == ~0ull;
        }
    std::vector<std::string> lines = saveLogDrainForTest();
    expect(all && hasLine(lines, "the session can't be read") && !hasLine(lines, "rule:"),
           "save signals: both hooks call the game's function once with its arguments and give its result, even on a bad pointer");

    std::vector<uint8_t> object(0x800), blob = fakeBlob(5000, 31), session;
    const uint8_t* p = blob.data();
    const uint32_t length = 5000;
    std::string slot;
    memcpy(object.data() + 0x650, &p, 8);
    memcpy(object.data() + 0x758, &length, 4);
    const uint64_t o = reinterpret_cast<uint64_t>(object.data());
    const auto read = [&](const char* name) {
        slot = name;
        const char* n = slot.c_str();
        memcpy(object.data() + 0x420, &n, 8);
        saveLogOriginalForTest(kSaveRead, &fakeReader);
        callSave(kSaveRead, o);
        saveLogOriginalForTest(kSaveRead, &fakeSaveFn);
    };
    const auto tick = [&](uint32_t state, uint8_t loaded, uint32_t front) {
        session = fakeSession(state, loaded);
        g_fakeFront = front;
        saveSignalCallForTest(kSignalTick, reinterpret_cast<uint64_t>(session.data()), 0, 0, 0);
        return saveLogDrainForTest();
    };
    SaveKey k{};
    saveKeyOf(blob.data(), blob.size(), &k);
    tick(4, 0, 0);  // uses up what an earlier test left
    read("SARC0004");
    lines = saveLogDrainForTest();
    expect(hasLine(lines, "read, state 7, slot SARC0004, kind 1") && hasLine(lines, saveKeyText(k).c_str()),
           "save log: a read keeps its slot when the caller's name is gone after the call");

    lines = tick(3, 1, 0xB);
    expect(hasLine(lines, "session tick, state 3, save loaded 1, front-end 11 (loading)") && !hasLine(lines, "rule:"),
           "save signals: the session and the front-end are in the line, and only state 4 starts a story");
    expect(tick(3, 1, 0xB).empty(), "save signals: no line while nothing changes");
    lines = tick(4, 1, 0xB);
    expect(hasLine(lines, "state 4, save loaded 1") && hasLine(lines, "rule: a story start, with the last save that was read"),
           "save signals: state 4 with the byte set starts the story with the save that was read");
    tick(7, 0, 0xB);
    expect(hasLine(tick(4, 1, 0xB), "rule: a story start with a save this log never saw"), "save signals: the byte set with no read is said so");
    tick(7, 0, 0xB);
    read("SARC0004");
    saveLogDrainForTest();
    expect(hasLine(tick(3, 0, 0xC), "front-end 12 (the load failed)"), "save signals: a failed load is in the log");
    expect(hasLine(tick(4, 0, 0), "rule: a story start with no save: New Game"), "save signals: state 4 with the byte clear is a New Game");
    tick(7, 0, 0);
    expect(hasLine(tick(4, 1, 0), "never saw"), "save signals: and the save that waited is gone");
    lines = tick(9, 0, 7);
    expect(hasLine(lines, "front-end 7 (New Game)") && hasLine(lines, "rule: a story start with no save: New Game"),
           "save signals: a front-end that goes to 7 is a New Game");
    expect(!hasLine(tick(8, 0, 7), "rule:"), "save signals: once, not at every line while it stays 7");

    set(true, true);
    g_fakeFront = 0;
    saveSignalCallForTest(kSignalNewGame, 2, 0, 0, 0);
    lines = saveLogDrainForTest();
    expect(hasLine(lines, "New Game function (2) called from ") && hasLine(lines, "front-end 0") && !hasLine(lines, "rule:"),
           "save signals: a New Game the game didn't allow starts nothing");
    saveSignalSetForTest(&fakeSaveFn, &fakeNewGame, &g_fakeFront, true);
    saveSignalCallForTest(kSignalNewGame, 0, 0, 0, 0);
    lines = saveLogDrainForTest();
    expect(hasLine(lines, "New Game function (0)") && hasLine(lines, "front-end 7 (New Game)") &&
               hasLine(lines, "rule: a story start with no save"),
           "save signals: one it did allow is a New Game");

    set(false, false);
    lines = tick(4, 1, 7);
    expect(hasLine(lines, "state 4, save loaded not read, front-end not read") && !hasLine(lines, "rule:"),
           "save signals: what isn't where it should be goes unread, and no story start is made up from it");
    saveSignalSetForTest(nullptr, nullptr, nullptr, false);

    saveLogOnForTest(true);
    saveLogReleased(0x22844F89B113115Eull, 1, 1);
    lines = saveLogDrainForTest();
    expect(hasLine(lines, "story flow native (1") && !hasLine(lines, "rule:"), "save signals: the flow native starts nothing, missions call it too");
    saveLogReleased(0x067CE418333A1B8Aull, 1, 1);
    saveLogReleased(0x067CE418333A1B8Aull, 0, 1);
    lines = saveLogDrainForTest();
    expect(hasLine(lines, "retry native (1, 0) gave 1, a checkpoint retry") && hasLine(lines, "retry native (0, 0) gave 1, the mission's start") &&
               hasLine(lines, "rule: a retry: no data until"),
           "save signals: the retry native's line says which copy it puts back, and that no data is known until it is");
    saveLogOnForTest(false);

    const uint32_t build = g_build;
    g_build = 1;
    SaveSignals at;
    const size_t reasons = saveSignalFind(&at).size();
    expect(reasons == 1 && !at.at[0] && !at.at[1] && !at.front && !at.loadByte && saveSignalInstall().size() == 1,
           "save signals: an unknown game build gets no hook and nothing is read");
    g_build = build;
}

// ---- ViceHook's own data file (savedata.cpp) ----

std::string bytesOf(const std::wstring& path) {
    std::ifstream f(std::filesystem::path(path), std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

void saveDataFileTests() {
    namespace fs = std::filesystem;
    using Set = SaveSession::Set;
    std::error_code e;
    const std::wstring root = scratch(L"savedatafile"), dir = root + L"\\ViceHook\\savedata";
    fs::remove_all(root, e);
    fs::create_directories(root, e);
    const auto keyOf = [](uint8_t seed) { SaveKey k{}; const auto b = fakeBlob(5000, seed); saveKeyOf(b.data(), b.size(), &k); return k; };
    const SaveKey k = keyOf(61), other = keyOf(62);
    const Set set{{"mod.a", std::string("\0\xFF\r\n", 4)}, {"mod.b", std::string(SaveSession::kValueMax, 'x')}, {"\xC3\xA9", "1"}};
    Set out{{"old", "x"}};
    const std::string good = saveDataEncode(k, "SARC0015", set);
    expect(saveDataDecode(good, k, &out).empty() && out == set, "save data file: any bytes come back as they were");
    bool all = true;
    for (size_t n = 0; n < good.size(); n++) {
        out = {{"old", "x"}};
        all = all && !saveDataDecode(good.substr(0, n), k, &out).empty() && out.empty();
    }
    expect(all, "save data file: cut short at any byte it gives a reason and no data");
    all = true;
    for (size_t n = 0; n < good.size(); n += n < 300 ? 1 : 97) {
        std::string bad = good;
        bad[n] ^= 0x20;
        out = {{"old", "x"}};
        all = all && !saveDataDecode(bad, k, &out).empty() && out.empty();
    }
    expect(all && !saveDataDecode(good + "x", k, &out).empty(), "save data file: one changed bit or a byte too many does too");
    std::string newer = good;
    newer[4]++;
    expect(saveDataDecode(newer, k, &out).find("newer ViceHook") != std::string::npos && out.empty(), "save data file: a newer version is said so");
    expect(saveDataDecode(good, other, &out) == "it belongs to another save" && out.empty(), "save data file: another save's data is never given");

    out = {{"old", "x"}};
    expect(saveDataRead(dir, k, &out).empty() && out.empty(), "save data file: a save with no file has no data, and that is no error");
    expect(saveDataWrite(dir, k, "SARC0015", set).empty() && saveDataRead(dir, k, &out).empty() && out == set && !fs::exists(saveDataPath(dir, k) + L".tmp"),
           "save data file: written and read back, the folders are made and no .tmp stays");
    // Another save's file under this one's name, as when somebody copies files by hand
    fs::copy_file(saveDataPath(dir, k), saveDataPath(dir, other), e);
    expect(saveDataRead(dir, other, &out) == "it belongs to another save" && out.empty(), "save data file: a file under the wrong name is refused");
    // The .tmp can't be made, then the file can't be replaced
    const std::string before = bytesOf(saveDataPath(dir, k));
    fs::create_directories(saveDataPath(dir, k) + L".tmp", e);
    expect(!saveDataWrite(dir, k, "SARC0015", {{"mod.a", "new"}}).empty() && bytesOf(saveDataPath(dir, k)) == before,
           "save data file: a write that can't start leaves the file as it was");
    fs::remove_all(saveDataPath(dir, k) + L".tmp", e);
    HANDLE held = CreateFileW(saveDataPath(dir, k).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    const std::string why = saveDataWrite(dir, k, "SARC0015", {{"mod.a", "new"}});
    CloseHandle(held);
    expect(held != INVALID_HANDLE_VALUE && !why.empty() && bytesOf(saveDataPath(dir, k)) == before && !fs::exists(saveDataPath(dir, k) + L".tmp"),
           "save data file: a write that can't be put in place leaves the file as it was");
    std::ofstream(fs::path(saveDataPath(dir, k) + L".tmp"), std::ios::binary) << "half";
    expect(saveDataRead(dir, k, &out).empty() && out == set && saveDataWrite(dir, k, "SARC0015", {{"mod.a", "new"}}).empty() &&
               saveDataRead(dir, k, &out).empty() && out == Set{{"mod.a", "new"}},
           "save data file: a .tmp left by a crash is not read, and the next write goes over it");
    fs::remove_all(root, e);
}

uint64_t __fastcall fakeNo(uint64_t, uint64_t, uint64_t, uint64_t) { return 0; }

// The game, as the hooks see it, with ViceHook's files in a scratch folder. LAZY: the file thread is behind until files().
struct FakeGame {
    static constexpr uint64_t kAuto = 0xC558FB942845F764ull, kQueue = 0x25B9A814D864F969ull, kFlow = 0x22844F89B113115Eull,
                              kRetry = 0x067CE418333A1B8Aull;
    std::wstring dir;
    bool lazy;
    std::vector<uint8_t> object = std::vector<uint8_t>(0x800), blob = std::vector<uint8_t>(5000), session;
    std::string slot;
    std::vector<std::string> log;  // everything since the last clear
    explicit FakeGame(const wchar_t* name, bool late = false) : dir(scratch(name)), lazy(late) {
        std::error_code e;
        std::filesystem::remove_all(dir, e);
        allSaveFns(&fakeSaveFn);
        saveLogOriginalForTest(kSaveWrite, &fakeWriter);
        saveSignalSetForTest(&fakeSaveFn, &fakeSaveFn, &g_fakeFront, true);
        saveLogDrainForTest();
        saveLogOnForTest(true);
        saveDataOnForTest(dir);
    }
    ~FakeGame() {
        saveDataOnForTest(L"");
        saveLogOnForTest(false);
        saveSignalSetForTest(nullptr, nullptr, nullptr, false);
        allSaveFns(&fakeSaveFn);
        saveLogDrainForTest();
        std::error_code e;
        std::filesystem::remove_all(dir, e);
    }
    static SaveKey key(uint8_t seed) {
        SaveKey k{};
        const auto b = fakeBlob(5000, seed);
        saveKeyOf(b.data(), b.size(), &k);
        return k;
    }
    void files() { for (auto& l : saveDataRunForTest()) log.push_back(l); }
    void seen() {
        for (auto& l : saveLogDrainForTest()) log.push_back(l);
        if (!lazy) files();
    }
    bool said(const char* what) {  // and forgets the lines
        files();
        const bool has = hasLine(log, what);
        log.clear();
        return has;
    }
    uint64_t prepare(const char* name, uint32_t kind, uint32_t state) {
        slot = name;
        const char* n = slot.c_str();
        const uint8_t* b = blob.data();
        const uint32_t length = 5000;
        memcpy(object.data(), &state, 4);
        memcpy(object.data() + 0x2B8, &kind, 4);
        memcpy(object.data() + 0x3D8, n, slot.size() + 1);
        memcpy(object.data() + 0x420, &n, 8);
        memcpy(object.data() + 0x648, &b, 8);
        memcpy(object.data() + 0x650, &b, 8);
        memcpy(object.data() + 0x758, &length, 4);
        return reinterpret_cast<uint64_t>(object.data());
    }
    void writeStart(const char* name, uint8_t seed, uint32_t kind = 1) {
        g_newBlob = fakeBlob(5000, seed);
        callSave(kSaveWrite, prepare(name, kind, 0));
        seen();
    }
    void writeEnd(bool ok = true) {
        const uint32_t state = ok ? 5 : 1;
        memcpy(object.data(), &state, 4);
        callSave(kSaveWritten, reinterpret_cast<uint64_t>(object.data()));
        seen();
    }
    void write(const char* name, uint8_t seed, uint32_t kind = 1) { writeStart(name, seed, kind), writeEnd(); }
    void read(const char* name, uint8_t seed, uint32_t kind = 1, bool ok = true) {
        blob = fakeBlob(5000, seed);
        memcpy(blob.data() + 8, &kind, 4);
        callSave(kSaveRead, prepare(name, kind, ok ? 7 : 1));
        seen();
    }
    void tick(uint32_t state, uint8_t loaded, uint32_t front = 0) {
        session = fakeSession(state, loaded);
        g_fakeFront = front;
        saveSignalCallForTest(kSignalTick, reinterpret_cast<uint64_t>(session.data()), 0, 0, 0);
        seen();
    }
    void start(uint8_t loaded) { tick(3, loaded), tick(6, loaded), tick(4, loaded), tick(7, 0); }  // as in run 1
    void load(const char* name, uint8_t seed) { read(name, seed), start(1); }
    void native(uint64_t id, uint64_t arg, uint64_t gave) { saveLogReleased(id, arg, gave), seen(); }
    void pause(uint64_t which) { callSave(kSavePause, which), seen(); }
    void memory(uint64_t which, uint64_t done) { callSave(kSaveMemoryFlag, which, done), seen(); }
    void restore(uint64_t which, bool ok = true) {
        saveLogOriginalForTest(kSaveMemoryRestore, ok ? &fakeSaveFn : &fakeNo);
        callSave(kSaveMemoryRestore, which);
        saveLogOriginalForTest(kSaveMemoryRestore, &fakeSaveFn);
        seen();
    }
    int put(const std::string& v) { return files(), saveDataSet("mod", v.data(), static_cast<uint32_t>(v.size())); }
    std::string get() {  // "" none, "#-4" and so on when there is an answer instead
        files();
        char b[64];
        const int n = saveDataGet("mod", b, sizeof(b));
        return n < 0 ? "#" + std::to_string(n) : std::string(b, n);
    }
    std::string kept(uint8_t seed) {  // what the file of that save has
        files();
        SaveSession::Set set;
        const std::string why = saveDataRead(dir, key(seed), &set);
        return !why.empty() ? "#" + why : set.count("mod") ? set["mod"] : "";
    }
    bool hasFile(uint8_t seed) { return files(), std::filesystem::exists(saveDataPath(dir, key(seed))); }
};

// Condition 1: what isn't clearly a load with a known key or a New Game gives no data, and the log says why.
void saveDataUnsureTests() {
    FakeGame g(L"savedataunsure");
    expect(g.get() == "#-4" && g.put("x") == -4, "save data: no data and nothing kept before a story starts");
    g.start(0);
    g.put("one");
    g.write("SARC0001", 1);
    g.start(0);
    g.put("two");
    g.write("SARC0002", 2);
    expect(g.kept(1) == "one" && g.kept(2) == "two", "save data: two saves, each with its own data");

    // Restart Mission: run 1 never saw which way it comes, so any accepted retry ends what is known
    g.load("SARC0001", 1);
    g.log.clear();
    g.native(FakeGame::kRetry, 0, 1);
    expect(g.get() == "#-4" && g.said("rule: a retry: no data until"), "save data: a mission's restart gives no data, and the log says why");
    g.write("SARC0001", 3);
    expect(g.hasFile(3) && hasLine(g.log, "rule: no story's data is known: this save gets none") &&
               g.said("0 names and the mark that older data can't be read kept for SARC0001"),
           "save data: a save made then gets only the mark, and the log says so");
    g.load("SARC0001", 3);
    expect(g.get() == "#-7" && g.said("\"data\": false, \"unreadable\": true}"), "save data: and it says so when it loads");
    g.native(FakeGame::kRetry, 0, 1);
    g.writeStart("SARC0001", 4), g.writeEnd(false);
    expect(!g.hasFile(4) && g.said("rule: the write failed"), "save data: a save made then that the system refused gets no file");
    g.restore(0);
    expect(g.get() == "#-7" && hasLine(g.log, "\"unreadable\": true}") && g.said("a memory save this log never saw is back: no data"),
           "save data: a memory save nobody saw brings no data, and mods hear that some can be missing");
    g.load("SARC0001", 1);
    g.restore(0, false);
    expect(g.get() == "#-4" && g.said("rule: that memory save was not put back"), "save data: a memory save that wasn't put back gives no data");

    // A failed load, from the menu and from a running story
    g.read("SARC0001", 1);
    g.tick(2, 1, 0xC);
    expect(g.said("rule: the load failed: no save waits"), "save data: a failed load is said so");
    g.start(1);
    expect(g.get() == "#-7" && hasLine(g.log, "\"unreadable\": true}") && g.said("a save this log never saw: no data"),
           "save data: a start after a failed load gets no other save's data, and mods hear that some can be missing");
    g.load("SARC0002", 2);
    g.read("SARC0001", 1, 1, false);
    expect(g.get() == "two" && g.said("rule: a refused read"), "save data: a refused read changes nothing in the running story");
    g.start(1);
    expect(g.get() == "#-7", "save data: and no save waits after it, so a start has no data");

    // A read with no story start after it
    g.load("SARC0002", 2);
    g.read("SARC0001", 1);
    g.native(FakeGame::kAuto, 0, 1);
    g.write("SARC0015", 4);
    expect(g.kept(4) == "two", "save data: a save after a read with no start has the running story's data");
    g.start(1);
    expect(g.get() == "#-7" && g.said("never saw"), "save data: and that old read is not used by a later start");
    expect(g.kept(1) == "one" && g.kept(2) == "two", "save data: none of it changed the files");

    // A damaged file, and one of another save under this save's name
    const std::wstring at = saveDataPath(g.dir, FakeGame::key(1));
    std::error_code e;
    std::filesystem::copy_file(saveDataPath(g.dir, FakeGame::key(2)), at, std::filesystem::copy_options::overwrite_existing, e);
    g.load("SARC0001", 1);
    expect(!e && g.get() == "#-7" && g.said("no data, it belongs to another save"), "save data: another save's file gives no data, and the log says why");
    std::filesystem::resize_file(at, 40, e);
    g.load("SARC0001", 1);
    expect(!e && g.get() == "#-7" && g.said("save data: no data, it is"), "save data: nor does a damaged one");
}

// Condition 2: only the last read before state 4 with save loaded 1 counts.
void saveDataReadTests() {
    for (const bool lazy : {false, true}) {
        FakeGame g(L"savedataread", lazy);
        g.start(0), g.put("one"), g.write("SARC0001", 1);
        g.start(0), g.put("two"), g.write("SARC0002", 2);
        g.start(0), g.put("now");
        g.read("SARC0001", 1);
        expect(g.get() == "now", "save data: a read alone changes nothing");
        g.read("SARC0002", 2);
        g.read("SettingsProfileSettings", 50, 2);
        g.read("Player", 51, 3);
        g.tick(2, 1), g.tick(3, 1, 0xB), g.tick(3, 1), g.tick(6, 1);
        char now[8];  // asked without files(), so the lazy pass still has that read's file to come
        expect(saveDataGet("mod", now, 8) == 3 && !memcmp(now, "now", 3), "save data: nor does the way to state 4");
        g.log.clear();
        g.tick(4, 1);
        if (lazy) {
            char b[8];
            expect(saveDataGet("mod", b, 8) == -4 && saveDataSet("mod", "x", 1) == -4, "save data: a story whose file isn't read yet says so");
        }
        expect(g.get() == "two", "save data: state 4 with save loaded 1 takes the last read's");
        expect(g.said("event: {\"new_game\": false, \"slot\": \"SARC0002\", \"data\": true, \"unreadable\": false}"), "save data: story_started comes after the data, with its slot");
        g.tick(4, 1), g.tick(7, 0);
        expect(g.get() == "two", "save data: state 4 counts once");
    }
}

// Conditions 3 and 5: a failed write and a New Game leave the other saves' data as it was.
void saveDataWriteTests() {
    FakeGame g(L"savedatawrite");
    g.start(0), g.put("one"), g.write("SARC0001", 1);
    const std::wstring first = saveDataPath(g.dir, FakeGame::key(1));
    const std::string before = bytesOf(first);
    g.put("two");
    g.log.clear();
    g.writeStart("SARC0001", 2), g.writeEnd(false);
    expect(!g.hasFile(2) && g.said("rule: the write failed"), "save data: a save the system refused gets no file");
    g_writerRefuses = true;
    g.writeStart("SARC0001", 2);
    g_writerRefuses = false;
    expect(!g.hasFile(2) && g.said("rule: the write was not handed over"), "save data: nor one that was not handed over");
    std::error_code e;
    std::filesystem::create_directories(saveDataPath(g.dir, FakeGame::key(3)) + L".tmp", e);
    g.write("SARC0001", 3);
    expect(!g.hasFile(3) && g.said("save data: not kept, the file can't be made"), "save data: a file that can't be written is in the log");
    expect(!before.empty() && bytesOf(first) == before && g.get() == "two", "save data: after each of them the older key's file is the same, byte for byte");
    g.write("SARC0001", 4);
    expect(g.kept(4) == "two" && bytesOf(first) == before, "save data: the next good write has its own file");

    g.log.clear();
    g.start(0);
    expect(g.get().empty() && g.said("event: {\"new_game\": true, \"slot\": \"\", \"data\": false, \"unreadable\": false}"), "save data: New Game starts empty");
    g.write("SARC0001", 5);
    expect(!g.hasFile(5), "save data: a save with no data gets no file");
    g.put("new"), g.write("SARC0001", 6), g.put("");
    expect(g.kept(6) == "new" && bytesOf(first) == before && g.kept(4) == "two", "save data: and New Game changes no other save's file, in the same slot too");
    g.load("SARC0001", 1);
    expect(g.get() == "one", "save data: the first save still loads with its data");
    g.load("SARC0001", 5);
    expect(g.get().empty(), "save data: and the one made without data without");
    // The picture is made when the autosave is asked for, not when it is written
    g.load("SARC0001", 1);
    g.native(FakeGame::kAuto, 0, 1), g.put("later"), g.write("SARC0015", 7);
    g.pause(0), g.put("last"), g.write("SARC0000", 8);
    expect(g.kept(7) == "one" && g.kept(8) == "later", "save data: a save has the data of its picture");
}

// Condition 4, in run 1's order: (0,0), (1,0), (0,1), (1,1), then the retry put number 1 back.
void saveDataMemoryTests() {
    FakeGame g(L"savedatamemory");
    const auto saves = [&] {
        g.start(0);
        g.put("A"), g.memory(0, 0);
        g.put("B"), g.memory(1, 0);
        g.put("C"), g.memory(0, 1);
        g.put("D"), g.memory(1, 1);
        g.put("E");
    };
    saves();
    g.native(FakeGame::kRetry, 1, 1);
    expect(g.get() == "#-4", "save data: no data between the retry and the memory save");
    g.log.clear();
    g.restore(1);
    expect(g.get() == "B" && g.said("rule: the data of that memory save is back"), "save data: memory save 1 has the data as it was at (1,0)");
    g.put("F"), g.restore(1);
    expect(g.get() == "B", "save data: a second retry gives the same");
    g.write("SARC0015", 1);
    expect(g.kept(1) == "B", "save data: and a save after it has that data");
    g.restore(0);
    expect(g.get() == "A", "save data: memory save 0 has the data as it was at (0,0)");
    saves();
    g.memory(1, 0);  // writes over number 1 and never ends
    g.restore(1);
    expect(g.get() == "#-7", "save data: a memory save that never ended brings no data, not the older one's");
    g.restore(0);
    expect(g.get() == "A" && saveDataGet("other", nullptr, 0) == 0, "save data: and one that did end, put back after it, is whole again");
    saves();
    g.native(FakeGame::kRetry, 1, 0);
    expect(g.get() == "E", "save data: a refused retry changes nothing");
    g.start(0), g.restore(1);
    expect(g.get() == "#-7", "save data: a memory save of the story before brings no data");
}

// Condition 6: run 1's log (b64r1-caeaddd), line by line. A mod changes its data in between.
void saveDataRun1Tests() {
    for (const bool lazy : {false, true}) {
        FakeGame g(L"savedatarun1", lazy);
        constexpr uint8_t dfa7 = 1, fd6d = 2, k512c = 3, cdff = 4, k6183 = 5, ef5b = 6;  // the story saves' keys
        g.read("Player", 40, 3), g.read("SettingsProfileSettings", 41, 2);             // 1, 2
        g.read("SARC0015", dfa7);                                                      // 3
        g.tick(0, 0), g.tick(1, 0), g.tick(2, 0), g.tick(2, 0, 10);                    // 4 to 7
        g.read("SARC0015", dfa7);                                                      // 8
        g.tick(2, 1), g.tick(3, 1, 11), g.tick(3, 1), g.tick(6, 1);                    // 9 to 12
        expect(g.get() == "#-4", "run 1 replayed: no data before the first story start");
        g.tick(4, 1), g.tick(7, 0);                                                    // 13, 14
        expect(g.get().empty(), "run 1 replayed: a save made before ViceHook kept data loads empty");
        g.write("Player", 42, 3);                                                      // 15 to 17
        g.put("a"), g.native(FakeGame::kAuto, 0, 1), g.put("b");                       // 18
        g.write("SARC0015", fd6d);                                                     // 19 to 21
        g.native(FakeGame::kAuto, 0, 1), g.put("c"), g.write("SARC0015", k512c);       // 22 to 25
        g.put("d"), g.write("SARC0015", cdff);                                         // 26 to 28, no picture
        g.put("e"), g.native(FakeGame::kAuto, 0, 1), g.put("f"), g.write("SARC0015", k6183);  // 29 to 32
        g.pause(0), g.put("g"), g.write("SARC0000", ef5b);                             // 33 to 37
        g.put("h"), g.pause(1), g.pause(1);                                            // 38 to 41
        expect(g.kept(fd6d) == "a" && g.kept(k512c) == "b" && g.kept(cdff) == "d" && g.kept(k6183) == "e" && g.kept(ef5b) == "f" && !g.hasFile(dfa7),
               "run 1 replayed: each save has the data of its own picture, the one with no picture what was there");
        g.tick(0, 0), g.tick(1, 0), g.tick(2, 0), g.tick(2, 0, 10);                    // 42 to 45
        g.read("SARC0000", ef5b);                                                      // 46
        g.tick(2, 1), g.tick(3, 1, 11), g.tick(3, 1), g.tick(6, 1);                    // 47 to 50
        g.log.clear();
        g.tick(4, 1), g.native(FakeGame::kFlow, 0, 1), g.tick(7, 0), g.native(FakeGame::kFlow, 1, 1);  // 51 to 54
        expect(g.get() == "f" && g.said("\"slot\": \"SARC0000\", \"data\": true"), "run 1 replayed: the load in the running story has the pause save's data");
        g.write("Player", 43, 3);                                                      // 56 to 58
        g.put("i"), g.memory(0, 0), g.native(FakeGame::kQueue, 0, 1);                  // 59, 60
        g.put("j"), g.memory(1, 0), g.native(FakeGame::kQueue, 1, 1);                  // 61, 62
        g.native(FakeGame::kQueue, 0, 0), g.native(FakeGame::kQueue, 1, 0);            // 63, 64
        g.put("k"), g.memory(0, 1), g.put("l"), g.memory(1, 1), g.put("m");            // 65, 66
        g.native(FakeGame::kRetry, 1, 1), g.restore(1);                                // 67 to 69
        expect(g.get() == "j", "run 1 replayed: the retry puts back the data memory save 1 was made with");
        g.tick(0, 0), g.tick(1, 0), g.tick(3, 0), g.tick(6, 0);                        // 70 to 73
        g.log.clear();
        g.tick(4, 0), g.native(FakeGame::kFlow, 0, 0), g.tick(7, 0), g.native(FakeGame::kFlow, 1, 0);  // 74 to 77
        expect(g.get().empty() && g.said("\"new_game\": true"), "run 1 replayed: New Game is empty");
        g.memory(0, 0), g.native(FakeGame::kQueue, 0, 1), g.memory(1, 0), g.native(FakeGame::kQueue, 1, 1);  // 78 to 81
        g.memory(0, 1), g.memory(1, 1), g.write("Player", 44, 3);                      // 82 to 86
        const std::pair<uint8_t, const char*> all[] = {{dfa7, ""}, {fd6d, "a"}, {k512c, "b"}, {cdff, "d"}, {k6183, "e"}, {ef5b, "f"}};
        bool same = true;
        for (auto& [seed, data] : all) g.load("SARC0015", seed), same = same && g.get() == data;
        expect(same, "run 1 replayed: at the end every save still loads with its own data");
    }
}

void saveDataCallTests() {
    char b[8] = {};
    expect(saveDataSet("mod", "x", 1) == 0 && saveDataGet("mod", b, 8) == -5, "save data calls: switched off, set and get say so");
    FakeGame g(L"savedatacalls");
    g.start(0);
    const std::string big(SaveSession::kValueMax + 1, 'x');
    const uint32_t most = SaveSession::kValueMax;
    expect(saveDataSet(nullptr, "x", 1) == -1 && saveDataSet("", "x", 1) == -1 && saveDataSet(std::string(65, 'n').c_str(), "x", 1) == -1 &&
               saveDataSet("\xFF", "x", 1) == -1 && saveDataSet("mod", nullptr, 1) == -1 && saveDataGet("", b, 8) == -1,
           "save data calls: a bad name or no bytes is refused");
    expect(saveDataSet(std::string(64, 'n').c_str(), "x", 1) == 1 && saveDataSet("mod", big.data(), most) == 1 &&
               saveDataSet("mod", big.data(), most + 1) == -2 && saveDataGet("mod", nullptr, 0) == static_cast<int>(most),
           "save data calls: the longest name and value fit, one more byte doesn't and the old value stays");
    b[4] = 'z';
    expect(saveDataGet("mod", b, 4) == static_cast<int>(most) && b[3] == 'x' && b[4] == 'z', "save data calls: a small buffer isn't written past");
    int r = 1, n = 2;
    for (; r == 1 && n < 40; n++) r = saveDataSet(("n" + std::to_string(n)).c_str(), big.data(), most);
    expect(r == -6 && n == 17, "save data calls: the total stops at 256 KB");
    g.start(0);
    for (n = 0, r = 1; r == 1 && n < 200; n++) r = saveDataSet(("n" + std::to_string(n)).c_str(), "x", 1);
    expect(r == -3 && n == 129 && saveDataSet("n5", "y", 1) == 1 && saveDataSet("n5", nullptr, 0) == 1 && saveDataSet("new", "x", 1) == 1,
           "save data calls: 128 names, an old one can still change and a removed one makes room");
    std::atomic<int> bad{0};
    std::vector<std::thread> threads;
    g.start(0);
    for (int t = 0; t < 8; t++)
        threads.emplace_back([&bad, t] {
            const std::string name = "t" + std::to_string(t);
            for (uint32_t i = 0; i < 2000; i++) {
                uint32_t got = 0;
                if (saveDataSet(name.c_str(), &i, 4) != 1 || saveDataGet(name.c_str(), &got, 4) != 4 || got != i) bad++;
            }
        });
    for (auto& t : threads) t.join();
    expect(!bad, "save data calls: eight threads at once, each reads what it set");
}

// The gate: from a story start or a restore until story_started gets to the handlers, a value set for the story before
// is refused. It opens with no subscriber and with a full queue too.
struct ToldGot {
    std::string json;
    int set = 99, count = 0;
};
void onStoryStarted(const char*, const char* json, void* ctx) {
    auto* t = static_cast<ToldGot*>(ctx);
    t->json = json, t->count++;
    t->set = saveDataSet("mod", "new", 3);
}
void saveDataToldTests() {
    HMODULE a = reinterpret_cast<HMODULE>(0x1000);
    FakeGame g(L"savedatatold", true);
    const auto set = [](const char* v) { return saveDataSet("mod", v, static_cast<uint32_t>(strlen(v))); };
    const auto value = [] {
        char b[64];
        const int n = saveDataGet("mod", b, sizeof(b));
        return n < 0 ? "#" + std::to_string(n) : std::string(b, n);
    };
    g.start(0);
    expect(set("old") == -4, "save data: no set before the start's event is out");
    saveDataRunForTest(true);
    expect(set("one") == 1 && value() == "one", "save data: with no subscriber it opens by itself");
    g.write("SARC0001", 1);
    saveDataRunForTest(true);

    ToldGot got;
    eventSubscribe(a, "story_started", onStoryStarted, &got);
    g.load("SARC0001", 1);
    expect(set("old") == -4 && value() == "#-4", "save data: a mod that still holds the old value can't set it in the loaded story");
    saveDataRunForTest(true);
    expect(set("old") == -4 && value() == "one" && !got.count, "save data: not while story_started waits either, and the save's value is there to read");
    eventsTick(false);
    expect(got.count == 1 && got.set == 1 && value() == "new" &&
               got.json == "{\"new_game\": false, \"slot\": \"SARC0001\", \"data\": true, \"unreadable\": false}",
           "save data: a story_started handler can set");

    set("A"), g.memory(0, 0), g.memory(0, 1), set("B");
    g.restore(0);
    expect(set("B") == -4, "save data: no set after a memory save is put back");
    saveDataRunForTest(true);
    expect(set("B") == -4 && value() == "A", "save data: nor while its event waits");
    eventsTick(false);
    expect(got.count == 2 && got.set == 1 && set("C") == 1, "save data: its handler can set, and everyone after it");

    g.start(0);
    saveDataRunForTest(true);
    g.start(0);
    eventsTick(false);
    expect(got.count == 3 && got.set == -4 && set("old") == -4, "save data: an older story's event doesn't open the newer story");
    saveDataRunForTest(true);
    eventsTick(false);
    expect(got.count == 4 && got.set == 1, "save data: its own event does");

    int queued = 0;
    while (queued < 5000 && eventEmit("filler", "{}")) queued++;
    g.start(0);
    expect(set("old") == -4, "save data: still shut after a start with a full event queue");
    saveDataRunForTest(true);
    expect(queued == 1024 && set("x") == 1, "save data: an event the full queue doesn't take opens it at once");
    eventsTick(false);
    expect(got.count == 4, "save data: and no handler heard of that one");
    eventsDrop(a);
}

// Another program has the file open: a few tries, then the mod hears that there is data it can't read.
void saveDataHeldTests() {
    FakeGame g(L"savedataheld");
    const auto hold = [&] {
        return CreateFileW(saveDataPath(g.dir, FakeGame::key(1)).c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    };
    const auto soon = [](HANDLE h) { return std::thread([h] { Sleep(50), CloseHandle(h); }); };  // the tries go on for 400
    g.start(0), g.put("one"), g.write("SARC0001", 1);
    expect(g.kept(1) == "one", "save data: the file to hold is there");

    HANDLE h = hold();
    std::thread t = soon(h);
    g.load("SARC0001", 1);
    expect(h != INVALID_HANDLE_VALUE && g.get() == "one", "save data: a file that is held for a moment is still read");
    t.join();
    g.log.clear();
    h = hold();
    g.load("SARC0001", 1);
    expect(h != INVALID_HANDLE_VALUE && g.get() == "#-7", "save data: a file that stays held is told from no data");
    expect(hasLine(g.log, "\"unreadable\": true}") && g.said("save data: no data, it can't be opened"),
           "save data: story_started and the log say so too");
    CloseHandle(h);
    char b[8];
    expect(g.put("two") == 1 && g.get() == "two" && saveDataGet("other", b, 8) == -7,
           "save data: what is set after that reads back, other names are still unreadable");
    g.start(0);
    expect(g.get().empty() && g.said("\"unreadable\": false}"), "save data: the next story starts without it");

    g.load("SARC0001", 1), g.put("two");
    h = hold();
    t = soon(h);
    g.write("SARC0001", 1);
    expect(h != INVALID_HANDLE_VALUE && g.said("1 names kept for SARC0001"), "save data: a file that is held for a moment is still written");
    t.join();
    expect(g.kept(1) == "two", "save data: with the new data");
    g.put("three");
    h = hold();
    g.write("SARC0001", 1);
    expect(h != INVALID_HANDLE_VALUE && g.said("save data: not kept, "), "save data: a write to a file that stays held fails, and the log says so");
    CloseHandle(h);
    expect(g.kept(1) == "two", "save data: and the data that was there stays");
}

// Data that couldn't be read stays known: in the story, in each save made from it and after those load.
void saveDataMarkTests() {
    FakeGame g(L"savedatamark");
    const auto other = [&] { return g.files(), saveDataGet("other", nullptr, 0); };  // a second mod, which sets nothing
    const auto loadHeld = [&] {
        HANDLE h = CreateFileW(saveDataPath(g.dir, FakeGame::key(1)).c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        g.load("SARC0001", 1);
        const bool unread = h != INVALID_HANDLE_VALUE && g.get() == "#-7";
        CloseHandle(h);
        g.log.clear();
        return unread;
    };
    g.start(0), g.put("one"), g.write("SARC0001", 1);

    expect(loadHeld(), "save data: a story whose data can't be read");
    g.write("SARC0002", 2);
    expect(g.hasFile(2) && g.said("0 names and the mark that older data can't be read kept for SARC0002"),
           "save data: a save made from it keeps that, with nothing set");
    g.load("SARC0002", 2);
    expect(g.get() == "#-7" && g.said("\"data\": false, \"unreadable\": true}"), "save data: and says so when it loads");
    expect(g.put("") == 1 && g.get() == "#-7", "save data: removing a name doesn't change that");
    expect(g.put("two") == 1 && g.get() == "two" && other() == -7, "save data: one mod's value doesn't hide it from another mod");
    g.write("SARC0003", 3);
    g.load("SARC0003", 3);
    expect(g.get() == "two" && other() == -7, "save data: the next save has the value and still says so");
    g.write("SARC0004", 4);
    g.load("SARC0004", 4);
    expect(g.get() == "two" && other() == -7, "save data: and the one after that");

    expect(loadHeld(), "save data: unreadable once more");
    g.native(FakeGame::kAuto, 0, 1);
    g.write("SARC0015", 5);
    g.load("SARC0015", 5);
    expect(g.get() == "#-7", "save data: an autosave with its picture says so too");
    g.put("before"), g.memory(0, 0), g.memory(0, 1), g.put("after");
    g.native(FakeGame::kRetry, 0, 1);
    g.restore(0);
    expect(g.get() == "before" && other() == -7, "save data: a retry brings the value back and still says so");
    g.write("SARC0006", 6);
    g.native(FakeGame::kRetry, 0, 1);
    g.restore(1);
    expect(g.get() == "#-7", "save data: so does a memory save nobody saw");
    g.load("SARC0006", 6);
    expect(g.get() == "before" && other() == -7, "save data: and a save made after a retry");

    g.start(0);
    expect(g.get().empty() && other() == 0, "save data: a New Game starts without it");
    g.write("SARC0007", 7);
    expect(!g.hasFile(7), "save data: and its save has no mark");
    g.load("SARC0001", 1);
    expect(g.get() == "one" && other() == 0 && g.said("\"unreadable\": false}"), "save data: the first file was never touched and reads again");

    {
        FakeGame late(L"savedatamarklate", true);  // the file thread runs only when the test looks
        late.start(0), late.put("one"), late.write("SARC0001", 1), late.files();
        late.load("SARC0001", 1);
        late.write("SARC0002", 2);  // the story runs, its file isn't read yet
        expect(late.get() == "one" && late.hasFile(2) && late.kept(1) == "one", "save data: a save made before the story's file was read gets the mark");
        late.load("SARC0002", 2);
        expect(late.get() == "#-7", "save data: and says so when it loads");
        late.load("SARC0001", 1);
        late.memory(0, 0), late.memory(0, 1);  // its file isn't read yet
        expect(late.get() == "one", "save data: a story whose file is read after a memory save has its data");
        late.native(FakeGame::kRetry, 0, 1);
        late.restore(0);
        expect(late.get() == "#-7", "save data: a retry to that memory save says its data isn't known");
    }

    SaveSession s;  // the file thread is late: the story starts before the marked file was read
    const uint32_t read = s.loaded(true);
    s.start(true);
    s.data(read, {{SaveSession::kLost, "1"}, {"a", "b"}});
    expect(s.unreadable() && s.current() == SaveSession::Set{{"a", "b"}}, "save data: a mark that comes after the start counts too");
}

// A write that starts while another waits for its answer: a line, and the first one gets no data.
void saveDataLostTests() {
    FakeGame g(L"savedatalost");
    const char* const first = "the story save before this one was never answered: it gets no data.";
    g.start(0), g.put("one");
    g.writeStart("SARC0001", 1);
    g.log.clear();
    g.writeStart("SARC0002", 2);
    expect(hasLine(g.log, first) && g.said("This save had no picture"), "save data: a write that starts while another waits is in the log");
    g.writeEnd();
    expect(!g.hasFile(1) && g.kept(2) == "one", "save data: the first has no data, the second has its own");
    g.writeStart("SARC0003", 3);
    g.native(FakeGame::kAuto, 0, 1);
    g.log.clear();
    g.writeStart("SARC0015", 4);
    expect(hasLine(g.log, first) && g.said("This save goes with its picture"), "save data: the same when the second one has a picture");
    g.native(FakeGame::kRetry, 1, 1);
    g.log.clear();
    g.writeStart("SARC0005", 5);
    expect(hasLine(g.log, first) && g.said("No story's data is known: this save gets none"), "save data: and when no story's data is known");
    g.writeEnd();
    expect(!g.hasFile(3) && !g.hasFile(4) && g.hasFile(5), "save data: only the last of those has a file");
    g.load("SARC0005", 5);
    expect(g.get() == "#-7", "save data: with the mark that older data can't be read");
}

// Volatile, so the linker doesn't fold the two into one function
volatile int g_flowCalls, g_retryCalls;
__declspec(noinline) void fakeFlow(NativeContext* c) { g_flowCalls = g_flowCalls + 1, c->ret[0] = 1; }
__declspec(noinline) void fakeRetry(NativeContext* c) { g_retryCalls = g_retryCalls + 2, c->ret[0] = 1; }

// Data needs all 4 natives watched. "Still starting" until the first look, and again after a plugin reload.
void saveDataNativesTests() {
    OnScriptThread here;
    FakeGame g(L"savedatanatives");
    char b[8];
    const auto answers = [&](int set, int get) { return saveDataSet("mod", "x", 1) == set && saveDataGet("mod", b, 8) == get; };
    uint64_t last = 0;
    const auto logged = [&](const char* what) {
        std::vector<std::pair<uint64_t, std::string>> lines;
        const uint64_t from = last;
        last = logHistory(from, &lines);
        int n = 0;
        for (auto& l : lines) n += l.second.find(what) != std::string::npos;
        return n;
    };
    logged("");
    g.start(0);
    saveLogWatchAgain();
    expect(answers(-4, -4), "save data: before the first look it is still starting");
    saveLogTick();
    expect(answers(0, -5) && logged("save data: off, 2 of 4 natives watched") == 1, "save data: with 2 of the 4 natives it is off, and one line says so");
    saveLogWatchAgain(), saveLogTick();
    expect(answers(0, -5) && !logged("save data: "), "save data: that line comes once");
    g_natives[FakeGame::kFlow] = reinterpret_cast<void*>(&fakeFlow);
    g_natives[FakeGame::kRetry] = reinterpret_cast<void*>(&fakeRetry);
    saveLogWatchAgain(), saveLogTick();
    expect(answers(1, 1) && logged("save data: on (ViceHook.ini [saves] mod_data=1), the files go in ") == 1, "save data: with all 4 it is on, and one line says where the files go");
    watchersDrop();
    expect(answers(-4, -4), "save data: a plugin reload drops the watches, and it is starting again");
    saveLogTick();
    expect(answers(1, 1) && !logged("save data: "), "save data: the first tick after it watches them again, with no new line");
    watchersDrop();
    g_natives.erase(FakeGame::kFlow);
    g_natives.erase(FakeGame::kRetry);
}

// An unknown game build, from ViceHook's own start: the answers are "not available", no hook goes in, one line says why.
void saveDataUnknownBuildTests() {
    std::vector<std::pair<uint64_t, std::string>> lines;
    const uint64_t before = logHistory(0, &lines);
    const std::wstring dir = scratch(L"savedataunknown");
    const uint32_t build = g_build;
    g_build = 1;
    saveLogStart(false, dir);
    char b[8];
    expect(saveDataSet("mod", "x", 1) == 0 && saveDataGet("mod", b, 8) == -5, "save data: on an unknown build set and get say it is not available");
    g_build = build;
    lines.clear();
    logHistory(before, &lines);
    int off = 0;
    for (auto& l : lines) off += l.second.find("save data: off, ") != std::string::npos;
    std::error_code e;
    expect(!saveLogHooked() && off == 1 && (!std::filesystem::exists(dir, e) || std::filesystem::is_empty(dir, e)),
           "save data: no hook, no file, and one line with the reason");
}

// The line on a save's folder: what makes a run SETUP, and what doesn't.
void saveFolderLineTests() {
    namespace fs = std::filesystem;
    allSaveFns(&fakeSaveFn);
    saveLogDrainForTest();
    const std::wstring own = scratch(L"savelineown"), other = scratch(L"savelineother");
    std::vector<SaveHome> homes{{own, L"test", true}};
    std::vector<uint8_t> first = fakeBlob(5000, 41), second = fakeBlob(5000, 42), object(0x800);
    std::error_code e;
    std::wstring slot = L"SARC0015";
    const auto put = [&](const std::wstring& home, const std::vector<uint8_t>* blob) {  // null: no save there
        const std::wstring title = home + L"\\7952987A\\saves\\1\\title", dir = title + L"\\" + slot + L"~0123456789abcdef\\v1";
        fs::remove_all(title, e);
        if (!blob) return;
        fs::create_directories(dir, e);
        if (FILE* f = _wfopen((dir + L"\\0").c_str(), L"wb")) fwrite(blob->data(), 1, blob->size(), f), fclose(f);
    };
    const uint32_t length = 5000, story = 1;
    const char* name = "SARC0015";
    memcpy(object.data() + 0x758, &length, 4);
    memcpy(object.data() + 0x2B8, &story, 4);
    memcpy(object.data() + 0x3D8, "SARC0015", 9);
    memcpy(object.data() + 0x420, &name, 8);
    const uint64_t o = reinterpret_cast<uint64_t>(object.data());
    const auto use = [&](const std::vector<uint8_t>& blob, uint32_t state) {
        const uint8_t* p = blob.data();
        memcpy(object.data() + 0x648, &p, 8);
        memcpy(object.data() + 0x650, &p, 8);
        memcpy(object.data(), &state, 4);
    };
    const auto write = [&](const std::vector<uint8_t>& blob) { use(blob, 5), callSave(kSaveWrite, o), callSave(kSaveWritten, o); };
    const auto read = [&](const std::vector<uint8_t>& blob) { use(blob, 7), callSave(kSaveRead, o); };
    // THEN runs once, between the call and the look at the folders, as the game does when it goes on
    const auto look = [&](const std::function<void()>& then = {}) {
        bool done = !then;
        return saveLogDrainForTest(&homes, [&] { if (!done) done = true, then(); });
    };
    put(own, &first), put(other, nullptr);
    read(first);
    std::vector<std::string> lines = look();
    expect(hasLine(lines, "folder, inside the run's") && !hasLine(lines, "SETUP"), "save folder line: a read from the run's folder is fine");
    homes = {{other, L"no home was given", false}};
    put(other, &first);
    for (const bool reads : {true, false}) {
        reads ? read(first) : write(first);
        lines = look();
        expect(hasLine(lines, "savelog SETUP:") && hasLine(lines, "SARC0015 is outside the run's save folder"),
               "save folder line: a save outside the run's folder is SETUP, read or written");
    }
    homes = {{own, L"test", true}};
    const auto again = [&] { put(own, &second), write(second); };
    put(own, &first);
    write(first);
    lines = look(again);
    expect(hasLine(lines, "no folder has this save any more, the slot was written again since") && !hasLine(lines, "SETUP"),
           "save folder line: a save that a newer one replaced is not SETUP");
    put(own, nullptr);
    write(first);
    expect(hasLine(look(), "savelog SETUP:"), "save folder line: a save in no folder is SETUP");
    write(first);
    lines = look([&] {
        saveLogOriginalForTest(kSaveWrite, &fakeWriter);
        g_writerRefuses = true;
        callSave(kSaveWrite, o);
        g_writerRefuses = false;
        saveLogOriginalForTest(kSaveWrite, &fakeSaveFn);
    });
    expect(hasLine(lines, "savelog SETUP:") && !hasLine(lines, "written again"), "save folder line: a write the game didn't hand over is no newer save");
    // The player's and the settings' saves are counted too, each by itself
    const auto named = [&](const char* n) { slot.assign(n, n + strlen(n)), memcpy(object.data() + 0x3D8, n, strlen(n) + 1); };
    for (const char* n : {"Player", "SettingsProfileSettings"}) {
        named(n);
        put(own, &first);
        write(first);
        lines = look(again);
        expect(hasLine(lines, "the slot was written again since") && !hasLine(lines, "SETUP"),
               "save folder line: a player or settings save that a newer one replaced is not SETUP");
        put(own, nullptr);
        write(first);
        const std::string both[] = {n, n[0] == 'P' ? "SettingsProfileSettings" : "Player"};
        lines = look([&] { named(both[1].c_str()), write(second), named(n); });
        expect(hasLine(lines, (both[0] + ": no folder with this save was found").c_str()) && hasLine(lines, "savelog SETUP:") && !hasLine(lines, "written again"),
               "save folder line: a write to the other one of them doesn't hide a missing save");
        // the same write does count for the slot it went to
        named(both[1].c_str());
        write(first);
        named(n);
        lines = look([&] { named(both[1].c_str()), write(second), named(n); });
        expect(hasLine(lines, (both[1] + ": no folder has this save any more, the slot was written again since").c_str()),
               "save folder line: that write is counted for its own slot");
    }
    fs::remove_all(own, e), fs::remove_all(other, e);
}

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps every line before it
    if (argc >= 3 && wcscmp(argv[1], L"--report") == 0)
        return report(argv[2], argc >= 4 ? argv[3] : L"data\\natives-1794606036.json", argc >= 5 ? argv[4] : nullptr);
    buildTests();
    hookIniTests();
    consoleKeyTests();
    parserTests();
    offThreadTests();
    tracerTests();
    saveHoldTests();
    saveSessionTests();    saveKeyAndFolderTests();    saveHookTests();    saveWriterTests();    saveLogHeldTests();
    saveSignalTests();
    saveDataFileTests();    saveDataUnsureTests();    saveDataReadTests();    saveDataWriteTests();    saveDataMemoryTests();
    saveDataRun1Tests();    saveDataCallTests();
    saveDataToldTests();    saveDataHeldTests();    saveDataMarkTests();    saveDataLostTests();    saveDataNativesTests();    saveDataUnknownBuildTests();
    saveFolderLineTests();
    inputTests();    padSpreadTests();    cutoffTests();    markerThreadTests();    wheelRemoveTests();
    eventTests();
    memoryTests();
    pipeTests();
    keyClaimTests();
    inputOwnerTests();
    radioTuneTests();
    padHoldTests();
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
    // Before any search (or after one that found nothing) every feature that needs an engine pattern is off, and says
    // which pattern.
    expect(patternNeed({P_PIN, P_UNPIN}) == "off: engine pattern pin, unpin not found in this game (see ViceHook.log)",
           "no patterns resolved: spawning and pin are off, with the reason");
    {
        char pats[256];
        getPatterns(pats, sizeof(pats));
        expect(std::string(pats).rfind("0 of 136 engine patterns resolved; not found: pin, unpin, script_call", 0) == 0, pats);
    }
    {  // text labels with the game's text lookup not found: refused, nothing read, nothing hooked
        char text[16] = "x";
        expect(!textLabelSet(0x2226FB22, "Settings") && textLabelGet(0x2226FB22, text, sizeof(text)) == 0 && !text[0] &&
                   textLabelAsked(0x2226FB22) == 0,
               "text labels: off until text_lookup and text_of_label are found");
        expect(!textLabelSet(0, "x") && !textLabelSet(0x2226FB22, nullptr), "text labels: no label 0, no null text");
    }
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
        expect(v5c == tex && v54 == bg, "B43: the record's tail picture (the pause map's) swapped for the mod's texture too, the background kept");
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
    if (argc >= 2) {
        // #87: under a layer the first scan can be of the layer's own exe, before the game is mapped. That scan maps
        // the exe's file; the game's scan must map the game's file, not read the game's offsets in the exe's
        g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        const size_t own = scanNatives();
        printf("  #87: this exe first: %zu natives\n", own);
        {
            const uint32_t build = g_build;
            g_build = 1794606036;
            SaveSignals at;
            const std::vector<std::string> why = saveSignalFind(&at);  // the right build, but not the game's bytes
            g_build = build;
            expect(why.size() == 5 && !at.at[0] && !at.at[1] && !at.front && !at.loadByte,
                   "save signals: bytes that don't match go unread, with a reason for each part");
        }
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
        void* saves[kSaveHooks]{};
        // As in game, the build is the exe's own time stamp: the search refuses a build ViceHook doesn't know
        const uint32_t wasBuild = g_build;
        g_build = reinterpret_cast<IMAGE_NT_HEADERS*>(g_base + reinterpret_cast<IMAGE_DOS_HEADER*>(g_base)->e_lfanew)->FileHeader.TimeDateStamp;
        const std::string why = saveLogFind(saves);
        SaveSignals signals;
        const std::vector<std::string> unread = saveSignalFind(&signals);
        for (auto& w : unread) printf("  save signals: %s\n", w.c_str());
        expect(unread.empty() && signals.at[0] && signals.at[1] && signals.loadByte &&
                   reinterpret_cast<const uint8_t*>(signals.front) == g_base + 0x98F828C,
               "save signals: the tick, New Game, the save-loaded byte and the front-end's state are where build 1.0.2.1 has them");
        // One byte off in this mapped copy: only the part it belongs to goes unread
        const auto without = [&](uint32_t rva, SaveSignals* left) {
            DWORD was;
            if (!writableCopy(g_base + rva, 1, &was)) return std::vector<std::string>{};
            g_base[rva] ^= 0xFF;
            std::vector<std::string> said = saveSignalFind(left);
            g_base[rva] ^= 0xFF;
            VirtualProtect(g_base + rva, 1, was, &was);
            return said;
        };
        SaveSignals left;
        expect(without(0x21B9B90, &left).size() == 1 && left.at[kSignalTick] && !left.at[kSignalNewGame] && left.front && left.loadByte,
               "save signals: a changed New Game function goes unread alone");
        expect(without(0x1AC7760, &left).size() == 1 && left.at[kSignalTick] && left.at[kSignalNewGame] && !left.front && left.loadByte,
               "save signals: a changed front-end setter leaves only the front-end's state unread");
        expect(without(0x21B9DC0, &left).size() == 1 && left.at[kSignalTick] && left.at[kSignalNewGame] && left.front && !left.loadByte,
               "save signals: a changed end of a load leaves only the byte unread");
        g_build = wasBuild;
        expect(why.empty(), why.empty() ? "save log: its six functions, each once and at its place in build 1.0.2.1" : why.c_str());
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
        char pats[256];
        getPatterns(pats, sizeof(pats));
        expect(strcmp(pats, "136 of 136 engine patterns resolved") == 0 && patternNeed({P_PIN, P_UNPIN}).empty(), pats);
        expect(autosaveRunning() == 0, "autosaveRunning reads the job global: no job in the exe on disk, so 0");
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
    tickCallTests();
    entityOwnerTickTests();
    importTests();
    twoCopiesTests();  // last: it leaves ViceHook copies loaded
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
