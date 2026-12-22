// W8: anim scenes for plugins (animScene* exports). An anim scene is the game's .zas state machine: states, transitions on its
// own variables, and the peds and props it plays. The game's scripts make one with a native, bind their peds, start it and set
// its variables; ViceHook does the same through the scene's script methods.
//
// How (build 1.0.2.1, research in roadmap work/w8-scene-vtable.md): the make native (_0x6E60C14FB1196778) returns a managed
// script object. The garbage collector frees it (and the scene with it) within about 60 frames unless something holds it, so
// it is pinned with the engine's strong handle (the pin pattern, as spawn.cpp holds its tasks) and unpinned on release. The
// object moves, so every call reads where the handle points first. Its methods are found by name hash, not by slot number:
// the object's type record has an interface map {u32 type token, u32 first vtable slot}; the token's script type record (the
// program's 136-byte records) has a method table {u32 name hash, u32, u64 signature, u16 flags, u16 slot}; vtable[first +
// slot] is a builtin method index, and the builtin method table (pattern scene_methods) holds a 0x30-byte record per index
// with the code at +0x20. A method takes {u64* cells, u64* result}: cells[0] the object, then one 8-byte cell per argument.
// Script thread only: the natives, the pin and the program lookup all need it.
#define VICEHOOK_BUILDING
#include <windows.h>
#include <intrin.h>

#include <cstring>
#include <mutex>

#include "core.h"
#include "../sdk/inc/main.h"

