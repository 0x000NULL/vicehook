// Game functions and fields by name (B25), so a plugin or a Lua mod doesn't keep offsets of one build.
//
// gameFn("uilog.objective.set") gives an engine function or global from the pattern table (patterns.cpp), by a name
// that stays the same when the pattern changes. gameField* read and write a field of an entity's object. Each field is
// read out of the code of a native that reads or writes it, and the bytes around it are checked, the way vehparts.cpp
// reads the part list. So a build whose code differs is found out, and its fields say "unavailable" with the reason,
// instead of pointing at the wrong bytes. Nothing here is a fixed address.
//
// Build 1.0.2.1 (tests/selftest.cpp checks the decoding against that exe):
//   vehicle.top_speed_modifier  MODIFY_VEHICLE_TOP_SPEED: handler +0x4A8BE20 -> +0x4AA60F0 (entity -> object +0xD35050)
//                               -> +0x310FA10 (object+0x9C -> component +0x4DB7A10) -> +0x3D52930: float at +0x460
//   vehicle.siren.state         IS_VEHICLE_SIREN_ON: handler +0x4A8A7E0 -> +0x4AA6E70 (entity -> object, object+0x9C
//                               -> component +0x4E9DBE0): byte at +0x60; the game counts the siren on when (byte & 0x38)
//   ped.knock_off_vehicle       SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE: handler +0x4BF8DA0 (entity -> ped +0x526E340)
//                               -> +0x4C034C0 -> +0x4C03500 (ped -> component +0x1B61240): bits 0-2 of the dword at +0xB08
//
// A world field (B38, "weather.*") belongs to no entity: it is a global of the game's weather state, found by the byte
// pattern of code that uses it (patterns.cpp, P_WEATHER_*), so the entity given to gameFieldGet and gameFieldSet is
// ignored. 1.0.2.1: weather.snow_level +0xAB46408 (float), weather.forced_type +0xAB461CC (int), weather.frozen
// +0xAB461D0 (byte), weather.change_type +0xAB461B0 (int), weather.override_type +0xAB46418 (int),
// weather.stay_after_change +0xAB461C5 (byte), weather.releasing +0xAB461C6 (byte), weather.hold_until +0xAB461C8 (int),
// weather.scripted_type +0xAB461E8 (int), weather.day_offset +0xAB46140 (int), weather.time_offset +0xAB46144 (float),
// weather.season_count +0xAB46540 (word), weather.season +0xAB46548 (int), weather.season_part +0xAB4654C (int).
// relationship.* are fields of an object the global at +0xA94B7A8 points to (null until the story has made it): value +0x17C
// (0 to 100), range_high +0x188, range_low +0x18C (the range the story allows now), blocked +0x191 (1: the game ignores a set).
// vehicle.gearbox.* and vehicle.engine.* (B38) are in the vehicle's transmission and drive components, which no native reads: each
// component comes from a typed getter found by byte pattern (P_VEH_TRANS game+0x5056860, P_VEH_DRIVE game+0x50572A0) from the vehicle
// object's entity id (+0x9C), the object from the same lookup vehicle.siren.state reads out of its native (game+0xD35050). The gearbox
// is at +0x10 of the transmission component: count +0xD4, current gear +0xC4, target gear +0xCC, first forward gear +0xE8, reverse
// gear +0xE4 (-1 when there is none), final drive +0x78 (float), cvt +0xF5; the offsets below add the 0x10. The engine is the object
// the drive component points to at +0xF0: speed +0x34, idle +0x74, redline +0x70 (floats, radians per second; x 9.549 is rpm). A field
// is used only when its component looks right (the gear count is 1 to 16, the first forward gear is below it and the reverse gear
// below that), and says unavailable otherwise.
// inventory.weapon_carry_limit.* are the three numbers the game's room check counts the weapons the player carries against: the
// weapon part (+0x190) of the player's own inventory (the function of P_LOCAL_INVENTORY), long guns at +0x234, handguns at +0x238
// and the third, limited kind at +0x244 (2, 2 and 1 for Jason and Lucia). The offsets are read out of the game's code: the setters
// of the long gun and handgun numbers store them, the room check subtracts the third. They are ints, 0 to 50 (the game's most).
// A raw write takes no weapon away, as the game's own setter does when a limit drops below what is carried.
#define VICEHOOK_BUILDING

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "core.h"
#include "../sdk/inc/main.h"

