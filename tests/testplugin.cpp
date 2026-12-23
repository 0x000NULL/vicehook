// A stand-in plugin for reloadtest: reports the path Windows gives it for itself, and counts its ViceHookOnLoad calls.
#include <windows.h>

#include <cstdint>

static HMODULE g_self;

extern "C" __declspec(dllexport) DWORD pluginPathW(wchar_t* buf, DWORD n) { return GetModuleFileNameW(g_self, buf, n); }
extern "C" __declspec(dllexport) DWORD pluginPathA(char* buf, DWORD n) { return GetModuleFileNameA(g_self, buf, n); }

// For unloadHandlerRegister: VH_TEST_DETACH then says whether this ran before DLL_PROCESS_DETACH.
static bool g_unloadRan;
extern "C" __declspec(dllexport) void onUnload() { g_unloadRan = true; }

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) g_self = module;
    if (reason == DLL_PROCESS_DETACH) SetEnvironmentVariableA("VH_TEST_DETACH", g_unloadRan ? "after onUnload" : "no onUnload");
    return TRUE;
}

// Each load is a fresh copy, so onLoadCalls counts that load's calls. With VH_TEST_ONLOAD_FAULT set it faults.
static int g_onLoads;
// The event bus: a "ping" is answered with a "pong" carrying the same payload. ViceHook's exports are in ViceHook.dll,
// or in the test program that builds ViceHook's code in (reloadtest).
template <class F>
static F* hook(const char* name) {
    HMODULE h = GetModuleHandleW(L"ViceHook.dll");
    FARPROC f = h ? GetProcAddress(h, name) : nullptr;
    return reinterpret_cast<F*>(f ? f : GetProcAddress(GetModuleHandleW(nullptr), name));
}
typedef void (*EventHandler)(const char*, const char*, void*);
static void onPing(const char*, const char* json, void*) {
    if (auto emit = hook<BOOL(const char*, const char*)>("eventEmit")) emit("pong", json);
}

// Its own .ini and log (B87): the calls come from this DLL, so the files are named after it.
extern "C" __declspec(dllexport) BOOL ownFiles(const char* value) {
    auto set = hook<BOOL(const char*, const char*, const char*)>("configSet");
    auto log = hook<BOOL(const char*)>("modLog");
    const BOOL kept = set && set("own", "who", value);
    const BOOL logged = log && log(value);
    return kept && logged;
}
// The call is the last statement: an optimised build jumps to it, and the call then seems to come from ViceHook.
static BOOL (*g_modLog)(const char*);
static void onLastLine(const char*, const char* json, void*) { g_modLog(json); }
// The same in the function of a pause or settings row.
static BOOL (*g_configSet)(const char*, const char*, const char*);
extern "C" __declspec(dllexport) void ownRow(int, void* value) { g_configSet("own", "row", static_cast<const char*>(value)); }

// A menu page of its own (menuPageAdd), with an action, a toggle and a slider; menuCalls counts what they did.
struct MenuItem {
    uint32_t size; int kind; const char* label; const char* options; int value, min, max, step; int link;
    void (*callback)(int, int, int, void*); void* ctx;
};
static int g_menuCalls;
static void onItem(int, int item, int value, void*) { g_menuCalls += (item + 1) * 100 + value; }
extern "C" __declspec(dllexport) int menuCalls() { return g_menuCalls; }

static __declspec(noinline) void onLoad() {
    g_onLoads++;
    if (auto page = hook<int(HMODULE, const char*)>("menuPageAdd")) {
        auto add = hook<int(int, const MenuItem*)>("menuItemAdd");
        const int p = page(g_self, "Test plugin");
        MenuItem heal{sizeof(MenuItem), 0, "Heal", nullptr, 0, 0, 0, 0, 0, onItem, nullptr};
        MenuItem god{sizeof(MenuItem), 1, "God mode", nullptr, 0, 0, 0, 0, 0, onItem, nullptr};
        MenuItem speed{sizeof(MenuItem), 3, "Speed", nullptr, 5, 0, 10, 1, 0, onItem, nullptr};
        add(p, &heal), add(p, &god), add(p, &speed);
    }
    if (auto sub = hook<int(HMODULE, const char*, EventHandler, void*)>("eventSubscribe")) {
        sub(g_self, "ping", onPing, nullptr);
        g_modLog = hook<BOOL(const char*)>("modLog");
        g_configSet = hook<BOOL(const char*, const char*, const char*)>("configSet");
        if (g_modLog) sub(g_self, "lastline", onLastLine, nullptr);
        sub(g_self, "boom", [](const char*, const char*, void*) { *static_cast<volatile int*>(nullptr) = 1; }, nullptr);
        sub(g_self, "slow", [](const char*, const char*, void*) {  // 7 ms of work
            const ULONGLONG end = GetTickCount64() + 7;
            while (GetTickCount64() < end) {}
        }, nullptr);
    }
    if (GetEnvironmentVariableA("VH_TEST_ONLOAD_FAULT", nullptr, 0)) {
        int* volatile nowhere = nullptr;
        *nowhere = 1;
    }
}
// With VH_TEST_ONLOAD_ROW set, a pause row without a function is the last statement: an optimised build jumps to it.
static int (*g_pauseRowAdd)(const char*, const char*, void (*)(int, void*), void*);
extern "C" __declspec(dllexport) void ViceHookOnLoad() {
    onLoad();
    if (GetEnvironmentVariableA("VH_TEST_ONLOAD_ROW", nullptr, 0))
        g_pauseRowAdd = hook<int(const char*, const char*, void (*)(int, void*), void*)>("pauseRowAdd");
    if (g_pauseRowAdd) g_pauseRowAdd("From ViceHookOnLoad", nullptr, nullptr, nullptr);
}
extern "C" __declspec(dllexport) int onLoadCalls() { return g_onLoads; }
// For crashtest: a fault nothing catches.
extern "C" __declspec(dllexport) void crashNow() { *static_cast<volatile int*>(nullptr) = 1; }
