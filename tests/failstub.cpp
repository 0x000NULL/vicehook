// A plugin with entry points for both plugin hosts, for reloadtest: its inits register everything a plugin can and then
// return an error (unless FAILSTUB_VISE or FAILSTUB_SHVI is "ok"). What it registers itself, in ViceHookOnLoad, has to
// go on working either way. failCount says how often each handler ran.
#include <windows.h>

#include <cstdio>
#include <cstring>

#include "../sdk/compat/shvi/shvi.h"
#include "../sdk/compat/vise/vise.h"

namespace {
enum { kViseScript, kViseKey, kViseEvent, kViseHook, kViseTick, kViseHud, kShviScript, kShviTick, kShviKey, kShviHook, kOwnScript, kOwnEvent, kOwnHook, kCounts };
volatile long g_n[kCounts];
const vise_host_api_v1* H;
HMODULE g_self;
int (*g_viseOriginal)(int);
int (*g_shviOriginal)(int);
int (*g_ownOriginal)(int);
int viseDetour(int x) { return g_n[kViseHook]++, g_viseOriginal(x) * 2; }
int shviDetour(int x) { return g_n[kShviHook]++, g_shviOriginal(x) * 2; }
int ownDetour(int x) { return g_n[kOwnHook]++, g_ownOriginal(x) * 2; }

// ViceHook's exports: in ViceHook.dll, or in the test exe
template <class F>
F* hook(const char* name) {
    HMODULE h = GetModuleHandleW(L"ViceHook.dll");
    FARPROC f = h ? GetProcAddress(h, name) : nullptr;
    return reinterpret_cast<F*>(f ? f : GetProcAddress(GetModuleHandleW(nullptr), name));
}
void* inExe(const char* name) { return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(nullptr), name)); }
bool ok(const char* name) {
    char b[8] = "";
    GetEnvironmentVariableA(name, b, sizeof(b));
    return !strcmp(b, "ok");
}
vise_str_view_t sv(const char* s) { return {s, strlen(s)}; }

void VISE_CALL viseTick(void*, double) { g_n[kViseTick]++; }
void VISE_CALL viseHud(void*, const vise_draw_api_v1*) { g_n[kViseHud]++; }
void VISE_CALL viseKey(void*, uint32_t, int32_t, uint32_t) { g_n[kViseKey]++; }
void VISE_CALL viseEvent(void*, vise_str_view_t, vise_str_view_t) { g_n[kViseEvent]++; }
void VISE_CALL viseScript(void*) { g_n[kViseScript]++; }
void shviScript(void*) { g_n[kShviScript]++; }
void shviTick(void*) { g_n[kShviTick]++; }
void shviKey(uint32_t, int, void*) { g_n[kShviKey]++; }
void ownEvent(const char*, const char*, void*) { g_n[kOwnEvent]++; }
void ownScript() {
    for (;;) g_n[kOwnScript]++, hook<void(DWORD)>("scriptWait")(0);
}

// Every register function of the VISE table once: how many returned `want`
int registerAll(vise_status_t want) {
    if (!H || !H->register_tick) return -1;  // the table was cleared under the plugin
    vise_handle_t h{};
    int n = 0;
    n += H->register_tick(H->ctx, viseTick, nullptr, &h) == want;
    n += H->register_hud(H->ctx, viseHud, nullptr, &h) == want;
    n += H->register_key(H->ctx, viseKey, nullptr, &h) == want;
    n += H->subscribe_event(H->ctx, sv("stub.ping"), viseEvent, nullptr, &h) == want;
    n += H->register_script(H->ctx, viseScript, nullptr, &h) == want;
    vise_hook_desc_v1 d{};
    d.size = sizeof(d);
    d.target_rva = static_cast<uint64_t>(static_cast<char*>(inExe("failVise")) - reinterpret_cast<char*>(GetModuleHandleW(nullptr)));
    d.detour = reinterpret_cast<void*>(&viseDetour), d.original = reinterpret_cast<void**>(&g_viseOriginal);
    n += H->register_hook(H->ctx, &d, &h) == want;
    return n;
}