namespace {

uint8_t* rel32(uint8_t* insn, int len) { return insn + len + *reinterpret_cast<int32_t*>(insn + len - 4); }
uint32_t u32at(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }

uint8_t* find(uint8_t* from, size_t n, const char* bytes, size_t len) {
    for (size_t i = 0; i + len <= n; i++)
        if (memcmp(from + i, bytes, len) == 0) return from + i;
    return nullptr;
}
#define FIND(from, n, lit) find(from, n, lit, sizeof(lit) - 1)

// ---- functions and globals: public names over the pattern table

struct FnName { const char* name; EnginePattern p; };
constexpr FnName kFns[] = {
    {"uilog.objective.set", P_OBJECTIVE_SET},     {"uilog.objective.clear", P_OBJECTIVE_CLEAR},
    {"uilog.hint.builder", P_HINT_BUILDER},       {"uilog.subtitle.add", P_SUBTITLE_ADD},
    {"uilog.subtitle.remove", P_SUBTITLE_REMOVE}, {"uilog.subtitle.data", P_SUBTITLE_DATA},
    {"uilog.notice.tip_ctor", P_TIP_CTOR},        {"uilog.notice.toast_ctor", P_TOAST_CTOR},
    {"uilog.prompt.lookup", P_PROMPT_LOOKUP},     {"uilog.prompt.set_text", P_PROMPT_SET_TEXT},
    {"text.label.lookup", P_TEXT_LOOKUP},         {"text.label.of", P_TEXT_OF_LABEL},
    {"world.pool.peds", P_PED_POOL},              {"world.pool.vehicles", P_VEHICLE_POOL},
    {"world.pool.objects", P_OBJECT_POOL},        {"world.pool.blips", P_BLIP_POOL},
    {"entity.handle", P_ENTITY_HANDLE},           {"entity.ref", P_ENTITY_REF},
    {"pickup.resolve", P_PICKUP_RESOLVE},         {"item.definition", P_ITEM_DEFINITION},
    {"item.lookup", P_ITEM_LOOKUP},               {"inventory.local", P_LOCAL_INVENTORY},
    {"inventory.for_each", P_INVENTORY_FOR_EACH}, {"inventory.ready", P_INVENTORY_READY},
    {"money.pay_credit", P_PAY_CREDIT},           {"money.pay_out", P_PAY_OUT},
    {"shop.catalog", P_SHOP_CATALOG},             {"timecycle.vars", P_TC_VARS},
    {"timecycle.manager", P_TC_MANAGER},          {"timecycle.push", P_TC_PUSH},
    {"script.call", P_SCRIPT_CALL},               {"ped.skeleton", P_SKELETON},
};

// ---- fields

enum FieldType { F_FLOAT, F_BYTE, F_BITS, F_INT, F_WORD };
enum GetterKind { G_BY_ID, G_BY_OBJECT };  // the component from the object's id (at objId), or from the object itself

struct Field {
    const char* name;
    const char* entity;  // "vehicle" or "ped": what gameFieldGet takes; "world": none, the field is a global
    FieldType type;
    uint32_t mask;       // F_BITS: the bits it is
    bool (*decode)(Field& f, const char** why);
    // filled by decode
    uint8_t* lookup;     // entity -> object
    uint32_t objId;      // G_BY_ID: the object's component id
    GetterKind kind;
    uint8_t* getter;     // -> the component the field is in
    uint32_t offset;
    uint8_t* global;     // "world": the global itself
    bool deref;          // "world": the global points to an object and the field is at offset in it
    bool inv;            // "world": the field is a weapon carry limit, in the weapon part of the player's own inventory
    uint32_t via;        // entity fields: when not 0, the component's pointer at +via is the object the offset is in
    bool (*check)(const uint8_t* comp);  // entity fields: the component is what the field expects (null: no check)
    int heat;            // "world": 1 + which police heat field it is (src/heatfields.cpp), 0 for none: no address, the records are walked
};

using LookupFn = uint8_t* (*)(const Entity*);
using ById = uint8_t* (*)(uint32_t);
using ByObject = uint8_t* (*)(uint8_t*);

// The handler's own call after it copies the entity (vmovaps [rcx], xmm0; call)
uint8_t* innerOf(uint64_t native, const char** why) {
    auto* h = static_cast<uint8_t*>(nativeHandler(native));
    *why = "its native is not there";
    if (!h) return nullptr;
    *why = "its native is hooked (a trace on it?)";
    if (h[0] == 0xE9 || h[0] == 0xFF) return nullptr;
    *why = "its native's handler has changed";
    uint8_t* p = FIND(h, 0x60, "\xC5\xF8\x29\x01\xE8");
    return p ? rel32(p + 4, 5) : nullptr;
}

// The police heat fields (src/heatfields.cpp) are records walked from the player's heat component, not one address: decode only says the game's functions are there
bool decodeHeat(Field& f, int which, const char** why) {
    f.heat = which + 1;
    return heatFieldsAvailable(why);
}
bool decodeHeatTier(Field& f, const char** why) { return decodeHeat(f, 0, why); }
bool decodeHeatLookA(Field& f, const char** why) { return decodeHeat(f, 1, why); }
bool decodeHeatLookC(Field& f, const char** why) { return decodeHeat(f, 2, why); }
bool decodeHeatLookV(Field& f, const char** why) { return decodeHeat(f, 3, why); }

bool decodeTopSpeed(Field& f, const char** why) {
    uint8_t* in = innerOf(0x8B353295CA526C73ull, why);  // MODIFY_VEHICLE_TOP_SPEED
    if (!in) return false;
    *why = "the top speed code has changed";
    uint8_t* p = FIND(in, 0x40, "\x48\x8D\x4C\x24\x20");  // lea rcx, [rsp+0x20]: the entity
    uint8_t* c = p ? FIND(p, 0x10, "\xE8") : nullptr;
    if (!c) return false;
    f.lookup = rel32(c, 5);
    p = FIND(c, 0x30, "\x48\x89\xC1\x48\x83\xC4");  // mov rcx, rax; add rsp, N; jmp
    if (!p || p[7] != 0xE9) return false;
    uint8_t* t = rel32(p + 7, 5);
    if (t[0] == 0xE9 || memcmp(t + 0xA, "\x8B\x89", 2) != 0) return false;  // mov ecx, [rcx + id]
    f.objId = u32at(t + 0xC);
    p = FIND(t + 0x10, 0x20, "\xE8");
    if (!p) return false;
    f.kind = G_BY_ID, f.getter = rel32(p, 5);
    p = FIND(p, 0x50, "\x48\x89\xC1");  // mov rcx, rax: the component, then the clamp, then jmp store
    uint8_t* j = p ? FIND(p, 0x30, "\x48\x83\xC4\x38\xE9") : nullptr;
    if (!j) return false;
    uint8_t* s = rel32(j + 4, 5);
    // vmovss xmm0, [rcx + off]; vucomiss; jne; jp; ret; vmovss [rcx + off], xmm1; ret
    if (memcmp(s, "\xC5\xFA\x10\x81", 4) != 0 || memcmp(s + 0x11, "\xC5\xFA\x11\x89", 4) != 0) return false;
    f.offset = u32at(s + 4);
    return u32at(s + 0x15) == f.offset;
}

bool decodeSiren(Field& f, const char** why) {
    uint8_t* in = innerOf(0x2BD8340A7E0612F6ull, why);  // IS_VEHICLE_SIREN_ON
    if (!in) return false;
    *why = "the siren code has changed";
    uint8_t* p = FIND(in, 0x30, "\x48\x8D\x4C\x24\x28\xE8");
    if (!p) return false;
    f.lookup = rel32(p + 5, 5);
    p = FIND(p, 0x20, "\x8B\x88");  // mov ecx, [rax + id]; call component
    if (!p || p[6] != 0xE8) return false;
    f.objId = u32at(p + 2);
    f.kind = G_BY_ID, f.getter = rel32(p + 6, 5);
    p = FIND(p + 11, 0x20, "\x8A\x48");  // mov cl, [rax + off]; add rsp; jmp state
    if (!p) return false;
    f.offset = p[2];
    uint8_t* j = FIND(p, 0x10, "\xE9");
    if (!j) return false;
    uint8_t* st = rel32(j, 5);
    if (st[0] != 0xF6 || st[1] != 0xC1 || memcmp(st + 3, "\x0F\x95\xC0\xC3", 4) != 0) return false;  // test cl, M; setne
    return true;
}

// A vehicle's component through one of the typed getters (P_VEH_*), which no native uses: the vehicle's lookup and the place of its
// entity id are read out of the siren native's code as vehicle.siren.state does.
bool decodeVehicleComponent(Field& f, EnginePattern getter, uint32_t offset, uint32_t via, bool (*check)(const uint8_t*), const char** why) {
    Field s = f;
    if (!decodeSiren(s, why)) return false;
    *why = "the code that finds the component isn't in this game (ViceHook.log says which pattern)";
    if (!pattern(getter).at) return false;
    f.lookup = s.lookup, f.objId = s.objId, f.kind = G_BY_ID, f.getter = pattern(getter).at;
    f.offset = offset, f.via = via, f.check = check;
    return true;
}
// The gearbox is at +0x10 of the transmission component; it holds what a gearbox does when its gear count is 1 to 16, the first
// forward gear is one of them and the reverse gear is -1 or below the first forward gear.
bool gearboxOk(const uint8_t* comp) {
    int32_t count, first, reverse;
    memcpy(&count, comp + 0x10 + 0xD4, 4), memcpy(&first, comp + 0x10 + 0xE8, 4), memcpy(&reverse, comp + 0x10 + 0xE4, 4);
    return count >= 1 && count <= 16 && first >= 0 && first < count && reverse >= -1 && reverse < first;
}
bool engineOk(const uint8_t* comp) {
    uint64_t p;
    memcpy(&p, comp + 0xF0, 8);
    return p >= 0x10000 && p < 0x800000000000ull;
}
bool decodeGear(Field& f, uint32_t boxOffset, const char** why) { return decodeVehicleComponent(f, P_VEH_TRANS, 0x10 + boxOffset, 0, gearboxOk, why); }
bool decodeEngine(Field& f, uint32_t offset, const char** why) { return decodeVehicleComponent(f, P_VEH_DRIVE, offset, 0xF0, engineOk, why); }
bool decodeGearCount(Field& f, const char** why) { return decodeGear(f, 0xD4, why); }
bool decodeGearNow(Field& f, const char** why) { return decodeGear(f, 0xC4, why); }
bool decodeGearTarget(Field& f, const char** why) { return decodeGear(f, 0xCC, why); }
bool decodeGearFirst(Field& f, const char** why) { return decodeGear(f, 0xE8, why); }
bool decodeGearReverse(Field& f, const char** why) { return decodeGear(f, 0xE4, why); }
bool decodeFinalDrive(Field& f, const char** why) { return decodeGear(f, 0x78, why); }
bool decodeCvt(Field& f, const char** why) { return decodeGear(f, 0xF5, why); }
bool decodeEngineSpeed(Field& f, const char** why) { return decodeEngine(f, 0x34, why); }
bool decodeEngineIdle(Field& f, const char** why) { return decodeEngine(f, 0x74, why); }
bool decodeEngineRedline(Field& f, const char** why) { return decodeEngine(f, 0x70, why); }

// A ped's own locomotion speed bands (B38): four low and four high speeds in m/s, floats in the ped's locomotion object (the mover), which one function gives from the ped's
// entity id (P_MOVER). The low bands are at +0x1424, the high bands at +0x1438; the object's +0x14B0 points back at the ped's object. The layout is Kerosene's research
// (its indoor sprint work); ViceHook finds the function by its own byte pattern and checks the object points back at a ped.
bool moverOk(const uint8_t* comp) {
    uint64_t p = 0;
    memcpy(&p, comp + 0x14B0, 8);
    if (p < 0x10000 || p >= 0x800000000000ull) return false;
    uint32_t id = 0;
    memcpy(&id, reinterpret_cast<const void*>(p + 0x9C), 4);
    return (id & 0x3E0000) == 0x60000;
}
bool decodeBand(Field& f, uint32_t offset, const char** why) {
    *why = "the code that finds a ped's locomotion object isn't in this game (ViceHook.log says which pattern)";
    if (!pattern(P_MOVER).at || !pattern(P_ENTITY_REF).at) return false;
    f.lookup = pattern(P_ENTITY_REF).at, f.objId = 0x9C, f.kind = G_BY_ID, f.getter = pattern(P_MOVER).at;
    f.offset = offset, f.check = moverOk;
    return true;
}
bool decodeLow0(Field& f, const char** why) { return decodeBand(f, 0x1424, why); }
bool decodeLow1(Field& f, const char** why) { return decodeBand(f, 0x1428, why); }
bool decodeLow2(Field& f, const char** why) { return decodeBand(f, 0x142C, why); }
bool decodeLow3(Field& f, const char** why) { return decodeBand(f, 0x1430, why); }
bool decodeHigh0(Field& f, const char** why) { return decodeBand(f, 0x1438, why); }
bool decodeHigh1(Field& f, const char** why) { return decodeBand(f, 0x143C, why); }
bool decodeHigh2(Field& f, const char** why) { return decodeBand(f, 0x1440, why); }
bool decodeHigh3(Field& f, const char** why) { return decodeBand(f, 0x1444, why); }

bool decodeKnockOff(Field& f, const char** why) {
    auto* h = static_cast<uint8_t*>(nativeHandler(0xE4B883B7859ACA96ull));  // SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE
    *why = "its native is not there";
    if (!h) return false;
    *why = "its native is hooked (a trace on it?)";
    if (h[0] == 0xE9 || h[0] == 0xFF) return false;
    *why = "its native's handler has changed";
    uint8_t* p = FIND(h, 0x50, "\x48\x8D\x4C\x24\x20\xE8");
    if (!p) return false;
    f.lookup = rel32(p + 5, 5);
    p = FIND(p, 0x20, "\x89\xF2\xE8");  // mov edx, esi; call set
    if (!p) return false;
    uint8_t* s1 = rel32(p + 2, 5);
    *why = "the knock-off code has changed";
    if (!FIND(s1, 0x20, "\x83\xFF\x04")) return false;  // cmp edi, 4: values 0 to 4
    p = FIND(s1, 0x40, "\x89\xFA\x48\x83\xC4");          // mov edx, edi; add rsp, N; pop; pop; jmp
    uint8_t* j = p ? FIND(p, 0x10, "\xE9") : nullptr;
    if (!j) return false;
    uint8_t* s2 = rel32(j, 5);
    p = FIND(s2, 0x20, "\xE8");
    if (!p) return false;
    f.kind = G_BY_OBJECT, f.getter = rel32(p, 5);
    p = FIND(p, 0x20, "\x8B\x80");  // mov eax, [rax + off]
    if (!p) return false;
    f.offset = u32at(p + 2);
    uint8_t* w = FIND(p, 0x20, "\x89\x86");  // mov [rsi + off], eax
    if (!FIND(p, 0x20, "\x83\xE1\x07") || !w || u32at(w + 2) != f.offset) return false;
    f.mask = 7;
    return true;
}

// A world field: the global the engine pattern P finds (it matches exactly once in the image, or it is null)
bool decodeGlobal(Field& f, EnginePattern p, const char** why) {
    *why = "the code that uses it isn't in this game (ViceHook.log says which pattern)";
    f.global = pattern(p).at;
    return f.global != nullptr;
}
bool decodeSnow(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_SNOW, why); }
bool decodeForced(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_FORCED, why); }
bool decodeFrozen(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_FROZEN, why); }
bool decodeChange(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_OVER, why); }
bool decodeOverride(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_OVERRIDE, why); }
bool decodeStay(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_STAY, why); }
bool decodeReleasing(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_RELEASING, why); }
bool decodeHold(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_HOLD, why); }
bool decodeScripted(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_SCRIPTED, why); }
bool decodeDayOffset(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_DAYOFF, why); }
bool decodeTimeOffset(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_TIMEOFF, why); }
bool decodeSeasonCount(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_SEASON_COUNT, why); }
bool decodeSeason(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_SEASON, why); }
bool decodeSeasonPart(Field& f, const char** why) { return decodeGlobal(f, P_WEATHER_SEASON_PART, why); }
// A field in the relationship object (the offsets are in the pattern's own bytes)
bool decodeRelObject(Field& f, uint32_t offset, const char** why) {
    f.deref = true, f.offset = offset;
    return decodeGlobal(f, P_RELATIONSHIP, why);
}
bool decodeRelValue(Field& f, const char** why) { return decodeRelObject(f, 0x17C, why); }
bool decodeRelHigh(Field& f, const char** why) { return decodeRelObject(f, 0x188, why); }
bool decodeRelLow(Field& f, const char** why) { return decodeRelObject(f, 0x18C, why); }
bool decodeRelBlocked(Field& f, const char** why) { return decodeRelObject(f, 0x191, why); }

