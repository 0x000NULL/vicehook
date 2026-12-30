// A route on the map and the road for mods (mapRoute* exports): the line a mission draws, with its distance.
//
// How (build 1.0.2.1, read in the game's code and scripts): the game's route manager has four slots. Slot 0 is the player's
// waypoint and slot 1 the missions' usual one. Slot 2 is used by two story scripts only, so a mod's route goes there, one at a
// time. The start native takes a pointer to a variable that holds the address of a request. It copies the request and its target
// while it runs, says nothing back, and refuses the point 0, 0, 0. The stop native flips the slot's bit in the manager and
// checks nothing: on an empty slot it would turn the bit on. No native checks the slot's number.
// So the slot is a constant here, a route is started only in an empty slot, and stop is called only while the slot's bit is on
// and the slot still holds what was started. A mission can take the slot at any time: then the route is the mission's, and
// ViceHook lets go of it without a call. "Empty" goes by the slot's type, not by its bit: a script that stops the empty slot
// leaves the bit on. Start sets the bit with OR, so the stop after it is right in both cases.
// Script thread only, like the natives. The slot's fields are read without the manager's lock, so one can be a frame old.
#define VICEHOOK_BUILDING
#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "core.h"
#include "../sdk/inc/main.h"

uint32_t g_routeMoveMs = 2000;