namespace {
constexpr uint64_t kMakeScene = 0x6E60C14FB1196778ull;   // (scene hash, flags, 0, 0, 1) -> the scene's script object
constexpr uint64_t kEnterScene = 0xF9BD99BB3DCD64FDull;  // TASK_ENTER_ANIM_SCENE(ped, request)
constexpr int kScenes = 16;

// The scene methods used, by name hash (slots in build 1.0.2.1 in the comment: work/w8-t3111-slots.json).
enum Method { M_START, M_STARTED, M_PLAYING, M_LOADED, M_ORIGIN, M_BIND, M_SET_BOOL, M_GET_BOOL, M_SET_FLOAT, M_GET_FLOAT, M_SET_INT,
              M_GET_INT, M_SET_HASH, M_GET_HASH, M_STATE, M_HANDLE, M_COUNT };
constexpr uint32_t kMethodHash[M_COUNT] = {
    0x903552FE,  // s0 start
    0x152D01D0,  // s1 started
    0xC5177966,  // s2 playing
    0xD1C980A8,  // s4 loaded
    0x5EC0ED81,  // s48 origin (position, rotation, int)
    0xD54B0BF6,  // s56 bind an entity to an entry (entry, entity, 0)
    0x21CAE173,  // s63 set a bool variable (hash, value, 0)
    0xB1F0B127,  // s64 get a bool variable
    0x2678B63B,  // s68 set a float variable (hash, value, 0, 0)
    0x44293574,  // s69 get a float variable
    0x2DED4D7A,  // s70 set an int variable (hash, value, 0)
    0x990AC877,  // s71 get an int variable
    0x9F72484A,  // s72 set a hash variable (hash, value, 0)
    0x0267B6DB,  // s73 get a hash variable
    0x10A7CDD7,  // s84 the current state's hash
    0x8CECD385,  // s85 the scene's 16-byte handle (for TASK_ENTER_ANIM_SCENE)
};
struct Call {
    uint64_t* cells;
    uint64_t* ret;
    uint64_t pad[6];
};
using MethodFn = void (*)(Call*);

struct Scene {
    int id;  // 0: free
    HMODULE module;
    uint64_t holder[4];  // the strong handle (holder[0])
    uint64_t typeRec;    // the object's type record when made: a different one means the object is gone
    uint8_t request[0x40];  // TASK_ENTER_ANIM_SCENE's request, kept with the scene
};
std::mutex g_lock;
Scene g_scenes[kScenes];
int g_next = 1;
uint64_t (*g_target)(uint32_t) = vhStrongTarget;  // selftest puts its own in both
uint8_t* (*g_block)() = vhGameBlock;
uint64_t g_methodsRec;  // the type record the methods below were found for
MethodFn g_method[M_COUNT];

template <typename T> bool rd(uint64_t a, T* out) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

DWORD pinCall(EnginePattern p, void* a, void* b) {
    __try {
        reinterpret_cast<void (*)(void*, void*)>(pattern(p).at)(a, b);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return GetExceptionCode();
    }
}

// The object's type record. The header's high byte is the garbage collector's and changes while the object lives.
uint64_t typeRecOf(uint64_t obj) {
    uint64_t header = 0;
    return obj && rd(obj, &header) ? header & 0x00FFFFFFFFFFFFFFull : 0;
}

// The scene's script type (the interface the scene object's methods are registered on), by its 64-bit hash: the engine's own
// start-up code looks it up by the first, then the second (build 1.0.2.1 game+0x1D7B45B and +0x1D7B53F).
constexpr uint64_t kSceneType[2] = {0x4672013ED3CDCAC8ull, 0xC4C00828E4029999ull};

// Finds the methods for the object's type, once per type record. False when one is missing (what was seen is logged once).
bool findMethods(uint64_t obj) {
    const uint64_t rec = typeRecOf(obj);
    if (!rec) return false;
    if (rec == g_methodsRec) return true;
    static bool said;
    uint64_t vt = 0, imap = 0, global = 0, table = 0;
    uint16_t vn = 0, in = 0;
    if (!rd(rec + 0x58, &vt) || !rd(rec + 0x7E, &vn) || !rd(rec + 0x60, &imap) || !rd(rec + 0x80, &in) || !vt || !imap || in > 16) return false;
    global = reinterpret_cast<uint64_t>(pattern(P_SCENE_METHODS).at);
    if (!global || !rd(global, &table) || !table) return false;
    uint32_t token = 0;
    uint64_t trec = 0;
    for (uint64_t h : kSceneType)
        if (!trec) trec = vhTypeRecordByHash(h, &token);
    // The interface's first vtable slot: the map entry with the type's token
    uint32_t first = 0xFFFFFFFFu;
    char seen[256] = "";
    size_t k = 0;
    for (uint16_t i = 0; i < in; i++) {
        uint64_t entry = 0;
        if (!rd(imap + 8ull * i, &entry)) break;
        k += snprintf(seen + k, k < sizeof(seen) ? sizeof(seen) - k : 0, " %08X:%u", static_cast<uint32_t>(entry), static_cast<uint32_t>(entry >> 32));
        if (trec && static_cast<uint32_t>(entry) == token) first = static_cast<uint32_t>(entry >> 32);
    }
    uint64_t mt = 0;
    uint32_t mc = 0;
    MethodFn found[M_COUNT] = {};
    if (trec && (!rd(trec + 0x28, &mt) || !rd(trec + 0x30, &mc))) mt = 0;
    if (trec && mt && mc <= 4096 && first == 0xFFFFFFFFu) {
        // No map entry carries the token (the map's tokens may count differently): take the one entry whose methods end exactly
        // at the end of the vtable (in build 1.0.2.1: first slot 5, 109 methods, 114 entries).
        uint32_t top = 0;
        for (uint32_t j = 0; j < mc; j++) {
            uint16_t slot = 0;
            if (rd(mt + 32ull * j + 0x12, &slot) && slot + 1u > top) top = slot + 1u;
        }
        int fits = 0;
        for (uint16_t i = 0; i < in; i++) {
            uint64_t entry = 0;
            if (rd(imap + 8ull * i, &entry) && !(static_cast<uint32_t>(entry) & 0x80000000u) && static_cast<uint32_t>(entry >> 32) + top == vn)
                fits++, first = static_cast<uint32_t>(entry >> 32);
        }
        if (fits != 1) first = 0xFFFFFFFFu;
    }
    if (trec && first != 0xFFFFFFFFu && mt && mc <= 4096)
        for (uint32_t j = 0; j < mc; j++) {
            uint32_t hash = 0;
            uint16_t flags = 0, slot = 0;
            if (!rd(mt + 32ull * j, &hash) || !rd(mt + 32ull * j + 0x10, &flags) || !rd(mt + 32ull * j + 0x12, &slot)) break;
            if ((flags & 0x410) != 0x410) continue;  // the engine's own name lookup takes only entries with both bits
            for (int m = 0; m < M_COUNT; m++) {
                if (kMethodHash[m] != hash || found[m] || first + slot >= vn) continue;
                uint64_t e = 0, brec = 0, code = 0;
                if (!rd(vt + 8ull * (first + slot), &e) || (e >> 32) != 0xFF || !rd(table + 8ull * (e & 0xFFFF), &brec) || !rd(brec + 0x20, &code) ||
                    !code)
                    continue;
                found[m] = reinterpret_cast<MethodFn>(code);
            }
        }
    for (int m = 0; m < M_COUNT; m++)
        if (!found[m]) {
            if (!said)
                said = true, vhLog("anim scenes: the scene method 0x%08X was not found on this game build (type record %s, token %u, interface map%s, "
                                   "first slot %d of %u, %u methods)",
                                   kMethodHash[m], trec ? "found" : "not found", token, seen, static_cast<int>(first), vn, mc);
            return false;
        }
    memcpy(g_method, found, sizeof(found));
    g_methodsRec = rec;
    return true;
}

// The scene's object now, or 0 when it is gone (the handle points elsewhere, or at another type).
uint64_t objectOf(const Scene& s) {
    const uint64_t obj = g_target(static_cast<uint32_t>(s.holder[0]));
    return obj && typeRecOf(obj) == s.typeRec ? obj : 0;
}

// Calls method M on the object with ARGS; RET gets the first two result cells. False on a fault.
bool callMethod(uint64_t obj, Method m, const uint64_t* args, int n, uint64_t* ret = nullptr) {
    uint64_t cells[12] = {obj}, result[4] = {};
    for (int i = 0; i < n && i < 11; i++) cells[1 + i] = args[i];
    Call c{cells, result, {}};
    __try {
        g_method[m](&c);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (ret) ret[0] = result[0], ret[1] = result[1];
    return true;
}

Scene* sceneById(int id) {  // g_lock held
    for (auto& s : g_scenes)
        if (id && s.id == id) return &s;
    return nullptr;
}

// Frees the scene's place. The handle is given back only while it still points at the scene: another object's owner may
// have it by now.
void releaseLocked(Scene& s) {
    if (s.holder[0] && objectOf(s)) pinCall(P_UNPIN, s.holder, nullptr);
    s = Scene{};
}

// Frees the place of a scene the game dropped, so it is logged once. Off the script thread no handle can be read, and
// nothing is freed. True when S was gone.
bool dropIfGone(Scene& s, const char* what) {
    if (!s.id || !g_block() || objectOf(s)) return false;
    vhLog("%s: the game dropped scene %d, its place is free again", what, s.id);
    releaseLocked(s);
    return true;
}

// The scene's object with its methods found, or 0 (no such scene, gone, or no methods). g_lock held.
uint64_t ready(int id, const char* what) {
    Scene* s = sceneById(id);
    if (!s || dropIfGone(*s, what)) return 0;
    const uint64_t obj = objectOf(*s);
    return obj && findMethods(obj) ? obj : 0;
}
}  // namespace

// The 32 bits a whole number goes into the scene as, or false for one that doesn't fit KIND (or isn't a number).
bool animSceneWhole(int kind, double value, uint32_t* cell) {
    const double top = kind == VH_SCENE_INT ? 2147483647.0 : 4294967295.0;
    if (!(value >= -2147483648.0 && value <= top)) return false;
    *cell = static_cast<uint32_t>(static_cast<int64_t>(value));
    return true;
}

int animSceneFakeForTest(uint64_t (*target)(uint32_t), uint8_t* (*block)(), uint64_t typeRec) {
    std::lock_guard<std::mutex> lock(g_lock);
    g_target = target ? target : vhStrongTarget, g_block = block ? block : vhGameBlock;
    if (!target) return 0;
    for (auto& s : g_scenes)
        if (!s.id) return s.id = g_next++, s.holder[0] = 1, s.typeRec = typeRec, s.id;
    return 0;
}

void animScenesDrop(HMODULE module) {
    std::lock_guard<std::mutex> lock(g_lock);
    for (auto& s : g_scenes)
        if (s.id && s.module == module) releaseLocked(s);
}

VH_API int animSceneMake(uint32_t scene, const float* origin) {
    if (!layoutsKnown() || !pattern(P_PIN).at || !pattern(P_UNPIN).at || !pattern(P_SCENE_METHODS).at)
        return vhLog("animSceneMake: anim scenes are not known on this game build"), 0;
    if (!vhGameBlock()) return vhLog("animSceneMake: call it from the script thread"), 0;
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(_ReturnAddress()), &m);
    std::lock_guard<std::mutex> lock(g_lock);
    Scene* s = nullptr;
    for (auto& x : g_scenes) {
        dropIfGone(x, "animSceneMake");
        if (!x.id) s = s ? s : &x;
    }
    if (!s) return vhLog("animSceneMake: %d scenes are held already", kScenes), 0;
    nativeInit(kMakeScene);
    nativePush64(scene), nativePush64(0), nativePush64(0), nativePush64(0), nativePush64(1);  // flags 0, as the story scripts make theirs
    const uint64_t obj = nativeCall()[0];
    const uint64_t rec = typeRecOf(obj);
    if (!rec) return vhLog("animSceneMake: the game made no scene for 0x%08X", scene), 0;
    Scene fresh{};
    if (pinCall(P_PIN, fresh.holder, reinterpret_cast<void*>(obj)) || !static_cast<uint32_t>(fresh.holder[0]))
        return vhLog("animSceneMake: the scene could not be held"), 0;
    fresh.typeRec = rec, fresh.module = m;
    if (!findMethods(obj)) return pinCall(P_UNPIN, fresh.holder, nullptr), 0;
    if (origin) {
        float pos[4] = {origin[0], origin[1], origin[2], 0.f}, rot[4] = {0.f, 0.f, origin[3], 0.f};
        uint64_t a[5] = {};
        memcpy(a, pos, 16), memcpy(a + 2, rot, 16), a[4] = 2;  // the int the game's scripts pass
        callMethod(obj, M_ORIGIN, a, 5);
    }
    fresh.id = g_next++;
    *s = fresh;
    return s->id;
}