struct MenuExt {  // the start of the menu table
    uint32_t size;
    uint16_t major, minor;
    vise_status_t(VISE_CALL* registerSubmenu)(const char*, const char*, const char*, uint64_t*);
};

// A plugin's own thread that still calls the host while its shutdown waits for it
HANDLE g_threadDone;
DWORD WINAPI lastCall(void*) {
    HMODULE me = nullptr;  // held, so a thread that is late doesn't run code that is gone
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&lastCall), &me);
    vise_handle_t h{};
    H->register_key(H->ctx, viseKey, nullptr, &h);
    SetEvent(g_threadDone);
    FreeLibraryAndExitThread(me, 0);
}
}  // namespace

extern "C" __declspec(dllexport) int failCount(int i) { return i >= 0 && i < kCounts ? g_n[i] : -1; }
extern "C" __declspec(dllexport) int failLate() { return registerAll(VISE_ERR_UNAVAILABLE); }

extern "C" __declspec(dllexport) void ViceHookOnLoad() {
    hook<void(HMODULE, void (*)())>("scriptRegister")(g_self, ownScript);
    hook<int(HMODULE, const char*, void (*)(const char*, const char*, void*), void*)>("eventSubscribe")(g_self, "stub.ping", ownEvent, nullptr);
    hook<int(HMODULE, void*, void*, void**, const void*, int)>("hookInstall")(
        g_self, inExe("failOwn"), reinterpret_cast<void*>(&ownDetour), reinterpret_cast<void**>(&g_ownOriginal), nullptr, 0);
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!vise_host_compatible(host)) return VISE_ERR_ABI_MISMATCH;
    H = host;
    info->name = sv("failstub"), info->version = sv("1.0"), info->author = sv("ViceHook");
    char b[32];
    snprintf(b, sizeof(b), "%d", registerAll(VISE_OK));
    SetEnvironmentVariableA("FAILSTUB_REGISTERED", b);
    HMODULE m = GetModuleHandleA("vise-menu.asi");
    auto get = m ? reinterpret_cast<const MenuExt*(VISE_CALL*)()>(GetProcAddress(m, "vise_menu_get_ext_v1")) : nullptr;
    uint64_t page = 0;
    if (get) get()->registerSubmenu("stub", "Stub page", nullptr, &page);
    return ok("FAILSTUB_VISE") ? VISE_OK : VISE_ERR_NOT_SUPPORTED;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*) {
    static int count;
    static bool joined;
    if (++count == 1) {
        g_threadDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (HANDLE t = CreateThread(nullptr, 0, lastCall, nullptr, 0, nullptr)) CloseHandle(t);
        joined = WaitForSingleObject(g_threadDone, 2000) == WAIT_OBJECT_0;
        reinterpret_cast<void (*)(HMODULE, int)>(inExe("failAgain"))(g_self, 0);
    }
    char b[32];
    snprintf(b, sizeof(b), "%d %s", count, joined ? "joined" : "late");
    SetEnvironmentVariableA("FAILSTUB_SHUT", b);
}

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* api) {
    if (!shvi_api_compatible(api)) return SHVI_E_ABI_MISMATCH;
    api->script_register(SHVI_THIS_MODULE, shviScript, nullptr);
    api->tick_register(SHVI_THIS_MODULE, shviTick, nullptr);
    api->keyboard_register(shviKey, nullptr);
    api->game_hook(SHVI_THIS_MODULE, inExe("failShvi"), reinterpret_cast<void*>(&shviDetour), reinterpret_cast<void**>(&g_shviOriginal));
    return ok("FAILSTUB_SHVI") ? SHVI_OK : SHVI_E_FAILED;
}

extern "C" SHVI_PLUGIN_EXPORT void shvi_plugin_unload(void) {
    static int count;
    if (++count == 1) reinterpret_cast<void (*)(HMODULE, int)>(inExe("failAgain"))(g_self, 1);
    char b[32];
    snprintf(b, sizeof(b), "%d", count);
    SetEnvironmentVariableA("FAILSTUB_UNLOADS", b);
}

BOOL WINAPI DllMain(HMODULE h, DWORD why, void*) {
    if (why == DLL_PROCESS_ATTACH) g_self = h;
    return TRUE;
}
