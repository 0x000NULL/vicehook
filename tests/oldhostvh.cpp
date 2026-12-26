// A stand-in for ViceHook 0.2.0's ViceHook.dll, for oldhost.exe: its 19 exports, doing nothing, except that logLine,
// showNotification ("toast: " and the text) and the (un)registrations write a line to ViceHook.log beside this DLL for
// the test to read. Plus two test hooks: oldhostRun runs the registered script up to its next scriptWait, as ViceHook
// does, and oldhostKey presses a key. Built a second time as oldhostvh_nolog.dll, without logLine: a DLL named
// ViceHook.dll that isn't ViceHook at all. A third time as oldhostvh_vise.dll, which has the two exports that tell
// VISE's own ViceHook.dll apart from an old one. And a fourth time as oldhostvh_other.dll, which reports 1.2.0 and
// names no publisher: another project's ViceHook.dll.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"

#include <cstdio>
#include <mutex>
#include <share.h>
#include <string>

static std::wstring g_log;
static void (*g_main)();
static HMODULE g_owner;  // whose script it is
static KeyboardHandler g_keys;
static DWORD g_wait;     // what the script last asked scriptWait for
static void *g_test, *g_script;  // the fibers: oldhostRun's caller, and the script's

static void note(const char* line) {
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    // shared, since the test reads the log while ViceHook's start thread writes it; _wfopen_s fails then and the line
    // is lost
    FILE* f = _wfsopen(g_log.c_str(), L"a", _SH_DENYNO);
    if (!f) {
        printf("LOST from ViceHook.log (error %lu): %s\n", GetLastError(), line);
        return;
    }
    fprintf(f, "%s\n", line);
    fclose(f);
}

VH_API void scriptRegister(HMODULE owner, void (*main)()) {
    g_main = main;
    g_owner = owner;
    note("scriptRegister");
}
VH_API void scriptUnregister(HMODULE) { note("scriptUnregister"); }
VH_API void scriptWait(DWORD ms) {
    g_wait = ms;
    SwitchToFiber(g_test);
}
VH_API void nativeInit(uint64_t) {}
VH_API void nativePush64(uint64_t) {}
VH_API uint64_t* nativeCall() {  // every native returns 0, as the real one never returns null
    static uint64_t cells[16];
    return cells;
}
VH_API BOOL nativeExists(uint64_t) { return FALSE; }
VH_API void keyboardHandlerRegister(KeyboardHandler handler) {
    g_keys = handler;
    note("keyboardHandlerRegister");
}
VH_API void keyboardHandlerUnregister(KeyboardHandler) { note("keyboardHandlerUnregister"); }
VH_API void blockGameInput(uint32_t) {}
VH_API void drawRect(float, float, float, float, uint32_t) {}
VH_API void drawText(const char*, float, float, float, uint32_t, int) {}
VH_API int createTexture(const char*) { return 0; }
VH_API void drawImage(int, float, float, float, float, float) {}
VH_API void showNotification(const char* utf8) { note(("toast: " + std::string(utf8)).c_str()); }
VH_API uint32_t getGameVersion() { return 0; }
#ifdef OLDHOST_VISE
VH_API uint32_t getHookVersion() { return 0x001E00; }
VH_API int getHookBuild(char* out, int cap) { return snprintf(out, cap, "0.30.0"); }
extern "C" __declspec(dllexport) void vise_compat_vicehook_init() {}
#elif defined(OLDHOST_OTHER)
VH_API uint32_t getHookVersion() { return 0x010200; }
#else
VH_API uint32_t getHookVersion() { return 0x000200; }
#endif
#ifndef OLDHOST_NO_LOGLINE
VH_API void logLine(const char* utf8) { note(utf8); }
#endif
VH_API void* getGameBase() { return nullptr; }

// A script must not return (main.h). If one does, its fiber gives control back instead of ending the test's thread.
static void WINAPI runScript(void*) {
    g_main();
    note("script returned");
    for (;;) SwitchToFiber(g_test);
}

// The test hooks, which ViceHook doesn't have. Both do nothing until ViceMenu has registered.
extern "C" __declspec(dllexport) void oldhostRun() {
    if (!g_main) return;
    g_test = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(nullptr);
    if (!g_script) g_script = CreateFiber(0, runScript, nullptr);
    SwitchToFiber(g_script);
}
extern "C" __declspec(dllexport) HMODULE oldhostOwner() { return g_owner; }
extern "C" __declspec(dllexport) DWORD oldhostWait() { return g_wait; }
extern "C" __declspec(dllexport) void oldhostKey(DWORD vk) {
    if (!g_keys) return;
    g_keys(vk, 1, 0, FALSE, FALSE, FALSE, FALSE);  // down
    g_keys(vk, 1, 0, FALSE, FALSE, TRUE, TRUE);    // up
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(module, path, MAX_PATH);
        g_log = path;
        g_log.replace(g_log.find_last_of(L'\\') + 1, std::wstring::npos, L"ViceHook.log");
    }
    return TRUE;
}
