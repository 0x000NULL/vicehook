// runstub: the test plugin for the reload-hook game run (rlh.ps1). Not shipped, and the main build leaves it out.
// It hooks two functions the game calls every frame, counts the calls, and logs the counts every 5 seconds. With
// runstub-park.txt in the mods folder it makes a thread of its own that calls the first of them and stays in the detour
// until the next copy of this plugin has loaded. Neither the reload nor the game waits for that thread.
#include "main.h"

#include <intrin.h>

#include <atomic>
#include <cstdio>
#include <string>

namespace {
HMODULE g_self;
std::atomic<long long> g_calls[2];
std::atomic<DWORD> g_threads[8];  // threads seen in a detour
std::atomic<DWORD> g_own;         // the thread this plugin made
void* g_original[2];

// ViceHook keeps a plugin only for a thread with a game function's return address above the detour's, so our thread goes
// in through a real call in the game's code: a function that calls the address at +0x60 of its third argument with that
// argument, and does nothing else.
//   sub rsp,28; mov rax,[r8+60]; test rax,rax; je end; add r8,0F; and r8,-10; mov rcx,r8; call rax; end: xor eax,eax; ...
const char* const kThroughGame =
    "48 83 EC 28 49 8B 40 60 48 85 C0 74 0D 49 83 C0 0F 49 83 E0 F0 4C 89 C1 FF D0 31 C0 48 83 C4 28 C3";
constexpr size_t kAfterCall = 0x1A;
using ThroughGame = void* (*)(void*, void*, void*);
ThroughGame g_through;
alignas(16) unsigned char g_block[0x80];
char g_copy[32];  // the DLL's address and a time, because a new copy can load where a freed one was

template <class... A>
void say(const char* format, A... a) {
    char text[256];
    snprintf(text, sizeof(text), format, a...);
    logLine((std::string("runstub ") + g_copy + " " + text).c_str());
}

// A file in the mods folder, beside ViceHook.log.
std::string beside(const char* name) {
    char path[1024]{};
    getLogPath(path, sizeof(path));
    const std::string p = path;
    return p.substr(0, p.find_last_of("\\/") + 1) + name;
}

void came(int which) {
    ++g_calls[which];
    const DWORD me = GetCurrentThreadId();
    for (auto& t : g_threads) {
        DWORD none = 0;
        if (t == me || t.compare_exchange_strong(none, me)) break;
    }
}

// Our own thread, in the detour of the hooked function. It waits for the next copy's DllMain: ViceHook looks at the
// threads and frees the old copies before it loads the new ones, so the look is over by then. The game's own function
// isn't called: it gets a real object from the game, and this call has none.
__declspec(noinline) void* hold(int which, void* from) {
    const DWORD me = GetCurrentThreadId();
    if (from != reinterpret_cast<unsigned char*>(g_through) + kAfterCall) {
        say("SETUP: own thread %lu came from %p, not from the game's code", me, from);
        return nullptr;
    }
    HANDLE next = CreateEventA(nullptr, TRUE, FALSE, "Local\\runstub-next-copy");
    if (!next) {
        say("SETUP: no event, error %lu", GetLastError());
        return nullptr;
    }
    ResetEvent(next);
    size_t size = 0;
    const auto* image = static_cast<unsigned char*>(getGameImage(&size));
    say("parked, own thread %lu, in function %d, called from game code +0x%llx", me, which,
        static_cast<unsigned long long>(static_cast<unsigned char*>(from) - image));
    const bool loaded = WaitForSingleObject(next, 90000) == WAIT_OBJECT_0;
    CloseHandle(next);
    say(loaded ? "returned, thread %lu: the next copy was loaded while it was held"
               : "SETUP: thread %lu was held for 90 s and no next copy came",
        me);
    return nullptr;
}

DWORD WINAPI ownThread(void*) {
    g_own = GetCurrentThreadId();
    g_through(nullptr, nullptr, g_block);
    g_own = 0;
    return 0;
}

// Sends a thread of our own into the hook on ENTRY.
void park(void* entry) {
    int count = 0;
    void* at = patternFind(kThroughGame, &count);
    if (!at || count != 1) return say("SETUP: the game function to call through has %d matches", count);
    g_through = reinterpret_cast<ThroughGame>(at);
    *reinterpret_cast<void**>(g_block + 0x60) = entry;
    HANDLE thread = CreateThread(nullptr, 0, ownThread, nullptr, 0, nullptr);
    if (!thread) return say("SETUP: no thread, error %lu", GetLastError());
    CloseHandle(thread);
}

using One = void* (*)(void*);
using Three = void* (*)(void*, void*, void*);
void* radio(void* a) {
    if (GetCurrentThreadId() == g_own) return hold(0, _ReturnAddress());
    came(0);
    return reinterpret_cast<One>(g_original[0])(a);
}
void* pose(void* a, void* b, void* c) {
    if (GetCurrentThreadId() == g_own) return hold(1, _ReturnAddress());
    came(1);
    return reinterpret_cast<Three>(g_original[1])(a, b, c);
}

struct Target {
    const char* name;
    const char* pattern;
    void* detour;
    unsigned char first[16];
};
const Target kTargets[2] = {
    {"radio_update",
     "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 58 C5 F8 29 74 24 40 48 8B 01 4C 8B A9 D0 01 00 00 44 8B B9 D8 01 00 00 "
     "44 8B B1 DC 01 00 00",
     reinterpret_cast<void*>(&radio),
     {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58}},
    {"pose_pass",
     "41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC 28 01 00 00 C5 78 29 9C 24 10 01 00 00 C5 78 29 94 24 00 01 00 00 C5 78 "
     "29 8C 24 F0 00 00 00 C5 78 29 84 24 E0 00 00 00 C5 F8 29 BC 24 D0 00 00 00 C5 F8 29 B4 24 C0 00 00 00 8B 41 14 4C 89 "
     "44 24 68 48 89 94 24 80 00 00 00 48 89 44 24 60 48 85 C0 0F 84 ? ? ? ? 8B 81 D8 01 00 00",
     reinterpret_cast<void*>(&pose),
     {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x28}},
};

void script() {
    void* entry = nullptr;  // the first function we hooked
    for (int i = 0; i < 2; ++i) {
        int count = 0;
        void* at = patternFind(kTargets[i].pattern, &count);
        if (!at || count != 1) {
            say("SETUP: %s has %d matches", kTargets[i].name, count);
            continue;
        }
        const int id = hookInstall(g_self, at, kTargets[i].detour, &g_original[i], kTargets[i].first, 16);
        say(id ? "hooked %s" : "SETUP: the hook on %s was refused", kTargets[i].name);
        if (id && !entry) entry = at;
    }
    if (!entry) return;
    const std::string marker = beside("runstub-park.txt");
    ULONGLONG last = GetTickCount64();
    bool asked = false;
    for (;;) {
        const ULONGLONG now = GetTickCount64();
        // The file is deleted here, so the next copy doesn't hold a thread too.
        if (!asked && DeleteFileA(marker.c_str())) {
            asked = true;
            park(entry);
        }
        if (now - last >= 5000) {
            last = now;
            std::string threads;
            for (auto& t : g_threads)
                if (t) threads += " " + std::to_string(t.load());
            say("calls %lld radio_update, %lld pose_pass, tick thread %lu, threads%s", g_calls[0].load(), g_calls[1].load(),
                GetCurrentThreadId(), threads.c_str());
        }
        WAIT(0);
    }
}
}  // namespace

BOOL WINAPI DllMain(HMODULE module, DWORD why, void* atExit) {
    if (why == DLL_PROCESS_ATTACH) {
        g_self = module;
        snprintf(g_copy, sizeof(g_copy), "%p-%llx", static_cast<void*>(module), GetTickCount64());
        if (HANDLE next = OpenEventA(EVENT_MODIFY_STATE, FALSE, "Local\\runstub-next-copy")) {
            SetEvent(next);
            CloseHandle(next);
        }
        scriptRegister(module, script);
    } else if (why == DLL_PROCESS_DETACH && !atExit) {
        say("detached");
        scriptUnregister(module);
    }
    return TRUE;
}
