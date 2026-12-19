// Spawn rules (spawnRuleAdd; docs/PLUGINS.md) and the ped_spawned and vehicle_spawned events. ViceHook's own script
// lists the peds and vehicles (worldGetAll) about four times a second and compares with the last list; each new one is
// an event, and a new traffic vehicle or ped of a rule's model is swapped in place: the other model is made where it
// stands, a vehicle's driver is moved into it with its speed and a drive-around task, and the first one is deleted.
// A rule with no model to swap to blocks: for vehicles the game's own suppression too (SET_VEHICLE_MODEL_IS_SUPPRESSED,
// a flag on the model that traffic skips), and new ones that still come are deleted. Mission and script entities are
// left alone. The game's traffic code isn't hooked: a swapped vehicle can be seen for a frame or two.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <intrin.h>
#include <mutex>
#include <vector>

namespace {
constexpr uint64_t kGetEntityModel = 0x6DEF2C9A2589560Cull, kGetPopulationType = 0x492847A4521D779Dull,
                   kGetEntityHeading = 0x91D0AAF83DCF226Aull, kGetEntitySpeed = 0x5ACC207E04945AEFull,
                   kGetPedInSeat = 0x8F49AC9944BF22DDull, kSetPedIntoVehicle = 0x61E3F9C208A4F29Dull,
                   kSetForwardSpeed = 0x60ED09180606D50Bull, kDriveWander = 0x62CC82FFB7FEBD6Aull,
                   kSetMission = 0xF7D1A79123E63D77ull, kDeleteEntity = 0x42E65B68B32C7387ull,
                   kSuppressVehicleModel = 0x7991D342A806DA20ull, kDoesEntityExist = 0xD1F0E9882BD42914ull,
                   kGetEntityCoords = 0x6C660BB25792A0F9ull, kNoLongerNeeded = 0xE9D4698BB68E2D07ull,
                   kSetEntityCoords = 0xF9F5FD94F97BC258ull, kIsMission = 0xB24B442EEC7E6F09ull;
constexpr int kMaxSeen = 2048;
constexpr DWORD kEveryMs = 250;

struct Rule {
    int id;
    HMODULE module;
    int kind;  // VH_WORLD_PEDS or VH_WORLD_VEHICLES
    uint64_t from, to;
    int swaps;
    bool suppressed;  // a vehicle block: the game's suppression is on (set from the script, which may call natives)
};
std::mutex g_lock;
std::vector<Rule> g_rules;
int g_nextId = 1;
std::atomic<bool> g_started;
std::vector<uint64_t> g_unsuppress;  // blocks removed off the script thread: undone by the script
std::vector<Entity> g_last[2];
bool g_haveLast[2];
std::atomic<int> g_lastPopulation{-1};  // the population type of the last entity a rule matched: for the self-test

void pushEntity(Entity e) { nativePush64(e.a), nativePush64(e.b); }
uint64_t cell(uint64_t native, Entity e) {
    nativeInit(native);
    pushEntity(e);
    return nativeCall()[0];
}
float cellFloat(uint64_t native, Entity e) {
    const uint64_t c = cell(native, e);
    float f;
    memcpy(&f, &c, 4);
    return f;
}
bool exists(Entity e) { return (cell(kDoesEntityExist, e) & 0xFF) != 0; }
void suppress(uint64_t model, bool on) {
    nativeInit(kSuppressVehicleModel);
    nativePush64(model), nativePush64(on ? 1 : 0);
    nativeCall();
}
void remove(Entity e) {
    nativeInit(kSetMission);
    pushEntity(e), nativePush64(1), nativePush64(1);
    nativeCall();
    Entity h = e;
    nativeInit(kDeleteEntity);
    nativePush64(reinterpret_cast<uint64_t>(&h));
    nativeCall();
}
void letGo(Entity e) {
    Entity h = e;
    nativeInit(kNoLongerNeeded);
    nativePush64(reinterpret_cast<uint64_t>(&h));
    nativeCall();
}

// Traffic and ambient people: whatever no script holds as a mission entity (the game's population type numbers in this
// build aren't GTA V's: a run under VIctory saw no vehicle with 1 to 5)
bool ambient(Entity e) { return !(cell(kIsMission, e) & 0xFF); }

void placeAt(Entity e, Vector3 at) {
    uint64_t v[2];
    memcpy(v, &at, 16);
    nativeInit(kSetEntityCoords);
    pushEntity(e), nativePush64(v[0]), nativePush64(v[1]);
    for (int i = 0; i < 4; i++) nativePush64(0);
    nativePush64(0);
    nativeCall();
}

Entity playerPed() {
    Entity me;
    nativeInit(0x6471F11FF69D8A77ull);  // PLAYER_PED_ID
    memcpy(&me, nativeCall(), sizeof(me));
    return me;
}
void holdAsMission(Entity e) {
    nativeInit(kSetMission);
    pushEntity(e), nativePush64(1), nativePush64(1);
    nativeCall();
}
Entity seat(Entity vehicle, int s) {
    nativeInit(kGetPedInSeat);
    pushEntity(vehicle), nativePush64(static_cast<uint64_t>(static_cast<int64_t>(s)));
    Entity e;
    memcpy(&e, nativeCall(), sizeof(e));
    return e;
}

// A vehicle of model TO where OLD is, at OLD's heading and speed, with a new driver of OLD's driver's model (a ped the
// population owns can't be moved into another vehicle: SET_PED_INTO_VEHICLE then does nothing), and a drive-around
// task; OLD and its driver go. From ViceHook's script fiber. OLD is held as a mission entity first, so the game can't
// free it during the waits below (on 1.0.2.1 a freed entity's handle still resolves). The new one is made 5 m above,
// so the two don't meet, and dropped in once OLD is gone. Each swap is one line in ViceHook.log.
bool swapVehicle(Entity old, uint64_t to) {
    holdAsMission(old);
    const uint64_t from = cell(kGetEntityModel, old);
    Vector3 at;
    nativeInit(kGetEntityCoords);
    pushEntity(old), nativePush64(0);
    memcpy(&at, nativeCall(), 16);
    const float heading = cellFloat(kGetEntityHeading, old), speed = cellFloat(kGetEntitySpeed, old);
    const Entity me = playerPed();
    Entity oldDriver = seat(old, -1);
    if (oldDriver == me) return letGo(old), false;
    if (oldDriver.valid()) holdAsMission(oldDriver);
    uint64_t driverModel = oldDriver.valid() ? cell(kGetEntityModel, oldDriver) : 0;
    // Traffic out of the player's sight moves with no ped in it (larp's start, 190 m up: 38 cars moving, none with a ped
    // in seat -1 or 0), so a moving car gets a driver of a model the game has loaded: a ped that's near already
    if (!driverModel && speed > 2.f) {
        Ped peds[64];
        const int n = worldGetAll(VH_WORLD_PEDS, peds, 64);
        for (int i = 0; i < n && !driverModel; i++)
            if (peds[i] != me && ambient(peds[i])) driverModel = cell(kGetEntityModel, peds[i]);
    }
    Vector3 above = at;
    above.z += 5.f;
    Vehicle fresh;
    if (!spawnVehicle(to, above, heading, &fresh)) {
        if (oldDriver.valid()) letGo(oldDriver);
        return letGo(old), false;
    }
    Ped driver{};
    bool seated = false;
    if (driverModel) {
        Vector3 beside = above;
        beside.z += 3.f;
        if (spawnPed(driverModel, beside, heading, &driver)) {
            nativeInit(kSetPedIntoVehicle);
            pushEntity(driver), pushEntity(fresh), nativePush64(static_cast<uint64_t>(-1));
            nativeCall();
            scriptWait(0);  // the move takes a frame
            seated = seat(fresh, -1) == driver;
        }
    }
    if (oldDriver.valid()) remove(oldDriver);
    remove(old);
    placeAt(fresh, at);
    if (seated) {
        float s = std::max(speed, 8.f);
        uint32_t bits;
        memcpy(&bits, &s, 4);
        nativeInit(kSetForwardSpeed);
        pushEntity(fresh), nativePush64(bits), nativePush64(0);
        nativeCall();
        nativeInit(kDriveWander);
        pushEntity(driver), pushEntity(fresh), nativePush64(bits), nativePush64(786603), nativePush64(0);  // normal driving
        nativeCall();
    }
    vhLog("spawn rules: vehicle 0x%llX swapped for 0x%llX (%llX,%llX) at %.0f %.0f %.0f, speed %.1f; old driver %d, new driver "
          "0x%llX %s", static_cast<unsigned long long>(from), static_cast<unsigned long long>(to),
          static_cast<unsigned long long>(fresh.a), static_cast<unsigned long long>(fresh.b), at.x, at.y, at.z, speed,
          oldDriver.valid(), static_cast<unsigned long long>(driverModel),
          !driverModel ? "(none: parked)" : !driver.valid() ? "not made" : seated ? "in seat -1" : "NOT in seat -1");
    if (driver.valid()) letGo(driver);
    letGo(fresh);  // the game's traffic now, as the first one was
    return true;
}
bool swapPed(Entity old, uint64_t to) {
    if (old == playerPed()) return false;
    Vector3 at;
    nativeInit(kGetEntityCoords);
    pushEntity(old), nativePush64(0);
    memcpy(&at, nativeCall(), 16);
    const float heading = cellFloat(kGetEntityHeading, old);
    remove(old);
    Ped fresh;
    if (!spawnPed(to, at, heading, &fresh)) return false;
    letGo(fresh);
    return true;
}

void emitSpawned(int kind, Entity e, uint64_t model) {
    char json[160];
    snprintf(json, sizeof(json), VH_SPAWNED_JSON,
             static_cast<unsigned long long>(e.a), static_cast<unsigned long long>(e.b), static_cast<unsigned long long>(model));
    eventEmit(kind == VH_WORLD_PEDS ? "ped_spawned" : "vehicle_spawned", json);
}

// A new vehicle moving with no one in it yet: the game puts the driver in later, as the car comes near (B16 tries 7
// and 8: a car caught that way had no driver to keep, and one made for it didn't take the seat). It waits here until
// the game gives it a driver or it stops, up to kWaitMs; then the rule acts.
struct Waiting { Entity e; int rule; ULONGLONG since; };
std::vector<Waiting> g_waiting;  // script thread only
constexpr ULONGLONG kWaitMs = 30000;
constexpr size_t kMaxWaiting = 64;

void act(int kind, Entity e, const Rule& r) {
    const bool done = !r.to ? (remove(e), true) : kind == VH_WORLD_VEHICLES ? swapVehicle(e, r.to) : swapPed(e, r.to);
    if (!done) return;
    std::lock_guard<std::mutex> lock(g_lock);
    for (Rule& x : g_rules)
        if (x.id == r.id) x.swaps++;
}
bool movingEmpty(Entity v) { return cellFloat(kGetEntitySpeed, v) > 2.f && !seat(v, -1).valid(); }
// Standing with no one in it. The game's parking spots make their car again when it goes, so swapping or deleting one
// starts a loop (a live run, 2026-12-19: the same few spots swapped every 2 s): rules leave parked cars alone.
bool parked(Entity v) { return cellFloat(kGetEntitySpeed, v) < 0.5f && !seat(v, -1).valid(); }
constexpr int kMaxActs = 4;  // swaps or deletions in one look at the world (about four a second)

void step(int kind, bool events) {
    static std::vector<Entity> now;
    now.resize(kMaxSeen);
    const int n = worldGetAll(kind, now.data(), kMaxSeen);
    if (n < 0) return;
    now.resize(static_cast<size_t>(std::min(n, kMaxSeen)));
    std::vector<Entity>& last = g_last[kind];
    if (!g_haveLast[kind]) {  // the first list is what was there already: nothing in it is new
        last = now, g_haveLast[kind] = true;
        return;
    }
    std::vector<Rule> rules;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (const Rule& r : g_rules)
            if (r.kind == kind) rules.push_back(r);
    }
    int acted = 0;
    auto ruleOf = [&](int id) { return std::find_if(rules.begin(), rules.end(), [&](const Rule& r) { return r.id == id; }); };
    if (kind == VH_WORLD_VEHICLES)
        for (size_t i = 0; i < g_waiting.size();) {
            const Waiting w = g_waiting[i];
            const auto r = ruleOf(w.rule);
            // gone from the world (its handle isn't asked: a deleted one still resolves), or its rule is
            if (r == rules.end() || std::find(now.begin(), now.end(), w.e) == now.end()) {
                g_waiting.erase(g_waiting.begin() + i);
                continue;
            }
            if (movingEmpty(w.e) && GetTickCount64() - w.since < kWaitMs) { i++; continue; }
            g_waiting.erase(g_waiting.begin() + i);
            if (parked(w.e) || acted++ >= kMaxActs) continue;  // it stopped with no one in it: a parked car now
            act(kind, w.e, *r);
        }
    for (const Entity& e : now) {
        if (std::find(last.begin(), last.end(), e) != last.end()) continue;
        if (!exists(e)) continue;
        const uint64_t model = cell(kGetEntityModel, e);
        if (events) emitSpawned(kind, e, model);
        for (const Rule& r : rules) {
            if (r.from != model) continue;
            g_lastPopulation = static_cast<int>(cell(kGetPopulationType, e) & 0xFF);
            if (!ambient(e)) break;
            if (kind == VH_WORLD_VEHICLES && parked(e)) break;  // a parking spot makes its car again when it goes: left alone
            if (kind == VH_WORLD_VEHICLES && r.to && movingEmpty(e)) {
                if (g_waiting.size() < kMaxWaiting) g_waiting.push_back({e, r.id, GetTickCount64()});
                break;
            }
            if (acted++ >= kMaxActs) break;  // the rest of this list stay as they are: a flood of new ones isn't chased
            act(kind, e, r);
            break;
        }
    }
    last.swap(now);
}