VH_API BOOL animSceneRelease(int id) {
    std::lock_guard<std::mutex> lock(g_lock);
    Scene* s = sceneById(id);
    if (!s || !g_block()) return FALSE;  // off the script thread it can't be let go: the place stays taken
    releaseLocked(*s);
    return TRUE;
}

VH_API BOOL animSceneBind(int id, uint32_t entry, Entity entity) {
    std::lock_guard<std::mutex> lock(g_lock);
    const uint64_t obj = ready(id, "animSceneBind");
    uint64_t r[2] = {};
    const uint64_t a[4] = {entry, entity.a, entity.b, 0};
    return obj && callMethod(obj, M_BIND, a, 4, r) && !static_cast<uint8_t>(r[0]) ? TRUE : FALSE;  // the bind gives 0 when it took
}

VH_API BOOL animSceneStart(int id) {
    std::lock_guard<std::mutex> lock(g_lock);
    const uint64_t obj = ready(id, "animSceneStart");
    return obj && callMethod(obj, M_START, nullptr, 0) ? TRUE : FALSE;
}

VH_API BOOL animSceneEnter(int id, Entity ped, uint32_t entry) {
    std::lock_guard<std::mutex> lock(g_lock);
    Scene* s = sceneById(id);
    const uint64_t obj = ready(id, "animSceneEnter");
    uint64_t handle[2] = {};
    if (!s || !obj || !callMethod(obj, M_HANDLE, nullptr, 0, handle)) return FALSE;
    // The request TASK_ENTER_ANIM_SCENE reads: +8 the scene's handle, +0x18 the entry, +0x1C a float, +0x20 flags (9, as the
    // story scripts pass), +0x28 a time in ms, +0x2C to +0x34 floats; -1 for "the scene's own".
    uint8_t* q = s->request;
    const float none = -1.f;
    const uint64_t flags = 9;
    const uint32_t ms = 20000;
    memset(q, 0, sizeof(s->request));
    memcpy(q + 8, handle, 16), memcpy(q + 0x18, &entry, 4), memcpy(q + 0x1C, &none, 4), memcpy(q + 0x20, &flags, 8), memcpy(q + 0x28, &ms, 4);
    memcpy(q + 0x2C, &none, 4), memcpy(q + 0x30, &none, 4), memcpy(q + 0x34, &none, 4);
    nativeInit(kEnterScene);
    nativePush64(ped.a), nativePush64(ped.b), nativePush64(reinterpret_cast<uint64_t>(q));
    return nativeCall()[0] ? TRUE : FALSE;
}

