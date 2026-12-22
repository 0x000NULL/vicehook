// The hook of the test plugin loadertime (tests/loadertime.cpp), apart from the plugin so tests/loadertimetest.cpp can
// run it on a stand-in function with no game. It times the game's vehicle loader and changes nothing: the hook calls the
// original first, with the same argument, and returns what it returned. It never writes to the game's memory.
#pragma once
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../sdk/inc/main.h"

namespace loadertime {

constexpr char kPattern[] = "56 57 55 53 48 83 EC 28 48 8B 01 48 89 CE FF 50 10 48 8B 05 ? ? ? ? 41 B8 0A E0 CF 21";
constexpr uint8_t kBytes[14] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x01, 0x48, 0x89, 0xCE};
constexpr int kMaxCalls = 256;

struct Call {
    std::atomic<bool> done;  // the rest is written: the script may read it
    FILETIME at;             // when the original returned
    double took;             // ms in the original
    DWORD thread;
    int files;  // the file count after the call, -1 when it can't be read
};

using Loader = void* (*)(void* loader);
inline Loader g_original;
inline Call g_calls[kMaxCalls];
inline std::atomic<uint32_t> g_count;     // calls so far, also the ones past the array
inline std::atomic<uint32_t> g_inFlight;  // calls inside the hook now
inline std::atomic<int> g_hook;           // hookInstall's id, 0 when it isn't in
inline FILETIME g_hookAt;

// The number of files in the loader's list: [[loader+0x38]]+0x84. -1 when it can't be read.
inline int fileCount(const void* loader) {
    uintptr_t holder = 0, root = 0;
    uint32_t n = 0;
    if (!loader || !memRead(static_cast<const uint8_t*>(loader) + 0x38, &holder, sizeof(holder)) || !holder) return -1;
    if (!memRead(reinterpret_cast<const void*>(holder), &root, sizeof(root)) || !root) return -1;
    return memRead(reinterpret_cast<const void*>(root + 0x84), &n, sizeof(n)) ? static_cast<int>(n) : -1;
}

// No log line in here: the script writes them later (writeCalls).
inline void* detour(void* loader) {
    g_inFlight++;
    LARGE_INTEGER a, b, hz;
    QueryPerformanceCounter(&a);
    void* result = g_original(loader);
    QueryPerformanceCounter(&b);
    const uint32_t i = g_count++;
    if (i < kMaxCalls) {
        Call& c = g_calls[i];
        QueryPerformanceFrequency(&hz);
        GetSystemTimePreciseAsFileTime(&c.at);
        c.took = 1000.0 * static_cast<double>(b.QuadPart - a.QuadPart) / static_cast<double>(hz.QuadPart);
        c.thread = GetCurrentThreadId();
        c.files = fileCount(loader);
        c.done = true;
    }
    g_inFlight--;
    return result;
}

// The loader's address, or null with the reason in WHY: exactly one match, and its first bytes are the known ones.
inline void* locate(char (&why)[160]) {
    int n = 0;
    void* at = patternFind(kPattern, &n);
    if (n != 1 || !at) return snprintf(why, sizeof(why), "the pattern has %d matches, not 1", n), nullptr;
    uint8_t now[sizeof(kBytes)] = {};
    if (!memRead(at, now, sizeof(now)) || memcmp(now, kBytes, sizeof(now)))
        return snprintf(why, sizeof(why), "the first 14 bytes at %p are not the known ones", at), nullptr;
    return at;
}

inline bool install(HMODULE module, void* at, char (&why)[160]) {
    const int id = hookInstall(module, at, reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_original), kBytes,
                               sizeof(kBytes));
    if (id <= 0) return snprintf(why, sizeof(why), "hookInstall gave %d for %p", id, at), false;
    GetSystemTimePreciseAsFileTime(&g_hookAt);
    g_hook = id;
    return true;
}

// Takes the hook out, only when no call can be inside the original: every call came from this same thread and none is
// going. Otherwise it stays in until the game ends (WHY says so).
inline bool removeHook(char (&why)[160]) {
    const uint32_t n = g_count;
    if (!g_hook) return snprintf(why, sizeof(why), "it isn't in"), false;
    if (g_inFlight) return snprintf(why, sizeof(why), "a call is inside the original"), false;
    if (!n || n > kMaxCalls) return snprintf(why, sizeof(why), "%u calls, so the loader's thread isn't known for all", n), false;
    for (uint32_t i = 0; i < n; i++)
        if (!g_calls[i].done || g_calls[i].thread != GetCurrentThreadId())
            return snprintf(why, sizeof(why), "call %u came from thread %lu, this is %lu", i + 1, g_calls[i].thread,
                            GetCurrentThreadId()), false;
    if (!hookRemove(g_hook)) return snprintf(why, sizeof(why), "hookRemove refused"), false;
    g_hook = 0;
    return true;
}

inline double msBetween(const FILETIME& a, const FILETIME& b) {
    auto t = [](const FILETIME& f) { return static_cast<int64_t>(f.dwHighDateTime) << 32 | f.dwLowDateTime; };
    return static_cast<double>(t(b) - t(a)) / 10000.0;
}
inline void clockText(const FILETIME& f, char (&out)[16]) {
    FILETIME local;
    SYSTEMTIME s;
    FileTimeToLocalFileTime(&f, &local);
    FileTimeToSystemTime(&local, &s);
    snprintf(out, sizeof(out), "%02u:%02u:%02u.%03u", s.wHour, s.wMinute, s.wSecond, s.wMilliseconds);
}

// Writes a line for each finished call since the last time. Script thread.
inline void writeCalls() {
    static uint32_t s_next;
    for (; s_next < kMaxCalls && g_calls[s_next].done; s_next++) {
        const Call& c = g_calls[s_next];
        char t[16], line[200];
        clockText(c.at, t);
        snprintf(line, sizeof(line), "loadertime: call %u ended %s, %.0f ms after the hook went in, took %.2f ms, thread %lu, files %d",
                 s_next + 1, t, msBetween(g_hookAt, c.at), c.took, c.thread, c.files);
        logLine(line);
    }
}

}  // namespace loadertime
