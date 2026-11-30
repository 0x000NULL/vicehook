// ViceHook core: finds the GTA VI image VIctory mapped, binds natives by their
// own ids, runs plugin scripts on the game's script update thread, and loads
// the .asi plugins beside this DLL.
#define VICEHOOK_BUILDING
#include <windows.h>
#include <psapi.h>
#include <share.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "MinHook.h"
#include "core.h"
#include "../sdk/inc/main.h"

namespace {

constexpr uint32_t kHookVersion = 0x000100;  // 0.1.0
constexpr uint32_t kKnownBuild = 1794606036; // Xbox Series 1.0.2.1

HMODULE g_self;
std::wstring g_dir;  // folder of ViceHook.dll: plugins, log
FILE* g_log;
std::mutex g_logLock;

uint8_t* g_base;
uint32_t g_build;
std::unordered_map<uint64_t, void*> g_natives;

}  // namespace

void vhLog(const char* fmt, ...) {
    std::lock_guard<std::mutex> lock(g_logLock);
    if (!g_log) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(g_log, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

// ---------------------------------------------------------------------------
// The game image
// ---------------------------------------------------------------------------
namespace {

IMAGE_NT_HEADERS64* ntOf(uint8_t* base) {
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    return reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
}

// VIctory maps the title and the DLLs it ships (Bink, XCurl, ...) each as
// victory-image-<hash>[-p<hash>].dll, relocated; the game is by far the largest.
uint8_t* findGameImage() {
    HMODULE mods[1024];
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need)) return nullptr;
    uint8_t* best = nullptr;
    DWORD bestSize = 0;
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024); i++) {
        wchar_t name[MAX_PATH];
        if (!GetModuleBaseNameW(GetCurrentProcess(), mods[i], name, MAX_PATH)) continue;
        if (_wcsnicmp(name, L"victory-image-", 14) != 0) continue;
        DWORD size = ntOf(reinterpret_cast<uint8_t*>(mods[i]))->OptionalHeader.SizeOfImage;
        if (size > bestSize) best = reinterpret_cast<uint8_t*>(mods[i]), bestSize = size;
    }
    return bestSize >= (64u << 20) ? best : nullptr;  // under 64 MB: only the title's DLLs so far
}

IMAGE_SECTION_HEADER* textOf(uint8_t* base) {
    auto nt = ntOf(base);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (memcmp(sec[i].Name, ".text", 6) == 0) return &sec[i];
    return nullptr;
}

// Every native handler opens with `cmp dword [rcx+10h], 0` (argc) and a `js`
// to a cold block that, for a negative argc, writes the handler's 64-bit id
// with `mov r64, imm64`. Reading that id back binds natives without any
// address from a table. Checked offline against all 6,829 handlers of 1.0.2.1:
// 6,820 found, every id unique and at the expected address.
size_t scanNatives() {
    auto nt = ntOf(g_base);
    auto& pd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    auto funcs = reinterpret_cast<RUNTIME_FUNCTION*>(g_base + pd.VirtualAddress);
    size_t count = pd.Size / sizeof(RUNTIME_FUNCTION);
    auto text = textOf(g_base);
    uint32_t t0 = text->VirtualAddress, t1 = t0 + text->Misc.VirtualSize;
    std::unordered_map<uint64_t, int> seen;
    for (size_t i = 0; i < count; i++) {
        uint32_t begin = funcs[i].BeginAddress, end = funcs[i].EndAddress;
        if (begin < t0 || end > t1 || end - begin < 0x10) continue;
        uint8_t* f = g_base + begin;
        uint32_t len = std::min<uint32_t>(end - begin, 0x50);
        for (uint32_t o = 0; o + 4 <= len; o++) {
            if (f[o] != 0x83 || f[o + 1] != 0x79 || f[o + 2] != 0x10 || f[o + 3] != 0x00) continue;
            uint8_t* tgt = nullptr;
            for (uint32_t k = o + 4; k < o + 16 && k + 6 <= end - begin; k++) {
                if (f[k] == 0x78) { tgt = f + k + 2 + static_cast<int8_t>(f[k + 1]); break; }
                if (f[k] == 0x0F && f[k + 1] == 0x88) { tgt = f + k + 6 + *reinterpret_cast<int32_t*>(f + k + 2); break; }
            }
            if (!tgt || tgt < g_base + t0 || tgt + 24 > g_base + t1) break;
            for (int k = 0; k < 14; k++) {
                if ((tgt[k] == 0x48 || tgt[k] == 0x49) && tgt[k + 1] >= 0xB8 && tgt[k + 1] <= 0xBF) {
                    uint64_t id = *reinterpret_cast<uint64_t*>(tgt + k + 2);
                    if (++seen[id] == 1) g_natives[id] = f;
                    else g_natives.erase(id);  // ambiguous: never bind
                    break;
                }
            }
            break;
        }
    }
    return g_natives.size();
}

