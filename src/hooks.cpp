// Hooks for plugins (hookInstall, hookRemove; docs/PLUGINS.md): an inline detour by MinHook on any function, with the
// bytes the plugin expects there checked first. Refused while ViceHook stands down. A plugin's hooks are taken out when
// it is unloaded, before its DLL goes; the way to the original stays (gate.h). A refused hook is logged with both names:
// the plugin that asked and the module that has the function.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "gate.h"
#include "tickcall.h"

#include <MinHook.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace {
struct Hook {
    int id;
    HMODULE module;
    void* target;
};
std::mutex g_lock;
std::vector<Hook> g_hooks;
std::vector<HMODULE> g_had;  // the modules that ever had a hook, until hooksHad asks
int g_nextId = 1;

// What was logged already: a mod may try the same hook every frame. WHO asked for TARGET, OTHER has it (null: not known).
enum Why { W_TAKEN, W_BYTES, W_MINHOOK, W_PATCHED };
struct Said {
    HMODULE who;
    void* target;
    Why why;
    HMODULE other;
};
std::vector<Said> g_said;

bool firstTime(HMODULE who, void* target, Why why, HMODULE other) {
    std::lock_guard<std::mutex> lock(g_lock);
    for (const Said& s : g_said)
        if (s.who == who && s.target == target && s.why == why && s.other == other) return false;
    if (g_said.size() >= 1024) return false;  // a mod that tries function after function
    g_said.push_back({who, target, why, other});
    return true;
}

// The names below ask the Windows loader, so they are never asked for under g_lock: a plugin that hooks in its DllMain
// has the loader's lock and waits for g_lock.
std::string fileOf(HMODULE m) {
    wchar_t path[MAX_PATH];
    char out[MAX_PATH * 3];
    if (m && GetModuleFileNameW(m, path, MAX_PATH)) {
        const wchar_t* slash = wcsrchr(path, L'\\');
        if (WideCharToMultiByte(CP_UTF8, 0, slash ? slash + 1 : path, -1, out, sizeof(out), nullptr, nullptr) > 0) return out;
    }
    snprintf(out, sizeof(out), "module %p", static_cast<void*>(m));
    return out;
}
bool inGame(const void* p) {
    size_t size = 0;
    auto base = static_cast<const uint8_t*>(getGameImage(&size));
    return base && p >= base && p < base + size;
}
std::string placeOf(const void* p) {
    size_t size = 0;
    auto at = static_cast<const uint8_t*>(p);
    auto base = static_cast<const uint8_t*>(getGameImage(&size));
    char out[32];
    if (base && at >= base && at < base + size) {
        snprintf(out, sizeof(out), "game+0x%llX", static_cast<unsigned long long>(at - base));
        return out;
    }
    if (const HMODULE m = moduleOf(p)) {
        snprintf(out, sizeof(out), "+0x%llX", static_cast<unsigned long long>(at - reinterpret_cast<const uint8_t*>(m)));
        return fileOf(m) + out;
    }
    snprintf(out, sizeof(out), "%p", p);
    return out;
}

// Where the jump at AT goes, null when there is none: the forms hook libraries write.
const uint8_t* jumpFrom(const uint8_t* at) {
    uint8_t b[14];
    int32_t d;
    const uint8_t* to = nullptr;
    if (!memRead(at, b, sizeof(b))) return nullptr;
    if (b[0] == 0xE9) return memcpy(&d, b + 1, 4), at + 5 + d;       // jmp rel32
    if (b[0] == 0xEB) return at + 2 + static_cast<int8_t>(b[1]);     // jmp rel8
    if (b[0] == 0x48 && b[1] == 0xB8 && b[10] == 0xFF && b[11] == 0xE0) return memcpy(&to, b + 2, 8), to;  // mov rax; jmp rax
    if (b[0] == 0x49 && b[1] == 0xBB && b[10] == 0x41 && b[11] == 0xFF && b[12] == 0xE3) return memcpy(&to, b + 2, 8), to;  // r11
    const int rex = b[0] == 0x48 ? 1 : 0;
    if (b[rex] != 0xFF || b[rex + 1] != 0x25) return nullptr;
    memcpy(&d, b + rex + 2, 4);  // jmp [rip+d]
    const uint8_t* slot = at + rex + 6 + d;
    // A DLL's own jump through its import table (kernel32's functions start so) is no patch. A patch has the address right
    // after the jump or in memory of its own. A game image that a launcher mapped is no module to Windows, so its range is
    // asked for.
    const HMODULE m = moduleOf(slot);
    if (d && ((m && m == moduleOf(at)) || (inGame(slot) && inGame(at)))) return nullptr;
    return memRead(slot, &to, sizeof(to)) ? to : nullptr;
}
// Is there code at P? Bytes of another game build can look like a jump, but to nowhere.
bool codeAt(const void* p) {
    MEMORY_BASIC_INFORMATION i;
    const DWORD run = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return VirtualQuery(p, &i, sizeof(i)) && i.State == MEM_COMMIT && (i.Protect & run) && !(i.Protect & PAGE_GUARD);
}
// Is there a jump out of its module at the start of TARGET? OTHER gets the module the jump ends in, ViceHook's own for a
// hook of ViceHook's (MinHook's way and the gate of gate.h are followed), null for memory that is in no module.
bool patched(const void* target, HMODULE* other) {
    *other = nullptr;
    const uint8_t* at = jumpFrom(static_cast<const uint8_t*>(target));
    const HMODULE home = at ? moduleOf(target) : nullptr;
    bool left = false;
    for (int i = 0; at && i < 6; i++, at = jumpFrom(at)) {
        if (!codeAt(at)) return false;
        const HMODULE m = moduleOf(at);
        if (m && m != home) return *other = m, true;
        left = !m && !inGame(at);
    }
    return left;
}
std::string jumpText(HMODULE other) {
    return other ? "a jump into " + fileOf(other) : std::string("a jump into memory some module allocated");
}

