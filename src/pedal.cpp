// A car's pedals (vehiclePedal, docs/PLUGINS.md): a short gas or brake input for the car, through the game's own driver input path.
//
// The game keeps each vehicle's driver inputs in a control component (found from the vehicle the way the vehicle fields find theirs: gamefields.cpp's
// vehicleControlOf, with the typed getter P_VEH_CONTROL, the same shape of function as the transmission and drive getters), and writes one input into it with a function that takes the component, the input's action (a
// 64-bit hash, in the high half), a pair of floats (the value and a second number, 0) and a time in milliseconds (P_PEDAL_WRITE, build 1.0.2.1 game+0x5299A50).
// The input lasts that long and replaces what the driver is doing with that action, so a plugin that holds a pedal sends it again each frame. The two actions
// (gas 0xEA0151DC, brake 0x0E83633C) and the way of sending an input are Kerosene's research (its drivetrain work); ViceHook finds both functions by its own
// byte patterns. Every call is under SEH.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cmath>

namespace {
constexpr uint64_t kGas = 0xEA0151DC00000000ull, kBrake = 0x0E83633C00000000ull;
using Write = int64_t (*)(uint8_t*, uint64_t, const float*, int, int);

// 0 sent, 2 the vehicle has no control component (or isn't a vehicle), 3 the call faulted
int send(Ped vehicle, uint64_t action, float value, int ms, uint32_t* idOut) {
    *idOut = 0;
    uint8_t* control = vehicleControlOf(vehicle);
    if (!control) return 2;
    __try {
        const float pair[2] = {value, 0.f};
        reinterpret_cast<Write>(pattern(P_PEDAL_WRITE).at)(control, action, pair, 1, ms);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 3;
    }
}
}  // namespace

VH_API BOOL vehiclePedal(Ped vehicle, int pedal, float value, int ms) {
    if (!(pedal == VH_PEDAL_GAS || pedal == VH_PEDAL_BRAKE) || !std::isfinite(value) || value < 0.f || value > 1.f || ms < 1 || ms > 200)
        return vhLog("vehiclePedal: a pedal is VH_PEDAL_GAS or VH_PEDAL_BRAKE, its value 0 to 1 and the time 1 to 200 ms"), FALSE;
    if (!onScriptThread()) return vhLog("vehiclePedal: refused off the script thread"), FALSE;
    if (std::string off = patternNeed({P_VEH_CONTROL, P_PEDAL_WRITE}); !off.empty()) return vhLog("vehiclePedal: %s", off.c_str()), FALSE;
    uint32_t id = 0;
    const int r = send(vehicle, pedal == VH_PEDAL_GAS ? kGas : kBrake, value, ms, &id);
    static int said[4];
    if (r && said[r]++ < 2)
        vhLog("vehiclePedal: %s (entity id %08X)", r == 2 ? "the vehicle has no control component (or is not a vehicle)" : "the game's call faulted", id);
    return r == 0 ? TRUE : FALSE;
}
