// Unlock Doors: with it on, a door that the map keeps locked opens when the player stands in front of it.
// What it decides is in doors.h. This file asks the game and ViceHook. ViceHook 0.32.0 or newer.
#include <cstdio>
#include <cstring>

#include "doors.h"
#include "natives.h"  // includes main.h, types.h and nativecaller.h

namespace {

constexpr uint64_t kIdByName = 0xB8F41C8FCC445A9Full;  // VI_GET_DOOR_ID_FROM_NAME_HASH(name) -> id
constexpr uint64_t kSetSlot = 0x395269F19E3F424Eull;   // VI_SET_DOOR_SLOT_FLAGS(id, slot, mask, value, release)
constexpr float kReach = 2.5f;                         // metres ahead of the player
constexpr ULONGLONG kFlowLost = 10000;                 // ms without an answer about the story before the doors go back

HMODULE g_module;
doors::ScriptDoors g_scripts;
std::atomic<int> g_key{'U'};
std::atomic<bool> g_alt{true};  // with Alt held
std::atomic<bool> g_toggle{false};  // the key
std::atomic<int> g_menu{-1};         // the menu's switch: -1 not touched

// On the game's own threads: put the door in the table and return
void onIdByName(uint64_t, const uint64_t*, int, const uint64_t* ret) {
    if (ret) g_scripts.add(ret[0], doors::ScriptDoors::kAsked);
}
void onSetSlot(uint64_t, const uint64_t* args, int argc, const uint64_t*) {
    if (argc >= 2) g_scripts.add(args[0], (args[1] & 0xFF) ? doors::ScriptDoors::kWroteMission : doors::ScriptDoors::kWroteFree);
}

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL alt, BOOL wasDown, BOOL isUp) {
    if (static_cast<int>(key) == g_key && (alt != FALSE) == g_alt && !wasDown && !isUp) g_toggle = true;
}

class Game : public doors::World {
public:
    doors::Pos player() override {
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
        return {p.x, p.y, p.z};
    }
    bool inside() override { return INTERIOR::GET_INTERIOR_FROM_ENTITY(PLAYER::PLAYER_PED_ID()) != 0; }
    doors::Thing ahead(doors::Pos* where) override {
        const Ped me = PLAYER::PLAYER_PED_ID();
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(me, TRUE), way = ENTITY::GET_ENTITY_FORWARD_VECTOR(me);
        Vector3 to = from;
        to.x += way.x * kReach, to.y += way.y * kReach;
        VhRayHit hit{};
        if (raycast(&from, &to, VH_RAY_ALL, me, VH_RAY_GLASS_STOPS, &hit) != 1 || !hit.entity.valid()) return {};
        if (ENTITY::IS_ENTITY_A_PED(hit.entity) || ENTITY::IS_ENTITY_A_VEHICLE(hit.entity)) return {};
        *where = {hit.pos.x, hit.pos.y, hit.pos.z};
        return {hit.entity.a, hit.entity.b};
    }
    // True only for an object with a door in it. It clears a flag no script uses, 31. Never 32 or more: that writes past the
    // game's own numbers. A door that a script or a mod made can have no id, and asking for it ends the game
    bool isDoor(const doors::Thing& t) override {
        Entity e{};
        e.a = t.a, e.b = t.b;
        return !ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) && _UNNAMED::VI_CLEAR_DOOR_ENTITY_FLAG(e, 31);
    }
    doors::DoorId doorOf(const doors::Thing& t) override {
        Entity e{};
        e.a = t.a, e.b = t.b;
        return _UNNAMED::VI_GET_DOOR_ID_FROM_ENTITY(e);
    }
    bool valid(doors::DoorId id) override { return CAM::VI_IS_DOOR_ID_VALID(id) != FALSE; }
    bool locked(doors::DoorId id) override { return _UNNAMED::VI_IS_DOOR_LOCKED(id) != FALSE; }
    // Slot 0, the lock bit, off. A mission's own lock is in slot 1 and wins
    void unlock(doors::DoorId id) override { CAM::VI_SET_DOOR_SLOT_FLAGS(id, FALSE, 1, 0, 0); }
    void giveBack(doors::DoorId id) override { CAM::VI_SET_DOOR_SLOT_FLAGS(id, FALSE, 0, 0, 1); }
    void log(const std::string& line) override { modLog(line.c_str()); }
};

