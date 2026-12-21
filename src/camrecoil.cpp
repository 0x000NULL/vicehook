// B38: the camera's recoil climb, scaled. Each frame the on-foot camera asks one function (build 1.0.2.1 game+0x17B2CA0) for the kick a held weapon's recoil adds to the camera:
// it takes the weapon's recoil object, writes two floats (pitch and yaw) into a buffer, and the camera multiplies them by a constant and adds them to its own angles. It is called from one
// place and only for the local player's camera. cameraRecoilScale puts a pass-through detour on it that calls the game's function and then multiplies those two floats by the scale, so 1 is the
// game's own, 0 is no climb and 2 is twice. Nothing is written to weapon data and other peds' recoil is not touched. The detour is installed on the first call with a scale other than 1, after
// the function's first bytes are checked, taken off when the scale goes back to 1 and on a plugin reload.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <MinHook.h>
#include <windows.h>
#include <cmath>
#include <cstring>

namespace {
using KickFn = uint64_t(__fastcall*)(void* holder, float* out, void* a, void* b);
KickFn g_orig;
uint8_t* g_at;                // the function, once its hook is made
bool g_on;                    // the hook is enabled
volatile float g_scale = 1.f;
ULONGLONG g_tried;
// what the game's own kick looked like while the detour was on (counted before the scale is applied); logged and reset whenever the scale changes or the detour goes off
volatile LONG g_calls, g_kicks;
volatile float g_topPitch, g_topYaw;
void logStats(float scale) {
    if (g_calls) vhLog("camera recoil: at scale %g the game's kick function ran %ld times, %ld with a climb, biggest pitch %.4f, biggest yaw %.4f", scale, g_calls, g_kicks, g_topPitch, g_topYaw);
    g_calls = 0, g_kicks = 0, g_topPitch = 0.f, g_topYaw = 0.f;
}

uint64_t __fastcall hkKick(void* holder, float* out, void* a, void* b) {
    const uint64_t r = g_orig(holder, out, a, b);
    const float s = g_scale;
    if (out) {
        g_calls++;
        const float p = fabsf(out[0]), y = fabsf(out[1]);
        if (p > 0.f || y > 0.f) g_kicks++;
        if (p > g_topPitch) g_topPitch = p;
        if (y > g_topYaw) g_topYaw = y;
    }
    if (out && s != 1.f) out[0] *= s, out[1] *= s;
    return r;
}
// The 19 bytes the pattern found are checked again here, right before the first hook, on top of the pattern's own match.
bool bytesAre(const uint8_t* at) {
    static const uint8_t want[19] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x68, 0xC4, 0xC1, 0x78, 0x28, 0x01, 0x48, 0x8D, 0x7C, 0x24, 0x50};
    __try {
        return memcmp(at, want, sizeof(want)) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool ensure() {
    if (g_at) return true;
    if (!patternNeed({P_CAM_KICK}).empty() || stoodDown()) return false;
    const ULONGLONG now = GetTickCount64();
    if (g_tried && now - g_tried < 5000) return false;  // MinHook may not run yet: tried again later
    g_tried = now;
    uint8_t* f = pattern(P_CAM_KICK).at;
    if (!bytesAre(f)) return vhLog("camera recoil: the kick function's first bytes are not the ones read in build 1.0.2.1, nothing was hooked"), false;
    MH_STATUS s = MH_CreateHook(f, reinterpret_cast<void*>(&hkKick), reinterpret_cast<void**>(&g_orig));
    if (s != MH_OK) return vhLog("camera recoil: hooking the kick function failed (%s)", MH_StatusToString(s)), false;
    g_at = f;
    return true;
}
void setOn(bool on) {
    if (!g_at || on == g_on) return;
    if (!on) logStats(g_scale);
    if ((on ? MH_EnableHook(g_at) : MH_DisableHook(g_at)) == MH_OK) g_on = on, vhLog("camera recoil: %s", on ? "scaling on" : "back to the game's own");
}
}  // namespace

// Scales the camera's recoil climb for the local player (newer than 0.28.1): SCALE 1 is the game's own, 0 takes the climb away, 2 doubles it; 0 to 10. TRUE when it took; FALSE for a number outside
// that, off the script thread, or on a build ViceHook can't find the game's code in (getHookFeature "cameraRecoilScale"). The first call with a scale other than 1 puts a detour on the game's kick function;
// 1 takes it off again, and so does a plugin reload.
VH_API BOOL cameraRecoilScale(float scale) {
    if (!onScriptThread() || !(scale >= 0.f && scale <= 10.f)) return FALSE;
    if (scale == 1.f) {
        if (g_on) logStats(g_scale);  // before the scale is reset, so the line names the scale the shots were fired at
        g_scale = 1.f;
        setOn(false);
        return patternNeed({P_CAM_KICK}).empty() ? TRUE : FALSE;
    }
    if (!ensure()) return FALSE;
    if (g_on && scale != g_scale) logStats(g_scale);
    g_scale = scale;
    setOn(true);
    return g_on ? TRUE : FALSE;
}

// The scale cameraRecoilScale holds now (1 when none), or -1 on a build ViceHook can't find the game's code in. Script thread (-1 off it).
VH_API float cameraRecoilScaleGet() {
    if (!onScriptThread() || !patternNeed({P_CAM_KICK}).empty()) return -1.f;
    return g_on ? g_scale : 1.f;
}

// On reload: the game's own kick back, the hook removed.
void camRecoilDrop() {
    if (g_on) logStats(g_scale);
    g_scale = 1.f;
    setOn(false);
    if (g_at) MH_RemoveHook(g_at);
    g_at = nullptr, g_orig = nullptr, g_tried = 0;
}
