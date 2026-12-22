#pragma once
// Which plugins a game thread is still in, just before a reload frees them (core.cpp). Their hooks are out by then, so no
// thread can come in, but one that waits in a detour would come back to code that is gone.
//
// A thread is in a plugin's hook when its stack has an address in the plugin's code, or it runs there, and an address in
// the game's code further up: the game called in. That one counts only right behind a call instruction, as a return address
// is, so a function pointer or a pattern's match in a local doesn't. A plugin's own thread has no game address above it,
// and its DllMain ends it. An old value left on a stack can only keep a DLL that could have gone.
//
// Not seen: a detour on a stack of the game's own that no thread runs on at that moment, and a call into a hook from a
// thread with no game address on its stack, or only one that no plain call left there. A stack is read up to kMost.
#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdint>
#include <vector>

struct StackLook {
    struct Range { uintptr_t lo, hi; };
    struct Mod {
        HMODULE module;
        std::vector<Range> code;
        bool seen, inUse;
        DWORD thread;       // the one it is kept for, the address in its code, and where on the stack that was (0: it runs there)
        uintptr_t value, slot;
    };
    std::vector<Range> game;
    std::vector<Mod> mods;
    static constexpr size_t kMost = 2 << 20;
    int threads = 0, total = 0;  // of the last look: how many it saw, and how many there were (0: they couldn't be listed)
    int cut = 0;                 // stacks over kMost, in the last look
    size_t largest = 0;          // the most read of one stack, in bytes
    double ms = 0;               // the longest look

    static std::vector<Range> codeOf(const void* module) {
        std::vector<Range> out;
        const auto* base = static_cast<const uint8_t*>(module);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
            const auto lo = reinterpret_cast<uintptr_t>(base) + s->VirtualAddress;
            if (s->Characteristics & IMAGE_SCN_MEM_EXECUTE) out.push_back({lo, lo + std::max(s->Misc.VirtualSize, s->SizeOfRawData)});
        }
        return out;
    }
    static bool in(const std::vector<Range>& code, uintptr_t a) {
        for (const Range& r : code) if (a >= r.lo && a < r.hi) return true;
        return false;
    }

    // Whether a call instruction ends where these 7 bytes do: E8 with its distance, or FF /2 with its operand.
    static bool callEnds(const uint8_t (&b)[7]) {
        if (b[2] == 0xE8) return true;
        for (int n = 2; n <= 7; ++n) {
            const uint8_t* p = b + 7 - n;
            if (p[0] != 0xFF || (p[1] >> 3 & 7) != 2) continue;
            const int mod = p[1] >> 6, rm = p[1] & 7;
            const int sib = mod != 3 && rm == 4;
            int size = 2 + sib + (mod == 1 ? 1 : mod == 2 ? 4 : 0);
            if (mod == 0 && (rm == 5 || (sib && (p[2] & 7) == 5))) size += 4;
            if (size == n) return true;
        }
        return false;
    }
    // Read this way because a page of the game's code may not be readable
    static bool afterCall(uintptr_t a) {
        uint8_t b[7];
        SIZE_T got = 0;
        return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(a - sizeof(b)), b, sizeof(b), &got) && got == sizeof(b) && callEnds(b);
    }

    // From here to forget() another thread may be suspended: no heap, no lock, no log line.
    DWORD thread = 0;
    void address(uintptr_t a, uintptr_t slot) {
        if (a < 0x10000) return;
        for (Mod& m : mods) if (!m.seen && in(m.code, a)) { m.seen = true, m.value = a, m.slot = slot; return; }
        if (!in(game, a)) return;
        // Not in the four slots above a plugin's return address. They are the plugin's own frame, for the function it called, and
        // can hold any old value. The game's return address is always further up.
        int back = -1;  // read once, and only when it matters
        for (Mod& m : mods) {
            if (!m.seen || m.inUse || slot - m.slot <= 32) continue;
            if (back < 0) back = afterCall(a);
            if (back) m.inUse = true, m.thread = thread;
        }
    }
    void stack(uintptr_t from) {
        static uintptr_t words[8192];
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery(reinterpret_cast<void*>(from), &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return;
        uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        if (end - from > kMost) end = from + kMost, ++cut;
        largest = std::max(largest, static_cast<size_t>(end - from));
        for (uintptr_t at = from & ~uintptr_t{7}; at < end;) {
            SIZE_T got = 0;
            const SIZE_T want = std::min<SIZE_T>(end - at, sizeof(words));
            if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), words, want, &got) || !got) return;
            for (SIZE_T i = 0; i < got / 8; ++i) address(words[i], at + i * 8);
            at += got;
        }
    }
    void forget() { for (Mod& m : mods) m.seen = m.inUse; }  // one in use keeps its first address

    // One look at every thread; the calling one from MYSTART up, where a return address is (_AddressOfReturnAddress).
    void look(uintptr_t myStart) {
        std::vector<HANDLE> all;
        threads = total = cut = 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        THREADENTRY32 te{sizeof(te)};
        if (snap != INVALID_HANDLE_VALUE) {
            total = 1;
            for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
                if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId()) continue;
                if (HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID)) all.push_back(t), ++total;
                else if (GetLastError() != ERROR_INVALID_PARAMETER) ++total;  // that one: it ended since
            }
            CloseHandle(snap);
        }
        for (Mod& m : mods) m.seen = m.inUse = !total;  // no list: whoever is in there isn't known
        if (!total) return;
        LARGE_INTEGER hz, t0, t1;
        QueryPerformanceFrequency(&hz);
        QueryPerformanceCounter(&t0);
        threads = 1, thread = GetCurrentThreadId();
        address(*reinterpret_cast<const uintptr_t*>(myStart), myStart);
        stack(myStart + 40);  // past the called function's four argument slots: what an earlier call left there is no way back
        forget();
        alignas(16) CONTEXT c;
        for (HANDLE t : all) {
            if (SuspendThread(t) == static_cast<DWORD>(-1)) {
                DWORD code = STILL_ACTIVE;
                if (GetExitCodeThread(t, &code) && code != STILL_ACTIVE) --total;  // it ended
                continue;
            }
            c.ContextFlags = CONTEXT_CONTROL;
            if (GetThreadContext(t, &c)) {
                ++threads;
                thread = GetThreadId(t);
                address(c.Rip, 0);
                stack(c.Rsp);
            }
            ResumeThread(t);
            forget();
        }
        QueryPerformanceCounter(&t1);
        ms = std::max(ms, static_cast<double>(t1.QuadPart - t0.QuadPart) * 1000 / static_cast<double>(hz.QuadPart));
        for (HANDLE t : all) CloseHandle(t);
    }

    // Up to three looks, 10 ms apart: most threads are out of a detour by then. Leaves the plugins still in use in mods.
    void run(uintptr_t myStart) {
        for (int i = 0; i < 3 && !mods.empty(); ++i) {
            if (i) Sleep(10);
            look(myStart);
            mods.erase(std::remove_if(mods.begin(), mods.end(), [](const Mod& m) { return !m.inUse; }), mods.end());
        }
    }
};