VH_API int animSceneState(int id, uint32_t* state) {
    std::lock_guard<std::mutex> lock(g_lock);
    if (state) *state = 0;
    const uint64_t obj = ready(id, "animSceneState");
    if (!obj) return -1;
    uint64_t loaded[2] = {}, started[2] = {}, playing[2] = {}, now[2] = {};
    const uint64_t zero[1] = {};
    callMethod(obj, M_LOADED, zero, 1, loaded), callMethod(obj, M_STARTED, zero, 1, started), callMethod(obj, M_PLAYING, zero, 1, playing);
    if (state && callMethod(obj, M_STATE, nullptr, 0, now)) *state = static_cast<uint32_t>(now[0]);
    return (static_cast<uint8_t>(loaded[0]) ? 1 : 0) | (static_cast<uint8_t>(started[0]) ? 2 : 0) | (static_cast<uint8_t>(playing[0]) ? 4 : 0);
}

VH_API BOOL animSceneSet(int id, uint32_t var, int kind, double value) {
    std::lock_guard<std::mutex> lock(g_lock);
    const uint64_t obj = ready(id, "animSceneSet");
    if (!obj) return FALSE;
    uint64_t a[4] = {var, 0, 0, 0};
    uint32_t whole = 0;
    if ((kind == VH_SCENE_INT || kind == VH_SCENE_HASH) && !animSceneWhole(kind, value, &whole))
        return vhLog("animSceneSet: %.17g doesn't fit in 32 bits, so scene %d's variable 0x%08X was not set", value, id, var), FALSE;
    switch (kind) {
        case VH_SCENE_BOOL: a[1] = value != 0.0; return callMethod(obj, M_SET_BOOL, a, 3) ? TRUE : FALSE;
        case VH_SCENE_INT: a[1] = whole; return callMethod(obj, M_SET_INT, a, 3) ? TRUE : FALSE;
        case VH_SCENE_HASH: a[1] = whole; return callMethod(obj, M_SET_HASH, a, 3) ? TRUE : FALSE;
        case VH_SCENE_FLOAT: {
            const float f = static_cast<float>(value);
            memcpy(&a[1], &f, 4);
            return callMethod(obj, M_SET_FLOAT, a, 4) ? TRUE : FALSE;
        }
    }
    return FALSE;
}