// ---------------------------------------------------------------------------
// Scripts (fibers on the game's script update thread)
// ---------------------------------------------------------------------------
struct Script {
    HMODULE module;
    void (*main)();
    void* fiber = nullptr;
    ULONGLONG wakeAt = 0;
    bool dead = false;
};

std::mutex g_scriptsLock;
std::vector<Script*> g_scripts;
std::vector<Script*> g_pending;  // registered, picked up at the next tick
Script* g_current;
void* g_tickFiber;
DWORD g_tickThread;

void WINAPI scriptEntry(void* p) {
    auto s = static_cast<Script*>(p);
    __try {
        s->main();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("script of module %p faulted (0x%08X) and was stopped", s->module, GetExceptionCode());
    }
    s->dead = true;
    for (;;) SwitchToFiber(g_tickFiber);
}

std::mutex g_kbLock;
std::vector<KeyboardHandler> g_keyboard;
BYTE g_keyWas[256];

bool gameHasFocus() {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId();
}

void pollKeyboard() {
    std::vector<KeyboardHandler> hs;
    {
        std::lock_guard<std::mutex> lock(g_kbLock);
        hs = g_keyboard;
    }
    bool focus = gameHasFocus();
    bool alt = GetAsyncKeyState(VK_MENU) < 0;
    for (int vk = 1; vk < 255; vk++) {
        bool down = focus && GetAsyncKeyState(vk) < 0;
        if (down == (g_keyWas[vk] != 0)) continue;
        g_keyWas[vk] = down;
        BYTE scan = static_cast<BYTE>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
        for (auto h : hs) h(vk, 1, scan, FALSE, alt, down ? FALSE : TRUE, down ? FALSE : TRUE);
    }
}

void runScripts() {
    {
        std::lock_guard<std::mutex> lock(g_scriptsLock);
        for (auto s : g_pending) g_scripts.push_back(s);
        g_pending.clear();
    }
    g_tickFiber = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(nullptr);
    if (!g_tickFiber) return;
    ULONGLONG now = GetTickCount64();
    for (auto s : g_scripts) {
        if (s->dead || now < s->wakeAt) continue;
        if (!s->fiber) s->fiber = CreateFiber(1 << 20, scriptEntry, s);
        if (!s->fiber) { s->dead = true; continue; }
        g_current = s;
        SwitchToFiber(s->fiber);
        g_current = nullptr;
    }
    std::lock_guard<std::mutex> lock(g_scriptsLock);
    for (auto it = g_scripts.begin(); it != g_scripts.end();) {
        if ((*it)->dead) {
            if ((*it)->fiber) DeleteFiber((*it)->fiber);
            delete *it;
            it = g_scripts.erase(it);
        } else {
            ++it;
        }
    }
}

// ---------------------------------------------------------------------------
// The tick
// ---------------------------------------------------------------------------
// The game's scripts run on worker threads of its job system, and nearly all
// of them call PLAYER_PED_ID every frame (about 100,000 call sites in 722
// programs). ViceHook detours that native's handler and runs the plugin
// scripts there once per game frame (GET_FRAME_COUNT changes): on the game's
// update path, with a game script thread current. Fibers may resume on
// another OS thread than they last ran on. Never two ticks at once.
//
// Always inside the same game script thread: many ped and entity flags
// (visible, invincible, frozen, ignored by police, ...) are keyed by the
// current script thread's id, so a flag set under one script can only be
// cleared under that script. The thread elected is the one that calls
// PLAYER_PED_ID on the most frames; if it stops (its script ended) a new one
// is elected. Plugin scripts wait while an election runs (~2 s).
struct NativeContext {
    uint64_t* args;
    uint64_t* ret;
    int32_t argc;
    int32_t retc;
};
using Handler = void (*)(NativeContext*);
constexpr uint64_t kPlayerPedId = 0x6471F11FF69D8A77ull, kGetFrameCount = 0x030EFF3E882056A7ull,
                   kThisThread = 0x9410969FAAADA3CBull;  // GET_ID_OF_THIS_THREAD
constexpr int64_t kElectFrames = 60, kLostFrames = 90;
Handler g_origPlayerPedId, g_frameCount, g_thisThread;
std::atomic<bool> g_ticking{false};
int64_t g_lastFrame = -1;
int64_t g_electStart = -1;
int64_t g_chosen = -1, g_chosenSeen;
struct Seen { int64_t id, frames, last; };
std::vector<Seen> g_seen;
int g_ticks, g_reports;
ULONGLONG g_reportStart;

