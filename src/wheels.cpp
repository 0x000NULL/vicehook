// Wheels (vehicleWheels, docs/PLUGINS.md): what a car's wheels are doing, read only: each wheel's radius, rotation speed, load and drive.
//
// The wheel objects come from handlingWheels (handling.cpp: the wheel component the game's IS_VEHICLE_TYRE_BURST uses, its list of wheels). In a wheel
// object (about 0x1300 bytes, build 1.0.2.1) the radius is a float at +0xA7C (0.38 m on a banshee), the rotation speed is a float at +0x14 (rad/s, about
// 28 at 10.7 m/s on a banshee: that times the radius is the car's speed), the load is a float at +0xBBC (newtons: about 3600 at the front and 4100 at the
// rear of a standing banshee, 15 000 for the car), and the drive share is a float at +8 (0 on a front wheel and 0.5 on each rear wheel of the rear-wheel-drive
// banshee) with a flag byte at +0x1198 whose bit 0x10 is set on the driven wheels. The rotation speed's place and its use are Kerosene's research (its wheel
// readers) and the same was seen in game by W21's brake run; the radius, load and drive were found in game here (second test PC, b38ao). Every read is under SEH.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cmath>
#include <cstring>

namespace {
constexpr uint32_t kDriveAt = 0x8, kRotationAt = 0x14, kRadiusAt = 0xA7C, kLoadAt = 0xBBC, kFlagsAt = 0x1198;

bool rd(const void* at, void* out, size_t n) {
    __try {
        memcpy(out, at, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

VH_API int vehicleWheels(Ped vehicle, VhWheel* out, int cap) {
    if (cap < 0 || (cap > 0 && !out) || !onScriptThread()) return -1;
    uint8_t* w[8] = {};
    const int n = handlingWheels(vehicle, w);
    for (int i = 0; i < n && i < cap; i++) {
        float radius = 0, rotation = 0, load = 0, drive = 0;
        uint8_t flags = 0;
        if (!rd(w[i] + kRadiusAt, &radius, 4) || !rd(w[i] + kRotationAt, &rotation, 4) || !rd(w[i] + kLoadAt, &load, 4) || !rd(w[i] + kDriveAt, &drive, 4) ||
            !rd(w[i] + kFlagsAt, &flags, 1))
            return vhLog("vehicleWheels: a wheel couldn't be read"), -1;
        out[i] = {radius, rotation, load, drive, (flags & 0x10) ? 1u : 0u};
    }
    return n;
}
