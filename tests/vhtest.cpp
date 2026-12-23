// ViceHookTest.asi: ViceHook's in-game self-test, without a menu. Built with the repo (CMakeLists.txt), never in the
// release zip. With ViceHookTest.selftest beside it, once in the world it checks ViceHook's exports in the game and logs
// each check to ViceHook.log as "selftest PASS|FAIL [strict|accepted: WHY]: WHAT (DETAIL)", then
// "selftest: done ...". The run script runs it with -NoMenu. ViceMenu's own checks stay in ViceMenu (menu/menu.cpp).
//
// A word in ViceHookTest.selftest runs one part instead of the default one: "drill" a build ViceHook doesn't know (with
// ViceHook.ini [debug] pretend_build), "lock" a native faulting under the natives' lock, "frame" drawing in the game's
// own frame (ViceHook.ini [overlay] in_frame on or off), "hud" the game's HUD from plugins (B11), "helpers" the helpers
// for menus (B18, B5), "others KEY" another project's plugin on the VISE or ScriptHook VI host, "phone" a phone tile,
// "marker" map markers, "draw" the 0.11.0 drawing calls, "pipe" natives through the control pipe (K1, needs the run
// script), "textlabel" text labels from plugins (W2, needs the run script), "loose" loose files through vicerpf_mods.dll
// (C1, C4, needs the run's loose folder), "stream" loose streamed props (C2, needs the run's loose folder and script),
// "picture" UI pictures of the game by name and key (W3, needs the run script), "debuglink" the debug link over the
// control pipe (W11: lua @MOD, menu, log, a frame picture; needs the run script and the Lua mod "garage"),
// "map" a loose map file moving an object (W10, needs the run's loose folder and script), "picturelua" a UI picture
// from Lua (W3, vh.texture in the garage mod, through the pipe), "lua" Lua
// mods under ViceLua.asi with no ViceMenu (L1, L2; needs the run's files), "luau" VISE's Luau scripts under
// ViceLuau.asi (L3; needs the run's files), "nofilter" the nofilter script under ViceLuau.asi holding its time-cycle
// values (L3 on W6; needs the run's files), "fields" game fields by name (B25; with ViceLua.asi and scripts\vh-fields
// for the Lua checks), "keys" keys in use (B26; with ViceLua.asi and scripts\vh-keys), "textstyle" styled text (B28;
// with ViceLua.asi and scripts\vh-textstyle for the Lua half), "layers" cached layers and blur (B29; the blur with
// ViceHook.ini [overlay] in_frame=1), "shapes" gradients, clips and a canvas (B36; with ViceLua.asi and
// scripts\vh-shapes for the Lua half), "framegen" the overlay with frame generation (B37; under VIctory-NVIDIA), "owners" who has input (B30; with ViceMenu.asi beside it), "entowner"
// entity owners (B32; with ViceLua.asi and scripts\vh-owner), "luadelete" a Lua mod deleting what it spawned (B79; with
// ViceLua.asi and scripts\vh-delete), "near" the entities near a point (B85; with ViceLua.asi and scripts\vh-near for the
// Lua half; once more with ViceHook.ini [debug] pool_bulk_fail=1), "raycast" raycast and worldToScreen (B86; with
// ViceLua.asi and scripts\vh-luatest for the Lua half), "manifest" plugin manifests (B33; with Needs.asi and
// Fine.asi, two stand-in plugins, and their manifests in the mods folder), "mission" a Lua mission
// from start to end (B71; needs the run script, ViceLua.asi and examples/delivery/mod in scripts\delivery),
// "debugdraw" the debugdraw library's screen points against the game's own (B71; needs ViceLua.asi and examples/xray/mod in scripts\xray), "nav" the nav library's trips: a ped and a car that arrive, and a frozen ped and car that give up (B71; needs ViceLua.asi and examples/errand/mod in scripts\errand), "hudkit" the hudkit library's bars, timer and question (B71; needs the run script, ViceLua.asi and examples/getaway/mod in scripts\getaway), "npc" the npc library's orders: go, follow, guard and leave, with a frozen ped and a neutral one as controls (B71; needs ViceLua.asi and examples/lookout/mod in scripts\lookout), "modmeekeys" Modmee's F5 editor opened from a key line and a pad combo (B57; needs Modmee built from source in -Extra and [padkeys] F5=LB+Y), "pause" a plugin's row in the pause menu (B12; needs the run script's pausedrive), "pausepass" a row whose pick goes on to the game (needs the same drive), "textinput" the name page of a Lua mod's text field (needs the run script, ViceMenu.asi and scripts\vh-textinput), "settingstab" a tab of a plugin in the Settings screen, opened and walked through by a thread of the part (B12; needs the run script's pipeask and a picture spec), "pausesave" the pause menu's Save refused as another model and "pausesave2" the same with real saves (B92; only on a copied save, through tests/pausesave.py), "animscene" an anim scene made, driven by its variables and released (W8), "alert" alert pages of a plugin (B12), "alertpress" the slot a pad press gives (B12; needs the run script's alertdrive), "blackboard" the ped's blackboard natives set, read and removed, from C and
// from Lua (with ViceLua.asi and scripts\vh-fields for the Lua half), "crash" vh-crash.asi crashing the game for its crash report,
// "bankout" money out of BuckMe checking (B89; needs a copied save in a test home and vh-bankout.txt),
// "drive" driving styles and a heli mission on a road near the W10 spot (G14), "radio" a radio station of a plugin's
// own (B13), "luakept" what a Lua mod set over good and bad saves of its files (with ViceLua.asi and scripts\vh-kept),
// "radiooff" it stops when the radio is switched off (B13; the run script presses A), "luaradio" a Lua mod's own station
// (L2; with ViceLua.asi and scripts\vh-radio), "stall" a script that doesn't wait for 20 s and the game runs on (B50),
// "tickcall" the tick beside another mod's hook on PLAYER_PED_ID's first bytes, and the ticks and frames a second (B82; also
// with ViceHook.ini [debug] tick_call_drill=1, and with tick_entry=1 for the rates of the old hook), "playerfree" gameState
// in the load, free play, the phone, the pause menu and the map (B83; needs the run script, and the Lua mod "garage" for the
// Lua half), "weaponlist" the weapon list and a text's height, from C++ and Lua (B93; with ViceLua.asi and
// scripts\vh-fields, needs vicerpf and a copied save: it gives a weapon), "limits" many bones and
// labels, and the tile and label switches (B91; without ViceMenu.asi and ViceLua.asi; it writes ViceHook.ini and reloads the plugins),
// "textcard" the game's card for a text message, and a page of ours on the phone (B41; without ViceMenu.asi and ViceLua.asi),
// "hold" no checks (for the console and the pipe).
// With no word: natives, spawning, the overlay, nativeWatch, the test plugins (B3, B6, B9) and the story flow.
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#include <xinput.h>  // the XINPUT_GAMEPAD_* bits only
#include <d3d12.h>
#include <wincodec.h>
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "bcrypt.lib")

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../src/callpatch.h"
#include "../sdk/inc/natives.h"
#include "../menu/weaponlist.h"
#include "bonecount.h"

namespace {

HMODULE g_module;
const wchar_t* const kWordFile = L"ViceHookTest.selftest";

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
Ped me() { return PLAYER::PLAYER_PED_ID(); }
Vector3 vec(float x, float y, float z) { return Vector3{x, y, z, 0}; }
std::wstring besideMe(const wchar_t* file) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_module, path, MAX_PATH);
    std::wstring p = path;
    return p.substr(0, p.find_last_of(L"\\/")) + L"\\" + file;
}
std::string readFileText(const std::wstring& path, bool* ok) {
    std::string text;
    *ok = false;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0 && text.size() < (1u << 20);) text.append(b, n);
        fclose(f);
        *ok = true;
    }
    return text;
}
// ViceHook.log since the plugins were last loaded: from the last "plugins unloaded" line (a reload, as in a live game,
// tools/live.py), else all of it (a fresh boot). A check that looks for a line in the log reads only this, so a line an
// earlier run left can't pass it. Read from the end: a live game's log can pass readFileText's 1 MB.
std::string logSinceLoad(bool whole = false) {  // WHOLE: this game's whole log, for lines ViceHook writes at its start
    char path[MAX_PATH * 3] = "";
    getLogPath(path, sizeof(path));
    std::string text;
    if (FILE* f = fopen(path, "rb")) {
        _fseeki64(f, 0, SEEK_END);
        const long long size = _ftelli64(f), from = size > (8ll << 20) ? size - (8ll << 20) : 0;
        _fseeki64(f, from, SEEK_SET);
        text.resize(static_cast<size_t>(size - from));
        text.resize(fread(text.data(), 1, text.size(), f));
        fclose(f);
    }
    const size_t at = whole ? std::string::npos : text.rfind("plugins unloaded");
    return at == std::string::npos ? text : text.substr(at);
}
std::string narrow(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
// An export the ViceHook.dll beside the game lacks (an older one): its check fails instead of the plugin's load.
// Waits a frame at a time until COND holds or MS pass, in place of a fixed sleep before a check: true when it held.
template <class F>
bool waitUntil(F cond, DWORD ms) {
    for (const ULONGLONG end = GetTickCount64() + ms;; WAIT(0)) {
        if (cond()) return true;
        if (GetTickCount64() >= end) return false;
    }
}

bool lacks(const char* name) {
    HMODULE host = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&scriptRegister), &host);
    return !host || !GetProcAddress(host, name);
}
std::string flowText(const char* line, bool* ok = nullptr) {
    static char out[65536];
    int r = flowRun(line, out, sizeof(out));
    if (ok) *ok = r != 0;
    return out;
}
// The wallet as the game counts it: the cash item (currency_cash) in the player's inventory.
int64_t cashBalance() {
    int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me());
    return INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, 0x7C407083, TRUE);
}
// MS of game frames.
void pump(int ms) {
    for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end;) WAIT(0);
}

// The models the parts spawn, by their 64-bit keys (menu/spawnlist.h has every one).
struct SpawnModel { const char* name; uint64_t key; };
const SpawnModel kModels[] = {{"a_f_m_aa_corporate_formal_mixed_high_00", 0x05FE32FB3876D61Dull},
                              {"banshee", 0x4892BE1F9E76DE37ull},
                              {"brigade", 0x813B4B530E463889ull},  // a police car: it has a siren
                              {"prop_am_gurney_01a", 0x69A90EE1885248A2ull},
                              {"prop_am_barrel_biohazard_01a", 0xA547D832EDF2E103ull}};
const SpawnModel* findModel(const char* name) {
    for (const SpawnModel& m : kModels)
        if (!strcmp(m.name, name)) return &m;
    return nullptr;
}
enum { SPAWN_OBJECT, SPAWN_VEHICLE, SPAWN_PED };
// M, 5 m in front of the player.
Entity spawnModel(int kind, const SpawnModel& m) {
    Ped p = me();
    Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p, vec(0, 5, 0));
    float h = ENTITY::GET_ENTITY_HEADING(p);
    Entity e{};
    BOOL ok = kind == SPAWN_VEHICLE ? spawnVehicle(m.key, at, h, &e)
              : kind == SPAWN_PED   ? spawnPed(m.key, at, h + 3.14159265f, &e)
                                    : spawnObject(m.key, at, &e);
    return ok ? e : Entity{};
}

// ---- the log lines rt.ps1 reads (the same as ViceMenu's)
bool selftestOnly(const char* word) {  // a whole word of the file: "luau" isn't "lua", "lua2" isn't "lua"
    bool ok = false;
    std::istringstream in(readFileText(besideMe(kWordFile), &ok));
    for (std::string w; in >> w;)
        if (w == word) return true;
    return false;
}
int g_stPass, g_stFail, g_stAccepted;
void stInfo(const char* what, const char* detail) {
    char b[1200];
    snprintf(b, sizeof(b), "selftest INFO: %s (%s)", what, detail);
    logLine(b);
}
void checkAccepted(const char* what, bool ok, const char* detail, const char* why) {
    char b[1400];
    snprintf(b, sizeof(b), "selftest %s [%s%s]: %s (%s)", ok ? "PASS" : "FAIL", why ? "accepted: " : "strict", why ? why : "",
             what, detail);
    logLine(b);
    (ok ? g_stPass : g_stFail)++;
    if (ok && why) g_stAccepted++;
}
void check(const char* what, bool ok, const char* detail) { checkAccepted(what, ok, detail, nullptr); }
// The part couldn't get what it needs to test WHAT (no car, say): a "selftest SETUP" line, neither a pass nor a fail
void setupMiss(const char* what, const char* detail) {
    char b[1400];
    snprintf(b, sizeof(b), "selftest SETUP: %s (%s)", what, detail);
    logLine(b);
}
// A picture asked of the run script ("selftest: picture NAME KIND"); waits for shots\NAME.done beside the plugin, or
// shots\NAME.none when the script can't take it. Without the script (no shots\.on) it only logs the line. FRAME runs
// each frame meanwhile.
bool shot(const char* name, const char* kind = "window", const std::function<void()>& frame = nullptr) {
    logLine((std::string("selftest: picture ") + name + " " + kind).c_str());
    if (GetFileAttributesW(besideMe(L"shots\\.on").c_str()) == INVALID_FILE_ATTRIBUTES) return true;
    const std::wstring done = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".done";
    const std::wstring none = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".none";
    for (ULONGLONG end = GetTickCount64() + 15000; GetTickCount64() < end;) {
        if (DeleteFileW(done.c_str())) return true;
        if (GetFileAttributesW(none.c_str()) != INVALID_FILE_ATTRIBUTES) {
            bool ok = false;
            std::string why = readFileText(none, &ok);
            DeleteFileW(none.c_str());
            logLine((std::string("selftest: picture ") + name + ": not taken: " + why).c_str());
            return false;
        }
        if (frame) frame();
        else WAIT(100);
    }
    logLine((std::string("selftest: picture ") + name + ": none came within 15 s").c_str());
    return false;
}
// One key press through the run script ("selftest: press NAME KEYS": it sends "key KEYS" through the control pipe and
// writes shots\NAME.done), then a few frames for whoever reads the key. False without the script or with no answer.
int g_pressN;
bool press(const char* keys) {
    char name[32];
    snprintf(name, sizeof(name), "press-%d", ++g_pressN);
    logLine((std::string("selftest: press ") + name + " " + keys).c_str());
    if (GetFileAttributesW(besideMe(L"shots\\.on").c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    const std::wstring done = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".done";
    for (ULONGLONG end = GetTickCount64() + 10000; GetTickCount64() < end; WAIT(0))
        if (DeleteFileW(done.c_str())) {
            for (int i = 0; i < 5; i++) WAIT(0);
            return true;
        }
    logLine((std::string("selftest: press ") + name + ": no answer within 10 s").c_str());
    return false;
}
// A part that reloads the plugins itself calls this just before: the counts so far go to the new copy of this
// plugin, so its done line counts the whole part (any other reload, as for the next part, starts from 0)
bool g_stCarry;
void carryOverReload() { g_stCarry = true; }
void selftestDone(const char* part = "") {
    char layer[512] = "", build[128] = "", hook[128] = "", b[1024];
    getLayerName(layer, sizeof(layer));
    getGameBuildName(build, sizeof(build));
    getHookBuild(hook, sizeof(hook));
    snprintf(b, sizeof(b), "selftest: done%s%s: %d PASS (%d accepted), %d FAIL; ViceHook %s; game build %u (%s); layer %s",
             *part ? " " : "", part, g_stPass, g_stAccepted, g_stFail, hook, getGameVersion(), build[0] ? build : "unknown", layer);
    logLine(b);
}

// Frames a second over MS, as this script's fiber sees them (one WAIT(0) a frame).
double framesPerSecond(DWORD ms) {
    ULONGLONG start = GetTickCount64();
    int n = 0;
    for (; GetTickCount64() < start + ms; WAIT(0)) n++;
    return n * 1000.0 / ms;
}

// The phone script's own EVENTS_UI_PEEK_MESSAGE calls, for selftestPhone: what has focus and what was selected.
// A watcher runs on the game's thread: it only copies two cells out (the script's buffer may be gone) and returns.
std::atomic<uint32_t> g_stPhoneFocus{0}, g_stPhoneSelect{0}, g_stPhoneSelectOn{0};
bool copyCells(uint64_t at, uint64_t* out) {
    __try {
        out[0] = reinterpret_cast<const uint64_t*>(at)[0], out[1] = reinterpret_cast<const uint64_t*>(at)[1];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void phonePeek(uint64_t, const uint64_t* args, int argc, const uint64_t* ret) {
    uint64_t cell[2];
    if (argc < 2 || !ret || !(ret[0] & 0xFF) || static_cast<uint32_t>(args[0]) != 0xC44A10D7 /* CELLPHONE */ ||
        !copyCells(args[1], cell))
        return;
    uint32_t event = static_cast<uint32_t>(cell[0]), param = static_cast<uint32_t>(cell[1]);
    if (event == 0x984750E7) g_stPhoneFocus = param;                                            // ITEM_FOCUSED
    if (event == 0xB841988C) g_stPhoneSelectOn = g_stPhoneFocus.load(), g_stPhoneSelect = param;  // ITEM_SELECTED
}

// phoneAppAdd in the game, with no tester at the keys: the phone is opened, the tile reached and selected by setting
// the game's own controls (INPUT_* names from its UI files), and the phone script's events say what happened. The
// id is no app's and the icon is the game's placeholder (APP_ICON_DEFAULT). Selecting the tile opens nothing without
// a UI mod (examples/phone-app); what is checked is that the game reports the select on our id and carries on.
// Set by selftest(): the ped was there at the first tick. It is after a reload in a live game, and it can be at a
// game start
bool g_live;

void selftestPhone() {
    const int fpsMs = g_live ? 5000 : 20000;  // the frame rate over 5 s when the ped was there at the first tick, else 20 s
    const uint32_t id = 0x56485401;  // "VHT" 1
    const uint32_t launch = 0xE15DE0A1;  // the home screen's select parameter, LaunchFocusedApp
    const Hash phone = joaat("INPUT_PHONE");
    char d[400];
    if (lacks("phoneAppAdd") || lacks("phoneAppShown") || lacks("nativeWatch"))
        return check("phone: this ViceHook has phoneAppAdd", false, "an older ViceHook.dll");
    double before = framesPerSecond(fpsMs);
    bool added = phoneAppAdd(id, 0x7F76BAFA77B67264ull), watching = nativeWatch(0x0D8086C86FDC8EFCull, &phonePeek);
    check("phone: phoneAppAdd takes a tile", added && watching && phoneAppShown(id) == 0, added ? "added, shown 0 times" : "FALSE");
    if (!added || !watching) {
        if (added) phoneAppRemove(id);
        return;
    }
    setPerfLog(TRUE);  // the watcher's own cost goes to the log every 10 s while a tile is there (off again at the end)
    double closed = framesPerSecond(fpsMs);
    int pad = 0;
    auto press = [&](const char* control) {
        BOOL took = FALSE;
        for (int f = 0; f < 3; f++, WAIT(0)) took |= PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat(control), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 500;) WAIT(0);
        return took;
    };
    int tries = 0;
    BOOL took = FALSE;
    for (; phoneAppShown(id) < 1 && tries < 6; tries++) {  // pads 0, 1, 2, twice
        pad = tries % 3;
        took = press("INPUT_PHONE");
        for (ULONGLONG t = GetTickCount64(); phoneAppShown(id) < 1 && GetTickCount64() < t + 5000;) WAIT(100);
    }
    int shown = phoneAppShown(id);
    snprintf(d, sizeof(d), "shown %d times; INPUT_PHONE %08X set on pad %d (try %d), the native said %d", shown, phone, pad, tries, took);
    check("phone: the tile is in the list once the phone is open", shown >= 1, d);
    double open = shown >= 1 ? framesPerSecond(fpsMs) : 0;
    snprintf(d, sizeof(d), "selftest: phone: frames a second over %d s: %.1f without a tile, %.1f with one (phone closed), %.1f with the phone open",
             fpsMs / 1000, before, closed, open);
    logLine(d);
    if (shown >= 1) {
        // Ours is the last tile, four to a row: down to the last row, then right; then right again in case the rows differ.
        std::string path;
        static const char* const kMoves[] = {"INPUT_GAME_MENU_DOWN", "INPUT_GAME_MENU_DOWN", "INPUT_GAME_MENU_DOWN",
                                             "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_RIGHT",
                                             "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_RIGHT"};
        for (size_t m = 0; g_stPhoneFocus != id && m < std::size(kMoves); m++) {
            press(kMoves[m]);
            char b[40];
            snprintf(b, sizeof(b), " %s>%08X", kMoves[m] + 16, g_stPhoneFocus.load());
            path += b;
        }
        snprintf(d, sizeof(d), "focus %08X after:%s", g_stPhoneFocus.load(), path.c_str());
        check("phone: the tile takes focus, and ITEM_FOCUSED carries its id", g_stPhoneFocus == id, d);
        if (g_stPhoneFocus == id) {
            g_stPhoneSelect = 0;
            press("INPUT_GAME_MENU_ACCEPT");
            snprintf(d, sizeof(d), "ITEM_SELECTED %08X while %08X had focus", g_stPhoneSelect.load(), g_stPhoneSelectOn.load());
            check("phone: selecting the tile is reported on its id", g_stPhoneSelect == launch && g_stPhoneSelectOn == id, d);
            press("INPUT_GAME_MENU_LEFT");
            snprintf(d, sizeof(d), "focus %08X after a move left", g_stPhoneFocus.load());
            check("phone: the home screen still works after the select", g_stPhoneFocus != id && g_stPhoneFocus != 0, d);
        }
    }
    check("phone: phoneAppRemove takes it off", phoneAppRemove(id) && phoneAppShown(id) == -1, "");
    setPerfLog(FALSE);
    if (shown >= 1) press("INPUT_GAME_MENU_CANCEL");  // put the phone away (unopened, it would go to the game)
}

// mapMarkerAdd in the game: three markers 60 m from the player and one on a spawned ped, read back with
// GET_BLIP_COORDS (which gives 0, 0, 0 for a marker the game does not have). They stay 20 s, for a tester's eyes.
void selftestMarker() {
    char d[300];
    if (lacks("mapMarkerAdd")) return check("marker: this ViceHook has mapMarkerAdd", false, "an older ViceHook.dll");
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    auto at = [&](float dx, float dy) { Vector3 v = p; v.x += dx, v.y += dy; return v; };
    auto dist = [](Vector3 a, Vector3 b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); };
    int north = mapMarkerAdd(at(60, 0), 0);
    Vector3 got = HUD::GET_BLIP_COORDS(north);
    snprintf(d, sizeof(d), "id %d, %.1f m from where it was put", north, dist(got, at(60, 0)));
    check("marker: mapMarkerAdd gives an id, and the game has the marker there", north && dist(got, at(60, 0)) < 2, d);
    BOOL moved = mapMarkerMove(north, at(0, 60));
    got = HUD::GET_BLIP_COORDS(north);
    snprintf(d, sizeof(d), "moved %d, %.1f m from the new place", moved, dist(got, at(0, 60)));
    check("marker: mapMarkerMove moves it", moved && dist(got, at(0, 60)) < 2, d);
    const SpawnModel* sm = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    Entity ped = sm ? spawnModel(SPAWN_PED, *sm) : Entity{};
    int onPed = ped.valid() ? mapMarkerAddForEntity(ped, VH_MARKER_FRIENDLY) : 0;
    const ULONGLONG t0 = GetTickCount64();  // up to 3 s for the game to put it on the ped, checked each frame
    waitUntil([&] { return onPed && dist(HUD::GET_BLIP_COORDS(onPed), ENTITY::GET_ENTITY_COORDS(ped, FALSE)) < 5; }, 3000);
    got = HUD::GET_BLIP_COORDS(onPed);
    const Vector3 pedAt = ped.valid() ? ENTITY::GET_ENTITY_COORDS(ped, FALSE) : Vector3{};
    snprintf(d, sizeof(d), "ped %d, id %d, %.1f m from the ped after %llu ms", ped.valid(), onPed, dist(got, pedAt),
             GetTickCount64() - t0);
    check("marker: mapMarkerAddForEntity gives one that is where the ped is", onPed && dist(got, pedAt) < 5, d);
    if (ped.valid()) {  // ViceHook moves it each frame: move the ped 30 m and look again
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ped, vec(pedAt.x + 30, pedAt.y, pedAt.z), FALSE, FALSE, FALSE, 0.f);
        const ULONGLONG t1 = GetTickCount64();
        waitUntil([&] {
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(ped, FALSE);
            return dist(now, pedAt) > 20 && dist(HUD::GET_BLIP_COORDS(onPed), now) < 5;
        }, 3000);
        const Vector3 movedTo = ENTITY::GET_ENTITY_COORDS(ped, FALSE);
        got = HUD::GET_BLIP_COORDS(onPed);
        snprintf(d, sizeof(d), "ped moved %.1f m, the marker is %.1f m from it after %llu ms", dist(movedTo, pedAt),
                 dist(got, movedTo), GetTickCount64() - t1);
        check("marker: the ped's marker follows it", onPed && dist(movedTo, pedAt) > 20 && dist(got, movedTo) < 5, d);
    }
    int east = mapMarkerAdd(at(60, 0), VH_MARKER_OBJECTIVE), west = mapMarkerAdd(at(-60, 0), VH_MARKER_SAFEHOUSE);
    int south = mapMarkerAdd(at(0, -60), VH_MARKER_FRIENDLY);
    BOOL named = !lacks("mapMarkerName") && mapMarkerName(south, joaat("CT_CONTACTS"));
    snprintf(d, sizeof(d), "id %d, said %d; a name for an id not given said %d", south, named,
             !lacks("mapMarkerName") && mapMarkerName(123456789, joaat("CT_CONTACTS")));
    check("marker: mapMarkerName takes a name (60 m south: a blue dot the map names Contacts)",
          south && named && !mapMarkerName(123456789, joaat("CT_CONTACTS")), d);
    snprintf(d, sizeof(d), "selftest: marker: on the map for 20 s: 60 m north a pin (id %d), on the ped a blue dot (id %d), "
             "60 m east a pink dot (id %d), 60 m west a house (id %d)", north, onPed, east, west);
    logLine(d);
    // B15: a sprite, a colour and a size on the first marker, read back from the game's blip pool; the filter row
    // (category) of each style
    {
        VhMarkerInfo before{}, after{};
        const BOOL infoBefore = mapMarkerInfo(north, &before);
        const BOOL sprite = mapMarkerSprite(north, 0x8A7166BC), colour = mapMarkerColour(north, VH_MARKER_COLOUR_PURPLE), scale = mapMarkerScale(north, 1.5f);
        WAIT(200);
        const BOOL infoAfter = mapMarkerInfo(north, &after);
        snprintf(d, sizeof(d), "info %d/%d; style 0x%08X; sprite 0x%08X -> 0x%08X (set %d); colour set %d; size %.2f -> %.2f (set %d); row 0x%08X",
                 infoBefore, infoAfter, after.style, before.sprite, after.sprite, sprite, colour, before.scale, after.scale, scale, after.category);
        check("B15: mapMarkerSprite changes the marker's sprite, read back from the game", infoAfter && sprite && after.sprite == 0x8A7166BCu, d);
        stInfo("B15: colour and size", d);
        char rows[200] = "";
        int read = 0, withRow = 0;
        std::map<uint32_t, uint32_t> rowOf;  // style -> the filter row it shows under
        for (int id : {north, onPed, east, west, south}) {
            VhMarkerInfo i{};
            if (!id || !mapMarkerInfo(id, &i)) continue;
            read++, withRow += i.category != 0, rowOf[i.style] = i.category;
            snprintf(rows + strlen(rows), sizeof(rows) - strlen(rows), "0x%08X:0x%08X ", i.style, i.category);
        }
        std::set<uint32_t> distinct;
        for (auto& [style, row] : rowOf) distinct.insert(row);
        snprintf(rows + strlen(rows), sizeof(rows) - strlen(rows), "(style:row; %d read, %d with a row)", read, withRow);
        check("B15: each style puts its marker under a filter row of its own on the pause map (read back from the game)",
              read == 5 && withRow == 5 && rowOf.size() == 4 && distinct.size() == 4, rows);
    }
    // B15: a colour, seen on the minimap: a pin 5 m ahead of the camera (the minimap turns with it and shows more ahead
    // than behind, so a pin 8 m north could fall off its edge) before and after VH_MARKER_COLOUR_ORANGE (shots
    // marker-colour-*: the frames the game presents, the minimap's corner compared by tools/shotcheck.py)
    {
        const float yaw = CAM::GET_GAMEPLAY_CAM_ROT(2).z;  // radians
        const int pin = mapMarkerAdd(at(-sinf(yaw) * 5.f, cosf(yaw) * 5.f), VH_MARKER_WAYPOINT);
        // The game's idle camera hides the HUD, minimap and all, once the player has stood still a while: a pad press
        // through the run script (selftest: pipeask) ends it
        if (CAM::IS_CINEMATIC_IDLE_CAM_RENDERING()) {
            logLine("selftest: pipeask idle-cam pad LB 100");
            const std::wstring done = besideMe(L"shots\\idle-cam.done");
            for (ULONGLONG end = GetTickCount64() + 10000; GetTickCount64() < end && !DeleteFileW(done.c_str());) WAIT(100);
            WAIT(1500);
        }
        WAIT(500);
        const bool before = shot("marker-colour-before", "frame");
        const BOOL coloured = mapMarkerColour(pin, VH_MARKER_COLOUR_ORANGE);
        WAIT(500);
        const bool after = shot("marker-colour-orange", "frame");
        // Its size, the same way: a picture with nothing changed (the control), one at three times the size, one back at its own
        {
            VhMarkerInfo own{}, big{}, again{};
            WAIT(2500);  // a new marker pulses at first
            const bool same = shot("marker-size-before", "frame");
            const BOOL read = mapMarkerInfo(pin, &own), sized = mapMarkerScale(pin, 3);
            WAIT(500);
            const bool shown = shot("marker-size-big", "frame");
            const BOOL readBig = mapMarkerInfo(pin, &big), undone = mapMarkerScale(pin, 1);
            WAIT(500);
            const bool shrunk = shot("marker-size-back", "frame");
            const BOOL readBack = mapMarkerInfo(pin, &again);
            snprintf(d, sizeof(d), "pin %d; set %d %d, an id not given %d; size %.2f -> %.2f -> %.2f; pictures %d %d %d", pin, sized, undone,
                     mapMarkerScale(123456789, 2), own.scale, big.scale, again.scale, same, shown, shrunk);
            check("B15: mapMarkerScale makes a marker three times as big (still so 500 ms later) and gives its own size back",
                  pin && read && readBig && readBack && sized && undone && !mapMarkerScale(123456789, 2) && own.scale > 0 &&
                      fabsf(big.scale - own.scale * 3) < 0.01f && fabsf(again.scale - own.scale) < 0.01f && same && shown && shrunk, d);
        }
        const BOOL back = mapMarkerColour(pin, 0), unknown = mapMarkerColour(123456789, VH_MARKER_COLOUR_RED);
        snprintf(d, sizeof(d), "pin %d; orange %d, back to its own %d, an id not given %d; pictures %d %d", pin, coloured, back, unknown,
                 before, after);
        check("B15: mapMarkerColour colours a marker (the minimap's pin turns orange) and takes it off again",
              pin && coloured && back && !unknown && before && after, d);
        mapMarkerRemove(pin);
    }
    showNotification("Self-test: five markers are on the map for 20 s");
    WAIT(20000);
    int removed = 0, left = 0, made = 0;
    for (int id : {north, onPed, east, west, south}) {
        if (!id) continue;
        made++;
        removed += mapMarkerRemove(id) ? 1 : 0;
        const Vector3 c = HUD::GET_BLIP_COORDS(id);
        left += c.x != 0 || c.y != 0 || c.z != 0;
    }
    snprintf(d, sizeof(d), "%d made, %d removed, %d still in the game; a second remove said %d", made, removed, left,
             mapMarkerRemove(north));
    check("marker: mapMarkerRemove takes each off, and refuses an id it no longer has", made == 5 && removed == made && !left &&
          !mapMarkerRemove(north), d);
}

// The drawing calls of 0.11.0, each drawn for 2 s for a tester's eyes. PASS when a
// call returned without a fault: what they draw is checked offline (tests/overlaytest.cpp, on both paint paths).
bool drawsCleanly(void (*fn)()) {
    __try {
        fn();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The 0.11.0 drawing calls, bound by name in selftestDraw: an older ViceHook.dll fails the check instead of the load.
namespace st {
decltype(&::drawTextFont) drawTextFont;
decltype(&::drawPoly) drawPoly;
decltype(&::drawLine) drawLine;
decltype(&::beginMask) beginMask;
decltype(&::endMask) endMask;
decltype(&::drawImageAdd) drawImageAdd;
decltype(&::preloadTextures) preloadTextures;
decltype(&::releaseTexture) releaseTexture;
}  // namespace st

template <class F>
void bindDrawCall(HMODULE host, F*& fn, const char* name, std::string& missing) {
    fn = host ? reinterpret_cast<F*>(GetProcAddress(host, name)) : nullptr;
    if (!fn) missing += (missing.empty() ? "" : ", ") + std::string(name);
}

int g_stDrawTexture = -1;
void selftestDraw() {
    HMODULE host = nullptr;  // the ViceHook.dll this plugin is bound to
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&scriptRegister), &host);
    std::string missing;
    bindDrawCall(host, st::drawTextFont, "drawTextFont", missing);
    bindDrawCall(host, st::drawPoly, "drawPoly", missing);
    bindDrawCall(host, st::drawLine, "drawLine", missing);
    bindDrawCall(host, st::beginMask, "beginMask", missing);
    bindDrawCall(host, st::endMask, "endMask", missing);
    bindDrawCall(host, st::drawImageAdd, "drawImageAdd", missing);
    bindDrawCall(host, st::preloadTextures, "preloadTextures", missing);
    bindDrawCall(host, st::releaseTexture, "releaseTexture", missing);
    if (!missing.empty()) return check("draw: this ViceHook has the 0.11.0 drawing calls", false, missing.c_str());
    // drawImageAdd's picture: an 8 x 8 white BMP beside the plugin.
    const std::wstring white = besideMe(L"ViceHookTest.bmp");
    if (FILE* f = _wfopen(white.c_str(), L"wb")) {
        const BITMAPFILEHEADER fh{0x4D42, 54 + 8 * 8 * 3, 0, 0, 54};
        const BITMAPINFOHEADER ih{sizeof(BITMAPINFOHEADER), 8, 8, 1, 24, BI_RGB, 8 * 8 * 3, 0, 0, 0, 0};
        const std::vector<BYTE> px(8 * 8 * 3, 0xFF);
        fwrite(&fh, sizeof fh, 1, f);
        fwrite(&ih, sizeof ih, 1, f);
        fwrite(px.data(), 1, px.size(), f);
        fclose(f);
    }
    g_stDrawTexture = createTexture(narrow(white).c_str());
    struct Step {
        const char* what;
        void (*fn)();
    };
    static const Step kSteps[] = {
        {"drawTextFont, fonts 0 to 5", [] {
             for (int f = 0; f < 6; f++)
                 st::drawTextFont("ViceHook drawTextFont 0123", 0.30f, 0.20f + f * 0.06f, 0.04f, 0xFFFFFFFF, 0, f);
         }},
        {"drawPoly, a blue star", [] {
             static const float star[] = {0.5f, 0.25f, 0.62f, 0.68f, 0.31f, 0.40f, 0.69f, 0.40f, 0.38f, 0.68f};
             st::drawPoly(star, 5, 0x3E9AFFFF);
         }},
        {"drawLine, an orange X and a white hairline", [] {
             st::drawLine(0.35f, 0.3f, 0.65f, 0.7f, 0.01f, 0xFF8000FF);
             st::drawLine(0.65f, 0.3f, 0.35f, 0.7f, 0.01f, 0xFF8000FF);
             st::drawLine(0.3f, 0.5f, 0.7f, 0.5f, 0, 0xFFFFFFFF);
         }},
        {"beginMask and endMask, a white panel fading in from the left", [] {
             static const uint8_t ramp[2] = {0, 255};
             st::beginMask(ramp, 2, 1);
             drawRect(0.25f, 0.3f, 0.5f, 0.4f, 0xFFFFFFFF);
             st::endMask();
         }},
        {"drawImageAdd, a red glow on a dark panel", [] {
             drawRect(0.3f, 0.3f, 0.4f, 0.4f, 0x101418FF);
             st::drawImageAdd(g_stDrawTexture, 0.35f, 0.35f, 0.3f, 0.3f, 0xFF2000C0);
         }},
        {"preloadTextures and releaseTexture, the white picture", [] {
             st::preloadTextures(&g_stDrawTexture, 1);
             st::releaseTexture(g_stDrawTexture);
             st::preloadTextures(&g_stDrawTexture, 1);
             drawImage(g_stDrawTexture, 0.45f, 0.4f, 0.1f, 0, 1.f);
         }},
    };
    for (size_t i = 0; i < std::size(kSteps); i++) {
        bool ok = true, pictured = false;
        const ULONGLONG start = GetTickCount64();
        for (ULONGLONG now = start; now < start + 2000; now = GetTickCount64()) {
            drawText(kSteps[i].what, 0.30f, 0.12f, 0.025f, 0xFFFFFFFF, 0);
            ok = drawsCleanly(kSteps[i].fn) && ok;
            if (!pictured && now >= start + 1000) {
                logLine(("selftest: picture draw-" + std::to_string(i + 1)).c_str());
                pictured = true;
            }
            WAIT(0);
        }
        check((std::string("draw: ") + kSteps[i].what).c_str(), ok,
              g_stDrawTexture >= 0 ? "drawn for 2 s" : "drawn for 2 s, no picture for drawImageAdd");
    }
    DeleteFileW(white.c_str());  // the texture keeps its decoded copy until it is released
}


// The unknown-build drill (docs/NEW-BUILD.md): run with ViceHook.ini [debug] pretend_build set to a build ViceHook
// doesn't know. Every feature tied to 1.0.2.1's layout must be off and say why; natives still work. It
// also logs what a few network natives answer in story mode, for the online stand-down.
void selftestDrill() {
    char d[400], name[64] = "x";
    const int named = getGameBuildName(name, sizeof(name));
    snprintf(d, sizeof(d), "build %u, name \"%s\", story layout %s", getGameVersion(), name, gameStoryKnown() ? "known" : "unknown");
    check("drill: the game is taken for a build ViceHook doesn't know", named == 0 && !gameStoryKnown(), d);
    std::string off;
    for (const char* f : {"spawnObject", "spawnVehicle", "spawnPed", "giveWeapon", "phoneAppAdd", "getFlowState",
                          "setFlowRunning", "getFlowActiveNodes", "addStoryCash", "flowRun"})
        if (getHookFeature(f) != 0) off += std::string(f) + " ";
    check("drill: getHookFeature says 0 for every feature tied to the build", off.empty(), off.empty() ? "all 0" : off.c_str());
    Ped p{};
    VhFlow fl{};
    const bool spawned = spawnPed(0x1, ENTITY::GET_ENTITY_COORDS(me(), TRUE), 0, &p), flowed = getFlowState(&fl);
    const std::string log = logSinceLoad();
    const bool said = log.find("spawnPed: off: game build") != std::string::npos;
    snprintf(d, sizeof(d), "spawnPed %s, getFlowState %s, the log %s", spawned ? "RAN" : "refused", flowed ? "READ" : "refused",
             said ? "says why" : "does NOT say why");
    check("drill: spawning and the flow refuse, and ViceHook.log says why", !spawned && !flowed && said, d);
    const Ped self = me();
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(self, TRUE);
    snprintf(d, sizeof(d), "player at %.1f %.1f %.1f", at.x, at.y, at.z);
    check("drill: natives still work (PLAYER_PED_ID, GET_ENTITY_COORDS)", ENTITY::DOES_ENTITY_EXIST(self) && (at.x || at.y), d);
    struct { uint64_t id; const char* name; } net[] = {{0xBD224F14ACBC17C1ull, "IS_PLAYER_ONLINE"},
                                                       {0x7B86339EA7F31BBCull, "NETWORK_CAN_BAIL"},
                                                       {0x9616ACA1D6EF9966ull, "NETWORK_GET_THIS_SCRIPT_IS_NETWORK_SCRIPT"},
                                                       {0x19F9E54A7C32665Eull, "NETWORK_IS_HOST_OF_THIS_SCRIPT"}};
    for (auto& n : net) {
        nativeInit(n.id);
        snprintf(d, sizeof(d), "selftest: drill: in story mode %s answers %llu", n.name,
                 static_cast<unsigned long long>(nativeCall()[0] & 0xFFFFFFFF));
        logLine(d);
    }
}

// A native that faults holding the natives' lock: GET_INTERIOR_LOCATION_AND_NAMEHASH takes the lock, then its lookup
// first writes 16 bytes to the position it was given. Given an address nothing is mapped at, that write faults under the
// lock. ViceHook gives the lock back, so the game keeps running and the next natives answer.
void selftestLock() {
    char d[300];
    alignas(16) uint64_t out[4] = {};  // out[2]: the name hash, a real address
    nativeInit(0xC3D4FD797BAE1782ull);  // INTERIOR::GET_INTERIOR_LOCATION_AND_NAMEHASH
    nativePush64(0);
    nativePush64(0x10);  // nothing is mapped there: the lookup's first write faults
    nativePush64(reinterpret_cast<uint64_t>(&out[2]));
    nativeCall();
    const int frame0 = MISC::GET_FRAME_COUNT();
    scriptWait(2000);
    const int frames = MISC::GET_FRAME_COUNT() - frame0;
    const std::string log = logSinceLoad();
    const bool faulted = log.find("native 0xC3D4FD797BAE1782: faulted") != std::string::npos;
    const bool given = log.find("native 0xC3D4FD797BAE1782: faulted holding the natives' lock: given back") != std::string::npos;
    snprintf(d, sizeof(d), "the native %s; the lock %s; %d frames in the 2 s after", faulted ? "faulted" : "did NOT fault",
             given ? "was given back" : "was NOT given back (or never taken)", frames);
    check("lock: a native that faults holding the natives' lock gives it back, and the game keeps running",
          faulted && given && frames > 10, d);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), TRUE);
    snprintf(d, sizeof(d), "player at %.1f %.1f %.1f", at.x, at.y, at.z);
    check("lock: natives answer after it", ENTITY::DOES_ENTITY_EXIST(me()) && (at.x || at.y), d);
}


// ---- part "helpers": B18, ViceHook's helpers for menus (money, give an item, time-cycle, outfits, a ped in an outfit)
void selftestHelpers() {
    char d[600];
    // Money: each read, the wallet against the game's own count of the cash item
    const int64_t wallet = moneyGet(VH_MONEY_WALLET), stash = moneyGet(VH_MONEY_STASH), checking = moneyGet(VH_MONEY_CHECKING),
                  savings = moneyGet(VH_MONEY_SAVINGS);
    snprintf(d, sizeof(d), "wallet $%lld (the cash item $%lld), stash $%lld, checking $%lld, savings $%lld", static_cast<long long>(wallet),
             static_cast<long long>(cashBalance()), static_cast<long long>(stash), static_cast<long long>(checking), static_cast<long long>(savings));
    check("B18: moneyGet reads the wallet, the stash and both bank accounts", wallet >= 0 && wallet == cashBalance() && stash >= 0 &&
              checking >= 0 && savings >= 0, d);
    // The console's `money` line, through the pipe (selftest: pipeask), must say what moneyGet says: checking as
    // "not open" when the save has no account stack, else its dollars
    {
        const int64_t w2 = moneyGet(VH_MONEY_WALLET), s2 = moneyGet(VH_MONEY_STASH), c2 = moneyGet(VH_MONEY_CHECKING), v2 = moneyGet(VH_MONEY_SAVINGS);
        logLine("selftest: pipeask money-1 money");
        const std::wstring dir = besideMe(L"shots\\");
        bool answered = false;
        for (ULONGLONG end = GetTickCount64() + 30000; GetTickCount64() < end && !answered;)
            WAIT(100), answered = DeleteFileW((dir + L"money-1.done").c_str()) != 0;
        bool readOk = false;
        const std::string reply = answered ? readFileText(dir + L"money-1.txt", &readOk) : "";
        char want[200];
        snprintf(want, sizeof(want), "wallet $%lld, stash $%lld, checking ", static_cast<long long>(w2), static_cast<long long>(s2));
        char tail[64];
        snprintf(tail, sizeof(tail), ", savings $%lld", static_cast<long long>(v2));
        const bool has = reply.find(want) != std::string::npos && reply.find(tail) != std::string::npos;
        const bool checkingOk = reply.find(std::string("checking $") + std::to_string(c2)) != std::string::npos || (c2 == 0 && reply.find("checking not open") != std::string::npos);
        snprintf(d, sizeof(d), "the console's money line: %s; moneyGet: wallet %lld, stash %lld, checking %lld, savings %lld", reply.substr(0, 300).c_str(),
                 static_cast<long long>(w2), static_cast<long long>(s2), static_cast<long long>(c2), static_cast<long long>(v2));
        check("B18: the console's money line says what moneyGet does, checking as not open before the account is", answered && has && checkingOk, d);
    }
    // Give an item (B24): one weapon the player hasn't got from each of the first groups that have one, up to three,
    // the Baseball Bat (which the game turned down in the 2026-12-18 runs), then the first one again. giveItem is TRUE exactly when the ped got a weapon it hadn't
    // had, every time, and both answers come up. Then currency_cash, to see what a give of cash does.
    uint32_t keys[5] = {};
    int n = 0;
    for (size_t g = 0; g < std::size(kWeapons) && n < 3; g++)
        for (int i = 0; i < kWeapons[g].count; i++)
            if (kWeapons[g].weapons[i].key != 0x29E48687 && !WEAPON::HAS_PED_GOT_WEAPON(me(), kWeapons[g].weapons[i].key, 0, FALSE)) {
                keys[n++] = kWeapons[g].weapons[i].key;
                break;
            }
    keys[n++] = 0x29E48687;
    keys[n++] = keys[0];
    int yes = 0, no = 0, wrong = 0;
    std::string gives;
    for (int i = 0; i < n; i++) {
        const BOOL had = WEAPON::HAS_PED_GOT_WEAPON(me(), keys[i], 0, FALSE);
        const BOOL gave = giveItem(me(), keys[i], 1);
        const BOOL has = WEAPON::HAS_PED_GOT_WEAPON(me(), keys[i], 0, FALSE);
        (gave ? yes : no)++;
        wrong += (gave != FALSE) != (has && !had);
        char b[64];
        snprintf(b, sizeof(b), "%s0x%08X: had %d, giveItem %d, has %d", i ? "; " : "", keys[i], had, gave, has);
        gives += b;
    }
    snprintf(d, sizeof(d), "%s (%d TRUE, %d FALSE, %d not what happened)", gives.c_str(), yes, no, wrong);
    check("B24: giveItem is TRUE when the game gave the item and FALSE when it didn't", n == 5 && yes && no && !wrong, d);
    // B47: a give that can't arrive is FALSE. 0x21BEDAE7 is a catalog-only copy of the pistol (W26 run, 2026-12-20: the give
    // logged "gave" and the ped's count stayed 0); 0x13572468 is no item at all. A real weapon the ped now has is TRUE.
    {
        const int countBefore = itemCount(me(), 0x21BEDAE7);
        const BOOL w1 = giveWeapon(me(), 0x21BEDAE7), i1 = giveItem(me(), 0x21BEDAE7, 1), w2 = giveWeapon(me(), 0x13572468);
        const int countAfter = itemCount(me(), 0x21BEDAE7);
        const BOOL real = giveWeapon(me(), 0x63701876);
        const BOOL realHas = WEAPON::HAS_PED_GOT_WEAPON(me(), 0x63701876, 0, FALSE);
        snprintf(d, sizeof(d), "catalog-only pistol 0x21BEDAE7: giveWeapon %d, giveItem %d, count %d -> %d; unknown key: giveWeapon %d; the Duke 1922: giveWeapon %d, has %d",
                 w1, i1, countBefore, countAfter, w2, real, realHas);
        check("B47: giveWeapon and giveItem are FALSE for a key that can't arrive, and giveWeapon is TRUE for a weapon the ped has after it",
              !w1 && !i1 && !w2 && countAfter <= countBefore && real && realHas, d);
    }
    const int64_t before = moneyGet(VH_MONEY_WALLET);
    const BOOL cash = giveItem(me(), 0x7C407083, 100);
    WAIT(500);
    snprintf(d, sizeof(d), "giveItem(currency_cash, 100) %d: wallet $%lld -> $%lld", cash, static_cast<long long>(before),
             static_cast<long long>(moneyGet(VH_MONEY_WALLET)));
    stInfo("B18: a give of cash", d);
    const int64_t was = moneyGet(VH_MONEY_WALLET);
    const BOOL paid = moneyAdd(VH_MONEY_WALLET, 250);
    int64_t now = was;
    for (int i = 0; i < 40 && now == was; i++) WAIT(50), now = moneyGet(VH_MONEY_WALLET);
    snprintf(d, sizeof(d), "moneyAdd %d: wallet $%lld -> $%lld", paid, static_cast<long long>(was), static_cast<long long>(now));
    check("B18: moneyAdd pays $250 into the wallet", paid && now == was + 250, d);
    const BOOL took = moneyAdd(VH_MONEY_WALLET, -250);
    int64_t after = now;
    for (int i = 0; i < 40 && after == now; i++) WAIT(50), after = moneyGet(VH_MONEY_WALLET);
    snprintf(d, sizeof(d), "moneyAdd -250 %d: wallet $%lld -> $%lld", took, static_cast<long long>(now), static_cast<long long>(after));
    check("B18: moneyAdd takes $250 out of the wallet", took && after == now - 250, d);
    // A deposit into the stash, read back with moneyGet (the stash's cash, as the game totals it)
    const int64_t s0 = moneyGet(VH_MONEY_STASH);
    const BOOL in = moneyAdd(VH_MONEY_STASH, 100);
    int64_t s1 = s0;
    for (int i = 0; i < 60 && s1 == s0; i++) WAIT(50), s1 = moneyGet(VH_MONEY_STASH);
    snprintf(d, sizeof(d), "moneyAdd %d: the stash $%lld -> $%lld; wallet $%lld", in, static_cast<long long>(s0),
             static_cast<long long>(s1), static_cast<long long>(moneyGet(VH_MONEY_WALLET)));
    check("B18: moneyAdd deposits $100 into the stash", in && s1 == s0 + 100, d);
    // $100 into BuckMe checking by the game's own deposit (the checking award), read back with moneyGet. rt.ps1's save
    // hasn't opened the account yet (no checking stack): then moneyAdd refuses and nothing moves, accepted for that.
    const int64_t c0 = moneyGet(VH_MONEY_CHECKING);
    const BOOL banked = moneyAdd(VH_MONEY_CHECKING, 100);
    int64_t c1 = c0;
    for (int i = 0; banked && i < 100 && c1 == c0; i++) WAIT(50), c1 = moneyGet(VH_MONEY_CHECKING);
    snprintf(d, sizeof(d), "moneyAdd %d: checking $%lld -> $%lld", banked, static_cast<long long>(c0), static_cast<long long>(c1));
    checkAccepted("B18: moneyAdd puts $100 into BuckMe checking", banked ? c1 == c0 + 100 : c1 == c0 && c0 == 0, d,
                  banked ? nullptr : "refused: this save's checking account isn't open yet (ViceHook.log says so), and nothing moved");
    // Taking out of the stash, and Family Savings, are not done yet, and a take-out can't empty checking: refused, and nothing moves
    const int64_t v0 = moneyGet(VH_MONEY_SAVINGS);
    const BOOL refused = !moneyAdd(VH_MONEY_STASH, -100) && !moneyAdd(VH_MONEY_CHECKING, c1 > 0 ? -c1 : -1) && !moneyAdd(VH_MONEY_SAVINGS, 100) &&
                         !moneyAdd(VH_MONEY_SAVINGS, -100);
    WAIT(500);
    snprintf(d, sizeof(d), "refused %d: the stash $%lld -> $%lld, checking $%lld -> $%lld, savings $%lld -> $%lld", refused,
             static_cast<long long>(s1), static_cast<long long>(moneyGet(VH_MONEY_STASH)), static_cast<long long>(c1),
             static_cast<long long>(moneyGet(VH_MONEY_CHECKING)), static_cast<long long>(v0), static_cast<long long>(moneyGet(VH_MONEY_SAVINGS)));
    check("B18: moneyAdd refuses savings, taking out of the stash and emptying checking, and nothing moves",
          refused && moneyGet(VH_MONEY_STASH) == s1 && moneyGet(VH_MONEY_CHECKING) == c1 && moneyGet(VH_MONEY_SAVINGS) == v0, d);
    // Time-cycle: a modifier on, at half strength, and off
    const bool on = timecycleSet(joaat("EquipmentNightVision"), 0.5f) != FALSE;
    const int idx = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
    WAIT(500);
    timecycleClear();
    snprintf(d, sizeof(d), "set %d, index on %d, off %d", on, idx, GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX());
    check("B18: timecycleSet puts a modifier on, timecycleClear takes it off", on && idx >= 0 && GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX() == -1, d);
    // Outfits: the player's look saved and put on a ped spawned in front, the ped's look on the player, then the
    // player's own back
    const uint32_t mine = outfitSave(me());
    const SpawnModel* amb = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    Ped other{};
    if (amb) spawnPed(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 3, 0)), ENTITY::GET_ENTITY_HEADING(me()) + 3.14159265f, &other);
    WAIT(1000);
    const uint32_t theirs = other.valid() ? outfitSave(other) : 0;
    const BOOL onOther = other.valid() && mine ? outfitApply(other, mine) : FALSE;
    const BOOL onMe = theirs ? outfitApply(me(), theirs) : FALSE;
    WAIT(1000);
    shot("helpers-outfit", "window", [] { WAIT(0); });
    const BOOL back = mine ? outfitApply(me(), mine) : FALSE;
    snprintf(d, sizeof(d), "saved mine 0x%08X, the ped's 0x%08X; mine on the ped %d, theirs on me %d, mine back %d", mine, theirs, onOther, onMe, back);
    check("B18: outfitSave and outfitApply put one ped's outfit on another and back", mine && theirs && onOther && onMe && back, d);
    // A ped in an outfit
    Ped dressed{};
    const BOOL made = amb ? spawnPedOutfit(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(2, 3, 0)),
                                           ENTITY::GET_ENTITY_HEADING(me()) + 3.14159265f, mine, &dressed) : FALSE;
    snprintf(d, sizeof(d), "spawnPedOutfit %d, ped made %d", made, dressed.valid());
    check("B18: spawnPedOutfit makes a ped in a saved outfit", made && dressed.valid(), d);
    WAIT(1000);
    shot("helpers-dressed", "window", [] { WAIT(0); });
    outfitRelease(mine), outfitRelease(theirs);
    for (Ped* p : {&other, &dressed})
        if (p->valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(p));

    // B5: worldGetAll lists the player, and a ped, a vehicle and an object made now; every entry is a live entity of
    // its kind; counts before and after
    static Entity all[70000];
    auto has = [](int kind, Entity e, int* n) {
        *n = worldGetAll(kind, all, static_cast<int>(std::size(all)));
        for (int i = 0; i < *n && i < static_cast<int>(std::size(all)); i++)
            if (all[i] == e) return true;
        return false;
    };
    auto allOfKind = [](int kind, int n) {
        int bad = 0;
        for (int i = 0; i < n && i < static_cast<int>(std::size(all)); i++)
            bad += !ENTITY::DOES_ENTITY_EXIST(all[i]) || !(kind == VH_WORLD_PEDS ? ENTITY::IS_ENTITY_A_PED(all[i])
                                                           : kind == VH_WORLD_VEHICLES ? ENTITY::IS_ENTITY_A_VEHICLE(all[i])
                                                                                       : ENTITY::IS_ENTITY_AN_OBJECT(all[i]));
        return bad;
    };
    int peds0 = 0, veh0 = 0, obj0 = 0;
    const bool playerListed = has(VH_WORLD_PEDS, me(), &peds0);
    veh0 = worldGetAll(VH_WORLD_VEHICLES, nullptr, 0), obj0 = worldGetAll(VH_WORLD_OBJECTS, nullptr, 0);
    Ped wp{};
    Vehicle wv{};
    Object wo{};
    const SpawnModel *car = findModel("banshee"), *barrel = findModel("prop_am_barrel_biohazard_01a");
    if (amb) spawnPed(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(-2, 4, 0)), 0.f, &wp);
    if (car) spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 9, 0)), 0.f, &wv);
    if (barrel) spawnObject(barrel->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(3, 4, 0)), &wo);
    WAIT(500);
    int peds1 = 0, veh1 = 0, obj1 = 0;
    const bool pedListed = wp.valid() && has(VH_WORLD_PEDS, wp, &peds1);
    const int badPeds = allOfKind(VH_WORLD_PEDS, peds1);
    const bool vehListed = wv.valid() && has(VH_WORLD_VEHICLES, wv, &veh1);
    const int badVeh = allOfKind(VH_WORLD_VEHICLES, veh1);
    const bool objListed = wo.valid() && has(VH_WORLD_OBJECTS, wo, &obj1);
    const int badObj = allOfKind(VH_WORLD_OBJECTS, obj1);
    snprintf(d, sizeof(d), "peds %d -> %d (player %d, new %d, not a live ped %d); vehicles %d -> %d (new %d, bad %d); objects %d -> %d (new %d, bad %d); pickups %d",
             peds0, peds1, playerListed, pedListed, badPeds, veh0, veh1, vehListed, badVeh, obj0, obj1, objListed, badObj,
             worldGetAll(VH_WORLD_PICKUPS, nullptr, 0));
    check("B5: worldGetAll lists the player and a ped, a vehicle and an object made now, each a live entity of its kind",
          playerListed && pedListed && vehListed && objListed && !badPeds && !badVeh && !badObj, d);
    // B20, pickups: one made the way a game script makes its own (program e991e78d calls CREATE_PICKUP with pickup type
    // -762564661 (0xD28C2FCB), flags 35651712 (0x2200080), then -1, TRUE and zeros) is in the list, every entry is one
    // DOES_PICKUP_EXIST knows, and after REMOVE_PICKUP it is gone. B23: the plugin makes it itself. A dropped weapon or a
    // killed armed ped made no pickup in the 2026-12-17 runs.
    const int pickups0 = worldGetAll(VH_WORLD_PICKUPS, nullptr, 0);
    const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(1, 2, 0));
    const Entity pickup = OBJECT::CREATE_PICKUP(0xD28C2FCBu, vec(at.x, at.y, at.z), 0x2200080u, -1, TRUE, 0, 0, 0.f, Entity{}, 0);
    const bool pickupMade = OBJECT::DOES_PICKUP_EXIST(pickup) != FALSE;
    WAIT(0);
    int pickups1 = 0;
    const bool listed = has(VH_WORLD_PICKUPS, pickup, &pickups1) && pickupMade;
    const int listedNow = worldGetAll(VH_WORLD_PICKUPS, all, static_cast<int>(std::size(all)));
    int badPickups = 0;
    for (int i = 0; i < listedNow && i < static_cast<int>(std::size(all)); i++) badPickups += !OBJECT::DOES_PICKUP_EXIST(all[i]);
    if (pickupMade) OBJECT::REMOVE_PICKUP(pickup);
    WAIT(0);
    int pickups2 = 0;
    const bool gone = !has(VH_WORLD_PICKUPS, pickup, &pickups2) && pickupMade;
    snprintf(d, sizeof(d), "the plugin's CREATE_PICKUP made one %d; pickups %d -> %d, it listed %d, %d not known to DOES_PICKUP_EXIST; "
             "after REMOVE_PICKUP %d, it gone %d", pickupMade, pickups0, pickups1, listed, badPickups, pickups2, gone);
    check("B20: worldGetAll lists a pickup the game made, each one DOES_PICKUP_EXIST knows, and not after it's removed",
          pickupMade && listed && pickups1 > pickups0 && !badPickups && gone && pickups2 == pickups0, d);
    check("B23: a plugin's CREATE_PICKUP makes a pickup worldGetAll lists", pickupMade && listed, d);
    if (wp.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&wp));
    if (wv.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&wv));
    if (wo.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&wo));
}

// ---- part "frame": B10, drawing in the game's own frame. The run sets ViceHook.ini [overlay] in_frame. On: a present
// callback clears the top-left corner cyan and the overlay draws a magenta box, and the frame as presented (frameshot
// through the control pipe: PrintWindow pictures of larp's window come back black) must show both. Off: the swap
// chain isn't hooked, and the frame has no magenta box (the overlay is in its own window).
int g_frameCalls;
// A PNG read back with Windows' imaging: its size, and the pixel at (X, Y) as 0xAARRGGBB; false when it can't be read
bool pngPixel(const std::wstring& path, int x, int y, uint32_t* argb, int* w, int* h) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);  // a different mode already set is fine
    IWICImagingFactory* f = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* conv = nullptr;
    bool ok = false;
    UINT pw = 0, ph = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&pw, &ph)) && SUCCEEDED(f->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(fr, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
        x >= 0 && y >= 0 && x < static_cast<int>(pw) && y < static_cast<int>(ph)) {
        const WICRect r{x, y, 1, 1};
        ok = SUCCEEDED(conv->CopyPixels(&r, 4, 4, reinterpret_cast<BYTE*>(argb)));
    }
    for (IUnknown* u : {static_cast<IUnknown*>(conv), static_cast<IUnknown*>(fr), static_cast<IUnknown*>(dec), static_cast<IUnknown*>(f)})
        if (u) u->Release();
    *w = static_cast<int>(pw), *h = static_cast<int>(ph);
    return ok;
}
void frameCyan(const VhPresent* p, void*) {
    g_frameCalls++;
    const float cyan[4] = {0, 1, 1, 1};
    const D3D12_RECT r{0, 0, p->width / 20, p->height / 20};
    static_cast<ID3D12GraphicsCommandList*>(p->commandList)
        ->ClearRenderTargetView(D3D12_CPU_DESCRIPTOR_HANDLE{static_cast<SIZE_T>(p->rtv)}, cyan, 1, &r);
}
void selftestFrame() {
    const bool on = GetPrivateProfileIntW(L"overlay", L"in_frame", 0, besideMe(L"ViceHook.ini").c_str()) != 0;
    stInfo("ViceHook.ini [overlay] in_frame", on ? "1" : "0");
    const auto magenta = [] {
        drawRect(0.45f, 0.45f, 0.1f, 0.1f, 0xFF00FFFF);
        WAIT(0);
    };
    if (!on) {
        for (ULONGLONG end = GetTickCount64() + 2500; GetTickCount64() < end;) magenta();
        check("with in_frame off nothing changes: the swap chain isn't hooked", !presentSeen(), "presentSeen FALSE");
        shot("frame-off", "frame", magenta);  // frameshot hooks Present now: the box is in the overlay's window, not in the frame
        return;
    }
    for (ULONGLONG end = GetTickCount64() + 2500; GetTickCount64() < end;) magenta();
    check("frames go through the hook", presentSeen() != FALSE, "presentSeen");
    const int id = presentRegister(frameCyan, nullptr);
    g_frameCalls = 0;
    for (ULONGLONG end = GetTickCount64() + 1000; GetTickCount64() < end;) magenta();
    char b[160];
    snprintf(b, sizeof(b), "id %d, %d calls in 1 s", id, g_frameCalls);
    check("presentRegister: its callback runs each frame", id > 0 && g_frameCalls >= 10, b);
    shot("frame-in", "frame", magenta);
    // B31: captureScreen. With the overlay the saved frame has the callback's cyan corner and the magenta box; without it
    // it has neither (the game's own picture alone). Both are asked while the box is drawn every frame.
    {
        const std::wstring dir = besideMe(L"shots\\");
        const std::string game = narrow(dir + L"capture-game.png"), full = narrow(dir + L"capture-overlay.png");
        DeleteFileW((dir + L"capture-game.png").c_str()), DeleteFileW((dir + L"capture-overlay.png").c_str());
        const int idGame = captureScreen(game.c_str(), FALSE), idFull = captureScreen(full.c_str(), TRUE);
        int sGame = 0, sFull = 0;
        for (ULONGLONG end = GetTickCount64() + 8000; GetTickCount64() < end && (!sGame || !sFull);) {
            magenta();
            sGame = captureScreenState(idGame), sFull = captureScreenState(idFull);
        }
        uint32_t gCorner = 0, gMid = 0, fCorner = 0, fMid = 0;
        int gw = 0, gh = 0, fw = 0, fh = 0, dw = 0, dh = 0;
        const bool readOk = pngPixel(dir + L"capture-game.png", 5, 5, &gCorner, &gw, &gh) && pngPixel(dir + L"capture-game.png", gw / 2, gh / 2, &gMid, &dw, &dh) &&
                            pngPixel(dir + L"capture-overlay.png", 5, 5, &fCorner, &fw, &fh) && pngPixel(dir + L"capture-overlay.png", fw / 2, fh / 2, &fMid, &dw, &dh);
        const auto rgb = [](uint32_t v) { return v & 0xFFFFFF; };
        snprintf(b, sizeof(b), "ids %d %d, states %d %d, %dx%d and %dx%d; corner: game %06X, with overlay %06X; middle: game %06X, with overlay %06X",
                 idGame, idFull, sGame, sFull, gw, gh, fw, fh, rgb(gCorner), rgb(fCorner), rgb(gMid), rgb(fMid));
        check("B31: captureScreen saves the game's frame alone, or with the overlay and the callbacks drawn in it",
              idGame > 0 && idFull > 0 && sGame == 1 && sFull == 1 && readOk && gw > 0 && gw == fw && gh == fh && rgb(fCorner) == 0x00FFFF &&
                  rgb(fMid) == 0xFF00FF && rgb(gCorner) != 0x00FFFF && rgb(gMid) != 0xFF00FF, b);
        check("B31: captureScreen refuses a path that isn't a .png in a folder that exists", captureScreen("C:\\no-such-folder\\x.png", FALSE) == 0 &&
              captureScreen((dir.size() ? narrow(dir + L"x.txt") : std::string("x.txt")).c_str(), FALSE) == 0 && captureScreen("", FALSE) == 0, "");
    }
    const bool gone = presentUnregister(id) != FALSE;
    WAIT(200);
    const int after = g_frameCalls;
    WAIT(500);
    snprintf(b, sizeof(b), "%d calls in the 0.5 s after", g_frameCalls - after);
    check("presentUnregister: the callback stops", gone && g_frameCalls == after, b);
    shot("frame-closed", "frame");  // ViceMenu's own frame picture (frame-menu) stays with ViceMenu
}

// ---- part "pipe": K1, natives through the control pipe. The run script sends GET_ENTITY_COORDS me false through the
// pipe (selftest: pipeask), with the console closed, and writes the JSON answer to shots\NAME.txt; the coordinates in it
// must be where the player is.
void selftestPipe() {
    char d[600];
    const Vector3 here = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    logLine("selftest: pipeask pipeask-1 GET_ENTITY_COORDS me false");
    const std::wstring dir = besideMe(L"shots\\");
    bool answered = false;
    for (ULONGLONG end = GetTickCount64() + 30000; GetTickCount64() < end && !answered;)
        WAIT(100), answered = DeleteFileW((dir + L"pipeask-1.done").c_str()) != 0;
    bool ok = false;
    const std::string reply = answered ? readFileText(dir + L"pipeask-1.txt", &ok) : "";
    float v[3] = {};
    int got = 0;
    const size_t open = reply.find('(', reply.find("lines"));  // the answer is "$1 = (x, y, z)": the numbers after "("
    for (size_t i = open == std::string::npos ? reply.size() : open; i < reply.size() && got < 3;) {
        const size_t at = reply.find_first_of("-0123456789", i);
        if (at == std::string::npos) break;
        char* endp = nullptr;
        v[got++] = strtof(reply.c_str() + at, &endp);
        i = static_cast<size_t>(endp - reply.c_str()) + 1;
    }
    const float dx = v[0] - here.x, dy = v[1] - here.y, dz = v[2] - here.z;
    const bool atPlayer = got == 3 && dx * dx + dy * dy + dz * dz < 4.f;
    snprintf(d, sizeof(d), "the console closed; the pipe answered %d: %s; the player at %.1f %.1f %.1f", answered,
             reply.substr(0, 400).c_str(), here.x, here.y, here.z);
    check("K1: GET_ENTITY_COORDS me false through the pipe returns the player's coordinates", answered &&
          reply.rfind("{\"ok\":true", 0) == 0 && atPlayer, d);
}

// ---- part "hud": B11, the game's own HUD from plugins (the objective line), read back from the game
void selftestHud() {
    char d[700];
    char was[300] = "";
    hudObjectiveGet(was, sizeof(was));
    const char* words = "ViceHook test: reach the marker";
    const BOOL set = hudObjective(words, 20000);
    char now[300] = "";
    const int n = hudObjectiveGet(now, sizeof(now));
    WAIT(1500);
    const bool pic = shot("hud-objective", "window", [] { WAIT(0); });
    snprintf(d, sizeof(d), "before \"%s\"; hudObjective %d; the line holds \"%s\" (%d bytes); picture %d", was, set, now, n, pic);
    check("B11: hudObjective puts a line in the game's objective, read back from the game", set && !strcmp(now, words), d);
    const BOOL cleared = hudObjectiveClear();
    now[0] = 0;
    hudObjectiveGet(now, sizeof(now));
    snprintf(d, sizeof(d), "hudObjectiveClear %d; the line holds \"%s\"", cleared, now);
    check("B11: hudObjectiveClear takes it away", cleared && !now[0], d);
    // the hint box: shown, what the game says of it (its message status) while up and after hudHintClear
    const int hint = hudHint("ViceHook test", "A hint from a plugin, through the game's own hint box", 20.f);
    WAIT(1500);
    const int up = hint ? hudMessageStatus(hint) : -1;
    const bool hintPic = shot("hud-hint", "window", [] { WAIT(0); });
    if (hint) hudHintClear(hint);
    WAIT(1500);
    const int down = hint ? hudMessageStatus(hint) : -1;
    snprintf(d, sizeof(d), "hudHint id %d; message status 0x%X while up, 0x%X after hudHintClear; picture %d", hint, up, down, hintPic);
    check("B11: hudHint posts a hint the game takes, and its status changes when it is cleared", hint > 0 && up != down, d);
    // a subtitle: the renderer's handle count goes up by one, and a picture
    const int subs0 = hudSubtitleCount();
    const uint32_t sub = hudSubtitle("ViceHook test: a subtitle from a plugin", 6000);
    const int subs1 = hudSubtitleCount();
    WAIT(1500);
    const bool subPic = shot("hud-subtitle", "window", [] { WAIT(0); });
    const BOOL subGone = sub ? hudSubtitleClear(sub) : FALSE;
    snprintf(d, sizeof(d), "hudSubtitle handle %u; the renderer's count %d -> %d; cleared %d; picture %d", sub, subs0, subs1, subGone, subPic);
    check("B11: hudSubtitle shows a subtitle through the game's renderer (its count goes up by one), hudSubtitleClear takes it down",
          sub && subs0 >= 0 && subs1 == subs0 + 1 && subGone, d);
    // a tip and a toast: the game gives each an id, and a picture of each
    const int tip = hudNotice(VH_NOTICE_TIP, "ViceHook test: a tip from a plugin", 10.f);
    WAIT(1500);
    const bool tipPic = shot("hud-tip", "window", [] { WAIT(0); });
    if (tip) hudNoticeClear(VH_NOTICE_TIP, tip);
    const int toast = hudNotice(VH_NOTICE_TOAST, "ViceHook test: a toast from a plugin", 10.f);
    WAIT(1500);
    const bool toastPic = shot("hud-toast", "window", [] { WAIT(0); });
    if (toast) hudNoticeClear(VH_NOTICE_TOAST, toast);
    snprintf(d, sizeof(d), "tip id %d (picture %d), toast id %d (picture %d)", tip, tipPic, toast, toastPic);
    check("B11: hudNotice posts a tip and a toast the game takes (an id each)", tip > 0 && toast > 0, d);
    // a prompt: the game reports it valid while it is up, and not after hudPromptDelete
    const int prompt = hudPrompt("ViceHook test prompt");
    WAIT(1000);
    const BOOL promptUp = prompt ? hudPromptShown(prompt) : FALSE;
    const bool promptPic = shot("hud-prompt", "window", [] { WAIT(0); });
    if (prompt) hudPromptDelete(prompt);
    WAIT(500);
    const BOOL promptGone = prompt ? !hudPromptShown(prompt) : FALSE;
    snprintf(d, sizeof(d), "hudPrompt handle %d; the game has it %d; after hudPromptDelete gone %d; picture %d", prompt, promptUp, promptGone, promptPic);
    check("B11: hudPrompt makes a prompt the game has, and hudPromptDelete removes it", prompt && promptUp && promptGone, d);
}

// D1, D4: another project's plugin under ViceHook's VISE or ScriptHook VI host. ViceHookTest.selftest holds "others KEY"
// (the key that opens the plugin's menu). Checks
// that ViceHook.log says it loaded on a host, that it runs 20 s with no fault line, and pictures before and after KEY.
void selftestOthers() {
    char d[600];
    bool ok = false;
    const std::string word = readFileText(besideMe(kWordFile), &ok);
    const size_t at = word.find("others");
    std::string key = at == std::string::npos ? "" : word.substr(at + 6);
    key.erase(0, key.find_first_not_of(" \t\r\n"));
    key = key.substr(0, key.find_first_of(" \t\r\n"));
    auto logText = [] { return logSinceLoad(); };
    std::string hosted;
    for (const char* host : {"VISE plugin ", "ScriptHook VI plugin "}) {
        const std::string log = logText();
        for (size_t p = log.find(host); p != std::string::npos; p = log.find(host, p + 1)) {
            const size_t e = log.find('\n', p);
            const std::string line = log.substr(p, e == std::string::npos ? std::string::npos : e - p);
            if (line.find("on ViceHook's") != std::string::npos)
                hosted += line + "; ";
        }
    }
    snprintf(d, sizeof(d), "%s", hosted.empty() ? "no plugin line says it loaded on a host" : hosted.c_str());
    check("others: the plugin loaded on ViceHook's VISE or ScriptHook VI host", !hosted.empty(), d);
    const size_t faultsBefore = [&] { const std::string l = logText(); size_t n = 0; for (size_t p = l.find("faulted"); p != std::string::npos; p = l.find("faulted", p + 1)) n++; return n; }();
    pump(20000);
    const std::string after = logText();
    size_t faults = 0;
    for (size_t p = after.find("faulted"); p != std::string::npos; p = after.find("faulted", p + 1)) faults++;
    snprintf(d, sizeof(d), "%zu fault lines in ViceHook.log during 20 s of play with it", faults - faultsBefore);
    check("others: it runs 20 s with no fault", faults == faultsBefore, d);
    if (key.empty()) return logLine("selftest: others: no open key given (ViceHookTest.selftest: others KEY)");
    const bool before = shot("others-before", "overlay", [] { pump(1); });
    const bool pressed = press(key.c_str());
    pump(2000);
    const bool open = shot("others-open", "overlay", [] { pump(1); });
    press(key.c_str());  // closed again
    snprintf(d, sizeof(d), "pictures before %d, after %s %d, the key went through %d", before, key.c_str(), open, pressed);
    check("others: pictures before and after its open key (compared by shotcheck)", before && open && pressed, d);
}


// ---- part "modmeekeys" (B57): Modmee's F5 editor on ViceHook's VISE host opens from the key line (as the pipe sends it) and from a pad combo
// that ViceHook.ini's [padkeys] maps to F5, with no real key or pad. Modmee polls GetAsyncKeyState itself and logs "creator: opened" and
// "creator: closed" in modmee.log beside its .asi. Run it with -Extra of a folder holding modmee.asi and modmee_core\ (built from source, not
// the release) and -HookIni '[padkeys]|F5=LB+Y'. A combo that is not mapped (LB+X) must not open it. The pad lines go through the control pipe.
int g_askN;
bool pipeAsk(const std::string& line, std::string* reply = nullptr) {
    char name[32];
    snprintf(name, sizeof(name), "mkask-%d", ++g_askN);
    logLine((std::string("selftest: pipeask ") + name + " " + line).c_str());
    const std::wstring dir = besideMe(L"shots\\"), n(name, name + strlen(name));
    bool answered = false;
    for (ULONGLONG end = GetTickCount64() + 15000; GetTickCount64() < end && !answered;) WAIT(100), answered = DeleteFileW((dir + n + L".done").c_str()) != 0;
    bool ok = false;
    if (reply) *reply = answered ? readFileText(dir + n + L".txt", &ok) : "";
    return answered;
}
int countOf(const std::string& text, const char* what) {
    int n = 0;
    for (size_t p = text.find(what); p != std::string::npos; p = text.find(what, p + 1)) n++;
    return n;
}
void selftestModmeeKeys() {
    char d[700];
    bool ok = false;
    auto modmeeLog = [&] { return readFileText(besideMe(L"modmee.log"), &ok); };
    const std::string log = logSinceLoad();
    const size_t at = log.find("VISE plugin modmee.asi");
    snprintf(d, sizeof(d), "%s", at == std::string::npos ? "no VISE plugin line for modmee.asi" : log.substr(at, log.find('\n', at) - at).c_str());
    check("modmeekeys: Modmee loaded on ViceHook's VISE host", at != std::string::npos && log.find("on ViceHook's", at) != std::string::npos, d);
    pump(25000);  // its core loads and finds the game
    std::string reply;
    int opened = countOf(modmeeLog(), "creator: opened"), closed = countOf(modmeeLog(), "creator: closed");
    const bool k1 = pipeAsk("key F5 600", &reply);
    pump(2500);  // the editor stays open for as short as the check needs (its keyboard hook is system-wide while it is open)
    int o1 = countOf(modmeeLog(), "creator: opened");
    snprintf(d, sizeof(d), "the key line answered %d (%.80s); opened lines %d -> %d", k1, reply.c_str(), opened, o1);
    const std::string vlog = logSinceLoad();
    const size_t seen = vlog.find("keys: 0x74 read as down by ");
    snprintf(d, sizeof(d), "%s", seen == std::string::npos ? "no such line in ViceHook.log" : vlog.substr(seen, vlog.find('\n', seen) - seen).c_str());
    check("modmeekeys: ViceHook handed F5 to a VISE plugin's code as down (the hook works, whatever the plugin does with it)", seen != std::string::npos, d);
    check("modmeekeys: a key line's F5 opens Modmee's editor (no real keyboard)", k1 && o1 == opened + 1, d);
    pipeAsk("key F5 600");
    pump(2000);
    int c1 = countOf(modmeeLog(), "creator: closed");
    snprintf(d, sizeof(d), "closed lines %d -> %d", closed, c1);
    check("modmeekeys: the key line's F5 closes it again", c1 == closed + 1, d);
    const bool p0 = pipeAsk("pad LB X 800", &reply);  // not mapped: nothing opens
    pump(4000);
    int o2 = countOf(modmeeLog(), "creator: opened");
    snprintf(d, sizeof(d), "pad LB X answered %d; opened lines %d -> %d", p0, o1, o2);
    check("modmeekeys: a pad combo that is not in [padkeys] does not open it", p0 && o2 == o1, d);
    const bool p1 = pipeAsk("pad LB Y 800", &reply);  // F5=LB+Y in [padkeys]
    pump(2500);
    int o3 = countOf(modmeeLog(), "creator: opened");
    snprintf(d, sizeof(d), "pad LB Y answered %d (%.80s); opened lines %d -> %d; [padkeys] line in ViceHook.log: %s", p1, reply.c_str(), o2, o3,
             logSinceLoad().find("padkeys: F5 reads as down") != std::string::npos ? "yes" : "no");
    check("modmeekeys: the pad combo set in [padkeys] opens Modmee's editor (no real pad)", p1 && o3 == o2 + 1, d);
    pipeAsk("key F5 600");  // close it
    pump(1500);
}

std::atomic<int> g_timerWatched;
void timerWatcher(uint64_t, const uint64_t*, int, const uint64_t*) { g_timerWatched++; }

// nativeWatch on GET_GAME_TIMER: my own calls must not show; how often the game's scripts call it is only reported.
void selftestWatch() {
    BOOL ok = nativeWatch(0x582C0998B0981713ull, &timerWatcher);
    pump(2000);
    int game = g_timerWatched;
    for (int i = 0; i < 50; i++) MISC::GET_GAME_TIMER();
    int mine = g_timerWatched - game;
    char d[120];
    snprintf(d, sizeof(d), "registered %d, %d calls by game scripts in 2 s, %d more during 50 of mine", ok, game, mine);
    check("watch: nativeWatch takes GET_GAME_TIMER and doesn't show my own calls", ok && mine == 0, d);
}

// The story flow exports, with a stop and start of the flow. Last in the full run: after the flow restarts, every
// window picture of the T1 runs came out black (change-model, About, #18, #17; vh-improve's retries, 2026-12-17).
void selftestFlow() {
    char d[300];
    if (!gameStoryKnown()) return;
    {
        bool ok = false;
        std::string status = flowText("", &ok);
        snprintf(d, sizeof(d), "%.150s", status.substr(0, status.find('\n')).c_str());
        check("story: flow status", ok && !status.empty(), d);
        // The flow exports. The script thread of a frame may not run the story program: a few frames are tried.
        VhFlow fl{}, stopped{}, started{};
        BOOL read = FALSE;
        for (int i = 0; i < 100 && !(read = getFlowState(&fl)); i++) WAIT(0);
        static uint32_t nodes[5000];
        int count = getFlowActiveNodes(nodes, static_cast<int>(std::size(nodes)));
        snprintf(d, sizeof(d), "read %d: running %d ticking %d busy %d active %d; getFlowActiveNodes %d, first %08X",
                 read, fl.running, fl.ticking, fl.busy, fl.activeNodes, count, count > 0 ? nodes[0] : 0);
        check("story: getFlowState and getFlowActiveNodes agree", read && count == fl.activeNodes && count > 0, d);
        // Stop and start only from free roam (running, ticking, no jump). StopFlow clears ticking too (seen in game
        // 2026-12-14), so setFlowRunning starts what it stopped itself; `flow start` puts the flow back if it doesn't.
        if (read && fl.running && fl.ticking && !fl.busy) {
            BOOL stop = FALSE, start = FALSE;
            for (int i = 0; i < 100 && !(stop = setFlowRunning(FALSE)); i++) WAIT(0);
            for (int i = 0; i < 100 && !getFlowState(&stopped); i++) WAIT(0);
            for (int i = 0; i < 100 && !(start = setFlowRunning(TRUE)); i++) WAIT(0);
            if (!start) flowText("start");
            for (int i = 0; i < 100 && !getFlowState(&started); i++) WAIT(0);
            snprintf(d, sizeof(d), "stop %d: running %d ticking %d; start %d: running %d ticking %d", stop,
                     stopped.running, stopped.ticking, start, started.running, started.ticking);
            check("story: setFlowRunning stops and starts the flow", stop && !stopped.running && start && started.running, d);
        } else {
            logLine("selftest: setFlowRunning not tried: the flow is not running, ticking and idle");
        }
    }
}


// ---- the test plugins: B3 a hook by pattern, and the plugins of tests/gameplug.cpp when the run put them beside this
// one (B9 vh-slow.asi timed, B6 vh-fault.asi switched off after three faults)
std::atomic<int> g_hooked;
uint64_t (*g_original)(uint64_t, uint64_t, uint64_t, uint64_t);
uint64_t detour(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    g_hooked++;
    return g_original(a, b, c, d);
}
void selftestPlugins() {
    char d[400];
    // B3: a game function found by pattern, hooked, then unhooked: its bytes as they were
    int matches = 0;
    void* pin = patternFind("41 57 41 56 41 54 56 57 53 48 83 EC 38 48 89 D7 8B 05 ? ? ? ?", &matches);
    BYTE before[14] = {}, during[14] = {}, after[14] = {};
    int hid = 0;
    if (pin) {
        memRead(pin, before, sizeof before);
        hid = hookInstall(g_module, pin, reinterpret_cast<void*>(&detour), reinterpret_cast<void**>(&g_original), before, 6);
        memRead(pin, during, sizeof during);
        if (hid) hookRemove(hid);
        memRead(pin, after, sizeof after);
    }
    snprintf(d, sizeof(d), "%d match(es), hook %d, first byte %02X then %02X then %02X, called %d times while hooked", matches, hid,
             before[0], during[0], after[0], g_hooked.load());
    check("B3: a game function found by pattern is hooked and unhooked; its bytes come back",
          pin && hid > 0 && memcmp(before, during, sizeof before) != 0 && memcmp(before, after, sizeof before) == 0, d);
    int fault = -1, slow = -1;
    for (int i = 0, n = getPluginCount(); i < n; i++) {
        char name[MAX_PATH] = {};
        uint32_t err = 0;
        getPluginInfo(i, name, sizeof name, &err);
        if (!_stricmp(name, "vh-fault.asi")) fault = i;
        if (!_stricmp(name, "vh-slow.asi")) slow = i;
    }
    if (slow >= 0) {
        float most = 0, avg = getPluginTime(slow, &most);
        snprintf(d, sizeof(d), "vh-slow.asi %.1f ms a frame on average, %.1f at most", avg, most);
        check("B9: a slow plugin's time per frame is measured (over 5 ms)", avg > 5, d);
    }
    if (fault >= 0) {
        eventEmit("gameplug.fault", "{}"), pump(600);  // its three handlers fault once each
        char name[MAX_PATH] = {};
        uint32_t err = 0;
        getPluginInfo(fault, name, sizeof name, &err);
        snprintf(d, sizeof(d), "after 3 faults: error 0x%X", err);
        check("B6: a plugin that faults three times is switched off; the others run on", err == VH_PLUGIN_SWITCHED_OFF && me().valid(), d);
    }
}

// #93: how many times the game image's file is mapped as an image in this process (one allocation each). ViceHook's copy of
// the game file for its natives scan (#75) stayed mapped from 0.25.0 to 0.28.0, a second read-only MEM_IMAGE copy that a
// mod scanning memory for the game found first; it must be unmapped once the scan ends.
int gameImageViews() {
    size_t size = 0;
    void* base = getGameImage(&size);
    wchar_t want[MAX_PATH * 2] = L"", got[MAX_PATH * 2];
    if (!base || !K32GetMappedFileNameW(GetCurrentProcess(), base, want, MAX_PATH * 2)) return -1;
    int views = 0;
    MEMORY_BASIC_INFORMATION mb{};
    for (uint8_t* p = nullptr; VirtualQuery(p, &mb, sizeof(mb)); p = static_cast<uint8_t*>(mb.BaseAddress) + mb.RegionSize)
        if (mb.Type == MEM_IMAGE && mb.BaseAddress == mb.AllocationBase &&
            K32GetMappedFileNameW(GetCurrentProcess(), mb.BaseAddress, got, MAX_PATH * 2) && !_wcsicmp(got, want))
            views++;
    return views;
}
// ---- the default part: natives, spawning by key, the overlay, nativeWatch, the test plugins, then the story flow
void selftestCore() {
    char d[300];
    {
        const int views = gameImageViews();
        snprintf(d, sizeof(d), "%d", views);
        check("#93: the game image's file is mapped as an image once (no second read-only copy)", views == 1, d);
    }
    Ped p = me();
    Vector3 pos = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    snprintf(d, sizeof(d), "ped %016llx:%016llx at %.1f %.1f %.1f", (unsigned long long)p.a, (unsigned long long)p.b, pos.x, pos.y, pos.z);
    check("player ped and position", p.valid() && (pos.x != 0 || pos.y != 0), d);
    int hp = ENTITY::GET_ENTITY_HEALTH(p), max = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
    snprintf(d, sizeof(d), "health %d / %d", hp, max);
    check("health", max > 0, d);
    for (const char* n : {"prop_am_gurney_01a", "a_f_m_aa_corporate_formal_mixed_high_00", "banshee"}) {
        const SpawnModel* sm = findModel(n);
        const int kind = n[0] == 'p' ? SPAWN_OBJECT : n[0] == 'a' ? SPAWN_PED : SPAWN_VEHICLE;
        Entity e = spawnModel(kind, *sm);
        // a vehicle reads not visible the moment it is made and visible seconds later (not yet after 1 s in a K2 run)
        BOOL seen = FALSE;
        for (ULONGLONG end = GetTickCount64() + 5000; e.valid() && !(seen = ENTITY::IS_ENTITY_VISIBLE(e)) && GetTickCount64() < end;) WAIT(100);
        snprintf(d, sizeof(d), "%s %016llx:%016llx visible %d", n, (unsigned long long)e.a, (unsigned long long)e.b, seen);
        check(kind == SPAWN_OBJECT ? "spawnObject: a prop" : kind == SPAWN_PED ? "spawnPed: a person" : "spawnVehicle: a car",
              e.valid() && seen, d);
        if (e.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
    }
    {
        // getTextWidth: a bar as wide as it says under a text, and the same text right-aligned to the bar's end.
        const char* sample = "getTextWidth: this bar is as wide as this text";
        float one = getTextWidth("Vice", 0.03f), two = getTextWidth("ViceVice", 0.03f), wide = getTextWidth(sample, 0.03f);
        snprintf(d, sizeof(d), "Vice %.4f, ViceVice %.4f, the sample %.4f of the window's width; empty %.4f", one, two, wide,
                 getTextWidth("", 0.03f));
        check("overlay: getTextWidth measures text", one > 0 && std::abs(two - 2 * one) < 0.1f * one && wide > two &&
                                                         wide < 1 && getTextWidth("", 0.03f) == 0, d);
        auto bar = [&] {
            drawRect(0.3f, 0.3f, wide, 0.09f, 0x0E1118E8);
            drawText(sample, 0.3f, 0.3f, 0.03f, 0xFFFFFFFF, 0);
            drawText(sample, 0.3f + wide, 0.345f, 0.03f, 0x2EE6D6FF, 2);
            WAIT(0);
        };
        for (ULONGLONG until = GetTickCount64() + 1000; GetTickCount64() < until;) bar();
        check("overlay: a picture of the bar and its two texts", shot("text-width", "overlay", bar), "text-width");
    }
    selftestWatch();
    selftestPlugins();
    selftestFlow();  // last: the game draws black for a while after the flow restarts
}

void selftestTextLabel();
void selftestPauseMap();
void selftestLoose();
void selftestDebugLink();
void selftestPictureLua();
void selftestScripts();
void selftestPools();
void selftestPlates();
void selftestModPlates();
void selftestPaintNearest();
void selftestPhoneScreen();
void selftestTextCard();
void selftestPlayerFree();
void freeWatchStart();
void freeWatchStop();
extern bool g_freeLoadSeen, g_freeFirst;
uint32_t freeSeenBits(ULONGLONG from, ULONGLONG to);
void freeFirstLoad();
void freeLoadSave(uint32_t bits);
void selftestTexSwap();
void selftestTexSwapBack();
void selftestTexSwapRemove();
void selftestPhoneRead();
void selftestPhoneTexts();
void selftestPhoneReload();
void selftestPhoneMany();
void selftestPhonePill();
void selftestPhoneApp();
void selftestPhoneReminders();
void selftestB48Off();
void selftestTickFallback();
void selftestTickCall();
void selftestStall();
void selftestUpdatesReal();
void selftestScriptCounts();
void selftestVehMods();
void selftestUpdates();
void selftestBundle();
void selftestCube();
void selftestTcVar();
void selftestMap();
void selftestWardrobe();
void selftestPauseSave();
void selftestPauseSave2();
void selftestShop();
void selftestStreamList();
void selftestStreamGone();
void selftestShopKeep();
void selftestWheel();
void selftestWheelKeep();
void selftestWheelReload();
void selftestBlackboard();
void selftestShopReload();
void selftestWardrobeSave();
void selftestWardrobeAfter();
void selftestSprite();
void selftestSpriteSwap();
void selftestSpriteDbg();
void selftestCatalog();
void selftestWeaponList();
void selftestDressed();
void selftestThumbs();
void selftestHandling();
void selftestPadHold();
void selftestPipeSpawn();
void selftestCursor();
void selftestIntroSkip();
void selftestMassReload();
void selftestAtlas();
void selftestAtlasSize();
void selftestSdf();
void selftestBone();
void selftestLuaKept();
void selftestDrive();
void selftestDetourDrill();
void selftestRadio();
void selftestRadioOff();
void selftestRadioTune2();
void selftestLuaRadio();
void selftestRadioFreshOff();
void selftestBoneGone();
void selftestBoneXform();
void selftestBonePerf();
void selftestLimits();
void selftestAmmo();
void selftestWStats();
void selftestCamView();
void selftestFields();
void selftestWeather();
void selftestWeather2();
void selftestWeather3();
void selftestRelationship();
void selftestWornKey();
void selftestCarry();
void selftestBody();
void selftestGear();
void selftestGear2();
void selftestPedal();
void selftestPhysique();
void selftestNames();
void selftestLookups();
void selftestLookupsLoad();
void selftestNames3();
void selftestLoaderInfo();
void selftestLoco();
void selftestLoco2();
void selftestWheels();
void selftestWorn();
void selftestItemInfo();
void selftestItemReload();
void selftestItemInfoAfter();
void selftestItemInfoLua();
void selftestItemInfoGive();
void selftestItemInfoGive2();
void selftestItemInfoCap();
void selftestHeatFields();
void selftestHeatFieldsAfter();
void selftestHeatFieldsLua();
void selftestHeatFieldsTier();
void selftestRootLift();
void selftestFitCheck();
void selftestWardrobeList();
void selftestWardrobeListAfter();
void selftestShopList();
void selftestShopListAfter();
void selftestPriceAdd();
void selftestPriceAfter();
void selftestPriceHold();
void selftestPriceHold2();
void selftestAwardAdd();
void selftestAwardAfter();
void selftestAwardGrant();
void selftestAwardGrantAfter();
void selftestAwardSave();
void selftestAwardSaveAfter();
void selftestAwardSaveMod();
void selftestKeys();
void selftestTextStyle();
void selftestLayers();
void selftestShapes();
void selftestFramegen();
void selftestOwners();
void selftestEntityOwner();
void selftestLuaDelete();
void selftestNear();
void selftestRaycast();
void selftestManifest();
void selftestMission();
void selftestDebugDraw();
void selftestNav();
void selftestHudKit();
void selftestNpc();
void selftestTextInput();
void selftestBankOut();
void selftestStream();
void selftestAnim();
void selftestPicture();

// L1 and L2: Lua mods under ViceLua.asi, with no ViceMenu. Run with -NoMenu, ViceLua.asi beside (-Asi), and in the
// mods folder (-Extra) scripts\vh-luatest (tests/luamods), scripts\clock-hud and Kerosene's Kerosene folder and
// Kerosene.asi, plus W15's loose clip dictionary in loose\w7\stream\vh_w7_dance.zcd and a mod loader with its list
// (-ModLoader, vicerpf_mods.dll 0.2.2 or newer), and vicerpf.exe with the game folder for the game atlas (W13).
// The mod reports each check as a "vhlua.check" event, and draws for one
// overlay picture.
std::vector<std::pair<std::string, std::string>> g_luaEvents;  // name, the payload as text
std::string jsonText(const char* json) {  // a JSON string's text ("\"a\\tb\"" -> "a<tab>b"); else as it is
    std::string s = json ? json : "";
    if (s.size() < 2 || s.front() != '"') return s;
    std::string out;
    for (size_t i = 1; i + 1 < s.size(); i++) {
        if (s[i] != '\\') { out += s[i]; continue; }
        const char e = s[++i];
        out += e == 't' ? '\t' : e == 'n' ? '\n' : e == 'r' ? '\r' : e == 'u' ? '?' : e;
        if (e == 'u') i += 4;
    }
    return out;
}
// Waits up to MS for event NAME (from the ones not seen yet, after FROM); its payload, or false.
bool luaEvent(const char* name, size_t* from, int ms, std::string* payload = nullptr) {
    for (ULONGLONG end = GetTickCount64() + ms;; WAIT(0)) {
        for (; *from < g_luaEvents.size(); ++*from)
            if (g_luaEvents[*from].first == name) {
                if (payload) *payload = g_luaEvents[*from].second;
                ++*from;
                return true;
            }
        if (GetTickCount64() >= end) return false;
    }
}
void selftestLua() {
    const bool vl = GetModuleHandleW(L"ViceLua.asi") != nullptr, vm = GetModuleHandleW(L"ViceMenu.asi") != nullptr;
    check("lua: ViceLua.asi is loaded and ViceMenu.asi is not", vl && !vm, vl ? (vm ? "ViceMenu loaded too" : "yes") : "no ViceLua.asi");
    const bool kero = GetModuleHandleW(L"Kerosene.asi") != nullptr;
    check("lua: Kerosene.asi is loaded beside them", kero, kero ? "loaded" : "not loaded");
    for (const char* n : {"vhlua.check", "vhlua.ready", "vhlua.hello", "vhlua.unloaded"})
        eventSubscribe(g_module, n, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t at = 0;
    eventEmit("vhlua.start", "{}");
    const bool ready = luaEvent("vhlua.ready", &at, 150000);
    int checks = 0;
    for (auto& [name, text] : g_luaEvents) {
        if (name != "vhlua.check") continue;
        const size_t a = text.find('\t'), b = text.find('\t', a == std::string::npos ? 0 : a + 1);
        if (a == std::string::npos || b == std::string::npos) continue;
        checks++;
        const std::string flag = text.substr(0, a), what = text.substr(a + 1, b - a - 1);
        if (flag == "s") setupMiss(what.c_str(), text.substr(b + 1).c_str());
        else check(what.c_str(), flag == "1", text.substr(b + 1).c_str());
    }
    char d[96];
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("lua: the test mod answered under ViceLua (scripts\\vh-luatest)", ready && checks >= 10, d);
    eventEmit("vhlua.draw", "{}");
    pump(1500);
    shot("lua-draw", "overlay", [] { WAIT(0); });
    eventEmit("vhlua.nodraw", "{}");
    pump(500);
    // A change to one of its .lua files reloads it: vh.on_unload("reload") first, then it loads again (vh.kept)
    at = g_luaEvents.size();
    eventEmit("vhlua.reload", "{}");
    std::string why, hello;
    const bool unloaded = luaEvent("vhlua.unloaded", &at, 5000, &why);
    const bool again = luaEvent("vhlua.hello", &at, 5000, &hello);
    snprintf(d, sizeof(d), "on_unload %s, then %s", unloaded ? why.c_str() : "none", again ? hello.c_str() : "no load");
    check("lua: an edited mod reloads under ViceLua, vh.on_unload first", unloaded && why == "reload" && again && hello == "loads 2", d);
}

// L3: VISE's Luau scripts under ViceLuau.asi. Run with ViceLuau.asi beside (-Asi) and, in the mods folder (-Extra),
// scripts\vh-luautest.luau (tests/luaumods). The script reports each check as a "vhluau.check" event, and draws for
// one overlay picture.
void selftestLuau() {
    const bool vu = GetModuleHandleW(L"ViceLuau.asi") != nullptr;
    check("luau: ViceLuau.asi is loaded", vu, vu ? "yes" : "no ViceLuau.asi");
    for (const char* n : {"vhluau.check", "vhluau.ready"})
        eventSubscribe(g_module, n, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t at = 0;
    eventEmit("vhluau.start", "{}");
    const bool ready = luaEvent("vhluau.ready", &at, 30000);
    int checks = 0;
    for (auto& [name, text] : g_luaEvents) {
        if (name != "vhluau.check") continue;
        const size_t a = text.find('\t'), b = text.find('\t', a == std::string::npos ? 0 : a + 1);
        if (a == std::string::npos || b == std::string::npos) continue;
        checks++;
        check(text.substr(a + 1, b - a - 1).c_str(), text.substr(0, a) == "1", text.substr(b + 1).c_str());
    }
    char d[96];
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("luau: the test script answered under ViceLuau (scripts\\vh-luautest.luau)", ready && checks == 9, d);
    eventEmit("vhluau.draw", "{}");
    pump(1500);
    shot("luau-draw", "overlay", [] { WAIT(0); });
    eventEmit("vhluau.nodraw", "{}");
    pump(500);
}

// The player's nofilter.luau (keiranross/nofilter, not in this repo) in ViceLuau's scripts\, as the run puts it there:
// by default it holds the vignette's 11 time-cycle values and the colour filter's 2 at their neutral values, through
// VISE::_SET_TIMECYCLE_VAR_OVERRIDE on timecycleVarSet. Read back from the game with timecycleVarGet: no picture.
void selftestNofilter() {
    const bool vu = GetModuleHandleW(L"ViceLuau.asi") != nullptr;
    check("nofilter: ViceLuau.asi is loaded", vu, vu ? "yes" : "no ViceLuau.asi");
    if (lacks("timecycleVarGet")) return check("nofilter: this ViceHook has timecycleVarGet", false, "an older ViceHook.dll");
    const char* kSaid[] = {"Luau nofilter: nofilter: vignette off: 11 of 11 values held",
                           "Luau nofilter: nofilter: colour_filter off: 2 of 2 values held"};
    std::string log;
    for (int i = 0; i < 40; i++, pump(500)) {
        log = logSinceLoad();
        if (log.find(kSaid[0]) != std::string::npos && log.find(kSaid[1]) != std::string::npos) break;
    }
    const bool said = log.find(kSaid[0]) != std::string::npos && log.find(kSaid[1]) != std::string::npos;
    const size_t at = log.find("Luau nofilter:");
    check("nofilter: it runs and says it holds the vignette's 11 values and the colour filter's 2", said,
          at == std::string::npos ? "no line from nofilter" : log.substr(at, log.find('\n', at) - at).c_str());
    static const struct { const char* name; float value; } kHeld[] = {
        {"postfx_vignette_intensity", 0},       {"postfx_grad_top_col_mult", 1},        {"postfx_grad_middle_col_mult", 1},
        {"postfx_grad_bottom_col_mult", 1},     {"postfx_grad_top_dynamic_mult", 0},    {"postfx_grad_middle_dynamic_mult", 0},
        {"postfx_grad_bot_dynamic_mult", 0},    {"postfx_grad_left_dynamic_mult", 0},   {"postfx_grad_center_dynamic_mult", 0},
        {"postfx_grad_right_dynamic_mult", 0},  {"postfx_grad_dynamic_contrast_heuristic_enable", 0},
        {"color_temperature_target", 0},        {"color_temperature_tint", 0}};
    pump(1000);  // a frame with the values held
    int same = 0;
    std::string d;
    for (auto& h : kHeld) {
        float v = NAN;
        const BOOL ok = timecycleVarGet(joaat(h.name), &v);
        if (ok && fabsf(v - h.value) < 0.001f) {
            same++;
            continue;
        }
        char b[96];
        snprintf(b, sizeof(b), "%s%s %s", d.empty() ? "" : ", ", h.name, ok ? std::to_string(v).c_str() : "unread");
        d += b;
    }
    char sum[64];
    snprintf(sum, sizeof(sum), "%d of 13 at the neutral value", same);
    check("nofilter: each value it holds reads back from the game at its neutral value", same == 13, d.empty() ? sum : d.c_str());
    log = logSinceLoad();  // its report comes 2 s after it starts
    const size_t had = log.find("Luau nofilter: nofilter: the game had: ");
    if (had != std::string::npos) stInfo("nofilter: its report", log.substr(had, log.find('\n', had) - had).c_str());
}

// ---- part "pause": B12, a row of a plugin's own in the game's pause menu. The pause menu holds the scripts, so the run
// script drives it (selftest: pausedrive): pad Start opens it, Down until the game gives the row the focus, A opens the
// row's page (the game's alert page) and runs its callback, A on Back closes it, B closes the menu (a Start after it would open it again, and the scripts stay held). After each
// step it asks ViceHook for the row's state on the control pipe (PAUSEROW) and writes the lines to shots\NAME.txt.
int g_pauseCalls;
void pauseRowCb(int, void*) { g_pauseCalls++; }
int addPauseRow() { return pauseRowAdd("ViceHook test row", "A page from a plugin's row in the pause menu.", pauseRowCb, nullptr); }
void selftestPause() {
    char d[600];
    g_pauseCalls = 0;
    const int id = addPauseRow();
    VhPauseRowInfo in{};
    pauseRowInfo(id, &in);
    snprintf(d, sizeof(d), "pauseRowAdd id %d; ready %d", id, in.ready);
    check("B12: pauseRowAdd takes a row and its hooks are ready", id > 0 && in.ready, d);
    if (!id || !in.ready) return;
    // The drive presses Start: not while the game's intro camera still runs (a boot on a slower PC showed the city from above, and no menu came).
    int waited = 0;
    while (waited < 60000 && !(CAM::IS_GAMEPLAY_CAM_RENDERING() && CAM::IS_SCREEN_FADED_IN())) WAIT(250), waited += 250;
    WAIT(2000);
    snprintf(d, sizeof(d), "the gameplay camera rendered and the screen faded in after %d ms%s", waited, waited >= 60000 ? " (gave up waiting)" : "");
    stInfo("B12: the world before the drive", d);
    const std::string name = "pausedrive-1";
    logLine(("selftest: pausedrive " + name + " " + std::to_string(id)).c_str());
    const std::wstring dir = besideMe(L"shots\\"), done = dir + L"pausedrive-1.done", txt = dir + L"pausedrive-1.txt";
    bool answered = false;
    for (ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end && !answered;) WAIT(200), answered = DeleteFileW(done.c_str()) != 0;
    bool ok = false;
    const std::string lines = answered ? readFileText(txt, &ok) : "";
    auto stepHas = [&](const char* step, const char* want) {
        const size_t at = lines.find(std::string(step) + " ->");
        if (at == std::string::npos) return false;
        const size_t eol = lines.find('\n', at);
        return lines.substr(at, eol == std::string::npos ? std::string::npos : eol - at).find(want) != std::string::npos;
    };
    std::string flat = lines;
    for (char& c : flat) if (c == '\r' || c == '\n') c = ' ';
    snprintf(d, sizeof(d), "%s", answered ? flat.substr(0, 560).c_str() : "the run script never answered (no pausedrive in it?)");
    check("B12: the row is in the pause menu's list the game built", stepHas("START", "list 1"), d);
    check("B12: Down reaches the row (the game tells it it has the focus)", lines.find("focus 1") != std::string::npos, d);
    snprintf(d + strlen(d), sizeof(d) - strlen(d), "; callback ran %d time(s)", g_pauseCalls);
    // at least once: a stray accept reaching the game now and then (seen on homePC, every 10 s) can pick the row again before this is read
    check("B12: A on the row opens its page and runs its callback", stepHas("A on the row", "page 1") && g_pauseCalls >= 1, d);
    check("B12: A on Back closes the page", stepHas("A on Back", "page 0"), d);
    check("B12: pauseRowRemove takes the row out", pauseRowRemove(id) && !pauseRowInfo(id, &in), "removed");
}

// ---- part "pausepass": a row whose callback calls pauseRowPass for the pick it runs for. The same drive as "pause" (START, Down to the
// row, A), but the press goes on to the game: no page of ours opens (page 0), the callback ran, and the game's own action for the Settings row it
// was copied from runs, so the run script's picture "pause-page" shows the Settings screen. The drive's A on Back then lands in that screen; the part
// ends with the game closed by the run script, so nothing is checked after it.
int g_passCalls;
void pausePassCb(int id, void*) {
    g_passCalls++;
    pauseRowPass(id, TRUE);  // for this very pick
}
void selftestPausePass() {
    char d[600];
    g_passCalls = 0;
    const int id = pauseRowAdd("ViceHook pass row", "This page must not open.", pausePassCb, nullptr);
    VhPauseRowInfo in{};
    pauseRowInfo(id, &in);
    snprintf(d, sizeof(d), "pauseRowAdd id %d; ready %d", id, in.ready);
    check("pausepass: pauseRowAdd takes a row and its hooks are ready", id > 0 && in.ready, d);
    if (!id || !in.ready) return;
    check("pausepass: pauseRowPass takes the row's id and refuses another", pauseRowPass(id, FALSE) && !pauseRowPass(id + 1000, TRUE) && !pauseRowPass(0, TRUE), "an id of a row: TRUE; others: FALSE");
    int waited = 0;
    while (waited < 60000 && !(CAM::IS_GAMEPLAY_CAM_RENDERING() && CAM::IS_SCREEN_FADED_IN())) WAIT(250), waited += 250;
    WAIT(2000);
    logLine(("selftest: pausedrive pausedrive-1 " + std::to_string(id)).c_str());
    const std::wstring dir = besideMe(L"shots\\"), done = dir + L"pausedrive-1.done", txt = dir + L"pausedrive-1.txt";
    bool answered = false;
    for (ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end && !answered;) WAIT(200), answered = DeleteFileW(done.c_str()) != 0;
    bool ok = false;
    const std::string lines = answered ? readFileText(txt, &ok) : "";
    auto stepLine = [&](const char* step) {
        const size_t at = lines.find(std::string(step) + " ->");
        if (at == std::string::npos) return std::string();
        const size_t eol = lines.find('\n', at);
        return lines.substr(at, eol == std::string::npos ? std::string::npos : eol - at);
    };
    const std::string pick = stepLine("A on the row");
    std::string flat = lines;
    for (char& c : flat) if (c == '\r' || c == '\n') c = ' ';
    snprintf(d, sizeof(d), "%s; callback ran %d time(s)", answered ? flat.substr(0, 520).c_str() : "the run script never answered (no pausedrive in it?)", g_passCalls);
    check("pausepass: A on the row runs the callback and the press goes on: no page of ours", g_passCalls >= 1 && pick.find("opened ") != std::string::npos && pick.find("opened 0") == std::string::npos && pick.find("page 0") != std::string::npos, d);
    pauseRowRemove(id);
}

// ---- part "settingstab": B12, a tab of a plugin in the Settings screen (settingsSectionAdd). The screen opens from a pause row that passes its
// pick on (as in the part "pausepass"), and the pause menu holds the scripts, so a thread of this part does the driving through the run script's
// pipeask: START, Down to the row, A (the Settings screen opens), RB through every tab (the stock ones, then ours) while the console line
// "settingstab" says which tab is current, one picture, B out of Settings and B out of the pause menu. Nothing here is checked while paused: the
// thread keeps what it saw, and the script thread reads it when the game is running again.
struct TabDrive {
    int builtBefore = 0, sections = 0, added = 0, tabs = 0, wrapTo = -9, afterPicture = -9, rowBuilds = -1, rowsMade = -1, rowsPlain = -1, picksBefore = -1, picks = -1, lastPick = -9,
        luaPicks = -1, lbTo = -9;
    bool lua = false;  // the Lua mod took a tab: it is the last, ours the one before
    std::vector<int> walk;  // the current tab at the start and after each RB
    bool opened = false, pictured = false, closed = false, finished = false;
    std::string backed, closing;
};
TabDrive g_tabDrive;
std::atomic<bool> g_tabScriptBack;  // the script thread runs again: the pause menu is closed
std::atomic<int> g_setRowCalls, g_setRowLastId;  // settingsRowAdd's FN, on the game's UI thread
void setRowCb(int id, void*) { g_setRowCalls++, g_setRowLastId = id; }
std::atomic<int> g_tabAsk;
std::string askFrom(const std::string& line) {  // another thread than the script's: Sleep, never WAIT
    char name[32];
    snprintf(name, sizeof(name), "stab-%d", ++g_tabAsk);
    logLine((std::string("selftest: pipeask ") + name + " " + line).c_str());
    const std::wstring dir = besideMe(L"shots\\"), n(name, name + strlen(name));
    for (ULONGLONG end = GetTickCount64() + 15000; GetTickCount64() < end; Sleep(100))
        if (DeleteFileW((dir + n + L".done").c_str())) {
            bool ok = false;
            std::string r = readFileText(dir + n + L".txt", &ok);
            while (!r.empty() && (r.back() == '\n' || r.back() == '\r' || r.back() == ' ')) r.pop_back();
            return r;
        }
    return "";
}
int numAfter(const std::string& s, const char* key, int none) {
    const size_t at = s.find(std::string(key) + " ");
    if (at == std::string::npos) return none;
    return atoi(s.c_str() + at + strlen(key) + 1);
}
bool focusOnRow(const std::string& s) {
    for (size_t at = s.find("focus 1"); at != std::string::npos; at = s.find("focus 1", at + 1))
        if (at + 7 >= s.size() || !isdigit(static_cast<unsigned char>(s[at + 7]))) return true;
    return false;
}
void tabDriveThread(int rowId) {
    TabDrive& d = g_tabDrive;
    const std::string row = "pauserow " + std::to_string(rowId);
    askFrom("pad CONNECT");
    Sleep(2500);
    std::string a;
    for (int t = 1; t <= 3; t++) {  // the first press after CONNECT can come before the game polls the slot
        askFrom("pad START");
        Sleep(3000);
        a = askFrom(row);
        if (a.find("list 1") != std::string::npos) break;
    }
    int lastRg = numAfter(a, "rowgains", -1), stuck = 0, backs = 0;
    for (int i = 0; i < 30 && !focusOnRow(a); i++) {  // the pause menu opens on the page it was left on: B goes back when Down moves no row
        askFrom("pad DOWN");
        Sleep(500);
        a = askFrom(row);
        const int rg = numAfter(a, "rowgains", -1);
        stuck = rg == lastRg ? stuck + 1 : 0, lastRg = rg;
        if (stuck >= 2 && backs < 3) askFrom("pad B"), Sleep(800), backs++, stuck = 0;
    }
    d.builtBefore = numAfter(askFrom("settingstab"), "built", 0);
    askFrom("pad A");
    for (int i = 0; i < 40 && !d.opened; i++) {  // the Settings screen builds its tabs when it opens
        Sleep(200);
        d.opened = numAfter(askFrom("settingstab"), "built", 0) > d.builtBefore;
    }
    if (d.opened) {
        Sleep(1500);
        a = askFrom("settingstab");
        d.sections = numAfter(a, "sections", -1), d.added = numAfter(a, "added", -1), d.tabs = numAfter(a, "tabs", -1);
        d.walk.push_back(numAfter(a, "current", -9));
        for (int i = 0; i < d.tabs - 1 && i < 12; i++) {  // RB through every tab to the last, which is ours
            askFrom("pad RB");
            Sleep(900);
            d.walk.push_back(numAfter(askFrom("settingstab"), "current", -9));
        }
        Sleep(1500);  // on our tab: the game must keep running
        a = askFrom("settingstab");
        d.rowBuilds = numAfter(a, "rowbuilds", -1), d.rowsMade = numAfter(a, "rowsmade", -1),
        d.rowsPlain = numAfter(a, "rowsplain", -1), d.picksBefore = numAfter(a, "rowpicks", -1);
        askFrom("pad A");  // on the last tab's row, which has the focus: the Lua mod's when it took a tab, else ours
        Sleep(900);
        a = askFrom("settingstab");
        d.picks = numAfter(a, "rowpicks", -1), d.lastPick = numAfter(a, "lastpick", -9);
        if (d.lua) {
            d.luaPicks = d.picks;
            askFrom("pad LB");  // back to our tab, and A on our row
            Sleep(900);
            d.lbTo = numAfter(askFrom("settingstab"), "current", -9);
            askFrom("pad A");
            Sleep(900);
            a = askFrom("settingstab");
            d.picks = numAfter(a, "rowpicks", -1), d.lastPick = numAfter(a, "lastpick", -9);
            askFrom("pad RB");  // to the last tab again
            Sleep(900);
        }
        askFrom("pad RB");  // one more: it either wraps to the first tab or stays
        Sleep(900);
        d.wrapTo = numAfter(askFrom("settingstab"), "current", -9);
        if (GetFileAttributesW(besideMe(L"shots\\.on").c_str()) != INVALID_FILE_ATTRIBUTES) {
            // the run script taps LB before a window picture: from the first tab that wraps to the last, which is ours
            logLine("selftest: picture settingstab-strip window");
            const std::wstring done = besideMe(L"shots\\settingstab-strip.done");
            for (ULONGLONG end = GetTickCount64() + 20000; GetTickCount64() < end && !d.pictured; Sleep(100)) d.pictured = DeleteFileW(done.c_str()) != 0;
        }
        d.afterPicture = numAfter(askFrom("settingstab"), "current", -9);
    }
    askFrom("pad B");  // out of Settings, to the pause menu
    Sleep(1500);
    d.backed = askFrom(row);
    askFrom("pad B");  // out of the pause menu
    Sleep(2000);
    d.closing = askFrom(row);
    d.closed = !d.closing.empty();
    for (int k = 0; k < 5 && !g_tabScriptBack; k++) {  // a stray accept can leave the pause menu open: B every 3 s until the part runs again
        Sleep(3000);
        if (!g_tabScriptBack) askFrom("pad B");
    }
    d.finished = true;
}
void selftestSettingsTab() {
    char dt[700];
    check("settingstab: getHookFeature knows settingsSectionAdd and settingsSectionRemove", getHookFeature("settingsSectionAdd") == 1 && getHookFeature("settingsSectionRemove") == 1,
          "both 1 on a supported build");
    const std::string longLabel(64, 'x');
    check("settingstab: an empty label and a label of 64 bytes are refused", settingsSectionAdd("") == 0 && settingsSectionAdd(longLabel.c_str()) == 0 && settingsSectionAdd(nullptr) == 0,
          "all three refused");
    const int id = settingsSectionAdd("ViceHook tab");
    snprintf(dt, sizeof(dt), "settingsSectionAdd id %d", id);
    check("settingstab: settingsSectionAdd takes a tab", id > 0, dt);
    int fill[8], more = 0;
    for (int i = 0; i < 8; i++) fill[i] = settingsSectionAdd("Filler"), more += fill[i] > 0;
    check("settingstab: the screen takes 4 tabs of plugins and refuses a fifth", more == 3, (std::to_string(more) + " more taken, 3 expected").c_str());
    for (int i = 0; i < 8; i++)
        if (fill[i] > 0) settingsSectionRemove(fill[i]);
    check("settingstab: settingsSectionRemove takes a tab out once, and refuses another id", settingsSectionRemove(id + 1000) == FALSE && settingsSectionRemove(0) == FALSE,
          "a made-up id and 0 refused");
    check("settingstab: getHookFeature knows settingsRowAdd and settingsRowRemove", getHookFeature("settingsRowAdd") == 1 && getHookFeature("settingsRowRemove") == 1,
          "both 1 on a supported build");
    check("settingstab: settingsRowAdd refuses an empty label, a label of 64 bytes and a tab that isn't there",
          settingsRowAdd(id, "", setRowCb, nullptr) == 0 && settingsRowAdd(id, longLabel.c_str(), setRowCb, nullptr) == 0 &&
              settingsRowAdd(id, nullptr, setRowCb, nullptr) == 0 && settingsRowAdd(id + 1000, "x", setRowCb, nullptr) == 0 && settingsRowAdd(0, "x", setRowCb, nullptr) == 0,
          "all five refused");
    const int gone = settingsSectionAdd("Gone"), goneRow = gone ? settingsRowAdd(gone, "Gone row", setRowCb, nullptr) : 0;
    settingsSectionRemove(gone);
    snprintf(dt, sizeof(dt), "tab %d, its row %d", gone, goneRow);
    check("settingstab: a tab taken out takes its rows with it", gone > 0 && goneRow > 0 && settingsRowRemove(goneRow) == FALSE, dt);
    const int setRow = settingsRowAdd(id, "ViceHook row", setRowCb, nullptr);
    snprintf(dt, sizeof(dt), "settingsRowAdd id %d", setRow);
    check("settingstab: settingsRowAdd takes a row on our tab", setRow > 0, dt);
    g_setRowCalls = 0, g_setRowLastId = 0;
    // With ViceLua.asi and scripts\vh-fields (tests/luamods) beside it, the Lua mod adds a tab and a row of its own too.
    const bool lua = GetModuleHandleW(L"ViceLua.asi") && GetFileAttributesW(besideMe(L"scripts\\vh-fields\\main.lua").c_str()) != INVALID_FILE_ATTRIBUTES;
    int luaTab = 0, luaRow = 0;
    size_t luaAt = g_luaEvents.size();
    if (lua) {
        for (const char* ev : {"vhfields.setrow.ready", "vhfields.setrow.picked", "mod_loaded"})
            eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
        luaAt = g_luaEvents.size();
        eventEmit("vhfields.setrow", "{}");
        std::string got;
        if (luaEvent("vhfields.setrow.ready", &luaAt, 15000, &got)) luaTab = atoi(got.c_str()), luaRow = atoi(got.c_str() + std::min(got.size(), got.find('\t') + 1));
        snprintf(dt, sizeof(dt), "the mod said: %s", got.c_str());
        check("settingstab: B12 lua: vh.settings_tab_add and vh.settings_row_add take the mod's tab and row", luaTab > 0 && luaRow > 0, dt);
    } else stInfo("settingstab lua", "no ViceLua.asi and scripts\\vh-fields: the Lua checks were not run");
    const int rowId = pauseRowAdd("ViceHook pass row", "This page must not open.", pausePassCb, nullptr);
    g_passCalls = 0;
    VhPauseRowInfo in{};
    pauseRowInfo(rowId, &in);
    snprintf(dt, sizeof(dt), "pauseRowAdd id %d; ready %d", rowId, in.ready);
    check("settingstab: the pass row for the drive is in and the pause hooks are ready", rowId > 0 && in.ready, dt);
    if (!id || !rowId || !in.ready) return;
    int waited = 0;
    while (waited < 60000 && !(CAM::IS_GAMEPLAY_CAM_RENDERING() && CAM::IS_SCREEN_FADED_IN())) WAIT(250), waited += 250;
    WAIT(2000);
    g_tabDrive = TabDrive{};
    g_tabDrive.lua = luaTab > 0 && luaRow > 0;
    g_tabScriptBack = false;
    std::thread drive(tabDriveThread, rowId);
    bool stalled = false, resumed = false;
    ULONGLONG last = GetTickCount64();
    for (ULONGLONG end = last + 180000; GetTickCount64() < end; WAIT(100)) {
        const ULONGLONG now = GetTickCount64();
        if (now - last > 1500) stalled = true;  // the pause menu held the scripts
        else if (stalled && !resumed) resumed = g_tabScriptBack = true;  // and they run again
        last = now;
        if (g_tabDrive.finished) break;
    }
    g_tabScriptBack = true;  // lets the thread end
    if (g_tabDrive.finished) drive.join();
    else drive.detach();
    const TabDrive& d = g_tabDrive;
    std::string walk;
    for (int c : d.walk) walk += (walk.empty() ? "" : " ") + std::to_string(c);
    snprintf(dt, sizeof(dt), "opened %d, builds before %d, sections %d, added %d, tabs %d, walk [%s], one RB more -> %d, after the picture %d (taken %d)", d.opened, d.builtBefore, d.sections,
             d.added, d.tabs, walk.c_str(), d.wrapTo, d.afterPicture, d.pictured);
    check("settingstab: A on the row (its pick goes on to the game) opens the Settings screen, and it builds its tabs again", d.opened && g_passCalls >= 1, dt);
    check("settingstab: our tab is in the screen's list: one section (two with the Lua mod's), at least one tab added, at least 8 tabs (the stock ones and ours)",
          d.sections == (d.lua ? 2 : 1) && d.added >= 1 && d.tabs >= 8, dt);
    bool inOrder = d.walk.size() >= 2 && d.tabs > 0 && static_cast<int>(d.walk.size()) == d.tabs;
    for (size_t i = 1; i < d.walk.size(); i++) inOrder = inOrder && d.walk[i] == d.walk[i - 1] + 1;
    inOrder = inOrder && !d.walk.empty() && d.walk.back() == d.tabs - 1;
    check("settingstab: RB goes through every tab in turn, each stock tab and then ours (one more each time, the last is the tab count minus 1)", inOrder, dt);
    snprintf(dt, sizeof(dt), "on our tab: row builds %d, rows made %d, made plain %d", d.rowBuilds, d.rowsMade, d.rowsPlain);
    check("settingstab: the game made the rows of each tab it showed, and our tab got the row of settingsRowAdd, the game says it shows, and it was made plain (no controller picture; the picture shows whether it is drawn)",
          d.rowBuilds >= d.tabs - 1 && d.rowsMade >= 1 && d.rowsPlain >= 1, dt);
    snprintf(dt, sizeof(dt), "picks before A %d, after the Lua tab's A %d, LB to tab %d, after our A %d, slot %d; FN ran %d time(s), last with id %d (row %d)",
             d.picksBefore, d.luaPicks, d.lbTo, d.picks, d.lastPick, g_setRowCalls.load(), g_setRowLastId.load(), setRow);
    check("settingstab: A on our row comes to ViceHook and not to the game, and runs the row's FN once with its id",
          d.picksBefore >= 0 && d.picks == d.picksBefore + (d.lua ? 2 : 1) && d.lastPick >= 0 && d.lastPick < 16 && g_setRowCalls == 1 &&
              g_setRowLastId == setRow && (!d.lua || (d.luaPicks == d.picksBefore + 1 && d.lbTo == d.tabs - 2)),
          dt);
    snprintf(dt, sizeof(dt), "after B out of Settings: %s; after B out of the pause menu: %s", d.backed.substr(0, 160).c_str(), d.closing.substr(0, 160).c_str());
    check("settingstab: B out of Settings and B out of the pause menu leave a game that answers and runs the scripts again", d.closed && !d.backed.empty() && resumed, dt);
    if (d.lua) {
        std::string got, second;
        const bool picked = luaEvent("vhfields.setrow.picked", &luaAt, 10000, &got);
        const bool again = luaEvent("vhfields.setrow.picked", &luaAt, 2000, &second);
        snprintf(dt, sizeof(dt), "picked %d (%s), a second pick %d (%s), row %d", picked, got.c_str(), again, second.c_str(), luaRow);
        check("settingstab: B12 lua: A on the mod's row ran its fn once, on the mod's tick, with the row's id",
              picked && !again && atoi(got.c_str()) == luaRow && got.substr(got.find('\t') + 1) == "1", dt);
        // A .lua file more in the mod's folder makes the host reload the mod, which takes its tab and row out
        const std::wstring stamp = besideMe(L"scripts\\vh-fields\\reload_stamp.lua");
        size_t at = g_luaEvents.size();
        if (FILE* f = _wfopen(stamp.c_str(), L"wb")) fputs("-- written by ViceHookTest's settingstab part to make the host reload this mod\n", f), fclose(f);
        const bool reloaded = luaEvent("mod_loaded", &at, 15000);
        DeleteFileW(stamp.c_str());
        const BOOL rowLeft = settingsRowRemove(luaRow), tabLeft = settingsSectionRemove(luaTab);
        snprintf(dt, sizeof(dt), "reloaded %d; the mod's row was still there %d, its tab %d", reloaded, rowLeft, tabLeft);
        check("settingstab: B12 lua: the mod's reload takes its row and tab out", reloaded && !rowLeft && !tabLeft, dt);
    }
    check("settingstab: settingsRowRemove takes the row out, once", settingsRowRemove(setRow) == TRUE && settingsRowRemove(setRow) == FALSE, "removed, then refused");
    check("settingstab: settingsSectionRemove takes the tab out, once", settingsSectionRemove(id) == TRUE && settingsSectionRemove(id) == FALSE, "removed, then refused");
    pauseRowRemove(rowId);
}

// ---- part "animscene": W8, an anim scene through the animScene exports. The player is moved to the gym's squat rack (the squat
// scene's own origin; the game can put him back early in a run, so he is moved until he has stayed 10 s), the stock squat scene
// is made there, each kind of variable goes in and reads back, the scene starts and the player is walked in as "ped". In its
// state CEF7197E the squat scene leaves for EF5A0AD3 when both E130BA46 and 4E4E1316 are true (the .zas): the part sets them
// and waits for the move. Then the scene is released. With ViceLua.asi and scripts\vh-fields beside it, the Lua mod does the
// same through vh.anim_scene ("vhfields.scene").
void selftestAnimScene() {
    char d[500];
    check("animscene: getHookFeature knows animSceneMake and animSceneSet", getHookFeature("animSceneMake") == 1 && getHookFeature("animSceneSet") == 1,
          "both 1 on a supported build");
    double v = 0;
    check("animscene: a scene that isn't there is refused", animSceneState(9999, nullptr) == -1 && !animSceneSet(9999, 1, VH_SCENE_BOOL, 1) &&
                                                                  !animSceneGet(9999, 1, VH_SCENE_BOOL, &v) && !animSceneRelease(9999) && animSceneList(nullptr, -1) == -1,
          "state -1, set, get and release FALSE, a negative cap -1");
    const Ped p = me();
    Vector3 o;
    o.x = 1439.715f, o.y = 1747.925f, o.z = 4.731f;
    int stayed = 0, moves = 0;
    for (int i = 0; i < 180 && stayed < 20; i++) {
        const Vector3 c = ENTITY::GET_ENTITY_COORDS(p, TRUE);
        const float dx = c.x - o.x, dy = c.y - o.y;
        if (dx * dx + dy * dy < 4.f) stayed++;
        else stayed = 0, moves++, ENTITY::SET_ENTITY_COORDS(p, o, FALSE, FALSE, FALSE, FALSE, -1.f), ENTITY::SET_ENTITY_HEADING(p, 0.f);
        WAIT(500);
    }
    snprintf(d, sizeof(d), "moved %d times, stayed %d of 20 half seconds", moves, stayed);
    check("animscene: the player stands at the squat rack", stayed >= 20, d);
    const int id = animSceneMake(0x85707E08 /* scripted@activities@gym@squat */, nullptr);
    int ids[16] = {}, n = animSceneList(ids, 16);
    bool listed = false;
    for (int i = 0; i < n && i < 16; i++) listed = listed || ids[i] == id;
    snprintf(d, sizeof(d), "id %d, listed %d of %d", id, listed, n);
    check("animscene: animSceneMake makes the squat scene and animSceneList has it", id > 0 && listed, d);
    if (id <= 0) return;
    int st = 0;
    for (int i = 0; i < 300 && !((st = animSceneState(id, nullptr)) & 1); i++) WAIT(0);
    const BOOL sb = animSceneSet(id, 0x5648A001, VH_SCENE_BOOL, 1), si = animSceneSet(id, 0x5648A002, VH_SCENE_INT, 7),
               sf = animSceneSet(id, 0x5648A003, VH_SCENE_FLOAT, 2.5), sh = animSceneSet(id, 0x5648A004, VH_SCENE_HASH, 0xA2D62A1D);
    WAIT(0);
    double gb = -1, gi = -1, gf = -1, gh = -1;
    animSceneGet(id, 0x5648A001, VH_SCENE_BOOL, &gb), animSceneGet(id, 0x5648A002, VH_SCENE_INT, &gi), animSceneGet(id, 0x5648A003, VH_SCENE_FLOAT, &gf),
        animSceneGet(id, 0x5648A004, VH_SCENE_HASH, &gh);
    snprintf(d, sizeof(d), "state bits %d; set %d %d %d %d; read %.0f %.0f %.2f %.0f", st, sb, si, sf, sh, gb, gi, gf, gh);
    check("animscene: the scene loads, and a bool, an int, a float and a hash variable read back what was set",
          (st & 1) && sb && si && sf && sh && gb == 1 && gi == 7 && gf == 2.5 && gh == static_cast<double>(0xA2D62A1Du) && !animSceneSet(id, 1, 9, 1), d);
    const BOOL started = animSceneStart(id);
    for (int i = 0; i < 300 && !((st = animSceneState(id, nullptr)) & 4); i++) WAIT(0);
    const BOOL entered = animSceneEnter(id, p, 0x34D90761 /* ped */);
    snprintf(d, sizeof(d), "start %d, state bits %d, enter %d", started, st, entered);
    check("animscene: animSceneStart plays it, its state says started and playing, and animSceneEnter walks the player in", started && (st & 6) == 6 && entered, d);
    uint32_t now = 0, seen[8] = {};
    int nSeen = 0;
    for (int i = 0; i < 1500 && now != 0xCEF7197E; i++) {  // about 50 s
        animSceneState(id, &now);
        if (now && (!nSeen || seen[nSeen - 1] != now) && nSeen < 8) seen[nSeen++] = now;
        WAIT(0);
    }
    animSceneSet(id, 0xE130BA46, VH_SCENE_BOOL, 1), animSceneSet(id, 0x4E4E1316, VH_SCENE_BOOL, 1);
    uint32_t after = 0;
    int frames = 0;
    for (; frames < 150 && after != 0xEF5A0AD3; frames++) animSceneState(id, &after), WAIT(0);
    std::string states;
    for (int i = 0; i < nSeen; i++) states += (i ? " " : "") + std::to_string(seen[i]);
    snprintf(d, sizeof(d), "states seen %s (hex: %08X ... %08X); after the two bools %08X in %d frames", states.c_str(), nSeen ? seen[0] : 0, now, after, frames);
    check("animscene: in state CEF7197E, E130BA46 and 4E4E1316 set true move the scene to EF5A0AD3 (its own transition)", now == 0xCEF7197E && after == 0xEF5A0AD3, d);
    const BOOL r1 = animSceneRelease(id), r2 = animSceneRelease(id);
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    snprintf(d, sizeof(d), "release %d then %d; state after %d", r1, r2, animSceneState(id, nullptr));
    check("animscene: animSceneRelease lets the scene go once", r1 && !r2 && animSceneState(id, nullptr) == -1, d);

    if (!GetModuleHandleW(L"ViceLua.asi") || GetFileAttributesW(besideMe(L"scripts\\vh-fields\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)
        return stInfo("animscene lua", "no ViceLua.asi and scripts\\vh-fields: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.sceneready", "vhfields.wardrobeready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    {  // B54's wardrobe from Lua (vh.wardrobe) against wardrobeItems, in the same run
        uint32_t keys[512] = {};
        const int n = wardrobeItems(me(), keys, 512);
        char want[64] = "";
        if (n > 0 && n <= 512) snprintf(want, sizeof(want), "%d %u %u", n, keys[0], keys[n - 1]);
        size_t wat = g_luaEvents.size();
        std::string got;
        eventEmit("vhfields.wardrobe", "{}");
        const bool said = luaEvent("vhfields.wardrobeready", &wat, 10000, &got);
        snprintf(d, sizeof(d), "wardrobeItems: %d (%s); Lua said: %s", n, want, said ? got.c_str() : "nothing");
        check("animscene: B54 lua: vh.wardrobe lists the same items as wardrobeItems (count, first and last key)", n > 0 && said && got == want, d);
    }
    size_t at = g_luaEvents.size(), from = at;
    eventEmit("vhfields.scene", "{}");
    const bool ready = luaEvent("vhfields.sceneready", &at, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos || text.find("W8 lua") == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("animscene: the Lua mod made a scene and set and read its variables under ViceLua (scripts\\vh-fields)", ready && checks == 5, d);
}

// ---- part "alert": B12, the game's alert pages for plugins (alertOpen). Every check that needs no pad: the limits, a page the
// game holds, update, close, and a table of 8. A press is driven by the run script and by hand (tools/live.ps1), not by this part.
void selftestAlert() {
    char d[200];
    const std::string longBody(4096, 'x');
    check("alert: an empty heading or body, a body of 4096 bytes, 5 buttons and an empty button line are refused",
          alertOpen("", "Body", nullptr) == 0 && alertOpen("H", "", nullptr) == 0 && alertOpen("H", longBody.c_str(), nullptr) == 0 &&
              alertOpen("H", "B", "1\n2\n3\n4\n5") == 0 && alertOpen("H", "B", "a\n\nb") == 0,
          "all five refused");
    const int id = alertOpen("ViceHook test page", "A page from a plugin.\nA second line.", "Yes\nNo\nMaybe");
    snprintf(d, sizeof(d), "alertOpen id %d, state %d", id, id > 0 ? alertState(id) : -9);
    check("alert: alertOpen takes a page and the game holds it", id > 0 && (alertState(id) & 1) == 1, d);
    pump(1500);
    snprintf(d, sizeof(d), "poll %d, state %d", alertPoll(id), alertState(id));
    check("alert: after a moment alertPoll says no press and the page is still held", alertPoll(id) == 0 && alertState(id) == 1, d);
    check("alert: alertUpdate changes the text and refuses an empty one", alertUpdate(id, nullptr, "New text.", nullptr) && !alertUpdate(id, nullptr, "", nullptr), "updated");
    pump(1000);
    check("alert: alertClose takes the page out, once, and its id is gone", alertClose(id) && !alertClose(id) && alertState(id) == -1 && alertPoll(id) == -1, "closed");
    int ids[8] = {};
    int got = 0;
    for (int i = 0; i < 8; i++) {
        char h[32];
        snprintf(h, sizeof(h), "Page %d", i + 1);
        ids[i] = alertOpen(h, "One of eight.", nullptr);
        got += ids[i] > 0;
    }
    const int ninth = alertOpen("Page 9", "Too many.", nullptr);
    snprintf(d, sizeof(d), "%d of 8 opened, the ninth gave %d", got, ninth);
    check("alert: 8 pages can be open at once and a ninth is refused", got == 8 && ninth == 0, d);
    pump(1000);
    bool closed = true;
    for (int i = 0; i < 8; i++) closed &= ids[i] > 0 && alertClose(ids[i]) && alertState(ids[i]) == -1;
    check("alert: all 8 close", closed, "closed");
}

// ---- part "alertpress": which slot a press on an alert page gives. A page of four buttons; the run script presses pad A, B, X, Y and the
// others one at a time (selftest: alertdrive), each press closes the page, the part reads the slot with alertPoll and shows the page again.
// The game's UI sometimes takes a stray accept every 10 s (seen in b12u too), which reads as slot 1 now and then: the check is on the order
// in which the slots first show.
void selftestAlertPress() {
    char d[200];
    int waited = 0;
    while (waited < 60000 && !(CAM::IS_GAMEPLAY_CAM_RENDERING() && CAM::IS_SCREEN_FADED_IN())) WAIT(250), waited += 250;
    WAIT(2000);
    const int id = alertOpen("Press test two", "Press A.", "Aa\nBb\nCc\nDd");
    snprintf(d, sizeof(d), "alertOpen id %d, state %d", id, id > 0 ? alertState(id) : -9);
    check("alertpress: the page opens", id > 0 && (alertState(id) & 1), d);
    if (id <= 0) return;
    logLine("selftest: alertdrive 1");
    int seq[32] = {};
    int n = 0;
    int first[6] = {};  // the position in seq where slot 1 to 5 first showed, 1 based
    for (ULONGLONG end = GetTickCount64() + 40000; GetTickCount64() < end && n < 32;) {
        WAIT(100);
        const int got = alertPoll(id);
        if (!got) continue;
        seq[n++] = got;
        if (got >= 1 && got <= 5 && !first[got]) first[got] = n;
        snprintf(d, sizeof(d), "selftest: alertdrive saw slot %d (read %d), state %d", got, n, alertState(id));
        logLine(d);
        alertUpdate(id, nullptr, "Press the next one.", nullptr);  // the press closed the page: shows it again
    }
    snprintf(d, sizeof(d), "%d reads: ", n);
    for (int i = 0; i < n; i++) snprintf(d + strlen(d), sizeof(d) - strlen(d), "%d ", seq[i]);
    check("alertpress: pad A, B, X and Y show as slots 1, 2, 3 and 4, in that order", first[1] && first[2] > first[1] && first[3] > first[2] && first[4] > first[3], d);
    check("alertpress: alertClose takes the page out", alertClose(id) && alertState(id) == -1, "closed");
}

void selftest() {
    // Checked when the plugins are reloaded (Insert) after the self-test: natives work in an unload handler.
    unloadHandlerRegister(g_module, [] {
        freeWatchStop();
        char d[96];
        Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
        snprintf(d, sizeof(d), "player ped valid %d at %.1f %.1f %.1f", me().valid(), at.x, at.y, at.z);
        check("unload handler: natives work before the reload unloads ViceHookTest", me().valid() && (at.x != 0 || at.y != 0), d);
        if (g_stCarry)
            if (FILE* f = _wfopen(besideMe(L"ViceHookTest.carry").c_str(), L"wb")) {
                bool ok = false;
                fprintf(f, "%d %d %d\n%s", g_stPass, g_stAccepted, g_stFail, readFileText(besideMe(kWordFile), &ok).c_str());
                fclose(f);
            }
    });
    {   // the counts of this part before its own reload, when the word file still names the same part
        bool ok = false;
        const std::string carry = readFileText(besideMe(L"ViceHookTest.carry"), &ok);
        DeleteFileW(besideMe(L"ViceHookTest.carry").c_str());
        int p = 0, a = 0, f = 0;
        const size_t nl = carry.find('\n');
        if (ok && nl != std::string::npos && sscanf(carry.c_str(), "%d %d %d", &p, &a, &f) == 3 &&
            carry.substr(nl + 1) == readFileText(besideMe(kWordFile), &ok)) {
            g_stPass += p, g_stAccepted += a, g_stFail += f;
            char b[160];
            snprintf(b, sizeof(b), "selftest: the part's counts before its reload carried over: %d PASS (%d accepted), %d FAIL", p, a, f);
            logLine(b);
        }
    }
    freeFirstLoad();
    if (g_freeFirst && (selftestOnly("playerfree") || selftestOnly("hold"))) freeWatchStart();  // sees the load
    logLine("selftest: waiting for the player ped");
    // The world settles 15 s after loading. "settle N" in the word file asks for N seconds; tools/live.py asks for 1
    // after a reload in a live game. A ped at the first tick doesn't tell the two apart: it can be there at a game
    // start too.
    const bool reload = me().valid();
    g_live = reload;
    for (int i = 0; !me().valid(); i++) {
        if (i % 20 == 0) logLine("selftest: no player ped yet");
        WAIT(500);
    }
    int settle = 15;
    bool asked = false;
    {
        bool ok = false;
        const std::string word = readFileText(besideMe(kWordFile), &ok);
        const size_t at = word.find("settle ");
        asked = at != std::string::npos;
        if (asked) settle = std::clamp(atoi(word.c_str() + at + 7), 0, 120);
    }
    char said[160];
    snprintf(said, sizeof(said), "selftest: player ped found, checking in %d s (%s, the ped was %s)", settle,
             asked ? "settle in the word file" : "the default", reload ? "there at the first tick" : "waited for");
    logLine(said);
    if (selftestOnly("hold")) {
        if (g_freeFirst && g_freeLoadSeen) {  // the ped can be there before the load is over
            const bool over = waitUntil([] { return CAM::IS_SCREEN_FADED_IN() && !DLC::GET_IS_LOADING_SCREEN_ACTIVE(); }, 60000);
            if (over) freeLoadSave(freeSeenBits(0, GetTickCount64()));  // a load seen in part only doesn't count
            logLine(over ? "selftest: hold: watched the load to its end, for playerfree"
                         : "selftest: hold: the load didn't end in 60 s, so playerfree can't test it in this game");
        } else if (g_freeFirst && !lacks("gameState")) {
            logLine("selftest: hold: no loading screen or fade at the first tick, so playerfree can't test the load in this game");
        }
        freeWatchStop();
        return logLine("selftest: hold: in the world, no checks (for the console and the pipe)");
    }
    // T1: every run starts the same: noon and sunny weather, whatever the save left
    CLOCK::SET_CLOCK_TIME(12, 0, 0, FALSE);
    MISC::SET_WEATHER_TYPE(joaat("sunny"), TRUE, TRUE, TRUE, 0.0f, TRUE, FALSE);
    logLine("selftest: the start: 12:00, weather sunny");
    pump(settle * 1000);
    struct Part { const char* word; void (*run)(); };
    static const Part kParts[] = {{"drill", selftestDrill}, {"lock", selftestLock},       {"frame", selftestFrame},
                                  {"hud", selftestHud},     {"helpers", selftestHelpers}, {"others", selftestOthers}, {"modmeekeys", selftestModmeeKeys},
                                  {"phone", selftestPhone}, {"marker", selftestMarker},   {"draw", selftestDraw},
                                  {"pipe", [] { selftestPipe(); selftestPipeSpawn(); }},   {"textlabel", selftestTextLabel}, {"pausemap", selftestPauseMap}, {"pause", selftestPause}, {"pausepass", selftestPausePass}, {"settingstab", selftestSettingsTab}, {"pausesave", selftestPauseSave}, {"pausesave2", selftestPauseSave2}, {"animscene", selftestAnimScene}, {"alert", selftestAlert}, {"alertpress", selftestAlertPress},
                                  {"loose", selftestLoose},   {"lua", selftestLua},
                                  {"luau", selftestLuau},   {"picture", selftestPicture}, {"stream", selftestStream},
                                  {"debuglink", selftestDebugLink}, {"picturelua", selftestPictureLua},
                                  {"anim", selftestAnim}, {"cube", selftestCube},
                                  {"tcvar", selftestTcVar}, {"map", selftestMap},
                                  {"nofilter", selftestNofilter}, {"wardrobe", selftestWardrobe}, {"shop", selftestShop},
                                  {"shopkeep", selftestShopKeep}, {"wheel", selftestWheel}, {"wheelkeep", selftestWheelKeep}, {"wheelreload", selftestWheelReload}, {"blackboard", selftestBlackboard}, {"pools", selftestPools}, {"plates", selftestPlates}, {"modplates", selftestModPlates}, {"paintnearest", selftestPaintNearest}, {"phonescreen", selftestPhoneScreen}, {"textcard", selftestTextCard}, {"playerfree", selftestPlayerFree}, {"phoneread", selftestPhoneRead}, {"phonetexts", selftestPhoneTexts}, {"flow", selftestFlow}, {"phonereload", selftestPhoneReload}, {"phonemany", selftestPhoneMany}, {"phonepill", selftestPhonePill}, {"phoneapp", selftestPhoneApp}, {"phonereminders", selftestPhoneReminders}, {"b48off", selftestB48Off}, {"tickfallback", selftestTickFallback}, {"tickcall", selftestTickCall}, {"stall", selftestStall}, {"texswap", selftestTexSwap}, {"texswapback", selftestTexSwapBack}, {"texswapremove", selftestTexSwapRemove}, {"scriptcounts", selftestScriptCounts}, {"updatesreal", selftestUpdatesReal}, {"vehmods", selftestVehMods}, {"updates", selftestUpdates}, {"bundle", selftestBundle}, {"shopreload", selftestShopReload}, {"scripts", selftestScripts},
                                  {"streamlist", selftestStreamList}, {"streamgone", selftestStreamGone},
                                  {"wardrobesave", selftestWardrobeSave}, {"wardrobeafter", selftestWardrobeAfter},
                                  {"atlas", selftestAtlas}, {"atlassize", selftestAtlasSize}, {"sdf", selftestSdf},
                                  {"bone", selftestBone}, {"bonegone", selftestBoneGone}, {"bonexform", selftestBoneXform}, {"boneperf", selftestBonePerf}, {"limits", selftestLimits}, {"ammo", selftestAmmo}, {"wstats", selftestWStats}, {"camview", selftestCamView}, {"luakept", selftestLuaKept}, {"sprite", selftestSprite}, {"spriteswap", selftestSpriteSwap}, {"cursor", selftestCursor}, {"introskip", selftestIntroSkip}, {"spritedbg", selftestSpriteDbg}, {"catalog", selftestCatalog}, {"weaponlist", selftestWeaponList}, {"dressed", selftestDressed}, {"thumbs", selftestThumbs},
                                  {"fields", selftestFields}, {"weather", selftestWeather}, {"weather2", selftestWeather2}, {"weather3", selftestWeather3}, {"relationship", selftestRelationship}, {"names", selftestNames}, {"lookups", selftestLookups}, {"lookupsload", selftestLookupsLoad}, {"names3", selftestNames3}, {"loaderinfo", selftestLoaderInfo}, {"carry", selftestCarry}, {"body", selftestBody}, {"gear", selftestGear}, {"gear2", selftestGear2}, {"pedal", selftestPedal}, {"physique", selftestPhysique}, {"loco", selftestLoco}, {"loco2", selftestLoco2}, {"wheels", selftestWheels}, {"worn", selftestWorn}, {"iteminfo", selftestItemInfo}, {"itemreload", selftestItemReload}, {"iteminfoafter", selftestItemInfoAfter}, {"iteminfolua", selftestItemInfoLua}, {"iteminfogive", selftestItemInfoGive}, {"iteminfogive2", selftestItemInfoGive2}, {"iteminfocap", selftestItemInfoCap}, {"heatfields", selftestHeatFields}, {"heatfieldsafter", selftestHeatFieldsAfter}, {"heatfieldstier", selftestHeatFieldsTier}, {"rootlift", selftestRootLift}, {"fitcheck", selftestFitCheck}, {"wardrobelist", selftestWardrobeList}, {"wardrobelistafter", selftestWardrobeListAfter}, {"shoplist", selftestShopList}, {"shoplistafter", selftestShopListAfter}, {"priceadd", selftestPriceAdd}, {"priceafter", selftestPriceAfter}, {"pricehold", selftestPriceHold}, {"pricehold2", selftestPriceHold2}, {"awardadd", selftestAwardAdd}, {"awardafter", selftestAwardAfter}, {"awardgrant", selftestAwardGrant}, {"awardgrantafter", selftestAwardGrantAfter}, {"awardsave", selftestAwardSave}, {"awardsaveafter", selftestAwardSaveAfter}, {"awardsavemod", selftestAwardSaveMod}, {"heatfieldslua", selftestHeatFieldsLua}, {"wornkey", selftestWornKey}, {"drive", selftestDrive}, {"drill75", selftestDetourDrill}, {"radio", selftestRadio}, {"radiooff", selftestRadioOff}, {"radiotune2", selftestRadioTune2}, {"luaradio", selftestLuaRadio}, {"radiofreshoff", selftestRadioFreshOff}, {"handling", selftestHandling}, {"massreload", selftestMassReload},
                                  {"keys", selftestKeys}, {"padhold", selftestPadHold}, {"textstyle", selftestTextStyle}, {"layers", selftestLayers}, {"shapes", selftestShapes}, {"framegen", selftestFramegen}, {"owners", selftestOwners}, {"entowner", selftestEntityOwner}, {"luadelete", selftestLuaDelete}, {"near", selftestNear}, {"raycast", selftestRaycast}, {"manifest", selftestManifest}, {"mission", selftestMission}, {"debugdraw", selftestDebugDraw}, {"nav", selftestNav}, {"hudkit", selftestHudKit}, {"npc", selftestNpc}, {"textinput", selftestTextInput}, {"bankout", selftestBankOut}};
    for (const Part& part : kParts)
        if (selftestOnly(part.word)) {
            part.run();
            selftestDone("(part)");
            return;
        }
    if (selftestOnly("crash")) {  // B7: it ends the game: vh-crash.asi crashes on a thread of its own
        logLine("selftest: crash: asking vh-crash.asi to crash the game");
        eventEmit("gameplug.crash", "{}");
        WAIT(5000);
        return;
    }
    selftestCore();
    selftestDone();
}


// ---- part "drive": G14, driving styles and pilot task arguments (docs/DRIVING.md). A car with a driver on a road near
// the W10 spot, one driving style per step, each read back from the game: wander with the scripts' most common style,
// reverse (0x400) against forward, top speed with and without 0x4000, distance with and without 0x100000,
// time stopped at traffic lights in a wander with and without 0x80, a car with a driver and a standing ped in the
// way (0x1, 0x2, 0x4), GPS (0x4000000), then a heli, a plane and a boat each given
// mission 4. The player is stood at the road by tools/live.py's onfoot fixture. The numbers go to the log as INFO
// lines for the docs table.
namespace drive {
constexpr uint64_t kCar = 0x4892BE1F9E76DE37ull, kHeli = 0x7261F9EAA39B720Eull;  // banshee, maverick
constexpr uint64_t kPlane = 0xA44599A225B944EEull, kBoat = 0xCA0D7CD291657C2Aull;  // duster, dinghy
constexpr uint64_t kDriver = 0x05FE32FB3876D61Dull;
Vector3 g_node;
float g_heading;   // as SET_ENTITY_HEADING takes it
float g_dx, g_dy;  // the road's direction on the ground, a unit vector
float flat(Vector3 a, Vector3 b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }
Vector3 ahead(float m) { return vec(g_node.x + g_dx * m, g_node.y + g_dy * m, g_node.z); }
// The car back on the node, still, facing the road.
void place(Entity car) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car, vec(g_node.x, g_node.y, g_node.z + 0.5f), FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_HEADING(car, g_heading);
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(car, FALSE, 0, FALSE);
    VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 0.f, FALSE);
    pump(1000);
}
// The car's velocity in its own frame: y forward, negative when it goes backwards.
Vector3 localVelocity(Entity car) { return vh::invoke<Vector3>(0x95BE623A0D24F67Eull, car, TRUE); }
struct Run { float moved, top, backMin, fwdMax; };
// Watch the car for ms milliseconds after its task was given.
Run watch(Entity car, int ms) {
    const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    Run r{0, 0, 0, 0};
    for (int t = 0; t < ms; t += 250) {
        pump(250);
        r.top = std::max(r.top, ENTITY::GET_ENTITY_SPEED(car));
        const Vector3 v = localVelocity(car);
        r.backMin = std::min(r.backMin, v.y), r.fwdMax = std::max(r.fwdMax, v.y);
    }
    r.moved = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
    return r;
}
// How far along the road from the node, ahead positive.
float along(Vector3 at) { return (at.x - g_node.x) * g_dx + (at.y - g_node.y) * g_dy; }
// tools/live.py sets the fixture up through the pipe: NAME.done when it took, NAME.none with why not.
bool fixture(const char* ask, const wchar_t* name, std::string* why) {
    logLine((std::string("selftest: fixture ") + ask).c_str());
    const std::wstring done = besideMe(L"shots\\") + name + L".done", none = besideMe(L"shots\\") + name + L".none";
    for (ULONGLONG end = GetTickCount64() + 60000; GetTickCount64() < end; WAIT(250)) {
        if (DeleteFileW(done.c_str())) return true;
        if (GetFileAttributesW(none.c_str()) != INVALID_FILE_ATTRIBUTES) {
            bool read = false;
            *why = readFileText(none, &read);
            DeleteFileW(none.c_str());
            return false;
        }
    }
    *why = "no answer within 60 s";
    return false;
}
// How far to the side of the road line, right positive.
float side(Vector3 at) { return (at.x - g_node.x) * g_dy - (at.y - g_node.y) * g_dx; }
// The road node nearest a point, so a drive target is on the road (try 6's straight-line targets weren't, and the car
// didn't move).
Vector3 road(Vector3 spot) {
    alignas(16) Vector3 n{};
    alignas(16) float h[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, spot, reinterpret_cast<Any>(&n), reinterpret_cast<Any>(h), 1, 3.0f, FALSE)) return spot;
    return n;
}
// Drive to the road 70 m ahead at 10 m/s with something in the way on the road 30 m ahead, watched for 15 s: how far
// the car went and how fast, the closest it came, whether it got past, how far it went to the side, how long it stood
// still near the thing, and whether it touched it (moved it, hurt it, or came within 2 m).
struct Blocked { float moved, top, gap, wide, still; bool passed, touched; };
Blocked blocked(Entity driver, Entity car, Entity thing, int style) {
    place(car);
    const Vector3 spot = road(ahead(30.f)), goal = road(ahead(70.f));
    ENTITY::FREEZE_ENTITY_POSITION(thing, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(thing, vec(spot.x, spot.y, spot.z + 0.5f), FALSE, FALSE, FALSE, 0.f);
    ENTITY::SET_ENTITY_HEADING(thing, g_heading);
    pump(1500);
    ENTITY::FREEZE_ENTITY_POSITION(thing, TRUE);
    const Vector3 was = ENTITY::GET_ENTITY_COORDS(thing, FALSE), from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    const int health = ENTITY::GET_ENTITY_HEALTH(thing);
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver, car, goal, 10.f, 0, 0, style, 4.f, -1.f);
    Blocked b{0.f, 0.f, 1e9f, 0.f, 0.f, false, false};
    for (int t = 0; t < 15000; t += 250) {
        pump(250);
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(car, FALSE), it = ENTITY::GET_ENTITY_COORDS(thing, FALSE);
        const float gap = flat(at, it);
        b.gap = std::min(b.gap, gap), b.wide = std::max(b.wide, fabsf(side(at)));
        b.top = std::max(b.top, ENTITY::GET_ENTITY_SPEED(car));
        if (gap < 15.f && ENTITY::GET_ENTITY_SPEED(car) < 0.5f) b.still += 0.25f;
        if (along(at) > along(was) + 3.f) b.passed = true;
    }
    b.moved = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
    b.touched = flat(was, ENTITY::GET_ENTITY_COORDS(thing, FALSE)) > 0.5f || ENTITY::GET_ENTITY_HEALTH(thing) < health || b.gap < 2.f;
    ENTITY::FREEZE_ENTITY_POSITION(thing, FALSE);
    return b;
}
int describe(char* d, size_t n, const char* what, const Blocked& b) {
    return snprintf(d, n, "%s: moved %.1f m (top %.1f), closest %.1f m, past %d, side %.1f m, still %.1f s, touched %d", what,
                    b.moved, b.top, b.gap, b.passed, b.wide, b.still, b.touched);
}
// A wander of ms milliseconds: how long the game said the car was stopped at traffic lights, how long it stood still,
// how far it went, and where it first stopped at a light (seen false if never) with the way it was going.
struct Lights { float atLights, still, moved; bool seen; Vector3 light, dir; };
Lights lights(Entity driver, Entity car, int style, int ms) {
    place(car);
    TASK::TASK_VEHICLE_DRIVE_WANDER(driver, car, 15.f, style, FALSE);
    const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    Lights l{0, 0, 0, false, {}, {}};
    for (int t = 0; t < ms; t += 250) {
        pump(250);
        if (VEHICLE::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(car)) {
            l.atLights += 0.25f;
            if (!l.seen) {
                const float h = ENTITY::GET_ENTITY_HEADING(car);
                l.seen = true, l.light = ENTITY::GET_ENTITY_COORDS(car, FALSE), l.dir = vec(-sinf(h), cosf(h), 0.f);
            }
        }
        if (ENTITY::GET_ENTITY_SPEED(car) < 0.5f) l.still += 0.25f;
    }
    l.moved = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
    return l;
}
// A drive through a known light to the road 40 m past it, watched for ms: time stopped at lights anywhere, time still
// within 25 m of the light and anywhere, the closest it came to the goal and where it was every 7 s (try 7's runs with
// 0x80 never got there, so this says where they went instead).
struct Through { float atLights, still, stillAny, nearest, left; bool past; char trace[160]; };
Through through(Entity driver, Entity car, int style, Vector3 light, Vector3 dir, int ms) {
    place(car);
    const Vector3 goal = road(vec(light.x + dir.x * 40.f, light.y + dir.y * 40.f, light.z));
    TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver, car, goal, 12.f, 0, 0, style, 4.f, -1.f);
    Through r{0, 0, 0, 1e9f, 0, false, {}};
    int n = 0;
    for (int t = 0; t < ms; t += 250) {
        pump(250);
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        const bool still = ENTITY::GET_ENTITY_SPEED(car) < 0.5f;
        if (VEHICLE::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(car)) r.atLights += 0.25f;
        if (still) r.stillAny += 0.25f;
        if (still && flat(at, light) < 25.f) r.still += 0.25f;
        r.nearest = std::min(r.nearest, flat(at, goal));
        if (flat(at, goal) < 10.f) r.past = true;
        if ((t + 250) % 7000 == 0 && n < (int)sizeof(r.trace) - 24)
            n += snprintf(r.trace + n, sizeof(r.trace) - n, " %.0f/%.0f", flat(at, light), flat(at, goal));
    }
    r.left = flat(ENTITY::GET_ENTITY_COORDS(car, FALSE), goal);
    return r;
}
// A boat task from start, watched for ms: how far it went, its top speed, the closest it came to the target, what was
// left at the end, and what was left every 10 s.
// The player is held 25 m above the boat throughout: try 8's boat, 200 m from the player, didn't move even when pushed.
struct Sail { float moved, top, nearest, left; char trace[80]; };
void hover(Entity who, Entity boat) {
    const Vector3 b = ENTITY::GET_ENTITY_COORDS(boat, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(who, vec(b.x, b.y, b.z + 25.f), FALSE, FALSE, FALSE, 0.f);
}
Sail sail(Entity boat, Vector3 start, Vector3 target, int ms, Entity who) {
    Sail s{0, 0, 1e9f, 0, {}};
    int n = 0;
    for (int t = 0; t < ms; t += 250) {
        pump(250);
        hover(who, boat);
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(boat, FALSE);
        s.top = std::max(s.top, ENTITY::GET_ENTITY_SPEED(boat)), s.nearest = std::min(s.nearest, flat(at, target));
        if ((t + 250) % 10000 == 0 && n < (int)sizeof(s.trace) - 12)
            n += snprintf(s.trace + n, sizeof(s.trace) - n, " %.0f", flat(at, target));
    }
    const Vector3 end = ENTITY::GET_ENTITY_COORDS(boat, FALSE);
    s.moved = flat(end, start), s.left = flat(end, target);
    return s;
}
}  // namespace drive

std::string pipeAsk(const char* name, const char* line, const std::function<void()>& frame = nullptr);
// The rest of part "pipe": the console's spawn puts a car 3 m ahead of the player, facing the player's way. Headings are radians.
void selftestPipeSpawn() {
    char d[500];
    ENTITY::SET_ENTITY_HEADING(me(), 2.f);
    WAIT(500);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    const float h = ENTITY::GET_ENTITY_HEADING(me());
    const std::string reply = pipeAsk("pipeask-spawn", "spawn vehicle 0x4892BE1F9E76DE37");
    Entity car{};
    unsigned long long a = 0, b = 0;
    const size_t open = reply.find("= entity ");
    if (open != std::string::npos && sscanf_s(reply.c_str() + open, "= entity %llx:%llx", &a, &b) == 2) car.a = a, car.b = b;
    if (!car.valid()) return logLine(("selftest SETUP: the console's spawn made no car, so its place was not tested: " + reply.substr(0, 300)).c_str());
    const Vector3 c = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    const float ch = ENTITY::GET_ENTITY_HEADING(car);
    const float dx = c.x - (at.x - 3.f * sinf(h)), dy = c.y - (at.y + 3.f * cosf(h)), turn = remainderf(ch - h, 6.2831853f);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    snprintf(d, sizeof(d), "the player at %.2f %.2f facing %.2f, the car at %.2f %.2f facing %.2f (radians)", at.x, at.y, h, c.x, c.y, ch);
    check("K1: the console's spawn puts a car 3 m ahead, facing the player's way", dx * dx + dy * dy < 2.25f && fabsf(turn) < 0.3f, d);
}

// ---- part "handling": W21, one vehicle's handling. At the drive part's road (the same fixture and road node), two
// banshees with a driver each: the top speed set on car A only (8 m/s) reads back on A and not on B, and the game's own
// estimate follows on A only; car A's mass set to 4 times reads back on A only, and driven by AI from standing for 10 s
// A covers clearly less road than B, its mass still held after the drive (the game resets it while driving, ViceHook
// writes it again). Then vehicleHandlingReset gives A its model's values back.
void selftestHandling() {
    using namespace drive;
    if (lacks("vehicleHandlingSet")) return check("W21: vehicleHandlingSet", false, "this ViceHook.dll has no vehicleHandlingSet");
    char d[600];
    Ped p = me();
    const Vector3 spot = vec(-2328.3533f, -5819.5137f, 1.24108f);
    pump(5000);
    std::string why;
    const bool ready = fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    snprintf(d, sizeof(d), "fixture onfoot %s; at %.1f %.1f %.1f", ready ? "took" : why.c_str(), at.x, at.y, at.z);
    stInfo("handling: setup", d);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    const BOOL found = vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node),
                                        reinterpret_cast<Any>(heading), 1, 3.0f, FALSE);
    if (!found || flat(at, spot) >= 50.f) return check("W21: the road spot", false, d);
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    Entity car[2]{}, driver[2]{};
    for (int i = 0; i < 2; i++) {
        spawnVehicle(kCar, vec(node.x - 8.f * i, node.y, node.z + 0.5f), g_heading, &car[i]);
        spawnPed(kDriver, vec(node.x + 3.f, node.y + 3.f * i, node.z + 0.5f), 0.f, &driver[i]);
        if (car[i].valid() && driver[i].valid()) {
            PED::SET_PED_INTO_VEHICLE(driver[i], car[i], -1);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(driver[i], TRUE);
            VEHICLE::SET_VEHICLE_ENGINE_ON(car[i], TRUE, TRUE, FALSE);
        }
    }
    pump(1000);
    float a0 = -1, b0 = -1, a1 = -1, b1 = -1;
    vehicleHandlingGet(car[0], VH_HANDLING_TOP_SPEED, &a0), vehicleHandlingGet(car[1], VH_HANDLING_TOP_SPEED, &b0);
    const float estA0 = VEHICLE::GET_VEHICLE_ESTIMATED_MAX_SPEED(car[0]), estB0 = VEHICLE::GET_VEHICLE_ESTIMATED_MAX_SPEED(car[1]);
    const BOOL set = vehicleHandlingSet(car[0], VH_HANDLING_TOP_SPEED, 8.f);
    const BOOL unknown = vehicleHandlingSet(car[0], 0x12345678, 1.f);
    vehicleHandlingGet(car[0], VH_HANDLING_TOP_SPEED, &a1), vehicleHandlingGet(car[1], VH_HANDLING_TOP_SPEED, &b1);
    const float estA1 = VEHICLE::GET_VEHICLE_ESTIMATED_MAX_SPEED(car[0]), estB1 = VEHICLE::GET_VEHICLE_ESTIMATED_MAX_SPEED(car[1]);
    snprintf(d, sizeof(d), "top speed A %.2f B %.2f; set A to 8: %d (an unknown field: %d); now A %.2f B %.2f; the game's estimate A %.2f -> %.2f, B %.2f -> %.2f",
             a0, b0, set, unknown, a1, b1, estA0, estA1, estB0, estB1);
    check("W21: the top speed set on one banshee reads back on it, the other keeps the model's, and the game's estimate follows",
          set && !unknown && fabsf(a0 - 74.35f) < 0.05f && fabsf(b0 - a0) < 0.001f && fabsf(a1 - 8.f) < 0.001f && fabsf(b1 - b0) < 0.001f &&
              estA1 < estA0 * 0.2f && fabsf(estB1 - estB0) < 0.01f,
          d);
    // the mass, in each car's own physics: 4 times on A (research w21dbg-f1765dc: held, A covered 82.8 m in 10 s
    // against B's 100.1)
    float ma0 = -1, mb0 = -1, ma1 = -1, mb1 = -1, ma2 = -1;
    vehicleHandlingGet(car[0], VH_HANDLING_MASS, &ma0), vehicleHandlingGet(car[1], VH_HANDLING_MASS, &mb0);
    const BOOL heavy = vehicleHandlingSet(car[0], VH_HANDLING_MASS, ma0 * 4.f), zero = vehicleHandlingSet(car[0], VH_HANDLING_MASS, 0.f);
    vehicleHandlingGet(car[0], VH_HANDLING_MASS, &ma1), vehicleHandlingGet(car[1], VH_HANDLING_MASS, &mb1);
    snprintf(d, sizeof(d), "mass A %.1f B %.1f; A times 4: %d (a mass of 0: %d); now A %.1f B %.1f", ma0, mb0, heavy, zero, ma1, mb1);
    check("W21: the mass set on one banshee reads back on it and the other keeps its own",
          heavy && !zero && fabsf(ma0 - 1565.f) < 1.f && fabsf(mb0 - ma0) < 0.01f && fabsf(ma1 - ma0 * 4.f) < 0.5f && fabsf(mb1 - mb0) < 0.01f, d);
    // the strict mass check: the same upward impulse on each from standing (research w21dbg-cf2be39: it lifted the 4x car
    // 0.24 m against 2.86, a tenfold signal, where the AI drive below is within about 10% noise)
    float lift[2] = {};
    for (int i = 0; i < 2; i++) {
        if (!car[i].valid()) continue;
        place(car[i]);
        pump(1000);
        const float z0 = ENTITY::GET_ENTITY_COORDS(car[i], FALSE).z;
        ENTITY::APPLY_FORCE_TO_ENTITY_CENTER_OF_MASS(car[i], 1, vec(0.f, 0.f, 12000.f), FALSE, FALSE, FALSE, FALSE);
        for (int t = 0; t < 2500; t += 50) {
            pump(50);
            lift[i] = std::max(lift[i], ENTITY::GET_ENTITY_COORDS(car[i], FALSE).z - z0);
        }
        pump(2000);
    }
    float maPushed = -1, mbPushed = -1;
    vehicleHandlingGet(car[0], VH_HANDLING_MASS, &maPushed), vehicleHandlingGet(car[1], VH_HANDLING_MASS, &mbPushed);
    snprintf(d, sizeof(d), "the same upward impulse (12000, at the centre of mass) from standing: A (mass %.0f) lifted %.2f m, B (mass %.0f) %.2f m; after it A's mass %.1f, B's %.1f",
             ma1, lift[0], mb1, lift[1], maPushed, mbPushed);
    // B, the same model and not held, keeps its own mass: the setter hook puts the held mass in only for A's own physics.
    // "Its own" is the game's: an unheld car's mass drifts a little by itself (1564.2, 1539.2 before the hook existed,
    // w21-e5dab2e; 1512.9 with it, w21q-c6a23ef), so B must stay within 5% of stock and never come near A's held mass
    auto own = [&](float mb) { return fabsf(mb - mb0) < mb0 * 0.05f && fabsf(mb - ma0 * 4.f) > mb0; };
    check("W21: pushed up the same, the heavier banshee rises far less than the other, its mass is still held, and the other keeps its own",
          lift[1] > 1.f && lift[0] < lift[1] * 0.3f && fabsf(maPushed - ma0 * 4.f) < 0.5f && own(mbPushed), d);
    // driven by AI along the road from standing, one at a time from the node, 10 s each
    float moved[2] = {}, top[2] = {}, mb2 = -1;
    for (int i = 0; i < 2; i++) {
        if (!car[i].valid() || !driver[i].valid()) continue;
        place(car[i]);
        TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver[i], car[i], ahead(400.f), 60.f, 0, 0, 0x40000, 10.f, -1.f);
        const Run r = watch(car[i], 10000);
        moved[i] = r.moved, top[i] = r.top;
        if (i == 0) vehicleHandlingGet(car[0], VH_HANDLING_MASS, &ma2);
        else vehicleHandlingGet(car[1], VH_HANDLING_MASS, &mb2);
        TASK::CLEAR_PED_TASKS(driver[i], FALSE, FALSE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car[i], vec(node.x - 30.f - 8.f * i, node.y + 20.f, node.z + 0.5f), FALSE, FALSE, FALSE, 0.f);
        pump(500);
    }
    snprintf(d, sizeof(d), "driven by AI for 10 s from standing: A (mass %.0f) moved %.1f m, top %.1f m/s; B (mass %.0f) moved %.1f m, top %.1f m/s; after the drives A's mass %.1f, B's %.1f",
             ma1, moved[0], top[0], mb1, moved[1], top[1], ma2, mb2);
    // the masses are strict (A held through its drive, B its own through its drive, with a driver in each: the case the
    // setter hook is for); the distance is accepted, as the drive's noise is about 10% (w21dbg-e21b299)
    const bool held = fabsf(ma2 - ma0 * 4.f) < 0.5f && own(mb2), clear = moved[0] < moved[1] * 0.9f;
    checkAccepted("W21: driven by AI, the heavier banshee covers clearly less road than the other; A's mass is still held and B keeps its own",
                  moved[1] > 30.f && held, d, clear ? nullptr : "the heavier car covered less road but within the AI drive's 10% noise; the push check is the strict one");
    vehicleHandlingReset(car[0]);
    float a2 = -1, ma3 = -1;
    vehicleHandlingGet(car[0], VH_HANDLING_TOP_SPEED, &a2), vehicleHandlingGet(car[0], VH_HANDLING_MASS, &ma3);
    snprintf(d, sizeof(d), "A after vehicleHandlingReset: top speed %.2f, mass %.1f", a2, ma3);
    check("W21: vehicleHandlingReset gives the car its model's values back", fabsf(a2 - a0) < 0.001f && fabsf(ma3 - ma0) < 0.01f, d);
    // W25: vehicleSirenTraffic puts car A on the game's siren list and takes it off again (build 1.0.2.1: game+0xA1E8300,
    // u32 cap, u32 count, u32 ids[32]; the game adds and removes through a queue, so the count is read a little later)
    {
        const uintptr_t list = (uintptr_t)getGameBase() + 0xA1E8300;
        uint32_t c0 = 0, c1 = 0, c2 = 0;
        SIZE_T got = 0;
        auto count = [&](uint32_t* out) { ReadProcessMemory(GetCurrentProcess(), (void*)(list + 4), out, 4, &got); };
        count(&c0);
        const BOOL on = vehicleSirenTraffic(car[0], TRUE);
        pump(500);
        count(&c1);
        const BOOL off = vehicleSirenTraffic(car[0], FALSE);
        pump(500);
        count(&c2);
        const BOOL none = vehicleSirenTraffic(Vehicle{}, TRUE);
        snprintf(d, sizeof(d), "siren list count %u; on %d, then %u; off %d, then %u; no vehicle %d", c0, on, c1, off, c2, none);
        check("W25: vehicleSirenTraffic puts the car on the game's siren list and takes it off, and refuses no vehicle",
              on && off && !none && c1 == c0 + 1 && c2 == c0, d);
    }
    // the speed cap, in the same physics: 8 m/s on A (research w21dbg-67fe8e4: held, A drove at 8.00 at most against
    // B's 14.8), both driven again, then reset
    float ca0 = -1, cb0 = -1, ca1 = -1, cb1 = -1, ca2 = -1, ca3 = -1;
    vehicleHandlingGet(car[0], VH_HANDLING_SPEED_CAP, &ca0), vehicleHandlingGet(car[1], VH_HANDLING_SPEED_CAP, &cb0);
    const BOOL capped = vehicleHandlingSet(car[0], VH_HANDLING_SPEED_CAP, 8.f), capZero = vehicleHandlingSet(car[0], VH_HANDLING_SPEED_CAP, 0.f);
    vehicleHandlingGet(car[0], VH_HANDLING_SPEED_CAP, &ca1), vehicleHandlingGet(car[1], VH_HANDLING_SPEED_CAP, &cb1);
    for (int i = 0; i < 2; i++) {
        if (!car[i].valid() || !driver[i].valid()) continue;
        place(car[i]);
        TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver[i], car[i], ahead(400.f), 60.f, 0, 0, 0x40000, 10.f, -1.f);
        const Run r = watch(car[i], 10000);
        moved[i] = r.moved, top[i] = r.top;
        if (i == 0) vehicleHandlingGet(car[0], VH_HANDLING_SPEED_CAP, &ca2);
        TASK::CLEAR_PED_TASKS(driver[i], FALSE, FALSE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car[i], vec(node.x - 30.f - 8.f * i, node.y + 20.f, node.z + 0.5f), FALSE, FALSE, FALSE, 0.f);
        pump(500);
    }
    vehicleHandlingReset(car[0]);
    vehicleHandlingGet(car[0], VH_HANDLING_SPEED_CAP, &ca3);
    snprintf(d, sizeof(d), "speed cap A %.1f B %.1f; A to 8: %d (a cap of 0: %d); now A %.1f B %.1f; driven 10 s: A top %.2f m/s, moved %.1f m, B top %.2f, moved %.1f; A's cap after the drive %.1f, after vehicleHandlingReset %.1f",
             ca0, cb0, capped, capZero, ca1, cb1, top[0], moved[0], top[1], moved[1], ca2, ca3);
    check("W21: the speed cap set on one banshee holds it to 8 m/s while the other drives faster, and reset gives the cap back",
          capped && !capZero && ca0 > 8.f && fabsf(cb0 - ca0) < 0.01f && fabsf(ca1 - 8.f) < 0.001f && fabsf(cb1 - cb0) < 0.01f &&
              top[0] > 4.f && top[0] < 8.3f && top[1] > 10.f && fabsf(ca2 - 8.f) < 0.001f && fabsf(ca3 - ca0) < 0.01f,
          d);
    // the turn cap, in the same physics: the player steers each car through the pipe (W21's steering method: speed cap
    // 12 m/s, pad LX=-1 RT for 1 s, the turn summed from the forward vector, as a driven car's heading doesn't follow
    // it); A capped at 0.5 rad/s (research w21dbg-e90a0c3: A 26 and 30 degrees, B 82 and 75)
    for (int i = 0; i < 2; i++)
        if (driver[i].valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&driver[i]));
    pipeAsk("w21-turn-connect", "pad CONNECT");
    float ta0 = -1, tb0 = -1, ta1 = -1, ta2 = -1, turnedBy[2] = {};
    vehicleHandlingGet(car[0], VH_HANDLING_TURN_CAP, &ta0), vehicleHandlingGet(car[1], VH_HANDLING_TURN_CAP, &tb0);
    const BOOL turnCapped = vehicleHandlingSet(car[0], VH_HANDLING_TURN_CAP, 0.5f), turnZero = vehicleHandlingSet(car[0], VH_HANDLING_TURN_CAP, 0.f);
    vehicleHandlingGet(car[0], VH_HANDLING_TURN_CAP, &ta1);
    Ped me0 = me();  // read again when the game restarted the player (settle below)
    const Vector3 back = ENTITY::GET_ENTITY_COORDS(me0, FALSE);
    for (int i = 0; i < 2; i++) {
        if (!car[i].valid()) continue;
        PED::SET_PED_INTO_VEHICLE(me0, car[i], -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car[i], TRUE, TRUE, FALSE);
        vehicleHandlingSet(car[i], VH_HANDLING_SPEED_CAP, 12.f);
        pump(800);
        place(car[i]);
        pump(300);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(car[i], 12.f, FALSE);
        pump(300);
        pipeAsk(i == 0 ? "w21-turn-a" : "w21-turn-b", "pad LX=-1 RT 1200");
        auto angle = [&] { const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(car[i]); return atan2f(f.y, f.x) * 57.29578f; };
        float last = angle(), sum = 0;
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 1000;) {
            WAIT(0);
            const float now = angle();
            sum += fmodf(now - last + 540.f, 360.f) - 180.f, last = now;
        }
        turnedBy[i] = fabsf(sum);
        if (i == 0) vehicleHandlingGet(car[0], VH_HANDLING_TURN_CAP, &ta2);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me0, back, FALSE, FALSE, FALSE, 0.f);
        pump(800);
    }
    vehicleHandlingReset(car[0]);
    float ta3 = -1;
    vehicleHandlingGet(car[0], VH_HANDLING_TURN_CAP, &ta3);
    vehicleHandlingReset(car[1]);
    snprintf(d, sizeof(d), "turn cap A %.2f B %.2f; A to 0.5: %d (a cap of 0: %d); now A %.2f; the player steering fully left for 1 s at 12 m/s: A turned %.1f degrees, B %.1f; A's cap after %.2f, after vehicleHandlingReset %.2f",
             ta0, tb0, turnCapped, turnZero, ta1, turnedBy[0], turnedBy[1], ta2, ta3);
    check("W21: the turn cap set on one banshee slows how fast it turns while the other turns as before, and reset gives the cap back",
          turnCapped && !turnZero && ta0 > 1.f && fabsf(tb0 - ta0) < 0.01f && fabsf(ta1 - 0.5f) < 0.001f && turnedBy[0] < 40.f &&
              turnedBy[1] > 55.f && fabsf(ta2 - 0.5f) < 0.001f && fabsf(ta3 - ta0) < 0.01f,
          d);
    // the upshift point and the gear ratios, each on a fresh pair of banshees (the part's own two have been driven off the
    // road's end several times by now, and in w21-1bc64f0 stock B drove 10.0 m/s at 3 s where it had 18.9): the player at
    // full throttle from standing for 4 s in A, then in stock B, each car repaired and placed first, parked out of the way
    // (where the part parks its own two, 20 m further on) between pulls
    Entity fc[2]{};
    // Twice both cars were gone in the middle of a check (w29c-34836f1, newpartslocal0300-e2e6cbb). The logs then look like a
    // restart after a death (R28, not proven): a camera of about 8.4 s, a black picture of about 30 s in which the pad does
    // nothing, and the player reads alive for nearly all of it. So every run is looked at each frame. The player dead, the
    // screen faded out or a car gone cuts the pair off: its drive says nothing, and the next pair waits for the game.
    bool made = false, cutOff = false, fadeSeen = false, lostEarly = false, gaveUp = false;
    ULONGLONG cutAt = 0;
    auto playerOut = [&] {
        const bool faded = CAM::IS_SCREEN_FADED_OUT();
        fadeSeen |= faded;
        return faded || ENTITY::IS_ENTITY_DEAD(me());
    };
    auto pairThere = [&] { return ENTITY::DOES_ENTITY_EXIST(fc[0]) && ENTITY::DOES_ENTITY_EXIST(fc[1]); };
    auto out = [&] {  // a pair that was never made isn't cut off: its values read wrong, which is a fail
        if (cutOff || !made) return true;
        const bool player = playerOut();
        if (!player && pairThere()) return false;
        cutOff = true, cutAt = GetTickCount64();
        const Ped now = me();
        const Vector3 where = ENTITY::GET_ENTITY_COORDS(now, FALSE);
        char st[320];
        int n = snprintf(st, sizeof(st), "player dead %d, health %d, wanted %d, at %.1f %.1f %.1f; screen faded out %d", ENTITY::IS_ENTITY_DEAD(now),
                         static_cast<int>(ENTITY::GET_ENTITY_HEALTH(now)), static_cast<int>(PLAYER::GET_PLAYER_WANTED_LEVEL(now)), where.x, where.y, where.z, fadeSeen);
        for (int i = 0; i < 2; i++) {
            const bool there = ENTITY::DOES_ENTITY_EXIST(fc[i]);
            n += snprintf(st + n, sizeof(st) - n, "; car %c there %d", 'A' + i, there);
            if (there) n += snprintf(st + n, sizeof(st) - n, ", %.1f m/s, hit something %d", ENTITY::GET_ENTITY_SPEED(fc[i]), ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(fc[i]));
        }
        stInfo("handling: a run cut off", st);
        return true;
    };
    auto whole = [&] { return !out(); };
    // Waits until the player is alive with the picture there for 2 s in a row. That the black counts as a fade isn't seen
    // yet, so with no fade seen it waits until 45 s after the cut. 90 s at most, then the player is put back at the start,
    // unless it's still dead or the screen still black. After a wait that ran out, a later one ends at 10 s when nothing changed.
    auto settle = [&] {
        const ULONGLONG t0 = GetTickCount64();
        if (!cutOff) cutAt = t0;
        ULONGLONG good = t0;
        bool ready = false;
        while (!ready && GetTickCount64() - t0 < 90000) {
            WAIT(0);
            const ULONGLONG now = GetTickCount64();
            if (playerOut()) good = now;
            if (gaveUp && good == now && now - t0 >= 10000) break;
            ready = now - good >= 2000 && (fadeSeen || now - cutAt >= 45000);
        }
        gaveUp = !ready;
        auto putBack = [&] {
            me0 = me();
            if (playerOut()) return false;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me0, back, FALSE, FALSE, FALSE, 0.f);
            return true;
        };
        const bool put = putBack();
        pump(3000);
        if (!put && putBack()) pump(3000);  // the player came back in those 3 s
        char st[160];
        snprintf(st, sizeof(st), "%.1f s, ready %d, a fade seen %d, the player dead %d", (GetTickCount64() - t0) / 1000.f, ready, fadeSeen, ENTITY::IS_ENTITY_DEAD(me0));
        stInfo("handling: waited for the game to go on", st);
        cutOff = fadeSeen = false;
    };
    // A pair cut off before its check has set anything is made once more. lostEarly: a car was gone the second time too, so
    // the values read next say nothing. A pair that didn't spawn with the player alive and the picture there is a fail.
    auto freshPair = [&] {
        lostEarly = false;
        for (int round = 0; round < 2; round++) {
            if (cutOff || playerOut()) settle();
            made = false;
            for (auto& f : fc)
                if (f.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&f));
            pump(500);
            for (int i = 0; i < 2; i++) spawnVehicle(kCar, vec(node.x - 50.f - 8.f * i, node.y + 20.f, node.z + 0.5f), g_heading, &fc[i]);
            made = pairThere() || playerOut();
            pump(1000);
            if (!made || !out()) {
                gaveUp = false;  // the game goes on, so a later wait gets its full time again
                return;
            }
        }
        lostEarly = !pairThere();
    };
    // A check on such a pair. When it was cut off nothing was learned about the drive: a deleted car reads 0,0,0, so its
    // distance is the way there and could pass or fail a bar by itself. That is SETUP, unless a value was wrong already
    // (set, read back, or not given back by the reset while A is there), which is a fail either way, but not when a car was
    // gone before anything was set.
    auto judge = [&](const char* what, bool both, bool values, bool drove, const char* detail) {
        if (both || (!values && !lostEarly)) return check(what, values && drove, detail);
        setupMiss(what, (std::string("a car is gone, the player died or the screen went black: ") + detail).c_str());
    };
    auto gaveBack = [&](float now, float was) { return fabsf(now - was) < 0.001f || !ENTITY::DOES_ENTITY_EXIST(fc[0]); };
    auto pull = [&](int i, float* v1, float* v3, float* vTop) {
        *v1 = 0, *v3 = 0, *vTop = 0;
        if (out()) return;
        VEHICLE::SET_VEHICLE_FIXED(fc[i]);
        PED::SET_PED_INTO_VEHICLE(me0, fc[i], -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(fc[i], TRUE, TRUE, FALSE);
        pump(800);
        place(fc[i]);
        pump(800);
        pipeAsk(i == 0 ? "w21-up-a" : "w21-up-b", "pad RT 4000");
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 4000;) {
            WAIT(0);
            if (out()) return;
            const float v = ENTITY::GET_ENTITY_SPEED(fc[i]);
            const ULONGLONG el = GetTickCount64() - t0;
            *vTop = std::max(*vTop, v);
            if (*v1 == 0 && el >= 980) *v1 = v;
            if (*v3 == 0 && el >= 2980) *v3 = v;
        }
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me0, back, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(fc[i], vec(node.x - 50.f - 8.f * i, node.y + 20.f, node.z + 0.5f), FALSE, FALSE, FALSE, 0.f);
        pump(800);
    };
    // the upshift point, in the car's own copy of its model's gearbox block: A at half (0.45), then at 1.5 times (1.35),
    // B stock each time (research w21dbg-3813db3: stock 18.5 m/s at 3 s and 20.6 at most; at half 13.8 and 16.1; at 1.5
    // times 16.2 and 16.3, stuck in its gear)
    freshPair();
    float ua0 = -1, ub0 = -1, ua1 = -1, ub1 = -1, ua2 = -1, at1[2][2] = {}, at3[2][2] = {}, topOf[2][2] = {};
    vehicleHandlingGet(fc[0], VH_HANDLING_UPSHIFT, &ua0), vehicleHandlingGet(fc[1], VH_HANDLING_UPSHIFT, &ub0);
    const BOOL upHalf = vehicleHandlingSet(fc[0], VH_HANDLING_UPSHIFT, ua0 * 0.5f);
    vehicleHandlingGet(fc[0], VH_HANDLING_UPSHIFT, &ua1), vehicleHandlingGet(fc[1], VH_HANDLING_UPSHIFT, &ub1);
    pull(0, &at1[0][0], &at3[0][0], &topOf[0][0]), pull(1, &at1[0][1], &at3[0][1], &topOf[0][1]);
    const BOOL upHigh = vehicleHandlingSet(fc[0], VH_HANDLING_UPSHIFT, ua0 * 1.5f) || !ENTITY::DOES_ENTITY_EXIST(fc[0]);
    pull(0, &at1[1][0], &at3[1][0], &topOf[1][0]), pull(1, &at1[1][1], &at3[1][1], &topOf[1][1]);
    const bool upWhole = whole();
    vehicleHandlingReset(fc[0]);
    vehicleHandlingGet(fc[0], VH_HANDLING_UPSHIFT, &ua2);
    snprintf(d, sizeof(d), "upshift A %.3f B %.3f; A to half: %d, now A %.3f B %.3f; 4 s at full throttle from standing (speed at 3 s, most): A at half %.1f, %.1f, B %.1f, %.1f; A at 1.5 times (set: %d) %.1f, %.1f, B %.1f, %.1f; A after vehicleHandlingReset %.3f",
             ua0, ub0, upHalf, ua1, ub1, at3[0][0], topOf[0][0], at3[0][1], topOf[0][1], upHigh, at3[1][0], topOf[1][0], at3[1][1], topOf[1][1], ua2);
    judge("W21: the upshift point set on one banshee changes how it gains speed while the other drives as before, and reset gives it back", upWhole,
          upHalf && upHigh && fabsf(ua0 - 0.9f) < 0.01f && fabsf(ub0 - ua0) < 0.001f && fabsf(ua1 - ua0 * 0.5f) < 0.001f && fabsf(ub1 - ub0) < 0.001f &&
              gaveBack(ua2, ua0),
          at3[0][1] > 12.f && at3[0][0] < at3[0][1] * 0.85f && topOf[1][1] > 15.f && topOf[1][0] < topOf[1][1] * 0.9f, d);
    // the gear ratios, each car's own: A's forward ratios at 0.6 times, B stock. Judged at 1 s, where lower gearing shows
    // most (research w21dbg-60cb860: A 4.5 m/s at 1 s and 14.3 at 3 s, against B's 7.9 and 18.6)
    freshPair();
    float gcA = -1, gcB = -1, g1a0 = -1, g1b0 = -1, g1a1 = -1, g1b1 = -1, g1a2 = -1, gv1[2] = {}, gv3[2] = {}, gTop[2] = {};
    vehicleHandlingGet(fc[0], VH_HANDLING_GEAR_COUNT, &gcA), vehicleHandlingGet(fc[1], VH_HANDLING_GEAR_COUNT, &gcB);
    vehicleHandlingGet(fc[0], VH_HANDLING_GEAR_RATIO(1), &g1a0), vehicleHandlingGet(fc[1], VH_HANDLING_GEAR_RATIO(1), &g1b0);
    int gearsSet = 0;
    for (int g = 1; g < (int)gcA; g++) {
        float r = 0;
        if (vehicleHandlingGet(fc[0], VH_HANDLING_GEAR_RATIO(g), &r) && vehicleHandlingSet(fc[0], VH_HANDLING_GEAR_RATIO(g), r * 0.6f)) gearsSet++;
    }
    const BOOL countSet = vehicleHandlingSet(fc[0], VH_HANDLING_GEAR_COUNT, 3.f), pastSet = vehicleHandlingSet(fc[0], VH_HANDLING_GEAR_RATIO((int)gcA), 1.f);
    vehicleHandlingGet(fc[0], VH_HANDLING_GEAR_RATIO(1), &g1a1), vehicleHandlingGet(fc[1], VH_HANDLING_GEAR_RATIO(1), &g1b1);
    pull(0, &gv1[0], &gv3[0], &gTop[0]), pull(1, &gv1[1], &gv3[1], &gTop[1]);
    const bool gearsWhole = whole();
    vehicleHandlingReset(fc[0]);
    vehicleHandlingGet(fc[0], VH_HANDLING_GEAR_RATIO(1), &g1a2);
    snprintf(d, sizeof(d), "gears A %.0f B %.0f; first gear A %.2f B %.2f; A's %d forward ratios at 0.6 times (setting the count: %d, a gear past it: %d), now first gear A %.3f B %.2f; 4 s at full throttle from standing (speed at 1 s, 3 s, most): A %.1f, %.1f, %.1f, B %.1f, %.1f, %.1f; A's first gear after vehicleHandlingReset %.2f",
             gcA, gcB, g1a0, g1b0, gearsSet, countSet, pastSet, g1a1, g1b1, gv1[0], gv3[0], gTop[0], gv1[1], gv3[1], gTop[1], g1a2);
    judge("W21: lower gear ratios set on one banshee make it gain speed slower while the other drives as before, and reset gives them back", gearsWhole,
          gcA == 7.f && gcB == 7.f && fabsf(g1a0 - 2.36f) < 0.01f && fabsf(g1b0 - g1a0) < 0.001f && gearsSet == 6 && !countSet && !pastSet &&
              fabsf(g1a1 - g1a0 * 0.6f) < 0.001f && fabsf(g1b1 - g1b0) < 0.001f && gaveBack(g1a2, g1a0),
          gv1[1] > 5.f && gv1[0] < gv1[1] * 0.8f, d);
    // the grip, each wheel's own: A's at half, then the player brakes each car from 14 m/s with the pad (LT 2 s), B stock
    // (research w21dbg-6793363-3a: A stopped in 1.16 s and 7.6 m, B in 0.74 s and 4.9 m)
    freshPair();
    float gr0 = -1, grB0 = -1, gr1 = -1, grB1 = -1, gr2 = -1, stopT[2] = {-1, -1}, stopD[2] = {}, from[2] = {};
    vehicleHandlingGet(fc[0], VH_HANDLING_GRIP, &gr0), vehicleHandlingGet(fc[1], VH_HANDLING_GRIP, &grB0);
    const BOOL gripHalf = vehicleHandlingSet(fc[0], VH_HANDLING_GRIP, gr0 * 0.5f), gripZero = vehicleHandlingSet(fc[0], VH_HANDLING_GRIP, 0.f);
    vehicleHandlingGet(fc[0], VH_HANDLING_GRIP, &gr1), vehicleHandlingGet(fc[1], VH_HANDLING_GRIP, &grB1);
    for (int i = 0; i < 2; i++) {
        if (out()) break;
        VEHICLE::SET_VEHICLE_FIXED(fc[i]);
        PED::SET_PED_INTO_VEHICLE(me0, fc[i], -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(fc[i], TRUE, TRUE, FALSE);
        pump(800);
        place(fc[i]);
        pump(800);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(fc[i], 14.f, FALSE);
        pump(200);
        from[i] = ENTITY::GET_ENTITY_SPEED(fc[i]);
        const Vector3 start = ENTITY::GET_ENTITY_COORDS(fc[i], FALSE);
        pipeAsk(i == 0 ? "w21-grip-a" : "w21-grip-b", "pad LT 2000");
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 2500;) {
            WAIT(0);
            if (out()) break;
            if (ENTITY::GET_ENTITY_SPEED(fc[i]) < 0.5f) {
                stopT[i] = (GetTickCount64() - t0) / 1000.f, stopD[i] = flat(start, ENTITY::GET_ENTITY_COORDS(fc[i], FALSE));
                break;
            }
        }
        if (cutOff) break;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me0, back, FALSE, FALSE, FALSE, 0.f);
        pump(800);
    }
    const bool gripWhole = whole();
    vehicleHandlingReset(fc[0]);
    vehicleHandlingGet(fc[0], VH_HANDLING_GRIP, &gr2);
    snprintf(d, sizeof(d), "grip A %.2f B %.2f; A to half: %d (a grip of 0: %d), now A %.2f B %.2f; braking with the pad from about 14 m/s: A from %.1f stopped in %.2f s and %.1f m, B from %.1f in %.2f s and %.1f m (-1: not in 2.5 s); A after vehicleHandlingReset %.2f",
             gr0, grB0, gripHalf, gripZero, gr1, grB1, from[0], stopT[0], stopD[0], from[1], stopT[1], stopD[1], gr2);
    judge("W21: the grip set on one banshee makes it slide and stop later while the other stops as before, and reset gives it back", gripWhole,
          gripHalf && !gripZero && fabsf(gr0 - 1.f) < 0.01f && fabsf(grB0 - gr0) < 0.001f && fabsf(gr1 - gr0 * 0.5f) < 0.001f && fabsf(grB1 - grB0) < 0.001f &&
              gaveBack(gr2, gr0),
          stopT[1] > 0.f && stopD[1] > 1.f && (stopT[0] < 0.f || stopD[0] > stopD[1] * 1.3f), d);
    // the chassis fields, in each car's own copy of its model's chassis record (W21 research brakecreate2, storeroute): the
    // brake force at a tenth, braked from 14 m/s with the pad as above (research: about 41 m to stop against 10); the traction
    // bias at 0.95, a 4 s pull from standing (research: 2.4 m against 31.5); the low-speed traction loss at 3 times, judged by the
    // speed 1 s into the same pull, where it shows (w21r3-85de56b: 3.6 m/s against 8.0). B stock each time, a fresh pair for each.
    bool sat[2] = {};
    auto seat = [&](int i) {  // the player in the driver's seat, waited for up to 2 s (w29a-12913c7: some drives never moved)
        sat[i] = false;
        PED::SET_PED_INTO_VEHICLE(me0, fc[i], -1);
        for (ULONGLONG t0 = GetTickCount64(); !sat[i] && GetTickCount64() - t0 < 2000; WAIT(0))
            sat[i] = VEHICLE::GET_PED_IN_VEHICLE_SEAT(fc[i], -1) == me0;
        return sat[i];
    };
    // A braking run, done once more (logged) when it didn't brake: the car not 3 m/s slower 1 s in, or more than 60 m from
    // where it started (w29c-34836f1: 3 of 5 runs coasted about 30 m, the pad's brake not taken, and one car's place jumped
    // 6251 m). A run that braked and missed its check's bar still fails that check. A pair cut off ends the run
    // there (brakePair makes the pair again, the W29 brake bias check doesn't). A run that isn't seen stopping logs the car
    // every 0.1 s.
    auto brake = [&](int i, float* fromV, float* t, float* dist) {
        for (int round = 0; round < 2; round++) {
            *fromV = 0, *t = -1, *dist = 0;
            if (out()) return;
            VEHICLE::SET_VEHICLE_FIXED(fc[i]);
            seat(i);
            VEHICLE::SET_VEHICLE_ENGINE_ON(fc[i], TRUE, TRUE, FALSE);
            pump(800);
            place(fc[i]);
            pump(800);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(fc[i], 14.f, FALSE);
            pump(200);
            *fromV = ENTITY::GET_ENTITY_SPEED(fc[i]);
            const Vector3 start = ENTITY::GET_ENTITY_COORDS(fc[i], FALSE);
            float at1 = -1;
            std::string trace;  // "speed/distance/height change", with ! when the player isn't in the driver's seat
            ULONGLONG nextTrace = 0;
            bool gone = out();
            pipeAsk(i == 0 ? "w21-brake-a" : "w21-brake-b", "pad LT 2000");
            for (ULONGLONG t0 = GetTickCount64(); !gone && GetTickCount64() - t0 < 2500;) {
                WAIT(0);
                if ((gone = out())) break;
                const Vector3 now = ENTITY::GET_ENTITY_COORDS(fc[i], FALSE);
                *dist = flat(start, now);
                const float v = ENTITY::GET_ENTITY_SPEED(fc[i]);
                const ULONGLONG el = GetTickCount64() - t0;
                if (el >= nextTrace) {
                    char one[48];
                    snprintf(one, sizeof(one), " %.1f/%.1f/%.1f%s", v, *dist, now.z - start.z, VEHICLE::GET_PED_IN_VEHICLE_SEAT(fc[i], -1) == me0 ? "" : "!");
                    trace += one, nextTrace = (el / 100 + 1) * 100;
                }
                if (at1 < 0 && GetTickCount64() - t0 >= 1000) at1 = v;
                if (v < 0.5f) {
                    *t = (GetTickCount64() - t0) / 1000.f;
                    break;
                }
            }
            if (*t < 0.f) {
                const std::string line = std::string("car ") + char('A' + i) + (gone ? ", cut off" : "") + ", every 0.1 s (m/s / m gone / m up):" + trace;
                stInfo("handling: a brake run not seen stopping", line.c_str());
            }
            if (gone) return;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me0, back, FALSE, FALSE, FALSE, 0.f);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(fc[i], vec(node.x - 50.f - 8.f * i, node.y + 20.f, node.z + 0.5f), FALSE, FALSE, FALSE, 0.f);  // off the road
            pump(800);
            const bool braked = (*t > 0.f && *t <= 1.f) || (at1 >= 0.f && at1 <= *fromV - 3.f);
            if (round || (braked && *dist <= 60.f)) return;
            char st[200];
            snprintf(st, sizeof(st), "car %c: from %.1f m/s, %.1f m/s 1 s in, went %.1f m, stopped in %.2f s; player in the seat %d", 'A' + i, *fromV, at1, *dist, *t, sat[i]);
            stInfo("handling: a brake run didn't brake, done again once", st);
        }
    };
    // A fresh pair, SETUP to set A's value and say whether every value read back right, then both braked. Wrong values on two
    // cars that are there get no second pair, which would hide them. When the pair was cut off, during a run or
    // after it, the pair is made again, once, logged (b41r3-327abab and w29c-34836f1: A was gone at the end, cause not known).
    auto brakePair = [&](const char* what, auto&& setup, float fromV[2], float t[2], float dist[2]) -> bool {
        for (int round = 0; round < 2; round++) {
            freshPair();
            const bool wrong = !setup() && pairThere();
            for (int i = 0; i < 2; i++) brake(i, &fromV[i], &t[i], &dist[i]);
            const bool kept = whole(), a = ENTITY::DOES_ENTITY_EXIST(fc[0]), b = ENTITY::DOES_ENTITY_EXIST(fc[1]);
            if (round || wrong || kept) return kept;
            char st[200];
            snprintf(st, sizeof(st), "%s: A there %d, B there %d; A from %.1f m/s in %.2f s, B from %.1f in %.2f s", what, a, b, fromV[0], t[0], fromV[1], t[1]);
            stInfo("handling: the brake runs were cut off, the pair made again once", st);
        }
        return false;
    };
    auto pullFar = [&](int i, float* v1, float* v3, float* dist) {
        *v1 = 0, *v3 = 0, *dist = 0;
        if (out()) return;
        VEHICLE::SET_VEHICLE_FIXED(fc[i]);
        seat(i);
        VEHICLE::SET_VEHICLE_ENGINE_ON(fc[i], TRUE, TRUE, FALSE);
        pump(800);
        place(fc[i]);
        pump(800);
        const Vector3 start = ENTITY::GET_ENTITY_COORDS(fc[i], FALSE);
        const BOOL onWheels = VEHICLE::IS_VEHICLE_ON_ALL_WHEELS(fc[i]), dead = ENTITY::IS_ENTITY_DEAD(fc[i]);
        const float speed0 = ENTITY::GET_ENTITY_SPEED(fc[i]);
        pipeAsk(i == 0 ? "w21-pull-a" : "w21-pull-b", "pad RT 4000");
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 4000;) {
            WAIT(0);
            if (out()) return;
            const ULONGLONG el = GetTickCount64() - t0;
            if (*v1 == 0 && el >= 980) *v1 = ENTITY::GET_ENTITY_SPEED(fc[i]);
            if (*v3 == 0 && el >= 2980) *v3 = ENTITY::GET_ENTITY_SPEED(fc[i]);
        }
        *dist = flat(start, ENTITY::GET_ENTITY_COORDS(fc[i], FALSE));
        char st[220];
        snprintf(st, sizeof(st), "car %c: player in the seat %d, on all wheels %d, dead %d, speed %.1f at %.1f %.1f %.1f; went %.1f m",
                 'A' + i, sat[i], onWheels, dead, speed0, start.x, start.y, start.z, *dist);
        stInfo("handling: a pull", st);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me0, back, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(fc[i], vec(node.x - 50.f - 8.f * i, node.y + 20.f, node.z + 0.5f), FALSE, FALSE, FALSE, 0.f);
        pump(800);
    };
    // A fresh pair, SETUP as for brakePair, then both pulled. A car that never moved with the player in its seat (0.0 m in
    // 2 of 4 runs on 2026-12-21, cause not known yet: the "a pull" lines say the car's state) gets the pair made again, once,
    // logged, and so does a pair that was cut off (newpartslocal0300-e2e6cbb: B was gone during its pull
    // and "went 6251.8 m", the way to 0,0,0); a car that moved and missed the bar still fails its check.
    auto pullPair = [&](const char* what, auto&& setup, float v1[2], float v3[2], float went[2]) -> bool {
        for (int round = 0; round < 2; round++) {
            freshPair();
            const bool wrong = !setup() && pairThere();
            for (int i = 0; i < 2; i++) pullFar(i, &v1[i], &v3[i], &went[i]);
            const bool kept = whole(), a = ENTITY::DOES_ENTITY_EXIST(fc[0]), b = ENTITY::DOES_ENTITY_EXIST(fc[1]);
            const bool still = (sat[0] && went[0] < 0.1f) || (sat[1] && went[1] < 0.1f);
            if (round || wrong || (kept && !still)) return kept;
            char st[200];
            snprintf(st, sizeof(st), "%s: A there %d, went %.1f m; B there %d, went %.1f m", what, a, went[0], b, went[1]);
            stInfo("handling: a pull was cut off or a car never moved, the pair made again once", st);
        }
        return false;
    };
    {
        float bf0 = -1, bfB0 = -1, bf1 = -1, bfB1 = -1, bf2 = -1, bFrom[2] = {}, bT[2] = {-1, -1}, bD[2] = {};
        BOOL bfSet = FALSE, bfZero = FALSE, bfTen = FALSE;
        bool values = false;
        const bool both = brakePair("brake force", [&] {
            bf0 = bfB0 = bf1 = bfB1 = -1;  // a second pair is judged on its own values: a failed read leaves them alone
            vehicleHandlingGet(fc[0], VH_HANDLING_BRAKE_FORCE, &bf0), vehicleHandlingGet(fc[1], VH_HANDLING_BRAKE_FORCE, &bfB0);
            bfSet = vehicleHandlingSet(fc[0], VH_HANDLING_BRAKE_FORCE, bf0 * 0.1f), bfZero = vehicleHandlingSet(fc[0], VH_HANDLING_BRAKE_FORCE, 0.f);
            bfTen = vehicleHandlingSet(fc[0], VH_HANDLING_BRAKE_FORCE, 10.f);
            vehicleHandlingGet(fc[0], VH_HANDLING_BRAKE_FORCE, &bf1), vehicleHandlingGet(fc[1], VH_HANDLING_BRAKE_FORCE, &bfB1);
            return values = bfSet && !bfZero && !bfTen && fabsf(bf0 - 0.45f) < 0.01f && fabsf(bfB0 - bf0) < 0.001f && fabsf(bf1 - bf0 * 0.1f) < 0.0001f && fabsf(bfB1 - bfB0) < 0.001f;
        }, bFrom, bT, bD);
        vehicleHandlingReset(fc[0]);
        vehicleHandlingGet(fc[0], VH_HANDLING_BRAKE_FORCE, &bf2);
        snprintf(d, sizeof(d), "brake force A %.3f B %.3f; A to a tenth: %d (0: %d, 10: %d), now A %.4f B %.3f; braking with the pad from about 14 m/s: A from %.1f stopped in %.2f s, %.1f m, B from %.1f in %.2f s, %.1f m (-1: not in 2.5 s, the distance then is how far it went); A after vehicleHandlingReset %.3f",
                 bf0, bfB0, bfSet, bfZero, bfTen, bf1, bfB1, bFrom[0], bT[0], bD[0], bFrom[1], bT[1], bD[1], bf2);
        judge("W21: a lower brake force set on one banshee makes it stop later while the other stops as before, and reset gives it back", both,
              values && gaveBack(bf2, bf0),
              bT[1] > 0.f && bD[1] > 1.f && bD[0] > bD[1] * 1.5f, d);
    }
    {
        float tb0 = -1, tbB0 = -1, tb1 = -1, tbB1 = -1, tb2 = -1, v1[2] = {}, v3[2] = {}, went[2] = {};
        BOOL tbSet = FALSE, tbPast = FALSE;
        bool values = false;
        const bool both = pullPair("traction bias", [&] {
            tb0 = tbB0 = tb1 = tbB1 = -1;
            vehicleHandlingGet(fc[0], VH_HANDLING_TRACTION_BIAS, &tb0), vehicleHandlingGet(fc[1], VH_HANDLING_TRACTION_BIAS, &tbB0);
            tbSet = vehicleHandlingSet(fc[0], VH_HANDLING_TRACTION_BIAS, 0.95f), tbPast = vehicleHandlingSet(fc[0], VH_HANDLING_TRACTION_BIAS, 1.5f);
            vehicleHandlingGet(fc[0], VH_HANDLING_TRACTION_BIAS, &tb1), vehicleHandlingGet(fc[1], VH_HANDLING_TRACTION_BIAS, &tbB1);
            return values = tbSet && !tbPast && fabsf(tb0 - 0.5f) < 0.01f && fabsf(tbB0 - tb0) < 0.001f && fabsf(tb1 - 0.95f) < 0.0001f && fabsf(tbB1 - tbB0) < 0.001f;
        }, v1, v3, went);
        vehicleHandlingReset(fc[0]);
        vehicleHandlingGet(fc[0], VH_HANDLING_TRACTION_BIAS, &tb2);
        snprintf(d, sizeof(d), "traction bias A %.3f B %.3f; A to 0.95: %d (1.5: %d), now A %.3f B %.3f; 4 s at full throttle from standing (speed at 1 s, 3 s, distance): A %.1f, %.1f, %.1f m, B %.1f, %.1f, %.1f m (player in the seat A %d B %d); A after vehicleHandlingReset %.3f",
                 tb0, tbB0, tbSet, tbPast, tb1, tbB1, v1[0], v3[0], went[0], v1[1], v3[1], went[1], sat[0], sat[1], tb2);
        judge("W21: a traction bias set on one banshee changes how it pulls away while the other pulls away as before, and reset gives it back", both,
              values && gaveBack(tb2, tb0),
              went[1] > 15.f && went[0] < went[1] * 0.5f, d);
    }
    for (auto& f : fc)
        if (f.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&f));
    {
        float ll0 = -1, llB0 = -1, ll1 = -1, llB1 = -1, ll2 = -1, v1[2] = {}, v3[2] = {}, went[2] = {};
        BOOL llSet = FALSE, llZero = FALSE;
        bool values = false;
        const bool both = pullPair("low-speed traction loss", [&] {
            ll0 = llB0 = ll1 = llB1 = -1;
            vehicleHandlingGet(fc[0], VH_HANDLING_LOW_SPEED_TRACTION_LOSS, &ll0), vehicleHandlingGet(fc[1], VH_HANDLING_LOW_SPEED_TRACTION_LOSS, &llB0);
            llSet = vehicleHandlingSet(fc[0], VH_HANDLING_LOW_SPEED_TRACTION_LOSS, ll0 * 3.f), llZero = vehicleHandlingSet(fc[0], VH_HANDLING_LOW_SPEED_TRACTION_LOSS, 0.f);
            vehicleHandlingGet(fc[0], VH_HANDLING_LOW_SPEED_TRACTION_LOSS, &ll1), vehicleHandlingGet(fc[1], VH_HANDLING_LOW_SPEED_TRACTION_LOSS, &llB1);
            return values = llSet && !llZero && fabsf(ll0 - 0.7f) < 0.01f && fabsf(llB0 - ll0) < 0.001f && fabsf(ll1 - ll0 * 3.f) < 0.0001f && fabsf(llB1 - llB0) < 0.001f;
        }, v1, v3, went);
        vehicleHandlingReset(fc[0]);
        vehicleHandlingGet(fc[0], VH_HANDLING_LOW_SPEED_TRACTION_LOSS, &ll2);
        snprintf(d, sizeof(d), "low-speed traction loss A %.3f B %.3f; A to 3 times: %d (0: %d), now A %.3f B %.3f; 4 s at full throttle from standing (speed at 1 s, 3 s, distance): A %.1f, %.1f, %.1f m, B %.1f, %.1f, %.1f m (player in the seat A %d B %d); A after vehicleHandlingReset %.3f",
                 ll0, llB0, llSet, llZero, ll1, llB1, v1[0], v3[0], went[0], v1[1], v3[1], went[1], sat[0], sat[1], ll2);
        // the wheelspin shows at 1 s or at 3 s: four runs on 2026-12-21 had A at 3.6/8.0, 3.7/7.5, 4.0/7.4 at 1 s, and once 8.5/8.1 at
        // 1 s but 11.6/18.6 at 3 s (w29b-a785f41), so either reading counts
        judge("W21: more low-speed traction loss set on one banshee makes it slower early in a pull from standing (at 1 s or 3 s) while the other pulls away as before, and reset gives it back", both,
              values && gaveBack(ll2, ll0),
              ((v1[1] > 5.f && v1[0] < v1[1] * 0.7f) || (v3[1] > 10.f && v3[0] < v3[1] * 0.7f)), d);
    }
    // W29: the steering lock at a quarter (and its inverse beside it; at half the turn was 0.70 and 0.77 times B's in two
    // runs, too close to the bar), the player steering fully left for 1 s at 12 m/s as in the
    // turn cap check; the handbrake force at a tenth, the handbrake pulled (SET_VEHICLE_HANDBRAKE) on an empty car from 14 m/s; the wheel mass
    // at 10 times, a 4 s pull from standing. B stock each time, a fresh pair for each. The bars were set before the first run.
    {
        freshPair();
        pipeAsk("w29-turn-connect", "pad CONNECT");
        if (made && out()) freshPair();  // the answer can take 15 s, and nothing is set yet
        float sl0 = -1, slB0 = -1, sl1 = -1, slB1 = -1, sl2 = -1, turned[2] = {};
        vehicleHandlingGet(fc[0], VH_HANDLING_STEERING_LOCK, &sl0), vehicleHandlingGet(fc[1], VH_HANDLING_STEERING_LOCK, &slB0);
        const BOOL slSet = vehicleHandlingSet(fc[0], VH_HANDLING_STEERING_LOCK, sl0 * 0.25f), slPast = vehicleHandlingSet(fc[0], VH_HANDLING_STEERING_LOCK, 2.f);
        vehicleHandlingGet(fc[0], VH_HANDLING_STEERING_LOCK, &sl1), vehicleHandlingGet(fc[1], VH_HANDLING_STEERING_LOCK, &slB1);
        for (int i = 0; i < 2; i++) {
            if (out()) break;
            VEHICLE::SET_VEHICLE_FIXED(fc[i]);
            seat(i);
            VEHICLE::SET_VEHICLE_ENGINE_ON(fc[i], TRUE, TRUE, FALSE);
            vehicleHandlingSet(fc[i], VH_HANDLING_SPEED_CAP, 12.f);
            pump(800);
            place(fc[i]);
            pump(300);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(fc[i], 12.f, FALSE);
            pump(300);
            pipeAsk(i == 0 ? "w29-turn-a" : "w29-turn-b", "pad LX=-1 RT 1200");
            auto angle = [&] { const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(fc[i]); return atan2f(f.y, f.x) * 57.29578f; };
            float last = angle(), sum = 0;
            for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 1000;) {
                WAIT(0);
                if (out()) break;
                const float now = angle();
                sum += fmodf(now - last + 540.f, 360.f) - 180.f, last = now;
            }
            turned[i] = fabsf(sum);
            if (cutOff) break;
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me0, back, FALSE, FALSE, FALSE, 0.f);
            pump(800);
        }
        const bool kept = whole();
        vehicleHandlingReset(fc[0]), vehicleHandlingReset(fc[1]);
        vehicleHandlingGet(fc[0], VH_HANDLING_STEERING_LOCK, &sl2);
        snprintf(d, sizeof(d), "steering lock A %.3f B %.3f; A to a quarter: %d (2: %d), now A %.4f B %.3f; the player steering fully left for 1 s at 12 m/s: A turned %.1f degrees, B %.1f (player in the seat A %d B %d); A after vehicleHandlingReset %.3f",
                 sl0, slB0, slSet, slPast, sl1, slB1, turned[0], turned[1], sat[0], sat[1], sl2);
        judge("W29: a smaller steering lock set on one banshee makes it turn less while the other turns as before, and reset gives it back", kept,
              slSet && !slPast && fabsf(sl0 - 0.735f) < 0.01f && fabsf(slB0 - sl0) < 0.001f && fabsf(sl1 - sl0 * 0.25f) < 0.0001f && fabsf(slB1 - slB0) < 0.001f &&
                  gaveBack(sl2, sl0),
              turned[1] > 40.f && turned[0] < turned[1] * 0.75f, d);
    }
    {
        freshPair();
        float hb0 = -1, hbB0 = -1, hb1 = -1, hbB1 = -1, hb2 = -1, hFrom[2] = {}, hT[2] = {-1, -1}, hD[2] = {};
        vehicleHandlingGet(fc[0], VH_HANDLING_HANDBRAKE_FORCE, &hb0), vehicleHandlingGet(fc[1], VH_HANDLING_HANDBRAKE_FORCE, &hbB0);
        const BOOL hbSet = vehicleHandlingSet(fc[0], VH_HANDLING_HANDBRAKE_FORCE, hb0 * 0.1f), hbZero = vehicleHandlingSet(fc[0], VH_HANDLING_HANDBRAKE_FORCE, 0.f);
        vehicleHandlingGet(fc[0], VH_HANDLING_HANDBRAKE_FORCE, &hb1), vehicleHandlingGet(fc[1], VH_HANDLING_HANDBRAKE_FORCE, &hbB1);
        for (int i = 0; i < 2; i++) {
            if (out()) break;
            VEHICLE::SET_VEHICLE_FIXED(fc[i]);  // an empty car: no player input to override the handbrake (w29a-12913c7: with the player in, neither stopped)
            pump(800);
            place(fc[i]);
            pump(800);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(fc[i], 14.f, FALSE);
            pump(200);
            hFrom[i] = ENTITY::GET_ENTITY_SPEED(fc[i]);
            const Vector3 start = ENTITY::GET_ENTITY_COORDS(fc[i], FALSE);
            VEHICLE::SET_VEHICLE_HANDBRAKE(fc[i], TRUE);
            for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 3000;) {
                WAIT(0);
                if (out()) break;
                hD[i] = flat(start, ENTITY::GET_ENTITY_COORDS(fc[i], FALSE));
                if (ENTITY::GET_ENTITY_SPEED(fc[i]) < 0.5f) {
                    hT[i] = (GetTickCount64() - t0) / 1000.f;
                    break;
                }
            }
            if (cutOff) break;
            VEHICLE::SET_VEHICLE_HANDBRAKE(fc[i], FALSE);
            pump(800);
        }
        const bool kept = whole();
        vehicleHandlingReset(fc[0]);
        vehicleHandlingGet(fc[0], VH_HANDLING_HANDBRAKE_FORCE, &hb2);
        snprintf(d, sizeof(d), "handbrake force A %.3f B %.3f; A to a tenth: %d (0: %d), now A %.4f B %.3f; the handbrake pulled on the empty car from about 14 m/s: A from %.1f stopped in %.2f s, %.1f m, B from %.1f in %.2f s, %.1f m (-1: not in 3 s, the distance then is how far it went); A after vehicleHandlingReset %.3f",
                 hb0, hbB0, hbSet, hbZero, hb1, hbB1, hFrom[0], hT[0], hD[0], hFrom[1], hT[1], hD[1], hb2);
        judge("W29: a lower handbrake force set on one banshee makes it stop later on the handbrake while the other stops as before, and reset gives it back", kept,
              hbSet && !hbZero && fabsf(hb0 - 0.5f) < 0.01f && fabsf(hbB0 - hb0) < 0.001f && fabsf(hb1 - hb0 * 0.1f) < 0.0001f && fabsf(hbB1 - hbB0) < 0.001f &&
                  gaveBack(hb2, hb0),
              hT[1] > 0.f && hD[1] > 1.f && hD[0] > hD[1] * 1.5f, d);
    }
    {
        // 40 times: at 10 times A's speed 1 s in was 0.83, 0.71 and 0.83 times B's, too close to the bar
        float wm0 = -1, wmB0 = -1, wm1 = -1, wmB1 = -1, wm2 = -1, v1[2] = {}, v3[2] = {}, went[2] = {};
        BOOL wmSet = FALSE, wmZero = FALSE;
        bool values = false;
        const bool both = pullPair("wheel mass", [&] {
            wm0 = wmB0 = wm1 = wmB1 = -1;
            vehicleHandlingGet(fc[0], VH_HANDLING_WHEEL_MASS, &wm0), vehicleHandlingGet(fc[1], VH_HANDLING_WHEEL_MASS, &wmB0);
            wmSet = vehicleHandlingSet(fc[0], VH_HANDLING_WHEEL_MASS, wm0 * 40.f), wmZero = vehicleHandlingSet(fc[0], VH_HANDLING_WHEEL_MASS, 0.f);
            vehicleHandlingGet(fc[0], VH_HANDLING_WHEEL_MASS, &wm1), vehicleHandlingGet(fc[1], VH_HANDLING_WHEEL_MASS, &wmB1);
            return values = wmSet && !wmZero && fabsf(wm0 - 19.f) < 0.5f && fabsf(wmB0 - wm0) < 0.001f && fabsf(wm1 - wm0 * 40.f) < 0.01f && fabsf(wmB1 - wmB0) < 0.001f;
        }, v1, v3, went);
        vehicleHandlingReset(fc[0]);
        vehicleHandlingGet(fc[0], VH_HANDLING_WHEEL_MASS, &wm2);
        snprintf(d, sizeof(d), "wheel mass A %.1f B %.1f; A to 40 times: %d (0: %d), now A %.1f B %.1f; 4 s at full throttle from standing (speed at 1 s, 3 s, distance): A %.1f, %.1f, %.1f m, B %.1f, %.1f, %.1f m (player in the seat A %d B %d); A after vehicleHandlingReset %.1f",
                 wm0, wmB0, wmSet, wmZero, wm1, wmB1, v1[0], v3[0], went[0], v1[1], v3[1], went[1], sat[0], sat[1], wm2);
        judge("W29: heavier wheels set on one banshee make it slower 1 s into a pull from standing while the other pulls away as before, and reset gives them back", both,
              values && gaveBack(wm2, wm0),
              v1[1] > 5.f && v1[0] < v1[1] * 0.85f, d);
    }
    // the brake bias at 0.1, braked with the pad from 14 m/s as the brake force check is. Judged by the time to stop: b41r3-327abab
    // had 1.16 s against B's 0.67 (7.7 m against 4.8). Two stock cars stopped 4.9 and 6.2 m on (w29b-f39ac69) and B once after 2.9 m
    // (w29b-a785f41), so the two runs only compare when A stops at all, B stops in 0.5 to 0.9 s and both start within 0.5 m/s of each other. The
    // pair is made again once when they don't or a car is gone, and then it is SETUP: nothing was learned about the brakes.
    {
        float bb0 = -1, bbB0 = -1, bb1 = -1, bbB1 = -1, bb2 = -1, bbF[2] = {}, bbT[2] = {-1, -1}, bbD[2] = {};
        BOOL bbSet = FALSE, bbPast = FALSE;
        bool steady = false, values = false;
        for (int round = 0; round < 2; round++) {
            freshPair();
            bb0 = bbB0 = bb1 = bbB1 = -1;
            vehicleHandlingGet(fc[0], VH_HANDLING_BRAKE_BIAS, &bb0), vehicleHandlingGet(fc[1], VH_HANDLING_BRAKE_BIAS, &bbB0);
            bbSet = vehicleHandlingSet(fc[0], VH_HANDLING_BRAKE_BIAS, 0.1f), bbPast = vehicleHandlingSet(fc[0], VH_HANDLING_BRAKE_BIAS, 1.5f);
            vehicleHandlingGet(fc[0], VH_HANDLING_BRAKE_BIAS, &bb1), vehicleHandlingGet(fc[1], VH_HANDLING_BRAKE_BIAS, &bbB1);
            values = bbSet && !bbPast && fabsf(bb0 - 0.58f) < 0.01f && fabsf(bbB0 - bb0) < 0.001f && fabsf(bb1 - 0.1f) < 0.0001f &&
                     fabsf(bbB1 - bbB0) < 0.001f;
            const bool wrong = !values && pairThere();
            for (int i = 0; i < 2; i++) brake(i, &bbF[i], &bbT[i], &bbD[i]);
            steady = bbT[0] > 0.f && bbT[1] >= 0.5f && bbT[1] <= 0.9f && fabsf(bbF[0] - bbF[1]) <= 0.5f;
            if (round || wrong || (steady && whole())) break;
            snprintf(d, sizeof(d), "A from %.1f m/s in %.2f s, B from %.1f in %.2f s", bbF[0], bbT[0], bbF[1], bbT[1]);
            stInfo("handling: the brake bias runs can't be compared, the pair made again once", d);
        }
        const bool both = whole();
        vehicleHandlingReset(fc[0]);
        vehicleHandlingGet(fc[0], VH_HANDLING_BRAKE_BIAS, &bb2);
        const bool right = values && gaveBack(bb2, bb0);
        snprintf(d, sizeof(d), "brake bias A %.3f B %.3f; A to 0.1: %d (1.5: %d), now A %.3f B %.3f; braking with the pad from about 14 m/s: A from %.1f stopped in %.2f s, %.1f m, B from %.1f in %.2f s, %.1f m (player in the seat A %d B %d); A after vehicleHandlingReset %.3f",
                 bb0, bbB0, bbSet, bbPast, bb1, bbB1, bbF[0], bbT[0], bbD[0], bbF[1], bbT[1], bbD[1], sat[0], sat[1], bb2);
        const char* what = "W29: the brake bias moved to the rear on one banshee makes it stop later while the other stops as before, and reset gives it back";
        if (both && right && !steady) setupMiss(what, (std::string("the two runs can't be compared: ") + d).c_str());
        else judge(what, both, right, bbT[0] > bbT[1] * 1.25f, d);
    }
    // a held car deleted: the hold lets go (DOES_ENTITY_EXIST, the handle's component checked each frame), so a car made
    // in its place, likely in the same pool slot, keeps its own mass and nothing is written through the old one
    // A fresh car for it: the part's own B, driven off the road's end many times by now, had no mass ViceHook could read in
    // 3 of 6 runs on 2026-12-21 (w29a-12913c7, w29b-a785f41, margin-de43249), so the check never started.
    if (cutOff || playerOut()) settle();
    float mh = -1, mc0 = -1, mc1 = -1;
    bool died = false;
    auto watch = [&](ULONGLONG ms) {  // a pump that looks each frame, as the runs above do
        for (const ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < ms;) {
            WAIT(0);
            died |= playerOut();
        }
    };
    if (car[1].valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car[1]));
    Entity fresh{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &fresh);
    const bool freshMade = ENTITY::DOES_ENTITY_EXIST(fresh);
    watch(1000);
    const BOOL heldSet = vehicleHandlingSet(fresh, VH_HANDLING_MASS, 9999.f);
    watch(300);
    vehicleHandlingGet(fresh, VH_HANDLING_MASS, &mh);
    const bool freshThere = ENTITY::DOES_ENTITY_EXIST(fresh);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&fresh));
    watch(1000);
    Entity next{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &next);
    const bool nextMade = ENTITY::DOES_ENTITY_EXIST(next);
    watch(300);
    vehicleHandlingGet(next, VH_HANDLING_MASS, &mc0);
    watch(1500);
    vehicleHandlingGet(next, VH_HANDLING_MASS, &mc1);
    const bool nextThere = ENTITY::DOES_ENTITY_EXIST(next);
    snprintf(d, sizeof(d), "a fresh banshee's mass set to 9999: %d, read %.1f; it deleted; a banshee made in its place: mass %.1f, then %.1f after 1.5 s",
             heldSet, mh, mc0, mc1);
    // the safety part is strict: the new car must keep its own mass (B's own read of 9999 is the known issue, not asked).
    // "Its own" as own() above has it: within 5% of stock and nowhere near the held 9999, as an unheld car's mass drifts
    // by itself (w21-6665fc3-r2: 1538.3 here failed the old exact 1565 +-1, the hold having let go as it should)
    auto ownMass = [](float m) { return fabsf(m - 1565.f) < 1565.f * 0.05f && fabsf(m - 9999.f) > 1000.f; };
    // The player dead, a black picture or a car the game took away is SETUP, unless a mass that was read is wrong, or the
    // hold wasn't taken on a car that is there.
    const bool heldLost = died || (freshMade && !freshThere) || (nextMade && !nextThere);
    const bool heldWrong = (freshThere && !heldSet) || (mc0 >= 0.f && !ownMass(mc0)) || (mc1 >= 0.f && !ownMass(mc1));
    const char* heldWhat = "W21: a held car deleted lets its hold go: a car made in its place keeps its own mass";
    if (heldLost && !heldWrong && !(heldSet && ownMass(mc0) && ownMass(mc1)))
        setupMiss(heldWhat, (std::string("a car is gone, the player died or the screen went black: ") + d).c_str());
    else check(heldWhat, heldSet && ownMass(mc0) && ownMass(mc1), d);
    if (next.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&next));
    if (car[0].valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car[0]));
}

void selftestDrive() {
    using namespace drive;
    // "drive" runs every step; "drive lights boat" (any of 0x400, 0x4000, 0x100000, lights, blocked, gps, heli, plane, boat)
    // runs the setup and the first wander, then only those.
    bool read = false;
    const std::string word = readFileText(besideMe(kWordFile), &read);
    std::string only = word.find("drive") == std::string::npos ? "" : word.substr(word.find("drive") + 5);
    only.erase(0, only.find_first_not_of(" \t\r\n"));
    auto want = [&](const char* step) { return only.empty() || (" " + only + " ").find(std::string(" ") + step + " ") != std::string::npos; };
    char d[4000];  // INFO lines are built with snprintf at an offset, so keep it well over their length
    Ped p = me();
    const Vector3 spot = vec(-2328.3533f, -5819.5137f, 1.24108f);  // W10's spot: its collision is known to load
    // Right after loading, the penthouse stool doesn't let go (tries 1 and 3), so wait first. If the fixture still
    // leaves the player there, let go and move again ourselves, as try 2 did.
    pump(5000);
    std::string why;
    const bool ready = fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    int moves = 0;
    for (; moves < 5 && flat(ENTITY::GET_ENTITY_COORDS(p, FALSE), spot) > 50.f; moves++) {
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
        if (ENTITY::IS_ENTITY_ATTACHED(p)) ENTITY::DETACH_ENTITY(p, TRUE, TRUE);
        STREAMING::NEW_LOAD_SCENE_STOP();
        STREAMING::CLEAR_FOCUS();
        INTERIOR::CLEAR_ROOM_FOR_ENTITY(p);
        ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        pump(500);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(spot.x, spot.y, spot.z + 1.5f), FALSE, FALSE, FALSE, 0.f);
        STREAMING::REQUEST_COLLISION_AT_COORD(spot);
        pump(2000);
    }
    if (moves)
        for (int i = 0; i < 200 && !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(p); i++) pump(100), STREAMING::REQUEST_COLLISION_AT_COORD(spot);
    pump(moves ? 3000 : 0);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    snprintf(d, sizeof(d), "fixture onfoot %s, then %d moves of our own; at %.1f %.1f %.1f, %.1f m from the spot",
             ready ? "took" : why.c_str(), moves, at.x, at.y, at.z, flat(at, spot));
    stInfo("drive: setup", d);
    check("drive: the player is at the road spot", flat(at, spot) < 50.f, d);
    if (flat(at, spot) >= 50.f) return;
    // The nearest road node and its heading. Out values as the game writes them: a vector of two cells, then a float.
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    const BOOL found = vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE),
                                        reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE);
    // A first guess at the road's direction, the heading taken as radians (try 4 showed degrees was wrong); the
    // first wander below measures it.
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    snprintf(d, sizeof(d), "found %d at %.1f %.1f %.1f heading %.1f, %.1f m from the player", found, node.x, node.y, node.z,
             heading[0], flat(node, ENTITY::GET_ENTITY_COORDS(p, FALSE)));
    check("drive: a road node near the player", found && flat(node, ENTITY::GET_ENTITY_COORDS(p, FALSE)) < 200.f, d);
    if (!found) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    Entity car{}, driver{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
    spawnPed(kDriver, vec(node.x + 3.f, node.y, node.z + 0.5f), 0.f, &driver);
    if (driver.valid() && car.valid()) {
        PED::SET_PED_INTO_VEHICLE(driver, car, -1);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(driver, TRUE);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
    }
    pump(1000);
    const bool seated = car.valid() && driver.valid() && VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) == driver;
    snprintf(d, sizeof(d), "car %d, driver %d, in seat -1 %d", car.valid(), driver.valid(), seated);
    check("drive: a car and a driver in its seat -1", seated, d);
    if (!seated) return;

    // The scripts' most common wander style (0x104087, 73 calls): the car drives off.
    place(car);
    TASK::TASK_VEHICLE_DRIVE_WANDER(driver, car, 15.f, 0x104087, FALSE);
    Run base = watch(car, 8000);
    snprintf(d, sizeof(d), "moved %.1f m, top %.1f m/s", base.moved, base.top);
    check("drive: wander with 0x104087 drives", base.moved > 15.f && base.top > 3.f, d);
    {
        // The road's direction is where that wander went; the heading for placing the car is the car's own.
        const Vector3 end = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        const float len = flat(end, node);
        if (len > 10.f) g_dx = (end.x - node.x) / len, g_dy = (end.y - node.y) / len, g_heading = ENTITY::GET_ENTITY_HEADING(car);
        snprintf(d, sizeof(d), "road direction %.2f %.2f from the wander, car heading %.3f; the node's heading was %.3f", g_dx, g_dy,
                 g_heading, heading[0]);
        stInfo("drive: road direction", d);
    }

    // 0x400: to a point 40 m ahead, with and without it. Backwards shows as a negative forward speed.
    if (want("0x400")) {
        place(car);
        TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver, car, ahead(40.f), 6.f, 0, 0, 0x400, 4.f, -1.f);
        Run rev = watch(car, 6000);
        place(car);
        TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver, car, ahead(40.f), 6.f, 0, 0, 0, 4.f, -1.f);
        Run fwd = watch(car, 6000);
        snprintf(d, sizeof(d), "with 0x400: forward speed from %.1f to %.1f m/s, moved %.1f m; without: %.1f to %.1f, moved %.1f m",
                 rev.backMin, rev.fwdMax, rev.moved, fwd.backMin, fwd.fwdMax, fwd.moved);
        stInfo("drive: 0x400", d);
        check("drive: 0x400 drives backwards (and without it, forwards)", rev.backMin < -1.f && fwd.fwdMax > 1.f, d);
    }

    // 0x4000: wander at 40 m/s, with and without it. The 0x100000 step reads the "with" run too.
    Run with14{};
    if (want("0x4000")) {
        place(car);
        TASK::TASK_VEHICLE_DRIVE_WANDER(driver, car, 40.f, 0x104083, FALSE);
        with14 = watch(car, 10000);
        place(car);
        TASK::TASK_VEHICLE_DRIVE_WANDER(driver, car, 40.f, 0x100083, FALSE);
        Run without14 = watch(car, 10000);
        snprintf(d, sizeof(d), "top speed with 0x4000 %.1f m/s (moved %.1f m), without %.1f m/s (moved %.1f m)", with14.top,
                 with14.moved, without14.top, without14.moved);
        stInfo("drive: 0x4000", d);
    }

    // 0x100000: in 280 of 400 script styles. Wander with and without it.
    if (want("0x100000")) {
        place(car);
        TASK::TASK_VEHICLE_DRIVE_WANDER(driver, car, 15.f, 0x4083, FALSE);
        Run no20 = watch(car, 8000);
        snprintf(d, sizeof(d), "wander 0x104083: moved %.1f m, top %.1f m/s; 0x4083: moved %.1f m, top %.1f m/s", with14.moved,
                 with14.top, no20.moved, no20.top);
        stInfo("drive: 0x100000", d);
    }

    // 0x80: two wanders of 30 s, with and without it, to find a light (the game's own stopped-at-lights check). Then
    // four drives through that light, with and without 0x80 in turn, so each meets the light in more than one phase.
    if (want("lights")) {
        {
            const Lights with = lights(driver, car, 0x104087, 30000), without = lights(driver, car, 0x104007, 30000);
            int n = snprintf(d, sizeof(d), "30 s wanders: 0x104087 at lights %.1f s (still %.1f s, moved %.0f m); 0x104007 %.1f s "
                             "(still %.1f s, moved %.0f m)", with.atLights, with.still, with.moved, without.atLights, without.still,
                             without.moved);
            // The light the wanders found, and when the part runs chosen steps only, also the two lights tries 7 and 8
            // found (try 9's wanders found none). Each gets drives with and without 0x80 in turn.
            struct Light { Vector3 at, dir; };
            std::vector<Light> found;
            const Lights& lit = with.seen ? with : without;
            if (lit.seen && flat(lit.light, node) < 250.f) found.push_back({lit.light, lit.dir});
            if (!only.empty())
                for (Vector3 known : {vec(-2397.f, -5867.f, node.z), vec(-2191.f, -5767.f, node.z)}) {
                    const float len = flat(known, node);
                    if (len > 10.f && len < 250.f)
                        found.push_back({known, vec((known.x - node.x) / len, (known.y - node.y) / len, 0.f)});
                }
            if (found.empty()) snprintf(d + n, sizeof(d) - n, "; no light within 250 m");
            for (const Light& l : found) {
                n += snprintf(d + n, sizeof(d) - n, "; a light at %.0f %.0f, %.0f m from the road spot:", l.at.x, l.at.y,
                              flat(l.at, node));
                for (int i = 0; i < (only.empty() ? 4 : 6) && n < (int)sizeof(d) - 300; i++) {
                    const int style = i % 2 ? 0x104007 : 0x104087;
                    const Through r = through(driver, car, style, l.at, l.dir, 35000);
                    n += snprintf(d + n, sizeof(d) - n, " %s: at lights %.1f s, still near it %.1f s, still anywhere %.1f s, "
                                  "closest to the goal %.0f m, %.0f m left, light/goal every 7 s%s;",
                                  style == 0x104087 ? "with" : "without", r.atLights, r.still, r.stillAny, r.nearest, r.left, r.trace);
                }
            }
            stInfo("drive: 0x80", d);
        }
    }

    // Something in the way 30 m ahead on a drive to 70 m: a car with a driver, frozen in place, then a standing ped.
    if (want("blocked")) {
        Entity parked{}, sitter{}, walker{};
        spawnVehicle(kCar, ahead(30.f), g_heading, &parked);
        spawnPed(kDriver, vec(node.x + 3.f, node.y + 3.f, node.z + 0.5f), 0.f, &sitter);
        if (parked.valid() && sitter.valid()) {
            PED::SET_PED_INTO_VEHICLE(sitter, parked, -1);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(sitter, TRUE);
            VEHICLE::SET_VEHICLE_ENGINE_ON(parked, TRUE, TRUE, FALSE);
            const Blocked stop = blocked(driver, car, parked, 0x1), swerve = blocked(driver, car, parked, 0x4),
                          none = blocked(driver, car, parked, 0);
            int n = snprintf(d, sizeof(d), "a car with a driver 30 m ahead; ");
            n += describe(d + n, sizeof(d) - n, "0x1", stop);
            n += describe(d + n, sizeof(d) - n, "; 0x4", swerve);
            describe(d + n, sizeof(d) - n, "; 0", none);
            stInfo("drive: 0x1 and 0x4", d);
            check("drive: the car drives toward the road 70 m ahead (no flags)", none.moved > 5.f, d);
        } else {
            check("drive: a car with a driver in the way", false, "spawn gave none");
        }
        for (Entity e : {sitter, parked})
            if (e.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
        spawnPed(kDriver, ahead(30.f), 0.f, &walker);
        if (walker.valid()) {
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(walker, TRUE);
            TASK::TASK_STAND_STILL(walker, -1);
            const Blocked stop = blocked(driver, car, walker, 0x2), none = blocked(driver, car, walker, 0);
            int n = snprintf(d, sizeof(d), "a ped standing 30 m ahead; ");
            n += describe(d + n, sizeof(d) - n, "0x2", stop);
            describe(d + n, sizeof(d) - n, "; 0", none);
            stInfo("drive: 0x2", d);
            ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&walker));
        } else {
            check("drive: a ped in the road", false, "spawnPed gave none");
        }
    }

    // 0x4000000 (GPS): to a point 150 m ahead and 80 m to the side, with and without it.
    if (want("gps")) {
        {
            const Vector3 down = ahead(150.f), side = vec(down.x + g_dy * 80.f, down.y - g_dx * 80.f, down.z);
            place(car);
            TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver, car, side, 12.f, 0, 0, 0x4104087, 6.f, -1.f);
            Run gps = watch(car, 15000);
            const float gpsLeft = flat(ENTITY::GET_ENTITY_COORDS(car, FALSE), side);
            place(car);
            TASK::TASK_VEHICLE_DRIVE_TO_COORD(driver, car, side, 12.f, 0, 0, 0x104087, 6.f, -1.f);
            Run plain = watch(car, 15000);
            const float plainLeft = flat(ENTITY::GET_ENTITY_COORDS(car, FALSE), side);
            snprintf(d, sizeof(d), "to a point %.0f m away off the road: with 0x4000000 moved %.1f m, %.1f m left; without %.1f m, %.1f m left",
                     flat(g_node, side), gps.moved, gpsLeft, plain.moved, plainLeft);
            stInfo("drive: 0x4000000", d);
        }
    }

    // A heli: mission 4 to a point 200 m ahead at height 40; the two vectors GTA V doesn't have are left at 0.
    Entity heli{}, pilot{};
    if (want("heli")) {
        const Vector3 up = vec(node.x, node.y, node.z + 50.f), target = ahead(200.f);
        spawnVehicle(kHeli, up, g_heading, &heli);
        spawnPed(kDriver, vec(node.x + 4.f, node.y, node.z + 0.5f), 0.f, &pilot);
        if (heli.valid() && pilot.valid()) {
            PED::SET_PED_INTO_VEHICLE(pilot, heli, -1);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(pilot, TRUE);
            VEHICLE::SET_VEHICLE_ENGINE_ON(heli, TRUE, TRUE, FALSE);
            TASK::TASK_HELI_MISSION(pilot, heli, Entity{}, Entity{}, vec(target.x, target.y, target.z + 40.f), 4, 15.f, 5.f, -1.f,
                                    40, -1.f, 0, vec(0, 0, 0), vec(0, 0, 0));
            const float start = flat(up, target);
            pump(20000);
            const Vector3 at = ENTITY::GET_ENTITY_COORDS(heli, FALSE);
            const float high = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(heli, TRUE), left = flat(at, target);
            snprintf(d, sizeof(d), "after 20 s: %.1f m above the ground, %.1f of %.1f m left to the target", high, left, start);
            stInfo("drive: heli mission 4", d);
            check("drive: a heli given mission 4 flies toward its target and stays up", high > 10.f && left < start * 0.6f, d);
        } else {
            snprintf(d, sizeof(d), "heli %d, pilot %d", heli.valid(), pilot.valid());
            check("drive: a heli and a pilot", false, d);
        }
    }

    // A plane: mission 4 to a point 1,500 m ahead at height 100, started 150 m up at 40 m/s.
    Entity plane{}, flyer{};
    if (want("plane")) {
        const Vector3 high = vec(node.x, node.y, node.z + 150.f), runway = ahead(1500.f);
        spawnVehicle(kPlane, high, g_heading, &plane);
        spawnPed(kDriver, vec(node.x + 5.f, node.y, node.z + 0.5f), 0.f, &flyer);
        if (plane.valid() && flyer.valid()) {
            PED::SET_PED_INTO_VEHICLE(flyer, plane, -1);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(flyer, TRUE);
            VEHICLE::SET_VEHICLE_ENGINE_ON(plane, TRUE, TRUE, FALSE);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(plane, 40.f, FALSE);
            TASK::TASK_PLANE_MISSION(flyer, plane, Entity{}, Entity{}, vec(runway.x, runway.y, runway.z + 100.f), 4, 40.f, 50.f, -1.f,
                                     100, vec(0, 0, 0), vec(0, 0, 0));
            const float start = flat(high, runway);
            pump(20000);
            const Vector3 at = ENTITY::GET_ENTITY_COORDS(plane, FALSE);
            const float up = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(plane, TRUE), left = flat(at, runway);
            snprintf(d, sizeof(d), "after 20 s: %.1f m above the ground, %.1f of %.1f m left to the target", up, left, start);
            stInfo("drive: plane mission 4", d);
            check("drive: a plane given mission 4 flies toward its target and stays up", up > 30.f && left < start - 300.f, d);
        } else {
            snprintf(d, sizeof(d), "plane %d, pilot %d", plane.valid(), flyer.valid());
            check("drive: a plane and a pilot", false, d);
        }
    }

    // A boat. Try 5's boat sat still in water 140 m from the road, maybe a pool or a canal, maybe anchored for being
    // far from the player. So: open water (water every 15 m out to 150 m, and 30 m to each side of the start), the
    // anchor off, and the player aboard as a passenger so the water around it streams in. Mission 4 to the water 150 m
    // out, then the plain drive task, then a push as the control that the boat can move at all.
    Entity boat{}, skipper{};
    if (want("boat")) {
        Vector3 sea{}, out{};
        bool wet = false;
        auto water = [](float x, float y, float* h) { return WATER::GET_WATER_HEIGHT(vec(x, y, 50.f), reinterpret_cast<Any>(h)) != 0; };
        for (int ring = 100; ring <= 1500 && !wet; ring += 100)
            for (int k = 0; k < 24 && !wet; k++) {
                const float t = k * 3.14159265f / 12.f, cx = cosf(t), cy = sinf(t);
                const float ax = node.x + cx * ring, ay = node.y + cy * ring;
                float h = 0.f, h0 = 0.f;
                bool open = water(ax, ay, &h0) && water(ax - cy * 30.f, ay + cx * 30.f, &h) && water(ax + cy * 30.f, ay - cx * 30.f, &h);
                for (int m = 15; open && m <= 150; m += 15) open = water(ax + cx * m, ay + cy * m, &h);
                if (open) sea = vec(ax, ay, h0), out = vec(ax + cx * 150.f, ay + cy * 150.f, h), wet = true;
            }
        if (!wet) {
            check("drive: open water for a boat within 1,500 m", false, "GET_WATER_HEIGHT found none 150 m long");
        } else {
            spawnVehicle(kBoat, vec(sea.x, sea.y, sea.z + 1.f), 0.f, &boat);
            spawnPed(kDriver, vec(sea.x, sea.y, sea.z + 2.f), 0.f, &skipper);
            if (boat.valid() && skipper.valid()) {
                ENTITY::SET_ENTITY_HEADING(boat, atan2f(-(out.x - sea.x), out.y - sea.y));
                // The player is held above the boat (tries 6 to 8: the player and the skipper never both kept a seat).
                ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
                ENTITY::SET_ENTITY_INVINCIBLE(p, TRUE);
                hover(p, boat);
                for (int i = 0; i < 3 && VEHICLE::GET_PED_IN_VEHICLE_SEAT(boat, -1) != skipper; i++)
                    PED::SET_PED_INTO_VEHICLE(skipper, boat, -1), pump(500);
                PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(skipper, TRUE);
                VEHICLE::SET_BOAT_ANCHOR(boat, FALSE);
                VEHICLE::SET_BOAT_LOW_LOD_ANCHOR_DISTANCE(boat, 9999.f);
                VEHICLE::SET_VEHICLE_ENGINE_ON(boat, TRUE, TRUE, FALSE);
                STREAMING::REQUEST_COLLISION_AT_COORD(sea);
                pump(3000);
                const bool aboard = VEHICLE::GET_PED_IN_VEHICLE_SEAT(boat, -1) == skipper;
                const Vector3 start = ENTITY::GET_ENTITY_COORDS(boat, FALSE);
                // As the scripts call it: mission 4, radius 20, flags 7, and a last vector (the scripts' calls are 15 cells, one
            // vector more than GTA V's; tries 5 to 9 left it out), for 40 s. Try 7's boat moved under it at 8.4 m/s but
                // ended further away, so the closest it came and the distance every 10 s say whether it was turning to go.
                const float from = flat(start, out);
                vh::invoke<void>(0xED8319C0EA379FECull, skipper, boat, Entity{}, Entity{}, out, 4, 10.f, 0x104087, 20.f, 7, vec(0, 0, 0));
                const Sail m4 = sail(boat, start, out, 40000, p);
                snprintf(d, sizeof(d), "open water at %.0f %.0f, %.0f m from the road; skipper aboard %d, player held above: in 40 s "
                         "moved %.1f m (top %.1f m/s), closest %.1f of %.1f m, %.1f m left at the end (every 10 s:%s), in water %d",
                         sea.x, sea.y, flat(sea, node), aboard, m4.moved, m4.top, m4.nearest, from, m4.left, m4.trace,
                         ENTITY::IS_ENTITY_IN_WATER(boat));
                stInfo("drive: boat mission 4", d);
                check("drive: a boat given mission 4 heads to its target", m4.nearest < from - 50.f, d);
                // Mission 4 again with flags 0, for 30 s.
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(boat, start, FALSE, FALSE, FALSE, 0.f);
                VEHICLE::SET_VEHICLE_FORWARD_SPEED(boat, 0.f, FALSE);
                pump(1000);
                vh::invoke<void>(0xED8319C0EA379FECull, skipper, boat, Entity{}, Entity{}, out, 4, 10.f, 0x104087, 20.f, 0, vec(0, 0, 0));
                const Sail m0 = sail(boat, start, out, 30000, p);
                snprintf(d, sizeof(d), "mission 4 with flags 0: in 30 s moved %.1f m (top %.1f m/s), closest %.1f of %.1f m, %.1f m left "
                         "(every 10 s:%s)", m0.moved, m0.top, m0.nearest, from, m0.left, m0.trace);
                stInfo("drive: boat mission 4, flags 0", d);
                // The plain drive task from the same start.
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(boat, start, FALSE, FALSE, FALSE, 0.f);
                VEHICLE::SET_VEHICLE_FORWARD_SPEED(boat, 0.f, FALSE);
                pump(1000);
                TASK::TASK_VEHICLE_DRIVE_TO_COORD(skipper, boat, out, 10.f, 0, 0, 0x104087, 20.f, -1.f);
                const Sail plain = sail(boat, start, out, 20000, p);
                // The control: no task, a push of 8 m/s.
                TASK::CLEAR_PED_TASKS(skipper, FALSE, FALSE);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(boat, start, FALSE, FALSE, FALSE, 0.f);
                pump(1000);
                VEHICLE::SET_VEHICLE_FORWARD_SPEED(boat, 8.f, FALSE);
                const Sail push = sail(boat, start, out, 3000, p);
                snprintf(d, sizeof(d), "the plain drive task: moved %.1f m in 20 s (top %.1f m/s); a push of 8 m/s with no task: "
                         "moved %.1f m in 3 s", plain.moved, plain.top, push.moved);
                stInfo("drive: boat drive to coord", d);
            } else {
                snprintf(d, sizeof(d), "boat %d, skipper %d", boat.valid(), skipper.valid());
                check("drive: a boat and a skipper", false, d);
            }
            // The player back on the road.
            ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
            ENTITY::SET_ENTITY_INVINCIBLE(p, FALSE);
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
            pump(1500);
        }
    }

    for (Entity e : {driver, car, pilot, heli, flyer, plane, skipper, boat})
        if (e.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
}

// ---- part "textlabel": W2, text labels from plugins (textLabelSet, textLabelGet, textLabelClear). The pause list's
// Settings row gets a long label of ours: the game's own reader gives it back, ViceHook.log says the game looked it up,
// and a picture of the pause menu shows it (tests/shots/label-set.json). Then the plugins are reloaded, which clears a
// plugin's labels: the new instance of this plugin (shots\label-reloaded beside it) reads the game's own "Settings"
// back and pictures the menu again (label-stock.json: no text where ours was). The pause menu holds the scripts, so
// the run script opens it, takes the picture and closes it ("selftest: pausepic NAME", tools/live.py).
constexpr uint32_t kSettingsLabel = 0x2226FB22;
const char kLongLabel[] = "VICEHOOK LABEL TEST VICEHOOK LABEL TEST";
bool pausePicture(const char* name) {
    logLine((std::string("selftest: pausepic ") + name).c_str());
    const std::wstring done = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".done";
    for (ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end; WAIT(250))
        if (DeleteFileW(done.c_str())) {
            pump(2000);  // back in the world
            return true;
        }
    return false;
}
// The map's index (its filter list): the run script opens it with the pad, pictures the map and each tab, and goes
// back to the game ("selftest: pausemappic NAME", tools/live.py), as the pause menu holds this script meanwhile.
// Pictures pausemap-map and pausemap-01 on (tests/shots/pausemap-map.json, pausemap.json).
void selftestPauseMap() {
    logLine("selftest: pausemappic pausemap");
    const std::wstring done = besideMe(L"shots\\pausemap.done"), none = besideMe(L"shots\\pausemap.none");
    std::string why = "no answer within 120 s";
    bool ok = false;
    for (ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end; WAIT(250)) {
        if (DeleteFileW(done.c_str())) {
            ok = true, why = "pictured";
            break;
        }
        if (GetFileAttributesW(none.c_str()) != INVALID_FILE_ATTRIBUTES) {
            bool read = false;
            why = readFileText(none, &read);
            DeleteFileW(none.c_str());
            break;
        }
    }
    pump(2000);  // back in the world
    check("pausemap: the run script opened the map's index by pad and pictured it (pictures pausemap-map, pausemap-01 on)",
          ok, why.c_str());
}
void selftestTextLabel() {
    if (lacks("textLabelSet")) return check("W2: text labels", false, "this ViceHook.dll has no textLabelSet");
    char text[600], d[800];
    const std::wstring marker = besideMe(L"shots\\label-reloaded");
    if (GetFileAttributesW(marker.c_str()) == INVALID_FILE_ATTRIBUTES) {
        int n = textLabelGet(kSettingsLabel, text, sizeof(text));
        const std::string stock(text);
        const bool set = textLabelSet(kSettingsLabel, kLongLabel);
        textLabelGet(kSettingsLabel, text, sizeof(text));
        snprintf(d, sizeof(d), "before: '%s' (%d), set %d, the game's reader now: '%s'", stock.c_str(), n, set, text);
        check("W2: textLabelSet, and the game's own reader gives our text", set && !strcmp(text, kLongLabel), d);
        const bool shot = pausePicture("label-set");
        bool ok = false;
        const std::string log = readFileText(besideMe(L"ViceHook.log"), &ok);
        const bool asked = log.find("text labels: the game asked for label 2226FB22") != std::string::npos;
        check("W2: the pause menu showed, and the game asked for our label (picture label-set)", shot && asked,
              asked ? "ViceHook.log: the game asked for label 2226FB22" : "the game never asked for it");
        textLabelSet(kSettingsLabel, "VICEHOOK CHANGED");
        textLabelGet(kSettingsLabel, text, sizeof(text));
        check("W2: a set label changed again", !strcmp(text, "VICEHOOK CHANGED"), text);
        textLabelClear(kSettingsLabel);
        textLabelGet(kSettingsLabel, text, sizeof(text));
        check("W2: textLabelClear gives the game's text back", !stock.empty() && stock == text, text);
        textLabelSet(kSettingsLabel, kLongLabel);
        CloseHandle(CreateFileW(marker.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
        logLine("selftest: textlabel: the label set again, reloading the plugins");
        carryOverReload();
        logLine("selftest: pipeask label-reload reload");  // this instance goes; the next one goes on below
        for (;;) WAIT(1000);
    }
    DeleteFileW(marker.c_str());
    textLabelGet(kSettingsLabel, text, sizeof(text));
    check("W2: a plugin reload clears its labels (the game's own text is back)", !strcmp(text, "Settings"), text);
    const bool shot = pausePicture("label-stock");
    check("W2: the pause menu again (picture label-stock)", shot, shot ? "taken" : "not taken");
}

// ---- part "loose": C1 and C4, loose files through vicerpf_mods.dll (loose\<mod>\<mount>\<path> in the mods folder).
// The run puts loose\c1\common\data\version.txt there with the version 930.048.020-LOOSE-C1; the game reads it at boot
// in place of the one in common.rpf. Checked in the loader's log (GetDevice gave the loose device) and in the game's
// memory (the version text is there). The needle is kept one byte up, so this plugin's own copy is never what's found.
const char kLooseNeedle[] = ":41/159/131.MPPTF.D2";  // "930.048.020-LOOSE-C1", each byte + 1
bool needleAtBody(const uint8_t* p) {
    for (size_t i = 0; i + 1 < sizeof(kLooseNeedle); i++)
        if (p[i] != static_cast<uint8_t>(kLooseNeedle[i] - 1)) return false;
    return true;
}
// How many times the needle is in [P, P + N), guarded: a region can go while it's read.
int needleCount(const uint8_t* p, size_t n) {
    int found = 0;
    const size_t len = sizeof(kLooseNeedle) - 1;
    const uint8_t first = static_cast<uint8_t>(kLooseNeedle[0] - 1);
    __try {
        for (const uint8_t* end = p + n - len; p < end;) {
            p = static_cast<const uint8_t*>(memchr(p, first, end - p));
            if (!p) break;
            if (needleAtBody(p)) found++;
            p++;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return found;
}
std::atomic<int> g_looseFound{-1};  // -1 while the scan runs
std::atomic<unsigned long long> g_looseScanned{0};
void scanForNeedle() {
    int found = 0;
    MEMORY_BASIC_INFORMATION mi;
    const DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE;
    for (uint8_t* at = reinterpret_cast<uint8_t*>(0x10000); VirtualQuery(at, &mi, sizeof(mi)) == sizeof(mi);
         at = static_cast<uint8_t*>(mi.BaseAddress) + mi.RegionSize) {
        if (mi.State == MEM_COMMIT && (mi.Protect & readable) && !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
            mi.RegionSize > sizeof(kLooseNeedle)) {
            found += needleCount(static_cast<const uint8_t*>(mi.BaseAddress), mi.RegionSize);
            g_looseScanned += mi.RegionSize;
        }
        if (static_cast<uint8_t*>(mi.BaseAddress) + mi.RegionSize < at) break;
    }
    g_looseFound = found;
}
void selftestLoose() {
    bool ok = false;
    std::string log = readFileText(besideMe(L"vicerpf_mods.log"), &ok);
    check("C1: vicerpf_mods.dll found the game's device functions", ok && log.find("loose files: GetDevice 1 found") != std::string::npos &&
          log.find("fiDeviceRelative vtable: 0000000000000000") == std::string::npos && log.find("GetDevice at ") != std::string::npos,
          ok ? "vicerpf_mods.log" : "no vicerpf_mods.log beside the plugin");
    size_t at = log.find("loose common:/data/version.txt -> ");
    std::string redirect = at == std::string::npos ? "not in vicerpf_mods.log" : log.substr(at, log.find('\n', at) - at);
    check("C1: the game asked for common:/data/version.txt and got the loose file's device", at != std::string::npos, redirect.c_str());
    std::thread(scanForNeedle).detach();
    ULONGLONG start = GetTickCount64();
    while (g_looseFound < 0 && GetTickCount64() - start < 180000) WAIT(250);
    char d[256];
    snprintf(d, sizeof(d), "930.048.020-LOOSE-C1 found %d times in %.1f GB of the game's memory, %.1f s", g_looseFound.load(),
             g_looseScanned / 1e9, (GetTickCount64() - start) / 1000.0);
    check("C1: the game read the loose version.txt (its version text is in memory)", g_looseFound > 0, d);
    // C4: with nothing but loose files and stores, the loader leaves the archive signature check on
    bool on = log.find("signature check left on") != std::string::npos && log.find("archive signature check off") == std::string::npos;
    check("C4: loose files load with the archive signature check left on", on && g_looseFound > 0,
          on ? "vicerpf_mods.log: signature check left on" : "vicerpf_mods.log: the check was turned off");
}

// ---- part "picture": W3, single UI pictures. A vehicle picture by its name (GRID_SML_L_VEH_FLAMINGO) and a 512x1024
// phone picture by its key, from the game's UI store, drawn on the overlay for an overlay picture
// (tests/shots/picture.json), then released.
void selftestPicture() {
    int byName = -2, byKey = -2;
    for (ULONGLONG end = GetTickCount64() + 15000; (byName == -2 || byKey == -2) && GetTickCount64() < end; WAIT(100)) {
        if (byName == -2) byName = createTexture("game-picture:GRID_SML_L_VEH_FLAMINGO");
        if (byKey == -2) byKey = createTexture("game-picture:#0132d0f02d2ee1ee");
    }
    char d[96];
    snprintf(d, sizeof(d), "createTexture gave %d", byName);
    check("W3: a UI picture loads by its name (game-picture:GRID_SML_L_VEH_FLAMINGO)", byName >= 0, d);
    snprintf(d, sizeof(d), "createTexture gave %d", byKey);
    check("W3: a UI picture loads by its key (game-picture:#0132d0f02d2ee1ee, 512x1024)", byKey >= 0, d);
    int w = 0, h = 0, frames = 0, ms = 0;
    for (ULONGLONG end = GetTickCount64() + 5000; byKey >= 0 && !getImageInfo(byKey, &w, &h, &frames, &ms) && GetTickCount64() < end;) {
        drawImage(byKey, 0.6f, 0.1f, 0.15f, 0, 1.f);  // drawn once, it is decoded
        WAIT(0);
    }
    snprintf(d, sizeof(d), "getImageInfo: %d x %d", w, h);
    check("W3: the picture keeps its own size", w == 512 && h == 1024, d);
    shot("picture", "overlay", [&] {
        drawImage(byName, 0.05f, 0.1f, 0.3f, 0, 1.f);
        drawImage(byKey, 0.6f, 0.1f, 0.15f, 0, 1.f);
        WAIT(0);
    });
    if (byName >= 0) releaseTexture(byName);
    if (byKey >= 0) releaseTexture(byKey);
}

// ---- part "stream": C2, loose streamed files through vicerpf_mods.dll (loose\<mod>\stream\<file> in the mods folder).
// The run puts three files there, made with vicerpf (mod pack --loose, cat --loose): mint_sign_biohazard_01a.zdr, the
// biohazard sign made three times its size (its .glb with every vertex scaled), vh_c2_sign.zdr (a new model: the
// stock biohazard sign under a new name) and am_ld_icons.ztyp with one more archetype, vh_c2_sign. Each is spawned
// alone at one spot in the air before a scripted camera and pictured: tests/shots/stream-*.json says the replaced sign
// is drawn and isn't the stock one (the added sign, the same model at its own size), and the added sign is drawn.
void selftestStream() {
    bool ok = false;
    std::string log = readFileText(besideMe(L"vicerpf_mods.log"), &ok);
    auto line = [&](const char* what) {
        size_t at = log.find(what);
        return at == std::string::npos ? std::string("not in vicerpf_mods.log") : log.substr(at, log.find('\n', at) - at);
    };
    // the log names each file by its full path: "stream <path>\<file>: replaces the game's ..." or ": added ..."
    for (const char* f : {"mint_sign_biohazard_01a.zdr: replaces", "am_ld_icons.ztyp: replaces", "vh_c2_sign.zdr: added"}) {
        std::string l = line((std::string("\\") + f).c_str());
        check((std::string("C2: the loader took stream\\") + std::string(f, strchr(f, ':'))).c_str(), l.find("not in") != 0, l.c_str());
    }
    Ped p = me();
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE), fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
    const float h = ENTITY::GET_ENTITY_HEADING(p);
    const Vector3 spot = vec(at.x + fw.x * 3.f, at.y + fw.y * 3.f, at.z + 1.5f);
    int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(spot.x - fw.x, spot.y - fw.y, spot.z), vec(0, 0, 0), 50.f, TRUE, 2);
    CAM::POINT_CAM_AT_COORD(cam, spot);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    pump(4000);  // the first scripted camera of a session shows black for a while (T1)
    shot("stream-none");
    struct Sign { const char* name; uint64_t key; const char* what; };
    const Sign signs[] = {{"stream-replaced", 0x78B7CB18F990D331ull, "the replaced prop (mint_sign_biohazard_01a)"},
                          };
    for (const Sign& s : signs) {
        Object o{};
        const bool spawned = spawnObject(s.key, spot, &o) && ENTITY::DOES_ENTITY_EXIST(o);
        if (spawned) {
            ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
            ENTITY::SET_ENTITY_COORDS(o, spot, FALSE, FALSE, FALSE, FALSE, 0.f);
            ENTITY::SET_ENTITY_HEADING(o, h + 3.14159265f);
            pump(2000);
            shot(s.name);
        }
        char d[160];
        snprintf(d, sizeof(d), "spawnObject %016llX: %s", static_cast<unsigned long long>(s.key), spawned ? "spawned" : "not spawned");
        check((std::string("C2: ") + s.what + " spawns").c_str(), spawned, d);
        if (o.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&o));
        pump(500);
    }
    // the added prop: a model the game doesn't have, vh_c2_sign (the biohazard sign's), its archetype in the loose
    // am_ld_icons.ztyp
    Object o{};
    const bool spawned = spawnObject(0xE8C26CC8D1EA0BE2ull, spot, &o) && ENTITY::DOES_ENTITY_EXIST(o);
    if (spawned) {
        ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
        ENTITY::SET_ENTITY_COORDS(o, spot, FALSE, FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(o, h + 3.14159265f);
        pump(2000);
        shot("stream-added");
    }
    check("C2: the added prop (vh_c2_sign) spawns", spawned, spawned ? "spawnObject E8C26CC8D1EA0BE2: spawned" : "spawnObject E8C26CC8D1EA0BE2: not spawned");
    if (o.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&o));
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(cam, FALSE);
}

// ---- part "anim": W7, a clip made by vicerpf's clip import (V12: the female high-heel walk's move clip with the left
// upper arm turned 1.2 rad, from its glTF animation), loose as stream\<its dictionary>.zcd, which replaces the game's
// dictionary of that name. It is played on the player. Tries 1 to 3 added a dictionary under a new name: the game
// loaded it but never played its clip. The settings block is the one ViceMenu's playClip fills (menu/pages/animations.cpp).
bool playAnim(Ped p, int dict, int clip, char* d, size_t n) {
    STREAMING::REQUEST_ANIM_DICT(dict);
    int waited = 0;
    for (; waited < 100 && !STREAMING::HAS_ANIM_DICT_LOADED(dict); waited++) pump(100);
    const bool loaded = STREAMING::HAS_ANIM_DICT_LOADED(dict);
    bool playing = false;
    if (loaded) {
        alignas(16) uint8_t b[0x100] = {};
        auto put = [&](int at, const void* v, size_t len) { memcpy(b + 8 + at, v, len); };
        const uint32_t ids[] = {static_cast<uint32_t>(dict), static_cast<uint32_t>(clip)};
        const float one = 1.f, blend = 0.125f, minusOne = -1.f;
        const int32_t forever = -1;
        const uint64_t flags[] = {1, 1, 0x8000};
        put(0, ids, 8), put(12, &one, 4), put(16, &one, 4), put(24, &blend, 4), put(28, &blend, 4), put(32, &forever, 4);
        put(48, flags, 24), put(72, &minusOne, 4);
        TASK::CLEAR_PED_TASKS(p, TRUE, FALSE);
        TASK::PLAY_ENTITY_SCRIPTED_ANIM(p, reinterpret_cast<Any>(b));
        for (int k = 0; k < 30 && !playing; k++) pump(100), playing = ENTITY::IS_ENTITY_PLAYING_ANIM(p, dict, clip, 3);
    }
    snprintf(d, n, "dictionary %08X: %s after %d ms, clip %08X %s", static_cast<unsigned>(dict), loaded ? "loaded" : "not loaded",
             waited * 100, static_cast<unsigned>(clip), playing ? "playing" : "not playing");
    return playing;
}
void selftestAnim() {
    const char* dict = "gameplay@locomotion@female_generic@normal@standing@high_heel@var_01@walk@stance_neutral";
    bool ok = false;
    std::string log = readFileText(besideMe(L"vicerpf_mods.log"), &ok);
    size_t at = log.find(std::string("\\") + dict + ".zcd: replaces");
    std::string l = at == std::string::npos ? std::string("not in vicerpf_mods.log") : log.substr(at, log.find('\n', at) - at);
    check("W7: the loader took the loose clip dictionary in place of the game's", at != std::string::npos, l.c_str());
    Ped p = me();
    const Vector3 me3 = ENTITY::GET_ENTITY_COORDS(p, FALSE), fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
    int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(me3.x + fw.x * 3.f, me3.y + fw.y * 3.f, me3.z + 0.5f),
                                             vec(0, 0, 0), 50.f, TRUE, 2);
    CAM::POINT_CAM_AT_COORD(cam, me3);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    pump(4000);  // the first scripted camera of a session shows black for a while (T1)
    shot("w7-before");
    char d[200];
    const bool played = playAnim(p, static_cast<int>(joaat(dict)), static_cast<int>(joaat("move")), d, sizeof(d));
    check("W7: the clip made by vicerpf (the walk with its left arm turned) plays on the player", played, d);
    pump(3000);
    shot("w7-walk");
    TASK::CLEAR_PED_TASKS(p, TRUE, FALSE);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(cam, FALSE);
}

// ---- part "cube": C5, a new prop made from a cube with vicerpf fit (a donor prop's .glb with its vertices moved to
// draw the cube), loose as stream\vh_c5_cube.zdr with its archetype in a loose am_ld_icons.ztyp. It is spawned 3 m in
// front of the player, standing on the floor, with pictures before and after.
void selftestCube() {
    bool ok = false;
    std::string log = readFileText(besideMe(L"vicerpf_mods.log"), &ok);
    for (const char* f : {"vh_c5_cube.zdr: added", "am_ld_icons.ztyp: replaces"}) {
        size_t at = log.find(std::string("\\") + f);
        std::string l = at == std::string::npos ? std::string("not in vicerpf_mods.log") : log.substr(at, log.find('\n', at) - at);
        check((std::string("C5: the loader took stream\\") + std::string(f, strchr(f, ':'))).c_str(), at != std::string::npos, l.c_str());
    }
    Ped p = me();
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE), fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
    const Vector3 spot = vec(at.x + fw.x * 3.f, at.y + fw.y * 3.f, at.z - 0.95f);
    int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(at.x + fw.x * 1.2f, at.y + fw.y * 1.2f, at.z + 0.6f), vec(0, 0, 0), 50.f,
                                             TRUE, 2);
    CAM::POINT_CAM_AT_COORD(cam, vec(spot.x, spot.y, spot.z + 0.3f));
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    pump(4000);  // the first scripted camera of a session shows black for a while (T1)
    shot("cube-none");
    Object o{};
    const bool spawned = spawnObject(0xA33107EE3BBFB912ull, spot, &o) && ENTITY::DOES_ENTITY_EXIST(o);
    if (spawned) {
        ENTITY::FREEZE_ENTITY_POSITION(o, TRUE);
        ENTITY::SET_ENTITY_COORDS(o, spot, FALSE, FALSE, FALSE, FALSE, 0.f);
        pump(2000);
        shot("cube-added");
    }
    char d[160];
    snprintf(d, sizeof(d), "spawnObject A33107EE3BBFB912 at %.2f %.2f %.2f: %s", spot.x, spot.y, spot.z, spawned ? "spawned" : "not spawned");
    check("C5: the new prop vh_c5_cube spawns", spawned, d);
    if (o.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&o));
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(cam, FALSE);
}

// ---- part "tcvar": W6, single time-cycle variables through ViceHook's exports. postfx_exposure is read, held at -3
// with timecycleVarSet, read back, then cleared and read again; three pictures from one camera on the player (before,
// set, cleared: tests/shots/tcvar-*.json compare them).
void selftestTcVar() {
    const uint32_t exposure = joaat("postfx_exposure");
    char d[300];
    check("W6: getHookFeature has timecycleVarGet and timecycleVarSet", getHookFeature("timecycleVarGet") == 1 && getHookFeature("timecycleVarSet") == 1,
          "getHookFeature");
    Ped p = me();
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE), fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
    int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(at.x + fw.x * 3.f, at.y + fw.y * 3.f, at.z + 0.5f), vec(0, 0, 0),
                                             50.f, TRUE, 2);
    CAM::POINT_CAM_AT_COORD(cam, at);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    pump(4000);  // the first scripted camera of a session shows black for a while (T1)
    float before = -99, set = -99, cleared = -99, light = -99;
    const bool read = timecycleVarGet(exposure, &before) && timecycleVarGet(joaat("light_dir_mult"), &light);
    snprintf(d, sizeof(d), "postfx_exposure %.3f, light_dir_mult %.3f; no_such_var %s", before, light,
             timecycleVarGet(joaat("no_such_var"), &set) ? "read" : "refused");
    check("W6: timecycleVarGet reads two variables and refuses a name the game hasn't", read && strstr(d, "refused"), d);
    shot("tcvar-before");
    const bool ok = timecycleVarSet(exposure, -3.f);
    pump(3000);  // the game eases the exposure toward its target over a second or two (try 2's picture at 0.5 s was barely darker)
    timecycleVarGet(exposure, &set);
    shot("tcvar-set");
    timecycleVarClear(exposure);
    pump(3000);
    timecycleVarGet(exposure, &cleared);
    shot("tcvar-cleared");
    snprintf(d, sizeof(d), "before %.3f, set to -3: %s, read %.3f; cleared, read %.3f", before, ok ? "TRUE" : "FALSE", set, cleared);
    check("W6: a set variable reads back while set, and the game's value comes back once cleared",
          ok && fabsf(set + 3.f) < 0.001f && fabsf(cleared - before) < 0.05f, d);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(cam, FALSE);
}

// ---- part "wardrobe": W5, clothing that stays with the save. The locked piece 0xE3C07CEB is read (not owned, locked),
// award 0xA7328FCC (the smallest of the game's awards that gives it, vh-reach) is granted with itemAwardGrant, and the
// piece is read again: in the wardrobe (count 1) and unlocked. The owned starting piece 0x28B9713F is the control.
void selftestWardrobe() {
    const uint32_t kPiece = 0xE3C07CEB, kOwned = 0x28B9713F, kAward = 0xA7328FCC;
    const uint64_t kUnlocked = 0x49FBF18A3B499F38ull;
    auto state = [&](uint32_t item) {
        char f[96];
        snprintf(f, sizeof(f), "count %d, unlocked %d", itemCount(me(), item), vh::invoke<int>(kUnlocked, item, 0u) & 0xFF);
        return std::string(f);
    };
    char d[400];
    const int before = itemCount(me(), kPiece);
    snprintf(d, sizeof(d), "%08X %s; the owned %08X %s", kPiece, state(kPiece).c_str(), kOwned, state(kOwned).c_str());
    check("W5: itemCount reads the owned piece (1 or more) and the locked one (0)", itemCount(me(), kOwned) >= 1 && before == 0, d);
    const uint32_t tx = itemAwardGrant(kAward);
    pump(3000);
    snprintf(d, sizeof(d), "award %08X: transaction %08X; %08X after 3 s: %s", kAward, tx, kPiece, state(kPiece).c_str());
    check("W5: itemAwardGrant puts the locked piece in the wardrobe (count 0 to 1, unlocked)",
          tx != 0 && before == 0 && itemCount(me(), kPiece) >= 1 && (vh::invoke<int>(kUnlocked, kPiece, 0u) & 0xFF), d);
}

// ---- part "shop": W4, a shop's item list through shopItems, shopItemAdd and shopItemRemove, checked with the game's own
// answer to whether a shop offers an item (_0xD790C2F4B1F419C5: item, shop, 0, category, 0). The gun counter 0x15812A9B
// gets 0xF591E1D5 (sold by the second gun list 0xE7D23526, not by the counter) in its category 0x11A918CA, and loses
// 0x01B42DD9 (category 0x5E35092A); both are undone after.
void selftestShop() {
    constexpr uint32_t kCounter = 0x15812A9B, kNew = 0xF591E1D5, kNewCat = 0x11A918CA, kOld = 0x01B42DD9, kOldCat = 0x5E35092A;
    auto offered = [&](uint32_t item, uint32_t cat) { return vh::invoke<int>(0xD790C2F4B1F419C5ull, item, kCounter, 0u, cat, 0u) & 0xFF; };
    char d[300];
    const int n = shopItems(kCounter, nullptr, 0);
    snprintf(d, sizeof(d), "the gun counter's list: %d pairs; getHookFeature %d", n, getHookFeature("shopItemAdd"));
    check("W4: shopItems reads the gun counter's list", n > 0 && getHookFeature("shopItemAdd") == 1, d);
    const int newBefore = offered(kNew, kNewCat), oldBefore = offered(kOld, kOldCat);
    const BOOL add = shopItemAdd(kCounter, kNew, kNewCat), remove = shopItemRemove(kCounter, kOld, kOldCat);
    WAIT(0);
    const int newAfter = offered(kNew, kNewCat), oldAfter = offered(kOld, kOldCat), nAfter = shopItems(kCounter, nullptr, 0);
    snprintf(d, sizeof(d), "before: F591E1D5 %d, 01B42DD9 %d; add %d, remove %d; after: F591E1D5 %d, 01B42DD9 %d, %d pairs", newBefore, oldBefore,
             add, remove, newAfter, oldAfter, nAfter);
    check("W4: an added item is offered at the gun counter and a removed one is not", newBefore == 0 && oldBefore == 1 && add && remove &&
          newAfter == 1 && oldAfter == 0 && nAfter == n, d);
    shopItemRemove(kCounter, kNew, kNewCat), shopItemAdd(kCounter, kOld, kOldCat);
    WAIT(0);
    snprintf(d, sizeof(d), "undone: F591E1D5 %d, 01B42DD9 %d, %d pairs", offered(kNew, kNewCat), offered(kOld, kOldCat), shopItems(kCounter, nullptr, 0));
    check("W4: undone, the counter offers what it did before", offered(kNew, kNewCat) == 0 && offered(kOld, kOldCat) == 1, d);
}

// ---- parts "shopkeep" and "shopreload": W4's "gone after a reload", in game. shopkeep adds 0xF591E1D5 to the gun counter
// and leaves it; the run script reloads the plugins before the next part, and shopreload checks the counter no longer
// offers it (ViceHook gave the game's list back on the reload).
int counterOffers(uint32_t item, uint32_t cat) { return vh::invoke<int>(0xD790C2F4B1F419C5ull, item, 0x15812A9Bu, 0u, cat, 0u) & 0xFF; }
void selftestShopKeep() {
    char d[200];
    const BOOL add = shopItemAdd(0x15812A9B, 0xF591E1D5, 0x11A918CA);
    WAIT(0);
    snprintf(d, sizeof(d), "add %d; offered %d; %d pairs", add, counterOffers(0xF591E1D5, 0x11A918CA), shopItems(0x15812A9B, nullptr, 0));
    check("W4: the added item is offered at the gun counter (left there for the reload)", add && counterOffers(0xF591E1D5, 0x11A918CA) == 1, d);
}
void selftestShopReload() {
    char d[200];
    snprintf(d, sizeof(d), "after the reload: F591E1D5 offered %d, 01B42DD9 %d; %d pairs", counterOffers(0xF591E1D5, 0x11A918CA),
             counterOffers(0x01B42DD9, 0x5E35092A), shopItems(0x15812A9B, nullptr, 0));
    check("W4: after a reload the added item is gone from the gun counter, and its own items are there",
          counterOffers(0xF591E1D5, 0x11A918CA) == 0 && counterOffers(0x01B42DD9, 0x5E35092A) == 1, d);
}

static void gearLuaCheck(const char* what, const char* start, const char* ready, int want);
// ---- part "blackboard": the ped's blackboard, a named value store, through the game's own natives. A script's values are
// kept apart from the game's: the setters and the GET_..._SCRIPT_ getters mark the name, the _GET_PED_BLACKBOARD_ ones don't.
void selftestBlackboard() {
    char d[600];
    const Ped p = me();
    const Hash b = joaat("vhtest_bb_bool"), f = joaat("vhtest_bb_float"), i = joaat("vhtest_bb_int"), h = joaat("vhtest_bb_hash");
    const Hash value = joaat("vhtest_bb_value");
    PED::_SET_PED_BLACKBOARD_BOOL(p, b, TRUE, -1);
    PED::_SET_PED_BLACKBOARD_FLOAT(p, f, 1.5f, -1);
    PED::_SET_PED_BLACKBOARD_INT(p, i, 12345, -1);
    PED::_SET_PED_BLACKBOARD_HASH(p, h, value, -1);
    WAIT(100);
    const BOOL gb = PED::GET_PED_BLACKBOARD_SCRIPT_BOOL(p, b);
    const float gf = PED::GET_PED_BLACKBOARD_SCRIPT_FLOAT(p, f);
    const int gi = PED::GET_PED_BLACKBOARD_SCRIPT_INT(p, i), gh = PED::GET_PED_BLACKBOARD_SCRIPT_INT(p, h);
    snprintf(d, sizeof(d), "bool %d, float %.2f, int %d, hash 0x%08X (set 0x%08X)", gb, gf, gi, static_cast<unsigned>(gh), static_cast<unsigned>(value));
    check("blackboard: a bool, float and int set on the player read back through the SCRIPT getters", gb && gf == 1.5f && gi == 12345, d);
    check("blackboard: a hash reads back through GET_PED_BLACKBOARD_SCRIPT_INT", static_cast<Hash>(gh) == value, d);
    const BOOL ob = PED::_GET_PED_BLACKBOARD_BOOL(p, b);
    const float of = PED::_GET_PED_BLACKBOARD_FLOAT(p, f);
    const Hash oh = PED::_GET_PED_BLACKBOARD_HASH(p, h);
    snprintf(d, sizeof(d), "bool %d, float %.2f, hash 0x%08X", ob, of, static_cast<unsigned>(oh));
    check("blackboard: the _GET_PED_BLACKBOARD_ getters don't see a script's values", !ob && of == 0.0f && oh == 0, d);
    PED::_REMOVE_PED_BLACKBOARD_BOOL(p, b);
    PED::_REMOVE_PED_BLACKBOARD_FLOAT(p, f);
    PED::_REMOVE_PED_BLACKBOARD_INT(p, i);
    PED::_REMOVE_PED_BLACKBOARD_HASH(p, h);
    WAIT(100);
    const BOOL rb = PED::GET_PED_BLACKBOARD_SCRIPT_BOOL(p, b);
    const float rf = PED::GET_PED_BLACKBOARD_SCRIPT_FLOAT(p, f);
    const int ri = PED::GET_PED_BLACKBOARD_SCRIPT_INT(p, i), rh = PED::GET_PED_BLACKBOARD_SCRIPT_INT(p, h);
    snprintf(d, sizeof(d), "bool %d, float %.2f, int %d, hash 0x%08X", rb, rf, ri, static_cast<unsigned>(rh));
    check("blackboard: removed values are gone", !rb && rf == 0.0f && ri == 0 && rh == 0, d);
    // The setters' last argument isn't a time in milliseconds: a value set with 1000 was still there 45 s later. What it
    // is isn't known. The game's scripts pass -1 nearly always, so the test does too.
    gearLuaCheck("the ped blackboard", "vhfields.blackboard", "vhfields.bbready", 1);
}

// ---- parts "wheel", "wheelkeep" and "wheelreload": W26, a plugin's item in the weapon wheel, with the bat (item
// 0x29E48687, which a give puts in the wheel parent's slot 0x1D2757A5). The save must not have a bat. "wheel" adds it,
// takes it away with the game's own native as the session start does and waits for ViceHook to give it again, then
// removes it. "wheelkeep" adds it and leaves it; the run script reloads the plugins, and "wheelreload" checks it's gone.
constexpr uint32_t kWheelBat = 0x29E48687;
void selftestWheel() {
    char d[300];
    const BOOL before = wheelItemHas(kWheelBat), add = wheelItemAdd(kWheelBat), has = wheelItemHas(kWheelBat);
    snprintf(d, sizeof(d), "before %d; wheelItemAdd %d; after %d; getHookFeature %d", before, add, has, getHookFeature("wheelItemAdd"));
    check("W26: wheelItemAdd puts the bat in the wheel", !before && add && has && getHookFeature("wheelItemAdd") == 1, d);
    // take it as the game does: its GUID from the slot, then _REMOVE_WEAPON_FROM_PED_BY_GUID
    const int inv = vh::invoke<int>(0x5C09919CEC2DCB5Dull, me());
    uint64_t parent[8] = {0x80000000, 0xBF370DB056C8D3CBull}, guid[8] = {0x80000000, 0};
    const int n = vh::invoke<int>(0x60C53ABAFCC11B47ull, inv, parent, 0x1D2757A5u);
    for (int i = 0; i < n && !guid[1]; i++) {
        uint64_t out[8] = {};
        vh::invoke<int>(0x4DA0A53541FEDA8Eull, inv, parent, 0x1D2757A5u, i, out);
        if (static_cast<uint32_t>(out[2]) == kWheelBat) guid[1] = out[1];
    }
    if (guid[1]) vh::invoke<int>(0x6E7EEB7AAE3C48EAull, me(), guid, 0xE4DF46D5u);
    WAIT(0);
    const BOOL gone = wheelItemHas(kWheelBat);
    pump(4000);
    const BOOL back = wheelItemHas(kWheelBat);
    snprintf(d, sizeof(d), "GUID %llX; after the game's remove %d; 4 s later %d", static_cast<unsigned long long>(guid[1]), gone, back);
    check("W26: the game takes the bat away and ViceHook gives it back", guid[1] && !gone && back, d);
    const BOOL remove = wheelItemRemove(kWheelBat);
    pump(2000);
    snprintf(d, sizeof(d), "wheelItemRemove %d; 2 s later in the wheel %d", remove, wheelItemHas(kWheelBat));
    check("W26: wheelItemRemove takes it out and it stays out", remove && !wheelItemHas(kWheelBat), d);
    gearLuaCheck("the wheel items (W26)", "vhfields.wheel", "vhfields.wready", 2);
}
void selftestWheelKeep() {
    char d[200];
    const BOOL add = wheelItemAdd(kWheelBat);
    snprintf(d, sizeof(d), "wheelItemAdd %d; in the wheel %d", add, wheelItemHas(kWheelBat));
    check("W26: the bat is in the wheel (left there for the reload)", add && wheelItemHas(kWheelBat), d);
}
void selftestWheelReload() {
    char d[200];
    pump(2000);
    snprintf(d, sizeof(d), "after the reload, 2 s on: in the wheel %d", wheelItemHas(kWheelBat));
    check("W26: after a reload the bat is gone from the wheel and not given again", !wheelItemHas(kWheelBat), d);
}

// ---- parts "streamlist" and "streamgone": W15, the custom clip dictionaries the loose-file loader registered, through
// streamFiles. Boot 1 has stream\vh_w7_dance.zcd loose (a clip dictionary the game doesn't ship, added): it must be in
// the list as a clip dictionary added. Boot 2 has no loose files: it must be gone, with the loader still answering.
std::string streamListText(int* n, bool* found) {
    VhStreamFile files[64];
    *n = streamFiles(VH_STREAM_CLIP_DICTIONARY, files, 64);
    *found = false;
    std::string t;
    char d[300];
    for (int i = 0; i < *n && i < 64; i++) {
        snprintf(d, sizeof(d), "%s%s type %u hash %08X index %08X flags %u", i ? "; " : "", files[i].name, files[i].type, files[i].hash, files[i].index,
                 files[i].flags);
        t += d;
        *found |= !strcmp(files[i].name, "vh_w7_dance") && files[i].type == VH_STREAM_CLIP_DICTIONARY && files[i].hash == 0x101ED28F && (files[i].flags & 2);
    }
    VhStreamFile all[64];
    snprintf(d, sizeof(d), "; every type: %d", streamFiles(0, all, 64));
    return t + d;
}
void selftestStreamList() {
    int n = 0;
    bool found = false;
    const std::string t = streamListText(&n, &found);
    check("W15: the loose clip dictionary vh_w7_dance is listed as one the loader added", n >= 1 && found, (std::to_string(n) + ": " + t).c_str());
}
void selftestStreamGone() {
    int n = 0;
    bool found = false;
    const std::string t = streamListText(&n, &found);
    check("W15: with the file removed and the game restarted, vh_w7_dance is gone from the list", n >= 0 && !found, (std::to_string(n) + ": " + t).c_str());
}

// ---- parts "wardrobesave" and "wardrobeafter": W5's done test over two boots. Boot 1 runs part wardrobe (the grant),
// then makes the game write its story save (the free-roam autosave, _0xC558FB942845F764) and waits until it is written;
// boot 2, started from that save, reads the piece.
void selftestWardrobeSave() {
    selftestWardrobe();
    // try 7: the free-roam autosave _0xC558FB942845F764, which writes the story save SARC0015 "(Autosave)" to disk. Try 6
    // queued _QUEUE_SAVEGAME_OPERATION, whose ops 0 and 1 are in-memory story saves (main.h, holdGameSaves): it reported
    // done and wrote no file.
    char d[400];
    std::string seen;
    vh::invoke<int>(0xC558FB942845F764ull);
    int last = -2;
    bool ran = false, done = false;
    for (ULONGLONG end = GetTickCount64() + 60000; GetTickCount64() < end; WAIT(100)) {
        const int now = autosaveRunning();
        if (now != last) seen += (seen.empty() ? "" : " ") + std::to_string(now), last = now;
        if (now == 1) ran = true;
        if (ran && now == 0) { done = true; break; }
    }
    pump(3000);  // the file is written after the job reads the player
    snprintf(d, sizeof(d), "autosaveRunning as it went: %s", seen.c_str());
    check("W5: the game's free-roam autosave ran after the grant", ran && done, d);
}

void selftestWardrobeAfter() {
    constexpr uint32_t kPiece = 0xE3C07CEB;
    char d[200];
    const int count = itemCount(me(), kPiece), unlocked = vh::invoke<int>(0x49FBF18A3B499F38ull, kPiece, 0u) & 0xFF;
    snprintf(d, sizeof(d), "%08X after a fresh boot from the saved game: count %d, unlocked %d", kPiece, count, unlocked);
    check("W5: the granted piece is still in the wardrobe after a save and a fresh boot", count >= 1 && unlocked, d);
}

// ---- part "debuglink": W11, the debug link over the control pipe, as a program uses it: Lua run inside a running mod
// (the live game's garage mod), the menu tree with ViceMenu's own pages, the log's tail and a picture of the game's
// frame. Each line goes out through the run script's pipe (selftest: pipeask) and its JSON answer comes back in a file. FRAME runs
// each frame meanwhile (it waits itself).
std::string pipeAsk(const char* name, const char* line, const std::function<void()>& frame) {
    logLine((std::string("selftest: pipeask ") + name + " " + line).c_str());
    const std::wstring dir = besideMe(L"shots\\"), base(name, name + strlen(name));
    bool answered = false;
    for (ULONGLONG end = GetTickCount64() + 30000; GetTickCount64() < end && !answered;)
        (frame ? frame() : (void)WAIT(100)), answered = DeleteFileW((dir + base + L".done").c_str()) != 0;
    bool ok = false;
    return answered ? readFileText(dir + base + L".txt", &ok) : std::string("no answer within 30 s");
}
void selftestDebugLink() {
    std::string r = pipeAsk("w11-lua", "lua @garage return 40 + 2");
    check("W11: lua @garage runs in the running mod and its result comes back", r.rfind("{\"ok\":true", 0) == 0 &&
          r.find("\"42\"") != std::string::npos, r.substr(0, 300).c_str());
    r = pipeAsk("w11-lua-none", "lua @no_such_mod return 1");
    check("W11: lua @MOD for a mod that isn't running says so", r.find("\"ok\":false") != std::string::npos &&
          r.find("no Lua mod no_such_mod is running") != std::string::npos, r.substr(0, 300).c_str());
    r = pipeAsk("w11-menu", "menu");
    char d[400];
    snprintf(d, sizeof(d), "%zu bytes: %s", r.size(), r.substr(0, 300).c_str());
    check("W11: menu gives the menu tree, ViceMenu's pages included", r.rfind("{\"ok\":true", 0) == 0 &&
          r.find("\\\"pages\\\"") != std::string::npos, d);
    r = pipeAsk("w11-log", "log 5 selftest");
    check("W11: log gives the log's tail", r.rfind("{\"ok\":true", 0) == 0 && r.find("selftest") != std::string::npos,
          r.substr(0, 300).c_str());
    shot("w11-frame", "frame");
}

// ---- part "picturelua": W3 from Lua. vh.texture("game-picture:...") run inside the live game's garage mod through
// the pipe (lua @garage), asked again while the store is still opening.
void selftestPictureLua() {
    std::string r;
    for (int i = 0; i < 10; i++) {
        r = pipeAsk(("w3-lua-" + std::to_string(i)).c_str(),
                    "lua @garage local id, why = vh.texture('game-picture:GRID_SML_L_VEH_FLAMINGO') return tostring(id) .. ' ' .. tostring(why)");
        if (r.find("pending") == std::string::npos) break;
        WAIT(500);
    }
    // the answer's line is "<id> nil": a number, then nil for the reason
    const size_t at = r.find("\"lines\":[\"");
    const bool number = at != std::string::npos && isdigit(static_cast<unsigned char>(r[at + 10])) && r.find(" nil\"", at) != std::string::npos;
    check("W3: vh.texture loads a game picture by name in a Lua mod", r.rfind("{\"ok\":true", 0) == 0 && number, r.substr(0, 300).c_str());
    r = pipeAsk("w3-lua-none", "lua @garage local id, why = vh.texture('game-picture:NO_SUCH_UI_PICTURE') return tostring(id) .. ' ' .. tostring(why)");
    check("W3: vh.texture says no such picture for a name the store hasn't", r.find("nil no such picture") != std::string::npos,
          r.substr(0, 300).c_str());
}

// ---- part "map": W10, a map file through vicerpf_mods.dll (loose\<mod>\stream\<file>). Try 5: the change vicerpf's
// V11 saw take in the game through a rebuilt levels.rpf, here loose: ky_40_hd_8_60_90.zmap with billboard
// prefab_am_billboard_l_10a (at -2328.35 -5819.51 1.24, in the Keys) raised 30 m. Tries 1 to 4 changed the penthouse
// the save starts in, and its props stayed where they were. The player is taken to the billboard; a line probe down
// through its old and its new place (raw results logged), checked: it stops high at the new place and low at the old
// one; pictures of both.
uint64_t modelOf(Entity e) { return vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, e); }  // GET_ENTITY_MODEL: a 64-bit key here
std::string probeDown(Vector3 top, float down, float* endZ, bool* hit) {
    alignas(16) uint64_t h8[4] = {}, end[4] = {}, normal[4] = {}, ent[4] = {};
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(top, vec(top.x, top.y, top.z - down), -1, Entity{}, 7);
    const uint32_t r = SHAPETEST::GET_SHAPE_TEST_RESULT(h, reinterpret_cast<Any>(h8), reinterpret_cast<Any>(end), reinterpret_cast<Any>(normal),
                                             reinterpret_cast<Any>(ent), FALSE);
    const float* e = reinterpret_cast<const float*>(end);
    *endZ = e[2], *hit = (h8[0] & 0xFF) != 0;
    char b[200];
    snprintf(b, sizeof(b), "handle %d, result %u, hit %llu, end %.2f %.2f %.2f", h, r, static_cast<unsigned long long>(h8[0] & 0xFF), e[0], e[1], e[2]);
    return b;
}
void selftestMap() {
    bool ok = false;
    std::string log = readFileText(besideMe(L"vicerpf_mods.log"), &ok);
    size_t at = log.find("\\ky_40_hd_8_60_90.zmap: replaces");  // after the file's full path
    std::string l = at == std::string::npos ? "not in vicerpf_mods.log" : log.substr(at, log.find('\n', at) - at);
    check("W10: the loader took the loose map file", at != std::string::npos, l.c_str());
    const Vector3 was = vec(-2328.3533f, -5819.5137f, 1.24108f), now = vec(was.x, was.y, was.z + 30.f);
    Ped p = me();
    const Vector3 back = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    // On the ground at the billboard's old place, so the area's collision loads around the player. Try 6's plain
    // SET_ENTITY_COORDS left the player on the penthouse stool, so first whatever holds it is let go, as ViceMenu's
    // teleport does (tasks cleared at once, detached, load scene and focus stopped, the room cleared).
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    if (ENTITY::IS_ENTITY_ATTACHED(p)) ENTITY::DETACH_ENTITY(p, TRUE, TRUE);
    STREAMING::NEW_LOAD_SCENE_STOP();
    STREAMING::CLEAR_FOCUS();
    INTERIOR::CLEAR_ROOM_FOR_ENTITY(p);
    ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(was.x, was.y, was.z + 1.5f), FALSE, FALSE, FALSE, 0.f);
    STREAMING::REQUEST_COLLISION_AT_COORD(was);
    int waited = 0;
    for (; waited < 200 && !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(p); waited++) pump(100), STREAMING::REQUEST_COLLISION_AT_COORD(was);
    pump(3000);  // settled on the ground
    const Vector3 stood = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    char moved[200];
    snprintf(moved, sizeof(moved), "at %.2f %.2f %.2f, collision loaded %s after %d ms", stood.x, stood.y, stood.z,
             ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(p) ? "yes" : "no", waited * 100);
    check("W10: the player is at the billboard's old place", fabsf(stood.x - was.x) < 5.f && fabsf(stood.y - was.y) < 5.f, moved);
    char d[600];
    float zNew = 0, zOld = 0;
    bool hNew = false, hOld = false;
    const std::string pNew = probeDown(vec(now.x, now.y, now.z + 20.f), 25.f, &zNew, &hNew);
    const std::string pOld = probeDown(vec(was.x, was.y, was.z + 25.f), 28.f, &zOld, &hOld);
    snprintf(d, sizeof(d), "the player settled at %.2f %.2f %.2f; new place (z %.2f, probe from +20 m): %s; old place (z %.2f, probe from +25 m): %s",
             stood.x, stood.y, stood.z, now.z, pNew.c_str(), was.z, pOld.c_str());
    stInfo("W10: a line probe down through each place", d);
    for (const auto& [name, spot] : {std::pair<const char*, Vector3>{"map-moved", now}, std::pair<const char*, Vector3>{"map-old", was}}) {
        int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(was.x + 30.f, was.y + 30.f, was.z + 14.f), vec(0, 0, 0), 60.f, TRUE, 2);
        CAM::POINT_CAM_AT_COORD(cam, vec(spot.x, spot.y, spot.z + 4.f));
        CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
        pump(4000);  // the first scripted camera of a session shows black for a while (T1)
        shot(name);
        CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
        CAM::DESTROY_CAM(cam, FALSE);
    }
    ENTITY::SET_ENTITY_COORDS(p, back, FALSE, FALSE, FALSE, FALSE, 0.f);
    snprintf(d, sizeof(d), "new place: %s at %.2f; old place: %s at %.2f (the billboard's base at %.2f)", hNew ? "hit" : "no hit", zNew,
             hOld ? "hit" : "no hit", zOld, was.z);
    check("W10: the moved billboard's collision is at its new place (a probe stops on it there, near the ground at the old place)",
          hNew && zNew > now.z - 1.f && hOld && zOld < was.z + 3.f, d);
}

// ---- part "scripts": B19, the game's running scripts (scriptList, scriptStatics, scriptNativeAs, scriptFunctionCall).
// ViceHook's fiber runs inside a game script (story000): it is in the list with the game's own id and hash for it;
// every running script has its statics; a native run as another script answers for that one; a program the fiber's
// script doesn't import is refused. The flow part calls script functions through scriptFunctionCall for real.
void selftestScripts() {
    char d[600];
    if (lacks("scriptList") || lacks("scriptStatics") || lacks("scriptNativeAs") || lacks("scriptFunctionCall"))
        return check("B19: this ViceHook has the script access exports", false, "an older ViceHook.dll");
    uint32_t ids[64] = {}, hashes[64] = {};
    const int n = scriptList(ids, hashes, 64);
    const uint32_t me = vh::invoke<uint32_t>(0x9410969FAAADA3CBull), myHash = vh::invoke<uint32_t>(0xA3D9B69F43D36D80ull);
    std::string list;
    bool found = false;
    for (int i = 0; i < n && i < 64; i++) {
        found |= ids[i] == me && hashes[i] == myHash;
        char b[32];
        snprintf(b, sizeof(b), " %u:%08x", ids[i], hashes[i]);
        list += b;
    }
    snprintf(d, sizeof(d), "%d running:%s; this one %u (%08x)", n, list.c_str(), me, myHash);
    check("B19: scriptList lists the running scripts, this one among them with the game's own id and hash", n > 0 && found, d);
    int with = 0;
    for (int i = 0; i < n && i < 64; i++) with += scriptStatics(ids[i], 0) != nullptr;
    const void* none = scriptStatics(0x7FFFFFF0u, 0);
    snprintf(d, sizeof(d), "%d of %d with statics (this one's at %p); a thread id not running: %p", with, n, scriptStatics(me, 0), none);
    check("B19: scriptStatics finds each running script's statics, and none for a thread that isn't running", n > 0 && with == std::min(n, 64) && !none, d);
    int other = -1;
    for (int i = 0; i < n && i < 64 && other < 0; i++)
        if (ids[i] != me && hashes[i] != myHash) other = i;
    uint64_t r = 0;
    const BOOL ran = other >= 0 && scriptNativeAs(ids[other], 0xA3D9B69F43D36D80ull, nullptr, 0, &r, 1);
    const uint32_t after = vh::invoke<uint32_t>(0xA3D9B69F43D36D80ull);
    snprintf(d, sizeof(d), "as thread %u (%08x): ran %d, GET_HASH_OF_THIS_SCRIPT_NAME %08x; then for this one %08x", other >= 0 ? ids[other] : 0,
             other >= 0 ? hashes[other] : 0, ran, static_cast<uint32_t>(r), after);
    check("B19: scriptNativeAs runs a native as another script, and this one is itself again after",
          ran && static_cast<uint32_t>(r) == hashes[other] && after == myHash, d);
    const BOOL refused = !scriptFunctionCall(0x12345678u, 0, nullptr, 0, nullptr, 0);
    check("B19: scriptFunctionCall refuses a program the script ViceHook runs in doesn't import", refused != FALSE, "");
}

// ---- part "pools": B27, room left in the pools. poolCapacity reads each pool (pickups have none), and the peds' used
// count follows ten spawns and their deletes once it has held still. (A script's spawns stop at 98 cars and 120 peds, well
// before a pool is full; that is in docs/PLUGINS.md, not checked here.)
void selftestPools() {
    char d[600];
    int used[3] = {}, max[3] = {};
    BOOL read[3];
    for (int k = 0; k < 3; k++) read[k] = poolCapacity(k, &used[k], &max[k]);
    int pu = -1, pm = -1;
    const BOOL pick = poolCapacity(VH_WORLD_PICKUPS, &pu, &pm);
    snprintf(d, sizeof(d), "peds %d of %d (%d), vehicles %d of %d (%d), objects %d of %d (%d); pickups %d", used[0], max[0], read[0],
             used[1], max[1], read[1], used[2], max[2], read[2], pick);
    check("B27: poolCapacity reads the ped, vehicle and object pools, and not pickups",
          read[0] && read[1] && read[2] && !pick && max[0] > 0 && max[1] > 0 && max[2] > 0 && used[0] <= max[0] && used[1] <= max[1] &&
              used[2] <= max[2], d);
    const SpawnModel* amb = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    if (!amb) return check("B27: a ped to spawn", false, "not in the model list");
    int u = 0, m = 0, steady = 0, last = -1;
    for (int i = 0; i < 300 && steady < 20; i++) {  // the game's own population moves the count: wait for two steady seconds
        WAIT(100);
        poolCapacity(VH_WORLD_PEDS, &u, &m);
        steady = std::abs(u - last) <= 1 ? steady + 1 : 0;
        last = u;
    }
    const int u0 = u;
    std::vector<Ped> peds;
    for (int i = 0; i < 10; i++) {
        Ped p{};
        if (spawnPed(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(-6.f + i * 1.5f, 6, 0)), 0.f, &p) && p.valid()) peds.push_back(p);
    }
    int u1 = 0;
    poolCapacity(VH_WORLD_PEDS, &u1, &m);
    const int spawned = static_cast<int>(peds.size());
    for (Ped& p : peds) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&p));
    WAIT(1500);
    int u2 = 0;
    poolCapacity(VH_WORLD_PEDS, &u2, &m);
    snprintf(d, sizeof(d), "peds %d (steady %d), %d spawned -> %d, deleted and 1.5 s later -> %d (of %d)", u0, steady >= 20, spawned, u1, u2, m);
    check("B27: the peds' used count follows ten spawns and their deletes",
          steady >= 20 && spawned == 10 && std::abs(u1 - u0 - 10) <= 3 && std::abs(u2 - u0) <= 3, d);
}

// ---- parts "texswap" and "texswapback": W27, a store texture from a PNG while the game runs. texswap goes 5 km away
// for 60 s so the banshee's textures leave memory, replaces a plain texture its tail lights use (70fdc96dc6b44b63,
// 1024 x 1024) with a magenta PNG, comes back and makes a banshee: the game reads the swap's pieces (textureSwapReads)
// and the picture texswap-on shows purple edges on the lights. (758e5f199a59e7bf, swapped here before, is an airbag
// sticker.) It leaves the swap in place and writes its id to texswap.id. texswapback runs after the run script reloads
// the plugins: the swap went with the reload, and after 60 s away the next banshee's lights are the game's own again
// (picture texswap-back).
constexpr uint64_t kTailLights = 0x70fdc96dc6b44b63ull;
const Vector3 kRoad = vec(-2328.3f, -5819.5f, 2.7f), kFar = vec(-5.4f, -938.1f, 193.5f);
bool writePngSolid(const std::wstring& path, int w, int h, uint8_t r, uint8_t g, uint8_t b) {  // stored deflate
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        for (int x = 0; x < w; x++) raw.push_back(r), raw.push_back(g), raw.push_back(b);
    }
    std::vector<uint8_t> z{0x78, 0x01};
    for (size_t at = 0; at < raw.size();) {
        const size_t n = std::min<size_t>(65535, raw.size() - at);
        z.push_back(at + n == raw.size() ? 1 : 0);
        z.push_back(n & 255), z.push_back(n >> 8), z.push_back(~n & 255), z.push_back((~n >> 8) & 255);
        z.insert(z.end(), raw.begin() + at, raw.begin() + at + n);
        at += n;
    }
    uint32_t a = 1, b2 = 0;
    for (uint8_t c : raw) a = (a + c) % 65521, b2 = (b2 + a) % 65521;
    for (int s = 24; s >= 0; s -= 8) z.push_back(static_cast<uint8_t>(((b2 << 16) | a) >> s));
    auto crc = [](const std::vector<uint8_t>& d) {
        uint32_t c = 0xFFFFFFFF;
        for (uint8_t x : d) {
            c ^= x;
            for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
        }
        return ~c;
    };
    std::vector<uint8_t> png{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
        for (int s = 24; s >= 0; s -= 8) png.push_back(static_cast<uint8_t>(data.size() >> s));
        std::vector<uint8_t> td(type, type + 4);
        td.insert(td.end(), data.begin(), data.end());
        png.insert(png.end(), td.begin(), td.end());
        const uint32_t c = crc(td);
        for (int s = 24; s >= 0; s -= 8) png.push_back(static_cast<uint8_t>(c >> s));
    };
    std::vector<uint8_t> ihdr;
    for (int v : {w, h})
        for (int s = 24; s >= 0; s -= 8) ihdr.push_back(static_cast<uint8_t>(v >> s));
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", ihdr), chunk("IDAT", z), chunk("IEND", {});
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fwrite(png.data(), 1, png.size(), f) == png.size();
    fclose(f);
    return ok;
}
// (Part "texswapremove" takes a swap away with textureSwapRemove instead of a reload: pictures texswap-remove-on, texswap-removed.)
// A banshee on the road node nearest to the player
bool texswapBanshee(Vehicle* v) {
    const SpawnModel* car = findModel("banshee");
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    const BOOL found = vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, at, reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE);
    if (!car || !spawnVehicle(car->key, found ? vec(node.x, node.y, node.z + 0.5f) : vec(at.x, at.y + 7.f, at.z + 0.5f), found ? heading[0] : 0.f, v) || !v->valid()) return false;
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(*v, FALSE, 0, FALSE);
    return true;
}
// Its tail lights from 2 m behind the bumper, with a camera of our own. White paint: the game picks each car's colour,
// and a purple one would look like the swap to the picture's check.
void texswapLights(Vehicle v, const char* picture) {
    for (int slot : {1, 2}) vehiclePaintNearest(v, slot, 0xFFFFFF, nullptr, nullptr, nullptr);
    const int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, vec(0, -4.3f, 0.7f)), vec(0, 0, 0), 50.f, TRUE, 2);
    CAM::POINT_CAM_AT_COORD(cam, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(v, vec(0, 0, 0.2f)));
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    WAIT(4000);  // the first scripted camera of a session shows black for a while
    if (ENTITY::DOES_ENTITY_EXIST(v)) shot(picture);
    else setupMiss("W27: a picture of the banshee's tail lights", (std::string(picture) + ": the car was gone before it").c_str());
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(cam, FALSE);
}
// 60 s far away (the banshee's textures leave memory), then back at the road with a banshee on it
Vehicle texswapCar() {
    TASK::TASK_LEAVE_ANY_VEHICLE(me(), 0, 16);
    WAIT(1500);
    ENTITY::SET_ENTITY_COORDS(me(), kFar, FALSE, FALSE, FALSE, FALSE, 0.f);
    WAIT(60000);
    ENTITY::SET_ENTITY_COORDS(me(), kRoad, FALSE, FALSE, FALSE, FALSE, 0.f);
    WAIT(8000);
    Vehicle v{};
    if (texswapBanshee(&v)) WAIT(3000);
    return v;
}
// The car goes after its picture, so the next one on the same node has the place to itself
void texswapDrop(Vehicle v) {
    if (v.valid() && ENTITY::DOES_ENTITY_EXIST(v)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
}
// The swap's id with the banshee in *CAROUT, or 0 when the game never read it (it's taken away again). ONLYSETUP: the swap is what the part needs, not what it tests, so a
// swap that doesn't come is a SETUP line.
int texswapOn(const char* picture, Vehicle* carOut, bool onlySetup) {
    char d[1100], info[900] = "";
    const auto result = [&](const char* what, bool ok) { ok || !onlySetup ? check(what, ok, d) : setupMiss(what, d); };
    rpfModInfo(info, sizeof(info));
    if (strstr(info, "vicerpf: not found")) return setupMiss("W27: textureReplace needs vicerpf.exe", "none found: name it in ViceHook.ini [vicerpf] exe="), 0;
    check("W27: textureReplace and textureSwapReads are known", getHookFeature("textureReplace") != 0 && getHookFeature("textureSwapReads") != 0, "");
    const std::wstring png = besideMe(L"texswap-magenta.png");
    check("W27: a magenta PNG of the texture's size (1024 x 1024)", writePngSolid(png, 1024, 1024, 255, 0, 255), "");
    TASK::TASK_LEAVE_ANY_VEHICLE(me(), 0, 16);
    WAIT(1500);
    ENTITY::SET_ENTITY_COORDS(me(), kFar, FALSE, FALSE, FALSE, FALSE, 0.f);
    WAIT(60000);  // away before the swap, so the texture is read again when we come back
    const ULONGLONG t0 = GetTickCount64();
    const int id = textureReplace("data/ttdb/vehicles/ttdb_vehicles.ttpf", kTailLights, narrow(png).c_str());
    snprintf(d, sizeof(d), "id %d, %llu ms (vicerpf texture encode)", id, GetTickCount64() - t0);
    result("W27: textureReplace swaps the banshee's tail-light texture", id > 0 && textureSwapReads(id) == 0);
    if (id <= 0) return 0;
    ENTITY::SET_ENTITY_COORDS(me(), kRoad, FALSE, FALSE, FALSE, FALSE, 0.f);
    WAIT(8000);
    Vehicle v{};
    const bool made = texswapBanshee(&v);
    if (!made) return setupMiss("W27: the game reads the swap when the banshee comes in", "no banshee was made"), textureSwapRemove(id), 0;
    const ULONGLONG made0 = GetTickCount64();
    ULONGLONG seen = made0;
    waitUntil([&] { if (ENTITY::DOES_ENTITY_EXIST(v)) seen = GetTickCount64(); return textureSwapReads(id) > 0; }, 10000);
    const int reads = textureSwapReads(id);  // -1: ViceHook lost the swap, a fault with or without the car
    const bool read = reads > 0, there = ENTITY::DOES_ENTITY_EXIST(v);
    snprintf(d, sizeof(d), "the swap read %d times, the car %s, last seen after %llu ms", reads, there ? "there" : "gone", seen - made0);
    if (reads == 0 && !there) return setupMiss("W27: the game reads the swap when the banshee comes in", d), textureSwapRemove(id), 0;
    result("W27: the game reads the swap when the banshee comes in", read);
    if (read || (there && !onlySetup)) texswapLights(v, picture);
    if (!read) return textureSwapRemove(id), texswapDrop(v), 0;  // a swap the game never used can't be seen to go
    *carOut = v;
    return id;
}
void selftestTexSwap() {
    Vehicle v{};
    DeleteFileW(besideMe(L"texswap.id").c_str());  // an older run's id would let texswapback pass with no swap
    const int id = texswapOn("texswap-on", &v, false);
    texswapDrop(v);
    if (id <= 0) return;
    if (FILE* f = _wfopen(besideMe(L"texswap.id").c_str(), L"wb")) fprintf(f, "%d %lu", id, GetCurrentProcessId()), fclose(f);
}
void selftestTexSwapRemove() {
    char d[200];
    Vehicle v{};
    const int id = texswapOn("texswap-remove-on", &v, true);
    if (id <= 0) return;
    const int before = textureSwapReads(id);
    const BOOL first = textureSwapRemove(id);
    const int after = textureSwapReads(id);
    const BOOL second = textureSwapRemove(id);
    snprintf(d, sizeof(d), "id %d: read %d times, remove %d, reads after it %d, a second remove %d", id, before, first, after, second);
    check("W27: textureSwapRemove takes the swap away, once", first && after == -1 && !second, d);
    texswapDrop(v);  // left here it could keep the magenta texture in memory
    int cars = -1;
    scriptSpawnCount(VH_WORLD_VEHICLES, &cars, nullptr);
    snprintf(d, sizeof(d), "selftest: %d script cars left before the second banshee", cars);
    logLine(d);
    const Vehicle own = texswapCar();
    if (!own.valid()) return setupMiss("W27: the game's own tail lights are back after the remove", "no banshee was made");
    texswapLights(own, "texswap-removed");
    texswapDrop(own);
}
void selftestTexSwapBack() {
    char d[200];
    bool ok = false;
    int id = 0;
    unsigned long game = 0;  // the game texswap ran in: an id from another one says nothing about this reload
    const std::string kept = readFileText(besideMe(L"texswap.id"), &ok);
    if (!ok || sscanf(kept.c_str(), "%d %lu", &id, &game) != 2 || id <= 0 || game != GetCurrentProcessId())
        return setupMiss("W27: the reload took the plugin's swap away", "no texswap.id from this game: run part texswap first, then reload the plugins");
    DeleteFileW(besideMe(L"texswap.id").c_str());
    snprintf(d, sizeof(d), "id %d from texswap.id, textureSwapReads %d", id, textureSwapReads(id));
    check("W27: the reload took the plugin's swap away", textureSwapReads(id) == -1, d);
    const Vehicle v = texswapCar();
    if (!v.valid()) return setupMiss("W27: the game's own tail lights are back after the reload", "no banshee was made");
    texswapLights(v, "texswap-back");
    texswapDrop(v);
}

// ---- part "plates": W23, license plates. vehiclePlateSet gives a car made now its own text before the game draws the
// plate (about a second after the car is made); vehiclePlateGet reads it, and the game's own plates (traffic) read like
// "AH3  76Y". After the game has drawn the plate a second set is refused. The drawn plate itself is a picture, taken by
// hand (docs/compat/larp-20261219-w23-plates.txt).
bool plateLooksReal(const char* t) {  // 3 of A-Z 0-9, 2 spaces, 3 of A-Z 0-9
    if (strlen(t) != 8 || t[3] != ' ' || t[4] != ' ') return false;
    for (int i : {0, 1, 2, 5, 6, 7})
        if (!((t[i] >= 'A' && t[i] <= 'Z') || (t[i] >= '0' && t[i] <= '9'))) return false;
    return true;
}
// ---- part "paintnearest": W28, paint by RGB to the nearest colour the game has. paintNearest finds the part of the game's
// palette nearest to an RGB, in slots 1 to 5, and says which colour it is and how far it is (CIE76 delta E); vehiclePaintNearest puts
// it on a car. The lookups are checked against colours known from the game's files (Paint 1's Pink #b31b37 is part 0xC2526BAE), then
// a banshee on the nearest road node, seen from a camera above it, is painted green and then red and pictured each time.
void selftestPaintNearest() {
    using namespace drive;
    char d[600];
    uint32_t part = 0, colour = 0;
    float dist = -1.f;
    const BOOL pink = paintNearest(1, 0xB31B37, &part, &colour, &dist);
    snprintf(d, sizeof(d), "ok %d, part %08X, colour %06X, distance %.3f", pink, part, colour, dist);
    check("W28: an RGB the game has is found exactly (Pink #b31b37 is Paint 1's part C2526BAE)", pink && part == 0xC2526BAEu && colour == 0xB31B37u && dist < 0.01f, d);
    uint32_t gp = 0, gc = 0;
    float gd = -1.f;
    const BOOL green = paintNearest(1, 0x00FF00, &gp, &gc, &gd);
    const unsigned r = (gc >> 16) & 255, g = (gc >> 8) & 255, b = gc & 255;
    snprintf(d, sizeof(d), "ok %d, part %08X, colour %06X (r %u g %u b %u), distance %.1f", green, gp, gc, r, g, b, gd);
    check("W28: a colour the game lacks gets a near one, and says how far it is (pure green: a green one)", green && g > r + 40 && g > b + 40 && gd > 1.f && gd < 80.f, d);
    uint32_t keep = 0x1234;
    float keepD = 9.f;
    const BOOL bad0 = paintNearest(0, 0xFFFFFF, &keep, nullptr, &keepD), bad6 = paintNearest(6, 0xFFFFFF, &keep, nullptr, &keepD), nulls = paintNearest(3, 0x808080, nullptr, nullptr, nullptr);
    snprintf(d, sizeof(d), "slot 0 %d, slot 6 %d (outputs %X %.0f), nulls ok %d", bad0, bad6, keep, keepD, nulls);
    check("W28: a slot outside 1 to 5 is refused and leaves the outputs alone; null outputs are fine", !bad0 && !bad6 && keep == 0x1234 && keepD == 9.f && nulls, d);
    int ok5 = 0;
    for (int slot = 1; slot <= 5; slot++) {
        uint32_t p = 0, c = 0;
        float dd = -1.f;
        if (paintNearest(slot, 0x336699, &p, &c, &dd) && p && dd >= 0.f && dd < 60.f) ok5++;
    }
    check("W28: every slot has a colour near a mid blue", ok5 == 5, "");
    // in game: a car painted through the call
    pump(5000);
    std::string why;
    const bool ready = fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    pump(2000);
    const Ped p = me();
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    const BOOL found = vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, at, reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE);
    Entity car{};
    spawnVehicle(kCar, found ? vec(node.x, node.y, node.z + 0.5f) : vec(at.x, at.y + 7.f, at.z + 0.5f), found ? heading[0] : 0.f, &car);
    snprintf(d, sizeof(d), "fixture %s; road node %d; banshee %d", ready ? "took" : why.c_str(), found, car.valid());
    check("W28: a banshee to paint", car.valid(), d);
    if (!car.valid()) return;
    VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(car, FALSE, 0, FALSE);
    pump(1500);
    const Vector3 cp = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(cp.x, cp.y - 1.5f, cp.z + 9.f), vec(0, 0, 0), 50.f, TRUE, 2);
    CAM::POINT_CAM_AT_COORD(cam, cp);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    pump(4000);  // the first scripted camera of a session shows black for a while
    shot("pn-before", "frame");
    uint32_t p1 = 0, c1 = 0, p2 = 0, c2 = 0;
    float d1 = -1.f, d2 = -1.f;
    const BOOL a1 = vehiclePaintNearest(car, 1, 0x00B020, &p1, &c1, &d1);
    pump(2500);
    shot("pn-green", "frame");
    const BOOL a2 = vehiclePaintNearest(car, 1, 0xE01010, &p2, &c2, &d2);
    pump(2500);
    shot("pn-red", "frame");
    snprintf(d, sizeof(d), "green: applied %d, part %08X, colour %06X, distance %.1f; red: applied %d, part %08X, colour %06X, distance %.1f", a1, p1, c1, d1, a2, p2, c2, d2);
    check("W28: vehiclePaintNearest puts the nearest colour on the car and says which (pictures pn-before, pn-green, pn-red)", a1 && a2 && p1 && p2 && p1 != p2, d);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(cam, FALSE);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
}

void selftestPlates() {
    char d[500], t[16] = {};
    check("W23: the plate calls are known on this build", getHookFeature("vehiclePlateSet") != 0 && getHookFeature("vehiclePlateGet") != 0, "");
    Vehicle ambient[64];
    const int n = worldGetAll(VH_WORLD_VEHICLES, ambient, 64);
    int real = 0, readable = 0;
    char sample[16] = {};
    for (int i = 0; i < n && i < 64; i++)
        if (vehiclePlateGet(ambient[i], t, sizeof(t))) {
            readable++;
            if (plateLooksReal(t)) real++, memcpy(sample, t, sizeof(sample));
        }
    snprintf(d, sizeof(d), "%d vehicles in the world, %d plates read, %d of the game's own form, e.g. '%s'", n, readable, real, sample);
    check("W23: vehiclePlateGet reads the game's own plates", n > 0 && readable > 0 && real > 0, d);
    const SpawnModel* car = findModel("banshee");
    if (!car) return check("W23: a car to spawn", false, "not in the model list");
    Vehicle v{};
    const bool made = spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 9, 0)), 0.f, &v) && v.valid();
    check("W23: a car is made", made, "");
    if (!made) return;
    const BOOL refusedEmpty = vehiclePlateSet(v, ""), refusedLong = vehiclePlateSet(v, "ABCDEFGHI"), refusedChar = vehiclePlateSet(v, "AB-12");
    const BOOL set = vehiclePlateSet(v, "kt7  42z");
    BOOL got = vehiclePlateGet(v, t, sizeof(t));
    snprintf(d, sizeof(d), "empty %d, 9 characters %d, a '-' %d refused; set %d, read %d '%s'", refusedEmpty, refusedLong, refusedChar, set, got, t);
    check("W23: text that isn't valid is refused, a valid text is taken (lower case made upper) and reads back",
          !refusedEmpty && !refusedLong && !refusedChar && set && got && !strcmp(t, "KT7  42Z"), d);
    WAIT(4000);  // the game makes and draws the plate in about a second
    got = vehiclePlateGet(v, t, sizeof(t));
    const BOOL second = vehiclePlateSet(v, "NEW  123");
    char t2[16] = {};
    vehiclePlateGet(v, t2, sizeof(t2));
    snprintf(d, sizeof(d), "after 4 s the plate reads '%s'; a second set returned %d and it still reads '%s'", t, second, t2);
    check("W23: the text is still there once the game has drawn the plate, and a second set is refused",
          got && !strcmp(t, "KT7  42Z") && !second && !strcmp(t2, "KT7  42Z"), d);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
}

// ---- part "modplates": the plates module swapped while the game runs (src/modules.cpp). Needs the control pipe and the
// module files of build/extra-modules beside ViceHook.dll (run -Extra). The plate checks of part plates run on the
// built-in one first, the control, then on a file, then on a second build of it; then 20 swaps while cars are made, then
// the three files that have to be refused. A missing piece says SETUP and nothing is swapped.
// One console line through the pipe and its answer, "" when the pipe didn't answer: the line runs on a later tick, so
// this waits by frames.
std::string pipeSay(const std::string& line) {
    HANDLE pipe = INVALID_HANDLE_VALUE;
    const ULONGLONG end = GetTickCount64() + 15000;
    while (GetTickCount64() < end) {
        pipe = CreateFileW(L"\\\\.\\pipe\\ViceHook", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        const DWORD error = GetLastError();
        // busy: the run script is on it; not found: the pipe is made again after each client
        if (pipe != INVALID_HANDLE_VALUE || (error != ERROR_PIPE_BUSY && error != ERROR_FILE_NOT_FOUND)) break;
        WAIT(50);
    }
    if (pipe == INVALID_HANDLE_VALUE) return "";
    std::string reply;
    DWORD n = 0;
    const std::string out = line + "\n";
    if (WriteFile(pipe, out.data(), static_cast<DWORD>(out.size()), &n, nullptr))
        while (GetTickCount64() < end && reply.find('\n') == std::string::npos) {
            DWORD there = 0;
            char b[2048];
            if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &there, nullptr)) break;
            if (!there) { WAIT(0); continue; }
            if (!ReadFile(pipe, b, there < sizeof(b) ? there : sizeof(b), &n, nullptr) || !n) break;
            reply.append(b, n);
        }
    CloseHandle(pipe);
    return reply;
}
bool has(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }
// WHAT, "sha256 " and a whole hash of 64 hex digits after it, not the "?" of a file that couldn't be read
bool hasHash(const std::string& s, const char* what) {
    const std::string start = std::string(what) + "sha256 ";
    const size_t at = s.find(start);
    if (at == std::string::npos) return false;
    size_t n = 0;
    while (at + start.size() + n < s.size() && isxdigit(static_cast<unsigned char>(s[at + start.size() + n]))) n++;
    return n == 64;
}
// Can a car be made here now? Three tries, and it goes again. Asked before the plate checks, which count a failed spawn as theirs.
bool carCanBeMade() {
    const SpawnModel* car = findModel("banshee");
    for (int i = 0; i < 3 && car; i++) {
        Vehicle v{};
        const bool made = spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 9, 0)), 0.f, &v) && v.valid();
        if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
        pump(1000);
        if (made) return true;
    }
    return false;
}
// Asks for a swap with FILE of ViceHookModuleTest in place (null: no file, the built-in one) and gives what `module` says after it
std::string moduleSwap(const wchar_t* file) {
    const std::wstring place = besideMe(L"ViceHookModules\\plates.asi");
    if (file ? !CopyFileW(besideMe((std::wstring(L"ViceHookModuleTest\\") + file + L".asi").c_str()).c_str(), place.c_str(), FALSE)
             : !DeleteFileW(place.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
        return "the file could not be put there, Windows error " + std::to_string(GetLastError());
    if (!has(pipeSay("module swap plates"), "\"ok\":true")) return "the swap line was not taken";
    WAIT(0);
    WAIT(0);
    return pipeSay("module");
}
void selftestModPlates() {
    const char* const back = "last stop: 0 hooks left by it, the game's own bytes are back at 1 of 1";
    const auto setup = [](const std::string& why) { logLine(("selftest SETUP: modplates: " + why + "; nothing was tested").c_str()); };
    if (!getHookFeature("vehiclePlateSet")) return setup("this build has no plate calls, so there is nothing to swap");
    for (const wchar_t* f : {L"first", L"second", L"oldversion", L"othertable", L"faults"})
        if (GetFileAttributesW(besideMe((std::wstring(L"ViceHookModuleTest\\") + f + L".asi").c_str()).c_str()) == INVALID_FILE_ATTRIBUTES)
            return setup("ViceHookModuleTest is not beside ViceHook.dll (run with -Extra build\\extra-modules)");
    std::string m = pipeSay("module");
    if (m.empty()) return setup("the control pipe did not answer ([pipe] on = 1 in ViceHook.ini)");
    if (!has(m, "plates: built in") || !has(m, "swaps 0")) return setup("plates is not the built-in one at the start: " + m.substr(0, 400));
    if (!carCanBeMade()) return setup("no test car could be made here");
    CreateDirectoryW(besideMe(L"ViceHookModules").c_str(), nullptr);
    // Later on: what was checked before it stands, the built-in one goes back, and the part ends
    const auto noCar = [](int step) {
        moduleSwap(nullptr);
        RemoveDirectoryW(besideMe(L"ViceHookModules").c_str());
        logLine(("selftest SETUP: modplates: no test car could be made at step " + std::to_string(step) + "; that step and the ones after it were not tested").c_str());
    };

    logLine("modplates: 1, the built-in one");
    selftestPlates();
    m = pipeSay("module");
    check("modules 1: no file: the built-in plates run with one hook", has(m, "plates: built in") && has(m, "hooks 1,"), m.c_str());

    logLine("modplates: 2, a file in its place");
    m = moduleSwap(L"first");
    check("modules 2: the file takes its place, named with its build and hash; the setup's own bytes were back in between",
          hasHash(m, "build first, ") && has(m, back), m.c_str());
    if (!carCanBeMade()) return noCar(2);
    selftestPlates();

    logLine("modplates: 3, a second build");
    m = moduleSwap(L"second");
    check("modules 3: the second build takes its place", hasHash(m, "build second, ") && has(m, "swaps 2") && has(m, back), m.c_str());
    if (!carCanBeMade()) return noCar(3);
    selftestPlates();

    logLine("modplates: 4, 20 swaps while cars are made");
    const SpawnModel* car = findModel("banshee");
    int made = 0, swapped = 0, oneHook = 0, bytes = 0, kept = 0;
    std::string wrong;
    for (int i = 0; i < 20 && car; i++) {
        Vehicle v{};
        char text[16], t[16] = {}, want[16];
        snprintf(text, sizeof(text), "MOD %02d", i);
        snprintf(want, sizeof(want), "%-8s", text);
        const bool there = spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 9, 0)), 0.f, &v) && v.valid();
        const BOOL set = there && vehiclePlateSet(v, text);
        pump(i * 70);  // the game sets the plate up about a second after the car is made: before, in and after that
        const std::string after = moduleSwap(i % 2 ? L"second" : L"first");
        const bool took = has(after, i % 2 ? "build second" : "build first") && has(after, ("swaps " + std::to_string(3 + i)).c_str());
        const bool read = there && vehiclePlateGet(v, t, sizeof(t)) && !strcmp(t, want);
        const std::string counted = pipeSay("module");
        const bool hook = has(counted, "hooks 1,"), whole = has(after, back);
        // The hook goes in at the first plate call, so only a swap with a car made for it says anything about the hooks
        made += there, swapped += took, bytes += whole, oneHook += there && hook, kept += set && read;
        if ((!took || !whole || (there && (!hook || !set || !read))) && wrong.empty())
            wrong = "; first wrong at swap " + std::to_string(i + 1) + ": set " + std::to_string(set) + ", read '" + t + "', " + counted.substr(0, 700);
        if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
    }
    char d[1200];
    snprintf(d, sizeof(d), "%d cars made, %d swapped, %d with one hook after, %d with the setup's own bytes back, %d plates as set%s", made, swapped, oneHook, bytes, kept, wrong.c_str());
    check("modules 4: 20 swaps one after the other: each taken, the setup's own bytes back in each", swapped == 20 && bytes == 20, d);
    // A made car with a wrong count or plate is a FAIL however many there are; too few right ones prove nothing
    const bool enough = made >= 15;
    if (!enough) logLine((std::string("selftest SETUP: modplates: 4, fewer than 15 of 20 cars were made, so the hooks and plates were not tested enough: ") + d).c_str());
    if (enough || oneHook != made) check("modules 4: one hook after each swap a car was made for", oneHook == made, d);
    if (enough || kept != made) check("modules 4: each car made keeps the plate it was given over its swap", kept == made, d);

    logLine("modplates: 5, files that have to be refused");
    const struct { const wchar_t* file; const char* why; const char* what; } bad[] = {
        {L"oldversion", "refused: ViceHookModules\\\\plates.asi is for ViceHook ", "modules 5: a file for another version is refused and the old one still reads plates"},
        {L"othertable", "has the right version but was built from another src/module.h", "modules 5: a file of this version with another table is refused and the old one still reads plates"},
        {L"faults", "refused: start faulted (", "modules 5: a file whose start faults is refused and the old one runs again and still reads plates"}};
    for (const auto& b : bad) {
        m = moduleSwap(b.file);
        Vehicle v{};
        char t[16] = {};
        const bool ok = car && spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 9, 0)), 0.f, &v) && v.valid();
        const bool plates = ok && vehiclePlateSet(v, "STILL") && vehiclePlateGet(v, t, sizeof(t)) && !strcmp(t, "STILL   ");
        if (!ok) logLine("selftest SETUP: modplates: 5, no car was made, so the plate was not read");
        check(b.what, has(m, b.why) && has(m, "build second") && (plates || !ok), (m + " plate '" + t + "'").c_str());
        if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
    }

    m = moduleSwap(nullptr);
    check("modules: with the file gone the built-in one is back", has(m, "plates: built in") && has(m, "last: swapped to built in"), m.c_str());
    RemoveDirectoryW(besideMe(L"ViceHookModules").c_str());
}

// ---- part "updates": B34, the update check. With the answer off nothing goes online (no request, updatesCheck says FALSE).
// With it on, a pass asks for ViceHook's latest release and for the plugin that names a repo in its manifest; with
// ViceHookTest.asi loaded the answers are updates-fixture\OWNER-REPO.json beside ViceHook.dll (the part writes them), so the
// run needs no network, and a self-test run never goes online even for a repo with no file. The pass lists a newer ViceHook
// and a newer plugin with the release file and the full SHA-256; a plugin on its latest version isn't marked newer.
bool writeText(const std::wstring& path, const std::string& text) {
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
    return true;
}
void selftestUpdates() {
    char d[800];
    wchar_t dll[MAX_PATH] = L"";
    GetModuleFileNameW(GetModuleHandleW(L"ViceHook.dll"), dll, MAX_PATH);
    std::wstring dir(dll);
    dir.resize(dir.find_last_of(L'\\'));
    wchar_t me[MAX_PATH] = L"";
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&selftestUpdates), &self);
    GetModuleFileNameW(self, me, MAX_PATH);
    std::wstring mine(me);
    const std::wstring base = mine.substr(mine.find_last_of(L'\\') + 1, mine.size() - mine.find_last_of(L'\\') - 1 - 4);  // without .asi
    const std::wstring manifest = dir + L"\\" + base + L".manifest.ini", fixtures = dir + L"\\updates-fixture";

    // off: no request
    updatesAnswer(FALSE);
    int r0 = 0, r1 = 0;
    updatesStatus(&r0);
    const BOOL offStart = updatesCheck();
    WAIT(1500);
    updatesStatus(&r1);
    snprintf(d, sizeof(d), "answer %d, updatesCheck %d, requests %d -> %d", updatesState(), offStart, r0, r1);
    check("B34: with the check off nothing goes online (no request, updatesCheck says FALSE)", updatesState() == 0 && !offStart && r1 == r0, d);

    // on, with the self-test's files
    CreateDirectoryW(fixtures.c_str(), nullptr);
    const std::string shaHv(64, 'a'), shaPl(64, 'b');
    const bool wrote =
        writeText(fixtures + L"\\0x000NULL-vicehook.json", std::string("{\"tag_name\":\"v9.9.9\",\"assets\":[{\"name\":\"ViceHook-9.9.9-windows-x64.zip\",\"digest\":\"sha256:") + shaHv +
                                                              "\"},{\"name\":\"ViceHook-9.9.9-windows-x64.zip.sha256\"}]}") &&
        writeText(fixtures + L"\\vhtest-plugin.json", std::string("{\"tag_name\":\"v1.2.0\",\"assets\":[{\"name\":\"VhTestPlugin-1.2.0.asi.sha256\"},{\"name\":\"VhTestPlugin-1.2.0.asi\",\"digest\":\"sha256:") + shaPl + "\"}]}") &&
        writeText(manifest, "[plugin]\r\nversion = 1.0.0\r\ngithub = vhtest/plugin\r\nasset = VhTestPlugin-\r\n");
    check("B34: the part's fixture files are written", wrote, "");
    if (!wrote) return;
    updatesAnswer(TRUE);
    int q0 = 0;
    updatesStatus(&q0);
    const BOOL started = updatesCheck();
    int status = 0;
    for (int i = 0; i < 100 && status != 2; i++) {
        WAIT(100);
        status = updatesStatus(nullptr);
    }
    int q1 = 0;
    updatesStatus(&q1);
    VhUpdate list[16] = {};
    const int n = updatesList(list, 16);
    const VhUpdate* hv = nullptr;
    const VhUpdate* pl = nullptr;
    for (int i = 0; i < n && i < 16; i++) {
        if (!strcmp(list[i].name, "ViceHook")) hv = &list[i];
        if (strstr(list[i].file, "VhTestPlugin-1.2.0.asi") && !strstr(list[i].file, ".sha256")) pl = &list[i];
    }
    snprintf(d, sizeof(d), "started %d, status %d, %d entries, requests %d -> %d; ViceHook %s newer %d file %s; plugin %s newer %d file %s sha %.8s...", started, status, n, q0, q1,
             hv ? hv->latest : "-", hv ? hv->newer : -1, hv ? hv->file : "-", pl ? pl->latest : "-", pl ? pl->newer : -1, pl ? pl->file : "-", pl ? pl->sha256 : "-");
    check("B34: with the check on, a pass lists the newer ViceHook and the newer plugin with the release file and the full SHA-256",
          started && status == 2 && hv && hv->newer && hv->answered && !strcmp(hv->latest, "v9.9.9") && !strcmp(hv->file, "ViceHook-9.9.9-windows-x64.zip") && shaHv == hv->sha256 && pl &&
              pl->newer && !strcmp(pl->latest, "v1.2.0") && shaPl == pl->sha256 && q1 - q0 == n && strlen(hv->url) > 20, d);

    // clean up: the files, and the answer back to off
    DeleteFileW(manifest.c_str());
    DeleteFileW((fixtures + L"\\0x000NULL-vicehook.json").c_str());
    DeleteFileW((fixtures + L"\\vhtest-plugin.json").c_str());
    RemoveDirectoryW(fixtures.c_str());
    updatesAnswer(FALSE);
}

// ---- part "vehmods": W24, vehicle parts. A banshee: vehicleModFits says a roof siren (a part only four other models name)
// doesn't fit it, says every part the car came with does, and vehiclePartValue gives its rim, wheel size and width steps as
// numbers; then addVehiclePart puts the siren on, getVehicleParts lists it, and removeVehiclePart takes it off. The fit and the
// values come from vicerpf's catalogues (vicerpf 0.7.0 or newer, made the first time they are asked for).
bool hasPart(const uint32_t* p, int n, uint32_t id) { return std::find(p, p + std::max(n, 0), id) != p + std::max(n, 0); }
void selftestVehMods() {
    constexpr uint32_t kRoofSiren = 0x5D95D924u;
    char d[900];
    const SpawnModel* car = findModel("banshee");
    if (!car) return check("W24: a car to spawn", false, "not in the model list");
    Vehicle v{};
    const bool made = spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 9, 0)), 0.f, &v) && v.valid();
    check("W24: a car is made", made, "");
    if (!made) return;
    WAIT(2000);  // its parts are on
    int fit = -1;
    for (ULONGLONG end = GetTickCount64() + 180000; GetTickCount64() < end && (fit = vehicleModFits(v, kRoofSiren)) == -1; WAIT(200)) {}
    uint32_t parts[512];
    const int n = getVehicleParts(v, parts, 512);
    int own1 = 0, own0 = 0, ownUnknown = 0;
    std::string misfit;
    for (int i = 0; i < n; i++) {
        const int f = vehicleModFits(v, parts[i]);
        (f == 1 ? own1 : f == 0 ? own0 : ownUnknown)++;
        if (f != 1 && misfit.size() < 120) {
            char b[16];
            snprintf(b, sizeof(b), " %08X", parts[i]);
            misfit += b;
        }
    }
    snprintf(d, sizeof(d), "roof siren %08X: fits %d; the car's own %d parts: %d fit, %d don't, %d can't tell; not fitting:%s", kRoofSiren, fit, n, own1, own0, ownUnknown, misfit.c_str());
    // most of the car's parts are in its own list; some it wears are parts dozens of other models name and its own list doesn't (a
    // 0 means "not in this model's list", and addVehiclePart takes them anyway)
    check("W24: vehicleModFits says a roof siren doesn't fit a banshee, and that most of the parts it came with do", fit == 0 && n > 20 && own1 * 10 >= n * 7 && ownUnknown == 0, d);
    // the game's data: rim step 3459b82d is 0.7, wheel size step d360c53d 1.2, width step cca266ec 1.0; a siren is no step
    float rim = -9, size = -9, width = -9, none = -9;
    const BOOL gotRim = vehiclePartValue(0x3459B82Du, VH_PART_RIM_SIZE, &rim), gotSize = vehiclePartValue(0xD360C53Du, VH_PART_WHEEL_SIZE, &size),
               gotWidth = vehiclePartValue(0xCCA266ECu, VH_PART_WHEEL_WIDTH, &width), noValue = vehiclePartValue(kRoofSiren, VH_PART_RIM_SIZE, &none);
    int ownRims = 0;
    std::string rimList;
    for (int i = 0; i < n; i++) {
        float x;
        if (vehiclePartValue(parts[i], VH_PART_RIM_SIZE, &x)) {
            ownRims++;
            char b[32];
            snprintf(b, sizeof(b), " %08X=%.2f", parts[i], x);
            rimList += b;
        }
    }
    snprintf(d, sizeof(d), "rim step 3459b82d %d %.3f, wheel size step d360c53d %d %.3f, width step cca266ec %d %.3f; the siren has a rim value: %d; the car's own rim-field parts: %d%s",
             gotRim, rim, gotSize, size, gotWidth, width, noValue, ownRims, rimList.c_str());
    check("W24: vehiclePartValue gives wheel steps as the game's numbers, none for a part that isn't a step, and the car's own steps are there",
          gotRim && std::fabs(rim - 0.7f) < 0.001f && gotSize && std::fabs(size - 1.2f) < 0.001f && gotWidth && std::fabs(width - 1.0f) < 0.001f && !noValue && ownRims >= 1, d);
    const BOOL added = addVehiclePart(v, kRoofSiren);
    WAIT(700);
    uint32_t after[512];
    const int na = getVehicleParts(v, after, 512);
    const bool listed = hasPart(after, na, kRoofSiren);
    const BOOL removed = removeVehiclePart(v, kRoofSiren);
    WAIT(700);
    uint32_t gone[512];
    const int ng = getVehicleParts(v, gone, 512);
    snprintf(d, sizeof(d), "added %d, listed %d (%d parts); removed %d, then listed %d (%d parts)", added, listed, na, removed, hasPart(gone, ng, kRoofSiren), ng);
    check("W24: a siren part added with the game's add routine is listed, and removeVehiclePart takes it off",
          added && listed && removed && !hasPart(gone, ng, kRoofSiren), d);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
}

// ---- part "updatesreal": B34, the one real request. Run with ViceHook.ini [updates] fixtures=0, so that no fixture file is read and ViceHook asks
// GitHub itself: GET https://api.github.com/repos/0x000NULL/vicehook/releases/latest, twice (once as ViceHook's own check, once for the
// part's own manifest naming that same repo at version 0.0.1). Needs the owner's OK before it runs (it goes online).
void selftestUpdatesReal() {
    char d[900];
    wchar_t dll[MAX_PATH] = L"";
    GetModuleFileNameW(GetModuleHandleW(L"ViceHook.dll"), dll, MAX_PATH);
    std::wstring dir(dll);
    dir.resize(dir.find_last_of(L'\\'));
    wchar_t me[MAX_PATH] = L"";
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&selftestUpdatesReal), &self);
    GetModuleFileNameW(self, me, MAX_PATH);
    std::wstring mine(me);
    const std::wstring base = mine.substr(mine.find_last_of(L'\\') + 1, mine.size() - mine.find_last_of(L'\\') - 1 - 4);
    const std::wstring manifest = dir + L"\\" + base + L".manifest.ini";
    const bool wrote = writeText(manifest, "[plugin]\r\nversion = 0.0.1\r\ngithub = 0x000NULL/vicehook\r\nasset = ViceHook-\r\n");
    check("B34: the part's manifest is written", wrote, "");
    if (!wrote) return;
    updatesAnswer(TRUE);
    int q0 = 0;
    updatesStatus(&q0);
    const BOOL started = updatesCheck();
    int status = 0;
    for (int i = 0; i < 300 && status != 2; i++) {  // 30 s: two requests with 5 s timeouts
        WAIT(100);
        status = updatesStatus(nullptr);
    }
    int q1 = 0;
    updatesStatus(&q1);
    VhUpdate list[16] = {};
    const int n = updatesList(list, 16);
    const VhUpdate* hv = nullptr;
    const VhUpdate* pl = nullptr;
    for (int i = 0; i < n && i < 16; i++) (!strcmp(list[i].name, "ViceHook") ? hv : pl) = &list[i];
    auto hex64 = [](const char* s) {
        if (strlen(s) != 64) return false;
        for (const char* c = s; *c; c++)
            if (!isxdigit(static_cast<unsigned char>(*c))) return false;
        return true;
    };
    snprintf(d, sizeof(d), "started %d, status %d, %d entries, requests %d -> %d; ViceHook answered %d latest %s file %s sha %.12s... newer %d; plugin answered %d latest %s file %s newer %d",
             started, status, n, q0, q1, hv ? hv->answered : -1, hv ? hv->latest : "-", hv ? hv->file : "-", hv ? hv->sha256 : "-", hv ? hv->newer : -1,
             pl ? pl->answered : -1, pl ? pl->latest : "-", pl ? pl->file : "-", pl ? pl->newer : -1);
    check("B34: asking GitHub for real lists the real latest release for ViceHook and for a plugin whose manifest names the repo, with the release file and its SHA-256",
          started && status == 2 && q1 - q0 == 2 && hv && hv->answered && strlen(hv->latest) > 1 && !strncmp(hv->file, "ViceHook-", 9) && hex64(hv->sha256) && pl && pl->answered &&
              pl->newer && !strcmp(pl->latest, hv->latest) && !strncmp(pl->file, "ViceHook-", 9) && hex64(pl->sha256) && strstr(hv->url, "github.com/0x000NULL/vicehook"), d);
    DeleteFileW(manifest.c_str());
    updatesAnswer(FALSE);
}

// ---- part "scriptcounts": B27 reworked, what a script owns against the game's limit. scriptSpawnCount reads how many vehicles and
// peds this script owns (mission entities it made) and the limit (98 cars, 120 peds); three of each make the count three more, letting one go
// makes it one less, scriptSpawnCounts lists this script among those that own something; then cars are made until the game's limit and
// the spawn refuses at once (not after 300 frames) with the count at 98 of 98; everything is deleted after and the count is back.
void selftestScriptCounts() {
    char d[900];
    const SpawnModel *car = findModel("banshee"), *ped = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    if (!car || !ped) return check("B27: a car and a ped to spawn", false, "not in the model list");
    std::string trail;  // is the player's ped a mission entity of this thread, at each step
    auto playerOwn = [&](const char* step) {
        const Ped pl = PLAYER::PLAYER_PED_ID();
        nativeInit(0xB24B442EEC7E6F09ull), nativePush64(pl.a), nativePush64(pl.b);
        const int mission = static_cast<int>(nativeCall()[0] & 0xFF);
        nativeInit(0x5B4D4934A2E49B9Eull), nativePush64(pl.a), nativePush64(pl.b);
        char one[80];
        snprintf(one, sizeof(one), "%s mission %d thread %llu; ", step, mission, static_cast<unsigned long long>(nativeCall()[0]));
        trail += one;
    };
    std::string ownedTrail;
    // every ped this thread owns now: pool index (from the handle), model, whether the player's, at each step
    auto ownedPeds = [&](const char* step) {
        const uint32_t myThread = vh::invoke<uint32_t>(0x9410969FAAADA3CBull);
        const Ped pl = PLAYER::PLAYER_PED_ID();
        std::vector<Entity> ps(700);
        const int np = worldGetAll(VH_WORLD_PEDS, ps.data(), 700);
        std::string one = std::string(step) + ":";
        for (int i = 0; i < np && i < 700; i++) {
            nativeInit(0xB24B442EEC7E6F09ull), nativePush64(ps[i].a), nativePush64(ps[i].b);
            if (!(nativeCall()[0] & 0xFF)) continue;
            nativeInit(0x5B4D4934A2E49B9Eull), nativePush64(ps[i].a), nativePush64(ps[i].b);
            if (static_cast<uint32_t>(nativeCall()[0]) != myThread) continue;
            char b[80];
            snprintf(b, sizeof(b), " [%llx model %08X%s]", static_cast<unsigned long long>(ps[i].b), static_cast<unsigned>(ENTITY::GET_ENTITY_MODEL(ps[i])),
                     ps[i].a == pl.a && ps[i].b == pl.b ? " PLAYER" : "");
            one += b;
        }
        ownedTrail += one + "; ";
    };
    playerOwn("start");
    ownedPeds("start");
    int c0 = -1, l0 = -1, p0 = -1, pl0 = -1;
    const BOOL okV = scriptSpawnCount(VH_WORLD_VEHICLES, &c0, &l0), okP = scriptSpawnCount(VH_WORLD_PEDS, &p0, &pl0);
    int objCount = -1, objLimit = -1;
    const BOOL okO = scriptSpawnCount(VH_WORLD_OBJECTS, &objCount, &objLimit);
    snprintf(d, sizeof(d), "vehicles %d (limit %d), peds %d (limit %d), objects %d (limit %d)", c0, l0, p0, pl0, objCount, objLimit);
    check("B27: scriptSpawnCount reads what this script owns and the limits (98 cars, 120 peds, none seen for objects)",
          okV && okP && okO && l0 == 98 && pl0 == 120 && objLimit == 0 && c0 >= 0 && p0 >= 0, d);
    std::vector<Vehicle> cars;
    std::vector<Ped> peds;
    for (int i = 0; i < 3; i++) {
        Vehicle v{};
        if (spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(-6.f + i * 3.f, 12, 0)), 0.f, &v) && v.valid()) cars.push_back(v);
        Ped p{};
        if (spawnPed(ped->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(-6.f + i * 3.f, 7, 0)), 0.f, &p) && p.valid()) peds.push_back(p);
    }
    WAIT(500);
    playerOwn("after 3 spawns");
    ownedPeds("after 3 spawns");
    int c1 = 0, p1 = 0;
    scriptSpawnCount(VH_WORLD_VEHICLES, &c1, nullptr);
    scriptSpawnCount(VH_WORLD_PEDS, &p1, nullptr);
    snprintf(d, sizeof(d), "3 cars and 3 peds made (%zu, %zu): vehicles %d -> %d, peds %d -> %d", cars.size(), peds.size(), c0, c1, p0, p1);
    check("B27: three spawns make the script's count three more", cars.size() == 3 && peds.size() == 3 && c1 == c0 + 3 && p1 == p0 + 3, d);
    if (cars.size() < 3 || peds.size() < 3) return;
    ENTITY::SET_VEHICLE_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&cars[0]));
    ENTITY::SET_PED_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&peds[0]));
    WAIT(500);
    playerOwn("after a release");
    ownedPeds("after a release");
    int c2 = 0, p2 = 0;
    scriptSpawnCount(VH_WORLD_VEHICLES, &c2, nullptr);
    scriptSpawnCount(VH_WORLD_PEDS, &p2, nullptr);
    VhScriptSpawns list[64] = {};
    const int n = scriptSpawnCounts(list, 64);
    const uint32_t myHash = vh::invoke<uint32_t>(0xA3D9B69F43D36D80ull), myThread = vh::invoke<uint32_t>(0x9410969FAAADA3CBull);
    const VhScriptSpawns* mine = nullptr;
    for (int i = 0; i < n && i < 64; i++)
        if (list[i].thread == myThread) mine = &list[i];
    snprintf(d, sizeof(d), "after letting one car and one ped go: vehicles %d, peds %d; %d script threads own something, this one (thread %u, script %08X, listed as %08X): %d cars, %d peds", c2, p2, n,
             myThread, myHash, mine ? mine->script : 0, mine ? mine->vehicles : -1, mine ? mine->peds : -1);
    check("B27: letting one go makes the count one less, and scriptSpawnCounts lists this script",
          c2 == c1 - 1 && p2 == p1 - 1 && n >= 1 && mine && mine->script == myHash && mine->vehicles == c2 && mine->peds == p2, d);
    // up to the limit
    int made = 0;
    ULONGLONG slowest = 0;
    bool refusedFast = false;
    std::vector<Vehicle> all = cars;
    for (int i = 0; i < 130; i++) {
        Vehicle v{};
        const ULONGLONG t0 = GetTickCount64();
        const BOOL ok = spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(-30.f + (i % 20) * 3.f, 20.f + (i / 20) * 6.f, 0)), 0.f, &v);
        const ULONGLONG took = GetTickCount64() - t0;
        if (!ok) {
            refusedFast = took < 1500;
            slowest = std::max(slowest, took);
            break;
        }
        made++;
        all.push_back(v);
    }
    playerOwn("after the limit loop");
    ownedPeds("after the limit loop");
    int cl = 0, lim = 0;
    scriptSpawnCount(VH_WORLD_VEHICLES, &cl, &lim);
    snprintf(d, sizeof(d), "made %d more cars until a spawn failed; count %d of %d; the failing call took %llu ms", made, cl, lim, static_cast<unsigned long long>(slowest));
    check("B27: at the limit the count reads 98 of 98 and the next spawn is refused at once", cl == 98 && lim == 98 && refusedFast, d);
    for (Vehicle& v : all) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
    for (Ped& p : peds) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&p));
    WAIT(1500);
    playerOwn("after the deletes");
    ownedPeds("after the deletes");
    stInfo("B27: the player ped's ownership", trail.c_str());
    stInfo("B27: the peds this thread owns at each step", ownedTrail.c_str());
    int cf = 0, pf = 0;
    scriptSpawnCount(VH_WORLD_VEHICLES, &cf, nullptr);
    scriptSpawnCount(VH_WORLD_PEDS, &pf, nullptr);
    snprintf(d, sizeof(d), "after deleting them all: vehicles %d (was %d), peds %d (was %d)", cf, c0, pf, p0);
    // A resident ped (pool index 7, the model key ending 3F959856) joins this thread's count while the limit loop runs and stays; it is
    // no spawn of this part, so the check below counts only the peds this part made (found by handle) and says what else is counted
    int ours = 0, others = 0;
    {
        const uint32_t myThread = vh::invoke<uint32_t>(0x9410969FAAADA3CBull);
        std::vector<Entity> ps(700);
        const int np = worldGetAll(VH_WORLD_PEDS, ps.data(), 700);
        for (int i = 0; i < np && i < 700; i++) {
            nativeInit(0xB24B442EEC7E6F09ull), nativePush64(ps[i].a), nativePush64(ps[i].b);
            if (!(nativeCall()[0] & 0xFF)) continue;
            nativeInit(0x5B4D4934A2E49B9Eull), nativePush64(ps[i].a), nativePush64(ps[i].b);
            if (static_cast<uint32_t>(nativeCall()[0]) != myThread) continue;
            bool mine = false;
            for (const Ped& q : peds)
                if (q.a == ps[i].a && q.b == ps[i].b) mine = true;
            (mine ? ours : others)++;
        }
    }
    snprintf(d + strlen(d), sizeof(d) - strlen(d), "; of the %d peds the thread owns, %d are this part's and %d are others (not made here)", pf, ours, others);
    check("B27: the count is back after the deletes (the peds this part made are off it)", cf <= c0 && ours == 0 && pf - others <= p0, d);
}

// ---- part "phonescreen": B14, a screen of the plugin's own on the in-game phone. phoneScreenOpen sees the phone open; a
// recorded layer (a blue banner with text, a half-clear white box, an opaque red bar) is drawn on the phone's own screen
// by phoneScreenShow, and a picture of the game's frame shows it (the colours the game's lighting gives them are in the
// spec); phoneScreenShow(0) gives the game's screen back, a second picture of the same view shows that.
void selftestPhoneScreen() {
    char d[300];
    const BOOL nothing = phoneScreenShow(999), back = phoneScreenShow(0);
    snprintf(d, sizeof(d), "layer 999: %d, layer 0: %d", nothing, back);
    check("B14: phoneScreenShow is FALSE for a layer that isn't there and TRUE for 0 (the game's own screen)", !nothing && back, d);
    pipeAsk("phonescreen-pad", "pad CONNECT");  // as tools/live.py does: the phone key needs a pad
    bool open = false;
    for (int tryN = 0; tryN < 6 && !open; tryN++) {  // pads 0, 1, 2, twice, as the phone part does
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(tryN % 3, joaat("INPUT_PHONE"), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 3500 && !(open = phoneScreenOpen() != FALSE);) WAIT(100);
    }
    check("B14: phoneScreenOpen sees the phone once it is open", open, open ? "open" : "not seen open in 6 tries");
    if (!open) return;
    const int layer = layerBegin(0);
    drawRect(0.f, 0.f, 1.f, 0.16f, 0x2040C0FF);  // an opaque blue banner (RRGGBBAA)
    drawText("ViceHook layer", 0.06f, 0.04f, 0.035f, 0xFFFFFFFF, 0);
    drawRect(0.2f, 0.3f, 0.6f, 0.2f, 0xFFFFFF80);  // half-clear white: the game's screen shows through
    drawRect(0.1f, 0.6f, 0.8f, 0.1f, 0xE02020FF);  // an opaque red bar
    layerEnd();
    const BOOL shown = phoneScreenShow(layer);
    WAIT(2500);
    shot("phone-screen-on", "frame");
    snprintf(d, sizeof(d), "layer %d, phoneScreenShow %d", layer, shown);
    check("B14: phoneScreenShow takes a recorded layer for the phone's screen", layer > 0 && shown, d);
    phoneScreenShow(0);
    WAIT(2500);
    shot("phone-screen-off", "frame");
    // The phone can be inside an app (a message thread), where cancel only goes back one screen: cancel on each pad, a few times.
    bool closed = false;
    int cancels = 0;
    for (; cancels < 6 && !closed; cancels++) {
        for (int pad = 0; pad < 3; pad++)
            for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 2000 && !(closed = phoneScreenOpen() == FALSE);) WAIT(100);
    }
    snprintf(d, sizeof(d), closed ? "closed after %d cancels" : "still open after %d cancels", cancels);
    check("B14: phoneScreenOpen says the phone is closed once it is", closed, d);
    layerFree(layer);
}

// ---- part "textcard": B41, the game's card for a text message (hudTextCard). A card with the stock picture is shown until the
// game says it is gone, another is taken down early, and a third has a page of the plugin's: the phone is opened while it is up, and
// the page must be on the phone's screen, and off it when the phone is opened the next time. The pictures of the cards are for the
// eye: they show where the game puts one. Each change of the game's own state of a card is an INFO line.
std::vector<std::string> g_cardEvents;  // the phone_card events' texts, script thread
void selftestTextCard() {
    char d[400];
    if (lacks("hudTextCard")) return check("B41: this ViceHook has hudTextCard", false, "an older ViceHook.dll");
    constexpr uint64_t kStock = 0x45A6A00E796DD897ull, kBrian = 0x3878C221F7BDB10Cull;  // the game's picture for no contact, and brian's
    eventSubscribe(g_module, "phone_card", [](const char*, const char* json, void*) { g_cardEvents.push_back(json ? json : ""); }, nullptr);
    const int none = hudTextCard("", "x", 0, 5, 0), longer = hudTextCard("x", "y", 0, 61, 0);
    snprintf(d, sizeof(d), "no sender: %d, 61 s: %d", none, longer);
    check("B41: hudTextCard is 0 for no sender and for over 60 s", !none && !longer, d);

    std::string states;  // the card's states since it was made, "state@ms"
    int state = -2;
    ULONGLONG since = 0;
    auto begin = [&] { states.clear(), state = -2, since = GetTickCount64(); };
    auto look = [&](int id) {
        const int now = hudTextCardStatus(id);
        if (now == state) return;
        state = now;
        states += (states.empty() ? "" : ", ") + std::to_string(now) + "@" + std::to_string(GetTickCount64() - since);
    };
    auto untilGone = [&](int id, ULONGLONG ms) {  // not in the first half second: a card may not be up yet
        for (const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < ms; WAIT(0)) {
            look(id);
            if (state == 6 && GetTickCount64() - since > 500) return true;
        }
        return false;
    };

    begin();
    const int first = hudTextCard("ViceHook", "The first card, with the stock picture.", kStock, 12, 0);
    for (const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < 1500; WAIT(0)) look(first);
    const int early = state;
    shot("textcard-stock", "frame", [&] { look(first), WAIT(0); });
    const bool gone = first && untilGone(first, 60000);
    stInfo("B41 card 1", states.c_str());
    snprintf(d, sizeof(d), "id %d, state %d after 1.5 s, gone %d; %s", first, early, gone, states.substr(0, 250).c_str());
    check("B41: a card is up after 1.5 s and gone by itself after its time", first > 0 && early >= 0 && early != 6 && gone, d);
    if (!first) return;

    begin();
    const int second = hudTextCard("ViceHook", "This card is taken down early.", 0, 30, 0);
    for (const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < 2500; WAIT(0)) look(second);
    shot("textcard-plain", "frame", [&] { look(second), WAIT(0); });  // no picture: the game has another style for that
    const int before = state;
    hudTextCardClear(second);
    const bool cleared = second && untilGone(second, 5000);
    stInfo("B41 card 2", states.c_str());
    snprintf(d, sizeof(d), "id %d, state %d before, gone %d; %s", second, before, cleared, states.substr(0, 250).c_str());
    check("B41: hudTextCardClear takes a card down", second > 0 && before >= 0 && before != 6 && cleared, d);

    pipeAsk("textcard-pad", "pad CONNECT");
    auto open = [&] {
        for (int tryN = 0; tryN < 6 && !phoneScreenOpen(); tryN++) {
            for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(tryN % 3, joaat("INPUT_PHONE"), 1.0f);
            for (const ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 3500 && !phoneScreenOpen();) WAIT(100);
        }
        return phoneScreenOpen() != FALSE;
    };
    auto close = [&] {
        for (int n = 0; n < 6 && phoneScreenOpen(); n++) {
            for (int pad = 0; pad < 3; pad++)
                for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
            for (const ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 2000 && phoneScreenOpen();) WAIT(100);
        }
        WAIT(1500);
        return !phoneScreenOpen();
    };
    if (!close()) return setupMiss("B41: the phone is closed before the card with a page", "still open after 6 cancels");
    const int layer = layerBegin(0);
    drawRect(0.f, 0.f, 1.f, 1.f, 0x10141CFF);  // the same bars as part "phonescreen"'s, on a page of its own
    drawRect(0.f, 0.f, 1.f, 0.16f, 0x2040C0FF);
    drawText("Card page", 0.06f, 0.04f, 0.035f, 0xFFFFFFFF, 0);
    drawRect(0.1f, 0.6f, 0.8f, 0.1f, 0xE02020FF);
    layerEnd();
    g_cardEvents.clear();
    begin();
    const int third = hudTextCard("Brian", "Open the phone to read this.", kBrian, 60, layer);
    for (const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < 1500; WAIT(0)) look(third);
    shot("textcard-brian", "frame", [&] { look(third), WAIT(0); });
    const BOOL tooEarly = hudTextCardOpened(third);
    const int up = state;
    const bool opened = third && open();
    WAIT(300);
    look(third);
    stInfo("B41 card 3", states.c_str());
    snprintf(d, sizeof(d), "id %d, layer %d, state %d before, phone open %d, opened before %d, after %d, events %d: %s; %s", third, layer, up, opened, tooEarly,
             hudTextCardOpened(third), static_cast<int>(g_cardEvents.size()), g_cardEvents.empty() ? "-" : g_cardEvents[0].c_str(), states.substr(0, 150).c_str());
    if (!opened || up < 0 || up == 6) {
        setupMiss("B41: the phone opens while the card is up", d);
    } else {
        check("B41: opening the phone on a card is told once, by hudTextCardOpened and the event phone_card",
              !tooEarly && hudTextCardOpened(third) && g_cardEvents.size() == 1 && g_cardEvents[0] == "{\"id\":" + std::to_string(third) + "}", d);
        WAIT(2200);
        shot("textcard-page", "frame");  // its spec checks the page's bars on the phone's screen
        const bool shut = close(), again = shut && open();
        WAIT(2500);
        if (again) shot("textcard-page-off", "frame");  // its spec checks that they are gone
        snprintf(d, sizeof(d), "closed %d, open again %d, events %d", shut, again, static_cast<int>(g_cardEvents.size()));
        if (!again) setupMiss("B41: the phone closes and opens again", d);
        else check("B41: the phone opened again with no card up tells nothing", g_cardEvents.size() == 1, d);
    }
    close();
    hudTextCardClear(third);
    layerFree(layer);
}

// ---- part "playerfree": B83, gameState and vh.game_state. A thread of this part reads the state every 20 ms from the
// start of the game's load on and keeps each change, so the log has the load, the pause menu and the map, where no script
// may run. The steps: free play with no press, a menu of this plugin's, the phone, the pause menu (START, B) and the map
// (BACK, B). Needs the run script for the pad; the Lua half needs the Lua mod "garage". What the setup can't do says SETUP.
// The control for the map and the pause menu is a walk of our own over the game's list of screens (build 1.0.2.1 only).
struct FreeSeen { ULONGLONG at; uint32_t on, known; };
std::mutex g_freeLock;
std::vector<FreeSeen> g_freeSeen;  // each change, at most 400
std::atomic<bool> g_freeStop{false};
std::thread& g_freeThread = *new std::thread;  // never freed: destroying a running thread at the game's exit would crash it
std::atomic<ULONGLONG> g_freeScriptAt{0};  // when this script last ran: the drive's thread sees the game hold the scripts
ULONGLONG g_freeGap = 0;                   // the longest time between two frames of this script since freeGapStart
void freeGapStart() { g_freeGap = 0, g_freeScriptAt = GetTickCount64(); }
void freeFrame() {  // one frame, for the drive's thread and the gap
    WAIT(0);
    const ULONGLONG now = GetTickCount64();
    g_freeGap = std::max(g_freeGap, now - g_freeScriptAt);
    g_freeScriptAt = now;
}
std::string freeNames(uint32_t on) {
    static const char* const kNames[] = {"loading", "faded_out", "fading", "map", "pause_menu", "paused",
                                         "switching", "cutscene", "dead", "shop_menu", "phone", "menu"};
    std::string s;
    for (int i = 0; i < 12; i++)
        if (on & (1u << i)) s += (s.empty() ? "" : "+") + std::string(kNames[i]);
    if (on & VH_STATE_NOT_READY) s += s.empty() ? "not_ready" : "+not_ready";
    return s.empty() ? "free" : s;
}
std::string freeKnown(uint32_t known) { return (known &= ~VH_STATE_NOT_READY) ? freeNames(known) : "nothing"; }
bool g_freeLoadSeen = false;  // the game was loading or not faded in when the watching began
void freeWatchStart() {
    if (g_freeThread.joinable() || lacks("gameState")) return;
    const BOOL loading = DLC::GET_IS_LOADING_SCREEN_ACTIVE(), faded = CAM::IS_SCREEN_FADED_IN();
    g_freeLoadSeen = loading || !faded;
    char said[120];
    snprintf(said, sizeof(said), "selftest: playerfree: the watching begins: loading screen %d, faded in %d", loading, faded);
    logLine(said);
    g_freeStop = false;
    g_freeThread = std::thread([] {
        uint32_t lastOn = 0, lastKnown = 0;
        for (bool first = true; !g_freeStop; Sleep(20)) {
            uint32_t known = 0;
            const uint32_t on = gameState(&known);
            if (!first && on == lastOn && known == lastKnown) continue;
            first = false, lastOn = on, lastKnown = known;
            std::lock_guard<std::mutex> lock(g_freeLock);
            if (g_freeSeen.size() < 400) g_freeSeen.push_back({GetTickCount64(), on, known});
        }
    });
}
void freeWatchStop() {
    g_freeStop = true;
    if (g_freeThread.joinable()) g_freeThread.join();
}
// A game started on "hold" is the one tools/live.py runs parts in. It watches the load too and leaves what it saw in a file, for a
// playerfree run in the same game: the first line says which game, by its process id and start time. The second is what it saw, or
// "-" for nothing. The plugin's first load in a game writes the "-", whatever its part, so a later reload isn't taken for the start.
std::wstring freeLoadPath() { return besideMe(L"vh-playerfree-load.txt"); }
std::string freeThisGame() {
    FILETIME start{}, end, kernel, user;
    GetProcessTimes(GetCurrentProcess(), &start, &end, &kernel, &user);
    char b[64];
    snprintf(b, sizeof(b), "%lu %08lX%08lX", GetCurrentProcessId(), start.dwHighDateTime, start.dwLowDateTime);
    return b;
}
void freeLoadSave(uint32_t bits) {
    if (FILE* f = _wfopen(freeLoadPath().c_str(), L"wb")) {
        fprintf(f, "%s\n%u\n", freeThisGame().c_str(), bits);
        fclose(f);
    }
}
std::string freeLoadText() {  // the second line on; empty: no file, or another game's
    bool ok = false;
    const std::string text = readFileText(freeLoadPath(), &ok), game = freeThisGame() + "\n";
    return ok && text.rfind(game, 0) == 0 ? text.substr(game.size()) : "";
}
bool freeLoadRead(uint32_t* bits) {  // false: nothing was seen of this game's load
    const std::string text = freeLoadText();
    if (text.empty() || text[0] == '-') return false;
    *bits = strtoul(text.c_str(), nullptr, 10);
    return true;
}
bool g_freeFirst = false;  // the plugin's first load in this game. The ped can't tell: it can be there at a game start too
void freeFirstLoad() {
    if (!freeLoadText().empty()) return;
    // The game can have started without the word file or this plugin: then its log has a reload already
    g_freeFirst = logSinceLoad(true).find("plugins unloaded") == std::string::npos;
    if (FILE* f = _wfopen(freeLoadPath().c_str(), L"wb")) {
        fprintf(f, "%s\n-\n", freeThisGame().c_str());
        fclose(f);
    }
}
// Every bit the thread saw from FROM to TO, the state it started in included.
uint32_t freeSeenBits(ULONGLONG from, ULONGLONG to) {
    std::lock_guard<std::mutex> lock(g_freeLock);
    uint32_t bits = 0;
    for (size_t i = 0; i < g_freeSeen.size(); i++) {
        const ULONGLONG end = i + 1 < g_freeSeen.size() ? g_freeSeen[i + 1].at : ~0ull;
        if (g_freeSeen[i].at > to || end <= from) continue;
        bits |= g_freeSeen[i].on;
    }
    return bits;
}
// What the thread sees in MS of frames. A gap of a quarter second between frames reads as not_ready, as it should, so a window
// with nothing but that and such a gap is watched once more. HITCH: the second one had it too.
uint32_t freeWindow(int ms, bool* hitch) {
    uint32_t seen = 0;
    for (int n = 0; n < 2; n++) {
        freeGapStart();
        const ULONGLONG from = GetTickCount64();
        while (GetTickCount64() < from + ms) freeFrame();
        seen = freeSeenBits(from, GetTickCount64());
        *hitch = seen == VH_STATE_NOT_READY && g_freeGap >= 200;
        if (!*hitch) break;
    }
    return seen;
}
bool freeListFull() {
    std::lock_guard<std::mutex> lock(g_freeLock);
    return g_freeSeen.size() >= 400;
}
void freeSetup(const char* why) { logLine((std::string("selftest SETUP: playerfree: ") + why).c_str()); }
void freeLogChanges() {  // every change, for a FAIL to be read from
    std::lock_guard<std::mutex> lock(g_freeLock);
    char d[700];
    for (const FreeSeen& s : g_freeSeen) {
        snprintf(d, sizeof(d), "selftest: playerfree: +%llu ms %s (can be told: %s)", s.at - g_freeSeen.front().at, freeNames(s.on).c_str(),
                 freeKnown(s.known).c_str());
        logLine(d);
    }
}
// The control: a screen's app in the game's own list, walked by hand on the game's thread. The list is sorted by hash, an entry is
// 16 bytes (the hash, the app at +8), and the app's byte at +0x3A is 0 closed, 2 open, 3 opening. 0: not found.
bool freeBuild() { return getGameVersion() == 1794606036; }
uint8_t* freeApp(uint32_t hash) {
    const uint8_t* const base = static_cast<const uint8_t*>(getGameBase());
    uint8_t *manager = nullptr, *entries = nullptr, *app = nullptr;
    uint16_t count = 0;
    if (!freeBuild() || !base || !memRead(base + 0x9E24E10, &manager, 8) || !manager || !memRead(manager + 0x20, &entries, 8) || !entries ||
        !memRead(manager + 0x28, &count, 2))
        return nullptr;
    for (int i = 0; i < count; i++) {
        uint32_t h = 0;
        if (!memRead(entries + i * 16, &h, 4)) return nullptr;
        if (h == hash) return memRead(entries + i * 16 + 8, &app, 8) ? app : nullptr;
    }
    return nullptr;
}
int freeAppState(const uint8_t* app) {  // -1: can't tell
    uint8_t s = 0;
    return app && memRead(app + 0x3A, &s, 1) ? s : -1;
}
int freePaused() {  // one of the game's three pause bytes is set: any thread. -1: can't tell
    const uint8_t* const base = static_cast<const uint8_t*>(getGameBase());
    uint8_t a = 0, b = 0, c = 0;
    if (!freeBuild() || !base || !memRead(base + 0xABBE2E0, &a, 1) || !memRead(base + 0xABBE2E1, &b, 1) || !memRead(base + 0x7446278, &c, 1)) return -1;
    return a || b || c;
}
std::string freePauseBytes() {  // the game's three pause bytes and the loading dword, raw: any thread
    const uint8_t* const base = static_cast<const uint8_t*>(getGameBase());
    uint8_t a = 0, b = 0, c = 0;
    uint32_t load = 0;
    if (!freeBuild() || !base || !memRead(base + 0xABBE2E0, &a, 1) || !memRead(base + 0xABBE2E1, &b, 1) || !memRead(base + 0x7446278, &c, 1) ||
        !memRead(base + 0x7453ED0, &load, 4))
        return "not read";
    char d[80];
    snprintf(d, sizeof(d), "script %02X screen %02X request %02X loading %u", a, b, c, load);
    return d;
}
bool freeHeld() {
    const ULONGLONG at = g_freeScriptAt;  // before the clock, or a frame in between lies ahead of it
    return GetTickCount64() - at > 1500;
}
void freePicture(const char* name) {  // from the drive's thread: Sleep, never WAIT
    logLine((std::string("selftest: picture ") + name + " window").c_str());
    const std::wstring base = besideMe(L"shots\\") + std::wstring(name, name + strlen(name));
    for (ULONGLONG end = GetTickCount64() + 15000; GetTickCount64() < end; Sleep(100))
        if (DeleteFileW((base + L".done").c_str()) || DeleteFileW((base + L".none").c_str())) return;
}
struct FreeDrive {
    bool held = false, read = false, closed = false;  // the pause menu held the scripts, still did after it was read, and let them go again
    bool shut = false;                           // at the end neither screen is open and scripts run
    uint32_t pauseOn = 0, pauseKnown = 0;        // what the thread was told with the pause menu up
    int pauseApp = -1;                           // the pause menu's app then, by our own walk
    std::string pauseBytes;
    bool mapHeld = false, mapClosed = false;
    uint32_t mapOn = 0, mapKnown = 0;
    int mapApp = -1;
    std::string mapBytes;
    int mapBefore = -1, pauseBefore = -1;        // the two apps before START
    std::atomic<uint8_t*> pauseAt{nullptr}, mapAt{nullptr};  // the two apps, found by the script each frame
    std::atomic<bool> finished{false};
};
FreeDrive g_freeDrive;
// Neither screen is up: scripts run, the game isn't paused and neither app is open or opening, for half a second. An app need not be
// at 0: in one run at least one of the two was at neither 0 nor 2 for a minute after the pause menu had closed. 3 counts as opening
// unless the app was at 3 before START already. From the drive's thread.
bool freeShut() {
    const FreeDrive& r = g_freeDrive;
    auto up = [](int now, int before) { return now == 2 || (now == 3 && before != 3); };
    for (int i = 0; i < 6; i++) {
        if (i) Sleep(100);
        if (freeHeld() || freePaused() == 1 || up(freeAppState(r.mapAt), r.mapBefore) || up(freeAppState(r.pauseAt), r.pauseBefore)) return false;
    }
    return true;
}
void freeLogApps(const char* when) {
    char d[200];
    snprintf(d, sizeof(d), "selftest: playerfree: %s: the map's app %d, the pause menu's app %d (2 is open, -1 can't tell); %s", when, freeAppState(g_freeDrive.mapAt),
             freeAppState(g_freeDrive.pauseAt), freePauseBytes().c_str());
    logLine(d);
}
// B until both are shut, every 2 s, at most a minute.
bool freeBack() {
    for (int n = 0; n < 30; n++) {
        if (freeShut()) return true;
        askFrom("pad B");
        Sleep(2000);
    }
    return freeShut();
}
void freeDriveThread() {
    FreeDrive& d = g_freeDrive;
    for (int i = 0; i < 20 && !(d.mapAt && d.pauseAt); i++) Sleep(100);  // the script finds both in its first frame
    d.mapBefore = freeAppState(d.mapAt), d.pauseBefore = freeAppState(d.pauseAt);
    freeLogApps("before START");
    for (int n = 0; n < 3 && !d.held; n++) {  // the first press can come before the game polls the pad
        askFrom("pad START");
        for (int i = 0; i < 40 && !(d.held = freeHeld()); i++) Sleep(100);
    }
    if (!d.held) Sleep(2000), d.held = freeHeld();  // it can open late, after the last press
    if (d.held) {
        Sleep(1000);
        freePicture("playerfree-pause");
        d.pauseOn = gameState(&d.pauseKnown);
        d.pauseApp = freeAppState(d.pauseAt), d.pauseBytes = freePauseBytes();
        d.read = freeHeld();  // still up after the picture, so the reading is of the menu
        d.closed = freeBack();
        freeLogApps(d.closed ? "the pause menu closed" : "the pause menu did not close");
        if (d.closed) {
            Sleep(3000);
            askFrom("pad BACK");
            Sleep(3000);
            freePicture("playerfree-map");
            for (int i = 0; i < 20; i++, Sleep(100)) {  // a hitch in the picture is not the map's answer
                d.mapOn = gameState(&d.mapKnown);
                if (d.mapKnown & VH_STATE_MAP || freeHeld()) break;
            }
            d.mapApp = freeAppState(d.mapAt), d.mapBytes = freePauseBytes();
            d.mapHeld = freeHeld();
            askFrom("pad B");
            Sleep(1500);
            d.mapClosed = freeBack();
            freeLogApps(d.mapClosed ? "the map closed" : "the map did not close");
        }
    }
    d.shut = d.held ? d.closed && d.mapClosed : freeBack();  // not held, but a screen can be open all the same
    if (freeHeld()) {  // the script may never run again, so what it would have said is said here
        char s[400];
        snprintf(s, sizeof(s), "the %s did not close in a minute, so nothing after it was tested; with the pause menu up: %s; can be told: %s; %s",
                 d.closed ? "map" : "pause menu", freeNames(d.pauseOn).c_str(), freeKnown(d.pauseKnown).c_str(), d.pauseBytes.c_str());
        freeSetup(s);
        freeLogChanges();
    }
    d.finished = true;
}
void selftestPlayerFree() {
    char d[700];
    if (lacks("gameState")) return check("B83: this ViceHook has gameState", false, "an older ViceHook.dll");
    const auto setup = freeSetup;
    freeWatchStart();  // a reload into a running world: no load to see
    // After a while without a press the idle camera is on, and that may not count as the gameplay camera. A pad press ends it. Not in the load.
    const bool shown = waitUntil([] { return CAM::IS_SCREEN_FADED_IN() && !DLC::GET_IS_LOADING_SCREEN_ACTIVE(); }, 60000);
    if (shown) {
        const BOOL idle = CAM::IS_CINEMATIC_IDLE_CAM_RENDERING(), game = CAM::IS_GAMEPLAY_CAM_RENDERING();
        pipeAsk("playerfree-connect", "pad CONNECT");  // a press on an empty pad slot can be missed
        pump(500);
        const std::string lb = pipeAsk("playerfree-lb", "pad LB 100");
        pump(1500);
        snprintf(d, sizeof(d), "idle camera %d, gameplay camera %d before it; %.120s", idle, game, lb.c_str());
        stInfo("B83: LB, to end the idle camera", d);
    }
    const bool inPlay = shown && waitUntil([] { return CAM::IS_GAMEPLAY_CAM_RENDERING() && CAM::IS_SCREEN_FADED_IN() &&
                                                       !DLC::GET_IS_LOADING_SCREEN_ACTIVE(); }, 60000);
    if (!inPlay) {
        freeWatchStop();
        freeLogChanges();
        return setup("no free play in time: no gameplay camera, or a fade or loading screen; nothing was tested");
    }
    pump(2000);
    ULONGLONG began = 0;
    {
        std::lock_guard<std::mutex> lock(g_freeLock);
        if (!g_freeSeen.empty()) began = g_freeSeen.front().at;
    }
    // The load: seen by this run when the game was started for it, or left in the file by a start on "hold"
    uint32_t load = 0;
    if (!g_freeFirst && !freeLoadRead(&load)) setup("a reload, and this game's start left no reading of its load, so the loading screen and the fades were not tested");
    else if (g_freeFirst && !g_freeLoadSeen) setup("no loading screen or fade at the first tick, so the loading screen and the fades were not tested");
    else {
        if (g_freeFirst) load = freeSeenBits(began, GetTickCount64());
        check("B83: the game's load reads as loading, faded out or fading", load & (VH_STATE_LOADING | VH_STATE_FADED_OUT | VH_STATE_FADING), freeNames(load).c_str());
    }

    // Free play and no press
    uint32_t known = 0;
    bool hitch = false;
    const uint32_t now = gameState(&known);
    uint32_t seen = freeWindow(3000, &hitch);
    snprintf(d, sizeof(d), "the script: %s; the thread, for 3 s: %s; can be told: %s", freeNames(now).c_str(), freeNames(seen).c_str(),
             freeKnown(known).c_str());
    if (freeListFull()) setup("400 changes in the load, no room for more, so free play was not tested for a thread");
    else if (hitch) setup("a quarter second and more between frames, twice, so free play was not tested for a thread");
    else check("B83: the player is free in free play, for a script and for a thread", !now && !seen, d);
    const uint32_t kAll = VH_STATE_MENU * 2 - 1 - VH_STATE_PHONE;
    check("B83: every state but the phone can be told in free play", (known & kAll) == kAll, d);
    if (now || seen) stInfo("B83: a phone card or a cutscene here is SETUP, not a fault", "see the pictures and the changes below");

    // A menu of this plugin's
    const int owner = inputOwnerPush(g_module, "Free test", 0);
    const uint32_t with = gameState(nullptr);
    inputOwnerPop(owner);
    const uint32_t after = gameState(nullptr);
    snprintf(d, sizeof(d), "open: %s; closed: %s", freeNames(with).c_str(), freeNames(after).c_str());
    check("B83: a mod's menu that holds the input reads as menu, and no longer when it closes", with == (now | VH_STATE_MENU) && after == now, d);

    // Lua, in the same frames of free play
    const std::string lua = pipeAsk("playerfree-lua", "lua @garage local s, why = vh.game_state() return s and tostring(s.free) .. ' ' .. tostring(s.reason) .. ' cutscene=' .. tostring(s.cutscene) or why");
    if (lua.rfind("{\"ok\":true", 0) != 0) setup(("the Lua mod garage gave no answer, so Lua was not tested: " + lua.substr(0, 200)).c_str());
    else check("B83: vh.game_state says free in free play", lua.find("true nil cutscene=false") != std::string::npos, lua.substr(0, 300).c_str());

    // The phone
    pipeAsk("playerfree-pad", "pad CONNECT");
    phoneScreenOpen();  // starts the watching
    pump(1500);
    gameState(&known);
    bool open = false;
    for (int n = 0; n < 6 && !open; n++) {  // pads 0, 1, 2, twice, as the phone part does
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(n % 3, joaat("INPUT_PHONE"), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 3500 && !(open = phoneScreenOpen() != FALSE);) WAIT(100);
    }
    if (!open) setup("the phone did not open in 6 tries, so its state was not tested");
    else {
        pump(200);
        const uint32_t on = gameState(nullptr);
        const std::string luaOn = pipeAsk("playerfree-lua-phone", "lua @garage local s = vh.game_state() return tostring(s.free) .. ' ' .. tostring(s.reason)");
        bool closed = false;
        for (int n = 0; n < 6 && !closed; n++) {
            for (int pad = 0; pad < 3; pad++)
                for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
            for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 2000 && !(closed = phoneScreenOpen() == FALSE);) WAIT(100);
        }
        pump(1000);
        const uint32_t off = gameState(nullptr);
        snprintf(d, sizeof(d), "open: %s; closed (%d): %s; could be told before: %d; Lua, open: %s", freeNames(on).c_str(), closed, freeNames(off).c_str(),
                 (known & VH_STATE_PHONE) != 0, luaOn.substr(0, 200).c_str());
        check("B83: the phone reads as phone while it is open", on == VH_STATE_PHONE, d);
        if (closed) check("B83: the player is free again with the phone away", !off, d);
        else setup("the phone did not close in 6 tries, so the way back was not tested");
        if (luaOn.rfind("{\"ok\":true", 0) == 0) check("B83: vh.game_state gives phone as the reason", luaOn.find("false phone") != std::string::npos, d);
    }

    // The pause menu and the map: a thread drives them, as the pause menu holds this script
    FreeDrive& r = g_freeDrive;
    freeGapStart();
    std::thread drive(freeDriveThread);
    // Each frame a script gets, the map and pause menu bits against our own walk. The bits are of the frame's start, so one frame of
    // difference is a change in between; two in a row are not.
    int frames = 0, differ = 0, worst = 0, mapFrames = 0, pauseFrames = 0, both = 0;
    while (!r.finished) {
        freeFrame();
        uint8_t* const pauseApp = freeApp(0x01C46AD2), * const mapApp = freeApp(0x8646B488);
        r.pauseAt = pauseApp, r.mapAt = mapApp;
        uint32_t k = 0;
        const uint32_t on = gameState(&k);
        if (!freeBuild() || !(k & VH_STATE_MAP) || !(k & VH_STATE_PAUSE_MENU)) continue;
        const bool mapOpen = freeAppState(mapApp) == 2, pauseOpen = freeAppState(pauseApp) == 2;
        frames++, mapFrames += mapOpen, pauseFrames += pauseOpen;
        both += (mapOpen && on & VH_STATE_MAP) || (pauseOpen && on & VH_STATE_PAUSE_MENU);
        differ = mapOpen != ((on & VH_STATE_MAP) != 0) || pauseOpen != ((on & VH_STATE_PAUSE_MENU) != 0) ? differ + 1 : 0;
        worst = std::max(worst, differ);
    }
    drive.join();
    snprintf(d, sizeof(d), "%d frames, the map open in %d, the pause menu in %d; gameState said so too in %d; at most %d in a row differed", frames, mapFrames,
             pauseFrames, both, worst);
    if (worst >= 2 || both) check("B83: map and pause_menu say what the game's own list of screens says", worst < 2 && both, d);
    else setup((std::string("no script ran for two frames with the map or the pause menu open, so those two bits were not seen on: ") + d).c_str());
    if (!r.read) setup("START did not open the pause menu, or it closed before it was read; it and the map were not tested");
    else {
        snprintf(d, sizeof(d), "%s; can be told: %s; %s; the menu's app %d (2 is open); picture playerfree-pause", freeNames(r.pauseOn).c_str(),
                 freeKnown(r.pauseKnown).c_str(), r.pauseBytes.c_str(), r.pauseApp);
        check("B83: with the pause menu up a thread is told paused, and not loading", r.pauseOn & VH_STATE_PAUSED && !(r.pauseOn & VH_STATE_LOADING), d);
        snprintf(d, sizeof(d), "%s; can be told: %s; %s; the map's app %d (2 is open); scripts held %d; closed %d; picture playerfree-map",
                 freeNames(r.mapOn).c_str(), freeKnown(r.mapKnown).c_str(), r.mapBytes.c_str(), r.mapApp, r.mapHeld, r.mapClosed);
        if (!freeBuild()) setup("another game build, so whether the map was open can't be told, and it was not tested");
        else if (r.closed && r.mapApp != 2) setup((std::string("BACK did not open the map, so it was not tested: ") + d).c_str());
        else if (r.closed && !r.mapHeld && !(r.mapKnown & VH_STATE_MAP)) setup((std::string("frames too far apart for 2 s with the map open, so it was not tested: ") + d).c_str());
        else if (r.closed && !r.mapHeld) check("B83: the open map reads as map", r.mapOn & VH_STATE_MAP, d);
        else if (r.closed) stInfo("B83: the map holds the scripts, so a thread can't tell it", d);
    }

    if (!r.shut) setup("the pause menu or the map did not close in time, so free play after them was not tested");
    else {
        pump(3000);
        seen = freeWindow(2000, &hitch);
        if (freeListFull()) setup("400 changes, no room for more, so free play at the end was not tested");
        else if (hitch) setup("a quarter second and more between frames, twice, so free play at the end was not tested");
        else if (phoneScreenOpen()) setup("the phone is still open, so free play at the end was not tested");
        else check("B83: the player is free again at the end", !seen, freeNames(seen).c_str());
    }
    freeWatchStop();
    freeLogChanges();
}

// ---- part "phonemany": B14, more than six tiles. The list's array has room for 16 and the game puts 10 of its own in it,
// so more than six tiles of ours need a bigger one (ViceHook.log says when it made it). The home screen shows 24 tiles (4 a
// row, 6 rows) and does not scroll, so 14 is the most that fit beside the game's 10 (the first run added 16: the last two
// took focus and were off the screen). The part adds 14 tiles and a 15th that must be refused, opens the phone, checks that
// every tile was put in the list, walks the focus with the game's own controls in a snake over the four-wide grid until each
// of ours has had focus (phoneFocusedApp follows the tiles of the home list, the plugin's too), and takes a picture of the
// home screen at the start and where the walk ended; the pictures' specs look for our first and last tile on the screen.
// Then the tiles go.
void selftestPhoneMany() {
    char d[400];
    constexpr int kN = 14;
    const uint64_t icon = 0x7F76BAFA77B67264ull;  // the game's placeholder icon
    uint32_t ids[kN + 1];
    for (int i = 0; i <= kN; i++) ids[i] = 0x56485420u + i;
    if (lacks("phoneAppAdd") || lacks("phoneAppShown") || lacks("phoneFocusedApp") || lacks("phoneScreenOpen"))
        return check("B14: this ViceHook has the phone calls", false, "an older ViceHook.dll");
    int added = 0;
    for (int i = 0; i < kN; i++) added += phoneAppAdd(ids[i], icon) != FALSE;
    const BOOL more = phoneAppAdd(ids[kN], icon);
    snprintf(d, sizeof(d), "%d of %d added, the 15th gave %d", added, kN, more);
    check("B14: phoneAppAdd takes 14 tiles and refuses a 15th", added == kN && !more, d);
    auto removeAll = [&] {
        for (int i = 0; i <= kN; i++) phoneAppRemove(ids[i]);
    };
    if (added != kN) return removeAll();
    phoneFocusedApp();  // the first call starts the looking
    phoneScreenOpen();  // the same for the phone being open, which the cancels at the end ask
    pipeAsk("phonemany-pad", "pad CONNECT");  // as the phone part does: the phone key needs a pad
    int pad = 0;
    auto press = [&](const char* control) {
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat(control), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 500;) WAIT(0);
    };
    for (int tryN = 0; tryN < 6 && phoneAppShown(ids[kN - 1]) < 1; tryN++) {  // pads 0, 1, 2, twice
        pad = tryN % 3;
        press("INPUT_PHONE");
        for (ULONGLONG t = GetTickCount64(); phoneAppShown(ids[kN - 1]) < 1 && GetTickCount64() < t + 5000;) WAIT(100);
    }
    int shown = 0;
    for (int i = 0; i < kN; i++) shown += phoneAppShown(ids[i]) >= 1;
    const int game = phoneHomeApps(nullptr, 0);
    snprintf(d, sizeof(d), "%d of %d tiles put in the list, the game's own %d, opened on pad %d", shown, kN, game, pad);
    check("B14: all 14 tiles are in the list once the phone is open, and the game's own are still there", shown == kN && game >= 8, d);
    const bool grew = logSinceLoad().find("phone apps: the list's array is now") != std::string::npos;
    const bool odd = logSinceLoad().find("phone apps: the bigger array was not as expected") != std::string::npos;
    snprintf(d, sizeof(d), "grew line %s, refusal line %s", grew ? "there" : "MISSING", odd ? "THERE" : "not there");
    check("B14: ViceHook.log says the list's array was made bigger, and not that it refused to", grew && !odd, d);
    if (shown == kN) {
        WAIT(1500);
        shot("phone-many-home", "frame");
        bool seen[kN] = {};
        int count = 0, presses = 0;
        auto note = [&] {
            const uint32_t f = phoneFocusedApp();
            for (int i = 0; i < kN; i++)
                if (f == ids[i] && !seen[i]) seen[i] = true, count++;
        };
        static const char* const kSnake[] = {"INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_RIGHT",
                                             "INPUT_GAME_MENU_DOWN",  "INPUT_GAME_MENU_LEFT",  "INPUT_GAME_MENU_LEFT",
                                             "INPUT_GAME_MENU_LEFT",  "INPUT_GAME_MENU_DOWN"};
        for (; count < kN && presses < 96; presses++) {
            press(kSnake[presses % std::size(kSnake)]);
            note();
        }
        std::string missing;
        for (int i = 0; i < kN; i++)
            if (!seen[i]) missing += (missing.empty() ? "" : ",") + std::to_string(i);
        snprintf(d, sizeof(d), "%d of %d had focus after %d presses, last focus %08X%s%s", count, kN, presses, phoneFocusedApp(),
                 missing.empty() ? "" : ", missing tiles ", missing.c_str());
        check("B14: every one of the 14 tiles takes focus when the controls walk the home screen", count == kN, d);
        WAIT(1000);
        shot("phone-many-end", "frame");
    }
    for (int n = 0; n < 6 && phoneScreenOpen(); n++) {  // the phone away: cancel on each pad
        for (int p = 0; p < 3; p++)
            for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(p, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
        WAIT(1500);
    }
    int gone = 0;
    for (int i = 0; i < kN; i++) gone += phoneAppRemove(ids[i]) && phoneAppShown(ids[i]) == -1;
    snprintf(d, sizeof(d), "%d of %d taken off", gone, kN);
    check("B14: phoneAppRemove takes all 14 off", gone == kN, d);
}

// ---- part "phonepill": B14, where the game puts the name pill of the focused tile on the phone's screen, so a plugin can
// draw one of its own. Research: the phone is opened with the first tile focused (the game's pill shows), a picture is
// taken, then a layer of coloured lines every 0.05 down the screen and three across is put on the phone's screen and a
// second picture taken; the pill's place is read off that in fractions of the 512 x 1024 screen.
void selftestPhonePill() {
    char d[200];
    pipeAsk("phonepill-pad", "pad CONNECT");
    bool open = false;
    for (int tryN = 0; tryN < 6 && !open; tryN++) {  // pads 0, 1, 2, twice, as the phone part does
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(tryN % 3, joaat("INPUT_PHONE"), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 3500 && !(open = phoneScreenOpen() != FALSE);) WAIT(100);
    }
    check("B14: the phone opens for the pill picture", open, open ? "open" : "not seen open in 6 tries");
    if (!open) return;
    WAIT(2500);  // the pill fades in under the focused tile
    shot("phonepill-game", "frame");
    static const uint32_t kRow[] = {0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFF00FF, 0xFF00FFFF, 0x00FFFFFF, 0xFFFFFFFF, 0xFF8000FF};
    const int layer = layerBegin(0);
    for (int i = 0; i < 8; i++) drawRect(0.f, 0.60f + 0.05f * i, 1.f, 0.004f, kRow[i]);  // 0.60 red, .65 green, .70 blue, .75 yellow, .80 magenta, .85 cyan, .90 white, .95 orange
    drawRect(0.25f, 0.f, 0.004f, 1.f, 0xFF0000FF);   // x 0.25 red
    drawRect(0.50f, 0.f, 0.004f, 1.f, 0x00FF00FF);   // x 0.50 green
    drawRect(0.75f, 0.f, 0.004f, 1.f, 0x0000FFFF);   // x 0.75 blue
    layerEnd();
    const BOOL shown = phoneScreenShow(layer);
    WAIT(2500);
    shot("phonepill-grid", "frame");
    snprintf(d, sizeof(d), "layer %d, phoneScreenShow %d", layer, shown);
    check("B14: the calibration lines go on the phone's screen", layer > 0 && shown, d);
    phoneScreenShow(0);
    for (int n = 0; n < 6 && phoneScreenOpen(); n++) {  // the phone away: cancel on each pad
        for (int p = 0; p < 3; p++)
            for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(p, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
        WAIT(1500);
    }
    layerFree(layer);
}

// ---- part "phoneapp": B14, the phone-app example with no UI mod. Run with the example's PhoneApp.asi beside this plugin
// (rt.ps1 -Extra build\extra-phoneapp). The phone is opened and a picture taken with the first tile focused (the game's own
// name pill); the focus is walked to the example's tile, where a picture shows the plugin's own name pill; A chooses it
// and a picture shows the plugin's screen; one move of the focus takes the screen away and a picture shows the game's
// home screen again. The pictures' specs compare each with the first.
void selftestPhoneApp() {
    char d[300];
    const uint32_t app = joaat("examplephoneapp");
    if (lacks("phoneFocusedApp") || lacks("phoneScreenOpen") || lacks("phoneAppShown"))
        return check("B14: this ViceHook has the phone calls", false, "an older ViceHook.dll");
    phoneFocusedApp();  // the first call starts the looking
    phoneScreenOpen();
    pipeAsk("phoneapp-pad", "pad CONNECT");
    int pad = 0;
    auto press = [&](const char* control) {
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat(control), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 500;) WAIT(0);
    };
    bool open = false;
    for (int tryN = 0; tryN < 6 && !open; tryN++) {  // pads 0, 1, 2, twice, as the phone part does
        pad = tryN % 3;
        press("INPUT_PHONE");
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 3500 && !(open = phoneScreenOpen() != FALSE);) WAIT(100);
    }
    const int shown = phoneAppShown(app);
    snprintf(d, sizeof(d), "phone open %d, the example's tile shown %d times (-1: PhoneApp.asi is not loaded)", open, shown);
    check("B14: the phone is open and the example plugin's tile is in its list", open && shown >= 1, d);
    if (!open || shown < 1) return;
    WAIT(2000);
    shot("phoneapp-home", "frame");
    static const char* const kSnake[] = {"INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_RIGHT", "INPUT_GAME_MENU_DOWN",
                                         "INPUT_GAME_MENU_LEFT",  "INPUT_GAME_MENU_LEFT",  "INPUT_GAME_MENU_LEFT",  "INPUT_GAME_MENU_DOWN"};
    int presses = 0;
    for (; phoneFocusedApp() != app && presses < 40; presses++) press(kSnake[presses % std::size(kSnake)]);
    snprintf(d, sizeof(d), "focus %08X after %d presses", phoneFocusedApp(), presses);
    check("B14: the example's tile takes focus", phoneFocusedApp() == app, d);
    WAIT(2000);
    shot("phoneapp-focus", "frame");
    press("INPUT_GAME_MENU_ACCEPT");
    WAIT(1500);
    shot("phoneapp-screen", "frame");
    press("INPUT_GAME_MENU_LEFT");  // one move of the focus: the plugin's screen goes
    WAIT(2000);
    shot("phoneapp-back", "frame");
    snprintf(d, sizeof(d), "focus %08X after a move left", phoneFocusedApp());
    check("B14: moving the focus leaves the example's tile", phoneFocusedApp() != app && phoneFocusedApp() != 0, d);
    for (int n = 0; n < 6 && phoneScreenOpen(); n++) {  // the phone away: cancel on each pad
        for (int p = 0; p < 3; p++)
            for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(p, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
        WAIT(1500);
    }
}

// ---- part "phonereminders": B41, the reminders card on the phone's home screen. Boot with live.ps1 -NoPresses (nothing
// else may press A in the phone). The phone is opened and phoneReminders read: on the test save the card holds the six
// of homePC b41h2 (two group chats, a news item, three social accounts), each with its title. With ViceLua.asi and
// scripts\vh-fields beside it the Lua mod's list must be the same. The picture comes after the reads (the run script's
// LB before a picture moves an app's tab). Then the phone is put away and, 5 s later, phoneReminders must give the same
// copy: the game drops the card's objects when the phone closes, and ViceHook must not read them again.
static std::string reminderDigest(const VhPhoneReminder* r, int n) {
    static const char* const kKinds[] = {"nil", "text", "social", "news"};
    std::string out;
    char b[64];
    for (int i = 0; i < n; i++)
        snprintf(b, sizeof(b), "%s%08X:%08X:%08X:%s", i ? "," : "", r[i].source, r[i].title, r[i].action, r[i].kind >= 1 && r[i].kind <= 3 ? kKinds[r[i].kind] : "nil"),
            out += b;
    return out;
}
void selftestPhoneReminders() {
    char d[600];
    if (lacks("phoneReminders")) return check("B41: phoneReminders", false, "this ViceHook.dll has no phoneReminders");
    struct Want { uint32_t source; const char* title; int kind; };
    static const Want kWant[] = {{0x32420F57, "Vinny, Jason, Lucia", VH_REMINDER_TEXT},      {0x12125E23, "Dre'Quan, Jason, Lucia", VH_REMINDER_TEXT},
                                 {0xD00A3366, "Breaking News!", VH_REMINDER_NEWS},            {0x56E83281, "@KilltelligenceProvisions", VH_REMINDER_SOCIAL},
                                 {0x715D2C95, "@THE_DONDIDDLER", VH_REMINDER_SOCIAL},         {0x1C36C2D2, "@Cal_zone", VH_REMINDER_SOCIAL}};
    const int before = phoneReminders(nullptr, 0);  // starts the looking
    phoneScreenOpen();
    pipeAsk("phonereminders-pad", "pad CONNECT");
    int pad = 0;
    auto press = [&](const char* control) {
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat(control), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 500;) WAIT(0);
    };
    bool open = false;
    for (int tryN = 0; tryN < 6 && !open; tryN++) {
        pad = tryN % 3;
        press("INPUT_PHONE");
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 3500 && !(open = phoneScreenOpen() != FALSE);) WAIT(100);
    }
    snprintf(d, sizeof(d), "phone open %d; before it opened phoneReminders said %d", open, before);
    check("B41: the phone opens, and before that phoneReminders has nothing (0)", open && before == 0, d);
    if (!open) return;
    WAIT(2500);
    VhPhoneReminder r[32] = {};
    const int n = phoneReminders(r, 32);
    int found = 0;
    std::string got;
    for (int i = 0; i < n && i < 32; i++) {
        char t[160] = {}, a[160] = {};
        textLabelGet(r[i].title, t, sizeof(t));
        if (r[i].action) textLabelGet(r[i].action, a, sizeof(a));
        for (const Want& w : kWant) found += r[i].source == w.source && strcmp(t, w.title) == 0 && r[i].kind == w.kind;
        snprintf(d, sizeof(d), "%s%08X \"%s\" \"%s\" kind %d", got.empty() ? "" : "; ", r[i].source, t, a, r[i].kind), got += d;
    }
    stInfo("B41 reminders", got.substr(0, 1500).c_str());
    snprintf(d, sizeof(d), "%d reminders, %d of the 6 of the test save found with their titles and kinds", n, found);
    check("B41: phoneReminders gives the home screen's reminders card: the test save's six, each with its title and kind", n == 6 && found == 6, d);
    const std::string want = reminderDigest(r, n > 0 ? std::min(n, 32) : 0);
    if (GetModuleHandleW(L"ViceLua.asi")) {  // the same from Lua (scripts\vh-fields)
        for (const char* ev : {"vhfields.check", "vhfields.remready"})
            eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
        size_t cursor = g_luaEvents.size();
        eventEmit("vhfields.reminders", "{}");
        std::string lua;
        const bool done = luaEvent("vhfields.remready", &cursor, 30000, &lua);
        snprintf(d, sizeof(d), "Lua's list %s", !done ? "never came" : lua == want ? "the same" : "different");
        check("B41: the Lua mod read the reminders under ViceLua (scripts\\vh-fields), the same as phoneReminders", done && lua == want, d);
        if (done && lua != want) stInfo("B41 lua reminders", lua.substr(0, 500).c_str());
    } else stInfo("B41 lua", "no ViceLua.asi: the Lua check was not run");
    shot("phonereminders-home", "frame");  // after the reads: its LB is the run script's
    for (int k = 0; k < 8 && phoneScreenOpen(); k++) {  // the phone away: cancel on each pad
        for (int p = 0; p < 3; p++)
            for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(p, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
        WAIT(1500);
    }
    const bool closed = !phoneScreenOpen();
    WAIT(5000);
    VhPhoneReminder again[32] = {};
    const int n2 = phoneReminders(again, 32);
    const std::string after = reminderDigest(again, n2 > 0 ? std::min(n2, 32) : 0);
    snprintf(d, sizeof(d), "phone closed %d; 5 s later %d reminders, %s", closed, n2, after == want ? "the same copy" : "different");
    check("B41: with the phone put away, phoneReminders gives the same copy (nothing read from the closed phone)", closed && n2 == n && after == want, d);
}

// ---- part "stall": B50, a script that doesn't wait for 20 s. The game's hang watchdog ends the game 30 s after its
// last frame; 20 s stays under that, so the game must run on, and ViceHook.log must have named this plugin at 2 s and
// 15 s with the time left. A crash here (or a stall past 30 s) is the bug this part is for.
void selftestStall() {
    char d[200];
    const size_t before = logSinceLoad().size();
    const ULONGLONG t0 = GetTickCount64();
    volatile uint64_t spin = 0;
    while (GetTickCount64() - t0 < 20000) spin = spin + 1;  // no WAIT: the whole frame waits on this
    const ULONGLONG held = GetTickCount64() - t0;
    const int frame0 = MISC::GET_FRAME_COUNT();
    pump(2000);
    const int frames = MISC::GET_FRAME_COUNT() - frame0;
    snprintf(d, sizeof(d), "held the frame %.1f s, then %d frames in 2 s", held / 1000.0, frames);
    check("stall: the game runs on after a script that didn't wait for 20 s", frames > 10, d);
    const std::string log = logSinceLoad().substr(before);
    const bool at2 = log.find("ViceHookTest.asi has run 2.") != std::string::npos &&
                     log.find("The game ends itself 30 s after its last frame") != std::string::npos;
    const bool at15 = log.find("ViceHookTest.asi still hasn't waited after 15.") != std::string::npos &&
                      log.find("the game ends itself in about 1") != std::string::npos;
    const bool at25 = log.find("still hasn't waited after 25.") != std::string::npos;
    snprintf(d, sizeof(d), "2 s line %s, 15 s line %s, 25 s line %s", at2 ? "there" : "MISSING", at15 ? "there" : "MISSING",
             at25 ? "there (WRONG: the script held only 20 s)" : "not there");
    check("stall: ViceHook.log named the script at 2 s and 15 s with the time left, and not at 25 s", at2 && at15 && !at25, d);
}

// ---- part "tickfallback": B53, on a boot with ViceHook.ini [debug] tick_drill=1. The PLAYER_PED_ID tick is left off,
// as on a runner whose scripts never enter it; that this part runs at all means the fallback tick (GET_GAME_TIMER) started
// the plugins. ViceHook.log must name the drill and the fallback, and the tick must keep going.
void selftestTickFallback() {
    char d[300];
    const std::string log = logSinceLoad(true);
    const bool drill = log.find("TEST DRILL ON (ViceHook.ini [debug] tick_drill=1)") != std::string::npos;
    const bool fallback = log.find("GET_GAME_TIMER at game+0x") != std::string::npos &&
                          log.find("ticks as well from now on (the fallback tick)") != std::string::npos;
    snprintf(d, sizeof(d), "drill line %d, fallback line %d", drill, fallback);
    check("B53: with the PLAYER_PED_ID tick off, ViceHook.log names the fallback tick on GET_GAME_TIMER", drill && fallback, d);
    const int f0 = MISC::GET_FRAME_COUNT();
    WAIT(1000);
    const int f1 = MISC::GET_FRAME_COUNT();
    snprintf(d, sizeof(d), "GET_FRAME_COUNT %d -> %d over a 1 s WAIT", f0, f1);
    check("B53: a plugin's script runs and waits on the fallback tick", f1 > f0, d);
}

// ---- part "tickcall": B82, the tick comes from the lock call inside PLAYER_PED_ID and the function's first bytes stay
// the game's. A counting jump of the test's own goes on those bytes, as another mod's hook would, and comes off again:
// the tick has to go on through both. Three boots: with no line (the jump goes in after ViceHook), with ViceHook.ini
// [debug] tick_call_drill=1 (ViceHook starts with the jump already there), and with tick_entry=1 (the hook on the first
// bytes: only the rates, to set beside the other two). GET_GAME_TIMER can keep the ticks going when the lock call is
// dead, so each step also reads ViceHook's own counts of where they came from. If the tick stops, the part stops with
// it: the last "B82: now" line names the step. Whole runs give 6 PASS lines, 6 and 2.
struct TickRate { int ticks = 0, frames = 0, quiet = 0, quietJump = 0; ULONGLONG ms = 0, gap = 0; int64_t jump = 0; };
// SECONDS of WAIT(0): the ticks and frames in it, the longest time between two ticks, and the seconds in which no frame
// passed, or COUNTER (the jump's, may be null) didn't rise.
TickRate tickRate(int seconds, volatile int64_t* counter) {
    TickRate r;
    WAIT(0);
    const ULONGLONG t0 = GetTickCount64();
    const int f0 = MISC::GET_FRAME_COUNT();
    const int64_t j0 = counter ? *counter : 0;
    ULONGLONG last = t0;
    for (int s = 1; s <= seconds; s++) {
        const int fs = MISC::GET_FRAME_COUNT();
        const int64_t js = counter ? *counter : 0;
        while (GetTickCount64() < t0 + 1000ull * s) {
            WAIT(0);
            r.ticks++;
            const ULONGLONG now = GetTickCount64();
            r.gap = (std::max)(r.gap, now - last), last = now;
        }
        if (MISC::GET_FRAME_COUNT() == fs) r.quiet++;
        if (counter && *counter == js) r.quietJump++;
    }
    r.frames = MISC::GET_FRAME_COUNT() - f0, r.ms = last - t0;
    if (counter) r.jump = *counter - j0;
    return r;
}
// ViceHook's own count of where the ticks came from: the "script ticks" lines (setPerfLog) that came into the log after
// character FROM, without the first one, whose 10 s began before the step did.
struct TickWays {
    int windows = 0;
    long long frames = 0, lock = 0, bytes = 0, timer = 0, seen = 0;
    double perFrame() const { return frames ? static_cast<double>(lock + bytes + timer) / frames : 0.0; }
    double seenPerFrame() const { return frames ? static_cast<double>(seen) / frames : 0.0; }
};
TickWays tickWays(size_t from) {
    TickWays w;
    const std::string log = logSinceLoad(true);
    int n = 0;
    for (size_t at = from; at < log.size() && (at = log.find("script ticks: ", at)) != std::string::npos; at++) {
        const std::string line = log.substr(at, log.find_first_of("\r\n", at) - at);
        const size_t in = line.find("; in ");
        long long v[5];
        if (in == std::string::npos || sscanf(line.c_str() + in, "; in %lld frames %lld from the lock call, %lld from the first bytes, %lld from GET_GAME_TIMER; PLAYER_PED_ID came by in %lld",
                                              &v[0], &v[1], &v[2], &v[3], &v[4]) != 5 || !n++) continue;
        w.windows++, w.frames += v[0], w.lock += v[1], w.bytes += v[2], w.timer += v[3], w.seen += v[4];
    }
    return w;
}
std::string waysText(const TickWays& w) {
    char d[260];
    snprintf(d, sizeof(d), "ViceHook counted %lld frames: %lld ticks from the lock call, %lld from the first bytes, %lld from GET_GAME_TIMER (%.3f a frame); PLAYER_PED_ID came by in %lld (%.3f)",
             w.frames, w.lock, w.bytes, w.timer, w.perFrame(), w.seen, w.seenPerFrame());
    return d;
}
// The lock call does its work: it came by in 9 frames of 10, the plugins got a tick in as many, none came from the
// first bytes. GET_GAME_TIMER may have got to a frame first (after a slow start ViceHook lets both), so the ticks from
// the lock call may be few, but the call itself has to come by.
bool lockWorks(const TickWays& w) { return w.seenPerFrame() >= 0.9 && w.perFrame() >= 0.9 && w.bytes == 0; }
// FN's first N bytes in the game's own file (mapped for the read only). False: the file couldn't be read.
bool gameFileBytes(const uint8_t* fn, uint8_t* out, size_t n) {
    size_t size = 0;
    const auto* base = static_cast<const uint8_t*>(getGameImage(&size));
    wchar_t path[MAX_PATH];
    if (!base || fn < base || fn + n > base + size || !GetModuleFileNameW(reinterpret_cast<HMODULE>(const_cast<uint8_t*>(base)), path, MAX_PATH))
        return false;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    HANDLE m = CreateFileMappingW(f, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    CloseHandle(f);
    const void* v = m ? MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : nullptr;
    if (m) CloseHandle(m);
    if (!v) return false;
    MEMORY_BASIC_INFORMATION mb{};
    const uint8_t* at = static_cast<const uint8_t*>(v) + (fn - base);
    const bool ok = VirtualQuery(at, &mb, sizeof(mb)) && mb.AllocationBase == v && mb.State == MEM_COMMIT;
    if (ok) memcpy(out, at, n);
    UnmapViewOfFile(v);
    return ok;
}
void selftestTickCall() {
    char d[800];
    struct Perf {
        Perf() { setPerfLog(TRUE); }
        ~Perf() { setPerfLog(FALSE); }
    } perf;  // ViceHook writes its "script ticks" line every 10 s
    size_t mark = 0;
    auto step = [&](int seconds, volatile int64_t* counter) { return mark = logSinceLoad(true).size(), tickRate(seconds, counter); };
    auto noWays = [] { logLine("selftest SETUP: B82: no whole \"script ticks\" line came into ViceHook.log during the step"); };
    const std::wstring ini = besideMe(L"ViceHook.ini");
    const bool entry = GetPrivateProfileIntW(L"debug", L"tick_entry", 0, ini.c_str()) != 0;
    const bool before = GetPrivateProfileIntW(L"debug", L"tick_call_drill", 0, ini.c_str()) != 0;
    const std::string log = logSinceLoad(true);
    const size_t at = log.find("tick on PLAYER_PED_ID at game+0x");
    unsigned long long off = 0;
    if (at == std::string::npos || sscanf(log.c_str() + at, "tick on PLAYER_PED_ID at game+0x%llx", &off) != 1)
        return logLine("selftest SETUP: B82: ViceHook.log has no \"tick on PLAYER_PED_ID\" line, so the function's place isn't known");
    const std::string line = log.substr(at, log.find_first_of("\r\n", at) - at);
    const bool call = line.find("the lock call inside it") != std::string::npos;
    if (entry && before) return logLine("selftest SETUP: B82: tick_entry=1 and tick_call_drill=1 are both in ViceHook.ini: one at a time");
    if (before && log.find("a counting jump is on PLAYER_PED_ID's first bytes") == std::string::npos)
        return logLine("selftest SETUP: B82: ViceHook could not put the drill's jump in before its own start");
    auto* fn = reinterpret_cast<uint8_t*>(getGameBase()) + off;
    check(entry ? "B82: [debug] tick_entry=1 puts the tick on the function's first bytes" : "B82: the tick comes from the lock call inside PLAYER_PED_ID",
          entry ? !call && line.find("tick_entry=1") != std::string::npos : call, line.c_str());
    const char* mode = entry ? "the hook on the first bytes" : before ? "the lock call, a jump there before ViceHook" : "the lock call";
    if (!entry && call) {
        uint8_t file[26];
        if (!gameFileBytes(fn, file, sizeof(file)))
            return logLine("selftest SETUP: B82: the game's file couldn't be read, so the first bytes can't be compared");
        volatile int64_t* counter = countJumpOn(fn);
        if (before && !counter) return logLine("selftest SETUP: B82: the drill's jump isn't on the first bytes any more");
        if (!before && counter) setFirst8(fn, file), counter = nullptr;  // left by a run of this part that was cut off
        const size_t from = before ? 8 : 0;
        std::string live;
        for (size_t i = 0; i < sizeof(file); i++) snprintf(d, sizeof(d), "%02X ", fn[i]), live += d;
        check(before ? "B82: bytes 8 to 25 of the function are the file's" : "B82: bytes 0 to 25 of the function are the file's",
              memcmp(fn + from, file + from, sizeof(file) - from) == 0, live.c_str());
        if (!before) {
            logLine("selftest INFO: B82: now the counting jump goes on the first bytes, after ViceHook");
            counter = countJumpIn(fn, file);
            if (!counter) return logLine("selftest SETUP: B82: the test's own jump could not be put on the first bytes");
        } else {
            logLine("selftest INFO: B82: now 25 s with the counting jump that was there before ViceHook");
        }
        TickRate r = step(25, counter);
        TickWays w = tickWays(mark);
        if (!w.windows) return setFirst8(fn, file), noWays();
        snprintf(d, sizeof(d), "%s: %d ticks, %d frames, the jump counted %lld calls in %llu ms; longest time between ticks %llu ms; seconds with no frame %d, with no call through the jump %d. %s",
                 before ? "jump before ViceHook" : "jump after ViceHook", r.ticks, r.frames, static_cast<long long>(r.jump), r.ms, r.gap, r.quiet, r.quietJump, waysText(w).c_str());
        if (r.quiet) logLine("selftest SETUP: B82: the game itself stood still for a second or more with the jump on");
        else check("B82: with another hook on the first bytes, that hook and the tick both run for 25 s", lockWorks(w) && r.quietJump == 0, d);
        if (r.quiet) stInfo("B82: with the jump on", d);
        // A plugin's own call runs a copy of the function: it goes through no hook on the first bytes and starts no tick.
        const int64_t j0 = *counter;
        int good = 0;
        for (int i = 0; i < 5000; i++) good += PLAYER::PLAYER_PED_ID().valid();
        const int64_t own = *counter - j0;
        snprintf(d, sizeof(d), "%d of 5000 gave a ped, the jump counted %lld meanwhile (the game's own)", good, static_cast<long long>(own));
        check("B82: a plugin's own PLAYER_PED_ID calls answer and don't go through that hook", good == 5000 && own < 2500, d);
        logLine("selftest INFO: B82: now the jump comes off again (the 8 bytes written back)");
        const bool off8 = setFirst8(fn, file);
        const int64_t j1 = (WAIT(0), WAIT(0), *counter);
        r = step(25, nullptr);
        const int64_t late = *counter - j1;
        w = tickWays(mark);
        if (!w.windows) return noWays();
        snprintf(d, sizeof(d), "written %d, bytes the file's %d; %d ticks, %d frames in %llu ms, longest time between ticks %llu ms; the jump counted %lld more. %s",
                 off8, memcmp(fn, file, sizeof(file)) == 0, r.ticks, r.frames, r.ms, r.gap, static_cast<long long>(late), waysText(w).c_str());
        check("B82: with that hook taken off again the tick runs on for 25 s", off8 && !memcmp(fn, file, sizeof(file)) && lockWorks(w) && late == 0, d);
    }
    logLine("selftest INFO: B82: now 45 s for the rates");
    const TickRate r = step(45, nullptr);
    const TickWays w = tickWays(mark);
    const double s = r.ms / 1000.0;
    snprintf(d, sizeof(d), "tick from %s: %.2f ticks a second, %.2f frames a second, %.3f ticks a frame, longest time between ticks %llu ms, over %.1f s",
             mode, r.ticks / s, r.frames / s, r.frames ? static_cast<double>(r.ticks) / r.frames : 0.0, r.gap, s);
    stInfo("B82 rates", d);
    if (!w.windows) return noWays();
    const std::string ways = waysText(w);
    if (!entry && w.lock == 0) stInfo("B82: GET_GAME_TIMER got to every frame first, so the lock call shows only in how often it came by", ways.c_str());
    // Under 0.9 with the old hook the save or the scene is at fault, not the new place.
    if (entry && w.perFrame() < 0.9) return stInfo("B82: the old hook's rate", ways.c_str()), logLine("selftest SETUP: B82: the old hook itself gives under 0.9 ticks a frame here");
    check(entry ? "B82: the old hook gives 0.9 ticks a frame or more, none from the lock call" : "B82: the lock call comes by and the tick runs in 9 frames of 10 or more, none from the first bytes",
          entry ? w.lock == 0 : call && lockWorks(w), ways.c_str());
}

// ---- part "b48off": issue 90's two switches, on a boot with ViceHook.ini [textures] storage_hook=0 and [phone] read=0.
// The storage is left alone at startup and a texture swap is refused; reading the phone's home screen stays off; and
// ViceHook.log says each. Run it only with those lines: on a normal boot its checks fail.
void selftestB48Off() {
    char d[300];
    const std::string atStart = logSinceLoad(true);  // ViceHook's start is before the part's reload
    const bool startSaid = atStart.find("textures: the storage hooks are off ([textures] storage_hook=0)") != std::string::npos;
    const bool openHooked = atStart.find("textures: the storage factory's OpenFile") != std::string::npos;
    check("B48: [textures] storage_hook=0 leaves the storage alone at startup, and the log says so", startSaid && !openHooked, "");
    static const uint8_t bytes[16] = {};
    const int swap = textureSwapAdd(nullptr, 0x1000, 16, 16, bytes);
    if (swap > 0) textureSwapRemove(swap);
    const bool swapSaid = logSinceLoad().find("textures: no swap: off ([textures] storage_hook=0") != std::string::npos;
    snprintf(d, sizeof(d), "textureSwapAdd gave %d", swap);
    check("B48: a texture swap is refused with storage_hook=0, and the log says why", swap == 0 && swapSaid, d);
    const int apps = phoneHomeApps(nullptr, 0);
    const uint32_t focus = phoneFocusedApp();
    const bool phoneSaid = logSinceLoad().find("phone: a plugin asked to read the home screen; off ([phone] read=0") != std::string::npos;
    snprintf(d, sizeof(d), "phoneHomeApps %d, phoneFocusedApp %u", apps, focus);
    check("B48: [phone] read=0 keeps the home screen unread, and the log says so", apps == -1 && focus == 0 && phoneSaid, d);
}

// B41 slice 2b-2, the thread order: newest first, as the message script's order list has it. On this save the
// Messages app lists 12 threads (b41d's screen, b41y's picture); the other 4 are on the other lead's phone, and the
// list puts them among the 12 (b41z). Kept to the app's 12, phoneThreads' order must be the app's.
void phoneOrderChecks(const std::vector<VhPhoneThread>& t) {
    static const uint32_t kApp[] = {0x32420F57, 0x12125E23, 0xE0C06D9F, 0xFFC9F7A5, 0xC08BC4AA, 0xEC065CF0,
                                    0x020F180B, 0x64E404B5, 0xB5A11D21, 0x92498FCA, 0x6D69183A, 0x0DDCCD3D};
    static const uint32_t kAll[] = {0x32420F57, 0x12125E23, 0xE0C06D9F, 0xFFC9F7A5, 0xC08BC4AA, 0xEC065CF0, 0x020F180B, 0xBBD1E072,
                                    0x94FCE3A7, 0x1A8D14C3, 0xA4D5F6AB, 0x64E404B5, 0xB5A11D21, 0x92498FCA, 0x6D69183A, 0x0DDCCD3D};
    std::vector<uint32_t> app, all;
    std::string got;
    char b[16];
    for (const VhPhoneThread& th : t) {
        all.push_back(th.thread);
        if (std::find(std::begin(kApp), std::end(kApp), th.thread) != std::end(kApp)) app.push_back(th.thread);
        snprintf(b, sizeof(b), "%s%08X", got.empty() ? "" : " ", th.thread), got += b;
    }
    stInfo("B41 order", got.c_str());
    check("B41: phoneThreads gives the threads newest first: the Messages app's 12 in its order, the other 4 among them as the order list has them",
          app == std::vector<uint32_t>(std::begin(kApp), std::end(kApp)) && all == std::vector<uint32_t>(std::begin(kAll), std::end(kAll)), got.c_str());
}

// B41 slice 3, contacts and SIMs. On the test save (b41c1, b41c2): Jason's SIM 87435872 holds the Messages app's 12
// threads in its order, Lucia's 1786051B holds 7 (3 of them on both), and the two lists hold every thread. 18 contacts:
// joey only on Jason's SIM, brian on both. The leads are joaat("player_jason") and joaat("player_lucia"); a third SIM
// (26A2B782, lead 0C5B75FB) has no threads (b41k1).
static double msSince(LARGE_INTEGER a);
static std::string simDigest();
void phoneSimChecks(const std::vector<VhPhoneThread>& t) {
    char d[600];
    if (lacks("phoneSims")) return check("B41: phoneSims", false, "this ViceHook.dll has no phoneSims");
    constexpr uint32_t kJason = 0x87435872, kLucia = 0x1786051B;
    static const uint32_t kJasonThreads[] = {0x32420F57, 0x12125E23, 0xE0C06D9F, 0xFFC9F7A5, 0xC08BC4AA, 0xEC065CF0,
                                             0x020F180B, 0x64E404B5, 0xB5A11D21, 0x92498FCA, 0x6D69183A, 0x0DDCCD3D};
    static const uint32_t kLuciaThreads[] = {0x32420F57, 0x12125E23, 0xE0C06D9F, 0xBBD1E072, 0x94FCE3A7, 0x1A8D14C3, 0xA4D5F6AB};
    LARGE_INTEGER t0;
    QueryPerformanceCounter(&t0);
    VhPhoneSim s[8] = {};
    const int ns = phoneSims(s, 8);
    uint32_t jt[64] = {}, lt[64] = {};
    const int nj = phoneSimThreads(kJason, jt, 64), nl = phoneSimThreads(kLucia, lt, 64);
    std::vector<VhPhoneContact> c(256);
    const int nc = phoneContacts(c.data(), 256);
    const double ms = msSince(t0);
    uint32_t jasonLead = 0, luciaLead = 0, jasonNewest = 0;
    for (int i = 0; i < ns && i < 8; i++) {
        if (s[i].sim == kJason) jasonLead = s[i].lead, jasonNewest = s[i].newest;
        if (s[i].sim == kLucia) luciaLead = s[i].lead;
    }
    snprintf(d, sizeof(d), "%d SIMs; Jason's lead %08X newest %08X, Lucia's lead %08X; %.1f ms for all the calls", ns, jasonLead, jasonNewest, luciaLead, ms);
    check("B41: phoneSims gives the leads' SIMs: 87435872 is player_jason's, 1786051B player_lucia's (and the third, 3 in all)",
          ns == 3 && jasonLead == joaat("player_jason") && luciaLead == joaat("player_lucia") && jasonNewest == t[0].thread, d);
    std::set<uint32_t> both(jt, jt + (nj > 0 ? std::min(nj, 64) : 0)), all;
    both.insert(lt, lt + (nl > 0 ? std::min(nl, 64) : 0));
    for (const VhPhoneThread& th : t) all.insert(th.thread);
    snprintf(d, sizeof(d), "Jason %d threads, Lucia %d, %zu different, phoneThreads %zu; a SIM that isn't there %d", nj, nl, both.size(), all.size(),
             phoneSimThreads(0x12345678u, nullptr, 0));
    check("B41: phoneSimThreads gives Jason's phone the Messages app's 12 in order and Lucia's the other list; together every thread",
          nj == 12 && std::equal(jt, jt + 12, kJasonThreads) && nl == 7 && std::equal(lt, lt + 7, kLuciaThreads) && both == all &&
              phoneSimThreads(0x12345678u, nullptr, 0) == -1, d);
    int joey = -1, brian = -1, onKnown = 0;
    for (int i = 0; i < nc && i < 256; i++) {
        const VhPhoneContact& x = c[i];
        bool known = x.simCount > 0;
        for (int k = 0; k < x.simCount && k < 4; k++) known &= x.sims[k] == kJason || x.sims[k] == kLucia;
        onKnown += known;
        if (x.contact == joaat("joey")) joey = x.simCount == 1 && x.sims[0] == kJason;
        if (x.contact == joaat("brian")) brian = x.simCount == 2;
    }
    snprintf(d, sizeof(d), "%d contacts, %d on the two SIMs only; joey %d, brian %d", nc, onKnown, joey, brian);
    check("B41: phoneContacts gives the 18 contacts, each on one or both SIMs; joey only on Jason's, brian on both", nc == 18 && onKnown == nc && joey == 1 && brian == 1, d);
    check("B41: the SIM and contact calls take under 1 s together, even the first (it finds the tables)", ms < 1000, d);
    stInfo("B41 sims", simDigest().substr(0, 500).c_str());
}
// The SIMs with their threads, then the contacts, as the vh-fields mod writes them
static std::string simDigest() {
    std::string out;
    char b[64];
    VhPhoneSim s[8] = {};
    const int ns = phoneSims(s, 8);
    for (int i = 0; i < ns && i < 8; i++) {
        snprintf(b, sizeof(b), "%s%08X:%08X:%08X:", out.empty() ? "" : ",", s[i].sim, s[i].lead, s[i].newest), out += b;
        uint32_t th[64] = {};
        const int n = phoneSimThreads(s[i].sim, th, 64);
        for (int k = 0; k < n && k < 64; k++) snprintf(b, sizeof(b), "%s%08X", k ? "+" : "", th[k]), out += b;
    }
    std::vector<VhPhoneContact> c(256);
    const int nc = phoneContacts(c.data(), 256);
    for (int i = 0; i < nc && i < 256; i++) {
        snprintf(b, sizeof(b), "%s%08X:%d:", out.empty() ? "" : ",", c[i].contact, c[i].simCount), out += b;
        for (int k = 0; k < c[i].simCount && k < 4; k++) snprintf(b, sizeof(b), "%s%08X", k ? "+" : "", c[i].sims[k]), out += b;
    }
    return out;
}

// B41 slice 2b, the read state: every message has a flags word, each thread's unread count is its messages whose
// word says unread, and Joey's text (the newest on this save, with the badge on the Messages tile) is unread. The
// words on the test save, from b41v: 218 read, 9 unread, 2 replied.
static double msSince(LARGE_INTEGER a);
void phoneStateChecks(const std::vector<VhPhoneThread>& t) {
    char d[400];
    if (lacks("phoneMessageState")) return check("B41: phoneMessageState", false, "this ViceHook.dll has no phoneMessageState");
    int states = 0, keys = 0, unread = 0, replied = 0, threadsAgree = 0, joey = -1;
    double stateMs = 0;
    for (const VhPhoneThread& th : t) {
        std::vector<uint32_t> m(th.messages > 0 ? th.messages : 0);
        const int k = phoneMessages(th.thread, m.data(), th.messages);
        int mine = 0;
        for (int i = 0; i < k && i < th.messages; i++) {
            LARGE_INTEGER c;
            QueryPerformanceCounter(&c);
            const int f = phoneMessageState(m[i]);
            stateMs += msSince(c);
            keys++;
            if (f < 0) continue;
            states++;
            mine += (f & 0xFF000) == 0x1000;
            replied += (f & 0xFF0) == 0x40;
            if (m[i] == 0xE4D917AFu) joey = f;
        }
        unread += mine;
        threadsAgree += th.unread == mine;
    }
    snprintf(d, sizeof(d), "%d of %d messages have a state (%.1f ms for all); %d unread, %d replied; %d of %zu threads' unread counts agree; Joey's text %X; a key that isn't a message: %d",
             states, keys, stateMs, unread, replied, threadsAgree, t.size(), static_cast<unsigned>(joey), phoneMessageState(0x12345678u));
    stInfo("B41 read state", d);
    check("B41: every message has a read state (all asked in under 1 s), and each thread's unread count is its unread messages",
          keys > 0 && states == keys && stateMs < 1000 && threadsAgree == static_cast<int>(t.size()), d);
    check("B41: Joey's text is unread (the Messages tile's badge), and a key that isn't a message is -1", joey >= 0 && (joey & 0xFF000) == 0x1000 && phoneMessageState(0x12345678u) == -1, d);
}

// B41 slice 2a, the store's cache: every thread read in one frame with no scan (time per call logged), then the
// cache spoiled with "flow phonecache spoil": the next call scans again and reads the same threads.
static int phoneScans() {
    const std::string s = flowText("phonecache");
    const size_t k = s.find("scans ");
    return k == std::string::npos ? -1 : atoi(s.c_str() + k + 6);
}
static std::string phoneDigest(const std::vector<VhPhoneThread>& t) {
    std::string s;
    char b[40];
    for (const VhPhoneThread& th : t) snprintf(b, sizeof(b), "%s%08X:%d:%08X", s.empty() ? "" : ",", th.thread, th.messages, th.newest), s += b;
    return s;
}
static double msSince(LARGE_INTEGER a) {
    LARGE_INTEGER b, f;
    QueryPerformanceCounter(&b), QueryPerformanceFrequency(&f);
    return (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart;
}
void phoneCacheChecks(const std::vector<VhPhoneThread>& before) {
    char d[400];
    const std::string want = phoneDigest(before);
    const int s0 = phoneScans();
    LARGE_INTEGER a;
    QueryPerformanceCounter(&a);
    std::vector<VhPhoneThread> t(before.size() + 8);
    const int n = phoneThreads(t.data(), static_cast<int>(t.size()));
    t.resize(n > 0 ? n : 0);
    const double threadsMs = msSince(a);
    double worst = 0;
    int agree = 0;
    std::vector<uint32_t> m(4096);
    for (const VhPhoneThread& th : t) {  // all in this frame: no WAIT between
        LARGE_INTEGER c;
        QueryPerformanceCounter(&c);
        const int k = phoneMessages(th.thread, m.data(), static_cast<int>(m.size()));
        worst = (std::max)(worst, msSince(c));
        agree += k == th.messages && (k == 0 ? th.newest == 0 : m[k - 1] == th.newest);
    }
    const double all = msSince(a);
    const int s1 = phoneScans();
    snprintf(d, sizeof(d), "%d threads, %d agree; phoneThreads %.2f ms, slowest phoneMessages %.2f ms, %.1f ms in all, one frame; scans %d before, %d after",
             n, agree, threadsMs, worst, all, s0, s1);
    stInfo("B41 cache", d);
    check("B41: every thread read in one frame from the cache: no scan, each call under 20 ms", n > 0 && agree == n && s1 == s0 && s0 > 0 && threadsMs < 20 && worst < 20, d);
    const std::string spoiled = flowText("phonecache spoil");
    QueryPerformanceCounter(&a);
    std::vector<VhPhoneThread> again(before.size() + 8);
    const int n2 = phoneThreads(again.data(), static_cast<int>(again.size()));
    const double rescanMs = msSince(a);
    again.resize(n2 > 0 ? n2 : 0);
    const int s2 = phoneScans();
    QueryPerformanceCounter(&a);
    phoneThreads(nullptr, 0);
    const double warmMs = msSince(a);
    snprintf(d, sizeof(d), "%s; then %d threads in %.1f ms, scans %d -> %d, the next call %.2f ms with scans %d; the same threads as before: %s",
             spoiled.c_str(), n2, rescanMs, s1, s2, warmMs, phoneScans(), phoneDigest(again) == want ? "yes" : "no");
    check("B41: a spoiled cache is found wrong: the next call scans again (under 1 s) and reads the same threads, the one after is cached", s2 == s1 + 1 && rescanMs < 1000 && phoneScans() == s2 && phoneDigest(again) == want, d);
}

// ---- part "phonereload": B41 slice 2a, the store's cache after a save loads. The threads are read (the cache filled),
// then the pause menu loads another save of the test home: the next read must find the cache wrong by itself (one
// scan more) and give that save's threads (not the same as before), and a spoiled cache then reads the same again.
// The pause menu holds the scripts, so a thread of this plugin drives it through the run script (pipeask pad lines,
// window pictures), with a picture before every A. Its steps are kLoadDrive, or vh-loaddrive.txt beside the plugin
// when there is one: CONNECT START DOWN UP A B pad presses, pic:NAME a window picture, wait:MS. kLoadDrive is the path
// of homePC b41l2-5d25410: Game, Load Game, the 4th save (the autosave is the 1st), YES. Boot with live.ps1 start
// -NoPresses -HookIni '[ui]|skip_intro=1': the run scripts' input file presses A every 300 frames otherwise, which
// pressed rows in the pause menu the drive didn't choose (b41o2, b41l1).
constexpr const char* kLoadDrive = "CONNECT wait:2500 START wait:3000 pic:L-00 DOWN pic:L-01 A wait:1500 pic:L-02 DOWN pic:L-03 A wait:2000 "
                                   "pic:L-04 DOWN DOWN DOWN pic:L-05 A wait:3000 pic:L-06 A wait:5000 pic:L-07";
static bool askOffThread(const std::string& name, const std::string& line, const char* what) {
    logLine(("selftest: " + std::string(what) + " " + name + " " + line).c_str());
    const std::wstring dir = besideMe(L"shots\\"), base(name.begin(), name.end());
    for (ULONGLONG end = GetTickCount64() + 20000; GetTickCount64() < end; Sleep(100))
        if (DeleteFileW((dir + base + L".done").c_str())) return true;
    return false;
}
static std::string phoneStoreAt() {  // the cached entries array's address, as "flow phonecache" says it
    const std::string s = flowText("phonecache");
    const size_t k = s.find("entries ");
    return k == std::string::npos ? "" : s.substr(k + 8, s.find(' ', k + 8) - k - 8);
}
static std::vector<VhPhoneThread> phoneRead() {
    std::vector<VhPhoneThread> t(256);
    const int n = phoneThreads(t.data(), 256);
    t.resize(n > 0 ? (std::min)(n, 256) : 0);
    return t;
}
void selftestPhoneReload() {
    char d[600];
    if (lacks("phoneThreads")) return check("B41: phoneThreads", false, "this ViceHook.dll has no phoneThreads");
    pump(5000);
    const std::vector<VhPhoneThread> before = phoneRead();
    const std::string d0 = phoneDigest(before);
    const int s0 = phoneScans();
    const std::string e0 = phoneStoreAt();
    snprintf(d, sizeof(d), "%zu threads before, scans %d, the store at %s", before.size(), s0, e0.c_str());
    stInfo("B41 reload", d);
    bool ok = false;
    std::string steps = readFileText(besideMe(L"vh-loaddrive.txt"), &ok);
    if (!ok) steps = kLoadDrive;
    std::atomic<bool> driven{false};
    std::thread drive([&] {
        int n = 0;
        std::istringstream in(steps);
        for (std::string w; in >> w;) {
            if (w.rfind("pic:", 0) == 0) askOffThread(w.substr(4), "window", "picture");
            else if (w.rfind("wait:", 0) == 0) Sleep(static_cast<DWORD>(atoi(w.c_str() + 5)));
            else askOffThread("reload-pad-" + std::to_string(++n), "pad " + w, "pipeask"), Sleep(700);
        }
        driven = true;
    });
    for (ULONGLONG end = GetTickCount64() + 300000; !driven && GetTickCount64() < end;) WAIT(200);
    drive.join();
    // after a load: the loading screen gone, the player there and the store readable again
    std::vector<VhPhoneThread> after;
    for (ULONGLONG end = GetTickCount64() + 180000; GetTickCount64() < end; WAIT(1000))
        if (!CAM::IS_SCREEN_FADED_OUT() && !DLC::GET_IS_LOADING_SCREEN_ACTIVE() && me().valid() && !(after = phoneRead()).empty()) break;
    const int s1 = phoneScans();
    const std::string d1 = phoneDigest(after), e1 = phoneStoreAt();
    // the saves of the test home share their messages (b41l2: the same 16 threads in another order), so the proof is
    // the place: the loaded save's store is a new one, and the cache found the old one wrong with one scan more
    snprintf(d, sizeof(d), "%zu threads before, %zu after; scans %d before, %d after; the store at %s before, %s after; the list %s", before.size(),
             after.size(), s0, s1, e0.c_str(), e1.c_str(), d1 == d0 ? "the same" : "different");
    stInfo("B41 reload", d);
    if (d1 != d0) stInfo("B41 reload, the list after", d1.substr(0, 500).c_str());
    check("B41: after another save loads, the cache finds the old store wrong by itself (one scan more) and reads the new one", !after.empty() && s1 == s0 + 1 && !e0.empty() && e1 != e0, d);
    const std::string spoiled = flowText("phonecache spoil");
    const std::string d2 = phoneDigest(phoneRead());
    snprintf(d, sizeof(d), "%s; then scans %d, the list %s", spoiled.c_str(), phoneScans(), d2 == d1 ? "the same as after the load" : "different");
    check("B41: after the load, a spoiled cache scans again and reads the same threads", phoneScans() == s1 + 1 && d2 == d1, d);
}

// ---- parts "pausesave" and "pausesave2": B92, the pause menu's Save held while the player is another model (holdPauseSave).
// Only on a copied save in a test home, through tests/pausesave.py, which writes vh-pausesave.txt beside the plugin. Both
// stop with a SETUP line, before a key is pressed, when the saves the game uses are not inside that home.
// "pausesave" makes no save: Save is picked twice as a model and must be refused, Load must still open, no story save changes.
// "pausesave2" makes three real saves: as the own character, as a model with no hold (the control), and as the own
// character again. One more with the hold on must be refused. Each written save is copied to vh-pausesave\ beside the
// plugin, because the game keeps only the newest version of a slot.
// The pause menu holds the scripts, so a thread of the part presses the pad through the run script. It finds the Game row
// from our own row, which is always the one under Settings: 5 up from there. A picture comes before every A.
namespace pausesave {
constexpr const char* kWhy = "Not saved: the test holds saves now";
constexpr int kJason = 0x072B3FF4, kLucia = static_cast<int>(0xD058819Fu);
// The fade of 1.0.2.1's save screen (docs/research/player-model.md), used only when the code there is that build's.
constexpr uintptr_t kFlowCode = 0x28BBCF0, kFade = 0x7458418, kFadePtr = 0x78AEF20, kFadeClock = 0xAB73138;
constexpr uintptr_t kFadeIn = 0x22FD790, kFadeInCall = 0x27E81F3;  // the game's fade in, and one place that calls it
struct Fade {
    uint32_t start, ms, color;  // start: on the game's clock, 0 when no fade runs
    float alpha;                // 1 is black
    uint8_t target, above;      // target 1: to black
};
Fade fadeNow() {
    const volatile Fade* f = reinterpret_cast<const volatile Fade*>(static_cast<const char*>(getGameBase()) + kFade);
    return {f->start, f->ms, f->color, f->alpha, f->target, f->above};
}
uint32_t fadeClock() { return *reinterpret_cast<const volatile uint32_t*>(static_cast<const char*>(getGameBase()) + kFadeClock); }

struct FileRec {
    unsigned long long size, time;
    uint64_t hash;
    bool operator==(const FileRec& o) const { return size == o.size && time == o.time && hash == o.hash; }
};
using Files = std::map<std::wstring, FileRec>;  // the path below the save folder

bool hashFile(const std::wstring& path, uint64_t* out) {
    HANDLE f = CreateFileW((L"\\\\?\\" + path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    uint64_t h = 1469598103934665603ull;  // FNV-1a
    std::vector<unsigned char> b(1 << 16);
    DWORD n = 0;
    BOOL ok = TRUE;
    while ((ok = ReadFile(f, b.data(), static_cast<DWORD>(b.size()), &n, nullptr)) && n)
        for (DWORD i = 0; i < n; i++) h = (h ^ b[i]) * 1099511628211ull;
    CloseHandle(f);
    *out = h;
    return ok != FALSE;
}
// Every file below DIR. False when one could not be read, as while the game writes there.
bool listFiles(const std::wstring& dir, const std::wstring& rel, Files& out) {
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((L"\\\\?\\" + dir + L"\\*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    do {
        const std::wstring name = f.cFileName;
        if (name == L"." || name == L"..") continue;
        const std::wstring r = rel.empty() ? name : rel + L"\\" + name;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            ok &= listFiles(dir + L"\\" + name, r, out);
            continue;
        }
        FileRec rec{(static_cast<unsigned long long>(f.nFileSizeHigh) << 32) | f.nFileSizeLow,
                    (static_cast<unsigned long long>(f.ftLastWriteTime.dwHighDateTime) << 32) | f.ftLastWriteTime.dwLowDateTime, 0};
        ok &= hashFile(dir + L"\\" + name, &rec.hash);
        out[r] = rec;
    } while (FindNextFileW(h, &f));
    ok &= GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(h);
    return ok;
}
// Where the story save's folder name (SARC0015~...) starts in REL; npos for the player's and the settings' folders.
size_t storyAt(const std::wstring& rel) {
    if (rel.rfind(L"SARC", 0) == 0) return 0;
    const size_t at = rel.find(L"\\SARC");
    return at == std::wstring::npos ? at : at + 1;
}
struct Diff {
    std::set<std::wstring> written;  // the version folders with a new or changed story file
    std::string story, other;        // what changed, for the log
};
Diff compare(const Files& a, const Files& b) {
    Diff d;
    auto note = [&](const std::wstring& rel, const char* what) {
        const size_t at = storyAt(rel);
        std::string& to = at == std::wstring::npos ? d.other : d.story;
        if (to.size() < 400) to += (to.empty() ? "" : ", ") + narrow(at == std::wstring::npos ? rel : rel.substr(at)) + " " + what;
        else if (to.back() != '.') to += " ...";
    };
    for (const auto& [rel, rec] : b) {
        const auto was = a.find(rel);
        if (was != a.end() && was->second == rec) continue;
        note(rel, was == a.end() ? "new" : "changed");
        if (storyAt(rel) != std::wstring::npos) d.written.insert(rel.substr(0, rel.find_last_of(L'\\')));
    }
    for (const auto& [rel, rec] : a)
        if (!b.count(rel)) note(rel, "gone");
    return d;
}
std::wstring wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}
std::wstring fullPath(const std::wstring& p) {
    wchar_t b[1024] = L"";
    const DWORD n = GetFullPathNameW(p.c_str(), 1024, b, nullptr);
    std::wstring s = n && n < 1024 ? b : L"";
    while (!s.empty() && s.back() == L'\\') s.pop_back();
    return s;
}
std::string lineValue(const std::string& text, const char* key) {
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (l.rfind(key, 0) == 0) return l.substr(strlen(key));
    }
    return "";
}
int countInLog(const char* what) {
    const std::string log = logSinceLoad();
    int n = 0;
    for (size_t at = log.find(what); at != std::string::npos; at = log.find(what, at + 1)) n++;
    return n;
}
int leadNow() { return vh::invoke<int>(0x6BB683FC651CCE47ull, PLAYER::GET_PLAYER_INDEX()); }  // 0 for a ped that is no lead
void park(Ped p, bool on) {  // hidden, not solid, held where it is, unhurt
    ENTITY::SET_ENTITY_VISIBLE(p, !on);
    ENTITY::SET_ENTITY_COLLISION(p, !on, !on, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(p, on);
    ENTITY::SET_ENTITY_INVINCIBLE(p, on);
}
void removePed(Ped p) {
    if (ENTITY::DOES_ENTITY_EXIST(p)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&p));
}
bool switchTo(Ped p) {
    _UNNAMED::_0x0AB768C90340657C(PLAYER::GET_PLAYER_INDEX(), p, FALSE, TRUE, FALSE);
    for (int i = 0; i < 10 && !(me() == p); i++) WAIT(0);
    return me() == p;
}

enum Pick { NOT_PICKED, REFUSED, PASSED_ON };

struct SaveRun {
    const char* part;
    std::wstring saves;
    Files atStart;
    int row = 0, lead = 0, pics = 0;
    Ped own{}, model{};
    bool connected = false;           // the drive's thread only
    std::string lost;                 // why the drive could not go on; its thread writes it, read after the join
    float lastAlpha = -1.f, maxAlpha = -1.f;  // the fade at the end of the watch, and its highest
    bool fadeSwitch = false;          // fadeBack may call the game's fade in: only after a whole watch that ended black
    std::atomic<ULONGLONG> beat{0};   // the last script frame: old while the pause menu holds the scripts
    std::atomic<bool> finished{false};
    explicit SaveRun(const char* p) : part(p) {}

    void info(const std::string& what) { stInfo(part, what.c_str()); }
    void setup(const std::string& why) { logLine((std::string("selftest SETUP: ") + part + ": " + why).c_str()); }
    bool no(const std::string& why) { return setup(why), false; }

    // ---- the script thread
    bool begin() {
        for (const char* f : {"holdPauseSave", "pauseSavesRefused", "holdGameSaves", "pauseRowAdd", "getGameBase"})
            if (lacks(f)) return no(std::string("this ViceHook.dll has no ") + f);
        if (GetFileAttributesW(besideMe(L"shots\\.on").c_str()) == INVALID_FILE_ATTRIBUTES) return no("the run script is not there to press the pad");
        bool ok = false;
        const std::string text = readFileText(besideMe(L"vh-pausesave.txt"), &ok);
        if (!ok) return no("no vh-pausesave.txt beside the plugin: tests/pausesave.py writes it");
        const std::string said = lineValue(text, "saves=");
        const std::wstring home = fullPath(wide(lineValue(text, "home=")));
        saves = fullPath(wide(said));
        if (home.size() < 4 || saves.size() <= home.size() + 1 || _wcsnicmp(saves.c_str(), (home + L"\\").c_str(), home.size() + 1))
            return no("the save folder " + said + " is not inside the test home " + narrow(home));
        std::istringstream log(logSinceLoad(true));
        bool named = false;
        for (std::string l; !named && std::getline(log, l);) named = l.find("save backup: ") != std::string::npos && l.find(said) != std::string::npos;
        if (!named) return no("ViceHook.log's save backup lines don't name " + said);

        if (!waitUntil([] { return CAM::IS_GAMEPLAY_CAM_RENDERING() && CAM::IS_SCREEN_FADED_IN(); }, 60000)) return no("the world did not show within 60 s");
        WAIT(2000);
        lead = leadNow();
        if (lead != kJason && lead != kLucia) return no("the player is no lead character at the start");
        if (PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE)) return no("the player sits in a vehicle");
        if (holdGameSaves(600000) == 0xFFFFFFFF) return no("the game's own saves can't be held");
        if (!holdPauseSave(60000, kWhy)) return no("the pause menu's Save can't be held (ViceHook.log says why)");
        if (!waitUntil([] { return autosaveRunning() != 1; }, 30000)) return no("the game was still saving after 30 s");
        WAIT(2000);  // from here on only the pause menu's Save can write a story save
        if (!listFiles(saves, L"", atStart)) return no("a file in the save folder could not be read");
        int stories = 0;
        for (const auto& [rel, rec] : atStart) stories += storyAt(rel) != std::wstring::npos;
        if (!stories) return no("there is no story save in the save folder");
        row = pauseRowAdd("ViceHook pass row", "The test finds its way from this row.", pausePassCb, nullptr);
        VhPauseRowInfo in{};
        if (row) pauseRowInfo(row, &in);
        if (!row || !in.ready) return no("the pause menu takes no row of ours, so the way to Game is not known");
        char d[200];
        snprintf(d, sizeof(d), "%zu files in the save folder, %d of them story saves; the lead is %s", atStart.size(), stories, lead == kJason ? "Jason" : "Lucia");
        info(d);
        return true;
    }
    bool beModel() {
        const Ped cur = me();
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(cur, FALSE);
        const float h = ENTITY::GET_ENTITY_HEADING(cur);
        const SpawnModel* m = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
        Entity e{};
        park(cur, true);
        if (!m || !spawnPed(m->key, at, h, &e)) return park(cur, false), false;
        if (!switchTo(e)) return removePed(e), park(cur, false), false;
        own = cur, model = e;
        pump(1000);
        return me() == model && leadNow() == 0;
    }
    bool beOwn() {
        if (!own.valid()) return true;
        const Ped cur = me();
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(own, ENTITY::GET_ENTITY_COORDS(cur, FALSE), FALSE, FALSE, FALSE, 0.f);
        ENTITY::SET_ENTITY_HEADING(own, ENTITY::GET_ENTITY_HEADING(cur));
        park(model, true);
        park(own, false);
        if (!switchTo(own)) return park(own, true), park(model, false), false;
        removePed(model);
        own = model = Ped{};
        pump(1000);
        return leadNow() == lead;
    }
    // The drive on its own thread, while this one keeps the holds up. Every wait of the thread has an end, so the join comes.
    template <class F>
    void drive(bool hold, F steps) {
        lost.clear();
        finished = false;
        for (int i = 0; i < 5; i++) renew(hold), WAIT(0);
        beat = GetTickCount64();
        std::thread t([&] {
            steps();
            finished = true;
        });
        while (!finished) {
            renew(hold);
            beat = GetTickCount64();
            WAIT(0);
        }
        t.join();
    }
    void renew(bool hold) {
        holdPauseSave(hold ? 60000 : 0, hold ? kWhy : nullptr);
        holdGameSaves(600000);
    }
    // The own character first, then the autosaves that waited are forgotten, and only then the holds end. Still a model: the
    // holds stay, or the next autosave would store it.
    bool end() {
        const bool back = beOwn() && (!lead || leadNow() == lead);
        if (!back) {
            holdPauseSave(600000, kWhy);
            holdGameSaves(600000);
            info("the player is not their own character again: both holds stay on for 10 minutes");
        } else if (!lacks("holdPauseSave")) {
            const uint32_t waiting = holdGameSaves(600000);
            if (waiting && waiting != 0xFFFFFFFF) dropHeldSaves(waiting);
            holdGameSaves(0);
            holdPauseSave(0, nullptr);
        }
        if (row) pauseRowRemove(row), row = 0;
        return back;
    }

    // ---- the drive's thread: Sleep, never WAIT, and no natives
    bool stop(const std::string& why) {
        if (lost.empty()) lost = why;
        info("the drive stops: " + why);
        return false;
    }
    bool held() const { return static_cast<long long>(GetTickCount64() - beat.load()) > 1500; }  // the pause menu is open
    void press(const char* button, DWORD after) {
        askFrom(std::string("pad ") + button);
        Sleep(after);
    }
    std::string pictureName(const char* what) {
        char n[32];
        snprintf(n, sizeof(n), "pausesave-%02d", pics++);
        info(std::string(n) + ".png: " + what);
        return n;
    }
    void picture(const char* what) {
        const std::string n = pictureName(what);
        if (!askOffThread(n, "window", "picture")) info(n + ": no picture came within 20 s");
    }
    bool openMenu() {
        if (!connected) press("CONNECT", 2500), connected = true;
        for (int t = 0; t < 3 && !held(); t++) press("START", 3000);
        return held() || stop("the pause menu did not open: the scripts ran on after 3 presses of Start");
    }
    std::string rowLine() { return askFrom("pauserow " + std::to_string(row)); }
    // The focus on the pause list's Game row, from wherever the menu is.
    bool toGame() {
        if (!openMenu()) return false;
        std::string a = rowLine();
        if (a.find("list 1") == std::string::npos) return stop("our row is not in the pause list: " + a);
        int last = numAfter(a, "rowgains", -1), stuck = 0, backs = 0;
        for (int i = 0; i < 30 && !focusOnRow(a); i++) {  // Down moves no row on another page: B goes back to the list
            press("DOWN", 500);
            a = rowLine();
            const int now = numAfter(a, "rowgains", -1);
            stuck = now == last ? stuck + 1 : 0, last = now;
            if (stuck < 2 || backs == 3) continue;
            press("B", 2000);
            backs++, stuck = 0;
            if (!openMenu()) return false;
            last = numAfter(rowLine(), "rowgains", -1);
        }
        if (!focusOnRow(a)) return stop("Down never reached our row: " + a);
        for (int up = 0, missed = 0; up < 5;) {  // Settings, Photo Studio, Help, Store, Game
            press("UP", 600);
            a = rowLine();
            const int now = numAfter(a, "rowgains", -1);
            if (now == last + 1) up++, missed = 0;
            else if (now != last || ++missed == 3) return stop("Up did not go one row at a time: " + a);
            last = now;
        }
        return true;
    }
    Pick pickSave() {
        if (!toGame()) return NOT_PICKED;
        const int refused = pauseSavesRefused(), picked = countInLog("the pause menu's Save was picked");
        picture("before A on the Game row");
        press("A", 2000);
        picture("before A on Save Game");
        press("A", 0);
        for (ULONGLONG end = GetTickCount64() + 5000; GetTickCount64() < end; Sleep(200)) {
            if (pauseSavesRefused() > refused) return REFUSED;
            if (countInLog("the pause menu's Save was picked") == picked) continue;
            Sleep(500);
            return pauseSavesRefused() > refused ? REFUSED : PASSED_ON;
        }
        stop("no Save was picked within 5 s: the row is grey, or the way there is another one");
        return NOT_PICKED;
    }
    // What the game's fade does by itself for 10 s after a refusal. No picture here: the run script presses LB before each
    // one, and that alone could bring the screen back.
    void watchFade() {
        const ULONGLONG t0 = GetTickCount64();
        const uint32_t clock0 = fadeClock();
        std::string line;
        Fade last{0, 0, 0, -1.f, 0, 0};
        int changes = 0;
        for (ULONGLONG t = 0; t <= 10000; Sleep(100), t = GetTickCount64() - t0) {
            const Fade f = fadeNow();
            if ((f.alpha != last.alpha || f.start != last.start || f.target != last.target) && ++changes <= 40) {
                char c[80];
                snprintf(c, sizeof(c), "%s%llu ms %.2f (start %u, to %s)", line.empty() ? "" : ", ", t, f.alpha, f.start, f.target ? "black" : "clear");
                line += c;
            }
            last = f;
            if (f.alpha > maxAlpha) maxAlpha = f.alpha;
        }
        lastAlpha = last.alpha;
        info("the fade in the 10 s after the refusal, " + std::to_string(changes) + " changes: " + line + "; the game's fade clock went on by " +
             std::to_string(fadeClock() - clock0) + " ms");
        info(held() ? "10 s after the refusal the pause menu is still open" : "10 s after the refusal the scripts run: the pause menu has closed");
    }
    // The game's own fade in, to learn if it brings the picture back. This plugin alone can call it, and only with fadeSwitch on.
    // Not before the fade to black is done: the game does nothing then, and the black still comes.
    void fadeBack() {
        if (!fadeSwitch) return;
        const char* base = static_cast<const char*>(getGameBase());
        const char* call = base + kFadeInCall;
        void* fade = *reinterpret_cast<void* const*>(base + kFadePtr);
        int32_t rel = 0;
        if (!IsBadReadPtr(call, 5)) memcpy(&rel, call + 1, 4);
        if (!rel || static_cast<unsigned char>(*call) != 0xE8 || call + 5 + rel != base + kFadeIn || fade != base + kFade)
            return info("the switch is on, but the game's fade in is not where it should be: not called");
        Fade f = fadeNow();
        for (const ULONGLONG end = GetTickCount64() + 2000; !(f.target == 1 && f.start == 0) && GetTickCount64() < end; f = fadeNow()) Sleep(20);
        char c[200];
        if (f.target != 1 || f.start) {
            snprintf(c, sizeof(c), "the switch is on, but no finished fade to black came in 2 s: %.2f, start %u, to %s: not called", f.alpha, f.start, f.target ? "black" : "clear");
            return info(c);
        }
        reinterpret_cast<void (*)(void*, int, uint32_t, bool)>(const_cast<char*>(base) + kFadeIn)(fade, 300, f.color, f.above != 0);
        const Fade at = fadeNow();
        Sleep(2000);
        const Fade now = fadeNow();
        snprintf(c, sizeof(c), "the switch is on, the game's fade in was called: %.2f to %s at once, %.2f to %s with start %u after 2 s (color %08X, above %d)", at.alpha,
                 at.target ? "black" : "clear", now.alpha, now.target ? "black" : "clear", now.start, f.color, f.above);
        info(c);
        picture("2 s after the game's fade in was called");
    }
    bool close() {
        for (int i = 0; i < 10 && held(); i++) press("B", 3000);
        return !held() || stop("the pause menu did not close: the scripts are still held after 10 presses of B");
    }
    bool snap(Files& out) {
        for (int i = 0; i < 10; i++, Sleep(1000)) {
            out.clear();
            if (listFiles(saves, L"", out)) return true;
        }
        return stop("the save folder could not be read for 10 s");
    }
    // Waits up to MS for a story save to be written, then until the folder stands still.
    bool waitWritten(const Files& before, Files& after, DWORD ms) {
        for (const ULONGLONG end = GetTickCount64() + ms;; Sleep(500)) {
            if (!snap(after)) return false;
            if (!compare(before, after).written.empty()) break;
            if (GetTickCount64() >= end) return false;
        }
        for (int i = 0; i < 10; i++) {
            Files again;
            Sleep(2000);
            if (!snap(again)) return false;
            if (again == after) return true;
            after = again;
        }
        return stop("the save folder did not stand still for 20 s");
    }
    // The written versions, copied to vh-pausesave\NAME beside the plugin.
    bool keep(const Diff& d, const Files& files, const wchar_t* name) {
        int copied = 0, failed = 0;
        for (const auto& [rel, rec] : files) {
            if (!d.written.count(rel.substr(0, rel.find_last_of(L'\\')))) continue;
            const std::wstring to = besideMe(L"vh-pausesave\\") + name + L"\\" + rel.substr(storyAt(rel));
            for (size_t at = besideMe(L"").size(); (at = to.find(L'\\', at)) != std::wstring::npos; at++)
                CreateDirectoryW((L"\\\\?\\" + to.substr(0, at)).c_str(), nullptr);
            uint64_t h = 0;
            const bool ok = CopyFileW((L"\\\\?\\" + saves + L"\\" + rel).c_str(), (L"\\\\?\\" + to).c_str(), FALSE) && hashFile(to, &h) && h == rec.hash;
            (ok ? copied : failed)++;
        }
        info("copied to vh-pausesave\\" + narrow(name) + ": " + std::to_string(copied) + " files, " + std::to_string(failed) + " failed; " + d.story);
        return copied && !failed;
    }
};
bool fadeKnown() {
    const unsigned char* c = static_cast<const unsigned char*>(getGameBase()) + kFlowCode;
    if (IsBadReadPtr(c, 8)) return false;
    static const unsigned char kStock[] = {0x48, 0x83, 0xEC, 0x28, 0x85, 0xC9, 0x74, 0x29};
    return !memcmp(c + 5, kStock + 5, 3) && (!memcmp(c, kStock, 5) || c[0] == 0xE9);  // E9: holdPauseSave's own hook is on it
}
}  // namespace pausesave

void selftestPauseSave() {
    using namespace pausesave;
    SaveRun r("pausesave");
    if (!r.begin()) return (void)r.end();
    if (!fadeKnown()) return r.setup("this build's fade is at another place, so it can't be watched"), (void)r.end();
    if (!r.beModel()) return r.setup("the player could not become the model"), (void)r.end();
    const int answered = countInLog("the game answered");
    Pick first = NOT_PICKED, second = NOT_PICKED;
    int atLoad = -1, afterLoad = -2, loads = 0;
    bool closed = false;
    auto touched = [] { return pauseSavesRefused() + countInLog("the pause menu's Save was picked"); };
    r.drive(true, [&] {
        first = r.pickSave();
        if (first == REFUSED) {
            r.watchFade();
            r.fadeSwitch = r.lastAlpha != 0.f;
            r.info(r.fadeSwitch ? "the screen stayed black by itself: the fade switch goes on" : "the picture came back by itself: the fade switch stays off");
            r.fadeBack();
            second = r.pickSave();
            if (second == REFUSED) {
                r.picture("about 3 s after the second refusal (LB was pressed for it), ViceHook's line at the bottom left");
                r.picture("a few seconds later");
                r.fadeBack();
            }
            if (second == REFUSED && r.toGame()) {
                r.press("A", 2000);
                r.press("DOWN", 700);
                r.picture("before A on Load Game");
                atLoad = touched(), loads = countInLog("the pause menu's Load was picked");
                r.press("A", 3000);
                r.picture("Load Game's list");
                afterLoad = touched(), loads = countInLog("the pause menu's Load was picked") - loads;
                r.press("B", 1500);
            }
        }
        closed = r.close();
    });
    if (first == NOT_PICKED) return r.setup("Save was not picked: " + r.lost), (void)r.end();
    pump(5000);  // the autosaves are still held: only the pause menu's Save could write now
    Files now;
    const bool readable = waitUntil([&] { now.clear(); return listFiles(r.saves, L"", now); }, 10000);
    const Diff d = compare(r.atStart, now);
    if (!d.other.empty()) r.info("other save folders, not judged: " + d.other);
    const int answers = countInLog("the game answered") - answered;
    const bool line = logSinceLoad().find(std::string("so far): ") + kWhy) != std::string::npos;
    const bool back = r.end();
    const std::string lost = r.lost.empty() ? "the drive went to its end" : r.lost;
    char t[160];
    check("B92: as a model with the hold on, the pause menu's Save is refused", first == REFUSED, first == REFUSED ? "refused" : "the game got the pick");
    check("B92: the refusal is logged with the holder's reason", line, kWhy);
    snprintf(t, sizeof(t), "the fade reads %.2f after 10 s, 0 is a clear picture; its highest was %.2f", r.lastAlpha, r.maxAlpha);
    if (first == REFUSED && r.maxAlpha <= 0.f) r.setup("the fade never left 0, so the watch says nothing: look at the pictures after the second refusal");
    else check("B92: the picture comes back by itself within 10 s of a refusal", r.lastAlpha == 0.f, t);
    check("B92: Save picked a second time is refused too", second == REFUSED, lost.c_str());
    snprintf(t, sizeof(t), "picks and refusals of Save %d before, %d after; Load was picked %d times", atLoad, afterLoad, loads);
    if (atLoad >= 0 && afterLoad == atLoad && !loads) r.setup("ViceHook saw no pick of Load Game: the way there is another one, or Load takes another path");
    else check("B92: Load Game is not refused and counts as no save (a person looks at its picture)", atLoad >= 0 && afterLoad == atLoad, t);
    check("B92: the game never answered a pick itself", answers == 0, (std::to_string(answers) + " answers").c_str());
    check("B92: the pause menu closes and the scripts run again", closed, lost.c_str());
    check("B92: no story save changed", readable && d.story.empty(), !readable ? "the save folder could not be read" : d.story.empty() ? "all the same" : d.story.c_str());
    check("B92: the player is their own character again", back, back ? "yes" : "no");
}

void selftestPauseSave2() {
    using namespace pausesave;
    SaveRun r("pausesave2");
    if (!r.begin()) return (void)r.end();
    bool closedAll = true;
    Files before = r.atStart;
    // One Save from the pause menu. Its slot is the first one of the list the game shows.
    struct Saved { Pick pick; bool written, kept; Diff diff; };
    auto save = [&](bool hold, const wchar_t* name) {
        Saved s{NOT_PICKED, false, false, {}};
        Files after;
        char c[120];
        snprintf(c, sizeof(c), "%ls: hold %s, the player reads as lead 0x%08X", name, hold ? "on" : "off", static_cast<unsigned>(leadNow()));
        r.info(c);
        r.drive(hold, [&] {
            const int yes = countInLog("the game answered 1 to");
            s.pick = r.pickSave();
            if (s.pick == PASSED_ON) {
                Sleep(2000);
                if (countInLog("the game answered 1 to") == yes) r.stop("the game itself said no to this save");
                else {
                    r.picture("the save list, before A on its first slot");
                    r.press("A", 2500);
                    r.picture("after A on the slot");
                    s.written = r.waitWritten(before, after, 4000);
                    if (!s.written && r.lost.empty()) {  // it asks first
                        r.press("A", 1500);
                        r.picture("after a second A, for the question");
                        s.written = r.waitWritten(before, after, 20000);
                    }
                }
            } else if (s.pick == REFUSED) Sleep(5000);
            closedAll &= r.close();
            if (!r.snap(after)) return;
            s.diff = compare(before, after);
            s.written = !s.diff.written.empty();
            if (s.written) s.kept = r.keep(s.diff, after, name);
            before = after;
        });
        if (!s.diff.other.empty()) r.info("other save folders, not judged: " + s.diff.other);
        return s;
    };
    auto say = [&](const Saved& s) {
        return std::string(s.pick == REFUSED ? "refused" : s.pick == PASSED_ON ? "the game got the pick" : "not picked") + "; " +
               (s.diff.story.empty() ? "no story save changed" : std::to_string(s.diff.written.size()) + " written: " + s.diff.story) + (r.lost.empty() ? "" : "; " + r.lost);
    };
    const Saved own = save(false, L"own");
    if (own.pick == NOT_PICKED) return r.setup("Save was not picked: " + r.lost), (void)r.end();
    check("B92: with no hold a save from the pause menu is written", own.pick == PASSED_ON && own.written && own.kept, say(own).c_str());
    if (!own.written) return (void)r.end();  // the way through the list is wrong, or saving is broken: the rest would say nothing
    if (!r.beModel()) return r.setup("the player could not become the model"), (void)r.end();
    const Saved asModel = save(false, L"model");
    if (asModel.pick != PASSED_ON || !asModel.kept) return r.setup("the control, a save as the model with no hold, was not written: " + say(asModel)), (void)r.end();
    const Saved refused = save(true, L"refused");
    check("B92: as a model with the hold on, Save is refused and no story save changes", refused.pick == REFUSED && refused.diff.story.empty() && r.lost.empty(), say(refused).c_str());
    const bool backNow = r.beOwn();
    check("B92: the player is their own character again", backNow, backNow ? "yes" : "no");
    if (!backNow) return (void)r.end();
    const Saved again = save(false, L"back");
    check("B92: as the own character again, a save from the pause menu is written", again.pick == PASSED_ON && again.written && again.kept, say(again).c_str());
    check("B92: the pause menu closed each time and the scripts ran again", closedAll, closedAll ? "4 of 4" : "not each time");
    r.end();
}

// ---- part "phonetexts": B41 slice 1, the phone's text messages from the game's store. phoneThreads and phoneMessages on
// the test save: threads there, each thread's newest key the last of its messages, every key a text label with text,
// and Joey's text from Coastal Auto Care among the newest (the Messages app's rows on this save, test run b41d). With
// ViceLua.asi and scripts\vh-fields beside it, the same from Lua ("vhfields.phone"), compared with the exports.
void selftestPhoneTexts() {
    char d[600];
    if (lacks("phoneThreads")) return check("B41: phoneThreads", false, "this ViceHook.dll has no phoneThreads");
    const int n = phoneThreads(nullptr, 0);
    std::vector<VhPhoneThread> t(n > 0 ? n : 0);
    const int got = n > 0 ? phoneThreads(t.data(), n) : n;
    snprintf(d, sizeof(d), "%d threads (count %d)", got, n);
    check("B41: phoneThreads gives the save's message threads", got > 0 && got == n, d);
    if (got <= 0) return;
    int consistent = 0, texted = 0, keys = 0;
    bool joey = false;
    for (const VhPhoneThread& th : t) {
        std::vector<uint32_t> m(th.messages > 0 ? th.messages : 0);
        const int k = phoneMessages(th.thread, m.data(), th.messages);
        consistent += k == th.messages && (k == 0 ? th.newest == 0 : m.back() == th.newest);
        for (uint32_t key : m) {
            char text[256] = {};
            keys++;
            if (textLabelGet(key, text, sizeof(text)) > 0 && text[0]) texted++;
            else snprintf(d, sizeof(d), "thread %08X: message %08X has no text", th.thread, key), stInfo("B41 thread", d);
        }
        char newest[256] = {};
        textLabelGet(th.newest, newest, sizeof(newest));
        joey |= strncmp(newest, "Hey this is Joey", 16) == 0;
        snprintf(d, sizeof(d), "thread %08X: %d messages, newest %08X \"%.80s\"", th.thread, th.messages, th.newest, newest);
        stInfo("B41 thread", d);
    }
    snprintf(d, sizeof(d), "%d of %d threads agree; %d of %d message keys have text", consistent, got, texted, keys);
    // one key of 229 had no text on this save (test run b41o): a message that isn't text, it seems, so most, not all
    check("B41: each thread's newest is the last of phoneMessages, and the keys are text labels", consistent == got && keys > 0 && texted * 100 >= keys * 95, d);
    check("B41: Joey's text from Coastal Auto Care is a thread's newest (as the Messages app shows on this save)", joey, d);
    check("B41: phoneMessages says -1 for a thread that isn't there", phoneMessages(0x12345678u, nullptr, 0) == -1, "");
    phoneStateChecks(t);
    phoneOrderChecks(t);
    phoneSimChecks(t);
    phoneCacheChecks(t);
    // the same from Lua, with ViceLua.asi and scripts\vh-fields beside it: the mod's thread list must be the exports'
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B41 lua", "no ViceLua.asi: the Lua checks were not run");
    std::string want;
    for (const VhPhoneThread& th : t) {
        snprintf(d, sizeof(d), "%s%08X:%d:%08X:%d:%X", want.empty() ? "" : ",", th.thread, th.messages, th.newest, th.unread,
                 static_cast<unsigned>(phoneMessageState(th.newest)));  // the read state too (-1 for none prints FFFFFFFF on both sides)
        want += d;
    }
    for (const char* ev : {"vhfields.check", "vhfields.phready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.phone", "{}");
    std::string lua;
    const bool done = luaEvent("vhfields.phready", &cursor, 30000, &lua);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported; %zu threads from the exports, Lua's list %s", checks, t.size(),
             !done ? "never came" : lua == want ? "the same" : "different");
    check("B41: the Lua mod read the threads under ViceLua (scripts\\vh-fields), the same as phoneThreads", done && checks == 1 && lua == want, d);
    if (done && lua != want) stInfo("B41 lua list", lua.substr(0, 500).c_str());
    // the SIMs and contacts from Lua, the same digest
    eventSubscribe(g_module, "vhfields.simsready", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    from = cursor = g_luaEvents.size();
    eventEmit("vhfields.sims", "{}");
    std::string luaSims;
    const bool simsDone = luaEvent("vhfields.simsready", &cursor, 30000, &luaSims);
    checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (name != "vhfields.check" || x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    const std::string wantSims = simDigest();
    snprintf(d, sizeof(d), "%d checks reported; Lua's SIMs and contacts %s", checks, !simsDone ? "never came" : luaSims == wantSims ? "the same" : "different");
    check("B41: the Lua mod read the SIMs and contacts, the same as phoneSims, phoneSimThreads and phoneContacts", simsDone && checks == 1 && luaSims == wantSims, d);
    if (simsDone && luaSims != wantSims) stInfo("B41 lua sims", luaSims.substr(0, 500).c_str());
}

// ---- part "phoneread": B14, reading the phone's home screen. phoneHomeApps (called before the phone opens, which starts the
// looking) lists the game's tiles, phoneFocusedApp follows the focus as the controls move it, and the event phone_select says
// which tile had focus when one was chosen. The tile chosen is Settings, which only opens the phone's own settings app.
std::atomic<uint32_t> g_readSelFocused{0}, g_readSelItem{0};
std::atomic<int> g_readSelN{0};
void selftestPhoneRead() {
    char d[400];
    constexpr uint32_t kSettings = 0xA4FEB6F7;  // joaat("settings")
    const int first = phoneHomeApps(nullptr, 0);   // starts the looking
    const int gen0 = phoneHomeGeneration();
    snprintf(d, sizeof(d), "the first call said %d (0 = nothing seen yet, -1 = not known here)", first);
    check("B14: phoneHomeApps starts the looking and has nothing to say before the phone opens", first == 0, d);
    if (first < 0) return;
    eventSubscribe(g_module, "phone_select", [](const char*, const char* json, void*) {
        const std::string s = json ? json : "";
        auto num = [&](const char* key) { const size_t k = s.find(key); return k == std::string::npos ? 0u : static_cast<uint32_t>(strtoul(s.c_str() + k + strlen(key), nullptr, 10)); };
        g_readSelFocused = num("\"focused\":"), g_readSelItem = num("\"item\":"), g_readSelN++;
    }, nullptr);
    pipeAsk("phoneread-pad", "pad CONNECT");
    bool open = false;
    for (int tryN = 0; tryN < 6 && !open; tryN++) {
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(tryN % 3, joaat("INPUT_PHONE"), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 3500 && !(open = phoneScreenOpen() != FALSE);) WAIT(100);
    }
    WAIT(1500);  // the home list is built as the phone opens
    uint32_t ids[64] = {};
    const int n = phoneHomeApps(ids, 64);
    std::string list;
    bool hasSettings = false;
    for (int i = 0; i < n && i < 64; i++) {
        char b[16];
        snprintf(b, sizeof(b), "%s%08X", i ? "," : "", ids[i]);
        list += b;
        hasSettings |= ids[i] == kSettings;
    }
    snprintf(d, sizeof(d), "open %d, %d tiles: %s", open, n, list.c_str());
    check("B14: phoneHomeApps lists the game's tiles once the phone is open, Settings among them", open && n >= 5 && n <= 64 && hasSettings, d);
    uint32_t ids2[64] = {}, flags[64] = {};
    const int nf = phoneHomeStatus(ids2, flags, 64);
    std::string fl;
    int badges = 0;
    bool same = nf == n;
    for (int i = 0; i < nf && i < 64; i++) {
        char b[24];
        snprintf(b, sizeof(b), "%s%08X=%X", i ? "," : "", ids2[i], flags[i]);
        fl += b;
        badges += (flags[i] & VH_PHONE_TILE_BADGE) != 0;
        same = same && ids2[i] == ids[i];
    }
    snprintf(d, sizeof(d), "%d tiles (phoneHomeApps said %d), the same ids %d, %d with the badge: %s", nf, n, same, badges, fl.c_str());
    check("B14: phoneHomeStatus gives the same tiles as phoneHomeApps, each with its flags word", same && nf >= 5, d);
    const int gen1 = phoneHomeGeneration();
    snprintf(d, sizeof(d), "generation %d before the phone opened, %d with its grid built", gen0, gen1);
    check("B14: phoneHomeGeneration changes when the home grid is built", gen0 >= 0 && gen1 > gen0, d);
    // the focus follows the controls: move right until Settings has it
    auto press = [](const char* control) {
        for (int pad = 0; pad < 3; pad++)
            for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat(control), 1.0f);
        WAIT(400);
    };
    std::string path;
    // The phone opens in the screen it was left in (a message thread), so step back one screen at a time until a move gives a home tile focus.
    for (int step = 0; step < 6 && phoneFocusedApp() == 0; step++) {
        press("INPUT_GAME_MENU_LEFT");
        char b[40];
        snprintf(b, sizeof(b), " L>%08X", phoneFocusedApp());
        path += b;
        if (phoneFocusedApp() == 0) {
            press("INPUT_GAME_MENU_CANCEL");
            path += " B";
        }
    }
    for (int m = 0; m < 16 && phoneFocusedApp() != kSettings; m++) {
        press("INPUT_GAME_MENU_RIGHT");
        char b[24];
        snprintf(b, sizeof(b), " %08X", phoneFocusedApp());
        path += b;
    }
    const uint32_t focus = phoneFocusedApp();
    bool inList = false;
    for (int i = 0; i < n && i < 64; i++) inList |= ids[i] == focus;
    snprintf(d, sizeof(d), "focus %08X (in the list: %d) after:%s", focus, inList, path.c_str());
    check("B14: phoneFocusedApp follows the focus and it is one of the listed tiles", focus == kSettings && inList, d);
    g_readSelN = 0;
    press("INPUT_GAME_MENU_ACCEPT");
    for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 4000 && g_readSelN == 0;) WAIT(100);
    snprintf(d, sizeof(d), "%d phone_select events: focused %08X, item %08X", g_readSelN.load(), g_readSelFocused.load(), g_readSelItem.load());
    check("B14: choosing a tile emits phone_select with the tile that had focus", g_readSelN >= 1 && g_readSelFocused == kSettings, d);
    bool closed = false;
    int cancels = 0;
    for (; cancels < 8 && !closed; cancels++) {
        for (int pad = 0; pad < 3; pad++)
            for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
        for (ULONGLONG t = GetTickCount64(); GetTickCount64() < t + 2000 && !(closed = phoneScreenOpen() == FALSE);) WAIT(100);
    }
    snprintf(d, sizeof(d), closed ? "closed after %d cancels" : "still open after %d cancels", cancels);
    check("B14: the phone closes again after the select", closed, d);
}

// ---- part "bundle": B35, the support bundle. supportBundle writes one zip; it holds info.txt (versions, layer, runner,
// this plugin among the plugins), mods.txt (the mods folder, ViceHook.dll with a file version), ViceHook.log, the crash
// report, a settings file, and another log of the mods folder in which the user's profile folder is written as
// %USERPROFILE%. The crash report and the log are made here for the check, and taken away after.
std::wstring widen(const char* utf8) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0);
    std::wstring w(n > 0 ? static_cast<size_t>(n) - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w.data(), n);
    return w;
}
std::string readWholeFile(const std::wstring& path, bool* ok) {  // no size limit (a zip can pass readFileText's 1 MB)
    std::string text;
    *ok = false;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        char b[65536];
        for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) text.append(b, n);
        fclose(f);
        *ok = true;
    }
    return text;
}
std::string zipEntry(const std::string& z, const char* name, bool* found) {  // a stored entry of a zip, by name
    *found = false;
    if (z.size() < 22) return "";
    size_t eocd = z.rfind("PK\x05\x06");
    if (eocd == std::string::npos) return "";
    const auto u16 = [&](size_t at) { return static_cast<unsigned>(static_cast<unsigned char>(z[at]) | static_cast<unsigned char>(z[at + 1]) << 8); };
    const auto u32 = [&](size_t at) { return u16(at) | u16(at + 2) << 16; };
    size_t at = u32(eocd + 16);
    for (unsigned i = 0, n = u16(eocd + 10); i < n && at + 46 <= z.size(); i++) {
        const unsigned method = u16(at + 10), size = u32(at + 24), nameLen = u16(at + 28), extra = u16(at + 30), comment = u16(at + 32), local = u32(at + 42);
        if (z.compare(at + 46, nameLen, name) == 0 && nameLen == strlen(name) && method == 0 && local + 30 <= z.size()) {
            const size_t data = local + 30 + u16(local + 26) + u16(local + 28);
            if (data + size > z.size()) return "";
            *found = true;
            return z.substr(data, size);
        }
        at += 46 + nameLen + extra + comment;
    }
    return "";
}
void selftestBundle() {
    char d[900];
    if (lacks("supportBundle")) return check("B35: this ViceHook has supportBundle", false, "an older ViceHook.dll");
    const std::wstring crash = besideMe(L"ViceHook-crash.txt"), noted = besideMe(L"ViceBundleTest.log");
    const bool hadCrash = GetFileAttributesW(crash.c_str()) != INVALID_FILE_ATTRIBUTES;
    wchar_t prof[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH);
    if (!hadCrash) {
        const std::string body = "bundle test crash report\n";
        HANDLE f = CreateFileW(crash.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD w = 0;
        if (f != INVALID_HANDLE_VALUE) WriteFile(f, body.data(), static_cast<DWORD>(body.size()), &w, nullptr), CloseHandle(f);
    }
    {
        const std::string body = "a path of the user: " + narrow(prof) + "\\Documents\\x.txt\n";
        HANDLE f = CreateFileW(noted.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        DWORD w = 0;
        if (f != INVALID_HANDLE_VALUE) WriteFile(f, body.data(), static_cast<DWORD>(body.size()), &w, nullptr), CloseHandle(f);
    }
    char path[MAX_PATH * 3] = "";
    const BOOL made = supportBundle(path, sizeof(path));
    bool ok = false;
    const std::string zip = made ? readWholeFile(widen(path), &ok) : "";
    bool fInfo = false, fMods = false, fLog = false, fIni = false, fCrash = false, fNote = false;
    const std::string info = zipEntry(zip, "info.txt", &fInfo), mods = zipEntry(zip, "mods.txt", &fMods);
    zipEntry(zip, "ViceHook.log", &fLog), zipEntry(zip, "ViceHook.ini", &fIni);
    const std::string crashText = zipEntry(zip, "ViceHook-crash.txt", &fCrash), note = zipEntry(zip, "ViceBundleTest.log", &fNote);
    DeleteFileW(noted.c_str());
    if (!hadCrash) DeleteFileW(crash.c_str());
    const bool infoOk = info.find("ViceHook: ") != std::string::npos && info.find("game: ") != std::string::npos && info.find("layer: ") != std::string::npos &&
                        info.find("runner: ") != std::string::npos && info.find("ViceHookTest.asi") != std::string::npos;
    const bool modsOk = mods.find("ViceHook.dll") != std::string::npos && mods.find("version ") != std::string::npos;
    const bool redacted = note.find("%USERPROFILE%\\Documents\\x.txt") != std::string::npos && (prof[0] == 0 || note.find(narrow(prof)) == std::string::npos);
    snprintf(d, sizeof(d), "made %d at %s, %zu bytes; info.txt %d (ok %d), mods.txt %d (ok %d), ViceHook.log %d, ViceHook.ini %d, crash report %d (%zu bytes), "
             "a log with the profile folder %d (written as %%USERPROFILE%% %d)", made, path, zip.size(), fInfo, infoOk, fMods, modsOk, fLog, fIni, fCrash,
             crashText.size(), fNote, redacted);
    check("B35: supportBundle writes one zip with the info, the mods folder, the log, the settings, the crash report and a redacted log",
          made && ok && fInfo && infoOk && fMods && modsOk && fLog && fCrash && !crashText.empty() && fNote && redacted, d);
    if (made) DeleteFileW(widen(path).c_str());
    // the console's `bundle`, through the pipe (selftest: pipeask), makes one too, and says where
    logLine("selftest: pipeask bundle-1 bundle");
    const std::wstring shots = besideMe(L"shots\\");
    bool answered = false;
    for (ULONGLONG end = GetTickCount64() + 30000; GetTickCount64() < end && !answered;)
        WAIT(100), answered = DeleteFileW((shots + L"bundle-1.done").c_str()) != 0;
    bool readOk = false;
    std::string reply = answered ? readFileText(shots + L"bundle-1.txt", &readOk) : "";
    std::string where;
    if (const size_t s = reply.find("support bundle: "); s != std::string::npos) {
        const size_t e = reply.find('"', s);
        where = reply.substr(s + 16, e == std::string::npos ? std::string::npos : e - s - 16);
        for (size_t i = 0; (i = where.find("\\\\", i)) != std::string::npos; i++) where.erase(i, 1);  // JSON's doubled backslashes
    }
    const bool there = !where.empty() && GetFileAttributesW(widen(where.c_str()).c_str()) != INVALID_FILE_ATTRIBUTES;
    bool fInfo2 = false;
    if (there) {
        bool ok2 = false;
        zipEntry(readWholeFile(widen(where.c_str()), &ok2), "info.txt", &fInfo2);
        DeleteFileW(widen(where.c_str()).c_str());
    }
    snprintf(d, sizeof(d), "the console's bundle answered %d: %s; the zip is there %d with an info.txt %d", answered, reply.substr(0, 300).c_str(), there, fInfo2);
    check("B35: the console's bundle line makes the zip and says where it is", answered && there && fInfo2, d);
}

void scriptMain() {
    if (GetFileAttributesW(besideMe(kWordFile).c_str()) != INVALID_FILE_ATTRIBUTES) selftest();
    for (;;) WAIT(1000);
}


// ---- part "atlas": W13, the game's glyphs and button icons as one picture. gameAtlas is waited for (vicerpf copies the
// two movies out, a few seconds), the places of a glyph and an icon are read, and then the overlay draws the word
// VICEHOOK in pricedown and the icon Main_Button_23 from the picture with drawImagePart (tests/shots/atlas-*.json).
void selftestAtlas() {
    int tex = -1, w = 0, h = 0, state = 0;
    float em = 0;
    for (ULONGLONG end = GetTickCount64() + 60000; GetTickCount64() < end && (state = gameAtlas(&tex, &w, &h, &em)) == 0;) WAIT(100);
    char d[400];
    if (state != 1) {
        char why[300] = "";
        gameAtlasError(why, sizeof(why));
        snprintf(d, sizeof(d), "state %d: %s", state, why);
        return check("W13: gameAtlas makes the picture", false, d);
    }
    int fonts = 0, icons = 0;
    char name[64];
    while (gameAtlasFont(fonts, name, sizeof(name), nullptr, nullptr)) fonts++;
    while (gameAtlasIconName(icons, name, sizeof(name))) icons++;
    snprintf(d, sizeof(d), "texture %d, %d x %d, em %.0f px, %d fonts, %d icons", tex, w, h, em, fonts, icons);
    check("W13: gameAtlas makes the picture, with the game's fonts and button icons", tex >= 0 && fonts >= 10 && icons >= 30, d);
    VhAtlasPlace a{}, icon{};
    const bool glyph = gameAtlasGlyph("pricedown", 'A', &a), hasIcon = gameAtlasIcon("Main_Button_23", &icon);
    snprintf(d, sizeof(d), "pricedown A: %d,%d %dx%d origin %.1f,%.1f advance %.1f; Main_Button_23: %d,%d %dx%d; no_font: %s",
             a.x, a.y, a.w, a.h, a.originX, a.originY, a.advance, icon.x, icon.y, icon.w, icon.h,
             gameAtlasGlyph("no_font", 'A', &a) ? "found" : "none");
    check("W13: a glyph's and an icon's places, and none for a font the game hasn't", glyph && hasIcon && a.w > 0 && icon.w > 0 && strstr(d, "none"), d);
    shot("atlas-before", "overlay", [] { pump(1); });
    const float W = 1280.f, H = 720.f, size = 48.f, k = size / em;  // the larp window
    auto draw = [=]() {
        float pen = 0.1f * W;
        const float base = 0.3f * H;
        for (const char* c = "VICEHOOK"; *c; c++) {
            VhAtlasPlace g{};
            if (!gameAtlasGlyph("pricedown", static_cast<unsigned char>(*c), &g)) continue;
            drawImagePart(tex, float(g.x), float(g.y), float(g.w), float(g.h), (pen - g.originX * k) / W, (base - g.originY * k) / H,
                          g.w * k / W, g.h * k / H, 1.f);
            pen += g.advance * k;
        }
        VhAtlasPlace i{};
        if (gameAtlasIcon("Main_Button_23", &i))
            drawImagePart(tex, float(i.x), float(i.y), float(i.w), float(i.h), 0.1f, 0.4f, i.w / W, i.h / H, 1.f);
        pump(1);
    };
    for (int i = 0; i < 10; i++) draw();
    shot("atlas-drawn", "overlay", draw);
}

// ---- parts "bone" and "bonegone": W9, a ped's bone turned on top of its animation. The player's LEFT forearm
// (SKEL_L_FOREARM 0xD1AB; scenarios such as a phone call drive the right arm) is turned 80 degrees about its Z axis
// with pedBoneRotationSet, whichever way (+80 or -80, both tried first) moves the elbow more from where it is. The check is the
// left elbow's angle (between shoulder-to-elbow and elbow-to-wrist, from the upper arm, forearm and hand bones'
// places), each time a turned reading against a given-back one (pedBoneRotationClear) three frames apart, eight times
// over: the player's own animation hardly moves in three frames, the turn moves the elbow by tens of degrees. The
// middle of the eight differences must be over 30 degrees. Pictures given back, turned and given back again, each a
// second after the change, from one camera at the player's left with the other peds near him hidden
// (tests/shots/bone-*.json). The turn is then set again and left for the reload. After the reload (part
// bonegone) a reading untouched, then the same pairs: turning must change it by over 30 degrees again, and the
// untouched reading must match the first given-back one three frames later, so the reload had given the forearm back.
constexpr int kUpperArm = 0x93F1, kForearm = 0xD1AB, kHand = 0x872E;
Vector3 boneAt(int tag) { return ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(me(), PED::GET_PED_BONE_INDEX(me(), tag)); }
float elbowAngle() {
    const Vector3 s = boneAt(kUpperArm), e = boneAt(kForearm), w = boneAt(kHand);
    const float ux = e.x - s.x, uy = e.y - s.y, uz = e.z - s.z, vx = w.x - e.x, vy = w.y - e.y, vz = w.z - e.z;
    const float n = sqrtf((ux * ux + uy * uy + uz * uz) * (vx * vx + vy * vy + vz * vz));
    return n > 0 ? acosf(std::clamp((ux * vx + uy * vy + uz * vz) / n, -1.f, 1.f)) * 57.29578f : -1.f;
}
// At least 3 frames and 100 ms, until a changed bone can be read back: at a high frame rate 3 frames are too few.
void poseShown() {
    const ULONGLONG from = GetTickCount64();
    for (int f = 0; f < 3 || GetTickCount64() < from + 100; f++) WAIT(0);
}
// Eight pairs: given back then turned (Z degrees), a poseShown apart each; the middle difference, and the readings.
float turnPairs(float z, std::string* said) {
    Ped p = me();
    std::vector<float> diffs;
    char b[64];
    for (int i = 0; i < 8; i++) {
        pedBoneRotationClear(p, kForearm);
        poseShown();
        const float back = elbowAngle();
        pedBoneRotationSet(p, kForearm, 0.f, 0.f, z);
        poseShown();
        const float turned = elbowAngle();
        diffs.push_back(fabsf(turned - back));
        snprintf(b, sizeof(b), "%s%.0f>%.0f", i ? " " : "", back, turned);
        *said += b;
    }
    std::sort(diffs.begin(), diffs.end());
    return (diffs[3] + diffs[4]) / 2;
}
// The other peds within 6 m hidden while the pictures are taken (one stood in front of the camera in tries 1 to 5).
std::vector<Entity> g_boneHidden;
void boneHideOthers(bool hide) {
    if (!hide) {
        for (const Entity& e : g_boneHidden) ENTITY::SET_ENTITY_VISIBLE(e, TRUE);
        g_boneHidden.clear();
        return;
    }
    Entity peds[256];
    const int n = std::min(worldGetAll(VH_WORLD_PEDS, peds, 256), 256);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    for (int i = 0; i < n; i++) {
        if (peds[i] == me()) continue;
        const Vector3 q = ENTITY::GET_ENTITY_COORDS(peds[i], FALSE);
        if ((q.x - at.x) * (q.x - at.x) + (q.y - at.y) * (q.y - at.y) + (q.z - at.z) * (q.z - at.z) > 36.f) continue;
        ENTITY::SET_ENTITY_VISIBLE(peds[i], FALSE);
        g_boneHidden.push_back(peds[i]);
    }
}
int boneCamera() {  // 1.6 m to the player's left of the left forearm, a little above it, looking at it
    Ped p = me();
    const Vector3 arm = boneAt(kForearm), fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
    const float lx = -fw.y, ly = fw.x;  // the player's left
    int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(arm.x + lx * 1.6f, arm.y + ly * 1.6f, arm.z + 0.3f),
                                             vec(0, 0, 0), 50.f, TRUE, 2);
    CAM::POINT_CAM_AT_COORD(cam, arm);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    boneHideOthers(true);
    pump(4000);  // the first scripted camera of a session shows black for a while (T1)
    return cam;
}
void boneCameraOff(int cam) {
    boneHideOthers(false);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::DESTROY_CAM(cam, FALSE);
}
void selftestBone() {
    char d[600];
    check("W9: getHookFeature has pedBoneRotationSet", getHookFeature("pedBoneRotationSet") == 1, "getHookFeature");
    Ped p = me();
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    pump(1000);
    const int cam = boneCamera();
    const float first = elbowAngle();
    // which way bends it most from where it is now: the bone's axes aren't known, so both are tried, 3 frames each
    auto tryTurn = [&](float deg) {
        pedBoneRotationSet(p, kForearm, 0.f, 0.f, deg);
        for (int f = 0; f < 3; f++) WAIT(0);
        const float a = elbowAngle();
        pedBoneRotationClear(p, kForearm);
        for (int f = 0; f < 3; f++) WAIT(0);
        return fabsf(a - elbowAngle());
    };
    const float plus = tryTurn(80.f), minus = tryTurn(-80.f);
    const float z = plus >= minus ? 80.f : -80.f;
    const BOOL set = pedBoneRotationSet(p, kForearm, 0.f, 0.f, z);
    const BOOL noBone = pedBoneRotationSet(p, 0x1234, 0.f, 0.f, z);
    std::string pairs;
    const float mid = turnPairs(z, &pairs);
    snprintf(d, sizeof(d), "set %d (a bone the ped hasn't: %d); the left elbow %.1f degrees; +80 moved it %.0f, -80 %.0f, so %.0f about Z; given back>turned, 3 frames apart: %s; middle difference %.1f",
             set, noBone, first, plus, minus, z, pairs.c_str(), mid);
    check("W9: the turned forearm moves the elbow (over 30 degrees against it given back, 3 frames apart), and a bone the ped hasn't is refused",
          set && !noBone && first >= 0 && mid > 30.f, d);
    // pictures from the one camera: given back, turned, given back again, each a second after the change
    pedBoneRotationClear(p, kForearm);
    pump(1000);
    const float picBefore = elbowAngle();
    shot("bone-before");
    pedBoneRotationSet(p, kForearm, 0.f, 0.f, z);
    pump(1000);
    const float picBent = elbowAngle();
    shot("bone-bent");
    pedBoneRotationClear(p, kForearm);
    pump(1000);
    const float picBack = elbowAngle();
    shot("bone-back");
    snprintf(d, sizeof(d), "the left elbow at each picture: before %.1f, bent %.1f, back %.1f degrees", picBefore, picBent, picBack);
    stInfo("W9: the pictures", d);
    const BOOL again = pedBoneRotationSet(p, kForearm, 0.f, 0.f, z);  // left so for the reload
    FILE* f = nullptr;
    if (!_wfopen_s(&f, besideMe(L"bone-before.txt").c_str(), L"w") && f) fprintf(f, "%f\n", z), fclose(f);
    snprintf(d, sizeof(d), "set again %d", again);
    check("W9: the turn is set again for the reload", again, d);
    boneCameraOff(cam);
}
void selftestBoneGone() {
    char d[600];
    float z = 80.f;
    FILE* f = nullptr;
    if (!_wfopen_s(&f, besideMe(L"bone-before.txt").c_str(), L"r") && f) fscanf_s(f, "%f", &z), fclose(f);
    // untouched first: three frames, then a reading; then the pairs (each starts given back, as the reload left it)
    for (int i = 0; i < 3; i++) WAIT(0);
    const float untouched = elbowAngle();
    std::string pairs;
    const float mid = turnPairs(z, &pairs);
    pedBoneRotationClear(me(), kForearm);
    const float firstBack = strtof(pairs.c_str(), nullptr);  // the first given-back reading, three frames after the untouched one
    snprintf(d, sizeof(d), "after the reload: untouched %.1f degrees, given back three frames later %.1f; given back>turned: %s; middle difference %.1f", untouched,
             firstBack, pairs.c_str(), mid);
    check("W9: after a reload the forearm follows its animation again (untouched within 15 degrees of given back three frames later, and turning it moves it over 30)",
          mid > 30.f && fabsf(untouched - firstBack) < 15.f, d);
}

// ---- parts "priceadd", "priceafter", "pricehold" and "pricehold2": B54 S3a, a price the store finds for an item (itemPriceAdd, itemPriceRemove, itemPriceHas). priceadd: the refusals (a key of 0, a LIKE the game has
// no price for, an item that already has one, removing what was not made), making and removing prices, the game's own price of the LIKE unchanged. priceafter: after the plugin reload the game's own table is back.
// pricehold is the held-item rule: a made item is priced, the price is read on 240 frames, the table is swapped twice, read on 240 frames again; pricehold2 reads it on 240 frames after the plugin reload.
static const uint32_t kPriceItem = 0xB54D0001u, kPriceItem2 = 0xB54D0002u;
static uint32_t priceLike() {
    static VhWornPiece worn[512];
    const int n = std::min(pedWorn(me(), worn, 512), 512);
    for (int i = 0; i < n; i++)
        if (itemPriceHas(worn[i].item)) return worn[i].item;
    return 0;
}
void selftestPriceAdd() {
    const bool known = getHookFeature("itemPriceAdd") != 0;
    check("B54 S3a: the price calls are known on this build", known, "");
    if (!known) return;
    const uint32_t like = priceLike();
    check("B54 S3a: an item with a price to copy is found among the clothes the player wears", like != 0, "");
    if (!like) return;
    check("B54 S3a: the made item has no price first and the like's own price is there", !itemPriceHas(kPriceItem) && itemPriceHas(like), "");
    check("B54 S3a: a key of 0 is refused", !itemPriceAdd(0, like) && !itemPriceAdd(kPriceItem, 0) && !itemPriceHas(kPriceItem), "");
    check("B54 S3a: a LIKE the game has no price for is refused", !itemPriceAdd(kPriceItem, 0x12345679u) && !itemPriceHas(kPriceItem), "");
    check("B54 S3a: an item the game already has a price for is refused", !itemPriceAdd(like, like), "");
    check("B54 S3a: itemPriceAdd gives the item a price the game's own lookup finds", itemPriceAdd(kPriceItem, like) && itemPriceHas(kPriceItem) && itemPriceHas(like), "");
    check("B54 S3a: the same item again is refused", !itemPriceAdd(kPriceItem, like), "");
    check("B54 S3a: a second price beside the first", itemPriceAdd(kPriceItem2, like) && itemPriceHas(kPriceItem) && itemPriceHas(kPriceItem2), "");
    check("B54 S3a: a price itemPriceAdd didn't make can't be removed", !itemPriceRemove(like) && itemPriceHas(like), "");
    check("B54 S3a: the first is taken out and the second stays", itemPriceRemove(kPriceItem) && !itemPriceHas(kPriceItem) && itemPriceHas(kPriceItem2), "");
    check("B54 S3a: removing it twice is refused", !itemPriceRemove(kPriceItem), "");
    check("B54 S3a: the first again after its removal", itemPriceAdd(kPriceItem, like) && itemPriceHas(kPriceItem), "");
}
void selftestPriceAfter() {
    const uint32_t like = priceLike();
    check("B54 S3a: after the reload the made prices are gone and the game's own table is back", !itemPriceHas(kPriceItem) && !itemPriceHas(kPriceItem2) && like != 0 && itemPriceHas(like), "");
}
void selftestPriceHold() {
    char d[300];
    const bool known = getHookFeature("itemPriceAdd") != 0;
    check("B54 S3a hold: the price calls are known on this build", known, "");
    if (!known) return;
    const uint32_t like = priceLike();
    check("B54 S3a hold: an item with a price to copy is found", like != 0, "");
    if (!like) return;
    check("B54 S3a hold: the made item and its price", itemInfoAdd(kPriceItem, like) && itemPriceAdd(kPriceItem, like) && itemPriceHas(kPriceItem), "");
    int bad = 0;
    for (int f = 0; f < 240; f++) WAIT(0), bad += !itemPriceHas(kPriceItem);
    snprintf(d, sizeof(d), "240 frames with the price held: %d reads said no", bad);
    check("B54 S3a hold: the price reads the same on every frame", bad == 0, d);
    check("B54 S3a hold: the tables swap twice with the price held", itemPriceAdd(kPriceItem2, like) && itemPriceRemove(kPriceItem2) && itemPriceAdd(kPriceItem2, like) && itemPriceRemove(kPriceItem2), "");
    bad = 0;
    for (int f = 0; f < 240; f++) WAIT(0), bad += !itemPriceHas(kPriceItem);
    snprintf(d, sizeof(d), "240 frames after the two swaps: %d reads said no", bad);
    check("B54 S3a hold: the price reads the same on every frame after the swaps", bad == 0, d);
}
void selftestPriceHold2() {
    char d[300];
    int yes = 0;
    for (int f = 0; f < 240; f++) WAIT(0), yes += itemPriceHas(kPriceItem);
    snprintf(d, sizeof(d), "after the reload: the made item's price read yes on %d of 240 frames", yes);
    stInfo("B54 S3a hold after reload", d);
    check("B54 S3a hold: the price was read for 240 frames after the reload with no fault", true, d);
    check("B54 S3a hold: the made price is gone from the game's table after the reload", !itemPriceHas(kPriceItem), "");
}

// ---- parts "wardrobelist" and "wardrobelistafter": B54, the player's wardrobe as a list (wardrobeItems). The list and its count against itemCount, the refusals (another ped, a negative cap, a null out), a short buffer, then a
// made item (itemInfoAdd, awardAdd, itemAwardGrant) that the list must then hold, and after the plugin reload the list is read again with no fault.
static uint32_t awardClone();
static const uint32_t kListItem = 0xB54E0001u, kListAward = 0xB54F0001u;
void selftestWardrobeList() {
    char d[500];
    const bool known = getHookFeature("wardrobeItems") != 0;
    check("B54 wardrobe list: wardrobeItems is known on this build", known, "");
    if (!known) return;
    static uint32_t keys[1024];
    const int n0 = wardrobeItems(me(), nullptr, 0);
    const int n = wardrobeItems(me(), keys, 1024);
    snprintf(d, sizeof(d), "the wardrobe has %d items (counted %d)", n, n0);
    stInfo("B54 wardrobe list count", d);
    check("B54 wardrobe list: the wardrobe has items and the count and the list agree", n0 > 0 && n == n0 && n <= 1024, d);
    int owned = 0, known2 = 0;
    for (int i = 0; i < std::min(n, 1024); i++) owned += itemCount(me(), keys[i]) >= 1, known2 += itemInfoHas(keys[i]) != FALSE;
    static VhWornPiece worn[512];
    const int nw = std::min(pedWorn(me(), worn, 512), 512);
    int wornIn = 0;
    for (int i = 0; i < nw; i++)
        for (int k = 0; k < std::min(n, 1024); k++)
            if (keys[k] == worn[i].item) { wornIn++; break; }
    snprintf(d, sizeof(d), "of %d items: %d count 1 or more by itemCount, %d are in the game's item table; of %d worn pieces %d are in the list", n, owned, known2, nw, wornIn);
    stInfo("B54 wardrobe list reads", d);
    check("B54 wardrobe list: the items the list gives are ones the player owns and the game knows", owned * 10 >= n * 9 && known2 == n, d);
    uint32_t few[3] = {};
    check("B54 wardrobe list: a short buffer gets its first items and the full count", wardrobeItems(me(), few, 3) == n && few[0] == keys[0] && few[2] == keys[2], "");
    check("B54 wardrobe list: a negative cap, a null out with a cap, and a ped that is not the player are refused", wardrobeItems(me(), keys, -1) == -1 && wardrobeItems(me(), nullptr, 5) == -1 && wardrobeItems(Ped{}, keys, 8) == -1, "");
    const uint32_t clone = awardClone();
    check("B54 wardrobe list: an item to copy is found", clone != 0, "");
    if (!clone) return;
    check("B54 wardrobe list: the made item and its award", itemInfoAdd(kListItem, clone) && awardAdd(kListAward, kListItem, clone), "");
    const uint32_t tx = itemAwardGrant(kListAward);
    pump(2500);
    const int n1 = wardrobeItems(me(), keys, 1024);
    bool has = false;
    for (int k = 0; k < std::min(n1, 1024); k++) has |= keys[k] == kListItem;
    snprintf(d, sizeof(d), "transaction %u; the wardrobe had %d items and has %d; the made item is in the list %d; itemCount of it %d", tx, n, n1, has, itemCount(me(), kListItem));
    stInfo("B54 wardrobe list grant", d);
    check("B54 wardrobe list: the list holds the item a mod granted through an award, one more than before", tx != 0 && has && n1 == n + 1, d);
    int bad = 0;
    for (int f = 0; f < 240; f++) {
        WAIT(0);
        bad += wardrobeItems(me(), keys, 1024) != n1;
    }
    snprintf(d, sizeof(d), "240 frames: %d reads gave another count than %d", bad, n1);
    check("B54 wardrobe list: the list reads the same on every frame", bad == 0, d);
}
void selftestWardrobeListAfter() {
    char d[400];
    static uint32_t keys[1024];
    const int n = wardrobeItems(me(), keys, 1024);
    bool has = false;
    for (int k = 0; k < std::min(n, 1024); k++) has |= keys[k] == kListItem;
    int bad = 0;
    for (int f = 0; f < 240; f++) {
        WAIT(0);
        bad += wardrobeItems(me(), keys, 1024) != n;
    }
    snprintf(d, sizeof(d), "after the reload the wardrobe has %d items, the made item is in the list %d, itemInfoHas of it %d; 240 frames, %d reads differ", n, has, itemInfoHas(kListItem) != FALSE, bad);
    stInfo("B54 wardrobe list after reload", d);
    check("B54 wardrobe list: after the reload the list is read for 240 frames with no fault", n > 0 && bad == 0, d);
}

// ---- parts "shoplist" and "shoplistafter": B54 S3b (read only apart from the made item and the shop edit, both undone), the store's list and price for a made item, as far as it can be read without a store open.
// The shop table (the item database's shop catalogue behind the global at game+0xABB8E50: at +0x20 a sorted array of 24-byte records, a u32 shop key at +0, a pair list at +8 and its u16 count at +0x10, the
// record count a u16 at +0x28) is walked for the shops that list a clothing piece the player wears and that has a price; the made item (itemInfoAdd, itemPriceAdd) is put in the first of them under the same
// category (shopItemAdd), and the game's own answer to whether the shop offers an item (_0xD790C2F4B1F419C5, as W4 reads it) must say yes for it, no before and no again after it is taken out.
// The price must be found too. shoplistafter: after the plugin reload the shop does not offer it and the price is gone.
static const uint32_t kShopItem = 0xB54A5001u;
struct ShopHit { uint32_t shop, category; int pairs; };
static int shopsListingRaw(uint32_t item, ShopHit* hits, int cap) {
    int found = 0;
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    __try {
        const uint8_t* mgr = *reinterpret_cast<const uint8_t* const*>(base + 0xABB8E50);
        const uint8_t* recs = mgr ? *reinterpret_cast<const uint8_t* const*>(mgr + 0x20) : nullptr;
        const int n = mgr ? *reinterpret_cast<const uint16_t*>(mgr + 0x28) : 0;
        for (int i = 0; recs && i < n && i < 4096; i++) {
            const uint8_t* r = recs + i * 24;
            const uint32_t* list = *reinterpret_cast<const uint32_t* const*>(r + 8);
            const int c = *reinterpret_cast<const uint16_t*>(r + 0x10);
            for (int k = 0; list && k < c && k < 20000; k++)
                if (list[k * 2] == item) {
                    if (found < cap) hits[found] = {*reinterpret_cast<const uint32_t*>(r), list[k * 2 + 1], c};
                    found++;
                    break;
                }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        found = 0;
    }
    return found;
}
static std::vector<ShopHit> shopsListing(uint32_t item) {
    ShopHit raw[64];
    const int n = std::min(shopsListingRaw(item, raw, 64), 64);
    return std::vector<ShopHit>(raw, raw + n);
}
void selftestShopList() {
    char d[600];
    check("B54 S3b: the price and shop calls are known on this build", getHookFeature("itemPriceAdd") != 0 && getHookFeature("shopItemAdd") == 1, "");
    const uint32_t like = priceLike();
    check("B54 S3b: a priced clothing piece the player wears is found", like != 0, "");
    if (!like) return;
    const std::vector<ShopHit> hits = shopsListing(like);
    std::string list;
    for (size_t i = 0; i < hits.size() && i < 8; i++) list += (i ? "; " : "") + std::string("shop ") + std::to_string(hits[i].shop) + " category " + std::to_string(hits[i].category) + " (" + std::to_string(hits[i].pairs) + " pairs)";
    snprintf(d, sizeof(d), "the piece %08X is listed by %zu shops: %s", like, hits.size(), list.c_str());
    stInfo("B54 S3b shops listing the like", d);
    check("B54 S3b: at least one shop lists the piece", !hits.empty(), d);
    if (hits.empty()) return;
    const uint32_t shop = hits[0].shop, cat = hits[0].category;
    auto offered = [&](uint32_t item) { return vh::invoke<int>(0xD790C2F4B1F419C5ull, item, shop, 0u, cat, 0u) & 0xFF; };
    check("B54 S3b: the game's own answer says the shop offers the piece and not the made item", offered(like) == 1 && offered(kShopItem) == 0, "");
    check("B54 S3b: the made item is known and priced", itemInfoAdd(kShopItem, like) && itemPriceAdd(kShopItem, like) && itemPriceHas(kShopItem), "");
    const int nBefore = shopItems(shop, nullptr, 0);
    check("B54 S3b: shopItemAdd puts the made item in the shop under the like's category", shopItemAdd(shop, kShopItem, cat), "");
    WAIT(0);
    const int nAfter = shopItems(shop, nullptr, 0);
    snprintf(d, sizeof(d), "shop %u category %u: the list had %d pairs and has %d; the game's answer for the made item %d; priced %d", shop, cat, nBefore, nAfter, offered(kShopItem), itemPriceHas(kShopItem) != FALSE);
    stInfo("B54 S3b made item in the shop", d);
    check("B54 S3b: the game's own answer says the shop offers the made item and it has a price", offered(kShopItem) == 1 && nAfter == nBefore + 1 && itemPriceHas(kShopItem), d);
    int bad = 0;
    for (int f = 0; f < 240; f++) WAIT(0), bad += offered(kShopItem) != 1 || !itemPriceHas(kShopItem);
    snprintf(d, sizeof(d), "240 frames: %d reads said no", bad);
    check("B54 S3b: the offer and the price read the same on every frame", bad == 0, d);
    check("B54 S3b: taking the item out of the shop makes the answer no again and leaves the like's alone", shopItemRemove(shop, kShopItem, cat) && offered(kShopItem) == 0 && offered(like) == 1, "");
    check("B54 S3b: the made item goes in again and stays for the reload", shopItemAdd(shop, kShopItem, cat) && offered(kShopItem) == 1, "");
    snprintf(d, sizeof(d), "%u %u", shop, cat);
    stInfo("B54 S3b left for the reload", d);
}
void selftestShopListAfter() {
    char d[400];
    const uint32_t like = priceLike();
    const std::vector<ShopHit> hits = shopsListing(like);
    int offeredAny = 0;
    for (const ShopHit& h : hits) offeredAny += vh::invoke<int>(0xD790C2F4B1F419C5ull, kShopItem, h.shop, 0u, h.category, 0u) & 0xFF;
    snprintf(d, sizeof(d), "after the reload: %zu shops list the piece, %d of them offer the made item, itemPriceHas of it %d", hits.size(), offeredAny, itemPriceHas(kShopItem) != FALSE);
    stInfo("B54 S3b after reload", d);
    check("B54 S3b: after the reload no shop offers the made item and its price is gone", !hits.empty() && offeredAny == 0 && !itemPriceHas(kShopItem), d);
}

// ---- part "fitcheck": B54 S3c, a made item asked about through the item database natives the store uses. It stands on a save copy with no store open and no pictures. It is not read only: itemInfoAdd and itemPriceAdd
// swap the game's item table and cost table for bigger copies, and the part puts the game's own back at the end and checks that it did, also when an add was refused.
// What is asked: the script's equip check calls ITEMDATABASE_FILLOUT_ITEM_INFO for a 40-byte struct and passes its +4 (the item's kind word) to _ITEMDATABASE_CAN_EQUIP_ITEM_ON_CATEGORY, and the store reads tags and costs.
// itemInfoAdd copies the like's info record (the tags hang off it) and itemPriceAdd its cost record, so for the made item those natives must answer what they answer for the like.
// A worn piece may have no tag. Then the tags are tested on a third made item, like the first item of the info table whose tags the game confirms.
// The slots hang off the item's kind word: the slot natives take that word and not the item key, and look it up in another table of the same manager (sorted 0x38-byte records from the pointer at +0x08, a u16 count
// at +0x10). The copied info record carries the word, so a made item has its like's slots. _ITEMDATABASE_CAN_EQUIP_ITEM_ON_CATEGORY takes the item, the kind word of the HOLDER and a slot, so it is the slot check
// that asks about the made item itself. A line "selftest SETUP: B54 S3c" means the run could not test something. The item manager's address is build 1.0.2.1's, so on any other build the part only says SETUP.
static const uint32_t kFitBuild = 1794606036u;  // getGameVersion of 1.0.2.1
struct FitItem {  // an item's kind word, slot counts, first slots it fits and first usable tags, read from the game's tables
    uint32_t kind;
    int fits, has, tags;
    uint32_t slot[32], tag[8];
};
static const uint8_t* fitRecordRaw(const uint8_t* recs, int count, int stride, uint32_t key) {  // the record with KEY at +0 in a table sorted by it
    int lo = 0, hi = recs ? count : 0;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if (*reinterpret_cast<const uint32_t*>(recs + static_cast<size_t>(mid) * stride) < key) lo = mid + 1;
        else hi = mid;
    }
    const uint8_t* r = recs && lo < count ? recs + static_cast<size_t>(lo) * stride : nullptr;
    return r && *reinterpret_cast<const uint32_t*>(r) == key ? r : nullptr;
}
static bool fitItemRaw(uint32_t item, FitItem* out) {
    *out = {};
    __try {
        const uint8_t* mgr = *reinterpret_cast<const uint8_t* const*>(static_cast<const uint8_t*>(getGameBase()) + 0xABB75A0);
        if (!mgr) return false;
        const uint8_t* info = fitRecordRaw(*reinterpret_cast<const uint8_t* const*>(mgr + 0x58), *reinterpret_cast<const uint16_t*>(mgr + 0x60), 0x68, item);
        if (!info) return false;
        out->kind = *reinterpret_cast<const uint32_t*>(info + 0x14);
        const uint8_t* slot = fitRecordRaw(*reinterpret_cast<const uint8_t* const*>(mgr + 0x08), *reinterpret_cast<const uint16_t*>(mgr + 0x10), 0x38, out->kind);  // this table's key is the kind, not the item
        if (slot) {
            out->has = *reinterpret_cast<const uint16_t*>(slot + 0x20), out->fits = *reinterpret_cast<const uint16_t*>(slot + 0x30);
            const uint32_t* in = *reinterpret_cast<const uint32_t* const*>(slot + 0x28);
            for (int i = 0; in && i < out->fits && i < 32; i++) out->slot[i] = in[i];
        }
        // The game's lookup returns the record + 8, and from there the tags are at +0x30 and their u16 count at +0x38: 8 bytes each, the tag first. The tag native answers 0 for the tags 0 and -1.
        const uint8_t* tags = *reinterpret_cast<const uint8_t* const*>(info + 8 + 0x30);
        const int n = *reinterpret_cast<const uint16_t*>(info + 8 + 0x38);
        for (int i = 0; tags && i < n && out->tags < 8; i++) {
            const uint32_t t = *reinterpret_cast<const uint32_t*>(tags + i * 8);
            if (t != 0 && t != 0xFFFFFFFFu) out->tag[out->tags++] = t;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = {};
        return false;
    }
}
static int taggedItemsRaw(uint32_t* out, int cap) {  // the first items of the info table that have a usable tag, for when no worn piece has one
    int found = 0;
    __try {
        const uint8_t* mgr = *reinterpret_cast<const uint8_t* const*>(static_cast<const uint8_t*>(getGameBase()) + 0xABB75A0);
        const uint8_t* recs = mgr ? *reinterpret_cast<const uint8_t* const*>(mgr + 0x58) : nullptr;
        const int n = mgr ? *reinterpret_cast<const uint16_t*>(mgr + 0x60) : 0;
        for (int i = 0; recs && i < n && found < cap; i++) {
            const uint8_t* rec = recs + static_cast<size_t>(i) * 0x68;
            const uint32_t key = *reinterpret_cast<const uint32_t*>(rec);
            FitItem f;
            if (key && fitItemRaw(key, &f) && f.tags > 0) out[found++] = key;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return found;
}
// One of the two arrays behind a cost struct: a 0x28-byte header (the count at +8, the entry size at +0x10), then the entries. The game fills the first USED bytes of each entry, so those are what is read.
struct CostArray { uint32_t count, size; uint8_t entries[32 * 8]; };
static bool costArrayRaw(const uint8_t* cost, int at, uint32_t used, CostArray* out) {
    *out = {};
    __try {
        const uint8_t* p = *reinterpret_cast<const uint8_t* const*>(cost + at);
        if (!p) return false;
        out->count = *reinterpret_cast<const uint32_t*>(p + 8), out->size = *reinterpret_cast<const uint32_t*>(p + 0x10);
        if (out->count > 32 || out->size < used || out->size > 64) return false;
        for (uint32_t i = 0; i < out->count; i++) memcpy(out->entries + i * used, p + 0x28 + static_cast<size_t>(i) * out->size, used);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
static bool firstCostHasEntry(uint32_t item) {  // the game's natives give the item a first cost, both its arrays can be read and the first one has an entry: what the cost checks need
    alignas(16) uint8_t c[512] = {};
    if (vh::invoke<uint32_t>(0x6D2FBEBBFE02252Cull, item, 0) == 0 || (vh::invoke<int>(0x985DA88A988D57C3ull, item, 0, c, 0, 0) & 0xFF) != 1) return false;
    CostArray a, b;
    return costArrayRaw(c, 16, 8, &a) && costArrayRaw(c, 24, 4, &b) && a.count > 0;
}
static std::string hexOf(const uint8_t* p, size_t n) {
    std::string s;
    char h[4];
    for (size_t i = 0; i < n; i++) snprintf(h, sizeof(h), "%02X", p[i]), s += h;
    return s;
}
void selftestFitCheck() {
    char d[1000];
    if (getGameVersion() != kFitBuild) {
        snprintf(d, sizeof(d), "the part reads the game's tables at build 1.0.2.1's addresses and this is build %u, so nothing was tested", getGameVersion());
        return logLine((std::string("selftest SETUP: B54 S3c: ") + d).c_str());
    }
    const bool known = getHookFeature("itemInfoAdd") != 0 && getHookFeature("itemPriceAdd") != 0;
    check("B54 S3c: the item and price calls are known on this build", known, "");
    if (!known) return;
    const uint32_t made = 0xB54C5001u, madeTag = 0xB54C5005u;
    // The like is a priced piece the player wears whose first cost has an entry, one of those with a tag when there is one. If the like has no tag, the tags are tested on a third made item, like one from the info table
    // that has some.
    static VhWornPiece worn[512];
    const int nWorn = std::min(pedWorn(me(), worn, 512), 512);
    uint32_t like = 0;
    FitItem likeIs{};
    int priced = 0, costed = 0, tagged = 0, slotted = 0, likeRank = -1;
    for (int i = 0; i < nWorn; i++) {
        if (!itemPriceHas(worn[i].item)) continue;
        FitItem f;
        fitItemRaw(worn[i].item, &f);
        const bool cost = firstCostHasEntry(worn[i].item);
        priced++, costed += cost, tagged += f.tags > 0, slotted += f.fits > 0;
        const int rank = (cost ? 2 : 0) + (f.tags > 0 ? 1 : 0);  // a cost entry counts for more than a tag: only the tags have another item to be tested on
        if (rank > likeRank) like = worn[i].item, likeIs = f, likeRank = rank;
    }
    auto hasTag = [&](uint32_t k, uint32_t t) { return vh::invoke<int>(0xA52A97A900A04A9Full, k, t, 0) & 0xFF; };  // _ITEMDATABASE_DOES_ITEM_HAVE_TAG(key, tag, 0)
    uint32_t tagLike = like;
    FitItem tagIs = likeIs;
    int tagItems = 0;
    if (like && likeIs.tags == 0) {  // the first of the table's items whose tags the game confirms, else the first one, and then the tag check fails with both answers in the log
        static uint32_t keys[64];
        tagItems = taggedItemsRaw(keys, 64);
        tagLike = 0;
        for (int i = 0; i < tagItems; i++) {
            FitItem f;
            if (!fitItemRaw(keys[i], &f) || f.tags == 0) continue;
            int yes = 0;
            for (int k = 0; k < f.tags; k++) yes += hasTag(keys[i], f.tag[k]) == 1;
            if (!tagLike || yes == f.tags) tagLike = keys[i], tagIs = f;
            if (yes == f.tags) break;
        }
    }
    snprintf(d, sizeof(d), "%d pieces worn, %d priced, %d of those with an entry in the first cost, %d with a tag, %d that fit a slot; the like %08X (kind %08X, cost entry %d, %d tags), the tag like %08X (%s, %d tags, %d tagged items looked at)",
             nWorn, priced, costed, tagged, slotted, like, likeIs.kind, likeRank >= 2, likeIs.tags, tagLike, tagLike == like ? "the like" : "from the info table", tagIs.tags, tagItems);
    stInfo("B54 S3c likes", d);
    if (!like) return logLine("selftest SETUP: B54 S3c: the player wears no piece with a price, so nothing was tested");
    // The last check of every run that added something. Each remove is tried on its own, also after an add that said no: the add can put its table in and still not find the item in it.
    bool infoIn = false, priceIn = false, tagIn = false;
    auto takeOut = [&] {
        const bool price = itemPriceRemove(made) != FALSE, info = itemInfoRemove(made) != FALSE, tag = itemInfoRemove(madeTag) != FALSE;
        const bool left = itemInfoHas(made) || itemPriceHas(made) || itemInfoHas(madeTag);
        auto say = [](bool in, bool removed) { return removed ? "taken out" : in ? "the remove was refused" : "was not added"; };
        char t[400];
        snprintf(t, sizeof(t), "price: %s; item: %s; tag item: %s; still there: price %d, item %d, tag item %d", say(priceIn, price), say(infoIn, info), say(tagIn, tag),
                 itemPriceHas(made) != FALSE, itemInfoHas(made) != FALSE, itemInfoHas(madeTag) != FALSE);
        check("B54 S3c: the made items and the price are taken out again", !left && (price || !priceIn) && (info || !infoIn) && (tag || !tagIn), t);
    };
    infoIn = itemInfoAdd(made, like) != FALSE;
    priceIn = infoIn && itemPriceAdd(made, like) != FALSE;
    const bool there = infoIn && priceIn && itemInfoHas(made) && itemPriceHas(made);
    snprintf(d, sizeof(d), "itemInfoAdd %d, itemPriceAdd %s; known %d, priced %d (ViceHook.log says why an add was refused)", infoIn, !infoIn ? "not tried" : priceIn ? "1" : "0", itemInfoHas(made) != FALSE,
             itemPriceHas(made) != FALSE);
    check("B54 S3c: an item can be made like a worn priced piece, and it is known and priced", there, d);
    if (!there) return takeOut();
    auto valid = [&](uint32_t k) { return vh::invoke<int>(0x77CCC02E92A2AE4Eull, k, 0) & 0xFF; };  // _ITEMDATABASE_IS_KEY_VALID(key, 0)
    check("B54 S3c: the game's own key check says both are valid items and a key nobody made is not", valid(like) == 1 && valid(made) == 1 && valid(0xB54C5003u) == 0, "");

    // Word 0 is the item's own key, from the copied record's second key at +0x10. The game does not write word 9, so that one is 0 for both.
    alignas(16) uint32_t ia[64] = {}, ib[64] = {};
    const int fa = vh::invoke<int>(0x4023EC4D016F5443ull, like, ia, 0) & 0xFF, fb = vh::invoke<int>(0x4023EC4D016F5443ull, made, ib, 0) & 0xFF;  // ITEMDATABASE_FILLOUT_ITEM_INFO(key, struct, 0)
    int diff = 0;
    for (int i = 1; i < 10; i++) diff += ia[i] != ib[i];
    snprintf(d, sizeof(d), "FILLOUT_ITEM_INFO like %d: %s; made %d: %s; kind word (+0x04) %08X/%08X; +0x18 %08X/%08X; %d of words 1 to 9 differ", fa, hexOf(reinterpret_cast<uint8_t*>(ia), 40).c_str(), fb,
             hexOf(reinterpret_cast<uint8_t*>(ib), 40).c_str(), ia[1], ib[1], ia[6], ib[6], diff);
    stInfo("B54 S3c item info", d);
    check("B54 S3c: the item info struct starts with each item's own key, and the made item has the like's words 1 to 9", fa == 1 && fb == 1 && ia[0] == like && ib[0] == made && ia[1] != 0 && diff == 0, d);

    // The tags, on the like when it has some, else on the third made item. One check either way, and a refused add fails it.
    if (!tagLike) logLine("selftest SETUP: B54 S3c: neither the like nor any item of the info table has a tag, so the tags were not tested");
    else {
        const bool own = tagLike == like;
        if (!own) tagIn = itemInfoAdd(madeTag, tagLike) != FALSE;
        const uint32_t tagMade = own ? made : madeTag;
        int both = 0;
        std::string text;
        for (int i = 0; i < tagIs.tags; i++) {
            const int ta = hasTag(tagLike, tagIs.tag[i]), tb = hasTag(tagMade, tagIs.tag[i]);
            both += ta == 1 && tb == 1;
            char h[32];
            snprintf(h, sizeof(h), "%08X %d/%d ", tagIs.tag[i], ta, tb), text += h;
        }
        const int na = hasTag(tagLike, 0xB54C5004u), nb = hasTag(tagMade, 0xB54C5004u);
        snprintf(d, sizeof(d), "%08X made like %08X (%s): its tags (like/made): %sand a tag nothing has %d/%d", tagMade, tagLike, own ? "the like" : tagIn ? "itemInfoAdd 1" : "itemInfoAdd 0, ViceHook.log says why", text.c_str(), na, nb);
        stInfo("B54 S3c tags", d);
        check("B54 S3c: a made item has every tag read from its like's record, and neither has a tag nothing has", (own || tagIn) && both == tagIs.tags && na == 0 && nb == 0, d);
    }

    const uint32_t cnA = vh::invoke<uint32_t>(0x6D2FBEBBFE02252Cull, like, 0), cnB = vh::invoke<uint32_t>(0x6D2FBEBBFE02252Cull, made, 0);  // _ITEMDATABASE_GET_ACQUIRE_COSTS_COUNT(key, 0)
    alignas(16) uint8_t ca[512] = {}, cb[512] = {};
    const int ga = vh::invoke<int>(0x985DA88A988D57C3ull, like, 0, ca, 0, 0) & 0xFF, gb = vh::invoke<int>(0x985DA88A988D57C3ull, made, 0, cb, 0, 0) & 0xFF;  // _ITEMDATABASE_GET_ACQUIRE_COST(key, 0, out, 0, 0)
    snprintf(d, sizeof(d), "costs count like %u, made %u; first cost like %d: %s; made %d: %s", cnA, cnB, ga, hexOf(ca, 0x20).c_str(), gb, hexOf(cb, 0x20).c_str());
    stInfo("B54 S3c costs", d);
    if (cnA == 0 || ga != 1) logLine("selftest SETUP: B54 S3c: the game's own natives give no cost for the like, so the costs were not compared");
    else check("B54 S3c: the made item has as many costs as the like, and the first one starts with the same 12 bytes", cnA == cnB && gb == 1 && memcmp(ca, cb, 12) == 0, d);
    // The rest of the struct is two pointers the native fills per call (at +0x10 and +0x18), so they differ and what they lead to is compared. An entry of the first array is 8 bytes, of the second 4.
    if (cnA != 0 && ga == 1) {
        static constexpr uint32_t kUsed[2] = {8, 4};
        CostArray a[2], b[2];
        int likeRead = 0, madeRead = 0;
        for (int i = 0; i < 2; i++) likeRead += costArrayRaw(ca, 16 + i * 8, kUsed[i], &a[i]), madeRead += costArrayRaw(cb, 16 + i * 8, kUsed[i], &b[i]);
        std::string text;
        bool same = true;
        for (int i = 0; i < 2; i++) {
            char h[120];
            snprintf(h, sizeof(h), "%sarray %d: count %u/%u, entry size %u/%u, ", i ? "; " : "", i + 1, a[i].count, b[i].count, a[i].size, b[i].size), text += h;
            text += "first entries " + hexOf(a[i].entries, std::min<size_t>(std::min(a[i].count, 32u), 4) * kUsed[i]) + "/" + hexOf(b[i].entries, std::min<size_t>(std::min(b[i].count, 32u), 4) * kUsed[i]);
            same &= a[i].count == b[i].count && a[i].size == b[i].size && memcmp(a[i].entries, b[i].entries, sizeof(a[i].entries)) == 0;
        }
        snprintf(d, sizeof(d), "(like/made) %s; arrays read %d/%d of 2", text.c_str(), likeRead, madeRead);
        stInfo("B54 S3c cost entries", d);
        if (likeRead < 2) logLine("selftest SETUP: B54 S3c: a cost array of the like could not be read (the INFO line before this has the counts and sizes), so the entries were not compared");
        else if (a[0].count == 0) logLine("selftest SETUP: B54 S3c: the like's first cost has no entry, so there was nothing to compare");
        else check("B54 S3c: the entries of the made item's first cost can be read and are the like's (the same counts, entry sizes and bytes)", madeRead == 2 && same, d);
    }

    // The slots. The natives take the kind word, which FILLOUT_ITEM_INFO gave for each item. Both words are the same number, so equal counts say little about the made item: CAN_EQUIP takes the item itself and does.
    // The numbers written here are the game's data file's: F454BFE1's kind fits 2 slots, and the wardrobe's kind fits 1 and has 73, one of which every clothing kind fits.
    static constexpr uint32_t kKnownLike = 0xF454BFE1u, kWardrobeKind = 0xA7980DB2u, kKnownSlots[2] = {0x1B69504Du, 0xA94CDCC3u};
    auto fits = [&](uint32_t kind) { return vh::invoke<uint32_t>(0x403064B9D68F2E29ull, kind, 0); };  // _ITEMDATABASE_GET_FITS_SLOT_COUNT(kind, 0)
    auto has = [&](uint32_t kind) { return vh::invoke<uint32_t>(0xA86288EFBB6EAF97ull, kind, 0); };   // _ITEMDATABASE_GET_HAS_SLOT_COUNT(kind, 0)
    auto slotsOf = [&](uint32_t kind, uint32_t n) {
        std::vector<uint32_t> v;
        for (uint32_t i = 0; i < n && i < 32; i++) {
            alignas(16) uint32_t out[16] = {};
            const int ok = vh::invoke<int>(0x9312AD9E88DEF3EBull, kind, i, out, 0) & 0xFF;  // _ITEMDATABASE_GET_FITS_SLOT_INFO(kind, index, out, 0)
            v.push_back(ok == 1 ? out[0] : 0);
        }
        return v;
    };
    auto slotText = [](const std::vector<uint32_t>& v) {
        std::string t;
        char h[16];
        for (uint32_t k : v) snprintf(h, sizeof(h), " %08X", k), t += h;
        return t;
    };
    const uint32_t fitsA = fits(ia[1]), hasA = has(ia[1]), fitsB = fits(ib[1]), hasB = has(ib[1]);
    const std::vector<uint32_t> slotsA = slotsOf(ia[1], fitsA), slotsB = slotsOf(ib[1], fitsB), slotsRaw(likeIs.slot, likeIs.slot + std::min(likeIs.fits, 32));
    const bool knownLike = like == kKnownLike;
    snprintf(d, sizeof(d), "%08X, kind %08X: fits %u and has %u by the natives, slots%s; in the slot table kind %08X, fits %d and has %d, slots%s", like, ia[1], fitsA, hasA, slotText(slotsA).c_str(), likeIs.kind, likeIs.fits,
             likeIs.has, slotText(slotsRaw).c_str());
    check("B54 S3c: the like's kind fits at least one slot, and the slot natives answer what the slot table has for it", likeIs.kind == ia[1] && fitsA >= 1 && fitsA == static_cast<uint32_t>(likeIs.fits) &&
          hasA == static_cast<uint32_t>(likeIs.has) && slotsA == slotsRaw && (!knownLike || (hasA == 0 && slotsA == std::vector<uint32_t>(kKnownSlots, kKnownSlots + 2))), d);
    snprintf(d, sizeof(d), "%08X, kind %08X: fits %u and has %u, slots%s; the like fits %u and has %u, slots%s", made, ib[1], fitsB, hasB, slotText(slotsB).c_str(), fitsA, hasA, slotText(slotsA).c_str());
    check("B54 S3c: the made item's kind fits the like's slots", fitsB >= 1 && fitsB == fitsA && hasB == hasA && slotsB == slotsA, d);
    const uint32_t fitsW = fits(kWardrobeKind), hasW = has(kWardrobeKind), fitsKey = fits(like);
    snprintf(d, sizeof(d), "the wardrobe's kind %08X fits %u and has %u (1 and 73 in the data file); the item key %08X in place of a kind fits %u", kWardrobeKind, fitsW, hasW, like, fitsKey);
    check("B54 S3c: the slot natives give the data file's numbers for the wardrobe's kind, and 0 for an item key", fitsW == 1 && hasW == 73 && fitsKey == 0, d);
    auto canEquip = [&](uint32_t item, uint32_t slot) { return vh::invoke<int>(0xA88BD51A7A9006D3ull, item, kWardrobeKind, slot, 0) & 0xFF; };  // _ITEMDATABASE_CAN_EQUIP_ITEM_ON_CATEGORY(item, holder's kind, slot, 0)
    int yes = 0, differ = 0;
    uint32_t yesSlot = 0;
    std::string equip;
    for (uint32_t k : slotsA) {
        const int a = canEquip(like, k), b = canEquip(made, k);
        if (a == 1) yes++, yesSlot = k;
        differ += a != b;
        char h[32];
        snprintf(h, sizeof(h), "%08X %d/%d ", k, a, b), equip += h;
    }
    const int noA = canEquip(like, 0xB54C5004u), noB = canEquip(made, 0xB54C5004u);
    snprintf(d, sizeof(d), "on the wardrobe's kind (like/made): %sand a slot nothing has %d/%d", equip.c_str(), noA, noB);
    check("B54 S3c: the game lets the made item go in the wardrobe in the one slot the like goes in, and in no other", yes == 1 && differ == 0 && noA == 0 && noB == 0 && (!knownLike || yesSlot == kKnownSlots[1]), d);
    takeOut();
}

// ---- part "rootlift": B38, lifting a whole ped with pedBoneTransformSet. Runs b38rl1 and b38rl2 found that on this game the offset on SKEL_PELVIS (0xDB88) lifts the legs (a foot read rose 0.410 m for 0.4 m) and the
// offset on SKEL_SPINE_ROOT (0x2D31) lifts the upper body (the head read rose 0.412 m), each only its own half, and SKEL_ROOT (0xF936) is refused. So a lift takes both: the part sets +0.4 m on both, and the head
// and a foot must both rise by about that, the player's own coordinates must not move, and clearing gives it all back. Bone tags are by main.h's formula (SKEL_HEAD 0x5226, SKEL_L_FOOT 0xB18E to read).
void selftestRootLift() {
    char d[500];
    std::string why;
    const bool ready = drive::fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    snprintf(d, sizeof(d), "fixture onfoot %s", ready ? "took" : why.c_str());
    stInfo("B38 rootlift move", d);
    pump(2500);
    check("B38 rootlift: pedBoneTransformSet is known on this build", getHookFeature("pedBoneTransformSet") == 1, "");
    constexpr int kHead = 0x5226, kFoot = 0xB18E, kPelvis = 0xDB88, kSpineRoot = 0x2D31, kRoot = 0xF936;
    const Vector3 e0 = ENTITY::GET_ENTITY_COORDS(me(), FALSE), h0 = boneAt(kHead), f0 = boneAt(kFoot);
    snprintf(d, sizeof(d), "before: entity z %.3f, head z %.3f, foot z %.3f", e0.z, h0.z, f0.z);
    stInfo("B38 rootlift before", d);
    check("B38 rootlift: the head and the foot read a height (a bone tag that exists)", h0.z != 0.f && f0.z != 0.f && h0.z > f0.z + 1.f, d);
    const BOOL rootOk = pedBoneTransformSet(me(), kRoot, 0, 0, 0.4f, 1, 1, 1);
    check("B38 rootlift: SKEL_ROOT is refused (it is not a bone this call can move)", rootOk == FALSE, "");
    const BOOL a = pedBoneTransformSet(me(), kPelvis, 0, 0, 0.4f, 1, 1, 1), b = pedBoneTransformSet(me(), kSpineRoot, 0, 0, 0.4f, 1, 1, 1);
    pump(1500);
    const Vector3 e1 = ENTITY::GET_ENTITY_COORDS(me(), FALSE), h1 = boneAt(kHead), f1 = boneAt(kFoot);
    snprintf(d, sizeof(d), "pelvis set %d and spine root set %d, +0.4 m each: entity z %+.3f, head z %+.3f, foot z %+.3f (change from before)", a, b, e1.z - e0.z, h1.z - h0.z, f1.z - f0.z);
    stInfo("B38 rootlift lifted", d);
    check("B38 rootlift: the pelvis and the spine root both take the offset", a == TRUE && b == TRUE, d);
    check("B38 rootlift: the head and the foot both rise by about 0.4 m with both set (0.3 to 0.5)", h1.z - h0.z > 0.3f && h1.z - h0.z < 0.5f && f1.z - f0.z > 0.3f && f1.z - f0.z < 0.5f, d);
    check("B38 rootlift: the player's own coordinates do not move (the entity and its collision stay)", std::fabs(e1.z - e0.z) < 0.05f, d);
    pedBoneTransformClear(me(), kPelvis);
    pedBoneTransformClear(me(), kSpineRoot);
    pump(1500);
    const Vector3 h2 = boneAt(kHead), f2 = boneAt(kFoot);
    snprintf(d, sizeof(d), "after both are cleared: head z %+.3f, foot z %+.3f from before", h2.z - h0.z, f2.z - f0.z);
    stInfo("B38 rootlift cleared", d);
    check("B38 rootlift: clearing gives the body back (the head and the foot within 0.05 m of before)", std::fabs(h2.z - h0.z) < 0.05f && std::fabs(f2.z - f0.z) < 0.05f, d);
}

// ---- part "bonexform": B38, a bone's position and scale (pedBoneTransformSet, pedBoneTransformClear) on W9's pose hook. First the
// B45 check that nothing is hooked before a plugin sets a bone: the pose pass doesn't start with a jump and its call of the pose fetch is
// the game's own (this boot has set no bone yet: a part runs alone). Then, with the player's left arm as in part bone: the forearm moved
// 0.12 m (pairs given back and moved, three frames apart: the forearm and the hand under it each move about that much), the upper arm
// scaled 2 (the shoulder-to-elbow distance doubles, pairs again), a turn and a transform on one bone each given back alone, the turn
// still working (the elbow's angle, as part bone), refusals, a ped deleted while its bone is set, and the given-back arm reads as it
// did. Pictures from the one camera: before, scaled, moved and back (tests/shots/bonexform-*.json). With ViceLua.asi and
// scripts\\vh-fields beside it, the same calls from Lua ("vhfields.bonexform").
static float dist3(Vector3 a, Vector3 b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
static float middleOf(std::vector<float> v) {
    std::sort(v.begin(), v.end());
    return (v[3] + v[4]) / 2;
}
void selftestBoneXform() {
    char d[900];
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    uint8_t pass0[8] = {}, call0[5] = {};
    const bool read = base && memRead(base + 0x4DA5740, pass0, sizeof(pass0)) && memRead(base + 0x4DA5740 + 0x251, call0, sizeof(call0));
    int32_t rel0 = 0;
    memcpy(&rel0, call0 + 1, 4);
    const bool own = read && call0[0] == 0xE8 && base + 0x4DA5740 + 0x251 + 5 + rel0 == base + 0x4DA5A80;
    const bool jump = read && (pass0[0] == 0xE9 || (pass0[0] == 0xFF && pass0[1] == 0x25));
    snprintf(d, sizeof(d), "pass starts %02X %02X %02X %02X; the fetch call %02X goes to game+0x%llX (the game's own fetch is game+0x4DA5A80)", pass0[0], pass0[1], pass0[2], pass0[3],
             call0[0], read ? static_cast<unsigned long long>(base + 0x4DA5740 + 0x251 + 5 + rel0 - base) : 0ull);
    check("B45: before any bone is set the game's pose code is as the game has it (no jump at the pass, its call of the fetch is the game's own)", read && own && !jump, d);
    check("B38: getHookFeature has pedBoneTransformSet", getHookFeature("pedBoneTransformSet") == 1, "getHookFeature");
    Ped p = me();
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    pump(1000);
    const int cam = boneCamera();
    const bool noBone = pedBoneTransformSet(p, 0x1234, 0, 0, 0, 1, 1, 1) == TRUE;
    const bool tooFar = pedBoneTransformSet(p, kForearm, 1.5f, 0, 0, 1, 1, 1) == TRUE, big = pedBoneTransformSet(p, kForearm, 0, 0, 0, 5.f, 1, 1) == TRUE,
               tiny = pedBoneTransformSet(p, kForearm, 0, 0, 0, 1, 0.01f, 1) == TRUE, nan = pedBoneTransformSet(p, kForearm, std::nanf(""), 0, 0, 1, 1, 1) == TRUE;
    snprintf(d, sizeof(d), "a bone the ped hasn't %d, an offset of 1.5 m %d, a scale of 5 %d, of 0.01 %d, not a number %d", noBone, tooFar, big, tiny, nan);
    check("B38: pedBoneTransformSet refuses a bone the ped hasn't and a value out of range", !noBone && !tooFar && !big && !tiny && !nan, d);

    // the forearm moved 0.12 m: the forearm and the hand under it
    std::vector<float> fore, hand;
    for (int i = 0; i < 8; i++) {
        pedBoneTransformClear(p, kForearm);
        for (int f = 0; f < 3; f++) WAIT(0);
        const Vector3 f0 = boneAt(kForearm), h0 = boneAt(kHand);
        pedBoneTransformSet(p, kForearm, 0.12f, 0.f, 0.f, 1.f, 1.f, 1.f);
        for (int f = 0; f < 3; f++) WAIT(0);
        fore.push_back(dist3(f0, boneAt(kForearm))), hand.push_back(dist3(h0, boneAt(kHand)));
    }
    const float mf = middleOf(fore), mh = middleOf(hand);
    snprintf(d, sizeof(d), "moved 0.12 m: the forearm moved %.3f m and the hand under it %.3f m (middle of eight pairs)", mf, mh);
    check("B38: a bone's position offset moves the bone by it and the bones under it follow (0.07 to 0.18 m)", mf > 0.07f && mf < 0.18f && mh > 0.07f && mh < 0.2f, d);
    pedBoneTransformClear(p, kForearm);

    // the upper arm scaled 2: the shoulder-to-elbow distance
    std::vector<float> ratio;
    for (int i = 0; i < 8; i++) {
        pedBoneTransformClear(p, kUpperArm);
        for (int f = 0; f < 3; f++) WAIT(0);
        const float d0 = dist3(boneAt(kUpperArm), boneAt(kForearm));
        pedBoneTransformSet(p, kUpperArm, 0.f, 0.f, 0.f, 2.f, 2.f, 2.f);
        for (int f = 0; f < 3; f++) WAIT(0);
        ratio.push_back(d0 > 0 ? dist3(boneAt(kUpperArm), boneAt(kForearm)) / d0 : 0.f);
    }
    const float mr = middleOf(ratio);
    snprintf(d, sizeof(d), "upper arm scaled 2: the shoulder-to-elbow distance times %.2f (middle of eight pairs)", mr);
    check("B38: a bone's scale scales what is under it (the elbow's distance from the shoulder over 1.5 times with a scale of 2)", mr > 1.5f && mr < 2.6f, d);

    // pictures: given back, scaled, moved, given back
    pedBoneTransformClear(p, kUpperArm);
    pump(1000);
    shot("bonexform-before");
    pedBoneTransformSet(p, kUpperArm, 0.f, 0.f, 0.f, 2.f, 2.f, 2.f);
    pump(1000);
    shot("bonexform-scaled");
    pedBoneTransformClear(p, kUpperArm);
    pedBoneTransformSet(p, kForearm, 0.12f, 0.f, 0.f, 1.f, 1.f, 1.f);
    pump(1000);
    shot("bonexform-moved");
    pedBoneTransformClear(p, 0);
    pump(1000);
    shot("bonexform-back");

    // a turn and a transform on one bone, each given back alone
    std::string said;
    const float plus = turnPairs(80.f, &said), minus = turnPairs(-80.f, &said);
    const float z = plus >= minus ? 80.f : -80.f;
    pedBoneRotationClear(p, 0);
    for (int f = 0; f < 3; f++) WAIT(0);
    const float a0 = elbowAngle();
    const Vector3 f0 = boneAt(kForearm);
    pedBoneRotationSet(p, kForearm, 0.f, 0.f, z);
    pedBoneTransformSet(p, kForearm, 0.12f, 0.f, 0.f, 1.f, 1.f, 1.f);
    for (int f = 0; f < 3; f++) WAIT(0);
    const float a1 = elbowAngle();
    const Vector3 f1 = boneAt(kForearm);
    pedBoneTransformClear(p, kForearm);
    for (int f = 0; f < 3; f++) WAIT(0);
    const float a2 = elbowAngle();
    const Vector3 f2 = boneAt(kForearm);
    pedBoneRotationClear(p, kForearm);
    for (int f = 0; f < 3; f++) WAIT(0);
    const float a3 = elbowAngle();
    snprintf(d, sizeof(d), "the turn alone moves the elbow by %.0f degrees (middle of eight pairs: %.0f for +80, %.0f for -80); elbow angle: given back %.0f, turned and moved %.0f, transform given back %.0f, all given back %.0f; the forearm "
             "moved %.3f m by the transform and %.3f m when it was given back", std::max(plus, minus), plus, minus, a0, a1, a2, a3, dist3(f0, f1), dist3(f1, f2));
    check("B38: the turn still works, and a turn and a transform on one bone are given back one at a time (the turn stays when the transform goes, and the other way)",
          std::max(plus, minus) > 30.f && fabsf(a2 - a0) > 30.f && dist3(f1, f2) > 0.07f && fabsf(a3 - a0) < 15.f, d);

    // a ped deleted while its bone is set, then the player's again
    const SpawnModel* m = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    Entity ped = m ? spawnModel(SPAWN_PED, *m) : Entity{};
    const bool spawned = ped.valid();  // DELETE_ENTITY clears the handle it is given
    bool onPed = false;
    if (spawned) {
        pump(2500);
        onPed = pedBoneTransformSet(ped, kForearm, 0.1f, 0.f, 0.f, 1.5f, 1.5f, 1.5f) == TRUE;
        pump(500);
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&ped));
        pump(1000);
    }
    const bool again = pedBoneTransformSet(p, kForearm, 0.05f, 0.f, 0.f, 1.f, 1.f, 1.f) == TRUE;
    pedBoneTransformClear(p, 0);
    pump(500);
    snprintf(d, sizeof(d), "a spawned ped %d, its bone set %d, then deleted (its handle is %d now); the player's bone set again %d", spawned, onPed, ped.valid(), again);
    check("B38: a ped deleted while its bone is changed leaves the hook working", spawned && onPed && again, d);
    boneCameraOff(cam);

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.xready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.bonexform", "{}");
    const bool done = luaEvent("vhfields.xready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod set and gave back a bone's transform under ViceLua (scripts\\vh-fields)", done && checks == 1, d);
}

// ---- part "boneperf": N22, what bones that stay turned cost. The perf log's line for 10 s with no bone set, then for 10 s with four bones of
// the player held turned: ViceHook's VirtualQuery calls a frame may not grow by one. Before N22 each bone took at least two a frame,
// so four took eight. Since B91 a ped's skeleton is looked up once a frame, whatever the number of bones. Five reads of fresh memory must show in the line between the two, or the counter counts nothing here.
// Takes about 45 s. Nothing else may run in the game's mods folder that turns bones.
struct PerfLine { double calls = -1, most = -1; long frames = 0, with = 0; std::string text; };
static PerfLine nextPerfLine() {  // the next whole "perf: game thread" line, up to 25 s away
    const char* key = "perf: game thread";
    auto count = [&](const std::string& log, size_t* last) {
        int n = 0;
        for (size_t at = log.find(key); at != std::string::npos; at = log.find(key, at + 1))
            if (log.find('\n', at) != std::string::npos) n++, *last = at;
        return n;
    };
    size_t at = 0;
    const int had = count(logSinceLoad(), &at);
    PerfLine p;
    for (int i = 0; i < 50; i++) {
        pump(500);
        const std::string log = logSinceLoad();
        if (count(log, &at) <= had) continue;
        p.text = log.substr(at, log.find('\n', at) - at);
        const size_t f = p.text.find(" s, "), q = p.text.find("VirtualQuery ");
        if (f != std::string::npos) p.frames = atol(p.text.c_str() + f + 4);
        if (q != std::string::npos) sscanf_s(p.text.c_str() + q, "VirtualQuery %lf calls, in %ld frames, most %lf", &p.calls, &p.with, &p.most);
        break;
    }
    return p;
}
void selftestBonePerf() {
    char d[900];
    Ped p = me();
    const bool iniOn = logSinceLoad(true).find("perf: on (ViceHook.ini") != std::string::npos;  // then it stays on after the part
    pedBoneTransformClear(p, 0), pedBoneRotationClear(p, 0);
    setPerfLog(TRUE);
    nextPerfLine();  // may have started before the bones were given back
    const PerfLine idle = nextPerfLine();
    auto turn = [&] {
        int n = 0;
        for (int bone : {kUpperArm, kForearm, kHand}) n += pedBoneRotationSet(p, bone, 0.f, 0.f, 10.f) == TRUE;
        return n + (pedBoneRotationSet(p, 0xDB88, 0.f, 0.f, 5.f) == TRUE);  // SKEL_PELVIS
    };
    const int set = turn();
    int fresh = 0;  // pages nothing has touched: a read of each takes one VirtualQuery call
    if (uint8_t* mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, 5 * 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))) {
        uint64_t v = 0;
        for (int i = 0; i < 5; i++) fresh += memRead(mem + i * 4096, &v, sizeof(v)) == TRUE;
        VirtualFree(mem, 0, MEM_RELEASE);
    }
    const PerfLine between = nextPerfLine();  // partly from before the bones were set: only the five reads are looked for
    const PerfLine held = nextPerfLine();
    const bool same = me() == p;
    const int still = same ? turn() : 0;  // the bones could be turned to the end
    pedBoneRotationClear(p, 0);
    if (!iniOn) setPerfLog(FALSE);
    snprintf(d, sizeof(d), "%d of 4 bones set, %d at the end, the player's ped is %s; %ld frames with no bone, %ld with four; with no bone: %.400s", set, still,
             same ? "the same" : "another one", idle.frames, held.frames, idle.text.c_str());
    if (set != 4 || still != 4 || idle.frames < 100 || held.frames < 100)
        return setupMiss("boneperf: it needs four bones held on the same ped and two perf lines with 100 frames or more", d);
    snprintf(d, sizeof(d), "%d of 5 pages read, %.0f calls in that line: %.400s", fresh, between.calls, between.text.c_str());
    check("N22: the perf line counts VirtualQuery calls (five reads of fresh memory)", fresh == 5 && between.calls >= 5, d);
    stInfo("N22 idle", idle.text.c_str());
    stInfo("N22 four bones held", held.text.c_str());
    const double a = idle.calls / static_cast<double>(idle.frames), b = held.calls / static_cast<double>(held.frames);
    snprintf(d, sizeof(d), "no bone: %.0f calls in %ld frames (%.3f a frame, in %ld of them, most %.0f); four bones: %.0f in %ld (%.3f a frame, in %ld, most %.0f)",
             idle.calls, idle.frames, a, idle.with, idle.most, held.calls, held.frames, b, held.with, held.most);
    check("N22: four bones held turned add less than one VirtualQuery call a frame", idle.calls >= 0 && held.calls >= 0 && b < a + 1, d);
}

// ---- part "limits": B91, many bones in one call, the label table's size, and the switches [phone] tiles and [text] labels.
// On foot, with no ViceMenu.asi and no ViceLua.asi (their labels would count too). First with both keys on, which is the control:
// 20 of the player's bones and one that doesn't exist in one pedBonesSet call (the left elbow turns and the upper arm doubles, eight
// pairs as in parts bone and bonexform), the bone table filled with changes that change nothing until it refuses, and labels until the
// 897th is refused, the last one read back with textLabelGet. Times go to the log as INFO: a look-up with no, one and all labels, a pose
// pass with none and all bones. Then the part writes tiles=0 to ViceHook.ini and reloads the plugins, then labels=0 in its place, then
// neither, and asks for a tile and a label each time. ViceHookTest.limits beside the plugin says where it is and what the keys were
// (with the game's process id: one left by an earlier game only gives the keys back). It reloads by itself, no run script is needed.
namespace limitspart {
constexpr int kBonesMost = 512, kLabelsMost = 896;  // 1,024 labels, 128 of them kept for ViceHook's own
constexpr uint32_t kTile = 0x56485401, kFirstLabel = 0x56480000;
const char kOurs[] = "VICEHOOK LAST LABEL";
struct Keep {
    int phase = 0;
    std::string tiles, labels;  // the keys as they were, empty: not in the file
    std::string stock;          // the game's own text of the pause list's Settings row
};
void setup(const std::string& why) { logLine(("selftest SETUP: limits: " + why).c_str()); }
std::wstring markerPath() { return besideMe(L"ViceHookTest.limits"); }
std::string keyText(const wchar_t* section, const wchar_t* name) {
    wchar_t w[64] = L"";
    GetPrivateProfileStringW(section, name, L"", w, 64, besideMe(L"ViceHook.ini").c_str());
    return narrow(w);
}
bool keySet(const wchar_t* section, const wchar_t* name, const std::string& value) {  // empty: the key is taken out
    const std::wstring ini = besideMe(L"ViceHook.ini"), w(value.begin(), value.end());
    WritePrivateProfileStringW(section, name, value.empty() ? nullptr : w.c_str(), ini.c_str());
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.c_str());
    return keyText(section, name) == value;
}
bool keysSet(const std::string& tiles, const std::string& labels) {
    const bool a = keySet(L"phone", L"tiles", tiles), b = keySet(L"text", L"labels", labels);
    return a && b;
}
bool keepRead(Keep* k, bool* thisGame) {
    bool ok = false;
    std::istringstream in(readFileText(markerPath(), &ok));
    std::string pid, phase;
    if (!ok || !std::getline(in, pid) || !std::getline(in, phase) || !std::getline(in, k->tiles) || !std::getline(in, k->labels)) return false;
    std::getline(in, k->stock);
    k->phase = atoi(phase.c_str());
    *thisGame = pid == std::to_string(GetCurrentProcessId());
    return true;
}
// The keys written, then the plugins reloaded into PHASE. It only comes back when that didn't work: the keys are as they were then.
void reloadInto(Keep k, int phase, const std::string& tiles, const std::string& labels) {
    k.phase = phase;
    std::string why = "ViceHookTest.limits can't be written";
    if (FILE* f = _wfopen(markerPath().c_str(), L"wb")) {
        fprintf(f, "%lu\n%d\n%s\n%s\n%s\n", GetCurrentProcessId(), k.phase, k.tiles.c_str(), k.labels.c_str(), k.stock.c_str());
        fclose(f);
        why = "ViceHook.ini can't be written";
        if (keysSet(tiles, labels)) {
            char d[200];
            snprintf(d, sizeof(d), "selftest: limits: reloading the plugins for step %d ([phone] tiles=%s, [text] labels=%s)", phase,
                     tiles.empty() ? "(none)" : tiles.c_str(), labels.empty() ? "(none)" : labels.c_str());
            logLine(d);
            carryOverReload();
            requestPluginReload();  // this instance goes; the next one goes on in selftestLimits
            pump(60000);
            g_stCarry = false;
            why = "the plugins didn't reload within 60 s";
        }
    }
    keysSet(k.tiles, k.labels);
    DeleteFileW(markerPath().c_str());
    setup(why + "; the switches were not tested further");
}
std::string logFrom(const char* mark) {  // the log after the last line with MARK
    const std::string log = logSinceLoad(true);
    const size_t at = log.rfind(mark);
    return at == std::string::npos ? std::string() : log.substr(at);
}
std::string labelText(uint32_t label) {
    char t[600] = "";
    textLabelGet(label, t, sizeof(t));
    return t;
}

// A tile and a label asked for, and what getHookFeature says of each.
struct Answers {
    bool tile, label;
    int tileFeature, labelFeature;
    std::string text;
};
Answers ask(std::string* said) {
    Answers a{};
    a.tile = phoneAppAdd(kTile, 0x7F76BAFA77B67264ull) != FALSE;  // the game's placeholder icon
    a.label = textLabelSet(kSettingsLabel, kOurs) != FALSE;
    a.text = labelText(kSettingsLabel);
    a.tileFeature = getHookFeature("phoneAppAdd"), a.labelFeature = getHookFeature("textLabelSet");
    char d[900];
    snprintf(d, sizeof(d), "phoneAppAdd %d (getHookFeature %d), textLabelSet %d (getHookFeature %d), the Settings row reads '%s'", a.tile, a.tileFeature,
             a.label, a.labelFeature, a.text.c_str());
    *said = d;
    return a;
}

// The tags PED has a bone for, 1 to 0xFFFF, and in NONE one it hasn't.
std::vector<int> tagsOf(Ped ped, int* none = nullptr) {
    std::vector<int> tags;
    for (int tag = 1; tag <= 0xFFFF; tag++) {
        if (PED::GET_PED_BONE_INDEX(ped, tag) >= 0) tags.push_back(tag);
        else if (none) *none = tag;
        if (tag % 4096 == 0) WAIT(0);
    }
    return tags;
}
VhBonePose entry(int tag, int flags) {  // a transform that changes nothing, unless the caller writes another one
    VhBonePose b{};
    b.tag = tag, b.flags = flags;
    b.scale[0] = b.scale[1] = b.scale[2] = 1.f;
    b.result = -1;
    return b;
}
int setAll(Ped ped, std::vector<VhBonePose>& list) { return pedBonesSet(ped, list.data(), static_cast<int>(list.size()), sizeof(VhBonePose)); }
// ViceHook's own line on the pose pass, the second one with COUNT bones set: the first can hold passes from before.
std::string passLine(int count) {
    char mark[80], want[80];
    snprintf(mark, sizeof(mark), "selftest: limits: timing the pose pass with %d bones", count);
    snprintf(want, sizeof(want), "bone poses: %d bones set;", count);
    logLine(mark);
    for (ULONGLONG end = GetTickCount64() + 35000; GetTickCount64() < end;) {
        pump(1000);
        const std::string log = logFrom(mark);
        const size_t one = log.find(want), two = one == std::string::npos ? one : log.find(want, one + 1);
        if (two != std::string::npos) return log.substr(two, log.find_first_of("\r\n", two) - two);
    }
    return "no line within 35 s";
}

void bones() {
    char d[900];
    Ped p = me();
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    pump(1000);
    int none = 0;
    const std::vector<int> tags = tagsOf(p, &none);
    auto has = [&](int tag) { return std::find(tags.begin(), tags.end(), tag) != tags.end(); };
    if (tags.size() < 20 || !none || !has(kUpperArm) || !has(kForearm) || !has(kHand)) {
        snprintf(d, sizeof(d), "the player's ped answers for %zu bones, and 20 with the left arm's are needed; the bones were not tested", tags.size());
        return setup(d);
    }

    // 20 bones and one that doesn't exist, in one call
    std::string said;
    const float plus = turnPairs(80.f, &said), minus = turnPairs(-80.f, &said);
    pedBoneRotationClear(p, 0);
    std::vector<VhBonePose> list{entry(kForearm, VH_BONE_ROTATION), entry(none, VH_BONE_TRANSFORM), entry(kUpperArm, VH_BONE_TRANSFORM)};
    list[0].rot[2] = plus >= minus ? 80.f : -80.f;
    for (float& s : list[2].scale) s = 2.f;
    for (size_t i = 0; i < tags.size() && list.size() < 21; i++)
        if (tags[i] != kForearm && tags[i] != kUpperArm && tags[i] != kHand) list.push_back(entry(tags[i], VH_BONE_TRANSFORM));
    std::vector<float> turned, longer;
    bool counts = list.size() == 21;
    int got = 0;
    double ms = 0;
    float angle0 = 0, long0 = 0;
    for (int i = 0; i < 8; i++) {
        pedBoneRotationClear(p, 0), pedBoneTransformClear(p, 0);
        poseShown();
        angle0 = elbowAngle(), long0 = dist3(boneAt(kUpperArm), boneAt(kForearm));
        LARGE_INTEGER t;
        QueryPerformanceCounter(&t);
        got = setAll(p, list);
        ms = msSince(t);
        for (size_t k = 0; k < list.size(); k++) counts = counts && list[k].result == (k == 1 ? 0 : 1);
        counts = counts && got == 20;
        poseShown();
        turned.push_back(fabsf(elbowAngle() - angle0));
        longer.push_back(long0 > 0 ? dist3(boneAt(kUpperArm), boneAt(kForearm)) / long0 : 0.f);
    }
    snprintf(d, sizeof(d), "%zu entries, the last call gave %d in %.3f ms; the entry for tag 0x%X, which the ped hasn't, got %d", list.size(), got, ms, none, list[1].result);
    check("B91: pedBonesSet does 20 bones in one call and marks the one that doesn't exist", counts, d);
    const float mt = middleOf(turned), ml = middleOf(longer);
    snprintf(d, sizeof(d), "the elbow turned %.0f degrees, the shoulder-to-elbow distance times %.2f (middle of eight pairs)", mt, ml);
    check("B91: the bones of one call show in the game (the elbow over 30 degrees, the upper arm 1.5 to 2.6 times as long)", mt > 30.f && ml > 1.5f && ml < 2.6f, d);

    std::vector<VhBonePose> off = list;
    off.erase(off.begin() + 1);
    for (VhBonePose& b : off) b.flags = VH_BONE_CLEAR;
    const int cleared = setAll(p, off);
    poseShown();
    const float angle1 = elbowAngle(), long1 = dist3(boneAt(kUpperArm), boneAt(kForearm));
    snprintf(d, sizeof(d), "%d cleared; elbow angle %.0f before and %.0f after, shoulder to elbow %.3f m and %.3f m", cleared, angle0, angle1, long0, long1);
    check("B91: VH_BONE_CLEAR in a list gives the bones back", cleared == 20 && fabsf(angle1 - angle0) < 15.f && fabsf(long1 - long0) < 0.2f * long0, d);

    setPerfLog(TRUE);
    stInfo("B91 pose pass, no bone set", passLine(0).c_str());

    // the table filled, on the player and as many peds as it takes, then one bone more
    const SpawnModel* m = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    std::vector<Entity> peds;
    auto another = [&] {
        Entity e = m ? spawnModel(SPAWN_PED, *m) : Entity{};
        if (e.valid()) peds.push_back(e), pump(2500);
        return e;
    };
    auto fill = [](Ped ped, const std::vector<int>& of) {
        std::vector<VhBonePose> all;
        for (int tag : of) all.push_back(entry(tag, VH_BONE_TRANSFORM));
        return all.empty() ? 0 : setAll(ped, all);
    };
    int made = fill(p, tags), onPlayer = made;
    while (made < kBonesMost && peds.size() < 8) {
        const Entity e = another();
        if (!e.valid()) break;
        made += std::max(0, fill(e, tagsOf(e)));
    }
    const size_t filled = peds.size();
    const Entity last = made == kBonesMost ? another() : Entity{};
    if (made < kBonesMost || !last.valid()) {
        snprintf(d, sizeof(d), "%d bones set, %d of them the player's, with %zu peds made; the full table was not tested", made, onPlayer, peds.size());
        setup(d);
    } else {
        std::vector<VhBonePose> one{entry(kForearm, VH_BONE_TRANSFORM)};
        const bool lastHas = PED::GET_PED_BONE_INDEX(last, kForearm) >= 0;
        const int more = setAll(last, one);
        const bool logged = logSinceLoad().find("pedBonesSet: 512 bones are changed already") != std::string::npos;
        snprintf(d, sizeof(d), "%d set, %d of them the player's and the rest on %zu peds; one more on another ped gave %d (it has that bone: %d), ViceHook.log says so: %d", made,
                 onPlayer, filled, more, lastHas, logged);
        check("B91: 512 bones fit and the next one is refused, with a line in the log", made == kBonesMost && lastHas && more == 0 && one[0].result == 0 && logged, d);
        stInfo("B91 pose pass, all bones set", passLine(kBonesMost).c_str());
        if (filled) {  // peds deleted with their bones still set: the places are free again
            for (size_t i = 0; i < filled; i++) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&peds[i]));
            pump(1000);
            const int again = setAll(last, one);
            snprintf(d, sizeof(d), "%zu peds deleted, the bone that was refused before gave %d", filled, again);
            check("B91: the bones of a ped that is gone make room for others", again == 1, d);
        } else {
            setup("the player's bones filled the table alone; the bones of a ped that is gone were not tested");
        }
    }
    setPerfLog(GetPrivateProfileIntW(L"debug", L"perf_log", 0, besideMe(L"ViceHook.ini").c_str()) != 0);  // as the ini has it
    pedBoneTransformClear(p, 0);
    for (Entity& e : peds)
        if (e.valid()) pedBoneTransformClear(e, 0), ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&e));
    pump(500);
}

// One textLabelGet in microseconds: the best of five rounds of 2,000.
double lookUp(uint32_t label) {
    char t[600];
    double best = 1e9;
    for (int round = 0; round < 5; round++) {
        LARGE_INTEGER a;
        QueryPerformanceCounter(&a);
        for (int i = 0; i < 2000; i++) textLabelGet(label, t, sizeof(t));
        best = std::min(best, msSince(a) / 2.0);
        WAIT(0);
    }
    return best;
}
void labels(const std::string& stock) {
    char d[900], t[64];
    const double before = lookUp(kSettingsLabel);
    textLabelSet(kFirstLabel, "one");
    const double one = lookUp(kSettingsLabel);
    textLabelClear(kFirstLabel);
    const double empty = lookUp(kSettingsLabel);
    int n = 0;
    for (; n <= 1024; n++) {
        snprintf(t, sizeof(t), "label %d", n);
        if (!textLabelSet(kFirstLabel + n, t)) break;
    }
    // the first one gives its place to the Settings row, so that is the last one in
    textLabelClear(kFirstLabel);
    const bool last = textLabelSet(kSettingsLabel, kOurs) != FALSE;
    const std::string read = labelText(kSettingsLabel), other = labelText(kFirstLabel + 1);
    const bool more = textLabelSet(kFirstLabel, "one more") != FALSE;
    const bool logged = logSinceLoad().find("text labels: full, label") != std::string::npos;
    snprintf(d, sizeof(d), "%d taken; the last one, on the Settings row, %d and reads '%s'; the second one reads '%s'; one more %d; ViceHook.log says so: %d", n, last, read.c_str(),
             other.c_str(), more, logged);
    check("B91: a plugin gets 896 labels, the last one shows, and the next is refused with a line in the log",
          n == kLabelsMost && last && read == kOurs && other == "label 1" && !more && logged, d);
    const double found = lookUp(kSettingsLabel);
    textLabelClear(kSettingsLabel);
    const std::string back = labelText(kSettingsLabel);
    check("B91: clearing it gives the game's own text back", back == stock, back.c_str());
    const double full = lookUp(kSettingsLabel);
    // a label whose low 12 bits are the row's own: the short way out doesn't work then, and every look-up of the row goes through the table
    const uint32_t alike = kFirstLabel | (kSettingsLabel & 0xFFF);
    textLabelSet(alike, "alike");
    const double walk = lookUp(kSettingsLabel);
    textLabelClear(alike);
    snprintf(d, sizeof(d), "microseconds a textLabelGet of the Settings row: %.3f before the first label, %.3f with none, %.3f with 1, %.3f with %d, %.3f with one alike among them, %.3f when the row has "
             "a label", before, empty, one, full, n - 1, walk, found);
    stInfo("B91 label look-ups", d);
}
}  // namespace limitspart

int spriteOutdoors();
void selftestLimits() {
    using namespace limitspart;
    if (lacks("pedBonesSet")) return check("B91: this ViceHook has pedBonesSet", false, "an older ViceHook.dll");
    Keep k;
    bool thisGame = false;
    std::string said;
    if (keepRead(&k, &thisGame) && !thisGame) {
        logLine("selftest: limits: an earlier game ended in this part; its keys go back in ViceHook.ini");
        const bool back = keysSet(k.tiles, k.labels);
        DeleteFileW(markerPath().c_str());
        return setup(back ? "ViceHook.ini is as it was before that game; start the part again in a new one" : "ViceHook.ini can't be written");
    }
    if (!k.phase) {
        k.tiles = keyText(L"phone", L"tiles"), k.labels = keyText(L"text", L"labels");
        if (GetPrivateProfileIntW(L"phone", L"tiles", 1, besideMe(L"ViceHook.ini").c_str()) == 0 || GetPrivateProfileIntW(L"text", L"labels", 1, besideMe(L"ViceHook.ini").c_str()) == 0)
            return setup("[phone] tiles or [text] labels is 0 in ViceHook.ini already; nothing was tested");
        if (GetModuleHandleW(L"ViceMenu.asi") || GetModuleHandleW(L"ViceLua.asi")) return setup("ViceMenu.asi or ViceLua.asi is loaded, and its labels count too; nothing was tested");
        if (PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE)) {  // a save can start in one: to the spot outdoors, on foot
            const int moves = spriteOutdoors();
            if (PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE), pump(1000);  // it was near that spot already
            const BOOL still = PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE);
            char d[100];
            snprintf(d, sizeof(d), "%d moves, in a vehicle after it: %d", moves, (int)still);
            stInfo("B91: the player was in a vehicle", d);
            if (still) return setup("the player did not get out of the vehicle; nothing was tested");
        }
        for (const char* call : {"pedBonesSet", "textLabelSet", "phoneAppAdd"})
            if (getHookFeature(call) != 1) return setup(std::string("getHookFeature(\"") + call + "\") isn't 1 on this build; nothing was tested");
        k.stock = labelText(kSettingsLabel);
        if (k.stock.empty()) return setup("the pause list's Settings row has no text; nothing was tested");
        bones();
        labels(k.stock);
        const Answers a = ask(&said);
        check("B91: with both switches on a tile and a label are taken (the control)", a.tile && a.tileFeature == 1 && a.label && a.labelFeature == 1 && a.text == kOurs, said.c_str());
        if (!a.tile || !a.label) return setup("the switches were not tested, as the control failed");
        return reloadInto(k, 1, "0", k.labels);
    }
    const std::string log = logFrom("selftest: limits: reloading the plugins for step");
    if (k.phase == 1) {
        const std::string text = labelText(kSettingsLabel);
        check("B91: a plugin reload takes all its labels out (the Settings row has the game's text)", text == k.stock, text.c_str());
        const Answers a = ask(&said);
        const bool logged = logFrom("selftest: limits: reloading the plugins for step").find("phone: tiles from plugins are off") != std::string::npos;
        said += logged ? "; ViceHook.log says tiles are off" : "; ViceHook.log doesn't say tiles are off";
        check("B91: [phone] tiles=0 refuses a tile, and a label still works", !a.tile && a.tileFeature == 0 && a.label && a.labelFeature == 1 && a.text == kOurs && logged, said.c_str());
        return reloadInto(k, 2, k.tiles, "0");
    }
    if (k.phase == 2) {
        const Answers a = ask(&said);
        const bool logged = log.find("text labels: off") != std::string::npos;
        said += logged ? "; ViceHook.log says labels are off" : "; ViceHook.log doesn't say labels are off";
        check("B91: [text] labels=0 refuses a label, and a tile still works", !a.label && a.labelFeature == 0 && a.text == k.stock && a.tile && a.tileFeature == 1 && logged, said.c_str());
        return reloadInto(k, 3, k.tiles, k.labels);
    }
    DeleteFileW(markerPath().c_str());
    const Answers a = ask(&said);
    check("B91: with the keys as they were a reload brings both back", a.tile && a.tileFeature == 1 && a.label && a.labelFeature == 1 && a.text == kOurs, said.c_str());
    textLabelClear(kSettingsLabel);
    phoneAppRemove(kTile);
}

// ---- part "camview": B38, the on-foot camera's view mode (cameraViewMode, cameraViewModeSet). B45 first: nothing has touched the game's
// camera call (it is the game's own E8 to the view switch) and ViceHook.log has no "camera view mode:" line, as nothing has asked. Then the
// refusal: the call's rel32 is pointed at a stub of this part's own (a jump on to the switch, as another mod's redirect would be), and a
// request must be refused cleanly (-2, FALSE, the stub's bytes still in place, the log naming the call as changed by another mod). The
// part's own change is taken back, and then the normal path: the first call starts catching the camera component, the view reads, first
// person is asked for and read back as 2 with a picture, third person is asked for (-1) and read back as 0 with a picture, and the game's
// call is its own again, caught or not. With ViceLua.asi and scripts\\vh-fields beside it, the Lua calls too ("vhfields.camview").
static bool camSiteOwn(const uint8_t* base, char* d, size_t cap) {
    const uint8_t* site = base + 0x4224457;
    uint8_t b[5] = {};
    const bool read = memRead(site, b, 5);
    int32_t rel = 0;
    memcpy(&rel, b + 1, 4);
    const bool own = read && b[0] == 0xE8 && site + 5 + rel == base + 0xAA00F0;
    snprintf(d, cap, "the call at game+0x4224457 is %02X and goes to game+0x%llX (the game's switch is game+0xAA00F0)", b[0], static_cast<unsigned long long>(site + 5 + rel - base));
    return own;
}
static bool camPatch(uint8_t* site, int32_t rel) {
    DWORD old = 0;
    if (!VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(site + 1, &rel, 4);
    FlushInstructionCache(GetCurrentProcess(), site, 5);
    DWORD tmp = 0;
    VirtualProtect(site, 8, old, &tmp);
    return true;
}
void selftestCamView() {
    char d[900];
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    const bool own0 = camSiteOwn(base, d, sizeof(d));
    const bool said0 = logSinceLoad(true).find("camera view mode:") != std::string::npos;
    check("B45: before anything asks, the game's camera call is its own and ViceHook.log has no camera view mode line", own0 && !said0, d);
    check("B38: getHookFeature has cameraViewMode", getHookFeature("cameraViewMode") == 1, "getHookFeature");
    Ped p = me();
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
    pump(1000);

    // another mod's redirect: a stub within 2 GB that jumps on to the switch
    uint8_t* site = const_cast<uint8_t*>(base) + 0x4224457;
    int32_t relOwn = 0;
    memcpy(&relOwn, site + 1, 4);
    uint8_t* stub = nullptr;
    {
        SYSTEM_INFO si;
        GetSystemInfo(&si);
        const uintptr_t gran = si.dwAllocationGranularity, at = reinterpret_cast<uintptr_t>(site);
        for (uintptr_t dist = gran; dist < 0x70000000u && !stub; dist += gran)
            for (int sign = 0; sign < 2 && !stub; sign++)
                stub = static_cast<uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(((sign ? at + dist : at - dist)) & ~(gran - 1)), si.dwPageSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    }
    bool refused = false;
    int viewWhile = 999;
    BOOL setWhile = TRUE;
    bool stillTheirs = false, logged = false;
    if (stub) {
        const uint64_t sw = reinterpret_cast<uint64_t>(base + 0xAA00F0);
        const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
        memcpy(stub, jmp, 6), memcpy(stub + 6, &sw, 8);
        FlushInstructionCache(GetCurrentProcess(), stub, 14);
        const int32_t theirs = static_cast<int32_t>(stub - (site + 5));
        camPatch(site, theirs);
        viewWhile = cameraViewMode();
        setWhile = cameraViewModeSet(2);
        pump(500);
        int32_t now = 0;
        memcpy(&now, site + 1, 4);
        stillTheirs = now == theirs;
        logged = logSinceLoad(true).find("another mod already changed the game's camera call") != std::string::npos;
        refused = viewWhile == -2 && !setWhile;
        camPatch(site, relOwn);  // the part's own change is taken back whatever happened
    }
    snprintf(d, sizeof(d), "a stub at %p, the call redirected to it: cameraViewMode %d, cameraViewModeSet(2) %d, the stub's bytes still in place %d, the log says another mod %d", stub, viewWhile, setWhile, stillTheirs, logged);
    check("B38: a camera call another mod redirected is refused cleanly (-2 and FALSE, the call left as it was, the log says why)", stub && refused && stillTheirs && logged, d);
    char own[200];
    const bool ownAgain = camSiteOwn(base, own, sizeof(own));
    check("B38: the part's own change is taken back and the call is the game's again", ownAgain, own);

    // the normal path
    int v = cameraViewMode();
    int firstRead = v;
    for (int i = 0; i < 360 && v < 0; i++) pump(17), v = cameraViewMode();
    snprintf(d, sizeof(d), "the first call said %d (not caught yet), the view reads %d once the component is caught", firstRead, v);
    check("B38: the first call starts catching the camera component and the view reads 0 or 2 once it is", (v == 0 || v == 2), d);
    const bool ownCaught = camSiteOwn(base, own, sizeof(own));
    check("B38: once the component is caught the game's camera call is its own again", ownCaught, own);
    const int before = v;
    const BOOL ask = cameraViewModeSet(2);
    int mode = -1;
    for (int i = 0; i < 360 && mode != 2; i++) pump(17), mode = cameraViewMode();
    shot("camview-first");
    snprintf(d, sizeof(d), "the view was %d, asked for 2: %d, now %d", before, ask, mode);
    check("B38: asking for first person puts the on-foot view in first person (it reads 2)", ask && mode == 2, d);
    const BOOL give = cameraViewModeSet(-1);
    for (int i = 0; i < 360 && mode != 0; i++) pump(17), mode = cameraViewMode();
    shot("camview-third");
    snprintf(d, sizeof(d), "given back (-1): %d, the view now %d", give, mode);
    check("B38: giving the request back puts the view in third person", give && mode == 0, d);
    pump(1000);
    check("B38: the game's own camera call is still its own after the request", camSiteOwn(base, own, sizeof(own)), own);
    check("B38: a view that isn't 0, 2 or -1 is refused", cameraViewModeSet(1) == FALSE && cameraViewModeSet(3) == FALSE, "");

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.camready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.camview", "{}");
    const bool done = luaEvent("vhfields.camready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and set the view under ViceLua (scripts\\vh-fields)", done && checks == 1, d);
}

// ---- part "wstats": B38, a weapon type's aim numbers (weaponStatGet, weaponStatSet, weaponStatClear): the player is given the assault rifle
// (298D4E30, the weapon Kerosene's research read the numbers of: spread 2.5, recoil accuracy max 1, error time 0, recovery rate 1, no attachments),
// the four numbers are read (finite, 0 to 100) and compared with those as an INFO line, each is changed, read back, held over 30 frames and given back
// by weaponStatClear (the game's own value again), a weapon the game hasn't, a name that isn't one and a number out of range are refused, and a
// number is changed after the Lua half and left for the plugins' reload to give back. No shot is fired: that the game reads the changed number is Kerosene's result.
// With ViceLua.asi and scripts\\vh-fields beside it, the same from Lua ("vhfields.wstats").
void selftestWStats() {
    char d[900];
    const uint32_t rifle = 0x298D4E30u;
    check("B38: getHookFeature has weaponStatGet", getHookFeature("weaponStatGet") == 1, "getHookFeature");
    const char* names[4] = {"accuracy_spread", "recoil_accuracy_max", "recoil_error_time", "recoil_recovery_rate"};
    float orig[4] = {-1, -1, -1, -1};
    int read = 0, sane = 0;
    for (int i = 0; i < 4; i++) {
        if (weaponStatGet(rifle, names[i], &orig[i])) read++, sane += std::isfinite(orig[i]) && orig[i] >= 0.f && orig[i] <= 100.f;
    }
    snprintf(d, sizeof(d), "the assault rifle's numbers: spread %g, recoil accuracy max %g, error time %g, recovery rate %g (Kerosene's research read 2.5, 1, 0, 1)", orig[0], orig[1], orig[2], orig[3]);
    check("B38: weaponStatGet reads the four numbers of a weapon the game has, each a number from 0 to 100", read == 4 && sane == 4, d);
    const bool same = orig[0] == 2.5f && orig[1] == 1.f && orig[2] == 0.f && orig[3] == 1.f;
    stInfo("B38 weapon stats, against Kerosene's research", same ? "the same four numbers" : d);
    float v = 0;
    check("B38: a weapon the game hasn't and a name that isn't one are refused",
          !weaponStatGet(0x12345678u, names[0], &v) && !weaponStatGet(rifle, "no_such_stat", &v) && !weaponStatGet(rifle, nullptr, &v) && !weaponStatGet(rifle, names[0], nullptr), "");
    check("B38: weaponStatSet refuses a number out of range or not a number",
          !weaponStatSet(rifle, names[0], -1.f) && !weaponStatSet(rifle, names[0], 101.f) && !weaponStatSet(rifle, names[0], std::nanf("")), "");
    if (read != 4) return;
    float now[4] = {};
    bool set[4] = {}, held[4] = {};
    for (int i = 0; i < 4; i++) set[i] = weaponStatSet(rifle, names[i], orig[i] + 0.5f) == TRUE;
    pump(500);
    for (int i = 0; i < 4; i++) held[i] = weaponStatGet(rifle, names[i], &now[i]) && now[i] == orig[i] + 0.5f;
    snprintf(d, sizeof(d), "each raised by 0.5: set %d %d %d %d, held half a second %d %d %d %d (now %g %g %g %g)", set[0], set[1], set[2], set[3], held[0], held[1], held[2], held[3], now[0], now[1], now[2], now[3]);
    check("B38: weaponStatSet changes each of the four numbers and the change holds", set[0] && set[1] && set[2] && set[3] && held[0] && held[1] && held[2] && held[3], d);
    const BOOL one = weaponStatClear(rifle, names[0]);
    float spread = 0, error = 0;
    weaponStatGet(rifle, names[0], &spread), weaponStatGet(rifle, names[2], &error);
    snprintf(d, sizeof(d), "cleared the spread: %d, spread %g (was %g), error time still %g", one, spread, orig[0], error);
    check("B38: weaponStatClear gives one number back and leaves the others", one && spread == orig[0] && error == orig[2] + 0.5f, d);
    const BOOL all = weaponStatClear(0, nullptr);
    float back[4] = {};
    int ok = 0;
    for (int i = 0; i < 4; i++) ok += weaponStatGet(rifle, names[i], &back[i]) && back[i] == orig[i];
    snprintf(d, sizeof(d), "cleared everything: %d; numbers back %d of 4, nothing left to clear: %d", all, ok, weaponStatClear(0, nullptr));
    check("B38: weaponStatClear with no weapon gives everything back, once", all && ok == 4 && !weaponStatClear(0, nullptr), d);
    // the Lua half and then one change left for the plugins' reload to give back (a change left now would be what Lua reads first)
    struct Leave {
        float to;
        ~Leave() { weaponStatSet(0x298D4E30u, "accuracy_spread", to); }
    } leave{orig[0] + 1.f};

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.sready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.wstats", "{}");
    const bool done = luaEvent("vhfields.sready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read, changed and gave back a weapon number under ViceLua (scripts\\vh-fields)", done && checks == 1, d);
}

// ---- part "ammo": B38, a ped's ammo records (pedAmmo, pedAmmoSet), read through the pool the game makes weapon objects from: the player's weapons are listed (each a
// weapon, a magazine size above 0 and rounds no more than the total), the list is the same a second time and a short buffer still says how many, one weapon's rounds and
// total are changed by one (both read back, the other weapons untouched) and put back, a total below the rounds, over 100000, a weapon the ped has no object of and no ped
// are refused, and a ped spawned and given a weapon is read as an INFO line (a weapon not out on the body has no object). The layout is Kerosene's research (Gamen0ut,
// issue #115), and its numbers are compared with the natives' as INFO. With ViceLua.asi and scripts\vh-fields beside it, the same from Lua ("vhfields.ammo").
void selftestAmmo() {
    char d[900];
    const bool known = getHookFeature("pedAmmo") != 0;
    check("B38: the ammo call is known on this build", known, "");
    if (!known) return;
    static VhAmmo list[64], again[64];
    const int n = pedAmmo(me(), list, 64);
    int sane = 0;
    std::string seen;
    for (int i = 0; i < n && i < 64; i++) {
        sane += list[i].weapon != 0 && list[i].magazineSize > 0 && list[i].rounds >= 0 && list[i].total >= list[i].rounds && list[i].total <= 100000;
        char h[80];
        snprintf(h, sizeof(h), "%s%08X %d/%d/%d", i ? ", " : "", list[i].weapon, list[i].magazineSize, list[i].rounds, list[i].total);
        seen += h;
    }
    snprintf(d, sizeof(d), "the player has %d weapons with an object, %d read sensibly (hash magazine/rounds/total): %s", n, sane, seen.c_str());
    check("B38: pedAmmo lists the player's weapons, each with a magazine size above 0 and rounds no more than the total", n >= 1 && sane == n, d);
    const int n2 = pedAmmo(me(), again, 64);
    check("B38: the list reads the same a second time, a short buffer or none still says how many, no ped or a bad capacity is -1",
          n2 == n && memcmp(list, again, sizeof(VhAmmo) * std::min(n, 64)) == 0 && pedAmmo(me(), nullptr, 0) == n && pedAmmo(me(), again, 1) == n && pedAmmo(Ped{}, again, 5) == -1 &&
              pedAmmo(me(), nullptr, 5) == -1 && pedAmmo(me(), again, -1) == -1,
          "");
    if (n < 1) return;
    // One weapon's numbers changed by one and put back.
    const VhAmmo w = list[0];
    const int toRounds = w.total > w.rounds ? w.rounds : w.rounds - 1, toTotal = w.total - 1;
    const BOOL set = pedAmmoSet(me(), w.weapon, toRounds, toTotal);
    static VhAmmo now[64];
    const int nn = pedAmmo(me(), now, 64);
    int idx = -1, others = 0;
    for (int i = 0; i < nn && i < 64; i++) {
        if (now[i].weapon == w.weapon) idx = i;
        else for (int j = 0; j < n && j < 64; j++) others += list[j].weapon == now[i].weapon && memcmp(&list[j], &now[i], sizeof(VhAmmo)) == 0;
    }
    snprintf(d, sizeof(d), "weapon %08X %d/%d -> %d/%d: set %d, reads %d/%d, the other weapons untouched %d of %d", w.weapon, w.rounds, w.total, toRounds, toTotal, set, idx >= 0 ? now[idx].rounds : -1,
             idx >= 0 ? now[idx].total : -1, others, n - 1);
    check("B38: pedAmmoSet changes one weapon's rounds and total, both read back, and the others are untouched", set && nn == n && idx >= 0 && now[idx].rounds == toRounds && now[idx].total == toTotal && others == n - 1, d);
    const BOOL back = pedAmmoSet(me(), w.weapon, w.rounds, w.total);
    const int nb = pedAmmo(me(), now, 64);
    int bi = -1;
    for (int i = 0; i < nb && i < 64; i++) if (now[i].weapon == w.weapon) bi = i;
    snprintf(d, sizeof(d), "put back %d, reads %d/%d (was %d/%d)", back, bi >= 0 ? now[bi].rounds : -1, bi >= 0 ? now[bi].total : -1, w.rounds, w.total);
    check("B38: pedAmmoSet puts the numbers back", back && bi >= 0 && now[bi].rounds == w.rounds && now[bi].total == w.total, d);
    check("B38: pedAmmoSet refuses a total below the rounds, a total over 100000, a negative number, a weapon the ped has no object of and no ped",
          !pedAmmoSet(me(), w.weapon, 5, 4) && !pedAmmoSet(me(), w.weapon, 1, 100001) && !pedAmmoSet(me(), w.weapon, -1, 4) && !pedAmmoSet(me(), 0x12345678u, 1, 2) && !pedAmmoSet(Ped{}, w.weapon, 1, 2), "");
    // A spawned ped given a weapon: whether the game made an object for it is an INFO line (a weapon not out on the body has none).
    const SpawnModel* m = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    const Entity ped = m ? spawnModel(SPAWN_PED, *m) : Entity{};
    if (ped.valid()) {
        const BOOL gave = giveWeapon(ped, 0x298D4E30u);
        pump(1500);
        const int sn = pedAmmo(ped, again, 64);
        snprintf(d, sizeof(d), "a spawned ped, given the rifle (%d): %d weapon objects%s", gave, sn, sn > 0 ? ", the first " : "");
        std::string s2 = d;
        if (sn > 0) snprintf(d, sizeof(d), "%08X %d/%d/%d", again[0].weapon, again[0].magazineSize, again[0].rounds, again[0].total), s2 += d;
        stInfo("B38 ammo, a spawned ped", s2.c_str());
    }
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.sready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.ammo", "{}");
    const bool done = luaEvent("vhfields.sready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and set a ped's ammo under ViceLua (scripts\\vh-fields)", done && checks == 1, d);
}

// ---- part "loco" and "loco2": B38, a ped's own movement speed bands (ped.locomotion.*), at most 5 fields a try: "loco" is low_0 to low_3 and high_3 (the sprint's high speed, in the
// research this is from), "loco2" is high_0 to high_2. The player's values are read (each 0 to 30 m/s, a low no higher than its high, not all 0), one is changed by 0.5 and read back at
// once and half a second later (an INFO line whether the game gave its own back), and put back; a spawned ped's are read as INFO; a car is refused. The same from Lua ("vhfields.loco").
static bool gearScene(Entity* car, Entity* driver, char* d, size_t cap);
static void gearLuaCheck(const char* what, const char* start, const char* ready, int want = 2);
static void locoRun(const char* const* names, int n, const char* lua) {
    char d[900], info[5][200] = {};
    int confirmed = 0;
    for (int i = 0; i < n; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s | %s | %s", info[0], info[1], n > 2 ? info[2] : "", n > 3 ? info[3] : "", n > 4 ? info[4] : "");
    check("B38: each locomotion field is confirmed for this build", confirmed == n, d);
    if (confirmed != n) return;
    double v[5] = {};
    int read = 0, sane = 0;
    std::string seen;
    for (int i = 0; i < n; i++) {
        if (gameFieldGet(me(), names[i], &v[i])) read++, sane += v[i] >= 0.0 && v[i] <= 30.0;
        char h[80];
        snprintf(h, sizeof(h), "%s%s %.3f", i ? ", " : "", strrchr(names[i], '.') + 1, v[i]);
        seen += h;
    }
    check("B38: the player's speed bands read, each a speed from 0 to 30 m/s", read == n && sane == n, seen.c_str());
    stInfo("B38 locomotion, the player's bands (m/s)", seen.c_str());
    // one changed and put back
    const double was = v[n - 1];
    const bool set = gameFieldSet(me(), names[n - 1], was + 0.5) == TRUE;
    double now = -1, later = -1;
    const bool atOnce = gameFieldGet(me(), names[n - 1], &now) && std::fabs(now - (was + 0.5)) < 1e-4;
    pump(500);
    gameFieldGet(me(), names[n - 1], &later);
    snprintf(d, sizeof(d), "%s: %.3f, set to %.3f: %d, read at once %.3f, half a second later %.3f (%s)", names[n - 1], was, was + 0.5, set, now, later,
             std::fabs(later - (was + 0.5)) < 1e-4 ? "it held" : "the game gave its own back");
    check("B38: a speed band takes a write and reads back at once", set && atOnce, d);
    gameFieldSet(me(), names[n - 1], was);
    double back = -1;
    check("B38: and is put back", gameFieldGet(me(), names[n - 1], &back) && std::fabs(back - was) < 1e-4, "");
    // a spawned ped and a car
    const SpawnModel* m = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    const Entity ped = m ? spawnModel(SPAWN_PED, *m) : Entity{};
    if (ped.valid()) {
        pump(1500);
        std::string s2;
        for (int i = 0; i < n; i++) {
            double x = -1;
            char h[80];
            snprintf(h, sizeof(h), "%s%s %s", i ? ", " : "", strrchr(names[i], '.') + 1, gameFieldGet(ped, names[i], &x) ? std::to_string(x).c_str() : "unavailable");
            s2 += h;
        }
        stInfo("B38 locomotion, a spawned ped's bands (m/s)", s2.c_str());
    }
    Entity car{}, driver{};
    if (gearScene(&car, &driver, d, sizeof(d))) {
        double x = 0;
        check("B38: a car is refused a ped's locomotion field", !gameFieldGet(car, names[0], &x), "");
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&driver));
    }
    gearLuaCheck("the locomotion fields", lua, "vhfields.lready", 1);
}
void selftestLoco() {
    const char* names[5] = {"ped.locomotion.low_0", "ped.locomotion.low_1", "ped.locomotion.low_2", "ped.locomotion.low_3", "ped.locomotion.high_3"};
    locoRun(names, 5, "vhfields.loco");
}
void selftestLoco2() {
    const char* names[3] = {"ped.locomotion.high_0", "ped.locomotion.high_1", "ped.locomotion.high_2"};
    locoRun(names, 3, "vhfields.loco2");
}

// ---- part "wheels": B38, vehicleWheels (read only) on a banshee with a driver: it has four wheels with a radius of about 0.38 m (0.1 to 1.5), a load of 1000 to 10000 N each, no wheel turning
// while it stands, and, at about 12 m/s, each wheel's rotation speed times its radius is the car's speed (within 25%) and the driven wheels are the ones with a drive share; a car with no wheels
// to read and a ped are refused or empty; the same from Lua. The radius, load and drive were found in game (homePC b38ao), the rotation speed is Kerosene's research.
void selftestWheels() {
    char d[900];
    Entity car{}, driver{};
    const bool scene = gearScene(&car, &driver, d, sizeof(d));
    check("B38: a car with a driver to read", scene, d);
    if (!scene) return;
    static VhWheel w[8], again[8];
    const int n = vehicleWheels(car, w, 8);
    int sane = 0, still = 0, driven = 0;
    double load = 0;
    for (int i = 0; i < n && i < 8; i++) {
        sane += w[i].radius > 0.1f && w[i].radius < 1.5f && w[i].load > 1000.f && w[i].load < 10000.f;
        still += std::fabs(w[i].rotationSpeed) < 1.f;
        driven += w[i].driven != 0;
        load += w[i].load;
    }
    snprintf(d, sizeof(d), "%d wheels; radius %.3f %.3f %.3f %.3f, load %.0f %.0f %.0f %.0f (sum %.0f), rotation %.2f %.2f %.2f %.2f, drive share %.2f %.2f %.2f %.2f, %d driven", n, w[0].radius, w[1].radius, w[2].radius, w[3].radius,
             w[0].load, w[1].load, w[2].load, w[3].load, load, w[0].rotationSpeed, w[1].rotationSpeed, w[2].rotationSpeed, w[3].rotationSpeed, w[0].driveShare, w[1].driveShare, w[2].driveShare, w[3].driveShare, driven);
    check("B38: a standing banshee has four wheels with a radius of 0.1 to 1.5 m, a load of 1000 to 10000 N each and none turning", n == 4 && sane == 4 && still == 4, d);
    check("B38: the list reads the same a second time, a short buffer or none still says how many, a bad capacity is -1",
          vehicleWheels(car, again, 8) == n && vehicleWheels(car, nullptr, 0) == n && vehicleWheels(car, again, 2) == n && vehicleWheels(car, nullptr, 3) == -1 && vehicleWheels(car, again, -1) == -1, "");
    stInfo("B38 wheels, drive", (std::string(driven ? "driven wheels: " : "no driven wheel: ") + std::to_string(driven) + " of " + std::to_string(n)).c_str());
    VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 12.f, FALSE);
    pump(400);
    const int n2 = vehicleWheels(car, again, 8);
    const double speed = ENTITY::GET_ENTITY_SPEED(car);
    int match = 0;
    std::string seen;
    for (int i = 0; i < n2 && i < 8; i++) {
        const double ground = static_cast<double>(again[i].rotationSpeed) * again[i].radius;
        match += speed > 5.0 && std::fabs(ground - speed) < 0.25 * speed;
        char h[64];
        snprintf(h, sizeof(h), "%s%.2f rad/s (%.1f m/s)", i ? ", " : "", static_cast<double>(again[i].rotationSpeed), ground);
        seen += h;
    }
    snprintf(d, sizeof(d), "the car at %.1f m/s: %s", speed, seen.c_str());
    check("B38: at speed each wheel's rotation speed times its radius is the car's speed (within 25%)", n2 == 4 && match == 4, d);
    pump(1500);
    double ped = 0;
    check("B38: a ped is not a car: no wheels listed", vehicleWheels(me(), again, 8) <= 0, "");
    (void)ped;
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&driver));
    gearLuaCheck("the wheels", "vhfields.wheels", "vhfields.wheready");
}

// ---- part "pedal": B38, vehiclePedal: a banshee with a driver standing at a road node takes gas sent each frame for 2.5 s and gets up to speed (over 3 m/s), then brake sent each frame slows it
// (to under half of its top); a bad pedal, a value over 1, a time of 0 and no vehicle are refused; the same from Lua. Kerosene's research gives the two actions.
void selftestPedal() {
    char d[900];
    Entity car{}, driver{};
    const bool scene = gearScene(&car, &driver, d, sizeof(d));
    check("B38: a car with a driver to read", scene, d);
    if (!scene) return;
    check("B38: the pedal call is known on this build", getHookFeature("vehiclePedal") != 0, "");
    check("B38: a bad pedal, a value over 1, a time of 0 or over 200 and no vehicle are refused",
          !vehiclePedal(car, 7, 0.5f, 50) && !vehiclePedal(car, VH_PEDAL_GAS, 1.5f, 50) && !vehiclePedal(car, VH_PEDAL_GAS, 0.5f, 0) && !vehiclePedal(car, VH_PEDAL_GAS, 0.5f, 201) && !vehiclePedal(Ped{}, VH_PEDAL_GAS, 0.5f, 50), "");
    const double still = ENTITY::GET_ENTITY_SPEED(car);
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(driver, FALSE, FALSE);
    int took = 0, tries = 0;
    double top = 0;
    for (int i = 0; i < 50; i++) {
        took += vehiclePedal(car, VH_PEDAL_GAS, 1.0f, 100) == TRUE, tries++;
        pump(50);
        top = std::max(top, static_cast<double>(ENTITY::GET_ENTITY_SPEED(car)));
    }
    snprintf(d, sizeof(d), "%d of %d sends taken; speed %.2f at the start, %.2f m/s at the top", took, tries, still, top);
    check("B38: gas sent each frame for 2.5 s gets the car up to speed (over 3 m/s)", took == tries && top > 3.0, d);
    double low = top;
    int bt = 0;
    for (int i = 0; i < 60; i++) {
        bt += vehiclePedal(car, VH_PEDAL_BRAKE, 1.0f, 100) == TRUE;
        pump(50);
        low = std::min(low, static_cast<double>(ENTITY::GET_ENTITY_SPEED(car)));
    }
    snprintf(d, sizeof(d), "%d brake sends taken; from %.2f down to %.2f m/s", bt, top, low);
    check("B38: brake sent each frame slows it (to under half of its top)", bt == 60 && low < top * 0.5, d);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&driver));
    gearLuaCheck("the pedal", "vhfields.pedal", "vhfields.pready");
}

// ---- part "physique": B38, read only: Jason's and Lucia's attribute ranks through the three unnamed natives Gamen0ut's notes (Kerosene research/training) name, the get ones only: 0x0CDE8ACB5D22736D
// turns a character hash into an id and 0x5BEA2E0B99571F5A gets a character's base rank of an attribute (0 health, 1 stamina, 14 weight, 29 muscle, 30 max health, 31 max stamina), called here
// both with the id and with the hash; the player's own ped is read through GET_ATTRIBUTE_RANK for the lead played now. INFO-style lines, no write. The levels stay in the story VM's record (Kerosene's scan).
void selftestPhysique() {
    char d[900];
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 physique", "no ViceLua.asi: nothing was read");
    for (const char* ev : {"vhfields.check", "vhfields.sready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.physique", "{}");
    const bool done = luaEvent("vhfields.sready", &cursor, 60000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d lines reported", checks);
    check("B38: the Lua mod read the attribute ranks under ViceLua (scripts\\vh-fields)", done && checks >= 1, d);
}

// ---- part "names" (B59): natives called by the names data/native-names.json gave them, and by the _0x names they had. Read only: the weight
// of Jason through VI_GET_CHARACTER_ATTRIBUTE_BASE_RANK, his record's id through VI_GET_CHARACTER_ID_FROM_RECORD_HASH and the leads' relationship
// through VI_GET_LEADS_RELATIONSHIP_VALUE, each next to the same call under its old name (the aliases in natives.h), and SET_VEHICLE_SIREN
// under its new name in a car the part makes outdoors.
void selftestNames() {
    char d[400];
    const Hash jason = joaat("jason");
    const int w1 = _UNNAMED::VI_GET_CHARACTER_ATTRIBUTE_BASE_RANK(jason, 14), w2 = _UNNAMED::_0x5BEA2E0B99571F5A(jason, 14);
    snprintf(d, sizeof(d), "weight of jason: %d by the new name, %d by the old", w1, w2);
    check("B59: VI_GET_CHARACTER_ATTRIBUTE_BASE_RANK answers as _0x5BEA2E0B99571F5A does (a weight of 40, 60, 80 or 100)", w1 == w2 && (w1 == 40 || w1 == 60 || w1 == 80 || w1 == 100), d);
    const int i1 = _UNNAMED::VI_GET_CHARACTER_ID_FROM_RECORD_HASH(0x072B3FF4), i2 = _UNNAMED::_0x0CDE8ACB5D22736D(0x072B3FF4);
    snprintf(d, sizeof(d), "id of jason's record: %d by the new name, %d by the old", i1, i2);
    check("B59: VI_GET_CHARACTER_ID_FROM_RECORD_HASH answers as _0x0CDE8ACB5D22736D does (629037996 for Jason)", i1 == i2 && i1 == 629037996, d);
    const float r1 = PLAYER::VI_GET_LEADS_RELATIONSHIP_VALUE(), r2 = PLAYER::_0x90E741FD01D39097();
    snprintf(d, sizeof(d), "relationship: %.1f by the new name, %.1f by the old", r1, r2);
    check("B59: VI_GET_LEADS_RELATIONSHIP_VALUE answers as _0x90E741FD01D39097 does (0 to 100)", r1 == r2 && r1 >= 0.f && r1 <= 100.f, d);
    // the siren: the save starts in the penthouse, where no car can stand, so the player goes outdoors and gets a car first (as part radio does)
    Vehicle v{};
    if (!PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE)) {
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE);
        ENTITY::SET_ENTITY_COORDS(me(), vec(655.6f, 369.7f, 6.f), FALSE, FALSE, FALSE, FALSE, -1.0f);
        WAIT(5000);
        Vehicle made{};
        if (spawnVehicle(0x4892BE1F9E76DE37ull, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0)), ENTITY::GET_ENTITY_HEADING(me()), &made))
            PED::SET_PED_INTO_VEHICLE(me(), made, -1);
        WAIT(3000);
    }
    if (PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE)) v = PED::GET_VEHICLE_PED_IS_USING(me(), FALSE);
    check("B59: the player sits in a car for the siren check", v.valid(), "");
    if (!v.valid()) return;
    VEHICLE::SET_VEHICLE_SIREN(v, TRUE);
    WAIT(1500);
    const BOOL on = VEHICLE::IS_VEHICLE_SIREN_ON(v);
    VEHICLE::SET_VEHICLE_SIREN(v, FALSE);
    WAIT(1500);
    const BOOL off = VEHICLE::IS_VEHICLE_SIREN_ON(v);
    snprintf(d, sizeof(d), "siren on after SET_VEHICLE_SIREN true: %d, after false: %d", on, off);
    check("B59: SET_VEHICLE_SIREN turns a vehicle's siren on and off", on && !off, d);
}

// ---- part "lookups" (B59, batch 2): natives that look something up by a name hash. The story scripts pass each of these the hash of a name, and use
// the answer as the thing itself (a scenario point for TASK_USE_SCENARIO_POINT, a door, a persistent character for _GET_PERSCHAR_PED_INDEX, an entity for
// FREEZE_ENTITY_POSITION). The lookups only answer for a name the game has registered where it is, so the part first asks the named lookups
// (VI_GET_SCRIPT_ENTITY_BY_NAME and its kin) which of the hashes the scripts pass most are registered now, then asks each unnamed lookup the same hashes
// and says what it gave back and what the native that takes the answer made of it. Read only. It logs INFO lines, not PASS or FAIL: the one check is that
// every call came back.
namespace {
const int kLkEntity[] = {-435640643, -1899403556, 715247432, 2007499372, 1840348951, 1509378340, 1664616466, -1972184638, -1813165010, -1485585619, -37359930, 1551685909, -647762264, 1931086883, 1963057731, -1153750723, -864223252, 1834599410, -901484566, 1628941829, -474450026, -1107262675, 902658740, 1379468760};
const int kLkPerschar[] = {1630897558, -387988207, 894188832, -1821730593, 466209694, -1640246555, 79777385, 166484713, 1711744971, 640949195, 773716662, -152644217, 1365633350, -2049533365, -454854687, -639065801, -1217900533, 806744173, 635321469, 840845631, -375457519, -1201782491, 1225390012, 128510130};
const int kLkProp[] = {-1304252399, -1534520162, 332324723, -829667740, -806458520, 165329072, 1957340586, -209502203, 33569750, 647267582, -407678480, -1462880568, 73139273, 451075289, -1096208214, -1260373801, 658655437, -1283603562, 936709247, -451325590, -1166228463, 1071425635, 1363320669, 955643492};
const int kLkVehicle[] = {1516707253, 1556240953, 1719852936, -1126688445, 90060393, 984598324, 513948651, -607418539, -1534326838, 1373245188, 656332336, -1001402771, -1420196679, -106352420, -1394206924, 1687186478, 340632495, 167490907, -1771318380, -625236637, -1473992456, -1927331658, 976016057, 116704940};
const int kLk0C20[] = {-2015539745, 360446599, -1681931234, -1732220181, -1396484490, 1955050369, 1167834398, -1754481500, 1152666227, -746908316, 965634245, -82881437, -543355076, 1440608145, 244575546, 1329927193, -2033963321, 44348493, -939848959, 1140241507, 1114291557, 565053975, 1843889724, -1557633246};
const int kLkB8F4[] = {899482546, 549543156, -690409623, 1231363252, 1201639668, -401838913, 629037996, 553811037, -847338286, 479636413, -761933984, 140677799, -165275708, -272716943, 27535042, 277709159, -251723553, 1044549281, -1837743546, -319521437, 803581780, 1000424419, -101071978, 419673362};
const int kLk29BD[] = {-1764468962, -1783848691, -2112216264, 417614167, -86788608, 823340667, 1701007311, 556933501, -1759710463, -1049564290, 1794083180, 1623255782, 1786051961, -1123992399, -12673436, -972735285, 1780143242, -1318250195, -102420721, -128072080, -1521743328, -1715218191, 853727851, -1344263380};
const int kLk6F91[] = {559207898, -1303165073, 998524656, 1553060320, -153294818, 1142076429, -968117909, -1248136632, -1564979193, -1911249216, -1163690019, -1478928699, 33696546, 1134737378, -574218216, -728369590, -661965338, -1030562402, 1539006521, -1453734519, 651980313, -532205656, -448128476, -676626717};
const int kLk3E87[] = {630256829, -1960018693, -185126871, -2030853216, 1182713325, -1728985582, 1617757390, 599356222, 1063678421, 463874645, -1686066676, -2095233227, -212167840, 2004873900, -1771113992, 668969475, 913121956, -1666981575, -2038650208, -1996982951, 188583069, -2133504210, -1849868836, 612898810};
const int kLk478C[] = {-1009845119, -1167367475, 417139410, 1306514749, -236811442, 1069741702, 1181103900, 1865447048, -39752853, -1001750485, 2018477527, -1226622544, -707784080, -1486774189, 69274013, -545852433, 709655546, -1904047202, 841589266, 1733118949, 1293293431, -2017293105, -1082367033, 1415613841};
}  // namespace
static void lookupsScan(const std::string& when) {
    char d[700];
    std::vector<int> all;
    const auto add = [&](const int* a, size_t n) { for (size_t i = 0; i < n; i++) if (std::find(all.begin(), all.end(), a[i]) == all.end()) all.push_back(a[i]); };
#define LK_ADD(arr) add(arr, sizeof(arr) / sizeof(arr[0]))
    LK_ADD(kLkEntity); LK_ADD(kLkPerschar); LK_ADD(kLkProp); LK_ADD(kLkVehicle);
    LK_ADD(kLk0C20); LK_ADD(kLk29BD); LK_ADD(kLk6F91); LK_ADD(kLk3E87); LK_ADD(kLk478C);
    snprintf(d, sizeof(d), "%zu distinct hashes from the scripts' calls", all.size());
    stInfo(("B59 lookups " + when + ": the hashes").c_str(), d);
    typedef Entity (*Lookup)(Hash);
    struct Row { const char* name; Lookup fn; std::vector<Entity> got; int valid = 0; };
    std::vector<Row> controls = {
        {"VI_GET_SCRIPT_ENTITY_BY_NAME", [](Hash h) { return SCRIPT::VI_GET_SCRIPT_ENTITY_BY_NAME(h); }},
        {"VI_GET_SCRIPT_PERSCHAR_BY_NAME", [](Hash h) { return SCRIPT::VI_GET_SCRIPT_PERSCHAR_BY_NAME(h); }},
        {"VI_GET_SCRIPT_PROP_BY_NAME", [](Hash h) { return SCRIPT::VI_GET_SCRIPT_PROP_BY_NAME(h); }},
        {"VI_GET_SCRIPT_VEHICLE_BY_NAME", [](Hash h) { return SCRIPT::VI_GET_SCRIPT_VEHICLE_BY_NAME(h); }},
    };
    std::vector<Row> lookups = {
        {"_0x0C201D841C5F1050", [](Hash h) { return _UNNAMED::_0x0C201D841C5F1050(h); }},
        {"_0x29BD103B42C45009", [](Hash h) { return _UNNAMED::_0x29BD103B42C45009(h); }},
        {"_0x6F91CCCA2BDFBA5F", [](Hash h) { return _UNNAMED::_0x6F91CCCA2BDFBA5F(h); }},
        {"_0x3E87DBFD88373C07", [](Hash h) { return _UNNAMED::_0x3E87DBFD88373C07(h); }},
        {"_0x478CCB452B238A2B", [](Hash h) { return _UNNAMED::_0x478CCB452B238A2B(h); }},
    };
    int calls = 0;
    const auto scan = [&](Row& r, bool control) {
        logLine((std::string("selftest: lookups: calling ") + r.name).c_str());  // a crash in the lookup shows which one
        r.got.assign(all.size(), Entity{});
        std::string first;
        for (size_t i = 0; i < all.size(); i++) {
            r.got[i] = r.fn((Hash)all[i]);
            calls++;
            if (r.got[i].valid() && ++r.valid <= 6) first += " " + std::to_string(all[i]);
        }
        snprintf(d, sizeof(d), "%d of %zu hashes gave a valid entity; the first:%s", r.valid, all.size(), first.c_str());
        stInfo((std::string("B59 lookups ") + when + (control ? ", named: " : ": ") + r.name).c_str(), d);
        WAIT(0);
    };
    for (Row& r : controls) scan(r, true);
    for (Row& r : lookups) {
        scan(r, false);
        int shown = 0;
        for (size_t i = 0; i < all.size() && shown < 6; i++) {
            const Entity e = r.got[i];
            if (!e.valid()) continue;
            shown++;
            std::string same;
            for (const Row& c : controls) if (c.got[i] == e) same += std::string(" ") + c.name;
            const BOOL exists = ENTITY::DOES_ENTITY_EXIST(e);
            char more[200] = "";
            if (!strcmp(r.name, "_0x0C201D841C5F1050")) {
                const Vector3 p = TASK::_GET_SCENARIO_POINT_COORDS(e, FALSE);
                snprintf(more, sizeof(more), "; _GET_SCENARIO_POINT_COORDS %.1f %.1f %.1f", p.x, p.y, p.z);
            } else if (!strcmp(r.name, "_0x29BD103B42C45009")) {
                const Entity ped = PERSCHAR::_GET_PERSCHAR_PED_INDEX(e);
                snprintf(more, sizeof(more), "; _GET_PERSCHAR_PED_INDEX valid %d, the player's ped %d", (int)ped.valid(), (int)(ped == me()));
            } else if (exists) {
                const Vector3 p = ENTITY::GET_ENTITY_COORDS(e, FALSE);
                snprintf(more, sizeof(more), "; at %.1f %.1f %.1f", p.x, p.y, p.z);
            }
            snprintf(d, sizeof(d), "hash %d gave %llx/%llx; DOES_ENTITY_EXIST %d; the same as:%s%s", all[i], (unsigned long long)e.a, (unsigned long long)e.b, (int)exists, same.empty() ? " none of the named" : same.c_str(), more);
            stInfo((std::string("B59 lookups ") + when + ": " + r.name).c_str(), d);
        }
    }
    // The door lookup takes its own hashes (the ones the scripts pass it) and gives one cell of 64 bits, which the door natives take. So: all of them, each asked twice,
    // then hashes made up here (a name no door has), and what the door natives say of each answer, passed on whole (IS_DOOR_CLOSED's wrapper takes 32 bits).
    logLine("selftest: lookups: calling _0xB8F41C8FCC445A9F");
    const size_t nDoor = sizeof(kLkB8F4) / sizeof(kLkB8F4[0]);
    int doorValid = 0, doorStable = 0, madeValid = 0;
    for (size_t i = 0; i < nDoor; i++) {
        const Any r = _UNNAMED::_0xB8F41C8FCC445A9F(kLkB8F4[i]), again = _UNNAMED::_0xB8F41C8FCC445A9F(kLkB8F4[i]);
        calls += 2;
        if (r != 0) doorValid++;
        if (r == again) doorStable++;
        const BOOL closed = vh::invoke<BOOL>(0xEEBA5EB63ACE1175ull, r);  // IS_DOOR_CLOSED
        const BOOL loaded = OBJECT::DOOR_SYSTEM_GET_IS_PHYSICS_LOADED(r);
        const BOOL flag = vh::invoke<BOOL>(0x4F3FC8D791D557F4ull, r, 1);  // _DOOR_SYSTEM_CHECK_ACTION_FLAG
        snprintf(d, sizeof(d), "hash %d gave %llx (again %llx); IS_DOOR_CLOSED %d, DOOR_SYSTEM_GET_IS_PHYSICS_LOADED %d, _DOOR_SYSTEM_CHECK_ACTION_FLAG(id, 1) %d",
                 kLkB8F4[i], (unsigned long long)r, (unsigned long long)again, (int)closed, (int)loaded, (int)flag);
        stInfo(("B59 lookups " + when + ": _0xB8F41C8FCC445A9F").c_str(), d);
    }
    for (int k = 0; k < 16; k++) {
        char nm[32];
        snprintf(nm, sizeof(nm), "b59probe%d", k);
        const Any r = _UNNAMED::_0xB8F41C8FCC445A9F((int)joaat(nm));
        calls++;
        if (r != 0) madeValid++;
    }
    // IS_DOOR_CLOSED on ids that are no door's, to tell its 1 for the real ones from a 1 for any nonzero value (the low half of a real id is one of them)
    logLine("selftest: lookups: calling IS_DOOR_CLOSED on ids that are no door's");
    {
        const unsigned long long ids[] = {1ull, 0x1949C714ull, 0xDEADBEEFCAFEF00Dull, 0x0123456789ABCDEFull};
        std::string said;
        for (const unsigned long long id : ids) said += " " + std::to_string((int)vh::invoke<BOOL>(0xEEBA5EB63ACE1175ull, (Any)id));
        snprintf(d, sizeof(d), "IS_DOOR_CLOSED on 1, 0x1949C714, 0xDEADBEEFCAFEF00D, 0x0123456789ABCDEF said:%s", said.c_str());
        stInfo(("B59 lookups " + when + ", door control").c_str(), d);
        calls += 4;
    }
    snprintf(d, sizeof(d), "%d of %zu script hashes gave a nonzero answer, %d of %zu answered the same twice; %d of 16 made-up hashes gave a nonzero answer", doorValid, nDoor, doorStable, nDoor, madeValid);
    stInfo(("B59 lookups " + when + ", door: _0xB8F41C8FCC445A9F").c_str(), d);
    snprintf(d, sizeof(d), "%d lookup calls", calls);
    check(("B59: every by-name lookup call came back " + when).c_str(), true, d);
}
void selftestLookups() { lookupsScan("at the start"); }

// ---- part "lookupsload": the same scan after another save of the test home is loaded through the pause menu (the drive of part phonereload: vh-loaddrive.txt
// beside the plugin, else kLoadDrive), once 5 s and once 30 s after the load, because a script registers its names as it runs. Boot with -NoPresses. The saves
// are copies in the run's test home; the part only reads.
void selftestLookupsLoad() {
    char d[300];
    lookupsScan("before the load");
    bool ok = false;
    std::string steps = readFileText(besideMe(L"vh-loaddrive.txt"), &ok);
    if (!ok) steps = kLoadDrive;
    std::atomic<bool> driven{false};
    std::thread drive([&] {
        int n = 0;
        std::istringstream in(steps);
        for (std::string w; in >> w;) {
            if (w.rfind("pic:", 0) == 0) askOffThread(w.substr(4), "window", "picture");
            else if (w.rfind("wait:", 0) == 0) Sleep(static_cast<DWORD>(atoi(w.c_str() + 5)));
            else askOffThread("lookups-pad-" + std::to_string(++n), "pad " + w, "pipeask"), Sleep(700);
        }
        driven = true;
    });
    for (ULONGLONG end = GetTickCount64() + 300000; !driven && GetTickCount64() < end;) WAIT(200);
    drive.join();
    bool back = false;
    for (ULONGLONG end = GetTickCount64() + 180000; GetTickCount64() < end; WAIT(1000))
        if (!CAM::IS_SCREEN_FADED_OUT() && !DLC::GET_IS_LOADING_SCREEN_ACTIVE() && me().valid()) { back = true; break; }
    const Vector3 at = back ? ENTITY::GET_ENTITY_COORDS(me(), FALSE) : Vector3{};
    snprintf(d, sizeof(d), "the load %s; the player at %.1f %.1f %.1f", back ? "finished" : "did not finish in 3 minutes", at.x, at.y, at.z);
    stInfo("B59 lookups load", d);
    check("B59: the save loaded and the player is back in the world", back, d);
    if (!back) return;
    WAIT(5000);
    lookupsScan("5 s after the load");
    WAIT(25000);
    lookupsScan("30 s after the load");
}

// ---- part "loaderinfo" (B61): which xinput1_4.dll this process has. Under a layer with no mods loader of its own the program imports xinput1_4.dll
// and the ViceHook loader (loader/LOADER.md) stands in for it, passing XInput on to the system's. The part says where the loaded one is and how big
// the file is (the loader built without the C runtime is 11,264 bytes, the old one was 184,320), whether it sits beside the program, and whether
// XInputGetState answers through it (0 with a controller, 1167 without one). Read only.
void selftestLoaderInfo() {
    char d[700];
    HMODULE m = GetModuleHandleW(L"xinput1_4.dll");
    wchar_t path[MAX_PATH] = {}, exe[MAX_PATH] = {};
    if (m) GetModuleFileNameW(m, path, MAX_PATH);
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    auto folder = [](const wchar_t* p) { std::wstring f = p; return f.substr(0, f.find_last_of(L"\\/")); };
    WIN32_FILE_ATTRIBUTE_DATA a{};
    const bool sized = path[0] && GetFileAttributesExW(path, GetFileExInfoStandard, &a);
    const ULONGLONG size = sized ? (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow : 0;
    const bool beside = path[0] && _wcsicmp(folder(path).c_str(), folder(exe).c_str()) == 0;
    using GetState = DWORD(WINAPI*)(DWORD, void*);
    auto get = m ? reinterpret_cast<GetState>(GetProcAddress(m, "XInputGetState")) : nullptr;
    BYTE state[16] = {};
    const DWORD rc = get ? get(0, state) : 99999;
    snprintf(d, sizeof(d), "xinput1_4.dll is %ls (%llu bytes), the program is %ls, beside it %d; XInputGetState(0) answered %lu; ViceHookLoader.log %s", path, size, exe, beside, rc,
             GetFileAttributesW((folder(path) + L"\\mods\\ViceHookLoader.log").c_str()) != INVALID_FILE_ATTRIBUTES ? "is in mods" : "is not in mods");
    stInfo("B61 loader", d);
    check("B61: xinput1_4.dll in this process is a small one beside the program, and XInputGetState answers through it (0 or 1167)",
          m && beside && size > 0 && size < 65536 && (rc == 0 || rc == 1167), d);
}

// ---- part "names3" (B59 batch 3): natives ViceHook calls that have no name yet, each read next to a before and an after or a control. Messages: the
// game's message status (0x333B03B7D4BE2E66: kind, id) while a hint, a tip and a toast are up and after each is cleared (0x028F05B3DB4CB0FA: kind, id).
// Relationship: the level the story reads (0x1042FF45EADB37E1) at six values of the relationship, put back after. Awards: the game's five checks that
// the grant runs first (inventory ready, gate, priority, closed, given) for the award the wardrobe part grants and three more of the game's awards, before and after
// the grant. Outfits: the collection natives one by one (request, copy a ped, the look, loaded, release) for two peds' outfits. The save is a copy in the run's test home.
void selftestNames3() {
    char d[900];
    // ---- messages
    auto status = [](int kind, int id) { return static_cast<int>(vh::invoke<int>(0x333B03B7D4BE2E66ull, static_cast<uint32_t>(kind), static_cast<uint32_t>(id))); };
    const int hint = hudHint("ViceHook test", "A hint for the names3 part", 20.f);
    WAIT(1500);
    const int hintUp = hint ? status(7, hint) : -1, none = status(7, 9999);
    if (hint) hudHintClear(hint);
    WAIT(1500);
    const int hintDown = hint ? status(7, hint) : -1;
    snprintf(d, sizeof(d), "kind 7, id %d: status 0x%X while up, 0x%X after the clear; an id nobody made (9999): 0x%X", hint, hintUp, hintDown, none);
    check("B59: message status reads one value while a hint is up and another after the clear (kind 7)", hint > 0 && hintUp != hintDown, d);
    for (int kind : {VH_NOTICE_TIP, VH_NOTICE_TOAST}) {
        const int id = hudNotice(kind, "ViceHook test: a notice for the names3 part", 10.f);
        WAIT(1500);
        const int up = id ? status(kind, id) : -1;
        if (id) hudNoticeClear(kind, id);
        WAIT(1500);
        const int down = id ? status(kind, id) : -1;
        snprintf(d, sizeof(d), "kind %d, id %d: status 0x%X while up, 0x%X after the clear", kind, id, up, down);
        if (id > 0) check(kind == VH_NOTICE_TIP ? "B59: message status reads one value while a tip is up and another after the clear (kind 4)"
                                                : "B59: message status reads one value while a toast is up and another after the clear (kind 11)", up != down, d);
        else stInfo("B59 messages", d);
    }
    // ---- the relationship level
    {
        const char* names[4] = {"relationship.value", "relationship.range_high", "relationship.range_low", "relationship.blocked"};
        char info[200];
        int confirmed = 0;
        for (int i = 0; i < 4; i++) confirmed += gameFieldInfo(names[i], info, sizeof(info)) == 1;
        if (confirmed != 4) stInfo("B59 relationship", "the relationship fields are not confirmed for this build: the level was not read");
        else {
            auto get = [&](const char* n) { double v = -999; return gameFieldGet(Entity{}, n, &v) ? v : -999.0; };
            auto set = [&](const char* n, double v) { return gameFieldSet(Entity{}, n, v) == TRUE; };
            const double v0 = get(names[0]), h0 = get(names[1]), l0 = get(names[2]), b0 = get(names[3]);
            set(names[1], 100), set(names[2], 0), set(names[3], 0);
            std::string row;
            int prev = -1, distinct = 0, lowest = 99, highest = -99;
            bool order = true;
            for (int target : {0, 20, 40, 60, 80, 100}) {
                vh::invoke<void>(0xE511D254B392363Dull, target, 0);
                pump(300);
                const int level = vh::invoke<int>(0x1042FF45EADB37E1ull);
                const double now = get(names[0]);
                char one[64];
                snprintf(one, sizeof(one), "%s%d -> %d (field %.0f)", row.empty() ? "" : "; ", target, level, now);
                row += one;
                if (level < prev) order = false;
                if (level != prev) distinct++;
                prev = level, lowest = std::min(lowest, level), highest = std::max(highest, level);
            }
            set(names[0], v0), set(names[2], l0), set(names[1], h0), set(names[3], b0);
            snprintf(d, sizeof(d), "set value -> level: %s; put back: value %.0f (was %.0f), range %.0f to %.0f (was %.0f to %.0f), blocked %.0f (was %.0f)", row.c_str(),
                     get(names[0]), v0, get(names[2]), get(names[1]), l0, h0, get(names[3]), b0);
            check("B59: the story's relationship level never falls as the relationship value rises, and takes more than one value", order && distinct >= 2 && lowest >= 0 && highest <= 4, d);
        }
    }
    // ---- the award checks
    {
        const uint32_t kGranted = 0xA7328FCC, kControl[3] = {static_cast<uint32_t>(-1239635988), static_cast<uint32_t>(-2025524925), 943304152u};
        const int inv = vh::invoke<int>(0x5C09919CEC2DCB5Dull, me());
        auto ready = [&] { return vh::invoke<int>(0x966C9177B27F5C85ull, static_cast<uint32_t>(inv)) & 0xFF; };
        auto gate = [&] { return vh::invoke<int>(0xDFD713058BEEB473ull, static_cast<uint32_t>(inv)) & 0xFF; };
        auto priority = [&](uint32_t a) { return vh::invoke<int>(0xB3F7481910DAB0E5ull, a, 0u) & 0xFF; };
        auto closed = [&](uint32_t a) { return vh::invoke<int>(0x3E2BAA92DAD86190ull, a, 0u) & 0xFF; };
        auto given = [&](uint32_t a) { return vh::invoke<int>(0x97EF00AE2929FDB1ull, static_cast<uint32_t>(inv), a) & 0xFF; };
        auto line = [&](uint32_t a) {
            char f[120];
            snprintf(f, sizeof(f), "award %08X: priority %d closed %d given %d", a, priority(a), closed(a), given(a));
            return std::string(f);
        };
        const int r0 = ready(), g0 = gate();
        const std::string b0 = line(kGranted), c0 = line(kControl[0]) + " | " + line(kControl[1]) + " | " + line(kControl[2]);
        const int givenBefore = given(kGranted), c0g = given(kControl[0]) + 2 * given(kControl[1]) + 4 * given(kControl[2]);
        const uint32_t tx = itemAwardGrant(kGranted);
        pump(3000);
        const int r1 = ready(), g1 = gate();
        const std::string b1 = line(kGranted), c1 = line(kControl[0]) + " | " + line(kControl[1]) + " | " + line(kControl[2]);
        const int givenAfter = given(kGranted), c1g = given(kControl[0]) + 2 * given(kControl[1]) + 4 * given(kControl[2]);
        snprintf(d, sizeof(d), "inventory %d; before: ready %d gate %d, %s; after the grant (transaction %08X): ready %d gate %d, %s; controls before %s; after %s", inv, r0, g0, b0.c_str(), tx, r1,
                 g1, b1.c_str(), c0.c_str(), c1.c_str());
        check("B59: the award checks: the inventory reads ready, the granted award reads not given before and given after, the other awards read the same before and after", r0 == 1 && r1 == 1 && givenBefore == 0 && tx != 0 && givenAfter == 1 && c0g == c1g, d);
    }
    // ---- the outfit collections, step by step
    {
        auto request = [] { nativeInit(0xF3C87E2F9F2FF6B1ull); return static_cast<uint32_t>(nativeCall()[0]); };
        auto copy = [](Ped p, uint32_t c) { nativeInit(0xB50C7619AE6B8700ull); for (uint64_t v : {p.a, p.b, uint64_t{c}}) nativePush64(v); return (nativeCall()[0] & 0xFF) != 0; };
        auto look = [](uint32_t c, uint64_t out[2]) { nativeInit(0xAFA09F8BEEEE7FB7ull); nativePush64(c); const uint64_t* r = nativeCall(); out[0] = r[0], out[1] = r[1] & 0xFFFFFFFFull; };
        auto loaded = [](const uint64_t r[2]) { nativeInit(0xFCB8DFE9665755DBull); nativePush64(r[0]); nativePush64(r[1]); return (nativeCall()[0] & 0xFF) != 0; };
        auto release = [](uint32_t c) { nativeInit(0x8D7FC24751107432ull); nativePush64(c); nativeCall(); };
        auto valid = [](uint32_t c) { return c && (c & 0xFFFF) != 0xFFFF; };
        const SpawnModel* amb = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
        Ped other{};
        if (amb) spawnPed(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 3, 0)), ENTITY::GET_ENTITY_HEADING(me()) + 3.14159265f, &other);
        WAIT(1000);
        if (!other.valid()) return check("B59: the outfit natives step by step", false, "no ped to copy the outfit of");
        const uint32_t mine = request(), theirs = request(), fresh = request();
        const bool c1 = valid(mine) && copy(me(), mine), c2 = valid(theirs) && copy(other, theirs);
        // the look is the game's request for the collection: it is made once the collection has been asked for (outfitApply asks), so before that it reads empty
        uint64_t b0[2] = {}, e0[2] = {};
        if (valid(mine)) look(mine, b0);
        if (valid(fresh)) look(fresh, e0);
        const bool beforeLoaded = loaded(b0);
        const BOOL onOther = outfitApply(other, mine), onMe = outfitApply(me(), theirs);
        uint64_t lm[2] = {}, lt[2] = {}, lf[2] = {};
        if (valid(mine)) look(mine, lm);
        if (valid(theirs)) look(theirs, lt);
        if (valid(fresh)) look(fresh, lf);
        const bool afterMine = loaded(lm), afterTheirs = loaded(lt), afterFresh = valid(fresh) && loaded(lf);
        const bool differ = lm[0] != lt[0] || lm[1] != lt[1];
        const BOOL back = outfitApply(me(), mine);
        // two controls: an outfit nobody copied a ped into has nothing to load, and a released one takes no copy
        const BOOL onFresh = valid(fresh) ? outfitApply(me(), fresh) : TRUE;
        for (uint32_t c : {mine, theirs, fresh}) if (valid(c)) release(c);
        const bool staleCopy = valid(fresh) && copy(me(), fresh);
        // seen 2026-12-21 (b59names3c): both answer 1, so an empty collection can be applied and a release does not make its handle refuse a copy: information, not a check
        snprintf(d, sizeof(d), "an outfit with no ped copied into it: outfitApply %d; after the release a copy into it answered %d", onFresh, staleCopy);
        stInfo("B59 outfit controls", d);
        snprintf(d, sizeof(d), "handles %08X %08X %08X; copy of the player %d, of the ped %d; before any apply: the player's look (%llX %llX) loaded %d, an empty collection's look (%llX %llX); "
                 "applied: mine on the ped %d, theirs on me %d; the looks after: the player's (%llX %llX) loaded %d, the ped's (%llX %llX) loaded %d, the two differ %d, the empty collection's (%llX %llX) loaded %d; "
                 "mine back %d; all released",
                 mine, theirs, fresh, c1, c2, (unsigned long long)b0[0], (unsigned long long)b0[1], beforeLoaded, (unsigned long long)e0[0], (unsigned long long)e0[1], onOther, onMe,
                 (unsigned long long)lm[0], (unsigned long long)lm[1], afterMine, (unsigned long long)lt[0], (unsigned long long)lt[1], afterTheirs, differ,
                 (unsigned long long)lf[0], (unsigned long long)lf[1], afterFresh, back);
        check("B59: the outfit natives: a collection per request, a copy of each ped, a look per collection that reads loaded after the apply, and each released",
              valid(mine) && valid(theirs) && valid(fresh) && mine != theirs && theirs != fresh && c1 && c2 && differ && afterMine && afterTheirs && onOther && onMe && back, d);
    }
}

// ---- part "iteminfo" (B54 S1): an item the game knows. itemInfoAdd copies another item's info under a new key; the game's own lookup (itemInfoHas) finds it, a
// second add of the same key and an add of a key with no source are refused, itemInfoRemove takes one back and leaves the other, and after the last remove a copy of the
// game's own rows is in. One key is left added when the part ends: part "iteminfoafter", run after the reload, must find it gone.
static const uint32_t kInfoKeyA = 0xB54A0001u, kInfoKeyB = 0xB54A0002u;
// The item catalogue as it is now: the root, the game's own ready answer, the item table's object, and its array, count and capacity (+0x58, +0x60, +0x62). Read only.
struct ItemCatalog {
    bool found = false, ready = false;  // the game's code was found; its ready answer
    uint8_t *root = nullptr, *table = nullptr, *base = nullptr;
    unsigned count = 0, cap = 0;
    std::string text() const {
        char d[160];
        snprintf(d, sizeof(d), "root %p ready %d table %p array %p count %u +0x62 %u", root, ready, table, base, count, cap);
        return found ? d : "code not found";
    }
};
// Whether two of a table's arrays have the same COUNT rows of ROW bytes. Both stay allocated: the game frees none while the table's capacity is 0, and ViceHook frees none of its own.
static bool sameRows(const uint8_t* a, const uint8_t* b, unsigned count, unsigned row) {
    std::vector<uint8_t> x(static_cast<size_t>(count) * row), y(x.size());
    return !x.empty() && memRead(a, x.data(), x.size()) && memRead(b, y.data(), y.size()) && x == y;
}
static ItemCatalog itemCatalogNow() {
    ItemCatalog c;
    int n = 0, m = 0;
    auto readyFn = reinterpret_cast<bool (*)(uint8_t*)>(patternFind("56 48 83 EC 20 48 83 B9 80 0C 00 00 00 74 77 48 89 CE 48 83 C1 60 E8 ? ? ? ? 89 C1 31 C0 84 C9 74 5D 48 83 BE D8 18 00 00 00 74 53", &n));
    auto at = static_cast<uint8_t*>(patternFind("8B 56 38 48 8B 0D ? ? ? ? E8 ? ? ? ? 48 85 C0 0F 84 65 01 00 00 8B 50 08 44 8B 40 10", &m));
    if (!readyFn || !at || n != 1 || m != 1) return c;
    int32_t rel;
    memcpy(&rel, at + 6, 4);
    uint8_t* global = at + 10 + rel;
    c.found = true;
    c.root = global - 0xC80;
    c.table = *reinterpret_cast<uint8_t**>(global);
    c.ready = readyFn(c.root);
    if (c.table) c.base = *reinterpret_cast<uint8_t**>(c.table + 0x58), c.count = *reinterpret_cast<uint16_t*>(c.table + 0x60), c.cap = *reinterpret_cast<uint16_t*>(c.table + 0x62);
    return c;
}
void selftestItemInfo() {
    char d[500];
    const bool known = getHookFeature("itemInfoAdd") != 0;
    check("B54: the item info calls are known on this build", known, "");
    if (!known) return;
    // What has to be true first: the game's catalogue is loaded, and no item was added since the last plugin reload (then +0x62 is 0 already and says nothing: a copy stays in after the last one is taken out)
    const ItemCatalog cat0 = itemCatalogNow();
    if (!cat0.found || !cat0.ready || !cat0.table || !cat0.cap)
        return logLine(("selftest SETUP: B54 the item catalogue isn't loaded, or an item was added already; nothing was tested: " + cat0.text()).c_str());
    static VhWornPiece worn[512];
    const int n = std::min(pedWorn(me(), worn, 512), 512);
    uint32_t clone = 0;
    for (int i = 0; i < n && !clone; i++)
        if (itemInfoHas(worn[i].item)) clone = worn[i].item;
    snprintf(d, sizeof(d), "a worn item the game's table has: 0x%08X (of %d worn)", clone, n);
    if (!clone) return logLine((std::string("selftest SETUP: B54 no item to copy, ") + d).c_str());
    check("B54: an item to copy is found", true, d);
    check("B54: the new keys are not known first", !itemInfoHas(kInfoKeyA) && !itemInfoHas(kInfoKeyB), "");
    int had0 = 0;
    for (int i = 0; i < n; i++) had0 += itemInfoHas(worn[i].item);
    const BOOL a = itemInfoAdd(kInfoKeyA, clone);
    const ItemCatalog cat1 = itemCatalogNow();
    check("B54: itemInfoAdd made the first item and the game's lookup finds it", a && itemInfoHas(kInfoKeyA) && itemInfoHas(clone), "");
    check("B54: the same key again is refused", !itemInfoAdd(kInfoKeyA, clone), "");
    check("B54: a source the game doesn't have is refused", !itemInfoAdd(kInfoKeyB, 0x12345679u) && !itemInfoHas(kInfoKeyB), "");
    const BOOL b = itemInfoAdd(kInfoKeyB, clone);
    check("B54: a second item beside the first", b && itemInfoHas(kInfoKeyA) && itemInfoHas(kInfoKeyB) && itemInfoHas(clone), "");
    check("B54: a key itemInfoAdd didn't make can't be removed", !itemInfoRemove(clone) && itemInfoHas(clone), "");
    check("B54: the first is taken out and the second stays", itemInfoRemove(kInfoKeyA) && !itemInfoHas(kInfoKeyA) && itemInfoHas(kInfoKeyB), "");
    check("B54: removing it twice is refused", !itemInfoRemove(kInfoKeyA), "");
    // every worn item the game had is still found, after the table was published twice and one item taken out
    int had = 0;
    for (int i = 0; i < n; i++) had += itemInfoHas(worn[i].item);
    snprintf(d, sizeof(d), "%d of %d worn items found by the game's lookup, %d before the first add", had, n, had0);
    check("B54: the game's own items are still all found (as many as before the first add)", had == had0 && had0 >= 1 && itemInfoHas(clone), d);
    check("B54: the last item is taken out and the game's own is still found", itemInfoRemove(kInfoKeyB) && !itemInfoHas(kInfoKeyB) && itemInfoHas(clone), "");
    const ItemCatalog cat2 = itemCatalogNow();
    const bool rows = cat2.base != cat0.base && cat2.count == cat0.count && sameRows(cat2.base, cat0.base, cat0.count, 0x68);
    stInfo("B54: the item catalogue", ("before the first add: " + cat0.text() + "; an item in: " + cat1.text() + "; all taken out: " + cat2.text()).c_str());
    // a load of the catalogue keeps the table's object and gives it a new array with a capacity; ours have capacity 0
    if (cat1.table != cat0.table || cat2.table != cat0.table || (cat2.base != cat0.base && cat2.cap))
        logLine("selftest SETUP: B54 the game loaded its item catalogue again during the part, so the capacity was not tested");
    else {
        snprintf(d, sizeof(d), "capacity %u, count %u to %u", cat1.cap, cat0.count, cat1.count);
        check("B54: with an item in, the catalogue is ready and the table's capacity is 0", cat1.ready && cat1.cap == 0 && cat1.count == cat0.count + 1, d);
        snprintf(d, sizeof(d), "array %p, capacity %u and count %u; %p, %u and %u before the first add; array %p with an item in; the game's rows in it: %s", cat2.base, cat2.cap, cat2.count, cat0.base, cat0.cap, cat0.count, cat1.base, rows ? "yes" : "no");
        check("B54: with all taken out, a copy of the game's rows is in, with the game's count and capacity 0", cat2.ready && cat2.base && cat2.base != cat0.base && cat2.base != cat1.base && !cat2.cap && cat2.count == cat0.count && rows, d);
    }
    check("B54: one is added again and left for the reload", itemInfoAdd(kInfoKeyA, clone) && itemInfoHas(kInfoKeyA), "");
}
// part "mission": B71, examples/delivery as it ships, under ViceLua. The player is taken outdoors to a place with ground 15 m and 40 m
// ahead. F15 (through the run script) starts the mission. Standing still must leave it on step 1. Then the player is put at the parcel,
// waits the 3 s and is put at the drop. The mission is read in the mod's own state (vicehook.lua.run), where its on_done and on_fail and
// vh.marker_add are wrapped, so the end and each marker's id are known. GET_BLIP_COORDS says whether a marker is there (0, 0, 0: no). Then
// F15 starts it again and stops it. What the mission code can't help (F15 never came, a fall, a push, a death) is SETUP, not FAIL.
int spriteOutdoors();
int g_missionKeys;  // F15 presses that reached this plugin, so a key the pipe lost is known
bool g_missionDied;
void missionKeys(DWORD vk, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (vk == VK_F15 && !isUpNow) g_missionKeys++;
}
std::string modLua(const char* mod, const char* code) {  // CODE in that Lua mod: its first value, or "error: ..."
    static int id = 71000;
    size_t cursor = g_luaEvents.size();
    eventEmit("vicehook.lua.run", ("{\"id\":" + std::to_string(++id) + ",\"mod\":\"" + mod + "\",\"code\":\"" + code + "\"}").c_str());
    const std::string want = "\"id\":" + std::to_string(id) + ",";
    std::string r;
    do {
        if (!luaEvent("vicehook.lua.result", &cursor, 5000, &r)) return "error: no answer";
    } while (r.find(want) == std::string::npos);
    const size_t out = r.find("\"out\":[");
    const std::string all = out == std::string::npos ? r : r.substr(out + 7);
    if (r.find("\"ok\":true") == std::string::npos) return "error: " + all;
    const size_t end = all.find('"', 1);
    return all.empty() || all[0] != '"' || end == std::string::npos ? "" : all.substr(1, end - 1);
}
std::string missionLua(const char* code) { return modLua("delivery", code); }
// The step the mission is on, "none" with no mission.
std::string missionStep() { return missionLua("local m = require('mission').current() return m and tostring(m.index) or 'none'"); }
// The mod didn't answer in time: nothing is known about the mission, so that is no failure of it.
bool missionLost(const std::string& s) {
    if (s != "error: no answer") return false;
    stInfo("mission SETUP", "the delivery mod did not answer: the steps from here on were not tested");
    return true;
}
// The mod answered with an error: the library didn't load, or an error turned the mod off. That is a failure of it.
bool missionBroke(const std::string& s) {
    if (s.rfind("error: ", 0) || s == "error: no answer") return false;
    check("mission: the delivery mod and its library run", false, s.c_str());
    return true;
}
bool missionWait(const char* step, int ms, std::string* last) {
    for (const ULONGLONG end = GetTickCount64() + ms;; WAIT(100)) {
        if ((*last = missionStep()) == step) return true;
        if (GetTickCount64() >= end) return false;
    }
}
// The player died: nothing after that says anything about the steps.
bool missionDead(const char* when) {
    if (!g_missionDied && !ENTITY::IS_ENTITY_DEAD(me())) return false;
    stInfo("mission SETUP", (std::string("the player died ") + when + ": the steps from here on were not tested").c_str());
    return true;
}
// Presses F15 and waits for step WANT: 1 it came, 0 the mod had the key and it didn't, -1 SETUP (logged).
int missionF15(const char* which, const char* want, std::string* s) {
    const int before = g_missionKeys;
    if (!press("F15")) return stInfo("mission SETUP", (std::string("the run script did not send the ") + which + " F15").c_str()), -1;
    const bool came = missionWait(want, 5000, s);
    if (came && strcmp(want, "none")) return 1;  // only the key starts a mission, but a death ends one too
    if (missionLost(*s) || missionDead(("at the " + std::string(which) + " F15").c_str())) return -1;
    if (g_missionKeys == before)  // the run script answers even when its pipe failed
        return stInfo("mission SETUP", (std::string("the ") + which + " F15 did not reach the plugins, the run script's pipe may have failed").c_str()), -1;
    return came;
}
// Puts the player at TO and waits for step WANT: 1 it came, 0 it didn't though the player stood there, -1 SETUP (logged).
int missionPlace(const char* what, Vector3 to, const char* want, int ms, std::string* s) {
    const Ped p = me();
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, to, FALSE, FALSE, FALSE, 0.f);
    ULONGLONG inside = 0, last = GetTickCount64();
    bool was = false;
    Vector3 at{};
    for (const ULONGLONG end = last + ms; GetTickCount64() < end;) {
        WAIT(0);
        at = ENTITY::GET_ENTITY_COORDS(p, TRUE);
        // TO can be 1.5 m from the mod's own place (see missionRun), so 1.4 m from it is within the step's 3 m
        const bool in = drive::flat(at, to) <= 1.4f && fabsf(at.z - to.z) <= 5.f;
        const ULONGLONG t = GetTickCount64();
        if (in && was) inside += t - last;
        was = in, last = t;
        if ((*s = missionStep()) == want) return 1;
        if (s->rfind("error: ", 0) == 0) break;
    }
    if (missionLost(*s) || missionDead((std::string("at the ") + what).c_str())) return -1;
    if (s->rfind("error: ", 0) == 0 || inside >= 1000) return 0;
    char d[300];
    snprintf(d, sizeof(d), "the player stood at the %s for only %llu ms (put at %.1f %.1f %.1f, now at %.1f %.1f %.1f): it was not tested", what, inside,
             to.x, to.y, to.z, at.x, at.y, at.z);
    return stInfo("mission SETUP", d), -1;
}
// The ground under AT, looked for from 2 m above it, then from 8 m; false when there is none within 5 m of a standing player's feet.
bool missionGround(Vector3 at, float* z) {
    for (const float up : {2.f, 8.f}) {
        bool hit = false;
        probeDown(vec(at.x, at.y, at.z + up), up + 7.f, z, &hit);
        if (hit && fabsf(*z - (at.z - 1.f)) <= 5.f) return true;
    }
    return false;
}
// The id vh.marker_add gave the mod last (0: none; -1: no answer, logged as SETUP), and whether the game has that marker.
int missionMarker() {
    const std::string id = missionLua("return tostring(MISSION_MARKER)");
    return missionLost(id) ? -1 : atoi(id.c_str());
}
bool missionGone(int id) {
    return waitUntil([&] { const Vector3 b = HUD::GET_BLIP_COORDS(id); return b.x == 0 && b.y == 0 && b.z == 0; }, 1000);
}
bool missionMarked(int id, Vector3 at, char* d, size_t cap) {
    const bool there = id && waitUntil([&] { return drive::flat(HUD::GET_BLIP_COORDS(id), at) < 2.f; }, 1000);
    const Vector3 b = HUD::GET_BLIP_COORDS(id);
    snprintf(d, cap, "marker %d at %.1f %.1f %.1f, wanted %.1f %.1f", id, b.x, b.y, b.z, at.x, at.y);
    return there;
}
void missionRun() {
    char d[500];
    std::string s;
    // Which library: the mod's folder wins over scripts\lib, and that over the built-in one, as in vhRequire
    auto isFile = [](const wchar_t* f) { return GetFileAttributesW(besideMe(f).c_str()) != INVALID_FILE_ATTRIBUTES; };
    const char* other = isFile(L"scripts\\delivery\\mission.lua") ? "scripts\\delivery\\mission.lua"
                        : isFile(L"scripts\\lib\\mission.lua")    ? "scripts\\lib\\mission.lua" : nullptr;
    if (other) return stInfo("mission SETUP", (std::string(other) + " is used instead of the built-in library: nothing was tested").c_str());
    const std::string from = missionLua("return tostring(select(2, pcall(require('mission').step, 'x', print, 5)))");  // its error names the file
    if (missionLost(from) || missionBroke(from)) return;
    const char* lib = from.rfind("lib/mission.lua:", 0) == 0 ? "built-in" : "unknown";
    stInfo("mission library", (std::string(lib) + ", " + from).c_str());
    if (strcmp(lib, "built-in")) return stInfo("mission SETUP", "the mod did not load the built-in mission library: nothing was tested");
    const std::string watch = missionLua("MISSION_ADD = vh.marker_add vh.marker_add = function(...) MISSION_MARKER = MISSION_ADD(...) return MISSION_MARKER end return 'ok'");
    if (missionLost(watch) || missionBroke(watch)) return;
    const Ped p = me();
    // The save starts on the penthouse stool, with no floor 15 m ahead. Soon after loading the game can put the player back there
    // (b71-40255f23), so he is moved again until he has stayed outdoors for 15 s
    int moves = 0;
    bool stayed = false;
    for (const ULONGLONG end = GetTickCount64() + 120000; !stayed && GetTickCount64() < end;) {
        moves += spriteOutdoors();
        stayed = !waitUntil([&] { return drive::flat(ENTITY::GET_ENTITY_COORDS(p, TRUE), kRoad) > 50.f; }, 15000);
    }
    Vector3 at = ENTITY::GET_ENTITY_COORDS(p, TRUE);
    snprintf(d, sizeof(d), "%d moves, stayed %d, at %.1f %.1f %.1f", moves, stayed, at.x, at.y, at.z);
    stInfo("mission: outdoors", d);
    if (!stayed) return stInfo("mission SETUP", "the player did not stay outdoors: nothing was tested");
    auto ahead = [&](float m) { return ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(p, vec(0, m, 0)); };
    float best = 1e9f, facing = 0, z1 = 0, z2 = 0;
    for (int i = 0; i < 8; i++) {  // the way with the most level ground
        ENTITY::SET_ENTITY_HEADING(p, i * 0.7853982f);
        pump(300);
        at = ENTITY::GET_ENTITY_COORDS(p, TRUE);
        if (!missionGround(ahead(15), &z1) || !missionGround(ahead(40), &z2)) continue;
        const float off = std::max(fabsf(z1 - (at.z - 1.f)), fabsf(z2 - (at.z - 1.f)));
        if (off < best) best = off, facing = i * 0.7853982f;
    }
    if (best > 1e8f) return stInfo("mission SETUP", "no ground 15 m and 40 m ahead in any of 8 directions: nothing was tested");
    ENTITY::SET_ENTITY_HEADING(p, facing);
    pump(500);
    // The game can still move the player early in a run: wait until he has stood still for 10 s
    at = ENTITY::GET_ENTITY_COORDS(p, TRUE);
    auto metres = [&](Vector3 a) {
        const Vector3 c = ENTITY::GET_ENTITY_COORDS(p, TRUE);
        return sqrtf((c.x - a.x) * (c.x - a.x) + (c.y - a.y) * (c.y - a.y) + (c.z - a.z) * (c.z - a.z));
    };
    int still = 0;
    for (int i = 0; i < 240 && still < 20; i++) {
        WAIT(500);
        if (metres(at) < 0.3f) still++;
        else still = 0, at = ENTITY::GET_ENTITY_COORDS(p, TRUE);
    }
    if (missionDead("before the start")) return;
    if (still < 20) return stInfo("mission SETUP", "the player did not stand still for 10 s in 2 minutes: nothing was tested");
    Vector3 parcel = ahead(15), drop = ahead(40);
    if (!missionGround(parcel, &z1) || !missionGround(drop, &z2))
        return stInfo("mission SETUP", "no ground at the parcel or the drop: nothing was tested");
    snprintf(d, sizeof(d), "heading %.2f, player at %.1f %.1f %.1f, parcel %.1f %.1f ground %.1f, drop %.1f %.1f ground %.1f", facing, at.x, at.y, at.z,
             parcel.x, parcel.y, z1, drop.x, drop.y, z2);
    stInfo("mission: places", d);
    const int on = missionF15("first", "1", &s);
    if (on < 0) return;
    check("mission: F15 starts the delivery on step 1", on > 0, ("step " + s).c_str());
    if (!on) return;
    // The mod took its places at the press, between these two readings. The middle is at most 1.5 m from them when the
    // readings are within 3 m (a turn of 4 degrees at the drop). Each step takes 3 m, each marker check 2 m
    const Vector3 parcel2 = ahead(15), drop2 = ahead(40);
    const float off1 = drive::flat(parcel, parcel2), off2 = drive::flat(drop, drop2);
    snprintf(d, sizeof(d), "at the first F15 the parcel's place moved %.1f m and the drop's %.1f m", off1, off2);
    stInfo("mission: turn", d);
    if (off1 > 3.f || off2 > 3.f)
        return stInfo("mission SETUP", "the player moved or turned too far at the first F15: the steps were not tested");
    parcel = vec((parcel.x + parcel2.x) / 2, (parcel.y + parcel2.y) / 2, parcel.z);
    drop = vec((drop.x + drop2.x) / 2, (drop.y + drop2.y) / 2, drop.z);
    if (!missionGround(parcel, &z1) || !missionGround(drop, &z2))
        return stInfo("mission SETUP", "no ground at the parcel or the drop after the turn: the steps were not tested");
    parcel.z = z1 + 1.f, drop.z = z2 + 1.f;  // on the ground there
    const std::string wrapped = missionLua(
        "local m = require('mission').current() local d, f = m.on_done, m.on_fail MISSION_END = 'open' "
        "m.on_done = function() MISSION_END = 'done' d() end m.on_fail = function(w) MISSION_END = 'failed: ' .. w f(w) end return 'ok'");
    if (missionLost(wrapped)) return;
    if (wrapped != "ok" && missionDead("after the first F15")) return;  // it ended the mission
    if (missionBroke(wrapped)) return;
    const int m1 = missionMarker();
    if (m1 < 0) return;
    const bool marked1 = missionMarked(m1, parcel, d, sizeof(d));
    check("mission: the parcel's marker is on the map in step 1", marked1, d);
    shot("mission-step1", "overlay");
    pump(3000);
    s = missionStep();
    if (missionLost(s) || missionDead("during the control")) return;
    const float moved = metres(at);
    if (moved > 5.f) return stInfo("mission SETUP", "the game moved the player during the control: the steps were not tested");
    snprintf(d, sizeof(d), "step %s, %.1f m from the start", s.c_str(), moved);
    check("mission: standing still leaves it on step 1 (the control)", s == "1", d);
    if (s != "1") return;
    const int two = missionPlace("parcel", parcel, "2", 5000, &s);
    if (two < 0) return;
    snprintf(d, sizeof(d), "step %s, %.1f m from the parcel", s.c_str(), metres(parcel));
    check("mission: at the parcel it goes on to the wait", two > 0, d);
    if (!two) return;
    const ULONGLONG t = GetTickCount64();
    const bool gone1 = marked1 && missionGone(m1);
    check("mission: the parcel's marker is gone in step 2", gone1, marked1 ? "" : "it was never there");
    const bool three = missionWait("3", 15000, &s);
    const ULONGLONG took = GetTickCount64() - t;
    if (missionLost(s) || missionDead("during the wait")) return;
    snprintf(d, sizeof(d), "step %s after %llu ms", s.c_str(), took);
    check("mission: after the wait it goes on to the drop", three && took >= 2000, d);
    if (!three) return;
    const int m3 = missionMarker();
    if (m3 < 0) return;
    const bool marked3 = missionMarked(m3, drop, d, sizeof(d));
    check("mission: the drop's marker is on the map in step 3", marked3, d);
    shot("mission-step3", "overlay");
    const int over = missionPlace("drop", drop, "none", 5000, &s);
    if (over < 0) return;
    const std::string how = missionLua("return MISSION_END");
    if (missionLost(how) || (how != "done" && missionDead("at the drop"))) return;
    snprintf(d, sizeof(d), "step %s, %.1f m from the drop, end: %s", s.c_str(), metres(drop), how.c_str());
    check("mission: at the drop it ends as done", over > 0 && how == "done", d);
    if (!over) return;
    const bool gone3 = marked3 && missionGone(m3);
    check("mission: the drop's marker is gone after the end", gone3, marked3 ? "" : "it was never there");
    const int again = missionF15("second", "1", &s);
    if (again < 0) return;
    check("mission: F15 starts it again", again > 0, ("step " + s).c_str());
    if (!again) return;
    const int m4 = missionMarker();
    if (m4 < 0) return;
    const bool marked4 = m4 && !missionGone(m4);
    const int stopped = missionF15("third", "none", &s);
    if (stopped < 0) return;
    check("mission: F15 stops it", stopped > 0, ("step " + s).c_str());
    const bool gone4 = marked4 && missionGone(m4);
    check("mission: the stopped mission's marker is gone", gone4, marked4 ? "" : "it was never there");
}
void selftestMission() {
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("mission SETUP", "no ViceLua.asi: nothing was tested");
    if (GetFileAttributesW(besideMe(L"shots\\.on").c_str()) == INVALID_FILE_ATTRIBUTES)
        return stInfo("mission SETUP", "no run script to press F15: nothing was tested");
    if (GetFileAttributesW(besideMe(L"scripts\\delivery\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)
        return stInfo("mission SETUP", "the delivery mod is not installed: nothing was tested");
    eventSubscribe(g_module, "vicehook.lua.result", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    const std::string s = missionStep();
    if (missionLost(s) || missionBroke(s)) return;
    if (s != "none") return stInfo("mission SETUP", ("the delivery mod should be loaded with no mission: " + s).c_str());
    g_missionDied = false;
    const int died = eventSubscribe(g_module, "player_died", [](const char*, const char*, void*) { g_missionDied = true; }, nullptr);
    keyboardHandlerRegister(missionKeys);
    missionRun();
    keyboardHandlerUnregister(missionKeys);
    eventUnsubscribe(died);
    // The mod as it was, whatever ended the part
    missionLua("if MISSION_ADD then vh.marker_add = MISSION_ADD end local m = require('mission').current() if m then m:stop() end return 'ok'");
}
// part "debugdraw" (B71): examples/xray is in scripts\xray and its debugdraw is the library built into ViceLua. With the drawing still
// off, nine points 5 to 40 m ahead of the camera are put on the screen by debugdraw.project and by the game's own
// GET_SCREEN_COORD_FROM_WORLD_COORD, all in one frame of the mod (vicehook.lua.run), and the two have to agree within 0.02. The control
// is the same points with the camera turned 20 degrees in our maths only: every one has to miss. Then a ped gets a box and a label in
// magenta for two pictures. No gameplay camera, or a native that doesn't answer, is SETUP and not FAIL.
bool debugDrawAnswered(const std::string& s) {  // false: SETUP or FAIL is logged and the part is over
    if (s == "error: no answer") return stInfo("debugdraw SETUP", "the xray mod did not answer: the rest was not tested"), false;
    if (s.rfind("error: ", 0) == 0) return check("debugdraw: the xray mod and its library run", false, s.c_str()), false;
    return true;
}
void debugDrawRun() {
    char d[600];
    auto lua = [](const char* code) { return modLua("xray", code); };
    auto isFile = [](const wchar_t* f) { return GetFileAttributesW(besideMe(f).c_str()) != INVALID_FILE_ATTRIBUTES; };
    if (isFile(L"scripts\\xray\\debugdraw.lua") || isFile(L"scripts\\lib\\debugdraw.lua"))
        return stInfo("debugdraw SETUP", "a debugdraw.lua in scripts is used instead of the built-in library: nothing was tested");
    // An error raised where the library reads pos.x names the library's file
    const std::string from = lua("return select(2, pcall(require('debugdraw').project, setmetatable({}, {__index = function() error('here', 2) end})))");
    if (!debugDrawAnswered(from)) return;
    stInfo("debugdraw library", from.c_str());
    if (from.rfind("lib/debugdraw.lua:", 0)) return stInfo("debugdraw SETUP", "the mod did not load the built-in library: nothing was tested");
    const std::string shown = lua("return tostring(require('debugdraw').shown())");
    if (!debugDrawAnswered(shown)) return;
    check("debugdraw: it starts off", shown == "false", shown.c_str());

    // The camera's state and the nine points, in one string: "why" when there is no camera to compare
    const char* kMeasure =
        "local dd, n = require('debugdraw'), vh.native dd.show(false) "
        "if n('ENTITY::IS_ENTITY_DEAD', n('PLAYER::PLAYER_PED_ID')) then return 'why the player is dead' end "
        "local w, h = vh.screen() if not w then return 'why no window size' end "
        "if n('CAM::IS_CINEMATIC_IDLE_CAM_RENDERING') then return 'why the idle camera is on' end "
        "if not n('CAM::IS_GAMEPLAY_CAM_RENDERING') then return 'why the gameplay camera is not rendering' end "
        "local c, r, fov = n('CAM::GET_GAMEPLAY_CAM_COORD'), n('CAM::GET_GAMEPLAY_CAM_ROT', 2), n('CAM::GET_GAMEPLAY_CAM_FOV') "
        "if not (fov >= 10 and fov <= 130) then return 'why the field of view is ' .. fov end "
        "local fc, fr, ff = n('CAM::GET_FINAL_RENDERED_CAM_COORD'), n('CAM::GET_FINAL_RENDERED_CAM_ROT', 2), n('CAM::GET_FINAL_RENDERED_CAM_FOV') "
        "local out = {string.format('window %.0fx%.0f, camera %.2f %.2f %.2f turn %.2f %.2f %.2f fov %.2f, rendered %.2f %.2f %.2f turn %.2f %.2f %.2f "
        "fov %.2f, frame %.1f ms', w, h, c.x, c.y, c.z, r.x, r.y, r.z, fov, fc.x, fc.y, fc.z, fr.x, fr.y, fr.z, ff, n('MISC::GET_FRAME_TIME') * 1000)} "
        "local function at(p, turn) local a = r.z + math.rad(turn) "
        "return {x = c.x - math.sin(a) * p[1] + math.cos(a) * p[2], y = c.y + math.cos(a) * p[1] + math.sin(a) * p[2], z = c.z + p[3]} end "
        "for _, p in ipairs({{5, 0, 0}, {5, -1.5, 0.8}, {5, 1.5, -0.8}, {15, 0, 0}, {15, -5, 2}, {15, 5, -2}, {40, 0, 0}, {40, -14, 7}, {40, 14, -7}}) do "
        "local bx, by, q = vh.buffer(16), vh.buffer(16), at(p, 0) "
        "local ok = n('GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD', q, bx, by) "
        "local x, y = dd.project(q) local tx, ty = dd.project(at(p, -20)) "
        "out[#out + 1] = string.format('%d %.4f %.4f %.4f %.4f %.4f %.4f', ok and 1 or 0, bx:f32(0), by:f32(0), x or -9, y or -9, tx or -9, ty or -9) end "
        "return table.concat(out, ';')";
    // Right after loading the game can put the player back in the penthouse, so each try starts outdoors
    std::string got;
    int moves = 0;
    bool outdoors = false;
    for (const ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end;) {
        moves += spriteOutdoors();
        got = lua(kMeasure);
        if (!debugDrawAnswered(got)) return;
        outdoors = drive::flat(ENTITY::GET_ENTITY_COORDS(me(), TRUE), kRoad) <= 50.f;
        if (outdoors && got.rfind("why ", 0)) break;
        pump(1000);
    }
    snprintf(d, sizeof(d), "%d moves, outdoors %d", moves, outdoors);
    stInfo("debugdraw: outdoors", d);
    if (!outdoors) return stInfo("debugdraw SETUP", "the player did not stay outdoors: nothing was tested");
    if (got.rfind("why ", 0) == 0) return stInfo("debugdraw SETUP", (got.substr(4) + ": nothing was tested").c_str());

    std::vector<std::string> rows;
    for (size_t i = 0, e; i <= got.size(); i = e + 1) {
        e = std::min(got.find(';', i), got.size());
        rows.push_back(got.substr(i, e - i));
    }
    stInfo("debugdraw: camera", rows[0].c_str());
    int answered = 0, agree = 0, missed = 0;
    float worst = 0, least = 9, lo[2] = {9, 9}, hi[2] = {-9, -9}, top[2] = {}, under[2] = {};
    for (size_t i = 1; i < rows.size(); i++) {
        int ok = 0;
        float g[2] = {}, o[2] = {}, t[2] = {};  // the game's, ours, ours with the camera turned
        const bool read = sscanf_s(rows[i].c_str(), "%d %f %f %f %f %f %f", &ok, &g[0], &g[1], &o[0], &o[1], &t[0], &t[1]) == 7;
        const float off = std::max(fabsf(g[0] - o[0]), fabsf(g[1] - o[1])), turned = std::max(fabsf(g[0] - t[0]), fabsf(g[1] - t[1]));
        snprintf(d, sizeof(d), "game %d %.4f %.4f, ours %.4f %.4f (off %.4f), turned 20 degrees %.4f %.4f (off %.4f)", ok, g[0], g[1], o[0], o[1], off,
                 t[0], t[1], turned);
        stInfo(("debugdraw: point " + std::to_string(i)).c_str(), read ? d : rows[i].c_str());
        // Not an answer: false, or no place on a screen
        if (!read || !ok || !(fabsf(g[0]) <= 2.f && fabsf(g[1]) <= 2.f)) continue;
        answered++, agree += off <= 0.02f, missed += turned > 0.02f;
        worst = std::max(worst, off), least = std::min(least, turned);
        for (int k = 0; k < 2; k++) {
            lo[k] = std::min(lo[k], g[k]), hi[k] = std::max(hi[k], g[k]);
            top[k] += (o[k] - 0.5f) * (g[k] - 0.5f), under[k] += (g[k] - 0.5f) * (g[k] - 0.5f);
        }
    }
    snprintf(d, sizeof(d), "%d of %zu points answered, ours is the game's times %.3f across and %.3f down from the middle", answered, rows.size() - 1,
             under[0] > 0 ? top[0] / under[0] : 0.f, under[1] > 0 ? top[1] / under[1] : 0.f);
    stInfo("debugdraw: scale", d);
    // The points are spread over the window, so one place for all of them is no answer either
    if (answered < 6 || (hi[0] - lo[0] < 0.01f && hi[1] - lo[1] < 0.01f)) {
        stInfo("debugdraw SETUP", "the game's native did not answer for enough points: the maths was not tested, look at the pictures");
    } else {
        snprintf(d, sizeof(d), "%d of %d within 0.02, the worst is %.4f off", agree, answered, worst);
        check("debugdraw: project gives the game's own screen points", agree == answered, d);
        snprintf(d, sizeof(d), "%d of %d miss by more than 0.02, the nearest is %.4f off", missed, answered, least);
        check("debugdraw: with the camera turned 20 degrees they miss", missed == answered, d);
    }

    // A ped 10 m ahead of the camera and 1 m to the right, clear of the player
    const std::string ped = lua(
        "local dd, n = require('debugdraw'), vh.native local c, a = n('CAM::GET_GAMEPLAY_CAM_COORD'), n('CAM::GET_GAMEPLAY_CAM_ROT', 2).z "
        "local me = n('ENTITY::GET_ENTITY_COORDS', n('PLAYER::PLAYER_PED_ID'), true) "
        "local model = vh.find_model('a_m_y_aa_tourist_casual_mixed_mid_00') "
        "DD_PED = model and vh.spawn_ped(model, {x = c.x - math.sin(a) * 10 + math.cos(a), y = c.y + math.cos(a) * 10 + math.sin(a), z = me.z}, 0) "
        "if not DD_PED then return 'none' end n('ENTITY::FREEZE_ENTITY_POSITION', DD_PED, true) "
        "vh.on_frame(function() DD_DREW = dd.entity(DD_PED, 'TEST PED', {box = true, color = 0xFF00FFFF}) end) dd.show(true) return 'ok'");
    if (!debugDrawAnswered(ped)) return;
    if (ped != "ok") return stInfo("debugdraw SETUP", "the ped did not spawn: the box and the pictures were not tested");
    pump(2000);
    const std::string drew = lua(
        "local n = vh.native local at = n('ENTITY::GET_ENTITY_COORDS', DD_PED, true) local x, y, m = require('debugdraw').project(at) "
        "return string.format('%s ped at %.2f %.2f %.2f, on the screen %.3f %.3f, %.1f m ahead, idle camera %s', tostring(DD_DREW), at.x, at.y, at.z, "
        "x or -9, y or -9, m or -9, tostring(n('CAM::IS_CINEMATIC_IDLE_CAM_RENDERING')))");
    if (!debugDrawAnswered(drew)) return;
    if (drive::flat(ENTITY::GET_ENTITY_COORDS(me(), TRUE), kRoad) > 50.f || drew.find("idle camera true") != std::string::npos)
        return stInfo("debugdraw SETUP", ("the player was moved or the idle camera came on: the box and the pictures were not tested, " + drew).c_str());
    check("debugdraw: a ped gets its box and label", drew.rfind("true ", 0) == 0, drew.c_str());
    if (!shot("debugdraw-ped", "overlay")) stInfo("debugdraw SETUP", "no overlay picture");
    if (!shot("debugdraw-window")) stInfo("debugdraw SETUP", "no window picture");
    if (!debugDrawAnswered(lua("require('debugdraw').show(false) return 'ok'"))) return;
    pump(300);
    const std::string off = lua("return tostring(DD_DREW)");
    if (!debugDrawAnswered(off)) return;
    check("debugdraw: turned off it draws nothing", off == "false", off.c_str());
}
void selftestDebugDraw() {
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("debugdraw SETUP", "no ViceLua.asi: nothing was tested");
    if (GetFileAttributesW(besideMe(L"scripts\\xray\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)
        return stInfo("debugdraw SETUP", "the xray mod is not installed: nothing was tested");
    eventSubscribe(g_module, "vicehook.lua.result", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    debugDrawRun();
    // The mod as it was, whatever ended the part
    modLua("xray", "require('debugdraw').show(false) if DD_PED then vh.delete_entity(DD_PED) end DD_PED = nil return 'ok'");
}
// part "nav" (B71): examples/errand is in scripts\errand and its nav is the library built into ViceLua. A ped walks 20 m and a car with a
// driver goes about 80 m up the road, and both trips have to end as "arrived" with the ped or car really there. The control is a second
// ped and a second car with the same trips and FREEZE_ENTITY_POSITION on: both have to end as "gave_up, stuck" after two new tries (18 s
// and 45 s). All four are logged once a second. What isn't the library's doing is SETUP and not FAIL: a ped or car held up on its way, a driver
// that died or got out, a frozen one that moved, a car still on its way at the end, a paused or slow game, or a player who isn't outdoors near
// a road. A ped or car that never set off is a FAIL. on_end has to run once for each trip that ended. Only tested offline (examples/errand/test.lua):
// lost, timeout, replaced, stop, the marker, run, style, offroad, and that a new try gets a stuck one going again.
bool navAnswered(const std::string& s, const std::string& part = "nav", const std::string& mod = "errand") {  // false: SETUP or FAIL is logged and the part is over
    if (s == "error: no answer") return stInfo((part + " SETUP").c_str(), ("the " + mod + " mod did not answer: the rest was not tested").c_str()), false;
    if (s.rfind("error: ", 0) == 0) return check((part + ": the " + mod + " mod and its library run").c_str(), false, s.c_str()), false;
    return true;
}
std::vector<std::string> navSplit(const std::string& s, char by) {
    std::vector<std::string> r;
    for (size_t i = 0, e; i <= s.size(); i = e + 1) {
        e = std::min(s.find(by, i), s.size());
        r.push_back(s.substr(i, e - i));
    }
    return r;
}
void navRun() {
    char d[600];
    auto lua = [](const char* code) { return modLua("errand", code); };
    auto isFile = [](const wchar_t* f) { return GetFileAttributesW(besideMe(f).c_str()) != INVALID_FILE_ATTRIBUTES; };
    auto nearRoad = [] { return drive::flat(ENTITY::GET_ENTITY_COORDS(me(), TRUE), kRoad) <= 50.f; };
    if (isFile(L"scripts\\errand\\nav.lua") || isFile(L"scripts\\lib\\nav.lua"))
        return stInfo("nav SETUP", "a nav.lua in scripts is used instead of the built-in library: nothing was tested");
    // An error in the library names its file
    const std::string from = lua("return select(2, pcall(require('nav').road, setmetatable({}, {__index = function() error('here', 2) end})))");
    if (!navAnswered(from)) return;
    stInfo("nav library", from.c_str());
    if (from.rfind("lib/nav.lua:", 0)) return stInfo("nav SETUP", "the mod did not load the built-in library: nothing was tested");

    // Right after loading the game can put the player back in the penthouse, so each try starts outdoors. NAV has the places: the road
    // near the player, the road about 80 m on, and lines for the peds beside the road, on the player's side and at least 6 m from its middle.
    const char* kPlaces =
        "local nav, n = require('nav'), vh.native local me = n('PLAYER::PLAYER_PED_ID') "
        "if n('ENTITY::IS_ENTITY_DEAD', me) then return 'why the player is dead' end "
        "if n('PED::IS_PED_IN_ANY_VEHICLE', me, false, false, false) then return 'why the player is in a vehicle' end "
        "local at = n('ENTITY::GET_ENTITY_COORDS', me, true) local road = nav.road(at, 200) "
        "if not road then return 'why there is no road within 200 m' end "
        "local dx, dy = -math.sin(road.heading), math.cos(road.heading) "
        "local function on(p, along, side, up) return {x = p.x + dx * along + dy * side, y = p.y + dy * along - dx * side, z = p.z + (up or 0)} end "
        "local far = nav.road(on(road.pos, 80, 0), 40) if not far then return 'why there is no road 80 m on' end "
        "local gap = math.sqrt((far.pos.x - road.pos.x) ^ 2 + (far.pos.y - road.pos.y) ^ 2) "
        "if gap < 40 then return 'why the road 80 m on is the same place' end "
        "local rx, ry = at.x - road.pos.x, at.y - road.pos.y local along, side = rx * dx + ry * dy, rx * dy - ry * dx "
        "local way, by = side < 0 and -1 or 1, math.max(math.abs(side) + 3, 6) local walk = {x = road.pos.x, y = road.pos.y, z = at.z} "
        "NAV = {heading = road.heading, all = {}, goal = far.pos, t = {}, "
        "spots = {car = on(road.pos, 0, 0, 0.5), icecar = on(road.pos, -15, 0, 0.5), ped = on(walk, along, way * by), "
        "iceped = on(walk, along, way * (by + 3))}, "
        "ends = {ped = on(walk, along + 20, way * by), iceped = on(walk, along + 20, way * (by + 3)), car = far.pos, icecar = far.pos}} "
        "local p = nav.pavement(on(road.pos, 20, 0)) "
        "local s = p and string.format('%.1f %.1f %.1f, %.1f m from the place asked for', p.x, p.y, p.z, "
        "math.sqrt((p.x - on(road.pos, 20, 0).x) ^ 2 + (p.y - on(road.pos, 20, 0).y) ^ 2)) or 'nothing' "
        "return string.format('player %.1f %.1f %.1f, road %.1f %.1f %.1f heading %.2f, goal %.1f %.1f %.1f, %.1f m apart;%s', at.x, at.y, at.z, "
        "road.pos.x, road.pos.y, road.pos.z, road.heading, far.pos.x, far.pos.y, far.pos.z, gap, s)";
    std::string got;
    int moves = 0;
    bool outdoors = false;
    for (const ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end;) {
        moves += spriteOutdoors();
        got = lua(kPlaces);
        if (!navAnswered(got)) return;
        outdoors = nearRoad();
        if (outdoors && got.rfind("why ", 0)) break;
        pump(1000);
    }
    snprintf(d, sizeof(d), "%d moves, outdoors %d", moves, outdoors);
    stInfo("nav: outdoors", d);
    if (!outdoors) return stInfo("nav SETUP", "the player did not stay outdoors: nothing was tested");
    if (got.rfind("why ", 0) == 0) return stInfo("nav SETUP", (got.substr(4) + ": nothing was tested").c_str());
    const std::vector<std::string> places = navSplit(got, ';');
    stInfo("nav: places", places[0].c_str());
    stInfo("nav: pavement gives", places.size() > 1 ? places[1].c_str() : "no answer");  // only logged, no check

    // One at a time, a model can take a while to load
    const char* kNames[] = {"ped", "iceped", "car", "icecar"};
    for (const char* name : kNames) {
        const std::string code = std::string("local k, n = '") + name + "', vh.native local s = NAV.spots[k] local v "
            "local function keep(e) if e then NAV.all[#NAV.all + 1] = e end return e end "
            "if k:find('car') then local m = vh.find_model('banshee') v = m and keep(vh.spawn_vehicle(m, s, NAV.heading)) "
            "if not v then return 'no car' end end "
            "local m = vh.find_model('a_m_y_aa_tourist_casual_mixed_mid_00') local p = m and keep(vh.spawn_ped(m, s, NAV.heading)) "
            "if not p then return 'no ped' end if v then n('PED::SET_PED_INTO_VEHICLE', p, v, -1) end "
            "NAV.t[k] = {ped = p, car = v, body = v or p, tries = 0} return 'ok'";
        const std::string s = lua(code.c_str());
        if (!navAnswered(s)) return;
        if (s != "ok") return stInfo("nav SETUP", (std::string(name) + ": " + s + " spawned, nothing was tested").c_str());
    }
    pump(2000);  // they land
    const std::string ready = lua(
        "local n = vh.native for k, t in pairs(NAV.t) do if n('ENTITY::IS_ENTITY_DEAD', t.ped) then return k .. ' is dead' end "
        "if t.car and not n('PED::IS_PED_IN_VEHICLE', t.ped, t.car, false, false, false) then return k .. ' has no driver in it' end end "
        "n('ENTITY::FREEZE_ENTITY_POSITION', NAV.t.iceped.body, true) n('ENTITY::FREEZE_ENTITY_POSITION', NAV.t.icecar.body, true) return 'ok'");
    if (!navAnswered(ready)) return;
    if (ready != "ok") return stInfo("nav SETUP", (ready + ": nothing was tested").c_str());
    // Each trip keeps where it began and, when it ends, how long it took and how far it still was, measured here and not by the library
    const std::string began = lua(
        "local nav, n = require('nav'), vh.native local out = {} "
        "local function flat(a, b) return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2) end NAV.flat = flat "
        "for _, k in ipairs({'ped', 'iceped', 'car', 'icecar'}) do local t, why = NAV.t[k] t.goal = NAV.ends[k] "
        "t.from = n('ENTITY::GET_ENTITY_COORDS', t.body, true) t.was = vh.game_time() "
        "local o = {on_stuck = function() t.tries = t.tries + 1 end, on_end = function() t.ended = (t.ended or 0) + 1 t.took = vh.game_time() - t.was "
        "t.rest = flat(n('ENTITY::GET_ENTITY_COORDS', t.body, true), t.goal) end} "
        "if t.car then t.trip, why = nav.drive(t.ped, t.car, t.goal, o) else t.trip, why = nav.walk(t.ped, t.goal, o) end "
        "out[#out + 1] = k .. ' ' .. (t.trip and string.format('%.1f m to go', flat(t.from, t.goal)) or 'no trip, ' .. tostring(why)) end "
        "return table.concat(out, ', ')");
    if (!navAnswered(began)) return;
    check("nav: all four trips start", began.find("no trip") == std::string::npos, began.c_str());
    if (began.find("no trip") != std::string::npos) return;

    // state reason, metres moved from the start, metres to go, seconds, new tries, fit (alive and in the car), seconds in one place, then the place and speed
    const char* kLook =
        "local n, out = vh.native, {} for _, k in ipairs({'ped', 'iceped', 'car', 'icecar'}) do local t = NAV.t[k] local s, r = t.trip:state() "
        "if not n('ENTITY::DOES_ENTITY_EXIST', t.body) or not n('ENTITY::DOES_ENTITY_EXIST', t.ped) then return 'why ' .. k .. ' is gone' end "
        "local at = n('ENTITY::GET_ENTITY_COORDS', t.body, true) "
        "local fit = not n('ENTITY::IS_ENTITY_DEAD', t.ped) and (not t.car or n('PED::IS_PED_IN_VEHICLE', t.ped, t.car, false, false, false)) "
        "t.moved = math.max(t.moved or 0, NAV.flat(at, t.from)) local now = vh.game_time() "
        "if not t.spot or NAV.flat(at, t.spot) >= (t.car and 3 or 1) then t.spot, t.since = at, now end "
        "out[#out + 1] = string.format('%s %s %.1f %.1f %.1f %d %d %.1f at %.1f %.1f %.1f, %.1f m/s', s, r and r:gsub(' ', '_') or '-', t.moved, "
        "t.rest or NAV.flat(at, t.goal), (t.took or now - t.was) / 1000, t.tries, fit and 1 or 0, (now - t.since) / 1000, at.x, at.y, at.z, "
        "n('ENTITY::GET_ENTITY_SPEED', t.body)) end return table.concat(out, ';')";
    struct Seen { char state[16], reason[24]; float moved, left, took; int tries, fit; float still; } seen[4] = {};
    bool stayed = true;
    for (const ULONGLONG end = GetTickCount64() + 100000; GetTickCount64() < end;) {
        pump(1000);
        got = lua(kLook);
        if (!navAnswered(got)) return;
        if (got.rfind("why ", 0) == 0) return stInfo("nav SETUP", (got.substr(4) + ", the game took it: the rest was not tested").c_str());
        const std::vector<std::string> rows = navSplit(got, ';');
        int going = 0;
        for (int i = 0; i < 4; i++) {
            Seen& s = seen[i];
            if ((int)rows.size() != 4 || sscanf_s(rows[i].c_str(), "%15s %23s %f %f %f %d %d %f", s.state, (unsigned)sizeof(s.state), s.reason,
                                                  (unsigned)sizeof(s.reason), &s.moved, &s.left, &s.took, &s.tries, &s.fit,
                                                  &s.still) != 8)
                return stInfo("nav SETUP", ("the part can't read its own line: " + got).c_str());
            stInfo((std::string("nav: ") + kNames[i]).c_str(), rows[i].c_str());
            going += !strcmp(s.state, "going");
        }
        stayed = stayed && nearRoad();
        if (!going || !stayed) break;
    }
    if (!stayed) return stInfo("nav SETUP", "the player was moved away from the road: the trips were not tested");
    pump(1000);  // time for an on_end that comes twice
    const std::string ends = lua(
        "local out, bad = {}, '' for _, k in ipairs({'ped', 'iceped', 'car', 'icecar'}) do local t = NAV.t[k] "
        "local going = t.trip:state() == 'going' if not going then t.trip:stop() end "
        "if (t.ended or 0) ~= (going and 0 or 1) then bad = 'wrong: ' end "
        "out[#out + 1] = k .. ' ' .. (t.ended or 0) .. (going and ' (still going)' or '') end return bad .. table.concat(out, ', ')");
    if (!navAnswered(ends)) return;
    check("nav: on_end ran once for each trip that ended", ends.rfind("wrong: ", 0) != 0, ends.c_str());
    for (int i = 0; i < 4; i++) {
        const Seen& s = seen[i];
        const bool car = i >= 2, frozen = i % 2 == 1, arrived = !strcmp(s.state, "arrived");
        const bool stuck = !strcmp(s.state, "gave_up") && !strcmp(s.reason, "stuck");
        const bool going = !strcmp(s.state, "going");
        const float tries = car ? 45.f : 18.f;  // seconds: three tries of stuck_ms
        // It set off, then stood in one place for a whole stuck_ms, well short of the goal: something was in the way
        const bool heldUp = stuck && s.moved > 1.f && s.left > (car ? 20.f : 5.f) && s.still >= (car ? 13.f : 4.f);
        snprintf(d, sizeof(d), "%s %s after %.1f s, moved %.1f m, %.1f m to go, %d new tries, %.1f s in one place", s.state, s.reason, s.took,
                 s.moved, s.left, s.tries, s.still);
        const std::string setup = std::string("the ") + (frozen ? "frozen " : "") + (car ? "car" : "ped");
        if (frozen && s.moved > 1.f) {
            stInfo("nav SETUP", (setup + " moved, so it is no control: " + d).c_str());
        } else if (!arrived && !stuck && !s.fit) {
            stInfo("nav SETUP", (setup + (car ? "'s driver died or got out: " : " died: ") + d).c_str());
        } else if (going && (frozen ? s.took < tries + 5.f : s.left > (car ? 8.f : 2.f) && s.still < tries + 5.f)) {
            stInfo("nav SETUP", (setup + " was still going at the end, too far away or too little game time (paused or slow): " + d).c_str());
        } else if (frozen) {
            check(car ? "nav: the frozen car gives up as stuck" : "nav: the frozen ped gives up as stuck",
                  stuck && s.tries == 2 && s.took >= tries - 0.5f && s.took <= tries + 5.f, d);
        } else if (heldUp) {
            stInfo("nav SETUP", (setup + " set off and was held up on the way: " + d).c_str());
        } else {
            check(car ? "nav: the car arrives" : "nav: the ped arrives", arrived && s.left <= (car ? 8.f : 2.f) && s.moved > (car ? 25.f : 10.f), d);
        }
    }
}
void selftestNav() {
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("nav SETUP", "no ViceLua.asi: nothing was tested");
    if (GetFileAttributesW(besideMe(L"scripts\\errand\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)
        return stInfo("nav SETUP", "the errand mod is not installed: nothing was tested");
    eventSubscribe(g_module, "vicehook.lua.result", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    navRun();
    // The mod as it was, whatever ended the part. A spawn that answered late is in the list by now
    modLua("errand",
           "if NAV then for _, t in pairs(NAV.t) do if t.trip then t.trip:stop() end end "
           "for _, e in ipairs(NAV.all) do vh.delete_entity(e) end end NAV = nil return 'ok'");
}
// part "hudkit": B71, the built-in hudkit library, in the mod examples/getaway. A yellow bar is put at the top right and a magenta one at the
// bottom left, one of them hidden, and then the other: each picture is the control of the other. A 2 s timer has to call its function
// once and not before. A question is answered by Enter and then by Backspace through the run script, and by nothing before that. Its
// text is green in a third picture, and the first two have to show no green in that place. A key that never came or came by itself, a
// game clock that stands still and a frame over 500 ms are SETUP. A shorter slow frame only widens the timer's limits by its length.
int g_hudKitKeys[2];  // Enter and Backspace presses that reached this plugin
void hudKitKeys(DWORD vk, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (!isUpNow && (vk == VK_RETURN || vk == VK_BACK)) g_hudKitKeys[vk == VK_BACK]++;
}
bool hudKitAnswered(const std::string& s) {  // false: SETUP or FAIL is logged and the part is over
    if (s == "error: no answer") return stInfo("hudkit SETUP", "the getaway mod did not answer: the checks from here on were not run"), false;
    if (s.rfind("error: ", 0) == 0) return check("hudkit: the mod runs without an error", false, s.c_str()), false;
    return true;
}
void hudKitRun() {
    char d[200];
    auto lua = [](const char* code) { return modLua("getaway", code); };
    for (const wchar_t* own : {L"scripts\\getaway\\hudkit.lua", L"scripts\\lib\\hudkit.lua"})
        if (GetFileAttributesW(besideMe(own).c_str()) != INVALID_FILE_ATTRIBUTES)
            return stInfo("hudkit SETUP", "a hudkit.lua in the scripts folder is used instead of the built-in one: nothing was tested");
    const std::string from = lua(
        "local bad = setmetatable({}, {__index = function() error('here', 2) end}) "
        "return (select(2, pcall(require('hudkit').label, 'x', bad)):match('^[^:]+'))");
    if (!hudKitAnswered(from)) return;
    check("hudkit: the library is the built-in one", from == "lib/hudkit.lua", from.c_str());

    // The pictures
    std::string got = lua(
        "local kit = require('hudkit') kit.clear() K_BAR, K_SIZE = kit.theme.bar, kit.theme.size kit.theme.bar = 0.05 "
        "if not K_WATCH then K_WATCH = true vh.on_frame(function() local now = vh.game_time() "
        "K_LONG = math.max(K_LONG or 0, now - (K_LAST or now)) K_LAST = now end) end "
        "K_RIGHT = kit.bar('RIGHT', 1, {at = 'top right', color = 0xFFFF00FF}) "
        "K_LEFT = kit.bar('LEFT', 1, {at = 'bottom left', color = 0xFF00FFFF}) K_LEFT:hide() return 'ok'");
    if (!hudKitAnswered(got)) return;
    pump(500);
    if (!shot("hudkit-right", "overlay")) stInfo("hudkit SETUP", "no overlay picture");
    if (!hudKitAnswered(lua("K_RIGHT:hide() K_LEFT:show() return 'ok'"))) return;
    pump(500);
    if (!shot("hudkit-left", "overlay")) stInfo("hudkit SETUP", "no overlay picture");

    // The timer, against the game's clock. A new timer's first step is the whole frame it was made in, so the frame the picture made slow
    // has to be over first, and K_LONG says how long the longest frame since then was
    pump(300);
    got = lua(
        "local kit = require('hudkit') kit.clear() kit.theme.bar = K_BAR K_CALLS, K_FROM, K_LONG, K_AT = 0, vh.game_time(), 0, nil "
        "K_TIMER = kit.timer('Timer', 2, function() K_CALLS = K_CALLS + 1 K_AT = K_AT or vh.game_time() - K_FROM end) return 'ok'");
    if (!hudKitAnswered(got)) return;
    pump(1000);
    got = lua("return string.format('%d %.0f %.0f %.0f', K_CALLS, vh.game_time() - K_FROM, K_TIMER:seconds() * 1000, K_LONG)");
    if (!hudKitAnswered(got)) return;
    int calls = -1, passed = 0, left = 0, longest = 0;
    sscanf_s(got.c_str(), "%d %d %d %d", &calls, &passed, &left, &longest);
    snprintf(d, sizeof(d), "%d calls, %d ms of game time passed, %d ms left, longest frame %d ms", calls, passed, left, longest);
    if (passed < 200 || passed > 1700) {
        stInfo("hudkit SETUP", (std::string("the game's clock did not move about a second: the timer was not tested, ") + d).c_str());
    } else if (longest > 500) {
        stInfo("hudkit SETUP", (std::string("a frame took over 500 ms: the timer was not tested, ") + d).c_str());
    } else {
        check("hudkit: a 2 s timer waits", calls == 0 && abs(passed + left - 2000) <= std::max(250, longest + 20), d);
        for (const ULONGLONG end = GetTickCount64() + 10000; GetTickCount64() < end;) {
            got = lua("return tostring(K_CALLS)");
            if (!hudKitAnswered(got)) return;
            if (got != "0") break;
            pump(100);
        }
        pump(1000);
        got = lua("return string.format('%d %.0f %.0f %.0f %s', K_CALLS, K_AT or -1, vh.game_time() - K_FROM, K_LONG, tostring(K_TIMER:shown()))");
        if (!hudKitAnswered(got)) return;
        int at = -1;
        sscanf_s(got.c_str(), "%d %d %d %d", &calls, &at, &passed, &longest);
        const bool gone = got.find(" false") != std::string::npos;
        snprintf(d, sizeof(d), "%d calls, the first at %d ms, %d ms of game time passed, longest frame %d ms, %s", calls, at, passed, longest,
                 gone ? "not shown" : "still shown");
        if (calls == 0 && passed < 2000)
            stInfo("hudkit SETUP", (std::string("the game's clock did not get to 2 s: the timer's end was not tested, ") + d).c_str());
        else if (longest > 500 && calls == 1 && gone)  // only the time can be wrong because of it
            stInfo("hudkit SETUP", (std::string("a frame took over 500 ms: the time of the timer's end was not tested, ") + d).c_str());
        else
            check("hudkit: the timer calls its function once, at 2 s, and goes away",
                  calls == 1 && at >= 2000 - std::max(100, longest + 20) && at <= 3000 && gone, d);
    }

    // The question. The run script answers a press even when its pipe failed, so the key is counted here too. An
    // answer has its question's number, so one left from the first question can't answer the second
    for (int k = 0; k < 2; k++) {
        const char *key = k ? "BACK" : "ENTER", *want = k ? "2 false" : "1 true";
        const int first = g_hudKitKeys[0] + g_hudKitKeys[1];
        const std::string ask = std::string("local kit = require('hudkit') kit.clear() kit.theme.size = 0.03 K_SAID = 'nothing' "
                                            "kit.ask('TEST QUESTION', function(yes) K_SAID = '") + (k ? "2" : "1") +
                                " ' .. tostring(yes) end, {color = 0x00FF00FF}) return 'ok'";
        got = lua(ask.c_str());
        if (!hudKitAnswered(got)) return;
        pump(1000);
        if (!k) {
            const std::string early = lua("return K_SAID");  // answered already: there is nothing to picture, and the check below says so
            if (!hudKitAnswered(early)) return;
            if (early == "nothing" && !shot("hudkit-ask", "overlay")) stInfo("hudkit SETUP", "no overlay picture");
        }
        const std::string before = lua("return K_SAID");
        if (!hudKitAnswered(before)) return;
        const int had = g_hudKitKeys[k];
        if (g_hudKitKeys[0] + g_hudKitKeys[1] != first)
            return stInfo("hudkit SETUP", ("Enter or Backspace came before the run script's key: the question was not tested, answer " + before).c_str());
        const bool sent = press(key);
        pump(300);
        const std::string said = lua("return K_SAID");
        if (!hudKitAnswered(said)) return;
        snprintf(d, sizeof(d), "%s before the key, %s after it, %d presses of %s seen", before.c_str(), said.c_str(), g_hudKitKeys[k] - had, key);
        if (!sent || g_hudKitKeys[k] == had) return stInfo("hudkit SETUP", (std::string("the key never came: the question was not tested, ") + d).c_str());
        check(k ? "hudkit: Backspace answers a question with no" : "hudkit: Enter answers a question with yes", before == "nothing" && said == want, d);
    }
}
void selftestHudKit() {
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("hudkit SETUP", "no ViceLua.asi: nothing was tested");
    if (GetFileAttributesW(besideMe(L"scripts\\getaway\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)
        return stInfo("hudkit SETUP", "the getaway mod is not installed: nothing was tested");
    eventSubscribe(g_module, "vicehook.lua.result", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    keyboardHandlerRegister(hudKitKeys);
    hudKitRun();
    keyboardHandlerUnregister(hudKitKeys);
    // The mod as it was, whatever ended the part
    modLua("getaway", "local kit = require('hudkit') kit.clear() kit.theme.bar, kit.theme.size = K_BAR or kit.theme.bar, K_SIZE or kit.theme.size return 'ok'");
}
// part "npc" (B71): examples/lookout is in scripts\lookout and its npc is the library built into ViceLua. Six characters on two lines
// beside the road: one goes 20 m, one follows the player from 20 m away, one walks 7 m to its post and guards it, one stands 10 m from that
// post, and one leaves. The controls: a frozen one with the same 20 m has to give up as stuck (18 s) with no on_arrive, and the guard has to
// leave the one near its post alone until its side becomes "enemy". Then the guard has to kill it and stay on guard. Everyone is logged once
// a second. What isn't the library's doing is SETUP and not FAIL: one that was held up or still on its way, or died early, a frozen one that
// moved, an enemy that something else killed or that was still alive after 45 s, a paused or slow game, or a player who isn't outdoors near a
// road. One that never moved more than 1 m is a FAIL, and so is a leaver that is deleted near the player. Only tested offline
// (examples/lookout/test.lua): callbacks that remove, spawn, clear or give orders, a post above the ground, a side that changes in a fight, a wrong option to go, the delete at 60 m after leave (the log
// may show it), fight() itself, an enemy guard against the player, go and guard of a group, a follower that sets off again when its target
// moves away, and a guard that lets go at 1.5 times the radius or that rests 10 s and tries again.
void npcRun() {
    char d[600];
    auto lua = [](const char* code) { return modLua("lookout", code); };
    auto answered = [](const std::string& s) { return navAnswered(s, "npc", "lookout"); };
    auto isFile = [](const wchar_t* f) { return GetFileAttributesW(besideMe(f).c_str()) != INVALID_FILE_ATTRIBUTES; };
    auto nearRoad = [] { return drive::flat(ENTITY::GET_ENTITY_COORDS(me(), TRUE), kRoad) <= 50.f; };
    for (const wchar_t* f : {L"scripts\\lookout\\npc.lua", L"scripts\\lib\\npc.lua", L"scripts\\lookout\\nav.lua", L"scripts\\lib\\nav.lua"})
        if (isFile(f)) return stInfo("npc SETUP", "an npc.lua or nav.lua in scripts is used instead of the built-in one: nothing was tested");
    // An error in the library names its file
    const std::string from = lua("return select(2, pcall(require('npc').spawn, 1, setmetatable({}, {__index = function() error('here', 2) end})))");
    if (!answered(from)) return;
    stInfo("npc library", from.c_str());
    if (from.rfind("lib/npc.lua:", 0)) return stInfo("npc SETUP", "the mod did not load the built-in library: nothing was tested");

    // Right after loading the game can put the player back in the penthouse, so each try starts outdoors. The lines are on the player's side
    // of the road and at least 6 m from its middle
    const char* kPlaces =
        "local nav, n = require('nav'), vh.native local me = n('PLAYER::PLAYER_PED_ID') "
        "if n('ENTITY::IS_ENTITY_DEAD', me) then return 'why the player is dead' end "
        "if n('PED::IS_PED_IN_ANY_VEHICLE', me, false, false, false) then return 'why the player is in a vehicle' end "
        "local at = n('ENTITY::GET_ENTITY_COORDS', me, true) local road = nav.road(at, 200) "
        "if not road then return 'why there is no road within 200 m' end "
        "local dx, dy = -math.sin(road.heading), math.cos(road.heading) local rx, ry = at.x - road.pos.x, at.y - road.pos.y "
        "local along, side = rx * dx + ry * dy, rx * dy - ry * dx local way, by = side < 0 and -1 or 1, math.max(math.abs(side) + 3, 6) "
        "local function on(a, line) local s = way * (by + line) "
        "return {x = road.pos.x + dx * (along + a) + dy * s, y = road.pos.y + dy * (along + a) - dx * s, z = at.z} end "
        "NPC = {heading = road.heading, t = {}, peds = {}, list = {}, "
        "spots = {goer = on(0, 0), frozen = on(0, 3), follower = on(-20, 0), guard = on(-4, 3), foe = on(-21, 3), leaver = on(24, 3)}, "
        "goals = {goer = on(20, 0), frozen = on(20, 3), guard = on(-11, 3)}} "
        "return string.format('player %.1f %.1f %.1f, %.1f m from the middle of the road, heading %.2f', at.x, at.y, at.z, side, road.heading)";
    std::string got;
    int moves = 0;
    bool outdoors = false;
    for (const ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end;) {
        moves += spriteOutdoors();
        got = lua(kPlaces);
        if (!answered(got)) return;
        outdoors = nearRoad();
        if (outdoors && got.rfind("why ", 0)) break;
        pump(1000);
    }
    snprintf(d, sizeof(d), "%d moves, outdoors %d", moves, outdoors);
    stInfo("npc: outdoors", d);
    if (!outdoors) return stInfo("npc SETUP", "the player did not stay outdoors: nothing was tested");
    if (got.rfind("why ", 0) == 0) return stInfo("npc SETUP", (got.substr(4) + ": nothing was tested").c_str());
    stInfo("npc: places", got.c_str());

    enum { kGoer, kFrozen, kFollower, kGuard, kFoe, kLeaver, kCount };
    const char* kNames[kCount] = {"goer", "frozen", "follower", "guard", "foe", "leaver"};
    for (const char* name : kNames) {  // one at a time, a model can take a while to load
        const std::string code = std::string("local k = '") + name + "' local t = {ev = {}} "
            "local function note(what) return function(_, why) t.ev[#t.ev + 1] = what .. (why and '_' .. why:gsub(' ', '_') or '') "
            "if t.was and not t.took then t.took = vh.game_time() - t.was end end end "
            "local o = {name = k, heading = NPC.heading, on_death = note('death'), on_arrive = note('arrive'), on_give_up = note('give_up')} "
            "if k == 'follower' then o.side, o.on_near = 'friend', note('near') end "
            "if k == 'guard' then o.side, o.weapon = 'friend', 0x29EB8AE0 end "
            "local who, why = require('npc').spawn(k == 'guard' and 's_m_x_aa_privatesecurityhighend_00' or "
            "'a_m_y_aa_tourist_casual_mixed_mid_00', NPC.spots[k], o) if not who then return 'why ' .. why end "
            "t.who, NPC.t[k] = who, t NPC.list[#NPC.list + 1], NPC.peds[#NPC.peds + 1] = who, who.ped "
            "return k .. ', side ' .. who:side() .. ', armed ' .. tostring(who.armed)";
        const std::string s = lua(code.c_str());
        if (!answered(s)) return;
        stInfo("npc: spawned", s.c_str());
        if (s.rfind("why ", 0) == 0) return stInfo("npc SETUP", (std::string(name) + " did not spawn, " + s.substr(4) + ": nothing was tested").c_str());
    }
    pump(2000);  // they land
    const std::string began = lua(
        "local n, t = vh.native, NPC.t for k, v in pairs(t) do if not v.who:alive() then return 'why ' .. k .. ' is gone or dead' end end "
        "n('ENTITY::FREEZE_ENTITY_POSITION', t.frozen.who.ped, true) "
        "local function flat(a, b) return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2) end NPC.flat = flat "
        "for _, v in pairs(t) do v.from, v.was = v.who:pos(), vh.game_time() end local out = {} "
        "local function gave(k, ok, why) out[#out + 1] = k .. ' ' .. (ok and t[k].who:order() or 'refused, ' .. tostring(why)) end "
        "gave('goer', t.goer.who:go(NPC.goals.goer)) gave('frozen', t.frozen.who:go(NPC.goals.frozen)) "
        "gave('follower', t.follower.who:follow('player')) gave('guard', t.guard.who:guard(NPC.goals.guard, 15)) "
        "gave('foe', t.foe.who:stay()) gave('leaver', t.leaver.who:leave()) return table.concat(out, ', ')");
    if (!answered(began)) return;
    if (began.rfind("why ", 0) == 0) return stInfo("npc SETUP", (began.substr(4) + ": nothing was tested").c_str());
    const bool took = began == "goer go, frozen go, follower follow, guard guard, foe stay, leaver leave";
    check("npc: all six take their orders", took, began.c_str());
    if (!took) return;

    // order, events, alive, in combat with anyone, the guard in combat with the foe, metres moved from the start, metres to go (to the player
    // for the follower and the leaver), seconds to the first event or until now, seconds in one place, deleted by the library, killed by the guard, then the place. All measured here and
    // not by the library. The last row is the game time since the orders, in seconds: it stands still while the game is paused
    const char* kLook =
        "local n, out = vh.native, {} local now, me = vh.game_time(), n('ENTITY::GET_ENTITY_COORDS', n('PLAYER::PLAYER_PED_ID'), true) "
        "for _, k in ipairs({'goer', 'frozen', 'follower', 'guard', 'foe', 'leaver'}) do local t = NPC.t[k] local at = t.who:pos() "
        "if at then t.at = at t.moved = math.max(t.moved or 0, NPC.flat(at, t.from)) "
        "if not t.spot or NPC.flat(at, t.spot) >= 1 then t.spot, t.since = at, now end end "
        "if at and not t.who:alive() and not t.by then local ok, by = pcall(n, 'PED::GET_PED_SOURCE_OF_DEATH', t.who.ped) "
        "t.by = ok and by ~= nil and by == NPC.t.guard.who.ped end at = t.at or t.from "
        "out[#out + 1] = string.format('%s %s %d %d %d %.1f %.1f %.1f %.1f %d %d at %.1f %.1f %.1f%s', t.who:order(), #t.ev > 0 and table.concat(t.ev, '+') or '-', "
        "t.who:alive() and 1 or 0, t.who:alive() and n('PED::IS_PED_IN_COMBAT', t.who.ped, nil) and 1 or 0, "
        "k == 'guard' and t.who:alive() and NPC.t.foe.who:alive() and n('PED::IS_PED_IN_COMBAT', t.who.ped, NPC.t.foe.who.ped) and 1 or 0, t.moved or 0, "
        "NPC.flat(at, NPC.goals[k] or (k == 'foe' and t.from) or me), (t.took or now - t.was) / 1000, (now - (t.since or now)) / 1000, "
        "t.who.removed and 1 or 0, t.by and 1 or 0, at.x, at.y, at.z, t.who:pos() and '' or ', no ped') end "
        "out[#out + 1] = string.format('%.1f', (now - NPC.t.goer.was) / 1000) return table.concat(out, ';')";
    struct Seen { char order[16], events[96]; int alive, combat, onFoe; float moved, left, took, still; int removed, byGuard; } seen[kCount] = {};
    float played = 0;  // seconds of game time since the orders
    auto look = [&] {  // false: SETUP or FAIL is logged and the part is over
        got = lua(kLook);
        if (!answered(got)) return false;
        const std::vector<std::string> rows = navSplit(got, ';');
        for (int i = 0; i < kCount; i++) {
            Seen& s = seen[i];
            if ((int)rows.size() != kCount + 1 ||
                sscanf_s(rows[i].c_str(), "%15s %95s %d %d %d %f %f %f %f %d %d", s.order, (unsigned)sizeof(s.order), s.events, (unsigned)sizeof(s.events),
                         &s.alive, &s.combat, &s.onFoe, &s.moved, &s.left, &s.took, &s.still, &s.removed, &s.byGuard) != 11)
                return stInfo("npc SETUP", ("the part can't read its own line: " + got).c_str()), false;
            stInfo((std::string("npc: ") + kNames[i]).c_str(), rows[i].c_str());
        }
        played = (float)atof(rows[kCount].c_str());
        stInfo("npc: game time", (rows[kCount] + " s").c_str());
        if (!nearRoad()) return stInfo("npc SETUP", "the player was moved away from the road: the rest was not tested"), false;
        return true;
    };
    auto had = [&](int i, const char* what) { return strstr(seen[i].events, what) != nullptr; };
    auto say = [&](int i) {
        const Seen& s = seen[i];
        snprintf(d, sizeof(d), "order %s, events %s, after %.1f s, moved %.1f m, %.1f m to go, %.1f s in one place%s, %.1f s of game time", s.order,
                 s.events, s.took, s.moved, s.left, s.still, s.removed ? ", deleted by the library" : "", played);
        return d;
    };
    int early = 0;  // looks with the guard in a fight with the other one while that is neutral
    for (const ULONGLONG end = GetTickCount64() + 60000; GetTickCount64() < end;) {
        pump(1000);
        if (!look()) return;
        early += seen[kGuard].onFoe;
        const bool walked = seen[kLeaver].moved > 8.f || !seen[kLeaver].alive;
        if (strcmp(seen[kGoer].events, "-") && strcmp(seen[kFrozen].events, "-") && strcmp(seen[kFollower].events, "-") && walked &&
            seen[kGuard].left <= 3.f)
            break;
    }
    auto setup = [&](int i, const char* what) { stInfo("npc SETUP", (std::string("the ") + kNames[i] + what + ": " + say(i)).c_str()); };
    const char *kSlow = " had too little game time (paused or slow)", *kHeld = " set off and was held up on the way", *kGoing = " was still on its way at the end";
    const bool slow = played < 40.f;
    // Held up: it set off and then stood in one place, further from the goal than limit
    auto walks = [&](int i, const char* name, bool ok, float limit) {
        const Seen& s = seen[i];
        const bool onIt = !strcmp(s.events, "-") && strcmp(s.order, "stay") && strcmp(s.order, "none");
        if (!ok && had(i, "death")) setup(i, " died or was taken");
        else if (!ok && !had(i, "arrive") && !had(i, "near") && s.moved > 1.f && s.left > limit && s.still >= 4.f) setup(i, kHeld);
        else if (!ok && slow && onIt) setup(i, kSlow);
        else if (!ok && s.moved > 1.f && s.still < 4.f && onIt) setup(i, kGoing);
        else check(name, ok, say(i));
    };
    walks(kGoer, "npc: go arrives, with one on_arrive, and it stays there",
          !strcmp(seen[kGoer].events, "arrive") && !strcmp(seen[kGoer].order, "stay") && seen[kGoer].moved > 10.f && seen[kGoer].left <= 3.f, 2.f);
    const Seen& ice = seen[kFrozen];
    if (ice.moved > 1.f || had(kFrozen, "death")) stInfo("npc SETUP", (std::string("the frozen one moved or died, so it is no control: ") + say(kFrozen)).c_str());
    else if (slow && !strcmp(ice.events, "-") && !strcmp(ice.order, "go")) setup(kFrozen, kSlow);
    else check("npc: the frozen one gives up as stuck, with no on_arrive",
               !strcmp(ice.events, "give_up_stuck") && !strcmp(ice.order, "stay") && ice.took >= 17.5f && ice.took <= 23.f, say(kFrozen));
    walks(kFollower, "npc: follow comes to the player, with on_near",
          had(kFollower, "near") && !strcmp(seen[kFollower].order, "follow") && seen[kFollower].moved > 8.f && seen[kFollower].left <= 8.f, 5.f);
    walks(kGuard, "npc: the guard walks to its post",
          !strcmp(seen[kGuard].order, "guard") && !strcmp(seen[kGuard].events, "-") && seen[kGuard].moved > 3.f && seen[kGuard].left <= 3.5f, 3.5f);
    // The library sends no on_death after leave, and deletes the ped 60 m from the player
    const Seen& off = seen[kLeaver];
    const bool tooEarly = off.removed && off.left < 50.f, left = off.moved > 8.f && !tooEarly && (off.alive || off.removed);
    if (!left && !off.alive && !off.removed) setup(kLeaver, " died or was taken");
    else if (!left && !off.removed && off.moved > 1.f) setup(kLeaver, off.still >= 4.f ? kHeld : kGoing);
    else if (!left && !off.removed && slow) setup(kLeaver, kSlow);
    else check("npc: leave walks off", left, say(kLeaver));
    const bool killed = !seen[kFoe].alive && seen[kFoe].byGuard;
    if (!killed && (!seen[kGuard].alive || !seen[kFoe].alive))
        return stInfo("npc SETUP", "the guard or the one near its post died early: the guard's fight was not tested");
    snprintf(d, sizeof(d), "%d looks with the guard in a fight with the neutral one, which is %.1f m from where it stood%s, %.1f s of game time", early,
             seen[kFoe].left, killed ? " and the guard killed it" : "", played);
    if (!early && !killed && played < 18.f)
        stInfo("npc SETUP", (std::string("too little game time (paused or slow) to see what the guard does: ") + d).c_str());
    else check("npc: the guard leaves the neutral one alone", early == 0 && !killed, d);
    if (killed) return;

    got = lua("local g, f = NPC.t.guard.who, NPC.t.foe.who local at = f:pos() if not at then return 'why the game took the neutral one' end "
              "local far = NPC.flat(at, NPC.goals.guard) f:side('enemy') "
              "return string.format('%.1f m from the post, side %s', far, f:side())");
    if (!answered(got)) return;
    if (got.rfind("why ", 0) == 0) return stInfo("npc SETUP", (got.substr(4) + ": the guard's fight was not tested").c_str());
    stInfo("npc: the foe is an enemy now", got.c_str());
    if (atof(got.c_str()) > 15.) return stInfo("npc SETUP", "it is outside the guard's 15 m: the guard's fight was not tested");
    int fought = 0;
    const float turned = played;
    for (const ULONGLONG end = GetTickCount64() + 45000; GetTickCount64() < end && seen[kFoe].alive;) {
        pump(1000);
        if (!look()) return;
        fought += seen[kGuard].onFoe;
    }
    const float ended = played;
    const bool late = seen[kFoe].alive;  // one that dies in the 4 s below may do so too late for the library to see it
    pump(4000);  // the guard sees that it is over
    if (!look()) return;
    const Seen &guard = seen[kGuard], &foe = seen[kFoe];
    const bool fight = fought > 0 || (!foe.alive && foe.byGuard), brief = played - ended < 2.f;
    snprintf(d, sizeof(d), "%d looks in a fight with the enemy, which is %s, its events %s, %.1f s of game time", fought,
             foe.alive ? "alive" : foe.byGuard ? "dead by the guard" : "dead, not known to be by the guard", foe.events, ended - turned);
    if (!fight && !foe.alive) stInfo("npc SETUP", (std::string("something else killed the enemy: the guard's fight was not tested, ") + d).c_str());
    else if (!fight && !guard.alive) stInfo("npc SETUP", (std::string("the guard died: its fight was not tested, ") + d).c_str());
    else if (!fight && ended - turned < 30.f) stInfo("npc SETUP", (std::string("too little game time (paused or slow) for the guard's fight: ") + d).c_str());
    else check("npc: the guard fights once it is an enemy", fight, d);
    if (foe.alive || late || !strcmp(foe.events, "death_gone")) {
        stInfo("npc SETUP", foe.alive || late ? "the enemy was not killed within 45 s: on_death and the end of the fight were not tested"
                                              : "the game took the enemy: on_death and the end of the fight were not tested");
    } else {
        if (brief && !strcmp(foe.events, "-")) setup(kFoe, " is dead, but there was too little game time (paused or slow) for on_death");
        else check("npc: on_death comes once, with dead", !strcmp(foe.events, "death_dead"), foe.events);
        const bool over = !strcmp(guard.order, "guard") && !guard.combat;
        if (!guard.alive) stInfo("npc SETUP", "the guard died: the end of the fight was not tested");
        else if (!fight) stInfo("npc SETUP", "the guard had no fight, so its end was not tested");
        else if (!over && brief && !strcmp(guard.order, "guard")) setup(kGuard, " had too little game time (paused or slow) to end its fight");
        else check("npc: the guard stays on guard and its fight is over", over, say(kGuard));
    }

    got = lua("local g = require('npc').group(NPC.list) NPC.group = g local before, was = 0, g:alive() local n = vh.native "
              "for _, p in ipairs(NPC.peds) do if n('ENTITY::DOES_ENTITY_EXIST', p) then before = before + 1 end end g:clear() "
              "return string.format('%d peds, %d alive', before, was)");
    if (!answered(got)) return;
    pump(1000);
    const std::string after = lua("local left = 0 for _, p in ipairs(NPC.peds) do if vh.native('ENTITY::DOES_ENTITY_EXIST', p) then left = left + 1 end end "
                                  "return left .. ' peds, ' .. NPC.group:alive() .. ' alive'");
    if (!answered(after)) return;
    if (atoi(got.c_str()) == 0) return stInfo("npc SETUP", "no ped was left to clear: clear was not tested");
    check("npc: clear removes everyone", after == "0 peds, 0 alive", (got + " before, " + after + " after").c_str());
}
void selftestNpc() {
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("npc SETUP", "no ViceLua.asi: nothing was tested");
    if (GetFileAttributesW(besideMe(L"scripts\\lookout\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)
        return stInfo("npc SETUP", "the lookout mod is not installed: nothing was tested");
    eventSubscribe(g_module, "vicehook.lua.result", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    npcRun();
    // The mod as it was, whatever ended the part. A spawn that answered late is in the list by now
    modLua("lookout", "if NPC then for _, who in ipairs(NPC.list) do who:remove() end end NPC = nil return 'ok'");
}
// part "iteminfolua": the same from a Lua mod under ViceLua (scripts\\vh-fields). The mod leaves one item added; the reload that follows must give it back
// (part "iteminfoafter", with the key the Lua mod used).
void selftestItemInfoLua() {
    char d[300];
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B54 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.iready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.iteminfo", "{}");
    const bool done = luaEvent("vhfields.iready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d lines reported", checks);
    check("B54: the Lua mod made, found and removed an item under ViceLua (scripts\\vh-fields)", done && checks >= 2, d);
}
// parts "iteminfogive", "iteminfogive2" and "iteminfocap": a table ViceHook published must stay valid for what the game made from it. The first gives the player an item made from
// a worn piece's info (so the game's inventory item points into the published table), then swaps the table twice (a second item added, the first taken out), then reads the item's count
// and the player's worn pieces every frame for 4 s. After the reload (the part after it) the table is the game's own and the item is still in the inventory: it is read again for 4 s.
// "iteminfocap" adds items until the game refuses one (a session allows 40 swaps in all), and checks that what was made before the refusal still works.
static const uint32_t kInfoKeyG = 0xB54A0010u, kInfoKeyH = 0xB54A0011u;
static void readInventoryFor(int ms, const uint32_t* keys, int nKeys, int* lastCount) {
    static VhWornPiece w[512];
    for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end;) {
        for (int i = 0; i < nKeys; i++) *lastCount = itemCount(me(), keys[i]);
        pedWorn(me(), w, 512);
        WAIT(0);
    }
}
void selftestItemInfoGive() {
    char d[400];
    check("B54: the item info calls are known on this build", getHookFeature("itemInfoAdd") != 0, "");
    // Items the game may give: the player's weapon, a weapon the player hasn't got, a worn piece (clothing comes by awards, so the game turned that one down in b54g), cash. The first one the
    // game gives from a made key is the item the player holds while the table is swapped.
    static VhWornPiece worn[512];
    const int nw = std::min(pedWorn(me(), worn, 512), 512);
    uint32_t cand[8] = {};
    const char* what[8] = {};
    int nc = 0;
    Hash cur = 0;
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, me(), &cur, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool)
    if (cur) cand[nc] = cur, what[nc++] = "the player's weapon";
    for (size_t g = 0; g < std::size(kWeapons) && nc < 4; g++)
        for (int i = 0; i < kWeapons[g].count; i++)
            if (kWeapons[g].weapons[i].key != 0x29E48687 && !WEAPON::HAS_PED_GOT_WEAPON(me(), kWeapons[g].weapons[i].key, 0, FALSE)) {
                cand[nc] = kWeapons[g].weapons[i].key, what[nc++] = "a weapon the player hasn't got";
                break;
            }
    cand[nc] = 0x7C407083u, what[nc++] = "cash";
    for (int i = 0; i < nw && nc < 8; i++)
        if (itemInfoHas(worn[i].item)) {
            cand[nc] = worn[i].item, what[nc++] = "a worn piece";
            break;
        }
    uint32_t chosen = 0;
    int tried = 0;
    std::string log;
    for (int c = 0; c < nc && !chosen; c++) {
        if (!itemInfoHas(cand[c])) {
            snprintf(d, sizeof(d), "%s%s 0x%08X: not in the game's table; ", log.c_str(), what[c], cand[c]);
            log = d;
            continue;
        }
        const uint32_t key = kInfoKeyG + 0x100u + (uint32_t)c;
        tried++;
        const BOOL made = itemInfoAdd(key, cand[c]);
        const int before = itemCount(me(), key);
        const BOOL gave = made ? giveItem(me(), key, 1) : FALSE;
        WAIT(300);
        const int after = itemCount(me(), key);
        const BOOL hasW = WEAPON::HAS_PED_GOT_WEAPON(me(), key, 0, FALSE);
        snprintf(d, sizeof(d), "%s%s 0x%08X copied to 0x%08X: made %d, count %d, giveItem %d, count %d, has as a weapon %d; ", log.c_str(), what[c], cand[c], key, (int)made, before, (int)gave, after, (int)hasW);
        log = d;
        if (gave == TRUE && (after >= 1 || hasW)) chosen = key;
        else if (made) itemInfoRemove(key);
    }
    stInfo("B54 give: the items tried", log.c_str());
    snprintf(d, sizeof(d), "%d tried: %s", tried, log.c_str());
    check("B54 give: giveItem was asked for an item made from each of the first items the game has (its answer is recorded, not assumed)", tried >= 1, d);
    if (!chosen) {
        // b54g and b54h (larp, 1.0.2.1): the game turned every one of them down, so nothing made from a table record is ever held; the failed gives must have left nothing behind
        bool left = false;
        for (int c = 0; c < nc; c++) left |= itemInfoHas(kInfoKeyG + 0x100u + (uint32_t)c) != FALSE;
        check("B54 give: when the game turns the give down no made item stays in the table and the player holds nothing", !left, "");
        return stInfo("B54 give", "no made item could be given: the held-item swap check did not run");
    }
    int c = 0;
    readInventoryFor(2000, &chosen, 1, &c);
    const BOOL addH = itemInfoAdd(kInfoKeyH, cand[0] ? cand[0] : chosen);
    const BOOL outG = itemInfoRemove(chosen);  // more swaps: the table the item points into is not the published one any more
    snprintf(d, sizeof(d), "second item made %d, the given item's key taken out %d", (int)addH, (int)outG);
    check("B54 give: more swaps while the player holds the item", addH && outG, d);
    const uint32_t keys[] = {chosen, kInfoKeyH, cand[0]};
    int last = 0;
    readInventoryFor(4000, keys, 3, &last);
    const int count2 = itemCount(me(), chosen);
    snprintf(d, sizeof(d), "count of the given item after the swaps: %d (the game's table no longer has its key: %d)", count2, (int)!itemInfoHas(chosen));
    stInfo("B54 give", d);
    check("B54 give: the player's inventory and worn pieces were read for 4 s after the swaps with no fault", true, d);
    // the key is remembered for the part after the reload
    char k[40];
    snprintf(k, sizeof(k), "%08X", chosen);
    stInfo("B54 give key", k);
}
void selftestItemInfoGive2() {
    char d[300];
    uint32_t keys[8];
    for (int i = 0; i < 8; i++) keys[i] = kInfoKeyG + 0x100u + (uint32_t)i;
    int pre = 0;
    for (int i = 0; i < 8; i++) pre += std::max(0, itemCount(me(), keys[i]));
    int c = 0;
    readInventoryFor(4000, keys, 8, &c);
    snprintf(d, sizeof(d), "the given items' counts together %d, the last read %d after 4 s of reads; the game has its second key: %d", pre, c, (int)itemInfoHas(kInfoKeyH));
    stInfo("B54 give2", d);
    check("B54 give2: after the reload the table is the game's own (neither key is known) and the given item is read for 4 s with no fault", !itemInfoHas(kInfoKeyH) && !itemInfoHas(kInfoKeyG + 0x100u) && !itemInfoHas(kInfoKeyG + 0x101u) && !itemInfoHas(kInfoKeyG + 0x102u), d);
}
static const uint32_t kInfoKeyCap = 0xB54A0100u;
// ---- parts "heatfields", "heatfieldsafter" and "heatfieldstier": B38, the police heat as game fields (police.heat_tier, police.known_look.appearance, .clothing and .vehicle). At the street spot (the harness's
// onfoot fixture) the level is raised with the story's order and cleared with CLEAR_PLAYER_WANTED_LEVEL (the heat records stay, as the heat roots run showed); the fields are read; each look is hidden and
// given back on the live record, with a HUD frame picture after each hide; the appearance is left hidden for heatfieldsafter, which reads after the plugin reload that the game's value is back. heatfieldstier
// then raises the heat again and clears the tier through gameFieldSet (the game's own clear: run b38h17 showed the game drops the records within 100 ms, so the tier is not given back and only 0 is taken).
void selftestHeatFields() {
    char d[600];
    auto get = [&](const char* name) {
        double v = -1;
        return gameFieldGet(Entity{}, name, &v) ? v : -1.0;
    };
    char why[200];
    const int info = gameFieldInfo("police.heat_tier", why, sizeof(why));
    check("B38 heat fields: police.heat_tier is known on this build", info == 1, why);
    if (info != 1) return;
    check("B38 heat fields: all four fields are known", gameFieldInfo("police.known_look.appearance", why, sizeof(why)) == 1 && gameFieldInfo("police.known_look.clothing", why, sizeof(why)) == 1 && gameFieldInfo("police.known_look.vehicle", why, sizeof(why)) == 1, why);
    std::string whyMove;
    const bool ready = drive::fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &whyMove);
    snprintf(d, sizeof(d), "fixture onfoot %s", ready ? "took" : whyMove.c_str());
    stInfo("B38 heat fields move", d);
    pump(3000);
    snprintf(d, sizeof(d), "before any heat: tier %g, looks %g %g %g", get("police.heat_tier"), get("police.known_look.appearance"), get("police.known_look.clothing"), get("police.known_look.vehicle"));
    stInfo("B38 heat fields idle", d);
    check("B38 heat fields: no live heat before the raise (tier 0)", get("police.heat_tier") == 0, d);
    vh::invoke<void>(0x11DC91E6D75B42D3ull, 5);        // SET_MAX_WANTED_LEVEL(5)
    vh::invoke<void>(0xEA51341D15921F32ull, 17010);    // _SET_MAX_WANTED_LEVEL_2(17010)
    vh::invoke<void>(0x88C97E5E37D82C5Full, me(), 3);  // VI_RAISE_PLAYER_WANTED_LEVEL(ped, 3)
    pump(2500);
    vh::invoke<void>(0x6D738559B1B46693ull, me());     // CLEAR_PLAYER_WANTED_LEVEL(ped): the heat stays
    pump(3000);
    const double tier0 = get("police.heat_tier"), a0 = get("police.known_look.appearance"), c0 = get("police.known_look.clothing"), v0 = get("police.known_look.vehicle");
    snprintf(d, sizeof(d), "after the raise and the clear: tier %g, looks %g %g %g", tier0, a0, c0, v0);
    stInfo("B38 heat fields heat", d);
    check("B38 heat fields: the heat survives the star clear and reads as a tier 1 to 6", tier0 >= 1 && tier0 <= 6, d);
    check("B38 heat fields: a tier above 0 is refused (the game's clear can't be undone) and the tier stays", !gameFieldSet(Entity{}, "police.heat_tier", tier0) && get("police.heat_tier") == tier0, "");
    shot("heat-fields-1-before", "frame");
    // the looks: hidden and given back one by one. The appearance goes last: it is hidden, given back (b38h18's picture showed the ammo of the held weapon leave the HUD with it), hidden again and left hidden for
    // the reload. The ammo the game keeps for the player's weapons (pedAmmo) is read before and after each step: the heat fields must not touch it; the HUD is shown by pictures after each step.
    auto ammoNow = [&] {
        VhAmmo a[8];
        const int n = std::min(pedAmmo(me(), a, 8), 8);
        std::string t;
        for (int k = 0; k < n; k++) t += (k ? ";" : "") + std::to_string(a[k].weapon) + ":" + std::to_string(a[k].rounds) + "/" + std::to_string(a[k].total);
        return n < 0 ? std::string("unreadable") : t;
    };
    const std::string ammo0 = ammoNow();
    snprintf(d, sizeof(d), "the player's ammo before the looks: %s", ammo0.c_str());
    stInfo("B38 heat fields ammo", d);
    const char* looks[3] = {"police.known_look.clothing", "police.known_look.vehicle", "police.known_look.appearance"};
    const double was[3] = {c0, v0, a0};
    for (int i = 0; i < 3; i++) {
        const bool last = i == 2;
        const char* nm = i == 0 ? "clothing" : i == 1 ? "vehicle" : "appearance";
        char name[60];
        check((std::string("B38 heat fields: ") + looks[i] + " 0 hides it").c_str(), gameFieldSet(Entity{}, looks[i], 0) && get(looks[i]) == 0, "");
        pump(1200);
        snprintf(name, sizeof(name), "heat-fields-2-%s-hidden", nm);
        shot(name, "frame");
        check((std::string("B38 heat fields: the ammo in the inventory is untouched with ") + nm + " hidden").c_str(), ammoNow() == ammo0, ammoNow().c_str());
        if (!last || was[i] == 0) {
            check((std::string("B38 heat fields: ") + looks[i] + " 1 gives it back").c_str(), gameFieldSet(Entity{}, looks[i], 1) && get(looks[i]) == was[i], "");
            pump(1200);
            snprintf(name, sizeof(name), "heat-fields-2-%s-back", nm);
            shot(name, "frame");
            check((std::string("B38 heat fields: the ammo in the inventory is untouched with ") + nm + " given back").c_str(), ammoNow() == ammo0, ammoNow().c_str());
        } else {
            // the appearance: given back and hidden again, with a picture of the HUD after the give-back
            check("B38 heat fields: police.known_look.appearance 1 gives it back (before it is hidden again for the reload)", gameFieldSet(Entity{}, looks[i], 1) && get(looks[i]) == was[i], "");
            pump(1200);
            shot("heat-fields-2-appearance-back", "frame");
            check("B38 heat fields: the ammo in the inventory is untouched with the appearance given back", ammoNow() == ammo0, ammoNow().c_str());
            check("B38 heat fields: police.known_look.appearance hides again and stays hidden for the reload", gameFieldSet(Entity{}, looks[i], 0) && get(looks[i]) == 0, "");
            pump(800);
        }
    }
    {   // what the ammo was, for the part after the reload
        FILE* f = _wfopen(besideMe(L"heat-ammo.txt").c_str(), L"wb");
        if (f) fwrite(ammo0.data(), 1, ammo0.size(), f), fclose(f);
    }
    snprintf(d, sizeof(d), "left hidden for the reload: looks %g %g %g, tier %g", get("police.known_look.appearance"), get("police.known_look.clothing"), get("police.known_look.vehicle"), get("police.heat_tier"));
    stInfo("B38 heat fields end", d);
    check("B38 heat fields: the part ran to the end", true, d);
}
void selftestHeatFieldsAfter() {
    char d[300];
    const char* looks[3] = {"police.known_look.appearance", "police.known_look.clothing", "police.known_look.vehicle"};
    double v[3] = {-1, -1, -1}, tier = -1;
    for (int i = 0; i < 3; i++) gameFieldGet(Entity{}, looks[i], &v[i]);
    gameFieldGet(Entity{}, "police.heat_tier", &tier);
    snprintf(d, sizeof(d), "after the reload: tier %g, looks %g %g %g", tier, v[0], v[1], v[2]);
    stInfo("B38 heat fields after reload", d);
    check("B38 heat fields: after the reload the hidden look is back (read 1 while the heat lasts)", tier == 0 || v[0] == 1, d);
    pump(1200);
    shot("heat-fields-5-after-reload", "frame");
    VhAmmo a[8];
    const int n = std::min(pedAmmo(me(), a, 8), 8);
    std::string now;
    for (int k = 0; k < n; k++) now += (k ? ";" : "") + std::to_string(a[k].weapon) + ":" + std::to_string(a[k].rounds) + "/" + std::to_string(a[k].total);
    bool ok = false;
    const std::string was = readFileText(besideMe(L"heat-ammo.txt"), &ok);
    snprintf(d, sizeof(d), "the player's ammo after the reload: %s (before: %s)", now.c_str(), ok ? was.c_str() : "not saved");
    stInfo("B38 heat fields ammo after reload", d);
    check("B38 heat fields: the ammo in the inventory is the same after the reload", ok && n >= 0 && now == was, d);
}
void selftestHeatFieldsTier() {
    char d[600];
    auto get = [&](const char* name) {
        double v = -1;
        return gameFieldGet(Entity{}, name, &v) ? v : -1.0;
    };
    std::string whyMove;
    const bool ready = drive::fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &whyMove);
    snprintf(d, sizeof(d), "fixture onfoot %s", ready ? "took" : whyMove.c_str());
    stInfo("B38 heat tier move", d);
    pump(1500);
    vh::invoke<void>(0x11DC91E6D75B42D3ull, 5);        // SET_MAX_WANTED_LEVEL(5)
    vh::invoke<void>(0xEA51341D15921F32ull, 17010);    // _SET_MAX_WANTED_LEVEL_2(17010)
    vh::invoke<void>(0x88C97E5E37D82C5Full, me(), 3);  // VI_RAISE_PLAYER_WANTED_LEVEL(ped, 3)
    pump(2500);
    vh::invoke<void>(0x6D738559B1B46693ull, me());     // CLEAR_PLAYER_WANTED_LEVEL(ped): the heat stays
    pump(3000);
    const double tier0 = get("police.heat_tier");
    snprintf(d, sizeof(d), "after the raise and the clear: tier %g, looks %g %g %g", tier0, get("police.known_look.appearance"), get("police.known_look.clothing"), get("police.known_look.vehicle"));
    stInfo("B38 heat tier heat", d);
    check("B38 heat tier: the heat is there before the clear (tier 1 to 6)", tier0 >= 1 && tier0 <= 6, d);
    shot("heat-fields-3-tier-before", "frame");
    check("B38 heat tier: heat_tier 0 clears the heat and reads 0 at once", gameFieldSet(Entity{}, "police.heat_tier", 0) && get("police.heat_tier") == 0, "");
    pump(1500);
    shot("heat-fields-4-tier-cleared", "frame");
    snprintf(d, sizeof(d), "1.5 s after the clear: tier %g, looks %g %g %g", get("police.heat_tier"), get("police.known_look.appearance"), get("police.known_look.clothing"), get("police.known_look.vehicle"));
    stInfo("B38 heat tier after", d);
    check("B38 heat tier: 1.5 s after the clear the tier still reads 0 and the game dropped the records (the looks read 0 too)",
          get("police.heat_tier") == 0 && get("police.known_look.appearance") == 0 && get("police.known_look.clothing") == 0 && get("police.known_look.vehicle") == 0, d);
    check("B38 heat tier: a tier above 0 is refused after the clear and the tier stays 0", !gameFieldSet(Entity{}, "police.heat_tier", tier0) && get("police.heat_tier") == 0, "");
    check("B38 heat tier: clearing again with no heat is fine", gameFieldSet(Entity{}, "police.heat_tier", 0), "");
}
// ---- part "heatfieldslua": B38, the same fields from a Lua mod (ViceLua.asi with scripts\vh-fields): confirmed, read with no entity, a write that changes nothing, a tier above 0 refused.
void selftestHeatFieldsLua() {
    char d[200];
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.hready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.heat", "{}");
    const bool done = luaEvent("vhfields.hready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and wrote the police heat fields under ViceLua (scripts\\vh-fields)", done && checks == 2, d);
}

void selftestItemInfoCap() {
    char d[300];
    static VhWornPiece worn[512];
    const int n = std::min(pedWorn(me(), worn, 512), 512);
    uint32_t clone = 0;
    for (int i = 0; i < n && !clone; i++)
        if (itemInfoHas(worn[i].item)) clone = worn[i].item;
    check("B54: an item to copy is found", clone != 0, "");
    if (!clone) return;
    int made = 0, refusedAt = -1;
    for (int i = 0; i < 60 && refusedAt < 0; i++) {
        if (itemInfoAdd(kInfoKeyCap + i, clone)) made++;
        else refusedAt = i;
    }
    snprintf(d, sizeof(d), "%d items made, the call was refused at number %d", made, refusedAt + 1);
    check("B54 cap: a session allows a limited number of table swaps and the call after that is refused", refusedAt >= 1 && refusedAt <= 40, d);
    bool all = true;
    for (int i = 0; i < made; i++) all &= itemInfoHas(kInfoKeyCap + i) != FALSE;
    check("B54 cap: every item made before the refusal is still found, and the key that was refused is not", all && !itemInfoHas(kInfoKeyCap + refusedAt) && itemInfoHas(clone), "");
    check("B54 cap: taking out one of several items is refused too (it would swap again)", !itemInfoRemove(kInfoKeyCap) && itemInfoHas(kInfoKeyCap), "");
}
// ---- parts "awardadd", "awardafter", "awardgrant", "awardgrantafter": B54 S2b and S2c (the made award). awardAdd makes an award that puts an item in the wardrobe, built from the character award; the
// grant parts give it through the game's own grant (itemAwardGrant) and read the item every frame after the tables were swapped twice and, in the next part, after a plugin reload (the held-item rule).
VH_API BOOL awardAdd(uint32_t newKey, uint32_t item, uint32_t like);
VH_API BOOL awardRemove(uint32_t key);
VH_API BOOL awardHas(uint32_t key);
static const uint32_t kAwardKey = 0xB54B0001u, kAwardKey2 = 0xB54B0002u, kAwardItem = 0xB54C0001u, kAwardItem2 = 0xB54C0002u;
// a wardrobe piece the game's clothing award 0xA7328FCC gives (its first item) and the item table has: the made item is a copy of it and the award puts it where this one goes
static uint32_t awardClone() { return itemInfoHas(0x00663C84u) ? 0x00663C84u : 0; }
void selftestAwardAdd() {
    const bool known = getHookFeature("awardAdd") != 0;
    check("B54 S2b: the award calls are known on this build", known, "");
    if (!known) return;
    const uint32_t clone = awardClone();
    check("B54 S2b: an item to copy is found", clone != 0, "");
    if (!clone) return;
    check("B54 S2b: the new award is not known first", !awardHas(kAwardKey) && awardHas(0xA7328FCCu), "");
    check("B54 S2b: an award for an item the game doesn't have is refused", !awardAdd(kAwardKey, kAwardItem, clone) && !awardHas(kAwardKey), "");
    check("B54 S2b: the made item", itemInfoAdd(kAwardItem, clone) && itemInfoHas(kAwardItem), "");
    check("B54 S2b: an award for a LIKE no award gives is refused", !awardAdd(kAwardKey, kAwardItem, 0x12345679u) && !awardHas(kAwardKey), "");
    check("B54 S2b: awardAdd made the award and the game's lookup finds it", awardAdd(kAwardKey, kAwardItem, clone) && awardHas(kAwardKey) && awardHas(0xA7328FCCu), "");
    check("B54 S2b: the same award again is refused", !awardAdd(kAwardKey, kAwardItem, clone), "");
    check("B54 S2b: a second award beside the first", awardAdd(kAwardKey2, clone, clone) && awardHas(kAwardKey) && awardHas(kAwardKey2), "");
    check("B54 S2b: an award awardAdd didn't make can't be removed", !awardRemove(0xA7328FCCu) && awardHas(0xA7328FCCu), "");
    check("B54 S2b: the first is taken out and the second stays", awardRemove(kAwardKey) && !awardHas(kAwardKey) && awardHas(kAwardKey2), "");
    check("B54 S2b: removing it twice is refused", !awardRemove(kAwardKey), "");
    check("B54 S2b: the first again after its removal", awardAdd(kAwardKey, kAwardItem, clone) && awardHas(kAwardKey), "");
}
void selftestAwardAfter() {
    check("B54 S2b: after the reload the awards are gone and the game's own table is back", !awardHas(kAwardKey) && !awardHas(kAwardKey2) && awardHas(0xA7328FCCu) && !itemInfoHas(kAwardItem), "");
}
void selftestAwardGrant() {
    const bool known = getHookFeature("awardAdd") != 0;
    check("B54 S2c: the award calls are known on this build", known, "");
    if (!known) return;
    const uint32_t clone = awardClone();
    check("B54 S2c: an item to copy is found", clone != 0, "");
    if (!clone) return;
    check("B54 S2c: the made item and its award", itemInfoAdd(kAwardItem, clone) && awardAdd(kAwardKey, kAwardItem, clone), "");
    char d[300];
    const int before = itemCount(me(), kAwardItem);
    const uint32_t tx = itemAwardGrant(kAwardKey);
    pump(2500);
    const int after = itemCount(me(), kAwardItem);
    const int unlocked = vh::invoke<int>(0x49FBF18A3B499F38ull, kAwardItem, 0u) & 0xFF;  // the game's unlocked test of the W5 part
    snprintf(d, sizeof(d), "transaction %u; the player had %d of the made item before and has %d after; unlocked %d (the clothing piece it is like: %d, unlocked %d)", tx, before, after, unlocked, itemCount(me(), clone),
             vh::invoke<int>(0x49FBF18A3B499F38ull, clone, 0u) & 0xFF);
    stInfo("B54 S2c grant", d);
    check("B54 S2c: the game took the made award (a transaction id)", tx != 0, d);
    check("B54 S2c: the made item is in the inventory after the grant", after >= 1, d);
    check("B54 S2c: the game's unlocked test says the made item is unlocked after the grant (the award's second list carries the flags)", unlocked != 0, d);
    // the held-item rule: the item table and the awards table are swapped twice, then the item is read on 240 frames in a row (a read of a freed table would fault)
    check("B54 S2c: the tables swap twice with the item held", itemInfoAdd(kAwardItem2, clone) && awardAdd(kAwardKey2, kAwardItem2, clone) && awardRemove(kAwardKey2) && itemInfoRemove(kAwardItem2), "");
    int bad = 0, last = -2;
    for (int f = 0; f < 240; f++) {
        WAIT(0);
        last = itemCount(me(), kAwardItem);
        bad += last != after;
    }
    snprintf(d, sizeof(d), "240 frames after the two swaps: %d reads differ from %d (last %d)", bad, after, last);
    check("B54 S2c: the item reads the same on every frame after the swaps", bad == 0, d);
}
void selftestAwardGrantAfter() {
    // after the reload the game's own tables are back and the plugin's arrays stay allocated: the item the game made from them is read for 240 frames with no fault
    char d[300];
    int first = -2, last = -2, changed = 0;
    for (int f = 0; f < 240; f++) {
        WAIT(0);
        last = itemCount(me(), kAwardItem);
        if (!f) first = last;
        changed += last != first;
    }
    snprintf(d, sizeof(d), "after the reload: the made item reads %d on the first frame, %d on the 240th, %d frames differ", first, last, changed);
    stInfo("B54 S2c after reload", d);
    check("B54 S2c: the held item was read for 240 frames after the reload with no fault", true, d);
    check("B54 S2c: the made award and item are gone from the game's tables", !awardHas(kAwardKey) && !itemInfoHas(kAwardItem), "");
}
// ---- part "itemreload": the game loads its item catalogue again while a made item, award and price are in its tables (itemInfoAdd, awardAdd, itemPriceAdd). What we added has to be gone, removing it refused with
// nothing written, a new add has to work, and its removal has to leave a copy of the new table's own rows in, with its count and capacity 0.
// THE TEST MAKES THE RELOAD HAPPEN: a story load asks the catalogue for its ready answer (game+0x333A1B0) and keeps a ready one, so a second story load alone doesn't load it again. The part loads the 4th save by the
// pause menu (kLoadDrive) and hooks that function. On its next call, on the game's own thread, the hook sets the catalogue's state word (root+4) from 3 (loaded) to 0, and the game's own code then clears the
// catalogue and loads it. That the state was 0 is our own doing and proves nothing: the proof is that all three tables have a new array after it. Our array and the game's first one both stay allocated (the clear
// frees an array only when its capacity isn't 0, and it is 0 while ours is in), so a new array can't have the address of either. No save is written: the game's saves are held, then dropped.
// Boot with live.ps1 start -NoPresses -HookIni '[ui]|skip_intro=1'.
namespace reload {
struct Tables {
    struct One {
        uint8_t *mgr = nullptr, *base = nullptr;
        uint16_t count = 0, cap = 0;
        bool operator==(const One& o) const { return mgr == o.mgr && base == o.base && count == o.count && cap == o.cap; }
    } t[3];  // items, awards, prices
    bool read = false;
    bool operator==(const Tables& o) const { return read == o.read && t[0] == o.t[0] && t[1] == o.t[1] && t[2] == o.t[2]; }
    std::string text() const {
        std::string s;
        for (int i = 0; i < 3; i++) {
            char d[160];
            snprintf(d, sizeof(d), "%s%s %p array %p count %u capacity %u", i ? ", " : "", i == 0 ? "items" : i == 1 ? "awards" : "prices", t[i].mgr, t[i].base, t[i].count, t[i].cap);
            s += d;
        }
        return read ? s : "not readable: " + s;
    }
};
Tables tablesNow(uint8_t* root) {
    static const struct { int mgr, ptr, count, cap; } kAt[3] = {{0xC80, 0x58, 0x60, 0x62}, {0x18D8, 0x18, 0x20, 0x22}, {0x3188, 0x30, 0x38, 0x3A}};
    Tables r;
    r.read = root != nullptr;
    for (int i = 0; i < 3 && r.read; i++) {
        auto& o = r.t[i];
        r.read = memRead(root + kAt[i].mgr, &o.mgr, 8) && o.mgr && memRead(o.mgr + kAt[i].ptr, &o.base, 8) && memRead(o.mgr + kAt[i].count, &o.count, 2) && memRead(o.mgr + kAt[i].cap, &o.cap, 2);
    }
    return r;
}
using Fn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t);
Fn g_loadOrig, g_taskOrig;
uint8_t* g_root;
std::atomic<bool> g_arm{false}, g_ran{false};
std::atomic<int> g_loadCalls{0}, g_loadIn{0}, g_taskCalls{0}, g_taskOther{0};
std::atomic<DWORD> g_loadThread{0}, g_taskThread{0}, g_taskOtherThread{0};
bool g_readyBefore, g_readyAfter;
long g_stateBefore, g_stateAfter;
Tables g_right;  // the tables as the function returned
// the story load's "is the catalogue there, else clear and load it"
uint64_t onLoad(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    struct In { In() { g_loadIn++; } ~In() { g_loadIn--; } } in;
    g_loadCalls++;
    if (!g_arm.exchange(false)) return g_loadOrig(a, b, c, d);
    g_loadThread = GetCurrentThreadId();
    g_readyBefore = itemCatalogNow().ready;
    g_stateBefore = InterlockedCompareExchange(reinterpret_cast<volatile long*>(g_root + 4), 0, 3);
    logLine("selftest: item table reload: state set to 0, the game's clear and load start now");
    const uint64_t r = g_loadOrig(a, b, c, d);
    logLine("selftest: item table reload: the game's load function returned");
    g_stateAfter = InterlockedCompareExchange(reinterpret_cast<volatile long*>(g_root + 4), 0, 0);
    g_readyAfter = itemCatalogNow().ready;
    g_right = tablesNow(g_root);
    g_ran = true;
    return r;
}
// the loader itself: only which threads run it
uint64_t onTask(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    const DWORD me = GetCurrentThreadId();
    DWORD first = 0;
    g_taskCalls++;
    if (!g_taskThread.compare_exchange_strong(first, me) && first != me) g_taskOther++, g_taskOtherThread = me;
    return g_taskOrig(a, b, c, d);
}
struct Guard {  // every way out: the hooks go, and the saves the game asked for meanwhile are dropped, not written
    int load = 0, task = 0;
    ~Guard() {
        g_arm = false;
        // a load still running returns into onLoad: let it, or it comes back to a hook that is gone
        for (ULONGLONG end = GetTickCount64() + 60000; g_loadIn && GetTickCount64() < end;) WAIT(100);
        if (load) hookRemove(load);
        if (task) hookRemove(task);
        dropHeldSaves(7);
        holdGameSaves(0);
    }
};
}  // namespace reload
void selftestItemReload() {
    using namespace reload;
    static const uint32_t kItem = 0xB5E00001u, kAward = 0xB5E00002u, kGameAward = 0xA7328FCCu;
    static const DWORD kHold = 900000;  // longer than the part: nothing renews it while the pause menu or the load holds the scripts
    char d[900];
    const auto setup = [](const std::string& why) { logLine(("selftest SETUP: item table reload: " + why).c_str()); };
    const bool known = getHookFeature("itemInfoAdd") && getHookFeature("awardAdd") && getHookFeature("itemPriceAdd");
    check("item table reload: the item, award and price calls are known on this build", known, "");
    if (!known) return;
    const ItemCatalog cat0 = itemCatalogNow();
    const Tables t0 = tablesNow(cat0.found ? cat0.root : nullptr);
    if (!cat0.ready || !t0.read || !t0.t[0].cap || !t0.t[1].cap || !t0.t[2].cap)
        return setup("the catalogue isn't loaded, or something was added to a table already; nothing was tested: " + cat0.text() + "; " + t0.text());
    const uint32_t clone = awardClone(), like = priceLike();
    const auto gamesOwn = [&] { return itemInfoHas(clone) && awardHas(kGameAward) && itemPriceHas(like); };
    const auto oursFound = [&] { return (itemInfoHas(kItem) ? 1 : 0) | (awardHas(kAward) ? 2 : 0) | (itemPriceHas(kItem) ? 4 : 0); };
    if (!clone || !like || !gamesOwn() || oursFound()) return setup("no item, award or price of the game's to copy, or the test's keys are known already");
    Guard guard;
    // holdGameSaves says OK with only one of its two hooks made, so ask for both by name first
    static const NativeWatcher kNothing = [](uint64_t, const uint64_t*, int, const uint64_t*) {};
    const bool both = nativeWatch(0x25B9A814D864F969ull, kNothing) && nativeWatch(0xC558FB942845F764ull, kNothing);
    const bool held = both && holdGameSaves(kHold) != 0xFFFFFFFFu;
    bool logRead = false;
    const bool missed = readFileText(besideMe(L"ViceHook.log"), &logRead).find("those saves can't be held") != std::string::npos;
    if (!held || !logRead || missed) return setup("the game's two save calls can't both be held, so no save is loaded");
    size_t size = 0;
    auto* image = static_cast<uint8_t*>(getGameImage(&size));
    static const BYTE kLoad[12] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x0D, 0xD5, 0x8D, 0x5E, 0x07, 0xE8};
    static const BYTE kTask[19] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x50, 0x02, 0x00, 0x00, 0x8B, 0x05};
    if (!image || size < 0x333A200) return setup("the game image could not be read");
    g_root = cat0.root, g_ran = false, g_arm = false;
    guard.load = hookInstall(g_module, image + 0x333A1B0, reinterpret_cast<void*>(&onLoad), reinterpret_cast<void**>(&g_loadOrig), kLoad, sizeof(kLoad));
    if (!guard.load) return setup("the story load's catalogue function isn't at game+0x333A1B0 on this build, so the reload can't be made");
    guard.task = hookInstall(g_module, image + 0x1D5CDF0, reinterpret_cast<void*>(&onTask), reinterpret_cast<void**>(&g_taskOrig), kTask, sizeof(kTask));

    const auto addAll = [&] { return itemInfoAdd(kItem, clone) && awardAdd(kAward, kItem, clone) && itemPriceAdd(kItem, like); };
    const auto removeAll = [&] { return (itemPriceRemove(kItem) ? 4 : 0) | (awardRemove(kAward) ? 2 : 0) | (itemInfoRemove(kItem) ? 1 : 0); };
    const auto oursIn = [](const Tables& now, const Tables& game) {
        for (int i = 0; i < 3; i++)
            if (now.t[i].base == game.t[i].base || now.t[i].cap || now.t[i].count != game.t[i].count + 1) return false;
        return now.read;
    };
    const bool added = addAll();
    const Tables t1 = tablesNow(g_root);
    const bool in = added && oursFound() == 7 && gamesOwn() && oursIn(t1, t0);
    check("item table reload: before it, a made item, award and price are in, each table one longer with capacity 0", in, ("before: " + t0.text() + "; with ours: " + t1.text()).c_str());
    if (!in) {
        removeAll();
        return;  // the FAIL above is the verdict; no save is loaded
    }

    g_arm = true;
    bool ok = false;
    std::string steps = readFileText(besideMe(L"vh-loaddrive.txt"), &ok);
    if (!ok) steps = kLoadDrive;
    std::atomic<bool> driven{false};
    std::thread drive([&] {
        int n = 0;
        std::istringstream words(steps);
        for (std::string w; words >> w;) {
            if (w.rfind("pic:", 0) == 0) askOffThread(w.substr(4), "window", "picture");
            else if (w.rfind("wait:", 0) == 0) Sleep(static_cast<DWORD>(atoi(w.c_str() + 5)));
            else askOffThread("itemreload-pad-" + std::to_string(++n), "pad " + w, "pipeask"), Sleep(700);
        }
        driven = true;
    });
    for (ULONGLONG end = GetTickCount64() + 300000; !driven && GetTickCount64() < end; WAIT(200)) holdGameSaves(kHold);
    drive.join();
    bool back = false;
    for (ULONGLONG end = GetTickCount64() + 240000; GetTickCount64() < end; WAIT(1000)) {
        holdGameSaves(kHold);
        if (g_ran && !CAM::IS_SCREEN_FADED_OUT() && !DLC::GET_IS_LOADING_SCREEN_ACTIVE() && me().valid() && itemCatalogNow().ready) {
            back = true;
            break;
        }
    }
    for (int i = 0; i < 25; i++) holdGameSaves(kHold), WAIT(200);
    const ItemCatalog cat2 = itemCatalogNow();
    const Tables t2 = tablesNow(g_root);
    const bool loaded = back && cat2.ready && t2.read;
    bool fresh = loaded;
    for (int i = 0; i < 3; i++) fresh = fresh && t2.t[i].base && t2.t[i].cap && t2.t[i].base != t1.t[i].base && t2.t[i].base != t0.t[i].base;
    snprintf(d, sizeof(d), "the load's function ran %d times; when armed: ready %d and state %ld, set to 0 by this test, then the game's own clear and load: state %ld and ready %d as it returned; ready %d now. ",
             g_loadCalls.load(), g_ran ? g_readyBefore : -1, g_ran ? g_stateBefore : -1, g_ran ? g_stateAfter : -1, g_ran ? g_readyAfter : -1, cat2.ready);
    const std::string states = std::string(d) + "Before, with ours in: " + t1.text() + ". As it returned: " + g_right.text() + ". Now: " + t2.text();
    stInfo("item table reload: the catalogue before and after", states.c_str());
    snprintf(d, sizeof(d), "the load's function on %lu, the loader (%s) %d calls on %lu and %d on another (%lu), this part on %lu", g_loadThread.load(), guard.task ? "hooked" : "not hooked", g_taskCalls.load(),
             g_taskThread.load(), g_taskOther.load(), g_taskOtherThread.load(), GetCurrentThreadId());
    stInfo("item table reload: threads", d);
    if (!loaded) {
        const int left = removeAll();
        return setup("the game did not load its catalogue again (" + std::string(!g_ran ? "the story load never asked for it" : !back ? "the game was not back in play, or the catalogue not ready" : "the catalogue is not ready, or a table can't be read") +
                     "), so nothing was tested; removed again: " + std::to_string(left));
    }
    check("item table reload: the game cleared and loaded its catalogue again: all three tables have a new array", fresh, t2.text().c_str());
    if (!fresh) {
        removeAll();
        return;
    }

    const int found = oursFound();
    snprintf(d, sizeof(d), "ours found (1 item, 2 award, 4 price): %d; the game's own item, award and price found: %d", found, gamesOwn());
    check("item table reload: after it the made ones are gone and the game's own are found", found == 0 && gamesOwn(), d);
    const int removed = (awardRemove(kAward) ? 2 : 0) | (itemInfoRemove(kItem) ? 1 : 0);  // not the price: its add below then meets the new table by itself
    const Tables t3 = tablesNow(g_root);
    snprintf(d, sizeof(d), "removed (1 item, 2 award): %d; ", removed);
    check("item table reload: removing the item and the award is refused and the new tables are left as they are", removed == 0 && t3 == t2 && gamesOwn(), (d + t3.text()).c_str());
    const bool again = addAll();
    const Tables t4 = tablesNow(g_root);
    check("item table reload: a new item, award and price can be added", again && oursFound() == 7 && gamesOwn() && oursIn(t4, t2), t4.text().c_str());
    const int out = removeAll();
    const Tables t5 = tablesNow(g_root);
    static const unsigned kRowBytes[3] = {0x68, 0x70, 0x28};
    bool copies = t5.read;
    int rows = 0;
    for (int i = 0; i < 3 && t5.read; i++) rows |= t5.t[i].count == t2.t[i].count && sameRows(t5.t[i].base, t2.t[i].base, t2.t[i].count, kRowBytes[i]) ? 1 << i : 0;
    for (int i = 0; i < 3; i++) copies = copies && t5.t[i].base && t5.t[i].base != t2.t[i].base && t5.t[i].base != t4.t[i].base && t5.t[i].count == t2.t[i].count && !t5.t[i].cap;
    snprintf(d, sizeof(d), "removed %d, ready %d, the game's rows in it (1 items, 2 awards, 4 prices): %d; ", out, itemCatalogNow().ready, rows);
    check("item table reload: after the last remove each table has a copy of its own rows, its own count and capacity 0", out == 7 && copies && rows == 7 && !oursFound() && gamesOwn() && itemCatalogNow().ready, (d + t5.text()).c_str());
}

// ---- parts "awardsave", "awardsaveafter" and "awardsavemod": B54, the copied-save check (three boots on the second PC's own copy of the game's data, never a real save). Boot 1 (awardsave) makes the item and the
// award, grants it, and has the game write its story save through the free-roam autosave (as W5's wardrobesave does). Boot 2 (awardsaveafter) starts from a copy of that data WITHOUT the made item or award
// (ViceHook is loaded but nothing calls itemInfoAdd or awardAdd): the game must load, the wardrobe must read, and the game must be able to save again with whatever the save holds. Boot 3 (awardsavemod) starts from
// the same copy of boot 1's data and makes the item and award again: what the save kept is read before and after a second grant, and the tables swap twice with the item held.
static bool autosaveWait(char* seenOut, size_t cap) {
    std::string seen;
    vh::invoke<int>(0xC558FB942845F764ull);
    int last = -2;
    bool ran = false, done = false;
    for (ULONGLONG end = GetTickCount64() + 60000; GetTickCount64() < end; WAIT(100)) {
        const int now = autosaveRunning();
        if (now != last) seen += (seen.empty() ? "" : " ") + std::to_string(now), last = now;
        if (now == 1) ran = true;
        if (ran && now == 0) { done = true; break; }
    }
    pump(3000);  // the file is written after the job reads the player
    snprintf(seenOut, cap, "autosaveRunning as it went: %s", seen.c_str());
    return ran && done;
}
// what the save's wardrobe reads: how many pieces the player wears and how many of those the inventory counts, and two stock pieces the 2026-12-13 save owns (b54sv2 showed 38 worn and 7 owned in boot 2, so
// owned == worn is not a test: the numbers are logged in every boot and compared, and the two stock pieces must still count)
static void wardrobeReads(char* d, size_t cap, int* worn, int* owned, bool* stock) {
    static VhWornPiece pieces[512];
    const int n = std::min(pedWorn(me(), pieces, 512), 512);
    int own = 0;
    for (int i = 0; i < n; i++) own += itemCount(me(), pieces[i].item) >= 1;
    const int a = itemCount(me(), 0x84E508BAu), b = itemCount(me(), 0x28B9713Fu);
    snprintf(d, cap, "the player wears %d pieces and owns %d of them; the stock pieces 84E508BA and 28B9713F count %d and %d", n, own, a, b);
    *worn = n, *owned = own, *stock = a >= 1 && b >= 1;
}
void selftestAwardSave() {
    char d[400];
    const bool known = getHookFeature("awardAdd") != 0;
    check("B54 save 1: the award calls are known on this build", known, "");
    if (!known) return;
    const uint32_t clone = awardClone();
    check("B54 save 1: an item to copy is found", clone != 0, "");
    if (!clone) return;
    check("B54 save 1: the made item and its award", itemInfoAdd(kAwardItem, clone) && awardAdd(kAwardKey, kAwardItem, clone), "");
    int w1 = 0, o1 = 0;
    bool s1 = false;
    wardrobeReads(d, sizeof(d), &w1, &o1, &s1);
    stInfo("B54 save 1 wardrobe before the grant", d);
    check("B54 save 1: the wardrobe reads before the grant (pieces worn, the two stock pieces counted)", w1 > 0 && s1, d);
    const int before = itemCount(me(), kAwardItem);
    const uint32_t tx = itemAwardGrant(kAwardKey);
    pump(2500);
    const int after = itemCount(me(), kAwardItem);
    wardrobeReads(d, sizeof(d), &w1, &o1, &s1);
    stInfo("B54 save 1 wardrobe after the grant", d);
    snprintf(d, sizeof(d), "transaction %u; the made item %d before, %d after", tx, before, after);
    stInfo("B54 save 1 grant", d);
    check("B54 save 1: the made item is in the inventory before the save", tx != 0 && after >= 1, d);
    const bool saved = autosaveWait(d, sizeof(d));
    check("B54 save 1: the game's free-roam autosave ran with the made item held", saved, d);
}
void selftestAwardSaveAfter() {
    char d[400];
    pump(3000);
    check("B54 save 2: loaded without the made item or award (the game's own tables)", !awardHas(kAwardKey) && !itemInfoHas(kAwardItem), "");
    int first = -2, last = -2, changed = 0;
    for (int f = 0; f < 240; f++) {
        WAIT(0);
        last = itemCount(me(), kAwardItem);
        if (!f) first = last;
        changed += last != first;
    }
    snprintf(d, sizeof(d), "the made item (not in the game's tables) reads %d on the first frame, %d on the 240th, %d frames differ", first, last, changed);
    stInfo("B54 save 2 read", d);
    check("B54 save 2: the unknown item was read for 240 frames with no fault", true, d);
    int n = 0, owned = 0;
    bool stock = false;
    wardrobeReads(d, sizeof(d), &n, &owned, &stock);
    stInfo("B54 save 2 wardrobe", d);
    check("B54 save 2: the wardrobe reads (pieces worn, the two stock pieces the save owns still count)", n > 0 && stock, d);
    const bool saved = autosaveWait(d, sizeof(d));
    check("B54 save 2: the game saves again with whatever the save holds", saved, d);
}
void selftestAwardSaveMod() {
    char d[400];
    const uint32_t clone = awardClone();
    check("B54 save 3: an item to copy is found", clone != 0, "");
    if (!clone) return;
    pump(3000);
    const int held = itemCount(me(), kAwardItem);
    int wn = 0, wo = 0;
    bool ws = false;
    wardrobeReads(d, sizeof(d), &wn, &wo, &ws);
    stInfo("B54 save 3 wardrobe", d);
    check("B54 save 3: the wardrobe reads before the mod makes the item (pieces worn, the two stock pieces count)", wn > 0 && ws, d);
    check("B54 save 3: the made item and its award are made again", itemInfoAdd(kAwardItem, clone) && awardAdd(kAwardKey, kAwardItem, clone), "");
    const int withMod = itemCount(me(), kAwardItem);
    snprintf(d, sizeof(d), "the made item reads %d before the mod makes it and %d after", held, withMod);
    stInfo("B54 save 3 read", d);
    const uint32_t tx = itemAwardGrant(kAwardKey);
    pump(2500);
    const int again = itemCount(me(), kAwardItem);
    snprintf(d, sizeof(d), "the made item reads %d before the mod makes it, %d after, and %d after a second grant (transaction %u)", held, withMod, again, tx);
    stInfo("B54 save 3 grant", d);
    check("B54 save 3: the made item is in the inventory after the grant", again >= 1, d);
    check("B54 save 3: the tables swap twice with the item held", itemInfoAdd(kAwardItem2, clone) && awardAdd(kAwardKey2, kAwardItem2, clone) && awardRemove(kAwardKey2) && itemInfoRemove(kAwardItem2), "");
    int bad = 0, last = -2;
    for (int f = 0; f < 240; f++) {
        WAIT(0);
        last = itemCount(me(), kAwardItem);
        bad += last != again;
    }
    snprintf(d, sizeof(d), "240 frames after the swaps: %d reads differ from %d (last %d)", bad, again, last);
    check("B54 save 3: the item reads the same on every frame after the swaps", bad == 0, d);
}

void selftestItemInfoAfter() {
    check("B54: after the reload the item is gone and the game's own table is back", !itemInfoHas(kInfoKeyA) && !itemInfoHas(kInfoKeyB) && !itemInfoHas(joaat("vh_lua_item_b54_left")) && !itemInfoHas(kInfoKeyG) && !itemInfoHas(kInfoKeyH) && !itemInfoHas(kInfoKeyCap) && !itemInfoHas(kInfoKeyCap + 1), "");
}

// ---- part "atlassize": W16, atlases of other sizes. gameAtlasAt makes pricedown alone at 180 px to the em and every
// font at 64; their places must scale with the size (pricedown's A against the 32 px atlas). The overlay then draws
// VICEHOOK about 120 px tall twice on a dark box: on the left from the 180 px atlas, on the right the same glyphs from
// the 32 px atlas stretched to the same size, so a picture shows the sharp one beside the soft one
// (tests/shots/atlassize-*.json).
void selftestAtlasSize() {
    char d[400];
    int big = -1, all = -1, def = -1, bw = 0, bh = 0, aw = 0, ah = 0, state[3] = {0, 0, 0};
    float em = 0;
    for (ULONGLONG end = GetTickCount64() + 90000; GetTickCount64() < end; WAIT(100)) {
        state[0] = gameAtlasAt("Pricedown", 180.f, &big, &bw, &bh);
        state[1] = gameAtlasAt(nullptr, 64.f, &all, &aw, &ah);
        state[2] = gameAtlas(&def, nullptr, nullptr, &em);
        if (state[0] && state[1] && state[2]) break;
    }
    char why[200] = "";
    if (state[0] != 1) gameAtlasAtError("pricedown", 180.f, why, sizeof(why));
    snprintf(d, sizeof(d), "pricedown at 180: %d (texture %d, %d x %d) %s; every font at 64: %d (%d x %d); the default: %d; an em of 4: %d", state[0], big,
             bw, bh, why, state[1], aw, ah, state[2], gameAtlasAt(nullptr, 4.f, nullptr, nullptr, nullptr));
    check("W16: pricedown alone at 180 px and every font at 64 px are made, and a size out of range is refused",
          state[0] == 1 && state[1] == 1 && state[2] == 1 && strstr(d, "an em of 4: -1"), d);
    VhAtlasPlace a32{}, a180{}, a64{}, icon64{}, icon32{};
    gameAtlasGlyph("pricedown", 'A', &a32), gameAtlasAtGlyph("pricedown", 180.f, "pricedown", 'A', &a180), gameAtlasAtGlyph(nullptr, 64.f, "pricedown", 'A', &a64);
    gameAtlasIcon("Main_Button_23", &icon32), gameAtlasAtIcon(64.f, "Main_Button_23", &icon64);
    const bool other = !gameAtlasAtGlyph("pricedown", 180.f, "futura_book", 'A', nullptr);  // not in the pricedown-only atlas
    snprintf(d, sizeof(d), "pricedown A: %dx%d advance %.1f at 32, %dx%d advance %.1f at 180, %dx%d at 64; icon %dx%d at 32, %dx%d at 64; futura in the pricedown atlas: %s",
             a32.w, a32.h, a32.advance, a180.w, a180.h, a180.advance, a64.w, a64.h, icon32.w, icon32.h, icon64.w, icon64.h, other ? "none" : "found");
    const float k = a32.advance > 0 ? a180.advance / a32.advance : 0;
    check("W16: the places scale with the size (180/32 and 64/32), and a one-font atlas has only that font",
          fabsf(k - 5.625f) < 0.1f && abs(a64.h - a32.h * 2) <= 2 && abs(icon64.w - icon32.w * 2) <= 2 && other, d);
    shot("atlassize-before", "overlay", [] { pump(1); });
    const float W = 1280.f, H = 720.f, size = 120.f;
    auto word = [&](int tex, float atlasEm, const char* font, float atlasSize, float x0) {
        float pen = x0;
        const float base = 0.45f * H, kk = size / atlasEm;
        for (const char* c = "VICEHOOK"; *c; c++) {
            VhAtlasPlace g{};
            const bool got = atlasSize > 0 ? gameAtlasAtGlyph(font, atlasSize, font, static_cast<unsigned char>(*c), &g)
                                           : gameAtlasGlyph(font, static_cast<unsigned char>(*c), &g);
            if (!got) continue;
            drawImagePart(tex, float(g.x), float(g.y), float(g.w), float(g.h), (pen - g.originX * kk) / W, (base - g.originY * kk) / H,
                          g.w * kk / W, g.h * kk / H, 1.f);
            pen += g.advance * kk;
        }
    };
    auto draw = [&]() {
        drawRect(0.0f, 0.2f, 1.0f, 0.35f, 0x101828FF);
        word(big, 180.f, "pricedown", 180.f, 0.03f * W);
        word(def, em, "pricedown", 0.f, 0.52f * W);
        pump(1);
    };
    for (int i = 0; i < 10; i++) draw();
    shot("atlassize-drawn", "overlay", draw);
}


// ---- part "sdf": W17, the game's fonts as a signed distance field. gameAtlasSdf("pricedown") is waited for, and the
// overlay draws VICEHOOK from it with drawImagePartSdf at 32, 96 and 200 px to the em on a dark box, three rows, from
// the one picture (tests/shots/sdf-*.json; sharpness by eye).
void selftestSdf() {
    char d[400];
    int tex = -1, w = 0, h = 0, state = 0;
    float em = 0, spread = 0;
    for (ULONGLONG end = GetTickCount64() + 60000; GetTickCount64() < end && (state = gameAtlasSdf("pricedown", &tex, &w, &h, &em, &spread)) == 0;) WAIT(100);
    char why[200] = "";
    if (state != 1) gameAtlasSdfError("pricedown", why, sizeof(why));
    VhAtlasPlace a{};
    const bool glyph = gameAtlasSdfGlyph("pricedown", "pricedown", 'A', &a);
    snprintf(d, sizeof(d), "state %d %s: texture %d, %d x %d, em %.0f, reach %.0f; A %dx%d origin %.0f,%.0f advance %.1f", state, why, tex, w, h, em, spread,
             a.w, a.h, a.originX, a.originY, a.advance);
    check("W17: pricedown as a distance field: a picture, its reach and the glyphs' places", state == 1 && spread > 0 && glyph && a.w > 0, d);
    shot("sdf-before", "overlay", [] { pump(1); });
    const float W = 1280.f, H = 720.f;
    auto row = [&](float size, float base) {
        float pen = 0.03f * W;
        const float k = size / em;
        for (const char* c = "VICEHOOK"; *c; c++) {
            VhAtlasPlace g{};
            if (!gameAtlasSdfGlyph("pricedown", "pricedown", static_cast<unsigned char>(*c), &g)) continue;
            drawImagePartSdf(tex, float(g.x), float(g.y), float(g.w), float(g.h), (pen - g.originX * k) / W, (base - g.originY * k) / H, g.w * k / W,
                             g.h * k / H, 0xFFFFFFFFu, spread);
            pen += g.advance * k;
        }
    };
    auto draw = [&]() {
        drawRect(0.f, 0.03f, 1.f, 0.94f, 0x101828FF);
        row(32.f, 0.12f * H);
        row(96.f, 0.33f * H);
        row(200.f, 0.80f * H);
        pump(1);
    };
    for (int i = 0; i < 10; i++) draw();
    shot("sdf-drawn", "overlay", draw);
}

// ---- part "sprite": W12, a mod's pictures where the game shows its own. Run with loose\w12\stream\vh_w12.ztd in the mods
// folder (hud_textures' layout with two of our own 64x64 pictures: player_status_cash_bag a plain white square for the
// map, player_status_danger a magenta disc with a green square for the phone; the C2 kit's -Loose) and vicerpf's mod
// loader. The dictionary is loaded; a safehouse marker 8 m from the player gets a sprite of the mod's own (mapSpriteAdd), and
// the stock phone icon app_icon_default is answered with the same picture (uiPictureSwap) on a phone tile that shows
// it. Pictures: the minimap with the marker, the phone open (tests/shots/sprite-*.json look for the magenta). Then the
// part reloads the plugins itself and, run again (sprite-reloaded.txt beside the plugin says so), makes the same
// marker sprite and tile again: both must show the game's own now, not the magenta.
constexpr uint64_t kAppIconDefault = 0x7F76BAFA77B67264ull;
// The save starts on the penthouse stool, a scene with the HUD hidden (b43-fe766e9 and b43-864ee86: the minimap pictures
// showed the loft, no minimap). So the part first lets go of the stool and moves to W10's spot outdoors, as part drive
// does; returns the number of moves (0: already away from the penthouse). The HUD takes a while to come back after that
// (b43-40e1200: the picture 4 s after the move had the phone out and no HUD, the one 8 s after had the minimap), so it
// waits for a phone task to end and then settles 6 s. In b43-6b10c30 the game reported no phone task (-1) and the 6 s
// were what brought the HUD back; g_spritePhoneMs says how long a phone took (-1: no phone task at all).
int g_spritePhoneMs = -1;
int spriteOutdoors() {
    const Ped p = me();
    const Vector3 spot = vec(-2328.3533f, -5819.5137f, 1.24108f);
    int moves = 0;
    for (; moves < 5 && drive::flat(ENTITY::GET_ENTITY_COORDS(p, FALSE), spot) > 50.f; moves++) {
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
        if (ENTITY::IS_ENTITY_ATTACHED(p)) ENTITY::DETACH_ENTITY(p, TRUE, TRUE);
        STREAMING::NEW_LOAD_SCENE_STOP();
        STREAMING::CLEAR_FOCUS();
        INTERIOR::CLEAR_ROOM_FOR_ENTITY(p);
        ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        pump(500);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(spot.x, spot.y, spot.z + 1.5f), FALSE, FALSE, FALSE, 0.f);
        STREAMING::REQUEST_COLLISION_AT_COORD(spot);
        pump(2000);
    }
    if (moves)
        for (int i = 0; i < 200 && !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(p); i++) pump(100), STREAMING::REQUEST_COLLISION_AT_COORD(spot);
    const ULONGLONG t0 = GetTickCount64();
    if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(p, FALSE)) {
        while (GetTickCount64() - t0 < 15000 && PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(p, FALSE)) pump(100);
        g_spritePhoneMs = int(GetTickCount64() - t0);
    }
    pump(6000);  // the HUD back and the player settled
    return moves;
}
// The game's idle camera hides the HUD, minimap and all, once the player has stood still a while: a pad press through the
// run script ends it, as in part markers (B15). Returns whether it was on, for the check lines.
bool spriteEndIdleCam() {
    if (!CAM::IS_CINEMATIC_IDLE_CAM_RENDERING()) return false;
    logLine("selftest: pipeask idle-cam pad LB 100");
    const std::wstring done = besideMe(L"shots\\idle-cam.done");
    for (ULONGLONG end = GetTickCount64() + 10000; GetTickCount64() < end && !DeleteFileW(done.c_str());) WAIT(100);
    WAIT(1500);
    return true;
}
// The pause map pictured by the run script (pausemappic: NAME-map.png the map, then the index's tabs); true once done
bool pauseMapPicture(const char* name) {
    logLine((std::string("selftest: pausemappic ") + name).c_str());
    const std::wstring base = besideMe(L"shots\\") + std::wstring(name, name + strlen(name));
    for (ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end; WAIT(250)) {
        if (DeleteFileW((base + L".done").c_str())) return pump(2000), true;
        if (DeleteFileW((base + L".none").c_str())) return pump(2000), false;
    }
    return false;
}
bool spritePhoneOpen(uint32_t id) {
    auto press = [](int pad, const char* control) {
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat(control), 1.0f);
        pump(500);
    };
    for (int tries = 0; phoneAppShown(id) < 1 && tries < 6; tries++) {
        press(tries % 3, "INPUT_PHONE");
        for (ULONGLONG t = GetTickCount64(); phoneAppShown(id) < 1 && GetTickCount64() < t + 5000;) WAIT(100);
    }
    pump(1500);  // the icons come in after the list
    return phoneAppShown(id) >= 1;
}
void spritePhoneClose() {
    for (int pad = 0; pad < 3; pad++)
        for (int f = 0; f < 3; f++, WAIT(0)) PAD::SET_CONTROL_VALUE_NEXT_FRAME(pad, joaat("INPUT_GAME_MENU_CANCEL"), 1.0f);
    pump(1500);
}
void selftestSprite() {
    char d[300];
    const std::wstring flag = besideMe(L"sprite-reloaded.txt");
    const bool after = GetFileAttributesW(flag.c_str()) != INVALID_FILE_ATTRIBUTES;
    const int moves = after ? 0 : spriteOutdoors();
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    const uint32_t tile = 0x56485402;  // "VHT" 2
    if (!after) {
        check("W12: getHookFeature has mapSpriteAdd and uiPictureSwap", getHookFeature("mapSpriteAdd") == 1 && getHookFeature("uiPictureSwap") == 1,
              "getHookFeature");
        int state = 0;
        for (ULONGLONG end = GetTickCount64() + 20000; GetTickCount64() < end && (state = pictureDictionaryLoad("vh_w12")) == 0;) WAIT(200);
        snprintf(d, sizeof(d), "pictureDictionaryLoad(vh_w12) %d; a dictionary the game hasn't: %d", state, pictureDictionaryLoad("vh_w12_none"));
        check("W12: the loose dictionary loads, and one the game hasn't is refused", state == 1 && strstr(d, "hasn't: -1"), d);
        // map sprites are white shapes the map tints with the marker's colour (the game's blip_*): a plain white square;
        // the phone icon is a picture in its own colours (the magenta disc with a green square)
        const uint32_t sprite = mapSpriteAdd("vh_w12", "player_status_cash_bag");
        // the safehouse style draws its sprite on the minimap (a friendly marker is only a dot there); 8 m off, in view
        const int marker = mapMarkerAdd(vec(p.x + 8.f, p.y, p.z), VH_MARKER_SAFEHOUSE);
        mapMarkerColour(marker, VH_MARKER_COLOUR_PURPLE);  // a colour little else on the minimap has
        pump(2000);
        const bool idle = spriteEndIdleCam();
        shot("sprite-marker-stock");  // the safehouse icon in purple, before the mod's sprite
        const BOOL on = sprite && marker && mapMarkerSprite(marker, sprite);
        pump(2000);  // the game applies a new sprite later in the frame, or a frame after (SET_BLIP_SPRITE queues it)
        VhMarkerInfo info{};
        mapMarkerInfo(marker, &info);
        snprintf(d, sizeof(d), "sprite %08X, marker %d, mapMarkerSprite %d, the game holds sprite %08X; moved outdoors %d time(s), the phone put away after %d ms (-1 none), idle camera ended first %d",
                 sprite, marker, on, info.sprite, moves, g_spritePhoneMs, idle);
        check("W12: a marker takes the mod's sprite", on && info.sprite == sprite, d);
        FILE* f = nullptr;
        if (!_wfopen_s(&f, flag.c_str(), L"w") && f) fprintf(f, "%u\n", sprite), fclose(f);
        spriteEndIdleCam();
        shot("sprite-marker");
        // B43 (vicehook #86): the pause map draws the mod's sprite too, not the bank icon its record was copied from. In
        // one picture of the pause map: this marker (8 m east) with the mod's sprite, and a second one 8 m west with the
        // game's own blip_location_bank sprite, both purple. The mod's white square shows as a filled purple square, the
        // bank as a pin with a white sign; with the bank's tail picture left in the record both were the bank's pin
        // (sprite-pm-map.json). Two pictures don't do: the map's view moves a little between them (b43-920269d).
        const int bankMarker = mapMarkerAdd(vec(p.x - 8.f, p.y, p.z), VH_MARKER_SAFEHOUSE);
        mapMarkerColour(bankMarker, VH_MARKER_COLOUR_PURPLE);
        const BOOL bankOn = bankMarker && mapMarkerSprite(bankMarker, 0x8A7166BC);
        pump(1500);
        const bool pm = pauseMapPicture("sprite-pm");
        snprintf(d, sizeof(d), "the mod's sprite on the marker 8 m east %d, the bank's on one 8 m west %d, the pause map pictured %d (sprite-pm-map)",
                 on, bankOn, pm);
        check("B43: the pause map pictured with the mod's sprite and the game's bank sprite side by side", on && bankOn && pm, d);
        mapMarkerRemove(bankMarker);
        mapMarkerRemove(marker);
        const BOOL swapped = uiPictureSwap(kAppIconDefault, "vh_w12", "player_status_danger");
        const bool added = phoneAppAdd(tile, kAppIconDefault);
        const bool open = added && spritePhoneOpen(tile);
        snprintf(d, sizeof(d), "uiPictureSwap %d, tile added %d, phone open (the tile shown) %d", swapped, added, open);
        check("W12: the stock phone icon is answered with the mod's picture, on a tile in the open phone", swapped && open, d);
        shot("sprite-phone");
        spritePhoneClose();
        logLine("selftest: sprite: reloading the plugins (the part goes on after the reload)");
        pluginsReload();
        for (;;) WAIT(1000);
    }
    // after the reload: the same sprite and icon, now with nothing answering them
    uint32_t sprite = 0;
    FILE* f = nullptr;
    if (!_wfopen_s(&f, flag.c_str(), L"r") && f) fscanf_s(f, "%u", &sprite), fclose(f);
    DeleteFileW(flag.c_str());
    const int marker = mapMarkerAdd(vec(p.x + 8.f, p.y, p.z), VH_MARKER_SAFEHOUSE);
    mapMarkerColour(marker, VH_MARKER_COLOUR_PURPLE);
    if (marker && sprite) mapMarkerSprite(marker, sprite);
    pump(2000);
    const bool idle = spriteEndIdleCam();
    shot("sprite-marker-gone");
    mapMarkerRemove(marker);
    const bool added = phoneAppAdd(tile, kAppIconDefault), open = added && spritePhoneOpen(tile);
    snprintf(d, sizeof(d), "after the reload: sprite %08X on a new marker %d; tile added %d, phone open %d; idle camera ended first %d", sprite,
             marker, added, open, idle);
    check("W12: after the reload the same sprite is on a new marker and the tile is shown again (the pictures must show the game's own, not the mod's)",
          sprite && marker && open, d);
    shot("sprite-phone-gone");
    spritePhoneClose();
    phoneAppRemove(tile);
}

// ---- part "spriteswap": mapSpriteSwap on the game's own map sprites, with the picture taken from the sprite's record. Run
// with loose\w12\stream\vh_w12.ztd in the mods folder before the game starts, as part sprite. One marker at a time, all on the
// same spot and in purple, each made new and pictured on the minimap: the game's pictures first, then with the mod's
// plain white square swapped in, then restored. blip_store_food_burgershot and blip_store_food_peewees both draw
// blip_store_food_takeaway, and only the first is swapped. blip_store_food_pollodiablo_drivethru is swapped before this part
// shows it: if only that one changes, the map keeps a picture it has made. blip_location_bank's picture has its own name.
// Then the ~BLIP_...~ icons in the hint box, before and after a swap to the magenta disc: no check, the pictures answer it.
// Last the pause map, no check either: it draws another sprite for some of them, with a picture of the same name.
// What a picture shows is read from the pictures (tests/shots/spriteswap-*.json only ask that the marker is there): the
// square fills its own box in the marker's flat purple. The game's house icon doesn't, the food and bank icons weren't measured.
void selftestSpriteSwap() {
    char d[500];
    constexpr uint32_t kBurger = 0x90C51895, kPeewees = 0xA10E0F45, kDrive = 0x11FA6853, kBank = 0x8A7166BC, kHalo = 0xEFC64107;
    constexpr uint32_t kSwapped[] = {kBurger, kDrive, kBank};
    if (lacks("mapSpriteSwap")) return setupMiss("spriteswap: this ViceHook has mapSpriteSwap", "an older ViceHook.dll");
    int state = 0;
    for (ULONGLONG end = GetTickCount64() + 20000; GetTickCount64() < end && (state = pictureDictionaryLoad("vh_w12")) == 0;) WAIT(200);
    if (state != 1) {
        snprintf(d, sizeof(d), "pictureDictionaryLoad(vh_w12) %d: loose\\w12\\stream\\vh_w12.ztd goes in the mods folder before the game starts", state);
        return setupMiss("spriteswap: the test's pictures", d);
    }
    // one swap that worked before too (by the code), so a FALSE further down is a refusal and not a build where ViceHook can't swap at all
    if (getHookFeature("mapSpriteAdd") != 1 || !mapSpriteSwap(kBank, "vh_w12", "player_status_cash_bag"))
        return setupMiss("spriteswap: ViceHook can swap a map sprite in this game", "it can't: see the pictures: and mapSpriteSwap: lines in ViceHook.log");
    mapSpriteRestore(kBank);
    // a name the game doesn't have, and a sprite whose record names no picture: refused, with a line each
    const uint32_t none = joaat("vh_no_such_sprite");
    const BOOL noneOn = mapSpriteSwap(none, "vh_w12", "player_status_cash_bag"), haloOn = mapSpriteSwap(kHalo, "vh_w12", "player_status_cash_bag");
    WAIT(500);  // ViceHook writes its log from a thread of its own
    const std::string log = logSinceLoad();
    auto refused = [&](uint32_t sprite) {
        char line[80];
        snprintf(line, sizeof(line), "mapSpriteSwap: the game has no map sprite 0x%08X", sprite);
        return log.find(line) != std::string::npos;
    };
    snprintf(d, sizeof(d), "0x%08X: %d, a log line %d; blip_emoji_halo: %d, a log line %d", none, noneOn, refused(none), haloOn, refused(kHalo));
    check("spriteswap: a sprite the game doesn't have and one without a picture are refused, and ViceHook.log says so",
          !noneOn && !haloOn && refused(none) && refused(kHalo), d);
    if (noneOn) mapSpriteRestore(none);
    if (haloOn) mapSpriteRestore(kHalo);

    const int moves = spriteOutdoors();
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    const float yaw = CAM::GET_GAMEPLAY_CAM_ROT(2).z, fx = -sinf(yaw), fy = cosf(yaw);  // radians; the minimap turns with the camera
    const Vector3 spot = vec(p.x + fx * 8.f + fy * 4.f, p.y + fy * 8.f - fx * 4.f, p.z);  // 8 m ahead, 4 m right: clear of the player's arrow
    int pictures = 0, wanted = 0;
    std::string missed;
    auto picture = [&](const char* name, uint32_t sprite) {
        wanted++;
        const int marker = mapMarkerAdd(spot, VH_MARKER_SAFEHOUSE);
        const BOOL on = marker && mapMarkerSprite(marker, sprite) && mapMarkerColour(marker, VH_MARKER_COLOUR_PURPLE);
        pump(2500);  // a new marker pulses at first
        spriteEndIdleCam();
        VhMarkerInfo info{};
        const bool held = on && mapMarkerInfo(marker, &info) && info.sprite == sprite;
        const bool taken = shot(name);
        if (marker) mapMarkerRemove(marker);
        pump(500);
        if (held && taken) pictures++;
        else missed += std::string(missed.empty() ? "" : ", ") + name + (held ? " (no picture)" : " (the marker didn't take the sprite)");
    };
    picture("spriteswap-burger-game", kBurger);
    picture("spriteswap-bank-game", kBank);
    int swapped = 0;
    for (uint32_t sprite : kSwapped) swapped += mapSpriteSwap(sprite, "vh_w12", "player_status_cash_bag") != FALSE;
    picture("spriteswap-burger-mod", kBurger);
    picture("spriteswap-peewees-mod", kPeewees);
    picture("spriteswap-drive-mod", kDrive);
    picture("spriteswap-bank-mod", kBank);
    for (uint32_t sprite : kSwapped) mapSpriteRestore(sprite);
    picture("spriteswap-burger-back", kBurger);
    picture("spriteswap-peewees-back", kPeewees);
    picture("spriteswap-bank-back", kBank);
    snprintf(d, sizeof(d), "%d of 3 swaps taken; %d of %d pictures; moved outdoors %d time(s)", swapped, pictures, wanted, moves);
    check("spriteswap: blip_store_food_burgershot, blip_store_food_pollodiablo_drivethru and blip_location_bank take a swap", swapped == 3, d);
    if (pictures != wanted) setupMiss("spriteswap: a picture of each marker", missed.c_str());

    // the icons in a text: the burger sprite's own name is also a texture of the game's, which its marker doesn't show. An
    // icon found by the sprite's record changes with the swap, one found by its name doesn't. The bank's has to change either way
    std::string said;
    auto hint = [&](const char* name, const char* body) {
        const int id = hudHint("ViceHook test", body, 20.f);
        WAIT(1500);
        const int up = id ? hudMessageStatus(id) : -1;
        const bool taken = shot(name, "window", [] { WAIT(0); });
        const int after = id ? hudMessageStatus(id) : -1;
        if (id) hudHintClear(id);
        WAIT(1500);
        char one[120];
        snprintf(one, sizeof(one), "%s%s: id %d, status 0x%X, 0x%X after the picture (%d)", said.empty() ? "" : "; ", name, id, up, after, taken);
        said += one;
    };
    const char *burger = "Icon: ~BLIP_STORE_FOOD_BURGERSHOT~", *bank = "Icon: ~BLIP_LOCATION_BANK~";
    hint("spriteswap-text-burger-game", burger);
    hint("spriteswap-text-bank-game", bank);
    const BOOL burgerOn = mapSpriteSwap(kBurger, "vh_w12", "player_status_danger"), bankOn = mapSpriteSwap(kBank, "vh_w12", "player_status_danger");
    hint("spriteswap-text-burger-mod", burger);
    hint("spriteswap-text-bank-mod", bank);
    mapSpriteRestore(kBurger);
    mapSpriteRestore(kBank);
    char on[40];
    snprintf(on, sizeof(on), "; swaps %d %d", burgerOn, bankOn);
    stInfo("spriteswap: icons in a text", (said + on).c_str());

    // the pause map, last, as its menu holds this script: 8 m east the bank's sprite with the square swapped in, 8 m west
    // the gun range's, which nobody swapped. For both the pause map draws another sprite (blip_location_bank_tail)
    const Vector3 q = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    const BOOL square = mapSpriteSwap(kBank, "vh_w12", "player_status_cash_bag");
    int markers[2] = {}, placed = 0;
    for (int i = 0; i < 2; i++) {
        markers[i] = mapMarkerAdd(vec(q.x + (i ? -8.f : 8.f), q.y, q.z), VH_MARKER_SAFEHOUSE);
        placed += markers[i] && mapMarkerSprite(markers[i], i ? joaat("blip_store_gun_range") : kBank) && mapMarkerColour(markers[i], VH_MARKER_COLOUR_PURPLE);
    }
    pump(1500);
    const bool pm = pauseMapPicture("spriteswap-pm");
    for (int marker : markers)
        if (marker) mapMarkerRemove(marker);
    mapSpriteRestore(kBank);
    snprintf(d, sizeof(d), "swap %d, markers with their sprites %d of 2, pictured %d (spriteswap-pm-map)", square, placed, pm);
    stInfo("spriteswap: the pause map", d);
}

// ---- part "thumbs": W19, catalogue thumbnails. thumbGet for a vehicle (the banshee) and a weapon (the Kozlov Hind, the
// W18 sample's first) at 256 px: -2 at first, then a texture (try 1: 0 is a texture id, so -2 means not yet) once vicerpf has written the model and ViceHook has drawn it;
// both drawn side by side on the overlay for the picture; a kind it doesn't take is refused. Needs a vicerpf with
// `catalog glb` ([vicerpf] exe= in ViceHook.ini).
void selftestThumbs() {
    char d[600];
    // W19: and an animal, the bengal tiger (vicerpf 50cda14 writes animals; people are refused with its reason)
    const struct { const char* kind; const char* key; } want[3] = {{"vehicle", "4892be1f9e76de37"}, {"weapon", "01b42dd9"}, {"ped", "e7f7f58dc54686d9"}};
    int tex[3] = {}, first[3] = {};
    ULONGLONG took[3] = {};
    for (int i = 0; i < 3; i++) {
        const ULONGLONG t0 = GetTickCount64();
        first[i] = thumbGet(want[i].kind, want[i].key, 256);
        while ((tex[i] = thumbGet(want[i].kind, want[i].key, 256)) == -2 && GetTickCount64() - t0 < 60000) WAIT(100);
        took[i] = GetTickCount64() - t0;
    }
    char why[300] = "";
    thumbGetError(why, sizeof(why));
    snprintf(d, sizeof(d), "vehicle %s: first %d, then texture %d in %llu ms; weapon %s: first %d, then texture %d in %llu ms; ped %s: first %d, then texture %d in %llu ms; clothing refused %d; last error '%s'",
             want[0].key, first[0], tex[0], took[0], want[1].key, first[1], tex[1], took[1], want[2].key, first[2], tex[2], took[2],
             thumbGet("clothing", "01b42dd9", 256) == -1, why);
    check("W19: thumbGet makes a vehicle's, a weapon's and an animal's picture from the game's files (-2 first, then a texture)",
          first[0] == -2 && first[1] == -2 && first[2] == -2 && tex[0] >= 0 && tex[1] >= 0 && tex[2] >= 0 && tex[0] != tex[1] && tex[2] != tex[0] && tex[2] != tex[1], d);
    auto draw = [&]() {
        drawImage(tex[0], 0.10f, 0.20f, 0.20f, 0.f, 1.f);
        drawImage(tex[1], 0.40f, 0.20f, 0.20f, 0.f, 1.f);
        drawImage(tex[2], 0.70f, 0.20f, 0.20f, 0.f, 1.f);
        pump(1);
    };
    for (int i = 0; i < 10; i++) draw();
    shot("thumbs-drawn", "overlay", draw);
}

// ---- part "dressed": W20, a ped's look saved and given back, and the peds the game dresses itself. pedsDressed is
// started, then two peds are spawned (the game dresses each as it makes it): both show up in pedsDressed within 3 s
// and ped_dressed is raised. Ped A's look is saved, ped B's put on it and A's own put back: outfitApply's own changes
// aren't in pedsDressed, and an outfit saved again holds the same pieces as the first (the outfit store's record,
// read here as research w20dbg-24dae8d did: game+0x78A34D8 + index*0x80, {key, value} entries at +0x50).
namespace {
int g_dressedEvents;
Entity g_dressedSeen[512];
int g_dressedCount;
bool inList(const Entity* v, int n, Entity e) {
    for (int i = 0; i < n; i++)
        if (v[i] == e) return true;
    return false;
}
std::vector<std::pair<uint32_t, uint32_t>> outfitEntries(uint32_t handle) {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    const uintptr_t rec = (uintptr_t)getGameBase() + 0x78A34D8 + (handle & 0xFFFF) * 0x80;
    uint16_t gen = 0;
    uint32_t n = 0;
    uintptr_t arr = 0;
    SIZE_T got = 0;
    const HANDLE me = GetCurrentProcess();
    if (!ReadProcessMemory(me, (void*)(rec + 0x78), &gen, 2, &got) || gen != (handle >> 16)) return out;
    if (!ReadProcessMemory(me, (void*)(rec + 0x4C), &n, 4, &got) || n > 512 || !ReadProcessMemory(me, (void*)(rec + 0x50), &arr, 8, &got)) return out;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t kv[2];
        if (ReadProcessMemory(me, (void*)(arr + i * 8), kv, 8, &got)) out.push_back({kv[0], kv[1]});
    }
    std::sort(out.begin(), out.end());
    return out;
}
}  // namespace

void selftestDressed() {
    char d[600];
    static Entity seen[256];
    const int started = pedsDressed(seen, 256);
    // as a plugin would: on each ped_dressed, the list of that frame (w20dbg-fc37395: ped A was dressed while spawnPed
    // waited, before the part could ask, so asking only afterwards missed it)
    const int sub = eventSubscribe(g_module, "ped_dressed", [](const char*, const char*, void*) {
        g_dressedEvents++;
        static Entity now[256];
        const int n = std::min(pedsDressed(now, 256), 256);
        for (int i = 0; i < n && g_dressedCount < 512; i++) g_dressedSeen[g_dressedCount++] = now[i];
    }, nullptr);
    WAIT(500);
    const SpawnModel* amb = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    Ped a{}, b{};
    if (amb) spawnPed(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 3, 0)), 0.f, &a);
    if (amb) spawnPed(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(2, 3, 0)), 0.f, &b);
    bool gotA = false, gotB = false;
    int frames = 0;
    for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 3000 && !(gotA && gotB); frames++) {
        WAIT(0);
        gotA |= inList(g_dressedSeen, g_dressedCount, a), gotB |= inList(g_dressedSeen, g_dressedCount, b);
    }
    snprintf(d, sizeof(d), "first call %d; peds spawned %d %d; in pedsDressed: A %d, B %d (after %d frames); ped_dressed raised %d times", started, a.valid(), b.valid(),
             gotA, gotB, frames, g_dressedEvents);
    check("W20: the peds the game dresses as it makes them show up in pedsDressed, and ped_dressed is raised",
          started == 0 && a.valid() && b.valid() && gotA && gotB && g_dressedEvents > 0, d);
    WAIT(1500);
    const uint32_t sa = outfitSave(a), sb = outfitSave(b);
    const auto first = outfitEntries(sa);
    bool ownSeen = false;
    g_dressedCount = 0;
    const BOOL on = sb && outfitApply(a, sb);
    WAIT(1000);
    const BOOL back = sa && outfitApply(a, sa);
    WAIT(1000);
    ownSeen = inList(g_dressedSeen, g_dressedCount, a);
    WAIT(1000);
    const uint32_t sa2 = outfitSave(a);
    const auto again = outfitEntries(sa2);
    snprintf(d, sizeof(d), "outfits %08X %08X; B's on A %d, A's own back %d; A in pedsDressed after those %d; A's outfit %zu pieces, saved again %zu, %s",
             sa, sb, on, back, ownSeen, first.size(), again.size(), first == again ? "the same" : "NOT the same");
    check("W20: a ped's saved look comes back piece for piece, and outfitApply's own changes aren't counted as the game's",
          on && back && !ownSeen && first.size() > 5 && first == again, d);
    eventUnsubscribe(sub);
    for (uint32_t o : {sa, sb, sa2})
        if (o) outfitRelease(o);
    for (Ped* p : {&a, &b})
        if (p->valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(p));
}

// ---- part "catalog": W18, catalogGet. Each kind is waited for (vicerpf makes the files the first time, a few
// seconds), read, and counted; weapons, clothing and kits are counted again in the game's own item database (by
// group), and vehicles and peds in its model table (by type), with build 1.0.2.1's addresses (vh-reach's
// work/w18-catalog-research.md; the test only reads them). A weapon's name must be the game's own text for its label.
namespace catalogcheck {
bool readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!p || !VirtualQuery(p, &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return (const char*)p + n <= (const char*)mi.BaseAddress + mi.RegionSize;
}
int count(const std::string& json) {
    int n = 0;
    for (size_t at = 0; (at = json.find("{\"kind\":", at)) != std::string::npos; at++) n++;
    return n;
}
}  // namespace catalogcheck
void selftestCatalog() {
    using namespace catalogcheck;
    if (lacks("catalogGet")) return check("W18: catalogGet", false, "this ViceHook.dll has no catalogGet");
    char d[900];
    // the game's own counts
    const uintptr_t game = (uintptr_t)getGameBase();
    std::map<uint32_t, int> groups;
    const uint8_t* mgr = readable((void*)(game + 0xABB75A0), 8) ? *(const uint8_t* const*)(game + 0xABB75A0) : nullptr;
    if (mgr && readable(mgr, 0x68)) {
        const uint8_t* arr = *(const uint8_t* const*)(mgr + 0x58);
        const int n = *(const uint16_t*)(mgr + 0x60);
        for (int i = 0; i < n && arr && readable(arr + i * 0x68, 0x68); i++) {
            if (i % 2000 == 1999) WAIT(0);
            groups[*(const uint32_t*)(arr + i * 0x68 + 0x18)]++;
        }
    }
    std::map<int, int> types;
    const uint8_t* tab = (const uint8_t*)(game + 0x76D5CD0);
    const uint32_t buckets = readable(tab, 8) ? *(const uint32_t*)(tab + 4) : 0;
    for (uint32_t b = 0; b < buckets && b < 100000; b++) {
        if (b % 500 == 499) WAIT(0);
        const uint8_t* bk = tab + 8 + b * 0x58;
        if (!readable(bk, 0x58)) break;
        const int kc = *(const int*)(bk + 4);
        const uint32_t* idx = *(const uint32_t* const*)(bk + 0x18);
        for (int i = 0; i < kc && idx; i++) {
            using ArchFn = const uint8_t* (*)(uint32_t);
            const uint8_t* a = ((ArchFn)(game + 0x4E929D0))(idx[i]);
            types[a && readable(a + 0x99, 1) ? a[0x99] & 7 : -1]++;
        }
    }
    // catalogGet, each kind
    std::map<std::string, std::string> got;
    const ULONGLONG t0 = GetTickCount64();
    int first = 0;
    for (const char* k : {"weapon", "vehicle", "ped", "clothing", "kit", "part", "paint", "shopitem"}) {
        int n = 0;
        for (ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end && (n = catalogGet(k, nullptr, 0)) == 0; WAIT(100)) {}
        if (!first) first = static_cast<int>(GetTickCount64() - t0);
        if (n <= 0) {
            char why[400] = "";
            catalogGetError(why, sizeof(why));
            snprintf(d, sizeof(d), "%s: %d (%s)", k, n, why);
            return check("W18: catalogGet gives every kind", false, d);
        }
        std::string s(static_cast<size_t>(n) + 1, 0);
        catalogGet(k, s.data(), n + 1);
        s.resize(n);
        got[k] = s;
    }
    auto line = [&](const char* k, int live) {
        char b[96];
        snprintf(b, sizeof(b), "%s %d (game %d); ", k, count(got[k]), live);
        return std::string(b);
    };
    const int weapons = count(got["weapon"]), clothing = count(got["clothing"]), kits = count(got["kit"]), vehicles = count(got["vehicle"]),
              peds = count(got["ped"]);
    std::string c = line("weapon", groups[0xE68A4A98]) + line("clothing", groups[0xC2286F01]) + line("kit", groups[0xB9B40A57]) +
                    line("vehicle", types[5]) + line("ped", types[6]);
    char rest[200];
    snprintf(rest, sizeof(rest), "part %d, paint %d, shopitem %d; the files ready after %d ms", count(got["part"]), count(got["paint"]),
             count(got["shopitem"]), first);
    c += rest;
    const bool wellFormed = std::all_of(got.begin(), got.end(), [](auto& kv) { return kv.second.front() == '[' && kv.second.back() == ']'; });
    check("W18: catalogGet gives each kind, and the counts are the game's own (items by group, models by type)",
          wellFormed && weapons == groups[0xE68A4A98] && clothing == groups[0xC2286F01] && kits == groups[0xB9B40A57] && vehicles == types[5] &&
              weapons > 100 && vehicles > 300 && count(got["part"]) > 40000 && count(got["paint"]) > 500 && count(got["shopitem"]) > 1000,
          c.c_str());
    // peds: vicerpf lists the .zkit files, one more than the model table holds
    checkAccepted("W18: the ped count is the game's own, give or take the one .zkit the model table doesn't hold", std::abs(peds - types[6]) <= 1,
                  c.c_str(), peds == types[6] ? nullptr : "vicerpf counts 2715 .zkit files, the game's model table 2714 peds");
    // a weapon's name is the game's text for its label, in the language the game shows
    char text[256] = "";
    textLabelGet(0x01B42DD9, text, sizeof(text));
    const bool named = text[0] && got["weapon"].find(std::string("\"label\":\"01b42dd9\",\"name\":\"") + text + "\"") != std::string::npos;
    snprintf(d, sizeof(d), "the game's text for 01b42dd9: '%s'; in the weapon list: %s", text, named ? "yes" : "no");
    check("W18: a weapon's name is the game's own text for its label", named, d);
}

// ---- part "weaponlist": B93, vh.weapons, vh.find_weapon and getTextHeight. The control is this part's own reading: catalogGet's JSON gives
// the count and a weapon's name, and HAS_PED_GOT_WEAPON says the player hasn't that weapon before Lua finds it by name and gives it, and
// has it after. The height is drawn: a box of the measured size under one line and under two, in fonts 0 and 4.
void selftestWeaponList() {
    char d[900];
    const auto setup = [](const std::string& why) { logLine(("selftest SETUP: weaponlist: " + why + "; what comes after it was not tested").c_str()); };
    if (lacks("getTextHeight")) return check("B93: getTextHeight", false, "this ViceHook.dll has no getTextHeight");

    const char *one = "One line: \xC3\x85gjy", *two = "Two lines: \xC3\x85gjy\nand the second: \xC3\x85gjy";
    const float size = 0.05f, h1 = getTextHeight(one, size, 0), h2 = getTextHeight(two, size, 0), f1 = getTextHeight(one, size, 4), f2 = getTextHeight(two, size, 4);
    snprintf(d, sizeof(d), "size %.3f: font 0 one line %.4f, two %.4f; font 4 one line %.4f, two %.4f; empty %.4f", size, h1, h2, f1, f2, getTextHeight("", size, 0));
    check("B93: getTextHeight gives a line more than its size, two lines twice that, and 0 for no text",
          h1 > size && h1 < 2 * size && std::abs(h2 - 2 * h1) < 0.003f && f1 > 0 && std::abs(f2 - 2 * f1) < 0.003f && getTextHeight("", size, 0) == 0, d);
    const auto boxes = [&] {
        const struct { const char* text; float x, y, h; int font; } at[] = {{one, 0.05f, 0.15f, h1, 0}, {two, 0.05f, 0.35f, h2, 0}, {one, 0.55f, 0.15f, f1, 4}, {two, 0.55f, 0.35f, f2, 4}};
        for (const auto& b : at) {
            const char* wider = strchr(b.text, '\n') ? strchr(b.text, '\n') + 1 : b.text;
            drawRect(b.x, b.y, getTextWidthFont(wider, size, b.font), b.h, 0x0E1118E8);
            drawTextFont(b.text, b.x, b.y, size, 0xFFFFFFFF, 0, b.font);
        }
        WAIT(0);
    };
    for (ULONGLONG until = GetTickCount64() + 1000; GetTickCount64() < until;) boxes();
    check("B93: a picture of four texts, each over a box of its measured size", shot("text-height", "overlay", boxes), "text-height");

    int n = 0;
    for (ULONGLONG end = GetTickCount64() + 120000; GetTickCount64() < end && (n = catalogGet("weapon", nullptr, 0)) == 0; WAIT(100)) {}
    if (n <= 0) {
        char why[400] = "";
        catalogGetError(why, sizeof(why));
        return setup("catalogGet gave no weapons: " + std::to_string(n) + " " + why);
    }
    std::string json(static_cast<size_t>(n) + 1, 0);
    catalogGet("weapon", json.data(), n + 1);
    json.resize(n);
    // one the player hasn't, whose name is plain and only its own
    std::string name;
    uint32_t key = 0;
    for (const uint32_t k : {0x796A1F2Au, 0x9FCAD864u, 0x58A6DAA2u, 0x40C2BFB8u, 0x63900E61u, 0x362C337Eu}) {
        char mark[32];
        snprintf(mark, sizeof(mark), "\"key\":\"%08x\"", k);
        const size_t entry = json.find(mark), text = entry == std::string::npos ? entry : json.find("\"name\":\"", entry);
        if (text == std::string::npos || json.find('}', entry) < text || WEAPON::HAS_PED_GOT_WEAPON(me(), k, 0, FALSE)) continue;
        const std::string is = json.substr(text + 8, json.find('"', text + 8) - text - 8);
        const std::string whole = "\"name\":\"" + is + "\"";
        if (is.empty() || is.find('\\') != std::string::npos || json.find(whole) != json.rfind(whole)) continue;
        name = is, key = k;
        break;
    }
    if (!key) return setup("the player has every weapon this part would give, or their names are not plain");
    if (!GetModuleHandleW(L"ViceLua.asi")) return setup("no ViceLua.asi");
    for (const char* ev : {"vhfields.check", "vhfields.weaponsready"})
        eventSubscribe(g_module, ev, [](const char* event, const char* value, void*) { g_luaEvents.push_back({event, jsonText(value)}); }, nullptr);
    const size_t from = g_luaEvents.size();
    size_t cursor = from;
    snprintf(d, sizeof(d), "{\"name\":\"%s\",\"hash\":%u,\"count\":%d}", name.c_str(), key, catalogcheck::count(json));
    stInfo("B93: asked of the Lua mod", d);
    eventEmit("vhfields.weapons", d);
    std::string text;
    if (!luaEvent("vhfields.weaponsready", &cursor, 30000, &text)) return check("B93: the Lua mod answered (scripts\\vh-fields)", false, "nothing within 30 s");
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [event, line] = g_luaEvents[i];
        const size_t x = line.find('\t'), y = line.find('\t', x == std::string::npos ? 0 : x + 1);
        if (event != "vhfields.check" || x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(line.substr(x + 1, y - x - 1).c_str(), line.substr(0, x) == "1", line.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B93: the Lua mod reported its three checks", checks == 3, d);
    const BOOL has = WEAPON::HAS_PED_GOT_WEAPON(me(), key, 0, FALSE);
    snprintf(d, sizeof(d), "%s %08X: had 0, has %d", name.c_str(), key, has);
    check("B93: the player has the weapon Lua found by name, and hadn't before", has, d);
    float h = 0, w = 0;
    const float wantH = getTextHeight("Agj\nAgj", size, 4), wantW = getTextWidthFont("Agj", size, 4);
    const bool read = sscanf_s(text.c_str(), "%f %f", &h, &w) == 2;
    snprintf(d, sizeof(d), "Lua '%s', C++ %.6f %.6f", text.c_str(), wantH, wantW);
    check("B93: vh.text_height and vh.text_width in font 4 give what getTextHeight and getTextWidthFont give", read && std::abs(h - wantH) < 1e-5f && std::abs(w - wantW) < 1e-5f, d);
}

// ---- part "massreload": W21, a held mass across a plugin reload. The game's mass setter stays patched for the game's
// life (ViceHook.dll pinned); a reload lets every hold go (handlingDrop). Before: a driven banshee's mass held at 4
// times. The plugins reload through the pipe; this part goes on in the next instance: the car back on its own mass, and
// a mass set again held, so the patch still hands the game the held mass after the reload.
void selftestMassReload() {
    using namespace drive;
    char d[600];
    const std::wstring marker = besideMe(L"shots\\massreload");
    bool readOk = false;
    const std::string saved = readFileText(marker, &readOk);
    if (!readOk || saved.empty()) {
        Ped p = me();
        pump(5000);
        std::string why;
        fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
        alignas(16) Vector3 node{};
        alignas(16) float heading[4] = {};
        if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
            return check("W21 reload: a road", false, "no node");
        g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
        pump(1500);
        Entity car{}, drv{};
        spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
        spawnPed(kDriver, vec(node.x + 3.f, node.y, node.z + 0.5f), 0.f, &drv);
        if (!car.valid() || !drv.valid()) return check("W21 reload: a car and a driver", false, "");
        PED::SET_PED_INTO_VEHICLE(drv, car, -1);
        pump(1000);
        float m0 = -1, m1 = -1;
        vehicleHandlingGet(car, VH_HANDLING_MASS, &m0);
        const BOOL set = vehicleHandlingSet(car, VH_HANDLING_MASS, m0 * 4.f);
        pump(1500);
        vehicleHandlingGet(car, VH_HANDLING_MASS, &m1);
        snprintf(d, sizeof(d), "with a driver in: mass %.1f, set to %.1f: %d, read after 1.5 s %.1f", m0, m0 * 4.f, set, m1);
        check("W21 reload: before the reload, a driven banshee's set mass holds", set && fabsf(m1 - m0 * 4.f) < 0.5f, d);
        char keep[200];
        snprintf(keep, sizeof(keep), "%llx %llx %llx %llx %.1f", (unsigned long long)car.a, (unsigned long long)car.b,
                 (unsigned long long)drv.a, (unsigned long long)drv.b, m0);
        if (FILE* f = _wfopen(marker.c_str(), L"w")) fputs(keep, f), fclose(f);
        logLine("selftest: massreload: the mass held, reloading the plugins");
        carryOverReload();
        logLine("selftest: pipeask massreload reload");  // this instance goes; the next one goes on below
        for (;;) WAIT(1000);
    }
    DeleteFileW(marker.c_str());
    unsigned long long ca = 0, cb = 0, da = 0, db = 0;
    float m0 = 0;
    sscanf(saved.c_str(), "%llx %llx %llx %llx %f", &ca, &cb, &da, &db, &m0);
    Entity car{ca, cb}, drv{da, db};
    pump(1500);
    float after = -1, again = -1;
    vehicleHandlingGet(car, VH_HANDLING_MASS, &after);
    snprintf(d, sizeof(d), "the same car after the reload: mass %.1f (its own %.1f)", after, m0);
    check("W21 reload: the reload let the hold go, and the car is back on its own mass", m0 > 1.f && fabsf(after - m0) < 1.f, d);
    const BOOL set = vehicleHandlingSet(car, VH_HANDLING_MASS, m0 * 4.f);
    pump(1500);
    vehicleHandlingGet(car, VH_HANDLING_MASS, &again);
    snprintf(d, sizeof(d), "set again to %.1f: %d, read after 1.5 s with the driver in %.1f", m0 * 4.f, set, again);
    check("W21 reload: after the reload a set mass holds again on the driven car", set && fabsf(again - m0 * 4.f) < 0.5f, d);
    vehicleHandlingReset(car);
    if (drv.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&drv));
    if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
}

// ---- part "spritedbg": B43 research (vicehook #86: a mapSpriteAdd sprite shows on the minimap, but the pause map draws
// the bank icon). mapSpriteAdd copies blip_location_bank's record (game+0x1CC3750's answer, 0x70 bytes) and swaps its
// "blips" name64 and its texture joaat. Does the record hold another texture the pause map reads? The records of the
// bank and four other blips logged as 8-byte words, so the fields that differ, and any hash besides the sprite's own,
// show. Build 1.0.2.1 only (the address is read off the pattern's log line).
void selftestSpriteDbg() {
    using RecordFn = const uint8_t* (*)(uint32_t);
    const uintptr_t game = (uintptr_t)getGameBase();
    auto rec = reinterpret_cast<RecordFn>(game + 0x1CC3750);
    const struct { uint32_t h; const char* name; } blips[] = {{0x8A7166BC, "blip_location_bank"}, {0x2978A1CC, "blip_location_safehouse"},
        {0xE68E1AB0, "blip_safehouse"}, {0x1B6EE9F1, "blip_location_gym"}, {0x528C1922, "blip_location_garage"}};
    char d[1100];
    for (auto& b : blips) {
        const uint8_t* r = rec(b.h);
        std::string words;
        for (int k = 0; r && k < 0x80; k += 8) {
            char e[40];
            snprintf(e, sizeof(e), "+%02X %016llX ", k, (unsigned long long)*reinterpret_cast<const uint64_t*>(r + k));
            words += e;
        }
        snprintf(d, sizeof(d), "%s %08X: record %p (game+%llX): %s", b.name, b.h, (const void*)r,
                 r ? (unsigned long long)((uintptr_t)r - game) : 0ull, words.c_str());
        stInfo("spritedbg: a blip's record", d);
    }
    check("spritedbg: ran to the end (see the INFO lines)", true, "");
}
// ---- part "cursor": B56, run with ViceHook.ini [ui] hide_cursor=1 (-HookIni "[ui]|hide_cursor=1"). The test can't move
// the mouse (the PC may be in use), so it checks the window procedure in place and answering: ViceHook's procedure is in
// front of the game window's own; with the cursor kept hidden ("cursor hide"), a WM_SETCURSOR over the client area is
// answered and the window's own thread then has no cursor; "cursor off" puts the game's procedure back. Everything to
// the window is posted, not sent: in try 1 (b56-3340811b) a sent message waited out its 2 s, the window's thread
// waiting on this one.
void selftestCursor() {
    char d[700];
    pump(3000);
    HWND game = nullptr;
    long best = 0;
    struct Find { HWND* h; long* area; } f{&game, &best};
    EnumWindows([](HWND h, LPARAM p) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        wchar_t cls[64] = L"";
        GetClassNameW(h, cls, 64);
        if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !wcscmp(cls, L"ViceHookOverlay") || !wcscmp(cls, L"ConsoleWindowClass")) return TRUE;
        RECT r{};
        GetClientRect(h, &r);
        auto* fp = reinterpret_cast<Find*>(p);
        if (long a = (r.right - r.left) * (r.bottom - r.top); a > *fp->area) *fp->area = a, *fp->h = h;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&f));
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll"), owner = nullptr;
    auto procOwner = [&] {
        owner = nullptr;
        const LONG_PTR proc = game ? (IsWindowUnicode(game) ? GetWindowLongPtrW(game, GWLP_WNDPROC) : GetWindowLongPtrA(game, GWLP_WNDPROC)) : 0;
        if (proc) GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(proc), &owner);
        return owner;
    };
    for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 5000 && procOwner() != vh;) pump(250);
    const bool inFront = game && vh && owner == vh;
    snprintf(d, sizeof(d), "the game window %p (in front: %d); its procedure in %s; %s", static_cast<void*>(game), GetForegroundWindow() == game,
             owner == vh ? "ViceHook.dll" : "another module", pipeAsk("cursor-state", "cursor").c_str());
    check("B56: with hide_cursor=1, ViceHook's procedure is in front of the game window's own", inFront, d);
    const UINT ask = RegisterWindowMessageW(L"ViceHookCursorAsk");
    static std::atomic<long long> answer[3];  // the window thread's cursor, WM_SETCURSORs answered with none, written
    auto askWindow = [&] {
        answer[0] = -1, answer[1] = -1, answer[2] = 0;
        if (!game || !PostMessageW(game, ask, 0x56484341, reinterpret_cast<LPARAM>(answer))) return false;
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 3000 && !answer[2].load();) WAIT(0);
        return answer[2].load() == 1;
    };
    const LPARAM client = MAKELPARAM(HTCLIENT, WM_MOUSEMOVE);
    askWindow();
    const long long answeredBefore = answer[1].load();
    pipeAsk("cursor-hide", "cursor hide 4000");
    pump(500);
    if (game) PostMessageW(game, WM_SETCURSOR, reinterpret_cast<WPARAM>(game), client);
    const bool asked = askWindow();
    snprintf(d, sizeof(d), "kept hidden: the window's thread answered %d, its cursor %p, WM_SETCURSORs answered with none %lld (before %lld); %s", asked,
             reinterpret_cast<void*>(answer[0].load()), answer[1].load(), answeredBefore, pipeAsk("cursor-state2", "cursor").c_str());
    check("B56: hidden, ViceHook answers the game window's WM_SETCURSOR and the window's thread has no cursor",
          inFront && asked && answer[0].load() == 0 && answer[1].load() > answeredBefore, d);
    pipeAsk("cursor-show", "cursor hide 0");
    pump(500);
    if (game) PostMessageW(game, WM_SETCURSOR, reinterpret_cast<WPARAM>(game), client);
    const bool asked2 = askWindow();
    snprintf(d, sizeof(d), "not kept hidden: the window's thread answered %d, its cursor %p (the game's own, or none if the mouse is still over the window 3 s); %s",
             asked2, reinterpret_cast<void*>(answer[0].load()), pipeAsk("cursor-state3", "cursor").c_str());
    stInfo("cursor: the game's own answer", d);
    const std::string off = pipeAsk("cursor-off", "cursor off");
    pump(300);
    procOwner();
    snprintf(d, sizeof(d), "after \"cursor off\": the game window's procedure in %s; %s", owner == vh ? "ViceHook.dll" : owner ? "another module (the game's)" : "no module", off.c_str());
    check("B56: \"cursor off\" (as a stand-down does) puts the game window's own procedure back", inFront && owner && owner != vh, d);
}
// ---- part "introskip": B56, run with ViceHook.ini [ui] skip_intro=1 and the layer's own start-up presses off (the
// harness's input script plays nothing), so the only presses are ViceHook's. The game reaching the world at all shows
// the account picker was passed; ViceHook.log says how many presses it took and that they stopped when the scripts ran.
void selftestIntroSkip() {
    char d[600];
    pump(2000);
    bool read = false;
    const std::string log = readFileText(besideMe(L"ViceHook.log"), &read);
    const size_t on = log.find("skip_intro: A pressed every 2 s");
    const size_t at = log.find("skip_intro: pressed A ");
    const std::string said = at == std::string::npos ? "no skip_intro line" : log.substr(at, log.find('\n', at) - at);
    int presses = 0;
    unsigned long secs = 0;
    if (at != std::string::npos) sscanf_s(log.c_str() + at, "skip_intro: pressed A %d times over %lu s", &presses, &secs);
    snprintf(d, sizeof(d), "ViceHook.log %s; skip_intro on: %s; %s", read ? "read" : "NOT read", on != std::string::npos ? "yes" : "no", said.c_str());
    check("B56: with skip_intro=1 and no other start-up presses, the game got past the account picker into the world, ViceHook pressing A until the scripts ran",
          read && on != std::string::npos && presses >= 1 && said.find("until the game's scripts ran") != std::string::npos && me().valid(), d);
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}

namespace {
// ---- part "fields": B25, game fields by name. Each field is read out of this build's code (gameFieldInfo 1), then
// checked against the game's own natives: the top speed modifier reads what MODIFY_VEHICLE_TOP_SPEED set and takes a
// write; writing the siren's state bits turns IS_VEHICLE_SIREN_ON on and off (a police car); the knock-off setting
// follows SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE, and the player's own is put back. A ped's field on a car is refused.
// With ViceLua.asi and scripts\vh-fields (tests/luamods) beside it, the same from Lua.
void selftestFields() {
    char d[400], info[3][200] = {};
    const char* names[3] = {"vehicle.top_speed_modifier", "vehicle.siren.state", "ped.knock_off_vehicle"};
    int confirmed = 0;
    for (int i = 0; i < 3; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s", info[0], info[1], info[2]);
    check("B25: each game field is confirmed for this build", confirmed == 3, d);
    check("B25: gameFn finds the objective and the vehicle pool by name, and not a name it lacks",
          gameFn("uilog.objective.set") && gameFn("world.pool.vehicles") && !gameFn("uilog.nothing"), "gameFn");

    const SpawnModel *banshee = findModel("banshee"), *brigade = findModel("brigade");
    const Entity car = banshee ? spawnModel(SPAWN_VEHICLE, *banshee) : Entity{};
    double a = -1, b = -1, n = -1;
    VEHICLE::MODIFY_VEHICLE_TOP_SPEED(car, 25.f);
    const BOOL ra = gameFieldGet(car, names[0], &a);
    const BOOL w = gameFieldSet(car, names[0], 40.5);
    const BOOL rb = gameFieldGet(car, names[0], &b);
    const BOOL wrong = gameFieldGet(car, names[2], &n);
    snprintf(d, sizeof(d), "car %d; after the native's 25: %d %.2f; set 40.5 %d, read %d %.2f; a ped's field on it %d", car.valid(), ra, a, w, rb, b, wrong);
    check("B25: the top speed modifier reads what MODIFY_VEHICLE_TOP_SPEED set and takes a write; a ped's field on a car is refused",
          car.valid() && ra && a == 25.0 && w && rb && b == 40.5 && !wrong, d);

    const Entity cop = brigade ? spawnModel(SPAWN_VEHICLE, *brigade) : Entity{};
    double st = -1;
    const BOOL rs = gameFieldGet(cop, names[1], &st);
    const BOOL before = VEHICLE::IS_VEHICLE_SIREN_ON(cop);
    const int base = static_cast<int>(st) & ~0x38;
    gameFieldSet(cop, names[1], base | 0x08);
    const BOOL on = VEHICLE::IS_VEHICLE_SIREN_ON(cop);
    gameFieldSet(cop, names[1], base);
    const BOOL off = VEHICLE::IS_VEHICLE_SIREN_ON(cop);
    snprintf(d, sizeof(d), "police car %d; state read %d (0x%X), siren on before %d; with 0x08 set %d; with it cleared %d", cop.valid(), rs,
             static_cast<int>(st), before, on, off);
    check("B25: writing the siren state turns IS_VEHICLE_SIREN_ON on and off", cop.valid() && rs && on && !off, d);

    const Ped p = me();
    double was = -1, one = -1, three = -1, zero = -1;
    gameFieldGet(p, names[2], &was);
    PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(p, 1);
    gameFieldGet(p, names[2], &one);
    gameFieldSet(p, names[2], 3);
    gameFieldGet(p, names[2], &three);
    PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(p, 0);
    gameFieldGet(p, names[2], &zero);
    PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(p, was >= 0 && was <= 3 ? static_cast<int>(was) : 0);
    snprintf(d, sizeof(d), "was %.0f; after the native's 1: %.0f; set 3: %.0f; after the native's 0: %.0f", was, one, three, zero);
    check("B25: the knock-off setting follows SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE and takes a write", one == 1 && three == 3 && zero == 0, d);

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B25 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.ready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t at = g_luaEvents.size(), from = at;
    eventEmit("vhfields.start", "{}");
    const bool ready = luaEvent("vhfields.ready", &at, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B25: the Lua mod read and wrote game fields under ViceLua (scripts\\vh-fields)", ready && checks == 3, d);
}

// ---- part "weather": B38 batch 1, the weather fields. They are globals of the game's weather state, so no entity:
// weather.snow_level, weather.forced_type, weather.frozen, weather.change_type and weather.override_type. Each is read
// after the game's own weather natives set it, then written. The forced and the timed type are the type's place in the
// game's weather list, checked against what _GET_FORCED_WEATHER says (the hashes of the forced and the timed type) and
// the snow level against GET_SNOW_LEVEL. CLEAR_WEATHER_TYPE_PERSIST starts handing the weather back to the cycle, so
// the forced type is waited for, not read at once. Everything is put back. With ViceLua.asi and scripts\vh-fields
// beside it, the same from Lua ("vhfields.weather").
void selftestWeather() {
    char d[700], info[5][200] = {};
    const char* names[5] = {"weather.snow_level", "weather.forced_type", "weather.frozen", "weather.change_type", "weather.override_type"};
    int confirmed = 0;
    for (int i = 0; i < 5; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s | %s | %s", info[0], info[1], info[2], info[3], info[4]);
    check("B38: each weather field is confirmed for this build", confirmed == 5, d);
    if (confirmed != 5) return;
    auto get = [&](int i) { double v = -999; return gameFieldGet(Entity{}, names[i], &v) ? v : -999.0; };
    auto set = [&](int i, double v) { return gameFieldSet(Entity{}, names[i], v) == TRUE; };
    auto hashes = [&](uint32_t* forced, uint32_t* timed) { *forced = *timed = 0; MISC::_GET_FORCED_WEATHER(reinterpret_cast<Any>(forced), reinterpret_cast<Any>(timed)); };
    // CLEAR_WEATHER_TYPE_PERSIST: the forced type goes to -1 when the game has handed the weather back; seconds waited, or -1
    auto release = [&]() {
        MISC::CLEAR_WEATHER_TYPE_PERSIST();
        const ULONGLONG t0 = GetTickCount64();
        while (get(1) != -1 && GetTickCount64() - t0 < 120000) pump(250);
        return get(1) == -1 ? static_cast<double>(GetTickCount64() - t0) / 1000.0 : -1.0;
    };
    const double snow0 = get(0), forced0 = get(1), frozen0 = get(2), change0 = get(3), over0 = get(4);
    snprintf(d, sizeof(d), "at the start: snow %.3f, forced %.0f, frozen %.0f, change %.0f, override %.0f", snow0, forced0, frozen0, change0, over0);
    check("B38: the five fields read", snow0 > -999 && forced0 > -999 && frozen0 > -999 && change0 > -999 && over0 > -999, d);

    MISC::CLEAR_OVERRIDE_WEATHER();
    MISC::_SET_WEATHER_TYPE_FROZEN(FALSE);
    const double ovr = get(4), frz = get(2);
    const double secs = release();
    snprintf(d, sizeof(d), "override %.0f and frozen %.0f at once; the forced type %.0f %s", ovr, frz, get(1), secs >= 0 ? ("after " + std::to_string(secs) + " s").c_str() : "(never within 120 s)");
    check("B38: CLEAR_OVERRIDE_WEATHER and a thawed weather read -1 and 0 at once; CLEAR_WEATHER_TYPE_PERSIST takes the forced type to -1 within 120 s",
          ovr == -1 && frz == 0 && secs >= 0, d);

    MISC::_SET_WEATHER_TYPE_FROZEN(TRUE);
    const double fr1 = get(2);
    MISC::_SET_WEATHER_TYPE_FROZEN(FALSE);
    const double fr0 = get(2);
    const bool w1 = set(2, 1);
    const double fw1 = get(2);
    set(2, 0);
    const double fw0 = get(2);
    snprintf(d, sizeof(d), "frozen by the native %.0f, thawed %.0f; written 1: %d, read %.0f; written 0, read %.0f", fr1, fr0, w1, fw1, fw0);
    check("B38: weather.frozen follows _SET_WEATHER_TYPE_FROZEN and takes a write", fr1 == 1 && fr0 == 0 && w1 && fw1 == 1 && fw0 == 0, d);

    const Hash clear = joaat("am_clear"), shower = joaat("am_shower");
    uint32_t pa = 0, ta = 0, pb = 0, tb = 0;
    MISC::SET_WEATHER_TYPE(clear, TRUE, TRUE, FALSE, 0.f, FALSE, FALSE);
    pump(300);
    const double fa = get(1);
    hashes(&pa, &ta);
    MISC::SET_WEATHER_TYPE(shower, TRUE, TRUE, FALSE, 0.f, FALSE, FALSE);
    pump(300);
    const double fb = get(1);
    hashes(&pb, &tb);
    snprintf(d, sizeof(d), "am_clear forced: %.0f (the game's forced weather %08X, wanted %08X); am_shower: %.0f (%08X, wanted %08X)", fa, pa, clear, fb, pb, shower);
    check("B38: weather.forced_type is the forced weather's place in the game's weather list (SET_WEATHER_TYPE now and kept): its type is what _GET_FORCED_WEATHER says",
          fa >= 0 && fb >= 0 && fa != fb && pa == clear && pb == shower, d);
    const double secs2 = release();
    snprintf(d, sizeof(d), "the forced type after CLEAR_WEATHER_TYPE_PERSIST: %.0f %s", get(1), secs2 >= 0 ? ("after " + std::to_string(secs2) + " s").c_str() : "(never within 120 s)");
    check("B38: after SET_WEATHER_TYPE now and kept (am_shower is forced), CLEAR_WEATHER_TYPE_PERSIST takes the forced type back to -1 within 120 s", secs2 >= 0 && fb >= 0, d);

    const bool wa = set(1, fa);
    const double ra = get(1);
    uint32_t pw = 0, tw = 0;
    hashes(&pw, &tw);
    set(1, -1);
    const double rb = get(1);
    snprintf(d, sizeof(d), "wrote %.0f: %d, read %.0f, the game's forced weather %08X (am_clear %08X); wrote -1, read %.0f", fa, wa, ra, pw, clear, rb);
    check("B38: weather.forced_type takes a write, and the game's forced weather follows it", wa && ra == fa && pw == clear && rb == -1, d);
    MISC::SET_WEATHER_TYPE(shower, FALSE, FALSE, TRUE, 120.f, FALSE, FALSE);
    const double ch = get(3), fo = get(1);
    uint32_t pc = 0, tc = 0;
    hashes(&pc, &tc);
    const bool wc = set(3, -1);
    const double chAfter = get(3);
    snprintf(d, sizeof(d), "a timed change to am_shower over 120 s: change %.0f (the game's timed weather %08X, wanted %08X), forced %.0f; written -1: %d, read %.0f", ch, tc, shower, fo, wc, chAfter);
    check("B38: weather.change_type is the type of a timed change in progress (SET_WEATHER_TYPE over time): its type is what _GET_FORCED_WEATHER says, and it takes a write",
          ch >= 0 && tc == shower && wc && chAfter == -1, d);
    release();

    const double shIdx = fb;
    const bool wo = set(4, shIdx);
    const double ro = get(4);
    pump(1500);
    const Hash nextO = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME(), prevO = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME();
    const double stillO = get(4);
    MISC::CLEAR_OVERRIDE_WEATHER();
    const double clearedO = get(4);
    snprintf(d, sizeof(d), "wrote %.0f: %d, read %.0f; a second and a half later prev %08X next %08X, override %.0f; CLEAR_OVERRIDE_WEATHER: %.0f", shIdx, wo, ro, prevO, nextO, stillO, clearedO);
    check("B38: weather.override_type takes a write, and CLEAR_OVERRIDE_WEATHER puts it back to -1", wo && ro == shIdx && clearedO == -1, d);

    const bool ws = set(0, 0.75);
    const double s1 = get(0);
    pump(500);
    const float game1 = MISC::GET_SNOW_LEVEL();
    set(0, 0.25);
    pump(500);
    const float game2 = MISC::GET_SNOW_LEVEL();
    set(0, snow0);
    const double s2 = get(0);
    pump(500);
    const float game3 = MISC::GET_SNOW_LEVEL();
    snprintf(d, sizeof(d), "wrote 0.75: %d, read %.3f, GET_SNOW_LEVEL %.3f; wrote 0.25, GET_SNOW_LEVEL %.3f; put back %.3f, read %.3f, GET_SNOW_LEVEL %.3f", ws, s1, game1, game2, snow0, s2, game3);
    check("B38: weather.snow_level takes a write, GET_SNOW_LEVEL follows it, and it gives it back", ws && s1 == 0.75 && std::fabs(game1 - 0.75f) < 0.01f && std::fabs(game2 - 0.25f) < 0.01f && std::fabs(s2 - snow0) < 1e-6, d);
    set(3, -1);
    MISC::CLEAR_OVERRIDE_WEATHER();
    MISC::_SET_WEATHER_TYPE_FROZEN(frozen0 != 0 ? TRUE : FALSE);
    release();

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.wready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.weather", "{}");
    const bool done = luaEvent("vhfields.wready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and wrote the weather fields under ViceLua (scripts\\vh-fields)", done && checks == 2, d);
}

// ---- part "weather2": B38 batch 2, five more weather fields: weather.stay_after_change, weather.releasing,
// weather.hold_until, weather.scripted_type and weather.day_offset. Each is read after the game's own weather natives
// move it, then written and put back. A timed change from SET_WEATHER_TYPE sets the stay flag; releasing
// is raised by the game's call 0xB271E5BC174BBA1F and cleared by a plain timed change; SET_CURR_WEATHER_STATE sets
// the scripted type to the type of its first hash. The hold time and the day offset are written and put back. With
// ViceLua.asi and scripts\vh-fields beside it, the same from Lua ("vhfields.weather2").
void selftestWeather2() {
    char d[900], info[5][200] = {};
    const char* names[5] = {"weather.stay_after_change", "weather.releasing", "weather.hold_until", "weather.scripted_type", "weather.day_offset"};
    int confirmed = 0;
    for (int i = 0; i < 5; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s | %s | %s", info[0], info[1], info[2], info[3], info[4]);
    check("B38: each of the five more weather fields is confirmed for this build", confirmed == 5, d);
    if (confirmed != 5) return;
    auto get = [&](const char* n) { double v = -999; return gameFieldGet(Entity{}, n, &v) ? v : -999.0; };
    auto set = [&](const char* n, double v) { return gameFieldSet(Entity{}, n, v) == TRUE; };
    const double stay0 = get(names[0]), rel0 = get(names[1]), hold0 = get(names[2]), scr0 = get(names[3]), day0 = get(names[4]);
    snprintf(d, sizeof(d), "at the start: stay %.0f, releasing %.0f, hold %.0f, scripted %.0f, day offset %.0f", stay0, rel0, hold0, scr0, day0);
    check("B38: the five more fields read", stay0 > -999 && rel0 > -999 && hold0 > -999 && scr0 > -999 && day0 > -999, d);

    // a timed change: SET_WEATHER_TYPE over time sets the stay flag
    const Hash clear = joaat("am_clear"), shower = joaat("am_shower");
    MISC::SET_WEATHER_TYPE(shower, FALSE, FALSE, TRUE, 120.f, FALSE, FALSE);
    const double st1 = get(names[0]), idxShower = get("weather.change_type");
    const bool w0 = set(names[0], 0);
    const double st2 = get(names[0]);
    set(names[0], 1);
    const double st3 = get(names[0]);
    set("weather.change_type", -1);
    set(names[0], stay0);
    snprintf(d, sizeof(d), "after a timed change to am_shower (type %.0f): stay %.0f; written 0: %d, read %.0f; written 1, read %.0f", idxShower, st1, w0, st2, st3);
    check("B38: weather.stay_after_change is 1 after SET_WEATHER_TYPE over time, and takes a write", st1 == 1 && w0 && st2 == 0 && st3 == 1, d);

    // releasing: raised by the game's unnamed weather call 0xB271E5BC174BBA1F (a timed change with a second number), cleared
    // where any timed change starts
    MISC::SET_WEATHER_TYPE(clear, TRUE, TRUE, FALSE, 0.f, FALSE, FALSE);
    pump(300);
    const double idxClear = get("weather.forced_type");
    set("weather.forced_type", -1);
    MISC::SET_WEATHER_TYPE(shower, FALSE, FALSE, TRUE, 120.f, FALSE, FALSE);
    const double relPlain = get(names[1]);
    vh::invoke<void>(0xB271E5BC174BBA1Full, static_cast<uint64_t>(shower), 30.0f, 0.5f);
    const double relRaised = get(names[1]), chRaised = get("weather.change_type");
    const bool wr = set(names[1], 0);
    const double relWritten = get(names[1]);
    set(names[1], 1);
    const double relBack = get(names[1]);
    MISC::SET_WEATHER_TYPE(clear, FALSE, FALSE, TRUE, 120.f, FALSE, FALSE);
    const double relCleared = get(names[1]);
    set("weather.change_type", -1);
    set(names[1], rel0);
    snprintf(d, sizeof(d), "a plain timed change: releasing %.0f; after _0xB271E5BC174BBA1F(am_shower, 30, 0.5): %.0f (timed change %.0f, am_shower is %.0f); written 0: %d, read %.0f; written 1, read %.0f; after the next plain timed change: %.0f",
             relPlain, relRaised, chRaised, idxShower, wr, relWritten, relBack, relCleared);
    check("B38: weather.releasing is 1 after the game's call 0xB271E5BC174BBA1F (a timed change with a second number), 0 after a plain timed change, and takes a write",
          relPlain == 0 && relRaised == 1 && chRaised == idxShower && wr && relWritten == 0 && relBack == 1 && relCleared == 0, d);

    // the hold time: written and put back
    const double h0 = get(names[2]);
    const bool wh = set(names[2], 123456);
    const double h1 = get(names[2]);
    set(names[2], h0);
    const double h2 = get(names[2]);
    snprintf(d, sizeof(d), "was %.0f; written 123456: %d, read %.0f; put back, read %.0f", h0, wh, h1, h2);
    check("B38: weather.hold_until takes a write and gives it back", wh && h1 == 123456 && h2 == h0, d);

    // a scripted change: the scripted type is the type of the first hash
    MISC::SET_CURR_WEATHER_STATE(clear, shower, 0.5f, FALSE);
    pump(300);
    const double sc1 = get(names[3]);
    const bool wsc = set(names[3], -1);
    const double sc2 = get(names[3]);
    snprintf(d, sizeof(d), "SET_CURR_WEATHER_STATE(am_clear, am_shower, 0.5): scripted type %.0f (am_clear is %.0f, am_shower %.0f); written -1: %d, read %.0f", sc1, idxClear, idxShower, wsc, sc2);
    check("B38: weather.scripted_type is the type of the first weather of SET_CURR_WEATHER_STATE, and takes a write", idxClear >= 0 && sc1 == idxClear && wsc && sc2 == -1, d);

    // the day offset: written and put back
    const bool wd = set(names[4], day0 + 1);
    const double dd1 = get(names[4]);
    set(names[4], day0);
    const double dd2 = get(names[4]);
    snprintf(d, sizeof(d), "was %.0f; written %.0f: %d, read %.0f; put back, read %.0f", day0, day0 + 1, wd, dd1, dd2);
    check("B38: weather.day_offset takes a write and gives it back", wd && dd1 == day0 + 1 && dd2 == day0, d);
    set(names[3], scr0);
    set(names[2], hold0);

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.w2ready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.weather2", "{}");
    const bool done = luaEvent("vhfields.w2ready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and wrote the five more weather fields under ViceLua (scripts\\vh-fields)", done && checks == 2, d);
}

// ---- part "weather3": B38 batch 3, four more weather fields: weather.time_offset, weather.season_count, weather.season
// and weather.season_part. The season fields are checked against the game's own season call (_0xA1AFF1EBFAAD1345, the
// name hashes of a season and of its part, read from the game's season table at game+0xAB46538 of build 1.0.2.1): the
// season and the part follow it, and the first ones are put back the same way. The time offset is written and put back.
// With ViceLua.asi and scripts\vh-fields beside it, the same from Lua ("vhfields.weather3").
void selftestWeather3() {
    char d[900], info[4][200] = {};
    const char* names[4] = {"weather.time_offset", "weather.season_count", "weather.season", "weather.season_part"};
    int confirmed = 0;
    for (int i = 0; i < 4; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s | %s", info[0], info[1], info[2], info[3]);
    check("B38: each of the four more weather fields is confirmed for this build", confirmed == 4, d);
    if (confirmed != 4) return;
    auto get = [&](const char* n) { double v = -999; return gameFieldGet(Entity{}, n, &v) ? v : -999.0; };
    auto set = [&](const char* n, double v) { return gameFieldSet(Entity{}, n, v) == TRUE; };
    const double off0 = get(names[0]), count0 = get(names[1]), season0 = get(names[2]), part0 = get(names[3]);
    snprintf(d, sizeof(d), "at the start: time offset %.4f, seasons %.0f, season %.0f, part %.0f", off0, count0, season0, part0);
    check("B38: the four more fields read: 4 seasons, the season 0 to 3, the part 0 or 1, the time offset in 0 to 1",
          count0 == 4 && season0 >= 0 && season0 <= 3 && part0 >= 0 && part0 <= 1 && off0 >= 0 && off0 <= 1, d);

    const bool wo = set(names[0], 0.25);
    const double o1 = get(names[0]);
    set(names[0], off0);
    const double o2 = get(names[0]);
    snprintf(d, sizeof(d), "written 0.25: %d, read %.4f; put back %.4f, read %.4f", wo, o1, off0, o2);
    check("B38: weather.time_offset takes a write and gives it back", wo && o1 == 0.25 && std::fabs(o2 - off0) < 1e-6, d);

    // the game's season table: a pointer at game+0xAB46538, 0x18 bytes each (+0 the season's name hash, +8 its parts, 0x28
    // bytes each, the part's name hash first)
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    auto readPtr = [&](const uint8_t* at) -> const uint8_t* { return at && !IsBadReadPtr(at, 8) ? *reinterpret_cast<const uint8_t* const*>(at) : nullptr; };
    auto readU32 = [&](const uint8_t* at) -> uint32_t { return at && !IsBadReadPtr(at, 4) ? *reinterpret_cast<const uint32_t*>(at) : 0; };
    const uint8_t* sets = base ? readPtr(base + 0xAB46538) : nullptr;
    auto hashesOf = [&](int season, int part, uint32_t* sh, uint32_t* ph) {
        const uint8_t* e = sets ? sets + season * 0x18 : nullptr;
        *sh = readU32(e);
        *ph = readU32(readPtr(e ? e + 8 : nullptr) ? readPtr(e + 8) + part * 0x28 : nullptr);
        return *sh && *ph;
    };
    uint32_t s0 = 0, p0 = 0, s1 = 0, p1 = 0;
    const int target = (static_cast<int>(season0) + 1) % 4;
    const bool haveHashes = season0 >= 0 && hashesOf(static_cast<int>(season0), static_cast<int>(part0), &s0, &p0) && hashesOf(target, 0, &s1, &p1);
    double seasonAfter = -1, partAfter = -1, dayAfter = -1;
    const double day0 = get("weather.day_offset");
    if (haveHashes) {
        vh::invoke<void>(0xA1AFF1EBFAAD1345ull, static_cast<uint64_t>(s1), static_cast<uint64_t>(p1));
        pump(500);
        seasonAfter = get(names[2]), partAfter = get(names[3]), dayAfter = get("weather.day_offset");
    }
    snprintf(d, sizeof(d), "the game's season table %s; was season %.0f part %.0f (hashes %08X %08X), day offset %.0f; the call with season %d part 0 (%08X %08X): season %.0f, part %.0f, day offset %.0f",
             sets ? "read" : "not read", season0, part0, s0, p0, day0, target, s1, p1, seasonAfter, partAfter, dayAfter);
    check("B38: weather.season and weather.season_part follow the game's season call", haveHashes && seasonAfter == target && partAfter == 0, d);
    if (haveHashes) {
        vh::invoke<void>(0xA1AFF1EBFAAD1345ull, static_cast<uint64_t>(s0), static_cast<uint64_t>(p0));
        pump(500);
    }
    const double back = get(names[2]), backPart = get(names[3]);
    set("weather.day_offset", day0);
    snprintf(d, sizeof(d), "the first season put back with the same call: season %.0f, part %.0f (was %.0f, %.0f)", back, backPart, season0, part0);
    check("B38: the game's season call puts the first season and part back", back == season0 && backPart == part0, d);
    const bool ws = set(names[2], 2), wp = set(names[3], 1), wc = set(names[1], 4);
    const double r2 = get(names[2]), rp = get(names[3]), rc = get(names[1]);
    set(names[2], season0);
    set(names[3], part0);
    set(names[1], count0);
    snprintf(d, sizeof(d), "written season 2: %d, read %.0f; part 1: %d, read %.0f; count 4: %d, read %.0f; put back", ws, r2, wp, rp, wc, rc);
    check("B38: weather.season, weather.season_part and weather.season_count take a write and give it back", ws && r2 == 2 && wp && rp == 1 && wc && rc == 4 && get(names[2]) == season0 && get(names[3]) == part0, d);

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.w3ready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.weather3", "{}");
    const bool done = luaEvent("vhfields.w3ready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and wrote the four more weather fields under ViceLua (scripts\\vh-fields)", done && checks == 2, d);
}

// ---- part "relationship": B38, the relationship fields (Jason and Lucia's value and the range the story allows): the
// object the game keeps is read through relationship.value (0 to 100), relationship.range_high, relationship.range_low and
// relationship.blocked. The value is checked against the game's own native that reads it (_0x90E741FD01D39097), and the
// game's own set (_0xE511D254B392363D, points) is made with the range widened to 0 to 100 and unblocked, which it then takes;
// everything is put back. With ViceLua.asi and scripts\vh-fields beside it, the same from Lua ("vhfields.relationship").
void selftestRelationship() {
    char d[900], info[4][200] = {};
    const char* names[4] = {"relationship.value", "relationship.range_high", "relationship.range_low", "relationship.blocked"};
    int confirmed = 0;
    for (int i = 0; i < 4; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s | %s", info[0], info[1], info[2], info[3]);
    check("B38: each relationship field is confirmed for this build", confirmed == 4, d);
    if (confirmed != 4) return;
    auto get = [&](const char* n) { double v = -999; return gameFieldGet(Entity{}, n, &v) ? v : -999.0; };
    auto set = [&](const char* n, double v) { return gameFieldSet(Entity{}, n, v) == TRUE; };
    auto nativeValue = [&] { return vh::invoke<float>(0x90E741FD01D39097ull); };
    const double v0 = get(names[0]), h0 = get(names[1]), l0 = get(names[2]), b0 = get(names[3]);
    const float n0 = nativeValue();
    snprintf(d, sizeof(d), "value %.0f (the game's own read %.0f), range %.0f to %.0f, blocked %.0f", v0, n0, l0, h0, b0);
    check("B38: the relationship fields read sane (0 <= low <= high <= 100, blocked 0 or 1) and the value is the one the game reads",
          v0 >= 0 && v0 <= 100 && l0 >= 0 && l0 <= h0 && h0 <= 100 && (b0 == 0 || b0 == 1) && std::fabs(n0 - v0) < 0.5, d);
    if (!(v0 >= 0 && l0 >= 0 && l0 <= h0 && h0 <= 100)) return;

    // the game's own set, with the range widened and the block off: it takes the points
    const bool wh = set(names[1], 100), wl = set(names[2], 0), wb = set(names[3], 0);
    const int target = v0 == 41 ? 42 : 41;
    vh::invoke<void>(0xE511D254B392363Dull, target, 0);
    pump(300);
    const double v1 = get(names[0]);
    const float n1 = nativeValue();
    snprintf(d, sizeof(d), "range widened %d %d %d; the game's set to %d: the field reads %.0f, the game's own read %.0f", wh, wl, wb, target, v1, n1);
    check("B38: relationship.value follows the game's own set when the range allows it", wh && wl && wb && v1 == target && std::fabs(n1 - target) < 0.5, d);

    // a raw write and the put-back
    const bool wv = set(names[0], 63);
    const double v2 = get(names[0]);
    set(names[0], v0);
    set(names[2], l0);
    set(names[1], h0);
    set(names[3], b0);
    const double v3 = get(names[0]), h3 = get(names[1]), l3 = get(names[2]), b3 = get(names[3]);
    snprintf(d, sizeof(d), "written 63: %d, read %.0f; put back: value %.0f range %.0f to %.0f blocked %.0f (was %.0f, %.0f to %.0f, %.0f)", wv, v2, v3, l3, h3, b3, v0, l0, h0, b0);
    check("B38: the relationship fields take a write and give it back", wv && v2 == 63 && v3 == v0 && h3 == h0 && l3 == l0 && b3 == b0, d);

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.rready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.relationship", "{}");
    const bool done = luaEvent("vhfields.rready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and wrote the relationship fields under ViceLua (scripts\\vh-fields)", done && checks == 2, d);
}

// ---- part "carry": B38, the weapon carry limits (how many long guns, handguns and weapons of a third, limited kind the player
// may carry): inventory.weapon_carry_limit.long, .short and .third. The long gun number is checked against the game's own setter
// (_SET_LONGARM_CARRY_LIMIT, 0x8534B36C6846E0EF: inventory id, limit): raised by one through it and read, then put back through it.
// The handgun and third numbers take a raw write and give it back. A value outside 0 to 50 is refused. Nothing is lowered below
// what it was, so no weapon is taken. With ViceLua.asi and scripts\vh-fields beside it, the same from Lua ("vhfields.carry").
void selftestCarry() {
    char d[900], info[3][200] = {};
    const char* names[3] = {"inventory.weapon_carry_limit.long", "inventory.weapon_carry_limit.short", "inventory.weapon_carry_limit.third"};
    int confirmed = 0;
    for (int i = 0; i < 3; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s", info[0], info[1], info[2]);
    check("B38: each weapon carry limit field is confirmed for this build", confirmed == 3, d);
    if (confirmed != 3) return;
    auto get = [&](int i) { double v = -999; return gameFieldGet(Entity{}, names[i], &v) ? v : -999.0; };
    auto set = [&](int i, double v) { return gameFieldSet(Entity{}, names[i], v) == TRUE; };
    const double l0 = get(0), s0 = get(1), t0 = get(2);
    snprintf(d, sizeof(d), "long guns %.0f, handguns %.0f, third kind %.0f", l0, s0, t0);
    check("B38: the carry limits read as small whole numbers (the game gives Jason and Lucia 2, 2 and 1)",
          l0 >= 0 && l0 <= 50 && s0 >= 0 && s0 <= 50 && t0 >= 0 && t0 <= 50, d);
    if (!(l0 >= 0 && s0 >= 0 && t0 >= 0 && l0 <= 50 && s0 <= 50 && t0 <= 50)) return;

    // the game's own setter for long guns: up by one, then back to what it was
    const int inv = vh::invoke<int>(0x5C09919CEC2DCB5Dull, me());  // INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED
    vh::invoke<BOOL>(0x8534B36C6846E0EFull, inv, static_cast<int>(l0) + 1);
    pump(300);
    const double l1 = get(0);
    vh::invoke<BOOL>(0x8534B36C6846E0EFull, inv, static_cast<int>(l0));
    pump(300);
    const double l2 = get(0), s2 = get(1), t2 = get(2);
    snprintf(d, sizeof(d), "inventory %08X: the game's setter to %.0f, the field reads %.0f; back to %.0f, reads %.0f (handguns %.0f, third %.0f untouched)",
             static_cast<unsigned>(inv), l0 + 1, l1, l0, l2, s2, t2);
    check("B38: inventory.weapon_carry_limit.long is the number the game's own setter changes", l1 == l0 + 1 && l2 == l0 && s2 == s0 && t2 == t0, d);

    // raw writes of the other two, and the put-back
    const bool ws = set(1, s0 + 1), wt = set(2, t0 + 1);
    const double s1 = get(1), t1 = get(2), l3 = get(0);
    set(1, s0);
    set(2, t0);
    const double s3 = get(1), t3 = get(2);
    snprintf(d, sizeof(d), "written %.0f and %.0f: %d %d, read %.0f and %.0f (long guns still %.0f); put back %.0f and %.0f", s0 + 1, t0 + 1, ws, wt, s1, t1, l3, s3, t3);
    check("B38: the handgun and third kind limits take a write and give it back", ws && wt && s1 == s0 + 1 && t1 == t0 + 1 && l3 == l0 && s3 == s0 && t3 == t0, d);

    // out of range is refused and changes nothing
    const bool lo = set(1, -1), hi = set(2, 51), nan = set(0, std::nan(""));
    snprintf(d, sizeof(d), "-1 %d, 51 %d, not a number %d; now %.0f, %.0f, %.0f", lo, hi, nan, get(0), get(1), get(2));
    check("B38: a carry limit outside 0 to 50 is refused and nothing changes", !lo && !hi && !nan && get(0) == l0 && get(1) == s0 && get(2) == t0, d);

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.cready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.carry", "{}");
    const bool done = luaEvent("vhfields.cready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and wrote the weapon carry limits under ViceLua (scripts\\vh-fields)", done && checks == 2, d);
}

// A scripted camera 2.8 m in front of the player at chest height, looking at him, the other peds near him hidden (the window picture then
// shows the body); boneCameraOff gives it back.
static int bodyCamera() {
    Ped p = me();
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE), fw = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
    int cam = CAM::CREATE_CAMERA_WITH_PARAMS(joaat("DEFAULT_SCRIPTED_CAMERA"), vec(at.x + fw.x * 2.8f, at.y + fw.y * 2.8f, at.z + 0.4f), vec(0, 0, 0), 45.f, TRUE, 2);
    CAM::POINT_CAM_AT_COORD(cam, vec(at.x, at.y, at.z + 0.1f));
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    boneHideOthers(true);
    pump(4000);  // the first scripted camera of a session shows black for a while
    return cam;
}

// ---- parts "gear" and "gear2": B38, a vehicle's gearbox and engine as game fields. A banshee with a driver is set on the road at
// W10's spot as part drive does, the driver told to wander at speed, and the fields are read every 400 ms for 14 s. "gear" is the five
// gearbox ones (gear_count, current_gear, target_gear, first_forward_gear, reverse_gear), "gear2" the five that are left
// (final_drive, cvt, and the engine's speed, idle_speed and redline_speed), at most five fields a try. No native reads any of these,
// so the checks are that they read like a gearbox and an engine do: the structure is sane, the gear goes up as the car speeds up, the
// engine runs above idle when it moves and below its redline. With ViceLua.asi and scripts\\vh-fields beside it, a car made from
// Lua is read the same way ("vhfields.gear", "vhfields.gear2").
static bool gearScene(Entity* car, Entity* driver, char* d, size_t cap) {
    using namespace drive;
    Ped p = me();
    const Vector3 spot = vec(-2328.3533f, -5819.5137f, 1.24108f);
    pump(5000);
    std::string why;
    const bool ready = fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    int moves = 0;
    for (; moves < 5 && flat(ENTITY::GET_ENTITY_COORDS(p, FALSE), spot) > 50.f; moves++) {
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(p, FALSE, FALSE);
        if (ENTITY::IS_ENTITY_ATTACHED(p)) ENTITY::DETACH_ENTITY(p, TRUE, TRUE);
        STREAMING::NEW_LOAD_SCENE_STOP();
        STREAMING::CLEAR_FOCUS();
        INTERIOR::CLEAR_ROOM_FOR_ENTITY(p);
        ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        pump(500);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(spot.x, spot.y, spot.z + 1.5f), FALSE, FALSE, FALSE, 0.f);
        STREAMING::REQUEST_COLLISION_AT_COORD(spot);
        pump(2000);
    }
    if (moves)
        for (int i = 0; i < 200 && !ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(p); i++) pump(100), STREAMING::REQUEST_COLLISION_AT_COORD(spot);
    pump(moves ? 3000 : 0);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    const BOOL found = vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, at, reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE);
    snprintf(d, cap, "fixture %s, %d moves of our own; at %.1f %.1f %.1f, %.1f m from the spot; road node %d", ready ? "took" : why.c_str(), moves,
             at.x, at.y, at.z, flat(at, spot), found);
    if (flat(at, spot) >= 50.f || !found) return false;
    g_node = node, g_heading = heading[0];
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, car);
    spawnPed(kDriver, vec(node.x + 3.f, node.y, node.z + 0.5f), 0.f, driver);
    if (!driver->valid() || !car->valid()) return snprintf(d, cap, "car %d, driver %d", car->valid(), driver->valid()), false;
    PED::SET_PED_INTO_VEHICLE(*driver, *car, -1);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(*driver, TRUE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(*car, TRUE, TRUE, FALSE);
    pump(1000);
    const bool seated = VEHICLE::GET_PED_IN_VEHICLE_SEAT(*car, -1) == *driver;
    snprintf(d, cap, "a banshee with a driver in seat -1: %d, on the road at %.1f %.1f %.1f", seated, node.x, node.y, node.z);
    return seated;
}

static void gearLuaCheck(const char* what, const char* start, const char* ready, int want) {
    char d[200];
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo(what, "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", ready})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit(start, "{}");
    const bool done = luaEvent(ready, &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check((std::string("B38: the Lua mod read the vehicle fields under ViceLua (scripts\\vh-fields), ") + what).c_str(), done && checks == want, d);
}

// Reads the fields NAMES (5) of CAR every 400 ms for 14 s while the driver wanders at speed: per field its lowest and highest value, and
// the car's top speed.
struct GearTrace { double lo[5], hi[5], top; int reads, missing; };
static GearTrace gearTrace(Entity car, Entity driver, const char* const names[5]) {
    GearTrace t{};
    for (int i = 0; i < 5; i++) t.lo[i] = 1e30, t.hi[i] = -1e30;
    TASK::TASK_VEHICLE_DRIVE_WANDER(driver, car, 30.f, 0x104087, FALSE);
    for (int ms = 0; ms < 14000; ms += 400) {
        pump(400);
        t.top = std::max(t.top, static_cast<double>(ENTITY::GET_ENTITY_SPEED(car)));
        for (int i = 0; i < 5; i++) {
            double v = 0;
            if (!gameFieldGet(car, names[i], &v)) { t.missing++; continue; }
            t.lo[i] = std::min(t.lo[i], v), t.hi[i] = std::max(t.hi[i], v);
        }
        t.reads++;
    }
    return t;
}

void selftestGear() {
    char d[900], info[5][200] = {};
    const char* names[5] = {"vehicle.gearbox.gear_count", "vehicle.gearbox.current_gear", "vehicle.gearbox.target_gear",
                            "vehicle.gearbox.first_forward_gear", "vehicle.gearbox.reverse_gear"};
    int confirmed = 0;
    for (int i = 0; i < 5; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s | %s | %s", info[0], info[1], info[2], info[3], info[4]);
    check("B38: each gearbox field is confirmed for this build", confirmed == 5, d);
    if (confirmed != 5) return;
    Entity car{}, driver{};
    const bool scene = gearScene(&car, &driver, d, sizeof(d));
    check("B38: a car with a driver to read", scene, d);
    if (!scene) return;
    auto get = [&](const char* n) { double v = -999; return gameFieldGet(car, n, &v) ? v : -999.0; };
    const double count = get(names[0]), now0 = get(names[1]), first = get(names[3]), rev = get(names[4]);
    snprintf(d, sizeof(d), "%.0f gears, first forward %.0f, reverse %.0f, in gear %.0f at a standstill", count, first, rev, now0);
    check("B38: the gearbox reads like one (1 to 16 gears, the first forward gear below the count, reverse -1 or below the first forward)",
          count >= 1 && count <= 16 && first >= 0 && first < count && rev >= -1 && rev < first, d);
    const GearTrace t = gearTrace(car, driver, names);
    snprintf(d, sizeof(d), "top speed %.1f m/s; current gear %.0f to %.0f, target %.0f to %.0f; %d reads, %d unavailable", t.top, t.lo[1], t.hi[1], t.lo[2], t.hi[2], t.reads, t.missing);
    check("B38: the current and the target gear stay inside the gearbox while the car drives", t.missing == 0 && t.lo[1] >= 0 && t.hi[1] < count && t.lo[2] >= -1 && t.hi[2] < count, d);
    check("B38: the car got up to speed and the gear went up with it", t.top > 8.0 && t.hi[1] > t.lo[1], d);
    const bool same = gameFieldSet(car, names[0], count) == TRUE;
    double v = -1;
    const bool back = gameFieldGet(car, names[0], &v) && v == count;
    double pv = 0;
    snprintf(d, sizeof(d), "a write of the same count %d, read back %d; a ped is not a car %d", same, back, gameFieldGet(me(), names[0], &pv));
    check("B38: a gearbox field takes a write and a ped is refused", same && back && !gameFieldGet(me(), names[0], &pv), d);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&driver));
    gearLuaCheck("the gearbox fields", "vhfields.gear", "vhfields.gready");
}

void selftestGear2() {
    char d[900], info[5][200] = {};
    const char* names[5] = {"vehicle.gearbox.final_drive", "vehicle.gearbox.cvt", "vehicle.engine.speed", "vehicle.engine.idle_speed",
                            "vehicle.engine.redline_speed"};
    int confirmed = 0;
    for (int i = 0; i < 5; i++) confirmed += gameFieldInfo(names[i], info[i], sizeof(info[i])) == 1;
    snprintf(d, sizeof(d), "%s | %s | %s | %s | %s", info[0], info[1], info[2], info[3], info[4]);
    check("B38: the final drive, cvt and engine speed fields are confirmed for this build", confirmed == 5, d);
    if (confirmed != 5) return;
    Entity car{}, driver{};
    const bool scene = gearScene(&car, &driver, d, sizeof(d));
    check("B38: a car with a driver to read", scene, d);
    if (!scene) return;
    auto get = [&](const char* n) { double v = -999; return gameFieldGet(car, n, &v) ? v : -999.0; };
    const double fd = get(names[0]), cvt = get(names[1]), idle = get(names[3]), red = get(names[4]), speed0 = get(names[2]);
    const double rpm = 60.0 / 6.283185307179586;
    snprintf(d, sizeof(d), "final drive %.3f, cvt %.0f, engine %.1f rad/s (%.0f rpm) at a standstill, idle %.1f (%.0f rpm), redline %.1f (%.0f rpm)", fd, cvt, speed0, speed0 * rpm, idle, idle * rpm, red, red * rpm);
    check("B38: the final drive is a ratio, cvt is 0 or 1, idle is below redline and both are engine speeds (idle 300 to 3000 rpm, redline 2000 to 20000)",
          fd > 0.1 && fd < 50 && (cvt == 0 || cvt == 1) && idle * rpm >= 300 && idle * rpm <= 3000 && red * rpm >= 2000 && red * rpm <= 20000 && idle < red, d);
    const char* trace[5] = {names[2], "vehicle.gearbox.current_gear", names[3], names[4], names[0]};
    const GearTrace t = gearTrace(car, driver, trace);
    snprintf(d, sizeof(d), "top speed %.1f m/s; engine %.0f to %.0f rpm (idle %.0f, redline %.0f); %d reads, %d unavailable", t.top, t.lo[0] * rpm, t.hi[0] * rpm, idle * rpm, red * rpm, t.reads, t.missing);
    check("B38: the engine speed runs above idle while the car drives and stays under the redline", t.missing == 0 && t.top > 8.0 && t.hi[0] > idle * 1.2 && t.hi[0] <= red * 1.1 && t.lo[0] >= 0, d);
    const bool w = gameFieldSet(car, names[2], 300.0) == TRUE;
    double v = -1;
    const bool back = gameFieldGet(car, names[2], &v) && std::fabs(v - 300.0) < 0.01;
    snprintf(d, sizeof(d), "wrote 300 rad/s: %d, read back %d (%.2f)", w, back, v);
    check("B38: the engine speed takes a write (the game overwrites it next frame)", w && back, d);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&driver));
    gearLuaCheck("the final drive and engine fields", "vhfields.gear2", "vhfields.g2ready");
}

// ---- part "body": B38, a ped's body controls (pedBody lists them, pedBodySet sets one through the game's own setter). The player's
// list is read (ids and values); every control is moved by 0.4 in turn with a picture before and after, then put back. A spawned ped is
// tried too. With ViceLua.asi and scripts\\vh-fields beside it, the same list and one set from Lua ("vhfields.body").
void selftestBody() {
    char d[900];
    const bool known = getHookFeature("pedBody") != 0 && getHookFeature("pedBodySet") != 0;
    check("B38: the ped body control calls are known on this build", known, "");
    if (!known) return;
    static VhBodyControl first[2048], now[2048];
    const int n0 = pedBody(me(), first, 2048);
    int dup = 0, bad = 0;
    for (int i = 0; i < n0 && i < 2048; i++) {
        bad += !std::isfinite(first[i].value) || first[i].id == 0;
        for (int j = 0; j < i; j++) dup += first[j].id == first[i].id;
    }
    snprintf(d, sizeof(d), "the player has %d body controls (%d duplicate ids, %d bad); first: id %08X value %g", n0, dup, bad, n0 > 0 ? first[0].id : 0, n0 > 0 ? first[0].value : 0.0f);
    check("B38: pedBody lists the player's body controls, each an id and a finite value", n0 > 0 && n0 <= 2048 && dup == 0 && bad == 0, d);
    if (n0 <= 0 || n0 > 2048) return;
    const int shortN = pedBody(me(), now, 2), noneN = pedBody(me(), nullptr, 0);
    check("B38: pedBody with a short list still says how many; with room for none it counts", shortN == n0 && noneN == n0, (std::to_string(shortN) + ", " + std::to_string(noneN)).c_str());
    check("B38: no ped, a vehicle or a bad capacity is -1", pedBody(Ped{}, now, 5) == -1 && pedBody(me(), nullptr, 5) == -1 && pedBody(me(), now, -1) == -1, "");
    check("B38: pedBodySet refuses an id the ped doesn't have, a value out of range and a value that is not a number",
          !pedBodySet(me(), 0x13572468, 0.0f) && !pedBodySet(me(), first[0].id, 11.0f) && !pedBodySet(me(), first[0].id, std::nanf("")) && !pedBodySet(me(), 0, 0.0f), "");

    // every control by 0.4, a picture, and back
    const int cam = bodyCamera();
    shot("body-before", "window", [] { WAIT(0); });
    int took = 0;
    for (int i = 0; i < n0; i++) took += pedBodySet(me(), first[i].id, first[i].value + 0.4f) == TRUE;
    pump(500);
    shot("body-moved", "window", [] { WAIT(0); });
    int held = 0, m = pedBody(me(), now, 2048);
    for (int i = 0; i < m && i < 2048; i++)
        for (int j = 0; j < n0; j++)
            if (now[i].id == first[j].id) held += std::fabs(now[i].value - (first[j].value + 0.4f)) < 0.01f;
    snprintf(d, sizeof(d), "of %d controls the game took %d at once and %d still held half a second later", n0, took, held);
    check("B38: pedBodySet moves body controls through the game's setter (at least one took it at once)", took >= 1, d);
    int back = 0;
    for (int i = 0; i < n0; i++) pedBodySet(me(), first[i].id, first[i].value);
    pump(500);
    shot("body-back", "window", [] { WAIT(0); });
    m = pedBody(me(), now, 2048);
    for (int i = 0; i < m && i < 2048; i++)
        for (int j = 0; j < n0; j++)
            if (now[i].id == first[j].id) back += std::fabs(now[i].value - first[j].value) < 0.01f;
    snprintf(d, sizeof(d), "%d of %d controls are back at their own value (the game drives the others)", back, n0);
    check("B38: the controls put back read as they were (nine in ten)", m == n0 && back * 10 >= n0 * 9, d);
    boneCameraOff(cam);

    const SpawnModel* mod = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    const Entity ped = mod ? spawnModel(SPAWN_PED, *mod) : Entity{};
    if (ped.valid()) {
        pump(1500);
        const int ns = pedBody(ped, now, 2048);
        snprintf(d, sizeof(d), "the spawned ped has %d body controls", ns);
        stInfo("B38 body, spawned ped", d);
    }

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.bready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.body", "{}");
    const bool done = luaEvent("vhfields.bready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read and set the body controls under ViceLua (scripts\\vh-fields)", done && checks == 1, d);
}

// ---- part "wornkey": B38, the key of each piece a ped wears (pedWornKeys). The player's list is read and compared with pedWorn's (the
// same pieces in the same order); each key must start with its item and end in 0xFF, keys are unique and read the same twice. Then, on two
// spawned peds of one model, a piece taken off the second is offered back with the first ped's key for the same item, through the
// game's own equip command (_0x33E80177B03DA5B6: ped, key bytes 0 to 7, key bytes 8 to 11, TRUE), as an INFO line (it returned 0 in
// runs b38t and b38u: the game wants the piece's asset requested first). With ViceLua.asi and scripts\\vh-fields beside it, the same list from Lua.
void selftestWornKey() {
    char d[900];
    const bool known = getHookFeature("pedWornKeys") != 0;
    check("B38: the worn key call is known on this build", known, "");
    if (!known) return;
    static VhWornKey keys[512], again[512], keysB[512];
    static VhWornPiece plain[512];
    // What a list of keys looks like: how many pieces have a key, how many keys are not as the game builds them (they start with the
    // item and end in 0xFF), how many are the same as an earlier one, and how many pieces pedWorn lists the same.
    struct Stats { int n = 0, with = 0, bad = 0, dup = 0, same = 0, low = 0; };
    auto stats = [&](Ped ped, VhWornKey* k) {
        Stats s;
        s.n = pedWornKeys(ped, k, 512);
        const int pn = pedWorn(ped, plain, 512);
        for (int i = 0; i < s.n && i < 512; i++) {
            s.same += i < pn && k[i].item == plain[i].item && k[i].category == plain[i].category;
            if (!k[i].hasKey) continue;
            s.with++;
            uint32_t first = 0;
            memcpy(&first, k[i].key, 4);
            s.bad += first != k[i].item || k[i].key[11] != 0xFF;
            s.low += (k[i].key[8] & 0x0F) == 1;
            for (int j = 0; j < i; j++) s.dup += k[j].hasKey && memcmp(k[j].key, k[i].key, 12) == 0;
        }
        return s;
    };
    // The player: the list is the same as pedWorn's and every key is as the game builds one (it starts with the item and ends in 0xFF).
    const Stats pl = stats(me(), keys);
    snprintf(d, sizeof(d), "the player wears %d pieces, %d with a key (%d bad, %d duplicates); same item and category as pedWorn on %d", pl.n, pl.with, pl.bad, pl.dup, pl.same);
    check("B38: pedWornKeys lists the player's pieces as pedWorn does, most with a key (at least half), each starting with its item and ending in 0xFF, none repeated", pl.n > 0 && pl.same == pl.n && pl.with * 2 >= pl.n && pl.bad == 0 && pl.dup == 0, d);
    check("B38: pedWornKeys with room for none counts, a short list still says how many, no ped or a bad capacity is -1",
          pedWornKeys(me(), nullptr, 0) == pl.n && pedWornKeys(me(), again, 2) == pl.n && pedWornKeys(Ped{}, again, 5) == -1 && pedWornKeys(me(), nullptr, 5) == -1 && pedWornKeys(me(), again, -1) == -1, "");

    // Two spawned peds, which the game dresses from its own packs.
    const SpawnModel* m = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    const Entity pedA = m ? spawnModel(SPAWN_PED, *m) : Entity{}, pedB = m ? spawnModel(SPAWN_PED, *m) : Entity{};
    check("B38: two peds to read", pedA.valid() && pedB.valid(), m ? "spawned" : "not in the model list");
    if (pedA.valid() && pedB.valid()) {
        pump(2500);
        const Stats a = stats(pedA, keys);
        const int n2 = pedWornKeys(pedA, again, 512);
        snprintf(d, sizeof(d), "the spawned ped wears %d pieces, %d with a key (%d bad, %d duplicates); same item and category as pedWorn on %d; byte 8 low nibble 1 on %d", a.n, a.with, a.bad, a.dup, a.same, a.low);
        check("B38: a spawned ped's pieces mostly have a key (at least half), each starting with its item and ending in 0xFF, none repeated", a.n > 0 && a.same == a.n && a.with * 2 >= a.n && a.bad == 0 && a.dup == 0, d);
        check("B38: the keys read the same a second time", n2 == a.n && memcmp(keys, again, sizeof(VhWornKey) * std::min(a.n, 512)) == 0, "");
        std::string layout;
        char h[8];
        for (int i = 0; i < 12 && a.with > 0; i++) {
            int at = 0;
            while (at < a.n && !keys[at].hasKey) at++;
            snprintf(h, sizeof(h), "%02X ", keys[at].key[i]), layout += h;
        }
        stInfo("B38 worn keys, a key's 12 bytes", layout.c_str());

        // The use the key is for: a piece taken off the second ped is put back on it by the first ped's key for the same item, through the game's own
        // equip command (ped, key bytes 0 to 7, key bytes 8 to 11, TRUE).
        const Stats b = stats(pedB, keysB);
        int pick = -1;
        for (int i = 0; i < a.n && pick < 0; i++)
            for (int j = 0; j < b.n; j++)
                if (keys[i].hasKey && keysB[j].item == keys[i].item) { pick = i; break; }
        const uint32_t item = pick >= 0 ? keys[pick].item : 0;
        const BOOL off = pick >= 0 ? pedWornRemove(pedB, item) : FALSE;
        const int mid = pedWorn(pedB, plain, 512);
        bool gone = off && mid >= 0;
        for (int i = 0; i < mid; i++) gone = gone && plain[i].item != item;
        // the take-off queues a rebuild of the ped's look: let it finish before the piece goes on
        if (pick >= 0 && gone) pump(2000);
        const BOOL equipped = pick >= 0 && gone ? pedWornEquip(pedB, keys[pick].key) : FALSE;
        const int after = pedWorn(pedB, plain, 512);
        bool onAgain = false;
        for (int i = 0; i < after; i++) onAgain |= plain[i].item == item;
        snprintf(d, sizeof(d), "item %08X, in both peds' lists: %d; taken off the second ped: %d (%d pieces left, gone from the list %d); pedWornEquip with the first ped's key said %d; the second ped wears %d pieces and the item is in its list: %d", item, pick >= 0, off, mid, gone, equipped, after, onAgain);
        check("B38: the two spawned peds share a piece, and it can be taken off the second", pick >= 0 && gone, d);
        check("B38: pedWornEquip puts a taken-off piece back on a ped by the key pedWornKeys gave for it (it asks the game to load the asset first)", pick >= 0 && gone && equipped && onAgain, d);
        check("B38: pedWornEquip with a key that isn't one, or no ped, is FALSE", pedWornEquip(pedB, nullptr) == FALSE && pedWornEquip(Ped{}, keys[0].key) == FALSE, "");
    }

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.wornkeyready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.wornkey", "{}");
    const bool done = luaEvent("vhfields.wornkeyready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read the worn keys under ViceLua (scripts\\vh-fields)", done && checks == 1, d);
}


// ---- part "worn": B38, what a ped wears, piece by piece: pedWorn, pedWornRemove and pedWornRemoveCategories. The player's list is
// read; on a spawned ped (not the player, whose look the save keeps) one piece is taken off by its item and then the pieces of
// two categories, and each time the list is read again; a piece not worn, a category not worn, no ped and an unknown item are
// FALSE (or -1). With ViceLua.asi and scripts\vh-fields beside it, the same list and the false answers from Lua.
void selftestWorn() {
    char d[900];
    const bool known = getHookFeature("pedWorn") != 0 && getHookFeature("pedWornRemove") != 0 && getHookFeature("pedWornRemoveCategories") != 0;
    check("B38: the ped look calls are known on this build", known, "");
    if (!known) return;
    static VhWornPiece mine[512], now[512];
    const int n0 = pedWorn(me(), mine, 512);
    int zero = 0;
    for (int i = 0; i < n0 && i < 512; i++) zero += mine[i].item == 0 || mine[i].category == 0;
    snprintf(d, sizeof(d), "the player wears %d pieces (%d with no item or category); first: item %08X category %08X", n0, zero, n0 > 0 ? mine[0].item : 0, n0 > 0 ? mine[0].category : 0);
    check("B38: pedWorn lists the player's pieces, each with an item and a category", n0 > 0 && n0 <= 512 && zero == 0, d);
    const int shortN = pedWorn(me(), mine, 2), noneN = pedWorn(me(), nullptr, 0);
    check("B38: pedWorn with a short list still says how many; with room for none it counts", shortN == n0 && noneN == n0, (std::to_string(shortN) + ", " + std::to_string(noneN)).c_str());
    check("B38: no ped, or a bad capacity, is -1", pedWorn(Ped{}, mine, 512) == -1 && pedWorn(me(), nullptr, 5) == -1 && pedWorn(me(), mine, -1) == -1, "");

    const SpawnModel* m = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    const Entity ped = m ? spawnModel(SPAWN_PED, *m) : Entity{};
    check("B38: a ped to take pieces off", ped.valid(), m ? "spawned" : "not in the model list");
    if (!ped.valid()) return;
    pump(2500);  // its look streams in
    const int n1 = pedWorn(ped, now, 512);
    snprintf(d, sizeof(d), "the spawned ped wears %d pieces", n1);
    check("B38: a spawned ped has a look with pieces", n1 >= 2, d);
    if (n1 < 2) return;
    VhWornPiece first = now[0];
    for (int i = 0; i < n1; i++)  // a piece whose category no other piece shares: its removal shows in the list at once
        if (std::count_if(now, now + n1, [&](const VhWornPiece& p) { return p.category == now[i].category; }) == 1) { first = now[i]; break; }
    const BOOL r1 = pedWornRemove(ped, first.item);
    const int n2 = pedWorn(ped, now, 512);
    const bool still = std::any_of(now, now + n2, [&](const VhWornPiece& p) { return p.item == first.item; });
    snprintf(d, sizeof(d), "removed item %08X (category %08X): %d; the ped wears %d pieces (was %d), still has it %d", first.item, first.category, r1, n2, n1, still);
    check("B38: pedWornRemove takes a piece off by its item, and the list no longer has it", r1 && !still && n2 < n1, d);
    const BOOL again = pedWornRemove(ped, first.item), unknown = pedWornRemove(ped, 0xDEADBEEF);
    check("B38: pedWornRemove is FALSE for a piece not worn and for an unknown item", !again && !unknown, (std::to_string(again) + ", " + std::to_string(unknown)).c_str());

    uint32_t cats[2] = {};
    int nc = 0;
    for (int i = 0; i < n2 && nc < 2; i++) {
        bool have = false;
        for (int c = 0; c < nc; c++) have |= cats[c] == now[i].category;
        if (!have) cats[nc++] = now[i].category;
    }
    const BOOL r2 = nc ? pedWornRemoveCategories(ped, cats, nc) : FALSE;
    const int n3 = pedWorn(ped, now, 512);
    int left = 0;
    for (int i = 0; i < n3; i++)
        for (int c = 0; c < nc; c++) left += now[i].category == cats[c];
    snprintf(d, sizeof(d), "removed categories %08X and %08X: %d; the ped wears %d pieces (was %d), %d of those categories left", cats[0], cats[1], r2, n3, n2, left);
    check("B38: pedWornRemoveCategories takes every piece of those categories off", nc >= 1 && r2 && left == 0 && n3 < n2, d);
    const uint32_t nothing[1] = {0xDEADBEEF};
    check("B38: pedWornRemoveCategories is FALSE for a category not worn, no categories, or 65 of them",
          !pedWornRemoveCategories(ped, nothing, 1) && !pedWornRemoveCategories(ped, nothing, 0) && !pedWornRemoveCategories(ped, nothing, 65), "");
    check("B38: removing from no ped is FALSE", !pedWornRemove(Ped{}, first.item) && !pedWornRemoveCategories(Ped{}, cats, 1), "");
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&const_cast<Entity&>(ped)));

    // The player's own look (on the test's save copy): saved with outfitSave, one piece taken off by its item, then two categories,
    // the list read again each time, and the saved look put back with outfitApply (which gives the same pieces back).
    {
        const uint32_t saved = outfitSave(me());
        static VhWornPiece own[512];
        const int p0 = pedWorn(me(), own, 512);
        VhWornPiece pick = p0 > 0 ? own[0] : VhWornPiece{};
        for (int i = 0; i < p0; i++)
            if (std::count_if(own, own + p0, [&](const VhWornPiece& p) { return p.category == own[i].category; }) == 1) { pick = own[i]; break; }
        const BOOL pr1 = p0 > 0 ? pedWornRemove(me(), pick.item) : FALSE;
        const int p1 = pedWorn(me(), now, 512);
        uint32_t pc[2] = {};
        int pn = 0;
        for (int i = 0; i < p1 && pn < 2; i++) {
            bool have = false;
            for (int c = 0; c < pn; c++) have |= pc[c] == now[i].category;
            if (!have) pc[pn++] = now[i].category;
        }
        const BOOL pr2 = pn ? pedWornRemoveCategories(me(), pc, pn) : FALSE;
        const int p2 = pedWorn(me(), now, 512);
        const BOOL back = saved ? outfitApply(me(), saved) : FALSE;
        pump(1500);
        const int p3 = pedWorn(me(), now, 512);
        if (saved) outfitRelease(saved);
        snprintf(d, sizeof(d), "the player wore %d pieces (saved look %08X); item %08X off: %d, now %d; categories %08X and %08X off: %d, now %d; outfitApply %d: %d pieces",
                 p0, saved, pick.item, pr1, p1, pc[0], pc[1], pr2, p2, back, p3);
        check("B38: pedWornRemove and pedWornRemoveCategories work on the player's own look, and outfitApply of the saved look puts it back",
              saved && p0 > 1 && pr1 && p1 < p0 && pn >= 1 && pr2 && p2 < p1 && back && p3 == p0, d);
    }

    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B38 lua", "no ViceLua.asi: the Lua checks were not run");
    for (const char* ev : {"vhfields.check", "vhfields.wornready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t from = g_luaEvents.size(), cursor = from;
    eventEmit("vhfields.worn", "{}");
    const bool done = luaEvent("vhfields.wornready", &cursor, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhfields.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    snprintf(d, sizeof(d), "%d checks reported", checks);
    check("B38: the Lua mod read the worn list and was told FALSE for what isn't worn under ViceLua (scripts\\vh-fields)", done && checks == 1, d);
}
}  // namespace

namespace {
// ---- part "textstyle": B28, styled text. On a dark box: VICEHOOK with a white to orange gradient, a black outline
// and a soft magenta shadow (Bahnschrift); a paragraph wrapped in a box on the right in green; a long line shrunk to
// fit a short box in yellow; VICE CITY in the game's pricedown (drawGameText) pink to purple with a white outline; and
// the Lua mod scripts\vh-textstyle's red text with a blue outline and LUA in green pricedown along the bottom.
// tests/shots/textstyle-drawn.json checks each colour where it belongs (and no yellow below the shrink box).
void selftestTextStyle() {
    char d[400];
    int tex = -1, w = 0, h = 0, state = 0;
    float em = 0, spread = 0;
    for (ULONGLONG end = GetTickCount64() + 60000; GetTickCount64() < end && (state = gameAtlasSdf("pricedown", &tex, &w, &h, &em, &spread)) == 0;) WAIT(100);
    VhTextStyle title{sizeof(VhTextStyle)};
    title.font = 2, title.textSize = 0.12f, title.rgba = 0xFFFFFFFF, title.rgbaBottom = 0xFF8020FF;
    title.outline = 0.006f, title.outlineRgba = 0x000000FF;
    title.shadowX = title.shadowY = 0.012f, title.shadowBlur = 0.006f, title.shadowRgba = 0xFF20C0FF;
    title.tracking = 0.05f;
    VhTextStyle para{sizeof(VhTextStyle)};
    para.textSize = 0.032f, para.rgba = 0x40FF60FF, para.fit = VH_TEXT_WRAP, para.lineSpacing = 1.1f;
    VhTextStyle shrink{sizeof(VhTextStyle)};
    shrink.textSize = 0.06f, shrink.rgba = 0xFFE020FF, shrink.fit = VH_TEXT_SHRINK, shrink.align = 1;
    VhTextStyle game{sizeof(VhTextStyle)};
    game.textSize = 0.14f, game.rgba = 0xFF40A0FF, game.rgbaBottom = 0x8040FFFF, game.outline = 0.004f, game.outlineRgba = 0xFFFFFFFF;
    const int ts = textStyleCreate(&title), ps = textStyleCreate(&para), ss = textStyleCreate(&shrink), gs = textStyleCreate(&game);
    snprintf(d, sizeof(d), "styles %d %d %d %d, again %d; pricedown atlas state %d", ts, ps, ss, gs, textStyleCreate(&title), state);
    check("B28: four styles made, the same values give the same style, pricedown's atlas is ready",
          ts >= 0 && ps >= 0 && ss >= 0 && gs >= 0 && textStyleCreate(&title) == ts && state == 1, d);
    bool lua = false;
    if (GetModuleHandleW(L"ViceLua.asi")) {
        for (const char* ev : {"vhtext.check", "vhtext.ready"})
            eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                           nullptr);
        size_t at = g_luaEvents.size(), from = at;
        eventEmit("vhtext.start", "{}");
        lua = luaEvent("vhtext.ready", &at, 30000);
        int checks = 0;
        for (size_t i = from; i < g_luaEvents.size(); i++) {
            const auto& [name, text] = g_luaEvents[i];
            if (name != "vhtext.check") continue;
            const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
            if (x == std::string::npos || y == std::string::npos) continue;
            checks++;
            check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
        }
        snprintf(d, sizeof(d), "ready %d, %d checks", lua, checks);
        check("B28: the Lua mod made its styles and draws", lua && checks == 2, d);
    } else {
        stInfo("B28 lua", "no ViceLua.asi: the Lua half was not run");
    }
    auto draw = [&]() {
        drawRect(0.f, 0.03f, 1.f, 0.94f, 0x101828FF);
        drawTextStyled("VICEHOOK", 0.05f, 0.06f, 0, 0, ts);
        drawRect(0.55f, 0.06f, 0.40f, 0.002f, 0x405070FF);
        drawTextStyled("Text in a box breaks into lines at the box's width, so a long sentence like this one takes three or four lines.",
                       0.55f, 0.07f, 0.40f, 0, ps);
        drawRect(0.55f, 0.30f, 0.40f, 0.06f, 0x202838FF);
        drawTextStyled("This line is far too long for its box, so it shrinks until it fits inside it.", 0.55f, 0.30f, 0.40f, 0.06f, ss);
        drawGameText("pricedown", "VICE CITY", 0.05f, 0.45f, 0, 0, gs);
        pump(1);
    };
    for (int i = 0; i < 10; i++) draw();
    shot("textstyle-drawn", "overlay", draw);
    if (lua) eventEmit("vhtext.stop", "{}");
}

// ---- part "layers": B29, cached layers and blur. A panel of 40 text rows and 1200 small squares is drawn each frame
// for 60 frames, then recorded once as a layer and drawn with layerDraw for 60: the plugin's time in the drawing calls is
// timed for both, and the layer must cost a tenth or less. The two look the same (tests/shots/layers-cached.json against
// layers-direct). With in_frame on: a tinted panel with drawBlur under it over the left of the game's picture. The same
// frame is saved without the overlay and with it (captureScreen, both in one present): with it, the game behind the
// panel is much smoother, and the game outside it is the same pixels. blur-drawn is the picture to look at.
// The rows' roughness: the mean change in brightness from each pixel to the next across and down, in a box of the
// picture (fractions); and how many of its pixels differ by more than TOL between two pictures of the same size.
double roughness(const std::vector<uint32_t>& px, int w, int h, float bx, float by, float bw, float bh) {
    const int x0 = int(bx * w), y0 = int(by * h), x1 = std::min(w - 1, int((bx + bw) * w)), y1 = std::min(h - 1, int((by + bh) * h));
    auto lum = [&](int x, int y) {
        const uint32_t v = px[size_t(y) * w + x];
        return (((v >> 16) & 255) * 299 + ((v >> 8) & 255) * 587 + (v & 255) * 114) / 1000.0;
    };
    double total = 0;
    long n = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) total += std::abs(lum(x + 1, y) - lum(x, y)) + std::abs(lum(x, y + 1) - lum(x, y)), n += 2;
    return n ? total / n : 0;
}
double differing(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int w, int h, float bx, float by, float bw, float bh, int tol) {
    const int x0 = int(bx * w), y0 = int(by * h), x1 = std::min(w, int((bx + bw) * w)), y1 = std::min(h, int((by + bh) * h));
    long n = 0, d = 0;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++, n++) {
            const uint32_t p = a[size_t(y) * w + x], q = b[size_t(y) * w + x];
            for (int sh = 0; sh < 24; sh += 8)
                if (std::abs(int((p >> sh) & 255) - int((q >> sh) & 255)) > tol) { d++; break; }
        }
    return n ? double(d) / n : 1;
}
// A whole PNG as 0xAARRGGBB with Windows' imaging; empty when it can't be read
std::vector<uint32_t> pngPixels(const std::wstring& path, int* w, int* h) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* f = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* fr = nullptr;
    IWICFormatConverter* conv = nullptr;
    std::vector<uint32_t> px;
    UINT pw = 0, ph = 0;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        SUCCEEDED(dec->GetFrame(0, &fr)) && SUCCEEDED(fr->GetSize(&pw, &ph)) && SUCCEEDED(f->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(fr, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
        px.resize(size_t(pw) * ph);
        if (FAILED(conv->CopyPixels(nullptr, pw * 4, pw * ph * 4, reinterpret_cast<BYTE*>(px.data())))) px.clear();
    }
    for (IUnknown* u : {static_cast<IUnknown*>(conv), static_cast<IUnknown*>(fr), static_cast<IUnknown*>(dec), static_cast<IUnknown*>(f)})
        if (u) u->Release();
    *w = int(pw), *h = int(ph);
    return px;
}
void layerPanel(float dx) {
    drawRect(0.55f + dx, 0.1f, 0.4f, 0.8f, 0x101828E0);
    for (int r = 0; r < 40; r++) {
        char t[40];
        snprintf(t, sizeof t, "Row %d of the cached panel", r + 1);
        drawText(t, 0.57f + dx, 0.12f + r * 0.018f, 0.016f, r % 2 ? 0xFFFFFFFF : 0x3E9AFFFF, 0);
    }
    for (int i = 0; i < 1200; i++)
        drawRect(0.80f + dx + (i % 30) * 0.005f, 0.12f + (i / 30) * 0.018f, 0.003f, 0.012f, 0xFF8020FF);
}
void selftestLayers() {
    char d[300];
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    double direct = 0, cached = 0;
    auto timed = [&](double* total, const std::function<void()>& draw) {
        QueryPerformanceCounter(&a);
        draw();
        QueryPerformanceCounter(&b);
        *total += 1000.0 * (b.QuadPart - a.QuadPart) / f.QuadPart;
        WAIT(0);
    };
    for (int i = 0; i < 60; i++) timed(&direct, [] { layerPanel(0); });
    shot("layers-direct", "overlay", [] { layerPanel(0); WAIT(0); });
    const int layer = layerBegin(0);
    layerPanel(0);
    layerEnd();
    for (int i = 0; i < 60; i++) timed(&cached, [&] { layerDraw(layer, 0, 0); });
    shot("layers-cached", "overlay", [&] { layerDraw(layer, 0, 0); WAIT(0); });
    snprintf(d, sizeof(d), "layer %d; in all over 60 frames: %.2f ms drawing it each frame, %.3f ms drawing it as a layer (%.0f times less)", layer, direct, cached,
             cached > 0 ? direct / cached : 0.0);
    check("B29: a cached layer costs the plugin a tenth of drawing it each frame, or less", layer > 0 && cached * 10 < direct, d);
    // waiting while recording ends it: the next script's drawing isn't taken
    const int open = layerBegin(0);
    WAIT(0);
    const int again = layerBegin(0);
    layerEnd();
    snprintf(d, sizeof(d), "began %d, waited, began %d", open, again);
    check("B29: a recording left open over a wait is ended there", open > 0 && again > 0, d);
    layerFree(open), layerFree(again), layerFree(layer);
    const bool inFrame = GetPrivateProfileIntW(L"overlay", L"in_frame", 0, besideMe(L"ViceHook.ini").c_str()) != 0;
    if (!inFrame) return stInfo("B29 blur", "ViceHook.ini [overlay] in_frame is 0: the blur shows only its tint, no pictures");
    auto panel = [](bool blur) {
        if (blur) drawBlur(0.05f, 0.15f, 0.40f, 0.70f, 0.02f, 0);
        drawRect(0.05f, 0.15f, 0.40f, 0.70f, 0x10182850);
        drawText("Blur behind a panel", 0.07f, 0.17f, 0.035f, 0xFFFFFFFF, 0);
        WAIT(0);
    };
    for (int i = 0; i < 30; i++) panel(true);
    const std::wstring dir = besideMe(L"shots\\");
    const std::wstring plain = dir + L"blur-plain.png", full = dir + L"blur-full.png";
    DeleteFileW(plain.c_str()), DeleteFileW(full.c_str());
    const int idPlain = captureScreen(narrow(plain).c_str(), FALSE), idFull = captureScreen(narrow(full).c_str(), TRUE);
    int sPlain = 0, sFull = 0;
    for (ULONGLONG end = GetTickCount64() + 8000; GetTickCount64() < end && (!sPlain || !sFull);) {
        panel(true);
        sPlain = captureScreenState(idPlain), sFull = captureScreenState(idFull);
    }
    int pw = 0, ph = 0, fw = 0, fh = 0;
    const auto pa = pngPixels(plain, &pw, &ph), pb = pngPixels(full, &fw, &fh);
    const bool same = !pa.empty() && pa.size() == pb.size() && pw == fw && ph == fh;
    const double inPlain = same ? roughness(pa, pw, ph, 0.07f, 0.30f, 0.36f, 0.50f) : 0, inFull = same ? roughness(pb, fw, fh, 0.07f, 0.30f, 0.36f, 0.50f) : 0;
    const double outPlain = same ? roughness(pa, pw, ph, 0.55f, 0.15f, 0.40f, 0.70f) : 0, outFull = same ? roughness(pb, fw, fh, 0.55f, 0.15f, 0.40f, 0.70f) : 0;
    const double outDiff = same ? differing(pa, pb, pw, ph, 0.55f, 0.15f, 0.40f, 0.70f, 8) : 1;
    snprintf(d, sizeof(d), "captures %d %d (states %d %d), %dx%d; behind the panel roughness %.2f without the overlay, %.2f with it; "
             "outside it %.2f and %.2f, %.2f%% of pixels differ", idPlain, idFull, sPlain, sFull, pw, ph, inPlain, inFull, outPlain, outFull, 100 * outDiff);
    check("B29: drawBlur blurs the game's picture behind the panel and nowhere else (one frame, without and with the overlay)",
          same && sPlain == 1 && sFull == 1 && inPlain > 1 && inFull <= 0.6 * inPlain && outDiff <= 0.01, d);
    shot("blur-drawn", "frame", [&] { panel(true); });
}

// ---- part "shapes": B36, gradients, clip rectangles and a canvas. On the left a gradient box, red at the top to blue
// at the bottom with rounded corners, and under it the outline of a box fading green to yellow. In the middle a list
// of 20 white rows scrolled half a row up, inside a clip box: no row shows above or below the box. On the right the
// gradient box again, recorded once in a layer and drawn with layerDraw (the canvas). Along the bottom the Lua mod
// scripts\vh-shapes (with ViceLua.asi) draws a magenta to cyan gradient and an orange rectangle clipped to a box, and
// leaves its clip open; the yellow square this part draws in the bottom right shows anyway. tests/shots/shapes-drawn.json
// checks each region.
void shapesBox(float dx) { drawGradient(0.05f + dx, 0.10f, 0.25f, 0.30f, 0xFF0000FF, 0x0000FFFF, 0, 0.03f, 0); }
void selftestShapes() {
    char d[200];
    const int canvas = layerBegin(0);
    shapesBox(0.60f);
    layerEnd();
    check("B36: the canvas is a layer recorded once", canvas > 0, std::to_string(canvas).c_str());
    bool lua = false;
    if (GetModuleHandleW(L"ViceLua.asi")) {
        eventSubscribe(g_module, "vhshapes.ready", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
        size_t at = g_luaEvents.size();
        eventEmit("vhshapes.start", "{}");
        lua = luaEvent("vhshapes.ready", &at, 30000);
        snprintf(d, sizeof(d), "ready %d", lua);
        check("B36: the Lua mod draws its gradient and clipped rectangle", lua, d);
    } else {
        stInfo("B36 lua", "no ViceLua.asi: the Lua half was not run");
    }
    auto draw = [&]() {
        shapesBox(0);
        drawGradient(0.05f, 0.45f, 0.25f, 0.15f, 0x00FF00FF, 0xFFFF00FF, 1, 0, 0.006f);
        drawRect(0.40f, 0.10f, 0.25f, 0.30f, 0x101828FF);
        clipBegin(0.40f, 0.10f, 0.25f, 0.30f);
        for (int r = 0; r < 20; r++) drawRect(0.41f, 0.10f - 0.02f + r * 0.04f, 0.23f, 0.03f, 0xFFFFFFFF);
        clipEnd();
        layerDraw(canvas, 0, 0);
        drawRect(0.90f, 0.90f, 0.04f, 0.05f, 0xFFFF00FF);
        pump(1);
    };
    for (int i = 0; i < 10; i++) draw();
    shot("shapes-drawn", "overlay", draw);
    if (lua) eventEmit("vhshapes.stop", "{}");
    layerFree(canvas);
}

// ---- part "framegen": B37, the overlay with frame generation on (run under VIctory-NVIDIA started with DLSS frame
// generation, or without it to compare). A magenta square is drawn in the top right every frame. For 5 s the presents
// ViceHook's hook sees are counted against the game's own frames (GET_FRAME_COUNT): about 2 to 1 when the hook is on
// the swap chain that shows the generated frames too, 1 to 1 when it sees only the game's. Then 8 window pictures
// (PrintWindow: whichever frame was shown last, generated or not) at uneven times: tests/shots/framegen-w*.json want
// the square in each, so a square drawn only on the game's own frames shows up as missing in some.
// Then 8 more with the square changing colour every game frame, which a generator that blends frames turns grey.
std::atomic<int> g_fgPresents{0};
void fgCount(const VhPresent*, void*) { g_fgPresents++; }
void fgSquare() { drawRect(0.88f, 0.04f, 0.08f, 0.10f, 0xFF00FFFF); }
void selftestFramegen() {
    char d[300];
    const bool inFrame = GetPrivateProfileIntW(L"overlay", L"in_frame", 0, besideMe(L"ViceHook.ini").c_str()) != 0;
    const int id = presentRegister(fgCount, nullptr);
    for (int i = 0; i < 60; i++) fgSquare(), WAIT(0);
    g_fgPresents = 0;
    const int f0 = MISC::GET_FRAME_COUNT();
    const ULONGLONG t0 = GetTickCount64();
    while (GetTickCount64() - t0 < 5000) fgSquare(), WAIT(0);
    const int frames = MISC::GET_FRAME_COUNT() - f0, presents = g_fgPresents.load();
    presentUnregister(id);
    snprintf(d, sizeof(d), "in_frame %d; over 5 s the hook saw %d presents for %d game frames (%.2f to 1)", inFrame, presents, frames,
             frames > 0 ? double(presents) / frames : 0.0);
    check("B37: the present hook runs while the game shows frames", id > 0 && presents > 0 && frames > 0, d);
    for (int i = 1; i <= 8; i++) {
        char name[32];
        snprintf(name, sizeof(name), "framegen-w%d", i);
        for (int k = 0; k < 3 + i % 4; k++) fgSquare(), WAIT(0);  // uneven, so the pictures don't all land on one kind of frame
        shot(name, "window", [] { fgSquare(); WAIT(0); });
    }
    if (inFrame) shot("framegen-frame", "frame", [] { fgSquare(); WAIT(0); });
    // The square now changes colour every game frame, magenta then green. Drawn on each shown frame after frame
    // generation, a picture has one or the other; a square the generator blended from two frames comes out grey
    // between them (tests/shots/framegen-flip*.json: almost no grey).
    static int flip = 0;
    auto flipSquare = [] { drawRect(0.88f, 0.04f, 0.08f, 0.10f, (flip++ & 1) ? 0x00FF00FF : 0xFF00FFFF); };
    for (int i = 1; i <= 8; i++) {
        char name[32];
        snprintf(name, sizeof(name), "framegen-flip%d", i);
        for (int k = 0; k < 3 + i % 4; k++) flipSquare(), WAIT(0);
        shot(name, "window", [&] { flipSquare(); WAIT(0); });
    }
}

// ---- part "owners": B30, one stack of who has input, with ViceMenu.asi loaded beside this plugin. F4 opens ViceMenu
// (its owner goes on top); this plugin then opens a menu of its own over it (inputOwnerPush, keyboard and pad kept from
// the game). A Down press goes to this plugin's menu only: ViceMenu's highlighted row stays (its tree, "vicehook.menu.tree",
// says the row and whether it has input). This plugin's menu closes, and the next Down moves ViceMenu's row. F4 closes
// ViceMenu and the game has input again. tests/shots/owners-two.json: both menus on screen while the plugin's is on top.
std::string g_tree;
int g_treeId = 100;
std::string menuTree() {
    static bool sub = false;
    if (!sub)
        sub = eventSubscribe(g_module, "vicehook.menu.tree.result", [](const char*, const char* json, void*) { g_tree = json ? json : ""; }, nullptr) != 0;
    g_tree.clear();
    eventEmit("vicehook.menu.tree", ("{\"id\":" + std::to_string(++g_treeId) + "}").c_str());
    for (ULONGLONG end = GetTickCount64() + 2000; g_tree.empty() && GetTickCount64() < end;) WAIT(0);
    return g_tree;
}
int treeRow(const std::string& t) {
    const size_t at = t.find("\"row\":");
    return at == std::string::npos ? -1 : atoi(t.c_str() + at + 6);
}
bool treeInput(const std::string& t) { return t.find("\"input\":true") != std::string::npos; }
std::string treeOpen(const std::string& t) {
    const size_t at = t.find("\"open\":\"");
    return at == std::string::npos ? "" : t.substr(at + 8, t.find('"', at + 8) - at - 8);
}
int g_ownerDowns;
void ownerKeys(DWORD vk, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (vk == VK_DOWN && !isUpNow) g_ownerDowns++;
}
void selftestOwners() {
    char d[600], top[64] = "";
    if (!GetModuleHandleW(L"ViceMenu.asi")) return stInfo("B30", "no ViceMenu.asi beside this plugin: the part needs it");
    press("F4");
    std::string t = menuTree();
    const int was = inputOwnerTop(top, sizeof(top));
    snprintf(d, sizeof(d), "top %d \"%s\"; ViceMenu open \"%s\", row %d, input %d", was, top, treeOpen(t).c_str(), treeRow(t), treeInput(t));
    check("B30: F4 opens ViceMenu, which takes input (its owner on top)", was > 0 && !strcmp(top, "ViceMenu") && !treeOpen(t).empty() && treeInput(t), d);
    const int row0 = treeRow(t);
    keyboardHandlerRegister(ownerKeys);
    const int mine = inputOwnerPush(g_module, "ViceHookTest menu", VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
    auto panel = [] {
        drawRect(0.62f, 0.2f, 0.33f, 0.3f, 0x101828F0);
        drawText("ViceHookTest menu", 0.64f, 0.22f, 0.03f, 0xFF8020FF, 0);
        drawText("has input over ViceMenu", 0.64f, 0.27f, 0.025f, 0xFFFFFFFF, 0);
    };
    panel(), WAIT(0), panel(), WAIT(0);
    const int downs0 = g_ownerDowns;
    press("DOWN");
    t = menuTree();
    inputOwnerTop(top, sizeof(top));
    snprintf(d, sizeof(d), "top \"%s\"; this menu got %d Down; ViceMenu row %d (was %d), input %d", top, g_ownerDowns - downs0, treeRow(t), row0, treeInput(t));
    check("B30: with this plugin's menu over ViceMenu, a Down press reaches only it: ViceMenu's row stays",
          mine > 0 && !strcmp(top, "ViceHookTest menu") && g_ownerDowns - downs0 == 1 && treeRow(t) == row0 && !treeInput(t), d);
    shot("owners-two", "overlay", [&] { panel(); WAIT(0); });
    const bool popped = inputOwnerPop(mine) != FALSE;
    WAIT(0), WAIT(0);
    press("DOWN");
    t = menuTree();
    const int after = inputOwnerTop(top, sizeof(top));
    snprintf(d, sizeof(d), "popped %d; top %d \"%s\"; ViceMenu row %d (was %d), input %d", popped, after, top, treeRow(t), row0, treeInput(t));
    check("B30: closing this plugin's menu hands input back to ViceMenu: the next Down moves its row",
          popped && !strcmp(top, "ViceMenu") && treeRow(t) == row0 + 1 && treeInput(t), d);
    keyboardHandlerUnregister(ownerKeys);
    press("F4");
    t = menuTree();
    const int last = inputOwnerTop(top, sizeof(top));
    snprintf(d, sizeof(d), "top %d \"%s\"; ViceMenu open \"%s\"", last, top, treeOpen(t).c_str());
    check("B30: F4 closes ViceMenu and the game has input again", last == 0 && treeOpen(t).empty(), d);
}

// ---- part "textinput": a Lua mod's window with a vh.ui.text_input, with ViceMenu.asi and scripts\vh-textinput. The keys come
// from the run script's pipe. Enter on the text row opens ViceMenu's name page, a text is typed and saved: the page must
// stay closed for 2.5 s, the mod gets the text once, and its window still hears keys. Then the page is opened again and
// left with Backspace. ViceMenu was closed, so it closes with the page both times. Control: the mod asks again by itself
// once, and the same measurement has to see that page come back. Then the same over an open ViceMenu, with the mod's own
// vh.input_owner on top. Last the plugins are reloaded, and the mod's vh.on_unload has to have run before that. A key the
// pipe lost, a mod or a menu that doesn't answer is SETUP, not FAIL; a mod that an error turned off is a FAIL.
int g_tiKeys, g_tiUps;  // presses and releases that reached this plugin, so a key the pipe lost is known
void tiKeys(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) { ++(isUpNow ? g_tiUps : g_tiKeys); }
struct TiState {
    int open = 0, asks = 0, answers = 0, toggles = 0;
    std::string value, text;
};
bool tiSetup(const std::string& why) {
    stInfo("textinput SETUP", (why + ": the steps from here on were not tested").c_str());
    return false;
}
bool tiState(TiState* s, int ms = 3000) {
    size_t at = g_luaEvents.size();
    eventEmit("vhtext.state", "{}");
    if (!luaEvent("vhtext.state.result", &at, ms, &s->text)) return false;
    size_t from = 0;
    int* const n[] = {&s->open, &s->asks, &s->answers, &s->toggles};
    for (int* v : n) {
        *v = atoi(s->text.c_str() + from);
        const size_t tab = s->text.find('\t', from);
        if (tab == std::string::npos) return false;
        from = tab + 1;
    }
    s->value = s->text.substr(from);
    for (char& c : s->text)
        if (c == '\t') c = '|';
    return true;
}
// The mod did not answer: an error turned it off (a FAIL, with ViceHook.log's line), or nobody knows why (SETUP).
bool tiMute() {
    const std::string log = logSinceLoad();
    const size_t at = log.find("Lua mod vh-textinput turned off: ");
    if (at == std::string::npos) return tiSetup("the mod vh-textinput did not answer");
    check("textinput: the mod runs", false, log.substr(at, std::min<size_t>(log.find('\n', at) - at, 300)).c_str());
    return false;
}
bool tiRead(TiState* s) { return tiState(s) || tiMute(); }
// Presses KEYS one after the other, each after the last one was let go. False (logged as SETUP) when one was not sent or
// did not arrive.
bool tiPress(std::initializer_list<const char*> keys) {
    for (const char* k : keys) {
        const int before = g_tiKeys, ups = g_tiUps;
        if (!press(k)) return tiSetup(std::string("the run script did not send ") + k);
        if (g_tiKeys != before + 1)
            return tiSetup(std::string(k) + " arrived " + std::to_string(g_tiKeys - before) + " times instead of once");
        if (!waitUntil([&] { return g_tiUps > ups; }, 1500)) return tiSetup(std::string(k) + " was not let go within 1.5 s");
        WAIT(0);
    }
    return true;
}
constexpr char kTiPage[] = "Test text";  // the name page's title: the text row's label in the mod
// Waits for ViceMenu's open page to be the name page (or, with OPEN false, not to be it): 1 yes, 0 no, -1 SETUP (logged).
int tiPage(bool open, std::string* title) {
    for (const ULONGLONG end = GetTickCount64() + 3000;; WAIT(0)) {
        const std::string t = menuTree();
        if (t.empty()) return tiSetup("ViceMenu did not send its pages"), -1;
        *title = treeOpen(t);
        if ((*title == kTiPage) == open) return 1;
        if (GetTickCount64() >= end) return 0;
    }
}
// The name page is closed, and for 2.5 s it stays closed and the mod asks for nothing: 1 yes, 0 no, -1 SETUP (logged).
int tiStaysClosed(int asks, std::string* d) {
    std::string title;
    const int closed = tiPage(false, &title);
    if (closed < 0) return -1;
    TiState s;
    const ULONGLONG t0 = GetTickCount64();
    bool back = closed == 0;
    do {
        if (!tiRead(&s)) return -1;
        const std::string t = menuTree();
        if (t.empty()) return tiSetup("ViceMenu did not send its pages"), -1;
        title = treeOpen(t);
        back |= title == kTiPage || s.asks != asks;
        WAIT(50);
    } while (!back && GetTickCount64() - t0 < 2500);
    char b[300];
    snprintf(b, sizeof(b), "after %llu ms: ViceMenu open on \"%s\", the mod asked %d times (%d before)", GetTickCount64() - t0, title.c_str(), s.asks, asks);
    *d = b;
    return back ? 0 : 1;
}
// ViceMenu was closed before the name page, so it is closed again after it: a check. False when it isn't, or on SETUP.
bool tiMenuGone(const char* what) {
    std::string t = menuTree();
    if (t.empty()) return tiSetup("ViceMenu did not send its pages");
    check(what, treeOpen(t).empty(), treeOpen(t).empty() ? "closed" : ("open on \"" + treeOpen(t) + "\"").c_str());
    return treeOpen(t).empty();
}
// Closes ViceMenu when it is open, so the next keys are the mod's window's alone.
bool tiCloseMenu() {
    std::string t = menuTree();
    if (t.empty()) return tiSetup("ViceMenu did not send its pages");
    if (treeOpen(t).empty()) return true;
    if (!tiPress({"F4"})) return false;
    t = menuTree();
    return (!t.empty() && treeOpen(t).empty()) || tiSetup("F4 did not close ViceMenu");
}
void tiSteps() {
    TiState s, was;
    std::string title, d;
    eventEmit("vhtext.start", "{}");
    for (int i = 0; i < 10; i++) WAIT(0);
    if (!tiRead(&s)) return;
    if (!s.open || s.asks || s.toggles) return void(tiSetup("the mod's window did not start clean: " + s.text));

    // Type a text and save it
    if (!tiPress({"ENTER"})) return;
    int r = tiPage(true, &title);
    if (r < 0 || !tiRead(&s)) return;
    check("textinput: Enter on the text row opens the name page once", r == 1 && s.asks == 1, ("open on \"" + title + "\"; the mod: " + s.text).c_str());
    if (r != 1) return;
    shot("textinput-page", "overlay");
    if (!tiPress({"A", "B", "7", "ENTER"})) return;
    if ((r = tiStaysClosed(1, &d)) < 0) return;
    check("textinput: Enter on Save closes the name page and it stays closed", r == 1, d.c_str());
    if (!tiRead(&s)) return;
    check("textinput: the mod gets the typed text exactly once", s.answers == 1 && s.value == "ab7", s.text.c_str());
    if (r != 1) return;
    if (!tiMenuGone("textinput: ViceMenu closes with the page after Save") || !tiPress({"DOWN", "ENTER"}) || !tiRead(&s)) return;
    check("textinput: after it the window is open, its cursor did not move and it hears keys", s.open && s.toggles == 1 && s.asks == 1, s.text.c_str());
    if (!s.open || s.toggles != 1) return;

    // Open it again and leave without saving. Down and Escape are pressed on the page: the window must not see them
    if (!tiPress({"UP", "ENTER"})) return;
    if ((r = tiPage(true, &title)) < 0) return;
    if (r != 1) return check("textinput: the name page opens a second time", false, ("open on \"" + title + "\"").c_str());
    if (!tiPress({"DOWN", "ESC"}) || !tiRead(&s)) return;
    check("textinput: Escape on the name page does not close the mod's window", s.open && s.toggles == 1, s.text.c_str());
    if ((r = tiPage(true, &title)) < 0) return;
    if (r != 1) return check("textinput: Down and Escape leave the name page open", false, ("open on \"" + title + "\"").c_str());
    if (!tiPress({"BACK", "BACK", "BACK", "BACK"})) return;  // the three letters, then out
    if ((r = tiStaysClosed(2, &d)) < 0 || !tiRead(&s)) return;
    check("textinput: Backspace on an empty name leaves the page; the window stays, with the text it had",
          r == 1 && s.open && s.answers == 1 && s.value == "ab7", (d + "; the mod: " + s.text).c_str());
    if (r != 1 || !s.open) return;
    if (!tiMenuGone("textinput: ViceMenu closes with the page after backing out") || !tiPress({"DOWN", "ENTER"}) || !tiRead(&s)) return;
    check("textinput: after leaving, the window's cursor did not move and it hears keys", s.open && s.toggles == 2 && s.asks == 2, s.text.c_str());
    if (!s.open || s.toggles != 2) return;

    // Control: the mod itself asks again when the text comes back
    if (!tiPress({"UP", "ENTER"})) return;
    if ((r = tiPage(true, &title)) < 0) return;
    if (r != 1) return check("textinput: the name page opens a third time", false, ("open on \"" + title + "\"").c_str());
    if (!tiRead(&was)) return;
    eventEmit("vhtext.control", "{}");
    for (int i = 0; i < 5; i++) WAIT(0);
    if (!tiPress({"ENTER"})) return;
    if ((r = tiStaysClosed(was.asks, &d)) < 0) return;
    const int shown = tiPage(true, &title);
    if (shown < 0) return;
    check("textinput: control: a page that comes back is seen by the same measurement", r == 0 && shown == 1, d.c_str());
    if (shown == 1 && !tiPress({"BACK"})) return;
    if (tiPage(false, &title) < 0 || !tiCloseMenu()) return;

    // With no page open Escape is the window's
    if (!tiRead(&was)) return;
    if (!was.open) return check("textinput: the window is open before the last Escape", false, was.text.c_str());
    if (!tiPress({"ESC"}) || !tiRead(&s)) return;
    check("textinput: with no name page open Escape closes the mod's window", !s.open, s.text.c_str());
    if (s.open) return;

    // ViceMenu is open, and the mod's window over it has the input to itself (vh.input_owner)
    if (!tiPress({"F4"})) return;
    std::string t = menuTree();
    if (treeOpen(t).empty() || !treeInput(t)) return void(tiSetup("F4 did not open ViceMenu"));
    const std::string under = treeOpen(t);
    eventEmit("vhtext.start", "{}");
    eventEmit("vhtext.owner", "{}");
    for (int i = 0; i < 10; i++) WAIT(0);
    if (!tiRead(&s)) return;
    t = menuTree();
    if (!s.open || s.asks || treeInput(t)) return void(tiSetup("the mod's window did not take the input from ViceMenu: " + s.text));
    if (!tiPress({"ENTER"})) return;
    if ((r = tiPage(true, &title)) < 0 || !tiRead(&s)) return;
    t = menuTree();
    check("textinput: over an open menu and under a mod's own input owner, the name page opens and has the keys",
          r == 1 && s.asks == 1 && treeInput(t), ("open on \"" + title + "\", input " + std::to_string(treeInput(t)) + "; the mod: " + s.text).c_str());
    if (r != 1 || !treeInput(t)) return;
    if (!tiPress({"C", "9", "ENTER"})) return;
    if ((r = tiStaysClosed(1, &d)) < 0 || !tiRead(&s)) return;
    check("textinput: there too the mod gets the text once and the page stays closed", r == 1 && s.answers == 1 && s.value == "c9",
          (d + "; the mod: " + s.text).c_str());
    if (r != 1) return;
    if (!tiPress({"DOWN", "ENTER"}) || !tiRead(&s)) return;
    t = menuTree();
    check("textinput: the menu under it stays open without the keys, and the window hears them",
          treeOpen(t) == under && !treeInput(t) && s.open && s.toggles == 1 && s.asks == 1,
          ("ViceMenu open on \"" + treeOpen(t) + "\", input " + std::to_string(treeInput(t)) + "; the mod: " + s.text).c_str());
}
void selftestTextInput() {
    if (!GetModuleHandleW(L"ViceMenu.asi")) return void(tiSetup("no ViceMenu.asi beside this plugin"));
    if (GetFileAttributesW(besideMe(L"scripts\\vh-textinput\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)
        return void(tiSetup("no scripts\\vh-textinput"));
    const std::wstring marker = besideMe(L"shots\\textinput-reloaded");
    if (DeleteFileW(marker.c_str())) {  // the reload that the end of this part asked for
        const std::string log = logSinceLoad(true);
        const size_t gone = log.rfind("plugins unloaded"), said = log.rfind("Lua vh-textinput: vhtext unload reload");
        if (gone == std::string::npos) return void(tiSetup("ViceHook.log has no line of the plugin reload"));
        return check("textinput: a plugin reload runs the mod's vh.on_unload first", said != std::string::npos && said < gone,
                     said == std::string::npos ? "the mod's line is not in ViceHook.log" : said < gone ? "its line is before \"plugins unloaded\"" : "its line is after \"plugins unloaded\"");
    }
    if (GetFileAttributesW(besideMe(L"shots\\.on").c_str()) == INVALID_FILE_ATTRIBUTES) return void(tiSetup("no run script to press keys"));
    static bool sub = false;
    if (!sub)
        sub = eventSubscribe(g_module, "vhtext.state.result", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr) != 0;
    TiState s;
    bool there = false;
    for (int i = 0; i < 10 && !there; i++) there = tiState(&s);
    if (!there) return void(tiMute());
    const std::string t = menuTree();
    if (t.empty() || !treeOpen(t).empty()) return void(tiSetup(t.empty() ? "ViceMenu did not send its pages" : "ViceMenu is already open on \"" + treeOpen(t) + "\""));
    keyboardHandlerRegister(tiKeys);
    tiSteps();
    keyboardHandlerUnregister(tiKeys);
    eventEmit("vhtext.stop", "{}");
    for (int i = 0; i < 10; i++) WAIT(0);
    if (!treeOpen(menuTree()).empty()) press("F4");
    if (!tiState(&s)) return void(tiMute());
    CloseHandle(CreateFileW(marker.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr));
    logLine("selftest: textinput: reloading the plugins");
    carryOverReload();
    logLine("selftest: pipeask textinput-reload reload");  // this instance goes; the next one goes on above
    for (;;) WAIT(1000);
}

// ---- part "entowner": B32, who an entity belongs to. This plugin spawns a car beside the player and tags it as
// "ViceHookTest"; the Lua mod scripts\vh-owner (another plugin, ViceLua) reads the tag and tags the car as its own; this
// plugin reads that back. Then the car is deleted, and within about a second its tag is gone.
void selftestEntityOwner() {
    char d[400], owner[80] = "";
    Vehicle car{};
    const BOOL spawned = spawnVehicle(0x4892BE1F9E76DE37ull /* banshee */, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 8, 0)), 0.f, &car);
    const BOOL tagged = spawned ? entityOwnerSet(car, "ViceHookTest") : FALSE;
    const int len = entityOwnerGet(car, owner, sizeof(owner));
    Entity listed[8];
    const int n = entitiesOwnedBy("ViceHookTest", listed, 8);
    snprintf(d, sizeof(d), "spawned %d, tagged %d, read \"%s\" (%d), %d listed", spawned, tagged, owner, len, n);
    check("B32: a spawned car tagged as this plugin's reads back, and is listed", spawned && tagged && !strcmp(owner, "ViceHookTest") && n == 1, d);
    const Entity nothing{};
    check("B32: an entity that doesn't exist can't be tagged", !entityOwnerSet(nothing, "ViceHookTest") && !entityOwnerGet(nothing, owner, sizeof(owner)), "");
    if (!GetModuleHandleW(L"ViceLua.asi")) {
        stInfo("B32 lua", "no ViceLua.asi: the other plugin's read was not run");
    } else {
        for (const char* ev : {"vhowner.result"})
            eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
        size_t at = g_luaEvents.size();
        char payload[120];
        snprintf(payload, sizeof(payload), "{\"a\":\"0x%016llX\",\"b\":\"0x%016llX\"}", static_cast<unsigned long long>(car.a),
                 static_cast<unsigned long long>(car.b));
        eventEmit("vhowner.check", payload);
        std::string got;
        const bool answered = luaEvent("vhowner.result", &at, 15000, &got);
        entityOwnerGet(car, owner, sizeof(owner));
        snprintf(d, sizeof(d), "Lua answered %d: %s; the tag now \"%s\"", answered, got.c_str(), owner);
        check("B32: the Lua mod (ViceLua, another plugin) reads this plugin's tag, and this plugin reads the Lua mod's tag back",
              answered && got.find("ViceHookTest") != std::string::npos && got.find("\"listed\":1") != std::string::npos &&
                  got.find("\"took\":true") != std::string::npos && !strcmp(owner, "lua: vh-owner"), d);
    }
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    for (int i = 0; i < 90; i++) WAIT(0);
    for (ULONGLONG end = GetTickCount64() + 1500; GetTickCount64() < end;) WAIT(0);
    const int left = entitiesOwnedBy(nullptr, nullptr, 0), after = entityOwnerGet(car, owner, sizeof(owner));
    snprintf(d, sizeof(d), "%d tagged left, the car's tag %d bytes", left, after);
    check("B32: the car deleted, its tag is gone", left == 0 && after == 0, d);
}

// ---- part "luadelete": B79. The Lua mod scripts\vh-delete spawns a ped, a car and two cones, deletes all but the second
// cone with vh.delete_entity and answers with what was there before and after. The second cone is the control: it has to
// be there still. Last it asks to delete the player's own ped, which has to be refused. When one of the four never
// spawned there was nothing to test, and the part says SETUP.
void selftestLuaDelete() {
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B79: SETUP", "no ViceLua.asi, so nothing was tested");
    eventSubscribe(g_module, "vhdelete.result", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t at = g_luaEvents.size();
    eventEmit("vhdelete.start", "{}");
    std::string got;
    if (!luaEvent("vhdelete.result", &at, 60000, &got)) return stInfo("B79: SETUP", "no answer from scripts\\vh-delete in 60 s, so nothing was tested");
    auto is = [&](const std::string& key, bool want) { return got.find("\"" + key + (want ? "\":true" : "\":false")) != std::string::npos; };
    if (!is("ped_before", true) || !is("car_before", true) || !is("prop_before", true) || !is("control_before", true) ||
        !is("own_before", true))
        return stInfo("B79: SETUP", ("something never spawned, so nothing was tested: " + got).c_str());
    check("B79: the control, a cone the Lua mod left alone, is still there", is("control_after", true), got.c_str());
    for (const char* k : {"ped", "car", "prop"})
        check((std::string("B79: vh.delete_entity deletes the ") + k + " a Lua mod spawned").c_str(),
              is(std::string(k) + "_deleted", true) && is(std::string(k) + "_after", false), got.c_str());
    check("B79: vh.delete_entity says false for the car that is gone", is("again", false), got.c_str());
    check("B79: vh.delete_entity refuses the player's own ped, and it is still there", is("own_deleted", false) && is("own_after", true), got.c_str());
    check("B79: vh.buffer takes the ground's height and its normal under the player", is("ground_found", true) && is("ground_near", true) && is("normal_up", true), got.c_str());
}

// ---- part "near": B85. For peds, vehicles and objects in turn: A, B and C are put 4, 8 and 12 m from a fixed point, D
// 30 m from it and E 2 m from it but 30 m up, made in the order B, C, A so the pool's own order is not the answer, and
// frozen. worldGetNear with a radius of 20 has to list A, B, C in that order and neither D nor E. Controls: worldGetAll
// lists all five, a radius of 40 has D and E, and with B deleted the list is A, C. Everything else it lists is checked
// against GET_ENTITY_COORDS in the same frame. Then 60 calls, one a frame: the middle one has to take under 1 ms. SETUP
// when one didn't spawn or isn't where it was put. Then the Lua mod scripts\vh-near does a smaller round of the same
// with vh.nearby, vh.world and vh.delete_entity.
void selftestNear() {
    static Entity list[4096], all[70000];
    const int cap = static_cast<int>(std::size(list)), capAll = static_cast<int>(std::size(all));
    char d[900];
    const Vector3 mine = ENTITY::GET_ENTITY_COORDS(me(), TRUE), p = vec(mine.x + 15, mine.y, mine.z + 3);
    snprintf(d, sizeof(d), "the point is %.2f %.2f %.2f", p.x, p.y, p.z);
    stInfo("B85: point", d);
    if (p.x >= 0 && p.y >= 0) return logLine("selftest SETUP: near: x and y are both above 0 here, so a wrong sign would pass: start from a place where one is negative");
    auto ms = [] {
        LARGE_INTEGER t, f;
        QueryPerformanceCounter(&t), QueryPerformanceFrequency(&f);
        return 1000.0 * t.QuadPart / f.QuadPart;
    };
    auto distance = [&](Entity e, const Vector3& from) {
        const Vector3 v = ENTITY::GET_ENTITY_COORDS(e, TRUE);
        return std::sqrt((v.x - from.x) * (v.x - from.x) + (v.y - from.y) * (v.y - from.y) + (v.z - from.z) * (v.z - from.z));
    };
    auto place = [](const Entity* in, int n, Entity e) {
        for (int i = 0; i < n; i++)
            if (in[i] == e) return i;
        return -1;
    };
    static const char* const kNames[] = {"peds", "vehicles", "objects"};
    static const uint64_t kModels[] = {0x11CE72690BB236BCull, 0x4892BE1F9E76DE37ull, 0x8F8AD1211E7CA63Bull};  // the last a cone
    const Vector3 spots[5] = {vec(p.x + 4, p.y, p.z), vec(p.x, p.y + 8, p.z), vec(p.x, p.y - 12, p.z), vec(p.x + 30, p.y, p.z), vec(p.x, p.y + 2, p.z + 30)};
    for (int kind = VH_WORLD_PEDS; kind <= VH_WORLD_OBJECTS; kind++) {
        auto name = [&](const char* what) { return std::string("B85: ") + kNames[kind] + ": " + what; };
        auto setup = [&](const char* why) { logLine((std::string("selftest SETUP: near: ") + kNames[kind] + ": " + why).c_str()); };
        Entity e[5];
        for (int i : {1, 2, 0, 3, 4}) {
            if (kind == VH_WORLD_PEDS) spawnPed(kModels[kind], spots[i], 0.f, &e[i]);
            else if (kind == VH_WORLD_VEHICLES) spawnVehicle(kModels[kind], spots[i], 0.f, &e[i]);
            else spawnObject(kModels[kind], spots[i], &e[i]);
            if (!e[i].valid()) continue;
            ENTITY::FREEZE_ENTITY_POSITION(e[i], TRUE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e[i], spots[i], FALSE, FALSE, FALSE, 0.f);
        }
        WAIT(500);
        // One frame from here to the next WAIT
        double by[5] = {}, off[5] = {};
        bool there = true;
        for (int i = 0; i < 5; i++) {
            const bool exists = e[i].valid() && ENTITY::DOES_ENTITY_EXIST(e[i]);
            by[i] = exists ? distance(e[i], p) : -1, off[i] = exists ? distance(e[i], spots[i]) : -1;
            there = there && exists && off[i] <= 1;
        }
        const double t0 = ms();
        const int n = worldGetNear(kind, &p, 20, list, cap);
        const double t1 = ms();
        const int nAll = worldGetAll(kind, all, capAll);
        const double t2 = ms();
        int at[5], inAll[5];
        for (int i = 0; i < 5; i++) at[i] = place(list, std::min(n, cap), e[i]), inAll[i] = place(all, std::min(nAll, capAll), e[i]);
        snprintf(d, sizeof(d), "A B C D E: metres by the native %.2f %.2f %.2f %.2f %.2f (off by %.2f %.2f %.2f %.2f %.2f), place in the list %d %d %d %d %d of %d, "
                 "in worldGetAll %d %d %d %d %d of %d; worldGetNear took %.3f ms, worldGetAll %.3f ms; A %llX %llX",
                 by[0], by[1], by[2], by[3], by[4], off[0], off[1], off[2], off[3], off[4], at[0], at[1], at[2], at[3], at[4], n, inAll[0], inAll[1],
                 inAll[2], inAll[3], inAll[4], nAll, t1 - t0, t2 - t1, e[0].a, e[0].b);
        stInfo(name("numbers").c_str(), d);
        if (!there) setup("one didn't spawn or isn't within 1 m of its spot, so nothing was tested");
        else {
            check(name("control: worldGetAll lists all five").c_str(), inAll[0] >= 0 && inAll[1] >= 0 && inAll[2] >= 0 && inAll[3] >= 0 && inAll[4] >= 0, d);
            check(name("worldGetNear lists A, B, C nearest first, and not the one 30 m away or the one 30 m up").c_str(),
                  at[0] >= 0 && at[0] < at[1] && at[1] < at[2] && at[3] < 0 && at[4] < 0, d);
            int wrongOrder = 0, outside = 0, missing = 0;
            double last = 0;
            for (int i = 0; i < std::min(n, cap); i++) {
                const double m = distance(list[i], p);
                wrongOrder += m + 0.1 < last, outside += m > 20.1, last = std::max(last, m);
            }
            for (int i = 0; i < std::min(nAll, capAll); i++) missing += distance(all[i], p) < 19.9 && place(list, std::min(n, cap), all[i]) < 0;
            snprintf(d, sizeof(d), "%d listed: %d out of order, %d outside the radius; %d of worldGetAll's %d are inside and not listed", n, wrongOrder, outside, missing, nAll);
            check(name("everything listed agrees with GET_ENTITY_COORDS, and nothing is missing").c_str(), !wrongOrder && !outside && !missing, d);
            Entity one[2];
            const int count = worldGetNear(kind, &p, 20, one, 1), wide = worldGetNear(kind, &p, 40, list, cap);
            const int atD = place(list, std::min(wide, cap), e[3]), atE = place(list, std::min(wide, cap), e[4]);
            const bool nearest = n > 0 && worldGetNear(kind, &p, 20, list, cap) == n && list[0] == one[0];
            snprintf(d, sizeof(d), "cap 1: count %d (%d before), the nearest %d, wrote past it %d; radius 40: D at %d, E at %d of %d", count, n, nearest, one[1].valid(), atD, atE, wide);
            check(name("cap 1 gives the nearest and the whole count").c_str(), count == n && n > 1 && nearest && !one[1].valid(), d);
            check(name("control: a radius of 40 has D and E").c_str(), atD >= 0 && atE >= 0, d);
            Entity b = e[1];
            ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&b));
            for (const ULONGLONG until = GetTickCount64() + 5000; ENTITY::DOES_ENTITY_EXIST(e[1]) && GetTickCount64() < until;) WAIT(0);
            if (ENTITY::DOES_ENTITY_EXIST(e[1])) setup("B is still there 5 s after DELETE_ENTITY, so the list without it wasn't tested");
            else {
                const int after = worldGetNear(kind, &p, 20, list, cap), m = std::min(after, cap);
                const int a = place(list, m, e[0]), gone = place(list, m, e[1]), c = place(list, m, e[2]);
                snprintf(d, sizeof(d), "A at %d, B at %d, C at %d of %d", a, gone, c, after);
                check(name("with B deleted the list has A, then C").c_str(), a >= 0 && c > a && gone < 0, d);
            }
            // One call a frame for 60 frames, as a mod would make them. The middle one counts: the game can hold up any one of them
            std::vector<double> took, tookAll;
            int failed = 0;
            for (int i = 0; i < 60; i++) {
                WAIT(0);
                const double from = ms();
                const int listed = worldGetNear(kind, &p, 20, list, cap);
                const double to = ms();
                failed += listed < 0 || worldGetAll(kind, nullptr, 0) < 0;
                took.push_back(to - from), tookAll.push_back(ms() - to);
            }
            std::sort(took.begin(), took.end()), std::sort(tookAll.begin(), tookAll.end());
            snprintf(d, sizeof(d), "60 calls, one a frame: worldGetNear %.3f ms (%.3f to %.3f), worldGetAll %.3f ms (%.3f to %.3f); the first call before them %.3f ms",
                     took[30], took[0], took[59], tookAll[30], tookAll[0], tookAll[59], t1 - t0);
            if (failed) snprintf(d, sizeof(d), "in %d of the 60 frames a call gave -1, so the time says nothing", failed);
            // The drill's slower check of the pages may take longer: the time is only written down there
            const bool drill = GetPrivateProfileIntW(L"debug", L"pool_bulk_fail", 0, besideMe(L"ViceHook.ini").c_str()) != 0;
            if (drill && !failed) stInfo(name("the time with pool_bulk_fail=1").c_str(), d);
            else check(name("worldGetNear takes under 1 ms").c_str(), !failed && took[30] < 1, d);
        }
        for (Entity& x : e)
            if (x.valid() && ENTITY::DOES_ENTITY_EXIST(x)) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&x));
        WAIT(500);
    }
    const Vector3 bad = vec(NAN, 0, 0);
    const int k = VH_WORLD_PEDS;
    check("B85: worldGetNear is -1 for a bad argument",
          worldGetNear(k, &p, 0, list, 1) == -1 && worldGetNear(k, &p, -1, list, 1) == -1 && worldGetNear(k, &p, NAN, list, 1) == -1 &&
              worldGetNear(VH_WORLD_PICKUPS, &p, 20, list, 1) == -1 && worldGetNear(9, &p, 20, list, 1) == -1 && worldGetNear(k, &p, 20, list, -1) == -1 &&
              worldGetNear(k, &p, 20, nullptr, 1) == -1 && worldGetNear(k, nullptr, 20, list, 1) == -1 && worldGetNear(k, &bad, 20, list, 1) == -1,
          "radius 0, -1 and nan; pickups and kind 9; cap -1; no list; no position; a nan position");
    const int self = worldGetNear(k, &mine, 50, list, cap);
    snprintf(d, sizeof(d), "the player at %d of %d", place(list, std::min(self, cap), me()), self);
    check("B85: the player is in the ped list", place(list, std::min(self, cap), me()) >= 0, d);

    if (!GetModuleHandleW(L"ViceLua.asi")) return logLine("selftest SETUP: near: Lua: no ViceLua.asi, so the Lua calls weren't tested");
    eventSubscribe(g_module, "vhnear.result", [](const char* ev, const char* json, void*) { g_luaEvents.push_back({ev, jsonText(json)}); }, nullptr);
    size_t from = g_luaEvents.size();
    eventEmit("vhnear.start", "{}");
    std::string got;
    if (!luaEvent("vhnear.result", &from, 90000, &got)) return logLine("selftest SETUP: near: Lua: no answer from scripts\\vh-near in 90 s, so the Lua calls weren't tested");
    auto is = [&](const std::string& key, bool want) { return got.find("\"" + key + (want ? "\":true" : "\":false")) != std::string::npos; };
    for (const char* kindName : {"ped", "vehicle", "object"}) {
        const std::string s = kindName;
        if (!is(s + "_there", true)) {
            logLine(("selftest SETUP: near: Lua: " + s + ": one didn't spawn or isn't where it was put: " + got).c_str());
            continue;
        }
        check(("B85: vh.nearby lists the three nearest first (" + s + ")").c_str(), is(s + "_order", true), got.c_str());
        check(("B85: control: vh.world lists them (" + s + ")").c_str(), is(s + "_world", true), got.c_str());
        check(("B85: a listed one goes into vh.delete_entity and leaves the list (" + s + ")").c_str(), is(s + "_deleted", true) && is(s + "_after", true), got.c_str());
    }
    check("B85: vh.nearby: a radius of 0 and an unknown kind are errors", is("errors", true), got.c_str());
}

// ---- part "raycast": B86, raycast and worldToScreen. On the road on foot, with a car 6 m ahead: a ray to the car names it, and the control,
// the same ray with the car ignored, doesn't. A ray up misses and a ray down finds the ground. The point the camera looks at is in the middle of
// the screen, and the control, the point behind the camera, isn't on it. Both refuse a thread of the plugin. Every ray is logged. No car, no ground,
// something else in the way or no still camera is SETUP and not FAIL.
int logCount(const char* text);
int g_rayFailed;  // rays that gave -1
void raySetup(const std::string& why) { logLine(("selftest SETUP: raycast: " + why).c_str()); }
int rayLogged(const char* what, Vector3 from, Vector3 to, Entity ignore, VhRayHit* h) {
    LARGE_INTEGER t0, t1, f;
    QueryPerformanceCounter(&t0);
    const int got = raycast(&from, &to, VH_RAY_ALL, ignore, VH_RAY_GLASS_STOPS, h);
    QueryPerformanceCounter(&t1), QueryPerformanceFrequency(&f);
    if (got < 0) g_rayFailed++;
    char d[500];
    snprintf(d, sizeof(d), "from %.2f %.2f %.2f to %.2f %.2f %.2f: %d, pos %.2f %.2f %.2f, normal %.2f %.2f %.2f, entity %llX %llX, %.0f us",
             from.x, from.y, from.z, to.x, to.y, to.z, got, h->pos.x, h->pos.y, h->pos.z, h->normal.x, h->normal.y, h->normal.z,
             static_cast<unsigned long long>(h->entity.a), static_cast<unsigned long long>(h->entity.b),
             double(t1.QuadPart - t0.QuadPart) * 1e6 / double(f.QuadPart));
    stInfo((std::string("B86: ray ") + what).c_str(), d);
    return got;
}
// The game's own natives for the same ray, with the last argument of GET_SHAPE_TEST_RESULT as given: what they answer, for the log
void rayRaw(const char* what, Vector3 from, Vector3 to, Entity ignore, BOOL last) {
    alignas(16) uint64_t struck[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const int handle = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, VH_RAY_ALL, ignore, VH_RAY_GLASS_STOPS);
    const uint32_t r = SHAPETEST::GET_SHAPE_TEST_RESULT(handle, reinterpret_cast<Any>(struck), reinterpret_cast<Any>(end), reinterpret_cast<Any>(normal),
                                                        reinterpret_cast<Any>(ent), last);
    const float *e = reinterpret_cast<const float*>(end), *n = reinterpret_cast<const float*>(normal);
    char d[300];
    snprintf(d, sizeof(d), "last argument %d: handle %d, result %u, hit %u, end %.2f %.2f %.2f, normal %.2f %.2f %.2f, entity %llX %llX", last, handle, r,
             static_cast<uint32_t>(struck[0]), e[0], e[1], e[2], n[0], n[1], n[2], static_cast<unsigned long long>(ent[0]), static_cast<unsigned long long>(ent[1]));
    stInfo((std::string("B86: the game's natives, ") + what).c_str(), d);
}
void rayCar() {
    Vehicle car{};
    if (!spawnVehicle(0x4892BE1F9E76DE37ull /* banshee */, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0)), 0.f, &car))
        return raySetup("the car did not spawn, so the rays to it were not tested");
    pump(2000);
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), TRUE), c = ENTITY::GET_ENTITY_COORDS(car, TRUE), eye = vec(p.x, p.y, p.z + 1.8f);  // 1 m over the head
    auto away = [&](Vector3 v) { return sqrtf((v.x - eye.x) * (v.x - eye.x) + (v.y - eye.y) * (v.y - eye.y) + (v.z - eye.z) * (v.z - eye.z)); };
    char d[300];
    if (!ENTITY::DOES_ENTITY_EXIST(car) || away(c) > 10.f) {
        raySetup("the car is not within 10 m, so the rays to it were not tested");
    } else {
        VhRayHit h, control;
        const int got = rayLogged("to the car, the player ignored", eye, c, me(), &h);
        rayRaw("to the car", eye, c, me(), FALSE), rayRaw("to the car", eye, c, me(), TRUE);
        const int without = rayLogged("to the car, the car ignored (control)", eye, c, car, &control);
        snprintf(d, sizeof(d), "ray %d, entity %llX %llX, the car %llX %llX, %.1f m of %.1f m; control %d, entity %llX %llX", got,
                 static_cast<unsigned long long>(h.entity.a), static_cast<unsigned long long>(h.entity.b), static_cast<unsigned long long>(car.a),
                 static_cast<unsigned long long>(car.b), got == 1 ? away(h.pos) : 0.f, away(c), without,
                 static_cast<unsigned long long>(control.entity.a), static_cast<unsigned long long>(control.entity.b));
        if (got == 1 && h.entity != car && away(h.pos) < away(c) - 4.f) {
            raySetup((std::string("something else stood before the car, so the rays to it were not tested: ") + d).c_str());
        } else {
            check("B86: a ray to a car hits it and names it", got == 1 && h.entity == car, d);
            check("B86: control, the same ray with the car ignored does not name the car", without >= 0 && control.entity != car, d);
        }
    }
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    pump(500);
}
void rayUpDown() {
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), TRUE);
    char d[300];
    VhRayHit h;
    const Vector3 low = vec(p.x, p.y, p.z - 20.f);
    const int down = rayLogged("straight down, the player ignored", p, low, me(), &h);
    rayRaw("straight down", p, low, me(), FALSE), rayRaw("straight down", p, low, me(), TRUE);
    if (!down) return raySetup("no ground under the player, so its collision is not loaded: the rays up and down were not tested");
    if (h.entity.a || h.entity.b) return raySetup("the player stands over a car or a prop, not the ground: the rays up and down were not tested");
    snprintf(d, sizeof(d), "ray %d, %.2f m down, normal z %.2f, entity %llX %llX", down, p.z - h.pos.z, h.normal.z,
             static_cast<unsigned long long>(h.entity.a), static_cast<unsigned long long>(h.entity.b));
    check("B86: a ray down finds the ground, its normal up", down == 1 && h.normal.z > 0.5f, d);
    // A palm or a lamp can be over one spot, so up to five spots are tried
    if (INTERIOR::GET_INTERIOR_FROM_ENTITY(me())) return raySetup("the player is indoors: the ray up was not tested");
    const float kSpots[][2] = {{0, 0}, {5, 0}, {-5, 0}, {0, 5}, {0, -5}};
    int up = 1, tried = 0;
    for (const auto& s : kSpots) {
        const Vector3 from = vec(p.x + s[0], p.y + s[1], p.z + 3.f);
        tried++;
        if ((up = rayLogged("straight up 50 m (control)", from, vec(from.x, from.y, from.z + 50.f), Entity{}, &h)) != 1) break;
    }
    snprintf(d, sizeof(d), "ray %d after %d spots", up, tried);
    check("B86: control, a ray into the sky misses", up == 0, d);
}
void rayScreen() {
    // The camera has to be the same for 10 frames. The idle camera moves all the time, so a pad press ends it first.
    stInfo("B86: LB, to end the idle camera", pipeAsk("raycast-lb", "pad LB 100").c_str());
    pump(1500);
    Vector3 at{}, turn{};
    int still = 0;
    for (const ULONGLONG end = GetTickCount64() + 20000; still < 10 && GetTickCount64() < end; WAIT(0)) {
        const Vector3 a = CAM::GET_FINAL_RENDERED_CAM_COORD(), t = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
        const float moved = fabsf(a.x - at.x) + fabsf(a.y - at.y) + fabsf(a.z - at.z), turned = fabsf(t.x - turn.x) + fabsf(t.z - turn.z);
        still = moved < 0.02f && turned < 0.002f ? still + 1 : 0;
        at = a, turn = t;
    }
    if (!at.x && !at.y && !at.z) return raySetup("the camera reads all zeros, so worldToScreen was not tested");
    if (still < 10) return raySetup("the camera did not stand still in 20 s, so worldToScreen was not tested");
    at = CAM::GET_FINAL_RENDERED_CAM_COORD(), turn = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    // UNIT 1: the turn is in radians, as the debugdraw library has it. The same in degrees is only logged.
    auto ahead = [&](float m, float unit) {
        const float pitch = turn.x * unit, yaw = turn.z * unit;
        return vec(at.x - sinf(yaw) * cosf(pitch) * m, at.y + cosf(yaw) * cosf(pitch) * m, at.z + sinf(pitch) * m);
    };
    const Vector3 front = ahead(10.f, 1.f), back = ahead(-10.f, 1.f), degrees = ahead(10.f, 0.0174533f);
    float x = 0, y = 0, bx = 0, by = 0, gx = 0, gy = 0;
    const BOOL on = worldToScreen(&front, &x, &y), behind = worldToScreen(&back, &bx, &by), deg = worldToScreen(&degrees, &gx, &gy);
    char d[400];
    snprintf(d, sizeof(d), "camera %.2f %.2f %.2f turn %.4f %.4f %.4f; ahead %d at %.4f %.4f, behind %d at %.4f %.4f; ahead if the turn was in degrees %d at %.4f %.4f",
             at.x, at.y, at.z, turn.x, turn.y, turn.z, on, x, y, behind, bx, by, deg, gx, gy);
    check("B86: the point the camera looks at is in the middle of the screen", on && fabsf(x - 0.5f) < 0.02f && fabsf(y - 0.5f) < 0.02f, d);
    check("B86: control, the point behind the camera is not on the screen", !behind && bx == -1.f && by == -1.f, d);
}
void rayLua() {
    if (!GetModuleHandleW(L"ViceLua.asi") || GetFileAttributesW(besideMe(L"scripts\\vh-luatest\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)
        return raySetup("no ViceLua.asi with scripts\\vh-luatest, so the Lua half was not tested");
    eventSubscribe(g_module, "vicehook.lua.result", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    const std::string got = modLua("vh-luatest",
        "local p = vh.native('ENTITY::GET_ENTITY_COORDS', vh.native('PLAYER::PLAYER_PED_ID'), true) "
        "local down, why = vh.raycast(p, {x = p.x, y = p.y, z = p.z - 20}) "
        "local own = vh.raycast({x = p.x, y = p.y, z = p.z + 3}, {x = p.x, y = p.y, z = p.z - 0.5}, {ignore = false}) "
        "local at, turn = vh.native('CAM::GET_FINAL_RENDERED_CAM_COORD'), vh.native('CAM::GET_FINAL_RENDERED_CAM_ROT', 2) "
        "local flat = math.cos(turn.x) * 10 "
        "local x, y = vh.world_to_screen({x = at.x - math.sin(turn.z) * flat, y = at.y + math.cos(turn.z) * flat, z = at.z + math.sin(turn.x) * 10}) "
        "local mid = x and math.abs(x - 0.5) < 0.1 and math.abs(y - 0.5) < 0.1 and 'middle' or 'no' "
        "return string.format('down %s own %s screen %s why %s at %s %s', down and (down.entity and 'entity' or down.normal.z > 0.5 and 'ground') or 'no', "
        "own and own.entity == vh.native('PLAYER::PLAYER_PED_ID') and 'player' or 'no', mid, tostring(why), tostring(x), tostring(y))");
    if (got == "error: no answer") return raySetup("the Lua mod did not answer, so the Lua half was not tested");
    if (got.rfind("down entity", 0) == 0) return raySetup(("the player stands over a car or a prop, so the Lua half was not tested: " + got).c_str());
    check("B86: vh.raycast finds the ground, and the player's own ped with ignore = false", got.rfind("down ground own player", 0) == 0, got.c_str());
    const Vector3 cam = CAM::GET_FINAL_RENDERED_CAM_COORD();
    if (!cam.x && !cam.y && !cam.z) return raySetup("the camera reads all zeros, so vh.world_to_screen was not tested");
    check("B86: vh.world_to_screen has the point the camera looks at in the middle", got.find(" screen middle ") != std::string::npos, got.c_str());
}
void selftestRaycast() {
    const int moves = spriteOutdoors();
    char d[300];
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(me(), TRUE);
    snprintf(d, sizeof(d), "%d moves, at %.1f %.1f %.1f, raycast %d, worldToScreen %d", moves, p.x, p.y, p.z, getHookFeature("raycast"), getHookFeature("worldToScreen"));
    stInfo("B86: outdoors", d);
    if (drive::flat(p, kRoad) > 50.f || PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE))
        return raySetup("the player is not outdoors on foot: nothing was tested");
    check("B86: getHookFeature says both can run", getHookFeature("raycast") == 1 && getHookFeature("worldToScreen") == 1, d);
    g_rayFailed = 0;
    rayCar();
    rayUpDown();
    // More than the game's 10 result slots in one tick: each one has to be given back
    int failed = 0;
    const Vector3 q = ENTITY::GET_ENTITY_COORDS(me(), TRUE), low = vec(q.x, q.y, q.z - 20.f);
    VhRayHit h;
    for (int i = 0; i < 20; i++) failed += raycast(&q, &low, VH_RAY_ALL, me(), VH_RAY_GLASS_STOPS, &h) < 0;
    snprintf(d, sizeof(d), "%d of 20 gave -1, and %d of the rays before", failed, g_rayFailed);
    check("B86: 20 rays in one tick all run", !failed && !g_rayFailed, d);
    rayScreen();
    int ray = 1;
    BOOL seen = TRUE;
    float x = 0, y = 0;
    std::thread([&] { ray = raycast(&q, &low, VH_RAY_ALL, Entity{}, VH_RAY_GLASS_STOPS, &h), seen = worldToScreen(&q, &x, &y); }).join();
    const int said = logCount("raycast: called outside a script's tick"), said2 = logCount("worldToScreen: called outside a script's tick");
    snprintf(d, sizeof(d), "raycast %d, worldToScreen %d, in ViceHook.log %d and %d", ray, seen, said, said2);
    check("B86: a thread of the plugin gets -1 and FALSE, and the log says why", ray == -1 && !seen && said > 0 && said2 > 0, d);
    rayLua();
}

// ---- part "manifest": B33, a plugin's manifest. The run puts two copies of a stand-in plugin in the mods folder:
// Needs.asi, whose Needs.manifest.ini asks for an export ViceHook hasn't (noSuchExport) and a tool that isn't there,
// and Fine.asi, whose Fine.manifest.ini asks only for what is there. After the plugins load, the list says Needs.asi
// wasn't loaded, with the reason, and Fine.asi was; ViceHook.log names Needs.asi and why.
void selftestManifest() {
    char d[700], name[64], why[512] = "";
    int needs = -1, fine = -1;
    uint32_t needsErr = 0, fineErr = 1;
    for (int i = 0; i < getPluginCount(); i++) {
        uint32_t err = 0;
        if (getPluginInfo(i, name, sizeof(name), &err) <= 0) continue;
        if (!_stricmp(name, "Needs.asi")) needs = i, needsErr = err;
        if (!_stricmp(name, "Fine.asi")) fine = i, fineErr = err;
    }
    const int len = needs >= 0 ? getPluginNeeds(needs, why, sizeof(why)) : 0;
    snprintf(d, sizeof(d), "Needs.asi #%d error 0x%08X: %s; Fine.asi #%d error %u", needs, needsErr, why, fine, fineErr);
    check("B33: a plugin whose manifest needs a missing export and tool isn't loaded, and the list says why; one whose manifest is met loads",
          needs >= 0 && needsErr == VH_PLUGIN_NEEDS && len > 0 && strstr(why, "noSuchExport") && strstr(why, "no-such-tool.exe") && fine >= 0 &&
              fineErr == 0, d);
}

// ---- part "keys": B26, keys in use. ViceHookTest claims F7 and F10 (larp's menu key), then the Lua mod scripts\vh-keys
// claims F7 too: each side is told about the other, ViceHook.log has the conflicts, and the list the Keys in use page
// shows has both claims of F7 and larp's own keys.
void selftestKeys() {
    char d[700], with[400] = "";
    const int f7[] = {VK_F7}, f10[] = {VK_F10};
    const int mine = inputClaim(g_module, nullptr, f7, 1, "test: spawn a car");
    const int menu = inputClaim(g_module, nullptr, f10, 1, "test: a menu");
    const int nm = inputConflicts(menu, with, sizeof(with));
    snprintf(d, sizeof(d), "claims %d and %d; F10 conflicts %d: %s", mine, menu, nm, with);
    check("B26: a plugin's claim of F10 under larp names larp's menu key", mine > 0 && menu > 0 && nm == 1 && strstr(with, "larp: its menu"), d);
    if (!GetModuleHandleW(L"ViceLua.asi")) return stInfo("B26 lua", "no ViceLua.asi: the second owner of F7 was not run");
    for (const char* ev : {"vhkeys.check", "vhkeys.ready"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); },
                       nullptr);
    size_t at = g_luaEvents.size(), from = at;
    eventEmit("vhkeys.start", "{}");
    const bool ready = luaEvent("vhkeys.ready", &at, 30000);
    int checks = 0;
    for (size_t i = from; i < g_luaEvents.size(); i++) {
        const auto& [name, text] = g_luaEvents[i];
        if (name != "vhkeys.check") continue;
        const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
        if (x == std::string::npos || y == std::string::npos) continue;
        checks++;
        check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
    }
    const int n7 = inputConflicts(mine, with, sizeof(with));
    snprintf(d, sizeof(d), "Lua checks %d (ready %d); F7 conflicts %d: %s", checks, ready, n7, with);
    check("B26: after the Lua mod claims F7, the plugin's claim names it as a conflict", ready && checks == 2 && n7 == 1 &&
          strstr(with, "ViceHookTest key checks: lua: spawn a car"), d);
    static char list[8192];
    inputClaimsText(list, sizeof(list));
    stInfo("B26: the Keys in use list", list);
    check("B26: the Keys in use list has both claims of F7, each naming the other, and larp's own keys as this runner's",
          strstr(list, "F7: test: spawn a car (ViceHookTest.asi), also ViceHookTest key checks: lua: spawn a car\n") &&
              strstr(list, "F7: lua: spawn a car (ViceHookTest key checks), also ViceHookTest.asi: test: spawn a car\n") &&
              strstr(list, "F10: its menu (larp, this runner)\n"),
          "the list's lines");
}
// ---- part "radio": B13, a radio station of a plugin's own. Three short tones are written as WAV files beside the plugin,
// a station is added with them, the player sits in a car outdoors, the car's radio is tuned to it, and ViceHook plays
// the tones while the radio is on it (its "radio: ... plays on" lines). Then the car gets its own station back and the
// station is removed.
void writeTone(const std::wstring& path, float hz, float seconds) {
    const int rate = 22050, n = static_cast<int>(rate * seconds);
    std::vector<int16_t> pcm(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) pcm[i] = static_cast<int16_t>(8000 * sinf(6.2831853f * hz * i / rate));
    struct { char riff[4]; uint32_t size; char wave[4], fmt[4]; uint32_t fmtSize; uint16_t tag, ch; uint32_t rate, bytes;
             uint16_t align, bits; char data[4]; uint32_t dataSize; } h = {{'R', 'I', 'F', 'F'}, 36 + 2u * n, {'W', 'A', 'V', 'E'},
             {'f', 'm', 't', ' '}, 16, 1, 1, rate, rate * 2, 2, 16, {'d', 'a', 't', 'a'}, 2u * n};
    if (FILE* f = _wfopen(path.c_str(), L"wb")) fwrite(&h, sizeof(h), 1, f), fwrite(pcm.data(), 2, pcm.size(), f), fclose(f);
}
void selftestRadio() {
    char d[400];
    const std::wstring dir = besideMe(L"radio-test");
    CreateDirectoryW(dir.c_str(), nullptr);
    writeTone(dir + L"\\1 low.wav", 220.f, 4.f), writeTone(dir + L"\\2 mid.wav", 440.f, 4.f), writeTone(dir + L"\\3 high.wav", 880.f, 4.f);
    const int before = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
    const uint32_t ours = radioStationAdd("radio_vicehook_test", "ViceHook Test FM", dir.c_str());
    WAIT(2000);
    const int after = AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS();
    snprintf(d, sizeof(d), "hash 0x%08X; unlocked %d -> %d; a second add of the same id %u", ours, before, after,
             radioStationAdd("radio_vicehook_test", "again", dir.c_str()));
    check("B13: radioStationAdd adds a station the game counts", ours == 0x5CF9AF69u && after == before + 1, d);
    if (!ours) return;
    // outdoors in a car: the save starts in the penthouse, where a car can't stand (probe try 1); a seated player isn't
    // moved (try 2)
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE);
    ENTITY::SET_ENTITY_COORDS(me(), vec(655.6f, 369.7f, 6.f), FALSE, FALSE, FALSE, FALSE, -1.0f);
    WAIT(5000);
    Vehicle v;
    if (spawnVehicle(0x4892BE1F9E76DE37ull, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0)),
                     ENTITY::GET_ENTITY_HEADING(me()), &v))
        PED::SET_PED_INTO_VEHICLE(me(), v, -1);
    WAIT(3000);
    const uint32_t own = radioStationNow();
    const BOOL tuned = radioStationTune(ours);
    uint32_t seen[3] = {};
    for (int i = 0; i < 3; i++) WAIT(4000), seen[i] = radioStationNow();
    snprintf(d, sizeof(d), "in a car %d; the car's own station 0x%08X; tune %d; then 0x%08X 0x%08X 0x%08X",
             PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE), own, tuned, seen[0], seen[1], seen[2]);
    check("B13: radioStationTune puts the car's radio on it, and it stays there (ViceHook plays its files: radio: lines)",
          tuned && seen[0] == ours && seen[1] == ours && seen[2] == ours, d);
    radioStationTune(0);
    WAIT(3000);
    const uint32_t back = radioStationNow();
    const BOOL removed = radioStationRemove(ours);
    WAIT(2000);
    snprintf(d, sizeof(d), "after tune 0: 0x%08X (the car's own 0x%08X); removed %d, unlocked %d (was %d), a second remove %d",
             back, own, removed, AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS(), before, radioStationRemove(ours));
    check("B13: tune 0 gives the car its own station back, and radioStationRemove takes ours off",
          back != ours && back != 0 && removed && AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS() == before, d);
    if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
}
// ---- part "drill75": B39, vicehook #75. With ViceHook.ini [debug] detour_drill=1, ViceHook put pass-through detours on
// four handlers (GET_FRAME_COUNT and GET_ID_OF_THIS_THREAD among them) before it bound the natives. That this part runs
// at all means ViceHook came up on (its tick needs both); it checks every native bound and the detoured ones work.
void selftestDetourDrill() {
    char d[200];
    const bool on = GetPrivateProfileIntW(L"debug", L"detour_drill", 0, besideMe(L"ViceHook.ini").c_str()) != 0;
    const int bound = getNativeCount();
    const int f0 = MISC::GET_FRAME_COUNT(), t0 = MISC::GET_GAME_TIMER();
    WAIT(1000);
    const int f1 = MISC::GET_FRAME_COUNT(), t1 = MISC::GET_GAME_TIMER();
    snprintf(d, sizeof(d), "drill %d; natives bound %d; GET_FRAME_COUNT %d -> %d, GET_GAME_TIMER %d -> %d over 1 s; this thread %d",
             on, bound, f0, f1, t0, t1, SCRIPT::GET_ID_OF_THIS_THREAD());
    check("B39: with four handlers detoured before binding, ViceHook is on, binds every native, and the detoured ones work",
          on && bound == 6820 && f1 > f0 && t1 > t0, d);
    // and the four went through the game file's bytes, not their live ones: ViceHook.log's line for it
    bool read = false;
    const std::string log = readFileText(besideMe(L"ViceHook.log"), &read);
    static const char kLine[] = "natives bound through another program's patch on their first bytes: ";
    const size_t at = log.find(kLine);
    const int through = at == std::string::npos ? -1 : atoi(log.c_str() + at + sizeof(kLine) - 1);
    snprintf(d, sizeof(d), "log read %d; bound through a patch %d", read, through);
    check("B39: the detoured handlers were bound from the game file's bytes (ViceHook.log)", through == 4, d);
    const int views = gameImageViews();
    snprintf(d, sizeof(d), "%d", views);
    check("#93: after binding through the game file's bytes, its copy is unmapped: the game image is mapped once", views == 1, d);
}
// ---- part "radiooff": B13, a mod station plays only while the car radio is on. Our station tuned as in part "radio";
// the car's menu (held open by INPUT_VEH_OPEN_VEHICLE_MENU, its RADIO tab) and A through the pipe's pad switch the
// radio on if ViceHook isn't playing yet, then off: ViceHook.log must then say our station stopped as the radio is off.
uint32_t radioJoaat(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) h += static_cast<uint8_t>(tolower(static_cast<unsigned char>(*s))), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11, h += h << 15;
    return h;
}
void menuHeld(int ms) {
    for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end;) {
        PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, radioJoaat("INPUT_VEH_OPEN_VEHICLE_MENU"), 1.0f);
        WAIT(0);
    }
}
void menuPress(const char* name, const char* buttons) {  // the menu stays held while the run script presses
    char line[96];
    snprintf(line, sizeof(line), "selftest: pipeask %s pad %s", name, buttons);
    logLine(line);
    const std::wstring done = besideMe(L"shots\\") + std::wstring(name, name + strlen(name)) + L".done";
    for (ULONGLONG end = GetTickCount64() + 10000; GetTickCount64() < end && !DeleteFileW(done.c_str());) menuHeld(50);
}
int logCount(const char* text) {
    bool read = false;
    const std::string log = readFileText(besideMe(L"ViceHook.log"), &read);
    int n = 0;
    for (size_t at = log.find(text); at != std::string::npos; at = log.find(text, at + 1)) n++;
    return n;
}
// Outdoors in a car of MODEL, again until it holds: a run (homePC b13b-24d6187) left the player on foot in the loft. A
// seated player isn't moved, and the save can start in the penthouse, where a car can't stand.
void seatInCar(Vehicle& v, uint64_t model = 0x4892BE1F9E76DE37ull) {  // a banshee unless asked
    for (int i = 0; i < 4 && !PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE); i++) {
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE);
        if (ENTITY::IS_ENTITY_ATTACHED(me())) ENTITY::DETACH_ENTITY(me(), TRUE, TRUE);
        INTERIOR::CLEAR_ROOM_FOR_ENTITY(me());
        WAIT(500);
        ENTITY::SET_ENTITY_COORDS(me(), vec(655.6f, 369.7f, 6.f), FALSE, FALSE, FALSE, FALSE, -1.0f);
        STREAMING::REQUEST_COLLISION_AT_COORD(vec(655.6f, 369.7f, 6.f));
        WAIT(5000);
        if (!v.valid() || !ENTITY::DOES_ENTITY_EXIST(v))
            spawnVehicle(model, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0)), ENTITY::GET_ENTITY_HEADING(me()), &v);
        if (v.valid()) PED::SET_PED_INTO_VEHICLE(me(), v, -1);
        WAIT(3000);
    }
}
void selftestRadioOff() {
    char d[400];
    const std::wstring dir = besideMe(L"radio-test");
    CreateDirectoryW(dir.c_str(), nullptr);
    writeTone(dir + L"\\1 low.wav", 220.f, 4.f), writeTone(dir + L"\\2 mid.wav", 440.f, 4.f), writeTone(dir + L"\\3 high.wav", 880.f, 4.f);
    const uint32_t ours = radioStationAdd("radio_vicehook_test", "ViceHook Test FM", dir.c_str());
    // the pipe's virtual pad plugged in first: on a fresh boot nothing has, and the layer polls an empty slot only now and
    // then, so a first press can go unread (vh-test, from b13b-24d6187)
    menuPress("radiooff-connect", "CONNECT");
    Vehicle v{};
    seatInCar(v);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
    snprintf(d, sizeof(d), "in a car %d at %.0f %.0f %.0f", PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE), at.x, at.y, at.z);
    check("B13: the player sits in a car outdoors", PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE) != FALSE, d);
    if (!PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE)) return (void)radioStationRemove(ours);
    // "radiooff stock": the same with the game's own Symphony FM tuned instead of ours, to tell whether a crash at the
    // radio-off press (homePC b13c-fa4543b: a breakpoint in the game under native 0x334FA1E99A0A0520) is our station's
    bool readWord = false;
    const bool stock = readFileText(besideMe(kWordFile), &readWord).find("stock") != std::string::npos;
    const uint32_t tuneTo = stock ? 0x52D5C2C4u : ours;
    // "radiooff notune": no radioStationTune at all, the car's own station: whether the A press alone ends the game
    const bool noTune = readFileText(besideMe(kWordFile), &readWord).find("notune") != std::string::npos;
    stInfo("B13 radiooff", noTune ? "not tuned (the car's own)" : stock ? "tuned to Symphony FM (stock)" : "tuned to ours");
    const BOOL tuned = noTune ? TRUE : radioStationTune(tuneTo);
    WAIT(3000);
    const int plays0 = logCount("plays on 0x5CF9AF69");
    int plays = plays0;
    if (!plays) {  // the car's radio was off: on from its menu
        menuHeld(1500);
        menuPress("radiooff-on", "A 120");
        menuHeld(500);
        WAIT(4000);
        plays = logCount("plays on 0x5CF9AF69");
    }
    snprintf(d, sizeof(d), "tune %d; the radio on ours 0x%08X; ViceHook's 'plays on' lines %d (before the menu %d)", tuned,
             radioStationNow(), plays, plays0);
    check("B13: with the radio on, ViceHook plays our station's files", tuned && radioStationNow() == ours && plays > 0, d);
    const int stops0 = logCount("0x5CF9AF69 stops (the radio is off)");
    menuHeld(1500);
    menuPress("radiooff-off", "A 120");
    menuHeld(500);
    WAIT(3000);
    const int stops = logCount("0x5CF9AF69 stops (the radio is off)"), after = logCount("plays on 0x5CF9AF69");
    WAIT(5000);
    snprintf(d, sizeof(d), "'stops (the radio is off)' lines %d (was %d); 'plays on' lines %d, then %d 5 s later; the selected station 0x%08X",
             stops, stops0, after, logCount("plays on 0x5CF9AF69"), radioStationNow());
    check("B13: switched off from the car's menu, our station stops and plays no more", stops > stops0 &&
          logCount("plays on 0x5CF9AF69") == after, d);
    radioStationTune(0);
    radioStationRemove(ours);
    if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
}
// ---- part "radiofreshoff": B46, a mod station stays silent in a fresh car whose radio is off. A car whose radio nobody
// has switched reads +0x200 = 1 with its radio off, and the 0.27 check played ours there. Fresh cars until one is in that
// state (+0x200 1, +0x3d8 0), our station tuned: no "plays on" line for 6 s. Then A on the car menu's radio row turns it
// on, ours is tuned again and must play, so the check isn't silent for another reason.
void selftestRadioFreshOff() {
    char d[400];
    const std::wstring dir = besideMe(L"radio-test");
    CreateDirectoryW(dir.c_str(), nullptr);
    writeTone(dir + L"\\1 low.wav", 220.f, 4.f), writeTone(dir + L"\\2 mid.wav", 440.f, 4.f), writeTone(dir + L"\\3 high.wav", 880.f, 4.f);
    const uint32_t ours = radioStationAdd("radio_vicehook_test", "ViceHook Test FM", dir.c_str());
    menuPress("radiofreshoff-connect", "CONNECT");
    int n = 0;
    const uint8_t* impl = static_cast<const uint8_t*>(patternFind("48 8B 05 ? ? ? ? 8B 80 64 09 00 00 C3", &n));
    auto radioOf = reinterpret_cast<uint8_t* (*)(uint8_t*)>(patternFind("56 48 83 EC 20 48 89 CE 8B 89 A0 0F 00 00 48 8B 96 A8 0F 00 00 E8", &n));
    uint8_t* mgr = impl ? *reinterpret_cast<uint8_t* const*>(impl + 7 + *reinterpret_cast<const int32_t*>(impl + 3)) : nullptr;
    auto fresh = [&] {  // the B46 state: +0x200 1 with +0x3d8 0
        uint8_t* r = mgr && radioOf ? radioOf(mgr) : nullptr;
        uint32_t state = 0;
        uint8_t playing = 1;
        return r && memRead(r + 0x200, &state, 4) && memRead(r + 0x3d8, &playing, 1) && state == 1 && playing == 0;
    };
    const uint64_t models[3] = {0x81BDC927EE9C8D03ull, 0x8DB3B5E206EACA67ull, 0x0BF60E4074345147ull};  // bison, emperor, picador
    Vehicle v{};
    bool found = false;
    char where[160] = "";
    for (int c = 0; c < 3 && !found; c++) {
        if (v.valid()) {  // out of the last one, which goes
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE);
            WAIT(500);
            ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
            v = Vehicle{};
        }
        seatInCar(v, models[c]);  // outdoors: the save can start in the loft (b46b-cd2fc86 boot 1 tuned with no car)
        for (int i = 0; i < 50 && !(mgr && radioOf && radioOf(mgr)); i++) WAIT(100);
        WAIT(2000);
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
        snprintf(where, sizeof(where), "car %d: in a car %d at %.0f %.0f %.0f, fresh-off %d", c, PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE),
                 at.x, at.y, at.z, fresh());
        stInfo("B46 freshoff", where);
        found = PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE) && at.z < 50.f && fresh();
    }
    if (!found) {
        radioStationRemove(ours);
        if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
        return check("B46: a fresh car outdoors with its radio off (+0x200 1, +0x3d8 0)", false, where);
    }
    menuHeld(1500);
    shot("freshoff-before", "frame", [] { menuHeld(16); });  // the row: OFF
    const int plays0 = logCount("plays on 0x5CF9AF69");
    const bool offBefore = fresh();  // a car can switch its radio on by itself a moment after the seat: off right before
    const BOOL tuned = radioStationTune(ours);
    WAIT(6000);
    const int plays1 = logCount("plays on 0x5CF9AF69");
    const bool offAfter = fresh();
    shot("freshoff-after", "frame", [] { menuHeld(16); });  // the row: still OFF
    snprintf(d, sizeof(d), "off right before %d and 6 s after %d; tuned %d to 0x%08X; 'plays on' lines %d -> %d over 6 s", offBefore, offAfter,
             tuned, radioStationNow(), plays0, plays1);
    check("B46: tuned into a fresh car with its radio off, a mod station stays silent",
          offBefore && offAfter && tuned && radioStationNow() == ours && plays1 == plays0, d);
    auto on = [&] {
        uint8_t* r = mgr && radioOf ? radioOf(mgr) : nullptr;
        uint8_t playing = 0;
        return r && memRead(r + 0x3d8, &playing, 1) && playing == 1;
    };
    int presses = 0;  // from a fresh car's state the first A can leave it off (emperor, b46a-7a853d0): again until on
    for (; presses < 3 && !on(); presses++) {
        char name[32];
        snprintf(name, sizeof(name), "freshoff-a%d", presses + 1);
        menuHeld(1500);
        menuPress(name, "A 120");
        menuHeld(2500);
    }
    shot("freshoff-on", "frame", [] { menuHeld(16); });  // the row: TURN OFF, the radio on
    // A on the row turns the radio on at the station it shows, not ours (b46c-040653b): ours tuned again, now on
    const BOOL again = radioStationTune(ours);
    WAIT(5000);
    const int plays2 = logCount("plays on 0x5CF9AF69");
    snprintf(d, sizeof(d), "after %d A, on %d; tuned again %d: the station 0x%08X; 'plays on' lines %d -> %d", presses, on(), again,
             radioStationNow(), plays1, plays2);
    check("B46: switched on from the car's menu, it plays", plays2 > plays1, d);
    radioStationTune(0);
    radioStationRemove(ours);
    if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
}
// ---- part "radiotune2": B13, radioStationTune after its in-place fix. Tuned three times in a row (ours, the stock
// Symphony FM, ours) then back with 0, nothing may be left half-swapped: the car's own station back. Then the radio
// switched off from the car's menu and tuned while off, on again, and back with 0. The car's own request count is logged
// (a car with none must make radioStationTune say FALSE, not crash). No crash is the first check: the part ends.
void selftestRadioTune2() {
    char d[400];
    const std::wstring dir = besideMe(L"radio-test");
    CreateDirectoryW(dir.c_str(), nullptr);
    writeTone(dir + L"\\1 low.wav", 220.f, 4.f), writeTone(dir + L"\\2 mid.wav", 440.f, 4.f), writeTone(dir + L"\\3 high.wav", 880.f, 4.f);
    const uint32_t ours = radioStationAdd("radio_vicehook_test", "ViceHook Test FM", dir.c_str()), stock = 0x52D5C2C4u;
    menuPress("radiotune2-connect", "CONNECT");
    Vehicle v{};
    seatInCar(v);
    if (!PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE)) return check("B13: in a car", false, "not seated");
    int n = 0;
    const uint8_t* impl = static_cast<const uint8_t*>(patternFind("48 8B 05 ? ? ? ? 8B 80 64 09 00 00 C3", &n));
    auto radioOf = reinterpret_cast<uint8_t* (*)(uint8_t*)>(patternFind("56 48 83 EC 20 48 89 CE 8B 89 A0 0F 00 00 48 8B 96 A8 0F 00 00 E8", &n));
    uint8_t* mgr = impl ? *reinterpret_cast<uint8_t* const*>(impl + 7 + *reinterpret_cast<const int32_t*>(impl + 3)) : nullptr;
    auto requests = [&] {
        uint8_t* r = mgr && radioOf ? radioOf(mgr) : nullptr;
        uint32_t c = 0;
        return r && memRead(r + 0x294, &c, 4) ? static_cast<int>(c) : -1;
    };
    const uint32_t own = radioStationNow();
    // three tunes in a row, then 0
    uint32_t seen[3];
    BOOL ok[3];
    const uint32_t to[3] = {ours, stock, ours};
    for (int i = 0; i < 3; i++) ok[i] = radioStationTune(to[i]), WAIT(3000), seen[i] = radioStationNow();
    const BOOL zero = radioStationTune(0);
    WAIT(3000);
    const uint32_t back = radioStationNow();
    snprintf(d, sizeof(d), "own 0x%08X, requests %d; tunes %d %d %d -> 0x%08X 0x%08X 0x%08X; 0 -> %d, then 0x%08X", own, requests(),
             ok[0], ok[1], ok[2], seen[0], seen[1], seen[2], zero, back);
    check("B13: three tunes in a row land, and 0 gives the car its own station back", ok[0] && ok[1] && ok[2] && seen[0] == ours &&
          seen[1] == stock && seen[2] == ours && back == own, d);
    // the radio off from the car's menu, a tune while off, on again, then 0
    menuHeld(1500);
    menuPress("radiotune2-off", "A 120");
    menuHeld(500);
    WAIT(2000);
    const BOOL offTune = radioStationTune(ours);
    WAIT(3000);
    const uint32_t whileOff = radioStationNow();
    menuHeld(1500);
    menuPress("radiotune2-on", "A 120");
    menuHeld(500);
    WAIT(3000);
    const uint32_t onAgain = radioStationNow();
    const BOOL zero2 = radioStationTune(0);
    WAIT(3000);
    snprintf(d, sizeof(d), "requests %d; tune while off %d -> 0x%08X; on again 0x%08X; 0 -> %d, then 0x%08X; no crash", requests(),
             offTune, whileOff, onAgain, zero2, radioStationNow());
    check("B13: the radio switched off and on from the car's menu around a tune: no crash", true, d);
    radioStationRemove(ours);
    if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
}

// ---- part "luakept": what a Lua mod set stays in the game over a save of its files, a good one or a bad one. Run with ViceLua.asi beside (-Asi, no ViceMenu)
// and scripts\vh-kept (tests/luamods) in -Extra. The part writes scripts\vh-kept\stage.lua and the host reloads the mod. Stage 1: the first load that sets the eight
// things (a label, a weapon stat, a wheel item, the camera view, a bone, an item key, its price, a shop item). Stages 2 and 3: good saves. Stage 4 sets all eight and then
// fails, so stage 3's must be back. With no stage.lua the mod sets nothing, and all eight must read as the game's own again: the control. Every reading asks the
// game. The bone is read by counting ViceHook's bone slots (tests/bonecount.h): spare peds take 448 of the 512 first, then 63 free is one turn on, 64 free is none. How the arm
// looks is not judged. Anything that isn't as it must be before the first good save, a counter that doesn't show the part's own turn, a save that
// never reached the mod or that the mod says was refused, and a bone the player no longer has are SETUP, not FAIL. 33 checks, and only
// 33 PASS with no SETUP line is a pass.
namespace kept {
constexpr uint32_t kStat = 0x298D4E30u, kItem = 0xB54F0001u, kShop = 0x15812A9Bu, kShopItem = 0xF591E1D5u, kShopCat = 0x11A918CAu;
constexpr const char* kNames[8] = {"label", "weapon stat", "wheel item", "camera view", "bone", "item key", "price", "shop item"};
// is: as the stage set it (or, for stage 0, as the game has it). boneRead: the counter's bones and the spare peds' are all still there; if not, is[4] means nothing.
struct Now { bool is[8]; std::string said[8]; bool boneRead; };
std::string g_label;           // the game's own text
float g_stat = 0;              // the game's own stat
std::vector<int> g_boneTags;   // the 64 bones the counter uses, without the forearm
struct Spare { Entity ped; std::vector<VhBonePose> bones; };
std::vector<Spare> g_spares;   // the peds that take the other slots, with a move of 0, 0, 0 on each bone
size_t g_at = 0;
std::wstring file(const wchar_t* name) { return besideMe(L"scripts\\vh-kept\\") + name; }
std::string label() {
    char text[256] = "";
    textLabelGet(kSettingsLabel, text, sizeof(text));
    return text;
}
bool viewIs(int want) {
    int v = cameraViewMode();
    for (int i = 0; i < 360 && v != want; i++) pump(17), v = cameraViewMode();
    return v == want;
}
// How many of TAGS take a turn of 0, 0, 0 now, each given back at once. It never touches the forearm, so the mod's own turn stays on for the next save.
template <class Tags>
std::vector<int> freeBones(const Tags& tags) {
    return bonecount::taken(tags, [](int tag) { return pedBoneRotationSet(me(), tag, 0.f, 0.f, 0.f) != FALSE; },
                            [](int tag) { pedBoneRotationClear(me(), tag); });
}
int freeSlots() { return static_cast<int>(freeBones(g_boneTags).size()); }
// Sets the spare peds' bones, once more for the ones that have them: how many slots they hold. Fewer than before when one of the peds is gone.
int sparesHold() {
    int n = 0;
    for (Spare& s : g_spares) n += std::max(0, pedBonesSet(s.ped, s.bones.data(), static_cast<int>(s.bones.size()), sizeof(VhBonePose)));
    return n;
}
// Makes the spare peds and takes kFill slots with their bones. How many were taken.
int sparesMake() {
    const SpawnModel* m = findModel("a_f_m_aa_corporate_formal_mixed_high_00");
    int left = bonecount::kFill;
    for (int i = 0; m && left > 0 && i < 8; i++) {
        Spare s;
        s.ped = spawnModel(SPAWN_PED, *m);
        if (!s.ped.valid()) break;
        pump(2500);
        for (const int tag : limitspart::tagsOf(s.ped))
            if (tag && left > 0) s.bones.push_back(limitspart::entry(tag, VH_BONE_TRANSFORM)), left--;
        g_spares.push_back(std::move(s));
    }
    return sparesHold();
}
void sparesGone() {
    for (Spare& s : g_spares) pedBoneTransformClear(s.ped, 0), ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&s.ped));
    g_spares.clear();
}
// The counter's bones the player no longer has: a turn on one is refused as well, and that is no slot left on.
int bonesGone() {
    int n = 0;
    for (const int tag : g_boneTags) n += PED::GET_PED_BONE_INDEX(me(), tag) < 0;
    return n;
}
Now read(int stage) {
    Now n;
    char d[200];
    pump(1500);
    const std::string text = label();
    n.is[0] = text == (stage ? "KEPT " + std::to_string(stage) : g_label), n.said[0] = "the label reads \"" + text + "\"";
    float v = -1;
    const BOOL got = weaponStatGet(kStat, "accuracy_spread", &v);
    const float want = g_stat + 0.5f * stage;
    snprintf(d, sizeof(d), "read %d, %.3f, want %.3f", got, v, want);
    n.is[1] = got && fabsf(v - want) < 0.01f, n.said[1] = d;
    BOOL bat = wheelItemHas(kWheelBat);
    for (int i = 0; i < 50 && (bat != FALSE) != (stage != 0); i++) pump(100), bat = wheelItemHas(kWheelBat);
    n.is[2] = (bat != FALSE) == (stage != 0), n.said[2] = "the bat in the wheel " + std::to_string(bat);
    n.is[3] = viewIs(stage ? 2 : 0), n.said[3] = "the view reads " + std::to_string(cameraViewMode());
    const int gone = bonesGone(), spare = sparesHold(), slots = freeSlots(), wantSlots = bonecount::kSlots - (stage ? 1 : 0);
    snprintf(d, sizeof(d), "%d bone slots free, want %d; %d of the counter's bones gone; the spare peds hold %d; the elbow at %.1f (not judged)", slots, wantSlots, gone, spare, elbowAngle());
    n.boneRead = gone == 0 && spare == bonecount::kFill, n.is[4] = slots == wantSlots, n.said[4] = d;
    const BOOL item = itemInfoHas(kItem), price = itemPriceHas(kItem);
    n.is[5] = (item != FALSE) == (stage != 0), n.said[5] = "the game finds the item " + std::to_string(item);
    n.is[6] = (price != FALSE) == (stage != 0), n.said[6] = "the game finds its price " + std::to_string(price);
    const int offered = counterOffers(kShopItem, kShopCat), own = counterOffers(0x01B42DD9, 0x5E35092A);
    n.is[7] = offered == (stage ? 1 : 0) && own == 1;
    n.said[7] = "offered " + std::to_string(offered) + ", the counter's own item " + std::to_string(own);
    return n;
}
// Writes stage.lua in one step (the host looks every half second) and waits until the mod ran with it. False: said as SETUP. For stages 1 to 4 the mod's
// own answers must hold no false and no nil: a call that was refused leaves the stage before in place, and that must not pass for this one.
bool save(int stage, uint32_t clone) {
    char d[400];
    const std::string failed = "vh-kept: the edited files did not load";
    const auto count = [&] {
        const std::string log = logSinceLoad(true);
        int n = 0;
        for (size_t at = log.find(failed); at != std::string::npos; at = log.find(failed, at + 1)) n++;
        return n;
    };
    const int before = count();
    bool wrote = false;
    if (!stage) {
        wrote = DeleteFileW(file(L"stage.lua").c_str()) != 0;
    } else if (FILE* f = _wfopen(file(L"stage.tmp").c_str(), L"wb")) {
        const int put = fprintf(f, "return {stage = %d, item = 0x%08X, like = 0x%08X, stat = %.3f, bone_z = %.0f, fail = %s}\n", stage, kItem, clone,
                                g_stat + 0.5f * stage, 80.f, stage == 4 ? "true" : "false");
        wrote = fclose(f) == 0 && put > 0 &&
                MoveFileExW(file(L"stage.tmp").c_str(), file(L"stage.lua").c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    std::string said = "nothing";
    const std::string want = "stage " + std::to_string(stage) + ":";
    bool ran = false;
    for (const ULONGLONG end = GetTickCount64() + 15000; wrote && !ran && GetTickCount64() < end;)
        if (luaEvent("vhkept.ran", &g_at, 1000, &said)) ran = said.rfind(want, 0) == 0;
    bool asMeant = false;  // the failing save has to fail, and the others must not
    for (int i = 0; ran && i < 30 && !asMeant; i++) {
        pump(100);
        asMeant = (count() > before) == (stage == 4);
    }
    snprintf(d, sizeof(d), "stage %d: written %d, the mod ran with it %d, loaded or failed as meant %d; the mod said: %s", stage, wrote, ran, asMeant, said.c_str());
    stInfo("luakept save", d);
    const bool took = !stage || (said.find(" false") == std::string::npos && said.find(" nil") == std::string::npos);
    if (ran && asMeant && took) return true;
    stInfo("luakept SETUP", ran && asMeant ? "a call of the mod was refused in that save: nothing after it was tested"
                                           : "that save never reached the mod as meant: nothing after it was tested");
    return false;
}
void checks(const char* when, const Now& n) {
    for (int i = 0; i < 8; i++) {
        if (i == 4 && !n.boneRead)
            stInfo("luakept SETUP", (std::string("the bone ") + when + " was not tested, bones the counter needs are gone: " + n.said[i]).c_str());
        else
            check((std::string("lua kept: ") + when + ": the " + kNames[i]).c_str(), n.is[i], n.said[i].c_str());
    }
}
// The eight at once as one line, for SETUP; true when all are as they must be.
bool all(const Now& n, std::string* bad) {
    for (int i = 0; i < 8; i++)
        if (!n.is[i]) *bad += std::string(bad->empty() ? "" : "; ") + kNames[i] + ": " + n.said[i];
    return bad->empty();
}
void run() {
    const auto setup = [](const std::string& why) { stInfo("luakept SETUP", (why + ": nothing was tested").c_str()); };
    if (!GetModuleHandleW(L"ViceLua.asi") || GetModuleHandleW(L"ViceMenu.asi")) return setup("it needs ViceLua.asi and no ViceMenu.asi");
    if (GetFileAttributesW(file(L"main.lua").c_str()) == INVALID_FILE_ATTRIBUTES) return setup("scripts\\vh-kept isn't in the mods folder");
    for (const char* f : {"textLabelSet", "weaponStatSet", "wheelItemAdd", "cameraViewMode", "pedBoneRotationSet", "itemInfoAdd", "itemPriceAdd", "shopItemAdd", "pedBonesSet"})
        if (getHookFeature(f) != 1) return setup(std::string(f) + " isn't known on this build");
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE);
    pump(1000);
    // the game's own readings, and that each can be read at all
    g_label = label();
    if (g_label.empty() || g_label.rfind("KEPT", 0) == 0) return setup("the label reads \"" + g_label + "\"");
    if (!weaponStatGet(kStat, "accuracy_spread", &g_stat)) return setup("the weapon stat can't be read");
    const uint32_t clone = priceLike();
    if (!clone || !itemInfoHas(clone)) return setup("no worn item with a price to copy");
    cameraViewModeSet(2);
    const bool first = viewIs(2);
    cameraViewModeSet(-1);
    const bool third = viewIs(0);
    if (!first || !third) return setup("the camera view didn't go to 2 and back to 0 for the part itself");
    // the bone counter: 64 slots free, one fewer with the part's own turn on, 64 again when it is given back
    if (const int spare = sparesMake(); spare != bonecount::kFill)
        return setup("the spare peds took " + std::to_string(spare) + " of " + std::to_string(bonecount::kFill) + " bone slots, so the counter can't be used");
    g_boneTags = freeBones(bonecount::kTags);
    const int empty = static_cast<int>(g_boneTags.size());
    if (empty != bonecount::kSlots)
        return setup("only " + std::to_string(empty) + " of the last 64 bone slots could be taken, so another turn is on or the player lacks bones");
    const BOOL own = pedBoneRotationSet(me(), kForearm, 0.f, 0.f, 80.f);
    const int with = freeSlots();
    pedBoneRotationClear(me(), kForearm);
    const int after = freeSlots();
    char d[160];
    snprintf(d, sizeof(d), "%d slots free, %d with the part's own turn on (set %d), %d when it is given back", empty, with, own, after);
    stInfo("luakept bone counter", d);
    if (!own || with != empty - 1 || after != empty) return setup(std::string("the bone counter doesn't show the part's own turn: ") + d);
    std::string bad;
    const Now start = read(0);
    stInfo("luakept bone at the start", start.said[4].c_str());
    if (!start.boneRead || !all(start, &bad)) return setup("before the mod set anything, " + bad);

    if (!save(1, clone)) return;
    const Now one = read(1);
    if (!one.boneRead || !all(one, &bad)) return setup("after the first load that sets them, " + bad);
    if (!save(2, clone)) return;
    checks("after a good save", read(2));
    if (!save(3, clone)) return;
    checks("after a second good save", read(3));
    if (!save(4, clone)) return;
    checks("after a save that fails, the second save's", read(3));
    const std::string log = logSinceLoad(true);
    const size_t line = log.find("could not be set again");
    check("lua kept: ViceHook.log has no \"could not be set again\"", line == std::string::npos,
          line == std::string::npos ? "none" : log.substr(line > 60 ? line - 60 : 0, 120).c_str());
    if (!save(0, clone)) return;
    checks("the control, a save that sets nothing gives back the game's", read(0));
}
}  // namespace kept
void selftestLuaKept() {
    DeleteFileW(kept::file(L"stage.lua").c_str());  // an earlier run's
    eventSubscribe(g_module, "vhkept.ran", [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    pump(2000);
    kept::g_at = g_luaEvents.size();
    kept::run();
    kept::sparesGone();
    DeleteFileW(kept::file(L"stage.lua").c_str());
    DeleteFileW(kept::file(L"stage.tmp").c_str());
}

// ---- part "luaradio": L2, a Lua mod's own radio station (vh.radio). Run with ViceLua.asi beside (-Asi, no ViceMenu) and
// scripts\vh-radio (tests/luamods) in the mods folder. The part writes one tone into the mod's music folder, seats the
// player and tunes the car to a stock station and back itself (the control). Then the mod adds, tunes and removes its
// station, with a good save and a failing save of the mod between. What the game answers is read here, not by the mod.
void selftestLuaRadio() {
    char d[500];
    const auto setup = [](const std::string& why) { stInfo("luaradio SETUP", (why + ": nothing after this was tested").c_str()); };
    const std::wstring dir = besideMe(L"scripts\\vh-radio\\");
    const std::wstring stageFile = dir + L"stage.lua", stageTmp = dir + L"stage.tmp", music = dir + L"music", tone = music + L"\\tone.wav";
    if (!GetModuleHandleW(L"ViceLua.asi") || GetModuleHandleW(L"ViceMenu.asi")) return setup("it needs ViceLua.asi and no ViceMenu.asi");
    if (GetFileAttributesW((dir + L"main.lua").c_str()) == INVALID_FILE_ATTRIBUTES) return setup("scripts\\vh-radio isn't in the mods folder");
    if (GetFileAttributesW(stageFile.c_str()) != INVALID_FILE_ATTRIBUTES) return setup("an old stage.lua is in scripts\\vh-radio");
    if (getHookFeature("radioStationAdd") != 1) return setup("this ViceHook has no radio stations on this game build");
    CreateDirectoryW(music.c_str(), nullptr);
    writeTone(tone, 440.f, 4.f);
    if (GetFileAttributesW(tone.c_str()) == INVALID_FILE_ATTRIBUTES) return setup("the tone could not be written");
    for (const char* ev : {"vhradio.check", "vhradio.ready", "vhradio.ran"})
        eventSubscribe(g_module, ev, [](const char* name, const char* json, void*) { g_luaEvents.push_back({name, jsonText(json)}); }, nullptr);
    size_t at = g_luaEvents.size();
    Vehicle v{};
    const auto clean = [&] {
        DeleteFileW(stageTmp.c_str()), DeleteFileW(stageFile.c_str()), DeleteFileW(tone.c_str()), RemoveDirectoryW(music.c_str());
        if (v.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&v));
    };
    // The mod does EVENT and its checks are taken over; false when it never answered.
    const auto ask = [&](const char* event, uint32_t* station = nullptr) {
        size_t i = at = g_luaEvents.size();
        eventEmit(event, "{}");
        std::string said;
        const bool ready = luaEvent("vhradio.ready", &at, 15000, &said);
        for (; i < g_luaEvents.size(); i++) {
            const auto [name, text] = g_luaEvents[i];
            const size_t x = text.find('\t'), y = text.find('\t', x == std::string::npos ? 0 : x + 1);
            if (name != "vhradio.check" || x == std::string::npos || y == std::string::npos) continue;
            check(text.substr(x + 1, y - x - 1).c_str(), text.substr(0, x) == "1", text.substr(y + 1).c_str());
        }
        if (station) *station = static_cast<uint32_t>(strtoul(said.c_str(), nullptr, 10));
        if (!ready) check((std::string("L2 lua radio: the mod answers ") + event).c_str(), false, "no vhradio.ready in 15 s");
        return ready;
    };
    // Saves stage.lua in one step and waits until the mod ran with it, and loaded or failed as meant.
    const char* failed = "Lua mod vh-radio: the edited files did not load";
    const auto save = [&](int stage) {
        const int before = logCount(failed);
        at = g_luaEvents.size();
        bool wrote = false, ran = false;
        if (FILE* f = _wfopen(stageTmp.c_str(), L"wb")) {
            const int put = fprintf(f, "return {stage = %d}\n", stage);
            wrote = fclose(f) == 0 && put > 0 && MoveFileExW(stageTmp.c_str(), stageFile.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
        std::string said = "nothing";
        const std::string want = "stage " + std::to_string(stage) + ":";
        for (const ULONGLONG end = GetTickCount64() + 15000; wrote && !ran && GetTickCount64() < end;)
            if (luaEvent("vhradio.ran", &at, 1000, &said)) ran = said.rfind(want, 0) == 0;
        WAIT(3000);  // the car's radio follows a tune within that
        const bool didFail = logCount(failed) > before;
        snprintf(d, sizeof(d), "stage %d: written %d, the mod ran with it %d, the load failed %d; the mod said: %s", stage, wrote, ran, didFail, said.c_str());
        stInfo("luaradio save", d);
        return ran && didFail == (stage == 2);
    };
    const auto count = [] { return static_cast<int>(AUDIO::GET_NUM_UNLOCKED_RADIO_STATIONS()); };

    seatInCar(v);
    if (!PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE)) return clean(), setup("the player isn't in a car");
    // the control: the same car tuned by this plugin to Symphony FM and back, with no Lua
    const uint32_t own = radioStationNow(), stock = 0x52D5C2C4u;
    const BOOL there = radioStationTune(stock);
    WAIT(3000);
    const uint32_t onStock = radioStationNow();
    radioStationTune(0);
    WAIT(3000);
    const uint32_t backOwn = radioStationNow();
    const int before = count();
    snprintf(d, sizeof(d), "the car's own station 0x%08X; tuned to Symphony FM %d -> 0x%08X; back 0x%08X; %d stations", own, there, onStock, backOwn, before);
    stInfo("luaradio control", d);
    if (!own || !there || onStock != stock || backOwn != own) return clean(), setup("this car can't be tuned and given back without Lua");

    uint32_t ours = 0;
    if (!ask("vhradio.start", &ours) || !ours) return clean();
    char tracks[120], plays[60];
    snprintf(tracks, sizeof(tracks), "(0x%08X) \"ViceHook Lua FM\", 1 tracks", ours);
    snprintf(plays, sizeof(plays), "plays on 0x%08X", ours);
    WAIT(3000);
    const uint32_t now1 = radioStationNow();
    WAIT(4000);
    const uint32_t now2 = radioStationNow();
    snprintf(d, sizeof(d), "the mod's 0x%08X; %d stations (was %d); log lines with one track %d", ours, count(), before, logCount(tracks));
    check("L2 lua radio: the game has one station more, with the tone of the mod's folder", count() == before + 1 && logCount(tracks) == 1, d);
    snprintf(d, sizeof(d), "0x%08X, then 0x%08X 4 s later; the car's own 0x%08X", now1, now2, own);
    check("L2 lua radio: the car is on the mod's station and stays there", now1 == ours && now2 == ours, d);
    ask("vhradio.now");
    snprintf(d, sizeof(d), "'%s' lines: %d (0 is right while the car's radio is off)", plays, logCount(plays));
    stInfo("luaradio music", d);

    if (!save(1)) return clean(), setup("the good save never reached the mod as meant");
    snprintf(d, sizeof(d), "%d stations (was %d without the mod's); added %d times; the car is on 0x%08X, its own 0x%08X", count(), before, logCount(tracks), radioStationNow(), own);
    check("L2 lua radio: after a good save the station is there once and the car has its own back",
          count() == before + 1 && logCount(tracks) == 2 && radioStationNow() == own, d);
    if (!ask("vhradio.tune")) return clean();
    WAIT(3000);
    const uint32_t tuned = radioStationNow();
    snprintf(d, sizeof(d), "the car is on 0x%08X, the mod's 0x%08X", tuned, ours);
    check("L2 lua radio: the car is on the mod's station again", tuned == ours, d);

    if (!save(2)) return clean(), setup("the failing save never reached the mod as meant");
    snprintf(d, sizeof(d), "%d stations (was %d without the mod's); added %d times; the car is on 0x%08X, the mod's 0x%08X", count(), before, logCount(tracks), radioStationNow(), ours);
    check("L2 lua radio: after a save that fails the station is back and the car still on it",
          count() == before + 1 && logCount(tracks) == 4 && radioStationNow() == ours, d);
    ask("vhradio.now");

    ask("vhradio.remove");
    WAIT(3000);
    snprintf(d, sizeof(d), "%d stations (was %d); the car is on 0x%08X, its own 0x%08X", count(), before, radioStationNow(), own);
    check("L2 lua radio: removed, the station is gone and the car has its own back", count() == before && radioStationNow() == own, d);
    clean();
}

// ---- part "padhold": B77, blockGamePad: the right stick, LB, RS, LB with RS, and the right trigger, each pushed through
// the control pipe three times: A with nothing held, B while this plugin holds it from the game every frame, C with
// nothing held again. A and C have to move the game and B must not, while getPadState shows the press in B. A press that
// could not test it says SETUP and not FAIL: no answer on the pipe within a second, the layer never read it, the pad was in
// use before it, the game did not move in A or C, or B's car does not drive with nothing held either. Each gets one more
// try. B that moves the game twice, or once with nothing else wrong, is a FAIL. So is a hold that is still on before C.
namespace padhold {
uint32_t g_hold;  // what is held each frame now
struct Step {
    float got;         // what the game did
    bool seen;         // getPadState showed the press
    bool answered;     // the pipe said it pressed
    bool clash;        // the pad was in use before the press
    int reads;         // how often the layer read the pad during it (-1: the log has no count for it)
    std::string miss;  // why this press could not test anything (empty: it could)
};
struct Press {
    const char* tag;                       // its pipe answers' file names start with this
    const char* line;                      // the pipe line
    uint32_t mask;                         // what it presses, and what B holds
    int ms;                                // how long it is down
    float moves, still;                    // the game moved over the first, stood still under the second
    const char* unit;
    std::function<std::string()> before;   // sets the press up, and gives what is missing for it
    std::function<float(int)> measure;     // each frame with the milliseconds since the press: what the game did
    std::function<void()> after;
    // after a B that stood still: the same press again with nothing held, and why B proves nothing (empty: it does)
    std::function<std::string(const std::string&)> prove;
};
void tick() {
    if (g_hold) blockGamePad(g_module, "vhtest", g_hold);
    WAIT(0);
}
void idle(int ms) {
    for (const ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end;) tick();
}
bool down(uint32_t mask) {
    VhPad p{};
    if (!getPadState(&p)) return false;
    if (mask & VH_PADMASK_RIGHT_STICK && abs(p.thumbRX) < 20000) return false;
    if (mask & VH_PADMASK_RT && p.rightTrigger < 200) return false;
    return (p.buttons & mask & 0xFFFF) == (mask & 0xFFFF);
}
// Any of MASK in use, a light touch too: the stick past a resting pad's drift, the trigger past XInput's own limit.
bool touched(uint32_t mask) {
    VhPad p{};
    if (!getPadState(&p)) return false;
    return (mask & VH_PADMASK_RIGHT_STICK && (abs(p.thumbRX) > 8000 || abs(p.thumbRY) > 8000)) ||
           (mask & VH_PADMASK_RT && p.rightTrigger > XINPUT_GAMEPAD_TRIGGER_THRESHOLD) || (p.buttons & mask & 0xFFFF);
}
// ViceHook.log from FROM on, and its size: a live game's log can pass readFileText's 1 MB.
std::string logFrom(long long from, long long* size) {
    char path[MAX_PATH * 3] = "";
    getLogPath(path, sizeof(path));
    std::string text;
    if (FILE* f = fopen(path, "rb")) {
        _fseeki64(f, 0, SEEK_END);
        *size = _ftelli64(f);
        if (from < *size) {
            _fseeki64(f, from, SEEK_SET);
            text.resize(static_cast<size_t>(*size - from));
            text.resize(fread(text.data(), 1, text.size(), f));
        }
        fclose(f);
    }
    return text;
}
long long logSize() {
    long long size = 0;
    logFrom(LLONG_MAX, &size);
    return size;
}
// The reads the last "pad press over" line after FROM counts, XInput and SDL together (-1: no such line).
int readsAfter(long long from) {
    long long size = 0;
    const std::string log = logFrom(from, &size);
    const size_t at = log.rfind("pad press over: ");
    int x = 0, s = 0;
    if (at == std::string::npos ||
        sscanf_s(log.c_str() + at, "pad press over: the layer read XInput slot 0 %d times and SDL buttons %d times", &x, &s) != 2) return -1;
    return x + s;
}
void setup(const char* what, const char* detail) {
    char b[1400];
    snprintf(b, sizeof(b), "selftest SETUP: %s (%s)", what, detail);
    logLine(b);
}
// One press with HELD kept from the game (0: nothing).
Step press(const Press& p, const std::string& name, uint32_t held) {
    Step s{};
    s.miss = p.before ? p.before() : "";
    if (!s.miss.empty()) {
        stInfo(name.c_str(), s.miss.c_str());
        return s;
    }
    g_hold = held;
    idle(500);
    s.clash = touched(p.mask);
    const long long from = logSize();
    const ULONGLONG asked = GetTickCount64();
    const std::string r = pipeAsk(name.c_str(), p.line, tick);
    s.answered = r.find("pad: pressed for") != std::string::npos;
    const ULONGLONG t0 = GetTickCount64();
    const int took = static_cast<int>(t0 - asked);
    // the answer comes some 100 ms after the press starts, so the last 400 ms are left out
    while (s.answered && GetTickCount64() - t0 < static_cast<ULONGLONG>(p.ms - 400)) {
        s.seen |= down(p.mask);
        s.got = p.measure(static_cast<int>(GetTickCount64() - t0));
        tick();
    }
    idle(1500);  // held until the press is over, as a menu would
    g_hold = 0;
    s.reads = readsAfter(from);
    if (s.clash) s.miss = "the pad was in use before the press";
    else if (!s.answered) s.miss = "no answer from the pipe that it pressed";
    else if (took > 1000) s.miss = "the answer came late, so the press may have been over";
    else if (s.reads < 0) s.miss = "the log has no read count for the press";
    else if (!s.reads) s.miss = "the layer never read the press";
    else if (!held && s.got <= p.moves) s.miss = "the press did not move the game with nothing held";
    char d[600];
    snprintf(d, sizeof(d), "\"%s\" with mask %05X held: the game %.2f %s, getPadState saw it %d, the layer read it %d times, answer after %d ms %s%s%s",
             p.line, held, s.got, p.unit, s.seen, s.reads, took, r.substr(0, 120).c_str(), s.miss.empty() ? "" : "; ", s.miss.c_str());
    stInfo(name.c_str(), d);
    idle(700);
    if (held && p.prove && s.miss.empty() && s.got < p.still) s.miss = p.prove(name + "-same");
    if (p.after) p.after();
    return s;
}
// The three presses of P and their check: true when it passed. A press that could not test it is tried once more. In B the
// game moving is the leak this looks for: with no miss it is a FAIL at once, and twice is a FAIL whatever was missing.
bool triple(const char* what, const Press& p) {
    Step s[3];
    std::string holds;
    int leaks = 0;  // the presses in B that moved the game
    for (int i = 0; i < 3; i++) {
        const std::string name = std::string(p.tag) + "-" + "abc"[i];
        if (i == 2) {
            holds = pipeAsk((name + "-holds").c_str(), "pad HOLDS");
            stInfo((name + ": holds before it").c_str(), holds.c_str());
        }
        s[i] = press(p, name, i == 1 ? p.mask : 0);
        leaks += i == 1 && s[i].got >= p.still;
        if (!s[i].miss.empty()) {
            s[i] = press(p, name + "2", i == 1 ? p.mask : 0);
            leaks += i == 1 && s[i].got >= p.still;
        }
        if (i == 0 && !s[0].miss.empty()) return setup(what, ("A, twice: " + s[0].miss).c_str()), false;
    }
    char d[1100];
    snprintf(d, sizeof(d), "A %.2f, B held %.2f, C %.2f %s (moved is over %.1f, still under %.1f); getPadState saw it %d %d %d; read %d %d %d times; "
             "before C %s%s%s", s[0].got, s[1].got, s[2].got, p.unit, p.moves, p.still, s[0].seen, s[1].seen, s[2].seen, s[0].reads, s[1].reads,
             s[2].reads, holds.substr(0, 200).c_str(), s[1].miss.empty() ? "" : "; B's miss: ", s[1].miss.c_str());
    if (holds.find("pad holds are off") != std::string::npos) return setup(what, (std::string("the pad holds are turned off (pad FREE or [input] pad_holds=0): ") + d).c_str()), false;
    const bool stuck = holds.find("vhtest keeps") != std::string::npos;  // this part's own hold outlived its last call
    const bool held = s[1].got < p.still && s[1].seen;
    // B is judged first: when it could test the hold and the hold failed, a miss in C can't turn that into SETUP
    const bool leaked = leaks == 2 || (leaks && s[1].got >= p.still && s[1].miss.empty());
    if (!stuck && !leaked && leaks) return setup(what, (std::string("B moved once, with a setup miss: ") + d).c_str()), false;
    if (!stuck && !leaked && !s[1].miss.empty()) return setup(what, (std::string("B, twice: ") + d).c_str()), false;
    if (!stuck && held && !s[2].miss.empty()) return setup(what, ("C, twice: " + s[2].miss + ": " + d).c_str()), false;
    const bool ok = !stuck && held && s[2].got > p.moves;
    check(what, ok, d);
    return ok;
}
}  // namespace padhold
void selftestPadHold() {
    using namespace drive;
    namespace ph = padhold;
    if (lacks("blockGamePad")) return check("B77: blockGamePad", false, "this ViceHook.dll has no blockGamePad");
    char d[600], owner[64] = "";
    ph::g_hold = 0;
    pump(5000);
    std::string why;
    const bool ready = fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    Ped p = me();
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE), spot = vec(-2328.3533f, -5819.5137f, 1.24108f);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    const BOOL found = vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, at, reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE);
    const int menuOpen = inputOwnerTop(owner, sizeof(owner));
    const bool foot = PED::IS_PED_ON_FOOT(p);
    snprintf(d, sizeof(d), "fixture onfoot %s; at %.1f %.1f %.1f, on foot %d, road node %d, a menu open %d %s", ready ? "took" : why.c_str(),
             at.x, at.y, at.z, foot, found, menuOpen, owner);
    if (!found || !foot || menuOpen || flat(at, spot) >= 50.f) return ph::setup("B77: the place", d);
    stInfo("B77: the place", d);
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 back = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, back, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    pipeAsk("b77-connect", "pad CONNECT");
    pump(2000);

    // the right stick: how far the camera turns from where it was. GET_GAMEPLAY_CAM_ROT gives radians. The second measure
    // is the way from the camera to the player, which has no unit to get wrong.
    constexpr float kDeg = 57.29578f, kTurn = 6.2831853f;
    float turned = 0, pitched = 0, orbit = 0, look = 0, lastOrbit = 0;
    Vector3 first{}, last{};
    int ticks = 0, idleCam = 0, gameCam = 0;
    ph::Press stick{"b77-stick", "pad RX=1 3000", VH_PADMASK_RIGHT_STICK, 3000, 20.f, 2.f, "degrees"};
    stick.before = [&] { return turned = pitched = orbit = look = 0, ticks = idleCam = gameCam = 0, std::string(); };
    stick.measure = [&](int) {
        const Vector3 now = CAM::GET_GAMEPLAY_CAM_ROT(2), c = CAM::GET_GAMEPLAY_CAM_COORD();
        const Vector3 me1 = ENTITY::GET_ENTITY_COORDS(me(), FALSE);
        const float way = atan2f(me1.y - c.y, me1.x - c.x);
        if (ticks++) {
            turned += remainderf(now.z - last.z, kTurn), pitched += remainderf(now.x - last.x, kTurn);
            orbit += remainderf(way - lastOrbit, kTurn);
        } else first = now;
        last = now, lastOrbit = way;
        idleCam += CAM::IS_CINEMATIC_IDLE_CAM_RENDERING() != 0, gameCam += CAM::IS_GAMEPLAY_CAM_RENDERING() != 0;
        for (int pad = 0; pad < 3; pad++) {
            const float v = PAD::GET_CONTROL_NORMAL(pad, joaat("INPUT_LOOK_LR"));
            if (fabsf(v) > fabsf(look)) look = v;
        }
        return fabsf(turned) * kDeg;
    };
    stick.after = [&] {
        char s[400];
        snprintf(s, sizeof(s), "raw z %.4f to %.4f, raw x %.4f to %.4f; turned %.1f degrees, pitch %.1f, camera round the player %.1f; "
                 "INPUT_LOOK_LR at most %.2f; %d ticks, gameplay camera in %d, idle camera in %d", first.z, last.z, first.x, last.x,
                 turned * kDeg, pitched * kDeg, orbit * kDeg, look, ticks, gameCam, idleCam);
        stInfo("b77-stick: camera", s);
    };
    ph::triple("B77: the right stick held from the game: the camera stands still, and getPadState sees the stick", stick);

    // LB, RS and both: the controls the game has down with them that it hasn't without. INPUT_SCRIPT_LB and
    // INPUT_SCRIPT_RS are the ones the game's scripts ask for these two buttons.
    static const char* const kControls[] = {"INPUT_SCRIPT_LB", "INPUT_SCRIPT_RS", "INPUT_PHONE", "INPUT_LOOK_BEHIND", "INPUT_OPEN_WHEEL_MENU",
                                            "INPUT_SPECIAL_ABILITY"};
    const auto controls = [&] {
        int bits = 0;
        for (int c = 0; c < 6; c++)
            for (int pad = 0; pad < 3; pad++) bits |= PAD::IS_CONTROL_PRESSED(pad, joaat(kControls[c])) ? 1 << c : 0;
        return bits;
    };
    int before = 0, during = 0, closes = 0;
    const auto buttons = [&](const char* tag, const char* line, uint32_t mask) {
        ph::Press b{tag, line, mask, 1500, 0.5f, 0.5f, "controls"};
        b.before = [&] { return ph::idle(500), before = controls(), during = 0, std::string(); };
        b.measure = [&](int) {
            during |= controls() & ~before;
            return static_cast<float>(__popcnt(during));
        };
        b.after = [&, tag] {
            std::string names;
            for (int c = 0; c < 6; c++)
                if (during >> c & 1) names += std::string(names.empty() ? "" : ", ") + kControls[c];
            stInfo((std::string(tag) + ": controls down").c_str(), names.empty() ? "none" : names.c_str());
            if (during) pipeAsk(("b77-close-" + std::to_string(++closes)).c_str(), "pad B 200"), pump(2000);  // closes the phone if it came up
        };
        return b;
    };
    const uint32_t lb = XINPUT_GAMEPAD_LEFT_SHOULDER, rs = XINPUT_GAMEPAD_RIGHT_THUMB;
    const bool lbHeld = ph::triple("B77: LB held from the game: none of its controls is down, and getPadState sees it", buttons("b77-lb", "pad LB 1500", lb));
    const bool rsHeld = ph::triple("B77: RS held from the game: none of its controls is down, and getPadState sees it", buttons("b77-rs", "pad RS 1500", rs));
    const char* const pair = "B77: LB and RS held from the game together: none of their controls is down, and getPadState sees both";
    // a control the two share can't tell which of them leaked, so the pair counts only once each is shown held alone
    if (lbHeld && rsHeld) ph::triple(pair, buttons("b77-pair", "pad LB RS 1500", lb | rs));
    else ph::setup(pair, "not pressed: LB alone and RS alone have to pass first");

    // the right trigger: a car's speed 3 s after the press, in a new car each time (a used one drove slower, and a seated
    // one now and then never moves)
    Entity car{};
    float speed = 0;
    const auto dropCar = [&] {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, back, FALSE, FALSE, FALSE, 0.f);
        pump(500);
        if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
        car = Entity{};
        pump(500);
    };
    ph::Press gas{"b77-gas", "pad RT 4000", VH_PADMASK_RT, 4000, 12.f, 1.f, "m/s at 3 s"};
    gas.before = [&]() -> std::string {
        dropCar();
        speed = 0;
        spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
        pump(1000);
        if (!car.valid()) return "the banshee did not spawn";
        VEHICLE::SET_VEHICLE_FIXED(car);
        PED::SET_PED_INTO_VEHICLE(p, car, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
        pump(800);
        place(car);
        return PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) ? "" : "the player was not in the car";
    };
    gas.measure = [&](int ms) {
        if (ms <= 3000) speed = ENTITY::GET_ENTITY_SPEED(car);
        return speed;
    };
    // a car that never drives looks the same as a hold, so B's own car has to drive once the hold is off
    gas.prove = [&](const std::string& name) -> std::string {
        place(car);
        const std::string r = pipeAsk(name.c_str(), gas.line, ph::tick);
        float drove = 0;
        for (const ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 <= 3000; ph::tick()) drove = ENTITY::GET_ENTITY_SPEED(car);
        ph::idle(2000);
        snprintf(d, sizeof(d), "B's car again with nothing held: %.2f %s, answer %s", drove, gas.unit, r.substr(0, 120).c_str());
        stInfo(name.c_str(), d);
        return drove > gas.moves ? "" : "the same car did not drive with nothing held either";
    };
    ph::triple("B77: the right trigger held from the game: the car stands still, and getPadState sees the trigger", gas);
    dropCar();
}

// ---- B89: money out of BuckMe checking. It moves money and saves, so it runs only on a copied save in a test home.
// vh-bankout.txt beside the plugin: "home=" the test home, "save=" the original of the copied save (a file or a folder).
// The save folder in use comes from ViceHook.log (its save backup names it): anywhere outside the home, the part stops
// before it moves a dollar. The original's SHA-256 is the same before and after, or it's a FAIL.
// A whole run is 9 PASS, 0 FAIL. Each "SETUP: bankout" line comes with fewer, so a run that wants 9 can't take it for a pass.

// The last line of LOG with WHAT in it, "" for none
std::string bankLine(const std::string& log, const std::string& what) {
    const size_t at = log.rfind(what);
    if (at == std::string::npos) return "";
    const size_t from = log.rfind('\n', at) + 1, to = log.find_first_of("\r\n", at);  // npos + 1 is 0
    return log.substr(from, to == std::string::npos ? to : to - from);
}
// The save folder ViceHook's save backup names in this game's log, "" while it says none
std::string bankSaves(const std::string& log) {
    const std::string line = bankLine(log, "save backup: complete"), none = bankLine(log, "save backup: no copy made");
    size_t at = line.find(", from ");
    if (at != std::string::npos) {
        const std::string rest = line.substr(at + 7);
        return rest.substr(0, rest.find(" to "));  // a path with " to " in it gets shorter, and is then still inside the home or refused
    }
    at = none.find("; the saves are at ");
    return at == std::string::npos ? "" : none.substr(at + 19);
}
// PATH is a folder inside HOME, both as Windows resolves them
bool bankInside(const std::string& path, const std::string& home) {
    std::error_code e1, e2;
    const std::wstring p = std::filesystem::weakly_canonical(std::filesystem::u8path(path), e1).wstring();
    std::wstring h = std::filesystem::weakly_canonical(std::filesystem::u8path(home), e2).wstring();
    while (!h.empty() && (h.back() == L'\\' || h.back() == L'/')) h.pop_back();
    if (e1 || e2 || h.size() < 4 || p.size() <= h.size() + 1) return false;  // "C:" is no test home
    return p[h.size()] == L'\\' && CompareStringOrdinal(p.c_str(), static_cast<int>(h.size()), h.c_str(), static_cast<int>(h.size()), TRUE) == CSTR_EQUAL;
}
// The SHA-256 of a file, or of a folder's files (names and bytes, in order of name); "" when one can't be read
std::string bankSha(const std::string& path, int* files) {
    namespace fs = std::filesystem;
    std::error_code e;
    const fs::path top = fs::u8path(path);
    std::vector<fs::path> list;
    if (fs::is_directory(top, e)) {
        for (fs::recursive_directory_iterator it(top, e), end; !e && it != end; it.increment(e)) {
            std::error_code e2;
            if (it->is_regular_file(e2)) list.push_back(it->path());
        }
    } else if (fs::is_regular_file(top, e)) list.push_back(top);
    *files = static_cast<int>(list.size());
    if (e || list.empty()) return "";
    std::sort(list.begin(), list.end());
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return "";
    bool ok = BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) >= 0;
    auto add = [&](const void* p, size_t n) { ok = ok && BCryptHashData(h, static_cast<PUCHAR>(const_cast<void*>(p)), static_cast<ULONG>(n), 0) >= 0; };
    std::vector<char> b(1 << 16);
    for (const fs::path& f : list) {
        if (list.size() > 1) {
            const std::wstring name = f.lexically_relative(top).wstring();
            add(name.c_str(), (name.size() + 1) * sizeof(wchar_t));
        }
        FILE* in = _wfopen(f.c_str(), L"rb");
        if (!in) ok = false;
        for (size_t n; in && ok && (n = fread(b.data(), 1, b.size(), in)) > 0;) add(b.data(), n);
        if (in) ok = ok && !ferror(in), fclose(in);
    }
    UCHAR out[32] = {};
    ok = ok && BCryptFinishHash(h, out, sizeof(out), 0) >= 0;
    if (h) BCryptDestroyHash(h);
    BCryptCloseAlgorithmProvider(alg, 0);
    std::string hex;
    for (const UCHAR c : out) hex += "0123456789abcdef"[c >> 4], hex += "0123456789abcdef"[c & 15];
    return ok ? hex : "";
}
// moneyAdd on checking, tried again for up to 100 frames while ViceHook can't read the story in that frame
BOOL bankAdd(int64_t amount) {
    for (int i = 0;; i++) {
        if (moneyAdd(VH_MONEY_CHECKING, amount)) return TRUE;
        if (i == 100 || bankLine(logSinceLoad(), "moneyAdd: ").find("can't tell in this frame") == std::string::npos) return FALSE;
        WAIT(0);
    }
}
// One bank move: AMOUNT into checking (below 0: out), its balance looked at each frame for up to 2 s, then how ViceHook
// says it ended. ALSO runs right after the call, in the same frame.
struct BankTry {
    BOOL took;
    int64_t before, after;
    int ms;          // until the balance was as asked, -1 when it never was
    bool state5;
    std::string end;  // ViceHook.log's line for how it ended
};
BankTry bankTry(const char* name, int64_t amount, const std::function<void()>& also = nullptr) {
    BankTry t{FALSE, moneyGet(VH_MONEY_CHECKING), 0, -1, false, ""};
    t.took = bankAdd(amount);
    if (also) also();
    const ULONGLONG start = GetTickCount64();
    std::string seen;
    for (int64_t last = t.before, now; t.took && GetTickCount64() < start + 2000; WAIT(0)) {
        now = moneyGet(VH_MONEY_CHECKING);
        const int ms = static_cast<int>(GetTickCount64() - start);
        if (now != last) seen += " $" + std::to_string(now) + " after " + std::to_string(ms) + " ms", last = now;
        if (now == t.before + amount && t.ms < 0) t.ms = ms;
        if (t.ms >= 0 && ms > t.ms + 500) break;  // half a second more: does it stay?
    }
    WAIT(500);
    t.after = moneyGet(VH_MONEY_CHECKING);
    if (t.took) {
        const std::string log = logSinceLoad(), sent = bankLine(log, "BuckMe checking, transaction ");
        const size_t id = sent.rfind(' ');
        if (id != std::string::npos) t.end = bankLine(log, "moneyAdd: transaction " + sent.substr(id + 1) + " (");
        t.state5 = t.end.find("), state 5 after ") != std::string::npos;
    }
    stInfo((std::string("bankout ") + name).c_str(),
           ("moneyAdd(checking, " + std::to_string(amount) + ") " + (t.took ? "TRUE" : "FALSE") + ": $" + std::to_string(t.before) + " -> $" +
            std::to_string(t.after) + ";" + (seen.empty() ? " no change seen" : seen) + "; " + (t.end.empty() ? "no line for its end" : t.end))
               .c_str());
    return t;
}
void selftestBankOut() {
    auto setup = [](const std::string& why) { logLine(("selftest SETUP: bankout: " + why + "; no money was moved, nothing was tested").c_str()); };
    char d[700];
    bool read = false;
    std::istringstream in(readFileText(besideMe(L"vh-bankout.txt"), &read));
    std::string home, original;
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.compare(0, 5, "home=")) home = line.substr(5);
        if (!line.compare(0, 5, "save=")) original = line.substr(5);
    }
    if (!read || home.empty() || original.empty()) return setup("no vh-bankout.txt with home= and save= beside the plugin");
    std::string saves;
    waitUntil([&] {
        saves = bankSaves(logSinceLoad(true));
        if (saves.empty()) WAIT(1000);
        return !saves.empty();
    }, 60000);
    if (saves.empty()) return setup("ViceHook.log doesn't name the save folder in use ([saves] backup must be on)");
    // [saves] folder= is only what ViceHook.ini says, not where the game saves
    if (logSinceLoad(true).find("save backup: the saves are found by [saves] folder=") != std::string::npos)
        return setup("[saves] folder= is set in ViceHook.ini, so the log doesn't show where the game saves");
    if (!bankInside(saves, home)) return setup("the save folder in use is " + saves + ", outside the test home " + home);
    if (bankInside(original, home)) return setup("save= is inside the test home, it must be the original of the copy");
    int files = 0;
    const std::string sha = bankSha(original, &files);
    if (sha.empty()) return setup("the original save can't be read: " + original);
    stInfo("bankout save", ("in use: " + saves + "; the original: " + std::to_string(files) + " files, SHA-256 " + sha).c_str());

    // On every way out from here on: money may have moved
    auto originalSame = [&] {
        int now = 0;
        const std::string after = bankSha(original, &now);
        check("B89: the original save didn't change", after == sha && now == files, ("SHA-256 " + sha + " -> " + after).c_str());
    };

    // Emptying checking is always refused, and the reason in the log says what ViceHook read: one stack and what it has
    const int64_t start = moneyGet(VH_MONEY_CHECKING);
    if (start < 200) return setup("checking has $" + std::to_string(start) + ", the part needs $200 (0: not open in this save)");
    const BOOL emptied = moneyAdd(VH_MONEY_CHECKING, -start);
    const std::string one = bankLine(logSinceLoad(), "moneyAdd: ");
    if (emptied) {
        check("B89: a take-out of all of checking is refused", false, one.c_str());
        return originalSame();
    }
    if (one.find("it has $" + std::to_string(start)) == std::string::npos) return setup("checking isn't one cash stack: " + one);
    nativeInit(0x966C9177B27F5C85ull), nativePush64(0xC0000002);
    if (!(nativeCall()[0] & 0xFF)) return setup("the game's bank inventory isn't ready");
    VhFlow flow{};
    BOOL story = FALSE;  // the script thread of a frame may not run the story program: a few frames are tried
    for (int i = 0; i < 100 && !(story = getFlowState(&flow)); i++) WAIT(0);
    if (!story || flow.running != 1 || !flow.ticking || flow.busy) return setup("the story isn't in free roam (a mission, or it can't be read)");

    const BankTry in100 = bankTry("control: $100 in", 100);
    if (!in100.took || in100.ms < 0 || in100.after != start + 100 || !in100.state5) {
        logLine("selftest SETUP: bankout: the control deposit didn't end as it should, so the rest isn't tried. Up to $100 may have gone into the copy's checking");
        return originalSame();
    }

    // Refused by ViceHook itself: everything, more than everything, nothing
    const int64_t bal = in100.after;
    const BOOL all = moneyAdd(VH_MONEY_CHECKING, -bal), more = moneyAdd(VH_MONEY_CHECKING, -bal - 1), none = moneyAdd(VH_MONEY_CHECKING, 0);
    WAIT(2000);
    const int64_t still = moneyGet(VH_MONEY_CHECKING);
    snprintf(d, sizeof(d), "all %d, $1 more %d, $0 %d: $%lld -> $%lld", all, more, none, static_cast<long long>(bal), static_cast<long long>(still));
    check("B89: a take-out of all of checking, of more, or of nothing is refused, and nothing moves", !all && !more && !none && still == bal, d);
    if (all || more || none || still != bal) return originalSame();

    BOOL twice = TRUE;
    std::string twiceWhy;
    const BankTry out100 = bankTry("$100 out", -100, [&] {
        twice = moneyAdd(VH_MONEY_CHECKING, -1);
        twiceWhy = bankLine(logSinceLoad(), "moneyAdd: ");
    });
    const std::string log = logSinceLoad(), pre = bankLine(log, "remove from stack: preflight for $");
    snprintf(d, sizeof(d), "for $%lld 0x00000000, for $%lld 0xAB0603BC, for $100 0x00000000", static_cast<long long>(bal), static_cast<long long>(bal + 1));
    check("B89: the game's own check takes what the stack has and refuses $1 more", pre.find(d) != std::string::npos, pre.c_str());
    snprintf(d, sizeof(d), "%d: $%lld -> $%lld after %d ms", out100.took, static_cast<long long>(bal), static_cast<long long>(out100.after), out100.ms);
    check("B89: a take-out of $100 lowers checking by exactly $100", out100.took && out100.after == bal - 100, d);
    check("B89: the game calls that transaction done (state 5)", out100.state5, out100.end.c_str());
    check("B89: a second take-out right behind the first is refused", !twice && twiceWhy.find("is still on its way") != std::string::npos, twiceWhy.c_str());
    if (!out100.took || out100.after != bal - 100) return originalSame();

    const BankTry last = bankTry("all but $1 out", 1 - out100.after);
    snprintf(d, sizeof(d), "%d: $%lld -> $%lld after %d ms", last.took, static_cast<long long>(last.before), static_cast<long long>(last.after), last.ms);
    check("B89: all but $1 can be taken out", last.took && last.after == 1, d);
    const BankTry back = bankTry("$100 in again", 100);
    snprintf(d, sizeof(d), "%d: $%lld -> $%lld after %d ms", back.took, static_cast<long long>(back.before), static_cast<long long>(back.after), back.ms);
    check("B89: the $1 that stays keeps the account open for a deposit", back.took && back.after == last.after + 100, d);

    // The save for the ledger: the newest file of the copy is the one to open, if it is from after the moves
    const auto asked = std::filesystem::file_time_type::clock::now();
    const bool saved = autosaveWait(d, sizeof(d));
    std::filesystem::path newest;
    std::filesystem::file_time_type when{};
    std::error_code e;
    for (std::filesystem::recursive_directory_iterator it(std::filesystem::u8path(saves), e), end; !e && it != end; it.increment(e)) {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        const auto at = it->last_write_time(e2);
        if (!e2 && (newest.empty() || at > when)) newest = it->path(), when = at;
    }
    if (saved && !newest.empty() && when >= asked) {
        check("B89: the game's free-roam autosave wrote a file after the moves", true, d);
        stInfo("bankout ledger", ("open this file in the save editor: " + narrow(newest.wstring())).c_str());
    } else {
        logLine((std::string("selftest SETUP: bankout: no save file is newer than the moves, so there is no ledger to look at: ") + d).c_str());
    }
    originalSame();
}
}  // namespace