void report(ULONGLONG now) {
    if (g_reports >= 6) return;
    if (!g_reportStart) g_reportStart = now;
    g_ticks++;
    if (now - g_reportStart < 10000) return;
    vhLog("script ticks: %.1f per second over 10 s, in game script thread %lld", g_ticks / 10.0,
          static_cast<long long>(g_chosen));
    g_ticks = 0;
    g_reportStart = now;
    g_reports++;
}

int64_t callInt(Handler h) {
    uint64_t ret[4] = {};
    NativeContext ctx{nullptr, ret, 0, 1};
    h(&ctx);
    return static_cast<int64_t>(static_cast<int32_t>(ret[0]));
}

// true when this call should tick
bool elected(int64_t frame, int64_t thread) {
    if (g_chosen >= 0) {
        if (thread == g_chosen) { g_chosenSeen = frame; return true; }
        if (frame - g_chosenSeen < kLostFrames) return false;
        vhLog("game script thread %lld stopped: electing another", static_cast<long long>(g_chosen));
        g_chosen = -1;
        g_electStart = -1;
    }
    if (g_electStart < 0) { g_electStart = frame; g_seen.clear(); }
    auto it = std::find_if(g_seen.begin(), g_seen.end(), [&](const Seen& s) { return s.id == thread; });
    if (it == g_seen.end()) g_seen.push_back({thread, 1, frame});
    else if (it->last != frame) { it->frames++; it->last = frame; }
    if (frame - g_electStart < kElectFrames || g_seen.empty()) return false;
    auto best = std::max_element(g_seen.begin(), g_seen.end(), [](const Seen& x, const Seen& y) {
        return x.frames != y.frames ? x.frames < y.frames : x.id > y.id;
    });
    g_chosen = best->id;
    g_chosenSeen = frame;
    vhLog("plugin scripts run in game script thread %lld (calls on %lld of %lld frames, %zu threads seen)",
          static_cast<long long>(g_chosen), static_cast<long long>(best->frames),
          static_cast<long long>(frame - g_electStart), g_seen.size());
    return g_chosen == thread;
}

void onTick() {
    int64_t frame = callInt(g_frameCount);
    if (frame == g_lastFrame) return;
    int64_t thread = callInt(g_thisThread);
    if (thread <= 0 || !elected(frame, thread)) return;
    g_lastFrame = frame;
    g_tickThread = GetCurrentThreadId();
    report(GetTickCount64());
    overlayBeginFrame();
    pollKeyboard();
    runScripts();
    overlayEndFrame();
    g_tickThread = 0;
}

void tickGuarded() {
    __try {
        onTick();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("tick faulted (0x%08X)", GetExceptionCode());
        g_tickThread = 0;
    }
}

void hkPlayerPedId(NativeContext* ctx) {
    bool idle = false;
    if (ctx->argc >= 0 && g_ticking.compare_exchange_strong(idle, true)) {
        tickGuarded();
        g_ticking = false;
    }
    g_origPlayerPedId(ctx);
}

// ---------------------------------------------------------------------------
// Start
// ---------------------------------------------------------------------------
void loadPlugins() {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_dir + L"\\*.asi").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) {
        vhLog("no .asi plugins in the ViceHook folder");
        return;
    }
    do {
        std::wstring path = g_dir + L"\\" + fd.cFileName;
        HMODULE m = LoadLibraryW(path.c_str());
        char name[MAX_PATH];
        WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, MAX_PATH, nullptr, nullptr);
        if (m) vhLog("plugin %s loaded", name);
        else vhLog("plugin %s did not load (Windows error %lu)", name, GetLastError());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

DWORD WINAPI start(void*) {
    for (int i = 0; !(g_base = findGameImage()); i++) {
        if (i == 6000) { vhLog("no VIctory game image after 10 minutes: ViceHook stays off"); return 0; }
        Sleep(100);
    }
    g_build = ntOf(g_base)->FileHeader.TimeDateStamp;
    vhLog("game image at %p, build %u%s", g_base, g_build,
          g_build == kKnownBuild ? " (Xbox Series 1.0.2.1)" : " (UNKNOWN build: natives bind by id, may still work)");
    vhLog("natives bound: %zu", scanNatives());

    auto ped = g_natives.find(kPlayerPedId), frames = g_natives.find(kGetFrameCount),
         thread = g_natives.find(kThisThread);
    if (ped == g_natives.end() || frames == g_natives.end() || thread == g_natives.end()) {
        vhLog("PLAYER_PED_ID, GET_FRAME_COUNT or GET_ID_OF_THIS_THREAD missing: ViceHook stays off");
        return 0;
    }
    g_frameCount = reinterpret_cast<Handler>(frames->second);
    g_thisThread = reinterpret_cast<Handler>(thread->second);
    void* target = ped->second;
    MH_STATUS st = MH_Initialize();
    if (st == MH_OK) st = MH_CreateHook(target, reinterpret_cast<void*>(&hkPlayerPedId), reinterpret_cast<void**>(&g_origPlayerPedId));
    if (st == MH_OK) st = MH_EnableHook(target);
    if (st != MH_OK) { vhLog("hooking the tick failed (%s): ViceHook stays off", MH_StatusToString(st)); return 0; }
    ped->second = reinterpret_cast<void*>(g_origPlayerPedId);  // plugins' own calls skip the detour
    vhLog("tick on PLAYER_PED_ID at game+0x%llX", static_cast<unsigned long long>(static_cast<uint8_t*>(target) - g_base));

    overlayStart();
    loadPlugins();
    vhLog("ready");
    return 0;
}

}  // namespace

