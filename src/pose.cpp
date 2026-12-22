// Bone poses (pedBoneRotationSet, pedBoneTransformSet and pedBonesSet, docs/PLUGINS.md): a ped's bone turned, moved and scaled on top of its
// animation, every frame, until it is cleared or the plugins reload. A bone has one entry that holds a rotation, a transform (a
// position offset and a scale) or both. Nothing is hooked until the first call that sets one (B45: a game where no plugin
// asks has the game's own pose code untouched), and the hooks do nothing while no entry is on. The entries are in
// src/bonetable.h; this file has the hooks, the game's look-ups and the exports.
//
// Once per skeleton per frame the game builds the pose from the animation's output (P_POSE_PASS, build 1.0.2.1
// game+0x4DA5740: skeleton, animation output, the bones' places in it). For each bone it fetches the local pose
// (P_POSE_LOCAL, game+0x4DA5A80, a leaf: out, output, places, the bone's record in the skeleton data) and then turns
// it into the object pose from the parent's, parents first. Both are hooked: the pass looks up the entries of the skeleton
// being built (for that thread), and lets go at once of a skeleton that has none; the fetch turns the local rotation of a bone
// that has a rotation set, so the bones under it follow. A pose entry is 48 bytes: rotation quaternion (x, y, z, w), position, scale.
//
// The skeleton of a ped: its entity (P_ENTITY_REF, a 16-byte reference to the entity) and the entity's skeleton
// (P_SKELETON, game+0x4E258A0). The skeleton holds its parts' bone data at +0x18 (one pointer per part, the count at
// +0x14); a part's bone count is the u16 at +0x6C and its bone records (0x50 bytes each) start at +0x28. A bone's
// index, as GET_PED_BONE_INDEX gives it, counts the bones of the parts before its own.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "bonetable.h"
#include "core.h"
#include "callpatch.h"

#include <MinHook.h>
#include <intrin.h>
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

constexpr uint64_t kGetPedBoneIndex = 0x41A551CEC0BD72F7ull;

BoneTable g_bones;
bool g_hooked = false;
ULONGLONG g_hookTried = 0;
std::atomic<bool> g_saidFull{false};  // the full table is said once until the plugins reload

using PassFn = void(__fastcall*)(void* skeleton, void* output, void* places);
using LocalFn = void(__fastcall*)(float* out, const void* output, const uint16_t* places, const float* record);
PassFn g_pass = nullptr;
LocalFn g_local = nullptr;
// The changed bones of the skeleton this thread builds now, by record.
thread_local const BoneView::Bone* t_bones = nullptr;
thread_local int t_count = 0;

struct PassTime {  // [debug] perf_log: what a pass took
    std::atomic<uint64_t> ns{0}, n{0};
};
enum { kPassNone, kPassOther, kPassChanged, kPassKinds };  // no bone set at all, a skeleton with none, one with some
PassTime g_passTime[kPassKinds];

int runPass(void* skeleton, void* output, void* places) {
    if (!g_bones.used()) return g_pass(skeleton, output, places), kPassNone;
    struct Held {  // the view stays as it is until the pass is over
        int view = 0;
        const BoneView* bones = nullptr;
        const BoneView::Bone* wasBones = t_bones;
        int wasCount = t_count;
        ~Held() {
            t_bones = wasBones, t_count = wasCount;
            if (bones) g_bones.release(view);
        }
    } held;
    const BoneView::Group* group = nullptr;
    held.bones = g_bones.acquire(skeleton, &held.view, &group);
    t_bones = held.bones ? held.bones->bones + group->first : nullptr;
    t_count = held.bones ? group->count : 0;
    g_pass(skeleton, output, places);
    return held.bones ? kPassChanged : kPassOther;
}

void __fastcall hkPass(void* skeleton, void* output, void* places) {
    if (!g_perfLog.load(std::memory_order_relaxed)) {
        runPass(skeleton, output, places);
        return;
    }
    const double from = perfMs();
    PassTime& t = g_passTime[runPass(skeleton, output, places)];
    t.ns.fetch_add(static_cast<uint64_t>((perfMs() - from) * 1e6), std::memory_order_relaxed);
    t.n.fetch_add(1, std::memory_order_relaxed);
}