// The module that has TARGET through hookInstall, by HOLDER; false when none has.
bool taken(const void* target, HMODULE* holder) {
    std::lock_guard<std::mutex> lock(g_lock);
    for (const Hook& h : g_hooks)
        if (h.target == target) return *holder = h.module, true;
    return false;
}
int refuseTaken(HMODULE module, void* target, HMODULE holder) {
    if (firstTime(module, target, W_TAKEN, holder))
        vhLog("hooks: %s can't hook %s: %s has hooked it already (one hook a function)", fileOf(module).c_str(),
              placeOf(target).c_str(), holder == module ? "the same plugin" : fileOf(holder).c_str());
    return 0;
}


// The hook is out; the way to the original stays, for a thread that is still in the detour (gate.h)
bool removeLocked(std::vector<Hook>::iterator it) {
    bool ok = gateClose(it->target) == MH_OK;
    if (!ok) vhLog("hooks: the hook on %p could not be removed", it->target);
    g_hooks.erase(it);
    return ok;
}
}  // namespace

void hooksDrop(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_lock);
    for (auto it = g_hooks.begin(); it != g_hooks.end();) {
        if (it->module != module) { ++it; continue; }
        removeLocked(it);
        it = g_hooks.begin();
    }
    g_said.erase(std::remove_if(g_said.begin(), g_said.end(),
                                [&](const Said& s) { return s.who == module || s.other == module; }), g_said.end());
}

void hookBytesDiffer(HMODULE module, void* target) {
    if (stoodDown()) return;
    HMODULE holder = nullptr;
    if (taken(target, &holder)) return void(refuseTaken(module, target, holder));
    if (!firstTime(module, target, W_BYTES, nullptr)) return;
    HMODULE other = nullptr;
    const bool jump = patched(target, &other);
    vhLog("hooks: %s can't hook %s: the bytes there are not the ones it expects (%s)", fileOf(module).c_str(),
          placeOf(target).c_str(), jump ? ("they are " + jumpText(other)).c_str() : "another game build, or something changed them");
}

bool hookBytesSame(const void* target, const void* expected, size_t size) {
    uint8_t have[64];
    if (size > sizeof(have) || !memRead(target, have, size)) return false;
    tickCallGameBytes(target, have, size);
    return memcmp(have, expected, size) == 0;
}

// Whether MODULE ever had a hook, also one it took out itself. Asked once, as the module goes.
bool hooksHad(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_lock);
    auto it = std::find(g_had.begin(), g_had.end(), module);
    if (it == g_had.end()) return false;
    g_had.erase(it);
    return true;
}

VH_API int hookInstall(HMODULE module, void* target, void* detour, void** original, const void* expected, int expectedSize) {
    if (stoodDown() || !target || !detour || !original || expectedSize < 0 || expectedSize > 64 || (expectedSize && !expected))
        return 0;
    // The tick runs inside PLAYER_PED_ID, so inside a plugin's detour on it: a reload, which runs in the tick, always
    // finds that thread there, and each one would keep one more old copy of the plugin in memory. Its first bytes are the
    // game's now, so MinHook alone wouldn't refuse it.
    if (tickTarget(target)) {
        vhLog("hooks: module %p asked for a hook on PLAYER_PED_ID: refused, ViceHook's own tick runs inside it, so every plugin reload would keep an old copy in memory", module);
        return 0;
    }
    HMODULE holder = nullptr;
    if (taken(target, &holder)) return refuseTaken(module, target, holder);  // first: its jump changed the bytes
    if (expectedSize && !hookBytesSame(target, expected, static_cast<size_t>(expectedSize))) return hookBytesDiffer(module, target), 0;
    HMODULE other = nullptr;
    const bool jump = patched(target, &other);
    int id = 0;
    MH_STATUS st = MH_OK;
    bool late = false;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (auto& h : g_hooks)
            if (h.target == target) late = true, holder = h.module;  // hooked on another thread since the look above
        if (!late && (st = gateOpen(target, detour, original)) == MH_OK) {
            g_hooks.push_back({id = g_nextId++, module, target});
            if (std::find(g_had.begin(), g_had.end(), module) == g_had.end()) g_had.push_back(module);
        }
    }
    if (late) return refuseTaken(module, target, holder);
    if (!id) {
        if (firstTime(module, target, W_MINHOOK, nullptr))  // a plugin's hook is in g_hooks, so "created" means one of ViceHook's own
            vhLog("hooks: %s can't hook %s: %s", fileOf(module).c_str(), placeOf(target).c_str(),
                  st == MH_ERROR_ALREADY_CREATED ? "ViceHook itself has hooked it (one hook a function)" : MH_StatusToString(st));
    } else if (jump && firstTime(module, target, W_PATCHED, other)) {
        vhLog("hooks: %s hooked %s, which starts with %s already: this hook is in front of that one", fileOf(module).c_str(),
              placeOf(target).c_str(), jumpText(other).c_str());
    }
    return id;
}

VH_API BOOL hookRemove(int id) {
    std::lock_guard<std::mutex> lock(g_lock);
    auto it = std::find_if(g_hooks.begin(), g_hooks.end(), [&](const Hook& h) { return h.id == id; });
    return it != g_hooks.end() && removeLocked(it) ? TRUE : FALSE;
}
