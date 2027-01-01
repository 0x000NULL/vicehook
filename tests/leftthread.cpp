// A plugin with a thread of its own that nobody ends, for a run in the game (B109): switched off in ViceMenu, its DLL goes and the
// thread wakes up within half a second where the DLL was. ViceHook has to end it and name zz-left.asi. Never in the zip.
// "zz-left: ..." in ViceHook.log says that the thread ran.
#include <atomic>
#include <cstdio>

#include "../sdk/inc/main.h"

static std::atomic<int> g_rounds{0};
static DWORD g_thread;

static DWORD WINAPI leftThread(void*) {
    for (;;) {
        Sleep(500);
        g_rounds++;  // in this DLL, so Sleep comes back into it
    }
}

static void scriptMain() {
    for (const ULONGLONG until = GetTickCount64() + 3000; GetTickCount64() < until;) WAIT(0);
    char line[120];
    snprintf(line, sizeof(line), "zz-left: thread %lu of its own has run %d rounds", g_thread, g_rounds.load());
    logLine(line);
    for (;;) WAIT(1000);
}

BOOL WINAPI DllMain(HMODULE module, DWORD why, void*) {
    if (why == DLL_PROCESS_ATTACH) {
        if (HANDLE t = CreateThread(nullptr, 0, leftThread, nullptr, 0, &g_thread)) CloseHandle(t);
        scriptRegister(module, scriptMain);
    } else if (why == DLL_PROCESS_DETACH) {
        scriptUnregister(module);  // and the thread is left
    }
    return TRUE;
}