void spawnScript() {
    for (;;) {
        bool rules[2] = {};
        std::vector<uint64_t> on, off;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            for (Rule& r : g_rules) {
                rules[r.kind] = true;
                if (r.kind == VH_WORLD_VEHICLES && !r.to && !r.suppressed) on.push_back(r.from), r.suppressed = true;
            }
            off.swap(g_unsuppress);
        }
        for (uint64_t m : on) suppress(m, true);
        for (uint64_t m : off) suppress(m, false);
        const bool events[2] = {eventsNamed("ped_spawned"), eventsNamed("vehicle_spawned")};
        for (int kind : {VH_WORLD_PEDS, VH_WORLD_VEHICLES}) {
            if (rules[kind] || events[kind]) step(kind, events[kind]);
            else g_haveLast[kind] = false;  // starts afresh when wanted again
        }
        scriptWait(kEveryMs);
    }
}
}  // namespace

// Started by the first rule or the first subscriber to ped_spawned or vehicle_spawned (events.cpp)
void spawnRulesStart() {
    if (g_started.exchange(true)) return;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&spawnRulesStart), &self);
    scriptRegister(self, spawnScript);
}

void spawnRulesDrop(HMODULE module) {
    std::vector<uint64_t> unsuppress;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (auto it = g_rules.begin(); it != g_rules.end();) {
            if (it->module != module) { ++it; continue; }
            if (it->suppressed) unsuppress.push_back(it->from);
            it = g_rules.erase(it);
        }
    }
    std::lock_guard<std::mutex> lock(g_lock);
    g_unsuppress.insert(g_unsuppress.end(), unsuppress.begin(), unsuppress.end());
}

