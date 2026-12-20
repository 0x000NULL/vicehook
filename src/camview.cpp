// Camera view mode (cameraViewMode, cameraViewModeSet, docs/PLUGINS.md): the on-foot view the game is in (0 third person, 2 first person)
// and a request for one of them, every frame, until it is given back.
//
// The view lives in a camera component the game makes with a factory, so no global points at it. Its per-frame update calls the view-mode
// switch once with the component in rcx, at one call site (build 1.0.2.1: update game+0x42240E0, call game+0x4224457, switch
// game+0xAA00F0). The switch reads the component's one-shot override (+0xA4) and its requested mode (+0xA8), compares the current mode
// (+0x98) with 2, and runs the game's own switching logic when the effective request differs. The game's own request is -1 (none), and -1
// never switches back, so a request is given back by asking for 0 until the view is there and then putting the game's value back.
//
// Nothing here touches the game until a plugin asks (B45: a game where nobody asks has its own code). To find the component the call's rel32
// is pointed at a small stub (in memory within 2 GB of the site) that stores rcx and jumps on to the switch; as soon as a component is caught
// and checked (its vtable's slot 5 is the function the call site is in) the original rel32 goes back. It is pointed again only when the
// held component stops checking out and a request is on. A site that is not the game's own (another mod redirected the call) is refused,
// with the target and its module in the log; bytes we did not write are never overwritten, and a restore checks the four bytes are still
// ours. The offsets and the first-person constant are read out of the switch's bytes. Every read and write of game memory is under SEH; a
// fault turns this off for the session.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <intrin.h>
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

constexpr size_t kSiteCall = 30;  // the call's E8 byte in the P_CAM_SITE pattern
constexpr ULONGLONG kCatchMs = 5000, kRestoreMs = 3000, kRetryMs = 10000;

struct Cam {
    bool decoded = false, ok = false;
    std::string why;
    uint8_t* sw = nullptr;       // the view-mode switch
    uint8_t* site = nullptr;     // the E8 byte of the call
    uint8_t* update = nullptr;   // the function the call is in
    uint32_t offMode = 0, offOverride = 0, offRequest = 0;
    int first = 2;
    uint8_t* stub = nullptr;     // never freed: a game thread could be inside it
    int32_t origRel = 0, stubRel = 0;
    bool armed = false;
    ULONGLONG armedAt = 0, retryAt = 0;
    uint64_t comp = 0;
    int want = -1;               // asked for: -1 nothing, 0 or 2
    int saved = -1;              // what the game's request held before the first write
    bool wrote = false;          // +0xA8 is ours
    bool restoring = false;
    ULONGLONG restoreBy = 0;
    bool faulted = false;
    std::string lastRefusal;
};
Cam g;

std::string moduleOf(const void* address) {
    HMODULE m = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(address), &m) || !m) {
        MEMORY_BASIC_INFORMATION mi{};
        if (VirtualQuery(address, &mi, sizeof(mi)) && mi.State == MEM_COMMIT && mi.Type == MEM_PRIVATE) return "memory some module allocated (a stub)";
        return "no module";
    }
    wchar_t name[MAX_PATH] = L"?";
    GetModuleFileNameW(m, name, MAX_PATH);
    const wchar_t* base = wcsrchr(name, L'\\') ? wcsrchr(name, L'\\') + 1 : name;
    char out[MAX_PATH * 3];
    const int n = WideCharToMultiByte(CP_UTF8, 0, base, -1, out, sizeof(out), nullptr, nullptr);
    return n > 0 ? out : "?";
}