// The weapon carry limits. kWeaponPart is where the part is in an inventory (the game's set-limit native passes inventory+0x190 to the
// setter). The offsets and the "most" numbers come out of the bytes the three patterns found; the part is used only when its defaults
// are as the game fills them (see carryPart).
constexpr uint32_t kWeaponPart = 0x190, kCarryMost = 50;
uint32_t g_carryAt[3], g_carryMost[2];  // long, short, third; the most of long and short
// which 0 long, 1 short: the setter's `mov eax, [rcx+most]` at +20 and `mov [rsi+limit], ecx` at +55. 2 third: `sub edi, [rsi+limit]` at +25.
bool decodeCarry(Field& f, EnginePattern p, int which, const char** why) {
    *why = "the code that sets it isn't in this game (ViceHook.log says which pattern)";
    const uint8_t* c = pattern(p).at;
    if (!c) return false;
    *why = "the code that sets it has changed";
    if (which == 2) {
        if (c[25] != 0x2B || c[26] != 0xBE) return false;
        f.offset = u32at(c + 27);
    } else {
        if (c[20] != 0x8B || c[21] != 0x81 || c[55] != 0x89 || c[56] != 0x8E) return false;
        g_carryMost[which] = u32at(c + 22);
        f.offset = u32at(c + 57);
    }
    if (f.offset < 0x200 || f.offset > 0x300) return false;
    g_carryAt[which] = f.offset;
    f.inv = true, f.global = const_cast<uint8_t*>(c);
    return true;
}
bool decodeCarryLong(Field& f, const char** why) { return decodeCarry(f, P_CARRY_LONG, 0, why); }
bool decodeCarryShort(Field& f, const char** why) { return decodeCarry(f, P_CARRY_SHORT, 1, why); }
bool decodeCarryThird(Field& f, const char** why) { return decodeCarry(f, P_CARRY_ROOM, 2, why); }