VH_API int spawnRuleAdd(int kind, uint64_t fromModel, uint64_t toModel) {
    if ((kind != VH_WORLD_PEDS && kind != VH_WORLD_VEHICLES) || !fromModel || fromModel == toModel)
        return vhLog("spawnRuleAdd: peds or vehicles, a model to match, and another to swap to (0 blocks)"), 0;
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(_ReturnAddress()), &m);
    int id;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        for (const Rule& r : g_rules)
            if (r.kind == kind && r.from == fromModel) return vhLog("spawnRuleAdd: model 0x%llX has a rule already", static_cast<unsigned long long>(fromModel)), 0;
        id = g_nextId++;
        g_rules.push_back({id, m, kind, fromModel, toModel, 0, false});
    }
    spawnRulesStart();
    return id;
}
VH_API BOOL spawnRuleRemove(int id) {
    Rule gone{};
    {
        std::lock_guard<std::mutex> lock(g_lock);
        auto it = std::find_if(g_rules.begin(), g_rules.end(), [&](const Rule& r) { return r.id == id; });
        if (it == g_rules.end()) return FALSE;
        gone = *it;
        g_rules.erase(it);
        if (gone.suppressed) g_unsuppress.push_back(gone.from);
    }
    return TRUE;
}
VH_API int spawnRuleCount(int id) {
    std::lock_guard<std::mutex> lock(g_lock);
    for (const Rule& r : g_rules)
        if (r.id == id) return r.swaps;
    return -1;
}
int spawnRulesLastPopulation() { return g_lastPopulation; }

// One entity, as a rule would: swapped for TO, or deleted when TO is 0. The handle must be in the world's list now
// (a deleted entity's handle still resolves on 1.0.2.1, so nothing else is asked of it), and traffic or ambient.
VH_API BOOL spawnSwap(Entity entity, uint64_t to) {
    if (!scriptCanWait()) return vhLog("spawnSwap: from a script only"), FALSE;
    static std::vector<Entity> list(kMaxSeen);
    for (int kind : {VH_WORLD_VEHICLES, VH_WORLD_PEDS}) {
        const int n = std::min(worldGetAll(kind, list.data(), kMaxSeen), kMaxSeen);
        if (std::find(list.begin(), list.begin() + std::max(n, 0), entity) == list.begin() + std::max(n, 0)) continue;
        if (!ambient(entity) || entity == playerPed()) return FALSE;
        if (!to) return remove(entity), TRUE;
        return (kind == VH_WORLD_VEHICLES ? swapVehicle(entity, to) : swapPed(entity, to)) ? TRUE : FALSE;
    }
    return FALSE;
}
