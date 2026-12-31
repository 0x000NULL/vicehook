// ViceMenu: the cheat menu bundled with ViceHook.
//
// F4 opens it. Numpad 8/2 or the arrows move, 4/6 or Left/Right change a value,
// 5 or Enter selects, 0 or Backspace goes back; while it is open those keys
// don't reach the game. The Keys page (or ViceMenu.ini's [keys]) changes them,
// and gives any toggle or action a hotkey that works while the menu is closed.
// On a pad, RB + d-pad right opens it; the d-pad moves and changes values, A
// selects, B goes back, and those buttons don't reach the game while it is open.
// Toggles are re-applied while on, because the game's own scripts set the same
// state back. Settings, positions, keys, hotkeys, favourites and the garage are
// kept in ViceMenu.ini beside the .asi.
#include <windows.h>
#include <delayimp.h>
#include "../src/sysdelay.h"
#include <d3d12.h>
#include <winhttp.h>

#include <algorithm>
#include <atomic>
#include <shlobj.h>
#include <shellapi.h>
#include <bcrypt.h>

#include <atomic>
#include <cmath>
#include <limits>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <deque>
#include <map>
#include <memory>
#include <sstream>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "../sdk/inc/natives.h"
#include "landmarks.h"
#include "placelist.h"
#include "interiornames.h"
#include "interiorlabels.h"
#include "savespage.h"
#include "weatherlist.h"
#include "scenariolist.h"
#include "cliplist.h"
#include "luahost.h"
#include "hookgame.h"
#include "modlist.h"
#include "modfiles.h"
#include "nearcar.h"
#include "zipread.h"
#include "perflist.h"
#include "places.h"
#include "loadouts.h"
#include "hash64.h"
#include "profiles.h"
#include "settings.h"
#include "wholefile.h"
#include "preview.h"
#include "spawnlist.h"
#include "storylist.h"
#include "help.h"
#include "theme.h"
#include "vh_builtins.h"
#include "vh_langs.h"
#include "weaponlist.h"

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "ole32.lib")

namespace {

// ---------------------------------------------------------------------------
// Languages: English, and each language file: lang/*.txt, built in (vh_langs.h), and ViceMenu-lang\*.txt beside
// ViceMenu.asi, read at start (a file there adds a language, or replaces a built-in one with its code). Keyed by the
// English text; a missing entry stays English. Log lines and the self-test stay English, so logs stay searchable.
// ---------------------------------------------------------------------------
std::vector<vm::Language> g_langs;
int g_langChoice;               // 0 auto (the Windows display language), 1 English, then g_langs[choice - 2]
const vm::Language* g_lang;     // the language in use; null for English

const char* tr(const char* en) {
    if (!g_lang) return en;
    auto it = g_lang->text.find(en);
    return it == g_lang->text.end() ? en : it->second.c_str();
}

// printf with a translated format: one whole sentence per message, so word order can change with the language.
std::string trf(const char* fmt, ...) {
    char b[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), tr(fmt), a);
    va_end(a);
    return b;
}

// Automatic: the language whose code is Windows' display language (de-DE), else its first part (de); Chinese in
// Taiwan, Hong Kong and Macau is zh-TW.
void pickLanguage() {
    g_lang = nullptr;
    if (g_langChoice >= 2) {
        if (g_langChoice - 2 < static_cast<int>(g_langs.size())) g_lang = &g_langs[g_langChoice - 2];
        return;
    }
    if (g_langChoice != 0) return;
    wchar_t w[LOCALE_NAME_MAX_LENGTH] = L"";
    if (!LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), w, LOCALE_NAME_MAX_LENGTH, 0)) return;
    std::string want;
    for (const wchar_t* p = w; *p; p++) want += static_cast<char>(*p < 128 ? *p : '?');
    const std::string primary = want.substr(0, want.find('-'));
    if (primary == "zh")
        want = want.find("TW") != std::string::npos || want.find("HK") != std::string::npos ||
                       want.find("MO") != std::string::npos || want.find("Hant") != std::string::npos
                   ? "zh-TW"
                   : "zh-CN";
    for (auto& l : g_langs)
        if (_stricmp(l.code.c_str(), want.c_str()) == 0) return void(g_lang = &l);
    for (auto& l : g_langs)
        if (_stricmp(l.code.substr(0, l.code.find('-')).c_str(), primary.c_str()) == 0) return void(g_lang = &l);
}

// ---------------------------------------------------------------------------
// ViceHook.dll is delay-loaded (CMakeLists.txt) and bound all at once in DllMain, so an export this ViceHook.dll lacks
// (an older ViceHook, or another project's build) is noted here instead of failing ViceMenu's load. ViceMenu then
// runs oldHostMain, which calls none of them.
// ---------------------------------------------------------------------------
const char* g_lacks[100];  // the names, in ViceMenu's own import table; more slots than ViceMenu has imports
size_t g_lackCount;
bool g_bound;  // DllMain bound ViceHook.dll's exports

bool lacks(const char* name) {
    for (size_t i = 0; i < g_lackCount; i++)
        if (strcmp(g_lacks[i], name) == 0) return true;
    return false;
}

// Bound in place of each export the DLL lacks. Never called: no stand-in can return every type an export does.
void missingExport() {}

FARPROC WINAPI onDelayFail(unsigned what, PDelayLoadInfo d) {
    if (what != dliFailGetProc || !d->dlp.fImportByName) return nullptr;  // the helper then raises: see bindViceHook
    if (g_lackCount < std::size(g_lacks)) g_lacks[g_lackCount++] = d->dlp.szProcName;
    return reinterpret_cast<FARPROC>(missingExport);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) {
        h += static_cast<uint8_t>(tolower(static_cast<uint8_t>(*s)));
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

Vector3 vec(float x, float y, float z) { return Vector3{x, y, z, 0}; }

// Shown in the menu's language, logged in English.
std::string g_said;  // the last one in English: the self-test reads it
void notifyText(const std::string& shown, const std::string& logged) {
    g_said = logged;
    if (!lacks("showNotification")) showNotification(shown.c_str());  // ViceHook 0.1.0 has no toasts (oldHostMain)
    logLine(("ViceMenu: " + logged).c_str());
}
void notify(const char* en) { notifyText(tr(en), en); }
void notifyf(const char* fmt, ...) {
    char en[512], shown[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(en, sizeof(en), fmt, a);
    va_end(a);
    va_start(a, fmt);
    vsnprintf(shown, sizeof(shown), tr(fmt), a);
    va_end(a);
    notifyText(shown, en);
}

Ped me() { return PLAYER::PLAYER_PED_ID(); }

Vehicle myVehicle() { return PED::GET_VEHICLE_PED_IS_USING(me(), FALSE); }

// What moves when the player moves: the vehicle when driving.
Entity mover() {
    Vehicle v = myVehicle();
    return v.valid() ? v : me();
}

ULONGLONG g_watchUntil;  // a teleport's landing is watched until then (watchLanding), 0 when it isn't

// A teleport that left E where it was is tried once more, unfrozen (an M29 run, 2026-12-17: after one interior every
// teleport left the player in place), and the log says so.
void teleport(Entity e, Vector3 p) {
    if (e == mover()) g_watchUntil = 0;  // the menu moves the player itself: that is no fall
    ENTITY::SET_ENTITY_COORDS(e, p, FALSE, FALSE, FALSE, FALSE, -1.0f);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    if ((at.x - p.x) * (at.x - p.x) + (at.y - p.y) * (at.y - p.y) < 25.f) return;
    const bool frozen = ENTITY::_IS_ENTITY_FROZEN(e) != FALSE;
    ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    ENTITY::SET_ENTITY_COORDS(e, p, FALSE, FALSE, FALSE, FALSE, -1.0f);
    const Vector3 again = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    char l[400];
    snprintf(l, sizeof(l), "ViceMenu: a teleport to %.0f %.0f left it at %.0f %.0f (frozen %d); unfrozen and tried again: at %.0f %.0f",
             p.x, p.y, at.x, at.y, frozen, again.x, again.y);
    logLine(l);
    if ((again.x - p.x) * (again.x - p.x) + (again.y - p.y) * (again.y - p.y) < 25.f) return;
    // Still held (M29 runs, 2026-12-17: after one interior every teleport left the player at -458 -877, not frozen). What
    // the game says about the player, then whatever could hold it let go, and once more without the offset.
    const Ped self = me();
    snprintf(l, sizeof(l), "ViceMenu: held at %.0f %.0f: attached %d, ragdoll %d, dead %d, in a vehicle %d, interior %d, load scene %d, "
             "switch %d, faded out %d, in water %d",
             again.x, again.y, ENTITY::IS_ENTITY_ATTACHED(e), PED::IS_PED_RAGDOLL(self), ENTITY::IS_ENTITY_DEAD(self),
             PED::IS_PED_IN_ANY_VEHICLE(self, FALSE, FALSE, FALSE), INTERIOR::GET_INTERIOR_FROM_ENTITY(e),
             STREAMING::IS_LOAD_SCENE_ACTIVE(), STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS(), CAM::IS_SCREEN_FADED_OUT(),
             ENTITY::IS_ENTITY_IN_WATER(e));
    logLine(l);
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(self, FALSE, FALSE);
    if (ENTITY::IS_ENTITY_ATTACHED(e)) ENTITY::DETACH_ENTITY(e, TRUE, TRUE);
    STREAMING::NEW_LOAD_SCENE_STOP();
    STREAMING::CLEAR_FOCUS();
    INTERIOR::CLEAR_ROOM_FOR_ENTITY(e);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, p, FALSE, FALSE, FALSE, 0.f);
    const Vector3 freed = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    snprintf(l, sizeof(l), "ViceMenu: let go (tasks cleared, detached, load scene stopped, focus and room cleared), then: at %.0f %.0f",
             freed.x, freed.y);
    logLine(l);
}

namespace water { bool calmWater(Vector3 at, float* h); }
// The ground under AT. The native writes the height on every return it makes; when it faults (ViceHook catches it) the
// height stays NaN, and FAULTED says so. Three faults in a row and ViceHook stops calling it for the session, so the
// callers stop at two (2026-12-16: it faulted in game at a county's point although collision read as loaded).
bool groundZ(Vector3 at, float* z, bool* faulted = nullptr) {
    // 16-byte aligned: the game writes through these with aligned stores, and a 4-byte aligned buffer faulted in some
    // builds and not others, as the stack layout moved (2026-12-16)
    alignas(16) float normal[4] = {};
    alignas(16) float found = std::numeric_limits<float>::quiet_NaN();
    at.z = 1000.f;
    // The native writes through plain pointers (float*, vector*).
    const bool ok = MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(at, reinterpret_cast<Any>(&found), reinterpret_cast<Any>(normal)) != FALSE;
    if (faulted) *faulted = !ok && std::isnan(found);
    if (!ok) return false;
    *z = found;
    return true;
}

bool keyDown(int vk) {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId() && GetAsyncKeyState(vk) < 0;
}

// ---------------------------------------------------------------------------
// State of the features
// ---------------------------------------------------------------------------
struct {
    bool god, neverWanted, policeIgnore, everyoneIgnore, noRagdoll, invisible, stamina, fastRun, freeze;
    int runRate = 2;  // index into kRates
    bool infAmmo;
    bool vehGod, vehAutoRepair, seatbelt, vehInvisible;
    bool noclip;
    int weather;
    bool holdWeather;
    bool thermalVision, nightVision;
    int traffic = 4, peds = 4;  // index into kDensity; 4 = 1.0 (normal)
    bool noCops, noTrains, noBoats;
    bool showCoords, showSpeed;
    bool saveWarning = true;  // M30: the notice when a save starts with mods on (Misc)
    int accent = 0, layout = 0;  // Misc: the accent preset and the layout (theme.h); ViceMenu.theme wins over both
    int savedWanted = -1;
    int wanted;  // choice for "Set wanted level"
    bool superJump, explosiveAmmo, oneShot;
    bool focus;  // M15: unlimited focus
    int regen;   // M15: health regeneration, an index into kRegen
    bool walkOnWater;
    int power;   // index into kPower; 0 = normal
    bool fly, autoDrive;  // M17: the vehicle flies where the camera points; the game drives it
    int gunMode;          // M16: what a shot does to what the player aims at, an index into kGunModes
    bool fleePeds;
    int gravity; // index into kGravity
    bool enterSpawned = true;
    int look[std::size(kLooks)];  // option per looks slot
} S;

const float kRates[] = {1.25f, 1.5f, 2.0f, 2.5f, 3.0f};
const float kDensity[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
const float kPower[] = {1.0f, 2.0f, 5.0f, 10.0f, 25.0f, 50.0f};
const char* kGravity[] = {"Normal", "Low", "Very low", "Moon"};
const float kGravityStrength[] = {9.8f, 6.0f, 3.0f, 1.6f};  // m/s2
const float kRain[] = {0.0f, 0.25f, 0.5f, 1.0f};
const float kWind[] = {0.0f, 3.0f, 8.0f, 12.0f};
const float kWaves[] = {0.0f, 0.5f, 1.0f, 2.0f, 3.0f};
int g_rain, g_wind, g_waves = 2;
const char* kWeathers[] = {"sunny", "am_clear", "highpressure", "am_mixed", "fog", "am_fog", "am_heavyrain",
                           "am_thunder_storm", "am_thunder_lightning_au", "am_tropical_storm", "hurricane"};
const char* kWeatherNames[] = {"Sunny", "Clear", "High pressure", "Mixed", "Fog", "Heavy fog", "Heavy rain",
                               "Thunderstorm", "Lightning", "Tropical storm", "Hurricane"};

std::vector<vm::Loadout> g_loadouts;  // Weapons > Loadouts: [loadouts] in ViceMenu.ini, in the order saved
std::vector<vm::Place> g_places;  // saved positions: [teleports] in ViceMenu.ini, in the order saved

// Props spawned through ViceMenu (Spawn or a loaded set), for the prop editor; g_sel is the one being edited.
struct LiveProp { Entity e; uint64_t key; const char* name; };
std::vector<LiveProp> g_props;
int g_sel = -1;
int g_moveStep = 2, g_turnStep = 2;  // index into kMoveSteps, kTurnSteps
const float kMoveSteps[] = {0.05f, 0.25f, 1.0f, 5.0f};
const float kTurnSteps[] = {1.0f, 5.0f, 15.0f, 45.0f};  // degrees on screen and in set files
// The rotation natives take and give radians (in game 2026-12-11: 45 set read back 1.02, 45 rad wrapped).
constexpr float kRad = 3.14159265f / 180.f;
int g_perf[std::size(kPerf)];  // the option shown per performance slot (not kept; the page doesn't read the vehicle's own)

// Spawn favourites and the last spawned (model keys), and the garage: vehicles with the looks set on them here.
std::vector<uint64_t> g_favs, g_recent;
std::vector<std::string> g_favItems;  // favourite options, by their English names (the ids hotkeys use)
bool g_dirtyPages;  // search, favourites, recent, garage: built again at the next input pass
constexpr size_t kMaxFavs = 100, kMaxRecent = 20, kMaxGarage = 200, kMaxFavItems = 50, kMaxLooks = 200;
constexpr int kLookSlots = static_cast<int>(std::size(kLooks));
struct GarageCar {
    uint64_t key;
    int look[kLookSlots];          // option per slot, -1 = not set here
    std::vector<uint32_t> parts;   // every part it had (getVehicleParts), put back with addVehiclePart
};
std::vector<GarageCar> g_garage;
std::vector<uint64_t> g_savedLooks;  // Change model's saved looks: ped model keys, newest first
Vehicle g_lookVeh;            // the vehicle the looks below were set on
int g_lookSet[kLookSlots];    // option set through Looks on g_lookVeh, -1 = none
int g_perfSet[std::size(kPerf)];  // the same for performance parts (Lua mods read both: vh.vehicle_parts)

bool g_checkUpdates;     // off unless the user says yes: then one request to GitHub per launch (README: "Update check")
int g_updateAnswer = -1;  // -1 not asked yet (the menu asks once), 0 no, 1 yes
void syncUpdateAnswer();  // B34: the answer is ViceHook's (updatesState); below
void setUpdateAnswer(bool yes);
void buildUpdates();

// Keys: two keyboard keys per menu key, and hotkeys, from [keys] and [hotkeys] (settings.h); the pad's are fixed.
using namespace vm;
using Key = int;
Bindings g_bind;

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------
void heal() {
    Ped p = me();
    ENTITY::SET_ENTITY_HEALTH(p, ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE), Entity{}, FALSE, FALSE);
    for (int i = 0; i < 6; i++) {  // the six per-ped vitals {current, max}
        float max = PED::VI_GET_PED_VITAL_MAX(p, i);
        if (max > 0) PED::VI_SET_PED_VITAL(p, max, i);
    }
}

void clearWanted() {
    PLAYER::CLEAR_PLAYER_WANTED_LEVEL(me());
}

void setWanted(int level) {
    clearWanted();
    if (level > 0) PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL(me(), level);
}

// A push up (and forward): no velocity getter exists, so the direction comes from the heading.
void launch(Entity e, float forward, float up) {
    Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(e);
    ENTITY::SET_ENTITY_VELOCITY(e, vec(f.x * forward, f.y * forward, up));
}

void enterNearestVehicle() {
    Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    Vehicle v = nearestVehicle(p, 50.f, vehicleSeatOpen);
    if (!v.valid()) return notify("No vehicle within 50 m");
    PED::SET_PED_INTO_VEHICLE(me(), v, -1);
}

Ped otherCharacter() { return PLAYER::VI_GET_SECONDARY_PLAYER_PED(); }

void bringOtherCharacter() {
    Ped o = otherCharacter();
    if (!o.valid()) return notify("The other character is not available");
    teleport(o, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 2.5f, 0)));
    notify("Brought the other character");
}

// Switch to the other lead, as the game's own lead switch does (CHANGE_PLAYER_PED, switchTo below).
bool switchTo(Ped p);
Ped g_ownPedFwd();
bool switchCharacter() {
    Ped o = otherCharacter();
    if (!o.valid() || !ENTITY::DOES_ENTITY_EXIST(o)) return notify("The other character is not available"), false;
    if (myVehicle().valid()) return notify("Get out of the vehicle first"), false;
    if (g_ownPedFwd().valid()) return notify("Go back to your own character first"), false;
    Vector3 at = ENTITY::GET_ENTITY_COORDS(o, FALSE);
    if (at.z < -100.f || at.z > 3000.f) teleport(o, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 2.5f, 0)));
    if (!switchTo(o)) return notify("The game would not switch you"), false;
    notify("You are the other character now");
    return true;
}

void goToOtherCharacter() {
    Ped o = otherCharacter();
    if (!o.valid()) return notify("The other character is not available");
    Vector3 p = ENTITY::GET_ENTITY_COORDS(o, FALSE);
    if (p.z < -100.f || p.z > 3000.f) return notify("The other character is parked off the map");
    teleport(mover(), ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(o, vec(0, -2.5f, 0)));
}

void vehicleDoors(bool open) {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify("Not in a vehicle");
    if (!open) return VEHICLE::SET_VEHICLE_DOORS_SHUT(v, FALSE);
    for (int d = 0; d < 6; d++) VEHICLE::SET_VEHICLE_DOOR_OPEN(v, d, FALSE, FALSE);
}

void fixTyres() {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify("Not in a vehicle");
    for (int t = 0; t < 8; t++) VEHICLE::SET_VEHICLE_TYRE_FIXED(v, t);
}

void repairVehicle() {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify("Not in a vehicle");
    VEHICLE::SET_VEHICLE_FIXED(v);
    VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 1000.f);
    VEHICLE::SET_VEHICLE_DIRT_LEVEL(v, 0.f);
}

void flipVehicle() {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify("Not in a vehicle");
    Vector3 r = ENTITY::GET_ENTITY_ROTATION(v, 2);
    ENTITY::SET_ENTITY_ROTATION(v, vec(0, 0, r.z), 2, TRUE);
}

void boost(float add) {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify("Not in a vehicle");
    float speed = add == 0 ? 0 : ENTITY::GET_ENTITY_SPEED(v) + add;
    VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, speed, FALSE);
}

void step(float fwd, float up) {
    Entity e = mover();
    Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, vec(0, fwd, up));
    teleport(e, p);
}

// Teleport to the map waypoint: wait above it, then lower onto the ground once its collision has streamed in.
// The game streams collision around the player: held at 800 m it never loaded (VIctory, 2026-12-10), held at 150 m
// it loaded in about 3 s. Under larp the ground native faults while it isn't loaded (issue #9), so it is only asked
// once HAS_COLLISION_LOADED_AROUND_ENTITY says so (in game it answered false, then true, exactly as the ground native).
struct {
    int phase;  // 0 idle, 3 not begun: waits for the game's scene, 1 waiting for ground, 2 placed, held until the ground there is steady
    bool landed;  // the last one found the ground
    const char* label;  // a landmark's name, or nullptr for the waypoint
    Vector3 dest;
    ULONGLONG until;
    ULONGLONG loadedAt;  // when collision first read as loaded around the player, 0 while it doesn't
    int faults;          // ground probes of this teleport that faulted
    Vector3 from;        // where the player was before it
    Vector3 at;          // phase 2: where the player was put, and since when
    ULONGLONG since;
    bool back;                 // phase 2: put back at FROM, as the ground never loaded
    std::vector<Entity> held;  // phase 2: all it froze (the car too, when the player gets out of it meanwhile)
    float ground;              // phase 2: the ground's height under the player, NaN before it is read
    bool again;                // phase 2: the watch holds them once more, maybe under a bridge or a roof by now
    float street;              // the ground's height at the first let-go, NaN when it wasn't read: no bridge or roof
    ULONGLONG steadyAt;        // phase 2: since when it is loaded with the ground at that height, 0 while it isn't
    ULONGLONG look;            // phase 2: the next log line; after it, the next look at the landing
    std::vector<Entity> watched;  // after phase 2: what it let go
    DWORD wait;                // phase 1: how long it looks for the ground
    ULONGLONG sceneMax;        // phase 3: from then on it goes during a scene of the game too
    ULONGLONG say;             // phase 3: the next notice, so the wait never looks stuck
    int aside;                 // is the spot inside a thing: 0 not asked yet, from 1 the next spot beside it to try, -1 it wasn't
                               // at the let-go (the watch asks on), -2 done
    Entity thing;              // what the spot is inside
    std::string tried;         // why each spot beside it was no good: g ground, w water, r room, b something between
    ULONGLONG thingLook;       // the watch's next look for a thing
} g_tp;

// How long the ground must stay loaded and at one height before the player is let go, and how long the landing is
// watched after that. "Loaded" alone isn't enough: in a game run it was yes right after the hop, no 2.6 s later, then
// yes again while the car sank (2026-12-22).
constexpr ULONGLONG kSteadyMs = 2000, kWatchMs = 10000;

// The game plays a scene of its own after a save loads, 8 to 25 s long, and near its end it puts the player on the
// save's spot: a trip that landed before that was undone (2026-12-22). So a trip asked for during a scene, or up to
// kAfterSceneMs after it, waits where the player is, kSceneMaxMs at most. The scene came 1.7 to 3.4 s after the start,
// so for the first kSceneComesMs a trip waits for it to come too.
constexpr ULONGLONG kSceneComesMs = 5000, kAfterSceneMs = 3000, kSceneMaxMs = 35000;
bool sceneHolds() {
    static ULONGLONG first = 0, seen = 0;  // the first time with a player, the last time in a scene; 0 for never
    const ULONGLONG now = GetTickCount64();
    if (!first && me().valid()) first = now;
    if (AUDIO::_0x5729033625EDA6F2()) seen = now;
    return seen ? now - seen < kAfterSceneMs : now - first < kSceneComesMs;
}

float holdZ(Vector3 d) { return std::max(150.f, d.z + 50.f); }  // above most ground; inside a hill is fine, held

// Where the player was before each teleport of the menu's own (Teleport > Places > Back to where I was), newest last.
std::vector<Vector3> g_undo;
void rememberSpot() {
    g_undo.push_back(ENTITY::GET_ENTITY_COORDS(mover(), FALSE));
    if (g_undo.size() > 20) g_undo.erase(g_undo.begin());
}

// Lets go of all that phase 2 froze, but not the own character, parked frozen while the player is another model
void letGo() {
    for (Entity h : g_tp.held)
        if (!(h == g_ownPedFwd()) && ENTITY::DOES_ENTITY_EXIST(h)) ENTITY::FREEZE_ENTITY_POSITION(h, FALSE);
    g_tp.held.clear();
}

// The ground under AT, for a teleport: no answer after two faults (see groundZ).
bool probeGround(Vector3 at, float* z) {
    bool faulted = false;
    if (g_tp.faults >= 2 || groundZ(at, z, &faulted)) return g_tp.faults < 2;
    if (faulted) {
        char l[128];
        snprintf(l, sizeof(l), "ViceMenu: the ground probe faulted at %.0f %.0f (%d for this teleport)", at.x, at.y, ++g_tp.faults);
        logLine(l);
    }
    return false;
}

// Phase 2 and the watch after it: something else has moved the player since (Back to where I was, a respawn)
bool movedSince(Vector3 at) {
    const float dx = at.x - g_tp.at.x, dy = at.y - g_tp.at.y;
    return dx * dx + dy * dy >= 625.f;
}

// Up above the spot, or put at its height with no ground found: g_tp.from is where the player belongs then.
bool upInAir() {
    return g_tp.phase == 1 ||
           (g_tp.phase == 2 && !g_tp.landed && !g_tp.back && !movedSince(ENTITY::GET_ENTITY_COORDS(mover(), FALSE)));
}

// Another move of the menu's own ends a trip that hasn't landed: it would take the player away again.
void endTrip() {
    if (g_tp.phase != 2) g_tp.phase = 0;
}

// Phase 1 from here: up above the spot. FRESH: not on top of another trip.
void hop(bool fresh) {
    if (fresh) rememberSpot(), g_tp.from = g_undo.back();
    g_tp.phase = 1;
    g_tp.until = GetTickCount64() + g_tp.wait;
    // One probe where the player stands, on loaded ground: a probe that returns ends any run of faults ViceHook counts
    float here;
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    if (ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(mover())) groundZ(at, &here);
    teleport(mover(), vec(g_tp.dest.x, g_tp.dest.y, holdZ(g_tp.dest)));
}

void teleportToward(Vector3 dest, const char* label = nullptr, DWORD waitMs = 8000) {
    // One on top of another that still waits for its ground goes back to where the first began, not to a spot with no
    // ground yet. It goes at once, during a scene too: the player can't stay up there.
    const bool fresh = !g_tp.phase || g_tp.phase == 3 || (g_tp.phase == 2 && movedSince(ENTITY::GET_ENTITY_COORDS(mover(), FALSE)));
    letGo();
    g_watchUntil = 0;
    g_tp.back = false;
    g_tp.label = label;
    g_tp.dest = dest;
    g_tp.landed = false;
    g_tp.wait = waitMs;
    g_tp.sceneMax = GetTickCount64() + kSceneMaxMs;
    g_tp.look = g_tp.say = 0;
    g_tp.loadedAt = 0;
    g_tp.faults = g_tp.aside = 0;
    g_tp.thingLook = 0;
    if (!sceneHolds() || !fresh) return hop(fresh);
    g_tp.phase = 3;
}

void startWaypointTeleport() {
    if (!HUD::IS_WAYPOINT_ACTIVE()) return notify("No waypoint set");
    teleportToward(MAP::_GET_WAYPOINT_COORDS());
}

void holdStill(Entity e) {
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    if (std::find(g_tp.held.begin(), g_tp.held.end(), e) == g_tp.held.end()) g_tp.held.push_back(e);
}

// Phase 2 from here: E stays where it is now until the ground there is steady, MS at most.
void holdForGround(Entity e, ULONGLONG ms, bool again = false) {
    holdStill(e);
    g_tp.again = again;
    g_tp.phase = 2;
    g_tp.at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    g_tp.since = GetTickCount64();
    g_tp.until = g_tp.since + ms;
    g_tp.loadedAt = g_tp.steadyAt = g_tp.look = g_watchUntil = 0;
    g_tp.ground = std::numeric_limits<float>::quiet_NaN();
}

// What is left of the hold's time, for a hold that goes on somewhere else
ULONGLONG holdLeft() {
    const ULONGLONG now = GetTickCount64();
    return g_tp.until > now ? g_tp.until - now : 0;
}

// The ground never got steady: back where the player was, held there too, 10 s at most.
void putBack(Entity e) {
    g_tp.back = true;
    g_tp.landed = false;
    ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    teleport(e, g_tp.from);
    holdForGround(e, 10000);
    notify("The ground did not load: back where you were");
}

uint64_t modelKey(Entity e);

// The model of the thing the spot AT is inside, 0 for none: level rays from two opposite sides that stop at the same
// thing have the spot between them. They start outside, as it isn't known that a ray sees a thing it starts in. The map
// (a wall, a building) and peds don't count. GROUND: the ground's height there. 0 too with a ViceHook older than 0.32.0.
// THING gets the thing itself.
uint64_t thingAround(Vector3 at, float ground, Entity ignore, Entity* thing = nullptr) {
    static auto ray = hookProc<decltype(::raycast)>("raycast");
    if (!ray) return 0;
    for (float reach : {1.f, 2.f, 4.f})
        for (float up : {0.4f, 1.2f})
            for (int a = 0; a < 4; a++) {
                const float x = std::cos(a * 0.7853982f) * reach, y = std::sin(a * 0.7853982f) * reach;
                const Vector3 to = vec(at.x, at.y, ground + up), one = vec(at.x + x, at.y + y, to.z), other = vec(at.x - x, at.y - y, to.z);
                VhRayHit hit{}, back{};
                if (ray(&one, &to, VH_RAY_ALL, ignore, VH_RAY_THROUGH_GLASS, &hit) != 1 || !hit.entity.valid()) continue;
                if (ray(&other, &to, VH_RAY_ALL, ignore, VH_RAY_THROUGH_GLASS, &back) != 1 || !(back.entity == hit.entity)) continue;
                if (ENTITY::IS_ENTITY_A_PED(hit.entity)) continue;
                if (thing) *thing = hit.entity;
                return modelKey(hit.entity);
            }
    return 0;
}

// Room for a person at AT: not inside a thing, and nothing within 0.6 m, the map too
bool roomAt(Vector3 at, float ground, Entity ignore) {
    static auto ray = hookProc<decltype(::raycast)>("raycast");
    for (float up : {0.4f, 1.2f})
        for (int a = 0; a < 8; a++) {
            const Vector3 from = vec(at.x, at.y, ground + up);
            const Vector3 to = vec(at.x + std::cos(a * 0.7853982f) * 0.6f, at.y + std::sin(a * 0.7853982f) * 0.6f, from.z);
            VhRayHit hit{};
            if (!ray || ray(&from, &to, VH_RAY_ALL, ignore, VH_RAY_THROUGH_GLASS, &hit) != 0) return false;
        }
    return !thingAround(at, ground, ignore);
}

// No wall, window, fence or other thing between A and B, 1.2 m over the ground at each: only THING may be in the way. Asked from both
// ends: the one inside THING may not see it, and the other one would stop at it and miss a wall on its far side.
bool openBetween(Vector3 a, Vector3 b, Entity thing, Entity ignore) {
    static auto ray = hookProc<decltype(::raycast)>("raycast");
    for (int way = 0; way < 2; way++) {
        VhRayHit hit{};
        const int got = ray ? ray(way ? &b : &a, way ? &a : &b, VH_RAY_ALL, ignore, VH_RAY_GLASS_STOPS, &hit) : -2;
        if (got != 0 && !(got == 1 && hit.entity.valid() && hit.entity == thing)) return false;
    }
    return true;
}

// Phase 2, just before the player on foot is let go at AT. A spot can be inside a solid thing: 958 660 is in the middle
// of a hedge, and the player ended inside it, now and then on its top 4 m over the ground. So the nearest spot with room
// is taken instead, one tried a frame. TRUE while it looks or has moved the player, who is held there anew.
bool stepAside(Entity e, Vector3 at) {
    constexpr float kRings[] = {1.f, 1.5f, 2.f, 3.f, 4.5f, 6.f};
    char l[260];
    if (g_tp.aside < 0) return false;
    if (!g_tp.aside) {
        const uint64_t thing = thingAround(at, g_tp.ground, e, &g_tp.thing);
        g_tp.aside = thing ? 1 : -1;
        if (!thing) return false;
        g_tp.tried.clear();
        snprintf(l, sizeof(l), "ViceMenu: teleport: %.1f %.1f is inside a thing (model %016llx), looking for room beside it", at.x, at.y,
                 static_cast<unsigned long long>(thing));
        logLine(l);
        return true;
    }
    const int i = g_tp.aside++ - 1;
    if (i >= static_cast<int>(std::size(kRings)) * 8) {
        g_tp.aside = -2;
        snprintf(l, sizeof(l), "ViceMenu: teleport: no room within 6 m, so it stays there (%s)", g_tp.tried.c_str());
        logLine(l);
        return false;
    }
    const float turn = i % 8 * 0.7853982f;
    const Vector3 p = vec(at.x + std::cos(turn) * kRings[i / 8], at.y + std::sin(turn) * kRings[i / 8], at.z);
    float z = 0, w = 0;
    // Another floor, a roof or a drop is no spot beside it, and neither is water
    char no = 0;
    if (!probeGround(p, &z) || std::fabs(z - g_tp.ground) > 1.5f) no = 'g';
    else if (water::calmWater(vec(p.x, p.y, 500.f), &w) && w > z + 0.5f) no = 'w';
    else if (!roomAt(p, z, e)) no = 'r';
    else if (!openBetween(vec(at.x, at.y, g_tp.ground + 1.2f), vec(p.x, p.y, z + 1.2f), g_tp.thing, e)) no = 'b';
    if (no) {
        g_tp.tried += no;
        return true;
    }
    snprintf(l, sizeof(l), "ViceMenu: teleport: moved %.1f m beside it, to %.1f %.1f, ground %.2f (%s)", kRings[i / 8], p.x, p.y, z, g_tp.tried.c_str());
    logLine(l);
    g_tp.aside = -2;
    g_tp.dest.x = p.x, g_tp.dest.y = p.y;
    teleport(e, vec(p.x, p.y, z + 1.0f));
    holdForGround(e, std::max<ULONGLONG>(holdLeft(), 5000));
    return true;
}

// For a while after the player was let go: the ground there can still unload. Then the player, and the car they came
// in, are held again, and put back on the landing spot if they sank.
void watchLanding() {
    const ULONGLONG now = GetTickCount64();
    if (now < g_tp.look) return;
    g_tp.look = now + 100;
    const Entity e = mover();
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE), spot = g_tp.at;
    if (now > g_watchUntil || movedSince(at)) {
        g_watchUntil = 0;
        return;
    }
    if (std::find(g_tp.watched.begin(), g_tp.watched.end(), e) == g_tp.watched.end()) g_tp.watched.push_back(e);
    const bool loaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) != FALSE;
    float z = std::numeric_limits<float>::quiet_NaN();
    const int faults = g_tp.faults;
    const bool got = loaded && probeGround(spot, &z);
    // A probe that faulted says nothing about the ground: then loaded has to do
    const bool same = loaded && (got ? std::fabs(z - g_tp.ground) < 0.5f : faults >= 2 || g_tp.faults > faults);
    // Gone, the own character parked while the player is another model, or the player in the car: not on its own
    auto skip = [&](Entity h) {
        return !ENTITY::DOES_ENTITY_EXIST(h) || h == g_ownPedFwd() || (h == me() && !(h == e));
    };
    // Under the landing spot and under the ground there. The spot is 1 m above the ground and a car comes to rest at
    // about ground height, so 1.5 m. Down a step or a slope is no fall, and neither is walking under a roof. With no
    // answer about the ground it takes 2.5 m.
    auto close = [&](const Vector3& p) {
        const float dx = p.x - spot.x, dy = p.y - spot.y;
        return dx * dx + dy * dy < 9.f;
    };
    auto sunk = [&](Entity h) {
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(h, FALSE);
        if (!close(p) || p.z >= spot.z - 1.5f) return false;
        float under = 0;
        if (!loaded || !probeGround(p, &under)) return p.z < spot.z - 2.5f;
        return p.z < under - 0.5f && under < spot.z + 1.f;
    };
    std::vector<Entity> sank;
    for (Entity h : g_tp.watched)
        if (!skip(h) && sunk(h)) sank.push_back(h);
    char l[200];
    // A thing can get solid after the let-go, with the player still at the spot or up on top of it. Not a car: it can drive there.
    if (sank.empty() && same && g_tp.aside == -1 && e == me() && now >= g_tp.thingLook) {
        g_tp.thingLook = now + 500;
        const float dx = at.x - spot.x, dy = at.y - spot.y;
        Entity thing{};
        const uint64_t model = dx * dx + dy * dy < 2.25f ? thingAround(spot, g_tp.ground, e, &thing) : 0;
        if (model && !ENTITY::IS_ENTITY_A_VEHICLE(thing)) {
            snprintf(l, sizeof(l), "ViceMenu: teleport: the spot is inside a thing (model %016llx) %llu ms after the let-go, z %.1f, looking for room beside it",
                     static_cast<unsigned long long>(model), now - (g_watchUntil - kWatchMs), at.z);
            logLine(l);
            g_tp.aside = 1;
            g_tp.thing = thing;
            g_tp.tried.clear();
            teleport(e, spot);
            return holdForGround(e, std::max<ULONGLONG>(holdLeft(), 5000));
        }
    }
    // With the hold's time used up, only a real fall counts
    if (sank.empty() && (same || now > g_tp.until)) return;
    snprintf(l, sizeof(l), "ViceMenu: teleport: the landing gave way %llu ms after it: loaded %d, ground %.1f (was %.1f), z %.1f (was %.1f), sank %d",
             now - (g_watchUntil - kWatchMs), loaded, z, g_tp.ground, at.z, spot.z, static_cast<int>(sank.size()));
    logLine(l);
    if (now > g_tp.until) return putBack(e);
    // Only what sank goes back up, and the player on foot who stands where the car goes: on top of it, not into it.
    if (!sank.empty() && e == me() && close(at) && std::find(sank.begin(), sank.end(), e) == sank.end()) sank.push_back(e);
    for (Entity h : sank) teleport(h, vec(spot.x, spot.y, spot.z + (h == me() && g_tp.watched.size() > 1 ? 2.f : 0.f)));
    for (Entity h : g_tp.watched)
        if (!skip(h)) holdStill(h);
    holdForGround(e, holdLeft(), true);
    if (close(at)) g_tp.at = spot;  // the next watch goes by the landing too, not by a spot 1 m down or 2 m up
}

void tickWaypointTeleport() {
    const bool holds = sceneHolds();  // with no trip on too: one can start just after a scene
    if (!g_tp.phase) {
        if (g_watchUntil) watchLanding();
        return;
    }
    Entity e = mover();
    Vector3 d = g_tp.dest;
    if (g_tp.phase == 3) {
        const ULONGLONG now = GetTickCount64();
        const bool go = !holds || now >= g_tp.sceneMax;
        if (go || now >= g_tp.look) {
            g_tp.look = now + 500;
            const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
            char l[160];
            snprintf(l, sizeof(l), "ViceMenu: teleport: %s the game's scene, scene %d, gameplay camera %d, at %.1f %.1f %.1f",
                     go ? "goes after" : "waits for", AUDIO::_0x5729033625EDA6F2() != FALSE, CAM::IS_GAMEPLAY_CAM_RENDERING() != FALSE,
                     at.x, at.y, at.z);
            logLine(l);
        }
        if (go) return hop(true);
        // Only with the game in view: out of it notices don't time out, and they'd all show at once later.
        if (now >= g_tp.say && (lacks("gameInView") || gameInView())) {
            g_tp.say = now + 5000;  // a notice stays 4.5 s
            notify("The teleport waits for the game to finish loading");
        }
        return;
    }
    if (g_tp.phase == 2) {
        // Collision that loaded around the held spot 150 m up can stop short of the ground: in an M29 run the player was
        // put on ground at z 4 and fell through to -134. Held still until it reads as loaded here and the ground stays at
        // one height, both for kSteadyMs without a break.
        // Time running out is no reason to let go: a test car went through a street that took over 5 s (2026-12-22).
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        STREAMING::REQUEST_COLLISION_AT_COORD(at);
        holdStill(e);
        const ULONGLONG now = GetTickCount64();
        g_tp.loadedAt = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) ? (g_tp.loadedAt ? g_tp.loadedAt : now) : 0;
        // The ground is asked after half a second of loaded, as in phase 1. Loaded alone has to do back where the player
        // was, or where something else has put them (it can be indoors or on water), and after two faults.
        float z = std::numeric_limits<float>::quiet_NaN();
        const bool ask = g_tp.loadedAt && now - g_tp.loadedAt >= 500;
        const bool blind = g_tp.back || g_tp.faults >= 2 || movedSince(at);
        const bool got = ask && !blind && probeGround(at, &z);
        if (blind ? ask : got && std::fabs(z - g_tp.ground) < 0.2f) {
            if (!g_tp.steadyAt) g_tp.steadyAt = now;
        } else {
            g_tp.ground = got ? z : std::numeric_limits<float>::quiet_NaN();
            g_tp.steadyAt = 0;
        }
        const bool steady = g_tp.steadyAt && now - g_tp.steadyAt >= kSteadyMs;
        char l[160];
        if (now >= g_tp.look) {
            g_tp.look = now + 500;
            snprintf(l, sizeof(l), "ViceMenu: teleport: held %llu ms, scene %d, loaded %d, at the spot %d, ground %.2f, z %.2f", now - g_tp.since,
                     AUDIO::_0x5729033625EDA6F2() != FALSE, g_tp.loadedAt != 0, ENTITY::HAS_COLLISION_LOADED_AROUND_POSITION(g_tp.at) != FALSE, z, at.z);
            logLine(l);
        }
        // Loaded just now, at the end of the time or after a pause: it gets its second too
        if (!steady && (now <= g_tp.until || g_tp.steadyAt || (g_tp.loadedAt && now - g_tp.loadedAt < 1000))) return;
        // Under the ground (a ped's own height is about 1 m above its feet). Held once more by the watch, only the street
        // of the landing counts, not a bridge or a roof over the player.
        const bool under = steady && !blind && at.z < g_tp.ground + (e == me() ? 0.5f : -0.5f) &&
                           (!g_tp.again || std::fabs(g_tp.ground - g_tp.street) < 1.f);
        const bool lift = under || (steady && !blind && !g_tp.landed && at.z > g_tp.ground + 3.f);
        const bool goBack = (!steady && !g_tp.back && !movedSince(at)) || (under && now > g_tp.until);
        if (steady && !blind && !lift && !goBack && g_tp.landed && !g_tp.again && e == me() && stepAside(e, at)) return;
        snprintf(l, sizeof(l), "ViceMenu: teleport: %s after %llu ms, steady %d, ground %.1f, z %.1f",
                 goBack ? "put back" : lift ? "put on the ground" : "let go", now - g_tp.since, steady, g_tp.ground, at.z);
        logLine(l);
        if (goBack) return putBack(e);
        if (lift) {
            // Left up high as no ground was found, and now there is some, or the ground came up over the player as it
            // loaded: onto it (onto the water over it, if there is any), held there too
            float w = 0;
            const bool wet = water::calmWater(vec(at.x, at.y, 500.f), &w) && w > g_tp.ground + 0.5f;
            teleport(e, vec(at.x, at.y, (wet ? w : g_tp.ground) + 1.0f));
            g_tp.landed = true;
            return holdForGround(e, holdLeft(), g_tp.again);
        }
        if (!g_tp.again) g_tp.street = g_tp.ground;
        // The watch asks at the landing spot, so what it goes by comes from there too: the player can have walked up a step
        float spotGround;
        if (!blind && probeGround(g_tp.at, &spotGround)) g_tp.ground = spotGround;
        g_tp.watched = g_tp.held;
        letGo();
        g_tp.phase = 0;
        g_watchUntil = steady && !g_tp.back && !movedSince(at) ? now + kWatchMs : 0;
        return;
    }
    STREAMING::REQUEST_COLLISION_AT_COORD(vec(d.x, d.y, holdZ(d)));
    float z = 0;
    // Collision must read as loaded for half a second before the ground is asked: right after a hop it can still
    // speak for the old spot. After two faults this teleport stops asking.
    const bool loaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) != FALSE;
    const ULONGLONG now = GetTickCount64();
    g_tp.loadedAt = loaded ? (g_tp.loadedAt ? g_tp.loadedAt : now) : 0;
    if (loaded && now - g_tp.loadedAt >= 500 && probeGround(d, &z)) {
        // Ground under water (a region's point off a key's shore, Corsair Key, area 10, in M29 runs): the nearest dry
        // ground within 150 m instead, if there is any. A probe that faults ends the search (ViceHook stops the native
        // after three in a row).
        float w = 0;
        if (water::calmWater(vec(d.x, d.y, 500.f), &w) && w > z + 0.5f) {
            bool dry = false, fault = false;
            for (float r : {5.f, 10.f, 20.f, 30.f, 50.f, 75.f, 100.f, 150.f}) {
                const int steps = r > 30.f ? 16 : 8;
                for (int a = 0; a < steps && !dry && !fault; a++) {
                    const float t = a * 6.283185f / steps;
                    const Vector3 p = vec(d.x + r * std::cos(t), d.y + r * std::sin(t), 0.f);
                    float gz = 0;
                    if (groundZ(p, &gz, &fault) && gz > w + 0.2f) d.x = p.x, d.y = p.y, z = gz, dry = true;
                }
            }
            if (fault) g_tp.faults++;
        }
        teleport(e, vec(d.x, d.y, z + 1.0f));
        holdForGround(e, 30000);
        g_tp.landed = true;
        if (g_tp.label) notifyf("At %s", g_tp.label);
        else notify("Teleported to the waypoint");
    } else if (GetTickCount64() > g_tp.until) {
        // No ground found: the waypoint's own height, if it has one, else stay up high. Both held like ground above;
        // water needs no hold.
        g_tp.phase = 0;
        if (d.z > 1.f) {
            teleport(e, vec(d.x, d.y, d.z + 1.0f));
            holdForGround(e, 30000);
            if (g_tp.label) notifyf("At %s (its ground did not load: placed at its height)", g_tp.label);
            else notify("Ground did not load: placed at the waypoint height");
        } else if (float w; water::calmWater(vec(d.x, d.y, holdZ(d)), &w)) {
            teleport(e, vec(d.x, d.y, w + 1.0f));
            if (g_tp.label) notifyf("At %s (no ground found: on the water)", g_tp.label);
            else notify("No ground found: on the water");
        } else {
            holdForGround(e, 30000);
            notify("Ground did not load: left above the waypoint");
        }
    } else {
        teleport(e, vec(d.x, d.y, holdZ(d)));  // hold position while the area loads
    }
}

// Spawning: 5 m in front of the player; vehicles face the player's way, peds face the player.
enum SpawnKind { SPAWN_VEHICLE, SPAWN_OBJECT, SPAWN_PED };
Entity spawnModel(int kind, const SpawnModel& m) {
    Ped p = me();
    Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p, vec(0, 5, 0));
    float h = ENTITY::GET_ENTITY_HEADING(p);
    Entity e{};
    BOOL ok = kind == SPAWN_VEHICLE ? spawnVehicle(m.key, at, h, &e)
              : kind == SPAWN_PED   ? spawnPed(m.key, at, h + 180.f * kRad, &e)
                                    : spawnObject(m.key, at, &e);
    if (!ok) {
        notifyf("The game refused %s (ViceHook.log says why)", m.label());
        return Entity{};
    }
    if (kind == SPAWN_VEHICLE && S.enterSpawned) PED::SET_PED_INTO_VEHICLE(p, e, -1);
    notifyf("Spawned %s", m.label());
    if (kind == SPAWN_OBJECT) g_props.push_back({e, m.key, m.name});
    g_recent.erase(std::remove(g_recent.begin(), g_recent.end(), m.key), g_recent.end());
    g_recent.insert(g_recent.begin(), m.key);
    if (g_recent.size() > kMaxRecent) g_recent.resize(kMaxRecent);
    g_dirtyPages = true;
    return e;
}

// Every spawn list and the add-on models, with the kind each spawns as.
template <typename F> void forEachModel(F f) {
    auto shelf = [&](const SpawnShelf& s, int kind) {
        for (int g = 0; g < s.count; g++)
            for (int i = 0; i < s.groups[g].count; i++) f(s.groups[g].models[i], kind);
    };
    shelf(kVehicles, SPAWN_VEHICLE);
    shelf(kPeds, SPAWN_PED);
    for (auto& s : kProps) shelf(s, SPAWN_OBJECT);
    for (const SpawnModel* m : addonModels(lh::VEHICLE)) f(*m, SPAWN_VEHICLE);
    for (const SpawnModel* m : addonModels(lh::PED)) f(*m, SPAWN_PED);
}

const SpawnModel* findByKey(uint64_t key, int* kind) {
    const SpawnModel* found = nullptr;
    forEachModel([&](const SpawnModel& m, int k) {
        if (!found && m.key == key) found = &m, *kind = k;
    });
    return found;
}

// What the game says a key is: a ped, a vehicle, or else an object. natives.h types the key as a 32-bit Hash, which cuts it.
int gameKind(uint64_t key) {
    if (vh::invoke<BOOL>(0x292E82253C0F6216ull, key)) return SPAWN_PED;      // IS_MODEL_A_PED
    if (vh::invoke<BOOL>(0xD21824F5CAB09D98ull, key)) return SPAWN_VEHICLE;  // IS_MODEL_A_VEHICLE
    return SPAWN_OBJECT;
}

bool isFav(uint64_t key) { return std::find(g_favs.begin(), g_favs.end(), key) != g_favs.end(); }

const SpawnModel* findModel(const char* name) {
    auto in = [name](const SpawnShelf& s) -> const SpawnModel* {
        for (int g = 0; g < s.count; g++)
            for (int i = 0; i < s.groups[g].count; i++)
                if (!strcmp(s.groups[g].models[i].name, name)) return &s.groups[g].models[i];
        return nullptr;
    };
    if (auto m = in(kVehicles)) return m;
    if (auto m = in(kPeds)) return m;
    for (auto& s : kProps)
        if (auto m = in(s)) return m;
    for (lh::ModelKind kind : {lh::VEHICLE, lh::PED})
        for (const SpawnModel* m : addonModels(kind))
            if (!strcmp(m->name, name)) return m;
    return nullptr;
}

// Vehicle looks are recipes, one per part slot (ids: the save editor's vehparts.json). Adding one replaces the
// slot's current one: seen in game 2026-12-10 (VIctory), the paint changed with each add and nothing was removed.
// The Looks page shows what was set here; the vehicle's own parts can be read (getVehicleParts), but it doesn't yet.
void addLook(Vehicle v, int slot, int option) {
    _UNNAMED::_0xF8D9720AB9633C40(v, static_cast<int>(kLooks[slot].ids[option]));
}

bool sameEntity(Entity a, Entity b) { return a.a == b.a && a.b == b.b; }

// The parts kept are for one vehicle: another one starts with none.
void noteVehicle(Vehicle v) {
    if (sameEntity(v, g_lookVeh)) return;
    g_lookVeh = v;
    std::fill(std::begin(g_lookSet), std::end(g_lookSet), -1);
    std::fill(std::begin(g_perfSet), std::end(g_perfSet), -1);
}

// ViceMenu's garage keeps the looks set here, on the vehicle they were set on (Garage, the Lua mod, keeps every part).
bool applyLook(int slot, int option) {
    Vehicle v = myVehicle();
    if (!v.valid()) { notify("Get in a vehicle first"); return false; }
    noteVehicle(v);
    addLook(v, slot, option);
    g_lookSet[slot] = option;
    return true;
}

// Gives each weapon of kWeapons groups [from, to) in turn (each waits a frame or more for the game's task). The game's
// LOADOUT_CHEAT_* sets that 0.6.0 offered are in no game file, so the sets are these groups now. everyOnly skips the
// groups "Give every weapon" leaves out (tools, sports items, Other: #18); they are still given alone or as a group.
int giveGroups(size_t from, size_t to, bool everyOnly = false) {
    int gave = 0, all = 0;
    for (size_t g = from; g < to; g++)
        if (!everyOnly || kWeapons[g].every)
            for (int i = 0; i < kWeapons[g].count; i++, all++) gave += giveWeapon(me(), kWeapons[g].weapons[i].key) != FALSE;
    notifyf("Gave %d of %d weapons", gave, all);
    return gave;
}

// The 64-bit model key (the natives header's GET_ENTITY_MODEL is typed 32-bit).
uint64_t modelKey(Entity e) { return vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e); }

// Change model. SET_PLAYER_MODEL does nothing in 1.0.2.1 (it queues a request no code reads; docs/research/
// player-model.md), so the player moves into a new ped of the model, as the game's own lead switch does:
// _0x0AB768C90340657C is CHANGE_PLAYER_PED, and the game passes (GET_PLAYER_INDEX(), ped, FALSE, TRUE, FALSE).
void park(Ped p, bool on);
void deletePed(Ped p);
Ped g_ownPed;    // the player's own character, parked while they are another model; none while they are themselves
Ped g_modelPed;  // the ped made for the model they are now: the only one Change model ever deletes
Ped g_ownPedFwd() { return g_ownPed; }

// Kept in the process environment too, which outlives a plugin reload (Insert): the new ViceMenu reads it back, so
// Back to my own character still works after one.
void rememberPeds() {
    wchar_t v[80] = L"";
    if (g_ownPed.valid())
        swprintf(v, 80, L"%llx %llx %llx %llx", (unsigned long long)g_ownPed.a, (unsigned long long)g_ownPed.b,
                 (unsigned long long)g_modelPed.a, (unsigned long long)g_modelPed.b);
    SetEnvironmentVariableW(L"VICEMENU_CHANGED_MODEL", g_ownPed.valid() ? v : nullptr);
}

void recallPeds() {
    wchar_t v[80];
    unsigned long long n[4];
    if (GetEnvironmentVariableW(L"VICEMENU_CHANGED_MODEL", v, 80) && swscanf(v, L"%llx %llx %llx %llx", &n[0], &n[1], &n[2], &n[3]) == 4)
        g_ownPed = {n[0], n[1]}, g_modelPed = {n[2], n[3]};
}

// The yes to askModel's question counts until the game closes, so it is kept the same way.
bool g_modelRiskYes;
void rememberRiskYes() {
    g_modelRiskYes = true;
    SetEnvironmentVariableW(L"VICEMENU_MODEL_RISK", L"1");
}
void recallRiskYes() {
    wchar_t v[4];
    g_modelRiskYes = GetEnvironmentVariableW(L"VICEMENU_MODEL_RISK", v, 4) == 1 && v[0] == L'1';
}

// The game gave the player another ped since the change (a load, a respawn): nothing to undo, the own one is put back.
bool forgetIfReplaced() {
    if (!g_ownPed.valid() || sameEntity(me(), g_modelPed)) return false;
    if (ENTITY::DOES_ENTITY_EXIST(g_ownPed)) park(g_ownPed, false);
    deletePed(g_modelPed);  // ours, and the player has left it
    g_ownPed = g_modelPed = Ped{};
    rememberPeds();
    return true;
}

bool switchTo(Ped p) {
    BOOL said = _UNNAMED::_0x0AB768C90340657C(PLAYER::GET_PLAYER_INDEX(), p, FALSE, TRUE, FALSE);
    for (int i = 0; i < 10 && !sameEntity(me(), p); i++) WAIT(0);
    if (!sameEntity(me(), p)) {
        char l[96];
        snprintf(l, sizeof(l), "ViceMenu: CHANGE_PLAYER_PED returned %d and the player ped did not change", said);
        logLine(l);
        return false;
    }
    return true;
}

void deletePed(Ped p) {
    if (ENTITY::DOES_ENTITY_EXIST(p)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&p));
}

// Parked: hidden, not solid, held where it is, unhurt.
void park(Ped p, bool on) {
    ENTITY::SET_ENTITY_VISIBLE(p, !on);
    ENTITY::SET_ENTITY_COLLISION(p, !on, !on, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(p, on);
    ENTITY::SET_ENTITY_INVINCIBLE(p, on);
}

// The game's saves read the player some frames after they are queued: one queued or running now would take the model.
bool gameSaving() {
    return autosaveRunning() == 1 || MISC::_GET_STATUS_OF_SAVEGAME_OPERATION(0) == 1 ||
           MISC::_GET_STATUS_OF_SAVEGAME_OPERATION(1) == 1;
}

// Long: the hold must outlast the pause menu, where scripts may not run. guardSaves ends it as soon as it can.
constexpr DWORD kSaveHoldMs = 600000;
// ViceMenu holds the game's saves: from changeModel until guardSaves lets them go. Idle, it leaves the hold alone, so a
// plugin can hold saves itself (holdGameSaves has one holder).
bool g_holdingSaves;
// The pause menu's Save too (B92): refused, not made later, with a line that says why. Its time runs only while scripts
// run, so a minute covers the frames spawnPed waits. A ViceHook older than that leaves those saves alone.
constexpr DWORD kPauseSaveHoldMs = 60000;
void holdPause(DWORD ms) {
    static auto hold = hookProc<decltype(::holdPauseSave)>("holdPauseSave");
    if (hold) hold(ms, tr("Not saved: you are another model. Change back first"));
}

// How far the middle of the ped (or car) P is above what is under it: a ray straight down, so a floor inside a building, a
// bridge or a car's roof counts. groundZ looks down from 1000 m, and finds the roof over a player who is inside. -1 with
// nothing within REACH metres under it, or with a ViceHook older than 0.32.0.
float heightOverGround(Entity p, float reach = 3.f) {
    static auto ray = hookProc<decltype(::raycast)>("raycast");
    const Vector3 from = ENTITY::GET_ENTITY_COORDS(p, FALSE), to = vec(from.x, from.y, from.z - reach);
    VhRayHit hit{};
    return ray && ray(&from, &to, VH_RAY_ALL, p, VH_RAY_THROUGH_GLASS, &hit) == 1 ? from.z - hit.pos.z : -1.f;
}

// Where the feet of the ped P are. A ped's position is the middle of its body, but SET_ENTITY_COORDS takes the place
// under the feet: a body put at another's position hangs in the air, as high as that middle was. FALSE, and P's position
// as it is, for one that doesn't stand on the ground (it swims, falls or jumps) or has none near under it.
bool feetOf(Ped p, Vector3* at) {
    *at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    if (PED::IS_PED_SWIMMING(p) || ENTITY::IS_ENTITY_IN_WATER(p) || PED::IS_PED_FALLING(p) || PED::IS_PED_JUMPING(p)) return false;
    const float over = heightOverGround(p);
    if (over < 0) return false;
    at->z -= over;
    return true;
}

// For ViceHook.log: how high the body stands after a change, and how high the one before stood.
void logStand(float before, bool stood) {
    static const bool measures = hookProc<decltype(::raycast)>("raycast") != nullptr;
    if (!measures)
        return logLine("ViceMenu: change model: not put on the ground: this ViceHook.dll can't measure how high a body stands (ViceHook 0.32.0 and newer can)");
    char l[200];
    snprintf(l, sizeof(l), "ViceMenu: change model: the middle of the body was %.2f m over the ground, the new one is %.2f m over it%s", before,
             heightOverGround(me()), stood ? "" : " (not put on the ground: the one before didn't stand on it)");
    logLine(l);
}

// A ViceHook.dll without holdPauseSave (an old one, or another project's) can't refuse that Save, and a save made as a
// model can load as the other lead. So the first change of a game run waits for a yes there. A yes counts until the game
// closes.
bool g_modelAsked;
std::function<void()> g_modelAskThen;  // the change that waits
void askModel();  // menu/pages/model.cpp: the question
bool modelRiskTaken() {
    static const bool refuses = hookProc<decltype(::holdPauseSave)>("holdPauseSave") != nullptr;
    return refuses || g_modelRiskYes;
}
// TRUE when CHANGE can go ahead now. Else the question is up, and CHANGE runs on its yes.
bool mayChangeModel(std::function<void()> change) {
    if (modelRiskTaken()) return true;
    g_modelAsked = true;
    g_modelAskThen = std::move(change);
    askModel();
    return false;
}

bool changeModel(const SpawnModel& m) {
    if (myVehicle().valid()) return notify("Get out of the vehicle first"), false;
    if (!mayChangeModel([name = std::string(m.label()), key = m.key] { changeModel(SpawnModel{name.c_str(), key}); })) return false;
    holdGameSaves(kSaveHoldMs);  // from now on the game's saves wait (guardSaves)
    holdPause(kPauseSaveHoldMs);
    g_holdingSaves = true;
    if (gameSaving()) return notify("The game is saving: try again in a moment"), false;
    forgetIfReplaced();
    Ped cur = me();
    const float before = heightOverGround(cur);
    Vector3 at = ENTITY::GET_ENTITY_COORDS(cur, FALSE), feet;
    const bool stood = feetOf(cur, &feet);
    float h = ENTITY::GET_ENTITY_HEADING(cur);
    park(cur, true);  // out of the new ped's way
    Ped e{};
    if (!spawnPed(m.key, at, h, &e)) {
        park(cur, false);
        return notifyf("The game refused %s (ViceHook.log says why)", m.label()), false;
    }
    // again: a save a game script queued on another thread as the hold went on has shown by now (spawnPed waits frames)
    if (gameSaving()) {
        deletePed(e);
        park(cur, false);
        return notify("The game is saving: try again in a moment"), false;
    }
    if (stood) teleport(e, feet);
    if (!switchTo(e)) {
        deletePed(e);
        park(cur, false);
        return notifyf("The game would not let you be %s", m.label()), false;
    }
    if (!g_ownPed.valid()) g_ownPed = cur;
    else deletePed(cur);  // the last model's ped (forgetIfReplaced made sure it is)
    g_modelPed = e;
    rememberPeds();
    logStand(before, stood);
    notifyf("You are now %s", m.label());
    return true;
}

uint64_t g_modelAgain;                 // #72: the model a save took the player out of (modelAfterSave)
Ped g_againOwn;                        // the own ped that Back gave: another one (a load, a mission) cancels it
ULONGLONG g_againSince, g_quietSince;  // when no save was held any more; when the game last stopped saving
bool g_againSaw;                       // a save was seen running since none was held

bool backToOwn() {
    g_modelAgain = 0;  // Back by hand: they stay themselves (guardSaves sets it again after its own Back)
    if (!g_ownPed.valid() || forgetIfReplaced()) return notify("You are already your own character"), false;
    Ped own = g_ownPed, cur = me();
    // g_ownPed stays set: the player is still the model, so guardSaves must go on holding the saves
    if (!ENTITY::DOES_ENTITY_EXIST(own)) return notify("Your own character is gone: load a save"), false;
    if (myVehicle().valid()) return notify("Get out of the vehicle first"), false;
    const float before = heightOverGround(cur);
    Vector3 feet;
    const bool stood = feetOf(cur, &feet);
    teleport(own, feet);
    ENTITY::SET_ENTITY_HEADING(own, ENTITY::GET_ENTITY_HEADING(cur));
    park(cur, true);
    park(own, false);
    if (!switchTo(own)) {
        park(own, true);
        park(cur, false);
        return notify("The game would not switch you back"), false;
    }
    deletePed(cur);
    g_ownPed = g_modelPed = Ped{};
    rememberPeds();
    logStand(before, stood);
    notify("You are your own character again");
    return true;
}

// The ped the player aims at, else the nearest other ped within 30 m: GET_CLOSEST_PED writes it through its pointer.
Ped nearestPed() {
    Ped p = me();
    alignas(16) Ped t{};  // the game writes through these with aligned stores: see groundZ
    if (PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(PLAYER::GET_PLAYER_INDEX(), reinterpret_cast<Any>(&t)) && t.valid() &&
        ENTITY::IS_ENTITY_A_PED(t) && t != p)
        return t;
    // The own character, parked where the player became another model, would be the nearest: out of the way meanwhile
    const bool parked = g_ownPed.valid() && g_ownPed != p && ENTITY::DOES_ENTITY_EXIST(g_ownPed);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE), ownAt = parked ? ENTITY::GET_ENTITY_COORDS(g_ownPed, FALSE) : at;
    if (parked) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_ownPed, vec(ownAt.x, ownAt.y, ownAt.z - 200.f), FALSE, FALSE, FALSE, 0.f);
    alignas(16) uint64_t out[2] = {};
    BOOL found = PED::GET_CLOSEST_PED(at, 30.f, TRUE, TRUE, reinterpret_cast<Any>(out), FALSE, FALSE, FALSE, FALSE);
    if (parked) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_ownPed, ownAt, FALSE, FALSE, FALSE, 0.f);
    if (!found) return Ped{};
    Ped c{out[0], out[1]};
    return c.valid() && c != p && c != g_ownPed && ENTITY::DOES_ENTITY_EXIST(c) ? c : Ped{};
}

// Play as the nearest NPC: the player moves into that ped itself, with its own look. Back to my own character deletes
// it as it deletes a model's ped, as Change model does.
bool playAs(Ped t) {
    if (myVehicle().valid()) return notify("Get out of the vehicle first"), false;
    if (!t.valid()) return notify("No one near you: aim at someone or go closer"), false;
    if (!mayChangeModel([t] { playAs(ENTITY::DOES_ENTITY_EXIST(t) ? t : Ped{}); })) return false;
    holdGameSaves(kSaveHoldMs);
    holdPause(kPauseSaveHoldMs);
    g_holdingSaves = true;
    if (gameSaving()) return notify("The game is saving: try again in a moment"), false;
    forgetIfReplaced();
    Ped cur = me();
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(t, FALSE, TRUE);
    if (!switchTo(t)) return notify("The game would not let you be that ped"), false;
    park(cur, true);
    if (!g_ownPed.valid()) g_ownPed = cur;
    else deletePed(cur);
    g_modelPed = t;
    rememberPeds();
    notify("You are now the nearest NPC");
    return true;
}

// Wear the nearest NPC's look: a new ped of that NPC's model, as Change model makes one.
bool wearLook(Ped t) {
    if (!t.valid()) return notify("No one near you: aim at someone or go closer"), false;
    int kind = -1;
    const uint64_t key = modelKey(t);
    const SpawnModel* m = findByKey(key, &kind);
    static std::string name;
    name = m ? m->label() : vm::hex64(key);
    return changeModel(SpawnModel{name.c_str(), key});
}

// Animal abilities, for the animal the player is. TASK_JUMP does nothing on an animal the player controls and neither
// does SET_ENTITY_VELOCITY (tried in game 2026-12-16), so the jump is a hop the menu makes: unfrozen, then lifted.
void animalJump() {
    Ped a = me();
    ENTITY::FREEZE_ENTITY_POSITION(a, FALSE);
    teleport(a, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(a, vec(0, 1.f, 1.6f)));
}
// A bite (40 health) on a ped within 3 m; one further off gets the game's own animal charge first.
bool animalAttack(Ped t) {
    if (!t.valid()) return notify("No one near you: aim at someone or go closer"), false;
    Ped a = me();
    Vector3 p = ENTITY::GET_ENTITY_COORDS(a, FALSE), q = ENTITY::GET_ENTITY_COORDS(t, FALSE);
    if ((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + (p.z - q.z) * (p.z - q.z) > 9.f) {
        TASK::TASK_COMBAT_ANIMAL_CHARGE_PED(a, t, 0, TRUE);
        return notify("Too far to bite: get within 3 m"), false;
    }
    const int hp = ENTITY::GET_ENTITY_HEALTH(t);
    ENTITY::SET_ENTITY_HEALTH(t, hp > 40 ? hp - 40 : 0, a, FALSE, FALSE);
    return true;
}
bool animalFly() {
    Ped p = me();
    if (!ENTITY::_GET_IS_BIRD(p)) return notify("Only birds fly"), false;
    TASK::TASK_FLY_TO_COORD(p, 1.f, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p, vec(0, 60, 25)), TRUE, FALSE);
    return true;
}

// A save made as a model loads as another lead (docs/research/player-model.md), so the game's own saves wait while
// the player is changed: back to the own character first; the save goes the frame after (ViceHook queues it then).
// shortcut: in a vehicle Back refuses, so the save waits until the player gets out; Back in a seat would end that.
// Returns the saves waiting (holdGameSaves).
uint32_t guardSaves() {
    Ped p = me();
    bool changed = g_ownPed.valid() && sameEntity(p, g_modelPed);
    // The game switched the player itself (a mission start, a load): an autosave held meanwhile is dropped, not made
    // then (the game holds its autosaves in missions; free roam asks again within 5 minutes). Ops 0 and 1 still go.
    // Only once the game has given the player another ped: on a frame with none (a load screen) the hold goes on.
    if (g_ownPed.valid() && !changed && p.valid()) {
        dropHeldSaves(4);
        forgetIfReplaced();
    }
    if (!g_ownPed.valid() && !g_holdingSaves) return 0;
    g_holdingSaves = g_ownPed.valid();
    uint32_t waiting = holdGameSaves(g_holdingSaves ? kSaveHoldMs : 0);
    holdPause(g_holdingSaves ? kPauseSaveHoldMs : 0);
    if (!changed || !waiting || waiting == 0xFFFFFFFFu || myVehicle().valid()) return waiting;
    if (gameSaving()) return waiting;  // not while a save is being written, as the game's own lead switch checks
    if (!ENTITY::DOES_ENTITY_EXIST(g_ownPed)) {  // no one to go back to: the save waits until the game gives the player another ped
        static Ped said;
        if (said != g_ownPed) {
            said = g_ownPed;
            logLine("ViceMenu: the game asked to save, but the own character is gone: the save waits until a save is loaded");
            notify("Your own character is gone: load a save");
        }
        return waiting;
    }
    logLine("ViceMenu: the game asked to save while the player is another model: back to the own character first");
    uint64_t key = modelKey(g_modelPed);
    if (backToOwn()) {
        notify("The game is saving: you are your own character until it's done");
        g_modelAgain = key;
        g_againOwn = me();
        g_againSince = g_quietSince = 0;
        g_againSaw = false;
    }
    return waiting;
}

// #72: once the save guardSaves went Back for is written, the same model again. Waits until no save is held, then for
// one seen running to end (2 s quiet), or 15 s with none seen (the game refused it, and ViceHook dropped it).
// shortcut: forgotten on a plugin reload (Insert) in between; keep it in VICEMENU_CHANGED_MODEL if that matters.
void modelAfterSave() {
    if (!g_modelAgain) return;
    if (g_ownPed.valid() || !sameEntity(me(), g_againOwn)) {  // a model chosen by hand, or the game gave another ped
        g_modelAgain = 0;
        return;
    }
    // Still ViceMenu's hold (Change model is in use until this ends), so releasing it here takes no plugin's hold.
    uint32_t held = holdGameSaves(0);
    ULONGLONG now = GetTickCount64();
    if (held && held != 0xFFFFFFFFu) {
        g_againSince = g_quietSince = 0;
        g_againSaw = false;
        return;
    }
    if (!g_againSince) g_againSince = now;
    if (gameSaving()) {
        g_againSaw = true;
        g_quietSince = 0;
        return;
    }
    if (!g_quietSince) g_quietSince = now;
    if (!(g_againSaw ? now - g_quietSince >= 2000 : now - g_againSince >= 15000)) return;
    if (myVehicle().valid() || PED::IS_PED_DEAD_OR_DYING(me(), TRUE)) return;  // Change model wants them on foot
    int kind = -1;
    const SpawnModel* m = findByKey(g_modelAgain, &kind);
    g_modelAgain = 0;
    logLine("ViceMenu: the save is done: the model again");
    if (m && kind == SPAWN_PED) changeModel(*m);
}

// The parts on V, in the game's order; empty when they can't be read.
std::vector<uint32_t> carParts(Vehicle v) {
    std::vector<uint32_t> ids(512);
    int n = getVehicleParts(v, ids.data(), static_cast<int>(ids.size()));
    if (n > static_cast<int>(ids.size())) ids.resize(n), n = getVehicleParts(v, ids.data(), n);
    ids.resize(n > 0 && n <= static_cast<int>(ids.size()) ? n : 0);
    return ids;
}

void saveVehicle() {
    Vehicle v = myVehicle();
    if (!v.valid()) return notify("Get in a vehicle first");
    int kind = -1;
    uint64_t key = modelKey(v);
    const SpawnModel* m = findByKey(key, &kind);
    if (!m || kind != SPAWN_VEHICLE) return notify("This vehicle is not in the spawn list, so it can't be saved");
    if (g_garage.size() >= kMaxGarage) return notifyf("The garage is full (%d): forget one first", int(kMaxGarage));
    GarageCar c{key, {}, {}};
    for (int i = 0; i < kLookSlots; i++) c.look[i] = sameEntity(v, g_lookVeh) ? g_lookSet[i] : -1;
    c.parts = carParts(v);
    g_garage.push_back(c);
    notifyf("Saved %s with %d parts", m->label(), static_cast<int>(c.parts.size()));
}

Entity spawnSaved(const GarageCar& c) {
    int kind = -1;
    const SpawnModel* m = findByKey(c.key, &kind);
    if (!m) return Entity{};
    Entity e = spawnModel(SPAWN_VEHICLE, *m);
    if (!e.valid()) return e;
    for (int i = 0; i < kLookSlots; i++)
        if (c.look[i] >= 0 && c.look[i] < kLooks[i].count) addLook(e, i, c.look[i]);
    // A new car comes with random parts of its own, and adding a part takes off only what is in the same slot. So first
    // everything the saved car didn't have goes off. A garage line without parts leaves the new car as it is.
    if (!c.parts.empty())
        for (uint32_t part : carParts(e))
            if (std::find(c.parts.begin(), c.parts.end(), part) == c.parts.end()) removeVehiclePart(e, part);
    for (uint32_t part : c.parts) addVehiclePart(e, part);  // every part it had when saved
    noteVehicle(e);
    std::copy(std::begin(c.look), std::end(c.look), std::begin(g_lookSet));
    return e;
}

// M15. Health regeneration: the game's multiplier for the player (the menu keeps it; Normal is 1).
const float kRegen[] = {1.f, 0.f, 2.f, 5.f, 10.f};
const char* kRegenNames[] = {"Normal", "Off", "x2", "x5", "x10"};
// The game gives the player no health back by itself on this build: none in 15 s from 105, 120 or 150 of 170, with the
// player's or the ped's multiplier at x10 (2026-12-17). So x2, x5 and x10 are the menu's own: that many health points
// a second, while alive. The game's multiplier is still set, for a build where it works.
int g_regenNow = -1;  // the choice in force: setRegen's, else the saved one
float g_regenCarry = 0.f;
ULONGLONG g_lastRegen = 0;
void setRegen(int i) {
    g_regenNow = i;
    PLAYER::SET_PLAYER_HEALTH_RECHARGE_MULTIPLIER(PLAYER::GET_PLAYER_INDEX(), kRegen[i]);
}
void tickRegen() {
    const ULONGLONG now = GetTickCount64();
    const float dt = g_lastRegen ? (now - g_lastRegen) / 1000.f : 0.f;
    g_lastRegen = now;
    const int i = g_regenNow >= 0 ? g_regenNow : S.regen;
    const Ped p = me();
    if (i < 2 || !p.valid() || ENTITY::IS_ENTITY_DEAD(p)) return void(g_regenCarry = 0.f);
    const int h = ENTITY::GET_ENTITY_HEALTH(p), max = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
    const int to = vm::regenStep(g_regenCarry, kRegen[i], dt, h, max);
    if (to != h) ENTITY::SET_ENTITY_HEALTH(p, to, Ped{}, FALSE, FALSE);
}
// Focus: the leads' special ability 0 (read 11 of 100 in game at the start of a save); charged to full.
void fillFocus() { PLAYER::VI_CHARGE_SPECIAL_ABILITY(me(), 0, 100.f, TRUE, FALSE); }
float focusAmount() { return PLAYER::VI_GET_PLAYER_SPECIAL_ABILITY_AMOUNT(me(), 0); }

// Story cash is an inventory item, currency_cash, not a ped value; the wallet is the player's own inventory's.
// The game keeps a copy of each amount in its stats (the save editor's research/pso/findings/money.md). A stat id is two
// 64-bit cells, the stat's hash and its scope: Jason 25350e5c, Lucia b3634b85 (read in game 2026-12-17; the other
// layouts tried are not valid ids). The stash is a stack in inventory 0xC0000002 too, but that inventory's count of
// the item reads 0, so the stat is used.
const uint32_t kJason = 0x25350e5c, kLucia = 0xb3634b85;
int64_t statInt(uint32_t stat, uint32_t scope, bool* ok = nullptr) {
    alignas(16) uint64_t id[4] = {stat, scope};
    alignas(16) int64_t out[2] = {};
    const bool got = STATS::STAT_ID_GET_INT(reinterpret_cast<Any>(id), reinterpret_cast<Any>(out)) != FALSE;
    if (ok) *ok = got;
    return got ? static_cast<int32_t>(out[0]) : 0;
}
int64_t stashBalance() { return statInt(0xb2b08393, kJason); }     // Jason's home stash
int64_t checkingBalance() { return statInt(0xf910bc27, kLucia); }  // BuckMe checking
int64_t savingsBalance() { return statInt(0x76ec53b8, kLucia); }   // Family Savings
// Jason and Lucia's relationship, the game's "Running on Empty (1/4)" to "Hot Together (4/4)": the native the story
// reads for it at Protective Custody's deal (the save editor's research/pso/findings/wf2.md)
int relationshipLevel() { return static_cast<int>(PLAYER::_0x1042FF45EADB37E1()); }
int64_t cashBalance() {
    int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me());
    return INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, 0x7C407083, TRUE);
}

// Set at once and kept: the setter's path with both flags (tried in game 2026-12-16: with only the first flag, most
// types did not take).
void setWeatherName(const char* name) { MISC::SET_WEATHER_TYPE(joaat(name), TRUE, TRUE, TRUE, 0.0f, TRUE, FALSE); }
void setWeather(int i) { setWeatherName(kWeathers[i]); }


// Thermal vision: a native with no name in the native list, found as the setter of what GET_USINGSEETHROUGH reads
// (game+0x3C236B0 in 1.0.2.1, called by one native's handler). Night vision's setter (0x2F40D851A5AE175E) starts an
// effect stack, 0xBA6F5E18, that is not in the game's animpostfx_stacks: on 1.0.2.1 it shows nothing, so it is left out.
// Night vision: the game's own night-vision look, its time-cycle preset EquipmentNightVision (the setter of the
// effect that GET_USINGNIGHTVISION reads starts an effect this build's data doesn't have).
void setNightVision(bool on) {
    if (on) GRAPHICS::SET_TRANSITION_TIMECYCLE_MODIFIER(static_cast<int>(joaat("EquipmentNightVision")), 0.f);
    else GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
}
void setThermalVision(bool on) { vh::invoke<void>(0xC9A1158E603136A2ull, on ? TRUE : FALSE); }


// ---------------------------------------------------------------------------
// Held features: re-applied while on
// ---------------------------------------------------------------------------
ULONGLONG g_lastSlow;

void tickNoclip() {
    Entity e = mover();
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    Vector3 p = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD();
    // The camera looks at the player, so camera -> player is the view direction
    // (no need to know whether camera angles are degrees or radians here).
    float dx = p.x - c.x, dy = p.y - c.y, dz = p.z - c.z;
    float len = sqrtf(dx * dx + dy * dy + dz * dz);
    if (len < 0.01f) return;
    dx /= len, dy /= len, dz /= len;
    float speed = (keyDown(VK_SHIFT) ? 60.f : 15.f) * MISC::GET_FRAME_TIME();
    float f = (keyDown('W') ? 1.f : 0.f) - (keyDown('S') ? 1.f : 0.f);
    float u = (keyDown(VK_SPACE) ? 1.f : 0.f) - (keyDown(VK_CONTROL) ? 1.f : 0.f);
    if (f == 0 && u == 0) return;
    teleport(e, vec(p.x + dx * f * speed, p.y + dy * f * speed, p.z + dz * f * speed + u * speed));
}

void stopNoclip() {
    Entity e = mover();
    ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(e, TRUE, TRUE, FALSE);
}

bool g_jumpBoosted;
void tickSuperJump(Ped p) {
    bool jumping = PED::IS_PED_JUMPING(p);
    if (jumping && !g_jumpBoosted) launch(p, 8.f, 16.f);
    g_jumpBoosted = jumping;
}

// Explosive bullets / one-shot kills: act on what the player aims at while shooting.
// M16: gun modes, what a shot does to what the player aims at. Never the player itself.
const char* kGunModes[] = {"Normal", "Delete", "Push", "Freeze", "Set on fire", "Teleport to"};
// The way the camera points now. The game gives the camera's rotation in radians.
Dir cameraWay() {
    const Vector3 r = CAM::GET_GAMEPLAY_CAM_ROT(2);
    return cameraDirection(r.x, r.z);
}
// Gun mode Push: one hard push along DIR, and a little up.
void pushAlong(Entity target, Dir dir) {
    // a car took the push a ped takes and moved under a metre (M29 run, 2026-12-17): four times as hard for one
    const float k = ENTITY::IS_ENTITY_A_VEHICLE(target) ? 240.f : 60.f;
    ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(target, 1, vec(dir.x * k, dir.y * k, k / 4.f + dir.z * k), FALSE, FALSE, TRUE, FALSE);
}
bool applyGunMode(int mode, Entity target) {
    if (!target.valid() || !ENTITY::DOES_ENTITY_EXIST(target) || sameEntity(target, me()) || sameEntity(target, myVehicle())) return false;
    switch (mode) {
    case 1: {
        alignas(16) Entity t = target;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(t, TRUE, TRUE);
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&t));
        return true;
    }
    case 2: pushAlong(target, cameraWay()); return true;
    case 3: ENTITY::FREEZE_ENTITY_POSITION(target, TRUE); return true;
    case 4: FIRE::START_ENTITY_FIRE(target, 1.f, 0, 0); return true;
    case 5: {
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(target, FALSE);
        teleport(mover(), vec(at.x, at.y, at.z + 2.f));
        return true;
    }
    }
    return false;
}

void tickAimedShots(Ped p) {
    if (!PED::IS_PED_SHOOTING(p)) return;
    alignas(16) Entity target;
    if (!PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(PLAYER::GET_PLAYER_INDEX(), reinterpret_cast<Any>(&target)) ||
        !target.valid())
        return;
    if (S.oneShot && ENTITY::IS_ENTITY_A_PED(target)) ENTITY::SET_ENTITY_HEALTH(target, 0, p, FALSE, FALSE);
    if (S.explosiveAmmo) FIRE::ADD_EXPLOSION(ENTITY::GET_ENTITY_COORDS(target, FALSE), 2, 1.0f, TRUE, FALSE, 0.5f);
    if (S.gunMode) applyGunMode(S.gunMode, target);
}

// Walk on water: nine invisible 5 x 5 m level-design blocks (prop_am_code_block_5x5) lie in a 3 x 3 grid around the
// player at the calm water level. Only blocks the player is not on are moved: moving the one underfoot made the game
// take it for ground moving at ~90 m/s and threw the player forward (tested 2026-12-12, VODKA).
namespace water {
const uint64_t kBlock = 0x14FA14D4021F0FF4ull;
const float kCell = 4.5f;           // a bit under 5 m, so neighbouring blocks overlap
const float kPedAboveFeet = 1.0f;   // a ped's position is about 1 m above its feet
const float kParkedBelow = 50.f;    // where the blocks wait while the player is not on water
struct Block { Entity e; int cx = 0, cy = 0; bool placed = false; };
Block g_blocks[9];
float g_top = 0.5f;                 // a block's top above its origin: GET_MODEL_DIMENSIONS reads 0, so it is
bool g_topMeasured;                 // measured once while standing still on one (0.48-0.56 seen)
float g_level;                      // the calm water level the grid lies at
bool g_on;
ULONGLONG g_retryAt;

// The water height without waves; the native writes a float through its pointer (checked live 2026-12-12).
bool calmWater(Vector3 at, float* h) {
    alignas(16) uint64_t buf[2] = {};  // aligned, as groundZ's buffers
    BOOL found = WATER::GET_WATER_HEIGHT_NO_WAVES(at, reinterpret_cast<Any>(buf));
    *h = *reinterpret_cast<float*>(buf);
    return found != FALSE;
}
int cellOf(float c) { return static_cast<int>(std::floor(c / kCell + 0.5f)); }
bool exists(const Block& b) { return b.e.valid() && ENTITY::DOES_ENTITY_EXIST(b.e); }
void moveTo(Block& b, float x, float y, float z) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(b.e, vec(x, y, z), FALSE, FALSE, FALSE, 0.f); }
void putInCell(Block& b, int cx, int cy) {
    b.cx = cx, b.cy = cy, b.placed = true;
    moveTo(b, cx * kCell, cy * kCell, g_level - g_top);
}

// One missing block per frame (each spawn is a game task); after a refusal, again in 30 s.
void spawnMissing(Vector3 at) {
    for (Block& b : g_blocks) {
        if (exists(b)) continue;
        if (GetTickCount64() < g_retryAt) return;
        b = Block{};
        if (!spawnObject(kBlock, vec(at.x, at.y, at.z - kParkedBelow), &b.e)) {
            logLine("walk on water: the game refused a block; trying again in 30 s");
            b = Block{};
            g_retryAt = GetTickCount64() + 30000;
            return;
        }
        ENTITY::FREEZE_ENTITY_POSITION(b.e, TRUE);
        ENTITY::SET_ENTITY_VISIBLE(b.e, FALSE);
        return;
    }
}

// Fills each empty cell around the player with a block from out of range (never the one underfoot).
void coverAround(int px, int py) {
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            int cx = px + dx, cy = py + dy;
            bool covered = false;
            for (Block& b : g_blocks) covered |= b.placed && b.cx == cx && b.cy == cy;
            if (covered) continue;
            for (Block& b : g_blocks)
                if (exists(b) && !(b.placed && std::abs(b.cx - px) <= 1 && std::abs(b.cy - py) <= 1)) {
                    putInCell(b, cx, cy);
                    break;
                }
        }
}

void placeAgain() {
    for (Block& b : g_blocks)
        if (b.placed && exists(b)) putInCell(b, b.cx, b.cy);
}

void park(Vector3 at) {
    for (Block& b : g_blocks)
        if (exists(b)) { b.placed = false; moveTo(b, at.x, at.y, at.z - kParkedBelow); }
}

// Switched off: the blocks are deleted (parked, they would stay in the world for the session).
void removeAll() {
    for (Block& b : g_blocks) {
        if (exists(b)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&b.e));  // one cell: a pointer to the entity
        b = Block{};
    }
}

// The block's real top, from the feet the first time the player stands still on one: measured mid-step or
// mid-jump it read 0.12 to 1.56 m.
void measureTop(Ped p, Vector3 at) {
    if (g_topMeasured || PED::IS_PED_SWIMMING(p) || PED::IS_PED_FALLING(p) || PED::IS_PED_JUMPING(p) ||
        ENTITY::IS_ENTITY_IN_WATER(p) || ENTITY::GET_ENTITY_SPEED(p) > 0.5f)
        return;
    bool onBlock = false;
    for (Block& b : g_blocks) onBlock |= b.placed && exists(b) && ENTITY::IS_ENTITY_TOUCHING_ENTITY(p, b.e);
    float top = at.z - kPedAboveFeet - (g_level - g_top);
    if (!onBlock || top < 0.2f || top > 1.0f) return;
    g_top = top;
    g_topMeasured = true;
    placeAgain();
}

// Back onto the surface after going through it. Standing on the blocks already reads 0.3 m under the water, so only
// feet 0.8 m under count (0.3 lifted the player every frame).
void liftOut(Ped p, Vector3 at) {
    bool sunk = ENTITY::IS_ENTITY_IN_WATER(p) && at.z - kPedAboveFeet < g_level - 0.8f;
    if (PED::IS_PED_SWIMMING(p) || sunk)
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(at.x, at.y, g_level + kPedAboveFeet + 0.05f), FALSE, FALSE, FALSE, 0.f);
}

// Every frame; with on false it deletes the blocks.
void tick(Ped p, bool on) {
    if (!on) {
        removeAll();
        g_on = false;
        return;
    }
    Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    float h = 0.f;
    bool over = on && !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) && calmWater(at, &h) &&
                at.z > h - 2.f && at.z < h + 3.f;  // from 2 m under the surface to 3 m over it (room for jumps)
    if (!over) {
        if (g_on) park(at);  // out of the way of boats and swimmers
        g_on = false;
        return;
    }
    if (!g_on || std::fabs(h - g_level) > 0.5f) { g_level = h; placeAgain(); }
    g_on = true;
    spawnMissing(at);
    coverAround(cellOf(at.x), cellOf(at.y));
    measureTop(p, at);
    liftOut(p, at);
}
}  // namespace water

// M17: a flying vehicle. No gravity; W goes the way the camera points (S back), nothing held keeps it where it is.
Vehicle g_flying;
float flyKeys() { return keyDown('W') ? 40.f : keyDown('S') ? -15.f : 0.f; }
void flyAlong(Vehicle v, Dir dir, float speed) { ENTITY::SET_ENTITY_VELOCITY(v, vec(dir.x * speed, dir.y * speed, dir.z * speed)); }
// SPEED in m/s: from the keys, or the self-test's own (it presses none).
void tickFly(float speed = flyKeys()) {
    const Vehicle v = myVehicle();
    if (g_flying.valid() && (!S.fly || !sameEntity(v, g_flying))) {  // off, or out of it: gravity back
        if (ENTITY::DOES_ENTITY_EXIST(g_flying)) VEHICLE::SET_VEHICLE_GRAVITY(g_flying, TRUE);
        g_flying = Vehicle{};
    }
    if (!S.fly || !v.valid()) return;
    g_flying = v;
    VEHICLE::SET_VEHICLE_GRAVITY(v, FALSE);
    flyAlong(v, cameraWay(), speed);
}

// M17: the game drives the player's vehicle: around (wander) or to the waypoint.
// Siren: off, lights only, or lights and sound. SET_VEHICLE_SIREN has no name in the native list: it is the (vehicle,
// bool) native 1B9107B9A2DDFF65, found between SET_VEHICLE_SHOOT_AT_TARGET and SET_VEHICLE_STAYS_FROZEN_WHEN_CLEANED_UP in
// the game's handler order, and the one of the five there that turned a car's siren on in game (2026-12-17).
const char* kSirenNames[] = {"Off", "Lights only", "Lights and sound"};
int g_siren = 0;
bool setSiren(int stage) {
    const Vehicle v = myVehicle();
    if (!v.valid()) return notify("Get in a vehicle first"), false;
    VEHICLE::_0x1B9107B9A2DDFF65(v, stage > 0);
    VEHICLE::SET_VEHICLE_HAS_MUTED_SIRENS(v, stage == 1);
    return true;
}

bool autoDrive(bool on) {
    const Vehicle v = myVehicle();
    if (!on) return TASK::CLEAR_PED_TASKS(me(), TRUE, FALSE), true;
    if (!v.valid()) return notify("Get in a vehicle first"), false;
    TASK::TASK_VEHICLE_DRIVE_WANDER(me(), v, 20.f, 786603, FALSE);  // GTA V's usual style: obey lights, avoid cars
    TASK::SET_DRIVE_TASK_CRUISE_SPEED(me(), 20.f);
    return true;
}
bool driveToWaypoint() {
    const Vehicle v = myVehicle();
    if (!v.valid()) return notify("Get in a vehicle first"), false;
    if (!HUD::IS_WAYPOINT_ACTIVE()) return notify("No waypoint set"), false;
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(me(), v, MAP::_GET_WAYPOINT_COORDS(), 25.f, 0, 0, 0, 10.f, -1.f);
    notify("Driving to the waypoint");
    return true;
}

void tickGuards();  // pages/guards.cpp
void tickHeld() {
    Ped p = me();
    if (!p.valid()) return;
    ULONGLONG now = GetTickCount64();
    // Every frame.
    tickRegen();
    if (S.fastRun) PED::SET_PED_MOVE_RATE_OVERRIDE(p, kRates[S.runRate]);
    if (S.noclip) tickNoclip();
    if (S.traffic != 4) {
        VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.traffic]);
        VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.traffic]);
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.traffic]);
    }
    if (S.peds != 4) {
        PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.peds]);
        PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[S.peds]);
    }
    if (S.neverWanted) {
        PLAYER::CLEAR_PLAYER_WANTED_LEVEL(p);
        PLAYER::_SET_DISABLE_PLAYER_WANTED_LEVEL(p, TRUE);
    }
    if (S.fleePeds) PLAYER::SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME(p);
    if (S.superJump) tickSuperJump(p);
    water::tick(p, S.walkOnWater);
    if (S.explosiveAmmo || S.oneShot || S.gunMode) tickAimedShots(p);
    if (S.power) {
        Vehicle v = myVehicle();
        if (v.valid()) VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE(v, kPower[S.power]);
    }
    tickFly();
    tickWaypointTeleport();
    tickGuards();

    // Every 500 ms: the game's scripts set these back now and then.
    if (now - g_lastSlow < 500) return;
    g_lastSlow = now;
    if (S.god) {
        ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
        ENTITY::SET_ENTITY_CAN_BE_DAMAGED(p, FALSE);
    }
    if (S.neverWanted) PLAYER::SET_MAX_WANTED_LEVEL(0);
    if (S.policeIgnore) PLAYER::SET_POLICE_IGNORE_PLAYER(p, TRUE);
    if (S.everyoneIgnore) PLAYER::SET_EVERYONE_IGNORE_PLAYER(p, TRUE);
    if (S.noRagdoll) PED::SET_PED_CAN_RAGDOLL(p, FALSE);
    if (S.invisible) ENTITY::SET_ENTITY_VISIBLE(p, FALSE);
    if (S.stamina) PED::_RESTORE_PED_STAMINA(p, 100.f);
    if (S.focus && PLAYER::VI_GET_PLAYER_SPECIAL_ABILITY_AMOUNT(p, 0) < 100.f) fillFocus();
    if (S.freeze) ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    if (S.infAmmo) WEAPON::SET_PED_INFINITE_AMMO_CLIP(p, TRUE);
    if (S.seatbelt) PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(p, 1);
    Vehicle v = myVehicle();
    if (v.valid()) {
        if (S.vehGod) {
            ENTITY::SET_ENTITY_INVINCIBLE(v, TRUE);
            VEHICLE::SET_VEHICLE_CAN_BE_VISIBLY_DAMAGED(v, FALSE);
            VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, FALSE);
        }
        if (S.vehAutoRepair) repairVehicle();
        if (S.vehInvisible) ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
    }
    if (S.holdWeather) setWeather(S.weather);
    if (S.noCops) PED::SET_CREATE_RANDOM_COPS(FALSE);
    if (S.noTrains) VEHICLE::SET_RANDOM_TRAINS(FALSE);
    if (S.noBoats) VEHICLE::SET_RANDOM_BOATS(FALSE);
}

// ---------------------------------------------------------------------------
// Lua mods (menu/luahost.h, docs/lua-api.md): what they reach of the game
// ---------------------------------------------------------------------------
std::vector<Entity> g_luaSpawned;  // what Lua mods spawned, in order (the self-test's Garage checks)
std::string narrow(const std::wstring& w);

struct MenuGame : HookGame {
    MenuGame() : HookGame("ViceMenu") {}
    void notify(const std::string& t) override { notifyText(t, t); }
    bool spawn(lh::ModelKind k, uint64_t model, Vector3 at, float h, Entity* out) override {
        if (!HookGame::spawn(k, model, at, h, out)) return false;
        g_luaSpawned.push_back(*out);
        return true;
    }
    bool changeModel(uint64_t key) override {
        int k = -1;
        const SpawnModel* m = findByKey(key, &k);
        if (!m || k != SPAWN_PED) return false;
        // Asked once a run: a mod that tries each frame would keep the question up
        if (g_modelAsked && !modelRiskTaken()) return false;
        return ::changeModel(*m);
    }
    bool backToOwn() override { return ::backToOwn(); }
    // Every part the vehicle has, read from the game; else the ones set through ViceMenu.
    std::vector<uint32_t> parts(Entity v, bool* full) override {
        std::vector<uint32_t> ids = HookGame::parts(v, full);
        if (*full || !v.valid() || !sameEntity(v, g_lookVeh)) return ids;
        for (int i = 0; i < kLookSlots; i++)
            if (g_lookSet[i] >= 0) ids.push_back(kLooks[i].ids[g_lookSet[i]]);
        for (size_t i = 0; i < std::size(kPerf); i++)
            if (g_perfSet[i] >= 0) ids.push_back(kPerf[i].ids[g_perfSet[i]]);
        return ids;
    }
    // Any part of the game's catalogue: put on as the add-a-part native does (addVehiclePart also takes the parts a
    // preset stands for). One of the Looks or Performance lists is also kept for those pages.
    bool addPart(Entity v, uint32_t id) override {
        if (!v.valid()) return false;
        if (addVehiclePart(v, id)) {
            for (int i = 0; i < kLookSlots; i++)
                for (int k = 0; k < kLooks[i].count; k++)
                    if (kLooks[i].ids[k] == id) noteVehicle(v), g_lookSet[i] = k;
            for (size_t i = 0; i < std::size(kPerf); i++)
                for (int k = 0; k < kPerf[i].count; k++)
                    if (kPerf[i].ids[k] == id) noteVehicle(v), g_perfSet[i] = k;
            return true;
        }
        for (int i = 0; i < kLookSlots; i++)
            for (int k = 0; k < kLooks[i].count; k++)
                if (kLooks[i].ids[k] == id) {
                    noteVehicle(v);
                    addLook(v, i, k);
                    g_lookSet[i] = k;
                    return true;
                }
        for (size_t i = 0; i < std::size(kPerf); i++)
            for (int k = 0; k < kPerf[i].count; k++)
                if (kPerf[i].ids[k] == id) {
                    noteVehicle(v);
                    _UNNAMED::_0xF8D9720AB9633C40(v, static_cast<int>(id));
                    g_perfSet[i] = k;
                    return true;
                }
        return false;
    }
    bool removePart(Entity v, uint32_t id) override {
        if (!HookGame::removePart(v, id)) return false;
        if (sameEntity(v, g_lookVeh)) {
            for (int i = 0; i < kLookSlots; i++)
                if (g_lookSet[i] >= 0 && kLooks[i].ids[g_lookSet[i]] == id) g_lookSet[i] = -1;
            for (size_t i = 0; i < std::size(kPerf); i++)
                if (g_perfSet[i] >= 0 && kPerf[i].ids[g_perfSet[i]] == id) g_perfSet[i] = -1;
        }
        return true;
    }
} g_luaGame;
lh::Host g_lua(g_luaGame);
// The Lua mods built into ViceMenu (menu/mods/): each loads unless scripts\ has a folder of its name.
const bool g_builtinsAdded = [] {
    for (auto& b : kBuiltinMods) g_lua.addBuiltin(b.id, b.manifest, b.main);
    return true;
}();
// The fixed page a built-in mod's first page is: Main > Time is the time mod's. -1 for a mod of your own.
int builtinPage(const lh::Mod& m);
bool g_luaReload;  // "Reload Lua mods": done at the top of the next frame, never inside a mod's own callback

// ---------------------------------------------------------------------------
// Menu model
// ---------------------------------------------------------------------------
struct Item {
    std::string label;
    bool* flag = nullptr;                   // toggle
    std::function<void(bool)> onToggle;     // called when a toggle changes
    int* value = nullptr;                   // choice: index into options
    std::vector<std::string> options;
    std::function<void(int)> onChoice;      // called when the choice changes
    std::function<void()> action;           // select
    std::function<void(int)> onStep;        // a stepper: Left / Right call it with -1 / +1
    int page = -1;                          // select opens this page
    uint64_t model = 0;                     // a spawn list entry: its model key (for favourites)
    vm::Preview preview;                    // independent of actions, hotkeys and favourites
    std::string id;                         // the English label: hotkeys name the item by it ("" = no hotkey)
    std::string en;                         // the English label as built, kept when id is cleared: help.h finds it by it
};

struct Page {
    std::string title;
    std::vector<Item> items;
};

std::vector<Page> g_pages;
std::vector<int> g_stack{0};
std::vector<int> g_cursor;
bool g_open;
bool g_rebuildAll;     // the language changed: every page is built again at the next input pass
bool g_offersDirty;    // the Story page's missions on offer: the flow is asked again then
bool g_queryChanged;   // the search text changed: the cursor goes to the first result
std::string g_query;   // the spawn search text
HMODULE g_module;

// Builders translate their label; a label that is not in the table (a model name, a number) stays as it is.
Item action(const std::string& l, std::function<void()> f) {
    Item i; i.label = tr(l.c_str()); i.id = i.en = l; i.action = std::move(f); return i;
}
Item toggle(const std::string& l, bool* b, std::function<void(bool)> f = nullptr) {
    Item i; i.label = tr(l.c_str()); i.id = i.en = l; i.flag = b; i.onToggle = std::move(f); return i;
}
// A hotkey id other than the label: "" for items that can't have a hotkey (they open a page, or their page is built
// again with other items), or the English text of a translated label.
Item named(Item i, std::string id) { i.id = std::move(id); return i; }
std::string en(const char* fmt, ...) {
    char b[256];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof(b), fmt, a);
    va_end(a);
    return b;
}
// Any row that does something: a toggle, an action, a choice (the next option), a stepper (one step) or a page link
// (opens the menu there). A spawn model has a spawn action.
bool hotkeyable(const Item& it) { return !it.id.empty() && (it.flag || it.action || it.value || it.onStep || it.page >= 0); }
bool favouritable(const Item& it) { return !it.model && !it.id.empty() && it.page < 0 && (it.flag || it.action || it.value); }
Item choice(const std::string& l, int* v, std::vector<std::string> o, std::function<void(int)> f = nullptr) {
    Item i; i.label = tr(l.c_str()); i.id = i.en = l; i.value = v; i.options = std::move(o); i.onChoice = std::move(f); return i;
}
Item stepper(const std::string& l, std::function<void(int)> f) {
    Item i; i.label = tr(l.c_str()); i.id = i.en = l; i.onStep = std::move(f); return i;
}
// A link's id says it is a page: "Weather (page)", apart from the Weather choice.
Item link(const std::string& l, int page) { Item i; i.label = tr(l.c_str()); i.id = l + " (page)"; i.en = l; i.page = page; return i; }
Item info(const std::string& l) { Item i; i.label = tr(l.c_str()); return i; }  // a line to read: select does nothing
Item spawnItem(const SpawnModel* m, int kind) {
    Item i; i.label = m->label(); i.id = m->name; i.model = m->key;
    if (kind == SPAWN_VEHICLE) i.preview = {vm::Preview::Vehicle, m->key, m->name};
    if (kind == SPAWN_OBJECT) i.preview = {vm::Preview::Prop, m->key, m->name};
    if (kind == SPAWN_PED) i.preview = vm::native::animal(m->key, m->name);
    i.action = [m, kind] { spawnModel(kind, *m); };
    return i;
}

std::vector<std::string> names(const char* const* a, size_t n) {
    std::vector<std::string> o;
    for (size_t k = 0; k < n; k++) o.push_back(tr(a[k]));
    return o;
}
template <size_t N> std::vector<std::string> floats(const float (&a)[N], const char* fmt) {
    std::vector<std::string> o;
    for (float f : a) { char b[16]; snprintf(b, sizeof(b), fmt, f); o.push_back(b); }
    return o;
}

enum { MAIN, PLAYER_P, WEAPONS_P, VEHICLE_P, TELEPORT_P, TIME_P, WEATHER_P, WORLD_P, MISC_P, SPAWN_P, LOOKS_P,
       SEARCH_P, FAV_P, RECENT_P, GARAGE_P, FORGET_P, STORY_P, OFFER_P, ARM_P, KEYS_P, HOTKEYS_P, ABOUT_P, ASK_P,
       LANDMARKS_P, PLACES_P, PLACES_FORGET_P, NAME_P, PROPS_P, PROPEDIT_P, SETS_P, PERF_P, MODS_P, PLUGINS_P, PROFILES_P, MODLIST_P, MODZIP_P,
       LOOKS_SAVED_P, LOOKS_FORGET_P, ANIMAL_P, PLACES_NEAR_P, INTERIORS_P, LOADOUTS_P, LOADOUTS_FORGET_P, KEYSINUSE_P, UPDATES_P,
       SAVES_P, SAVES_ASK_P, MODEL_ASK_P, kFixedPages };

int addPage(Page p) {
    g_pages.push_back(std::move(p));
    return static_cast<int>(g_pages.size()) - 1;
}

// One page per spawn group, one per shelf linking to them.
int shelfPage(const SpawnShelf& s, int kind) {
    Page shelf{tr(s.title), {}};
    for (int g = 0; g < s.count; g++) {
        Page group{tr(s.groups[g].title), {}};
        for (int i = 0; i < s.groups[g].count; i++) group.items.push_back(spawnItem(&s.groups[g].models[i], kind));
        shelf.items.push_back(link(s.groups[g].title, addPage(std::move(group))));
    }
    return addPage(std::move(shelf));
}

// A model to become, on Change model. No hotkey id and no favourite: the Spawn items have those.
Item lookItem(const SpawnModel* m) {
    Item it;
    it.label = m->label();
    it.action = [m] { changeModel(*m); };
    it.preview = vm::native::animal(m->key, m->name);
    return it;
}

// A page of add-on models and its row on SHELF, there while the game has any (B73). buildAddonPages fills it.
struct AddonPage {
    const char* title;
    lh::ModelKind kind;
    Item (*item)(const SpawnModel*);
    const char* id = nullptr;                // the row's hotkey id, when another row has the same title
    int shelf = 0, row = 0, page = 0;        // ROW: the row's place on SHELF
    std::vector<const SpawnModel*> models;  // as last shown
};
AddonPage g_addonPages[] = {
    {"Add-on cars", lh::VEHICLE, [](const SpawnModel* m) { return spawnItem(m, SPAWN_VEHICLE); }},
    {"Add-on peds", lh::PED, [](const SpawnModel* m) { return spawnItem(m, SPAWN_PED); }},
    {"Add-on peds", lh::PED, lookItem, "Change model: Add-on peds (page)"},
};
// Gives P its page and its place at ROW of SHELF.
void addAddonPage(AddonPage& p, int shelf, int row) {
    // never without a row: the pages may be built again with someone on this one after its models are gone
    p.shelf = shelf, p.row = row, p.page = addPage({tr(p.title), {info("Nothing found")}});
}

#include "pages/model.cpp"
#include "pages/animations.cpp"
#include "pages/loadouts.cpp"
#include "pages/guards.cpp"

#include "pages/places.cpp"

#include "pages/dynamic.cpp"

std::vector<std::string> rowLines(const std::string& text);  // below, beside fitLines
// TEXT as rows that fit the menu's width, for a line, a reason or an error too long for one.
void addWrapped(Page& p, const std::string& text) {
    for (auto& line : rowLines(text)) p.items.push_back(info(line));
}
#include "pages/keys.cpp"

#include "pages/profiles.cpp"

void buildNearest();  // pages/teleport.cpp
void buildDynamic() {
    buildProfiles();
    buildPlaces();
    buildName();
    buildProps();
    buildSets();
    buildKeys();
    buildHotkeys();
    buildKeysInUse();
    buildUpdates();
    buildAddonPages();
    buildSearch();
    buildKeyPage(FAV_P, "Favourites", g_favs, "No favourites yet: Num * or Y on an option or a spawn list entry adds one");
    // Favourite options first, each working as the row itself; one whose row is gone (a Lua mod removed) is left out
    std::vector<Item> opts;
    for (auto& id : g_favItems)
        for (size_t pi = 0; pi < g_pages.size() && opts.size() < kMaxFavItems; pi++) {
            if (pi == FAV_P || pi == SEARCH_P) continue;
            auto& items = g_pages[pi].items;
            auto it = std::find_if(items.begin(), items.end(), [&](const Item& x) { return favouritable(x) && x.id == id; });
            if (it == items.end()) continue;
            opts.push_back(*it);
            opts.back().label = it->label + "  (" + g_pages[pi].title + ")";
            break;
        }
    Page& fav = g_pages[FAV_P];
    if (!opts.empty() && g_favs.empty()) fav.items.clear();  // not "No favourites yet"
    fav.items.insert(fav.items.begin(), opts.begin(), opts.end());
    buildKeyPage(RECENT_P, "Recently spawned", g_recent, "Nothing spawned yet");
    buildGarage();
    buildSavedLooks();
    buildLoadouts();
    buildNearest();
}

#include "pages/mods.cpp"
#include "pages/saves.cpp"
#include "pages/modlist.cpp"

void reloadLua() {
    int running = g_lua.loadAll(besideMe(L"scripts"));
    notifyf("Lua mods: %d of %d running", running, static_cast<int>(g_lua.mods().size()));
    g_stack = g_open ? std::vector<int>{MAIN, g_keepModsPage ? MODLIST_P : MODS_P} : std::vector<int>{MAIN};
    g_keepModsPage = false;
}

void clampCursors() {
    g_cursor.resize(g_pages.size(), 0);
    for (size_t p = 0; p < g_pages.size(); p++)
        g_cursor[p] = std::max(0, std::min(g_cursor[p], static_cast<int>(g_pages[p].items.size()) - 1));
}


// The pages, one file each (menu/pages/), in the order build() calls them.
#include "pages/main.cpp"
#include "pages/player.cpp"
#include "pages/weapons.cpp"
#include "pages/vehicle.cpp"
#include "pages/teleport.cpp"
#include "pages/weather.cpp"
#include "pages/world.cpp"
#include "pages/misc.cpp"
#include "pages/spawn.cpp"

void build() {
    g_pages.assign(kFixedPages, Page{});
    g_modListSlots.clear();
    buildMainPage();
    buildPlayerPage();
    buildWeaponsPage();
    buildVehiclePage();
    buildTeleportPage();
    buildPerfPage();
    // TIME_P: the built-in time mod's page (menu/mods/time), filled by buildMods
    buildWeatherPage();
    buildWorldPage();
    buildMiscPage();
    buildSpawnPage();
    buildLooksPage();
    if (!g_pages[OFFER_P].items.size()) g_pages[OFFER_P] = {tr("Missions on offer"), {info("Open it from the Story page")}};
    buildStory();
    buildAbout();
    buildAsk();
    buildDynamic();
    g_modSlots.clear();
    for (auto& m : g_lua.mods())
        for (auto& p : m->pages) p.menu = -1;
    buildMods();
    buildSavesAsk();
    buildModelAsk();
    buildSaves();
    buildModList();
    g_pluginSlot.clear(), g_pluginSlotsFree.clear();
    buildPlugins();
    g_cursor.assign(g_pages.size(), 0);
}

// The language changed: build every page again, keeping where the menu is. Interiors and its pages are only made when it
// is opened, so from there the menu goes back to the page before it.
void rebuildAll() {
    std::vector<int> stack = g_stack, cursor = g_cursor;
    pickLanguage();
    build();
    if (cursor.size() == g_cursor.size()) g_cursor = cursor;
    std::vector<size_t> rows;
    for (const Page& p : g_pages) rows.push_back(p.items.size());
    g_stack = vm::pagesKept(stack, rows);
    clampCursors();
}

// ---------------------------------------------------------------------------
// ViceMenu.ini beside the .asi: read at start, written (temp file, then renamed) within 2 s of a change
// ---------------------------------------------------------------------------
std::wstring besideMe(const wchar_t* file) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_module, path, MAX_PATH);  // ViceHook reports the mods folder, not its temp copy
    std::wstring p = path;
    return p.substr(0, p.find_last_of(L"\\/")) + L"\\" + file;
}

struct Saved { const char* key; bool* b; int* i; int n; };
std::vector<Saved> savedFields() {  // freeze and no-clip always start off
    return {
        {"god", &S.god}, {"neverWanted", &S.neverWanted}, {"policeIgnore", &S.policeIgnore},
        {"everyoneIgnore", &S.everyoneIgnore}, {"noRagdoll", &S.noRagdoll}, {"invisible", &S.invisible},
        {"stamina", &S.stamina}, {"focus", &S.focus}, {"regen", nullptr, &S.regen, int(std::size(kRegen))}, {"gunMode", nullptr, &S.gunMode, int(std::size(kGunModes))}, {"fastRun", &S.fastRun}, {"runRate", nullptr, &S.runRate, int(std::size(kRates))},
        {"superJump", &S.superJump}, {"walkOnWater", &S.walkOnWater}, {"wanted", nullptr, &S.wanted, 6},
        {"explosiveAmmo", &S.explosiveAmmo}, {"oneShot", &S.oneShot}, {"infAmmo", &S.infAmmo},
        {"vehGod", &S.vehGod}, {"vehAutoRepair", &S.vehAutoRepair}, {"power", nullptr, &S.power, int(std::size(kPower))},
        {"seatbelt", &S.seatbelt}, {"vehInvisible", &S.vehInvisible}, {"enterSpawned", &S.enterSpawned},
        {"weather", nullptr, &S.weather, int(std::size(kWeathers))}, {"holdWeather", &S.holdWeather},
        {"rain", nullptr, &g_rain, int(std::size(kRain))}, {"wind", nullptr, &g_wind, int(std::size(kWind))},
        {"accent", nullptr, &S.accent, vm::kPresetCount}, {"layout", nullptr, &S.layout, vm::kLayoutCount},
        {"traffic", nullptr, &S.traffic, int(std::size(kDensity))}, {"peds", nullptr, &S.peds, int(std::size(kDensity))},
        {"noCops", &S.noCops}, {"noTrains", &S.noTrains}, {"noBoats", &S.noBoats}, {"fleePeds", &S.fleePeds},
        {"gravityLevel", nullptr, &S.gravity, int(std::size(kGravity))},  // "gravity" up to 0.36.0, when it did nothing: an old one stays unread
        {"showCoords", &S.showCoords}, {"showSpeed", &S.showSpeed}, {"saveWarning", &S.saveWarning},
    };
}
// The built-in languages, then ViceMenu-lang\*.txt beside ViceMenu.asi (one with a built-in code replaces it). Once:
// tr's answers point into these, so they stay put while ViceMenu runs (AGAIN for the self-test, which then picks again).
void loadLanguages(bool again = false) {
    static bool done;
    if (done && !again) return;
    done = true;
    g_lang = nullptr;
    g_langs.clear();
    auto add = [](vm::Language&& l) {
        for (auto& had : g_langs)
            if (_stricmp(had.code.c_str(), l.code.c_str()) == 0) return void(had = std::move(l));
        g_langs.push_back(std::move(l));
    };
    for (const char* const* f = kShippedLangs; *f; f++) {
        vm::Language l;
        if (vm::parseLanguage(*f, l)) add(std::move(l));
    }
    WIN32_FIND_DATAW fd;
    const std::wstring dir = besideMe(L"ViceMenu-lang");
    HANDLE h = FindFirstFileW((dir + L"\\*.txt").c_str(), &fd);
    for (BOOL more = h != INVALID_HANDLE_VALUE; more; more = FindNextFileW(h, &fd)) {
        std::string text;
        if (FILE* f = _wfopen((dir + L"\\" + fd.cFileName).c_str(), L"rb")) {
            char b[4096];
            for (size_t got; (got = fread(b, 1, sizeof(b), f)) > 0;) text.append(b, got);
            fclose(f);
        }
        vm::Language l;
        int bad = 0;
        char d[300];
        if (vm::parseLanguage(text, l, &bad)) {
            snprintf(d, sizeof(d), "ViceMenu: language %s (%s) from ViceMenu-lang\\%s, %zu texts, %d bad lines", l.name.c_str(),
                     l.code.c_str(), narrow(fd.cFileName).c_str(), l.text.size(), bad);
            add(std::move(l));
        } else {
            snprintf(d, sizeof(d), "ViceMenu: ViceMenu-lang\\%s has no \"# language:\" or \"# code:\" line: not read",
                     narrow(fd.cFileName).c_str());
        }
        logLine(d);
    }
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
}
std::string languageIni() { return g_langChoice == 0 ? "auto" : g_langChoice == 1 ? "en" : g_langs[g_langChoice - 2].code; }

std::string joinKeys(const std::vector<uint64_t>& keys) {
    std::string s;
    for (uint64_t k : keys) s += (s.empty() ? "" : ",") + vm::hex64(k);
    return s;
}

vm::LuaMemory g_luaMemory;

std::string settingsText() {
    vm::Ini ini;
    ini.set("menu", "language", languageIni());
    for (auto& f : savedFields()) ini.set("menu", f.key, f.b ? (*f.b ? "1" : "0") : std::to_string(*f.i));
    vm::writePlaces(ini, g_places);
    vm::writeLoadouts(ini, g_loadouts);
    g_bind.write(ini);
    ini.set("spawn", "favourites", joinKeys(g_favs));
    if (!g_favItems.empty()) ini.set("favourites", "items", vm::joinNames(g_favItems));
    ini.set("spawn", "recent", joinKeys(g_recent));
    if (!g_savedLooks.empty()) ini.set("looks", "saved", joinKeys(g_savedLooks));
    vm::writeProfiles(ini, g_profiles);
    if (!g_luaOff.empty()) ini.set("mods", "off", vm::joinNames(g_luaOff));
    if (!g_savesTold.empty()) ini.set("saves", "told", g_savesTold);
    g_luaMemory.write(ini);
    for (size_t i = 0; i < g_garage.size(); i++) {
        std::string v = vm::hex64(g_garage[i].key);
        for (int l : g_garage[i].look) v += " " + std::to_string(l);
        if (!g_garage[i].parts.empty()) {  // " | <part>,<part>..." in hex: every part it had
            v += " |";
            char b[12];
            for (size_t k = 0; k < g_garage[i].parts.size(); k++) snprintf(b, sizeof(b), "%s%X", k ? "," : " ", g_garage[i].parts[k]), v += b;
        }
        ini.set("garage", "car" + std::to_string(i + 1), v);
    }
    return "; ViceMenu's settings, written by ViceMenu (README: \"Settings\"). A line it can't read keeps its default.\n" +
           ini.text();
}

std::string g_lastSaved;  // what the file holds now
int g_iniBad;             // values in it ViceMenu could not read

constexpr size_t kMaxIni = 8u << 20;
vm::FirstRead g_firstRead;  // nothing is saved before it knows what the file holds
ULONGLONG g_nextFirstRead;

bool readSettingsFile(std::string* text) {
    std::string why;
    return vm::readWhole(besideMe(L"ViceMenu.ini"), text, kMaxIni, 1, &why) == vm::FileRead::Read;
}

// The settings from TEXT, the whole of ViceMenu.ini as read (at start, and again when it changed on disk).
void applySettings(const std::string& text) {
    g_lastSaved = text;
    vm::Ini ini = vm::Ini::parse(text);
    int bad = ini.bad;
    auto badIf = [&](const std::string* v, bool ok) { if (v && !ok) bad++; };
    loadLanguages();
    if (const std::string* v = ini.get("menu", "language")) {
        int found = _stricmp(v->c_str(), "auto") == 0 ? 0 : _stricmp(v->c_str(), "en") == 0 ? 1 : -1;
        for (size_t i = 0; i < g_langs.size(); i++)
            if (_stricmp(v->c_str(), g_langs[i].code.c_str()) == 0) found = static_cast<int>(i) + 2;
        badIf(v, found >= 0);
        if (found >= 0) g_langChoice = found;
    }
    g_luaMemory.read(ini, &bad);
    g_lua.setMemoryCap(static_cast<size_t>(g_luaMemory.mb) << 20);
    syncUpdateAnswer();  // before any save drops ViceMenu.ini's old checkUpdates: ViceHook takes it over on the first ask
    for (auto& f : savedFields()) {
        const std::string* v = ini.get("menu", f.key);
        if (f.b) {
            badIf(v, vm::boolOr(v, true) == vm::boolOr(v, false));
            *f.b = vm::boolOr(v, *f.b);
        } else {
            badIf(v, vm::choiceOr(v, f.n, -1) >= 0);
            *f.i = vm::choiceOr(v, f.n, *f.i);
        }
    }
    g_places = vm::readPlaces(ini, &bad);  // [teleports], or a 0.7 ini's [positions] p1..p3
    g_loadouts = vm::readLoadouts(ini, &bad);
    g_bind.read(ini, &bad);
    for (auto& h : g_bind.hot) h.id = vm::upgradeHotkeyId(h.id);  // 0.7's "Go to position 1" is now Position 1's
    g_favs = vm::keyList(ini.get("spawn", "favourites"), kMaxFavs);
    g_favItems = vm::splitNames(ini.get("favourites", "items"), kMaxFavItems);
    g_savedLooks = vm::keyList(ini.get("looks", "saved"), kMaxLooks);
    g_recent = vm::keyList(ini.get("spawn", "recent"), kMaxRecent);
    g_profiles = vm::readProfiles(ini, &bad);
    g_luaOff = vm::splitNames(ini.get("mods", "off"), 64);
    const std::string* told = ini.get("saves", "told");
    g_savesTold = told ? *told : "";
    g_lua.setOff(g_luaOff);
    g_lua.setAside(modAsideWhy);
    // Up to 0.11 the Time page's three settings were [menu] lines; the time mod keeps them in its store.json now.
    // Moved once, while that file doesn't exist yet: the next save leaves the old lines out.
    const std::string *frozen = ini.get("menu", "clockFrozen"), *sync = ini.get("menu", "clockSync"),
                      *scale = ini.get("menu", "timeScale");
    const std::wstring timeStore = besideMe(L"scripts\\time\\store.json");
    if ((frozen || sync || scale) && GetFileAttributesW(timeStore.c_str()) == INVALID_FILE_ATTRIBUTES) {
        CreateDirectoryW(besideMe(L"scripts").c_str(), nullptr);
        CreateDirectoryW(besideMe(L"scripts\\time").c_str(), nullptr);
        const int speed = vm::choiceOr(scale, 4, 0) + 1;  // the mod counts its options from 1
        if (FILE* f = _wfopen(timeStore.c_str(), L"wb")) {
            fprintf(f, "{\"frozen\":%s,\"sync\":%s,\"speed\":%d}", vm::boolOr(frozen, false) ? "true" : "false",
                    vm::boolOr(sync, false) ? "true" : "false", speed);
            fclose(f);
        }
    }
    std::vector<GarageCar> garage;  // the file's whole list replaces the one in memory
    for (size_t i = 1; i <= kMaxGarage; i++) {
        const std::string* v = ini.get("garage", "car" + std::to_string(i));
        if (!v) continue;
        GarageCar c{};
        size_t sp = v->find(' ');
        bool ok = vm::parseU64(v->substr(0, sp), &c.key);
        std::string rest = sp == std::string::npos ? "" : v->substr(sp + 1);
        if (const size_t bar = rest.find(" | "); bar != std::string::npos) {  // every part it had, in hex
            for (size_t at = bar + 3; at < rest.size();) {
                const size_t end = std::min(rest.find(',', at), rest.size());
                const std::string hex = rest.substr(at, end - at);
                char* stop = nullptr;
                const unsigned long part = strtoul(hex.c_str(), &stop, 16);
                if (!hex.empty() && !*stop && c.parts.size() < 2048) c.parts.push_back(static_cast<uint32_t>(part));
                at = end + 1;
            }
            rest.resize(bar);
        }
        for (int s = 0, at = 0; s < kLookSlots; s++) {  // a missing or bad look is "not set"
            int n = 0, used = 0;
            c.look[s] = -1;
            if (sscanf(rest.c_str() + at, "%d%n", &n, &used) == 1) {
                at += used;
                if (n >= 0 && n < kLooks[s].count) c.look[s] = n;
            }
        }
        badIf(v, ok);
        if (ok) garage.push_back(c);
    }
    g_garage = garage;
    g_iniBad = bad;
}

// At start. No file is a first start: every default. One that is there but can't be read is tried for 3 s, with the
// game running on; after that ViceMenu starts with the defaults and lateSettings() keeps trying.
void loadSettings() {
    std::string text, why;
    for (int i = 0; i < 30 && !g_firstRead.known; i++) {
        if (i) WAIT(100);
        if (g_firstRead.look(besideMe(L"ViceMenu.ini"), &text, kMaxIni, &why)) applySettings(text);
    }
    if (g_firstRead.tell())
        logLine(("ViceMenu: ViceMenu.ini could not be read (" + why +
                 "): the settings are at their defaults, and none are saved until it can be read").c_str());
}

ULONGLONG g_nextSave;
bool g_saveFailed;

void saveSettings(bool now) {
    if (!g_firstRead.known) return;  // it would write the defaults over settings not read yet
    if (!now && GetTickCount64() < g_nextSave) return;
    g_nextSave = GetTickCount64() + 2000;
    std::string t = settingsText();
    if (t == g_lastSaved) return;
    const bool ok = vm::writeWhole(besideMe(L"ViceMenu.ini"), t, 1);
    g_lastSaved = t;  // also after a failure: don't try again on every pass; the next change tries again
    if (ok) return;
    if (!g_saveFailed) logLine("ViceMenu: ViceMenu.ini could not be written (Windows error); settings are not kept");
    g_saveFailed = true;
}

// Runs CHANGE, then acts on every toggle and choice it changed as if it had been set in the menu (onToggle, onChoice):
// the file read again, or a profile used.
void actOnChanges(const std::function<void()>& change) {
    std::vector<std::pair<const Item*, int>> before;
    for (const Page& p : g_pages)
        for (const Item& it : p.items) {
            if (it.flag && it.onToggle) before.emplace_back(&it, *it.flag ? 1 : 0);
            else if (it.value && it.onChoice) before.emplace_back(&it, *it.value);
        }
    change();
    for (auto& [it, was] : before) {
        if (it->flag && (*it->flag ? 1 : 0) != was) it->onToggle(*it->flag);
        else if (it->value && *it->value != was) it->onChoice(*it->value);
    }
    g_dirtyPages = true;
}

// Every saved setting as [menu] writes it, and back (a key not in VALUES keeps its value), acted on at once.
std::map<std::string, std::string> fieldValues() {
    std::map<std::string, std::string> v;
    for (auto& f : savedFields()) v[f.key] = f.b ? (*f.b ? "1" : "0") : std::to_string(*f.i);
    return v;
}
void setFields(const std::map<std::string, std::string>& values) {
    actOnChanges([&] {
        for (auto& f : savedFields()) {
            auto it = values.find(f.key);
            if (it == values.end()) continue;
            if (f.b) *f.b = vm::boolOr(&it->second, *f.b);
            else *f.i = vm::choiceOr(&it->second, f.n, *f.i);
        }
    });
}
void useProfile(const std::string& name) {
    for (const vm::Profile& p : g_profiles)
        if (p.name == name) return setFields(p.values), notifyf("Profile %s in use", name.c_str());
    notifyf("No profile %s", name.c_str());
}
void settingsOff() {  // every saved toggle off; choices stay
    actOnChanges([] {
        for (auto& f : savedFields())
            if (f.b) *f.b = false;
    });
}
void settingsReset() {  // every saved setting as a first start has it
    const auto keep = S;
    const int rain = g_rain, wind = g_wind;
    S = decltype(S){};
    g_rain = g_wind = 0;
    const auto defaults = fieldValues();
    S = keep, g_rain = rain, g_wind = wind;
    setFields(defaults);
}

// ViceMenu.ini changed by something else while the game runs (a mod manager, or by hand): read it again and act on
// what changed, as if it had been set in the menu. Looked at twice a second; a file ViceMenu wrote itself is skipped.
ULONGLONG g_nextWatch;
vm::FileWatch g_watch;

// ViceMenu.ini could not be read at start: looked at twice a second until it can be, then used as at start. RESTORED:
// the player is in the world and applyRestored() has run, so what the file changes is acted on here.
void lateSettings(bool restored) {
    if (g_firstRead.known || GetTickCount64() < g_nextFirstRead) return;
    g_nextFirstRead = GetTickCount64() + 500;
    std::string text, why;
    if (g_firstRead.look(besideMe(L"ViceMenu.ini"), &text, kMaxIni, &why)) {
        if (restored) actOnChanges([&] { applySettings(text); });
        else applySettings(text);
        g_rebuildAll = g_dirtyPages = true;
        if (!g_luaOff.empty()) g_luaReload = true;  // the mods it switches off were loaded without it
    }
    if (g_firstRead.known) logLine("ViceMenu: ViceMenu.ini can be read now: its settings are in use, and changes are saved again");
}

void watchSettings() {
    if (!g_firstRead.known) return;  // lateSettings() has it
    if (GetTickCount64() < g_nextWatch) return;
    g_nextWatch = GetTickCount64() + 500;
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(besideMe(L"ViceMenu.ini").c_str(), GetFileExInfoStandard, &a)) return;
    const uint64_t now = (static_cast<uint64_t>(a.ftLastWriteTime.dwHighDateTime) << 32) | a.ftLastWriteTime.dwLowDateTime;
    if (!g_watch.moved(now)) return;
    std::string text;
    if (!readSettingsFile(&text) || text.empty()) {
        g_watch.retry();  // in use, or caught as it was rewritten: look again next time
        return;
    }
    if (!vm::FileWatch::changed(text, g_lastSaved)) return;
    const int lang = g_langChoice;
    // shortcut: an outside write wins over a menu change made in the 2 s before it that isn't saved yet; a key-by-key
    // merge with g_lastSaved would keep both.
    actOnChanges([&] { applySettings(text); });
    if (g_langChoice != lang) g_rebuildAll = true;
    g_dirtyPages = true;
    logLine("ViceMenu: ViceMenu.ini changed on disk, read again");
}

// Restored toggles and choices that act when set (clock freeze, gravity, rain, wind, ...): once the player exists.
void applyRestored() {
    for (int pg : {PLAYER_P, WEAPONS_P, VEHICLE_P, TELEPORT_P, WEATHER_P, WORLD_P})  // the time mod restores its own
        for (auto& it : g_pages[pg].items) {
            if (it.flag && *it.flag && it.onToggle) it.onToggle(true);
            if (it.value && *it.value && it.onChoice) it.onChoice(*it.value);
        }
}

// ---------------------------------------------------------------------------
// Update check: off unless turned on; then one HTTPS request per launch to GitHub's latest-release API (no data
// sent but the request itself and the User-Agent "ViceHook"). shortcut: a hot reload while the request runs would
// unload this code under the thread; the 5 s timeouts keep that window short.
// ---------------------------------------------------------------------------
// B34: the update check is ViceHook's (updatesState and the rest, docs/PLUGINS.md "Update check"): the answer is in
// ViceHook.ini, ViceHook asks GitHub once per start when it is yes and shows the notices itself. ViceMenu asks the
// question, keeps a toggle in Misc and shows what was found on its Updates page. With a ViceHook older than that there
// is no check, so the question isn't asked.
void syncUpdateAnswer() {
    static auto state = hookProc<decltype(::updatesState)>("updatesState");
    g_updateAnswer = state ? state() : 0;
    g_checkUpdates = g_updateAnswer == 1;
}
void setUpdateAnswer(bool yes) {
    static auto answer = hookProc<decltype(::updatesAnswer)>("updatesAnswer");
    static auto check = hookProc<decltype(::updatesCheck)>("updatesCheck");
    if (answer) answer(yes ? TRUE : FALSE);
    g_updateAnswer = yes, g_checkUpdates = yes;
    if (yes && check) check();  // a yes later than the start's own pass: one now
}
// Updates: what ViceHook's last pass found, ViceHook first, then each plugin whose manifest names its releases; a newer
// one with its release file and that file's SHA-256 to check it by. Nothing is downloaded.
void buildUpdates() {
    static auto status = hookProc<decltype(::updatesStatus)>("updatesStatus");
    static auto list = hookProc<decltype(::updatesList)>("updatesList");
    Page& p = g_pages[UPDATES_P];
    p.title = tr("Updates");
    p.items.clear();
    if (!status || !list) return p.items.push_back(info("This ViceHook has no update check"));
    if (g_updateAnswer != 1) {
        p.items.push_back(info("The update check is off: nothing goes online"));
        p.items.push_back(info("Misc turns it on"));
        return;
    }
    int requests = 0;
    const int st = status(&requests);
    if (st != 2) return p.items.push_back(info("Asking GitHub..."));
    std::vector<VhUpdate> found(static_cast<size_t>(std::max(0, list(nullptr, 0))));
    found.resize(static_cast<size_t>(std::max(0, list(found.data(), static_cast<int>(found.size())))));
    for (const VhUpdate& u : found) {
        if (!u.answered) {
            p.items.push_back(info(trf("%s: no answer from GitHub", u.name)));
        } else if (!u.newer) {
            p.items.push_back(info(trf("%s %s is the latest", u.name, u.current)));
        } else {
            p.items.push_back(info(trf("%s %s is out (this is %s)", u.name, u.latest, u.current)));
            if (u.file[0]) p.items.push_back(info(std::string("  ") + u.file));
            if (strlen(u.sha256) == 64) {
                p.items.push_back(info(std::string("  sha256 ") + std::string(u.sha256, 32)));
                p.items.push_back(info(std::string("         ") + (u.sha256 + 32)));
            }
            if (u.url[0]) p.items.push_back(info(std::string("  ") + u.url));
        }
    }
    p.items.push_back(action("Check now", [] {
        static auto check = hookProc<decltype(::updatesCheck)>("updatesCheck");
        if (check && check()) notify("Asking GitHub for updates");
        else notify("Not now: a check ran under a minute ago");
    }));
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------
volatile LONG g_pressed[K_COUNT];
void forgetPresses() {
    for (auto& p : g_pressed) InterlockedExchange(&p, 0);
}

// What Enter does on a row: open its page, switch its toggle, run its action, or tell its choice again.
void useItem(Item& it) {
    if (it.page >= 0) g_stack.push_back(it.page);
    else if (it.flag) {
        *it.flag = !*it.flag;
        if (it.onToggle) it.onToggle(*it.flag);
    } else if (it.action) {
        it.action();
        // Presses made while it ran (a long one hides the menu and frees the pad) don't count: they re-ran it (#18).
        for (auto& p : g_pressed) InterlockedExchange(&p, 0);
    } else if (it.value && it.onChoice) it.onChoice(*it.value);
}
volatile LONG g_held[K_COUNT];
std::vector<vm::Hotkey> g_hotPressed;  // keys pressed while the menu was closed (vk, mods, pad): run at the next input pass
int g_mods;     // Ctrl, Shift and Alt held (vm::CH_)
int g_padHeld;  // pad buttons held (vm::padBit)
std::set<int> g_menuDown;       // keys the menu kept from the game, still down: kept until let go, menu closed or not
bool g_numLock = true;          // read at start, then followed from the keys seen (Num 5 with NumLock off is VK_CLEAR)
bool g_asked;                   // the update question was put this run

Key padKey(DWORD vk) {
    switch (vk) {
        case VK_GAMEPAD_DPAD_UP: return K_UP;
        case VK_GAMEPAD_DPAD_DOWN: return K_DOWN;
        case VK_GAMEPAD_DPAD_LEFT: return K_LEFT;
        case VK_GAMEPAD_DPAD_RIGHT: return K_RIGHT;
        case VK_GAMEPAD_A: return K_SELECT;
        case VK_GAMEPAD_B: return K_BACK;
        case VK_GAMEPAD_Y: return K_FAV;
        default: return K_NONE;
    }
}

bool g_rbHeld;

bool searching() { return g_open && g_stack.back() == SEARCH_P; }
bool naming() { return g_open && g_stack.back() == NAME_P; }
bool g_shift;

void noteNumLock(DWORD vk) {
    if (vk == VK_NUMLOCK) g_numLock = !g_numLock;
    else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) g_numLock = true;
    else if (vk == VK_CLEAR) g_numLock = false;
}

// A key down while a menu key or hotkey is being set.
void captureKey(DWORD vk) {
    // A hotkey takes a pad combo: two or more buttons held (B alone cancels, as Esc).
    const bool combo = !g_capture.id.empty() && vm::bitCount(g_padHeld) >= 2 && vm::padBit(static_cast<int>(vk));
    if (vk == VK_ESCAPE || (vk == VK_GAMEPAD_B && g_padHeld == vm::padBit(VK_GAMEPAD_B))) {
        g_capture.active = false;
        return notify("Not changed");
    }
    if (g_capture.hook >= 0) return captureHookKey(vk);
    if (!combo && (vk <= VK_XBUTTON2 || (vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT))) return;  // mouse, pad
    switch (vk) {  // Ctrl, Shift and Alt: held for the key that comes next
        case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LSHIFT: case VK_RSHIFT: case VK_LCONTROL: case VK_RCONTROL:
        case VK_LMENU: case VK_RMENU:
            return;
    }
    int set = combo || vk == VK_DELETE ? 0 : static_cast<int>(vk);  // Delete clears a second key or removes a hotkey
    const int mods = g_capture.id.empty() || combo ? 0 : g_mods, pad = combo ? g_padHeld : 0;
    const vm::Hotkey keys{set, "", mods, pad};
    std::string why;
    bool ok = g_capture.id.empty() ? g_bind.setMenuKey(g_capture.k, g_capture.slot, set, &why)
                                   : g_bind.setHotkey(g_capture.id, set, &why, mods, pad);
    if (!ok) return notifyf("%s: %s; press another key (Esc cancels)", vm::chordName(keys, true).c_str(), why.c_str());
    g_capture.active = false;
    g_dirtyPages = true;
    if (g_capture.id.empty()) notifyf("%s: %s", g_capture.label.c_str(), keyName(set).c_str());
    else if (set || pad) notifyf("Hotkey %s: %s", vm::chordName(keys, true).c_str(), g_capture.label.c_str());
    else notifyf("%s: hotkey removed", g_capture.label.c_str());
}

LONG g_keyUps[256];  // key-ups seen here, per key: the self-test's press() waits for its key's
// B30: while open the menu is an input owner, pushed when it opens and popped when it closes (ViceHook 0.20.0 and
// older have no stack: the menu always has input there). Under another owner (another menu or a Lua mod's window opened
// over it) it neither acts on keys nor keeps them from the game; it still draws.
// The name page a mod asked for (vh.ask_text) is an owner of its own, pushed over whoever asked: a mod's window that
// holds input itself would else keep the keys from the page.
int g_inputOwner = 0, g_nameOwner = 0;
bool askPage() { return naming() && g_nameFor == NAME_LUA; }
bool menuHasInput() {
    static auto isTop = hookProc<decltype(::inputOwnerIsTop)>("inputOwnerIsTop");
    return !g_inputOwner || !isTop || isTop(g_inputOwner) || (g_nameOwner && isTop(g_nameOwner));
}
void syncInputOwner() {
    static auto push = hookProc<decltype(::inputOwnerPush)>("inputOwnerPush");
    static auto pop = hookProc<decltype(::inputOwnerPop)>("inputOwnerPop");
    if (!push || !pop) return;
    if (g_open && !g_inputOwner) g_inputOwner = push(g_module, "ViceMenu", VH_BLOCK_PAD_NAV);
    else if (!g_open && g_inputOwner) pop(g_inputOwner), g_inputOwner = 0;
    if (askPage() && !g_nameOwner) g_nameOwner = push(g_module, "ViceMenu name page", VH_BLOCK_PAD_NAV);
    else if (!askPage() && g_nameOwner) pop(g_nameOwner), g_nameOwner = 0;
}

void onKey(DWORD vk, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (isUpNow && vk < 256) InterlockedIncrement(&g_keyUps[vk]);
    const bool mine = menuHasInput();
    // Lua mods see every key (vh.key_down); vh.on_key only those the menu isn't using.
    g_lua.key(static_cast<int>(vk), !isUpNow, mine && (g_open || g_capture.active || searching() || naming()));
    if (!isUpNow && !mine) return;  // another owner is over the menu: its keys aren't the menu's
    if (vk == VK_GAMEPAD_RIGHT_SHOULDER) g_rbHeld = !isUpNow;
    if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) g_shift = !isUpNow;
    int v = static_cast<int>(vk);
    const int mod = vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ? vm::CH_CTRL
                    : vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT    ? vm::CH_SHIFT
                    : vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU       ? vm::CH_ALT
                                                                              : 0;
    g_mods = isUpNow ? g_mods & ~mod : g_mods | mod;
    g_padHeld = isUpNow ? g_padHeld & ~vm::padBit(v) : g_padHeld | vm::padBit(v);
    if (isUpNow) {
        g_menuDown.erase(v);
        if (Key k = g_bind.menuKey(v) ? g_bind.menuKey(v) : padKey(vk)) g_held[k] = 0;
        return;
    }
    noteNumLock(vk);
    if (g_capture.active) return captureKey(vk);
    if (searching()) {  // typing into the search field
        if (vk == VK_BACK && !g_query.empty()) {
            g_query.pop_back();
            g_dirtyPages = g_queryChanged = true;
            return;
        }
        if (char c = vm::searchChar(static_cast<int>(vk))) {
            if (g_query.size() < 40) g_query += c;
            g_dirtyPages = g_queryChanged = true;
            return;
        }
    }
    if (naming()) {  // typing a name
        if (vk == VK_BACK && !g_name.empty()) {
            g_name.pop_back();
            g_dirtyPages = true;
            return;
        }
        if (char c = vm::nameChar(static_cast<int>(vk), g_shift)) {
            if (g_name.size() < vm::kMaxName) g_name += c;
            g_dirtyPages = true;
            return;
        }
    }
    if (!g_open && vm::padBit(v) && vm::bitCount(g_padHeld) >= 2 && g_bind.hotkey(0, 0, g_padHeld))  // a pad combo
        return g_hotPressed.push_back({0, "", 0, g_padHeld});
    Route r = route(g_bind, v, g_open, g_mods);
    if (r.keepFromGame) g_menuDown.insert(v);
    if (r.hot) return g_hotPressed.push_back({v, "", g_mods});
    if (!g_open && r.menuKey == K_NONE && g_lua.bound(v)) return g_hotPressed.push_back({v, ""});  // a Lua mod's key
    Key k = r.menuKey ? r.menuKey : padKey(vk);
    if (k == K_RIGHT && vk == VK_GAMEPAD_DPAD_RIGHT && g_rbHeld) k = K_OPEN;  // RB + d-pad right
    if (k == K_NONE) return;
    g_held[k] = 1;
    InterlockedIncrement(&g_pressed[k]);
}

void stepItem(Item& it, int dir);
// Keys pressed with the menu closed: the hotkey on them that works now (on foot or in a vehicle), else a Lua mod's.
void runHotkey(const vm::Hotkey& keys) {
    if (!g_bind.match(keys.vk, keys.mods, keys.pad, -1)) {
        if (!keys.pad) g_lua.hotkey(keys.vk);
        return;
    }
    const Ped me = PLAYER::PLAYER_PED_ID();
    const Hotkey* h = g_bind.match(keys.vk, keys.mods, keys.pad, PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) ? 2 : 1);
    if (!h) return;  // it works only in a vehicle, or only on foot
    Item* it = findItem(h->id);
    if (!it) return notifyf("Hotkey %s: no menu item \"%s\"", vm::chordName(*h, true).c_str(), h->id.c_str());
    if (it->page >= 0) {  // a page: the menu opens on it
        g_open = true;
        g_stack = {0, it->page};
        return;
    }
    if (it->value || it->onStep) {  // a choice: its next option; a stepper: one step
        stepItem(*it, 1);
        if (it->value) notifyText(it->label + ": " + it->options[*it->value], h->id + ": " + std::to_string(*it->value));
        return;
    }
    if (!it->flag) return it->action();
    *it->flag = !*it->flag;
    if (it->onToggle) it->onToggle(*it->flag);
    notifyText(it->label + ": " + tr(*it->flag ? "ON" : "OFF"), h->id + (*it->flag ? ": ON" : ": OFF"));
}

ULONGLONG g_repeatAt[K_COUNT];
bool take(Key k) {
    if (InterlockedExchange(&g_pressed[k], 0)) {
        g_repeatAt[k] = GetTickCount64() + 350;
        return true;
    }
    // Auto-repeat for held navigation keys.
    if (g_held[k] && k >= K_UP && k <= K_RIGHT && GetTickCount64() >= g_repeatAt[k]) {
        g_repeatAt[k] = GetTickCount64() + 70;
        return true;
    }
    return false;
}

// Back out of the page on top. The name page of a mod's vh.ask_text closes with no answer: the host is told.
void popPage() {
    if (g_stack.back() == NAME_P && g_nameFor == NAME_LUA) g_lua.askClosed();
    g_stack.pop_back();
}

bool g_askOpened;  // the menu was closed when a mod's vh.ask_text opened it
// The menu closes again with the page it was opened for: the question before a model change, or the name page, where F4
// or a name asked for by the menu itself ends that.
void closeAfterAsk() {
    if (!g_open && !g_stack.empty() && g_stack.back() == MODEL_ASK_P) g_stack.pop_back();  // F4 is a No as well
    if (std::find(g_stack.begin(), g_stack.end(), MODEL_ASK_P) == g_stack.end()) {
        g_modelAskThen = nullptr;
        if (g_modelAskOpened && g_open) g_open = false, saveSettings(true);
        g_modelAskOpened = false;
    }
    if (!g_askOpened) return;
    const bool page = std::find(g_stack.begin(), g_stack.end(), NAME_P) != g_stack.end();
    if (!g_open || (page && g_nameFor != NAME_LUA)) g_askOpened = false;
    else if (!page && !g_lua.askWaiting()) g_askOpened = false, g_open = false, saveSettings(true);
}

// Pages are only built again here, before any item is used: never from inside an item's own callback.
void refreshPages() {
    if (g_rebuildAll) {
        g_rebuildAll = false;
        rebuildAll();
    }
    // Keys in use: plugins and Lua mods claim keys at any time, so the page is built again each second it's shown
    static ULONGLONG keysAt = 0;
    if (g_open && !g_stack.empty() && g_stack.back() == KEYSINUSE_P && GetTickCount64() - keysAt > 1000) {
        keysAt = GetTickCount64();
        buildKeysInUse();
        clampCursors();
    }
    // Updates: ViceHook's pass may finish while it's shown, so the page is built again each second, as Keys in use
    static ULONGLONG updatesAt = 0;
    if (g_open && !g_stack.empty() && g_stack.back() == UPDATES_P && GetTickCount64() - updatesAt > 1000) {
        updatesAt = GetTickCount64();
        buildUpdates();
        clampCursors();
    }
    // Add-on models: the game's list, looked at each second while the menu is open (B73)
    for (AddonPage& p : g_addonPages)
        if (g_open && addonModels(p.kind) != p.models) p.models = addonModels(p.kind), g_dirtyPages = true;
    refreshSaves();
    if (g_dirtyPages) {
        g_dirtyPages = false;
        buildDynamic();
        clampCursors();
        if (g_queryChanged) g_cursor[SEARCH_P] = g_pages[SEARCH_P].items.size() > 1 ? 1 : 0;
        g_queryChanged = false;
    }
    if (g_offersDirty) {
        g_offersDirty = false;
        buildOffers();
        clampCursors();
    }
    if (g_lua.takeDirty()) {
        buildMods();
        clampCursors();
    }
    {   // Mods and its pages: built again each second while one is shown (time per frame, new zips, plugins)
        static ULONGLONG next;
        const int top = g_stack.back();
        const bool here = g_open && (top == MODLIST_P || top == MODZIP_P ||
                                     std::find(g_modListSlots.begin(), g_modListSlots.end(), top) != g_modListSlots.end());
        if (here && GetTickCount64() >= next) {
            next = GetTickCount64() + 1000;
            buildModList();
            clampCursors();
        }
    }
    static auto registryVersion = hookProc<decltype(::menuRegistryVersion)>("menuRegistryVersion");
    static auto takeOpen = hookProc<decltype(::menuTakeOpen)>("menuTakeOpen");
    if (registryVersion && registryVersion() != g_pluginVersion) {
        g_pluginVersion = registryVersion();
        buildPlugins();
        g_cursor.resize(g_pages.size(), 0);
        clampCursors();
    }
    if (const int asked = takeOpen ? takeOpen() : 0; asked && g_pluginSlot.count(asked)) {
        if (g_stack.back() != g_pluginSlot[asked]) g_stack.push_back(g_pluginSlot[asked]);
        g_open = true;
    }
    size_t mi, pi;
    if (g_lua.takeOpen(&mi, &pi) && mi < g_lua.mods().size() && pi < g_lua.mods()[mi]->pages.size()) {
        int at = g_lua.mods()[mi]->pages[pi].menu;
        if (at >= 0 && g_stack.back() != at) g_stack.push_back(at);
        g_open = true;
    }
    if (g_lua.takeBack() && g_stack.size() > 1) popPage();
    // The mod that asked was reloaded or switched off: nobody is left to give the name to
    if (g_stack.back() == NAME_P && g_nameFor == NAME_LUA && !g_lua.askWaiting()) g_stack.pop_back();
    std::string title, start;
    if (g_lua.takeAsk(&title, &start)) {
        g_nameTitle = title;
        if (!g_open) g_askOpened = true;
        g_open = true;
        startNaming(NAME_LUA, start);
        for (auto& p : g_pressed) InterlockedExchange(&p, 0);  // the press that opened it is not one on Save
    }
}

// Left and Right on a row: a stepper's step, a choice's next or last option
void stepItem(Item& it, int dir) {
    if (dir && it.onStep) it.onStep(dir);
    if (dir && it.value) {
        int m = static_cast<int>(it.options.size());
        *it.value = ((*it.value + dir) % m + m) % m;
        if (it.onChoice) it.onChoice(*it.value);
    }
}
void goBack() {
    if (g_stack.size() > 1) popPage();
    else g_open = false, saveSettings(true);
}
std::map<int, int> g_firstRow;  // page -> the row the mouse scrolled to show first (none: the cursor centred)
void mouseMenu();  // below, with the menu's layout

void handleInput() {
    refreshPages();
    std::vector<vm::Hotkey> hot;
    hot.swap(g_hotPressed);
    if (!g_open)
        for (const vm::Hotkey& keys : hot) runHotkey(keys);
    if (take(K_OPEN)) {
        g_open = !g_open;
        if (!g_open) saveSettings(true);
        else if (g_updateAnswer < 0 && !g_asked) {  // asked once a run, until answered (then it is in the ini)
            g_asked = true;
            g_stack.push_back(ASK_P);
            g_cursor[ASK_P] = 0;
        }
    }
    if (!g_open) {  // presses made while closed (the d-pad is in use by the game) don't count later
        for (auto& p : g_pressed) InterlockedExchange(&p, 0);
        return;
    }
    mouseMenu();  // first: a click can add pages, and that moves them all
    Page& page = g_pages[g_stack.back()];
    int& cur = g_cursor[g_stack.back()];
    int n = static_cast<int>(page.items.size());
    if (take(K_UP)) cur = (cur + n - 1) % n, g_firstRow.erase(g_stack.back());
    if (take(K_DOWN)) cur = (cur + 1) % n, g_firstRow.erase(g_stack.back());
    Item& it = page.items[cur];
    stepItem(it, take(K_RIGHT) ? 1 : take(K_LEFT) ? -1 : 0);
    if (it.model && take(K_FAV)) {
        bool had = isFav(it.model);
        if (had) g_favs.erase(std::remove(g_favs.begin(), g_favs.end(), it.model), g_favs.end());
        else if (g_favs.size() < kMaxFavs) g_favs.push_back(it.model);
        notifyf(had ? "Removed %s from favourites" : "Added %s to favourites", it.label.c_str());
        g_dirtyPages = true;
    } else if (favouritable(it) && take(K_FAV)) {
        auto at = std::find(g_favItems.begin(), g_favItems.end(), it.id);
        const bool had = at != g_favItems.end();
        if (had) g_favItems.erase(at);
        else if (g_favItems.size() < kMaxFavItems) g_favItems.push_back(it.id);
        notifyf(had ? "Removed %s from favourites" : "Added %s to favourites", tr(it.id.c_str()));
        g_dirtyPages = true;
    }
    if (take(K_HOTKEY) && hotkeyable(it)) g_capture = {true, K_NONE, 0, it.id, it.label};
    if (take(K_SELECT)) useItem(it);
    if (take(K_BACK)) goBack();
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
// The look (theme.h): Misc's accent and layout, unless ViceMenu.theme beside ViceMenu.asi says otherwise. That file is
// read again when it changes, so a theme is tried without a restart. applyTheme sets these each frame.
vm::Theme g_theme;
uint32_t kSel, kText, kDim, kOn;     // the theme's accent, text, dim and ON colours, for the other drawing here
float X, Y, W, HEAD, ROW, TS;        // the layout: top left, width, header and row height, text size
int kRows;
vm::Layout g_layout = vm::kLayouts[0];  // all of it, fitted to the window's shape
float g_wide = 1;                    // what a width made for a 16:9 window is multiplied by in this one
int g_banner = -1;                   // the theme's banner picture, -1: none
struct ThemeFile {
    vm::FileWatch watch;
    bool have = false;
    vm::Theme theme;
    int layout = -1;
    std::string banner;
} g_themeFile;
ULONGLONG g_themeLook;
// The game window's width / its height, looked up twice a second; the last one while it is minimised, 0 before there is one.
float windowAspect() {
    static float aspect;
    static ULONGLONG next;
    if (GetTickCount64() >= next) {
        next = GetTickCount64() + 500;
        int w = 0, h = 0;
        if (gameWindowSize(&w, &h) && w > 0 && h > 0) aspect = static_cast<float>(w) / h;
    }
    return aspect;
}
void applyTheme() {
    if (GetTickCount64() - g_themeLook >= 1000) {  // the file, once a second
        g_themeLook = GetTickCount64();
        const std::wstring path = besideMe(L"ViceMenu.theme");
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) {
            g_themeFile.have = false, g_themeFile.watch = {};  // no file (any more): Misc's accent and layout
        } else if (g_themeFile.watch.moved(uint64_t(a.ftLastWriteTime.dwHighDateTime) << 32 | a.ftLastWriteTime.dwLowDateTime)) {
            std::string text;
            if (FILE* f = _wfopen(path.c_str(), L"rb")) {
                char b[4096];
                for (size_t got; (got = fread(b, 1, sizeof(b), f)) > 0;) text.append(b, got);
                fclose(f);
            }
            int bad = 0, layout = -1;
            g_themeFile.theme = vm::readTheme(text, &layout, &bad);
            g_themeFile.layout = layout, g_themeFile.have = true;
            char d[96];
            snprintf(d, sizeof(d), "ViceMenu: ViceMenu.theme read (%d lines skipped: not known or not valid)", bad);
            logLine(d);
        }
    }
    if (g_themeFile.have) {
        g_theme = g_themeFile.theme;
    } else {
        g_theme = vm::Theme{};
        const vm::Preset& p = vm::kPresets[std::clamp(S.accent, 0, vm::kPresetCount - 1)];
        g_theme.accent = p.accent, g_theme.header = p.header;
    }
    if (g_theme.banner != g_themeFile.banner) {
        g_themeFile.banner = g_theme.banner;
        g_banner = g_theme.banner.empty() ? -1 : createTexture(narrow(besideMe(std::wstring(g_theme.banner.begin(), g_theme.banner.end()).c_str())).c_str());
    }
    const vm::Layout& chosen = vm::kLayouts[std::clamp(g_themeFile.have && g_themeFile.layout >= 0 ? g_themeFile.layout : S.layout, 0, vm::kLayoutCount - 1)];
    const vm::Layout& l = g_layout = vm::fitLayout(chosen, windowAspect());
    g_wide = vm::widthScale(windowAspect());
    X = l.x, Y = l.y, W = l.w, HEAD = l.head, ROW = l.row, TS = l.ts, kRows = l.rows;
    kSel = g_theme.accent, kText = g_theme.text, kDim = g_theme.dim, kOn = g_theme.on;
}

// The mouse on the open menu: the row under it is highlighted, a click uses it (on a choice or stepper: the next option,
// or drag left and right through them), the wheel scrolls (on a page that fits, it moves the cursor), a right click goes back. Clicks and the wheel over the menu
// are kept from the game.
struct MouseMenu {
    uint32_t buttons = 0;
    int32_t wheel = 0;
    float x = -1, y = -1, dragX = 0;
    int dragRow = -1, dragPage = -1;
    bool dragged = false;
    bool pointer = false;  // a layer holds the cursor (larp's keyboard and mouse): the menu draws ViceHook's pointer
} g_mm;
void mouseMenu() {
    applyTheme();
    // Under a layer that pins the hidden cursor for its camera, the open menu takes the mouse: ViceHook keeps its moves
    // from the game (the camera stops) and moves a pointer of the menu's own (owner's choice, 2026-12-17)
    // held: pinned to a box of a few pixels, or hidden (with another window of the game in front, larp's clip lapses
    // but the cursor stays hidden), as ViceHook's hook judges it
    RECT clip{};
    CURSORINFO ci{sizeof(ci)};
    const bool hidden = GetCursorInfo(&ci) && !(ci.flags & CURSOR_SHOWING);
    const bool held = (GetClipCursor(&clip) && clip.right - clip.left <= 4 && clip.bottom - clip.top <= 4) || hidden;
    if (held) blockGameInput(VH_BLOCK_MOUSE_POINTER);
    VhMouse m{};
    m.size = sizeof(m);
    const bool have = getMouseState(&m) != FALSE;
    g_mm.pointer = held && have;
    {   // the log: what the mouse looks like to the open menu, when that changes (M3 under larp, 2026-12-17)
        static int said = -1;
        const int now = held | have << 1 | (m.inside ? 4 : 0);
        if (now != said) {
            said = now;
            HWND fg = GetForegroundWindow();
            DWORD pid = 0;
            GetWindowThreadProcessId(fg, &pid);
            char cls[64] = "";
            GetClassNameA(fg, cls, sizeof(cls));
            POINT c{};
            GetCursorPos(&c);
            char l[300];
            snprintf(l, sizeof(l), "ViceMenu: mouse: clip %ld %ld to %ld %ld, cursor %ld %ld (hidden %d), held %d; state %d at %.3f %.3f, inside %d; in front: %s (ours %d)",
                     clip.left, clip.top, clip.right, clip.bottom, c.x, c.y, hidden, held, have, m.x, m.y, m.inside, cls, pid == GetCurrentProcessId());
            logLine(l);
        }
    }
    const uint32_t pressed = m.buttons & ~g_mm.buttons, released = g_mm.buttons & ~m.buttons;
    const int notches = (m.wheel - g_mm.wheel) / WHEEL_DELTA;
    g_mm.wheel += notches * WHEEL_DELTA;  // a part of a notch waits for the rest
    const bool moved = m.x != g_mm.x || m.y != g_mm.y;
    g_mm.buttons = m.buttons, g_mm.x = m.x, g_mm.y = m.y;
    if (!have || !m.inside) return void(g_mm.dragRow = -1);
    const int pg = g_stack.back();
    Page& page = g_pages[pg];
    const int n = static_cast<int>(page.items.size());
    int& cur = g_cursor[pg];
    auto wanted = g_firstRow.find(pg);
    const int first = vm::menuFirstRow(wanted == g_firstRow.end() ? -1 : wanted->second, cur, n, kRows);
    const int shown = std::min(n, kRows);
    const float top = Y + HEAD + ROW;
    const bool over = m.x >= X && m.x <= X + W && m.y >= Y && m.y < top + ROW * shown;
    if (over || g_mm.dragRow >= 0) blockGameInput(VH_BLOCK_MOUSE);
    if (over && notches) {
        int f = first;
        vm::menuWheel(notches, f, cur, n, kRows);
        g_firstRow[pg] = f;
        return;
    }
    const int row = over ? vm::menuRowAt(m.y, top, ROW, first, shown) : -1;
    if (row >= 0 && moved && g_mm.dragRow < 0) g_firstRow[pg] = first, cur = row;
    if ((pressed & 1) && row >= 0) {
        g_firstRow[pg] = first, cur = row;
        Item& it = page.items[row];
        if (it.value || it.onStep) g_mm = {g_mm.buttons, g_mm.wheel, g_mm.x, g_mm.y, m.x, row, pg, false, g_mm.pointer};
        else useItem(it);
        return;
    }
    if (g_mm.dragRow >= 0 && g_mm.dragPage == pg && g_mm.dragRow < n) {
        Item& it = page.items[g_mm.dragRow];
        const float step = 0.015f * g_wide;
        const int steps = static_cast<int>((m.x - g_mm.dragX) / step);
        for (int i = 0; i < std::abs(steps); i++) stepItem(it, steps > 0 ? 1 : -1);
        if (steps) g_mm.dragX += steps * step, g_mm.dragged = true;
        if (released & 1) {
            if (!g_mm.dragged) stepItem(it, 1);
            g_mm.dragRow = -1;
        }
    } else if (released & 1) {
        g_mm.dragRow = -1;
    }
    if ((pressed & 2) && over) goBack();
}

int previewTexture(const vm::Preview& preview) {
    static vm::native::Requests requests;
    const int native = requests.get(preview, [](const char* path) { return createTexture(path); });
    if (native != -1) return native;  // -2 while the overlay opens the store
    // Continue to support the existing optional files on unmapped rows,
    // a missing store, an unsupported codec or a previous ViceHook build.
    static const DWORD attr = GetFileAttributesW(besideMe(L"VicePreviews").c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) return -1;

    static vm::PreviewCache cache;
    return cache.texture(preview, [](const std::string& path) {
        const std::wstring local(path.begin(), path.end());
        const DWORD file = GetFileAttributesW(besideMe(local.c_str()).c_str());
        // A missing optional file is normal. Avoid createTexture's missing-file log.
        if (file == INVALID_FILE_ATTRIBUTES || (file & FILE_ATTRIBUTE_DIRECTORY)) return -1;
        return createTexture(path.c_str());
    });
}

void drawPreview(const Item& row) {
    if (row.preview.kind == vm::Preview::None) return;
    const int id = previewTexture(row.preview);
    if (id < 0) return;

    const float pad = g_layout.pad;
    const float left = X + W * 2 + pad <= 1 ? X + W + pad : X - W - pad;  // beside the menu, on the side with room
    if (left < 0) return;  // a narrow window has room on neither
    const std::string label = row.preview.model ? row.preview.model : row.label;
    const float font = TS * (label.size() > 34 ? 0.65f : label.size() > 26 ? 0.80f : 1.f);
    drawRect(left, Y, W, ROW, g_theme.header);
    drawText(label.c_str(), left + pad, Y + 0.005f, font, kOn, 0);
    drawRect(left, Y + ROW, W, 0.003f, kSel);
    drawImage(id, left, Y + ROW + 0.003f, W, 0.f, 1.f);
}

// The pad's names for its buttons in the key hints: PlayStation's shapes while that pad is the one in use.
const char* padButton(char b) {
    const bool ps = getPadKind() == VH_PAD_PLAYSTATION;
    switch (b) {
        case 'A': return ps ? "\xE2\x9C\x95" : "A";       // a cross
        case 'B': return ps ? "\xE2\x97\x8B" : "B";       // a circle
        case 'Y': return ps ? "\xE2\x96\xB3" : "Y";       // a triangle
        default: return "d-pad";
    }
}

// The highlighted row's help (help.h, by its English name), else a line for its kind; null for a line to read.
// help.h names a row by its English label: a link's id without " (page)".
std::string helpKey(const Item& it) {
    if (!it.en.empty()) return it.en;  // a builder's row, its id kept or cleared
    const size_t n = it.id.size();
    return it.page >= 0 && n > 7 && it.id.compare(n - 7, 7, " (page)") == 0 ? it.id.substr(0, n - 7) : it.id;
}
std::string helpOf(const Item& it) {
    static const std::map<std::string, const char*> table(std::begin(kHelp), std::end(kHelp));
    auto f = table.find(helpKey(it));
    if (f != table.end() && *f->second) return tr(f->second);
    if (it.model) return trf("Enter spawns it. Num * or %s adds it to Favourites.", padButton('Y'));
    if (it.page >= 0) return tr("Enter opens this page.");
    if (it.flag) return tr("Enter turns it on or off.");
    if (it.value || it.onStep) return tr("Left and Right change it.");
    if (it.action) return tr("Enter runs it.");
    return "";
}
int markOf(const Item& it) {
    static const std::map<std::string, int> table(std::begin(kMarks), std::end(kMarks));
    auto f = table.find(helpKey(it));
    return f == table.end() ? 0 : f->second;
}
// TEXT in lines no wider than WIDTH (a fraction of the window) at SIZE, broken after a space, or between two
// characters for a language without spaces; at most MOST lines. Whole when the window's width isn't known yet.
std::vector<std::string> fitLines(const std::string& text, float width, float size, size_t most = 3) {
    std::vector<std::string> lines;
    std::string line;
    size_t space = std::string::npos;  // in LINE: where it can break
    for (size_t i = 0; i < text.size();) {
        size_t n = 1;
        while (i + n < text.size() && (static_cast<unsigned char>(text[i + n]) & 0xC0) == 0x80) n++;  // one character
        std::string next = line + text.substr(i, n);
        if (!line.empty() && getTextWidth(next.c_str(), size) > width && lines.size() + 1 < most) {
            if (space != std::string::npos && text[i] != ' ') {
                lines.push_back(line.substr(0, space));
                line = line.substr(space + 1) + text.substr(i, n);
            } else {
                lines.push_back(line);
                line = text[i] == ' ' ? "" : text.substr(i, n);
            }
            space = std::string::npos;
        } else {
            line = std::move(next);
        }
        if (text[i] == ' ') space = line.size() - 1;
        i += n;
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}
// TEXT in rows that fit the layout in use, at most eight.
std::vector<std::string> rowLines(const std::string& text) {
    if (W <= 0) applyTheme();  // a page made before the menu was first drawn
    return fitLines(text, W - 2 * g_layout.pad, TS, 8);
}

void draw() {
    applyTheme();
    static float laidOut;  // the width the pages' long lines were split for: another one, and they are split again
    if (W != laidOut) laidOut = W, g_dirtyPages = true;
    Page& page = g_pages[g_stack.back()];
    int cur = g_cursor[g_stack.back()];
    int n = static_cast<int>(page.items.size());
    auto wanted = g_firstRow.find(g_stack.back());
    int first = vm::menuFirstRow(wanted == g_firstRow.end() ? -1 : wanted->second, cur, n, kRows);
    int shown = std::min(n, kRows);
    if (cur >= 0 && cur < n) drawPreview(page.items[cur]);

    vm::MenuView view;
    view.title = page.title;
    view.count = std::to_string(cur + 1) + " / " + std::to_string(n);
    for (int i = first; i < first + shown; i++) {
        Item& it = page.items[i];
        vm::MenuRow r;
        r.label = it.label, r.selected = i == cur;
        if (it.page >= 0) r.right = ">";
        else if (it.flag) r.right = *it.flag ? tr("ON") : tr("OFF"), r.on = *it.flag;
        else if (it.value) r.right = "< " + it.options[*it.value] + " >";
        else if (it.onStep) r.right = "< >";
        else if (it.model && isFav(it.model)) r.right = "*", r.on = true;
        if (const Hotkey* hk = it.id.empty() ? nullptr : g_bind.hotkeyFor(it.id))
            r.right = "[" + vm::chordName(*hk, true) + "]" + (r.right.empty() ? "" : "  " + r.right);
        if (const int mark = markOf(it)) r.badge = mark == kMarkNew ? tr("NEW") : tr("EXPERIMENTAL");
        view.rows.push_back(std::move(r));
    }
    // Lines in kOn first (a key to press now, NumLock), then the keys.
    std::vector<std::string> note, foot;
    if (g_capture.active) {
        note.push_back(trf("Press a key for: %s", g_capture.label.c_str()));
        note.push_back(g_capture.hook >= 0                           ? tr("Delete turns it off, Esc cancels")
                       : g_capture.id.empty() && g_capture.slot == 0 ? tr("Esc cancels")
                                                                     : tr("Delete removes it, Esc cancels"));
    }
    if (numLockHint(g_bind, g_numLock)) {
        note.push_back(tr("NumLock is off: the Num keys act as arrows"));
        note.push_back(tr("Turn it on, or use arrows, Enter, Backspace"));
    }
    foot.push_back(trf("%s or %s: move", pairText(K_UP, K_DOWN).c_str(), padButton('D')));
    foot.push_back(trf("%s or %s: change", pairText(K_LEFT, K_RIGHT).c_str(), padButton('D')));
    foot.push_back(trf("%s or %s: select", keysText(K_SELECT).c_str(), padButton('A')));
    foot.push_back(trf("%s or %s: back", keysText(K_BACK).c_str(), padButton('B')));
    if (n && (page.items[cur].model || favouritable(page.items[cur])))
        foot.push_back(trf("%s or %s: favourite", keysText(K_FAV).c_str(), padButton('Y')));
    if (cur >= 0 && cur < n) view.help = fitLines(helpOf(page.items[cur]), W - 2 * g_layout.pad, TS * 0.74f);
    if (cur >= first && cur < first + shown) {  // a text cut to fit its row is whole under the page, before the row's help
        const vm::MenuRow& on = view.rows[cur - first];
        const vm::RowTexts fit = vm::rowTexts(on, g_layout);
        if (fit.label != on.label || fit.right != on.right) {
            const auto whole = fitLines(fit.right == on.right ? on.label : on.label + "  " + on.right, W - 2 * g_layout.pad, TS * 0.74f);
            view.help.insert(view.help.begin(), whole.begin(), whole.end());
        }
    }
    if (n && hotkeyable(page.items[cur])) foot.push_back(trf("%s: set a hotkey", keysText(K_HOTKEY).c_str()));
    view.notes = std::move(note), view.hints = std::move(foot);
    vm::drawMenu(g_theme, g_layout, g_banner, view);
    // The menu's own pointer while a layer holds the cursor (mouseMenu): an arrow, white on a dark edge
    static auto poly = hookProc<decltype(::drawPoly)>("drawPoly");
    if (g_mm.pointer && poly) {
        const float x = g_mm.x, y = g_mm.y;
        const float k = g_wide;
        const float edge[] = {x - 0.002f * k, y - 0.004f, x - 0.002f * k, y + 0.034f, x + 0.019f * k, y + 0.024f};
        const float fill[] = {x, y, x, y + 0.028f, x + 0.015f * k, y + 0.021f};
        poly(edge, 3, 0x000000E0), poly(fill, 3, 0xFFFFFFFF);
    }
}

void drawHud() {
    const float k = S.showCoords || S.showSpeed ? vm::widthScale(windowAspect()) : 1;  // the menu may be closed
    if (S.showCoords) {
        Entity e = mover();
        Vector3 p = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        char b[96];
        snprintf(b, sizeof(b), "X %.1f  Y %.1f  Z %.1f", p.x, p.y, p.z);
        float x = 0.40f, w = 0.20f;
        vm::scaleBox(x, w, k);
        drawRect(x, 0.005f, w, 0.03f, 0x0E1118D0);
        drawText(b, x + w / 2, 0.009f, 0.018f, kText, 1);
    }
    if (S.showSpeed) {
        char b[48];
        snprintf(b, sizeof(b), "%.0f km/h", ENTITY::GET_ENTITY_SPEED(mover()) * 3.6f);
        float x = 0.86f, w = 0.12f;
        vm::scaleBox(x, w, k);
        drawRect(x, 0.86f, w, 0.05f, 0x0E1118D0);
        drawText(b, x + w / 2, 0.866f, 0.030f, kOn, 1);
    }
}

// With ViceMenu.selftest beside the .asi: once in the world, check reads and
// writes by reading them back, open the menu for a while, log PASS/FAIL.
bool selftestAsked() { return GetFileAttributesW(besideMe(L"ViceMenu.selftest").c_str()) != INVALID_FILE_ATTRIBUTES; }
// A word in ViceMenu.selftest runs one part instead of the whole self-test: "garage" the Lua mods and Garage checks
// (0.9.0), "model" Change model and what dying as another model does, "edge" Change model, a story autosave while
// changed, then 20 minutes of watching while the tester drives the story from the console; "guard" Change model,
// then the game's own autosave, which must wait for Back to my own character and then go through; "lua2" the Lua API
// with a test mod, and the C++ template's page (B2); "r5" the ViceMenu 2 rows of R5 (peds, places, weather, animations,
// player, weapons, vehicles, spawner, pictures); "keys" the menu driven by keys through the control pipe, one path per
// page (needs the run script); "pointer" the menu's pointer under larp's held cursor; "noplay" and "noworld" sweeps of
// the scenario and place lists; "hold" no checks, only in the world, for the console and the control pipe. ViceHook's
// own exports are tested without ViceMenu by tests/vhtest.cpp (ViceHookTest.asi, ViceHookTest.selftest). "gamepic" the
// game's own previews (a vehicle, a weapon icon and a rim from the UI texture store, each drawn 2 s). "updates" the
// update check through ViceMenu (B34; with ViceHookTest.asi loaded, Fine.asi and its manifest, and updates-fixture\
// 0x000NULL-vicehook.json in the mods folder: ViceHook answers from that file and goes nowhere online). "camangles" gun
// mode Push and Fly against the way the camera really looks (needs the run script when the camera starts out north).
// "loadreport" the load report on the Mods page (B68; with nodll.asi, old32.asi, broken.asi, newer.asi, off.asi.off and
// the Lua mod badscript in the mods folder).
// "waypoint" the waypoint teleport to a spot inside a hedge, four times (N53).
// "movekey" ViceHook's console and reload keys moved on the Keys page (N55, needs the run script; it reloads the plugins
// once), then in a game started again with [keys] console_key=F9 and reload_key=none, "movedkey".
// "suvparts" the parts of a saved VDPD SUV, one step at a time (N62, #117).
// "savespage" the Save backups page (B69): its list and its question, answered No. It never queues or cancels a restore.
bool selftestOnly(const char* word) {
    bool ok = false;
    return readFileText(besideMe(L"ViceMenu.selftest"), &ok).find(word) != std::string::npos;
}

int g_stPass, g_stFail, g_stAccepted;
// A value the self-test reports without judging it: not counted as a check.
void stInfo(const char* what, const char* detail) {
    char b[1200];
    snprintf(b, sizeof(b), "selftest INFO: %s (%s)", what, detail);
    logLine(b);
}
// T1: a check is "strict" (what it shows is what a player gets) or "accepted: WHY" (passed under a looser rule, and why).
void checkAccepted(const char* what, bool ok, const char* detail, const char* why) {
    char b[1400];
    snprintf(b, sizeof(b), "selftest %s [%s%s]: %s (%s)", ok ? "PASS" : "FAIL", why ? "accepted: " : "strict", why ? why : "",
             what, detail);
    logLine(b);
    (ok ? g_stPass : g_stFail)++;
    if (ok && why) g_stAccepted++;
}
void check(const char* what, bool ok, const char* detail) { checkAccepted(what, ok, detail, nullptr); }

// T1: asks the run script for a picture of the step on screen, "selftest: picture NAME KIND" (KIND overlay: ViceHook's
// overlay through overlayshot; window: the game's own frame by PrintWindow; frame: the frame as presented, through
// frameshot), and waits for shots\NAME.done beside
// ViceMenu.asi, which the script writes once the PNG is saved (tools/shotcheck.py compares it). Without the script
// (no shots\.on) it only logs the line. False when no picture came within 15 s. FRAME, when given, runs each frame
// meanwhile (it draws what the picture is of, and waits a frame), else the self-test just waits.
void menuFrame(bool restored);
std::string shownNow();
// Why the run script didn't take the last picture, when it answered shots\NAME.none (a layer where it can't, e.g. a
// window picture under larp); empty when it took it. A check that needs the picture is then accepted with this reason.
std::string g_shotSkipped;
bool shot(const char* name, const char* kind = "window", const std::function<void()>& frame = nullptr) {
    logLine((std::string("selftest: picture ") + name + " " + kind).c_str());
    if (GetFileAttributesW(besideMe(L"shots\\.on").c_str()) == INVALID_FILE_ATTRIBUTES) return true;
    const std::wstring done = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".done";
    const std::wstring none = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".none";
    g_shotSkipped.clear();
    for (ULONGLONG end = GetTickCount64() + 15000; GetTickCount64() < end;) {
        if (DeleteFileW(done.c_str())) return true;
        if (GetFileAttributesW(none.c_str()) != INVALID_FILE_ATTRIBUTES) {
            bool ok = false;
            g_shotSkipped = readFileText(none, &ok);
            while (!g_shotSkipped.empty() && (g_shotSkipped.back() == '\n' || g_shotSkipped.back() == '\r')) g_shotSkipped.pop_back();
            if (g_shotSkipped.empty()) g_shotSkipped = "the run script took no picture";
            DeleteFileW(none.c_str());
            logLine((std::string("selftest: picture ") + name + ": not taken: " + g_shotSkipped).c_str());
            return false;
        }
        if (frame) frame();
        else WAIT(100);
    }
    logLine((std::string("selftest: picture ") + name + ": none came within 15 s").c_str());
    return false;
}
// M3 under larp's keyboard and mouse (word "pointer", larp runs with LARP_CONTROLS=mnk): one click message posted to
// the game's window, as a player's first click, makes larp pin and hide the cursor for its camera (owner's OK,
// 2026-12-17: a window message, no real input). The open menu must then take the held cursor and draw its pointer at
// the window's centre. The pointer's steps from real moves are checked offline (selftest.exe).
void selftestPointer() {
    struct Find { HWND best = nullptr; long area = 0; } f;
    EnumWindows([](HWND w, LPARAM l) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        char cls[64] = "";
        GetClassNameA(w, cls, sizeof(cls));
        RECT r{};
        auto* f = reinterpret_cast<Find*>(l);
        if (pid == GetCurrentProcessId() && IsWindowVisible(w) && strcmp(cls, "ViceHookOverlay") && strcmp(cls, "ConsoleWindowClass") &&
            GetClientRect(w, &r) && r.right * r.bottom > f->area)
            f->best = w, f->area = r.right * r.bottom;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&f));
    char d[300];
    if (!f.best) return check("mouse: the open menu takes larp's held cursor and draws its pointer", false, "no game window found");
    RECT r{};
    GetClientRect(f.best, &r);
    g_open = true;
    g_stack = {0};
    for (ULONGLONG end = GetTickCount64() + 1000; GetTickCount64() < end; WAIT(0)) menuFrame(false);
    const LPARAM at = MAKELPARAM(r.right / 2, r.bottom / 2);
    PostMessageW(f.best, WM_LBUTTONDOWN, MK_LBUTTON, at);
    PostMessageW(f.best, WM_LBUTTONUP, 0, at);
    for (ULONGLONG end = GetTickCount64() + 3000; GetTickCount64() < end; WAIT(0)) menuFrame(false);
    RECT clip{};
    GetClipCursor(&clip);
    CURSORINFO ci{sizeof(ci)};
    GetCursorInfo(&ci);
    snprintf(d, sizeof(d), "clip %ld %ld to %ld %ld, cursor shown %d; the menu's pointer %d at %.3f %.3f", clip.left, clip.top, clip.right,
             clip.bottom, (ci.flags & CURSOR_SHOWING) != 0, g_mm.pointer, g_mm.x, g_mm.y);
    check("mouse: the open menu takes larp's held cursor and draws its pointer", g_mm.pointer, d);
    shot("pointer-shown", "overlay", [] { menuFrame(false); });
    g_open = false;
    for (int i = 0; i < 10; i++) menuFrame(false), WAIT(0);
}
// The menu open on PAGE for an overlay picture (tests/shots/NAME.json), then as it was.
void stShowPage(const char* name, int page) {
    const bool wasOpen = g_open;
    const std::vector<int> stack = g_stack;
    g_open = true;
    g_stack = {0, page};
    // the menu draws only when its frame runs: run it while it settles and while the picture is taken
    for (ULONGLONG end = GetTickCount64() + 600; GetTickCount64() < end; WAIT(0)) menuFrame(false);
    shot(name, "overlay", [] { menuFrame(false); });
    g_open = wasOpen;
    g_stack = stack;
    WAIT(0);
}
// The load report on the Mods page (B68): each bad mod the run put in the mods folder has its row, its state and its
// reason. Every row and reason is written to the log. A mod that isn't there is the run's setup, and its line says so.
void selftestLoadReport() {
    struct Want { const char *row, *state, *why; };
    static const Want wants[] = {
        {"nodll.asi", "refused", "Needs fixdep.dll"},
        {"old32.asi", "refused", "Is a 32-bit file"},
        {"broken.asi", "refused", "Isn't a complete plugin file"},
        {"newer.asi", "refused", "Needs ViceHook 99.0.0"},
        {"off.asi", "off", ""},
        {"badscript", "error", "main.lua"},
        {"ViceMenu.asi", "ms", ""},  // the control: a plugin that did load
    };
    buildModList();
    int nodll = -1;
    for (const Want& w : wants) {
        std::string label, page;
        int at = -1;
        for (auto& it : g_pages[MODLIST_P].items)
            if (it.page >= 0 && it.label.rfind(w.row, 0) == 0) label = it.label, at = it.page;
        if (at >= 0)
            for (auto& it : g_pages[at].items) page += (page.empty() ? "" : " ") + it.label;
        if (!strcmp(w.row, "nodll.asi")) nodll = at;
        const std::string end = std::string(strcmp(w.state, "ms") ? tr(w.state) : "ms");
        const bool state = label.size() > end.size() && label.compare(label.size() - end.size(), end.size(), end) == 0;
        const std::string what = std::string("load report: ") + w.row + " on the Mods page";
        const std::string d = at < 0 ? "SETUP: it isn't in the mods folder" : label + " | " + page;
        check(what.c_str(), at >= 0 && state && page.find(w.why) != std::string::npos, d.c_str());
    }
    stShowPage("loadreport-mods", MODLIST_P);
    if (nodll >= 0) stShowPage("loadreport-reason", nodll);
}
// The last line: what a compatibility report quotes (docs/COMPAT.md). PART names a partial run.
void selftestDone(const char* part = "") {
    char layer[512] = "", build[128] = "", b[1024];
    getLayerName(layer, sizeof(layer));
    getGameBuildName(build, sizeof(build));
    snprintf(b, sizeof(b), "selftest: done%s%s: %d PASS (%d accepted), %d FAIL; ViceHook %s; game build %u (%s); layer %s",
             *part ? " " : "", part, g_stPass, g_stAccepted, g_stFail, hookBuild().c_str(), getGameVersion(),
             build[0] ? build : "unknown", layer);
    logLine(b);
}

// ---- 0.9.0 self-test: a vehicle's parts read from the game, and the Garage Lua mod (examples/garage, installed in
// scripts\garage) driven through its own menu items, as the menu does when a player selects them.
// Change model refuses while the game saves, and a step can run into an autosave (0.29.1 pass, menu run 2): wait up to
// 10 s for the save to end and ask again.
bool changeModelSteady(const SpawnModel& m) {
    const ULONGLONG start = GetTickCount64();
    bool waited = false, changed = false;
    for (;;) {
        for (; gameSaving() && GetTickCount64() < start + 10000; WAIT(250)) waited = true;
        changed = changeModel(m);
        if (changed || !gameSaving() || GetTickCount64() >= start + 10000) break;
    }
    if (waited) logLine(("selftest: change model waited " + std::to_string(GetTickCount64() - start) + " ms for the game's save").c_str());
    return changed;
}

namespace gt {

std::vector<uint32_t> partsOf(Vehicle v) {
    std::vector<uint32_t> ids(1024);
    int n = v.valid() ? getVehicleParts(v, ids.data(), static_cast<int>(ids.size())) : -1;
    ids.resize(n < 0 ? 0 : std::min<size_t>(n, ids.size()));
    std::sort(ids.begin(), ids.end());
    return ids;
}
std::string hexList(const std::vector<uint32_t>& ids, size_t max = 60) {
    std::string s;
    char b[16];
    for (size_t i = 0; i < ids.size() && i < max; i++) snprintf(b, sizeof(b), "%s%08x", i ? "," : "", ids[i]), s += b;
    if (ids.size() > max) s += ",...";
    return s;
}
// A - B, as sorted lists.
std::vector<uint32_t> minus(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b) {
    std::vector<uint32_t> d;
    std::set_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(d));
    return d;
}
// The garage part's first car, from its spawn to its first paint: a line every 500 ms, and one as soon as it is there or
// gone. In one of four boots it was gone before the paint and nothing said why (0.30.0 pass, 2026-12-22): fallen through
// the street, left behind by a player who moved, or taken away by the game.
struct { Vehicle car; ULONGLONG from, next; bool there; } g_watch;
void watchCar() {
    const ULONGLONG now = GetTickCount64();
    if (!g_watch.from) return;
    const bool there = ENTITY::DOES_ENTITY_EXIST(g_watch.car);
    if (now < g_watch.next && there == g_watch.there) return;
    g_watch.next = now + 500, g_watch.there = there;
    const Vector3 c = there ? ENTITY::GET_ENTITY_COORDS(g_watch.car, FALSE) : Vector3{};
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    char l[300];
    snprintf(l, sizeof(l), "selftest: garage car at %llu ms: there %d, at %.1f %.1f %.1f; player at %.1f %.1f %.1f, in it %d, dead %d, "
             "loaded %d, wanted %d", now - g_watch.from, there, c.x, c.y, c.z, p.x, p.y, p.z, there && sameEntity(myVehicle(), g_watch.car),
             ENTITY::IS_ENTITY_DEAD(me()), ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me()), PLAYER::GET_PLAYER_WANTED_LEVEL(me()));
    logLine(l);
}
// MS of game frames, with the Lua mods' frame functions running; what a mod asks of the menu is dropped.
void pump(int ms) {
    for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end;) {
        watchCar();
        tickWaypointTeleport();
        g_lua.frame();
        std::string t, st;
        size_t a, b;
        g_lua.takeAsk(&t, &st), g_lua.takeOpen(&a, &b), g_lua.takeBack(), g_lua.takeDirty();
        WAIT(0);
    }
}
std::wstring garageFile() { return besideMe(L"scripts\\garage\\garage.txt"); }
std::string garageText() {
    bool ok = false;
    return readFileText(garageFile(), &ok);
}
void writeGarage(const std::string& text) {
    if (FILE* f = _wfopen(garageFile().c_str(), L"wb")) fwrite(text.data(), 1, text.size(), f), fclose(f);
}
long modIndex(const char* folder) {
    auto& mods = g_lua.mods();
    for (size_t i = 0; i < mods.size(); i++)
        if (mods[i]->folder == folder && mods[i]->on) return static_cast<long>(i);
    return -1;
}
// The item of Garage's page PAGE whose label starts with LABEL, or -1.
long itemIndex(long mod, size_t page, const std::string& label) {
    if (mod < 0 || page >= g_lua.mods()[mod]->pages.size()) return -1;
    auto& items = g_lua.mods()[mod]->pages[page].items;
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].label.rfind(label, 0) == 0) return static_cast<long>(i);
    return -1;
}
// Selects it as the menu does (a toggle flips first). False when it isn't there.
bool use(long mod, size_t page, const std::string& label) {
    long i = itemIndex(mod, page, label);
    if (i < 0) {
        logLine(("selftest: Garage has no item \"" + label + "\"").c_str());
        return false;
    }
    lh::Item& it = g_lua.mods()[mod]->pages[page].items[i];
    if (it.kind == lh::Item::TOGGLE) *it.on = !*it.on;
    g_lua.select(g_lua.generation(), mod, page, i);
    pump(100);
    return true;
}
// A part list as Garage writes it: "=" first for a full one, "-" for none, else ids in decimal with commas.
std::vector<uint32_t> listOf(const char* p, bool* full) {
    std::vector<uint32_t> ids;
    *full = *p == '=';
    if (*full) p++;
    for (char* end; *p && *p != '-' && *p != ' '; p = *end == ',' ? end + 1 : end) {
        unsigned long v = strtoul(p, &end, 10);
        if (end == p) break;
        ids.push_back(static_cast<uint32_t>(v));
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}
std::string lineOf(const std::string& text, const char* key, bool newest = false) {
    std::string k = std::string("\n") + key + "=";
    size_t at = newest ? ("\n" + text).rfind(k) : ("\n" + text).find(k);
    if (at == std::string::npos) return "";
    std::string t = "\n" + text;
    return t.substr(at + k.size(), t.find('\n', at + 1) - at - k.size());
}
// The "last=" line's car: model, place, heading and parts.
struct Last { bool ok = false, full = false; uint64_t model = 0; Vector3 at{}; float heading = 0; std::vector<uint32_t> parts; };
Last lastOf(const std::string& text) {
    Last l;
    std::string line = lineOf(text, "last");
    unsigned long long model = 0;
    int n = 0;
    if (line.empty() || sscanf(line.c_str(), "%llx %f %f %f %f %n", &model, &l.at.x, &l.at.y, &l.at.z, &l.heading, &n) != 5 || !n) return l;
    l.model = model, l.ok = true;
    l.parts = listOf(line.c_str() + n, &l.full);
    return l;
}
float dist(Vector3 a, Vector3 b) {
    float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}
// A fixed camera looking at E from OFF (world offset) for MS, for a PrintWindow picture taken when the log says so.
// A picture with the player's own camera (no scripted one): after any fade, with the world around the player loaded.
void pictureHere(const char* name) {
    for (ULONGLONG end = GetTickCount64() + 5000; !CAM::IS_SCREEN_FADED_IN() && GetTickCount64() < end;) pump(100);
    for (ULONGLONG end = GetTickCount64() + 5000; !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me()) && GetTickCount64() < end;)
        STREAMING::REQUEST_COLLISION_AT_COORD(ENTITY::GET_ENTITY_COORDS(me(), FALSE)), pump(100);
    pump(1500);
    char st[220];
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    snprintf(st, sizeof(st), "selftest: picture %s: hour %d, faded in %d, loaded %d, at %.0f %.0f %.0f, gameplay cam %d", name,
             CLOCK::GET_CLOCK_HOURS(), CAM::IS_SCREEN_FADED_IN(), ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me()), at.x, at.y, at.z,
             CAM::IS_GAMEPLAY_CAM_RENDERING());
    logLine(st);
    ::shot(name, "window", [] { pump(1); });
}
// A camera offset 3 m behind E and 1.2 m up, from E's heading: a fixed world offset could put the camera in a wall.
Vector3 behind(Entity e) {
    const Vector3 fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(e);
    return vec(-fw.x * 3.f, -fw.y * 3.f, 1.2f);
}
// EACH runs every frame while the picture is set up and taken: what the menu's own frame would do (a flying car),
// as the menu's frame doesn't run while the self-test waits.
void picture(const char* name, Entity e, Vector3 off, int ms, const std::function<void()>& each = nullptr) {
    if (!ENTITY::DOES_ENTITY_EXIST(e)) return;
    auto frames = [&](int n) {
        for (ULONGLONG end = GetTickCount64() + n; GetTickCount64() < end;) {
            if (each) each();
            pump(1);
        }
    };
    Vector3 c = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    off.z += 7.f;  // above roofs and trees: a camera inside a wall or a trunk shows black or bark (T1, 2026-12-17)
    int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(c.x + off.x, c.y + off.y, c.z + off.z), vec(0, 0, 0),
                                             50.f, TRUE, 2);
    CAM::POINT_CAM_AT_ENTITY(cam, e, vec(0, 0, 0), TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    frames(4000);  // the session's first scripted camera still showed black after 1.5 s, in every T1 run (2026-12-17)
    // T1: a window picture taken while the screen is faded (a teleport, a model change) is black: wait for it, up to 5 s
    for (ULONGLONG end = GetTickCount64() + 15000; !CAM::IS_SCREEN_FADED_IN() && GetTickCount64() < end;) frames(100);
    // the world around E loaded (a spot left unloaded draws black), up to 5 s
    for (ULONGLONG end = GetTickCount64() + 5000; !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) && GetTickCount64() < end;) {
        STREAMING::REQUEST_COLLISION_AT_COORD(c);
        frames(100);
    }
    {   // what the frame should show, for a black picture's cause
        char st[300];
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        snprintf(st, sizeof(st), "selftest: picture %s: hour %d, time-cycle %d, thermal %d, faded in %d, loaded %d, at %.0f %.0f %.0f, "
                 "visible %d, interior %d, script cam %d, gameplay cam %d", name, CLOCK::GET_CLOCK_HOURS(),
                 GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX(), GRAPHICS::GET_USINGSEETHROUGH(), CAM::IS_SCREEN_FADED_IN(),
                 ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e), at.x, at.y, at.z, ENTITY::IS_ENTITY_VISIBLE(e),
                 INTERIOR::GET_INTERIOR_FROM_ENTITY(e), CAM::IS_CAM_RENDERING(cam), CAM::IS_GAMEPLAY_CAM_RENDERING());
        logLine(st);
    }
    if (CAM::IS_SCREEN_FADED_IN()) ::shot(name, "window", [&] { if (each) each(); pump(1); });
    else check((std::string("picture ") + name + ": the screen has faded in").c_str(), false, "still faded after 15 s, not taken");
    frames(ms);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(cam, FALSE);
}

// These checks can't be tested in this run. tools/runsummary.py takes them out of the count only by their name, or by the
// part before a ":", and only when another run of the game did test them. No "(" in a name: tools/live.py stops there.
void notTested(std::initializer_list<const char*> checks, const char* why) {
    for (const char* c : checks) stInfo((std::string(c) + " SETUP").c_str(), why);
}

// A picture of a car at the landmark. Its check only asks for a scene, so a night sky or a wall passed when the player
// was somewhere else (0.31.0's first menu boot, 2026-12-22): then SETUP, no picture. The same when the ground around the
// player isn't loaded now, after 5 s at most. "Ground did not load" in the log isn't enough: it often loads a bit later.
void pictureAtLandmark(const char* name, Entity e, Vector3 off, int ms) {
    bool loaded = false;
    for (ULONGLONG end = GetTickCount64() + 5000;
         !(loaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(mover()) != FALSE) && GetTickCount64() < end;)
        STREAMING::REQUEST_COLLISION_AT_COORD(ENTITY::GET_ENTITY_COORDS(mover(), FALSE)), pump(100);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    const float away = dist(at, vec(kLandmarks[0].x, kLandmarks[0].y, kLandmarks[0].z));
    if (away <= 50.f && loaded) return picture(name, e, off, ms);
    char d[200];
    snprintf(d, sizeof(d), "the player is at %.1f %.1f %.1f, %.0f m from the landmark, ground %s: no picture was taken", at.x, at.y, at.z,
             away, loaded ? "loaded" : "not loaded");
    notTested({(std::string("picture ") + name).c_str()}, d);
}

// Puts the player on the first landmark's street, for parts that spawn cars. True once its ground is loaded; D says where
// they are.
bool toLandmark(char* d, size_t n) {
    // The cars go on open ground: the first landmark, on the street in both layers. Where the larp test save puts the
    // player (on top of a tall building), cars fall through the floors even when spawned the usual way (seen 2026-12-11).
    Vector3 home = vec(kLandmarks[0].x, kLandmarks[0].y, kLandmarks[0].z);
    if (dist(ENTITY::GET_ENTITY_COORDS(mover(), FALSE), home) > 20.f) {
        teleportToward(home);
        // A trip can wait for the ground up to 30 s, go back and hold 10 s more: every self-test wait below allows for it.
        for (ULONGLONG end = GetTickCount64() + 95000; g_tp.phase && GetTickCount64() < end; pump(16)) tickWaypointTeleport();
        pump(1000);
    }
    // Only on ground that reads loaded for 3 s in a row, 30 s at most: on a street still loading the car can fall through
    // or go away, and right after a teleport it read loaded, then not, up to 5.4 s after the landing (2 logs of
    // 2026-12-22).
    const ULONGLONG t0 = GetTickCount64();
    bool loaded = false;
    int reads = 0;  // and 10 of them: one long frame isn't 3 s of loaded ground
    for (ULONGLONG since = t0; !loaded && GetTickCount64() - t0 < 30000;) {
        STREAMING::REQUEST_COLLISION_AT_COORD(ENTITY::GET_ENTITY_COORDS(mover(), FALSE)), pump(100);
        if (ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(mover())) reads++;
        else reads = 0, since = GetTickCount64();
        loaded = reads >= 10 && GetTickCount64() - since >= 3000;
    }
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    const float off = dist(at, home);  // with the height: the player can have fallen through the street
    snprintf(d, n, "at %.1f %.1f %.1f, %.0f m from the landmark, loaded %d after %llu ms", at.x, at.y, at.z, off, loaded,
             GetTickCount64() - t0);
    return loaded && off <= 25.f;
}

// At the start, before the world has settled: what the last run of the game left Garage to bring back.
Last g_waiting;
std::vector<Entity> g_spawnedBefore;
void start() {
    std::string text = garageText();
    char sess[32];
    snprintf(sess, sizeof(sess), "\nrestored=%lld\n", static_cast<long long>(g_luaGame.session()));
    Last l = lastOf(text);
    if (l.ok && text.find("\nkeep_last=1") != std::string::npos && text.find(sess) == std::string::npos) g_waiting = l;
    g_lua.loadAll(besideMe(L"scripts"));
    char d[200];
    snprintf(d, sizeof(d), "selftest: Lua mods loaded: %ld Garage; a last car %s", modIndex("garage"),
             g_waiting.ok ? "is to come back" : "is not waiting");
    logLine(d);
}

void run() {
    char d[1024];
    long g = modIndex("garage");
    snprintf(d, sizeof(d), "%zu mods, garage at %ld", g_lua.mods().size(), g);
    check("lua: Garage loaded and running", g >= 0, d);
    if (g < 0) return;
    Ped p = me();
    // 1. The last car of the previous run (written by this self-test there): back, on the ground, with its parts.
    if (g_waiting.ok) {
        auto backNow = [] {
            Entity back{};
            for (Entity e : g_luaSpawned)
                if (ENTITY::DOES_ENTITY_EXIST(e) && dist(ENTITY::GET_ENTITY_COORDS(e, FALSE), g_waiting.at) < 5.f) back = e;
            return back;
        };
        Entity back = backNow();
        // The game may load the player anywhere: far from where the car was left, it must wait, and come back once
        // the player is there.
        float away = dist(ENTITY::GET_ENTITY_COORDS(mover(), FALSE), g_waiting.at);
        if (away > 100.f) {
            snprintf(d, sizeof(d), "the game loaded the player %.0f m from it; %zu Lua spawns", away, g_luaSpawned.size());
            check("garage after a game restart: far from the last car, it waits", !back.valid(), d);
            teleportToward(g_waiting.at);
            for (ULONGLONG end = GetTickCount64() + 95000; GetTickCount64() < end && !(back = backNow()).valid();) {
                if (g_tp.phase) tickWaypointTeleport();
                pump(50);
            }
            pump(1000);  // the car settles from its spawn height
        }
        Vector3 c0 = back.valid() ? ENTITY::GET_ENTITY_COORDS(back, FALSE) : Vector3{};
        pump(13000);  // Garage watches it 10 s (2 more while it holds it) and puts it back if it falls through a floor
        Vector3 c1 = back.valid() ? ENTITY::GET_ENTITY_COORDS(back, FALSE) : Vector3{};
        auto now = partsOf(back);
        snprintf(d, sizeof(d), "%zu Lua spawns; car at %.2f %.2f %.2f, 13 s later %.2f %.2f %.2f, left at %.2f %.2f %.2f; parts %zu, saved %zu (%s)",
                 g_luaSpawned.size(), c0.x, c0.y, c0.z, c1.x, c1.y, c1.z, g_waiting.at.x, g_waiting.at.y, g_waiting.at.z,
                 now.size(), g_waiting.parts.size(), g_waiting.full ? "full" : "not full");
        check("garage after a game restart: the last car is back where it was left", back.valid(), d);
        check("garage after a game restart: it stands on the ground (not fallen through)",
              back.valid() && std::fabs(c1.z - g_waiting.at.z) < 1.5f, d);
        check("garage after a game restart: it has exactly its saved parts", back.valid() && now == g_waiting.parts, d);
        if (now != g_waiting.parts)
            logLine(("selftest: missing " + hexList(minus(g_waiting.parts, now)) + " extra " + hexList(minus(now, g_waiting.parts))).c_str());
        if (back.valid()) picture("restored-last-car", back, vec(5, 5, 2), 5000);
    } else {
        logLine("selftest: no last car was waiting (the first run of this series)");
    }
    // A game that never got the player onto loaded ground says nothing about Garage.
    if (!toLandmark(d, sizeof(d)))
        return notTested({"vehicle parts", "garage", "picture trim-made-same", "picture saved-and-copy", "picture last-car-at-night"},
                         (std::string(d) + ": no car was made").c_str());
    logLine((std::string("selftest: garage ground: ") + d).c_str());
    Vector3 home = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    // 2. Read-back: a fresh banshee's parts, then the parts ViceMenu adds: paint, tint, neon, rims, engine.
    const SpawnModel* banshee = findModel("banshee");
    if (!banshee) return check("garage: banshee in the spawn list", false, "not found");
    bool keepIn = S.enterSpawned;
    S.enterSpawned = true;
    Vehicle car = spawnModel(SPAWN_VEHICLE, *banshee);
    // Just after a teleport the area may still be streaming in and the car's parts come later: wait for them, up to 5 s
    const ULONGLONG made = GetTickCount64();
    g_watch = {car, made, made, car.valid()};
    auto own = partsOf(car);
    for (pump(100); own.size() <= 3 && GetTickCount64() - made < 5000; pump(16)) own = partsOf(car);
    snprintf(d, sizeof(d), "%zu parts after %llu ms: %s", own.size(), GetTickCount64() - made, hexList(own).c_str());
    check("vehicle parts: a fresh banshee's parts are read from the game", car.valid() && own.size() > 3, d);
    // Trims: a spawned banshee gets one of several sets of body parts. One of another trim than CAR's is made exactly
    // CAR as it came (OWN), as Garage does it: off what OWN hasn't, then on every part of OWN.
    {
        bool keep = S.enterSpawned;
        S.enterSpawned = false;
        Vehicle other{};
        std::vector<Vehicle> tried;
        for (int i = 0; i < 5 && !other.valid(); i++) {
            Vehicle t = spawnModel(SPAWN_VEHICLE, *banshee);
            pump(800);
            tried.push_back(t);
            if (minus(own, partsOf(t)).size() > 10) other = t;
        }
        S.enterSpawned = keep;
        if (other.valid()) {
            auto before = partsOf(other);
            for (uint32_t id : minus(before, own)) removeVehiclePart(other, id);
            for (uint32_t id : own) addVehiclePart(other, id);
            pump(1000);
            auto after = partsOf(other);
            snprintf(d, sizeof(d), "of %zu spawned, one differed in %zu parts; after: missing %s; extra %s", tried.size(),
                     minus(own, before).size(), hexList(minus(own, after)).c_str(), hexList(minus(after, own)).c_str());
            check("vehicle parts: a banshee of another trim is made exactly another by remove and add", after == own, d);
            pictureAtLandmark("trim-made-same", other, vec(5, 5, 2), 4000);
        } else {
            const auto spawned = std::count_if(tried.begin(), tried.end(), [](Vehicle t) { return t.valid(); });
            snprintf(d, sizeof(d), "%d of 5 banshees spawned, none of another trim than the first one's", static_cast<int>(spawned));
            const char* const kTrim = "vehicle parts: a banshee of another trim is made exactly another by remove and add";
            if (spawned == 5) notTested({kTrim, "picture trim-made-same"}, d);
            else check(kTrim, false, d);
        }
        for (Vehicle t : tried)
            if (ENTITY::DOES_ENTITY_EXIST(t) && !sameEntity(t, other)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&t));
        if (other.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&other));
        pump(300);
    }
    // Each look on its own: a plain part (rims, engine) is listed by its id; a preset (paints, tint: seen in game
    // 2026-12-11) by the parts it stands for, which replace the slot's old ones.
    struct { const char* what; int slot, option; bool perf; } looks[] = {
        {"paint 1", 0, 3, false}, {"paint 2", 1, 5, false}, {"window tint", 5, 10, false}, {"rims", 8, 123, false}, {"engine", 0, 2, true}};
    std::vector<uint32_t> looked = own;
    for (auto& l : looks) {
        l.perf ? (void)applyPerf(l.slot, l.option) : (void)applyLook(l.slot, l.option);
        uint32_t id = l.perf ? kPerf[l.slot].ids[l.option] : kLooks[l.slot].ids[l.option];
        pump(500);
        g_watch.from = 0;  // followed up to the first paint
        auto after = partsOf(car);
        auto added = minus(after, looked);
        bool listed = std::binary_search(after.begin(), after.end(), id);
        snprintf(d, sizeof(d), "%s %08x: %s; new %s; gone %s", l.what, id, listed ? "listed" : "not listed (a preset)", hexList(added).c_str(),
                 hexList(minus(looked, after)).c_str());
        char what[96];
        snprintf(what, sizeof(what), "vehicle parts: %s set through ViceMenu shows in the list", l.what);
        check(what, listed || !added.empty(), d);
        looked = after;
    }
    // The neon kit is a preset: the lights it stands for go on, and are what the list shows.
    applyLook(6, 2);
    pump(1000);
    auto mine = partsOf(car);
    auto neon = minus(mine, looked);
    snprintf(d, sizeof(d), "neon option 3 (part %08x, %s): new %s, gone %s", kLooks[6].ids[2],
             std::binary_search(mine.begin(), mine.end(), kLooks[6].ids[2]) ? "listed" : "not listed",
             hexList(neon).c_str(), hexList(minus(looked, mine)).c_str());
    check("vehicle parts: the neon kit's lights show in the list", !neon.empty(), d);
    // 3. Garage: save it by name; the file has every part, marked full.
    // A name of this run's own: Garage keeps the cars earlier runs saved.
    char name[48];
    snprintf(name, sizeof(name), "Selftest car %llu", static_cast<unsigned long long>(GetTickCount64() % 1000000));
    use(g, 0, "Save this vehicle");
    g_lua.answer(name);
    pump(300);
    std::string carLine = lineOf(garageText(), "car", true);  // "<model> <fav> <parts> <name>"; the newest is last
    unsigned long long model = 0;
    int fav = 0, n = 0;
    bool full = false;
    std::vector<uint32_t> saved;
    if (sscanf(carLine.c_str(), "%llx %d %n", &model, &fav, &n) == 2 && n) saved = listOf(carLine.c_str() + n, &full);
    snprintf(d, sizeof(d), "%.300s", carLine.c_str());
    check("garage: Save this vehicle writes every part, marked full",
          full && saved == mine && carLine.find(std::string(" ") + name) != std::string::npos, d);
    // 4. Spawn the saved car: a new banshee (with the model's own parts) made exactly the saved one.
    size_t spawns = g_luaSpawned.size();
    use(g, 0, std::string(name) + " (");
    use(g, 1, "Spawn");
    Vehicle copy = g_luaSpawned.size() > spawns ? g_luaSpawned.back() : Vehicle{};
    std::string timeline;  // how far the copy is from the saved car as the game puts its own parts on
    int at = 0;
    for (int ms : {0, 500, 1000, 2000, 3000, 5000}) {
        if (ms) pump(ms - at);
        at = ms;
        auto now = partsOf(copy);
        timeline += std::to_string(ms) + " ms: " + std::to_string(minus(mine, now).size()) + " missing, " +
                    std::to_string(minus(now, mine).size()) + " extra; ";
    }
    logLine(("selftest: the Garage copy " + timeline).c_str());
    auto copied = partsOf(copy);
    snprintf(d, sizeof(d), "copy %d, %zu parts, saved %zu; missing %s; extra %s", copy.valid(), copied.size(), mine.size(),
             hexList(minus(mine, copied)).c_str(), hexList(minus(copied, mine)).c_str());
    check("garage: the spawned copy has exactly the saved car's parts", copy.valid() && copied == mine, d);
    check("garage: the player is put in the copy", copy.valid() && sameEntity(myVehicle(), copy), "");
    if (copy.valid() && car.valid()) {
        Vector3 c = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        teleport(copy, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(car, vec(4.f, 0, 0)));
        ENTITY::SET_ENTITY_HEADING(copy, ENTITY::GET_ENTITY_HEADING(car));
        pump(500);
        (void)c;
        pictureAtLandmark("saved-and-copy", car, vec(6.f, 7.f, 2.5f), 5000);
    }
    // 5. The favourite on F11 (F9 is the layers' key).
    use(g, 1, "Favourite");
    spawns = g_luaSpawned.size();
    bool f11 = g_lua.bound(VK_F11), f9 = g_lua.bound(VK_F9);
    g_lua.hotkey(VK_F11);
    pump(5000);
    auto favParts = g_luaSpawned.size() > spawns ? partsOf(g_luaSpawned.back()) : std::vector<uint32_t>{};
    snprintf(d, sizeof(d), "F11 bound %d, F9 bound %d, spawned %zu, parts match %d", f11, f9, g_luaSpawned.size() - spawns, favParts == mine);
    check("garage: F11 spawns the favourite with its parts", f11 && !f9 && g_luaSpawned.size() == spawns + 1 && favParts == mine, d);
    // 6. Keep my last car: get out of the favourite and it is the last car, with every part. The toggle is on Garage's
    // settings page (1.2.0), whichever page that is.
    {
        size_t kp = 0;
        while (kp < g_lua.mods()[g]->pages.size() && itemIndex(g, kp, "Keep my last car") < 0) kp++;
        if (kp == g_lua.mods()[g]->pages.size()) logLine("selftest: Garage has no \"Keep my last car\" on any page");
        else if (!*g_lua.mods()[g]->pages[kp].items[itemIndex(g, kp, "Keep my last car")].on) use(g, kp, "Keep my last car");
        pump(300);
        logLine(garageText().find("\nkeep_last=1") != std::string::npos ? "selftest: Keep my last car is on (garage.txt)"
                                                                       : "selftest: Keep my last car is NOT on in garage.txt");
    }
    Vehicle last = myVehicle();
    pump(600);
    TASK::TASK_LEAVE_VEHICLE(me(), last, 16, Entity{}, 0, 0);
    for (int i = 0; i < 40 && myVehicle().valid(); i++) pump(100);  // Garage looks every 250 ms
    bool walked = !myVehicle().valid();
    if (!walked) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE), pump(500);
    if (myVehicle().valid()) teleport(me(), ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(last, vec(-3.f, 0, 0))), pump(500);
    logLine(walked ? "selftest: out of the car by TASK_LEAVE_VEHICLE" : "selftest: TASK_LEAVE_VEHICLE did not take the player out");
    pump(1000);
    Last l = lastOf(garageText());
    Vector3 lc = ENTITY::GET_ENTITY_COORDS(last, FALSE);
    snprintf(d, sizeof(d), "out %d; last= %d full %d, %zu parts, at %.1f %.1f %.1f, car at %.1f %.1f %.1f", !myVehicle().valid(), l.ok,
             l.full, l.parts.size(), l.at.x, l.at.y, l.at.z, lc.x, lc.y, lc.z);
    // Where it stood when the player got out (a car spawned onto another may roll a few metres after).
    check("garage: keep my last car records it when the player gets out", l.ok && l.full && l.parts == mine && dist(l.at, lc) < 10.f, d);
    // 7. A reload of the Lua mods in the same run brings no second copy.
    spawns = g_luaSpawned.size();
    g_lua.loadAll(besideMe(L"scripts"));
    g = modIndex("garage");
    pump(3000);
    snprintf(d, sizeof(d), "spawns after the reload: %zu", g_luaSpawned.size() - spawns);
    check("garage: Reload Lua mods brings no second copy of the last car", g >= 0 && g_luaSpawned.size() == spawns, d);
    // 8. Arriving from far away (as after a restart far from the car): nothing while far, then the car once the
    // player is near and the ground has loaded, standing on it.
    if (ENTITY::DOES_ENTITY_EXIST(last)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&last));
    pump(200);
    std::string t2 = garageText();
    size_t r = t2.find("\nrestored=");
    if (r != std::string::npos) t2.erase(r, t2.find('\n', r + 1) - r);
    writeGarage(t2);
    // Left for the next run of the game: this last car (restored= this run), so the next run checks 1.
    auto finish = [&] {
        S.enterSpawned = keepIn;
        logLine(("selftest: garage.txt now: " + garageText().substr(0, 600)).c_str());
    };
    const char* const kComesBack = "garage: far away, the last car waits; near, it comes back on the ground";
    auto fromCar = [&] { return dist(ENTITY::GET_ENTITY_COORDS(mover(), FALSE), l.at); };
    teleportToward(vec(home.x + 1500.f, home.y + 1500.f, 0.f));
    for (ULONGLONG end = GetTickCount64() + 95000; g_tp.phase && GetTickCount64() < end; WAIT(0)) tickWaypointTeleport();
    spawns = g_luaSpawned.size();
    g_lua.loadAll(besideMe(L"scripts"));
    g = modIndex("garage");
    // 5 s, or up to the car if it comes: where the player is then says whether it came too early or they were near it
    float away = fromCar();
    for (ULONGLONG end = GetTickCount64() + 5000; GetTickCount64() < end && g_luaSpawned.size() == spawns;) pump(50);
    away = std::min(away, fromCar());
    size_t whileFar = g_luaSpawned.size() - spawns;
    const Vector3 there = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    snprintf(d, sizeof(d), "%zu spawns, the player at %.1f %.1f %.1f, %.0f m from the car", whileFar, there.x, there.y, there.z, away);
    logLine((std::string("selftest: garage far away: ") + d).c_str());
    const char* const kTripBack = "garage: the trip back to the car lands";
    const char* const kItsParts = "garage: it has exactly its saved parts";
    check("garage: the trip away from the car lands", !g_tp.phase && away >= 100.f, d);
    if (away < 100.f) {
        notTested({kTripBack, kComesBack, kItsParts, "picture last-car-at-night"}, d);
        return finish();
    }
    teleportToward(home);
    Entity arrived{};
    bool homeLoaded = false;  // Garage waits for loaded ground near the car
    // Until the car is back AND the trip has landed: nothing else ticks the teleport, and the car can spawn first.
    for (ULONGLONG end = GetTickCount64() + 95000; GetTickCount64() < end && (g_tp.phase || g_luaSpawned.size() == spawns);) {
        if (g_tp.phase) tickWaypointTeleport();
        else if (ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(mover()) && dist(ENTITY::GET_ENTITY_COORDS(mover(), FALSE), home) <= 50.f)
            homeLoaded = true;
        pump(50);
    }
    const Vector3 landed = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    snprintf(d, sizeof(d), "%zu spawns, the player at %.1f %.1f %.1f, %.0f m from where they left, loaded there %d",
             g_luaSpawned.size() - spawns, landed.x, landed.y, landed.z, dist(landed, home), homeLoaded);
    check(kTripBack, !g_tp.phase && dist(landed, home) <= 50.f, d);
    if (g_luaSpawned.size() == spawns && !homeLoaded) {  // no car, but the ground was never there for it either
        notTested({kComesBack, kItsParts, "picture last-car-at-night"}, d);
        return finish();
    }
    if (g_luaSpawned.size() > spawns) arrived = g_luaSpawned.back();
    pump(1000);
    Vector3 a0 = arrived.valid() ? ENTITY::GET_ENTITY_COORDS(arrived, FALSE) : Vector3{};
    pump(12000);  // Garage's watch: a car that fell through a floor is put back
    Vector3 a1 = arrived.valid() ? ENTITY::GET_ENTITY_COORDS(arrived, FALSE) : Vector3{};
    snprintf(d, sizeof(d), "%zu spawns while %.0f m away; then at %.2f %.2f %.2f, 12 s later %.2f %.2f %.2f; left at %.2f %.2f %.2f",
             whileFar, away, a0.x, a0.y, a0.z, a1.x, a1.y, a1.z, l.at.x, l.at.y, l.at.z);
    check(kComesBack,
          whileFar == 0 && arrived.valid() && std::fabs(a1.z - l.at.z) < 1.5f, d);
    auto arrivedParts = partsOf(arrived);
    check(kItsParts, arrivedParts == mine, hexList(minus(mine, arrivedParts)).c_str());
    if (arrived.valid()) {
        int h0 = CLOCK::GET_CLOCK_HOURS();
        CLOCK::SET_CLOCK_TIME(23, 0, 0, FALSE);
        pictureAtLandmark("last-car-at-night", arrived, vec(5, 5, 2), 5000);
        CLOCK::SET_CLOCK_TIME(h0, 0, 0, FALSE);
    }
    finish();
}

// "suvparts", #117: a saved VDPD SUV (landstalker2) came back from ViceMenu's garage without its aerials and with 16 or 17
// parts of the new car's own. In the run of 2026-12-28 on larp the game took the aerials off within 86 ms, also when they
// were the only part added, so what the game takes off by itself is tried first and not counted against the garage. A
// landstalker2 in ViceMenu.ini's garage (a player's own list) goes through the same steps. Every car is deleted again.
constexpr uint32_t kSuvAerials = 0x6A19498D;  // the part in the slot "aerials"
bool hasPart(const std::vector<uint32_t>& sorted, uint32_t id) { return std::binary_search(sorted.begin(), sorted.end(), id); }
void deleteCar(Vehicle v) {
    if (v.valid() && ENTITY::DOES_ENTITY_EXIST(v)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
    pump(500);
}
// A new car, once its own parts are in and didn't change for a second, 6 s at most.
Vehicle freshCar(const SpawnModel& m) {
    Vehicle v = spawnModel(SPAWN_VEHICLE, m);
    auto last = partsOf(v);
    ULONGLONG same = GetTickCount64();
    for (const ULONGLONG t0 = same; v.valid() && GetTickCount64() - t0 < 6000 && (last.size() <= 3 || GetTickCount64() - same < 1000);) {
        pump(16);
        auto now = partsOf(v);
        if (now != last) last = now, same = GetTickCount64();
    }
    return v;
}
// The car's parts a frame, 1 s and 5 s after a change, against WANT (sorted). The last read.
std::vector<uint32_t> followParts(const std::string& what, Vehicle v, const std::vector<uint32_t>& want) {
    std::vector<uint32_t> now;
    int at = 0;
    for (int ms : {0, 50, 1000, 5000}) {
        pump(ms - at), at = ms;
        now = partsOf(v);
        logLine(("selftest: suvparts " + what + ", " + std::to_string(ms) + " ms: there " + std::to_string(ENTITY::DOES_ENTITY_EXIST(v)) +
                 ", " + std::to_string(now.size()) + " parts, aerials " + (hasPart(now, kSuvAerials) ? "on" : "OFF") + "; missing " +
                 hexList(minus(want, now), 200) + "; extra " + hexList(minus(now, want), 200)).c_str());
    }
    return now;
}
// PARTS onto V in their order, as spawnSaved does it, looking after each one which parts that were on are gone.
void addWatched(const std::string& what, Vehicle v, const std::vector<uint32_t>& parts) {
    std::string refused, lost;
    auto before = partsOf(v);
    int gone = 0;
    for (size_t i = 0; i < parts.size(); i++) {
        if (!addVehiclePart(v, parts[i])) refused += " " + hexList({parts[i]});
        auto now = partsOf(v);
        for (uint32_t id : minus(before, now)) {
            const auto from = std::find(parts.begin(), parts.end(), id);
            if (from == parts.end()) continue;  // one the new car came with
            gone++;
            if (gone <= 40 || id == kSuvAerials)
                lost += " " + hexList({id}) + " (" + std::to_string(from - parts.begin()) + ") at " + hexList({parts[i]}) + " (" +
                        std::to_string(i) + ")" + (hasPart(now, parts[i]) ? "" : " which isn't listed itself") + ";";
        }
        before = now;
    }
    logLine(("selftest: suvparts " + what + ": " + std::to_string(parts.size()) + " parts added, refused:" + (refused.empty() ? " none" : refused) +
             "; saved parts that went off at a later one (" + std::to_string(gone) + "):" + (lost.empty() ? " none" : lost)).c_str());
}
void suvParts() {
    const char* const kAll = "garage: a saved VDPD SUV comes back with every part the game leaves on";
    const char* const kOnly = "garage: a saved VDPD SUV comes back with no part it did not have";
    char d[600];
    const SpawnModel* suv = findModel("landstalker2");
    if (!suv) return notTested({kAll, kOnly}, "landstalker2 is not in the spawn list");
    if (!toLandmark(d, sizeof(d))) return notTested({kAll, kOnly}, (std::string(d) + ": no car was made").c_str());
    logLine((std::string("selftest: suvparts ground: ") + d).c_str());
    const bool keepIn = S.enterSpawned;
    S.enterSpawned = false;
    std::vector<std::pair<std::string, GarageCar>> cars;
    for (const GarageCar& c : g_garage)
        if (c.key == suv->key) cars.push_back({"ini car " + std::to_string(cars.size() + 1), c});
    // 1. Control A: a new car nobody touches keeps its parts. Then it is saved as a player does it: in the car, Save this
    // vehicle.
    Vehicle car = freshCar(*suv);
    const auto first = partsOf(car);
    bool steady = false, own = false;
    if (car.valid() && first.size() > 3) {
        steady = followParts("control A, a new car left alone", car, first) == first;
        PED::SET_PED_INTO_VEHICLE(me(), car, -1);
        pump(500);
        const auto on = partsOf(car);
        const size_t n = g_garage.size();
        if (sameEntity(myVehicle(), car)) saveVehicle();
        if (g_garage.size() == n + 1) {
            auto got = g_garage.back().parts;
            std::sort(got.begin(), got.end());
            snprintf(d, sizeof(d), "%zu parts on the car, %zu saved, the same %d, aerials saved %d", on.size(), got.size(), got == on,
                     hasPart(got, kSuvAerials));
            stInfo("garage: what Save this vehicle wrote for the VDPD SUV", d);
            own = !got.empty() && got == on;
            if (own) cars.push_back({"own car", g_garage.back()});
            g_garage.pop_back();
        }
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE), pump(500);
        if (myVehicle().valid()) teleport(me(), ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(car, vec(-3.f, 0, 0))), pump(500);
    }
    deleteCar(car);
    // 2. Control B: one part alone on a new car that doesn't have it. The car's three sets of aerials by the game's file,
    // and the first part of a saved list the car lacks. What the game takes off by itself here is not ViceMenu's to keep.
    std::vector<uint32_t> drops;
    int alone = 0;
    bool plainStays = false;
    for (uint32_t id : {kSuvAerials, 0x102E7E4Eu, 0xECC1B775u, 0u}) {
        Vehicle v = freshCar(*suv);
        const auto had = partsOf(v);
        const bool plain = !id;
        for (size_t i = 0; !id && !cars.empty() && i < cars[0].second.parts.size(); i++) {
            const uint32_t part = cars[0].second.parts[i];
            if (part != kSuvAerials && !hasPart(had, part)) id = part;
        }
        if (!v.valid() || had.size() <= 3 || !id || hasPart(had, id)) {
            logLine(("selftest: suvparts control B " + hexList({id}) + " did not run: " + std::to_string(had.size()) + " parts on the car, it has the part " +
                     std::to_string(hasPart(had, id))).c_str());
            deleteCar(v);
            continue;
        }
        // Both by id, names not proven: is the part usable on this vehicle, and the hash of the item that stands for it
        const BOOL usable = vh::invoke<BOOL>(0x2A3EF9B7C56C783Aull, v, static_cast<int>(id));
        const uint32_t item = static_cast<uint32_t>(vh::invoke<int>(0x84DF289BC5755C43ull, static_cast<int>(id)));
        const BOOL ok = addVehiclePart(v, id);
        auto want = had;
        want.insert(std::lower_bound(want.begin(), want.end(), id), id);
        snprintf(d, sizeof(d), "control B %08x alone%s, usable %d, item %08x, answer %d", id, plain ? " (a plain part)" : "", usable != 0, item, ok != 0);
        const auto now = followParts(d, v, want);
        if (v.valid() && ENTITY::DOES_ENTITY_EXIST(v) && now.size() > 3) {
            alone++;
            if (!hasPart(now, id)) drops.push_back(id);
            else if (plain) plainStays = true;
        }
        deleteCar(v);
    }
    std::sort(drops.begin(), drops.end());
    logLine(("selftest: suvparts: the game took off by itself: " + (drops.empty() ? std::string("none") : hexList(drops)) + " (" +
             std::to_string(alone) + " of 4 tried)").c_str());
    // 3. Each list on new cars: one part at a time, then spawnSaved itself, three times, as cars of this model come with
    // different parts.
    int copies = 0, bad = 0, badExtra = 0;
    std::string badList;
    for (const auto& [name, c] : cars) {
        auto want = c.parts;
        std::sort(want.begin(), want.end());
        want.erase(std::unique(want.begin(), want.end()), want.end());
        {
            Vehicle v = spawnModel(SPAWN_VEHICLE, *suv);  // no wait, as spawnSaved
            const std::string what = name + ", one by one";
            const auto came = partsOf(v);
            logLine(("selftest: suvparts " + what + ": the new car came with " + std::to_string(came.size()) + " parts, aerials " +
                     (hasPart(came, kSuvAerials) ? "on" : "off")).c_str());
            addWatched(what, v, c.parts);
            followParts(what, v, want);
            deleteCar(v);
        }
        S.enterSpawned = keepIn;
        for (int i = 0; i < 3; i++) {
            Vehicle v = spawnSaved(c);
            const std::string what = name + ", spawnSaved " + std::to_string(i + 1);
            const auto now = followParts(what, v, want);
            if (v.valid() && ENTITY::DOES_ENTITY_EXIST(v) && !now.empty()) {
                const auto gone = minus(want, now);
                const size_t missing = minus(gone, drops).size(), extra = minus(now, want).size();
                copies++, bad += missing != 0, badExtra += extra != 0;
                badList += " " + what + ": " + std::to_string(missing) + " missing, " + std::to_string(gone.size() - missing) +
                           " taken off by the game, " + std::to_string(extra) + " extra;";
            }
            if (myVehicle().valid()) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE), pump(500);
            deleteCar(v);
        }
        S.enterSpawned = false;
    }
    S.enterSpawned = keepIn;
    if (!steady || !plainStays || !own || copies < static_cast<int>(cars.size()) * 3) {
        snprintf(d, sizeof(d), "a car left alone kept its parts %d, a plain part added alone stayed %d, own car saved %d, %d of %zu copies read:",
                 steady, plainStays, own, copies, cars.size() * 3);
        return notTested({kAll, kOnly}, (d + badList).substr(0, 1100).c_str());
    }
    check(kAll, bad == 0, (std::to_string(bad) + " of " + std::to_string(copies) + " copies miss a part;" + badList).substr(0, 1100).c_str());
    check(kOnly, badExtra == 0, (std::to_string(badExtra) + " of " + std::to_string(copies) + " copies have another part").c_str());
}

}  // namespace gt

// Out of the vehicle for a Change model check: as a player gets out, else by moving the ped (on 2026-12-12
// CLEAR_PED_TASKS_IMMEDIATELY left a seated player in the car; SET_ENTITY_COORDS took him out). The ped goes only to a side
// of the car with ground near the car's own height, else on its roof: 3 m to the left could be under the map (43a2ecd's
// pass on 2026-12-21, the player at z -23 in the change-model-own picture).
void leaveVehicleForTest() {
    Vehicle car = myVehicle();
    if (!car.valid()) return;
    TASK::TASK_LEAVE_VEHICLE(me(), car, 16, Entity{}, 0, 0);
    for (int i = 0; i < 40 && myVehicle().valid(); i++) WAIT(100);
    if (!myVehicle().valid()) return;
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    const struct { const char* name; Vector3 off; } sides[] = {
        {"left", vec(-3.f, 0, 0)}, {"right", vec(3.f, 0, 0)}, {"front", vec(0, 5.f, 0)}, {"back", vec(0, -5.f, 0)}};
    const char* where = "roof";
    Vector3 to = vec(at.x, at.y, at.z + 2.f);  // up in the world, not the car's own up: it can lie on its roof
    for (auto& s : sides) {
        Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(car, s.off);
        float z = 0;
        bool faulted = false;
        if (groundZ(p, &z, &faulted) && std::fabs(z - at.z) < 3.f) {
            p.z = z + 1.f, to = p, where = s.name;
            break;
        }
        if (faulted) break;  // the game's ground check isn't asked again: three faults in a row switch it off
    }
    teleport(me(), to), WAIT(500);
    char st[200];
    snprintf(st, sizeof(st), "selftest: still in the vehicle after 4 s, moved out to its %s: %.1f %.1f %.1f, the car at %.1f %.1f %.1f", where,
             to.x, to.y, to.z, at.x, at.y, at.z);
    logLine(st);
}

// Change model, then dying as that model: what the game does is logged for docs/research/player-model.md, then back.
void selftestModelDeath() {
    char d[200];
    leaveVehicleForTest();
    Ped own = me();
    uint64_t ownKey = modelKey(own);
    const SpawnModel* pm = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    gt::picture("model-own", own, gt::behind(own), 300);  // the same camera before and after (tests/shots)
    bool changed = pm && changeModelSteady(*pm);
    Ped as = me();
    snprintf(d, sizeof(d), "ped %016llx:%016llx model %016llx, own %016llx:%016llx", (unsigned long long)as.a,
             (unsigned long long)as.b, (unsigned long long)modelKey(as), (unsigned long long)own.a, (unsigned long long)own.b);
    check("model: changed to an ambient ped", changed && pm && modelKey(as) == pm->key, d);
    if (!changed) return;  // never the own character: only the model's ped dies here
    gt::picture("model-changed", as, gt::behind(own), 300);
    WAIT(3000);
    bool god = S.god;
    S.god = false;  // so the death happens
    ENTITY::SET_ENTITY_INVINCIBLE(as, FALSE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(as, TRUE);
    ENTITY::SET_ENTITY_HEALTH(as, 0, Entity{}, FALSE, FALSE);
    for (int t = 2; t <= 40; t += 2) {
        WAIT(2000);
        Ped now = me();
        snprintf(d, sizeof(d), "selftest: model death +%ds: player ped %016llx:%016llx model %016llx dead %d; the model's ped "
                 "exists %d; own exists %d", t, (unsigned long long)now.a, (unsigned long long)now.b,
                 (unsigned long long)modelKey(now), ENTITY::IS_ENTITY_DEAD(now), ENTITY::DOES_ENTITY_EXIST(as),
                 ENTITY::DOES_ENTITY_EXIST(own));
        logLine(d);
        if (t == 10) shot("model-after-death");
    }
    bool back = backToOwn();
    WAIT(500);
    snprintf(d, sizeof(d), "back %d, player is own %d, model %016llx (own %016llx), dead %d", back, sameEntity(me(), own),
             (unsigned long long)modelKey(me()), (unsigned long long)ownKey, ENTITY::IS_ENTITY_DEAD(me()));
    check("model: own character again after dying as another model", sameEntity(me(), own) && modelKey(me()) == ownKey &&
              !ENTITY::IS_ENTITY_DEAD(me()), d);
    S.god = god;
    gt::picture("model-back", me(), gt::behind(me()), 300);
}

// What the game makes of a changed player: a story autosave while changed (queued as the game's own scripts queue it,
// _QUEUE_SAVEGAME_OPERATION 0), then the player's ped, model and character hash every 10 s for 20 minutes, while the
// tester starts a mission from the console (flow pass). A file ViceMenu.back beside the .asi asks for Back.
void selftestEdge() {
    char d[240];
    auto state = [&](const std::string& when) {
        Ped p = me();
        snprintf(d, sizeof(d), "selftest: edge %s: ped %016llx:%016llx model %016llx character %08x dead %d; own exists %d, "
                 "model ped exists %d", when.c_str(), (unsigned long long)p.a, (unsigned long long)p.b,
                 (unsigned long long)modelKey(p), PLAYER::VI_GET_PLAYER_CHARACTER_HASH(PLAYER::GET_PLAYER_INDEX()),
                 ENTITY::IS_ENTITY_DEAD(p), g_ownPed.valid() && ENTITY::DOES_ENTITY_EXIST(g_ownPed),
                 g_modelPed.valid() && ENTITY::DOES_ENTITY_EXIST(g_modelPed));
        logLine(d);
    };
    leaveVehicleForTest();
    state("before");
    const SpawnModel* pm = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    bool changed = pm && changeModelSteady(*pm);
    check("edge: changed to an ambient ped", changed, changed ? "" : "refused");
    state("changed");
    if (!changed) return;
    holdGameSaves(0);  // edge watches the game unguarded (guardSaves doesn't run during a self-test)
    BOOL queued = MISC::_QUEUE_SAVEGAME_OPERATION(0);
    int status = -1;
    bool ran = false;
    for (int i = 0; queued && i < 360; i++) {  // up to 3 minutes; it took 57 s on 2026-12-10
        WAIT(500);
        status = MISC::_GET_STATUS_OF_SAVEGAME_OPERATION(0);
        if (status == 1) ran = true;
        else if (ran) break;
    }
    snprintf(d, sizeof(d), "queued %d, seen running %d, status %d (0 saved, 2 failed)", queued, ran, status);
    check("edge: a story autosave while changed", queued && ran && status == 0, d);
    state("after the save");
    shot("edge-saved");
    selftestDone("(edge: watching for 20 minutes)");
    for (int t = 1; t <= 1200; t++) {
        WAIT(1000);
        if (t % 10 == 0) state("+" + std::to_string(t) + "s");
        if (DeleteFileW(besideMe(L"ViceMenu.back").c_str())) {
            bool back = backToOwn();
            state(std::string("back ") + (back ? "done" : "refused"));
        }
    }
    logLine("selftest: edge watch over");
}

// ---- part "gamepic" (issue #68): the game's own previews, from its UI texture store (data/ttdb/ui/ttdb_ui.ttpf).
// Asked as previewTexture asks, but without its VicePreviews fallback, which would hide a store that no longer opens.
void selftestPreview() {
    struct Case { std::string what; vm::Preview p; };
    std::vector<Case> cases;
    if (const SpawnModel* m = findModel("inflatableflamingo"))
        cases.push_back({"preview: a vehicle (inflatableflamingo)", {vm::Preview::Vehicle, m->key, m->name}});
    for (auto& g : kWeapons)  // the first Give weapons row with a picture in the store
        for (int i = 0; i < g.count && cases.size() < 2; i++)
            if (vm::native::picture({vm::Preview::Weapon, g.weapons[i].key}))
                cases.push_back({std::string("preview: a Give weapons icon (") + g.weapons[i].name + ")", {vm::Preview::Weapon, g.weapons[i].key}});
    for (auto& l : kLooks)  // the first rim with a picture
        for (int k = 0; l.slot == vm::native::rimSlot && k < l.count && cases.size() < 3; k++)
            if (vm::native::picture({vm::Preview::Rim, l.ids[k]}))
                cases.push_back({std::string("preview: a rim (") + (l.names ? l.names[k] : "?") + ")", {vm::Preview::Rim, l.ids[k]}});
    if (const SpawnModel* m = findModel("crr_alligator_american_m_00"))
        cases.push_back({"preview: an animal (American alligator)", vm::native::animal(m->key, m->name)});
    check("preview: a vehicle, a weapon, a rim and an animal with pictures in the store", cases.size() == 4, std::to_string(cases.size()).c_str());
    vm::native::Requests requests;
    for (size_t i = 0; i < cases.size(); i++) {
        int id = -2;
        const ULONGLONG start = GetTickCount64();
        while (id == -2 && GetTickCount64() < start + 10000) {  // -2 while the overlay opens the store
            id = requests.get(cases[i].p, [](const char* path) { return createTexture(path); });
            if (id == -2) WAIT(0);
        }
        char d[96];
        snprintf(d, sizeof(d), "id %d after %llu ms", id, (unsigned long long)(GetTickCount64() - start));
        check(cases[i].what.c_str(), id >= 0, d);
        if (id < 0) continue;
        bool pictured = false;
        for (ULONGLONG s0 = GetTickCount64(), now = s0; now < s0 + 2000; now = GetTickCount64()) {
            drawText(cases[i].what.c_str(), 0.30f, 0.12f, 0.025f, 0xFFFFFFFF, 0);
            drawImage(id, 0.40f, 0.25f, 0.20f, 0.f, 1.f);
            if (!pictured && now >= s0 + 1000) {
                logLine(("selftest: picture preview-" + std::to_string(i + 1)).c_str());
                pictured = true;
            }
            WAIT(0);
        }
    }
    // a key no texture has (0x0123456789abcdef, as picturetest uses) once the store is open
    const int none = createTexture("game-preview:i/0123456789abcdef");
    check("preview: a key the store doesn't have gives -1", none == -1, std::to_string(none).c_str());
}


// menu_opened and menu_closed, when the menu opened or closed since the last call
// M30, the warning on a save: when the game's autosave starts (ViceHook's save_started event) and a mod is on, a short notice
// names the mods a save made now may not load without. Misc's toggle turns it off (ViceMenu.ini saveWarning=0). At most one
// in two minutes (the autosave retries). The pause-menu save is not seen: ViceHook has no event for it.
std::string g_saveWarningText;  // the last notice made, for the self-test
std::vector<std::string> activeModNames() {
    std::vector<std::string> names;
    for (int i = 0, n = getPluginCount(); i < n; i++) {
        char name[MAX_PATH] = {};
        uint32_t err = 0;
        if (getPluginInfo(i, name, sizeof name, &err) < 0 || err || !name[0]) continue;
        std::string base = name;
        if (const size_t dot = base.rfind('.'); dot != std::string::npos) base.resize(dot);
        if (!_stricmp(base.c_str(), "ViceMenu") || !_strnicmp(base.c_str(), "ViceHook", 8)) continue;  // ours: no save depends on them
        names.push_back(base);
    }
    for (auto& m : g_lua.mods())
        if (m->on && !m->builtin()) names.push_back(m->name.empty() ? m->folder : m->name);
    return names;
}
ULONGLONG g_saveWarningLast;  // when the last notice was made
void saveWarning(bool force = false) {
    if (!S.saveWarning || (!force && g_saveWarningLast && GetTickCount64() - g_saveWarningLast < 120000)) return;
    const std::vector<std::string> names = activeModNames();
    if (names.empty()) return;
    g_saveWarningLast = GetTickCount64();
    std::string list;
    for (size_t i = 0; i < names.size() && i < 3; i++) list += (i ? ", " : "") + names[i];
    if (names.size() > 3) list += ", " + trf("and %d more", static_cast<int>(names.size()) - 3);
    g_saveWarningText = trf("Saving with mods on: %s. The save may not load without them.", list.c_str());
    notifyText(g_saveWarningText, g_saveWarningText);
}

void tickMenuEvents() {
    if (static bool wasOpen; g_open != wasOpen) {
        wasOpen = g_open;
        g_luaGame.emit(g_open ? "menu_opened" : "menu_closed", "{}");
    }
}

// ---- part "lua2": the 0.12.0 Lua API and plugin features in the game (the R2 rows), with a Lua mod this part writes
// into scripts\vh-lua2\, and ViceMenu as the C++ plugin on the event bus. The test plugins vh-slow.asi, vh-fault.asi
// and the template's MyPlugin.asi are checked when they are beside ViceMenu (rt11 copies them in). ----
std::vector<std::string> g_l2Seen;  // events ViceMenu got on the bus: "name json"
void l2Handler(const char* name, const char* json, void*) {
    if (g_l2Seen.size() < 4000) g_l2Seen.push_back(std::string(name) + " " + (json ? json : ""));
}
// The JSON of the last event NAME ViceMenu got, or "".
std::string l2Last(const std::string& name) {
    for (size_t i = g_l2Seen.size(); i-- > 0;)
        if (g_l2Seen[i].rfind(name + " ", 0) == 0) return g_l2Seen[i].substr(name.size() + 1);
    return "";
}
// A number or true/false of a flat JSON object (as vh.json writes one); NAN when it isn't there.
double l2Num(const std::string& json, const std::string& key) {
    size_t at = json.find("\"" + key + "\"");
    if (at == std::string::npos || (at = json.find(':', at)) == std::string::npos) return NAN;
    while (++at < json.size() && json[at] == ' ') {}
    if (json.compare(at, 4, "true") == 0) return 1;
    if (json.compare(at, 5, "false") == 0) return 0;
    return atof(json.c_str() + at);
}
// Sends NAME to the bus and pumps frames until the event REPLY comes back (or MS pass); its JSON, or "".
std::string l2Ask(const char* name, const char* json, const std::string& reply, int ms = 3000) {
    const size_t before = g_l2Seen.size();
    eventEmit(name, json);
    for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end;) {
        gt::pump(50);
        for (size_t i = before; i < g_l2Seen.size(); i++)
            if (g_l2Seen[i].rfind(reply + " ", 0) == 0) return g_l2Seen[i].substr(reply.size() + 1);
    }
    return "";
}

const char* const kLua2Main = R"LUA(-- ViceMenu's self-test (part lua2). It answers the self-test's events with its own, "lua2.*".
local VERSION = 1
local tex = vh.texture("pic.bmp")
local drew, held = 0, 0
local seen = {}
local loads = (vh.store.get("loads", 0) or 0) + 1
vh.store.set("loads", loads)
vh.page("Lua2 test")
local cfg = vh.settings({{key = "loud", label = "Loud", default = false}})
vh.on("*", function(name) if not name:find("^lua2%.") and not name:find("^gameplug%.") then seen[#seen + 1] = name end end)
vh.on_frame(function()
  vh.draw.rect(0.02, 0.62, 0.24, 0.07, 0x202020C0)
  vh.draw.text("Lua HUD (self-test)", 0.03, 0.635, 0.025, 0xFFFFFFFF)
  if tex then vh.draw.image(tex, 0.22, 0.627, 0.03, 0) end
  drew = drew + 1
  if vh.key_down("F15") then held = held + 1 end
end)
vh.after(0, function()
  local t0, g0, f0 = vh.ticks(), vh.game_time(), drew
  vh.wait(500)
  vh.emit("lua2.waited", {ms = vh.ticks() - t0, game = vh.game_time() - g0, frames = drew - f0})
end)
vh.on("lua2.ping", function(_, v) vh.emit("lua2.pong", {got = v and v.n or -1, version = VERSION}) end)
vh.on("lua2.report", function()
  vh.emit("lua2.state", {drew = drew, tex = tex ~= nil, held = held, loads = loads, pad = vh.pad() ~= nil, loud = cfg.loud,
    seen = "," .. table.concat(seen, ",") .. ",", version = VERSION})
end)
vh.on("lua2.water", function(_, v)
  local h = vh.buffer(16)
  local ok = vh.native(0x5D9D3FC0230C96F5, {x = v.x, y = v.y, z = v.z}, h)  -- WATER::GET_WATER_HEIGHT_NO_WAVES
  vh.emit("lua2.waterh", {ok = ok, h = h:f32(0)})
end)
vh.on("lua2.features", function()
  local r = {}
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_ENTITY_COORDS", me, false)
  local ok, id = pcall(vh.marker_add, at, "objective")
  r.marker = ok and id ~= nil
  if r.marker then
    r.moved = pcall(vh.marker_move, id, {x = at.x + 5, y = at.y, z = at.z})
    r.removed = pcall(vh.marker_remove, id)
  end
  local okf, fs = pcall(vh.flow_state)
  r.flow = okf and fs ~= nil
  local okh, bits = pcall(vh.hold_saves, 0)
  r.hold = okh and bits ~= nil
  local oka, auto = pcall(vh.autosave_running)
  r.autosave = oka and auto ~= nil
  r.weapon = pcall(vh.give_weapon, me, vh.joaat("weapon_pistol"))  -- no such weapon: the player keeps what they have
  local okm, bytes = pcall(vh.mem_read, vh.game_base(), 2)
  r.mem = okm and bytes == "MZ"
  vh.emit("lua2.featured", r)
end)
local sounds = {}
vh.on("lua2.audio", function()  -- A11: a quiet tone, and three more 5, 15 and 40 m from the camera (range 20)
  local c = vh.native("CAM::GET_GAMEPLAY_CAM_COORD")
  local o = {volume = 0.1, loop = true}
  local a, why = vh.audio.play("tone.wav", o)
  local near = vh.audio.play_at("tone.wav", {x = c.x + 5, y = c.y, z = c.z}, 20, o)
  local far = vh.audio.play_at("tone.wav", {x = c.x + 15, y = c.y, z = c.z}, 20, o)
  local out = vh.audio.play_at("tone.wav", {x = c.x + 40, y = c.y, z = c.z}, 20, o)
  sounds = {a, near, far, out}
  vh.emit("lua2.audioed", {a = a or 0, near = near or 0, far = far or 0, out = out or 0, why = why or ""})
end)
vh.on("lua2.audiostop", function()
  local ok = #sounds == 4
  for _, id in ipairs(sounds) do ok = vh.audio.stop(id) and ok end
  vh.emit("lua2.audiostopped", {ok = ok})
end)
)LUA";

// Writes the test mod's main.lua (VERSION, or a syntax error when VERSION is 0).
void l2WriteMain(int version) {
    std::string text = version ? kLua2Main : "local VERSION = = 3\n";
    if (version > 1) text.replace(text.find("local VERSION = 1"), 17, "local VERSION = " + std::to_string(version) + " ");
    if (FILE* f = _wfopen(besideMe(L"scripts\\vh-lua2\\main.lua").c_str(), L"wb")) fputs(text.c_str(), f), fclose(f);
}

int g_l2Sub;
// Before the world settles: VIctory autosaves about 4 s after the player is there, and the test mod and ViceMenu's
// subscription see that save's two events.
void selftestLua2Prepare() {
    const std::wstring dir = besideMe(L"scripts\\vh-lua2"), slow = besideMe(L"scripts\\vh-lua2slow");
    toRecycleBin(dir, false), toRecycleBin(slow, false);
    CreateDirectoryW(besideMe(L"scripts").c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW(slow.c_str(), nullptr);
    if (FILE* f = _wfopen((dir + L"\\pic.bmp").c_str(), L"wb")) {  // the HUD's picture: 8 x 8, orange
        const BITMAPFILEHEADER fh{0x4D42, 54 + 8 * 8 * 3, 0, 0, 54};
        const BITMAPINFOHEADER ih{sizeof(BITMAPINFOHEADER), 8, 8, 1, 24, BI_RGB, 8 * 8 * 3, 0, 0, 0, 0};
        std::vector<BYTE> px;
        for (int i = 0; i < 64; i++) px.insert(px.end(), {0x20, 0x80, 0xFF});
        fwrite(&fh, sizeof fh, 1, f), fwrite(&ih, sizeof ih, 1, f), fwrite(px.data(), 1, px.size(), f), fclose(f);
    }
    if (FILE* f = _wfopen((dir + L"\\tone.wav").c_str(), L"wb")) {  // A11: 1 s of 440 Hz, 22,050 Hz mono 16-bit
        std::vector<int16_t> pcm(22050);
        for (size_t i = 0; i < pcm.size(); i++) pcm[i] = static_cast<int16_t>(8000 * sin(6.283185307 * 440 * i / 22050.0));
        const uint32_t data = static_cast<uint32_t>(pcm.size() * 2), riff = 36 + data, fmtLen = 16, rate = 22050, bps = 44100;
        const uint16_t pcmTag = 1, ch = 1, align = 2, bits = 16;
        fwrite("RIFF", 1, 4, f), fwrite(&riff, 4, 1, f), fwrite("WAVEfmt ", 1, 8, f), fwrite(&fmtLen, 4, 1, f);
        fwrite(&pcmTag, 2, 1, f), fwrite(&ch, 2, 1, f), fwrite(&rate, 4, 1, f), fwrite(&bps, 4, 1, f);
        fwrite(&align, 2, 1, f), fwrite(&bits, 2, 1, f), fwrite("data", 1, 4, f), fwrite(&data, 4, 1, f);
        fwrite(pcm.data(), 2, pcm.size(), f), fclose(f);
    }
    l2WriteMain(1);
    if (FILE* f = _wfopen((slow + L"\\main.lua").c_str(), L"wb"))  // 8 ms of Lua every frame
        fputs("vh.on_frame(function() local t = os.clock() while os.clock() - t < 0.008 do end end)\n", f), fclose(f);
    g_l2Sub = eventSubscribe(g_module, "*", l2Handler, nullptr);
    g_lua.loadAll(besideMe(L"scripts"));
    buildMods();
}

void selftestLua2() {
    char d[400];
    const std::wstring dir = besideMe(L"scripts\\vh-lua2"), slow = besideMe(L"scripts\\vh-lua2slow");
    const int sub = g_l2Sub;
    const lh::Mod* mod = g_lua.find("vh-lua2");
    check("lua2: the test mod loads", mod && mod->on && sub > 0, mod ? mod->error.c_str() : "not found");
    gt::pump(1500);

    // A4: a timer waits across frames
    const std::string waited = l2Last("lua2.waited");
    snprintf(d, sizeof(d), "%s", waited.c_str());
    check("A4: vh.wait(500) in a timer goes on half a second later, frames passing meanwhile",
          l2Num(waited, "ms") >= 450 && l2Num(waited, "frames") >= 2, d);

    // A3: a held key; the pad when there is one
    onKey(VK_F15, 1, 0, FALSE, FALSE, FALSE, FALSE);
    gt::pump(500);
    onKey(VK_F15, 1, 0, FALSE, FALSE, TRUE, TRUE);
    std::string state = l2Ask("lua2.report", "{}", "lua2.state");
    snprintf(d, sizeof(d), "F15 held in %g frames; a pad %s", l2Num(state, "held"), l2Num(state, "pad") == 1 ? "is there" : "is not there here (vh.pad() nil)");
    checkAccepted("A3: a mod reads a key held in the game (vh.key_down)", l2Num(state, "held") >= 5, d,
                  l2Num(state, "pad") == 1 ? nullptr : "no pad is connected, so only the key is read (the owner OKed A3 so)");

    // A1: the HUD with its picture, drawn every frame (a picture is taken)
    snprintf(d, sizeof(d), "drew %g frames, the picture %s", l2Num(state, "drew"), l2Num(state, "tex") == 1 ? "loaded" : "NOT loaded");
    check("A1: a Lua mod draws a HUD with a picture from its folder", l2Num(state, "drew") >= 10 && l2Num(state, "tex") == 1, d);
    check("A1: a picture of the HUD", shot("lua2-hud", "overlay", [] { gt::pump(1); }), "lua2-hud");

    // B1: ViceMenu (a C++ plugin) and the Lua mod, both ways
    const std::string pong = l2Ask("lua2.ping", "{\"n\":7}", "lua2.pong");
    snprintf(d, sizeof(d), "pong %s", pong.c_str());
    check("B1: a C++ plugin and a Lua mod exchange events (eventEmit, vh.on, vh.emit, eventSubscribe)", l2Num(pong, "got") == 7, d);
    // W11: the menu tree, as ViceHook's console line "menu" asks for it
    {
        const std::string tree = l2Ask("vicehook.menu.tree", "{\"id\":42}", "vicehook.menu.tree.result");
        snprintf(d, sizeof(d), "%zu bytes, id %g, starts \"%.80s\"", tree.size(), l2Num(tree, "id"), tree.c_str());
        check("W11: ViceMenu answers vicehook.menu.tree with its pages",
              l2Num(tree, "id") == 42 && tree.find("\"pages\":[{\"title\":") != std::string::npos &&
                  tree.find("\"kind\":\"page\"") != std::string::npos && tree.size() <= 32768,
              d);
    }

    // A8: a native that fills a pointer, read from Lua, against ViceMenu's own call: the water height at a point of
    // water near the player (calmWater, walk on water's call, read through its pointer in game on 2026-12-12)
    {
        const Vector3 here = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
        float h = 0, wx = 0, wy = 0;
        bool water = false;
        for (int r = 0; r <= 12 && !water; r++)
            for (int i = -r; i <= r && !water; i++)
                for (int j = -r; j <= r && !water; j++)
                    if (std::max(std::abs(i), std::abs(j)) == r && water::calmWater(vec(here.x + i * 250.f, here.y + j * 250.f, 0), &h))
                        water = true, wx = here.x + i * 250.f, wy = here.y + j * 250.f;
        char ask[128];
        snprintf(ask, sizeof(ask), "{\"x\":%.2f,\"y\":%.2f,\"z\":0}", wx, wy);
        const std::string wh = water ? l2Ask("lua2.water", ask, "lua2.waterh") : "";
        snprintf(d, sizeof(d), "water at %.0f %.0f: ViceMenu %.2f, Lua %s", wx, wy, h, water ? wh.c_str() : "(no water within 3 km)");
        check("A8: a native that fills a pointer is read from Lua (vh.buffer)", water && l2Num(wh, "ok") != 0 && fabs(l2Num(wh, "h") - h) < 0.05, d);
    }

    // A10: the game features from Lua
    const std::string feat = l2Ask("lua2.features", "{}", "lua2.featured");
    snprintf(d, sizeof(d), "%s", feat.c_str());
    check("A10: markers, the flow state, save holds, the autosave state, give weapon and memory from Lua",
          l2Num(feat, "marker") == 1 && l2Num(feat, "moved") == 1 && l2Num(feat, "removed") == 1 && l2Num(feat, "flow") == 1 &&
              l2Num(feat, "hold") == 1 && l2Num(feat, "autosave") == 1 && l2Num(feat, "weapon") == 1 && l2Num(feat, "mem") == 1, d);

    // A11: sound from Lua. Played: the voice has played samples; play_at: the volume falls with distance (0.1 at the
    // spot, range 20 m: 0.075 at 5 m, 0.025 at 15 m, 0 at 40 m). The camera may drift a little in 1 s: 0.01 of slack.
    {
        const std::string got = l2Ask("lua2.audio", "{}", "lua2.audioed");
        gt::pump(1000);
        const int ids[4] = {static_cast<int>(l2Num(got, "a")), static_cast<int>(l2Num(got, "near")),
                            static_cast<int>(l2Num(got, "far")), static_cast<int>(l2Num(got, "out"))};
        uint64_t played[4] = {};
        float vol[4] = {-1, -1, -1, -1};
        for (int i = 0; i < 4; i++) audioState(ids[i], &played[i], &vol[i]);
        snprintf(d, sizeof(d), "%s; played %llu samples; volumes %.3f %.3f %.3f %.3f", got.c_str(),
                 static_cast<unsigned long long>(played[0]), vol[0], vol[1], vol[2], vol[3]);
        check("A11, B17: a mod plays a WAV from its folder through audioPlay (the sound device took samples)",
              ids[0] > 0 && played[0] > 0 && audioPlaying(ids[0]) == 1, d);
        check("A11, B17: play_at (audioPlayAt) gets quieter with distance (5, 15 and 40 m of a 20 m range)",
              fabs(vol[1] - 0.075f) < 0.01f && fabs(vol[2] - 0.025f) < 0.01f && vol[3] == 0.0f && vol[1] > vol[2], d);
        const std::string stopped = l2Ask("lua2.audiostop", "{}", "lua2.audiostopped");
        check("A11, B17: vh.audio.stop (audioStop) stops them", l2Num(stopped, "ok") == 1 && audioPlaying(ids[0]) == -1, stopped.c_str());
        char why[128] = "";
        const int none = audioPlay((dir + L"\\no-such.wav").c_str(), 1, FALSE);
        audioError(why, sizeof(why));
        check("B17: audioPlay of a file that isn't there gives 0 and audioError says why", none == 0 && !strcmp(why, "no such file"), why);
    }

    // A15: the slow mod is named
    gt::pump(2500);
    const lh::Mod* sm = g_lua.find("vh-lua2slow");
    snprintf(d, sizeof(d), "%.1f ms a frame on average, named %d", sm ? sm->avgMs : -1.0, sm ? sm->slowSaid : 0);
    check("A15: a mod over 5 ms a frame is named", sm && sm->slowSaid, d);
    if (sm) {  // T1, on screen: the test clears the mod's "named" flag, so the same notice comes again now for a picture
        const_cast<lh::Mod*>(sm)->slowSaid = false;
        for (ULONGLONG end = GetTickCount64() + 5000; !sm->slowSaid && GetTickCount64() < end;) gt::pump(1);
        const bool again = sm->slowSaid;
        const bool pic = again && shot("lua2-slow", "overlay", [] { gt::pump(1); });
        check("A15: the slow mod's notice on screen (picture lua2-slow)", pic, again ? "named again" : "not named again within 5 s");
    }

    // A5: ViceHook's and ViceMenu's events, as the mod and ViceMenu see them
    g_open = true, tickMenuEvents(), gt::pump(300);
    g_open = false, tickMenuEvents(), gt::pump(300);
    setWanted(2), gt::pump(2500);
    const int wantedNow = PLAYER::GET_PLAYER_WANTED_LEVEL(me());  // under larp's save the game kept it at 0 (2026-12-16)
    snprintf(d, sizeof(d), "selftest: lua2: wanted level after raising it to 2: %d", wantedNow);
    logLine(d);
    clearWanted(), gt::pump(1500);
    if (const SpawnModel* car = findModel("banshee")) {
        Vehicle v;
        Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0));
        if (spawnVehicle(car->key, at, ENTITY::GET_ENTITY_HEADING(me()), &v)) {
            PED::SET_PED_INTO_VEHICLE(me(), v, -1);
            gt::pump(1000);
            leaveVehicleForTest();
            gt::pump(1000);
        }
    }
    g_saveWarningText.clear();  // M30: the autosave below should raise the warning, with this mod on
    MISC::_QUEUE_SAVEGAME_OPERATION(0);  // the free-roam autosave, on this save copy
    int lastSaving = -2;
    const ULONGLONG queued = GetTickCount64();
    auto noteSaving = [&] {  // each change of autosaveRunning, and the save events so far, for the log
        const int now = autosaveRunning();
        if (now == lastSaving) return;
        lastSaving = now;
        snprintf(d, sizeof(d), "selftest: lua2: %llu ms after queueing: autosaveRunning %d; save_started %s, save_done %s",
                 GetTickCount64() - queued, now, l2Last("save_started").empty() ? "no" : "yes", l2Last("save_done").empty() ? "no" : "yes");
        logLine(d);
    };
    // Until both save events were seen (a natural autosave counts too), queueing another after 45 s
    for (ULONGLONG end = GetTickCount64() + 240000, again = queued + 45000;  // under VIctory a queued save began after 3 min
         GetTickCount64() < end && (l2Last("save_started").empty() || l2Last("save_done").empty());) {
        noteSaving();
        if (GetTickCount64() >= again) {
            again = GetTickCount64() + 45000;
            MISC::_QUEUE_SAVEGAME_OPERATION(0);
            logLine("selftest: lua2: autosave queued again");
        }
        gt::pump(50);
    }
    noteSaving();
    ENTITY::SET_ENTITY_HEALTH(me(), 0, Entity{}, FALSE, FALSE);
    for (ULONGLONG end = GetTickCount64() + 45000; GetTickCount64() < end && l2Last("player_spawned").empty();) gt::pump(250);
    gt::pump(3000);
    const std::string beforeReload = l2Ask("lua2.report", "{}", "lua2.state");  // a reload starts the mod's list again
    g_lua.loadAll(besideMe(L"scripts"));  // mods_reloading, then mod_loaded
    buildMods();
    gt::pump(1000);
    state = l2Ask("lua2.report", "{}", "lua2.state");
    std::string both, onlyCpp, missing;
    for (const char* e : {"menu_opened", "menu_closed", "wanted_changed", "entered_vehicle", "left_vehicle", "save_started", "save_done",
                          "player_died", "player_spawned", "mods_reloading", "mod_loaded", "mission_started", "mission_ended"}) {
        const bool cpp = !l2Last(e).empty() || (std::string(e) == "mod_loaded" && !l2Last("mod_loaded").empty());
        const bool lua = (state + beforeReload).find(std::string(",") + e + ",") != std::string::npos;
        (cpp && lua ? both : cpp ? onlyCpp : missing) += std::string(e) + " ";
    }
    snprintf(d, sizeof(d), "seen by ViceMenu and the mod: %s| ViceMenu only: %s| not raised: %s", both.c_str(), onlyCpp.c_str(), missing.c_str());
    logLine((std::string("selftest: lua2 events: ") + d).c_str());
    std::string expectMissing = "mission_started mission_ended ";
    if (wantedNow == 0) expectMissing = "wanted_changed " + expectMissing;  // the game didn't change it here: no event is right
    checkAccepted("A5: the built-in events reach a Lua mod and a plugin", missing == expectMissing && onlyCpp.empty(), d,
                  wantedNow ? "missions are not started by this test, so mission_started and mission_ended are not raised"
                            : "missions are not started by this test, and the game kept the wanted level at 0 here, so "
                              "wanted_changed is not raised either");

    // M30: the warning when a save starts with a mod on, and not with the setting off. The event is raised through the bus here (this
    // layer's autosave doesn't always run, which A5 says), so ViceMenu's all-events subscription makes the notice as it does for ViceHook's own.
    {
        const lh::Mod* wm = g_lua.find("vh-lua2");
        const std::string wn = wm ? (wm->name.empty() ? wm->folder : wm->name) : "?";
        static auto emit = hookProc<decltype(::eventEmit)>("eventEmit");
        const std::string fromAutosave = g_saveWarningText;  // made by a real autosave above, when this layer had one
        auto raise = [&] {
            g_saveWarningText.clear(), g_saveWarningLast = 0;
            if (emit) emit("save_started", "{}");
            for (int i = 0; i < 60 && g_saveWarningText.empty(); i++) gt::pump(50);
            return g_saveWarningText;
        };
        const std::string viaBus = raise();
        S.saveWarning = false;
        const std::string whenOff = raise();
        S.saveWarning = true;
        snprintf(d, sizeof(d), "mod %s; by the event \"%s\"; with the setting off \"%s\"; a real autosave before made \"%s\"", wn.c_str(), viaBus.c_str(), whenOff.c_str(),
                 fromAutosave.c_str());
        check("M30: a save starting with a mod on shows the warning naming it, and not with the setting off",
              emit && wm && wm->on && viaBus.find(wn) != std::string::npos && whenOff.empty(), d);
    }

    // A6: the store survived the reload; a broken store.json doesn't stop the mod
    snprintf(d, sizeof(d), "loads %g after one reload", l2Num(state, "loads"));
    check("A6: vh.store keeps a value through a reload", l2Num(state, "loads") >= 2, d);

    // A12: vh.settings' page is listed under the mod; a change made in the menu is kept through a reload
    {
        const std::string want = trf("%s: settings", "vh-lua2");
        int sp = -1;
        for (const Item& it : g_pages[MODS_P].items)
            if (it.label == want) sp = it.page;
        Item* loud = nullptr;
        if (sp >= 0)
            for (Item& it : g_pages[sp].items)
                if (it.label == "Loud") loud = &it;
        const bool was = l2Num(state, "loud") == 1;
        if (loud) useItem(*loud);
        gt::pump(500);
        const bool changed = l2Num(l2Ask("lua2.report", "{}", "lua2.state"), "loud") == 1;
        g_lua.loadAll(besideMe(L"scripts"));
        buildMods();
        gt::pump(1000);
        const bool kept = l2Num(l2Ask("lua2.report", "{}", "lua2.state"), "loud") == 1;
        snprintf(d, sizeof(d), "%s listed: %s, Loud %s, after the switch %s, after a reload %s", want.c_str(), sp >= 0 ? "yes" : "no",
                 was ? "on" : "off", changed ? "on" : "off", kept ? "on" : "off");
        check("A12: a Lua mod's settings page is listed under it, and a change in the menu is kept", sp >= 0 && loud && !was && changed && kept, d);
        if (sp >= 0) {  // T1, on screen: the page as a player opens it from the Mods page
            g_open = true, g_stack = {0, MODS_P, sp};
            const bool pic = shot("lua2-settings", "overlay", [] { menuFrame(false); });
            snprintf(d, sizeof(d), "shown: %s", shownNow().c_str());
            g_open = false, g_stack = {0};
            check("A12: the settings page on screen (picture lua2-settings)", pic, d);
        }
    }
    if (FILE* f = _wfopen((dir + L"\\store.json").c_str(), L"wb")) fputs("{broken", f), fclose(f);
    g_lua.loadAll(besideMe(L"scripts"));
    buildMods();
    mod = g_lua.find("vh-lua2");
    const bool bad = GetFileAttributesW((dir + L"\\store.json.bad").c_str()) != INVALID_FILE_ATTRIBUTES;
    check("A6: a broken store.json is set aside and the mod still loads", mod && mod->on && bad, bad ? "store.json.bad kept" : "no store.json.bad");

    // A9: an edit reloads only that mod; a syntax error leaves the last good version running
    gt::pump(600);
    l2WriteMain(2);
    gt::pump(1500);
    std::string v2 = l2Ask("lua2.ping", "{\"n\":2}", "lua2.pong");
    l2WriteMain(0);
    gt::pump(1500);
    std::string still = l2Ask("lua2.ping", "{\"n\":3}", "lua2.pong");
    mod = g_lua.find("vh-lua2");
    snprintf(d, sizeof(d), "after the edit %s; after a syntax error %s", v2.c_str(), still.c_str());
    check("A9: editing main.lua in the game reloads that mod; a syntax error leaves the last good version running",
          l2Num(v2, "version") == 2 && l2Num(still, "version") == 2 && l2Num(still, "got") == 3 && mod && mod->on, d);

    // B2: the C++ template, when the run put it beside ViceMenu
    int myPlugin = -1;
    for (int i = 0, n = getPluginCount(); i < n; i++) {
        char name[MAX_PATH] = {};
        uint32_t err = 0;
        getPluginInfo(i, name, sizeof name, &err);
        if (!_stricmp(name, "MyPlugin.asi")) myPlugin = i;
    }
    if (myPlugin >= 0) {
        buildPlugins();
        bool listed = false;
        for (const Item& it : g_pages[PLUGINS_P].items) listed |= it.label == "My plugin";
        check("B2: the C++ template's page shows under ViceMenu > Plugins", listed, listed ? "My plugin" : "not listed");
        int mp = -1;
        for (const Item& it : g_pages[PLUGINS_P].items)
            if (it.label == "My plugin") mp = it.page;
        if (mp >= 0) {  // T1, on screen: the plugin's page as a player opens it from Plugins
            g_open = true, g_stack = {0, PLUGINS_P, mp};
            const bool pic = shot("b2-plugin-page", "overlay", [] { menuFrame(false); });
            snprintf(d, sizeof(d), "shown: %s", shownNow().c_str());
            g_open = false, g_stack = {0};
            check("B2: the plugin's page on screen (picture b2-plugin-page)", pic, d);
        }
    }
    eventUnsubscribe(sub);
    toRecycleBin(dir, false), toRecycleBin(slow, false);
    g_lua.loadAll(besideMe(L"scripts"));
    buildMods();
}

// ---- R5 (ViceMenu 2, part one): the word "r5" runs these parts, one per row.
Ped stSpawnPed(uint64_t key, float ahead) {
    Ped p = me(), e{};
    Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p, vec(0, ahead, 0));
    spawnPed(key, at, ENTITY::GET_ENTITY_HEADING(p) + 180.f * kRad, &e);
    return e;
}

bool stBack(const char* what) {
    const bool back = backToOwn() && !g_ownPed.valid();
    check((std::string(what) + ": back to the own character").c_str(), back, back ? "back" : "not back");
    return back;
}

void logUnder(const char* what, Entity e, const char* who);  // below

// Whether E, just made, falls to the ground by itself: its height over the ground now and 5 s later, with what the game
// says about its physics. ASKED is the z it was asked for: it can be down before the first reading. A log line, not
// a check: the run is there to find out.
void dropLog(const char* what, Entity e, float asked) {
    char d[500], name[120];
    auto says = [e] {
        char s[120];
        snprintf(s, sizeof(s), "physics %d, static %d, waits for the ground %d, frozen %d", ENTITY::DOES_ENTITY_HAVE_PHYSICS(e) != FALSE,
                 ENTITY::IS_ENTITY_STATIC(e) != FALSE, ENTITY::IS_ENTITY_WAITING_FOR_WORLD_COLLISION(e) != FALSE, ENTITY::_IS_ENTITY_FROZEN(e) != FALSE);
        return std::string(s);
    };
    const float h0 = heightOverGround(e, 50.f), z0 = ENTITY::GET_ENTITY_COORDS(e, FALSE).z;
    const std::string first = says();
    float low = z0;
    int moved = -1;  // ms until it had moved 5 cm up or down
    const ULONGLONG start = GetTickCount64();
    for (; GetTickCount64() < start + 5000 && ENTITY::DOES_ENTITY_EXIST(e); WAIT(0)) {
        const float z = ENTITY::GET_ENTITY_COORDS(e, FALSE).z;
        low = std::min(low, z);
        if (moved < 0 && std::fabs(z - z0) > 0.05f) moved = static_cast<int>(GetTickCount64() - start);
    }
    snprintf(name, sizeof(name), "drop: %s", what);
    if (!ENTITY::DOES_ENTITY_EXIST(e)) return stInfo(name, "gone within 5 s");
    const float h1 = heightOverGround(e, 50.f), z1 = ENTITY::GET_ENTITY_COORDS(e, FALSE).z;
    snprintf(d, sizeof(d), "its middle over the ground: %.2f m at the start, %.2f m 5 s later; z asked %.2f, first %.2f, then %.2f, lowest %.2f; first moved after %d ms; at the start: %s; 5 s later: %s",
             h0, h1, asked, z0, z1, low, moved, first.c_str(), says().c_str());
    stInfo(name, d);
    snprintf(name, sizeof(name), "feet: under %s after its fall", what);
    logUnder(name, e, "it is");
    // Then as the game's own scripts do: wait for the ground around it, then wake it. Does it come down after that?
    bool loaded = false;
    for (const ULONGLONG end = GetTickCount64() + 5000; !loaded && GetTickCount64() < end && ENTITY::DOES_ENTITY_EXIST(e); WAIT(0))
        loaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) != FALSE;
    PHYSICS::ACTIVATE_PHYSICS(e);
    WAIT(3000);
    snprintf(name, sizeof(name), "drop, woken: %s", what);
    if (!ENTITY::DOES_ENTITY_EXIST(e)) return stInfo(name, "gone within 3 s");
    snprintf(d, sizeof(d), "its middle over the ground: %.2f m before the call, %.2f m 3 s later; z %.2f, then %.2f; the ground around it was loaded %d; 3 s later: %s",
             h1, heightOverGround(e, 50.f), z1, ENTITY::GET_ENTITY_COORDS(e, FALSE).z, loaded, says().c_str());
    stInfo(name, d);
}

// How high the middle of M is over the ground when it stands: an ordinary ped of that model, made as the menu makes one,
// then put with its feet on the ground under it. -1 when that can't be measured. The one it is made as is logged first.
float standsAt(const SpawnModel& m) {
    const float asked = ENTITY::GET_ENTITY_COORDS(me(), FALSE).z;  // the menu makes it as high as the player's middle
    const Ped p = spawnModel(SPAWN_PED, m);
    if (!p.valid()) return -1.f;
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
    dropLog(m.name, p, asked);
    Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    const float over = heightOverGround(p, 50.f);
    float stands = -1.f;
    if (over >= 0) {
        at.z -= over;
        teleport(p, at);
        WAIT(2000);
        stands = heightOverGround(p, 50.f);
        char name[120];
        snprintf(name, sizeof(name), "feet: under %s where it was put down", m.name);
        logUnder(name, p, "it is");
    }
    deletePed(p);
    return stands;
}

// Change model puts the new body on the ground: three models in a row, then back. Right after each change the body is
// where it still is 2 s later, as high as an ordinary ped of that model STANDS. One put too high drops in that time, or
// hangs there.
void feetStay(const char* what, float stands) {
    char d[300], name[120];
    const float h0 = heightOverGround(me(), 50.f), z0 = ENTITY::GET_ENTITY_COORDS(me(), FALSE).z;  // far down: heights add up when nothing falls
    snprintf(name, sizeof(name), "feet: under %s right after the change", what);
    logUnder(name, me(), "it is");
    float top = z0;
    for (ULONGLONG end = GetTickCount64() + 2000; GetTickCount64() < end; WAIT(0)) top = std::max(top, ENTITY::GET_ENTITY_COORDS(me(), FALSE).z);
    const float h1 = heightOverGround(me(), 50.f), z1 = ENTITY::GET_ENTITY_COORDS(me(), FALSE).z;
    snprintf(d, sizeof(d), "its middle over the ground: %.2f m right after, %.2f m 2 s later; z %.2f, then %.2f, highest %.2f; standing it is %.2f m", h0, h1, z0, z1, top, stands);
    snprintf(name, sizeof(name), "feet: under %s 2 s later", what);
    logUnder(name, me(), "it is");
    snprintf(name, sizeof(name), "feet: %s stands where it was put", what);
    if (stands < 0) return check((std::string("SETUP ") + name).c_str(), false, d);  // nothing to compare with
    check(name, std::fabs(h0 - stands) < 0.2f && std::fabs(h1 - stands) < 0.2f && std::fabs(z1 - z0) < 0.2f && top - z0 < 0.2f, d);
}

// Five rays straight down at AT, the centre and 0.3 m to each side, from FROMZ. TRUE when all five hit the map (no car,
// ped or object) within 0.1 m of each other. LOW and HIGH: what they hit. TEXT gets every hit.
bool flatMap(Vector3 at, float fromZ, Entity ignore, float* low, float* high, std::string* text = nullptr) {
    static auto ray = hookProc<decltype(::raycast)>("raycast");
    const float side[5][2] = {{0, 0}, {0.3f, 0}, {-0.3f, 0}, {0, 0.3f}, {0, -0.3f}};
    bool map = true;
    *low = 1e9f, *high = -1e9f;
    for (const auto& o : side) {
        const Vector3 from = vec(at.x + o[0], at.y + o[1], fromZ), to = vec(from.x, from.y, fromZ - 50.f);
        VhRayHit hit{};
        const bool got = ray && ray(&from, &to, VH_RAY_ALL, ignore, VH_RAY_THROUGH_GLASS, &hit) == 1;
        map = map && got && !hit.entity.valid();
        if (got) *low = std::min(*low, hit.pos.z), *high = std::max(*high, hit.pos.z);
        if (!map && !text) return false;
        char s[60];
        if (!got) snprintf(s, sizeof(s), " none");
        else if (hit.entity.valid()) snprintf(s, sizeof(s), " z %.2f model %016llx", hit.pos.z, static_cast<unsigned long long>(modelKey(hit.entity)));
        else snprintf(s, sizeof(s), " z %.2f map", hit.pos.z);
        if (text) *text += s;
    }
    return map && *high - *low <= 0.1f;
}

// Where the part's bodies stand, from the player's feet: X to the right, Y ahead. As spawnModel and spawnGuard make them.
struct FeetPlace { const char* name; float x, y; };
constexpr FeetPlace kFeetPlaces[] = {{"the player", 0, 0}, {"5 m ahead", 0, 5}, {"the bodyguard's place", 1.5f, -2}};

// The nearest flat, clear spot within 60 m of C (the test start's own spot has a chair on it, 2026-12-26): the three places
// flat, and nothing but map, no step over 0.3 m, from 4 m behind to 7 m ahead and 2.5 m to each side. Off the road if there
// is one, else the nearest on it. The rays start 30 m up, so nothing is over it either. None within 3 m of NOTTHESE.
bool clearSpot(const Vector3 c, const std::vector<Vector3>& notThese, Vector3* spot, float* heading, char* why, size_t n) {
    float low, high;
    int looked = 0, flats = 0, rays = 0;
    bool found = false, road = false;
    // A few rays a frame: the game's scripts share the ray results.
    auto rest = [&](int used) { if ((rays += used) >= 150) rays = 0, WAIT(0); };
    auto from = [](Vector3 at, float h, float x, float y) {
        return vec(at.x + std::cos(h) * x - std::sin(h) * y, at.y + std::sin(h) * x + std::cos(h) * y, at.z);
    };
    std::vector<std::pair<int, int>> grid;
    for (int gx = -12; gx <= 12; gx++)
        for (int gy = -12; gy <= 12; gy++) grid.push_back({gx, gy});
    std::stable_sort(grid.begin(), grid.end(), [](auto a, auto b) { return a.first * a.first + a.second * a.second < b.first * b.first + b.second * b.second; });
    for (size_t g = 0; g < grid.size() && (!found || road); g++) {
        const Vector3 at = vec(c.x + grid[g].first * 5.f, c.y + grid[g].second * 5.f, c.z);
        if (std::any_of(notThese.begin(), notThese.end(), [&](const Vector3& v) { return std::hypot(v.x - at.x, v.y - at.y) < 3.f; })) continue;
        looked++, rest(5);
        if (!flatMap(at, c.z + 30.f, me(), &low, &high)) continue;
        if (low < c.z - 2.5f || high > c.z + 2.f) continue;  // the sea's floor, a roof
        const float z = (low + high) / 2;
        flats++;
        const bool onRoad = PATHFIND::IS_POINT_ON_ROAD(vec(at.x, at.y, z), Vehicle{}) != 0;
        if (onRoad && found) continue;  // a nearer one on the road is there already
        for (int turn = 0; turn < 4; turn++) {
            const float h = turn * 90.f * kRad;
            float bottom = z, top = z;
            bool ok = true;
            for (const FeetPlace& p : kFeetPlaces) {
                rest(5);
                ok = flatMap(from(at, h, p.x, p.y), c.z + 30.f, me(), &low, &high);
                if (!ok) break;
                bottom = std::min(bottom, low), top = std::max(top, high);
            }
            if (!ok || top - bottom > 0.3f) continue;
            static auto ray = hookProc<decltype(::raycast)>("raycast");
            for (float y = -4.f; ok && y <= 7.f; y += 0.5f)
                for (float x = -2.5f; ok && x <= 2.5f; x += 0.5f) {
                    Vector3 a = from(at, h, x, y), b = a;
                    a.z = c.z + 30.f, b.z = c.z - 20.f;
                    VhRayHit hit{};
                    ok = ray(&a, &b, VH_RAY_ALL, me(), VH_RAY_THROUGH_GLASS, &hit) == 1 && !hit.entity.valid() && std::fabs(hit.pos.z - z) <= 0.3f;
                    rest(1);
                }
            if (!ok) continue;
            found = true, road = onRoad, *spot = vec(at.x, at.y, z), *heading = h;
            break;
        }
    }
    if (found)
        snprintf(why, n, "%d spots looked at, %d flat; taken: %.2f %.2f %.2f, heading %.2f, %.0f m away%s", looked, flats, spot->x, spot->y, spot->z, *heading,
                 std::hypot(spot->x - c.x, spot->y - c.y), road ? ", on a road" : "");
    else snprintf(why, n, "%d spots looked at, %d flat, none clear", looked, flats);
    return found;
}

void goToTestStart();  // below
void logUnderPlayer(const char* what);  // below
void selftestFeet() {
    char d[300];
    leaveVehicleForTest();
    goToTestStart();
    logUnderPlayer("feet: under the player after the teleport");
    const float over = heightOverGround(me(), 50.f);
    snprintf(d, sizeof(d), "its middle over the ground: %.2f m", over);
    stInfo("feet: the own body after the teleport", d);
    // Then the own body goes with its feet on the ground of a clear spot, and its height there is the one to compare with.
    // What stands far away may not be loaded yet, so it is looked at again from where the player really stands, before
    // anything is made, and searched again from there. Three tries.
    const float startZ = ENTITY::GET_ENTITY_COORDS(me(), FALSE).z;
    std::vector<Vector3> failed;
    bool clear = false;
    for (int go = 1; go <= 3 && !clear; go++) {
        Vector3 spot{}, c = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
        float heading = 0;
        c.z = startZ;
        const bool found = clearSpot(c, failed, &spot, &heading, d, sizeof(d));
        stInfo("feet: a flat, clear spot", ("try " + std::to_string(go) + ": " + d).c_str());
        if (found) teleport(me(), spot), ENTITY::SET_ENTITY_HEADING(me(), heading);
        WAIT(3000);
        if (!found) continue;
        failed.push_back(spot);
        clear = true;
        for (const FeetPlace& p : kFeetPlaces) {
            const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(p.x, p.y, 0.f));
            float low, high;
            std::string hits;
            clear = flatMap(at, at.z + 3.f, me(), &low, &high, &hits) && clear;
            stInfo((std::string("feet: the ground before anything is made, ") + p.name).c_str(), ("hits below:" + hits).c_str());
        }
    }
    if (!clear) return check("SETUP feet: a flat, clear spot", false, "none in three tries, see the lines before");
    const float own = heightOverGround(me(), 50.f), asked = ENTITY::GET_ENTITY_COORDS(me(), FALSE).z;
    snprintf(d, sizeof(d), "its middle over the ground: %.2f m", own);
    stInfo("feet: the own body put on the ground", d);
    logUnderPlayer("feet: under the player on the ground");
    // What the menu makes 5 m in front of the player (the guard behind): does it fall to the ground by itself? No car: one
    // changed what stood around it (2026-12-26).
    const std::vector<uint64_t> recent = g_recent;
    if (const Ped g = spawnGuard(); g.valid()) dropLog("a bodyguard", g, asked), dismissGuards(), deletePed(g);
    else check("SETUP drop: a bodyguard", false, "not made");
    const char* starts[] = {"a_f_m_aa_corporate_formal_mixed_high_00", "crm_dog_", "crr_alligator_american_m_00"};
    const SpawnModel* models[std::size(starts)] = {};
    float stands[std::size(starts)] = {};
    for (size_t s = 0; s < std::size(starts); s++) {  // before the first change, so the changes come in a row
        for (int g = 0; g < kPeds.count && !models[s]; g++)
            for (int i = 0; i < kPeds.groups[g].count && !models[s]; i++)
                if (!strncmp(kPeds.groups[g].models[i].name, starts[s], strlen(starts[s]))) models[s] = &kPeds.groups[g].models[i];
        stands[s] = models[s] ? standsAt(*models[s]) : -1.f;
    }
    g_recent = recent;
    g_dirtyPages = true;
    int changes = 0;
    for (size_t s = 0; s < std::size(starts); s++) {
        const bool changed = models[s] && changeModelSteady(*models[s]);
        if (changed) feetStay(models[s]->name, stands[s]), changes++;
        else check("feet: the model changes", false, models[s] ? models[s]->name : starts[s]);
    }
    if (changes && stBack("feet")) feetStay("the own body", own);
}

// M11: one model of every ped category spawns; play as and wear the look of the nearest NPC; a saved look; animals.
void selftestPeds() {
    char d[400];
    int models = 0;
    for (int g = 0; g < kPeds.count; g++) models += kPeds.groups[g].count;
    snprintf(d, sizeof(d), "%d models in %d categories", models, kPeds.count);
    check("peds: the list holds every ped model of the game's files", models >= 2540, d);
    for (int g = 0; g < kPeds.count; g++) {
        const SpawnGroup& sg = kPeds.groups[g];
        std::string tried;
        Ped e{};
        for (int i = 0; i < sg.count && i < 3 && !e.valid(); i++) {  // the first that spawns of the first three
            e = stSpawnPed(sg.models[i].key, 4.f);
            BOOL seen = e.valid() && ENTITY::DOES_ENTITY_EXIST(e) && ENTITY::IS_ENTITY_VISIBLE(e);
            tried += std::string(tried.empty() ? "" : ", ") + sg.models[i].name + (seen ? " spawned" : e.valid() ? " hidden" : " refused");
            if (!seen) deletePed(e), e = Ped{};
        }
        snprintf(d, sizeof(d), "%s", tried.c_str());
        check((std::string("peds: ") + sg.title + " spawns").c_str(), e.valid(), d);
        deletePed(e);
        WAIT(0);
    }
    // Play as the nearest NPC: a ped made 3 m ahead is the nearest one
    const SpawnModel* amb = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    // On screen (tests/shots): from behind the player, the spot 3 m ahead before and after the ped is made
    const Vector3 fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(me());
    const Vector3 behind = vec(-fw.x * 4.f, -fw.y * 4.f, 2.f);
    gt::picture("ped-before", me(), behind, 300);
    Ped own = me(), npc = amb ? stSpawnPed(amb->key, 3.f) : Ped{};
    WAIT(1000);
    gt::picture("ped-spawned", me(), behind, 300);
    WAIT(500);
    Ped near_ = nearestPed();
    // The one made 3 m ahead, or one measured closer than it (someone walking by)
    const Vector3 meAt = ENTITY::GET_ENTITY_COORDS(own, FALSE);
    const float dMade = npc.valid() ? gt::dist(meAt, ENTITY::GET_ENTITY_COORDS(npc, FALSE)) : 1e9f;
    const float dNear = near_.valid() ? gt::dist(meAt, ENTITY::GET_ENTITY_COORDS(near_, FALSE)) : 1e9f;
    const bool same = near_.valid() && near_ == npc, closer = near_.valid() && near_ != own && dNear <= dMade;
    snprintf(d, sizeof(d), "made one at %.1f m, found %s at %.1f m", dMade, same ? "it" : "another", dNear);
    checkAccepted("peds: the nearest NPC is found", same || closer, d, same || !closer ? nullptr : "a ped walking by was closer");
    const bool played = playAs(npc) && me() == npc && me() == g_modelPed;
    snprintf(d, sizeof(d), "player ped %016llx:%016llx, own %016llx:%016llx", (unsigned long long)me().a, (unsigned long long)me().b,
             (unsigned long long)own.a, (unsigned long long)own.b);
    check("peds: play as the nearest NPC", played, d);
    if (played) stBack("play as");
    deletePed(npc);
    // Wear the nearest NPC's look: the player becomes a new ped of that NPC's model
    npc = amb ? stSpawnPed(amb->key, 3.f) : Ped{};
    WAIT(500);
    const uint64_t want = npc.valid() ? modelKey(npc) : 0;
    const bool wore = wearLook(npc) && me() != npc && modelKey(me()) == want && want;
    snprintf(d, sizeof(d), "model %016llx, wanted %016llx", (unsigned long long)modelKey(me()), (unsigned long long)want);
    check("peds: wear the nearest NPC's look", wore, d);
    // Saved looks: kept in ViceMenu.ini, and one becomes the player again
    const auto lookWas = g_savedLooks;
    const bool saved = wore && saveLook() && g_savedLooks.front() == want &&
                       settingsText().find(vm::hex64(want)) != std::string::npos;
    check("peds: a look is saved in ViceMenu.ini", saved, saved ? "saved" : "not saved");
    deletePed(npc);
    if (wore) stBack("wear the look");
    bool again = false;
    if (saved) {
        buildSavedLooks();
        for (auto& it : g_pages[LOOKS_SAVED_P].items)
            if (!again && it.label == lookName(want) && it.action) it.action(), again = true;
        again = again && modelKey(me()) == want;
        check("peds: a saved look is put on again", again, again ? "the saved model" : "not");
        if (me() != own) stBack("saved look");
    }
    g_savedLooks = lookWas;
    // Animals: become one, and each ability does what it says
    const SpawnModel* dog = nullptr;
    const SpawnModel* bird = nullptr;
    for (int g = 0; g < kPeds.count; g++)
        for (int i = 0; i < kPeds.groups[g].count; i++) {
            const SpawnModel& m = kPeds.groups[g].models[i];
            if (!dog && !strncmp(m.name, "crm_dog_", 8)) dog = &m;
            if (!bird && !strncmp(m.name, "crb_crow_", 9)) bird = &m;
        }
    if (dog && changeModelSteady(*dog)) {
        Ped a = me();
        check("animals: the player is an animal", ENTITY::GET_IS_ANIMAL(a) != FALSE, dog->name);
        float z0 = ENTITY::GET_ENTITY_COORDS(a, FALSE).z, top = z0;
        animalJump();
        for (int i = 0; i < 40; i++, WAIT(25)) top = std::max(top, ENTITY::GET_ENTITY_COORDS(a, FALSE).z);
        snprintf(d, sizeof(d), "z %.2f, highest %.2f", z0, top);
        check("animals: jump", top - z0 > 1.f, d);
        Ped victim = amb ? stSpawnPed(amb->key, 1.8f) : Ped{};
        const int hp0 = ENTITY::GET_ENTITY_HEALTH(victim);
        const bool bit = animalAttack(victim);
        WAIT(200);
        snprintf(d, sizeof(d), "%.1f m away, its health %d -> %d", gt::dist(ENTITY::GET_ENTITY_COORDS(a, FALSE), ENTITY::GET_ENTITY_COORDS(victim, FALSE)),
                 hp0, ENTITY::GET_ENTITY_HEALTH(victim));
        check("animals: bite a ped", bit && ENTITY::GET_ENTITY_HEALTH(victim) < hp0, d);
        deletePed(victim);
        stBack("dog");
    } else {
        check("animals: the player is an animal", false, dog ? dog->name : "no dog in the list");
    }
    if (bird && changeModelSteady(*bird)) {
        Ped a = me();
        float z0 = ENTITY::GET_ENTITY_COORDS(a, FALSE).z, top = z0;
        bool flew = animalFly();
        for (int i = 0; i < 50; i++, WAIT(100)) top = std::max(top, ENTITY::GET_ENTITY_COORDS(a, FALSE).z);
        snprintf(d, sizeof(d), "%s: z %.1f, highest %.1f", bird->name, z0, top);
        check("animals: a bird flies", flew && top - z0 > 5.f, d);
        stBack("bird");
    } else {
        check("animals: a bird flies", false, bird ? bird->name : "no crow in the list");
    }
}

// One frame with no traffic near the player: nothing new spawns (the multipliers last one frame, so traffic is back once
// the calls stop) and the closest vehicle within 20 m that isn't the player's own is deleted.
void keepVehiclesAway() {
    VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0.f);
    Vehicle v = nearestVehicle(ENTITY::GET_ENTITY_COORDS(mover(), FALSE), 20.f, [](Vehicle c) { return !sameEntity(c, mover()); });
    if (!v.valid()) return;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
}

// Standing on something, judged apart from the teleport's own ground search: after a second the player is not in
// the air, not falling, under 3 m above the ground, and its height moved under half a metre in that second.
// Standing: still for a second, not in the air, near the ground. A player put down on a slope or a step can take a few
// seconds to come to rest, so it is asked up to 10 times, a second apart.
// EACH runs every frame of the waits.
bool standsOnGround(char* why, size_t n, void (*each)() = nullptr) {
    const Entity e = mover();
    auto wait = [&] {
        for (ULONGLONG end = GetTickCount64() + 1000; GetTickCount64() < end; WAIT(0)) {
            if (each) each();
            tickWaypointTeleport();
        }
    };
    wait();
    float z0 = ENTITY::GET_ENTITY_COORDS(e, FALSE).z;
    bool ok = false;
    // Up to 10 s: in a live street the player can be knocked over by a car after the landing and roll a few metres
    // (0.17.0's release pass: z 5.0 -> 3.1 in the 6th second), so a still second can come later.
    for (int tries = 0; tries < 10 && !ok; tries++) {
        wait();
        const float z1 = ENTITY::GET_ENTITY_COORDS(e, FALSE).z, above = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(e, FALSE);
        const bool air = ENTITY::IS_ENTITY_IN_AIR(e) != FALSE, falling = PED::IS_PED_FALLING(me()) != FALSE;
        const bool ragdoll = PED::IS_PED_RAGDOLL(me()) != FALSE;
        ok = !air && !falling && !ragdoll && above < 3.f && std::fabs(z1 - z0) < 0.5f;
        snprintf(why, n, "z %.1f -> %.1f, %.1f m above ground, in air %d, falling %d, ragdoll %d, after %d s", z0, z1, above,
                 air, falling, ragdoll, tries + 2);
        z0 = z1;
    }
    return ok;
}

// What is under E, for the log, called WHO there: five rays straight down from its middle, one at the centre and four
// 0.3 m to the sides, each with the height it hit and the model when that is a vehicle, ped or object.
void logUnder(const char* what, Entity e, const char* who) {
    static auto ray = hookProc<decltype(::raycast)>("raycast");
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    char d[600];
    int used = snprintf(d, sizeof(d), "%s at %.2f %.2f %.2f, attached %d; hits below:", who, at.x, at.y, at.z, ENTITY::IS_ENTITY_ATTACHED(e) != FALSE);
    const float side[5][2] = {{0, 0}, {0.3f, 0}, {-0.3f, 0}, {0, 0.3f}, {0, -0.3f}};
    for (const auto& o : side) {
        const Vector3 from = vec(at.x + o[0], at.y + o[1], at.z), to = vec(from.x, from.y, at.z - 30.f);
        VhRayHit hit{};
        const int got = ray ? ray(&from, &to, VH_RAY_ALL, e, VH_RAY_THROUGH_GLASS, &hit) : -2;
        const size_t left = sizeof(d) - used;
        if (got != 1) used += snprintf(d + used, left, " none (%d)", got);
        else if (hit.entity.valid()) used += snprintf(d + used, left, " z %.2f model %016llx", hit.pos.z, static_cast<unsigned long long>(modelKey(hit.entity)));
        else used += snprintf(d + used, left, " z %.2f map", hit.pos.z);
    }
    stInfo(what, d);
}
void logUnderPlayer(const char* what) { logUnder(what, mover(), "player"); }

// The player has no thing under the feet and isn't inside one: only the ground or the map counts as ground. WHY gets the
// models, for the log. No answer from the rays is a no.
bool clearOfThings(char* why, size_t n) {
    static auto ray = hookProc<decltype(::raycast)>("raycast");
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    const float side[5][2] = {{0, 0}, {0.3f, 0}, {-0.3f, 0}, {0, 0.3f}, {0, -0.3f}};
    bool asked = ray != nullptr, on = false;
    uint64_t under = 0;
    for (int i = 0; i < 5 && ray; i++) {
        const Vector3 from = vec(at.x + side[i][0], at.y + side[i][1], at.z), to = vec(from.x, from.y, at.z - 30.f);
        VhRayHit hit{};
        const int got = ray(&from, &to, VH_RAY_ALL, mover(), VH_RAY_THROUGH_GLASS, &hit);
        if (got < 0 || (!i && got != 1)) asked = false;
        if (got == 1 && hit.entity.valid() && !on) on = true, under = modelKey(hit.entity);
    }
    float ground = 0;
    Entity thing{};
    const bool got = groundZ(at, &ground);
    const uint64_t inside = got ? thingAround(at, ground, mover(), &thing) : 0;
    snprintf(why, n, "rays %d, on a thing %d %016llx, inside %016llx", asked && got, on, static_cast<unsigned long long>(under),
             static_cast<unsigned long long>(inside));
    return asked && got && !on && !thing.valid();
}

// Until a trip's landing isn't watched any more: a thing that gets solid late still moves the player
void waitForWatch(void (*each)()) {
    for (ULONGLONG end = GetTickCount64() + 60000; (g_tp.phase || g_watchUntil) && GetTickCount64() < end; WAIT(0)) each(), tickWaypointTeleport();
}

// How E stands, for the log: its speed, if it is in the air, on its wheels or frozen, and the nearest other vehicle.
void logStanding(const char* what, Entity e) {
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
    const bool car = ENTITY::IS_ENTITY_A_VEHICLE(e) != FALSE;
    const Vehicle v = nearestVehicle(at, 50.f, [e](Vehicle c) { return !sameEntity(c, e); });
    const Vector3 o = v.valid() ? ENTITY::GET_ENTITY_COORDS(v, FALSE) : Vector3{};
    char d[400];
    int used = snprintf(d, sizeof(d), "%s at %.2f %.2f %.2f, speed %.2f m/s, %.2f m above ground, in air %d, on all wheels %d (-1: no vehicle), frozen %d, "
                        "collision loaded %d; ", car ? "vehicle" : "player", at.x, at.y, at.z, ENTITY::GET_ENTITY_SPEED(e),
                        ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(e, FALSE), ENTITY::IS_ENTITY_IN_AIR(e) != FALSE,
                        car ? VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(e) != FALSE : -1, ENTITY::_IS_ENTITY_FROZEN(e) != FALSE,
                        ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) != FALSE);
    if (v.valid()) snprintf(d + used, sizeof(d) - used, "nearest other vehicle: model %016llx at %.2f %.2f %.2f, %.2f m away",
                            static_cast<unsigned long long>(modelKey(v)), o.x, o.y, o.z, gt::dist(at, o));
    else snprintf(d + used, sizeof(d) - used, "no other vehicle in 50 m");
    stInfo(what, d);
}

// Word "waypoint": four trips to a spot inside a hedge (958.2 659.9), where the player ended on top of it in 0.34.0's and
// 0.36.0's release checks, each with a trip to an open spot before it, which has to land where it was asked. The trip
// has to have moved the player off that spot too: rays that don't see the hedge would call it free, in the check as well.
// First the control, the same trip without the step aside: it says where the player ends then.
void selftestWaypoint() {
    char d[600], stand[320];
    // What level rays from 3 m out see on their way to the asked spot, and one from 12 m up: the hedge, or why it wasn't found
    auto logHedge = [&](float ground) {
        static auto ray = hookProc<decltype(::raycast)>("raycast");
        int used = snprintf(d, sizeof(d), "ground %.2f, from 8 sides and from above:", ground);
        for (int a = 0; a <= 8; a++) {
            const Vector3 from = a == 8 ? vec(958.2f, 659.9f, ground + 12.f)
                                        : vec(958.2f + std::cos(a * 0.7853982f) * 3.f, 659.9f + std::sin(a * 0.7853982f) * 3.f, ground + 1.2f);
            const Vector3 to = vec(958.2f, 659.9f, a == 8 ? ground : ground + 1.2f);
            VhRayHit hit{};
            const int got = ray ? ray(&from, &to, VH_RAY_ALL, mover(), VH_RAY_THROUGH_GLASS, &hit) : -2;
            if (got != 1) used += snprintf(d + used, sizeof(d) - used, " none (%d);", got);
            else used += snprintf(d + used, sizeof(d) - used, " %.2f m %016llx;", gt::dist(hit.pos, to),
                                  hit.entity.valid() ? static_cast<unsigned long long>(modelKey(hit.entity)) : 0ull);
        }
        stInfo("waypoint: what stands at the asked spot (distance to it and model, 0 for the map)", d);
    };
    auto trip = [&](float x, float y, bool aside = true) {
        teleportToward(vec(x, y, 0.f), "the self-test's spot", 30000);
        if (!aside) g_tp.aside = -2;
        for (ULONGLONG end = GetTickCount64() + 95000; g_tp.phase && GetTickCount64() < end; WAIT(0))
            keepVehiclesAway(), tickWaypointTeleport();
        return !g_tp.phase && g_tp.landed;
    };
    // The control: the same trip without the step aside. The hedge has to be there, or the four trips can't tell anything.
    {
        const bool landed = trip(958.2f, 659.9f, false);
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
        const float ground = g_tp.ground;
        const uint64_t thing = landed ? thingAround(vec(958.2f, 659.9f, at.z), ground, mover()) : 0;
        float top = at.z;
        for (ULONGLONG end = GetTickCount64() + 11000; GetTickCount64() < end; WAIT(0)) {
            keepVehiclesAway(), tickWaypointTeleport();
            top = std::max(top, ENTITY::GET_ENTITY_COORDS(mover(), FALSE).z);
        }
        const Vector3 now = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
        snprintf(d, sizeof(d), "landed %d at %.2f %.2f %.2f, ground %.2f, the spot is inside %016llx, highest z %.2f in 11 s, then %.2f %.2f %.2f, inside %016llx",
                 landed, at.x, at.y, at.z, ground, static_cast<unsigned long long>(thing), top, now.x, now.y, now.z,
                 static_cast<unsigned long long>(landed ? thingAround(now, ground, mover()) : 0));
        stInfo(thing ? "waypoint: the control, without the step aside" : "waypoint: the control found no hedge, SETUP", d);
        logUnderPlayer("waypoint: under the player after the control");
        logHedge(landed ? ground : at.z - 1.f);
        shot("waypoint-control");
    }
    for (int i = 1; i <= 4; i++) {
        const bool open = trip(658.4f, 359.9f);
        const Vector3 o = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
        const float ox = o.x - 658.4f, oy = o.y - 359.9f;
        snprintf(d, sizeof(d), "trip %d, landed %d, at %.2f %.2f %.2f", i, open, o.x, o.y, o.z);
        check("waypoint: an open spot stays where it was asked", open && ox * ox + oy * oy < 0.25f, d);
        const bool landed = trip(958.2f, 659.9f);
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
        logUnderPlayer("waypoint: under the player after the landing");
        float top = at.z;
        for (ULONGLONG end = GetTickCount64() + 11000; GetTickCount64() < end; WAIT(0)) {
            keepVehiclesAway(), tickWaypointTeleport();
            top = std::max(top, ENTITY::GET_ENTITY_COORDS(mover(), FALSE).z);
        }
        waitForWatch(keepVehiclesAway);
        stand[0] = 0;
        const bool stands = landed && standsOnGround(stand, sizeof(stand), keepVehiclesAway);
        char things[120];
        const bool clear = clearOfThings(things, sizeof(things));
        const Vector3 now = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
        float ground = 0;
        const bool got = groundZ(now, &ground);
        const uint64_t thing = got ? thingAround(now, ground, mover()) : 0;
        logUnderPlayer("waypoint: under the player at the end");
        logHedge(got ? ground : at.z - 1.f);
        const float mx = g_tp.dest.x - 958.2f, my = g_tp.dest.y - 659.9f, moved = std::sqrt(mx * mx + my * my);
        snprintf(d, sizeof(d), "trip %d, landed %d at %.2f %.2f %.2f, highest z %.2f in 11 s, now %.2f %.2f %.2f, ground %.2f, moved %.1f m, inside %016llx; %s; %s", i,
                 landed, at.x, at.y, at.z, top, now.x, now.y, now.z, ground, moved, static_cast<unsigned long long>(thing), things, stand);
        const float ax = now.x - 958.2f, ay = now.y - 659.9f;
        const bool good = !g_tp.phase && stands && got && clear && moved > 0.5f && ax * ax + ay * ay < 6.5f * 6.5f;
        check("waypoint: beside the hedge, on the ground", good, d);
        if (i == 1 || !good) shot("waypoint-hedge");
    }
}

// For tools/placelist.py: every land place, visited in turn, logged when the game has no ground and no water there, or
// its ground is under water ("noworld: <hash> <name>"). Word "noworld" visits the regions (about an hour), "noworldall"
// the activity spots too; it checks nothing.
void selftestNoWorld() {
    char l[200];
    int seen = 0, empty = 0;
    const Vector3 start = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    const bool spots = selftestOnly("noworldall");  // the 2,190 activity spots too: about three hours, not one
    for (const MapPlace& p : kPlaces) {
        if (p.water || !p.in || (!spots && p.kind >= 7)) continue;
        seen++;
        const Vector3 d = vec(p.x, p.y, 0.f);
        float z = 0, w = 0;
        bool ground = false;
        // One hop, then frames go by before the first ground probe: in the frame of the hop the collision check still
        // speaks for the old spot, and a probe there faulted inside the game (2026-12-16, three in a row switch it off).
        teleport(mover(), vec(d.x, d.y, holdZ(d)));
        WAIT(500);
        int faults = 0, loadedFor = 0;
        for (ULONGLONG end = GetTickCount64() + 10000; !ground && faults < 2 && GetTickCount64() < end; WAIT(250)) {
            ENTITY::FREEZE_ENTITY_POSITION(mover(), TRUE);
            STREAMING::REQUEST_COLLISION_AT_COORD(vec(d.x, d.y, holdZ(d)));
            loadedFor = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(mover()) ? loadedFor + 1 : 0;
            bool faulted = false;
            ground = loadedFor >= 2 && groundZ(d, &z, &faulted);
            faults += faulted;
        }
        ENTITY::FREEZE_ENTITY_POSITION(mover(), FALSE);
        if (faults) {
            snprintf(l, sizeof(l), "noworld fault: %08X %s: the ground probe faulted", p.hash, p.name);
            logLine(l);
            // back where the sweep started, loaded, for a probe that returns: it ends ViceHook's run of faults
            teleport(mover(), start);
            for (ULONGLONG end = GetTickCount64() + 5000; GetTickCount64() < end && !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(mover()); WAIT(100)) {}
            WAIT(1000);
            float z2;
            groundZ(start, &z2);
            continue;
        }
        const bool wet = water::calmWater(vec(d.x, d.y, 500.f), &w);
        if (!ground && !wet) {
            empty++;
            snprintf(l, sizeof(l), "noworld: %08X %s", p.hash, p.name);
            logLine(l);
        } else if (ground && wet && w > z + 0.5f) {  // the ground there is under water: the player would land in it
            empty++;
            snprintf(l, sizeof(l), "noworld: %08X %s (ground %.1f under water at %.1f)", p.hash, p.name, z, w);
            logLine(l);
        }
    }
    snprintf(l, sizeof(l), "noworld: %d of %d land places have no ground and no water", empty, seen);
    logLine(l);
}

// M14: each scenario category plays a sample: the player's on the player, an animal one on an animal of the species
// its name gives (bird chicken: a chicken), made 4 m ahead. The game's own scenario state says it took.
bool usingScenario(Ped p) { return PED::IS_PED_USING_ANY_SCENARIO(p, FALSE) || TASK::PED_HAS_USE_SCENARIO_TASK(p); }
void selftestAnimations() {
    char d[300];
    int total = 0;
    for (const ScenarioGroup& g : kScenarioGroups) total += g.count;
    snprintf(d, sizeof(d), "%d scenarios in %zu categories", total, std::size(kScenarioGroups));
    check("animations: the list holds the game's scenarios (742 or more)", total >= 742, d);
    leaveVehicleForTest();
    const Vector3 fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(me());
    const Vector3 side = vec(fw.y * 3.f, -fw.x * 3.f, 1.f);
    gt::picture("anim-before", me(), side, 300);
    // The picture: lying on the ground on the back, a pose that shows plainly from above. The first ones of Sit and Lie
    // down need a chair or a beach chair, so the ped stands, though the game says the scenario plays (M29 runs).
    for (const ScenarioGroup& g : kScenarioGroups)
        for (int i = 0; i < g.count; i++)
            if (!strcmp(g.items[i].name, "lying ground onback male average")) {
                playScenario(g.items[i].hash);
                bool on = false;
                for (int k = 0; k < 40 && !on; k++, WAIT(100)) on = usingScenario(me());
                WAIT(3000);  // down on the ground
                gt::picture("anim-playing", me(), side, 300);
                stopScenario();
                for (int k = 0; k < 30 && usingScenario(me()); k++) WAIT(100);
                WAIT(500);
            }
    for (const ScenarioGroup& g : kScenarioGroups) {
        std::string what = std::string("animations: ") + g.title + " plays";
        if (!g.animal) {
            // Up to five of the category in turn: some play only at a prop or a spot of their own (carry a box)
            std::string didnt;
            bool on = false, off = true;
            const Scenario* sc = nullptr;
            for (int i = 0; i < g.count && i < 5 && !on; i++) {
                sc = &g.items[i];
                playScenario(sc->hash);
                for (int k = 0; k < 40 && !on; k++, WAIT(100)) on = usingScenario(me());
                stopScenario();
                // the game's own exit: a lean or a kneel plays one first, which took more than 0.8 s in an M29 run
                for (int k = 0; k < 30 && usingScenario(me()); k++) WAIT(100);
                off = !usingScenario(me());
                if (!on) didnt += std::string(didnt.empty() ? "" : ", ") + sc->name;
            }
            snprintf(d, sizeof(d), "%s: playing %d, stopped %d; didn't play: %s", sc ? sc->name : "none", on, off,
                     didnt.empty() ? "none" : didnt.substr(0, 150).c_str());
            check(what.c_str(), on && off, d);
            continue;
        }
        // an animal of the species the scenario's name gives ("land mammal armadillo ...": armadillo), up to five tries
        auto animalFor = [](const std::string& n) -> const SpawnModel* {
            const size_t a = n.find(' '), b = a == std::string::npos ? a : n.find(' ', a + 1);
            if (b == std::string::npos) return nullptr;
            const std::string sp = "_" + n.substr(b + 1, n.find(' ', b + 1) - b - 1) + "_";
            for (int gi = 0; gi < kPeds.count; gi++)
                for (int m = 0; m < kPeds.groups[gi].count; m++)
                    if (!strncmp(kPeds.groups[gi].models[m].name, "cr", 2) && strstr(kPeds.groups[gi].models[m].name, sp.c_str()))
                        return &kPeds.groups[gi].models[m];
            return nullptr;
        };
        std::string didnt, played;
        int tries = 0;
        bool on = false;
        for (int i = 0; i < g.count && tries < 5 && !on; i++) {
            const SpawnModel* who = animalFor(g.items[i].name);
            if (!who) continue;
            tries++;
            Ped a = stSpawnPed(who->key, 4.f);
            if (a.valid()) {
                TASK::TASK_START_SCENARIO_IN_PLACE_HASH(a, g.items[i].hash, -1, TRUE, 0, ENTITY::GET_ENTITY_HEADING(a), FALSE);
                for (int k = 0; k < 40 && !on; k++, WAIT(100)) on = usingScenario(a);
                deletePed(a);
            }
            (on ? played : didnt) += std::string((on ? played : didnt).empty() ? "" : ", ") + g.items[i].name + " on " + who->name;
        }
        snprintf(d, sizeof(d), "playing: %s; didn't play: %s", played.empty() ? "none" : played.c_str(),
                 didnt.empty() ? "none" : didnt.substr(0, 150).c_str());
        check(what.c_str(), on, tries ? d : "no animal model of a species these scenarios name");
    }
    // Clips (M14): one of each group, from the first dictionaries, on the player; the game says it plays
    int groups = 0;
    std::string got;
    for (const ClipGroup& g : kClipGroups) {
        bool on = false;
        std::string which;
        for (int i = 0; i < g.count && i < 3 && !on; i++) {
            const std::string all = g.dicts[i].clips;
            const std::string clip = all.substr(0, all.find('|'));
            const int dh = static_cast<int>(vm::joaat(g.dicts[i].dict)), ch = static_cast<int>(vm::joaat(clip.c_str()));
            if (!playClip(me(), g.dicts[i].dict, clip.c_str(), true)) continue;
            for (int k = 0; k < 30 && !on; k++, WAIT(100)) on = ENTITY::IS_ENTITY_PLAYING_ANIM(me(), dh, ch, 3) != FALSE;
            TASK::STOP_ANIM_TASK(me(), dh, ch, 1.f);
            which = std::string(g.dicts[i].dict) + " " + clip;
            WAIT(300);
        }
        groups += on;
        got += std::string(got.empty() ? "" : "; ") + g.title + (on ? ": plays (" : ": no (") + which.substr(0, 60) + ")";
    }
    TASK::CLEAR_PED_TASKS(me(), TRUE, FALSE);
    snprintf(d, sizeof(d), "%d of %zu: %s", groups, std::size(kClipGroups), got.substr(0, 250).c_str());
    check("animations: a clip of each group plays on the player", groups == static_cast<int>(std::size(kClipGroups)), d);
}

// M16: a loadout is saved, then given back to a ped with no weapons (Change model's new ped), and a preset gives its
// weapons. The game's own HAS_PED_GOT_WEAPON says what each ped holds. The list and the own character as before.
void selftestWeapons() {
    char d[300];
    leaveVehicleForTest();
    giveWeapon(me(), 0x63701876);  // the Duke 1922: at least one weapon to save
    WAIT(500);
    const auto loadoutsWere = g_loadouts;
    const std::vector<uint32_t> held = heldWeapons();
    const bool saved = saveLoadout() && g_loadouts.back().weapons == held;
    const std::string name = saved ? g_loadouts.back().name : "";
    snprintf(d, sizeof(d), "%zu weapons held, saved as %s; in ViceMenu.ini %d", held.size(), name.c_str(),
             saved && settingsText().find(" " + name + "\n") != std::string::npos);
    check("weapons: the weapons held are saved as a loadout", saved && settingsText().find(" " + name) != std::string::npos, d);
    // a new ped of another model holds nothing: the loadout gives every weapon back
    const Ped own = me();
    const SpawnModel* pm = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    const bool changed = pm && changeModelSteady(*pm);
    WAIT(1000);
    const size_t bare = heldWeapons().size();
    const int got = changed && saved ? giveLoadout(g_loadouts.back().weapons) : 0;
    snprintf(d, sizeof(d), "the new ped held %zu; after the loadout %d of %zu", bare, got, held.size());
    check("weapons: a saved loadout gives its weapons back", changed && saved && bare < held.size() && got == static_cast<int>(held.size()), d);
    // a preset: each of its weapons held afterwards
    const std::vector<uint32_t> heavy = presetWeapons(kLoadoutPresets[3]);
    const int heavyGot = giveLoadout(heavy);
    snprintf(d, sizeof(d), "%s: %d of %zu held", kLoadoutPresets[3].name, heavyGot, heavy.size());
    check("weapons: a preset gives its weapons", !heavy.empty() && heavyGot == static_cast<int>(heavy.size()), d);
    if (changed) backToOwn();
    // gun modes: each one's effect on a target 6 m ahead, applied as a shot at it would
    const char* why = "applied as a shot at the target would apply it: the self-test doesn't fire the gun";
    auto target = [] {
        Entity t{};
        const SpawnModel* box = findModel("prop_am_barrel_biohazard_01a");
        if (box) spawnObject(box->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0)), &t);
        WAIT(500);
        return t;
    };
    Entity t = target();
    const bool deleted = applyGunMode(1, t) && (WAIT(300), !ENTITY::DOES_ENTITY_EXIST(t));
    checkAccepted("weapons: gun mode Delete deletes the target", deleted, deleted ? "gone" : "still there", why);
    // Push on a car: a spawned prop doesn't move at all, by a force or even a set velocity (probe, 2026-12-17)
    t = Entity{};
    if (kVehicles.count && kVehicles.groups[0].count)
        spawnVehicle(kVehicles.groups[0].models[0].key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 7, 0)), ENTITY::GET_ENTITY_HEADING(me()), &t);
    WAIT(1000);
    Vector3 a = ENTITY::GET_ENTITY_COORDS(t, FALSE);
    applyGunMode(2, t);
    WAIT(1000);
    const float pushed = t.valid() ? gt::dist(a, ENTITY::GET_ENTITY_COORDS(t, FALSE)) : 0.f;
    snprintf(d, sizeof(d), "a car moved %.1f m in 1 s", pushed);
    checkAccepted("weapons: gun mode Push throws the target", pushed > 1.f, d, why);
    applyGunMode(3, t);
    a = ENTITY::GET_ENTITY_COORDS(t, FALSE);
    ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(t, 1, vec(0, 0, 40.f), FALSE, FALSE, TRUE, FALSE);
    WAIT(1000);
    const float frozenMoved = t.valid() ? gt::dist(a, ENTITY::GET_ENTITY_COORDS(t, FALSE)) : 99.f;
    snprintf(d, sizeof(d), "moved %.2f m under a push once frozen", frozenMoved);
    checkAccepted("weapons: gun mode Freeze holds the target", t.valid() && frozenMoved < 0.2f, d, why);
    const Vector3 tAt = ENTITY::GET_ENTITY_COORDS(t, FALSE), meWas = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    applyGunMode(5, t);
    WAIT(500);
    const float toTarget = gt::dist(ENTITY::GET_ENTITY_COORDS(me(), FALSE), tAt);
    snprintf(d, sizeof(d), "%.1f m from the target after", toTarget);
    checkAccepted("weapons: gun mode Teleport to takes the player to the target", toTarget < 4.f, d, why);  // on a car's roof
    teleport(me(), meWas);
    if (t.valid()) applyGunMode(1, t);
    g_loadouts = loadoutsWere;
    g_dirtyPages = true;
    snprintf(d, sizeof(d), "own character %d, %zu loadouts as before", sameEntity(me(), own), g_loadouts.size());
    check("weapons: put back as it was", sameEntity(me(), own) && heldWeapons().size() >= held.size(), d);
}

// M18: one object of each category spawns 5 m ahead (up to three tried), then it is deleted. The game says it exists.
void selftestObjects() {
    char d[300];
    int total = 0;
    for (const SpawnShelf& s : kProps)
        for (int g = 0; g < s.count; g++) total += s.groups[g].count;
    snprintf(d, sizeof(d), "%d objects in %zu categories", total, std::size(kProps));
    check("objects: the list holds every object model of the game's files (26,531 or more)", total >= 26531, d);
    leaveVehicleForTest();
    for (const SpawnShelf& s : kProps) {
        std::string didnt, made;
        for (int g = 0, tried = 0; g < s.count && made.empty() && tried < 3; g++)
            for (int i = 0; i < s.groups[g].count && made.empty() && tried < 3; i++, tried++) {
                const SpawnModel& m = s.groups[g].models[i];
                const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 5, 0));
                Entity e{};
                if (spawnObject(m.key, at, &e) && e.valid()) {
                    WAIT(300);
                    if (ENTITY::DOES_ENTITY_EXIST(e)) made = m.name;
                    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
                }
                if (made.empty()) didnt += std::string(didnt.empty() ? "" : ", ") + m.name;
            }
        snprintf(d, sizeof(d), "made %s; refused: %s", made.empty() ? "none" : made.c_str(), didnt.empty() ? "none" : didnt.substr(0, 180).c_str());
        check((std::string("objects: ") + s.title + " spawns").c_str(), !made.empty(), d);
    }
    // spawn by a typed name and by a typed key: each makes the object (the prop editor's list grows by one)
    const size_t before = g_props.size();
    const bool byName = spawnTyped("prop_am_barrel_biohazard_01a") && g_props.size() == before + 1;
    const bool byKey = spawnTyped(vm::hex64(vm::name64("prop_am_barrel_biohazard_01a"))) && g_props.size() == before + 2;
    snprintf(d, sizeof(d), "by name %d, by key %d (%zu -> %zu props)", byName, byKey, before, g_props.size());
    check("objects: spawn by a typed name and by a typed key", byName && byKey, d);
    // a typed key outside the lists goes by what the game says it is
    int wrong[3] = {}, seen[3] = {};
    forEachModel([&](const SpawnModel& m, int k) {
        if (seen[k] < 25) seen[k]++, wrong[k] += gameKind(m.key) != k;
    });
    snprintf(d, sizeof(d), "vehicles %d of %d wrong, objects %d of %d, peds %d of %d", wrong[SPAWN_VEHICLE], seen[SPAWN_VEHICLE],
             wrong[SPAWN_OBJECT], seen[SPAWN_OBJECT], wrong[SPAWN_PED], seen[SPAWN_PED]);
    check("objects: the game tells a ped's, a vehicle's and an object's key apart",
          seen[0] && seen[1] && seen[2] && !wrong[0] && !wrong[1] && !wrong[2], d);
    while (g_props.size() > before) {
        Entity e = g_props.back().e;
        if (ENTITY::DOES_ENTITY_EXIST(e)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
        g_props.pop_back();
    }
}

// M18 bodyguards: one is made and is in the player's group, follows when the player moves 15 m off, and fights a ped
// it is sent at (the game says it is in combat with it, or the ped was hurt). Recruiting the nearest NPC adds it to
// the group. The squad and the peds made are gone afterwards.
void goToTestStart();  // below
void selftestGuards() {
    char d[300];
    leaveVehicleForTest();
    goToTestStart();  // open sand, away from the props the objects part leaves where it ran
    dismissGuards();
    const Ped g = spawnGuard();
    const bool member = g.valid() && PED::IS_PED_GROUP_MEMBER(g, playerGroup(), FALSE);
    snprintf(d, sizeof(d), "made %d, in the player's group %d", g.valid(), member);
    check("bodyguards: one is made and joins the player's group", member, d);
    if (!g.valid()) return;
    // follow: the player 15 m ahead, the guard comes after
    // 15 m off on dry ground the guard can walk to: from the start beach "ahead" can be the sea (M29 run, 2026-12-17)
    Vector3 there = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 15, 0));
    for (const Vector3& off : {vec(0, 15, 0), vec(0, -15, 0), vec(15, 0, 0), vec(-15, 0, 0)}) {
        const Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), off);
        float gz = 0, wz = 0;
        if (groundZ(p, &gz) && !(water::calmWater(vec(p.x, p.y, 500.f), &wz) && wz > gz)) {
            there = vec(p.x, p.y, gz + 1.f);
            break;
        }
    }
    teleport(me(), there);
    const float d0 = gt::dist(ENTITY::GET_ENTITY_COORDS(g, FALSE), ENTITY::GET_ENTITY_COORDS(me(), FALSE));
    float d1 = d0;
    for (int k = 0; k < 200 && d1 > 6.f; k++, WAIT(100), tickGuards()) d1 = gt::dist(ENTITY::GET_ENTITY_COORDS(g, FALSE), ENTITY::GET_ENTITY_COORDS(me(), FALSE));
    snprintf(d, sizeof(d), "%.1f m away after the player moved, %.1f m after up to 20 s", d0, d1);
    check("bodyguards: the bodyguard follows", d0 > 10.f && d1 <= 6.f, d);
    // fight: a ped 10 m ahead, the guard sent at it
    Ped t{};
    const SpawnModel* amb = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    if (amb) spawnPed(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 10, 0)), 0.f, &t);
    bool fought = false;
    int hp0 = t.valid() ? ENTITY::GET_ENTITY_HEALTH(t) : 0;
    if (t.valid() && guardsAttack(t))
        for (int k = 0; k < 100 && !fought; k++, WAIT(100))
            fought = PED::IS_PED_IN_COMBAT(g, t) || ENTITY::GET_ENTITY_HEALTH(t) < hp0 || ENTITY::IS_ENTITY_DEAD(t);
    snprintf(d, sizeof(d), "target made %d; in combat or hurt %d (health %d -> %d)", t.valid(), fought, hp0,
             t.valid() ? ENTITY::GET_ENTITY_HEALTH(t) : 0);
    check("bodyguards: the bodyguard fights the ped it is sent at", fought, d);
    if (t.valid()) deletePed(t);
    // recruit: a ped 3 m ahead is the nearest NPC
    Ped r = amb ? stSpawnPed(amb->key, 3.f) : Ped{};
    WAIT(500);
    const bool joined = r.valid() && addGuard(nearestPed()) && PED::IS_PED_GROUP_MEMBER(g_guards.back(), playerGroup(), FALSE);
    snprintf(d, sizeof(d), "%zu in the squad", g_guards.size());
    check("bodyguards: the nearest NPC is recruited", joined && g_guards.size() == 2, d);
    dismissGuards();
    if (r.valid() && ENTITY::DOES_ENTITY_EXIST(r)) deletePed(r);
    snprintf(d, sizeof(d), "squad %zu, guard exists %d", g_guards.size(), ENTITY::DOES_ENTITY_EXIST(g));
    check("bodyguards: dismissed, none left", g_guards.empty() && !ENTITY::DOES_ENTITY_EXIST(g), d);
}

// M17 controls: auto drive moves the car with no one at the keys; a flying car 30 m up stays up, and falls once fly
// is off. The car is gone afterwards and the player is on foot where it started.
void goToTestStart();  // below
void selftestVehicles() {
    char d[300];
    leaveVehicleForTest();
    // from the start beach: the game finds a road node only where its paths are loaded, and in the M29 runs the part
    // began wherever the parts before left the player (no node found); a probe from the beach found one 30 m off
    goToTestStart();
    const Vector3 start = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    const SpawnModel* m = kVehicles.count && kVehicles.groups[0].count ? &kVehicles.groups[0].models[0] : nullptr;
    Vehicle car{};
    // On the nearest road, facing along it: in the start's parking lot the game's driver barely moved with any style
    // (0 to 7 m in 8 s; M29 runs and a probe, 2026-12-17). Else 6 m ahead, as before.
    alignas(16) Vector3 node{};
    alignas(16) float nodeHeading[4] = {};
    const bool road = PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(start, reinterpret_cast<Any>(&node), reinterpret_cast<Any>(nodeHeading), 1, 3.f, FALSE) &&
                      gt::dist(start, node) < 300.f;
    snprintf(d, sizeof(d), "nearest road %d at %.0f %.0f %.0f, %.0f m away, heading %.0f", road, node.x, node.y, node.z, gt::dist(start, node), nodeHeading[0]);
    stInfo("vehicles: where the car is made", d);
    if (m && road) spawnVehicle(m->key, vec(node.x, node.y, node.z + 0.5f), nodeHeading[0], &car);
    else if (m) spawnVehicle(m->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0)), ENTITY::GET_ENTITY_HEADING(me()), &car);
    if (car.valid()) PED::SET_PED_INTO_VEHICLE(me(), car, -1), WAIT(1500);
    snprintf(d, sizeof(d), "%s, in it %d", m ? m->name : "no vehicle in the list", car.valid() && sameEntity(myVehicle(), car));
    check("vehicles: a car is made and the player is in it", car.valid() && sameEntity(myVehicle(), car), d);
    if (!car.valid() || !sameEntity(myVehicle(), car)) return;
    // siren: each stage read back with the game's own getters
    {
        int ok = 0;
        std::string got;
        for (int stage : {2, 1, 0}) {
            setSiren(stage);
            WAIT(1500);
            const bool on = VEHICLE::IS_VEHICLE_SIREN_ON(car) != FALSE, audio = VEHICLE::IS_VEHICLE_SIREN_AUDIO_ON(car) != FALSE;
            ok += on == (stage > 0) && audio == (stage == 2);  // the player drives, so sound plays when not muted
            got += std::string(got.empty() ? "" : ", ") + kSirenNames[stage] + ": on " + (on ? "1" : "0") + " audio " + (audio ? "1" : "0");
        }
        snprintf(d, sizeof(d), "%s", got.c_str());
        check("vehicles: siren stages (off, lights only, lights and sound)", ok == 3, d);
    }
    // auto drive
    const Vector3 a0 = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    S.autoDrive = autoDrive(true);
    // up to 15 s: at 9 fps on the second PC the driver once hadn't started after 8 s (M29 run, 2026-12-17)
    float moved = 0;
    ULONGLONG t0 = GetTickCount64();
    for (; GetTickCount64() - t0 < 15000 && moved <= 10.f; WAIT(250)) moved = gt::dist(a0, ENTITY::GET_ENTITY_COORDS(car, FALSE));
    S.autoDrive = false;
    autoDrive(false);
    snprintf(d, sizeof(d), "moved %.1f m in %.1f s", moved, (GetTickCount64() - t0) / 1000.f);
    check("vehicles: auto drive drives the car", moved > 10.f, d);
    // fly
    const Vector3 c = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    ENTITY::SET_ENTITY_COORDS(car, vec(c.x, c.y, c.z + 30.f), FALSE, FALSE, FALSE, FALSE, -1.f);
    // the menu's own frame (tickFly) doesn't run while the self-test waits: run it here, as the menu does each frame
    auto frames = [](int ms) { for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end; WAIT(0)) tickFly(); };
    S.fly = true;
    frames(500);
    const float z0 = ENTITY::GET_ENTITY_COORDS(car, FALSE).z;
    frames(3000);
    const float z1 = ENTITY::GET_ENTITY_COORDS(car, FALSE).z;
    S.fly = false;
    frames(3000);
    const float z2 = ENTITY::GET_ENTITY_COORDS(car, FALSE).z;
    snprintf(d, sizeof(d), "flying: %.1f -> %.1f m in 3 s; fly off: %.1f m 3 s later", z0, z1, z2);
    check("vehicles: a flying car stays up, and falls once fly is off", std::fabs(z1 - z0) < 2.f && z1 - z2 > 5.f, d);
    // as it was
    leaveVehicleForTest();
    Vehicle gone = car;
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&gone));
    teleport(me(), start);
    WAIT(500);
}

// Push and Fly go where the camera points (word "camangles"). Both once read the camera's radians as degrees, so they
// went almost north whatever the camera did. The way the camera looks is measured without its angles: from where the
// camera is to what it follows. Each step runs again with the old maths, and that one has to miss.
struct Look { bool ok; float x, y; };  // level, length 1
Look lookAt(Entity followed) {
    const Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD(), p = ENTITY::GET_ENTITY_COORDS(followed, FALSE);
    const float x = p.x - c.x, y = p.y - c.y, len = std::sqrt(x * x + y * y);
    return len > 0.5f && len < 50.f ? Look{true, x / len, y / len} : Look{};
}
// Degrees between two level ways, 0 to 180.
float degreesOff(float ax, float ay, float bx, float by) { return std::fabs(std::atan2(ax * by - ay * bx, ax * bx + ay * by)) / kRad; }
Dir oldCameraWay() {
    const Vector3 r = CAM::GET_GAMEPLAY_CAM_ROT(2);
    return cameraDirection(r.x * 0.0174533f, r.z * 0.0174533f);
}
// Turns the camera until it looks 60 degrees or more away from north, with the right stick through the control pipe (the
// run script sends it: no real input). KEEP runs each frame meanwhile. False when it still looks north or can't be measured.
bool lookAwayFromNorth(Entity followed, const char* name, const std::function<void()>& keep) {
    auto wait = [&](int ms) { for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end; WAIT(0)) if (keep) keep(); };
    const bool script = GetFileAttributesW(besideMe(L"shots\\.on").c_str()) != INVALID_FILE_ATTRIBUTES;
    char d[300];
    for (int turns = 0;; turns++) {
        const Look w = lookAt(followed);
        const Vector3 r = CAM::GET_GAMEPLAY_CAM_ROT(2);
        const bool idle = CAM::IS_CINEMATIC_IDLE_CAM_RENDERING() != FALSE;
        const float north = w.ok ? degreesOff(0.f, 1.f, w.x, w.y) : 0.f;
        snprintf(d, sizeof(d), "%s, %d turns: camera rotation %.3f %.3f %.3f, looks along %.2f %.2f, %.0f degrees from north, measured %d, idle camera %d",
                 name, turns, r.x, r.y, r.z, w.x, w.y, north, w.ok, idle);
        stInfo("camangles: the camera", d);
        if (w.ok && !idle && north >= 60.f) return true;
        if (!script || turns == 6) return false;
        const std::string ask = std::string("camangles-") + name + std::to_string(turns);
        logLine(("selftest: pipeask " + ask + " pad RX=1 1500").c_str());
        const std::wstring done = besideMe(L"shots\\") + std::wstring(ask.begin(), ask.end()) + L".done";
        for (ULONGLONG end = GetTickCount64() + 10000; GetTickCount64() < end && !DeleteFileW(done.c_str());) wait(100);
        wait(2500);  // the press itself, then the camera at rest
    }
}
void selftestCameraAngles() {
    char d[300];
    leaveVehicleForTest();
    goToTestStart();
    const Vector3 start = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    const SpawnModel* m = kVehicles.count && kVehicles.groups[0].count ? &kVehicles.groups[0].models[0] : nullptr;
    auto remove = [](Vehicle v) {
        if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
        WAIT(500);
    };
    if (!m) return stInfo("camangles SETUP", "no vehicle in the list: nothing was tested");
    if (!lookAwayFromNorth(me(), "foot", nullptr))
        return stInfo("camangles SETUP", "the camera could not be turned away from north: nothing was tested");
    {
        const Look w = lookAt(me());
        const Dir now = cameraWay(), old = oldCameraWay();
        const float offNow = degreesOff(w.x, w.y, now.x, now.y), offOld = degreesOff(w.x, w.y, old.x, old.y);
        snprintf(d, sizeof(d), "%.0f degrees off the way it looks; the old maths %.0f", offNow, offOld);
        check("camangles: the camera's direction is the way it looks", offNow < 30.f && offOld > 45.f, d);
    }
    // Push, then the same push with the old maths. The car hangs 30 m up with no gravity, so no wheel, wall or traffic
    // turns it (run 1 on the ground, beside a house: 101 degrees off). Where it went in the second after gives the way.
    for (const bool old : {false, true}) {
        const char* what = old ? "camangles: control, Push with the old maths misses the camera's way" : "camangles: Push throws a car the way the camera looks";
        Look w = lookAt(me());
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
        Vehicle car{};
        if (w.ok) spawnVehicle(m->key, vec(p.x + w.x * 8.f, p.y + w.y * 8.f, p.z + 0.5f), std::atan2(-w.x, w.y) / 2.f, &car);
        const bool made = car.valid() && ENTITY::DOES_ENTITY_EXIST(car);
        if (made) {
            WAIT(1000);
            VEHICLE::SET_VEHICLE_GRAVITY(car, FALSE);
            ENTITY::SET_ENTITY_COORDS(car, vec(p.x + w.x * 8.f, p.y + w.y * 8.f, p.z + 30.f), FALSE, FALSE, FALSE, FALSE, -1.f);
            for (ULONGLONG end = GetTickCount64() + 1500; GetTickCount64() < end; WAIT(0)) ENTITY::SET_ENTITY_VELOCITY(car, vec(0, 0, 0));
        }
        w = lookAt(me());
        if (!car.valid() || !ENTITY::DOES_ENTITY_EXIST(car) || !w.ok || degreesOff(0.f, 1.f, w.x, w.y) < 60.f) {
            snprintf(d, sizeof(d), "%s: car made %d, camera measured %d: not tested", what, car.valid(), w.ok);
            stInfo("camangles SETUP", d);
            remove(car);
            continue;
        }
        const Vector3 a = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        const bool touching = ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(car) != FALSE;
        bool hit = false;
        if (old) pushAlong(car, oldCameraWay());
        else applyGunMode(2, car);
        std::string steps;
        Vector3 b = a;
        float lx = 0, ly = 0, len = 0;  // the step before
        for (int i = 0; i < 4; i++) {
            WAIT(250);
            const Vector3 was = b;
            b = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            hit |= !touching && ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(car);
            // A car that hits something turns or stops on its way, and one pushed the wrong way, or not at all, does
            // neither: that one has to fail
            const float sx = b.x - was.x, sy = b.y - was.y, step = std::sqrt(sx * sx + sy * sy);
            hit |= len > 0.1f && (step < len / 3.f || degreesOff(lx, ly, sx, sy) > 30.f);
            lx = sx, ly = sy, len = step;
            snprintf(d, sizeof(d), " %.2f %.2f %.2f,", b.x - a.x, b.y - a.y, b.z - a.z);
            steps += d;
        }
        const float x = b.x - a.x, y = b.y - a.y, gone = std::sqrt(x * x + y * y), off = degreesOff(w.x, w.y, x, y);
        snprintf(d, sizeof(d), "looks along %.2f %.2f; moved each 250 ms%s %.0f degrees off, %.1f m up, touched before %d", w.x, w.y, steps.c_str(), off,
                 a.z - p.z, touching);
        const bool right = gone > 0.5f && (old ? off > 45.f : off < 30.f);
        // Touching before the push: the game's flag can't tell a crash after it, and one in the first 250 ms doesn't show in
        // the steps either
        if (touching || hit || a.z - p.z < 20.f) stInfo("camangles SETUP", (std::string(what) + ": it hit or touched something, or wasn't in the air: not tested. " + d).c_str());
        else check(what, right, d);
        remove(car);
    }
    // Fly: the menu's own tickFly with a speed in place of W, 30 m up. The camera follows the car, so its way is measured
    // on every frame of the flight and averaged.
    const Look w0 = lookAt(me());
    Vehicle car{};
    if (w0.ok) spawnVehicle(m->key, vec(start.x + w0.x * 8.f, start.y + w0.y * 8.f, start.z + 0.5f), std::atan2(-w0.x, w0.y), &car);
    if (car.valid()) PED::SET_PED_INTO_VEHICLE(me(), car, -1), WAIT(1500);
    if (!car.valid() || !sameEntity(myVehicle(), car)) {
        stInfo("camangles SETUP", "no car with the player in it: Fly was not tested");
    } else {
        S.fly = true;
        ENTITY::SET_ENTITY_COORDS(car, vec(start.x, start.y, start.z + 30.f), FALSE, FALSE, FALSE, FALSE, -1.f);
        for (ULONGLONG end = GetTickCount64() + 2000; GetTickCount64() < end; WAIT(0)) tickFly(0.f);
        for (const bool old : {false, true}) {
            const char* what = old ? "camangles: control, Fly with the old maths misses the camera's way" : "camangles: Fly goes the way the camera looks";
            if (!lookAwayFromNorth(car, old ? "flyold" : "fly", [] { tickFly(0.f); })) {
                snprintf(d, sizeof(d), "%s: the camera could not be turned away from north: not tested", what);
                stInfo("camangles SETUP", d);
                continue;
            }
            const Vector3 a = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            float wx = 0, wy = 0;
            int frames = 0;
            for (ULONGLONG end = GetTickCount64() + 700; GetTickCount64() < end; WAIT(0), frames++) {
                const Look w = lookAt(car);
                if (w.ok) wx += w.x, wy += w.y;
                if (old) flyAlong(car, oldCameraWay(), 20.f);
                else tickFly(20.f);
            }
            const Vector3 b = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            const float gone = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y)), off = degreesOff(wx, wy, b.x - a.x, b.y - a.y);
            snprintf(d, sizeof(d), "looked along %.2f %.2f over %d frames; the car went %.1f %.1f m, %.0f degrees off", wx / (frames ? frames : 1),
                     wy / (frames ? frames : 1), frames, b.x - a.x, b.y - a.y, off);
            check(what, gone > 3.f && (old ? off > 45.f : off < 30.f), d);
            for (ULONGLONG end = GetTickCount64() + 1500; GetTickCount64() < end; WAIT(0)) tickFly(0.f);
        }
        ENTITY::SET_ENTITY_COORDS(car, vec(start.x, start.y, start.z + 0.5f), FALSE, FALSE, FALSE, FALSE, -1.f);
        S.fly = false;
        tickFly(0.f);  // gravity back
        WAIT(1000);
    }
    leaveVehicleForTest();
    remove(car);
    teleport(me(), start);
    WAIT(500);
}

// For tools/scenariolist.py: every people scenario, played once where the player stands; the ones the game doesn't
// start are logged ("noplay: <hash> <name>"). Word "noplay"; it takes about 45 minutes and checks nothing.
void selftestNoPlay() {
    char l[200];
    int tried = 0, didnt = 0;
    leaveVehicleForTest();
    for (const ScenarioGroup& g : kScenarioGroups) {
        if (g.animal) continue;
        for (int i = 0; i < g.count; i++) {
            tried++;
            playScenario(g.items[i].hash);
            bool on = false;
            for (int k = 0; k < 30 && !on; k++, WAIT(100)) on = usingScenario(me());
            stopScenario();
            WAIT(300);
            if (!on) {
                didnt++;
                snprintf(l, sizeof(l), "noplay: %08X %s", g.items[i].hash, g.items[i].name);
                logLine(l);
            }
        }
    }
    snprintf(l, sizeof(l), "noplay: %d of %d people scenarios didn't start where the player stands", didnt, tried);
    logLine(l);
}

// M12: the map's regions as places; 50 of them, spread over the list, each lands on the ground. Water and the regions
// outside every county (open sea around the map) are left out of the sample.
void goToTestStart();  // below
void selftestPlaces() {
    char d[300];
    goToTestStart();  // the parts before can leave the player up high (22.7 m in an M29 run), a bad spot to come back to
    int land = 0, named = 0;
    for (const MapPlace& p : kPlaces) land += !p.water && p.in, named += p.named;
    snprintf(d, sizeof(d), "%zu places, %d named in the game's text, %d on land", std::size(kPlaces), named, land);
    check("places: the list holds the map's regions and activity spots", std::size(kPlaces) >= 2757 && named > 90, d);
    // a page for each kind, the bigger ones by region; and the menu search finds a place by its name
    {
        int kinds = 0, byRegion = 0;
        for (const char* t : kPlaceKindTitles)
            for (const Page& pg : g_pages)
                if (pg.title == tr(t) && !pg.items.empty()) {
                    kinds++;
                    const Item& first = pg.items[0];
                    byRegion += first.page >= 0 && !g_pages[first.page].items.empty();
                    break;
                }
        g_query = "Little Cuba";
        buildSearch();
        bool found = false;
        for (const Item& it : g_pages[SEARCH_P].items) found |= it.label.rfind("Little Cuba  (", 0) == 0;  // a row, then its page
        g_query.clear();
        snprintf(d, sizeof(d), "%d of %zu kinds have a page, %d of them by region; search \"Little Cuba\" found it %d", kinds,
                 std::size(kPlaceKindTitles), byRegion, found);
        check("places: a page for each kind, by region, and the search finds a place", kinds == static_cast<int>(std::size(kPlaceKindTitles)) &&
                  byRegion > 5 && found, d);
    }
    const Vector3 start = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    int tried = 0, landed = 0;
    std::string missed;
    for (int i = 0, n = 0; i < static_cast<int>(std::size(kPlaces)) && tried < 50; i++) {
        const MapPlace& p = kPlaces[i];
        if (p.water || !p.in || n++ % (land / 50) != 0) continue;
        tried++;
        teleportToward(vec(p.x, p.y, 0.f), p.name, 30000);  // a far spot's ground can take more than 20 s to stream in
        for (ULONGLONG end = GetTickCount64() + 117000; g_tp.phase && GetTickCount64() < end; WAIT(0)) tickWaypointTeleport();
        char stand[160];
        const bool stands = g_tp.landed && standsOnGround(stand, sizeof(stand));
        if (stands) {
            landed++;
        } else if (g_tp.landed) {
            missed += std::string(missed.empty() ? "" : "; ") + p.name + " (found ground, but " + stand + ")";
            stInfo((std::string("places: missed ") + p.name).c_str(), (std::string("found ground, but ") + stand).c_str());
        } else {  // why: collision around the player, ground under the point, water there
            float gz = 0, w = 0;
            const bool col = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(mover()) != FALSE;
            const bool gr = col && groundZ(vec(p.x, p.y, 0.f), &gz), wa = water::calmWater(vec(p.x, p.y, 500.f), &w);  // only on loaded collision
            char why[160];
            snprintf(why, sizeof(why), "%s (%.0f %.0f: collision %d, ground %d, water %d at %.1f)", p.name, p.x, p.y, col, gr, wa, w);
            missed += std::string(missed.empty() ? "" : "; ") + why;
            stInfo("places: missed", why);
        }
    }
    snprintf(d, sizeof(d), "%d of %d found the ground; missed: %s", landed, tried, missed.empty() ? "none" : missed.substr(0, 260).c_str());
    check("places: a sample of 50 lands on solid ground", tried == 50 && landed == 50, d);
    // Back to where I was: one teleport, then back to where it started
    teleport(mover(), start);
    WAIT(500);
    const Vector3 from = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    teleportToward(vec(kPlaces[0].x, kPlaces[0].y, 0.f), kPlaces[0].name, 20000);
    for (ULONGLONG end = GetTickCount64() + 107000; g_tp.phase && GetTickCount64() < end; WAIT(0)) tickWaypointTeleport();
    Item* back = findItem("Back to where I was");
    if (back) back->action();
    WAIT(500);
    const Vector3 now = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    snprintf(d, sizeof(d), "%.1f m from where the teleport started", gt::dist(now, from));
    check("places: back to where I was", back && gt::dist(now, from) < 3.f, d);
    // Go to coordinates: typed x y, then the ground
    startNaming(NAME_COORDS, "");
    g_name = std::to_string(static_cast<int>(start.x) + 40) + " " + std::to_string(static_cast<int>(start.y));
    commitName();
    for (ULONGLONG end = GetTickCount64() + 95000; g_tp.phase && GetTickCount64() < end; WAIT(0)) tickWaypointTeleport();
    const Vector3 typed = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    char stand[160] = "";
    const bool stands = g_tp.landed && standsOnGround(stand, sizeof(stand));
    snprintf(d, sizeof(d), "at %.1f %.1f %.1f, landed %d: %s", typed.x, typed.y, typed.z, g_tp.landed, stand);
    check("places: go to typed coordinates", stands && std::fabs(typed.x - (static_cast<int>(start.x) + 40)) < 2.f, d);
    buildNearest();
    snprintf(d, sizeof(d), "%zu rows, the first %s", g_pages[PLACES_NEAR_P].items.size(),
             g_pages[PLACES_NEAR_P].items.empty() ? "none" : g_pages[PLACES_NEAR_P].items[0].label.c_str());
    check("places: the nearest places", g_pages[PLACES_NEAR_P].items.size() == 20, d);
    // Interiors: the game's own, walked in game; 20 of them, spread over the list, each one the player ends up inside
    buildInteriors();
    snprintf(d, sizeof(d), "%zu interiors, %d named", g_interiors.size(), [] {
        int n = 0;
        for (const FoundInterior& in : g_interiors) n += interiorName(in.key) != nullptr;
        return n;
    }());
    check("places: the game's interiors are listed (565 or more)", g_interiors.size() >= 565, d);
    {   // each kind has its row, each row its page, each page its cursor
        size_t rows = 0;
        bool pages = true;
        for (const Item& it : g_pages[INTERIORS_P].items) {
            if (it.page < 0) continue;  // the count
            if (it.page < static_cast<int>(std::min(g_pages.size(), g_cursor.size()))) rows += g_pages[it.page].items.size();
            else pages = false;
        }
        snprintf(d, sizeof(d), "%zu interiors on the pages of %zu, %zu pages, %zu cursors", rows, g_interiors.size(), g_pages.size(), g_cursor.size());
        check("places: every interior is on a page the menu can open", pages && rows == g_interiors.size(), d);
        // the language changes while one of those pages is open: they are gone then, until Interiors is opened again
        const std::vector<int> stack = g_stack;
        const int last = g_pages[INTERIORS_P].items.back().page;
        g_stack = {MAIN, TELEPORT_P, INTERIORS_P, last};
        rebuildAll();
        const bool there = std::all_of(g_stack.begin(), g_stack.end(), [](int p) {
            return p >= 0 && p < static_cast<int>(std::min(g_pages.size(), g_cursor.size())) && !g_pages[p].items.empty();
        });
        snprintf(d, sizeof(d), "page %d was open, %zu pages now, %zu of 4 still open", last, g_pages.size(), g_stack.size());
        check("places: a language change with an interiors page open leaves only pages that are there",
              there && g_stack == std::vector<int>({MAIN, TELEPORT_P}), d);
        g_stack = stack;
        buildInteriors();
    }
    int shownNames = 0;
    std::set<std::string> distinct;
    for (const FoundInterior& in : g_interiors)
        if (const char* l = interiorLabel(in.at)) shownNames++, distinct.insert(l);
    snprintf(d, sizeof(d), "%d of %zu interiors have the name the game shows, %zu different names", shownNames, g_interiors.size(), distinct.size());
    check("places: interiors named as the game shows them (565 or more)", static_cast<int>(distinct.size()) >= 565, d);
    int inside = 0, tried2 = 0;
    std::string out;
    for (size_t i = 0; i < g_interiors.size() && tried2 < 20; i += std::max<size_t>(1, g_interiors.size() / 20), tried2++) {
        // 0x0493F7588B5ED292 (528641 at -457 -876 94) is left out: its floor doesn't hold on some boots (M29 runs,
        // 2026-12-18), so the next one in the list stands in for it
        const FoundInterior& in = g_interiors[g_interiors[i].key == 0x0493F7588B5ED292ull && i + 1 < g_interiors.size() ? i + 1 : i];
        goIntoInterior(in);
        WAIT(500);
        // a player who died in one (M29 run, 2026-12-17) can't be moved until they respawn: wait for that, and say so
        if (ENTITY::IS_ENTITY_DEAD(me())) {
            for (ULONGLONG end = GetTickCount64() + 30000; (ENTITY::IS_ENTITY_DEAD(me()) || CAM::IS_SCREEN_FADED_OUT()) && GetTickCount64() < end;) WAIT(250);
            snprintf(d, sizeof(d), "selftest: interior %d: the player died there; respawned %d", tried2 + 1, !ENTITY::IS_ENTITY_DEAD(me()));
            logLine(d);
        }
        const int at = INTERIOR::GET_INTERIOR_FROM_ENTITY(me());
        const int here = INTERIOR::GET_INTERIOR_AT_COORDS(ENTITY::GET_ENTITY_COORDS(me(), FALSE));
        const char* inName = interiorName(in.key);
        snprintf(d, sizeof(d), "selftest: interior %d: %s (%d at %.0f %.0f %.0f): inside %d", tried2 + 1, inName ? inName : vm::hex64(in.key).c_str(),
                 in.id, in.at.x, in.at.y, in.at.z, at == in.id || here == in.id);
        logLine(d);
        if (at == in.id || here == in.id) inside++;
        else {
            const char* n = interiorName(in.key);
            char s[160];
            snprintf(s, sizeof(s), "%s%s (%d at %.0f %.0f %.0f, ready %d, here %d)", out.empty() ? "" : ", ", n ? n : "?", in.id,
                     in.at.x, in.at.y, in.at.z, INTERIOR::IS_INTERIOR_READY(in.id), here);
            out += s;
        }
    }
    snprintf(d, sizeof(d), "%d of %d inside; not: %s", inside, tried2, out.empty() ? "none" : out.substr(0, 300).c_str());
    check("places: into the game's interiors", tried2 == 20 && inside == 20, d);
    // back out of the last interior: the start's collision streams in first, then the player is put there again. Right
    // after a hop the collision check still speaks for the old spot, so a second goes by before it is asked.
    teleport(mover(), start);
    WAIT(1000);
    for (ULONGLONG end = GetTickCount64() + 8000; !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(mover()) && GetTickCount64() < end; WAIT(100))
        STREAMING::REQUEST_COLLISION_AT_COORD(start);
    const Vector3 hop = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    teleport(mover(), start);
    WAIT(500);
    {
        const Vector3 now = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
        snprintf(d, sizeof(d), "start %.1f %.1f %.1f; after the first hop %.1f %.1f %.1f; after the second %.1f %.1f %.1f; interior %d, in a vehicle %d",
                 start.x, start.y, start.z, hop.x, hop.y, hop.z, now.x, now.y, now.z, INTERIOR::GET_INTERIOR_FROM_ENTITY(me()), myVehicle().valid());
        stInfo("places: putting the player back", d);
    }
    char standEnd[160];
    const bool standsEnd = standsOnGround(standEnd, sizeof(standEnd));
    const float off = gt::dist(ENTITY::GET_ENTITY_COORDS(mover(), FALSE), start);
    snprintf(d, sizeof(d), "%.1f m from the start; %s", off, standEnd);
    check("places: put back where the part started", off < 3.f && standsEnd, d);
}

// M13: every weather type set and read back (GET_PREV_WEATHER_TYPE_HASH_NAME is the weather now); a time-cycle preset of
// each group read back by its index; night and thermal vision.
// FIRST: the sky pictures and every weather type read back; SECOND: time-cycle presets, thermal and night vision with
// their pictures. "weather" runs both; "weather1" and "weather2" one each, so each fits in a minute in a live game.
void selftestWeather(bool first = true, bool second = true) {
    char d[600];
    std::string bad;
    int ok = 0;
    const Hash weatherWas = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME();  // put back at the end
    // On screen (tests/shots): one fixed camera on the player, sunny, then fog
    const Vector3 camOff = vec(4.f, 4.f, 2.f);
    if (first) {
    setWeatherName("SUNNY");
    WAIT(3000);
    gt::picture("weather-sunny", me(), camOff, 300);
    setWeatherName("FOG");
    WAIT(8000);
    gt::picture("weather-fog", me(), camOff, 300);
    for (const WeatherType& wt : kWeatherTypes) {
        const char* w = wt.name;
        setWeatherName(w);
        bool now = false;
        for (int k = 0; k < 40 && !now; k++, WAIT(100))
            now = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME() == joaat(wt.becomes) || MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME() == joaat(wt.becomes);
        if (now) ok++;
        else bad += std::string(bad.empty() ? "" : ", ") + w;
        logLine((std::string("selftest: weather ") + w + (now ? " read back" : " not read back")).c_str());
    }
    snprintf(d, sizeof(d), "%d of %zu read back; not: %s", ok, std::size(kWeatherTypes), bad.empty() ? "none" : bad.substr(0, 400).c_str());
    check("weather: every weather type is set and read back", ok == static_cast<int>(std::size(kWeatherTypes)), d);
    MISC::CLEAR_WEATHER_TYPE_PERSIST();
    }
    if (second) {
    // Each group's first preset gives an index of its own (two presets on one index would mean the name was not
    // what the game used), and clearing gives -1 again.
    int tcOk = 0, tcAll = 0, cleared = 0;
    std::set<int> seen;
    for (const TimecycleGroup& g : kTimecycles) {
        GRAPHICS::SET_TRANSITION_TIMECYCLE_MODIFIER(static_cast<int>(joaat(g.names[0])), 0.f);
        WAIT(100);
        const int idx = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
        tcAll++, tcOk += idx >= 0 && seen.insert(idx).second;
        GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
        WAIT(100);
        cleared += GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX() == -1;
    }
    tcOk = cleared == tcAll ? tcOk : 0;
    snprintf(d, sizeof(d), "%d of %d groups' first preset took an index of its own, %d cleared to -1, %d presets in all", tcOk, tcAll, cleared, [] {
        int n = 0;
        for (const TimecycleGroup& g : kTimecycles) n += g.count;
        return n;
    }());
    check("weather: time-cycle presets", tcOk == tcAll, d);
    setThermalVision(true);
    bool th = false;
    for (int k = 0; k < 30 && !th; k++, WAIT(100)) th = GRAPHICS::GET_USINGSEETHROUGH() != FALSE;
    setThermalVision(false);
    bool thOff = false;
    for (int k = 0; k < 30 && !thOff; k++, WAIT(100)) thOff = GRAPHICS::GET_USINGSEETHROUGH() == FALSE;
    snprintf(d, sizeof(d), "on %d, off again %d", th, thOff);
    check("weather: thermal vision", th && thOff, d);
    // On screen: plain (sunny), thermal vision, night vision, each from the same camera
    MISC::CLEAR_WEATHER_TYPE_PERSIST();
    setWeatherName("SUNNY");
    WAIT(3000);
    gt::picture("look-plain", me(), camOff, 300);
    setThermalVision(true);
    gt::picture("thermal-on", me(), camOff, 300);
    setThermalVision(false);
    setNightVision(true);
    WAIT(300);
    const int nvIdx = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
    gt::picture("nightvision-on", me(), camOff, 300);
    setNightVision(false);
    WAIT(300);
    snprintf(d, sizeof(d), "time-cycle index on %d, off %d", nvIdx, GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX());
    check("weather: night vision", nvIdx >= 0 && GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX() == -1, d);
    }
    // as it was: no time-cycle preset, thermal off, the weather from before
    GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
    setThermalVision(false);
    MISC::CLEAR_OVERRIDE_WEATHER();
    MISC::SET_WEATHER_TYPE(weatherWas, TRUE, TRUE, TRUE, 0.0f, TRUE, FALSE);
    MISC::CLEAR_WEATHER_TYPE_PERSIST();
    WAIT(500);
    snprintf(d, sizeof(d), "weather %08x, was %08x; time-cycle index %d; thermal %d", MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), weatherWas,
             GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX(), GRAPHICS::GET_USINGSEETHROUGH());
    check("weather: put back as it was", (MISC::GET_PREV_WEATHER_TYPE_HASH_NAME() == weatherWas || MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME() == weatherWas) &&
          GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX() == -1 && !GRAPHICS::GET_USINGSEETHROUGH(), d);
}

// M15: each player control has a check, or a line saying why this build has nothing to read.
void selftestPlayer() {
    char d[300];
    Ped p = me();
    // regeneration: x10 brings a hurt player back up faster than Off does (with no wanted level, which stops it)
    clearWanted();
    WAIT(1500);
    const int max = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
    auto gain = [&](int choice) {
        setRegen(choice);
        ENTITY::SET_ENTITY_HEALTH(p, max - 60, Ped{}, FALSE, FALSE);
        const int hurt = ENTITY::GET_ENTITY_HEALTH(p);
        g_lastRegen = 0;
        for (ULONGLONG end = GetTickCount64() + 8000; GetTickCount64() < end; WAIT(0)) tickRegen();  // the menu's frame work
        return ENTITY::GET_ENTITY_HEALTH(p) - hurt;
    };
    const int off = gain(1), x10 = gain(4);
    snprintf(d, sizeof(d), "from %d of %d, 8 s: off +%d, x10 +%d, wanted %d", max - 60, max, off, x10, PLAYER::GET_PLAYER_WANTED_LEVEL(me()));
    check("player: health regeneration", x10 > off, d);
    setRegen(S.regen);
    heal();
    // focus: filled
    const float f0 = focusAmount();
    fillFocus();
    WAIT(300);
    snprintf(d, sizeof(d), "focus %.1f -> %.1f", f0, focusAmount());
    check("player: fill focus", focusAmount() > f0 || focusAmount() >= 99.f, d);
    // stamina: used up a little, then refilled
    PED::_CHANGE_PED_STAMINA(p, -20.f);
    const float s0 = PED::_GET_PED_STAMINA(p);
    PED::_RESTORE_PED_STAMINA(p, 100.f);
    WAIT(100);
    snprintf(d, sizeof(d), "stamina %.1f -> %.1f of %.1f", s0, PED::_GET_PED_STAMINA(p), PED::_GET_PED_MAX_STAMINA(p));
    check("player: refill stamina", PED::_GET_PED_STAMINA(p) > s0, d);
    // wallet and stash read (the wallet is what the cash cheat changes)
    // wallet, stash and bank, each read against another of the game's own records: the stash stat against the stash's
    // cash stack in inventory 0xC0000002 (slot f8248dc6), and Jason's total stat (fac57990) against wallet + stash +
    // checking, as the save editor found it in every save
    {
        alignas(16) uint64_t parent[16] = {}, guid[16] = {};
        const bool found = INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID(static_cast<int>(0xC0000002u), reinterpret_cast<Any>(parent), 0x7C407083,
                                                                     0xf8248dc6, reinterpret_cast<Any>(guid)) != FALSE;
        const int64_t stack = found ? INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_GUID(static_cast<int>(0xC0000002u), reinterpret_cast<Any>(guid), TRUE) : -1;
        bool okTotal = false;
        const int64_t wallet = cashBalance(), stash = stashBalance(), checking = checkingBalance(), total = statInt(0xfac57990, kJason, &okTotal);
        snprintf(d, sizeof(d), "wallet $%lld, stash $%lld (its stack $%lld), checking $%lld, savings $%lld; Jason's total $%lld",
                 static_cast<long long>(wallet), static_cast<long long>(stash), static_cast<long long>(stack), static_cast<long long>(checking),
                 static_cast<long long>(savingsBalance()), static_cast<long long>(total));
        check("player: wallet, stash and bank read", wallet > 0 && stash == stack && okTotal && total == wallet + stash + checking, d);
    }
    // heat: the wanted score with two stars
    setWanted(2);
    WAIT(1000);
    const int heat = LAW::GET_WANTED_SCORE(p);
    clearWanted();
    WAIT(1000);
    const int cool = LAW::GET_WANTED_SCORE(p);
    snprintf(d, sizeof(d), "wanted 2: heat %d; cleared: heat %d, wanted %d", heat, cool, PLAYER::GET_PLAYER_WANTED_LEVEL(me()));
    check("player: heat read", heat > 0 && cool == 0 && PLAYER::GET_PLAYER_WANTED_LEVEL(me()) == 0, d);
    // the other character: switched to, and back
    const Ped own = me();
    const bool there = switchCharacter() && me() != own;
    snprintf(d, sizeof(d), "player ped %016llx:%016llx, was %016llx:%016llx", (unsigned long long)me().a, (unsigned long long)me().b,
             (unsigned long long)own.a, (unsigned long long)own.b);
    check("player: switch to the other character", there, d);
    if (there) {
        WAIT(1000);
        const bool back = switchCharacter() && me() == own;
        check("player: and back", back, back ? "back" : "not back");
        // the next part's first picture came out black right after the switch back (M29 runs, 2026-12-17): the game's
        // own camera settles first
        for (ULONGLONG end = GetTickCount64() + 10000;
             (STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || !CAM::IS_SCREEN_FADED_IN()) && GetTickCount64() < end; WAIT(100)) {}
        WAIT(3000);
    }
    snprintf(d, sizeof(d), "selftest: player: first person active now: %d", CAM::IS_FIRST_PERSON_CAMERA_ACTIVE(TRUE, TRUE, TRUE));
    logLine(d);
    logLine("selftest: player: first person: read only on 1.0.2.1. The game picks it from the active camera's type (0xA2E92989), "
            "and no native of the 6,829 is known to set it");
    {   // Jason and Lucia's relationship: a level of 1 to 4, as the game shows it ("Running on Empty (1/4)")
        const int rel = relationshipLevel();
        snprintf(d, sizeof(d), "%d (%08x)", rel, static_cast<uint32_t>(rel));
        checkAccepted("player: relationship read", rel >= 1 && rel <= 4, d, "read only: nothing in the menu changes it to compare against");
    }
    logLine("selftest: player: armour: not read on 1.0.2.1. No native of the 6,829 is named for armour, and no armour value was found");
    logLine("selftest: player: training levels and criminal profile: not read on 1.0.2.1. The STAT_ID natives read a stat by its "
            "hash and scope, but the game's stats file (metadata_progression_stats) holds only unnamed, empty tables, so no hash is known");
}

// M19: a picture tools/previews.py drew from the game's files shows beside its row in the prop lists. The run puts a
// VicePreviews folder from the tool beside ViceMenu.asi (rt.ps1 -Extra); a prop with a file and one with none are shown,
// and the two overlay pictures must differ beside the menu.
void selftestPreviews() {
    char d[300];
    int withPage = -1, withRow = -1, withoutPage = -1, withoutRow = -1, files = 0;
    for (int pi = 0; pi < static_cast<int>(g_pages.size()); pi++)
        for (int r = 0; r < static_cast<int>(g_pages[pi].items.size()); r++) {
            const Item& it = g_pages[pi].items[r];
            if (it.preview.kind != vm::Preview::Prop) continue;
            const std::string stem = it.preview.stem() + ".png";
            const DWORD a = GetFileAttributesW(besideMe(std::wstring(stem.begin(), stem.end()).c_str()).c_str());
            const bool has = a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
            files += has;
            if (has && withPage < 0) withPage = pi, withRow = r;
            const bool native = std::any_of(std::begin(vm::native::props), std::end(vm::native::props),
                                            [&](const vm::native::Binding& b) { return b.row == it.preview.key; });  // the game's own picture
            if (!has && !native && withoutPage < 0 && withPage >= 0 && pi == withPage) withoutPage = pi, withoutRow = r;
        }
    auto show = [&](const char* name, int page, int row) {
        const bool wasOpen = g_open;
        const std::vector<int> stack = g_stack;
        g_open = true;
        g_stack = {0, page};
        g_cursor[page] = row;
        int tex = -2;
        for (ULONGLONG end = GetTickCount64() + 3000; GetTickCount64() < end && tex == -2; WAIT(0)) {
            menuFrame(false);
            tex = previewTexture(g_pages[page].items[row].preview);
        }
        for (ULONGLONG end = GetTickCount64() + 600; GetTickCount64() < end; WAIT(0)) menuFrame(false);
        shot(name, "overlay", [] { menuFrame(false); });
        g_open = wasOpen;
        g_stack = stack;
        WAIT(0);
        return tex;
    };
    if (withPage < 0 || withoutPage < 0) {
        snprintf(d, sizeof(d), "%d prop pictures beside ViceMenu.asi; run tools/previews.py into VicePreviews", files);
        return void(check("previews: a picture from tools/previews.py shows beside its row", false, d));
    }
    const int none = show("preview-none", withoutPage, withoutRow), with = show("preview-prop", withPage, withRow);
    snprintf(d, sizeof(d), "%d prop pictures; %s: texture %d; %s (no file): texture %d", files,
             g_pages[withPage].items[withRow].label.c_str(), with, g_pages[withoutPage].items[withoutRow].label.c_str(), none);
    check("previews: a picture from tools/previews.py shows beside its row", with >= 0 && none < 0, d);
}

// The beach where VIctory's save starts: open ground with a road a few metres off. Parts that need either go there.
void goToTestStart() {
    // not a spot for "Back to where I was" to return to: under larp that sent the player back to its high-rise start
    // (M29 larp run, 2026-12-17)
    const size_t undo = g_undo.size();
    teleportToward(vec(-2376.f, -5621.f, 0.f), "the self-test's start", 30000);
    for (ULONGLONG end = GetTickCount64() + 117000; g_tp.phase && GetTickCount64() < end; WAIT(0)) tickWaypointTeleport();
    g_undo.resize(undo);  // after the trip: one that waits for the game's scene remembers the spot only when it goes
    WAIT(2000);
}

// "r5" runs every R5 part; "peds", "places", "weather", "player", "anims", "weapons", "objects", "squad", "vehicles", "camangles" and "feet" one each.
void selftestR5() {
    const bool all = selftestOnly("r5");
    // The parts expect to start outdoors on open ground. larp's save starts in a high-rise interior (z 194), where the
    // game sets no wanted level, a car has no room and a real armchair keeps a sit going (M29 larp runs, 2026-12-17), so
    // the player starts from the beach where VIctory's save starts, whichever save is loaded.
    if (INTERIOR::GET_INTERIOR_FROM_ENTITY(me()) != 0) {
        goToTestStart();
        char d[200];
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
        snprintf(d, sizeof(d), "started in an interior; now at %.0f %.0f %.0f, landed %d, interior %d", at.x, at.y, at.z, g_tp.landed,
                 INTERIOR::GET_INTERIOR_FROM_ENTITY(me()));
        stInfo("r5: moved to the start outdoors", d);
    }
    if (all || selftestOnly("peds")) selftestPeds();
    if (all || selftestOnly("feet")) selftestFeet();
    if (all || selftestOnly("places")) selftestPlaces();
    if (selftestOnly("weather1")) selftestWeather(true, false);
    else if (selftestOnly("weather2")) selftestWeather(false, true);
    else if (all || selftestOnly("weather")) selftestWeather();
    if (all || selftestOnly("player")) selftestPlayer();
    if (all || selftestOnly("anims")) selftestAnimations();
    if (all || selftestOnly("weapons")) selftestWeapons();
    if (all || selftestOnly("objects")) selftestObjects();
    if (all || selftestOnly("squad")) selftestGuards();
    if (all || selftestOnly("vehicles")) selftestVehicles();
    if (all || selftestOnly("camangles")) selftestCameraAngles();
    if (all || selftestOnly("previews")) selftestPreviews();
}


// T1: one key press as a player makes it. The run script sees "selftest: press NAME KEYS", sends "key KEYS" through the
// control pipe (ViceHook hands it to plugins as typed keys) and writes shots\NAME.done; the menu runs its own frames
// meanwhile, until its key handler had the key's up and four frames more. False without the run script (no
// shots\.on), with no answer within 10 s, or when the key never came.
int g_pressN;
extern LONG g_keyUps[256];
int pressVk(const char* keys) {  // the key press() names: F1-F24, ENTER, BACK, ESC, DELETE, UP, DOWN, LEFT, RIGHT
    static const struct { const char* name; int vk; } kNames[] = {{"ENTER", VK_RETURN}, {"BACK", VK_BACK}, {"ESC", VK_ESCAPE},
        {"DELETE", VK_DELETE}, {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}};
    for (const auto& k : kNames)
        if (!strcmp(keys, k.name)) return k.vk;
    return keys[0] == 'F' ? VK_F1 + atoi(keys + 1) - 1 : 0;
}
bool press(const char* keys) {
    char name[32];
    snprintf(name, sizeof(name), "press-%d", ++g_pressN);
    logLine((std::string("selftest: press ") + name + " " + keys).c_str());
    if (GetFileAttributesW(besideMe(L"shots\\.on").c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    const std::wstring done = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".done";
    // Done when the menu has had the key's up, then a few frames to act on it (not a fixed time: ticks can be slow)
    const int vk = pressVk(keys);
    const LONG upsBefore = vk ? g_keyUps[vk] : 0;
    ULONGLONG end = GetTickCount64() + 10000;
    bool answered = false;
    int framesAfter = -1;
    for (;;) {
        menuFrame(false);
        const ULONGLONG now = GetTickCount64();
        if (!answered && DeleteFileW(done.c_str())) answered = true;
        if (answered && framesAfter < 0 && (!vk || g_keyUps[vk] != upsBefore)) framesAfter = 0;
        if (framesAfter >= 0 && ++framesAfter > 4) return true;
        if (answered && framesAfter < 0 && now >= end) {
            logLine((std::string("selftest: press ") + name + ": the menu never had the key").c_str());
            return false;
        }
        if (!answered && now >= end) {
            logLine((std::string("selftest: press ") + name + ": no answer within 10 s").c_str());
            return false;
        }
    }
}
// What the menu shows now, read back from its own state: "closed" or "PAGE TITLE / ROW".
std::string shownNow() {
    if (!g_open) return "closed";
    const Page& p = g_pages[g_stack.back()];
    const int c = g_cursor[g_stack.back()];
    return p.title + " / " + (c >= 0 && c < static_cast<int>(p.items.size()) ? p.items[c].label : "(no row)");
}

// T1: ViceMenu driven by keys along one path per page of the main page: F4 opens it, Down to each row, Enter shows its
// page, a picture of it, Backspace back to the row; F4 closes it. The page and row are read back after each press.
void selftestKeys() {
    char d[700];
    g_asked = true;  // the update question would come first at the first open
    g_stack = {0};
    g_cursor[0] = 0;
    g_open = false;
    bool ok = press("F4");
    snprintf(d, sizeof(d), "the key went through %d; now %s", ok, shownNow().c_str());
    check("keys: F4 opens ViceMenu on the main page, first row", ok && g_open && g_stack.size() == 1 && g_cursor[0] == 0, d);
    ok = shot("keys-main", "overlay", [] { menuFrame(false); });
    check("keys: a picture of the main page", ok, "keys-main");
    const int rows = static_cast<int>(g_pages[0].items.size());
    for (int i = 0; i < rows && g_open; i++) {
        if (i > 0) ok = press("DOWN");
        const Item it = g_pages[0].items[i];
        const bool on = ok && g_open && g_stack.size() == 1 && g_cursor[0] == i;
        if (it.page < 0) {  // an action or a value on the main page: only the row is checked, nothing is run
            snprintf(d, sizeof(d), "now %s", shownNow().c_str());
            check(("keys: Down reaches row " + std::to_string(i) + " (" + it.label + ")").c_str(), on, d);
            continue;
        }
        const bool entered = press("ENTER") && g_open && g_stack.back() == it.page;
        const std::string there = shownNow();
        char name[40];
        snprintf(name, sizeof(name), "keys-page-%02d", i);
        const bool pic = shot(name, "overlay", [] { menuFrame(false); });
        const bool back = press("BACK") && g_open && g_stack.size() == 1 && g_cursor[0] == i;
        snprintf(d, sizeof(d), "Down to the row %d; Enter showed %s %d; picture %s %d; Backspace back on the row %d (now %s)",
                 on, there.c_str(), entered, name, pic, back, shownNow().c_str());
        check(("keys: row " + std::to_string(i) + " (" + it.label + ") opens its page and Backspace comes back").c_str(),
              on && entered && pic && back, d);
    }
    ok = press("F4");
    snprintf(d, sizeof(d), "the key went through %d; now %s", ok, shownNow().c_str());
    check("keys: F4 closes it", ok && !g_open, d);
}

// ---- N55, parts "movekey" and "movedkey": ViceHook's console and reload keys moved on the Keys page, by key presses.
// The Keys page on the row of ViceHook's key WHICH, or on the row that puts both back (2). False when there is none.
bool toHookKeyRow(int which) {
    g_open = true;
    g_stack = {MAIN, KEYS_P};
    for (int i = 0; i < 5; i++) menuFrame(false);  // built with the keys as they are now
    const std::string want = which < 2 ? std::string(hookKeyTitle(which)) + ": " : tr("Put the console and reload keys back");
    const std::vector<Item>& items = g_pages[KEYS_P].items;
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].label.rfind(want, 0) == 0) return g_cursor[KEYS_P] = static_cast<int>(i), true;
    return false;
}
// The row of key WHICH selected with Enter: the menu waits for its new key.
bool waitsForHookKey(int which) { return toHookKeyRow(which) && press("ENTER") && g_capture.active && g_capture.hook == which; }
std::string hookKeysNow() {
    return "console " + hookKeyName(VH_KEY_CONSOLE) + ", reload " + hookKeyName(VH_KEY_RELOAD) + (g_capture.active ? ", still waiting" : "") +
           "; said \"" + g_said + "\"";
}
// KEY opens the console and closes it: the menu gets neither the key nor, while the console is open, Up. The Up after it
// is closed again has to come, or the presses don't work at all.
bool opensConsole(const char* key, std::string* how) {
    const bool had = press(key), up = press("UP");
    const bool closed = !had && !up && (press(key), press("UP"));
    *how = std::string(key) + " came to the menu " + (had ? "1" : "0") + ", Up after it " + (up ? "1" : "0") + ", Up once it closed " + (closed ? "1" : "0");
    return closed;
}
// KEY is a key like any other: the menu gets it, and Up after it.
bool plainKey(const char* key, std::string* how) {
    const bool had = press(key), up = press("UP");
    *how += std::string(how->empty() ? "" : "; ") + key + " came to the menu " + (had ? "1" : "0") + ", Up after it " + (up ? "1" : "0");
    return had && up;
}
// Whether ViceHook.ini has the line TEXT ("console_key=F9"), or a line for the key TEXT ("console_key").
bool hookIniHas(const char* text) {
    bool ok = false;
    const std::string all = "\n" + readFileText(besideMe(L"ViceHook.ini"), &ok) + "\n", line = std::string("\n") + text;
    const size_t at = all.find(line);
    return at != std::string::npos && strchr(strchr(text, '=') ? "\r\n" : "=", all[at + line.size()]);
}
void hookKeysBack(const char* what) {
    static auto def = hookProc<decltype(::getHookKeyDefault)>("getHookKeyDefault");
    const bool pressed = toHookKeyRow(2) && press("ENTER");
    check(what, pressed && def && getHookKey(VH_KEY_CONSOLE) == def(VH_KEY_CONSOLE) && getHookKey(VH_KEY_RELOAD) == def(VH_KEY_RELOAD) &&
                    getHookKey(VH_KEY_CONSOLE) > 0 && !hookIniHas("console_key") && !hookIniHas("reload_key"),
          hookKeysNow().c_str());
}
void selftestMoveKey() {
    g_asked = true;  // the update question would come first at the first open
    const std::wstring mark = besideMe(L"ViceMenu.movekey");  // there while the new reload key is pressed: this game's ID
    const std::string game = std::to_string(GetCurrentProcessId());
    bool ok = false, set = false;
    std::string how;
    const bool again = readFileText(mark, &ok) == game;
    DeleteFileW(mark.c_str());
    if (!again) {
        stInfo("movekey: ViceHook's keys at the start", hookKeysNow().c_str());
        ok = toHookKeyRow(VH_KEY_CONSOLE) && toHookKeyRow(VH_KEY_RELOAD) && toHookKeyRow(2);
        check("N55: the Keys page has a row for the console key, one for the reload key and one to put them back", ok, hookKeysNow().c_str());
        toHookKeyRow(VH_KEY_CONSOLE);
        check("N55: a picture of the rows", shot("keys-page-hook", "overlay", [] { menuFrame(false); }), "keys-page-hook");
        // Refused: a key the menu has. It goes on waiting, and Esc leaves the key as it was
        const int first = getHookKey(VH_KEY_CONSOLE);
        ok = waitsForHookKey(VH_KEY_CONSOLE) && press("F4");
        check("N55: a key of the menu's is refused, with the reason, and the menu goes on waiting",
              ok && g_capture.active && getHookKey(VH_KEY_CONSOLE) == first && g_said.find("F4 is taken: ") == 0, hookKeysNow().c_str());
        check("N55: a picture while it waits", shot("keys-page-hookwait", "overlay", [] { menuFrame(false); }), "keys-page-hookwait");
        ok = press("ESC");
        check("N55: Esc changes nothing", ok && !g_capture.active && getHookKey(VH_KEY_CONSOLE) == first && !hookIniHas("console_key"), hookKeysNow().c_str());

        set = waitsForHookKey(VH_KEY_CONSOLE) && press("F9") && !g_capture.active && getHookKey(VH_KEY_CONSOLE) == VK_F9;
        check("N55: F9 set as the console key and saved at once", set && hookIniHas("console_key=F9"), hookKeysNow().c_str());
        ok = opensConsole("F9", &how);
        check("N55: F9 opens and closes the console", ok, how.c_str());
        set = waitsForHookKey(VH_KEY_CONSOLE) && press("F10") && getHookKey(VH_KEY_CONSOLE) == VK_F10;
        ok = opensConsole("F10", &how);
        const bool old = plainKey("F9", &how);
        check("N55: moved on to F10, F10 opens the console and F9 no longer does", set && ok && old, how.c_str());

        // The console's key for the reload: refused, and the console doesn't open over the page (Up still comes)
        ok = waitsForHookKey(VH_KEY_RELOAD) && press("F10");
        check("N55: the console's key is refused for the reload, with the reason",
              ok && g_capture.active && getHookKey(VH_KEY_RELOAD) != VK_F10 && g_said == "F10 is taken: Console key", hookKeysNow().c_str());
        ok = press("UP");
        check("N55: the console didn't open meanwhile", ok && g_capture.active, hookKeysNow().c_str());
        set = press("F11") && !g_capture.active && getHookKey(VH_KEY_RELOAD) == VK_F11 && hookIniHas("reload_key=F11");
        check("N55: F11 set as the reload key and saved at once", set, hookKeysNow().c_str());
        set = waitsForHookKey(VH_KEY_RELOAD) && press("F12") && getHookKey(VH_KEY_RELOAD) == VK_F12;
        how.clear();
        ok = plainKey("F11", &how);
        check("N55: moved on to F12, F11 no longer reloads", set && ok, how.c_str());
        if (FILE* f = _wfopen(mark.c_str(), L"wb")) fputs(game.c_str(), f), fclose(f);
        press("F12");  // ends this plugin: the part starts again and goes on below
        DeleteFileW(mark.c_str());
        return check("N55: F12 reloads the plugins", false, "still the same plugin 10 s later");
    }
    g_pressN = 100;  // names of their own: the last press of the first half can still get its answer
    check("N55: F12 reloads the plugins, and both keys stay", getHookKey(VH_KEY_CONSOLE) == VK_F10 && getHookKey(VH_KEY_RELOAD) == VK_F12,
          hookKeysNow().c_str());
    set = waitsForHookKey(VH_KEY_RELOAD) && press("DELETE") && !g_capture.active && getHookKey(VH_KEY_RELOAD) == 0 && hookIniHas("reload_key=none");
    std::string now = hookKeysNow();
    how.clear();
    ok = plainKey("F12", &how);
    check("N55: Delete turns the reload key off, F12 does nothing", set && ok, (now + "; " + how).c_str());
    set = waitsForHookKey(VH_KEY_CONSOLE) && press("DELETE") && !g_capture.active && getHookKey(VH_KEY_CONSOLE) == 0 && hookIniHas("console_key=none");
    now = hookKeysNow();
    how.clear();
    ok = plainKey("F10", &how);
    check("N55: Delete turns the console key off, F10 does nothing", set && ok, (now + "; " + how).c_str());
    set = setHookKey(VH_KEY_CONSOLE, VK_DELETE) && waitsForHookKey(VH_KEY_CONSOLE) && press("DELETE");
    check("N55: Delete turns the console key off, also when that key is Delete",
          set && !g_capture.active && getHookKey(VH_KEY_CONSOLE) == 0 && hookIniHas("console_key=none"), hookKeysNow().c_str());
    hookKeysBack("N55: both back to the defaults, their lines out of ViceHook.ini");
    // As the next boot gets them: the run script writes ViceHook.ini anew at each start, with these two lines
    ok = waitsForHookKey(VH_KEY_CONSOLE) && press("F9") && waitsForHookKey(VH_KEY_RELOAD) && press("DELETE");
    check("N55: for the next start, the menu saved console_key=F9 and reload_key=none",
          ok && hookIniHas("console_key=F9") && hookIniHas("reload_key=none"), hookKeysNow().c_str());
}
void selftestMovedKey() {
    g_asked = true;
    std::string how;
    const bool lines = hookIniHas("console_key=F9") && hookIniHas("reload_key=none");
    if (!lines) return check("SETUP N55: ViceHook.ini has the two lines that movekey saved", false, "start the game with them");
    check("N55: after a restart the console key is F9 and the reload key is off",
          toHookKeyRow(VH_KEY_CONSOLE) && getHookKey(VH_KEY_CONSOLE) == VK_F9 && getHookKey(VH_KEY_RELOAD) == 0, hookKeysNow().c_str());
    check("N55: a picture of the rows after a restart", shot("keys-page-hookmoved", "overlay", [] { menuFrame(false); }), "keys-page-hookmoved");
    const bool ok = opensConsole("F9", &how), plain = plainKey("F10", &how);
    check("N55: after a restart F9 opens and closes the console, F10 doesn't", ok && plain, how.c_str());
    hookKeysBack("N55: after a restart both go back to the defaults");
}

// The save guard in game: changed, the game's own autosave (it comes about a minute after a load in free roam) is held
// until ViceMenu has switched back, then goes through.
void selftestGuard() {
    char d[240];
    leaveVehicleForTest();
    Ped own = me();
    const SpawnModel* pm = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    bool changed = pm && changeModelSteady(*pm);
    check("guard: changed to an ambient ped", changed, changed ? "" : "refused");
    if (!changed) return;
    uint32_t seen = 0;
    ULONGLONG start = GetTickCount64(), backAt = 0;
    for (; GetTickCount64() < start + 300000 && (!backAt || GetTickCount64() < backAt + 8000); WAIT(100)) {
        uint32_t w = guardSaves();
        if (w != 0xFFFFFFFFu) seen |= w;
        if (!backAt && !g_ownPed.valid()) {
            backAt = GetTickCount64();
            snprintf(d, sizeof(d), "selftest: guard: back after %llu s, saves waiting 0x%X", (backAt - start) / 1000, seen);
            logLine(d);
        }
    }
    uint32_t left = holdGameSaves(0);
    int character = PLAYER::VI_GET_PLAYER_CHARACTER_HASH(PLAYER::GET_PLAYER_INDEX());
    snprintf(d, sizeof(d), "saves waited 0x%X, back %d, own again %d, character %08x, still held %u, status %d/%d, autosave %d",
             seen, backAt != 0, sameEntity(me(), own), character, left, MISC::_GET_STATUS_OF_SAVEGAME_OPERATION(0),
             MISC::_GET_STATUS_OF_SAVEGAME_OPERATION(1), autosaveRunning());
    check("guard: the game's autosave waited for Back to my own character, then went through",
          (seen & 4) && backAt && sameEntity(me(), own) && character != 0 && left == 0, d);
    shot("guard-back");
    ULONGLONG t = GetTickCount64();
    for (; GetTickCount64() < t + 60000 && !g_ownPed.valid(); WAIT(100)) guardSaves(), modelAfterSave();
    snprintf(d, sizeof(d), "after %llu s: model %016llx (want %016llx), own parked %d, autosave %d", (GetTickCount64() - t) / 1000,
             (unsigned long long)modelKey(me()), (unsigned long long)pm->key, sameEntity(g_ownPed, own), autosaveRunning());
    check("guard: the model again once the save is written (#72)", g_ownPed.valid() && modelKey(me()) == pm->key &&
              sameEntity(g_ownPed, own), d);
    backToOwn();
}

// B34: ViceMenu on ViceHook's update check. Unanswered, ViceMenu's Updates page says the check is off and ViceHook has
// made no request. Yes through ViceMenu (as its question or Misc toggle answers) starts ViceHook's pass, which answers
// from the run's fixture file; the page then lists Fine.asi's newer release with the release file and its SHA-256.
void selftestUpdates() {
    static auto status = hookProc<decltype(::updatesStatus)>("updatesStatus");
    char d[900];
    std::string rows;
    auto pageText = [&] {
        buildUpdates();
        rows.clear();
        for (const Item& it : g_pages[UPDATES_P].items) rows += it.label + " | ";
        return rows;
    };
    syncUpdateAnswer();
    int requests = -1;
    const int st0 = status ? status(&requests) : -9;
    snprintf(d, sizeof(d), "answer %d, status %d, %d requests; page: %.300s", g_updateAnswer, st0, requests, pageText().c_str());
    check("B34: unanswered, ViceMenu's Updates page says the check is off and nothing went online",
          g_updateAnswer == -1 && requests == 0 && rows.find("off: nothing goes online") != std::string::npos, d);
    setUpdateAnswer(true);
    int st = 0;
    for (ULONGLONG end = GetTickCount64() + 30000; GetTickCount64() < end && (st = status(&requests)) != 2;) gt::pump(100);
    pageText();
    const size_t at = rows.find("sha256 ");
    const std::string sha = at == std::string::npos ? "" : rows.substr(at + 7, 32);
    const bool hex = sha.size() == 32 && sha.find_first_not_of("0123456789abcdef") == std::string::npos;
    snprintf(d, sizeof(d), "answer %d, status %d, %d requests; page: %.700s", g_updateAnswer, st, requests, rows.c_str());
    check("B34: yes through ViceMenu starts ViceHook's pass, and the Updates page lists the plugin's newer release from its manifest, "
          "with the release file and its SHA-256",
          g_updateAnswer == 1 && st == 2 && rows.find("Fine.asi v0.19.0 is out (this is 0.0.1)") != std::string::npos &&
              rows.find("  ViceHook-0.19.0-windows-x64.zip") != std::string::npos && hex && rows.find("Check now") != std::string::npos, d);
    setUpdateAnswer(false);  // the run's ViceHook.ini keeps a no, not the yes
}

// part "savespage": B69. Mods links to Save backups, the page lists ViceHook's copies, and choosing one asks first, on No.
// Nothing here says yes, backs up or cancels, so the saves and the queue stay as they are.
void selftestSaves() {
    char d[900];
    // the job runs with [updates] check=0 in ViceHook.ini and no ViceMenu.ini: 0 here, -1 would ask the player again
    stInfo("the update answer at the start", std::to_string(g_updateAnswer).c_str());
    const std::vector<Item>& mods = g_pages[MODLIST_P].items;
    const bool link = std::any_of(mods.begin(), mods.end(), [](const Item& it) { return it.page == SAVES_P; });
    snprintf(d, sizeof(d), "calls %d, link %d", savesThere(), link);
    check("B69: this ViceHook has the saves calls, and Mods links to Save backups", savesThere() && link, d);
    if (!savesThere()) return;
    const bool wasOpen = g_open;
    const std::vector<int> stack = g_stack;
    g_open = true;
    g_stack = {MAIN, MODLIST_P, SAVES_P};
    auto settled = [] {
        const vm::SavesLine l = g_saves.view().line;
        return !g_saves.dirty && (l == vm::SavesLine::Off || (g_saves.haveList && l != vm::SavesLine::Busy && l != vm::SavesLine::Reading));
    };
    for (const ULONGLONG end = GetTickCount64() + 30000; GetTickCount64() < end && !settled(); WAIT(0)) menuFrame(false);
    const vm::SaveState state = g_saves.state;
    const std::string queued = g_saves.info.queued;
    std::string rows;
    const std::vector<Item>& items = g_pages[SAVES_P].items;
    for (auto& it : items) rows += it.label + " | ";
    // The copies are the page's last rows, one each, in the order of their times
    const std::vector<vm::SaveCopy>& copies = g_saves.copies;
    const int row = static_cast<int>(items.size()) - static_cast<int>(copies.size());
    bool listed = row > 0 && !items[row - 1].action;
    for (size_t i = 0; listed && i < copies.size(); i++)
        listed = items[row + i].action && items[row + i].label.find(savesWhen(copies[i].time)) != std::string::npos &&
                 (!i || copies[i].time <= copies[i - 1].time);
    snprintf(d, sizeof(d), "state %d, %d copies; page: %.700s", static_cast<int>(state), static_cast<int>(g_saves.copies.size()), rows.c_str());
    if (state == vm::SaveState::Off || g_saves.copies.empty() || !g_saves.view().choose) {
        stInfo("savespage SETUP", (std::string("no copy to choose in this run: the list and the question were not tested. ") + d).c_str());
    } else {
        check("B69: the Save backups page lists the copies, the newest first", listed, d);
        if (copies.size() < 2) stInfo("savespage: the order", "one copy in this run, so the order was not tested");
        stShowPage("saves-page", SAVES_P);
        g_open = true;
        g_stack = {MAIN, MODLIST_P, SAVES_P};
        if (listed) {
            const auto pick = items[row].action;  // copies: the pages are built again meanwhile
            pick();
            const bool asked = g_stack.back() == SAVES_ASK_P;
            const Page& ask = g_pages[SAVES_ASK_P];
            const Item on = asked ? ask.items[g_cursor[SAVES_ASK_P]] : Item{};
            for (int i = 0; i < 30; i++) menuFrame(false), WAIT(0);
            const bool waits = g_saves.info.queued == queued && g_saves.state == state;
            if (on.action) on.action();
            const bool back = g_stack.back() == SAVES_P;
            g_saves.opened();  // look again now
            for (const ULONGLONG end = GetTickCount64() + 2000; GetTickCount64() < end; WAIT(0)) menuFrame(false);
            snprintf(d, sizeof(d), "asked %d, on \"%s\", back %d; state %d, was %d; queued \"%s\", was \"%s\"", asked, on.en.c_str(), back,
                     static_cast<int>(g_saves.state), static_cast<int>(state), g_saves.info.queued.c_str(), queued.c_str());
            check("B69: choosing a copy asks first, on No, and No queues nothing",
                  asked && waits && on.en == "No, keep my saves" && back && g_saves.state == state && g_saves.info.queued == queued, d);
        }
    }
    g_open = wasOpen;
    g_stack = stack;
}

void selftest() {
    logLine("selftest: waiting for the player ped");
    const bool there = me().valid();
    for (int i = 0; !me().valid(); i++) {
        if (i % 20 == 0) logLine("selftest: no player ped yet");
        WAIT(500);
    }
    // The world settles 15 s after loading, and the game's scene below begins 1 to 4 s after it. "settle N" in the word file
    // asks for N seconds, and for no wait on that scene; tools/live.py asks for 1 after a reload in a live game. A ped at the
    // first tick doesn't tell the two apart: it was there at game starts too, and with 1 s the first teleport could let the
    // player go on ground that hadn't loaded.
    int settle = 15;
    bool asked = false;
    {
        bool ok = false;
        const std::string word = readFileText(besideMe(L"ViceMenu.selftest"), &ok);
        const size_t at = word.find("settle ");
        asked = at != std::string::npos;
        if (asked) settle = std::clamp(atoi(word.c_str() + at + 7), 0, 120);
    }
    char said[160];
    snprintf(said, sizeof(said), "selftest: player ped found, checking in %d s (%s, the ped was %s)", settle,
             asked ? "settle in the word file" : "the default", there ? "there at the first tick" : "waited for");
    logLine(said);
    if (selftestOnly("hold")) return logLine("selftest: hold: in the world, no checks (for the console and the pipe)");
    gt::start();
    if (selftestOnly("lua2")) selftestLua2Prepare();  // after gt::start's reload of the Lua mods
    // T1: every run starts the same: noon and sunny weather, whatever the save left
    CLOCK::SET_CLOCK_TIME(12, 0, 0, FALSE);
    setWeather(0);  // sunny
    logLine("selftest: the start: 12:00, weather sunny");
    // Let the world settle after loading (Garage may bring the last car back meanwhile). The game plays a scene of its
    // own then, 8 to 25 s and once 61 s, and near its end it puts the player on the save's spot, wherever a trip has
    // taken them by then (2026-12-22). So the checks start 3 s after it, 90 s later at most.
    const ULONGLONG began = GetTickCount64(), planned = began + settle * 1000ull;
    ULONGLONG scene = 0;  // when it was last seen
    for (ULONGLONG now = began; now < planned || (!asked && scene && now - scene < 3000 && now < planned + 90000); now = GetTickCount64()) {
        if (AUDIO::_0x5729033625EDA6F2()) scene = now;
        gt::pump(now < planned ? static_cast<int>(std::min<ULONGLONG>(planned - now, 100)) : 100);
    }
    snprintf(said, sizeof(said), "selftest: the checks start after %llu ms, the game's scene last seen at %lld ms", GetTickCount64() - began,
             scene ? static_cast<long long>(scene - began) : -1LL);
    logLine(said);
    // Garage first: the checks after teleport the player, and the last car comes back while the player is near.
    if (selftestOnly("savespage")) {
        selftestSaves();
        selftestDone("(part)");
        return;
    }
    if (selftestOnly("updates")) {
        selftestUpdates();
        selftestDone("(part)");
        return;
    }
    if (selftestOnly("edge")) {
        selftestEdge();
        return;
    }
    if (selftestOnly("movekey") || selftestOnly("movedkey")) {
        selftestOnly("movekey") ? selftestMoveKey() : selftestMovedKey();
        selftestDone("(part)");
        return;
    }
    if (selftestOnly("keys")) {
        selftestKeys();
        selftestDone("(part)");
        return;
    }
    if (selftestOnly("guard")) {
        selftestGuard();
        selftestDone("(part)");
        return;
    }
    if (selftestOnly("lua2")) {
        selftestLua2();
        selftestDone("(part)");
        return;
    }
    if (selftestOnly("gamepic")) {
        selftestPreview();
        selftestDone("(part)");
        return;
    }
    if (selftestOnly("loadreport")) {
        selftestLoadReport();
        selftestDone("(loadreport)");
        return;
    }
    if (selftestOnly("noplay")) {
        selftestNoPlay();
        selftestDone("(noplay)");
        return;
    }
    if (selftestOnly("waypoint")) {
        selftestWaypoint();
        selftestDone("(waypoint)");
        return;
    }
    if (selftestOnly("suvparts")) {
        gt::suvParts();
        selftestDone("(suvparts)");
        return;
    }
    if (selftestOnly("noworld")) {
        selftestNoWorld();
        selftestDone("(noworld)");
        return;
    }
    if (selftestOnly("pointer")) {
        selftestPointer();
        selftestDone("(pointer)");
        return;
    }
    if (selftestOnly("r5") || selftestOnly("peds") || selftestOnly("places") || selftestOnly("weather") || selftestOnly("player") ||
        selftestOnly("anims") || selftestOnly("weapons") || selftestOnly("objects") ||
        selftestOnly("squad") || selftestOnly("vehicles") || selftestOnly("camangles") || selftestOnly("previews") ||
        selftestOnly("feet")) {
        selftestR5();
        selftestDone("(part)");
        return;
    }
    if (selftestOnly("model")) {
        selftestModelDeath();
        selftestDone("(part)");
        return;
    }
    gt::run();
    if (selftestOnly("garage")) {
        selftestDone("(part)");
        return;
    }
    char d[160];
    Ped p = me();
    Vector3 pos = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    snprintf(d, sizeof(d), "ped %016llx:%016llx at %.1f %.1f %.1f", (unsigned long long)p.a, (unsigned long long)p.b,
             pos.x, pos.y, pos.z);
    check("player ped and position", p.valid() && (pos.x != 0 || pos.y != 0), d);
    int hp = ENTITY::GET_ENTITY_HEALTH(p), max = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
    snprintf(d, sizeof(d), "health %d / %d", hp, max);
    check("health", max > 0, d);
    buildMods();  // the self-test loaded the Lua mods itself: Main > Time is the time mod's page
    int h0 = CLOCK::GET_CLOCK_HOURS();
    if (Item* hour = findItem("Hour +1")) hour->action();  // the built-in time mod's item
    WAIT(100);
    int h1 = CLOCK::GET_CLOCK_HOURS();
    snprintf(d, sizeof(d), "%d -> %d", h0, h1);
    check("clock +1 hour", h1 == (h0 + 1) % 24, d);
    Entity m = mover();
    Vector3 a = ENTITY::GET_ENTITY_COORDS(m, FALSE);
    step(0, 5);
    WAIT(50);
    Vector3 b = ENTITY::GET_ENTITY_COORDS(m, FALSE);
    snprintf(d, sizeof(d), "z %.2f -> %.2f", a.z, b.z);
    check("teleport up 5 m", b.z - a.z > 4.f && b.z - a.z < 7.f, d);  // the offset native measures from the entity root
    S.god = true;
    heal();
    snprintf(d, sizeof(d), "health %d / %d", ENTITY::GET_ENTITY_HEALTH(p), ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE));
    check("heal", ENTITY::GET_ENTITY_HEALTH(p) >= hp, d);
    snprintf(d, sizeof(d), "%d", PLAYER::GET_MAX_WANTED_LEVEL());
    stInfo("max wanted level read", d);
    snprintf(d, sizeof(d), "%s", HUD::IS_WAYPOINT_ACTIVE() ? "set" : "not set");
    stInfo("waypoint query", d);
    // The waypoint teleport's ground wait (issue #9), toward a point 300 m away: no native sets a waypoint.
    Vector3 from = ENTITY::GET_ENTITY_COORDS(m, FALSE);
    // No vehicles near the player until the landing is judged: in a 0.29.2 run they stood 2.3 m higher than where they landed.
    teleportToward(vec(from.x + 300.f, from.y + 300.f, 0.f));
    for (ULONGLONG end = GetTickCount64() + 95000; g_tp.phase && GetTickCount64() < end; WAIT(0))
        keepVehiclesAway(), tickWaypointTeleport();
    Vector3 to = ENTITY::GET_ENTITY_COORDS(m, FALSE);
    float dx = to.x - g_tp.dest.x, dy = to.y - g_tp.dest.y;
    snprintf(d, sizeof(d), "at %.1f %.1f %.1f, toward %.1f %.1f", to.x, to.y, to.z, g_tp.dest.x, g_tp.dest.y);
    check("waypoint teleport", g_tp.phase == 0 && dx * dx + dy * dy < 9.f, d);
    logUnderPlayer("waypoint teleport: under the player after the landing");
    // Judged once the landing isn't watched any more. On the ground, with no thing under the feet or around the player, and
    // within 6.5 m of the spot asked for: a spot inside a thing moves the player beside it. On top of a thing is a FAIL.
    waitForWatch(keepVehiclesAway);
    char stand[480] = "";
    bool stands = g_tp.landed && standsOnGround(stand, sizeof(stand), keepVehiclesAway);
    {
        char things[120];
        const bool clear = clearOfThings(things, sizeof(things));
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(m, FALSE);
        const float ax = at.x - from.x - 300.f, ay = at.y - from.y - 300.f, off = std::sqrt(ax * ax + ay * ay);
        const size_t used = strlen(stand);
        snprintf(stand + used, sizeof(stand) - used, "; %.1f m from the asked spot, %s", off, things);
        stands = stands && !g_tp.phase && clear && off < 6.5f;
    }
    if (!stands) {
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(m, FALSE);
        const Vehicle v = nearestVehicle(at, 50.f, [](Vehicle) { return true; });
        const size_t used = strlen(stand);
        snprintf(stand + used, sizeof(stand) - used, "; x %.1f y %.1f, on a vehicle %d, nearest vehicle %.1f m (-1: none in 50)", at.x,
                 at.y, PED::IS_PED_ON_VEHICLE(me(), FALSE), v.valid() ? gt::dist(at, ENTITY::GET_ENTITY_COORDS(v, FALSE)) : -1.f);
    }
    check("waypoint teleport found the ground", stands, stand);
    if (!stands) {  // 0.34.0's release check: 1 run of 4 ended 4.4 m above the ground, and nothing said on what
        logUnderPlayer("waypoint teleport: under the player after the failed check");
        shot("waypoint-ground");
    }
    // back where the step started: the point 300 m off can be a gap against a wall, where the game's camera draws black
    teleport(m, from);
    for (ULONGLONG end = GetTickCount64() + 5000; !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(m) && GetTickCount64() < end; WAIT(100))
        STREAMING::REQUEST_COLLISION_AT_COORD(from);
    WAIT(1000);
    snprintf(d, sizeof(d), "$%lld", static_cast<long long>(cashBalance()));
    stInfo("cash balance read", d);
    int64_t cash0 = cashBalance();
    if (cash0 >= 20000 && moneyAdd(VH_MONEY_WALLET, 10000 - cash0)) {  // the cheat tops the wallet up to $20,000 (#78)
        for (int i = 0; i < 40 && cashBalance() == cash0; i++) WAIT(50);
        cash0 = cashBalance();
    }
    BOOL ran = addStoryCash();
    for (int i = 0; ran && i < 40 && cashBalance() == cash0; i++) WAIT(50);  // the transaction lands a few frames later
    snprintf(d, sizeof(d), "ran %d, $%lld -> $%lld", ran, static_cast<long long>(cash0), static_cast<long long>(cashBalance()));
    check("cash cheat", ran && cashBalance() > cash0, d);
    for (const char* n : {"prop_am_gurney_01a", "a_f_m_aa_corporate_formal_mixed_high_00", "banshee"}) {
        const SpawnModel* sm = findModel(n);
        int kind = !sm ? -1 : n[0] == 'p' ? SPAWN_OBJECT : n[0] == 'a' ? SPAWN_PED : SPAWN_VEHICLE;
        Entity e = sm ? spawnModel(kind, *sm) : Entity{};
        BOOL seen = e.valid() && ENTITY::IS_ENTITY_VISIBLE(e);  // a ped the game made was there, but hidden
        snprintf(d, sizeof(d), "%s %016llx:%016llx visible %d", n, (unsigned long long)e.a, (unsigned long long)e.b, seen);
        // a vehicle reads not visible the moment it is made and visible seconds later (seen in game 2026-12-14)
        check(kind == SPAWN_OBJECT ? "spawn prop" : kind == SPAWN_PED ? "spawn ped" : "spawn vehicle",
              kind == SPAWN_VEHICLE ? e.valid() : seen, d);
    }
    WAIT(500);  // the spawned car (we are in it) settles
    check("looks: in the spawned vehicle to paint it", myVehicle().valid() && applyLook(0, 1), "paint 1 option 2");
    // 0.6.0: settings, search, garage, story.
    std::string t = settingsText();
    vm::Ini back = vm::Ini::parse(t);
    snprintf(d, sizeof(d), "%zu rows, %d bad", back.rows.size(), back.bad);
    check("settings text reads back", back.bad == 0 && back.rows.size() > 30, d);
    saveSettings(true);
    std::string onDisk;
    if (FILE* f = _wfopen(besideMe(L"ViceMenu.ini").c_str(), L"rb")) {
        char buf[4096];
        for (size_t got; (got = fread(buf, 1, sizeof(buf), f)) > 0;) onDisk.append(buf, got);
        fclose(f);
    }
    snprintf(d, sizeof(d), "%zu bytes on disk, %zu expected", onDisk.size(), t.size());
    check("ViceMenu.ini written", onDisk == t, d);
    g_query = "banshee";
    buildSearch();
    const SpawnModel* banshee = findModel("banshee");
    bool hit = false;
    for (auto& it : g_pages[SEARCH_P].items) hit |= banshee && it.model == banshee->key;
    snprintf(d, sizeof(d), "%zu rows for \"banshee\"", g_pages[SEARCH_P].items.size());
    check("search", hit, d);
    // M1: options are found too, on any page, and work from the search page (Speedometer is on a page of its own)
    g_query = "speedometer";
    buildSearch();
    const bool speedWas = S.showSpeed;
    Item* row = nullptr;
    for (auto& it : g_pages[SEARCH_P].items)
        if (it.flag == &S.showSpeed) row = &it;
    if (row) useItem(*row);
    snprintf(d, sizeof(d), "%s; Speedometer %s, then %s", row ? row->label.c_str() : "not found", speedWas ? "on" : "off",
             S.showSpeed ? "on" : "off");
    check("search: an option on another page is found and switched from the search page", row && S.showSpeed != speedWas, d);
    stShowPage("search-page", SEARCH_P);
    if (row) useItem(*row);  // back as it was
    // M2: an option as a favourite, on the Favourites page and in ViceMenu.ini; one whose row is gone is left out
    auto favsWere = g_favItems;
    g_favItems = {"Speedometer", "An option that is gone"};
    buildDynamic();
    bool favRow = false, goneShown = false;
    for (auto& it : g_pages[FAV_P].items) {
        favRow |= it.flag == &S.showSpeed;
        goneShown |= it.label.find("An option that is gone") != std::string::npos;
    }
    const auto backAgain = vm::splitNames(vm::Ini::parse(settingsText()).get("favourites", "items"), 50);
    snprintf(d, sizeof(d), "%zu rows on Favourites; ViceMenu.ini gives back %zu names", g_pages[FAV_P].items.size(), backAgain.size());
    check("favourites: an option is a favourite, kept in ViceMenu.ini; a gone one is left out",
          favRow && !goneShown && backAgain == g_favItems, d);
    stShowPage("favourites-page", FAV_P);
    g_favItems = favsWere;
    buildDynamic();
    {   // M5: a file in ViceMenu-lang adds a language without a rebuild
        const std::wstring dir = besideMe(L"ViceMenu-lang"), file = dir + L"\\xx-test.txt";
        CreateDirectoryW(dir.c_str(), nullptr);
        if (FILE* f = _wfopen(file.c_str(), L"wb")) fputs("# language: Test\n# code: xx-test\n# machine-made: no\nPlayer\tPLAYER XX\n"
                                                              "Gangs\tGANGS XX\nDances\tDANCES XX\n", f), fclose(f);
        const int was = g_langChoice;
        stShowPage("lang-before", MAIN);
        loadLanguages(true);
        int found = -1;
        for (size_t i = 0; i < g_langs.size(); i++)
            if (g_langs[i].code == "xx-test") found = static_cast<int>(i) + 2;
        g_langChoice = found;
        pickLanguage();
        const std::string shown = tr("Player");
        rebuildAll();  // the pages in the test language
        stShowPage("lang-test", MAIN);
        // B106: the spawn list's and the clip groups' titles too: page, row and search. Ids and favourites don't change
        int gangPages = 0, gangRows = 0, dancePages = 0, gangHits = 0;
        const SpawnModel* gangster = nullptr;
        for (int g = 0; g < kPeds.count; g++)
            if (!strcmp(kPeds.groups[g].title, "Gangs") && kPeds.groups[g].count) gangster = &kPeds.groups[g].models[0];
        for (const Page& pg : g_pages) {
            gangPages += pg.title == "GANGS XX" && !pg.items.empty();
            dancePages += pg.title == "DANCES XX" && !pg.items.empty();
            for (const Item& it : pg.items) gangRows += it.label == "GANGS XX" && it.id == "Gangs (page)";
        }
        const auto favsBefore = g_favs;
        if (gangster) g_favs = {gangster->key};
        g_query = "peds gangs xx";  // the row on Peds only: the peds on Change model's page match its title too
        buildDynamic();
        for (const Item& it : g_pages[SEARCH_P].items) gangHits += it.id == "Gangs (page)";
        bool gangFav = false;
        for (const Item& it : g_pages[FAV_P].items) gangFav |= gangster && it.model == gangster->key;
        g_favs = favsBefore;
        g_query.clear();
        DeleteFileW(file.c_str());
        RemoveDirectoryW(dir.c_str());  // only when it is empty: a folder of your own stays
        loadLanguages(true);
        g_langChoice = was;
        rebuildAll();
        snprintf(d, sizeof(d), "%zu languages; Player shows as \"%s\"", g_langs.size(), shown.c_str());
        check("languages: a file in ViceMenu-lang adds a language without a rebuild", found >= 2 && shown == "PLAYER XX", d);
        snprintf(d, sizeof(d), "Gangs: %d pages, %d rows, %d in the search, favourite %d; Dances: %d pages", gangPages, gangRows, gangHits, gangFav, dancePages);
        check("languages: the spawn list's and the clip groups' titles are translated, a favourite stays",
              gangPages == 2 && gangRows == 2 && gangHits == 1 && gangFav && dancePages == 1, d);
    }
    {   // Every page's rows to ViceMenu-items.txt (page, title, id, kind, label): the list M9's split must keep
        if (FILE* f = _wfopen(besideMe(L"ViceMenu-items.txt").c_str(), L"wb")) {
            for (size_t pi = 0; pi < g_pages.size(); pi++)
                for (const Item& it : g_pages[pi].items) {
                    const char* kind = it.model ? "model" : it.page >= 0 ? "page" : it.flag ? "toggle" : it.value ? "choice"
                                     : it.onStep ? "stepper" : it.action ? "action" : "info";
                    fprintf(f, "%zu\t%s\t%s\t%s\t%s\n", pi, g_pages[pi].title.c_str(), it.id.c_str(), kind, it.label.c_str());
                }
            fclose(f);
        }
    }
    {   // M10: a Lua mod zip installed, run, switched off and removed, all without leaving the game
        const std::wstring work = besideMe(L"ViceHook-selftest-zip"), zip = besideMe(L"vh-selftest-mod.zip");
        const std::wstring mod = besideMe(L"scripts\\vh-selftest-mod");
        toRecycleBin(work, false), toRecycleBin(mod, false), DeleteFileW(zip.c_str());
        // made by ViceMenu's own zip writer: Windows' tar.exe isn't there under Wine or Proton (#78)
        const std::string bytes = vm::zipStore({{"scripts/vh-selftest-mod/main.lua", "vh.page('Selftest mod'):action('Hi', function() end)\n"}});
        bool zipped = false;
        if (FILE* f = _wfopen(zip.c_str(), L"wb")) zipped = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size(), zipped = fclose(f) == 0 && zipped;
        const bool installed = zipped && installZip(zip);
        tickModJobs();
        g_lua.loadAll(besideMe(L"scripts"));
        const lh::Mod* sm = g_lua.find("vh-selftest-mod");
        const bool runs = sm && sm->on && sm->pages.size() == 1;
        {   // a newer zip over it, with a store.json of its own: the player's stays, main.lua is the new one
            const std::wstring store = mod + L"\\store.json";
            const std::string newer = vm::zipStore({{"scripts/vh-selftest-mod/main.lua", "vh.page('Selftest mod'):action('Hi', function() end)\nvh.page('Selftest two'):action('Hi', function() end)\n"},
                                                    {"scripts/vh-selftest-mod/store.json", "{\"from\":\"zip\"}"}});
            bool put = false;
            if (FILE* f = _wfopen(store.c_str(), L"wb")) put = fputs("{\"from\":\"player\"}", f) >= 0, put = fclose(f) == 0 && put;
            if (FILE* f = _wfopen(zip.c_str(), L"wb")) put = fwrite(newer.data(), 1, newer.size(), f) == newer.size() && put, put = fclose(f) == 0 && put;
            else put = false;
            const bool updated = put && installZip(zip);
            tickModJobs();
            g_lua.loadAll(besideMe(L"scripts"));
            const lh::Mod* um = g_lua.find("vh-selftest-mod");
            const size_t pages = um && um->on ? um->pages.size() : 0;
            char kept[64] = {};
            if (FILE* f = _wfopen(store.c_str(), L"rb")) kept[fread(kept, 1, sizeof(kept) - 1, f)] = 0, fclose(f);
            snprintf(d, sizeof(d), "files made %d, installed %d, pages %zu (2 in the newer zip), store.json %s", put, updated, pages, kept);
            check("mods: an update from a newer zip keeps what the mod saved", updated && pages == 2 && strcmp(kept, "{\"from\":\"player\"}") == 0, d);
        }
        switchLuaMod("vh-selftest-mod", false);
        g_lua.loadAll(besideMe(L"scripts"));
        sm = g_lua.find("vh-selftest-mod");
        const bool off = sm && !sm->on && sm->switchedOff && settingsText().find("off=vh-selftest-mod") != std::string::npos;
        const bool removed = toRecycleBin(mod);
        switchLuaMod("vh-selftest-mod", true);
        g_lua.loadAll(besideMe(L"scripts"));
        const bool gone = removed && !g_lua.find("vh-selftest-mod");
        g_luaReload = g_keepModsPage = false;
        toRecycleBin(work, false), DeleteFileW(zip.c_str());
        snprintf(d, sizeof(d), "zipped %d, installed %d, runs %d, switched off and kept off %d, removed to the Recycle Bin %d",
                 zipped, installed, runs, off, gone);
        check("mods: a zip installed, switched off and removed without leaving the game", installed && runs && off && gone, d);
    }
    {   // M9: Main > Time is the built-in time mod's page, with the ids the C++ page had (hotkeys and favourites use them)
        buildMods();  // the mods step just above loaded the Lua mods again
        std::string ids;
        for (const Item& it : g_pages[TIME_P].items) ids += (ids.empty() ? "" : "|") + it.id;
        const lh::Mod* tm = g_lua.find("time");
        const bool same = ids == "Hour +1|Hour -1|Morning (07:00)|Noon (12:00)|Evening (19:00)|Midnight (00:00)|Freeze clock|"
                                 "Follow PC clock|Game speed";
        snprintf(d, sizeof(d), "time mod %s; ids %s", tm ? (tm->builtin() ? "built in" : "from scripts\\time") : "not loaded",
                 ids.substr(0, 150).c_str());
        check("time page: the built-in Lua mod, same ids as before", tm && tm->on && same && findItem("Freeze clock"), d);
    }
    {   // M8: a profile saved, everything off, the profile used again, every setting reset; all acted on at once
        const auto was = fieldValues();
        const auto profilesWere = g_profiles;
        S.god = S.superJump = true;
        S.runRate = 0;
        vm::keepProfile(g_profiles, "selftest", fieldValues());
        settingsOff();
        const bool off = !S.god && !S.superJump && S.runRate == 0;
        useProfile("selftest");
        const bool used = S.god && S.superJump && S.runRate == 0;
        settingsReset();
        const bool reset = !S.god && !S.superJump && S.runRate == 2 && S.enterSpawned;
        const bool kept = settingsText().find("[profile: selftest]") != std::string::npos;
        g_profiles = profilesWere;
        setFields(was);
        snprintf(d, sizeof(d), "everything off %d, the profile back %d, reset %d, in ViceMenu.ini %d", off, used, reset, kept);
        check("profiles: switching a profile applies it at once; everything off; reset", off && used && reset && kept, d);
    }
    {   // M6: every help text in help.h reaches a row of a built page (by the row's English name)
        std::set<std::string> ids;
        for (const Page& pg : g_pages)
            for (const Item& it : pg.items)
                if (!helpKey(it).empty()) ids.insert(helpKey(it));
        if (savesThere()) {  // two rows of Save backups are only there while a restore waits
            const vm::SavesDesk deskWas = g_saves;
            g_saves = {};
            g_saves.known = true;
            g_saves.state = vm::SaveState::Asking;
            g_saves.info.queued = "selftest";
            buildSaves();
            for (const Item& it : g_pages[SAVES_P].items)
                if (!helpKey(it).empty()) ids.insert(helpKey(it));
            g_saves = deskWas;
            buildSaves();
        }
        int reached = 0;
        std::string missing;
        for (auto& h : kHelp) {
            const std::string k = h.first;
            if (ids.count(k) || k == "Forget a saved vehicle" || k == "Forget a saved position") reached++;  // shown once one is saved
            else if (missing.size() < 160) missing += std::string(missing.empty() ? "" : ", ") + h.first;
        }
        snprintf(d, sizeof(d), "%d of %zu reach a row; not found: %s", reached, std::size(kHelp), missing.empty() ? "none" : missing.c_str());
        check("help: every help text reaches its row", reached == static_cast<int>(std::size(kHelp)), d);
    }
    {   // M4: a theme file changes the look while the game runs, and the look comes back without it
        const std::wstring tp = besideMe(L"ViceMenu.theme");
        if (GetFileAttributesW(tp.c_str()) != INVALID_FILE_ATTRIBUTES) {
            stInfo("theme: a theme file changes the look without a restart", "not run: you have a ViceMenu.theme");
        } else {
            stShowPage("theme-before", MAIN);
            if (FILE* f = _wfopen(tp.c_str(), L"wb")) fputs("accent = 0x40C040FF\nlayout = Right\n", f), fclose(f);
            int waited = 0;
            for (; waited < 50 && !(g_theme.accent == 0x40C040FF && X > 0.5f); waited++) WAIT(100), applyTheme();
            const bool changed = g_theme.accent == 0x40C040FF && X > 0.5f;
            stShowPage("theme-file", MAIN);
            DeleteFileW(tp.c_str());
            for (int i = 0; i < 50 && g_themeFile.have; i++) WAIT(100), applyTheme();
            snprintf(d, sizeof(d), "accent %08X and the Right layout after %d ms; back to Misc's look: %s", g_theme.accent,
                     waited * 100, g_themeFile.have ? "no" : "yes");
            check("theme: a theme file changes the look without a restart", changed && !g_themeFile.have, d);
        }
    }
    g_query.clear();
    buildSearch();
    size_t cars = g_garage.size();
    saveVehicle();
    bool saved = g_garage.size() == cars + 1 && g_garage.back().look[0] == 1;
    Entity again = saved ? spawnSaved(g_garage.back()) : Entity{};
    snprintf(d, sizeof(d), "saved %d, spawned %016llx:%016llx", saved, (unsigned long long)again.a, (unsigned long long)again.b);
    check("garage: save the painted vehicle and spawn it again with its looks", saved && again.valid(), d);
    // M17: every part it had is on the copy (read back from the game), and the line in ViceMenu.ini reads back the same
    if (saved && again.valid()) {
        std::vector<uint32_t> back(1024);
        const int n = getVehicleParts(again, back.data(), static_cast<int>(back.size()));
        back.resize(n > 0 && n <= 1024 ? n : 0);
        int have = 0;
        for (uint32_t pt : g_garage.back().parts) have += std::find(back.begin(), back.end(), pt) != back.end();
        char first[16] = "";
        if (!g_garage.back().parts.empty()) snprintf(first, sizeof(first), " | %X", g_garage.back().parts[0]);
        const bool inIni = first[0] && settingsText().find(first) != std::string::npos;
        snprintf(d, sizeof(d), "%zu parts saved, %d of them on the copy (%d parts in all); in ViceMenu.ini %d", g_garage.back().parts.size(),
                 have, n, inIni);
        check("garage: every part of a saved vehicle is on the copy", !g_garage.back().parts.empty() && inIni &&
                  have == static_cast<int>(g_garage.back().parts.size()), d);
    }
    if (saved) g_garage.pop_back();
    BOOL gave = giveWeapon(me(), 0x63701876);  // WEAPONSPEC_PISTOL_SERVICE_DEFAULT, the Duke 1922
    WAIT(100);
    snprintf(d, sizeof(d), "gave %d, HAS_PED_GOT_WEAPON %d", gave, WEAPON::HAS_PED_GOT_WEAPON(me(), 0x63701876, 0, FALSE));
    check("give one weapon (Duke 1922)", gave, d);
    // The game keeps only as many as the player has room for (2 short weapons by default) and refuses the rest, and since
    // 0.28.0 giveWeapon says so: the count ViceMenu reports must be what the player really has, at least one.
    int pistols = giveGroups(0, 1);
    WAIT(100);
    int has = 0;
    for (int i = 0; i < kWeapons[0].count; i++) has += WEAPON::HAS_PED_GOT_WEAPON(me(), kWeapons[0].weapons[i].key, 0, FALSE) != FALSE;
    snprintf(d, sizeof(d), "gave %d of %d %s, the player has %d of them", pistols, kWeapons[0].count, kWeapons[0].title, has);
    check("give a whole weapon group: the count given is what the player has", pistols >= 1 && pistols == has, d);
    // 0.8.0: saved positions, a landmark, the prop editor and its sets, performance parts. Each is put back after.
    {
        Entity mv = mover();
        Vector3 here = ENTITY::GET_ENTITY_COORDS(mv, FALSE);
        size_t places = g_places.size();
        savePlaceHere("Selftest spot");
        logStanding("saved position: where it was saved", mv);  // no wait: the check has to see a car as a player can save it
        logUnderPlayer("saved position: under the player where it was saved");
        step(0, 5);
        WAIT(50);
        goToPlace(g_places.size() - 1);
        // The game settles the mover for a few frames after the teleport (1.1 m and 2.5 m off 50 ms after): wait for it, up to 3 s
        const ULONGLONG went = GetTickCount64();
        Vector3 there = ENTITY::GET_ENTITY_COORDS(mv, FALSE);
        for (WAIT(50); GetTickCount64() - went < 3000; WAIT(0)) {
            there = ENTITY::GET_ENTITY_COORDS(mv, FALSE);
            if (std::fabs(there.z - here.z) < 1.5f) break;
        }
        const ULONGLONG settled = GetTickCount64() - went;
        int bad = 0;
        std::vector<vm::Place> reread = vm::readPlaces(vm::Ini::parse(settingsText()), &bad);
        snprintf(d, sizeof(d), "%zu -> %zu positions, back at %.1f %.1f %.1f after %llu ms (saved %.1f %.1f %.1f), ini reads %zu, %d bad", places,
                 g_places.size(), there.x, there.y, there.z, settled, here.x, here.y, here.z, reread.size(), bad);
        // 1.5 m: a car that has just been spawned is still settling (1.1 m off under VIctory, 2026-12-12)
        const bool level = std::fabs(there.z - here.z) < 1.5f;
        check("saved position: named, gone to, in the ini", g_places.size() == places + 1 && level &&
                  reread.size() == g_places.size() && reread.back().name == "Selftest spot", d);
        if (!level) {  // 0.35.0's release check: 1 run of 4 ended 2.1 m too high in a car, and nothing said on what
            logStanding("saved position: after the failed check", mv);
            logUnderPlayer("saved position: under the player after the failed check");
            shot("saved-position");
        }
        g_places.resize(places);
        const Landmark& lm = kLandmarks[0];
        teleportToward(vec(lm.x, lm.y, lm.z), lm.name);
        for (ULONGLONG end = GetTickCount64() + 95000; g_tp.phase && GetTickCount64() < end; WAIT(0)) tickWaypointTeleport();
        Vector3 at = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
        snprintf(d, sizeof(d), "%s: at %.1f %.1f %.1f, landmark %.1f %.1f %.1f, ground %d", lm.name, at.x, at.y, at.z, lm.x, lm.y, lm.z,
                 g_tp.landed);
        check("landmark teleport", g_tp.phase == 0 && std::fabs(at.x - lm.x) < 3.f && std::fabs(at.y - lm.y) < 3.f, d);
        teleport(mover(), here);
        WAIT(500);
        // The prop editor: a gurney spawned, moved up 1 m and turned 15 degrees, saved as a set, deleted, loaded again.
        const SpawnModel* gurney = findModel("prop_am_gurney_01a");
        size_t propsBefore = g_props.size();
        Entity pe = gurney ? spawnModel(SPAWN_OBJECT, *gurney) : Entity{};
        bool listed = g_props.size() == propsBefore + 1;
        g_sel = static_cast<int>(g_props.size()) - 1;
        int ms = g_moveStep, ts = g_turnStep;
        g_moveStep = 2, g_turnStep = 2;  // 1 m, 15 degrees
        Vector3 c0 = ENTITY::GET_ENTITY_COORDS(pe, FALSE), r0 = ENTITY::GET_ENTITY_ROTATION(pe, 2);
        moveProp(2, 1);
        turnProp(2, 1);
        WAIT(100);
        Vector3 c1 = ENTITY::GET_ENTITY_COORDS(pe, FALSE), r1 = ENTITY::GET_ENTITY_ROTATION(pe, 2);
        float turned = std::fmod((r1.z - r0.z) / kRad + 540.f, 360.f) - 180.f;
        snprintf(d, sizeof(d), "listed %d, z %.2f -> %.2f, yaw %.3f -> %.3f rad (turned %.1f deg)", listed, c0.z, c1.z, r0.z, r1.z, turned);
        check("prop editor: the spawned prop moves up 1 m and turns 15 degrees", listed && std::fabs(c1.z - c0.z - 1.f) < 0.1f &&
                  std::fabs(turned - 15.f) < 1.f, d);
        // Only the test prop goes in the set.
        std::vector<LiveProp> others(g_props.begin(), g_props.end() - (listed ? 1 : 0));
        if (listed) g_props.erase(g_props.begin(), g_props.end() - 1);
        bool setSaved = listed && saveSet("ViceMenu selftest");
        std::wstring file = setsDir() + L"\\ViceMenu selftest.txt";
        bool ok = false;
        std::string text = readFileText(file, &ok);
        if (listed) deleteProp(0);
        WAIT(100);
        bool gone = !ENTITY::DOES_ENTITY_EXIST(pe);
        int made = setSaved ? loadSet(file, "ViceMenu selftest") : 0;
        WAIT(100);
        Vector3 c2{}, r2{};
        if (!g_props.empty()) c2 = ENTITY::GET_ENTITY_COORDS(g_props.back().e, FALSE), r2 = ENTITY::GET_ENTITY_ROTATION(g_props.back().e, 2);
        snprintf(d, sizeof(d), "saved %d (%zu bytes), deleted %d, loaded %d at z %.2f yaw %.3f rad", setSaved, text.size(), gone, made, c2.z, r2.z);
        check("prop set: saved to a file, the prop deleted, loaded back where it was",
              setSaved && ok && gone && made == 1 && std::fabs(c2.z - c1.z) < 0.1f && std::fabs(r2.z - r1.z) < 0.02f, d);
        if (listed)
            while (!g_props.empty()) deleteProp(g_props.size() - 1);
        g_props = others;
        g_sel = -1;
        g_moveStep = ms, g_turnStep = ts;
        DeleteFileW(file.c_str());
        RemoveDirectoryW(setsDir().c_str());  // only if empty
        // Performance parts: added to the car as looks are; read back in the Garage section (gt::run).
        Vehicle car = myVehicle();
        if (car.valid()) applyPerf(0, 1);
        snprintf(d, sizeof(d), "in a vehicle %d, engine part 0x%08X added", car.valid(), kPerf[0].ids[1]);
        check("performance part added without a fault", car.valid(), d);
        g_dirtyPages = true;
        refreshPages();
    }
    // 0.7.0: Keys page, hotkeys, the update question, About. Each change is put back after.
    {
        auto iniOnDisk = [] {
            std::string s;
            if (FILE* f = _wfopen(besideMe(L"ViceMenu.ini").c_str(), L"rb")) {
                char buf[4096];
                for (size_t got; (got = fread(buf, 1, sizeof(buf), f)) > 0;) s.append(buf, got);
                fclose(f);
            }
            return s;
        };
        Bindings keep = g_bind;
        int answer = g_updateAnswer;
        bool god = S.god;
        // The keys the open menu keeps from the game, and NumLock as the menu sees it.
        std::string kept;
        for (int vk = 1; vk < 256; vk++)
            if (route(g_bind, vk, true).keepFromGame) kept += vkLabel(vk) + " ";
        snprintf(d, sizeof(d), "%.200s", kept.c_str());
        check("keys kept from the game while open", kept.find("Up ") != std::string::npos && kept.find("Enter ") != std::string::npos &&
                  kept.find("Backspace ") != std::string::npos, d);
        snprintf(d, sizeof(d), "NumLock %s (GetKeyState %d), hint %s", g_numLock ? "on" : "off", GetKeyState(VK_NUMLOCK) & 1,
                 numLockHint(g_bind, g_numLock) ? "shown" : "not shown");
        stInfo("NumLock as the menu sees it", d);
        // Keys page: Up's second key set to I as the page does it, then written to the ini.
        g_capture = {true, K_UP, 1, "", "Up"};
        captureKey('I');
        saveSettings(true);
        std::string disk = iniOnDisk();
        snprintf(d, sizeof(d), "second Up key %s, ini %s up2=I", vkName(g_bind.key[K_UP][1]).c_str(),
                 disk.find("up2=I\n") != std::string::npos ? "has" : "lacks");
        check("keys page: a key set in game is written to the ini", g_bind.key[K_UP][1] == 'I' && disk.find("up2=I\n") != std::string::npos, d);
        // Hotkey: F13 for God mode (no layer uses it), pressed with the menu closed.
        g_capture = {true, K_NONE, 0, "God mode", "God mode"};
        captureKey(VK_F13);
        g_capture = {true, K_NONE, 0, "Repair and clean", "Repair and clean"};
        captureKey(VK_F13);  // refused: already God mode's
        bool refused = g_capture.active && !g_bind.hotkeyFor("Repair and clean");
        g_capture.active = false;
        g_open = false;
        S.god = false;
        g_hotPressed.push_back({VK_F13, ""});
        handleInput();
        saveSettings(true);
        disk = iniOnDisk();
        snprintf(d, sizeof(d), "god %d after F13, F13 refused for a second item %d, ini %s F13=God mode", S.god, refused,
                 disk.find("F13=God mode\n") != std::string::npos ? "has" : "lacks");
        check("hotkey: F13 turns God mode on with the menu closed, saved, a taken key refused",
              S.god && refused && disk.find("F13=God mode\n") != std::string::npos, d);
        {   // M7: Ctrl+F14 through the key handler, set to work where the player isn't, then where they are; LB+X
            auto press = [](std::initializer_list<DWORD> keys) {
                for (DWORD k : keys) onKey(k, 1, 0, FALSE, FALSE, FALSE, FALSE);
                for (DWORD k : keys) onKey(k, 1, 0, FALSE, FALSE, TRUE, TRUE);
                handleInput();
            };
            const int now = PED::IS_PED_IN_ANY_VEHICLE(PLAYER::PLAYER_PED_ID(), FALSE, FALSE, FALSE) ? 2 : 1;
            std::string why;
            S.god = false;
            const bool set = g_bind.setHotkey("God mode", VK_F14, &why, CH_CTRL, 0, 3 - now);
            press({VK_CONTROL, VK_F14});
            const bool elsewhere = !S.god;
            g_bind.setWhen("God mode", now, &why);
            press({VK_CONTROL, VK_F14});
            const bool here = S.god;
            press({VK_F14});  // F14 without Ctrl: not this hotkey
            const bool plain = S.god;
            g_bind.setHotkey("God mode", 0, &why, 0, padBit(VK_GAMEPAD_LEFT_SHOULDER) | padBit(VK_GAMEPAD_X));
            press({VK_GAMEPAD_LEFT_SHOULDER, VK_GAMEPAD_X});
            const bool pad = !S.god;
            snprintf(d, sizeof(d), "set %d; %s: not run where it doesn't work %d, run where it does %d, F14 alone left it %d; LB+X %d",
                     set, now == 2 ? "in a vehicle" : "on foot", elsewhere, here, plain, pad);
            check("bindings: Ctrl+F14 runs only where it is set to work; a pad combo runs too", set && elsewhere && here && plain && pad, d);
            S.god = true;  // as the F13 step left it
            g_bind.setHotkey("God mode", VK_F13, &why);
        }
        // The update question: shown at the first open when unanswered, answered No, then not shown again.
        g_updateAnswer = -1;
        g_asked = false;
        g_stack = {0};
        InterlockedIncrement(&g_pressed[K_OPEN]);
        handleInput();
        bool asked = g_open && g_stack.back() == ASK_P;
        answerUpdates(false);
        saveSettings(true);
        disk = iniOnDisk();
        g_open = false;
        InterlockedIncrement(&g_pressed[K_OPEN]);
        handleInput();
        bool askedTwice = g_stack.back() == ASK_P;
        // B34: the answer is ViceHook's now (ViceHook.ini [updates] check), and ViceMenu.ini keeps no checkUpdates line
        static auto updState = hookProc<decltype(::updatesState)>("updatesState");
        const int updKept = updState ? updState() : -9;
        snprintf(d, sizeof(d), "asked %d, answer %d, ViceHook's state %d, ViceMenu.ini %s checkUpdates, asked again %d", asked, g_updateAnswer,
                 updKept, disk.find("checkUpdates") != std::string::npos ? "has" : "lacks", askedTwice);
        check("update question: asked once, the answer kept by ViceHook, checks off",
              asked && g_updateAnswer == 0 && !g_checkUpdates && !askedTwice && updKept == 0 && disk.find("checkUpdates") == std::string::npos, d);
        // Copy for bug report, selected on the About page as a key press would, then the clipboard read back. The text
        // the clipboard held before is put back.
        auto clip = [] {
            std::wstring w;
            if (OpenClipboard(nullptr)) {
                if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
                    if (auto p = static_cast<const wchar_t*>(GlobalLock(h))) w = p, GlobalUnlock(h);
                CloseClipboard();
            }
            std::string s(w.size() * 3 + 1, '\0');
            s.resize(static_cast<size_t>(std::max(0, WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], static_cast<int>(s.size()), nullptr, nullptr) - 1)));
            return s;
        };
        // Another program can hold the clipboard open (the second test PC's M29 boots, 2026-12-18): then it is tried for 3 s, and
        // still held it is accepted, naming that program, as nothing ViceMenu does can open it
        auto holder = [] {
            DWORD pid = 0;
            if (HWND w = GetOpenClipboardWindow()) GetWindowThreadProcessId(w, &pid);
            std::string s = "a program Windows doesn't name";
            if (pid && pid != GetCurrentProcessId())
                if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                    char p[MAX_PATH];
                    DWORD n = MAX_PATH;
                    if (QueryFullProcessImageNameA(h, 0, p, &n)) s = strrchr(p, '\\') ? strrchr(p, '\\') + 1 : p;
                    CloseHandle(h);
                }
            return s;
        };
        auto held = [] {
            if (OpenClipboard(nullptr)) return CloseClipboard(), false;
            return GetLastError() == ERROR_ACCESS_DENIED;
        };
        for (ULONGLONG end = GetTickCount64() + 3000; held() && GetTickCount64() < end;) WAIT(250);
        std::string before = clip();
        g_open = true;
        g_stack = {0, ABOUT_P};
        std::string copied, heldBy;
        // Presses the row until the clipboard starts with WANT, for 3 s. Windows counts every write to the clipboard, so text
        // that was there before the press never counts. heldBy stays set only when the clipboard was never free.
        auto pressCopy = [&](int row, const std::string& want) {
            g_cursor[ABOUT_P] = row;
            copied.clear(), heldBy.clear();
            bool wasFree = false;
            for (ULONGLONG end = GetTickCount64() + 3000;;) {
                if (!held()) wasFree = true;
                const DWORD writes = GetClipboardSequenceNumber();
                InterlockedIncrement(&g_pressed[K_SELECT]);
                handleInput();
                const bool written = GetClipboardSequenceNumber() != writes;
                copied = written ? clip() : "";
                if (written && copied.rfind(want, 0) == 0) break;
                if (held()) heldBy = holder();
                else wasFree = true;
                if (GetTickCount64() >= end) break;
                WAIT(250);
            }
            if (wasFree) heldBy.clear();
        };
        // Copy the troubleshooting link, the row above it (B72)
        const int last = static_cast<int>(g_pages[ABOUT_P].items.size()) - 1;
        const bool onLink = last > 0 && g_pages[ABOUT_P].items[last - 1].label == tr("Copy the troubleshooting link");
        const std::string link = "https://github.com/0x000NULL/vicehook/blob/main/docs/TROUBLESHOOTING.md";
        if (onLink) pressCopy(last - 1, link);
        const bool linkHeld = copied.empty() && !heldBy.empty();
        const std::string linkWhy = "another program held the clipboard open the whole 3 s (" + heldBy + "), so it couldn't be written";
        snprintf(d, sizeof(d), "selected %d, copied \"%.120s\"", onLink, copied.c_str());
        checkAccepted("about: Copy the troubleshooting link puts the page's address on the clipboard",
                      onLink && (linkHeld || copied == link),
                      d, linkHeld ? linkWhy.c_str() : nullptr);
        bool onCopy = g_pages[ABOUT_P].items[last].label == tr("Copy for bug report");
        pressCopy(last, "ViceHook " + hookBuild() + "\r\nGame build: ");
        bool clipHeld = copied.empty() && !heldBy.empty();
        for (ULONGLONG end = GetTickCount64() + 3000; !before.empty() && !copyText(before) && GetTickCount64() < end;) WAIT(250);
        g_open = false;
        for (size_t at; (at = copied.find("\r\n")) != std::string::npos;) copied.replace(at, 2, " / ");
        logLine(("selftest: clipboard after Copy for bug report: " + copied).c_str());
        snprintf(d, sizeof(d), "selected %d, %zu chars, starts \"%.20s\"", onCopy, copied.size(), copied.c_str());
        std::string heldWhy = "another program held the clipboard open the whole 3 s (" + heldBy + "), so it couldn't be written";
        checkAccepted("about: Copy for bug report puts the lines on the clipboard",
                      onCopy && (clipHeld || (copied.rfind("ViceHook " + hookBuild() + " / Game build: ", 0) == 0 &&
                                              copied.find("Natives bound: ") != std::string::npos &&
                                              copied.find("Log: ") != std::string::npos)),
                      d, clipHeld ? heldWhy.c_str() : nullptr);
        // About.
        auto about = aboutLines();
        std::string joined;
        for (auto& l : about) joined += l + " | ";
        snprintf(d, sizeof(d), "%.400s", joined.c_str());
        check("about page", getNativeCount() > 6000 && joined.find("unknown layer") == std::string::npos &&
                                  joined.find(" engine patterns resolved") != std::string::npos &&
                                  joined.find("engine patterns resolved; not found") == std::string::npos,
              d);
        g_bind = keep;
        if (answer >= 0) setUpdateAnswer(answer == 1);  // as it was (a run that hadn't answered keeps the No)
        S.god = god;
        g_open = false;
        g_stack = {0};
        g_dirtyPages = true;
        refreshPages();
        saveSettings(true);
    }
    // 0.9.0: a press made while an action runs doesn't run it again (#18); Change model there and back.
    {
        int runs = 0;
        int page = addPage({"selftest", {}});
        g_cursor.resize(g_pages.size(), 0);
        Item once;
        once.label = once.id = "selftest action";
        once.action = [&runs] { runs++, InterlockedIncrement(&g_pressed[K_SELECT]); };  // pressed again while it runs
        g_pages[page].items.push_back(once);
        g_open = true;
        g_stack = {0, page};
        InterlockedIncrement(&g_pressed[K_SELECT]);
        handleInput();
        handleInput();
        snprintf(d, sizeof(d), "ran %d time(s)", runs);
        check("a press made while an action runs doesn't run it again (#18)", runs == 1, d);
        g_stack = {0};
        g_open = false;
        g_rebuildAll = true;  // drops the test page, whatever was added after it
        refreshPages();
        // ViceMenu.ini written by something else (#17): the toggle it flips is read again, and the garage is kept.
        bool was = S.enterSpawned;
        size_t carsBefore = g_garage.size();
        saveSettings(true);
        std::string ini = settingsText();
        std::string flag = std::string("enterSpawned=") + (was ? "1" : "0") + "\n";
        size_t at = ini.find(flag);
        bool wrote = false;
        if (at != std::string::npos) {
            ini.replace(at, flag.size(), std::string("enterSpawned=") + (was ? "0" : "1") + "\n");
            if (FILE* f = _wfopen(besideMe(L"ViceMenu.ini").c_str(), L"wb")) {
                wrote = fwrite(ini.data(), 1, ini.size(), f) == ini.size();
                fclose(f);
            }
        }
        for (int i = 0; i < 8 && S.enterSpawned == was; i++, WAIT(100)) g_nextWatch = 0, watchSettings();
        snprintf(d, sizeof(d), "wrote %d, enterSpawned %d -> %d, garage %zu -> %zu", wrote, was, S.enterSpawned, carsBefore, g_garage.size());
        check("ViceMenu.ini changed on disk is read again, the garage kept (#17)", wrote && S.enterSpawned != was &&
                  g_garage.size() == carsBefore, d);
        S.enterSpawned = was;
        g_lastSaved.clear();  // written again from memory, whatever the step left in the file
        saveSettings(true);
        Vehicle car = myVehicle();
        leaveVehicleForTest();  // Change model wants the player on foot
        Ped own = me();
        uint64_t ownKey = modelKey(own);
        const SpawnModel* pm = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
        gt::pictureHere("change-model-own");
        bool changed = pm && changeModelSteady(*pm);
        Ped as = me();
        snprintf(d, sizeof(d), "on foot %d, ped %016llx:%016llx model %016llx (want %016llx), own %016llx parked %d", !car.valid() ||
                 !myVehicle().valid(), (unsigned long long)as.a, (unsigned long long)as.b, (unsigned long long)modelKey(as),
                 (unsigned long long)(pm ? pm->key : 0), (unsigned long long)ownKey, sameEntity(g_ownPed, own));
        check("change model: the player is a new ped of the chosen model", changed && !sameEntity(as, own) && pm &&
                  modelKey(as) == pm->key && sameEntity(g_ownPed, own), d);
        gt::pictureHere("change-model");
        for (ULONGLONG end = GetTickCount64() + 3000; GetTickCount64() < end; WAIT(0)) tickHeld();
        bool returned = backToOwn();
        WAIT(100);
        snprintf(d, sizeof(d), "own again %d, model %016llx (own %016llx), the model's ped gone %d", sameEntity(me(), own),
                 (unsigned long long)modelKey(me()), (unsigned long long)ownKey, !ENTITY::DOES_ENTITY_EXIST(as));
        check("change model: back to the player's own character", returned && sameEntity(me(), own) && modelKey(me()) == ownKey &&
                  !ENTITY::DOES_ENTITY_EXIST(as), d);
        if (car.valid() && ENTITY::DOES_ENTITY_EXIST(car)) PED::SET_PED_INTO_VEHICLE(me(), car, -1), WAIT(500);  // painted below
    }
    g_open = true;
    g_stack = {0, PLAYER_P};
    logLine("selftest: menu open on the Player page for 60 s; paint 1 and the rims change every 8 s");
    constexpr int kRims = kLookSlots - 1;  // the last slot (spawnlist.py)
    ULONGLONG until = GetTickCount64() + 60000, nextPaint = GetTickCount64() + 8000;
    for (int k = 2; GetTickCount64() < until;) {
        if (GetTickCount64() >= nextPaint && myVehicle().valid()) {
            int rim = k * 61 % kLooks[kRims].count;  // spread over the list
            snprintf(d, sizeof(d), "selftest: paint 1 option %d, rims %s", k % kLooks[0].count + 1,
                     kLooks[kRims].names[rim]);
            applyLook(0, k % kLooks[0].count);
            applyLook(kRims, rim);
            logLine(d);
            k++, nextPaint += 8000;
        }
        tickHeld();
        draw();
        drawHud();
        WAIT(0);
    }
    // Each 0.6.0 page for 10 s, for pictures: the search for "banshee", the garage, the story page, then the main
    // page in Chinese (the language is put back after).
    struct Show { const char* what; std::vector<int> stack; std::function<void()> before; };
    bool numLock = g_numLock;
    std::vector<Show> shows = {
        // 0.7.0: the Keys page as it looks with NumLock off (the state is set here: no key may be pressed), and About.
        {"keys page, NumLock off", {0, KEYS_P}, [] { g_numLock = false; }},
        {"about page", {0, ABOUT_P}, [] { g_numLock = true; }},
        {"search \"banshee\"", {0, SPAWN_P, SEARCH_P}, [] { g_query = "banshee"; g_dirtyPages = g_queryChanged = true; }},
        {"garage", {0, VEHICLE_P, GARAGE_P}, nullptr},
        {"story", {0, STORY_P}, nullptr},
        {"saved positions", {0, TELEPORT_P, PLACES_P}, nullptr},
        {"landmarks", {0, TELEPORT_P, LANDMARKS_P}, nullptr},
        {"prop editor", {0, SPAWN_P, PROPS_P}, nullptr},
        {"performance parts", {0, VEHICLE_P, PERF_P}, nullptr},
        {"change model", {0, PLAYER_P, g_modelShelf}, nullptr},
        {"zh-CN main page", {0}, [] {
            for (size_t i = 0; i < g_langs.size(); i++)
                if (g_langs[i].code == "zh-CN") g_langChoice = static_cast<int>(i) + 2;
            g_rebuildAll = true;
        }},
    };
    int lang = g_langChoice;
    for (auto& sh : shows) {
        if (sh.before) sh.before();
        refreshPages();
        g_stack = sh.stack;
        snprintf(d, sizeof(d), "selftest: showing %s for 10 s", sh.what);
        logLine(d);
        const Page& pg = g_pages[g_stack.back()];  // what the page holds, for the log (pictures can't see the overlay)
        std::string rows = pg.title + " (" + std::to_string(pg.items.size()) + "):";
        for (size_t i = 0; i < pg.items.size() && i < 4; i++) rows += " | " + pg.items[i].label;
        logLine(("selftest: page " + rows).c_str());
        for (ULONGLONG end = GetTickCount64() + 10000; GetTickCount64() < end; WAIT(0)) {
            tickHeld();
            draw();
            drawHud();
        }
    }
    g_langChoice = lang;
    g_numLock = numLock;
    g_query.clear();
    g_rebuildAll = g_dirtyPages = true;
    refreshPages();
    g_stack = {0};
    g_open = false;
    selftestPreview();
    selftestKeys();  // it leaves the menu as a player would, closed by F4
    selftestDone();
}

// ViceHook checks for missions (a search of the script heaps) only while someone subscribes to mission_started or
// mission_ended by name. For the Lua mods that listen for them (or for "*"), ViceMenu holds those two subscriptions.
// They do nothing themselves: the "*" one made at start hands every event on to the Lua mods, these two included.
void tickMissionEvents() {
    static int subs[2];
    static auto sub = hookProc<decltype(::eventSubscribe)>("eventSubscribe");
    static auto unsub = hookProc<decltype(::eventUnsubscribe)>("eventUnsubscribe");
    if (!sub || !unsub) return;
    const bool want = g_lua.wantsEvent("mission_started") || g_lua.wantsEvent("mission_ended");
    if (want == (subs[0] != 0)) return;
    static const char* const names[] = {"mission_started", "mission_ended"};
    for (int i = 0; i < 2; i++) {
        if (want) subs[i] = sub(g_module, names[i], [](const char*, const char*, void*) {}, nullptr);
        else unsub(subs[i]), subs[i] = 0;
    }
}

// One frame of the menu: keys, the page, drawing. The self-test's keys part runs it too, between its presses.
void menuFrame(bool restored) {
    syncInputOwner();
    readHookKeys();
    handleInput();
    passHookKeysWhileWaiting(g_open && g_capture.active && menuHasInput());
    closeAfterAsk();
    syncInputOwner();  // a name page that opened or closed just now
    g_lua.askShown(askPage() && menuHasInput(), askPage());
    g_lua.frame();
    tickMissionEvents();
    tickHeld();
    tickModJobs();
    tickSaves();
    if (g_open) {
        draw();
    }
    if (g_open && menuHasInput()) {
        blockGameInput(VH_BLOCK_PAD_NAV | (searching() || naming() || g_capture.active ? VH_BLOCK_KEYBOARD : 0));
        for (int vk = 1; vk < 256; vk++)  // the menu's own keys (numpad, arrows, Enter, Backspace ...); not the rest
            if (route(g_bind, vk, true).keepFromGame) blockGameKey(vk);
    }
    for (int vk : g_menuDown) blockGameKey(vk);  // until let go, also after the menu closed
    drawHud();
    lateSettings(restored);
    saveSettings(false);
    if (restored) watchSettings();
    guardSaves();
    modelAfterSave();
    tickMenuEvents();
    WAIT(0);
}

// The menu tree for ViceHook's console line "menu" and its MCP tool (W11): "vicehook.menu.tree" {"id":N} is answered
// with "vicehook.menu.tree.result" {"id","pages":[{"title","items":[{"label","kind","value"}]}],"open","row","input"}:
// "row" is the highlighted row of the open page (from 0), "input" whether the menu has input (B30). kind is
// action, toggle, choice, step, page or info; value is what the menu shows beside it, else "". An event holds up to
// 32 KiB, so pages are listed in order until about 30,000 bytes, and "more" says how many pages were left out.
void jsonText(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') out += '\\', out += static_cast<char>(c);
        else if (c < 0x20) {
            char b[8];
            snprintf(b, sizeof(b), "\\u%04x", c);
            out += b;
        } else out += static_cast<char>(c);
    }
    out += '"';
}
std::string menuTreeJson(double id) {
    char head[48];
    snprintf(head, sizeof(head), "{\"id\":%.0f,\"pages\":[", id);
    std::string out = head;
    size_t listed = 0;
    for (; listed < g_pages.size(); listed++) {
        const Page& pg = g_pages[listed];
        std::string one = listed ? ",{\"title\":" : "{\"title\":";
        jsonText(one, pg.title);
        one += ",\"items\":[";
        for (size_t i = 0; i < pg.items.size(); i++) {
            const Item& it = pg.items[i];
            const char* kind = it.page >= 0 ? "page" : it.flag ? "toggle" : it.value && !it.options.empty() ? "choice"
                             : it.onStep ? "step" : it.action ? "action" : "info";
            std::string value = it.flag ? (*it.flag ? "on" : "off")
                              : it.value && *it.value >= 0 && *it.value < static_cast<int>(it.options.size()) ? it.options[*it.value] : "";
            one += i ? ",{\"label\":" : "{\"label\":";
            jsonText(one, it.label);
            one += std::string(",\"kind\":\"") + kind + "\",\"value\":";
            jsonText(one, value);
            one += "}";
        }
        one += "]}";
        if (out.size() + one.size() > 30000) break;
        out += one;
    }
    out += "],\"open\":";
    jsonText(out, g_open && !g_stack.empty() && g_stack.back() < static_cast<int>(g_pages.size()) ? g_pages[g_stack.back()].title : "");
    const int page = g_stack.empty() ? 0 : g_stack.back();
    out += ",\"row\":" + std::to_string(page < static_cast<int>(g_cursor.size()) ? g_cursor[page] : 0);
    out += std::string(",\"input\":") + (menuHasInput() ? "true" : "false");
    out += ",\"more\":" + std::to_string(g_pages.size() - listed) + "}";
    return out;
}

void scriptMain() {
    startSaves();
    g_numLock = (GetKeyState(VK_NUMLOCK) & 1) != 0;
    recallPeds();
    recallRiskYes();
    loadSettings();
    syncUpdateAnswer();  // with no ViceMenu.ini yet, nothing above asked ViceHook
    pickLanguage();
    build();
    char hello[160];
    snprintf(hello, sizeof(hello), "ViceMenu ready on game build %u, %s; ViceMenu.ini: %d values not read", getGameVersion(),
             g_lang ? g_lang->code.c_str() : "English", g_iniBad);
    logLine(hello);
    // Every event on ViceHook's bus goes to the Lua mods (queued: handed to them in their next frame). Before
    // the self-test, whose Lua mods use the bus too.
    if (auto sub = hookProc<decltype(::eventSubscribe)>("eventSubscribe"))
        sub(g_module, "*", [](const char* name, const char* json, void*) {
            if (!strcmp(name, "save_started")) saveWarning();
            g_lua.event(name, json);
        }, nullptr);
    if (auto sub = hookProc<decltype(::eventSubscribe)>("eventSubscribe")) {
        sub(g_module, "vicehook.menu.tree", [](const char*, const char* json, void*) {
            static auto emit = hookProc<decltype(::eventEmit)>("eventEmit");
            const double id = json ? l2Num(json, "id") : NAN;
            if (emit) emit("vicehook.menu.tree.result", menuTreeJson(std::isnan(id) ? 0 : id).c_str());
        }, nullptr);
    }
    if (selftestAsked()) selftest();
    uint32_t v = getHookVersion();
    notifyf("ViceHook %d.%d.%d loaded: %s (or RB + d-pad right) opens ViceMenu", v >> 16, (v >> 8) & 0xFF, v & 0xFF,
            keyLabel(K_OPEN).c_str());
    if (g_iniBad) notifyf("ViceMenu.ini: %d values not understood, left at their defaults", g_iniBad);
    // Insert unloads the plugins: the Lua mods put the game back first (vh.on_unload), as on Reload Lua mods
    if (auto atUnload = hookProc<decltype(::unloadHandlerRegister)>("unloadHandlerRegister"))
        atUnload(g_module, [] {
            if (upInAir()) teleport(mover(), g_tp.from);
            letGo(), g_lua.close("reload");  // a held teleport ends here, or the player stays frozen
        });
    g_lua.loadAll(besideMe(L"scripts"));
    bool restored = false;
    for (;;) {
        if (!restored && me().valid()) {
            applyRestored();
            restored = true;
        }
        if (g_luaReload) {
            g_luaReload = false;
            reloadLua();
        }
        menuFrame(restored);
    }
}

// The script under a ViceHook.dll that lacks some of ViceMenu's imports (DllMain logged which): no menu, Lua mods,
// update check or ini writes, only a toast at start and on each press of the open key. It calls only the exports
// DllMain checked, and showNotification where there is one (notifyText); loadSettings and pickLanguage only parse.
void oldHostMain() {
    loadSettings();  // the open key and the language
    pickLanguage();
    g_bind.hot.clear();  // hotkeys do nothing here (onKey would only queue them)
    uint32_t v = getHookVersion();
    for (;;) {  // two short lines: a toast's box is 0.30 of the window wide, and the log line has the rest
        if (!otherHookPath().empty()) {  // another project's: updating ours doesn't change that file
            notify("ViceMenu is off: another ViceHook is running");
            notify("It doesn't have what ViceMenu needs: see its log");
        } else {
            notifyf("ViceHook %d.%d.%d can't run this ViceMenu: see ViceHook.log", v >> 16, (v >> 8) & 0xFF, v & 0xFF);
            notify("Get ViceHook from github.com/0x000NULL/vicehook/releases");
        }
        while (!take(K_OPEN)) WAIT(0);
    }
}

// One ViceHook.log line: the ViceHook.dll ViceMenu bound to, found by an address in it (another copy may be loaded,
// or sit beside ViceMenu), and the exports it lacks.
void logLacks() {
    std::string lacks;
    for (size_t i = 0; i < g_lackCount; i++) lacks += (i ? ", " : "") + std::string(g_lacks[i]);
    if (const std::string other = otherHookPath(); !other.empty()) {
        logLine(("ViceMenu: another ViceHook is running (" + other + "), and it doesn't have what this ViceMenu needs: " +
                 lacks + ". ViceMenu stays off.").c_str());
        return;
    }
    wchar_t path[MAX_PATH] = L"?";
    HMODULE host;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&scriptRegister), &host))
        GetModuleFileNameW(host, path, MAX_PATH);
    uint32_t v = getHookVersion();
    char version[64];
    snprintf(version, sizeof(version), " (it reports ViceHook %u.%u.%u) lacks ", v >> 16, (v >> 8) & 0xFF, v & 0xFF);
    std::string line = "ViceMenu: " + redact(narrow(path)) + version + lacks;
    line += ": it is older than this ViceMenu, or another project's build, and a mod's installer may have replaced it. "
            "ViceMenu stays off: get ViceHook from github.com/0x000NULL/vicehook/releases";
    logLine(line.c_str());
}

// Binds every ViceHook.dll import now, so onDelayFail notes each one it lacks; false when no ViceHook.dll loads (the
// helper raises). The helper's reference to ViceHook.dll is never released, as ViceHook itself is never unloaded.
// No C++ objects here: __try can't share a function with them (C2712; ViceMenu builds with /EHsc).
// shortcut: when an ASI loader loads ViceMenu before ViceHook (the untested PC path), this loads ViceHook.dll inside
// DllMain, from the exe's folder (the helper's LoadLibraryEx gets no path), not ViceMenu's; give the helper a notify
// hook that loads it from beside ViceMenu.asi if a PC layout puts them apart.
bool bindViceHook() {
    __try {
        return SUCCEEDED(__HrLoadAllImportsForDll("ViceHook.dll"));  // spelled as in the import table: case-sensitive
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

// The delay-load helper asks onDelayFail when an export is missing.
extern "C" const PfnDliHook __pfnDliFailureHook2 = onDelayFail;

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        if (!bindViceHook()) return FALSE;
        // What DllMain and oldHostMain call, which every ViceHook since 0.1.0 exports. A DLL without one of them isn't
        // ViceHook at all: call nothing, and the load fails.
        for (const char* f : {"scriptRegister", "scriptUnregister", "scriptWait", "keyboardHandlerRegister",
                              "keyboardHandlerUnregister", "logLine", "getHookVersion"})
            if (lacks(f)) return FALSE;
        g_bound = true;
        g_module = module;
        if (g_lackCount) logLacks();
        scriptRegister(module, g_lackCount ? oldHostMain : scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH && g_bound) {  // also sent after a failed attach, maybe with nothing bound
        scriptUnregister(module);
        keyboardHandlerUnregister(onKey);
    }
    return TRUE;
}
