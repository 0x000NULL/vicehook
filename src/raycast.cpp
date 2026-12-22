// raycast and worldToScreen (docs/PLUGINS.md): the game's own ray test and camera projection, with the parts that are easy to get wrong done here.
//
// The ray is START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE and then GET_SHAPE_TEST_RESULT in the same tick. The game keeps at most 10 results
// at a time, for every script together, and a result that is read is given back, so raycast always reads the one it started. The result native
// writes its end and normal with 16-byte aligned stores, so all it writes goes into aligned buffers here, whatever the caller's struct sits on.
// It writes nothing at all unless it answers 2, and only the hit flag on a miss.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstring>

namespace {

constexpr uint64_t kProbe = 0x5CE1AA79C886F927ull;   // START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE
constexpr uint64_t kResult = 0xAEF704E212175383ull;  // GET_SHAPE_TEST_RESULT
constexpr uint64_t kScreen = 0x3374F13934AF2850ull;  // GET_SCREEN_COORD_FROM_WORLD_COORD

// A Vector3 argument is two cells: x and y, then z
void push(const Vector3& v) {
    const float f[4] = {v.x, v.y, v.z, 0};
    uint64_t c[2];
    memcpy(c, f, sizeof c);
    nativePush64(c[0]), nativePush64(c[1]);
}
void pushAddress(const void* p) { nativePush64(reinterpret_cast<uint64_t>(p)); }

// A ray is asked for every frame, so each reason is logged once
void sayOnce(std::atomic<bool>& said, const char* text) {
    if (!said.exchange(true)) vhLog("%s", text);
}
bool finite(const Vector3* v) { return v && std::isfinite(v->x) && std::isfinite(v->y) && std::isfinite(v->z); }
std::atomic<bool> g_rayPoint, g_screenPoint, g_rayThread, g_rayStart, g_rayResult, g_screenThread;

}  // namespace

VH_API int raycast(const Vector3* from, const Vector3* to, int flags, Entity ignore, int options, VhRayHit* hit) {
    if (hit) memset(hit, 0, sizeof *hit);
    if (!finite(from) || !finite(to)) return sayOnce(g_rayPoint, "raycast: from and to need to be points with finite numbers, refused."), -1;
    if (!scriptCanCall()) return sayOnce(g_rayThread, "raycast: called outside a script's tick, refused. It works on the script thread only."), -1;
    nativeInit(kProbe);
    push(*from), push(*to);
    nativePush64(static_cast<uint32_t>(flags));
    nativePush64(ignore.a), nativePush64(ignore.b);
    nativePush64(static_cast<uint32_t>(options));
    const uint32_t handle = static_cast<uint32_t>(nativeCall()[0]);
    if (nativeLastFault() || !handle)
        return sayOnce(g_rayStart, "raycast: the game did not start the ray. All 10 of its shape test results are in use, or the native is missing or failed."), -1;

    alignas(16) uint64_t struck[2] = {};
    alignas(16) float end[4] = {}, normal[4] = {};
    alignas(16) Entity entity[1] = {};
    nativeInit(kResult);
    nativePush64(handle);
    pushAddress(struck), pushAddress(end), pushAddress(normal), pushAddress(entity);
    nativePush64(1);  // the entity stays zero unless it is a vehicle, a ped or an object
    const uint32_t state = static_cast<uint32_t>(nativeCall()[0]);
    if (nativeLastFault() || state != 2) return sayOnce(g_rayResult, "raycast: the game gave no result for a ray it had started."), -1;
    if (!static_cast<uint32_t>(struck[0])) return 0;
    if (hit) {
        hit->pos.x = end[0], hit->pos.y = end[1], hit->pos.z = end[2];
        hit->normal.x = normal[0], hit->normal.y = normal[1], hit->normal.z = normal[2];
        hit->entity = entity[0];
    }
    return 1;
}

VH_API BOOL worldToScreen(const Vector3* at, float* x, float* y) {
    if (x) *x = -1;
    if (y) *y = -1;
    if (!finite(at)) return sayOnce(g_screenPoint, "worldToScreen: it needs a point with finite numbers, refused."), FALSE;
    if (!scriptCanCall()) return sayOnce(g_screenThread, "worldToScreen: called outside a script's tick, refused. It works on the script thread only."), FALSE;
    alignas(16) float sx[4] = {-1}, sy[4] = {-1};
    nativeInit(kScreen);
    push(*at);
    pushAddress(sx), pushAddress(sy);
    if (!(nativeCall()[0] & 0xFF) || nativeLastFault()) return FALSE;
    if (x) *x = sx[0];
    if (y) *y = sy[0];
    return TRUE;
}