// A times B (rotate by B in A's frame), quaternions as x, y, z, w.
void mul(const float* a, const float* b, float* o) {
    o[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    o[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    o[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    o[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
}

void __fastcall hkLocal(float* out, const void* output, const uint16_t* places, const float* record) {
    g_local(out, output, places, record);
    const BoneView::Bone* const end = t_bones + t_count;
    if (t_bones == end) return;
    const auto* row = reinterpret_cast<const uint8_t*>(record);
    const BoneView::Bone* b =
        std::lower_bound(t_bones, end, row, [](const BoneView::Bone& x, const uint8_t* at) { return static_cast<const uint8_t*>(x.record) < at; });
    for (; b != end && b->record == record; b++) {
        if (b->parts & kBoneRot) {
            float q[4];
            mul(out, b->q, q);
            memcpy(out, q, sizeof(q));
        }
        // the entry's position is at out[4..6] and its scale at out[8..10]: three 16-byte rows, rotation, position, scale
        if (b->parts & kBoneXform)
            for (int i = 0; i < 3; i++) out[4 + i] += b->pos[i], out[8 + i] *= b->scale[i];
    }
}

// The pass calls the fetch once (build 1.0.2.1 at pass+0x251: E8 rel32). MinHook can't hook the fetch itself (its
// second instruction is AVX, which MinHook's decoder doesn't know), so that call is pointed at a stub of ours instead:
// a 12-byte absolute jump to hkLocal, in memory within 2 GB of the call. Unpatched on nothing: the stub stays for good.
constexpr size_t kFetchCall = 0x251;

bool ensureHooks() {
    if (g_hooked) return true;
    if (!patternNeed({P_POSE_PASS, P_POSE_LOCAL}).empty() || stoodDown()) return false;
    const ULONGLONG now = GetTickCount64();
    if (g_hookTried && now - g_hookTried < 5000) return false;  // MinHook may not run yet: tried again later
    g_hookTried = now;
    auto* pass = pattern(P_POSE_PASS).at;
    void* local = pattern(P_POSE_LOCAL).at;
    g_local = reinterpret_cast<LocalFn>(local);
    MH_STATUS s = MH_CreateHook(pass, reinterpret_cast<void*>(&hkPass), reinterpret_cast<void**>(&g_pass));
    if (s == MH_OK) s = MH_EnableHook(pass);
    if (s != MH_OK) {
        MH_RemoveHook(pass);
        vhLog("bone poses: hooking the pose pass failed (%s)", MH_StatusToString(s));
        return false;
    }
    // MinHook moved the pass's first bytes; the call sits further in, untouched
    if (!pointCall(pass + kFetchCall, local, reinterpret_cast<void*>(&hkLocal))) {
        MH_DisableHook(pass);
        MH_RemoveHook(pass);
        vhLog("bone poses: the pass's call of the pose fetch isn't where it was in build 1.0.2.1 (+0x%zX)", kFetchCall);
        return false;
    }
    g_hooked = true;
    vhLog("bone poses: ready");
    return true;
}

constexpr int kParts = 8;  // a skeleton's parts looked at

// The game's look-ups. Script thread. The skeleton is found each frame for each ped with a changed bone (bonePosesTick), so this uses
// memRead's check, which asks about the pages alone.
struct GameBones : BoneLookup {
    void* entity(const Entity& ped) override {
        using RefFn = void*(__fastcall*)(const Entity*);
        return reinterpret_cast<RefFn>(pattern(P_ENTITY_REF).at)(&ped);
    }
    // SHAPE is made of the parts and their bone counts: another model on the same skeleton object has another one.
    const void* skeleton(void* entity, uint64_t* shape) override {
        using SkelFn = void*(__fastcall*)(void*);
        auto* skel = static_cast<const uint8_t*>(reinterpret_cast<SkelFn>(pattern(P_SKELETON).at)(entity));
        if (!memReadable(skel, 0x1E0)) return nullptr;
        uint64_t h = 0xCBF29CE484222325ull;
        auto mix = [&](uint64_t v) { h = (h ^ v) * 0x100000001B3ull; };
        const int parts = *reinterpret_cast<const int*>(skel + 0x14);
        mix(static_cast<uint64_t>(parts));
        for (int p = 0; p < parts && p < kParts; p++) {
            auto* part = *reinterpret_cast<const uint8_t* const*>(skel + 0x18 + p * 8);
            mix(reinterpret_cast<uint64_t>(part));
            if (!memReadable(part, 0x70)) break;
            mix(*reinterpret_cast<const uint16_t*>(part + 0x6C));
            mix(*reinterpret_cast<const uint64_t*>(part + 0x28));
        }
        *shape = h;
        return skel;
    }
    const void* record(const Entity& ped, const void* skeleton, int tag) override {
        nativeInit(kGetPedBoneIndex);
        nativePush64(ped.a), nativePush64(ped.b), nativePush64(static_cast<uint64_t>(static_cast<int64_t>(tag)));
        int index = static_cast<int>(*nativeCall());
        if (index < 0) return nullptr;
        auto* skel = static_cast<const uint8_t*>(skeleton);
        const int parts = *reinterpret_cast<const int*>(skel + 0x14);
        for (int p = 0; p < parts && p < kParts; p++) {
            auto* part = *reinterpret_cast<const uint8_t* const*>(skel + 0x18 + p * 8);
            if (!memReadable(part, 0x70)) return nullptr;
            const int count = *reinterpret_cast<const uint16_t*>(part + 0x6C);
            if (index < count) {
                auto* rows = *reinterpret_cast<const uint8_t* const*>(part + 0x28);
                return rows ? rows + static_cast<size_t>(index) * 0x50 : nullptr;
            }
            index -= count;
        }
        return nullptr;
    }
};

void quatFromDegrees(float x, float y, float z, float* q) {  // X, then Y, then Z, about the bone's own axes
    const float k = 3.14159265f / 360.f;
    const float cx = std::cos(x * k), sx = std::sin(x * k), cy = std::cos(y * k), sy = std::sin(y * k);
    const float cz = std::cos(z * k), sz = std::sin(z * k);
    const float qx[4] = {sx, 0, 0, cx}, qy[4] = {0, sy, 0, cy}, qz[4] = {0, 0, sz, cz};
    float t[4];
    mul(qx, qy, t);
    mul(t, qz, q);
}

// [debug] perf_log: every 10 s what a pass took on average, beside how many bones are set.
void logPasses() {
    static ULONGLONG said = 0;
    const ULONGLONG now = GetTickCount64();
    if (!said) said = now;
    if (now - said < 10000) return;
    said = now;
    double us[kPassKinds];
    unsigned long long n[kPassKinds];
    for (int i = 0; i < kPassKinds; i++) {
        n[i] = g_passTime[i].n.exchange(0);
        const uint64_t ns = g_passTime[i].ns.exchange(0);
        us[i] = n[i] ? static_cast<double>(ns) / 1000.0 / static_cast<double>(n[i]) : 0;
    }
    if (n[kPassNone] + n[kPassOther] + n[kPassChanged] == 0) return;
    vhLog("bone poses: %d bones set; a pose pass took %.2f us with none set (%llu), %.2f us for another skeleton (%llu), %.2f us for a changed one (%llu)",
          g_bones.used(), us[kPassNone], n[kPassNone], us[kPassOther], n[kPassOther], us[kPassChanged], n[kPassChanged]);
}

}  // namespace

// Each frame on the game's thread: a ped's skeleton can change (a new model, a ped gone), so it is found again.
void bonePosesTick() {
    if (g_perfLog.load(std::memory_order_relaxed) && g_hooked) logPasses();
    GameBones look;
    g_bones.tick(look);
}

void bonePosesDrop() {
    g_bones.dropAll();
    g_saidFull = false;
}

void bonePosesDropFor(HMODULE module) { g_bones.dropOwner(module); }

namespace {
// The plugin a call came from, by the call's return address.
HMODULE ownerOf(void* from) {
    HMODULE owner = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(from), &owner);
    return owner;
}

bool turnGood(float x, float y, float z) { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
bool transformGood(const float* pos, const float* scale) {  // false for NaN too
    for (int i = 0; i < 3; i++)
        if (!(std::fabs(pos[i]) <= 1.0f) || !(scale[i] >= 0.1f && scale[i] <= 4.0f)) return false;
    return true;
}

// Sets one bone's rotation or transform.
BOOL setBone(const char* what, Ped ped, BoneChange change, HMODULE owner) {
    if (!onScriptThread()) return FALSE;
    if (std::string off = patternNeed({P_ENTITY_REF, P_SKELETON, P_POSE_PASS, P_POSE_LOCAL}); !off.empty())
        return vhLog("%s: %s", what, off.c_str()), FALSE;
    GameBones look;
    uint64_t shape = 0;
    void* entity = look.entity(ped);
    const void* skel = entity ? look.skeleton(entity, &shape) : nullptr;
    if (skel) change.record = look.record(ped, skel, change.tag);
    if (!change.record) return vhLog("%s: no ped, skeleton or bone 0x%X", what, change.tag), FALSE;
    if (!ensureHooks()) return FALSE;
    if (!g_bones.apply(ped, skel, shape, &change, 1, owner)) return vhLog("%s: %d bones are changed already, the most", what, kMaxBones), FALSE;
    return TRUE;
}

// What an entry of pedBonesSet asks for. False when it asks for nothing, or has a number that is not allowed.
bool changeOf(const VhBonePose& b, BoneChange& c) {
    if (b.flags & ~(VH_BONE_ROTATION | VH_BONE_TRANSFORM | VH_BONE_CLEAR)) return false;
    const int parts = (b.flags & VH_BONE_ROTATION ? kBoneRot : 0) | (b.flags & VH_BONE_TRANSFORM ? kBoneXform : 0);
    c.tag = b.tag;
    if (b.flags & VH_BONE_CLEAR) return c.clear = parts ? parts : kBoneRot | kBoneXform, true;
    if (!parts) return false;
    if ((parts & kBoneRot) && !turnGood(b.rot[0], b.rot[1], b.rot[2])) return false;
    if ((parts & kBoneXform) && !transformGood(b.pos, b.scale)) return false;
    c.set = parts;
    if (parts & kBoneRot) quatFromDegrees(b.rot[0], b.rot[1], b.rot[2], c.q);
    if (parts & kBoneXform) memcpy(c.pos, b.pos, sizeof(c.pos)), memcpy(c.scale, b.scale, sizeof(c.scale));
    return true;
}
}  // namespace

VH_API BOOL pedBoneRotationSet(Ped ped, int boneTag, float x, float y, float z) {
    if (!turnGood(x, y, z)) return FALSE;
    BoneChange c;
    c.tag = boneTag, c.set = kBoneRot;
    quatFromDegrees(x, y, z, c.q);
    return setBone("pedBoneRotationSet", ped, c, ownerOf(_ReturnAddress()));
}

VH_API void pedBoneRotationClear(Ped ped, int boneTag) { g_bones.clear(ped, boneTag, kBoneRot); }

VH_API BOOL pedBoneTransformSet(Ped ped, int boneTag, float tx, float ty, float tz, float sx, float sy, float sz) {
    BoneChange c;
    c.tag = boneTag, c.set = kBoneXform;
    c.pos[0] = tx, c.pos[1] = ty, c.pos[2] = tz;
    c.scale[0] = sx, c.scale[1] = sy, c.scale[2] = sz;
    if (!transformGood(c.pos, c.scale))
        return vhLog("pedBoneTransformSet: an offset is at most 1 m each way and a scale 0.1 to 4 (got %g %g %g, %g %g %g)", static_cast<double>(tx),
                     static_cast<double>(ty), static_cast<double>(tz), static_cast<double>(sx), static_cast<double>(sy), static_cast<double>(sz)), FALSE;
    return setBone("pedBoneTransformSet", ped, c, ownerOf(_ReturnAddress()));
}

VH_API void pedBoneTransformClear(Ped ped, int boneTag) { g_bones.clear(ped, boneTag, kBoneXform); }

constexpr int kMaxEntries = 1024;  // of one list; more is a wrong count, and each entry is written to

VH_API int pedBonesSet(Ped ped, VhBonePose* bones, int n, int stride) {
    const HMODULE owner = ownerOf(_ReturnAddress());
    if (!bones || n <= 0 || n > kMaxEntries || stride < static_cast<int>(sizeof(VhBonePose)) || stride % 4) return 0;
    auto entry = [&](int i) -> VhBonePose& {
        return *reinterpret_cast<VhBonePose*>(reinterpret_cast<uint8_t*>(bones) + static_cast<size_t>(i) * static_cast<size_t>(stride));
    };
    for (int i = 0; i < n; i++) entry(i).result = 0;
    if (!onScriptThread()) return -1;
    if (std::string off = patternNeed({P_ENTITY_REF, P_SKELETON, P_POSE_PASS, P_POSE_LOCAL}); !off.empty())
        return vhLog("pedBonesSet: %s", off.c_str()), -1;
    // every number and every bone is looked at before the first change
    GameBones look;
    uint64_t shape = 0;
    void* entity = look.entity(ped);
    const void* skel = entity ? look.skeleton(entity, &shape) : nullptr;
    std::vector<BoneChange> changes;
    std::vector<int> from;  // the entry each change is of
    bool sets = false;
    for (int i = 0; i < n; i++) {
        BoneChange c;
        if (!changeOf(entry(i), c)) continue;
        if (c.set) {
            if (skel) c.record = look.record(ped, skel, c.tag);
            if (!c.record) continue;
            sets = true;
        }
        changes.push_back(c), from.push_back(i);
    }
    if (changes.empty()) return 0;
    if (sets && !ensureHooks()) return -1;
    const int made = g_bones.apply(ped, skel, shape, changes.data(), static_cast<int>(changes.size()), owner);
    for (size_t i = 0; i < changes.size(); i++) entry(from[i]).result = changes[i].done;
    if (made < static_cast<int>(changes.size()) && !g_saidFull.exchange(true))
        vhLog("pedBonesSet: %d bones are changed already, the most", kMaxBones);
    return made;
}
