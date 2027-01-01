#pragma once
// A plugin's own threads that nobody ended when a reload frees its DLL (core.cpp). Such a thread wakes up in code that is
// gone, and that took the game down. Here it is ended at that moment instead.
//
// Only a thread that started in the plugin's DLL is ever ended. Any other that comes there (the game's through a hook, a timer, a
// window's function) crashes as before. It is ended where it comes back into the plugin's code. A wait or a sleep is over by then
// and holds no lock. A call of Windows' or the game's that calls back into the plugin isn't over, and what it holds stays held.
// A lock of the plugin's own went with the plugin, and a named mutex is let go.
#include <windows.h>
#include <tlhelp32.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

void vhLog(const char* fmt, ...);

namespace leftthreads {
struct Thread { HANDLE handle; DWORD id; uintptr_t start; };
struct Slot {
    std::atomic<DWORD> id{0};  // 0: free. Set last
    HANDLE handle = nullptr;   // open while the slot is used, so no later thread can have the same id
    uintptr_t lo = 0, hi = 0;
    char plugin[96] = "";
    std::atomic<bool> ended{false};  // it came back into the plugin and was ended here
};
inline Slot g_slots[64];  // the tick thread writes, a thread only reads its own
inline void* g_handler;

// Every other thread of the process and where it started. The handles are the caller's to close.
inline std::vector<Thread> all() {
    std::vector<Thread> out;
    using Query = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*);
    static const auto query = reinterpret_cast<Query>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
    HANDLE snap = query ? CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0) : INVALID_HANDLE_VALUE;
    if (snap == INVALID_HANDLE_VALUE) return out;
    THREADENTRY32 te{sizeof(te)};
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE t = OpenThread(THREAD_QUERY_INFORMATION | SYNCHRONIZE, FALSE, te.th32ThreadID);
        uintptr_t start = 0;
        if (t && query(t, 9 /* ThreadQuerySetWin32StartAddress */, &start, sizeof(start), nullptr) >= 0) out.push_back({t, te.th32ThreadID, start});
        else if (t) CloseHandle(t);
    }
    CloseHandle(snap);
    return out;
}

// On the plugin's thread, with its stack as it was. It came from the plugin's own code, so it holds no lock of ViceHook's.
[[noreturn]] inline void WINAPI end(Slot* s) {
    s->ended = true;
    vhLog("plugin %s: its own thread %lu woke up after the plugin was gone, so ViceHook ended it", s->plugin, GetCurrentThreadId());
    ExitThread(0);
}
inline LONG CALLBACK woke(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
    const DWORD id = GetCurrentThreadId();
    CONTEXT& c = *e->ContextRecord;
    for (Slot& s : g_slots) {
        if (s.id.load(std::memory_order_acquire) != id || c.Rip < s.lo || c.Rip >= s.hi) continue;
        c.Rsp = (c.Rsp & ~DWORD64{15}) - 0x28;  // as right after a call, with room for the four arguments
        c.Rcx = reinterpret_cast<DWORD64>(&s);
        c.Rip = reinterpret_cast<DWORD64>(&end);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

inline void drop(Slot& s) { s.id = 0, CloseHandle(s.handle), s.handle = nullptr; }

// Before FreeLibrary: the threads of ALL that started in the plugin at LO..HI are watched from here on. Returns their slots.
inline std::vector<Slot*> watch(const std::vector<Thread>& all, uintptr_t lo, uintptr_t hi, const char* plugin) {
    std::vector<Slot*> out;
    for (Slot& s : g_slots) if (s.id && WaitForSingleObject(s.handle, 0) == WAIT_OBJECT_0) drop(s);
    for (const Thread& t : all) {
        if (t.start < lo || t.start >= hi) continue;
        for (Slot& s : g_slots) {
            if (s.id || !DuplicateHandle(GetCurrentProcess(), t.handle, GetCurrentProcess(), &s.handle, 0, FALSE, DUPLICATE_SAME_ACCESS)) continue;
            s.lo = lo, s.hi = hi, s.ended = false;
            snprintf(s.plugin, sizeof(s.plugin), "%s", plugin);
            s.id.store(t.id, std::memory_order_release);
            out.push_back(&s);
            break;
        }
    }
    if (out.empty()) return out;
    if (g_handler) RemoveVectoredExceptionHandler(g_handler);  // in front again, whatever came since
    g_handler = AddVectoredExceptionHandler(1, woke);
    return out;
}

// Right after FreeLibrary. GONE: the DLL went. Its addresses are held from here on, so the next DLL can't come to where a thread
// wakes up, and for good when one is left. A thread its DllMain told to end gets a moment to do so. Returns how many didn't, with
// their ids in IDS: they still run, or came back into the plugin meanwhile.
inline int left(const std::vector<Slot*>& slots, bool gone, std::string& ids) {
    int n = 0;
    void* held = gone ? VirtualAlloc(reinterpret_cast<void*>(slots[0]->lo), slots[0]->hi - slots[0]->lo, MEM_RESERVE, PAGE_NOACCESS) : nullptr;
    const ULONGLONG until = GetTickCount64() + 200;
    for (Slot* s : slots) {
        const ULONGLONG now = GetTickCount64();
        if (WaitForSingleObject(s->handle, gone && now < until ? static_cast<DWORD>(until - now) : 0) == WAIT_OBJECT_0 && !s->ended) { drop(*s); continue; }
        ids += (n++ ? ", " : "") + std::to_string(s->id.load());
        if (!gone) drop(*s);  // its code is still there
    }
    if (held && !n) VirtualFree(held, 0, MEM_RELEASE);
    return n;
}

// At the end of a reload: with no thread left to watch, the game's exceptions don't come by here
inline void rest() {
    for (const Slot& s : g_slots) if (s.id) return;
    if (g_handler) RemoveVectoredExceptionHandler(g_handler), g_handler = nullptr;
}
}  // namespace leftthreads