Field g_fields[] = {
    {"vehicle.top_speed_modifier", "vehicle", F_FLOAT, 0, decodeTopSpeed},
    {"vehicle.siren.state", "vehicle", F_BYTE, 0, decodeSiren},
    {"ped.knock_off_vehicle", "ped", F_BITS, 0, decodeKnockOff},
    {"weather.snow_level", "world", F_FLOAT, 0, decodeSnow},
    {"weather.forced_type", "world", F_INT, 0, decodeForced},
    {"weather.frozen", "world", F_BYTE, 0, decodeFrozen},
    {"weather.change_type", "world", F_INT, 0, decodeChange},
    {"weather.override_type", "world", F_INT, 0, decodeOverride},
    {"weather.stay_after_change", "world", F_BYTE, 0, decodeStay},
    {"weather.releasing", "world", F_BYTE, 0, decodeReleasing},
    {"weather.hold_until", "world", F_INT, 0, decodeHold},
    {"weather.scripted_type", "world", F_INT, 0, decodeScripted},
    {"weather.day_offset", "world", F_INT, 0, decodeDayOffset},
    {"weather.time_offset", "world", F_FLOAT, 0, decodeTimeOffset},
    {"weather.season_count", "world", F_WORD, 0, decodeSeasonCount},
    {"weather.season", "world", F_INT, 0, decodeSeason},
    {"weather.season_part", "world", F_INT, 0, decodeSeasonPart},
    {"police.heat_tier", "world", F_INT, 0, decodeHeatTier},
    {"police.known_look.appearance", "world", F_INT, 0, decodeHeatLookA},
    {"police.known_look.clothing", "world", F_INT, 0, decodeHeatLookC},
    {"police.known_look.vehicle", "world", F_INT, 0, decodeHeatLookV},
    {"relationship.value", "world", F_INT, 0, decodeRelValue},
    {"relationship.range_high", "world", F_INT, 0, decodeRelHigh},
    {"relationship.range_low", "world", F_INT, 0, decodeRelLow},
    {"relationship.blocked", "world", F_BYTE, 0, decodeRelBlocked},
    {"vehicle.gearbox.gear_count", "vehicle", F_INT, 0, decodeGearCount},
    {"vehicle.gearbox.current_gear", "vehicle", F_INT, 0, decodeGearNow},
    {"vehicle.gearbox.target_gear", "vehicle", F_INT, 0, decodeGearTarget},
    {"vehicle.gearbox.first_forward_gear", "vehicle", F_INT, 0, decodeGearFirst},
    {"vehicle.gearbox.reverse_gear", "vehicle", F_INT, 0, decodeGearReverse},
    {"vehicle.gearbox.final_drive", "vehicle", F_FLOAT, 0, decodeFinalDrive},
    {"vehicle.gearbox.cvt", "vehicle", F_BYTE, 0, decodeCvt},
    {"vehicle.engine.speed", "vehicle", F_FLOAT, 0, decodeEngineSpeed},
    {"vehicle.engine.idle_speed", "vehicle", F_FLOAT, 0, decodeEngineIdle},
    {"vehicle.engine.redline_speed", "vehicle", F_FLOAT, 0, decodeEngineRedline},
    {"ped.locomotion.low_0", "ped", F_FLOAT, 0, decodeLow0},
    {"ped.locomotion.low_1", "ped", F_FLOAT, 0, decodeLow1},
    {"ped.locomotion.low_2", "ped", F_FLOAT, 0, decodeLow2},
    {"ped.locomotion.low_3", "ped", F_FLOAT, 0, decodeLow3},
    {"ped.locomotion.high_0", "ped", F_FLOAT, 0, decodeHigh0},
    {"ped.locomotion.high_1", "ped", F_FLOAT, 0, decodeHigh1},
    {"ped.locomotion.high_2", "ped", F_FLOAT, 0, decodeHigh2},
    {"ped.locomotion.high_3", "ped", F_FLOAT, 0, decodeHigh3},
    {"inventory.weapon_carry_limit.long", "world", F_INT, 0, decodeCarryLong},
    {"inventory.weapon_carry_limit.short", "world", F_INT, 0, decodeCarryShort},
    {"inventory.weapon_carry_limit.third", "world", F_INT, 0, decodeCarryThird},
};
constexpr int kFieldCount = sizeof(g_fields) / sizeof(g_fields[0]);
bool g_ok[kFieldCount];
const char* g_why[kFieldCount];
std::once_flag g_decoded;