namespace {
// All six are unnamed in the native list but the last.
constexpr uint64_t kStart = 0x4099BB3CF947ADCEull, kStop = 0xFD65655FBAC675BEull, kLength = 0x8831E3130CC3E2F3ull,
                   kWorking = 0x985F76BAEAD4B959ull, kHasPath = 0xA62271C0366ECBA9ull, kGetBlipCoords = 0x684259FCDFE3CE68ull;
constexpr uint32_t kSlot = 2;
constexpr uint64_t kSlotSize = 0x2FB90, kSlotTarget = 0x2F990, kSlotVisible = 0x2FA49;
constexpr float kMoved = 10;              // metres a target moves before its route is made again
constexpr ULONGLONG kPathStarts = 1000;   // ms after a start in which "no path" still means "not begun"

struct Target {  // the script class of a point or an entity
    const void* type;
    float point[4];  // read with an aligned move
    Entity entity;   // unset: the point is used
};
struct Request {
    uint64_t type;  // never read
    uint8_t slot, pad9[3], shown, wipe, padE[2];
    float f10, hiddenBelow, f18;  // the scripts' own defaults
    uint32_t colour, flags, pad24;
    const void* options;  // null: the game's defaults
    const Target* target;
};
static_assert(offsetof(Target, point) == 0x08 && offsetof(Target, entity) == 0x18 && sizeof(Target) == 0x28);
static_assert(offsetof(Request, slot) == 0x08 && offsetof(Request, shown) == 0x0C && offsetof(Request, wipe) == 0x0D && offsetof(Request, f10) == 0x10 &&
              offsetof(Request, colour) == 0x1C && offsetof(Request, flags) == 0x20 && offsetof(Request, options) == 0x28 &&
              offsetof(Request, target) == 0x30 && sizeof(Request) == 0x38);
// The start native tells a target's class by the hash at +0x10 of its type, and reads nothing else of the type.
const uint64_t kPointType[3] = {0, 0, 0x97EAD593B2EF6F44ull};
constexpr uint32_t kFlags = 17;  // 1: the line and the distance. 16: as the missions have it. Their 2 hides the route in one player state

struct Slot {  // a slot's fields from +0x2F990
    uint8_t type, shown, pad[14];  // type: 0 none, 1 point, 2 entity, 3 points, 4 id
    float point[4];
    uint32_t colour, thread;  // thread: the script thread that started it
};
static_assert(offsetof(Slot, point) == 0x10 && offsetof(Slot, colour) == 0x20 && offsetof(Slot, thread) == 0x24 && sizeof(Slot) == 0x28);

struct Route {
    int id = 0;  // 0: none
    Entity on{};      // valid: the route goes to this entity
    int marker = 0;   // or to this map marker
    Vector3 to{};
    uint32_t colour = 0;
    Slot held{};  // what the slot held right after the start
    ULONGLONG started = 0;
    HMODULE owner = nullptr;  // the plugin that asked for it. Null: ViceHook's own code
};
Route g_route;
std::atomic<HMODULE> g_owner;  // the same, until that plugin's script is stopped (mapRoutesDropFor)
int g_lastId;
const char* g_refusal;  // the last reason logged, so that a mod that tries every frame gets one line

bool refused(const char* what, const char* why) {
    if (g_refusal != why) vhLog("%s: %s: refused", what, why);
    g_refusal = why;
    return false;
}

// The slot as it is now, and whether its bit is on. False when it can't be read.
bool slotRead(Slot* s, bool* on, uint64_t* at = nullptr) {
    uint64_t manager = 0, slots = 0;
    uint8_t bits = 0;
    if (!knownBuild() || !pattern(P_ROUTE_MANAGER).at || !memRead(pattern(P_ROUTE_MANAGER).at, &manager, 8) || !manager ||
        !memRead(reinterpret_cast<void*>(manager + 0x0C), &bits, 1) || !memRead(reinterpret_cast<void*>(manager + 0x30), &slots, 8) || !slots)
        return false;
    const uint64_t slot = slots + kSlot * kSlotSize;
    if (at) *at = slot;
    *on = (bits >> kSlot & 1) != 0;
    return memRead(reinterpret_cast<void*>(slot + kSlotTarget), s, sizeof(*s));
}

bool ours(const Slot& s, bool on) {
    const Slot& h = g_route.held;
    return on && s.type == h.type && !memcmp(s.point, h.point, 12) && s.colour == h.colour && s.thread == h.thread;
}

uint64_t askSlot(uint64_t native) {
    nativeInit(native);
    nativePush64(kSlot);
    return nativeCall()[0];
}

// Starts a route in the empty slot, and keeps what the slot then holds in g_route.held.
bool routeStart(const char* what, Vector3 pos, uint32_t colour) {
    Slot s{};
    bool on = false;
    if (!slotRead(&s, &on)) return refused(what, "the game's route slots can't be read");
    if (s.type) return refused(what, "the game has a route of its own in slot 2");
    alignas(16) struct { uint64_t pad; Target t; } target{};  // so that the point is aligned
    target.t.type = kPointType;
    memcpy(target.t.point, &pos, 12);
    Request r{};
    r.slot = kSlot, r.shown = 1, r.wipe = 1;
    r.f10 = 7, r.hiddenBelow = 4, r.f18 = 200;
    r.colour = colour, r.flags = kFlags;
    r.target = &target.t;
    const Request* at = &r;
    nativeInit(kStart);
    nativePush64(reinterpret_cast<uint64_t>(&at));
    nativeCall();
    if (!slotRead(&s, &on) || !on || s.type != 1) return refused(what, "the game made no route to that place");
    g_refusal = nullptr;
    g_route.held = s, g_route.to = pos, g_route.started = GetTickCount64();
    return true;
}

// Takes the route off if the slot still holds it. Either way it isn't ours after this.
bool routeStop() {
    Slot s{};
    bool on = false;
    if (!slotRead(&s, &on) || !ours(s, on)) return false;
    askSlot(kStop);
    return true;
}

bool markerAt(int marker, Vector3* out) {  // the game says 0, 0, 0 for a marker it doesn't have
    nativeInit(kGetBlipCoords);
    nativePush64(static_cast<uint32_t>(mapMarkerBlip(marker)));  // a marker taken off its entity has another number
    memcpy(out, nativeCall(), 16);
    return out->x != 0 || out->y != 0 || out->z != 0;
}

int routeAdd(const char* what, Vector3 pos, uint32_t colour, Entity on, int marker) {
    if (g_route.id && g_route.owner && !g_owner) mapRoutesDrop();  // its script was stopped in this frame, before the tick saw it
    if (g_route.id) return refused(what, "a mod's route is on already"), 0;
    if (!colour) colour = VH_ROUTE_OBJECTIVE;
    if (!routeStart(what, pos, colour)) return 0;
    g_route.id = ++g_lastId, g_route.on = on, g_route.marker = marker, g_route.colour = colour;
    g_owner = g_route.owner = callbackModule();
    return g_route.id;
}
}  // namespace

bool mapRoutesKnown() {
    return knownBuild() && pattern(P_ROUTE_MANAGER).at && nativeExists(kStart) && nativeExists(kStop) && nativeExists(kLength) &&
           nativeExists(kWorking) && nativeExists(kHasPath);
}

