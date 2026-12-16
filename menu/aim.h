// Pure aimbot, triggerbot, FOV geometry, bone sanity and camera math helpers for ViceMenu.
// Kept free of ViceHook.dll imports and game native headers so tests/settingstest.cpp can check them offline.
#pragma once
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace vm {

constexpr float kAimRad = 3.14159265358979323846f / 180.f;

struct AimVec3 {
    float x = 0.f, y = 0.f, z = 0.f;
};

inline AimVec3 aimAdd(AimVec3 a, AimVec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline AimVec3 aimSub(AimVec3 a, AimVec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline float aimDot(AimVec3 a, AimVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline AimVec3 aimCross(AimVec3 a, AimVec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float aimLen(AimVec3 a) { return std::sqrt(aimDot(a, a)); }
inline AimVec3 aimMul(AimVec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline AimVec3 aimNorm(AimVec3 a) {
    float l = aimLen(a);
    return l > 1e-6f ? aimMul(a, 1.f / l) : AimVec3{0.f, 0.f, 0.f};
}

// RAGE Euler rotation order 2 (x = pitch, y = roll, z = yaw; yaw 0 faces +Y).
inline AimVec3 aimForwardFromRot(AimVec3 rot, bool radians) {
    float rx = radians ? rot.x : rot.x * kAimRad;
    float rz = radians ? rot.z : rot.z * kAimRad;
    float cx = std::cos(rx);
    return aimNorm({-std::sin(rz) * cx, std::cos(rz) * cx, std::sin(rx)});
}

// Wraps an angle to (-pi, pi], keeping camera yaw deltas smooth across the seam.
inline float wrapAimPi(float angle) {
    constexpr float kPi = 3.14159265358979323846f;
    angle = std::fmod(angle + kPi, 2.f * kPi);
    if (angle <= 0.f) angle += 2.f * kPi;
    return angle - kPi;
}

// World yaw/pitch (radians, matching aimForwardFromRot) from camera position to target position.
inline void aimWorldAngles(AimVec3 camPos, AimVec3 targetPos, float* yawRad, float* pitchRad) {
    AimVec3 d = aimSub(targetPos, camPos);
    float horiz = std::sqrt(d.x * d.x + d.y * d.y);
    if (yawRad) *yawRad = std::atan2(-d.x, d.y);
    if (pitchRad) *pitchRad = std::atan2(d.z, horiz);
}

// Yaw/pitch (radians) of an already normalized camera forward vector.
inline void aimAnglesFromForward(AimVec3 fwd, float* yawRad, float* pitchRad) {
    float horiz = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y);
    if (yawRad) *yawRad = std::atan2(-fwd.x, fwd.y);
    if (pitchRad) *pitchRad = std::atan2(fwd.z, horiz);
}

inline void aimCameraBasis(AimVec3 rot, bool radians, AimVec3* fwd, AimVec3* right, AimVec3* up) {
    AimVec3 f = aimForwardFromRot(rot, radians);
    AimVec3 worldUp{0.f, 0.f, 1.f};
    AimVec3 r = aimCross(f, worldUp);
    if (aimLen(r) < 1e-4f) r = {1.f, 0.f, 0.f};
    else r = aimNorm(r);
    AimVec3 u = aimNorm(aimCross(r, f));
    if (fwd) *fwd = f;
    if (right) *right = r;
    if (up) *up = u;
}

// Normalizes gameplay camera FOV (handles degree values 10..140 and radian values < 4.0).
inline float normalizeCamFovDeg(float rawFov) {
    if (!std::isfinite(rawFov) || rawFov <= 0.05f) return 50.f;
    float deg = rawFov < 4.f ? rawFov / kAimRad : rawFov;
    return std::clamp(deg, 10.f, 140.f);
}

// Angular distance in degrees from screen center (0.5, 0.5) given normalized screen coords (sx, sy),
// vertical camera FOV in degrees, and window pixel aspect ratio (width / height).
inline float screenAngleDeg(float sx, float sy, float camFovDeg, float aspect) {
    float vFov = normalizeCamFovDeg(camFovDeg);
    float asp = std::clamp(aspect, 0.5f, 4.f);
    float tanHalfV = std::tan(vFov * 0.5f * kAimRad);
    float ax = std::atan((sx - 0.5f) * 2.f * tanHalfV * asp);
    float ay = std::atan((sy - 0.5f) * 2.f * tanHalfV);
    return std::sqrt(ax * ax + ay * ay) / kAimRad;
}

// Normalized screen radius (rx in X, ry in Y) for a true circular pixel cone of half-angle `fovDeg`.
inline void fovScreenRadius(float fovDeg, float camFovDeg, float aspect, float* outRx, float* outRy) {
    float vFov = normalizeCamFovDeg(camFovDeg);
    float asp = std::clamp(aspect, 0.5f, 4.f);
    float tanHalfV = std::tan(vFov * 0.5f * kAimRad);
    float ry = 0.5f * (std::tan(std::clamp(fovDeg, 0.5f, 80.f) * kAimRad) / std::max(1e-4f, tanHalfV));
    if (outRx) *outRx = ry / asp;
    if (outRy) *outRy = ry;
}

// Frame-rate independent smoothing: fraction to move toward a target in dtSec with time constant tauSec.
// Composing two steps adds up to the same result as one step over their total time.
inline float aimSmoothAlpha(float dtSec, float tauSec) {
    if (!(dtSec > 0.f) || !(tauSec > 0.f)) return 1.f;
    return 1.f - std::exp(-dtSec / tauSec);
}

inline float aimLerp(float from, float to, float t) {
    return from + (to - from) * std::clamp(t, 0.f, 1.f);
}

// World-space angle in degrees between camera forward vector and direction to target.
inline float worldAngleDeg(AimVec3 camPos, AimVec3 camFwd, AimVec3 targetPos) {
    AimVec3 dir = aimSub(targetPos, camPos);
    float len = aimLen(dir);
    if (len < 1e-4f) return 0.f;
    float d = std::clamp(aimDot(aimNorm(camFwd), aimMul(dir, 1.f / len)), -1.f, 1.f);
    return std::acos(d) / kAimRad;
}

// Computes signed normalized screen offset (dx, dy) from camera basis when a target is off-screen.
inline void worldDirToDelta(AimVec3 camPos, AimVec3 fwd, AimVec3 right, AimVec3 up, AimVec3 targetPos, float* dx, float* dy) {
    AimVec3 d = aimNorm(aimSub(targetPos, camPos));
    float f = aimDot(d, fwd);
    float r = aimDot(d, right);
    float u = aimDot(d, up);
    float yaw = std::atan2(r, f);
    float pitch = std::atan2(-u, std::sqrt(f * f + r * r));
    if (dx) *dx = std::clamp(yaw / (60.f * kAimRad), -1.f, 1.f);
    if (dy) *dy = std::clamp(pitch / (45.f * kAimRad), -1.f, 1.f);
}

// Rejects fallback root coords (when bone natives return entity base or zero) and implausible heights.
// slot: 0 = Head, 1 = Chest, 2 = Pelvis.
inline bool isBonePlausible(int slot, AimVec3 bone, AimVec3 base, float upright) {
    if (!std::isfinite(bone.x) || !std::isfinite(bone.y) || !std::isfinite(bone.z)) return false;
    if (bone.x == 0.f && bone.y == 0.f && bone.z == 0.f) return false;
    float d = aimLen(aimSub(bone, base));
    if (d > 2.1f) return false;
    float dz = bone.z - base.z;
    if (slot == 0) {
        if (d < 0.22f) return false;
        if (upright > 0.5f && dz < 0.12f) return false;
        return true;
    }
    if (slot == 1) {
        if (d < 0.05f) return false;
        if (upright > 0.5f && (dz < -0.10f || dz > 0.65f)) return false;
        return true;
    }
    if (upright > 0.5f && (dz < -0.55f || dz > 0.35f)) return false;
    return d <= 1.2f;
}

// Smooth mouse pixel step with sub-pixel residual preservation and per-frame safety clamp.
struct AimResidual {
    float x = 0.f;
    float y = 0.f;
    void reset() { x = y = 0.f; }

    void stepPixels(float dxNorm, float dyNorm, int winW, int winH, float smooth, LONG maxStep, LONG* outDx,
                    LONG* outDy) {
        float w = static_cast<float>(std::max(320, winW));
        float h = static_cast<float>(std::max(200, winH));
        float sm = std::max(1.f, smooth);
        float rawX = (dxNorm * w * 0.65f) / sm + x;
        float rawY = (dyNorm * h * 0.65f) / sm + y;
        LONG ix = std::clamp(static_cast<LONG>(std::trunc(rawX)), -maxStep, maxStep);
        LONG iy = std::clamp(static_cast<LONG>(std::trunc(rawY)), -maxStep, maxStep);
        x = std::clamp(rawX - static_cast<float>(ix), -4.f, 4.f);
        y = std::clamp(rawY - static_cast<float>(iy), -4.f, 4.f);
        if (outDx) *outDx = ix;
        if (outDy) *outDy = iy;
    }
};

// Pad stick normalized look delta [-1..1] from screen offset (dxNorm, dyNorm).
inline void computePadLook(float dxNorm, float dyNorm, float smooth, bool invertedY, float* outX, float* outY) {
    float sm = std::max(1.f, smooth);
    float gx = std::clamp((dxNorm * 5.0f) / sm, -1.f, 1.f);
    float gy = std::clamp((dyNorm * 5.0f) / sm, -1.f, 1.f);
    if (invertedY) gy = -gy;
    if (outX) *outX = gx;
    if (outY) *outY = gy;
}

// Option tables shared between menu.cpp and settings/tests.
inline const float kAimFovs[] = {3.f, 5.f, 8.f, 12.f, 18.f, 25.f, 45.f};
inline const float kAimSmooths[] = {1.f, 2.f, 4.f, 6.f, 8.f, 12.f};
inline const float kAimDists[] = {50.f, 100.f, 200.f, 350.f};
inline const int kTriggerDelays[] = {0, 40, 80, 150};

}  // namespace vm
