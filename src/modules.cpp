// Built-in features that can be swapped while the game runs (src/module.h says what a module is). Each has a copy built
// into ViceHook.dll; a file of its name in ViceHookModules beside ViceHook.dll (ViceHookModules/plates.asi) takes its
// place, at the start or by the console's `module swap plates`. The plugin loader reads mods/*.asi only, so it never
// sees that folder.
//
// The exports stay in ViceHook.dll and call the module through moduleEnter and moduleLeave. A swap runs on the game's
// thread at the end of a tick (modulesTick), in this order:
//   1. The new file is copied and loaded, and its version and header checked. Anything wrong: the old one stays.
//   2. The exports are closed (they answer FALSE), and calls already inside get 1 second to come out. When they don't,
//      the exports open on the old one again.
//   3. The old one's stop puts the game back, and any hook it left is taken out.
//   4. The new one's start runs, and the exports open on it. When it fails or faults, the old one starts again.
//   5. The old copy is never unloaded: a thread may still be on its last instructions.
#include "../sdk/inc/main.h"
#include "core.h"
#include "modguard.h"
#include "module.h"

#include <MinHook.h>

#include <atomic>
#include <cstdarg>
#include <cstring>
#include <map>
#include <mutex>

#include "vh_modhash.h"

const ModuleInfo* platesModule();  // platemod.cpp

