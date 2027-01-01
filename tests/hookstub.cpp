// Plugin with one hook on a function of the test program, for tests/reloadtest.cpp: a reload while a thread is in the
// detour. The environment says how it is set up:
//   HOOK_WAY     own, vise or shvi: ViceHook's hookInstall, or one of the two hosts
//   HOOK_ON      the exported function of the test program it hooks
//   HOOK_ADD     what the detour adds to the function's number, so two copies can be told apart
//   HOOK_INIT    fail: once hooked, a thread goes into the detour and the plugin's start fails
//   HOOK_THREAD  1: a thread of its own, which its DllMain ends. 2: one that nobody ends, and it comes back into this DLL.
//                3: the same, never out of this DLL. 4: the same as 2, but it holds this DLL, as the C++ library's threads do
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../sdk/compat/shvi/shvi.h"
#include "../sdk/compat/vise/vise.h"

namespace {
HMODULE g_self;
const vise_host_api_v1* H;
int (*g_original)(int);
int g_add;

template <class F>
F* inExe(const char* name) { return reinterpret_cast<F*>(GetProcAddress(GetModuleHandleW(nullptr), name)); }
struct Env {
    char v[32] = "";
    explicit Env(const char* name) { GetEnvironmentVariableA(name, v, sizeof(v)); }
    bool operator==(const char* s) const { return !strcmp(v, s); }
};
vise_str_view_t sv(const char* s) { return {s, strlen(s)}; }
void say(const char* what) {
    char line[64];
    snprintf(line, sizeof(line), "copy %d %s", g_add, what);
    if (H) H->log(H->ctx, VISE_LOG_INFO, sv(line));
}

int detour(int x) {
    inExe<void()>("stubInside")();  // a parked thread waits here
    say("woke");
    volatile int n = g_original(x);  // no tail call: the way back leads through this DLL
    return n + g_add;
}
void* target() { return reinterpret_cast<void*>(inExe<void()>(Env("HOOK_ON").v)); }
bool startFails() { return Env("HOOK_INIT") == "fail" && inExe<bool()>("stubPark")(); }

DWORD WINAPI ownThread(void*) {
    // The game's address a pattern search would give, in a local: no thread of the game's is here because of it
    void* volatile found[8];
    for (auto& f : found) f = target();
    inExe<void()>("stubThread")();
    if (!found[7]) say("no target");
    return 0;
}
CRITICAL_SECTION g_lock;
DWORD WINAPI leftThread(void*) {
    // With a lock of the plugin's own and one the next copy wants too
    InitializeCriticalSection(&g_lock), EnterCriticalSection(&g_lock);
    const DWORD got = WaitForSingleObject(CreateMutexW(nullptr, FALSE, L"Local\\vh-hookstub"), 10000);
    if (got != WAIT_OBJECT_0 && got != WAIT_ABANDONED) return 7;
    inExe<void()>("stubThreadLeft")();
    say("own thread woke");  // and so not a tail call
    return 5;
}
DWORD WINAPI busyThread(void*) {
    inExe<void()>("stubThreadBusy")();
    for (volatile int n = 0;; n = n + 1) {}
}
DWORD WINAPI holdingThread(void*) {
    inExe<void()>("stubThreadLeft")();
    say("own thread woke");
    FreeLibraryAndExitThread(g_self, 6);
}
}  // namespace

// A function in this DLL for the test program to hook
extern "C" __declspec(dllexport) __declspec(noinline) int stubFn(int x) { volatile int n = 9; return x + n; }

extern "C" __declspec(dllexport) void ViceHookOnLoad() {
    if (Env("HOOK_WAY") == "own")
        inExe<int(HMODULE, void*, void*, void**, const void*, int)>("hookInstall")(
            g_self, target(), reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_original), nullptr, 0);
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!vise_host_compatible(host)) return VISE_ERR_ABI_MISMATCH;
    if (!(Env("HOOK_WAY") == "vise")) return VISE_ERR_NOT_SUPPORTED;
    H = host;
    info->name = sv("hookstub"), info->version = sv("1.0"), info->author = sv("ViceHook");
    vise_handle_t h{};
    vise_hook_desc_v1 d{};
    d.size = sizeof(d);
    d.target_rva = static_cast<uint64_t>(static_cast<char*>(target()) - reinterpret_cast<char*>(GetModuleHandleW(nullptr)));
    d.detour = reinterpret_cast<void*>(&detour), d.original = reinterpret_cast<void**>(&g_original);
    if (H->register_hook(H->ctx, &d, &h) != VISE_OK) return VISE_ERR_NOT_SUPPORTED;
    return startFails() ? VISE_ERR_NOT_SUPPORTED : VISE_OK;
}
VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*) {}

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* api) {
    if (!shvi_api_compatible(api)) return SHVI_E_ABI_MISMATCH;
    if (!(Env("HOOK_WAY") == "shvi")) return SHVI_E_FAILED;
    api->game_hook(SHVI_THIS_MODULE, target(), reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_original));
    return startFails() ? SHVI_E_FAILED : SHVI_OK;
}
extern "C" SHVI_PLUGIN_EXPORT void shvi_plugin_unload(void) {}

BOOL WINAPI DllMain(HMODULE h, DWORD why, void* atExit) {
    if (why == DLL_PROCESS_ATTACH) {
        g_self = h;
        g_add = atoi(Env("HOOK_ADD").v);
        if (Env("HOOK_THREAD") == "1")
            if (HANDLE t = CreateThread(nullptr, 0, ownThread, nullptr, 0, nullptr)) CloseHandle(t);
        if (Env("HOOK_THREAD") == "2")
            if (HANDLE t = CreateThread(nullptr, 0, leftThread, nullptr, 0, nullptr)) CloseHandle(t);
        if (Env("HOOK_THREAD") == "3")
            if (HANDLE t = CreateThread(nullptr, 0, busyThread, nullptr, 0, nullptr)) CloseHandle(t);
        HMODULE held;
        if (Env("HOOK_THREAD") == "4" && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&holdingThread), &held))
            if (HANDLE t = CreateThread(nullptr, 0, holdingThread, nullptr, 0, nullptr)) CloseHandle(t);
    }
    if (why == DLL_PROCESS_DETACH && !atExit) {
        say("detached");
        inExe<void()>("stubDetached")();
    }
    return TRUE;
}