// ---------------------------------------------------------------------------
// Exports
// ---------------------------------------------------------------------------
VH_API void scriptRegister(HMODULE module, void (*main)()) {
    std::lock_guard<std::mutex> lock(g_scriptsLock);
    g_pending.push_back(new Script{module, main});
    vhLog("script registered by module %p", module);
}

VH_API void scriptUnregister(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_scriptsLock);
    for (auto s : g_scripts) if (s->module == module) s->dead = true;
    g_pending.erase(std::remove_if(g_pending.begin(), g_pending.end(), [&](Script* s) {
        if (s->module != module) return false;
        delete s;
        return true;
    }), g_pending.end());
}

VH_API void scriptWait(DWORD ms) {
    Script* s = g_current;
    if (!s || GetCurrentFiber() != s->fiber) return;  // not inside a script fiber
    s->wakeAt = GetTickCount64() + ms;
    SwitchToFiber(g_tickFiber);
}

namespace {
uint64_t g_args[32];
uint64_t g_ret[16];
int g_argc;
uint64_t g_id;
std::unordered_map<uint64_t, bool> g_warned;

void warnOnce(uint64_t id, const char* what) {
    if (g_warned[id]) return;
    g_warned[id] = true;
    vhLog("native 0x%016llX: %s", static_cast<unsigned long long>(id), what);
}

int callHandler(void* handler, NativeContext* ctx) {
    __try {
        reinterpret_cast<Handler>(handler)(ctx);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return static_cast<int>(GetExceptionCode());
    }
}
}  // namespace

VH_API void nativeInit(uint64_t id) {
    g_id = id;
    g_argc = 0;
}

VH_API void nativePush64(uint64_t cell) {
    if (g_argc < 32) g_args[g_argc++] = cell;
}

VH_API uint64_t* nativeCall() {
    memset(g_ret, 0, sizeof(g_ret));
    if (GetCurrentThreadId() != g_tickThread || !g_current) {
        warnOnce(g_id, "called outside a script fiber: refused");
        return g_ret;
    }
    auto it = g_natives.find(g_id);
    if (it == g_natives.end()) {
        warnOnce(g_id, "not in this game build");
        return g_ret;
    }
    NativeContext ctx{g_args, g_ret, g_argc, 4};
    if (int code = callHandler(it->second, &ctx)) {
        char msg[64];
        snprintf(msg, sizeof(msg), "faulted (0x%08X)", static_cast<unsigned>(code));
        warnOnce(g_id, msg);
        memset(g_ret, 0, sizeof(g_ret));
    }
    return g_ret;
}

VH_API BOOL nativeExists(uint64_t id) { return g_natives.count(id) ? TRUE : FALSE; }

VH_API void keyboardHandlerRegister(KeyboardHandler handler) {
    std::lock_guard<std::mutex> lock(g_kbLock);
    g_keyboard.push_back(handler);
}

VH_API void keyboardHandlerUnregister(KeyboardHandler handler) {
    std::lock_guard<std::mutex> lock(g_kbLock);
    g_keyboard.erase(std::remove(g_keyboard.begin(), g_keyboard.end(), handler), g_keyboard.end());
}

VH_API uint32_t getGameVersion() { return g_build; }
VH_API uint32_t getHookVersion() { return kHookVersion; }
VH_API void logLine(const char* utf8) { vhLog("%s", utf8); }
VH_API void* getGameBase() { return g_base; }

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void*) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    g_self = inst;
    DisableThreadLibraryCalls(inst);
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(inst, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/"));
    g_log = _wfsopen((g_dir + L"\\ViceHook.log").c_str(), L"w", _SH_DENYNO);  // readable while the game runs
    vhLog("ViceHook %d.%d.%d", kHookVersion >> 16, (kHookVersion >> 8) & 0xFF, kHookVersion & 0xFF);
    if (HANDLE t = CreateThread(nullptr, 0, start, nullptr, 0, nullptr)) CloseHandle(t);
    return TRUE;
}