namespace {

constexpr DWORD kDrainMs = 1000;
constexpr size_t kOriginal = 16;

struct Slot {
    const char* name;
    const ModuleInfo* (*builtIn)();
    // The exports' side: any thread
    volatile LONG open, inside;
    const void* table;
    // The tick thread writes these under g_textLock; `module` and the bug report read them
    const ModuleInfo* live;
    std::string from;  // "built in", or the file with its build and hash
    std::string lastSwap, lastStop;
    int swaps;
    bool asked;
};
Slot g_slots[MODULE_COUNT] = {{"plates", platesModule}};
std::mutex g_textLock;
std::wstring g_copies;  // the plugin copies' folder; empty: files are loaded where they are
int g_copyCount;

// ---- Hooks of modules -----------------------------------------------------------------------------------------------
// A hooked function keeps its MinHook entry for good, because MH_RemoveHook frees the way to the original, and a thread
// that was on its way into the detour may still need it. MinHook ties an entry to one detour and two copies of a module
// have two, so the entry leads to a gate: a jump of ViceHook's own that is turned to the copy that has the hook now, and
// to the game's code when none has. Taking a hook out turns the gate and disables the entry; nothing is ever freed.
struct Hooked {
    std::string bytes;         // its first bytes, read before the first hook on it
    uint8_t* gate;             // jmp [gate + 8]
    void* original;            // MinHook's way to the game's code; null: no entry yet
    const ModuleInfo* owner;   // null: the hook is out
    volatile LONG* inside;
};
std::map<void*, Hooked> g_hooks;
std::mutex g_hookLock;

bool drained(volatile LONG* inside, DWORD ms) {
    const ULONGLONG until = GetTickCount64() + ms;
    while (InterlockedCompareExchange(inside, 0, 0) != 0) {
        if (GetTickCount64() >= until) return false;
        Sleep(1);
    }
    return true;
}

void turn(const Hooked& h, void* to) { InterlockedExchangePointer(reinterpret_cast<void* volatile*>(h.gate + 8), to); }

uint8_t* makeGate() {
    const uint8_t jump[8] = {0xFF, 0x25, 0x02, 0, 0, 0, 0xCC, 0xCC};  // jmp [rip + 2]: the address in the 8 bytes after these
    auto* gate = static_cast<uint8_t*>(VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!gate) return nullptr;
    memcpy(gate, jump, sizeof(jump));
    FlushInstructionCache(GetCurrentProcess(), gate, sizeof(jump));
    return gate;
}

BOOL hostHook(const ModuleInfo* self, void* target, void* detour, void** original, volatile LONG* inside) {
    if (!self || !target || !detour || !original || !inside || stoodDown()) return FALSE;
    std::lock_guard<std::mutex> lock(g_hookLock);
    if (!g_hooks.count(target)) {
        char bytes[kOriginal];
        if (!memRead(target, bytes, sizeof(bytes))) return vhLog("module %s: the function to hook can't be read", self->name), FALSE;
        g_hooks[target].bytes.assign(bytes, sizeof(bytes));
    }
    Hooked& h = g_hooks[target];
    if (h.owner) return vhLog("module %s: the function is hooked already", self->name), FALSE;
    if (!h.gate && !(h.gate = makeGate())) return vhLog("module %s: no memory for the hook", self->name), FALSE;
    MH_STATUS s = MH_OK;
    if (!h.original) {
        void* way = nullptr;
        if ((s = MH_CreateHook(target, h.gate, &way)) == MH_OK) h.original = way;
    }
    if (s == MH_OK) {
        *original = h.original;
        turn(h, detour);
        s = MH_EnableHook(target);
        if (s == MH_ERROR_ENABLED) s = MH_OK;  // it could not be disabled the last time
        if (s != MH_OK) turn(h, h.original);
    }
    if (s != MH_OK) return vhLog("module %s: the hook failed (%s)", self->name, MH_StatusToString(s)), FALSE;
    h.owner = self;
    h.inside = inside;
    return TRUE;
}

// Takes the hook on TARGET out of the game and gives the threads in the detour a second to come out. One that stays longer,
// or gets to the detour late, still ends well: the detour and its way to the original are never freed. The caller holds g_hookLock.
void takeOut(void* target, Hooked& h) {
    turn(h, h.original);
    const MH_STATUS s = MH_DisableHook(target);
    if (s != MH_OK) vhLog("module %s: the hook could not be taken out (%s); it leads to the game's own code", h.owner->name, MH_StatusToString(s));
    Sleep(20);  // a thread on the detour's first instructions gets to its counter
    if (!drained(h.inside, kDrainMs)) vhLog("module %s: a thread is still in its hook after 1 second; the hook is off", h.owner->name);
    h.owner = nullptr;
    h.inside = nullptr;
}

BOOL hostUnhook(const ModuleInfo* self, void* target) {
    std::lock_guard<std::mutex> lock(g_hookLock);
    const auto it = g_hooks.find(target);
    if (it == g_hooks.end() || !self || it->second.owner != self) return FALSE;
    takeOut(target, it->second);
    return TRUE;
}

// Every hook OWNER still has comes out: how many there were
int hooksOut(const ModuleInfo* owner) {
    std::lock_guard<std::mutex> lock(g_hookLock);
    int n = 0;
    for (auto& [target, h] : g_hooks)
        if (h.owner == owner) takeOut(target, h), n++;
    return n;
}

int hooksOf(const ModuleInfo* owner) {
    std::lock_guard<std::mutex> lock(g_hookLock);
    int n = 0;
    for (const auto& [target, h] : g_hooks) n += h.owner == owner;
    return n;
}

// "the game's own bytes are back at 1 of 1", over every function a module ever hooked
std::string bytesBack() {
    std::lock_guard<std::mutex> lock(g_hookLock);
    int back = 0;
    for (const auto& [target, h] : g_hooks) {
        char now[kOriginal];
        back += memRead(target, now, sizeof(now)) && !memcmp(now, h.bytes.data(), sizeof(now));
    }
    return "the game's own bytes are back at " + std::to_string(back) + " of " + std::to_string(g_hooks.size());
}

// ---- What a module gets ---------------------------------------------------------------------------------------------
uint8_t* hostPattern(const char* name) { return patternNamed(name); }
BOOL hostStoodDown() { return stoodDown() ? TRUE : FALSE; }
void hostAsScript(void (*fn)(void*), void* arg) { asScriptOf(nullptr, fn, arg); }
BOOL hostRead(const void* address, void* out, size_t size) { return memRead(address, out, size); }
const ModuleHost kHost = {sizeof(ModuleHost), vhLog, hostPattern, hostRead, hostStoodDown, hostHook, hostUnhook, vehiclePointer, hostAsScript};

// ---- Files ----------------------------------------------------------------------------------------------------------
// Safe mode: no module file is loaded, at the start or at a swap, so the built-in ones serve.
bool modulesHeldBack() { return modGuardSafeMode(); }

std::wstring moduleFile(const Slot& s) { return vhDir() + L"\\ViceHookModules\\" + std::wstring(s.name, s.name + strlen(s.name)) + L".asi"; }

// The file's SHA-256 in hex, "?" when it can't be made. Windows' own (bcrypt.dll), looked up so ViceHook doesn't import it.
std::string fileHash(const std::wstring& path) {
    using HashFn = LONG(WINAPI*)(void* alg, UCHAR* secret, ULONG secretSize, UCHAR* in, ULONG inSize, UCHAR* out, ULONG outSize);
    std::string bytes;
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return "?";
    char buf[4096];
    for (size_t n; (n = fread(buf, 1, sizeof(buf), f)) > 0;) bytes.append(buf, n);
    fclose(f);
    HMODULE dll = LoadLibraryExW(L"bcrypt.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto hash = dll ? reinterpret_cast<HashFn>(reinterpret_cast<void*>(GetProcAddress(dll, "BCryptHash"))) : nullptr;
    UCHAR out[32];
    void* const sha256 = reinterpret_cast<void*>(static_cast<uintptr_t>(0x41));  // BCRYPT_SHA256_ALG_HANDLE
    if (!hash || hash(sha256, nullptr, 0, reinterpret_cast<UCHAR*>(bytes.data()), static_cast<ULONG>(bytes.size()), out, sizeof(out)) != 0) return "?";
    std::string hex;
    for (UCHAR b : out) {
        char two[3];
        snprintf(two, sizeof(two), "%02x", b);
        hex += two;
    }
    return hex;
}

std::string versionText(uint32_t v) { return std::to_string(v >> 16) + "." + std::to_string(v >> 8 & 0xFF) + "." + std::to_string(v & 0xFF); }

// Runs the file's ViceModule and copies what it gives, the part that never moves first: 0, 1 it faulted, 2 null
int readInfo(ModuleEntry entry, const ModuleInfo** info, ModuleInfo* copy) {
    __try {
        *info = entry();
        if (!*info) return 2;
        memcpy(copy, *info, offsetof(ModuleInfo, name));
        copy->hash[sizeof(copy->hash) - 1] = 0;
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
}

// The rest of it, for a file whose version and header fit: false when something is missing or the name is another one's
bool infoWhole(const ModuleInfo* m, const char* name) {
    __try {
        return m->size == sizeof(ModuleInfo) && m->name && m->build && m->start && m->stop && m->table && !strcmp(m->name, name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Loads S's module file: null and WHY when it isn't one for this ViceHook. FROM names it for the log.
const ModuleInfo* loadFile(const Slot& s, std::string* from, std::string* why) {
    const std::string file = std::string("ViceHookModules\\") + s.name + ".asi";
    std::wstring path = moduleFile(s);
    if (!g_copies.empty()) {  // a copy, so the file can be built again while the game runs, and each load is a new one
        const std::wstring dir = g_copies + L"\\" + std::to_wstring(GetCurrentProcessId()) + L"-m" + std::to_wstring(++g_copyCount);
        CreateDirectoryW(g_copies.c_str(), nullptr);
        CreateDirectoryW(dir.c_str(), nullptr);
        const std::wstring copy = dir + path.substr(path.rfind(L'\\'));
        if (!CopyFileW(path.c_str(), copy.c_str(), FALSE))
            return *why = file + " could not be copied (Windows error " + std::to_string(GetLastError()) + ")", nullptr;
        path = copy;
    }
    const std::string hash = fileHash(path);
    DWORD mode = 0;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, &mode);
    HMODULE dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    const DWORD error = GetLastError();  // at once: a later call may change it
    SetThreadErrorMode(mode, nullptr);
    if (!dll) return *why = file + " did not load (Windows error " + std::to_string(error) + ")", nullptr;
    auto entry = reinterpret_cast<ModuleEntry>(reinterpret_cast<void*>(GetProcAddress(dll, "ViceModule")));
    const ModuleInfo* info = nullptr;
    ModuleInfo head = {};
    if (!entry) *why = file + " is no module: it has no ViceModule";
    else if (const int bad = readInfo(entry, &info, &head)) *why = file + (bad == 1 ? ": its ViceModule faulted" : ": its ViceModule gave nothing");
    else if (head.version != getHookVersion()) *why = file + " is for ViceHook " + versionText(head.version) + ", this is " + versionText(getHookVersion());
    else if (strcmp(head.hash, VH_MODULE_HASH) != 0) *why = file + " has the right version but was built from another src/module.h (" + std::string(head.hash).substr(0, 12) + ", this ViceHook's is " + std::string(VH_MODULE_HASH).substr(0, 12) + ")";
    else if (!infoWhole(info, s.name)) *why = file + " is not a whole " + s.name + " module";
    else {
        *from = file + ", build " + info->build + ", sha256 " + hash;
        return info;
    }
    FreeLibrary(dll);  // nothing of it was started
    return nullptr;
}

// ---- Start and stop ---------------------------------------------------------------------------------------------------
// 1 started, 0 it said no, -1 it faulted
int startModule(const ModuleInfo* m) {
    __try {
        return m->start(&kHost) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool stopModule(const ModuleInfo* m) {
    __try {
        m->stop();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void openOn(Slot& s, const ModuleInfo* m, const std::string& from) {
    {
        std::lock_guard<std::mutex> lock(g_textLock);
        s.live = m;
        s.from = from;
    }
    s.table = m->table;
    InterlockedExchange(&s.open, 1);
}

void swapEnds(Slot& s, const std::string& how) {
    vhLog("module %s: %s", s.name, how.c_str());
    std::lock_guard<std::mutex> lock(g_textLock);
    s.lastSwap = how;
}

void swapNow(Slot& s) {
    // 1. The new one, checked while the old one serves
    const ModuleInfo* next = s.builtIn();
    std::string from = "built in", why;
    if (GetFileAttributesW(moduleFile(s).c_str()) != INVALID_FILE_ATTRIBUTES) {
        next = modulesHeldBack() ? (why = "safe mode is on", nullptr) : loadFile(s, &from, &why);
        if (!next) return swapEnds(s, "refused: " + why);
    }
    const ModuleInfo* old = s.live;
    const std::string oldFrom = s.from;
    // 2. Closed, and empty
    InterlockedExchange(&s.open, 0);
    if (!drained(&s.inside, kDrainMs)) {
        InterlockedExchange(&s.open, 1);
        return swapEnds(s, "given up: a call was still inside after 1 second");
    }
    // 3. The game as it was. A slot whose last swap left nothing running has no old one.
    if (old) {
        const bool clean = stopModule(old);
        const int left = hooksOut(old);
        const std::string stopped = std::string(clean ? "" : "stop faulted, ") + std::to_string(left) + " hooks left by it, " + bytesBack();
        if (!clean || left) vhLog("module %s: %s", s.name, stopped.c_str());
        std::lock_guard<std::mutex> lock(g_textLock);
        s.lastStop = stopped;
        s.live = nullptr;
        s.from = "off";
    }
    // 4. The new one, or the old one again
    const int started = startModule(next);
    if (started == 1) {
        openOn(s, next, from);
        {
            std::lock_guard<std::mutex> lock(g_textLock);
            s.swaps++;
        }
        return swapEnds(s, "swapped to " + from);
    }
    hooksOut(next);
    why = std::string(started ? "start faulted" : "start said no") + " (" + from + ")";
    if (old && startModule(old) == 1) {
        openOn(s, old, oldFrom);
        return swapEnds(s, "refused: " + why + "; the old one runs again");
    }
    if (old) hooksOut(old);
    swapEnds(s, "failed: " + why + ", and the old one did not start again; the feature is off");
}

}  // namespace

const void* moduleEnter(ModuleId id) {
    Slot& s = g_slots[id];
    InterlockedIncrement(&s.inside);
    if (InterlockedCompareExchange(&s.open, 0, 0)) return s.table;
    InterlockedDecrement(&s.inside);
    return nullptr;
}

void moduleLeave(ModuleId id) { InterlockedDecrement(&g_slots[id].inside); }

bool moduleOpen(ModuleId id) { return InterlockedCompareExchange(&g_slots[id].open, 0, 0) != 0; }

void modulesStart(const std::wstring& copies) {
    g_copies = copies;
    for (Slot& s : g_slots) {
        std::string from = "built in", why;
        const ModuleInfo* m = nullptr;
        if (GetFileAttributesW(moduleFile(s).c_str()) != INVALID_FILE_ATTRIBUTES) {
            if (modulesHeldBack()) why = "safe mode is on";
            else m = loadFile(s, &from, &why);
            if (m) {
                const int started = startModule(m);
                if (started != 1) {
                    hooksOut(m);
                    why = (started ? "start faulted (" : "start said no (") + from + ")";
                    m = nullptr;
                }
            }
            if (m) swapEnds(s, "took the built-in one's place: " + from);
            else swapEnds(s, "refused: " + why + "; the built-in one runs");
        }
        if (!m) {
            m = s.builtIn();
            from = "built in";
            if (startModule(m) != 1) {
                swapEnds(s, "the built-in one did not start; the feature is off");
                continue;
            }
        }
        openOn(s, m, from);
    }
}

bool moduleSwapAsk(const std::string& name) {
    for (Slot& s : g_slots)
        if (_stricmp(name.c_str(), s.name) == 0) {
            std::lock_guard<std::mutex> lock(g_textLock);
            return s.asked = true;
        }
    return false;
}

void modulesTick() {
    for (Slot& s : g_slots) {
        {
            std::lock_guard<std::mutex> lock(g_textLock);
            if (!s.asked) continue;
            s.asked = false;
        }
        if (stoodDown()) swapEnds(s, "refused: ViceHook has stood down");
        else swapNow(s);
    }
}

std::vector<std::string> modulesText() {
    std::vector<std::string> lines;
    for (const Slot& s : g_slots) {
        std::lock_guard<std::mutex> lock(g_textLock);
        lines.push_back(std::string(s.name) + ": " + (s.from.empty() ? "not started" : s.from));
        lines.push_back("  hooks " + std::to_string(s.live ? hooksOf(s.live) : 0) + ", swaps " + std::to_string(s.swaps) + (s.asked ? ", a swap is waiting for the end of the tick" : ""));
        if (!s.lastSwap.empty()) lines.push_back("  last: " + s.lastSwap);
        if (!s.lastStop.empty()) lines.push_back("  last stop: " + s.lastStop);
    }
    return lines;
}
