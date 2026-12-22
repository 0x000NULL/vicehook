// License plates: the two exports. The work is in the plates module, src/platemod.cpp or the file that took its place
// (src/modules.cpp); both answer FALSE while no module serves them, which is only during a swap or after a failed one.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "module.h"

#include <atomic>

// The plate's object is read and written by offset
static bool platesOn(const char* what) {
    if (layoutsKnown()) return true;
    static std::atomic<bool> said{false};
    if (!said.exchange(true)) vhLog("%s: off: game build %u is not one whose memory layout has been checked", what, getGameVersion());
    return false;
}

// The 8 characters of a vehicle's plate (the 4th and 5th sit under the plate's logo, and are blank on the game's own plates),
// then a NUL: OUT needs room for 9. FALSE when the vehicle has no plate object yet (made less than a moment ago) or the
// build isn't known. Script thread. Since 0.21.0.
VH_API BOOL vehiclePlateGet(Vehicle v, char* out, int cap) {
    if (out && cap > 0) out[0] = 0;
    if (!platesOn("vehiclePlateGet")) return FALSE;
    const auto* plates = static_cast<const PlateTable*>(moduleEnter(MODULE_PLATES));
    if (!plates) return FALSE;
    __try {
        return plates->get(v.a, v.b, out, cap);
    } __finally {
        moduleLeave(MODULE_PLATES);
    }
}

// Gives a vehicle's plate this text (1 to 8 of A to Z, 0 to 9 and space; lower case is made upper; shorter text is padded
// with spaces on the right). It takes only until the plate is drawn, which the game does about a second after the vehicle
// is made: call it right after spawnVehicle returns. FALSE for text that isn't valid, a vehicle that doesn't exist, a
// plate that has been drawn already (the plate stays as it was) or a build the plates aren't known for. Script thread.
// Since 0.21.0.
VH_API BOOL vehiclePlateSet(Vehicle v, const char* text) {
    if (!platesOn("vehiclePlateSet")) return FALSE;
    const auto* plates = static_cast<const PlateTable*>(moduleEnter(MODULE_PLATES));
    if (!plates) return FALSE;
    __try {
        return plates->set(v.a, v.b, text);
    } __finally {
        moduleLeave(MODULE_PLATES);
    }
}