Game g_game;
doors::Keeper g_keeper(g_game, g_scripts);
int g_page, g_item;

// The story, asked once a second: each call searches for it
class Story {
public:
    doors::Now now() {
        const uint32_t state = gameState(nullptr);
        if (state & VH_STATE_LOADING) return doors::Now::Loading;
        if (state & VH_STATE_CUTSCENE) return doors::Now::Story;
        if (state & ~VH_STATE_PHONE) return doors::Now::Wait;
        const ULONGLONG t = GetTickCount64();
        if (!asked_ || t - asked_ >= 1000) {
            VhFlow flow{};
            asked_ = t;
            if (getFlowState(&flow)) known_ = t, free_ = flow.running && flow.ticking && !flow.busy;
        }
        if (!known_ || t - known_ > kFlowLost) {
            if (!first_) first_ = t;
            if (!said_ && t - first_ > kFlowLost) {
                said_ = true;
                modLog("can't tell if a mission is running: no doors are unlocked");
                if (g_keeper.on()) showNotification("Unlock Doors can't tell if a mission is running, so it leaves the doors alone.");
            }
            return known_ ? doors::Now::Story : doors::Now::Wait;
        }
        first_ = 0, said_ = false;
        return free_ ? doors::Now::Free : doors::Now::Story;
    }

private:
    ULONGLONG asked_ = 0, known_ = 0, first_ = 0;
    bool free_ = false, said_ = false;
};
Story g_story;

void turn(bool on) {
    g_keeper.turn(on);
    menuItemSet(g_page, g_item, on);
    showNotification(on ? "Unlock Doors is on. Walk up to a locked door." : "Unlock Doors is off. The doors are locked again.");
}
void onMenu(int, int, int value, void*) { g_menu = value != 0; }

void onUnload() { g_keeper.releaseAll("the plugins reload"); }

void scriptMain() {
    char line[160];
    if (!nativeWatch(kIdByName, onIdByName) || !nativeWatch(kSetSlot, onSetSlot)) {
        modLog("can't see which doors the game's scripts use, so this mod stays off");
        showNotification("Unlock Doors doesn't work with this version of the game.");
        return;
    }
    if (!getHookFeature("raycast")) {
        modLog("no raycast in this version of the game, so this mod stays off");
        showNotification("Unlock Doors doesn't work with this version of the game.");
        return;
    }
    if (!(gameState(nullptr) & (VH_STATE_LOADING | VH_STATE_NOT_READY)))
        modLog("started while the game runs: doors that its scripts asked for before this are not known");

    const int key = configGetInt("", "key", 'U');
    g_key = key > 0 && key < 256 ? key : 'U';
    g_alt = configGetBool("", "alt", TRUE) != FALSE;
    const int keys[2] = {g_key, VK_MENU};
    inputClaim(g_module, nullptr, keys, g_alt ? 2 : 1, "Unlock Doors on or off");
    keyboardHandlerRegister(onKey);

    g_page = menuPageAdd(g_module, "Unlock Doors");
    VhMenuItem item{sizeof(VhMenuItem)};
    item.kind = VH_ITEM_TOGGLE;
    item.label = "Unlock the door in front of me";
    item.callback = onMenu;
    item.value = configGetBool("", "on", FALSE);
    g_item = menuItemAdd(g_page, &item);
    if (item.value) g_keeper.turn(true);
    snprintf(line, sizeof(line), "ready, key %s0x%02X, %s", g_alt ? "Alt + " : "", static_cast<unsigned>(keys[0]), item.value ? "on" : "off");
    modLog(line);

    for (;;) {
        if (g_toggle.exchange(false)) turn(!g_keeper.on());
        const int menu = g_menu.exchange(-1);
        if (menu >= 0 && (menu != 0) != g_keeper.on()) turn(menu != 0);
        if (g_keeper.on() || g_keeper.held()) g_keeper.tick(g_story.now());
        WAIT(250);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        unloadHandlerRegister(module, onUnload);
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);  // its menu page and its key claim go with it
    }
    return TRUE;
}