void decodeAll() {
    std::call_once(g_decoded, [] {
        int n = 0;
        for (int i = 0; i < kFieldCount; i++) {
            const char* why = "";
            __try {
                g_ok[i] = g_fields[i].decode(g_fields[i], &why);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                g_ok[i] = false, why = "reading its native's code faulted";
            }
            g_why[i] = g_ok[i] ? "" : why;
            if (g_ok[i]) n++;
            else vhLog("game field %s: unavailable: %s", g_fields[i].name, why);
        }
        vhLog("game fields: %d of %d confirmed for this build", n, kFieldCount);
    });
}

int fieldIndex(const char* name) {
    if (!name) return -1;
    for (int i = 0; i < kFieldCount; i++)
        if (strcmp(g_fields[i].name, name) == 0) return i;
    return -1;
}

bool isWorld(const Field& f) { return strcmp(f.entity, "world") == 0; }

// True when E is the kind of entity F belongs to, as the game's IS_ENTITY_A_PED or IS_ENTITY_A_VEHICLE says
bool rightKind(const Field& f, Entity e) {
    nativeInit(strcmp(f.entity, "ped") == 0 ? 0xD225B15A307E896Eull : 0xA03313B33C26950Bull);
    nativePush64(e.a), nativePush64(e.b);
    return (nativeCall()[0] & 0xFF) != 0;
}

