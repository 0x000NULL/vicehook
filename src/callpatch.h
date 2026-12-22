// One call of the game's pointed somewhere else: only the 4 bytes that say where an E8 call goes are written, in one
// aligned store, so a thread running that code sees the old call or the new one and never half of each. The function
// that is called, and the first bytes of the function that calls, stay as they are. Used by tickcall.cpp and pose.cpp.
#pragma once
#include <windows.h>
#include <intrin.h>
#include <tlhelp32.h>

#include <cstdint>
#include <cstring>
#include <vector>

// A page of code within 2 GB below AT. Null when there is none free.
inline uint8_t* stubNear(uint8_t* at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t step = si.dwAllocationGranularity;
    for (uintptr_t a = (reinterpret_cast<uintptr_t>(at) & ~(step - 1)) - step, n = 0; n < 0x7000; a -= step, n++)
        if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), si.dwPageSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE))
            return static_cast<uint8_t*>(p);
    return nullptr;
}

inline uint8_t* callTarget(const uint8_t* call) {
    int32_t rel;
    memcpy(&rel, call + 1, 4);
    return const_cast<uint8_t*>(call) + 5 + rel;
}

// The call at CALL goes to TO from now on, but only if it goes to FROM now. False: nothing was written.
inline bool setCall(uint8_t* call, const void* from, const void* to) {
    const int64_t rel = static_cast<const uint8_t*>(to) - (call + 5);
    const size_t off = reinterpret_cast<uintptr_t>(call + 1) & 7;
    if (off > 4 || rel != static_cast<int32_t>(rel) || call[0] != 0xE8) return false;
    DWORD old;
    if (!VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    auto* q = reinterpret_cast<volatile int64_t*>(call + 1 - off);
    const int64_t wasRel = static_cast<const uint8_t*>(from) - (call + 5);
    const int32_t r32 = static_cast<int32_t>(rel);
    bool done = false;
    for (;;) {
        const int64_t was = *q;
        int64_t now = was;
        int32_t cur;
        memcpy(&cur, reinterpret_cast<const uint8_t*>(&was) + off, 4);
        if (cur != wasRel) break;
        memcpy(reinterpret_cast<uint8_t*>(&now) + off, &r32, 4);
        done = _InterlockedCompareExchange64(q, now, was) == was;
        if (done) break;  // else a byte of the 8 changed under us: look again
    }
    VirtualProtect(call, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
    return done;
}

// The call at CALL, which has to go to TARGET now, goes to TO, which may be anywhere (a 12-byte jump near the call is on
// the way, and stays for good).
inline bool pointCall(uint8_t* call, void* target, void* to) {
    if (call[0] != 0xE8 || callTarget(call) != target) return false;
    uint8_t* stub = stubNear(call);
    if (!stub) return false;
    stub[0] = 0x48, stub[1] = 0xB8;  // mov rax, imm64; jmp rax
    memcpy(stub + 2, &to, 8);
    stub[10] = 0xFF, stub[11] = 0xE0;
    FlushInstructionCache(GetCurrentProcess(), stub, 12);
    if (setCall(call, target, stub)) return true;
    VirtualFree(stub, 0, MEM_RELEASE);
    return false;
}

// Tests only: another mod's hook on PLAYER_PED_ID's first 7 bytes (three pushes and sub rsp, 30h), as a 5-byte jump and
// two nops. It counts the calls and goes on to the rest of the function. ORIG: the function's own first 8 bytes.
// Returns the counter, or null when nothing was written. Written and taken back out in one 8-byte store, with the
// process's other threads stopped and none of them between two of those instructions: it would run half a jump. A thread
// that starts while they are being stopped isn't seen.
constexpr uint8_t kPedFirst[7] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30};
inline bool setFirst8(uint8_t* fn, const uint8_t* bytes) {
    DWORD old;
    if (reinterpret_cast<uintptr_t>(fn) & 7 || !VirtualProtect(fn, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    int64_t v;
    memcpy(&v, bytes, 8);
    bool done = false, all = true;
    for (int turn = 0; turn < 50 && !done && all; turn++) {
        if (turn) Sleep(1);
        std::vector<HANDLE> threads;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        THREADENTRY32 e{sizeof(e)};
        all = snap != INVALID_HANDLE_VALUE;
        for (BOOL ok = all && Thread32First(snap, &e); ok; ok = Thread32Next(snap, &e)) {
            if (e.th32OwnerProcessID != GetCurrentProcessId() || e.th32ThreadID == GetCurrentThreadId()) continue;
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, e.th32ThreadID)) threads.push_back(h);
            else if (GetLastError() != ERROR_INVALID_PARAMETER) all = false;  // that one means it has ended
        }
        if (snap != INVALID_HANDLE_VALUE) CloseHandle(snap);
        // from here to the resumes nothing may allocate or take a lock: a stopped thread may hold it
        bool clear = all;
        size_t stopped = 0;
        for (; clear && stopped < threads.size(); stopped++) {
            if (SuspendThread(threads[stopped]) == static_cast<DWORD>(-1)) {
                CloseHandle(threads[stopped]), threads[stopped] = nullptr;  // it has ended
                continue;
            }
            CONTEXT c;
            c.ContextFlags = CONTEXT_CONTROL;
            const bool got = GetThreadContext(threads[stopped], &c);
            const uint64_t in = got ? c.Rip - reinterpret_cast<uintptr_t>(fn) : 1;
            if (in >= 1 && in <= 6) clear = false;
        }
        if (clear) _InterlockedExchange64(reinterpret_cast<volatile int64_t*>(fn), v), done = true;
        for (size_t i = 0; i < stopped; i++)
            if (threads[i]) ResumeThread(threads[i]);
        for (HANDLE h : threads)
            if (h) CloseHandle(h);
    }
    VirtualProtect(fn, 8, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, 8);
    return done;
}
inline volatile int64_t* countJumpIn(uint8_t* fn, const uint8_t* orig) {
    if (memcmp(orig, kPedFirst, 7) != 0 || memcmp(fn, orig, 8) != 0) return nullptr;
    uint8_t* s = stubNear(fn);
    if (!s) return nullptr;
    const uint8_t inc[8] = {0xF0, 0x48, 0xFF, 0x05, 0x38, 0, 0, 0};  // lock inc qword [s+40h]
    memcpy(s, inc, 8);
    memcpy(s + 8, orig, 7);
    s[15] = 0xFF, s[16] = 0x25, memset(s + 17, 0, 4);  // jmp to the address after it
    const uint8_t* rest = fn + 7;
    memcpy(s + 21, &rest, 8);
    FlushInstructionCache(GetCurrentProcess(), s, 64);
    const int64_t rel = s - (fn + 5);
    const int32_t r32 = static_cast<int32_t>(rel);
    uint8_t jump[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, orig[7]};
    memcpy(jump + 1, &r32, 4);
    if (rel != r32 || !setFirst8(fn, jump)) return VirtualFree(s, 0, MEM_RELEASE), nullptr;
    return reinterpret_cast<volatile int64_t*>(s + 0x40);
}
// The counter of a countJumpIn that is on FN's first bytes now, else null.
inline volatile int64_t* countJumpOn(const uint8_t* fn) {
    if (fn[0] != 0xE9 || fn[5] != 0x90 || fn[6] != 0x90) return nullptr;
    int32_t rel;
    memcpy(&rel, fn + 1, 4);
    uint8_t* s = const_cast<uint8_t*>(fn) + 5 + rel;
    MEMORY_BASIC_INFORMATION mb{};
    const uint8_t inc[8] = {0xF0, 0x48, 0xFF, 0x05, 0x38, 0, 0, 0};
    if (!VirtualQuery(s, &mb, sizeof(mb)) || mb.State != MEM_COMMIT || mb.Protect != PAGE_EXECUTE_READWRITE || memcmp(s, inc, 8) != 0)
        return nullptr;
    return reinterpret_cast<volatile int64_t*>(s + 0x40);
}