VH_API BOOL animSceneGet(int id, uint32_t var, int kind, double* out) {
    if (!out) return FALSE;
    *out = 0;
    std::lock_guard<std::mutex> lock(g_lock);
    const uint64_t obj = ready(id, "animSceneGet");
    if (!obj) return FALSE;
    const uint64_t a[1] = {var};
    uint64_t r[2] = {};
    switch (kind) {
        case VH_SCENE_BOOL: if (!callMethod(obj, M_GET_BOOL, a, 1, r)) return FALSE; *out = static_cast<uint8_t>(r[0]) ? 1 : 0; return TRUE;
        case VH_SCENE_INT: if (!callMethod(obj, M_GET_INT, a, 1, r)) return FALSE; *out = static_cast<int32_t>(r[0]); return TRUE;
        case VH_SCENE_HASH: if (!callMethod(obj, M_GET_HASH, a, 1, r)) return FALSE; *out = static_cast<uint32_t>(r[0]); return TRUE;
        case VH_SCENE_FLOAT: {
            if (!callMethod(obj, M_GET_FLOAT, a, 1, r)) return FALSE;
            float f = 0;
            memcpy(&f, &r[0], 4);
            *out = f;
            return TRUE;
        }
    }
    return FALSE;
}

VH_API int animSceneList(int* out, int cap) {
    if (cap < 0 || (cap && !out)) return -1;
    std::lock_guard<std::mutex> lock(g_lock);
    int n = 0;
    for (const auto& s : g_scenes)
        if (s.id) {
            if (n < cap) out[n] = s.id;
            n++;
        }
    return n;
}
