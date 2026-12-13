// A stand-in for ViceHook 0.2.0's ViceHook.dll, for oldhost.exe: its 19 exports, doing nothing, except that logLine
// and the (un)registrations write a line to ViceHook.log beside this DLL for the test to read. Built a second time
// as oldhostvh_nolog.dll, without logLine: a DLL named ViceHook.dll that isn't ViceHook at all.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"

#include <cstdio>
#include <string>

static std::wstring g_log;

static void note(const char* line) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, g_log.c_str(), L"a") || !f) return;
    fprintf(f, "%s\n", line);
    fclose(f);
}

VH_API void scriptRegister(HMODULE, void (*)()) { note("scriptRegister"); }
VH_API void scriptUnregister(HMODULE) { note("scriptUnregister"); }
VH_API void scriptWait(DWORD) {}
VH_API void nativeInit(uint64_t) {}
VH_API void nativePush64(uint64_t) {}
VH_API uint64_t* nativeCall() { return nullptr; }
VH_API BOOL nativeExists(uint64_t) { return FALSE; }
VH_API void keyboardHandlerRegister(KeyboardHandler) { note("keyboardHandlerRegister"); }
VH_API void keyboardHandlerUnregister(KeyboardHandler) { note("keyboardHandlerUnregister"); }
VH_API void blockGameInput(uint32_t) {}
VH_API void drawRect(float, float, float, float, uint32_t) {}
VH_API void drawText(const char*, float, float, float, uint32_t, int) {}
VH_API int createTexture(const char*) { return 0; }
VH_API void drawImage(int, float, float, float, float, float) {}
VH_API void showNotification(const char*) {}
VH_API uint32_t getGameVersion() { return 0; }
VH_API uint32_t getHookVersion() { return 0x000200; }
#ifndef OLDHOST_NO_LOGLINE
VH_API void logLine(const char* utf8) { note(utf8); }
#endif
VH_API void* getGameBase() { return nullptr; }

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        wchar_t path[MAX_PATH];
        GetModuleFileNameW(module, path, MAX_PATH);
        g_log = path;
        g_log.replace(g_log.find_last_of(L'\\') + 1, std::wstring::npos, L"ViceHook.log");
    }
    return TRUE;
}