VH_API int mapRouteAdd(Vector3 pos, uint32_t colour) {
    if (!finiteFor("mapRouteAdd", {pos.x, pos.y, pos.z}) || !scriptCanCall() || !mapRoutesKnown()) return 0;
    return routeAdd("mapRouteAdd", pos, colour, Entity{}, 0);
}

VH_API int mapRouteAddForEntity(Entity entity, uint32_t colour) {
    Vector3 pos;
    if (!scriptCanCall() || !mapRoutesKnown() || !entity.valid() || !entityAt(entity, &pos)) return 0;
    return routeAdd("mapRouteAddForEntity", pos, colour, entity, 0);
}

VH_API int mapRouteAddForMarker(int marker, uint32_t colour) {
    Vector3 pos;
    if (!scriptCanCall() || !mapRoutesKnown() || !marker || !markerAt(marker, &pos)) return 0;
    return routeAdd("mapRouteAddForMarker", pos, colour, Entity{}, marker);
}

VH_API BOOL mapRouteInfo(int id, VhRouteInfo* out) {
    Slot s{};
    bool on = false;
    uint64_t at = 0;
    if (!out || !scriptCanCall() || !id || id != g_route.id || !slotRead(&s, &on, &at) || !ours(s, on)) return FALSE;
    *out = VhRouteInfo{};
    uint8_t visible = 0;
    memRead(reinterpret_cast<void*>(at + kSlotVisible), &visible, 1);
    out->shown = visible != 0;
    // In the order the game's scripts ask
    if (askSlot(kWorking) & 0xFF) return out->state = VH_ROUTE_WORKING, TRUE;
    if (!(askSlot(kHasPath) & 0xFF))
        return out->state = GetTickCount64() - g_route.started < kPathStarts ? VH_ROUTE_WORKING : VH_ROUTE_NO_PATH, TRUE;
    const uint64_t length = askSlot(kLength);
    memcpy(&out->metres, &length, 4);
    out->state = VH_ROUTE_READY;
    return TRUE;
}

VH_API BOOL mapRouteRemove(int id) {
    if (!scriptCanCall() || !id || id != g_route.id) return FALSE;
    const bool off = routeStop();
    if (!off) vhLog("mapRouteRemove: slot %u no longer holds route %d: left alone", kSlot, id);
    g_route = Route{};
    return off ? TRUE : FALSE;
}

void mapRoutesTick() {
    if (!g_route.id) return;
    Slot s{};
    bool on = false;
    if (!slotRead(&s, &on)) return;  // the next frame looks again
    if (!ours(s, on)) {
        const Slot& h = g_route.held;
        vhLog("map route %d: the game took slot %u (bit %d, type %u, %.1f %.1f %.1f, colour 0x%08X, thread %u; it was %.1f %.1f %.1f, 0x%08X, thread %u): let go",
              g_route.id, kSlot, on, s.type, s.point[0], s.point[1], s.point[2], s.colour, s.thread, h.point[0], h.point[1], h.point[2], h.colour, h.thread);
        g_route = Route{};
        return;
    }
    if (g_route.owner && !g_owner) {
        vhLog("map route %d: its plugin's script was stopped: taken off", g_route.id);
        return mapRoutesDrop();
    }
    Vector3 pos = g_route.to;
    if (g_route.on.valid() ? !entityAt(g_route.on, &pos) : g_route.marker && !markerAt(g_route.marker, &pos)) {
        vhLog("map route %d: what it went to is gone: taken off", g_route.id);
        routeStop();
        g_route = Route{};
        return;
    }
    const float x = pos.x - g_route.to.x, y = pos.y - g_route.to.y, z = pos.z - g_route.to.z;
    if (!(x * x + y * y + z * z > kMoved * kMoved) || GetTickCount64() - g_route.started < g_routeMoveMs) return;
    // Stopped first: a start the game refuses then leaves the slot's bit off, where one over a route leaves it on for an empty slot
    if (!routeStop() || !routeStart("map route", pos, g_route.colour)) g_route = Route{};
}

void mapRoutesDropFor(HMODULE module) {
    if (module) g_owner.compare_exchange_strong(module, nullptr);
}

void mapRoutesDrop() {
    if (g_route.id) routeStop();
    g_route = Route{};
}
