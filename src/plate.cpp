// License plates: the two exports. The work is in the plates module, src/platemod.cpp or the file that took its place
// (src/modules.cpp); both answer FALSE while no module serves them, which is only during a swap or after a failed one.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "module.h"

#include <algorithm>
#include <iterator>

namespace {
#include "platetexts.inc"

// The parts of V with a plate text of their own, in OUT: how many, 0 too when the parts can't be read
int textParts(Vehicle v, int (*list)(Vehicle, uint32_t*, int), uint32_t (&out)[1024]) {
    const int n = std::min(list(v, out, static_cast<int>(std::size(out))), static_cast<int>(std::size(out)));
    return n > 0 ? static_cast<int>(std::remove_if(out, out + n, [](uint32_t p) { return !platePartHasText(p); }) - out) : 0;
}

BOOL putText(Vehicle v, const char* text, BOOL draw) {
    const auto* plates = static_cast<const PlateTable*>(moduleEnter(MODULE_PLATES));
    if (!plates) return FALSE;
    __try {
        return plates->set(v.a, v.b, text, draw);
    } __finally {
        moduleLeave(MODULE_PLATES);
    }
}
}  // namespace

bool platePartHasText(uint32_t part) { return std::binary_search(std::begin(kPlateTexts), std::end(kPlateTexts), part); }

// The 8 characters of a vehicle's plate (the 4th and 5th sit under the plate's logo, and are blank on the game's own plates),
// then a NUL: OUT needs room for 9. FALSE when the vehicle has no plate object yet (made less than a moment ago) or the
// build isn't known. Script thread. Since 0.21.0.
VH_API BOOL vehiclePlateGet(Vehicle v, char* out, int cap) {
    if (out && cap > 0) out[0] = 0;
    const auto* plates = static_cast<const PlateTable*>(moduleEnter(MODULE_PLATES));
    if (!plates) return FALSE;
    __try {
        return plates->get(v.a, v.b, out, cap);
    } __finally {
        moduleLeave(MODULE_PLATES);
    }
}

// Gives a vehicle's plate this text (1 to 8 of A to Z, 0 to 9 and space; lower case is made upper; shorter text is padded
// with spaces on the right). A plate that is drawn already gets it the next time the game draws the vehicle. A part with a
// plate text of its own (a fleet number, a fixed text) comes off, as the game would draw that one. FALSE for text that
// isn't valid, a vehicle that doesn't exist, such a part that doesn't come off, or a build the plates aren't known for.
// Script thread. Since 0.21.0, and for a drawn plate since 0.41.0.
VH_API BOOL vehiclePlateSet(Vehicle v, const char* text) { return plateSetWith(v, text, getVehicleParts, removeVehiclePart); }

// The same order as the game's own native for a new plate: with a text part on, the text is written and the part comes off,
// and the game asks for the new drawing when it is gone. Asking for it here too would let a drawing that comes before that
// write the part's text over ours. Without such a part we ask for it.
BOOL plateSetWith(Vehicle v, const char* text, int (*list)(Vehicle, uint32_t*, int), BOOL (*remove)(Vehicle, uint32_t)) {
    uint32_t parts[1024];
    const int n = textParts(v, list, parts);
    if (!putText(v, text, n == 0)) return FALSE;
    if (n == 0) return TRUE;
    for (int i = 0; i < n; i++) remove(v, parts[i]);
    if (textParts(v, list, parts) == 0) return TRUE;
    vhLog("plates: the part %08X has a plate text of its own and didn't come off, so the plate keeps that text", parts[0]);
    return FALSE;
}