// The weapon part of the player's own inventory, or null: no inventory yet, or what is there is not the part the limits are in. The
// part counts as one when it holds the numbers the game fills it from: the defaults after the long gun, handgun and third limits
// (2, 2, 1) and the most of the long guns and handguns (50, 50).
uint8_t* carryPart() {
    __try {
        uint8_t* fn = pattern(P_LOCAL_INVENTORY).at;
        if (!fn || !g_carryMost[0] || !g_carryMost[1]) return nullptr;
        uint8_t* inv = reinterpret_cast<uint8_t* (*)()>(fn)();
        if (reinterpret_cast<uintptr_t>(inv) < 0x10000) return nullptr;
        uint8_t* part = inv + kWeaponPart;
        if (u32at(part + g_carryAt[0] + 8) != 2 || u32at(part + g_carryAt[1] + 8) != 2 || u32at(part + g_carryAt[2] + 4) != 1 ||
            u32at(part + g_carryMost[0]) != kCarryMost || u32at(part + g_carryMost[1]) != kCarryMost)
            return nullptr;
        return part;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The field's address in E's object, or null. Calls the game's own lookups: script thread.
uint8_t* fieldAt(const Field& f, Entity e) {
    if (isWorld(f)) {
        if (f.inv) {
            uint8_t* part = carryPart();
            return part ? part + f.offset : nullptr;
        }
        if (!f.deref) return f.global;
        __try {
            uint8_t* obj = *reinterpret_cast<uint8_t**>(f.global);
            return reinterpret_cast<uintptr_t>(obj) >= 0x10000 ? obj + f.offset : nullptr;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return nullptr;
        }
    }
    if (!rightKind(f, e)) return nullptr;
    __try {
        uint8_t* obj = reinterpret_cast<LookupFn>(f.lookup)(&e);
        if (!obj) return nullptr;
        uint8_t* comp = f.kind == G_BY_ID ? reinterpret_cast<ById>(f.getter)(u32at(obj + f.objId))
                                          : reinterpret_cast<ByObject>(f.getter)(obj);
        if (!comp || (f.check && !f.check(comp))) return nullptr;
        if (f.via) {
            comp = *reinterpret_cast<uint8_t**>(comp + f.via);
            if (reinterpret_cast<uintptr_t>(comp) < 0x10000) return nullptr;
        }
        return comp + f.offset;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool readField(const Field& f, uint8_t* at, double* v) {
    __try {
        if (f.type == F_FLOAT) { float x; memcpy(&x, at, 4); *v = x; }
        else if (f.type == F_INT) { int32_t x; memcpy(&x, at, 4); *v = x; }
        else if (f.type == F_WORD) { uint16_t x; memcpy(&x, at, 2); *v = x; }
        else if (f.type == F_BYTE) *v = at[0];
        else *v = u32at(at) & f.mask;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool writeField(const Field& f, uint8_t* at, double v) {
    __try {
        if (f.type == F_FLOAT) { const float x = static_cast<float>(v); memcpy(at, &x, 4); }
        else if (f.type == F_INT) { const int32_t x = static_cast<int32_t>(v); memcpy(at, &x, 4); }
        else if (f.type == F_WORD) { const uint16_t x = static_cast<uint16_t>(v); memcpy(at, &x, 2); }
        else if (f.type == F_BYTE) at[0] = static_cast<uint8_t>(v);
        else { const uint32_t w = (u32at(at) & ~f.mask) | (static_cast<uint32_t>(v) & f.mask); memcpy(at, &w, 4); }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int say(char* out, int cap, const char* text) {
    if (out && cap > 0) snprintf(out, cap, "%s", text);
    return 0;
}

}  // namespace

// For selftest: decode one field against the running image, without the once-only cache
bool gameFieldDecode(const char* name, uint32_t* offset, uint8_t** getter, uint8_t** lookup, const char** why) {
    const int i = fieldIndex(name);
    *why = "no field of that name";
    if (i < 0) return false;
    Field f = g_fields[i];
    const bool ok = f.decode(f, why);
    if (ok) *why = "confirmed";
    *offset = f.offset, *getter = isWorld(f) ? f.global : f.getter, *lookup = f.lookup;
    return ok;
}

VH_API void* gameFn(const char* name) {
    if (!name) return nullptr;
    for (const FnName& f : kFns)
        if (strcmp(f.name, name) == 0) return pattern(f.p).at;
    return nullptr;
}

VH_API int gameFieldInfo(const char* name, char* out, int cap) {
    const int i = fieldIndex(name);
    if (i < 0) return say(out, cap, "no game field of that name"), -1;
    decodeAll();
    if (!g_ok[i]) {
        char why[160];
        snprintf(why, sizeof(why), "unavailable: %s", g_why[i]);
        return say(out, cap, why);
    }
    const Field& f = g_fields[i];
    char what[160];
    const char* type = f.type == F_FLOAT ? "a float" : f.type == F_INT ? "an int" : f.type == F_WORD ? "a word" : f.type == F_BYTE ? "a byte" : "bits";
    if (f.heat) snprintf(what, sizeof(what), "%s of the player's police heat records (no entity), found from the heat component", type);
    else if (isWorld(f)) snprintf(what, sizeof(what), "%s of the game's %s (no entity), found by its code", type,
                             f.inv ? "weapon carry limits (the player's inventory)" : f.deref ? "relationship object" : "weather state");
    else snprintf(what, sizeof(what), "%s of a %s, at +0x%X of its %s", type, f.entity, f.offset, f.via ? "engine object" : "component");
    say(out, cap, what);
    return 1;
}

VH_API BOOL gameFieldGet(Entity e, const char* name, double* value) {
    const int i = fieldIndex(name);
    if (i < 0 || !value) return FALSE;
    decodeAll();
    if (!g_ok[i]) return FALSE;
    if (g_fields[i].heat) return heatFieldGet(g_fields[i].heat - 1, value) ? TRUE : FALSE;
    uint8_t* at = fieldAt(g_fields[i], e);
    return at && readField(g_fields[i], at, value) ? TRUE : FALSE;
}

// A vehicle's control component (its driver inputs), found the way the vehicle fields find their components (the vehicle's lookup read out of the siren native, then the typed getter
// P_VEH_CONTROL), for vehiclePedal; null when the code isn't there or the entity isn't a vehicle. Script thread.
uint8_t* vehicleControlOf(Entity vehicle) {
    static Field f;
    static bool ok = false;
    static std::once_flag once;
    std::call_once(once, [] {
        f.name = "vehicle.control", f.entity = "vehicle", f.type = F_INT;
        const char* why = "";
        __try {
            ok = decodeVehicleComponent(f, P_VEH_CONTROL, 0, 0, nullptr, &why);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ok = false, why = "reading the siren native's code faulted";
        }
        if (!ok) vhLog("vehicle control component: unavailable: %s", why);
    });
    return ok ? fieldAt(f, vehicle) : nullptr;
}

// A vehicle's own handling record store (W21): the vehicle component the typed getter P_VEH_STORE gives, the store inline at its +0x10 (+0x14 the
// record count, +0x18 the records). Null when the code isn't there, the entity isn't a vehicle or the count or the list don't look right. Script thread.
bool storeOk(const uint8_t* comp) {
    int32_t n;
    uint64_t list;
    memcpy(&n, comp + 0x24, 4), memcpy(&list, comp + 0x28, 8);
    return n > 0 && n <= 64 && list >= 0x10000 && list < 0x800000000000ull;
}
uint8_t* vehicleStoreOf(Entity vehicle) {
    static Field f;
    static bool ok = false;
    static std::once_flag once;
    std::call_once(once, [] {
        f.name = "vehicle.store", f.entity = "vehicle", f.type = F_INT;
        const char* why = "";
        __try {
            ok = decodeVehicleComponent(f, P_VEH_STORE, 0x10, 0, storeOk, &why);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ok = false, why = "reading the siren native's code faulted";
        }
        if (!ok) vhLog("vehicle record store: unavailable: %s", why);
    });
    return ok ? fieldAt(f, vehicle) : nullptr;
}

VH_API BOOL gameFieldSet(Entity e, const char* name, double value) {
    const int i = fieldIndex(name);
    if (i < 0) return FALSE;
    decodeAll();
    if (!g_ok[i]) return FALSE;
    if (g_fields[i].inv && !(value >= 0 && value <= kCarryMost))
        return vhLog("game field %s: %g is not 0 to %u", g_fields[i].name, value, kCarryMost), FALSE;
    if (g_fields[i].heat) return heatFieldSet(g_fields[i].heat - 1, value) ? TRUE : FALSE;
    // These sit at offsets found by shape in a component: a read is only a wrong number, a write is not
    if ((!strncmp(g_fields[i].name, "vehicle.engine.", 15) || !strncmp(g_fields[i].name, "vehicle.gearbox.", 16)) && !layoutsKnown()) {
        static std::atomic<bool> said{false};
        if (!said.exchange(true)) vhLog("game field %s: not written: game build %u is not one whose memory layout has been checked", g_fields[i].name, getGameVersion());
        return FALSE;
    }
    uint8_t* at = fieldAt(g_fields[i], e);
    return at && writeField(g_fields[i], at, value) ? TRUE : FALSE;
}
