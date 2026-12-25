// The nearest vehicle to a point, for ViceMenu and its tests. Not GET_CLOSEST_VEHICLE: that native reads a car's seat part
// without looking if the car has one (game+0x4AAD563), so one car without it in the radius makes it fault and find nothing.
#pragma once
#include <cmath>

#include "../sdk/inc/natives.h"

// A car without the seat part answers "free" for any seat, also for one no vehicle has. With the part that seat is refused.
inline bool vehicleHasSeats(Vehicle v) { return !VEHICLE::IS_VEHICLE_SEAT_FREE(v, 99); }
// Can the player be put behind its wheel?
inline bool vehicleSeatOpen(Vehicle v) { return vehicleHasSeats(v) && VEHICLE::IS_VEHICLE_SEAT_FREE(v, -1); }

// The nearest vehicle within RADIUS metres of POS that TAKE says yes to. An empty handle when there is none.
// The game's list isn't sorted and holds 256 at most.
template <class F>
Vehicle nearestVehicle(Vector3 pos, float radius, F take) {
    Vehicle best{};
    const int set = ITEMSET::CREATE_ITEMSET(TRUE);
    if (!set) return best;
    float bestD = 0;
    const int n = ENTITY::_GET_ENTITIES_NEAR_POINT(pos, radius, set, 2);  // 2: vehicles
    for (int i = 0; i < n; i++) {
        const Vehicle v = MISC::_GET_ENTITY_FROM_ITEM(ITEMSET::GET_INDEXED_ITEM_IN_ITEMSET(i, set));
        if (!v.valid()) continue;
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(v, FALSE);
        const float x = at.x - pos.x, y = at.y - pos.y, z = at.z - pos.z, d = std::sqrt(x * x + y * y + z * z);
        if ((!best.valid() || d < bestD) && take(v)) best = v, bestD = d;
    }
    ITEMSET::DESTROY_ITEMSET(set);  // always: the game stops when it runs out of them
    return best;
}