bool peek(const void* p, void* out, size_t n) {
    __try {
        memcpy(out, p, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool poke(void* p, const void* in, size_t n) {
    __try {
        memcpy(p, in, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Reads what the patterns found and what the switch's bytes say. Once; ok false with the reason when this build isn't one it knows.
bool decode() {
    if (g.decoded) return g.ok;
    g.decoded = true;
    if (std::string off = patternNeed({P_CAM_SWITCH, P_CAM_SITE}); !off.empty()) return g.why = off, false;
    g.sw = pattern(P_CAM_SWITCH).at;
    g.site = pattern(P_CAM_SITE).at + kSiteCall;
    // the switch: mov ecx, [rcx+override]; mov ebx, [rsi+request] at +10 and +16; a cmp dword [rsi+mode], 2 further in
    uint8_t b[0x90] = {};
    if (!peek(g.sw, b, sizeof(b))) return g.why = "the game's switch can't be read", false;
    if (b[10] != 0x8B || b[11] != 0x89 || b[16] != 0x8B || b[17] != 0x9E) return g.why = "the game's switch has changed", false;
    memcpy(&g.offOverride, b + 12, 4), memcpy(&g.offRequest, b + 18, 4);
    for (size_t i = 22; i + 7 <= sizeof(b); i++)
        if (b[i] == 0x83 && b[i + 1] == 0xBE && b[i + 6] <= 2 && !b[i + 4] && !b[i + 5]) {
            memcpy(&g.offMode, b + i + 2, 4);
            g.first = b[i + 6];
            break;
        }
    if (!g.offMode || g.offMode > 0x400 || g.offOverride > 0x400 || g.offRequest > 0x400 || g.first != 2) return g.why = "the game's switch has changed", false;
    // the function the site is in: walk back to the int3 padding before a 16-byte boundary
    uint8_t* f = g.site;
    for (int n = 0; n < 0x800; n++, f--)
        if (!(reinterpret_cast<uintptr_t>(f) & 15) && f[-1] == 0xCC && f[0] != 0xCC) break;
    if ((g.site - f) >= 0x800 || (reinterpret_cast<uintptr_t>(f) & 15)) return g.why = "the function around the camera call can't be found", false;
    g.update = f;
    g.ok = true;
    return true;
}

// The site's state: 1 the game's own call to the switch, 0 not (WHY says what).
bool siteIsOriginal(std::string* why) {
    uint8_t s[5] = {};
    if (!peek(g.site, s, 5)) return *why = "the game's code can't be read", false;
    if (s[0] != 0xE8) {
        char t[96];
        snprintf(t, sizeof(t), "the call is not a call any more (%02X %02X %02X %02X %02X)", s[0], s[1], s[2], s[3], s[4]);
        return *why = t, false;
    }
    int32_t rel;
    memcpy(&rel, s + 1, 4);
    uint8_t* target = g.site + 5 + rel;
    if (target == g.sw) return true;
    *why = "the call goes to " + moduleOf(target) + " (" + [&] { char t[32]; snprintf(t, sizeof(t), "%p", target); return std::string(t); }() + ") and not to the game's own switch";
    return false;
}

// Changes the call's four bytes from WAS to NOW in one aligned 8-byte store, and only while they are WAS: never over bytes that are not ours.
bool patchRel(uint8_t* call, int32_t was, int32_t now) {
    uint8_t* at = call + 1;
    uint8_t* q = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(at) & ~uintptr_t(7));
    const size_t off = static_cast<size_t>(at - q);
    if (off > 4) return false;  // the four bytes straddle two stores
    DWORD old = 0;
    if (!VirtualProtect(q, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = false;
    __try {
        auto* v = reinterpret_cast<volatile int64_t*>(q);
        int64_t cur = *v, next = cur;
        int32_t have;
        memcpy(&have, reinterpret_cast<uint8_t*>(&cur) + off, 4);
        if (have == was && call[0] == 0xE8) {
            memcpy(reinterpret_cast<uint8_t*>(&next) + off, &now, 4);
            ok = _InterlockedCompareExchange64(v, next, cur) == cur;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    DWORD tmp = 0;
    VirtualProtect(q, 8, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), call, 5);
    return ok;
}

// A page within 2 GB of the site, for the stub.
uint8_t* allocNear(const uint8_t* at) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity ? si.dwAllocationGranularity : 0x10000, base = reinterpret_cast<uintptr_t>(at);
    for (uintptr_t d = gran; d < 0x7FF00000u; d += gran)
        for (int sign = 0; sign < 2; sign++) {
            const uintptr_t a = (sign ? base + d : base - d) & ~(gran - 1);
            MEMORY_BASIC_INFORMATION mi{};
            if (!VirtualQuery(reinterpret_cast<void*>(a), &mi, sizeof(mi)) || mi.State != MEM_FREE) continue;
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(a), si.dwPageSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE)) return static_cast<uint8_t*>(p);
        }
    return nullptr;
}

// The stub: mov [rip+0x39], rcx (the slot is at +0x40); jmp [rip+0]; dq switch
bool buildStub() {
    if (g.stub) return true;
    uint8_t* s = allocNear(g.site);
    if (!s) return false;
    static const uint8_t code[] = {0x48, 0x89, 0x0D, 0x39, 0x00, 0x00, 0x00, 0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
    memcpy(s, code, sizeof(code));
    const uint64_t target = reinterpret_cast<uint64_t>(g.sw);
    memcpy(s + sizeof(code), &target, 8);
    memset(s + 0x40, 0, 8);
    FlushInstructionCache(GetCurrentProcess(), s, 0x48);
    const int64_t rel = reinterpret_cast<int64_t>(s) - reinterpret_cast<int64_t>(g.site + 5);
    if (rel != static_cast<int32_t>(rel)) return VirtualFree(s, 0, MEM_RELEASE), false;
    g.stub = s;
    g.stubRel = static_cast<int32_t>(rel);
    return true;
}
volatile uint64_t* slot() { return reinterpret_cast<volatile uint64_t*>(g.stub + 0x40); }

bool arm() {
    if (g.armed) return true;
    if (!decode()) return false;
    std::string why;
    if (!siteIsOriginal(&why)) {
        const std::string msg = "camera view mode: another mod already changed the game's camera call: " + why + "; not touching it";
        if (msg != g.lastRefusal) vhLog("%s", msg.c_str()), g.lastRefusal = msg;
        g.why = why;
        return false;
    }
    g.lastRefusal.clear();
    if (!buildStub()) return g.why = "no memory near the game for the catch stub", vhLog("camera view mode: no memory near the game for the catch stub"), false;
    int32_t rel;
    if (!peek(g.site + 1, &rel, 4)) return false;
    g.origRel = rel;
    *slot() = 0;
    if (!patchRel(g.site, g.origRel, g.stubRel)) return g.why = "the game's code can't be changed", vhLog("camera view mode: the call can't be redirected (bytes changed under us, or not writable)"), false;
    g.armed = true;
    g.armedAt = GetTickCount64();
    vhLog("camera view mode: catching the camera component (call at game+0x%llX redirected to a stub)", static_cast<unsigned long long>(g.site - static_cast<uint8_t*>(getGameBase())));
    return true;
}
void disarm(const char* why) {
    if (!g.armed) return;
    if (patchRel(g.site, g.stubRel, g.origRel)) {
        g.armed = false;
        vhLog("camera view mode: the call is the game's own again (%s)", why);
    } else {
        // not our bytes any more: someone changed them after us; leave them alone
        g.armed = false;
        vhLog("camera view mode: the call's bytes were changed after we redirected it; left alone (%s)", why);
    }
}

bool isComponent(uint64_t c) {
    uint64_t vt = 0, s5 = 0;
    return c > 0x10000 && peek(reinterpret_cast<void*>(c), &vt, 8) && vt > 0x10000 && peek(reinterpret_cast<void*>(vt + 5 * 8), &s5, 8) && s5 == reinterpret_cast<uint64_t>(g.update);
}
bool readInt(uint64_t at, int* v) { return peek(reinterpret_cast<void*>(at), v, 4); }
bool writeInt(uint64_t at, int v) { return poke(reinterpret_cast<void*>(at), &v, 4); }

void fault(const char* what) {
    g.faulted = true;
    g.want = -1, g.wrote = false, g.restoring = false;
    disarm("fault");
    vhLog("camera view mode: %s faulted; turned off for this session", what);
}

}  // namespace

// Each frame on the game's thread: the component is caught or checked, and the request written.
void camViewTick() {
    if (!g.ok || g.faulted) return;
    const ULONGLONG now = GetTickCount64();
    if (g.armed) {
        const uint64_t c = *slot();
        if (c && isComponent(c)) {
            g.comp = c;
            disarm("component caught");
            vhLog("camera view mode: caught the camera component");
        } else if (now - g.armedAt > kCatchMs) {
            disarm("no component in 5 s");
            g.retryAt = now + kRetryMs;
        }
    }
    if (g.comp && !isComponent(g.comp)) g.comp = 0;  // a new character, a death, a load
    if (!g.comp) {
        if (!g.armed && (g.want >= 0 || g.restoring) && now >= g.retryAt) arm();
        return;
    }
    if (g.want >= 0) {
        int cur = 0;
        if (!readInt(g.comp + g.offRequest, &cur)) return fault("reading the view request");
        if (!g.wrote) g.saved = cur, g.wrote = true;
        if (cur != g.want && !writeInt(g.comp + g.offRequest, g.want)) fault("writing the view request");
    } else if (g.restoring) {
        int mode = 0;
        if (!readInt(g.comp + g.offMode, &mode)) return fault("reading the view");
        if (mode == 0 || now > g.restoreBy) {
            if (!writeInt(g.comp + g.offRequest, g.saved)) return fault("giving the view request back");
            g.restoring = g.wrote = false, g.saved = -1;
        } else if (!writeInt(g.comp + g.offRequest, 0)) {
            fault("asking for the third person view");
        }
    }
}

// On reload: the request is given back (the view goes to third person first, as -1 never switches back); the state outlives the plugins.
void camViewDrop() {
    if (!g.ok) return;
    g.want = -1;
    if (g.wrote) g.restoring = true, g.restoreBy = GetTickCount64() + kRestoreMs;
}

// The crash report: the state of the redirect, and whether the fault is in its stub.
std::string camViewCrashNote(const void* faultAt) {
    if (!g.decoded) return "";
    char line[200];
    const bool inStub = g.stub && faultAt >= g.stub && faultAt < g.stub + 0x1000;
    snprintf(line, sizeof(line), "Camera view mode: %s%s; request %d; component %s%s\n", g.ok ? (g.armed ? "the call at the site is redirected" : "the call is the game's own") : "not used on this build",
             g.faulted ? " (turned off after a fault)" : "", g.want, g.comp ? "held" : "none", inStub ? "; THE FAULT IS IN THE CATCH STUB" : "");
    return line;
}

// The byte rules the install uses, for the self-test against a made-up call: 1 patched, 0 the bytes were not WAS.
bool camViewPatchRelForTest(uint8_t* call, int32_t was, int32_t now) { return patchRel(call, was, now); }

VH_API int cameraViewMode() {
    if (!onScriptThread()) return -2;
    if (g.faulted || !decode()) return -2;
    if (!g.comp) {
        if (!arm() && !g.armed) return -2;
        return -1;
    }
    int mode = -1;
    if (!readInt(g.comp + g.offMode, &mode)) return fault("reading the view"), -2;
    return mode;
}

VH_API BOOL cameraViewModeSet(int mode) {
    if (!onScriptThread()) return FALSE;
    if (mode != -1 && mode != 0 && mode != g.first) return vhLog("cameraViewModeSet: a view is 0 (third person), 2 (first person) or -1 (give it back), not %d", mode), FALSE;
    if (g.faulted || !decode()) return FALSE;
    if (mode == -1) {
        g.want = -1;
        if (g.wrote) g.restoring = true, g.restoreBy = GetTickCount64() + kRestoreMs;
        return TRUE;
    }
    g.restoring = false;
    if (!g.comp && !g.armed && !arm()) return FALSE;
    g.want = mode;
    return TRUE;
}
