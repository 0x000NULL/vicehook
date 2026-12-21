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
// entity owners (B32; with ViceLua.asi and scripts\vh-owner), "manifest" plugin manifests (B33; with Needs.asi and
// Fine.asi, two stand-in plugins, and their manifests in the mods folder), "crash" vh-crash.asi crashing the game for its crash report,
// "drive" driving styles and a heli mission on a road near the W10 spot (G14), "radio" a radio station of a plugin's
// own (B13), "radiooff" it stops when the radio is switched off (B13; the run script presses A), "hold" no checks (for the console and the pipe). With no word: natives, spawning, the overlay, nativeWatch, the
// test plugins (B3, B6, B9) and the story flow.
#include <windows.h>
#include <psapi.h>
#include <d3d12.h>
#include <wincodec.h>
#pragma comment(lib, "windowscodecs.lib")

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../sdk/inc/natives.h"
#include "../menu/weaponlist.h"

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
std::string logSinceLoad() {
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
    const size_t at = text.rfind("plugins unloaded");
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
              : kind == SPAWN_PED   ? spawnPed(m.key, at, h + 180.f, &e)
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
// Set by selftest(): the plugin was loaded into a running world (a reload in a live game, tools/live.py)
bool g_live;

void selftestPhone() {
    const int fpsMs = g_live ? 5000 : 20000;  // the frame rate over 20 s on a fresh start, 5 s in a live game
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
        const float yaw = CAM::GET_GAMEPLAY_CAM_ROT(2).z * 3.14159265f / 180.f;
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
    // Taking out of the stash and the bank, and Family Savings, are not done yet: refused, and nothing moves
    const int64_t v0 = moneyGet(VH_MONEY_SAVINGS);
    const BOOL refused = !moneyAdd(VH_MONEY_STASH, -100) && !moneyAdd(VH_MONEY_CHECKING, -100) && !moneyAdd(VH_MONEY_SAVINGS, 100) &&
                         !moneyAdd(VH_MONEY_SAVINGS, -100);
    WAIT(500);
    snprintf(d, sizeof(d), "refused %d: the stash $%lld -> $%lld, checking $%lld -> $%lld, savings $%lld -> $%lld", refused,
             static_cast<long long>(s1), static_cast<long long>(moneyGet(VH_MONEY_STASH)), static_cast<long long>(c1),
             static_cast<long long>(moneyGet(VH_MONEY_CHECKING)), static_cast<long long>(v0), static_cast<long long>(moneyGet(VH_MONEY_SAVINGS)));
    check("B18: moneyAdd refuses savings and taking out of the stash and the bank, and nothing moves",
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
    if (amb) spawnPed(amb->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 3, 0)), ENTITY::GET_ENTITY_HEADING(me()) + 180.f, &other);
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
                                           ENTITY::GET_ENTITY_HEADING(me()) + 180.f, mine, &dressed) : FALSE;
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

// ---- the default part: natives, spawning by key, the overlay, nativeWatch, the test plugins, then the story flow
void selftestCore() {
    char d[300];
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
void selftestPaintNearest();
void selftestPhoneScreen();
void selftestTexSwap();
void selftestTexSwapBack();
void selftestPhoneRead();
void selftestUpdatesReal();
void selftestScriptCounts();
void selftestVehMods();
void selftestUpdates();
void selftestBundle();
void selftestCube();
void selftestTcVar();
void selftestMap();
void selftestWardrobe();
void selftestShop();
void selftestStreamList();
void selftestStreamGone();
void selftestShopKeep();
void selftestShopReload();
void selftestWardrobeSave();
void selftestWardrobeAfter();
void selftestSprite();
void selftestSpriteDbg();
void selftestSteerBlock();
void selftestDriveBlock();
void selftestBrakeBlock();
void selftestGripBlock();
void selftestHBlockScan();
void selftestHBlockMap();
void selftestHBlockDump();
void selftestHBlockWheels();
void selftestGearBlock();
void selftestTyreDiff();
void selftestWheelDump();
void selftestWheelGrip();
void selftestWheelGrip2a();
void selftestWheelGrip2b();
void selftestWheelGrip3a();
void selftestWheelGrip3b();
void selftestBrakeDiff();
void selftestChassisBrake();
void selftestChassisBrake2();
void selftestAxleBrake();
void selftestWheelBrake();
void selftestWheelBrake2();
void selftestBrakeForce();
void selftestBrakeCreate();
void selftestBrakeCreate2();
void selftestBrakePath();
void selftestHandling5();
void selftestCatalog();
void selftestDressed();
void selftestThumbs();
void selftestHandling();
void selftestMassReload();
void selftestAtlas();
void selftestAtlasSize();
void selftestSdf();
void selftestBone();
void selftestDrive();
void selftestDetourDrill();
void selftestRadio();
void selftestRadioOff();
void selftestRadioTune2();
void selftestBoneGone();
void selftestFields();
void selftestWeather();
void selftestWeather2();
void selftestWeather3();
void selftestKeys();
void selftestTextStyle();
void selftestLayers();
void selftestShapes();
void selftestFramegen();
void selftestOwners();
void selftestEntityOwner();
void selftestManifest();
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
        check(text.substr(a + 1, b - a - 1).c_str(), text.substr(0, a) == "1", text.substr(b + 1).c_str());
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

void selftest() {
    // Checked when the plugins are reloaded (Insert) after the self-test: natives work in an unload handler.
    unloadHandlerRegister(g_module, [] {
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
    logLine("selftest: waiting for the player ped");
    // The world settles 15 s after loading. A reload into a running world (tools/live.py) needs 1 s, but hud's toast and
    // phone's open failed after 1 s in a game that had run other parts, so those two keep 15 s. "settle N" in the word
    // file asks for N seconds.
    const bool reload = me().valid();
    g_live = reload;
    for (int i = 0; !me().valid(); i++) {
        if (i % 20 == 0) logLine("selftest: no player ped yet");
        WAIT(500);
    }
    int settle = reload && !selftestOnly("hud") && !selftestOnly("phone") ? 1 : 15;
    {
        bool ok = false;
        const std::string word = readFileText(besideMe(kWordFile), &ok);
        const size_t at = word.find("settle ");
        if (at != std::string::npos) settle = std::clamp(atoi(word.c_str() + at + 7), 0, 120);
    }
    char said[160];
    snprintf(said, sizeof(said), "selftest: player ped found, checking in %d s (%s)", settle,
             reload ? "loaded into a running world" : "a fresh start");
    logLine(said);
    if (selftestOnly("hold")) return logLine("selftest: hold: in the world, no checks (for the console and the pipe)");
    // T1: every run starts the same: noon and sunny weather, whatever the save left
    CLOCK::SET_CLOCK_TIME(12, 0, 0, FALSE);
    MISC::SET_WEATHER_TYPE(joaat("sunny"), TRUE, TRUE, TRUE, 0.0f, TRUE, FALSE);
    logLine("selftest: the start: 12:00, weather sunny");
    pump(settle * 1000);
    struct Part { const char* word; void (*run)(); };
    static const Part kParts[] = {{"drill", selftestDrill}, {"lock", selftestLock},       {"frame", selftestFrame},
                                  {"hud", selftestHud},     {"helpers", selftestHelpers}, {"others", selftestOthers},
                                  {"phone", selftestPhone}, {"marker", selftestMarker},   {"draw", selftestDraw},
                                  {"pipe", selftestPipe},   {"textlabel", selftestTextLabel}, {"pausemap", selftestPauseMap},
                                  {"loose", selftestLoose},   {"lua", selftestLua},
                                  {"luau", selftestLuau},   {"picture", selftestPicture}, {"stream", selftestStream},
                                  {"debuglink", selftestDebugLink}, {"picturelua", selftestPictureLua},
                                  {"anim", selftestAnim}, {"cube", selftestCube},
                                  {"tcvar", selftestTcVar}, {"map", selftestMap},
                                  {"nofilter", selftestNofilter}, {"wardrobe", selftestWardrobe}, {"shop", selftestShop},
                                  {"shopkeep", selftestShopKeep}, {"pools", selftestPools}, {"plates", selftestPlates}, {"paintnearest", selftestPaintNearest}, {"phonescreen", selftestPhoneScreen}, {"phoneread", selftestPhoneRead}, {"texswap", selftestTexSwap}, {"texswapback", selftestTexSwapBack}, {"scriptcounts", selftestScriptCounts}, {"updatesreal", selftestUpdatesReal}, {"vehmods", selftestVehMods}, {"updates", selftestUpdates}, {"bundle", selftestBundle}, {"shopreload", selftestShopReload}, {"scripts", selftestScripts},
                                  {"streamlist", selftestStreamList}, {"streamgone", selftestStreamGone},
                                  {"wardrobesave", selftestWardrobeSave}, {"wardrobeafter", selftestWardrobeAfter},
                                  {"atlas", selftestAtlas}, {"atlassize", selftestAtlasSize}, {"sdf", selftestSdf},
                                  {"bone", selftestBone}, {"bonegone", selftestBoneGone}, {"sprite", selftestSprite}, {"spritedbg", selftestSpriteDbg}, {"steerblock", selftestSteerBlock}, {"driveblock", selftestDriveBlock}, {"brakeblock", selftestBrakeBlock}, {"gripblock", selftestGripBlock}, {"hblockscan", selftestHBlockScan}, {"hblockmap", selftestHBlockMap}, {"hblockdump", selftestHBlockDump}, {"hblockwheels", selftestHBlockWheels}, {"gearblock", selftestGearBlock}, {"tyrediff", selftestTyreDiff}, {"wheeldump", selftestWheelDump}, {"wheelgrip", selftestWheelGrip}, {"wheelgrip2a", selftestWheelGrip2a}, {"wheelgrip2b", selftestWheelGrip2b}, {"wheelgrip3a", selftestWheelGrip3a}, {"wheelgrip3b", selftestWheelGrip3b}, {"brakediff", selftestBrakeDiff}, {"chassisbrake", selftestChassisBrake}, {"chassisbrake2", selftestChassisBrake2}, {"axlebrake", selftestAxleBrake}, {"wheelbrake", selftestWheelBrake}, {"wheelbrake2", selftestWheelBrake2}, {"brakeforce", selftestBrakeForce}, {"brakecreate", selftestBrakeCreate}, {"brakecreate2", selftestBrakeCreate2}, {"brakepath", selftestBrakePath}, {"handling5", selftestHandling5}, {"catalog", selftestCatalog}, {"dressed", selftestDressed}, {"thumbs", selftestThumbs},
                                  {"fields", selftestFields}, {"weather", selftestWeather}, {"weather2", selftestWeather2}, {"weather3", selftestWeather3}, {"drive", selftestDrive}, {"drill75", selftestDetourDrill}, {"radio", selftestRadio}, {"radiooff", selftestRadioOff}, {"radiotune2", selftestRadioTune2}, {"handling", selftestHandling}, {"massreload", selftestMassReload},
                                  {"keys", selftestKeys}, {"textstyle", selftestTextStyle}, {"layers", selftestLayers}, {"shapes", selftestShapes}, {"framegen", selftestFramegen}, {"owners", selftestOwners}, {"entowner", selftestEntityOwner}, {"manifest", selftestManifest}};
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

// ---- part "handling": W21, one vehicle's handling. At the drive part's road (the same fixture and road node), two
// banshees with a driver each: the top speed set on car A only (8 m/s) reads back on A and not on B, and the game's own
// estimate follows on A only; car A's mass set to 4 times reads back on A only, and driven by AI from standing for 10 s
// A covers clearly less road than B, its mass still held after the drive (the game resets it while driving, ViceHook
// writes it again). Then vehicleHandlingReset gives A its model's values back.
std::string pipeAsk(const char* name, const char* line);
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
    const Ped me0 = me();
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
    // a held car deleted: the hold lets go (DOES_ENTITY_EXIST, the handle's component checked each frame), so a car made
    // in its place, likely in the same pool slot, keeps its own mass and nothing is written through the old one
    float mh = -1, mc0 = -1, mc1 = -1;
    const BOOL heldSet = vehicleHandlingSet(car[1], VH_HANDLING_MASS, 9999.f);
    pump(300);
    vehicleHandlingGet(car[1], VH_HANDLING_MASS, &mh);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car[1]));
    pump(1000);
    Entity next{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &next);
    pump(300);
    vehicleHandlingGet(next, VH_HANDLING_MASS, &mc0);
    pump(1500);
    vehicleHandlingGet(next, VH_HANDLING_MASS, &mc1);
    snprintf(d, sizeof(d), "B's mass set to 9999: %d, read %.1f; B deleted; a banshee made in its place: mass %.1f, then %.1f after 1.5 s",
             heldSet, mh, mc0, mc1);
    // the safety part is strict: the new car must keep its own mass (B's own read of 9999 is the known issue, not asked)
    check("W21: a held car deleted lets its hold go: a car made in its place keeps its own mass",
          heldSet && fabsf(mc0 - 1565.f) < 1.f && fabsf(mc1 - 1565.f) < 1.f, d);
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
            ENTITY::SET_ENTITY_HEADING(o, h + 180.f);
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
        ENTITY::SET_ENTITY_HEADING(o, h + 180.f);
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
// frame. Each line goes out through the run script's pipe (selftest: pipeask) and its JSON answer comes back in a file.
std::string pipeAsk(const char* name, const char* line) {
    logLine((std::string("selftest: pipeask ") + name + " " + line).c_str());
    const std::wstring dir = besideMe(L"shots\\"), base(name, name + strlen(name));
    bool answered = false;
    for (ULONGLONG end = GetTickCount64() + 30000; GetTickCount64() < end && !answered;)
        WAIT(100), answered = DeleteFileW((dir + base + L".done").c_str()) != 0;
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
// for 60 s so the banshee's textures leave memory, replaces its tail-light texture (758e5f199a59e7bf, 512 x 256) with a
// magenta PNG, comes back and makes a banshee: the game reads the swap's pieces (textureSwapReads) and the picture
// texswap-on shows magenta lights. It leaves the swap in place and writes its id to texswap.id. texswapback runs after
// the run script reloads the plugins: the swap went with the reload, and after 60 s away the next banshee's lights are
// the game's own again (picture texswap-back). The pictures are read by hand.
constexpr uint64_t kTailLights = 0x758e5f199a59e7bfull;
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
// 60 s far away (the banshee's textures leave memory), then back at the road with a banshee in front, the player in it
Vehicle texswapCar() {
    TASK::TASK_LEAVE_ANY_VEHICLE(me(), 0, 16);
    WAIT(1500);
    ENTITY::SET_ENTITY_COORDS(me(), kFar, FALSE, FALSE, FALSE, FALSE, 0.f);
    WAIT(60000);
    ENTITY::SET_ENTITY_COORDS(me(), kRoad, FALSE, FALSE, FALSE, FALSE, 0.f);
    WAIT(8000);
    const SpawnModel* car = findModel("banshee");
    Vehicle v{};
    if (car && spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 5, 0)), 180.f, &v) && v.valid()) {
        WAIT(3000);
    }
    return v;
}
void selftestTexSwap() {
    char d[300];
    check("W27: textureReplace and textureSwapReads are known", getHookFeature("textureReplace") != 0 && getHookFeature("textureSwapReads") != 0, "");
    const std::wstring png = besideMe(L"texswap-magenta.png");
    check("W27: a magenta PNG of the texture's size (512 x 256)", writePngSolid(png, 512, 256, 255, 0, 255), "");
    TASK::TASK_LEAVE_ANY_VEHICLE(me(), 0, 16);
    WAIT(1500);
    ENTITY::SET_ENTITY_COORDS(me(), kFar, FALSE, FALSE, FALSE, FALSE, 0.f);
    WAIT(60000);  // away before the swap, so the texture is read again when we come back
    const ULONGLONG t0 = GetTickCount64();
    const int id = textureReplace("data/ttdb/vehicles/ttdb_vehicles.ttpf", kTailLights, narrow(png).c_str());
    snprintf(d, sizeof(d), "id %d, %llu ms (vicerpf texture encode)", id, GetTickCount64() - t0);
    check("W27: textureReplace swaps the banshee's tail-light texture", id > 0 && textureSwapReads(id) == 0, d);
    if (id <= 0) return;
    if (FILE* f = _wfopen(besideMe(L"texswap.id").c_str(), L"wb")) fprintf(f, "%d", id), fclose(f);
    ENTITY::SET_ENTITY_COORDS(me(), kRoad, FALSE, FALSE, FALSE, FALSE, 0.f);
    WAIT(8000);
    const SpawnModel* car = findModel("banshee");
    Vehicle v{};
    const bool made = car && spawnVehicle(car->key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 5, 0)), 180.f, &v) && v.valid();
    waitUntil([&] { return textureSwapReads(id) > 0; }, 10000);
    snprintf(d, sizeof(d), "banshee made %d, the swap read %d times", made, textureSwapReads(id));
    check("W27: the game reads the swap when the banshee comes in", made && textureSwapReads(id) > 0, d);
    if (made) PED::SET_PED_INTO_VEHICLE(me(), v, -1), WAIT(3000);  // the camera behind the car: its tail lights
    shot("texswap-on");
}
void selftestTexSwapBack() {
    char d[200];
    bool ok = false;
    const int id = atoi(readFileText(besideMe(L"texswap.id"), &ok).c_str());
    snprintf(d, sizeof(d), "id %d from texswap.id, textureSwapReads %d", id, ok ? textureSwapReads(id) : -2);
    check("W27: the reload took the plugin's swap away", ok && id > 0 && textureSwapReads(id) == -1, d);
    const Vehicle v = texswapCar();
    check("W27: a banshee after 60 s away", v.valid(), "");
    if (v.valid()) PED::SET_PED_INTO_VEHICLE(me(), v, -1), WAIT(3000);
    shot("texswap-back");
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
// Eight pairs: given back then turned (Z degrees), three frames apart each; the middle difference, and the readings.
float turnPairs(float z, std::string* said) {
    Ped p = me();
    std::vector<float> diffs;
    char b[64];
    for (int i = 0; i < 8; i++) {
        pedBoneRotationClear(p, kForearm);
        for (int f = 0; f < 3; f++) WAIT(0);
        const float back = elbowAngle();
        pedBoneRotationSet(p, kForearm, 0.f, 0.f, z);
        for (int f = 0; f < 3; f++) WAIT(0);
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

// ---- part "steerblock": W21 research. The car's shared handling block (component+0x18; one 0xF8-byte step of a table,
// the same pointer for two banshees, tabledbg) holds 74.35 at +0x9C and floats like 0.9, 3.5, 1.8, 2.8, 1.7, 0.35 at
// +0x14..+0xA8 (copydbg). Quartering them was judged by an AI drive, which holds its own speed (spawndbg), so here by the
// steering method instead: car A's +0x18 points at a private copy of the block, with one group of its floats at a
// quarter, held each frame; car B keeps the shared block. The player in the driver's seat, speed cap 12 m/s, pad
// LX=-1 RT for 1 s, the turn summed from the forward vector. A control round first (the copy unchanged). A B per group,
// two rounds each. The pointer goes back before the car is deleted.
void selftestSteerBlock() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[1500];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("steerblock: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    pipeAsk("steerb-connect", "pad CONNECT");
    const uintptr_t game = (uintptr_t)getGameBase();
    // the component and its block pointer, read safely; the block must hold 74.35 at +0x9C as copydbg found
    auto slotOf = [&](Entity& car) -> uint8_t** {
        uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
        uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        uint8_t* s = nullptr;
        float top = 0;
        SIZE_T got = 0;
        if (!c || !ReadProcessMemory(GetCurrentProcess(), c + 0x18, &s, sizeof(s), &got) || got != sizeof(s) || !s) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), s + 0x9C, &top, sizeof(top), &got) || got != sizeof(top) || fabsf(top - 74.35f) > 0.01f) return nullptr;
        return reinterpret_cast<uint8_t**>(c + 0x18);
    };
    alignas(16) static uint8_t copy[0x200];
    const struct { uint32_t from, to; const char* what; } groups[] = {
        {0, 0, "control: the copy unchanged"}, {0x14, 0x44, "+0x14..+0x44 at a quarter"}, {0x48, 0x74, "+0x48..+0x74 at a quarter"},
        {0x78, 0xA8, "+0x78..+0xA8 at a quarter"}, {0x14, 0xA8, "+0x14..+0xA8 at a quarter"}};
    std::string values;
    for (auto& g : groups) {
        for (int round = 0; round < 2; round++) {
            float total[2] = {}, rate[2] = {}, v1[2] = {};
            int rewrites = 0, scaled = 0;
            bool found = false;
            for (int i = 0; i < 2; i++) {
                Entity car{};
                spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
                if (!car.valid()) continue;
                VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
                PED::SET_PED_INTO_VEHICLE(p, car, -1);
                vehicleHandlingSet(car, VH_HANDLING_SPEED_CAP, 12.f);
                pump(800);
                uint8_t** slot = nullptr;
                uint8_t* shared = nullptr;
                if (i == 0)
                    if ((slot = slotOf(car))) {
                        shared = *slot;
                        SIZE_T got = 0;
                        if (ReadProcessMemory(GetCurrentProcess(), shared, copy, sizeof(copy), &got) && got == sizeof(copy)) {
                            for (uint32_t at = g.from; g.to && at <= g.to; at += 4) {
                                float* f = reinterpret_cast<float*>(copy + at);
                                if (std::isfinite(*f) && fabsf(*f) > 1e-4f && fabsf(*f) < 1e5f) *f *= 0.25f, scaled++;
                            }
                            if (values.empty()) {
                                char v[40];
                                for (uint32_t at = 0x14; at <= 0xA8; at += 4) snprintf(v, sizeof(v), "+%02X %g; ", at, *reinterpret_cast<float*>(shared + at)), values += v;
                            }
                            found = true;
                        } else
                            slot = nullptr;
                    }
                auto hold = [&] {
                    if (slot && *slot != copy) {
                        if (*slot != shared) rewrites++;
                        *slot = copy;
                    }
                };
                place(car);
                hold(), WAIT(0);
                VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 12.f, FALSE);
                for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 300;) hold(), WAIT(0);
                pipeAsk(i == 0 ? "steerb-a" : "steerb-b", "pad LX=-1 RT 1200");
                auto angle = [&] { const Vector3 fv = ENTITY::GET_ENTITY_FORWARD_VECTOR(car); return atan2f(fv.y, fv.x) * 57.29578f; };
                float last = angle(), sum = 0;
                ULONGLONG t0 = GetTickCount64(), lastAt = t0;
                while (GetTickCount64() - t0 < 1000) {
                    hold(), WAIT(0);
                    const ULONGLONG now = GetTickCount64();
                    const float a = angle(), step = fmodf(a - last + 540.f, 360.f) - 180.f;
                    sum += step;
                    if (now > lastAt + 8) rate[i] = std::max(rate[i], fabsf(step) * 1000.f / static_cast<float>(now - lastAt));
                    last = a, lastAt = now;
                }
                total[i] = fabsf(sum), v1[i] = ENTITY::GET_ENTITY_SPEED(car);
                if (slot && *slot == copy) *slot = shared;  // the shared block back before anything else
                vehicleHandlingReset(car);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
                pump(800);
                ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
                pump(800);
            }
            snprintf(d, sizeof(d),
                     "%s, round %d (%s, %d floats scaled, pointer put back by the game %d times): A turned %.1f degrees in 1 s, top %.1f deg/s, "
                     "speed after %.1f; B turned %.1f, top %.1f deg/s, speed after %.1f",
                     g.what, round + 1, found ? "A on its own copy" : "block NOT found, A left alone", scaled, rewrites, total[0], rate[0], v1[0], total[1],
                     rate[1], v1[1]);
            stInfo("steerblock: a group on A's own copy, the player steering", d);
        }
    }
    stInfo("steerblock: the shared block's floats", values.substr(0, 1400).c_str());
    check("steerblock: ran to the end (see the INFO lines)", true, "");
}

// ---- part "driveblock": W21 research, after steerblock (w21dbg-c147f6b): with +0x48..+0x74 of the shared handling block
// at a quarter on A's own copy, A held 11.2 m/s through the turn where B held 12.0. So each of that group's ten floats
// alone at a quarter on A's copy, judged by acceleration: the player in the seat, the car still on the road, no speed
// cap, pad RT for 2 s; the distance, the speed at the end and the top speed. A control first (the copy unchanged). A B
// twice for each. Run 2: w21dbg-72c9ff1 went off from +0x54's second round (stock B slow, then cars that didn't move,
// A read at the map's origin, then the GPU device lost), so each round now stops holding the copy when the car is gone,
// 60 m off or over 50 m/s, checks each car is really deleted, and the part ends early when stock B fails to drive twice
// running. +0x5C and +0x60 wait for a run of their own; +0x58 again, then the rest. Run 3: run 2 (w21dbg-39f247f) went
// through clean and +0x58..+0x74 stayed in the control's spread, so now only +0x5C and +0x60, at half (milder than the
// quarter of run 1, where the run went off), between two controls.
void selftestDriveBlock() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[900];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("driveblock: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    pipeAsk("driveb-connect", "pad CONNECT");
    const uintptr_t game = (uintptr_t)getGameBase();
    auto slotOf = [&](Entity& car) -> uint8_t** {
        uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
        uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        uint8_t* s = nullptr;
        float top = 0;
        SIZE_T got = 0;
        if (!c || !ReadProcessMemory(GetCurrentProcess(), c + 0x18, &s, sizeof(s), &got) || got != sizeof(s) || !s) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), s + 0x9C, &top, sizeof(top), &got) || got != sizeof(top) || fabsf(top - 74.35f) > 0.01f) return nullptr;
        return reinterpret_cast<uint8_t**>(c + 0x18);
    };
    alignas(16) static uint8_t copy[0x200];
    // run 4: +0x5C alone, lower and higher, over 4 s with the speed each second (run 3: at half A topped 10.0 m/s in 2 s
    // where stock cars top 14.3, which looks like a gear's limit, so drive force or something in the gearbox?)
    const struct { uint32_t at; float scale; } runs[] = {{0, 1.f}, {0x5C, 0.75f}, {0x5C, 1.5f}, {0x5C, 2.f}, {0x5C, 0.5f}, {0, 1.f}};
    int bBad = 0, left = 0;
    bool off = false;
    for (const auto& r : runs) {
        const uint32_t at = r.at;
        const float scale = r.scale;
        if (off) break;
        for (int round = 0; round < 2; round++) {
            if (off) break;
            float moved[2] = {}, end[2] = {}, top[2] = {}, stock = 0, each[2][4] = {};
            int rewrites = 0;
            bool found = false, thrown[2] = {};
            for (int i = 0; i < 2; i++) {
                Entity car{};
                spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
                if (!car.valid()) continue;
                VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
                PED::SET_PED_INTO_VEHICLE(p, car, -1);
                pump(800);
                uint8_t** slot = nullptr;
                uint8_t* shared = nullptr;
                if (i == 0)
                    if ((slot = slotOf(car))) {
                        shared = *slot;
                        SIZE_T got = 0;
                        if (ReadProcessMemory(GetCurrentProcess(), shared, copy, sizeof(copy), &got) && got == sizeof(copy)) {
                            if (at) stock = *reinterpret_cast<float*>(copy + at), *reinterpret_cast<float*>(copy + at) = stock * scale;
                            found = true;
                        } else
                            slot = nullptr;
                    }
                auto hold = [&] {
                    if (slot && *slot != copy) {
                        if (*slot != shared) rewrites++;
                        *slot = copy;
                    }
                };
                place(car);
                for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 800;) hold(), WAIT(0);
                const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                pipeAsk(i == 0 ? "driveb-a" : "driveb-b", "pad RT 4000");
                for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 4000;) {
                    hold(), WAIT(0);
                    const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                    const float v = ENTITY::GET_ENTITY_SPEED(car);
                    if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 150.f || !(v < 70.f)) {
                        thrown[i] = true;
                        break;
                    }
                    top[i] = std::max(top[i], v);
                    const ULONGLONG el = GetTickCount64() - t0;
                    for (int k = 0; k < 4; k++)
                        if (el >= ULONGLONG(k + 1) * 1000 - 20 && each[i][k] == 0) each[i][k] = v;
                }
                if (slot && *slot == copy) *slot = shared;  // the shared block back before anything else
                slot = nullptr;
                if (!thrown[i]) moved[i] = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE)), end[i] = ENTITY::GET_ENTITY_SPEED(car);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
                pump(800);
                const Entity was = car;  // DELETE_ENTITY clears the handle it's given
                ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
                pump(800);
                if (ENTITY::DOES_ENTITY_EXIST(was)) left++;
            }
            if (thrown[0] || thrown[1]) {
                snprintf(d, sizeof(d), "round %d of +0x%02X: a car gone, 150 m off or over 70 m/s (A %d, B %d); the copy let go at once", round + 1, at,
                         thrown[0], thrown[1]);
                stInfo("driveblock: stopped a round", d);
            }
            bBad = top[1] < 10.f ? bBad + 1 : 0;
            if (bBad >= 2 || left) {
                snprintf(d, sizeof(d), "stock B under 10 m/s %d rounds running, cars left after delete %d: the part ends here", bBad, left);
                stInfo("driveblock: the run went off", d);
                off = true;
            }
            if (at)
                snprintf(d, sizeof(d), "+0x%02X (%g) at %g times, round %d (%s, pointer put back by the game %d times): A moved %.1f m in 4 s, speed each second %.1f %.1f %.1f %.1f, top %.1f; "
                         "B moved %.1f m, speed each second %.1f %.1f %.1f %.1f, top %.1f",
                         at, stock, scale, round + 1, found ? "A on its own copy" : "block NOT found, A left alone", rewrites, moved[0], each[0][0], each[0][1], each[0][2],
                         each[0][3], top[0], moved[1], each[1][0], each[1][1], each[1][2], each[1][3], top[1]);
            else
                snprintf(d, sizeof(d), "control: the copy unchanged, round %d (%s, pointer put back by the game %d times): A moved %.1f m in 4 s, speed each second %.1f %.1f %.1f %.1f, top %.1f; "
                         "B moved %.1f m, speed each second %.1f %.1f %.1f %.1f, top %.1f",
                         round + 1, found ? "A on its own copy" : "block NOT found, A left alone", rewrites, moved[0], each[0][0], each[0][1], each[0][2], each[0][3],
                         top[0], moved[1], each[1][0], each[1][1], each[1][2], each[1][3], top[1]);
            stInfo("driveblock: a field on A's own copy, full throttle from rest", d);
        }
    }
    check("driveblock: ran to the end (see the INFO lines)", true, "");
}

// ---- part "brakeblock": W21 research, after driveblock (runs 1 to 4: of the shared block only +0x5C changed the pull
// from rest, likely the upshift point). Brake force is on W21's list and nothing yet tested braking. So groups of the
// block at a quarter on A's own copy (+0x5C and +0x60 left out), judged by braking: the player in the seat, the car set
// going at 14 m/s, then pad LT for 2 s; the distance and time to stop (under 0.3 m/s) and the speed after 0.5 s.
// Between two controls; A B twice each; driveblock's guards.
void selftestBrakeBlock() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[900];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("brakeblock: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    pipeAsk("brakeb-connect", "pad CONNECT");
    const uintptr_t game = (uintptr_t)getGameBase();
    auto slotOf = [&](Entity& car) -> uint8_t** {
        uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
        uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        uint8_t* s = nullptr;
        float top = 0;
        SIZE_T got = 0;
        if (!c || !ReadProcessMemory(GetCurrentProcess(), c + 0x18, &s, sizeof(s), &got) || got != sizeof(s) || !s) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), s + 0x9C, &top, sizeof(top), &got) || got != sizeof(top) || fabsf(top - 74.35f) > 0.01f) return nullptr;
        return reinterpret_cast<uint8_t**>(c + 0x18);
    };
    alignas(16) static uint8_t copy[0x200];
    const struct { uint32_t from, to; const char* what; } groups[] = {
        {0, 0, "control"}, {0x14, 0x44, "+0x14..+0x44 at a quarter"}, {0x48, 0x74, "+0x48..+0x74 at a quarter (not +0x5C, +0x60)"},
        {0x78, 0xA8, "+0x78..+0xA8 at a quarter"}, {0, 0, "control"}};
    int bBad = 0, left = 0;
    bool off = false;
    for (const auto& g : groups) {
        if (off) break;
        for (int round = 0; round < 2; round++) {
            if (off) break;
            float stopM[2] = {}, stopS[2] = {}, half[2] = {}, v0[2] = {};
            int rewrites = 0, scaled = 0;
            bool found = false, thrown[2] = {};
            for (int i = 0; i < 2; i++) {
                Entity car{};
                spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
                if (!car.valid()) continue;
                VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
                PED::SET_PED_INTO_VEHICLE(p, car, -1);
                pump(800);
                uint8_t** slot = nullptr;
                uint8_t* shared = nullptr;
                if (i == 0)
                    if ((slot = slotOf(car))) {
                        shared = *slot;
                        SIZE_T got = 0;
                        if (ReadProcessMemory(GetCurrentProcess(), shared, copy, sizeof(copy), &got) && got == sizeof(copy)) {
                            scaled = 0;
                            for (uint32_t at = g.from; g.to && at <= g.to; at += 4) {
                                if (at == 0x5C || at == 0x60) continue;
                                float* f = reinterpret_cast<float*>(copy + at);
                                if (std::isfinite(*f) && fabsf(*f) > 1e-4f && fabsf(*f) < 1e5f) *f *= 0.25f, scaled++;
                            }
                            found = true;
                        } else
                            slot = nullptr;
                    }
                auto hold = [&] {
                    if (slot && *slot != copy) {
                        if (*slot != shared) rewrites++;
                        *slot = copy;
                    }
                };
                place(car);
                for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
                VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 14.f, FALSE);
                for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
                const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                v0[i] = ENTITY::GET_ENTITY_SPEED(car);
                pipeAsk(i == 0 ? "brakeb-a" : "brakeb-b", "pad LT 2000");
                const ULONGLONG t0 = GetTickCount64();
                stopS[i] = -1;
                while (GetTickCount64() - t0 < 2000) {
                    hold(), WAIT(0);
                    const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                    const float v = ENTITY::GET_ENTITY_SPEED(car);
                    if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 60.f || !(v < 50.f)) {
                        thrown[i] = true;
                        break;
                    }
                    const ULONGLONG el = GetTickCount64() - t0;
                    if (el >= 480 && half[i] == 0) half[i] = v;
                    if (stopS[i] < 0 && v < 0.3f) stopS[i] = el / 1000.f, stopM[i] = flat(from, now);
                }
                if (slot && *slot == copy) *slot = shared;  // the shared block back before anything else
                slot = nullptr;
                if (!thrown[i] && stopS[i] < 0) stopM[i] = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
                pump(800);
                const Entity was = car;  // DELETE_ENTITY clears the handle it's given
                ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
                pump(800);
                if (ENTITY::DOES_ENTITY_EXIST(was)) left++;
            }
            if (thrown[0] || thrown[1]) {
                snprintf(d, sizeof(d), "round %d of %s: a car gone, 60 m off or over 50 m/s (A %d, B %d); the copy let go at once", round + 1, g.what, thrown[0], thrown[1]);
                stInfo("brakeblock: stopped a round", d);
            }
            bBad = stopS[1] < 0 || v0[1] < 10.f ? bBad + 1 : 0;
            if (bBad >= 2 || left) {
                snprintf(d, sizeof(d), "stock B didn't brake to a stop from speed %d rounds running, cars left after delete %d: the part ends here", bBad, left);
                stInfo("brakeblock: the run went off", d);
                off = true;
            }
            snprintf(d, sizeof(d),
                     "%s, round %d (%s, %d floats scaled, pointer put back by the game %d times): A from %.1f m/s, %.1f after 0.5 s, stopped in %.2f s and %.1f m "
                     "(-1: not in 2 s); B from %.1f, %.1f after 0.5 s, stopped in %.2f s and %.1f m",
                     g.what, round + 1, found ? "A on its own copy" : "block NOT found, A left alone", scaled, rewrites, v0[0], half[0], stopS[0], stopM[0], v0[1],
                     half[1], stopS[1], stopM[1]);
            stInfo("brakeblock: a group on A's own copy, braking from 14 m/s", d);
        }
    }
    check("brakeblock: ran to the end (see the INFO lines)", true, "");
}

// ---- part "gripblock": W21 research. The shared block at component+0x18 showed only +0x5C so far (steering at 12 m/s,
// acceleration, braking). Grip shows near its limit, so cornering faster: speed cap 22 m/s, the car set going at 22,
// pad LX=-1 RT for 1 s; the turn summed from the forward vector, and the most sideways slip (the frame's movement across
// the forward vector, in m/s). Groups at a quarter on A's own copy (+0x5C and +0x60 left out), between two controls;
// A B twice each; driveblock's guards.
void selftestGripBlock() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[900];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("gripblock: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    pipeAsk("gripb-connect", "pad CONNECT");
    const uintptr_t game = (uintptr_t)getGameBase();
    auto slotOf = [&](Entity& car) -> uint8_t** {
        uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
        uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        uint8_t* s = nullptr;
        float top = 0;
        SIZE_T got = 0;
        if (!c || !ReadProcessMemory(GetCurrentProcess(), c + 0x18, &s, sizeof(s), &got) || got != sizeof(s) || !s) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), s + 0x9C, &top, sizeof(top), &got) || got != sizeof(top) || fabsf(top - 74.35f) > 0.01f) return nullptr;
        return reinterpret_cast<uint8_t**>(c + 0x18);
    };
    alignas(16) static uint8_t copy[0x200];
    // run 2: run 1 (w21dbg-9693bd5) went off partway (stock B turned less and less, then cars coasted with no one
    // steering), but A spun with +0x78..+0xA8 at a quarter (133 degrees, 18.2 m/s slip). So that group first, then its
    // halves; the player checked in the driver's seat before each press, and a round counts only if stock B turned 40.
    const struct { uint32_t from, to; const char* what; } groups[] = {
        {0, 0, "control"}, {0x78, 0xA8, "+0x78..+0xA8 at a quarter"}, {0, 0, "control"}, {0x78, 0x8C, "+0x78..+0x8C at a quarter"},
        {0x90, 0xA8, "+0x90..+0xA8 at a quarter"}, {0, 0, "control"}};
    int left = 0, bad = 0;
    bool off = false;
    for (const auto& g : groups) {
        if (off) break;
        for (int round = 0; round < 2; round++) {
            if (off) break;
            float total[2] = {}, slip[2] = {}, v0[2] = {}, v1[2] = {};
            bool seated[2] = {};
            int rewrites = 0, scaled = 0;
            bool found = false, thrown[2] = {};
            for (int i = 0; i < 2; i++) {
                Entity car{};
                spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
                if (!car.valid()) continue;
                VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
                PED::SET_PED_INTO_VEHICLE(p, car, -1);
                vehicleHandlingSet(car, VH_HANDLING_SPEED_CAP, 22.f);
                pump(800);
                if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) != p) PED::SET_PED_INTO_VEHICLE(p, car, -1), pump(800);  // once more
                seated[i] = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) == p;
                uint8_t** slot = nullptr;
                uint8_t* shared = nullptr;
                if (i == 0)
                    if ((slot = slotOf(car))) {
                        shared = *slot;
                        SIZE_T got = 0;
                        if (ReadProcessMemory(GetCurrentProcess(), shared, copy, sizeof(copy), &got) && got == sizeof(copy)) {
                            scaled = 0;
                            for (uint32_t at = g.from; g.to && at <= g.to; at += 4) {
                                if (at == 0x5C || at == 0x60) continue;
                                float* f = reinterpret_cast<float*>(copy + at);
                                if (std::isfinite(*f) && fabsf(*f) > 1e-4f && fabsf(*f) < 1e5f) *f *= 0.25f, scaled++;
                            }
                            found = true;
                        } else
                            slot = nullptr;
                    }
                auto hold = [&] {
                    if (slot && *slot != copy) {
                        if (*slot != shared) rewrites++;
                        *slot = copy;
                    }
                };
                place(car);
                for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
                VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 22.f, FALSE);
                for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
                v0[i] = ENTITY::GET_ENTITY_SPEED(car);
                const Vector3 start = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                pipeAsk(i == 0 ? "gripb-a" : "gripb-b", "pad LX=-1 RT 1200");
                auto angle = [&] { const Vector3 fv = ENTITY::GET_ENTITY_FORWARD_VECTOR(car); return atan2f(fv.y, fv.x) * 57.29578f; };
                float last = angle(), sum = 0;
                Vector3 was = start;
                ULONGLONG t0 = GetTickCount64(), lastAt = t0;
                while (GetTickCount64() - t0 < 1000) {
                    hold(), WAIT(0);
                    const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                    const float v = ENTITY::GET_ENTITY_SPEED(car);
                    if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(start, now) > 60.f || !(v < 50.f)) {
                        thrown[i] = true;
                        break;
                    }
                    const ULONGLONG at = GetTickCount64();
                    const float a = angle();
                    sum += fmodf(a - last + 540.f, 360.f) - 180.f;
                    if (at > lastAt + 8) {
                        const Vector3 fv = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
                        const float side = fabsf(-(now.x - was.x) * fv.y + (now.y - was.y) * fv.x) * 1000.f / static_cast<float>(at - lastAt);
                        slip[i] = std::max(slip[i], side);
                    }
                    last = a, lastAt = at, was = now;
                }
                total[i] = fabsf(sum), v1[i] = thrown[i] ? -1.f : ENTITY::GET_ENTITY_SPEED(car);
                if (slot && *slot == copy) *slot = shared;  // the shared block back before anything else
                slot = nullptr;
                vehicleHandlingReset(car);
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
                pump(800);
                const Entity gone = car;  // DELETE_ENTITY clears the handle it's given
                ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
                pump(800);
                if (ENTITY::DOES_ENTITY_EXIST(gone)) left++;
            }
            if (thrown[0] || thrown[1]) {
                snprintf(d, sizeof(d), "round %d of %s: a car gone, 60 m off or over 50 m/s (A %d, B %d); the copy let go at once", round + 1, g.what, thrown[0], thrown[1]);
                stInfo("gripblock: stopped a round", d);
            }
            const bool counts = seated[0] && seated[1] && total[1] >= 40.f;
            bad = counts ? 0 : bad + 1;
            if (left || bad >= 2 || ENTITY::IS_ENTITY_DEAD(p)) {
                snprintf(d, sizeof(d), "cars left after delete %d, rounds not counted running %d, the player dead %d: the part ends here", left, bad,
                         ENTITY::IS_ENTITY_DEAD(p));
                stInfo("gripblock: the run went off", d);
                off = true;
            }
            snprintf(d, sizeof(d),
                     "%s, round %d (%s, %d floats scaled, pointer put back by the game %d times, %s): A from %.1f m/s turned %.1f degrees in 1 s, most slip %.1f m/s, "
                     "speed after %.1f; B from %.1f turned %.1f, most slip %.1f, speed after %.1f",
                     g.what, round + 1, found ? "A on its own copy" : "block NOT found, A left alone", scaled, rewrites,
                     counts ? "counts" : (!seated[0] || !seated[1]) ? "NOT counted: the player not in a driver's seat" : "NOT counted: stock B turned under 40", v0[0], total[0], slip[0], v1[0], v0[1],
                     total[1], slip[1], v1[1]);
            stInfo("gripblock: a group on A's own copy, cornering at 22 m/s", d);
        }
    }
    check("gripblock: ran to the end (see the INFO lines)", true, "");
}
// ---- part "hblockscan": W21 research. The block at component+0x18 is the handling data's gearbox block (its floats
// follow the data's field order from +0x08), so grip and brakes live in the other blocks. Run 1 (w21dbg-a3c5503) found
// the tyre, axle and physics floats near the gearbox block, then stalled the game in a 1.2 GB region. Run 2: memory is
// copied out 4 MB at a time (resident pages only), with a frame after each copy. Pass 1 finds a few floats in a row
// from each block; pass 2 finds the pointers to just before each hit and to the gearbox block, with their place
// relative to the component, the entity and the gearbox block.
namespace hscan {
constexpr size_t kChunk = 4u << 20;
alignas(16) uint8_t g_buf[kChunk];
PSAPI_WORKING_SET_EX_INFORMATION g_ws[kChunk / 4096];
// Copies [A, A+kChunk) into g_buf, its pages not in memory (or not readable) as zeros. Returns the bytes copied.
size_t copyResident(const uint8_t* a) {
    for (size_t i = 0; i < kChunk / 4096; i++) g_ws[i].VirtualAddress = const_cast<uint8_t*>(a + i * 4096);
    if (!K32QueryWorkingSetEx(GetCurrentProcess(), g_ws, sizeof(g_ws))) return 0;
    size_t got = 0;
    for (size_t i = 0; i < kChunk / 4096; i++) {
        SIZE_T n = 0;
        if (!g_ws[i].VirtualAttributes.Valid || !ReadProcessMemory(GetCurrentProcess(), a + i * 4096, g_buf + i * 4096, 4096, &n) || n != 4096)
            memset(g_buf + i * 4096, 0, 4096);
        else
            got += 4096;
    }
    return got;
}
bool closeTo(float a, float b) { return fabsf(a - b) <= 1e-4f; }  // false for NaN
// Calls FN(chunk address, bytes copied) for every 4 MB of read-write memory outside this plugin, a frame after each.
template <class Fn> unsigned long long eachChunk(HMODULE self, Fn fn) {
    unsigned long long scanned = 0;
    MEMORY_BASIC_INFORMATION mi;
    for (uint8_t* a = reinterpret_cast<uint8_t*>(0x10000); VirtualQuery(a, &mi, sizeof(mi)) == sizeof(mi); a = static_cast<uint8_t*>(mi.BaseAddress) + mi.RegionSize) {
        if (static_cast<uint8_t*>(mi.BaseAddress) + mi.RegionSize < a) break;
        if (mi.State != MEM_COMMIT || !(mi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY)) || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || mi.AllocationBase == self) continue;
        for (size_t off = 0; off < mi.RegionSize; off += kChunk) {
            const uint8_t* at = static_cast<const uint8_t*>(mi.BaseAddress) + off;
            const size_t len = (std::min)(kChunk, mi.RegionSize - off);
            if (copyResident(at)) fn(at, len);
            scanned += len;
            WAIT(0);
        }
    }
    return scanned;
}
std::string rel(const char* name, uintptr_t p, uintptr_t base) {
    const long long dlt = (long long)(p - base);
    char s[48];
    snprintf(s, sizeof(s), "%s%s0x%llX", name, dlt < 0 ? "-" : "+", (unsigned long long)(dlt < 0 ? -dlt : dlt));
    return llabs(dlt) < 0x100000 ? std::string(s) + " " : std::string();
}
}  // namespace hscan
void selftestHBlockScan() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[900];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    Entity car{};
    spawnVehicle(kCar, vec(at.x + 5.f, at.y + 5.f, at.z + 0.5f), 0.f, &car);
    pump(2000);
    const uintptr_t game = (uintptr_t)getGameBase();
    uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
    uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    uintptr_t g = 0;
    SIZE_T got = 0;
    if (!c || !ReadProcessMemory(GetCurrentProcess(), c + 0x18, &g, sizeof(g), &got) || !g)
        return check("hblockscan: a car, its component and gearbox block", false, car.valid() ? "no component" : "no car");
    snprintf(d, sizeof(d), "entity %p, component %p, gearbox block %p", obj, c, (void*)g);
    stInfo("hblockscan: the car", d);
    struct Pat { const char* name; std::vector<float> f; };
    const Pat pats[] = {{"gearbox (control, expect gearbox+0x14)", {0.9f, 3.5f, 0.f, 0.f, 1.8f, 2.8f}},
                        {"chassis _0xEDF48412", {0.735f, 0.f, 30.f, 0.75f, 0.75f, 0.35f, 0.8f, 135.f, 135.f}},
                        {"axle _0xBDAF2DC0", {0.26f, 0.775f, -1.f, -1.f}},
                        {"tyre _0xCCF2259C", {-0.01f, -0.01f, -0.01f, -0.01f, 0.f, 0.f, 2.08f, 1.79f}},
                        {"physics _0xB4E0F8B0", {1565.f, 0.00051f}}};
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&copyResident), &self);
    auto where = [&](uintptr_t a) { return rel("c", a, (uintptr_t)c) + rel("entity", a, (uintptr_t)obj) + rel("gearbox", a, g); };
    // pass 1: the floats (a hit across a 4 MB edge is missed)
    struct Hit { int kind; uintptr_t a; };
    std::vector<Hit> hits;
    int perKind[5] = {};
    const unsigned long long mb = eachChunk(self, [&](const uint8_t* base, size_t len) {
        const float* f = reinterpret_cast<const float*>(g_buf);
        for (size_t i = 0; i + 9 < len / 4; i++)
            for (int k = 0; k < 5; k++) {
                const auto& pf = pats[k].f;
                if (f[i] != pf[0]) continue;
                size_t m = 1;
                while (m < pf.size() && closeTo(f[i + m], pf[m])) m++;
                if (m == pf.size() && perKind[k]++ < 16) hits.push_back({k, (uintptr_t)(base + i * 4)});
            }
    }) >> 20;
    for (const auto& h : hits) {
        snprintf(d, sizeof(d), "%s at %p %s", pats[h.kind].name, (void*)h.a, where(h.a).c_str());
        stInfo("hblockscan: floats found", d);
    }
    snprintf(d, sizeof(d), "%llu MB read; hits gearbox %d, chassis %d, axle %d, tyre %d, physics %d", mb, perKind[0], perKind[1], perKind[2], perKind[3], perKind[4]);
    stInfo("hblockscan: pass 1", d);
    // pass 2: pointers to [hit-0x40, hit] (a block starts a little before its first matched float) and to the gearbox block
    struct Want { const char* name; uintptr_t lo, hi, hit; int n; };
    std::vector<Want> wants{{"the gearbox block", g, g + 8, g, 0}};
    for (const auto& h : hits)
        if (h.kind) wants.push_back({pats[h.kind].name, h.a - 0x40, h.a, h.a, 0});
    int ptrs = 0;
    uintptr_t lo = ~uintptr_t(0), hi = 0;
    for (const auto& w : wants) lo = (std::min)(lo, w.lo), hi = (std::max)(hi, w.hi);
    eachChunk(self, [&](const uint8_t* base, size_t len) {
        const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
        for (size_t i = 0; i < len / 8; i++) {
            const uintptr_t v = q[i];
            if (v < lo || v > hi) continue;
            for (auto& w : wants)
                if (v >= w.lo && v <= w.hi && w.n++ < 8 && ptrs < 120) {
                    const uintptr_t a = (uintptr_t)(base + i * 8);
                    snprintf(d, sizeof(d), "to %s (hit %p, pointer hit-0x%llX) at %p %s", w.name, (void*)w.hit, (unsigned long long)(w.hit - v), (void*)a, where(a).c_str());
                    stInfo("hblockscan: pointer found", d), ptrs++;
                }
        }
    });
    snprintf(d, sizeof(d), "%d pointers logged for %zu targets", ptrs, wants.size());
    stInfo("hblockscan: pass 2", d);
    if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    check("hblockscan: ran to the end (see the INFO lines)", perKind[0] > 0, "");
}
// ---- part "hblockmap": W21 research, after hblockscan run 2 (w21dbg-59ee2ac). The handling store is the heap region
// that holds the gearbox block; entries there point at the physics block (+0) and the gearbox block (+0x10). Read that
// region only, 4 MB at a time: the blocks' floats (the chassis block by its middle, since the game may convert some of
// its fields) and every place that points at the gearbox block, each dumped as 16 pointers with what they point into.
// Then walk the car itself (entity and component, three deep) for pointers into any of the blocks found.
void selftestHBlockMap() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[1500];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    Entity car{};
    spawnVehicle(kCar, vec(at.x + 5.f, at.y + 5.f, at.z + 0.5f), 0.f, &car);
    pump(2000);
    const uintptr_t game = (uintptr_t)getGameBase();
    uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
    uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    uintptr_t g = 0;
    SIZE_T got = 0;
    MEMORY_BASIC_INFORMATION mi{};
    if (!c || !ReadProcessMemory(GetCurrentProcess(), c + 0x18, &g, sizeof(g), &got) || !g || !VirtualQuery((void*)g, &mi, sizeof(mi)))
        return check("hblockmap: a car, its component and gearbox block", false, car.valid() ? "no component" : "no car");
    snprintf(d, sizeof(d), "entity %p, component %p, gearbox block %p, store region %p (%zu MB)", obj, c, (void*)g, mi.BaseAddress, mi.RegionSize >> 20);
    stInfo("hblockmap: the car", d);
    struct Pat { const char* name; std::vector<float> f; };
    const Pat pats[] = {{"physics", {1565.f, 0.00051f}},
                        {"axle", {0.26f, 0.775f, -1.f, -1.f}},
                        {"tyre", {-0.01f, -0.01f, -0.01f, -0.01f, 0.f, 0.f, 2.08f, 1.79f}},
                        {"chassis(0.735,0)", {0.735f, 0.f}},
                        {"chassis(0.75,0.75,0.35,0.8)", {0.75f, 0.75f, 0.35f, 0.8f}}};
    struct Hit { int kind; uintptr_t a; };
    std::vector<Hit> hits{{-1, g}};
    std::vector<uintptr_t> toG;
    int perKind[5] = {};
    const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
    for (size_t off = 0; off < mi.RegionSize; off += kChunk) {
        const uint8_t* ch = base + off;
        const size_t len = (std::min)(kChunk, mi.RegionSize - off);
        if (copyResident(ch)) {
            const float* f = reinterpret_cast<const float*>(g_buf);
            for (size_t i = 0; i + 9 < len / 4; i++)
                for (int k = 0; k < 5; k++) {
                    const auto& pf = pats[k].f;
                    if (f[i] != pf[0]) continue;
                    size_t m = 1;
                    while (m < pf.size() && closeTo(f[i + m], pf[m])) m++;
                    if (m == pf.size() && perKind[k]++ < 12) hits.push_back({k, (uintptr_t)(ch + i * 4)});
                }
            const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
            for (size_t i = 0; i < len / 8; i++)
                if (q[i] == g && toG.size() < 12) toG.push_back((uintptr_t)(ch + i * 8));
        }
        WAIT(0);
    }
    // what a pointer points into: a block found (within 0x40 before its hit to 0x200 after), else nothing
    auto into = [&](uintptr_t v) -> std::string {
        for (const auto& h : hits)
            if (v + 0x40 >= h.a && v < h.a + 0x200) {
                char s[64];
                const long long dl = (long long)(v - h.a);
                snprintf(s, sizeof(s), "%s%s0x%llX", h.kind < 0 ? "gearbox" : pats[h.kind].name, dl < 0 ? "-" : "+", (unsigned long long)llabs(dl));
                return s;
            }
        return "";
    };
    for (const auto& h : hits) {
        if (h.kind < 0) continue;
        snprintf(d, sizeof(d), "%s at %p (gearbox%s0x%llX)", pats[h.kind].name, (void*)h.a, h.a < g ? "-" : "+", (unsigned long long)(h.a < g ? g - h.a : h.a - g));
        stInfo("hblockmap: floats in the store", d);
    }
    for (uintptr_t a : toG) {
        int n = snprintf(d, sizeof(d), "at %p:", (void*)a);
        for (int i = -8; i < 8 && n < (int)sizeof(d) - 80; i++) {
            uintptr_t v = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), (void*)(a + i * 8), &v, 8, &got)) continue;
            const std::string w = into(v);
            n += snprintf(d + n, sizeof(d) - n, " [%+d] %s", i * 8, w.empty() ? (v ? "." : "0") : w.c_str());
        }
        stInfo("hblockmap: a place that points at the gearbox block, 16 pointers around it", d);
    }
    // the walk from the car, NaN-free since it only compares pointers
    struct Node { const uint8_t* a; std::string path; };
    std::vector<Node> nodes{{obj, "entity"}, {c, "c"}};
    std::set<const uint8_t*> seen{obj, c};
    int found = 0;
    for (size_t i = 0, depthEnd = nodes.size(), depth = 0; i < nodes.size() && nodes.size() < 20000; i++) {
        if (i == depthEnd) depth++, depthEnd = nodes.size();
        if (depth >= 3) break;
        const uint8_t* nd = nodes[i].a;
        uintptr_t slot[0x80];
        if (!ReadProcessMemory(GetCurrentProcess(), nd, slot, sizeof(slot), &got) || got != sizeof(slot)) continue;
        for (uint32_t o = 0; o < 0x80; o++) {
            const uintptr_t v = slot[o];
            const std::string w = v ? into(v) : std::string();
            if (!w.empty() && found < 60) {
                snprintf(d, sizeof(d), "%s+0x%X -> %s", nodes[i].path.c_str(), o * 8, w.c_str());
                stInfo("hblockmap: the car points into a block", d), found++;
            }
            const uint8_t* qq = reinterpret_cast<const uint8_t*>(v);
            if (v < 0x10000 || (v & 7) || seen.count(qq)) continue;
            uint8_t probe;
            if (!ReadProcessMemory(GetCurrentProcess(), qq, &probe, 1, &got)) continue;
            seen.insert(qq);
            char s[24];
            snprintf(s, sizeof(s), "+0x%X>", o * 8);
            nodes.push_back({qq, nodes[i].path + s});
        }
        if ((i & 127) == 0) WAIT(0);
    }
    snprintf(d, sizeof(d), "%zu nodes walked, %d pointers into blocks; store hits physics %d, axle %d, tyre %d, chassis %d and %d; %zu places point at the gearbox block",
             nodes.size(), found, perKind[0], perKind[1], perKind[2], perKind[3], perKind[4], toG.size());
    stInfo("hblockmap: summary", d);
    if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    check("hblockmap: ran to the end (see the INFO lines)", !toG.empty(), "");
}
// ---- part "hblockdump": W21 research, after hblockmap (w21dbg-9081e7c). The car's component reaches blocks near the
// chassis floats through c+0x20>+0x8 (pointers every 0x30 from +0xE0), c+0x128>+0x8 and c+0x338. Dump what those point
// at, 64 floats from 0x40 before each, and the component's first 0x200 bytes as pointers, to match by hand against the
// handling data's axle, tyre and chassis fields.
void selftestHBlockDump() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[1600];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    Entity car{};
    spawnVehicle(kCar, vec(at.x + 5.f, at.y + 5.f, at.z + 0.5f), 0.f, &car);
    pump(2000);
    const uintptr_t game = (uintptr_t)getGameBase();
    uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
    uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    if (!c) return check("hblockdump: a car and its component", false, car.valid() ? "no component" : "no car");
    SIZE_T got = 0;
    auto rd = [&](uintptr_t a, void* out, size_t n) { return a >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), (void*)a, out, n, &got) && got == n; };
    auto follow = [&](std::initializer_list<uint32_t> offs) -> uintptr_t {  // c, then [x + off] for each but the last, + the last
        uintptr_t x = (uintptr_t)c;
        size_t i = 0;
        for (uint32_t o : offs) {
            if (++i == offs.size()) return x + o;
            if (!rd(x + o, &x, 8)) return 0;
        }
        return x;
    };
    {
        uintptr_t q[0x40] = {};
        rd((uintptr_t)c, q, sizeof(q));
        int n = snprintf(d, sizeof(d), "component %p:", c);
        for (int i = 0; i < 0x40 && n < (int)sizeof(d) - 24; i++) n += snprintf(d + n, sizeof(d) - n, " %X:%llX", i * 8, (unsigned long long)q[i]);
        stInfo("hblockdump: the component's first 0x200 bytes", d);
    }
    const struct { const char* name; std::initializer_list<uint32_t> path; } paths[] = {
        {"c+0x18 (gearbox, control)", {0x18, 0}},
        {"c+0x20>+0x8>+0xE0", {0x20, 0x8, 0xE0, 0}}, {"c+0x20>+0x8>+0x110", {0x20, 0x8, 0x110, 0}},
        {"c+0x20>+0x8>+0x140", {0x20, 0x8, 0x140, 0}}, {"c+0x20>+0x8>+0x170", {0x20, 0x8, 0x170, 0}},
        {"c+0x20>+0x8>+0x1A0", {0x20, 0x8, 0x1A0, 0}}, {"c+0x20>+0x8>+0x1D0", {0x20, 0x8, 0x1D0, 0}},
        {"c+0x120", {0x120, 0}}, {"c+0x128>+0x8>+0x1A0", {0x128, 0x8, 0x1A0, 0}},
        {"c+0x338>+0x8>+0x20", {0x338, 0x8, 0x20, 0}}, {"c+0x338>+0x8>+0x3B0", {0x338, 0x8, 0x3B0, 0}},
        {"c+0x338>+0x18>+0x8", {0x338, 0x18, 0x8, 0}}};
    for (const auto& pa : paths) {
        const uintptr_t t = follow(pa.path);
        float f[64] = {};
        if (!t || !rd(t - 0x40, f, sizeof(f))) {
            snprintf(d, sizeof(d), "%s: not readable (%p)", pa.name, (void*)t);
            stInfo("hblockdump: a target", d);
            continue;
        }
        int n = snprintf(d, sizeof(d), "%s -> %p, 64 floats from -0x40:", pa.name, (void*)t);
        for (int i = 0; i < 64 && n < (int)sizeof(d) - 16; i++) n += snprintf(d + n, sizeof(d) - n, " %.4g", f[i]);
        stInfo("hblockdump: a target", d);
    }
    if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    check("hblockdump: ran to the end (see the INFO lines)", true, "");
}
// ---- part "hblockwheels": W21 research, after hblockdump (w21dbg-f47ef98). The component is one 0x108-byte pool slot:
// +0x18 the gearbox block, then arrays of 7 (one a gear?) at +0x20, +0x28, +0x38, +0x48, +0x58, the first leading to
// torque curves. Grip and brakes are likelier on the wheels, which hang off the entity. So: the 7-arrays dumped, and the
// entity's first 0x2000 bytes searched for 4 pointers in a row into one region at a fixed stride or to equal-sized
// objects (a wheel list), each candidate's 4 targets dumped as 96 floats.
void selftestHBlockWheels() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[1800];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, FALSE);
    Entity car{};
    spawnVehicle(kCar, vec(at.x + 5.f, at.y + 5.f, at.z + 0.5f), 0.f, &car);
    pump(2000);
    const uintptr_t game = (uintptr_t)getGameBase();
    uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
    uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    if (!c) return check("hblockwheels: a car and its component", false, car.valid() ? "no component" : "no car");
    SIZE_T got = 0;
    auto rd = [&](uintptr_t a, void* out, size_t n) { return a >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), (void*)a, out, n, &got) && got == n; };
    auto floats = [&](const char* what, uintptr_t a, int n) {
        float f[96] = {};
        n = (std::min)(n, 96);
        if (!rd(a, f, n * 4)) {
            snprintf(d, sizeof(d), "%s %p: not readable", what, (void*)a);
            return stInfo("hblockwheels: floats", d);
        }
        int k = snprintf(d, sizeof(d), "%s %p:", what, (void*)a);
        for (int i = 0; i < n && k < (int)sizeof(d) - 16; i++) k += snprintf(d + k, sizeof(d) - k, " %.4g", f[i]);
        stInfo("hblockwheels: floats", d);
    };
    // the component's arrays: each element's first 0x40 bytes as pointers, and the floats at the first element
    for (uint32_t o : {0x20u, 0x28u, 0x38u, 0x48u, 0x58u}) {
        uintptr_t arr = 0, el[7] = {};
        if (!rd((uintptr_t)c + o, &arr, 8) || !rd(arr, el, sizeof(el))) continue;
        int k = snprintf(d, sizeof(d), "c+0x%X -> %p:", o, (void*)arr);
        for (int i = 0; i < 7; i++) k += snprintf(d + k, sizeof(d) - k, " %llX", (unsigned long long)el[i]);
        stInfo("hblockwheels: a component array (7 pointers)", d);
        char what[48];
        snprintf(what, sizeof(what), "c+0x%X[0], 64 floats", o);
        floats(what, el[0], 64);
        snprintf(what, sizeof(what), "c+0x%X itself, 32 floats", o);
        floats(what, arr, 32);
    }
    // the entity: 4 pointers in a row, all readable, at a fixed stride or into one 1 MB span
    static uintptr_t q[0x400];
    if (!rd((uintptr_t)obj, q, sizeof(q))) return check("hblockwheels: the entity reads", false, "");
    int lists = 0;
    for (int i = 0; i + 4 <= 0x400 && lists < 8; i++) {
        bool ok = true;
        for (int k = 0; k < 4 && ok; k++) {
            uint8_t b;
            ok = q[i + k] >= 0x10000 && !(q[i + k] & 7) && rd(q[i + k], &b, 1) && (k == 0 || q[i + k] != q[i + k - 1]);
        }
        if (!ok) continue;
        const long long s1 = (long long)(q[i + 1] - q[i]), s2 = (long long)(q[i + 2] - q[i + 1]), s3 = (long long)(q[i + 3] - q[i + 2]);
        uintptr_t lo = q[i], hi = q[i];
        for (int k = 1; k < 4; k++) lo = (std::min)(lo, q[i + k]), hi = (std::max)(hi, q[i + k]);
        if (!((s1 == s2 && s2 == s3) || hi - lo < 0x10000)) continue;
        snprintf(d, sizeof(d), "entity+0x%X: %llX %llX %llX %llX (strides %lld %lld %lld)", i * 8, (unsigned long long)q[i], (unsigned long long)q[i + 1],
                 (unsigned long long)q[i + 2], (unsigned long long)q[i + 3], s1, s2, s3);
        stInfo("hblockwheels: 4 pointers in a row", d);
        for (int k = 0; k < 4; k++) {
            char what[48];
            snprintf(what, sizeof(what), "entity+0x%X[%d], 96 floats", i * 8, k);
            floats(what, q[i + k], 96);
        }
        lists++, i += 3;
        WAIT(0);
    }
    if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    check("hblockwheels: ran to the end (see the INFO lines)", true, "");
}
// ---- part "gearblock": W21 research, after hblockwheels (w21dbg-c7fea6b). The component's +0x38 points at the 7 gear
// ratios (-3.06 2.36 1.44 1.1 0.86 0.69 0.58 on a banshee), with two per-gear arrays at +0x48 and +0x58. Are they the
// car's own (A and B at different addresses)? And does scaling A's forward ratios change how it gains speed? The player
// at full throttle from standing for 4 s, A then stock B, with A's forward ratios at 1, 0.6 and 1.6 times, written once
// before the drive and read back after it; the +0x48 and +0x58 arrays logged before and after.
void selftestGearBlock() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[1200];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("gearblock: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    pipeAsk("gear-connect", "pad CONNECT");
    const uintptr_t game = (uintptr_t)getGameBase();
    Entity car[2]{};
    float* ratios[2] = {};
    const float* arr48[2] = {};
    const float* arr58[2] = {};
    SIZE_T got = 0;
    for (int i = 0; i < 2; i++) {
        spawnVehicle(kCar, vec(node.x - 8.f * i, node.y, node.z + 0.5f), g_heading, &car[i]);
        pump(500);
        uint8_t* obj = car[i].valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car[i]) : nullptr;
        uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        uintptr_t q[3] = {};
        if (c && ReadProcessMemory(GetCurrentProcess(), c + 0x38, &q[0], 8, &got) && ReadProcessMemory(GetCurrentProcess(), c + 0x48, &q[1], 8, &got) &&
            ReadProcessMemory(GetCurrentProcess(), c + 0x58, &q[2], 8, &got)) {
            float f[7];
            if (q[0] && ReadProcessMemory(GetCurrentProcess(), (void*)q[0], f, sizeof(f), &got) && fabsf(f[0] + 3.06f) < 0.01f && fabsf(f[1] - 2.36f) < 0.01f)
                ratios[i] = reinterpret_cast<float*>(q[0]), arr48[i] = reinterpret_cast<const float*>(q[1]), arr58[i] = reinterpret_cast<const float*>(q[2]);
        }
    }
    auto seven = [&](const float* a) {
        static char s[160];
        float f[7] = {};
        if (!a || !ReadProcessMemory(GetCurrentProcess(), a, f, sizeof(f), &got)) return "not readable";
        snprintf(s, sizeof(s), "%.3g %.3g %.3g %.3g %.3g %.3g %.3g", f[0], f[1], f[2], f[3], f[4], f[5], f[6]);
        return (const char*)s;
    };
    snprintf(d, sizeof(d), "ratios A %p B %p (%s); A: %s", (void*)ratios[0], (void*)ratios[1], ratios[0] && ratios[0] != ratios[1] ? "each its own" : "SHARED or not found", seven(ratios[0]));
    stInfo("gearblock: the cars", d);
    snprintf(d, sizeof(d), "+0x48 A %p %s; B %p; +0x58 A %p %s; B %p", (void*)arr48[0], seven(arr48[0]), (void*)arr48[1], (void*)arr58[0], seven(arr58[0]), (void*)arr58[1]);
    stInfo("gearblock: the per-gear arrays", d);
    if (!ratios[0] || ratios[0] == ratios[1]) {
        for (auto& c : car) if (c.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&c));
        return check("gearblock: each car has its own gear ratios", false, d);
    }
    float stock[7];
    memcpy(stock, ratios[0], sizeof(stock));
    for (float scale : {1.f, 0.6f, 1.6f, 1.f}) {
        for (int g = 1; g < 7; g++) ratios[0][g] = stock[g] * scale;
        float each[2][4] = {}, top[2] = {};
        for (int i = 0; i < 2; i++) {
            if (!car[i].valid()) continue;
            PED::SET_PED_INTO_VEHICLE(p, car[i], -1);
            VEHICLE::SET_VEHICLE_ENGINE_ON(car[i], TRUE, TRUE, FALSE);
            pump(800);
            place(car[i]);
            pump(800);
            pipeAsk(i == 0 ? "gear-a" : "gear-b", "pad RT 4000");
            for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 4000;) {
                WAIT(0);
                const float v = ENTITY::GET_ENTITY_SPEED(car[i]);
                if (!(v < 70.f)) break;
                top[i] = std::max(top[i], v);
                const ULONGLONG el = GetTickCount64() - t0;
                for (int k = 0; k < 4; k++)
                    if (el >= ULONGLONG(k + 1) * 1000 - 20 && each[i][k] == 0) each[i][k] = v;
            }
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
            pump(800);
        }
        char after[160];
        snprintf(after, sizeof(after), "%s", seven(ratios[0]));
        snprintf(d, sizeof(d), "A's forward ratios at %.1f times: A %.1f %.1f %.1f %.1f top %.1f | B %.1f %.1f %.1f %.1f top %.1f; A's ratios after the drives %s; A's +0x48 %s; +0x58 %s",
                 scale, each[0][0], each[0][1], each[0][2], each[0][3], top[0], each[1][0], each[1][1], each[1][2], each[1][3], top[1], after, seven(arr48[0]), seven(arr58[0]));
        stInfo("gearblock: 4 s at full throttle from standing, speed at 1 2 3 4 s", d);
    }
    memcpy(ratios[0], stock, sizeof(stock));
    for (auto& c : car) if (c.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&c));
    check("gearblock: ran to the end (see the INFO lines)", true, "");
}
// ---- part "tyrediff": W21 research. Grip and brakes aren't in the gearbox block or the component, and no wheel list sat in
// the entity's first bytes. So find wheel 0 by what changes when its tyre bursts: the entity's first 0x2000 bytes and
// everything they point to, two deep (0x400 bytes each), read three times: twice 0.5 s apart standing still (the
// control: what moves by itself), then after SET_VEHICLE_TYRE_BURST on wheel 0. Floats that changed only with the burst
// are logged with their path, then whether SET_VEHICLE_TYRE_FIXED puts them back.
void selftestTyreDiff() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    char d[900];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    // run 2: run 1's car drifted 40 m while read and its tyre never burst, so the car stands on the road node, frozen,
    // its tyres allowed to burst, and the burst is onto the rim, on the first of wheels 0, 1, 4, 5 that reads burst
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("tyrediff: a road", false, "no node");
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    Entity car{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), heading[0], &car);
    pump(1000);
    if (car.valid()) VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(car, FALSE, 0, FALSE);
    pump(2000);
    if (car.valid()) ENTITY::FREEZE_ENTITY_POSITION(car, TRUE), VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(car, TRUE);
    pump(1000);
    const uintptr_t game = (uintptr_t)getGameBase();
    uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
    if (!obj) return check("tyrediff: a car", false, "no car");
    SIZE_T got = 0;
    struct Node { uintptr_t a; uint32_t len; std::string path; };
    std::vector<Node> nodes{{(uintptr_t)obj, 0x2000, "entity"}};
    std::set<uintptr_t> seen{(uintptr_t)obj};
    for (size_t i = 0, depthEnd = 1, depth = 0; i < nodes.size() && nodes.size() < 4000; i++) {
        if (i == depthEnd) depth++, depthEnd = nodes.size();
        if (depth >= 2) break;
        std::vector<uintptr_t> q(nodes[i].len / 8);
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)nodes[i].a, q.data(), q.size() * 8, &got)) continue;
        for (size_t o = 0; o < q.size(); o++) {
            const uintptr_t v = q[o];
            uint8_t b;
            if (v < 0x10000 || (v & 7) || seen.count(v) || !ReadProcessMemory(GetCurrentProcess(), (void*)v, &b, 1, &got)) continue;
            seen.insert(v);
            char s[24];
            snprintf(s, sizeof(s), "+0x%zX>", o * 8);
            nodes.push_back({v, 0x400, nodes[i].path + s});
        }
        if ((i & 63) == 0) WAIT(0);
    }
    auto snap = [&](std::vector<std::vector<float>>& out) {
        out.assign(nodes.size(), {});
        for (size_t i = 0; i < nodes.size(); i++) {
            out[i].resize(nodes[i].len / 4);
            if (!ReadProcessMemory(GetCurrentProcess(), (void*)nodes[i].a, out[i].data(), nodes[i].len, &got)) out[i].clear();
        }
    };
    std::vector<std::vector<float>> s0, s1, s2, s3;
    snap(s0);
    pump(500);
    snap(s1);
    int wheel = -1;
    BOOL burst0 = FALSE, burst1 = FALSE;
    for (int w : {0, 1, 4, 5}) {
        burst0 = VEHICLE::IS_VEHICLE_TYRE_BURST(car, w, FALSE);
        VEHICLE::SET_VEHICLE_TYRE_BURST(car, w, TRUE, 1000.f);
        pump(500);
        burst1 = VEHICLE::IS_VEHICLE_TYRE_BURST(car, w, FALSE);
        if (burst1) { wheel = w; break; }
    }
    snap(s2);
    VEHICLE::SET_VEHICLE_TYRE_FIXED(car, wheel < 0 ? 0 : wheel);
    pump(500);
    snap(s3);
    const BOOL burst2 = VEHICLE::IS_VEHICLE_TYRE_BURST(car, wheel < 0 ? 0 : wheel, FALSE);
    snprintf(d, sizeof(d), "%zu objects read; the first wheel that burst: %d; burst before %d, after the burst %d, after the fix %d", nodes.size(), wheel, burst0, burst1, burst2);
    stInfo("tyrediff: setup", d);
    int shown = 0;
    for (size_t i = 0; i < nodes.size() && shown < 80; i++) {
        if (s0[i].empty() || s1[i].size() != s0[i].size() || s2[i].size() != s0[i].size() || s3[i].size() != s0[i].size()) continue;
        for (size_t k = 0; k < s0[i].size() && shown < 80; k++) {
            const uint32_t* u0 = reinterpret_cast<const uint32_t*>(&s0[i][k]);
            const uint32_t* u1 = reinterpret_cast<const uint32_t*>(&s1[i][k]);
            const uint32_t* u2 = reinterpret_cast<const uint32_t*>(&s2[i][k]);
            const uint32_t* u3 = reinterpret_cast<const uint32_t*>(&s3[i][k]);
            if (*u0 != *u1 || *u2 == *u1) continue;  // moved by itself, or not by the burst
            snprintf(d, sizeof(d), "%s+0x%zX: %g -> %g (bits %08X -> %08X), after the fix %g (%s)", nodes[i].path.c_str(), k * 4, s1[i][k], s2[i][k], *u1, *u2,
                     s3[i][k], *u3 == *u1 ? "back" : "not back");
            stInfo("tyrediff: changed with the burst", d), shown++;
        }
    }
    if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    check("tyrediff: ran to the end (see the INFO lines)", burst1 && !burst0, "");
}
// ---- part "wheeldump": W21 research. IS_VEHICLE_TYRE_BURST's code (build 1.0.2.1: handler +0x4A8AAF0, body +0x4AA6B90)
// gives the wheels: W = f(+0x515D910)(entity+0x9C id), a component of its own pool; wheel = f(+0x52EB880)(W, tag), which
// is W+0x98's pointer list indexed by the byte at W+0xC8+(tag-0x1E); wheel index n's tag from the table at +0x66CEA50
// (0x1E 0x1F 0x22 0x23 0x20 0x21); the wheel's tyre at wheel+0x12E8, and the tyre's health is [tyre+8] (else
// [[tyre]+0x10]+8) less tyre+0x10. Dump W's first 0x100 bytes, wheels 0 and 2 (front and rear on the left?) as floats
// 64 to a line, and each one's tyre with what it points at, to match against the handling file's axle and tyre values.
void selftestWheelDump() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[1200];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("wheeldump: a road", false, "no node");
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    Entity car{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), heading[0], &car);
    pump(3000);
    const uintptr_t game = (uintptr_t)getGameBase();
    uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
    uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    if (!w) return check("wheeldump: a car and its wheel component", false, obj ? "no wheel component" : "no car");
    SIZE_T got = 0;
    auto rd = [&](uintptr_t a, void* out, size_t n) { return a >= 0x10000 && ReadProcessMemory(GetCurrentProcess(), (void*)a, out, n, &got) && got == n; };
    auto floats = [&](const char* what, uintptr_t a, uint32_t from, int n) {
        float f[64] = {};
        n = (std::min)(n, 64);
        if (!rd(a + from, f, n * 4)) {
            snprintf(d, sizeof(d), "%s+0x%X (%p): not readable", what, from, (void*)a);
            return stInfo("wheeldump: floats", d);
        }
        int k = snprintf(d, sizeof(d), "%s+0x%X:", what, from);
        for (int i = 0; i < n && k < (int)sizeof(d) - 16; i++) k += snprintf(d + k, sizeof(d) - k, " %.4g", f[i]);
        stInfo("wheeldump: floats", d);
    };
    {
        uintptr_t q[0x20] = {};
        rd((uintptr_t)w, q, sizeof(q));
        int k = snprintf(d, sizeof(d), "W %p:", w);
        for (int i = 0; i < 0x20; i++) k += snprintf(d + k, sizeof(d) - k, " %X:%llX", i * 8, (unsigned long long)q[i]);
        stInfo("wheeldump: the wheel component's first 0x100 bytes", d);
    }
    const uint32_t tags[] = {0x1E, 0x22};
    for (int n = 0; n < 2; n++) {
        uint8_t* wheel = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tags[n]);
        snprintf(d, sizeof(d), "wheel index %d (tag 0x%X) at %p", n * 2, tags[n], wheel);
        stInfo("wheeldump: a wheel", d);
        if (!wheel) continue;
        char what[32];
        snprintf(what, sizeof(what), "wheel%d", n * 2);
        for (uint32_t from = 0; from < 0x1300; from += 0x100) floats(what, (uintptr_t)wheel, from, 64), WAIT(0);
        uintptr_t tyre = 0, t[4] = {};
        rd((uintptr_t)wheel + 0x12E8, &tyre, 8);
        rd(tyre, t, sizeof(t));
        snprintf(d, sizeof(d), "wheel%d's tyre %p: [0] %llX [8] %llX [0x10] %llX [0x18] %llX", n * 2, (void*)tyre, (unsigned long long)t[0], (unsigned long long)t[1],
                 (unsigned long long)t[2], (unsigned long long)t[3]);
        stInfo("wheeldump: a tyre", d);
        snprintf(what, sizeof(what), "tyre%d", n * 2);
        floats(what, tyre, 0, 64);
        snprintf(what, sizeof(what), "[tyre%d]", n * 2);
        floats(what, t[0], 0, 64);
        uintptr_t def = 0;
        if (rd(t[0] + 0x10, &def, 8)) {
            snprintf(what, sizeof(what), "[[tyre%d]+0x10]", n * 2);
            floats(what, def, 0, 64);
        }
        snprintf(what, sizeof(what), "[tyre%d+8]", n * 2);
        floats(what, t[1], 0, 16);
    }
    if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    check("wheeldump: ran to the end (see the INFO lines)", true, "");
}
// ---- part "wheelgrip": W21 research, after wheeldump (w21dbg-c79d30a). Each car has its own wheel objects (the wheel
// component's +0x98 list, count at +0x90), and wheel 0 holds steady groups of floats that may be its grip, tyre and brake
// values. A group at a quarter on all of car A's wheels, written again each frame, against stock B: cornering at 22 m/s
// (pad LX=-1 RT 1 s: the turn and the most sideways slip, as gripblock) and braking from 14 m/s (pad LT 2 s: the time
// and distance to stop, as brakeblock). Fresh cars each round, the values put back before a car is deleted.
struct WheelGroup { uint32_t from, to; const char* what; float scale = 0.25f; };
void wheelGripRun(const char* name, const std::vector<WheelGroup>& groups);
void selftestWheelGrip() {
    wheelGripRun("wheelgrip", {{0, 0, "control"}, {0xA7C, 0xA94, "+0xA7C..+0xA94"}, {0xB00, 0xB10, "+0xB00..+0xB10"}, {0xB70, 0xBBC, "+0xB70..+0xBBC"},
                               {0xBC0, 0xBE8, "+0xBC0..+0xBE8"}, {0x1090, 0x10A0, "+0x1090..+0x10A0"}, {0x1284, 0x12A4, "+0x1284..+0x12A4"}, {0, 0, "control"}});
}
// wheelgrip run 1 (w21dbg-9449e04): +0xB00..+0xB10 at a quarter cut A's turn to 27 degrees and it didn't stop in 2 s;
// +0xB70..+0xBBC doubled its stopping (1.59 s, 11.1 m against 0.69, 4.9) and its slip (15 m/s against 4). So each one
// by itself, in two shorter runs (run 1's last two rounds lost the steering).
void selftestWheelGrip2a() {
    wheelGripRun("wheelgrip2a", {{0, 0, "control"}, {0xB00, 0xB00, "+0xB00"}, {0xB04, 0xB04, "+0xB04"}, {0xB08, 0xB08, "+0xB08"},
                                 {0xB0C, 0xB0C, "+0xB0C"}, {0xB10, 0xB10, "+0xB10"}, {0, 0, "control"}});
}
void selftestWheelGrip2b() {
    wheelGripRun("wheelgrip2b", {{0, 0, "control"}, {0xB70, 0xB7C, "+0xB70..+0xB7C"}, {0xB80, 0xB8C, "+0xB80..+0xB8C"}, {0xB90, 0xBAC, "+0xB90..+0xBAC"},
                                 {0xBB0, 0xBBC, "+0xBB0..+0xBBC"}, {0, 0, "control"}});
}
// wheelgrip2 (w21dbg-d9a6869): at a quarter, +0xB00 (0.99) turned A 34 degrees against 70 and doubled its braking, +0xB08
// (1) spun it (141 degrees) and it never stopped, +0xB0C (1) turned it only 19 but stopped it in 0.31 s against 0.66;
// +0xBB0..+0xBBC doubled the braking. So: those three at half (milder, to see a scale and not a cliff), and the last
// group one float at a time.
void selftestWheelGrip3a() {
    wheelGripRun("wheelgrip3a", {{0, 0, "control"}, {0xB08, 0xB08, "+0xB08 at half", 0.5f}, {0xB00, 0xB00, "+0xB00 at half", 0.5f},
                                 {0xB0C, 0xB0C, "+0xB0C at half", 0.5f}, {0, 0, "control"}});
}
void selftestWheelGrip3b() {
    wheelGripRun("wheelgrip3b", {{0, 0, "control"}, {0xBB0, 0xBB0, "+0xBB0"}, {0xBB4, 0xBB4, "+0xBB4"}, {0xBB8, 0xBB8, "+0xBB8"},
                                 {0xBBC, 0xBBC, "+0xBBC"}, {0, 0, "control"}});
}
// ---- part "brakediff": W21 research. Grip is +0xB08 of each wheel (on main); brake force isn't in the wheel groups
// tried. So find what in wheel 0 (and wheel 2, a rear one) moves with the brake: the player rolls the car at 12 m/s,
// 0.6 s coasting, then 0.6 s with the pad's brake (LT) held, the wheel's 0x1300 bytes read each frame. A float whose
// range while braking doesn't overlap its range while coasting is logged with both ranges (60 at most a wheel).
void selftestBrakeDiff() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[600];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("brakediff: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    pipeAsk("bdiff-connect", "pad CONNECT");
    Entity car{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
    if (!car.valid()) return check("brakediff: a car", false, "none");
    VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
    PED::SET_PED_INTO_VEHICLE(p, car, -1);
    pump(1000);
    const uintptr_t game = (uintptr_t)getGameBase();
    uint8_t* obj = reinterpret_cast<LookupFn>(game + 0xD35050)(&car);
    uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    uint8_t* wheels[2] = {w ? reinterpret_cast<WheelFn>(game + 0x52EB880)(w, 0x1E) : nullptr, w ? reinterpret_cast<WheelFn>(game + 0x52EB880)(w, 0x20) : nullptr};
    if (!wheels[0]) return check("brakediff: the wheels", false, "none");
    static constexpr int kN = 0x1300 / 4;
    static float lo[2][2][kN], hi[2][2][kN];  // [phase][wheel][float]
    for (auto& a : lo) for (auto& b : a) for (float& f : b) f = 1e30f;
    for (auto& a : hi) for (auto& b : a) for (float& f : b) f = -1e30f;
    place(car);
    pump(500);
    VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 12.f, FALSE);
    pump(200);
    const float v0 = ENTITY::GET_ENTITY_SPEED(car);
    auto sample = [&](int phase, int ms) {
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < (ULONGLONG)ms;) {
            WAIT(0);
            for (int k = 0; k < 2; k++) {
                if (!wheels[k]) continue;
                float f[kN];
                SIZE_T got = 0;
                if (!ReadProcessMemory(GetCurrentProcess(), wheels[k], f, sizeof(f), &got) || got != sizeof(f)) continue;
                for (int i = 0; i < kN; i++)
                    if (std::isfinite(f[i])) lo[phase][k][i] = std::min(lo[phase][k][i], f[i]), hi[phase][k][i] = std::max(hi[phase][k][i], f[i]);
            }
        }
    };
    sample(0, 600);
    const float v1 = ENTITY::GET_ENTITY_SPEED(car);
    pipeAsk("bdiff-brake", "pad LT 900");
    pump(150);
    sample(1, 600);
    const float v2 = ENTITY::GET_ENTITY_SPEED(car);
    snprintf(d, sizeof(d), "speed %.1f at the start, %.1f after coasting 0.6 s, %.1f after braking 0.6 s; wheels %p and %p", v0, v1, v2, wheels[0], wheels[1]);
    stInfo("brakediff: the drive", d);
    for (int k = 0; k < 2; k++) {
        int shown = 0;
        for (int i = 0; i < kN && shown < 60; i++) {
            if (!wheels[k] || lo[0][k][i] > hi[0][k][i] || lo[1][k][i] > hi[1][k][i]) continue;
            const float span = std::max(fabsf(hi[0][k][i]), fabsf(hi[1][k][i])) * 0.02f + 1e-4f;
            if (lo[1][k][i] > hi[0][k][i] + span || hi[1][k][i] < lo[0][k][i] - span) {
                snprintf(d, sizeof(d), "wheel %s +0x%X: coasting %.5g to %.5g, braking %.5g to %.5g", k ? "2 (rear, tag 0x20)" : "0 (tag 0x1E)", i * 4,
                         lo[0][k][i], hi[0][k][i], lo[1][k][i], hi[1][k][i]);
                stInfo("brakediff: moves with the brake", d), shown++;
            }
        }
        WAIT(0);
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, vec(node.x + 6.f, node.y + 6.f, node.z + 1.f), FALSE, FALSE, FALSE, 0.f);
    pump(800);
    ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    check("brakediff: ran to the end (see the INFO lines)", v2 < v1, "");
}

// ---- part "chassisbrake": W21 research, after brakediff (w21dbg-19e9e08: nothing steady in a wheel tracks a brake
// setting). hblockmap found one place in the handling store that points at the car's gearbox block, and its +0x20 points
// at a block with the data's chassis floats (0.75, 0.75, 0.35, 0.8) at +0x14, so fields from +0x08 as in the gearbox
// block. Find that block again, dump it, then scale its fields one at a time to a quarter (the shared block, so every
// banshee; put back right after each round) and brake a fresh car from 14 m/s with pad LT, as brakeblock did.
void selftestChassisBrake() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[1500];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("chassisbrake: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    Entity car{};
    spawnVehicle(kCar, vec(aside.x + 5.f, aside.y + 5.f, aside.z), 0.f, &car);
    pump(1500);
    uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
    uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    uintptr_t g = 0;
    SIZE_T got = 0;
    MEMORY_BASIC_INFORMATION mi{};
    if (!c || !ReadProcessMemory(GetCurrentProcess(), c + 0x18, &g, sizeof(g), &got) || !g || !VirtualQuery((void*)g, &mi, sizeof(mi)))
        return check("chassisbrake: a car, its component and gearbox block", false, car.valid() ? "no component" : "no car");
    std::vector<uintptr_t> toG;  // the car stays until the block is read: hblockmap kept its car, run 1 deleted it and found no place
    const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
    for (size_t off = 0; off < mi.RegionSize && toG.size() < 8; off += kChunk) {
        const size_t len = (std::min)(kChunk, mi.RegionSize - off);
        if (copyResident(base + off)) {
            const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
            for (size_t i = 0; i < len / 8; i++)
                if (q[i] == g && toG.size() < 8) toG.push_back((uintptr_t)(base + off + i * 8));
        }
        WAIT(0);
    }
    float* blk = nullptr;
    uintptr_t spot = 0;
    for (uintptr_t a : toG) {
        uintptr_t v[12] = {};
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(a - 0x20), v, sizeof(v), &got) || got != sizeof(v)) continue;
        int n = snprintf(d, sizeof(d), "at %p (gearbox %p):", (void*)a, (void*)g);
        for (int i = 0; i < 12; i++) n += snprintf(d + n, sizeof(d) - n, " [%+d] %p", i * 8 - 0x20, (void*)v[i]);
        stInfo("chassisbrake: a place that points at the gearbox block", d);
        float f[2] = {};
        if (!blk && v[8] && ReadProcessMemory(GetCurrentProcess(), (void*)(v[8] + 0x14), f, sizeof(f), &got) && got == sizeof(f) && closeTo(f[0], 0.75f) && closeTo(f[1], 0.75f))
            blk = reinterpret_cast<float*>(v[8]), spot = a;
    }
    snprintf(d, sizeof(d), "gearbox %p, store region %p (%zu MB), %zu places point at the gearbox block, chassis block %p", (void*)g, mi.BaseAddress, mi.RegionSize >> 20, toG.size(), (void*)blk);
    stInfo("chassisbrake: the scan", d);
    if (!blk) {
        if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
        return check("chassisbrake: the chassis block (+0x20 of a place pointing at the gearbox block, 0.75 0.75 at +0x14)", false, toG.empty() ? "no place" : "no match");
    }
    alignas(16) float stock[0x80 / 4] = {};
    if (!ReadProcessMemory(GetCurrentProcess(), blk, stock, sizeof(stock), &got) || got != sizeof(stock)) {
        if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
        return check("chassisbrake: reading the chassis block", false, "unreadable");
    }
    {
        int n = snprintf(d, sizeof(d), "at %p:", (void*)blk);
        for (int i = 2; i < 0x80 / 4; i++) n += snprintf(d + n, sizeof(d) - n, " +0x%X %.5g", i * 4, stock[i]);
        stInfo("chassisbrake: the chassis block", d);
    }
    // The place that points at the gearbox block is the car's own (run 1 deleted its car first and found none) and
    // the chassis block sits 0x500 after it, so both belong to this car: run 2 deleted the car and then wrote into the
    // freed block, and the game crashed. So one car for the whole part, written only while it and its place still hold.
    auto holds = [&] {
        uintptr_t v[5] = {};
        return car.valid() && ENTITY::DOES_ENTITY_EXIST(car) && ReadProcessMemory(GetCurrentProcess(), (void*)spot, v, sizeof(v), &got) && got == sizeof(v) && v[0] == g &&
               v[4] == (uintptr_t)blk;
    };
    {  // how the car reaches its place: a walk from the entity and component, three deep, reads only
        struct Node { const uint8_t* a; std::string path; };
        std::vector<Node> nodes{{obj, "entity"}, {c, "c"}};
        std::set<const uint8_t*> seen{obj, c};
        int found = 0;
        for (size_t i = 0, depthEnd = nodes.size(), depth = 0; i < nodes.size() && nodes.size() < 20000; i++) {
            if (i == depthEnd) depth++, depthEnd = nodes.size();
            if (depth >= 3) break;
            uintptr_t slot[0x100];
            if (!ReadProcessMemory(GetCurrentProcess(), nodes[i].a, slot, sizeof(slot), &got) || got != sizeof(slot)) continue;
            for (uint32_t o = 0; o < 0x100; o++) {
                const uintptr_t v = slot[o];
                if (v + 0x40 >= spot && v < (uintptr_t)blk + 0x80 && found < 20) {
                    snprintf(d, sizeof(d), "%s+0x%X -> place%+lld", nodes[i].path.c_str(), o * 8, (long long)(v - spot));
                    stInfo("chassisbrake: the car points at its place", d), found++;
                }
                const uint8_t* qq = reinterpret_cast<const uint8_t*>(v);
                if (v < 0x10000 || (v & 7) || seen.count(qq)) continue;
                uint8_t probe;
                if (!ReadProcessMemory(GetCurrentProcess(), qq, &probe, 1, &got)) continue;
                seen.insert(qq);
                char s[24];
                snprintf(s, sizeof(s), "+0x%X>", o * 8);
                nodes.push_back({qq, nodes[i].path + s});
            }
            if ((i & 127) == 0) WAIT(0);
        }
        snprintf(d, sizeof(d), "%zu nodes walked, %d pointers at the place or its chassis block", nodes.size(), found);
        stInfo("chassisbrake: the walk", d);
    }
    pipeAsk("chassisb-connect", "pad CONNECT");
    VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
    PED::SET_PED_INTO_VEHICLE(p, car, -1);
    pump(800);
    int bBad = 0;
    bool off = false;
    std::vector<int> fields{-1};
    for (int i = 2; i < 0x60 / 4; i++)
        if (std::isfinite(stock[i]) && fabsf(stock[i]) > 1e-4f && fabsf(stock[i]) < 1e5f) fields.push_back(i);
    fields.push_back(-1);
    for (int fi : fields) {
        if (off) break;
        for (int round = 0; round < 2 && !off; round++) {
            if (!holds()) {
                stInfo("chassisbrake: the run went off", "the car or its place is gone: nothing more is written");
                off = true;
                break;
            }
            float stopM = 0, stopS = -1, half = 0, v0 = 0;
            bool thrown = false;
            VEHICLE::SET_VEHICLE_FIXED(car);
            place(car);
            pump(500);
            if (fi >= 0) blk[fi] = stock[fi] * 0.25f;
            pump(300);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 14.f, FALSE);
            pump(200);
            const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            v0 = ENTITY::GET_ENTITY_SPEED(car);
            pipeAsk("chassisb-brake", "pad LT 2000");
            const ULONGLONG t0 = GetTickCount64();
            while (GetTickCount64() - t0 < 2000) {
                WAIT(0);
                const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                const float v = ENTITY::GET_ENTITY_SPEED(car);
                if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 60.f || !(v < 50.f)) {
                    thrown = true;
                    break;
                }
                const ULONGLONG el = GetTickCount64() - t0;
                if (el >= 480 && half == 0) half = v;
                if (stopS < 0 && v < 0.3f) stopS = el / 1000.f, stopM = flat(from, now);
            }
            if (fi >= 0 && holds()) blk[fi] = stock[fi];  // the car's own block back before anything else
            if (!thrown && stopS < 0) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
            if (fi < 0) bBad = stopS < 0 || v0 < 10.f ? bBad + 1 : 0;
            if (bBad >= 2 || thrown) {
                snprintf(d, sizeof(d), "control didn't stop %d rounds running, thrown %d: the part ends here", bBad, thrown);
                stInfo("chassisbrake: the run went off", d);
                off = true;
            }
            if (fi < 0)
                snprintf(d, sizeof(d), "control, round %d: from %.1f m/s, %.1f after 0.5 s, stopped in %.2f s and %.1f m (-1: not in 2 s)", round + 1, v0, half, stopS, stopM);
            else
                snprintf(d, sizeof(d), "+0x%X %.5g at a quarter, round %d: from %.1f m/s, %.1f after 0.5 s, stopped in %.2f s and %.1f m (-1: not in 2 s)", fi * 4, stock[fi], round + 1, v0, half,
                         stopS, stopM);
            stInfo("chassisbrake: braking from 14 m/s", d);
        }
    }
    float now[0x80 / 4] = {};
    const bool alive = holds();
    const bool back = alive && ReadProcessMemory(GetCurrentProcess(), blk, now, sizeof(now), &got) && !memcmp(now, stock, sizeof(now));
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(800);
    if (car.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
    check("chassisbrake: ran to the end, the car's chassis block as it was (see the INFO lines)", back && !off, back ? "" : alive ? "the block differs from its stock copy" : "the car went first");
}

// ---- part "chassisbrake2": W21 research, after chassisbrake (w21dbg-0076851: no chassis field at a quarter changed
// braking from 12.6 m/s; quarter grip had doubled the stop, so the tyres may decide it). Here the car's wheels are held
// at grip 2.0 each frame, the fields go to a tenth, and the car brakes from 20 m/s for up to 3 s. +0xC is 1/+0x8
// (1.3605 = 1/0.735), so the two move together. Then a second car made after a write: the model's own copies of the
// block (the store's exact matches of the car's block, not the car's) get +0x8 at a tenth before the car is made,
// and are put back as soon as it is; the new car's block says whether it was copied at creation, and it brakes.
void selftestChassisBrake2() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[1500];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("chassisbrake2: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    SIZE_T got = 0;
    auto objOf = [&](Entity& v) { return v.valid() && ENTITY::DOES_ENTITY_EXIST(v) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&v) : nullptr; };
    auto gearboxOf = [&](Entity& v) -> uintptr_t {
        uint8_t* obj = objOf(v);
        uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        uintptr_t g = 0;
        return c && ReadProcessMemory(GetCurrentProcess(), c + 0x18, &g, sizeof(g), &got) ? g : 0;
    };
    // the car's grips, looked up again every time it's called (a car gone gives none)
    auto grips = [&](Entity& v, float* out[4]) {
        uint8_t* obj = objOf(v);
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) {
                float* gp = reinterpret_cast<float*>(wh + 0xB08);
                if (std::isfinite(*gp) && *gp > 0.f && *gp < 10.f) out[n++] = gp;
            }
        return n;
    };
    MEMORY_BASIC_INFORMATION mi{};
    // every place in the gearbox block's region that points at it
    auto placesOf = [&](uintptr_t g) {
        std::vector<uintptr_t> out;
        if (!VirtualQuery((void*)g, &mi, sizeof(mi))) return out;
        const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
        for (size_t off = 0; off < mi.RegionSize && out.size() < 8; off += kChunk) {
            const size_t len = (std::min)(kChunk, mi.RegionSize - off);
            if (copyResident(base + off)) {
                const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
                for (size_t i = 0; i < len / 8; i++)
                    if (q[i] == g && out.size() < 8) out.push_back((uintptr_t)(base + off + i * 8));
            }
            WAIT(0);
        }
        return out;
    };
    auto blockAt = [&](uintptr_t place) -> float* {
        uintptr_t b = 0;
        float f[2] = {};
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(place + 0x20), &b, sizeof(b), &got) || !b) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(b + 0x14), f, sizeof(f), &got) || !closeTo(f[0], 0.75f) || !closeTo(f[1], 0.75f)) return nullptr;
        return reinterpret_cast<float*>(b);
    };
    Entity a{};
    spawnVehicle(kCar, vec(aside.x + 5.f, aside.y + 5.f, aside.z), 0.f, &a);
    pump(1500);
    const uintptr_t g = gearboxOf(a);
    if (!g) return check("chassisbrake2: a car and its gearbox block", false, a.valid() ? "no component" : "no car");
    uintptr_t spotA = 0;
    float* blkA = nullptr;
    for (uintptr_t s : placesOf(g))
        if (!blkA && (blkA = blockAt(s))) spotA = s;
    snprintf(d, sizeof(d), "gearbox %p, store region %p (%zu MB), car A's place %p, chassis block %p", (void*)g, mi.BaseAddress, mi.RegionSize >> 20, (void*)spotA, (void*)blkA);
    stInfo("chassisbrake2: the scan", d);
    if (!blkA) {
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
        return check("chassisbrake2: car A's chassis block", false, "not found");
    }
    alignas(16) float stock[0x60 / 4] = {};
    ReadProcessMemory(GetCurrentProcess(), blkA, stock, sizeof(stock), &got);
    auto holds = [&](Entity& v, uintptr_t spot, float* blk) {
        uintptr_t q[5] = {};
        return objOf(v) && ReadProcessMemory(GetCurrentProcess(), (void*)spot, q, sizeof(q), &got) && got == sizeof(q) && q[0] == g && q[4] == (uintptr_t)blk;
    };
    float* gA[4];
    const int nA = grips(a, gA);
    const float gripStock = nA ? *gA[0] : 1.f;
    pipeAsk("chassisb2-connect", "pad CONNECT");
    int bad = 0;
    bool off = false;
    // one round: the car repaired and on the road node, grip 2.0 held each frame, SET then 20 m/s and pad LT for 3 s
    auto round = [&](Entity& car, const char* what, const std::function<void()>& set, const std::function<void()>& unset) {
        float stopM = 0, stopS = -1, half = 0, v0 = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(car);
        PED::SET_PED_INTO_VEHICLE(p, car, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
        place(car);
        auto hold = [&] {
            float* gp[4];
            for (int i = 0, n = grips(car, gp); i < n; i++) *gp[i] = 2.f;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
        set();
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 300;) hold(), WAIT(0);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 20.f, FALSE);
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(car);
        pipeAsk("chassisb2-brake", "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            const float v = ENTITY::GET_ENTITY_SPEED(car);
            if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 90.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            const ULONGLONG el = GetTickCount64() - t0;
            if (el >= 480 && half == 0) half = v;
            if (stopS < 0 && v < 0.3f) stopS = el / 1000.f, stopM = flat(from, now);
        }
        unset();
        if (!thrown && stopS < 0) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
        if (thrown) off = true, stInfo("chassisbrake2: the run went off", "a car gone, 90 m off or over 60 m/s: nothing more is written");
        snprintf(d, sizeof(d), "%s: from %.1f m/s, %.1f after 0.5 s, stopped in %.2f s and %.1f m (-1: not in 3 s)", what, v0, half, stopS, stopM);
        stInfo("chassisbrake2: braking from 20 m/s at grip 2.0", d);
        return stopS;
    };
    auto none = [] {};
    std::vector<int> fields{-1, -1};
    for (int i = 2; i < 0x60 / 4; i++)
        if (i != 3 && std::isfinite(stock[i]) && fabsf(stock[i]) > 1e-4f && fabsf(stock[i]) < 1e5f) fields.push_back(i);
    fields.push_back(-1), fields.push_back(-1);
    for (size_t k = 0; k < fields.size() && !off; k++) {
        const int fi = fields[k];
        for (int r = 0; r < (fi < 0 ? 1 : 2) && !off; r++) {
            if (!holds(a, spotA, blkA)) {
                stInfo("chassisbrake2: the run went off", "car A or its place is gone: nothing more is written");
                off = true;
                break;
            }
            char what[96];
            if (fi < 0)
                snprintf(what, sizeof(what), "car A control");
            else
                snprintf(what, sizeof(what), "car A, +0x%X %.5g at a tenth%s, round %d", fi * 4, stock[fi], fi == 2 ? " (+0xC its inverse)" : "", r + 1);
            const float s = round(
                a, what,
                [&] {
                    if (fi < 0 || !holds(a, spotA, blkA)) return;
                    blkA[fi] = stock[fi] * 0.1f;
                    if (fi == 2) blkA[3] = 1.f / blkA[2];
                },
                [&] {
                    if (fi < 0 || !holds(a, spotA, blkA)) return;
                    blkA[fi] = stock[fi];
                    if (fi == 2) blkA[3] = stock[3];
                });
            if (fi < 0 && (bad = s < 0 ? bad + 1 : 0) >= 2) off = true, stInfo("chassisbrake2: the run went off", "two controls in a row didn't stop");
        }
    }
    // the second car: the model's copies of the block, +0x8 (and +0xC) at a tenth only while it is made
    std::vector<float*> models;
    if (!off) {
        const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
        for (size_t o = 0; o < mi.RegionSize && models.size() < 8; o += kChunk) {
            const size_t len = (std::min)(kChunk, mi.RegionSize - o);
            if (copyResident(base + o)) {
                const float* f = reinterpret_cast<const float*>(g_buf);
                for (size_t i = 0; i + 0x58 / 4 < len / 4 && models.size() < 8; i++) {
                    float* at = reinterpret_cast<float*>(const_cast<uint8_t*>(base + o + i * 4)) - 2;
                    if (f[i] == stock[2] && !memcmp(f + i, stock + 2, 0x58) && at != blkA) models.push_back(at);
                }
            }
            WAIT(0);
        }
        int n = snprintf(d, sizeof(d), "%zu exact copies of car A's block (+0x8..+0x5F) in the store:", models.size());
        for (float* m : models) n += snprintf(d + n, sizeof(d) - n, " %p", (void*)m);
        stInfo("chassisbrake2: the model's copies", d);
    }
    Entity b{};
    if (!off && !models.empty()) {
        for (float* m : models) m[2] = stock[2] * 0.1f, m[3] = 1.f / m[2];
        spawnVehicle(kCar, vec(aside.x - 5.f, aside.y + 5.f, aside.z), 0.f, &b);
        pump(1500);
        for (float* m : models) m[2] = stock[2], m[3] = stock[3];  // the model's copies back as soon as the car is made
        uintptr_t spotB = 0;
        float* blkB = nullptr;
        for (uintptr_t s : placesOf(g))
            if (s != spotA && !blkB && (blkB = blockAt(s))) spotB = s;
        float bv[2] = {};
        const bool readB = blkB && ReadProcessMemory(GetCurrentProcess(), blkB + 2, bv, sizeof(bv), &got);
        snprintf(d, sizeof(d), "car B made with the model's +0x8 at a tenth (%.5g): its place %p, its block %p, its +0x8 %.5g and +0xC %.5g%s", stock[2] * 0.1f,
                 (void*)spotB, (void*)blkB, bv[0], bv[1],
                 !readB ? " (not found)" : closeTo(bv[0], stock[2] * 0.1f) ? ": copied when the car was made" : closeTo(bv[0], stock[2]) ? ": not taken from these copies" : "");
        stInfo("chassisbrake2: a car made after the write", d);
        if (readB && b.valid())
            for (int r = 0; r < 2 && !off; r++) {
                char what[64];
                snprintf(what, sizeof(what), "car B (made after the write), round %d", r + 1);
                round(b, what, none, none);
            }
        for (int r = 0; r < 2 && !off && holds(a, spotA, blkA); r++) round(a, "car A control, after car B", none, none);
    }
    float now[0x60 / 4] = {};
    const bool alive = holds(a, spotA, blkA);
    const bool back = alive && ReadProcessMemory(GetCurrentProcess(), blkA, now, sizeof(now), &got) && !memcmp(now, stock, sizeof(now));
    bool modelsBack = true;
    for (float* m : models) modelsBack = modelsBack && m[2] == stock[2] && m[3] == stock[3];
    {
        float* gp[4];
        for (int i = 0, n = grips(a, gp); i < n; i++) *gp[i] = gripStock;
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(800);
    if (b.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&b));
    if (a.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
    check("chassisbrake2: ran to the end, car A's block and the model's copies as they were (see the INFO lines)", back && modelsBack && !off,
          !alive ? "car A went first" : !back ? "car A's block differs from its stock copy" : !modelsBack ? "a model copy differs" : "");
}

// ---- part "axlebrake": W21 research, try 2 of 5 for brake force and the rest (chassisbrake2, w21dbg-1bfd0fc: no field
// of the car's own chassis block changed braking at a tenth with grip held at 2.0; the store held no exact copy of it).
// The car's place (the one that points at the gearbox block) points at more blocks around it: the model's physics,
// engine, axle and tyre blocks are likely among them. Each block it points at (and each block those point at in their
// first 0x40 bytes) is dumped; then each block's floats all go to a tenth at once while car A brakes from 20 m/s with
// grip held at 2.0. A block that clearly moves the stop (both rounds under 0.75 or over 1.33 times the controls) gets
// its fields one at a time. A round at grip 0.5 first shows the test can see a change. Blocks the place points at are
// the model's, so only car A is out; each is written only while one round runs and put back right after.
void selftestAxleBrake() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[1800];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("axlebrake: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    SIZE_T got = 0;
    auto objOf = [&](Entity& v) { return v.valid() && ENTITY::DOES_ENTITY_EXIST(v) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&v) : nullptr; };
    auto grips = [&](Entity& v, float* out[4]) {
        uint8_t* obj = objOf(v);
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) {
                float* gp = reinterpret_cast<float*>(wh + 0xB08);
                if (std::isfinite(*gp) && *gp > 0.f && *gp < 10.f) out[n++] = gp;
            }
        return n;
    };
    Entity a{};
    spawnVehicle(kCar, vec(aside.x + 5.f, aside.y + 5.f, aside.z), 0.f, &a);
    pump(1500);
    uint8_t* obj = objOf(a);
    uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    uintptr_t g = 0;
    MEMORY_BASIC_INFORMATION mi{};
    if (!c || !ReadProcessMemory(GetCurrentProcess(), c + 0x18, &g, sizeof(g), &got) || !g || !VirtualQuery((void*)g, &mi, sizeof(mi)))
        return check("axlebrake: a car and its gearbox block", false, a.valid() ? "no component" : "no car");
    uintptr_t spot = 0;
    {
        const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
        for (size_t off = 0; off < mi.RegionSize && !spot; off += kChunk) {
            const size_t len = (std::min)(kChunk, mi.RegionSize - off);
            if (copyResident(base + off)) {
                const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
                for (size_t i = 0; i < len / 8 && !spot; i++)
                    if (q[i] == g) spot = (uintptr_t)(base + off + i * 8);
            }
            WAIT(0);
        }
    }
    uintptr_t around[16] = {};
    if (!spot || !ReadProcessMemory(GetCurrentProcess(), (void*)(spot - 0x40), around, sizeof(around), &got) || got != sizeof(around)) {
        ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
        return check("axlebrake: car A's place", false, "not found");
    }
    // near the gearbox block and readable: run 1 kept to the gearbox block's own region and found one block, the place's
    // other pointers sitting just below it
    auto inStore = [&](uintptr_t v) {
        uint8_t probe[0x80];
        return v + 0x20000000 > g && v < g + 0x20000000 && !(v & 3) && ReadProcessMemory(GetCurrentProcess(), (void*)v, probe, sizeof(probe), &got) && got == sizeof(probe);
    };
    auto holds = [&] {
        uintptr_t q = 0;
        return objOf(a) && ReadProcessMemory(GetCurrentProcess(), (void*)spot, &q, sizeof(q), &got) && q == g;
    };
    struct Block { float* at; std::string path; };
    std::vector<Block> blocks;
    for (int i = 0; i < 16; i++) {
        const uintptr_t v = around[i];
        if (!inStore(v) || v == g || i == 12) continue;  // [+0x20] is the car's own chassis block, done in chassisbrake2
        char s[32];
        snprintf(s, sizeof(s), "place%+d", i * 8 - 0x40);
        blocks.push_back({reinterpret_cast<float*>(v), s});
        uintptr_t in[8] = {};
        if (ReadProcessMemory(GetCurrentProcess(), (void*)v, in, sizeof(in), &got))
            for (int k = 0; k < 8 && blocks.size() < 24; k++)
                if (inStore(in[k]) && in[k] != g && in[k] != v) blocks.push_back({reinterpret_cast<float*>(in[k]), std::string(s) + ">+" + std::to_string(k * 8)});
    }
    // one copy per block, the dump, and which floats a round may scale (finite, not 0, under 1e5; pointers fail this)
    constexpr int kF = 0x80 / 4;
    std::vector<std::array<float, kF>> stock(blocks.size());
    std::vector<std::vector<int>> scal(blocks.size());
    for (size_t b = 0; b < blocks.size(); b++) {
        if (!ReadProcessMemory(GetCurrentProcess(), blocks[b].at, stock[b].data(), sizeof(float) * kF, &got)) continue;
        int n = snprintf(d, sizeof(d), "%s at %p:", blocks[b].path.c_str(), (void*)blocks[b].at);
        const uint32_t* u = reinterpret_cast<const uint32_t*>(stock[b].data());
        for (int i = 0; i < kF; i++) {
            n += snprintf(d + n, sizeof(d) - n, " %.4g", stock[b][i]);
            const float f = stock[b][i];
            const uint32_t hi = u[i | 1];  // an 8-byte pair whose top half is 1..0x7FFF is a user-space address: neither half is scaled
            if (std::isfinite(f) && fabsf(f) > 1e-4f && fabsf(f) < 1e5f && !(hi >= 1 && hi <= 0x7FFF)) scal[b].push_back(i);
        }
        stInfo("axlebrake: a block (+0x0..+0x7C as floats)", d);
    }
    float* gA[4];
    const int nA = grips(a, gA);
    const float gripStock = nA ? *gA[0] : 1.f;
    pipeAsk("axleb-connect", "pad CONNECT");
    bool off = false;
    auto round = [&](const char* what, float grip, const std::function<void()>& set, const std::function<void()>& unset) -> float {
        float stopM = -1, stopS = -1, v0 = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(a);
        PED::SET_PED_INTO_VEHICLE(p, a, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(a, TRUE, TRUE, FALSE);
        place(a);
        auto hold = [&] {
            float* gp[4];
            for (int i = 0, n = grips(a, gp); i < n; i++) *gp[i] = grip;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
        set();
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 300;) hold(), WAIT(0);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(a, 20.f, FALSE);
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(a, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(a);
        pipeAsk("axleb-brake", "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(a, FALSE);
            const float v = ENTITY::GET_ENTITY_SPEED(a);
            if (!ENTITY::DOES_ENTITY_EXIST(a) || !std::isfinite(now.x) || flat(from, now) > 90.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            if (stopS < 0 && v < 0.3f) stopS = (GetTickCount64() - t0) / 1000.f, stopM = flat(from, now);
        }
        unset();
        if (!thrown && stopS < 0) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(a, FALSE));
        if (thrown) off = true, stInfo("axlebrake: the run went off", "car A gone, 90 m off or over 60 m/s: nothing more is written");
        snprintf(d, sizeof(d), "%s: from %.1f m/s, stopped in %.2f s and %.1f m (-1: not in 3 s)", what, v0, stopS, stopM);
        stInfo("axlebrake: braking from 20 m/s", d);
        return thrown ? -1.f : stopM;
    };
    auto none = [] {};
    auto scale = [&](size_t b, int only, float k) {
        if (!holds()) return;
        for (int i : scal[b])
            if (only < 0 || i == only) blocks[b].at[i] = stock[b][i] * k;
    };
    auto putBack = [&](size_t b) {
        for (int i : scal[b]) blocks[b].at[i] = stock[b][i];
    };
    std::vector<float> ctl;
    for (int r = 0; r < 3 && !off; r++) ctl.push_back(round("control, grip 2.0", 2.f, none, none));
    round("positive control, grip 0.5 (should stop longer)", 0.5f, none, none);
    std::sort(ctl.begin(), ctl.end());
    const float mid = ctl.empty() ? 0.f : ctl[ctl.size() / 2];
    auto moved = [&](float m) { return m > 0 && mid > 0 && (m < 0.75f * mid || m > 1.33f * mid); };
    int found = 0;
    for (size_t b = 0; b < blocks.size() && !off; b++) {
        if (scal[b].empty()) continue;
        float m[2];
        for (int r = 0; r < 2 && !off; r++) {
            snprintf(d, sizeof(d), "%s: its %zu floats at a tenth, round %d", blocks[b].path.c_str(), scal[b].size(), r + 1);
            m[r] = round(d, 2.f, [&] { scale(b, -1, 0.1f); }, [&] { putBack(b); });
        }
        if (off || !(moved(m[0]) && moved(m[1]))) continue;
        found++;
        for (int i : scal[b]) {  // the block moved the stop: its fields one at a time, a second round only when the first moved
            if (off) break;
            snprintf(d, sizeof(d), "%s +0x%X %.5g at a tenth, round 1", blocks[b].path.c_str(), i * 4, stock[b][i]);
            const float m1 = round(d, 2.f, [&] { scale(b, i, 0.1f); }, [&] { putBack(b); });
            if (!moved(m1) || off) continue;
            snprintf(d, sizeof(d), "%s +0x%X %.5g at a tenth, round 2", blocks[b].path.c_str(), i * 4, stock[b][i]);
            round(d, 2.f, [&] { scale(b, i, 0.1f); }, [&] { putBack(b); });
        }
    }
    for (int r = 0; r < 2 && !off; r++) round("control at the end, grip 2.0", 2.f, none, none);
    bool back = true;
    for (size_t b = 0; b < blocks.size(); b++) {
        std::array<float, kF> now{};
        back = back && ReadProcessMemory(GetCurrentProcess(), blocks[b].at, now.data(), sizeof(float) * kF, &got) && !memcmp(now.data(), stock[b].data(), sizeof(float) * kF);
    }
    snprintf(d, sizeof(d), "%zu blocks, %d moved the stop with all their floats at a tenth; control median %.1f m", blocks.size(), found, mid);
    stInfo("axlebrake: summary", d);
    {
        float* gp[4];
        for (int i = 0, n = grips(a, gp); i < n; i++) *gp[i] = gripStock;
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(800);
    if (a.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
    check("axlebrake: ran to the end, every block as it was (see the INFO lines)", back && !off, back ? "" : "a block differs from its stock copy");
}

// ---- part "wheelbrake": W21 research, try 4 of 5 for brake force and the rest. axlebrake (w21dbg-611cdc0): none of 17
// blocks around the car's place moved the stop at a tenth, and chassisbrake2 cleared the car's own chassis block, so
// the game drives from copies it makes with the car. The wheels were searched before at stock grip, where the tyres
// decide the stop. Here grip is held at 2.0 and each 0x100-byte slice of all four wheels goes to a tenth; a slice that
// moves the stop both rounds is halved until one float is left. The wheel's live values (speeds, slip, load, forces,
// found by brakediff) and the grip are left alone. A field is put back only if it still holds what was written (the
// game owns the ones it changed since).
void selftestWheelBrake() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    constexpr int kW = 0x1300 / 4;
    char d[700];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("wheelbrake: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    SIZE_T got = 0;
    Entity a{};
    // the car's wheels, looked up again every call (a car gone gives none)
    auto wheels = [&](float* out[4]) {
        uint8_t* obj = a.valid() && ENTITY::DOES_ENTITY_EXIST(a) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&a) : nullptr;
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) out[n++] = reinterpret_cast<float*>(wh);
        return n;
    };
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &a);
    pump(1500);
    float* w0[4];
    const int nW = wheels(w0);
    if (nW < 4) {
        if (a.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
        return check("wheelbrake: a car with four wheels", false, a.valid() ? "fewer wheels" : "no car");
    }
    static float stock[4][kW];
    for (int i = 0; i < 4; i++) ReadProcessMemory(GetCurrentProcess(), w0[i], stock[i], sizeof(stock[i]), &got);
    const float gripStock = stock[0][0xB08 / 4];
    // which floats a round may scale: finite, 0.0001 to 1e5 on every wheel, not the grip, not brakediff's live values,
    // not half of a pointer-looking pair
    static bool ok[kW];
    const uint32_t live[] = {0x10, 0x14, 0x18, 0x30, 0x34, 0x38, 0x3C, 0x50, 0x54, 0x58, 0x5C, 0xB08, 0xB54, 0xB94, 0xBBC, 0xBC8};
    int nOk = 0;
    for (int f = 0; f < kW; f++) {
        bool good = std::find(std::begin(live), std::end(live), (uint32_t)f * 4) == std::end(live);
        for (int i = 0; i < 4 && good; i++) {
            const float v = stock[i][f];
            const uint32_t hi = reinterpret_cast<const uint32_t*>(stock[i])[f | 1];
            good = std::isfinite(v) && fabsf(v) > 1e-4f && fabsf(v) < 1e5f && !(hi >= 1 && hi <= 0x7FFF);
        }
        ok[f] = good, nOk += good;
    }
    pipeAsk("wheelb-connect", "pad CONNECT");
    PED::SET_PED_INTO_VEHICLE(p, a, -1);
    pump(800);
    bool off = false;
    auto round = [&](const char* what, float grip, int lo, int hi) -> float {
        float stopM = -1, stopS = -1, v0 = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(a);
        PED::SET_PED_INTO_VEHICLE(p, a, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(a, TRUE, TRUE, FALSE);
        place(a);
        auto hold = [&] {
            float* w[4];
            for (int i = 0, n = wheels(w); i < n; i++) w[i][0xB08 / 4] = grip;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
        float* w[4];
        const int n = lo < hi ? wheels(w) : 0;
        for (int i = 0; i < n; i++)
            for (int f = lo; f < hi; f++)
                if (ok[f]) w[i][f] = stock[i][f] * 0.1f;
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 300;) hold(), WAIT(0);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(a, 20.f, FALSE);
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(a, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(a);
        pipeAsk("wheelb-brake", "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(a, FALSE);
            const float v = ENTITY::GET_ENTITY_SPEED(a);
            if (!ENTITY::DOES_ENTITY_EXIST(a) || !std::isfinite(now.x) || flat(from, now) > 90.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            if (stopS < 0 && v < 0.3f) stopS = (GetTickCount64() - t0) / 1000.f, stopM = flat(from, now);
        }
        int kept = 0;
        const int m = lo < hi ? wheels(w) : 0;  // the same wheels as before, or nothing is put back
        for (int i = 0; i < m && m == n; i++)
            for (int f = lo; f < hi; f++)
                if (ok[f]) {
                    if (w[i][f] == stock[i][f] * 0.1f) w[i][f] = stock[i][f];
                    else kept++;
                }
        if (!thrown && stopS < 0) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(a, FALSE));
        if (thrown) off = true, stInfo("wheelbrake: the run went off", "the car gone, 90 m off or over 60 m/s: nothing more is written");
        snprintf(d, sizeof(d), "%s: from %.1f m/s, stopped in %.2f s and %.1f m (-1: not in 3 s)%s", what, v0, stopS, stopM,
                 kept ? " (some floats the game had changed since, so left as it put them)" : "");
        stInfo("wheelbrake: braking from 20 m/s", d);
        return thrown ? -1.f : stopM;
    };
    std::vector<float> ctl;
    for (int r = 0; r < 3 && !off; r++) ctl.push_back(round("control, grip 2.0", 2.f, 0, 0));
    round("positive control, grip 0.5 (should stop longer)", 0.5f, 0, 0);
    std::sort(ctl.begin(), ctl.end());
    const float mid = ctl.empty() ? 0.f : ctl[ctl.size() / 2];
    auto moved = [&](float m) { return m > 0 && mid > 0 && (m < 0.75f * mid || m > 1.33f * mid); };
    int found = 0;
    // a range at a tenth twice; when both rounds move the stop, its halves in turn, down to one float
    std::function<void(int, int)> probe = [&](int lo, int hi) {
        int any = 0;
        for (int f = lo; f < hi; f++) any += ok[f];
        if (!any || off) return;
        float m[2];
        for (int r = 0; r < 2 && !off; r++) {
            if (hi - lo == 1)
                snprintf(d, sizeof(d), "wheels +0x%X (front %.5g, back %.5g) at a tenth, round %d", lo * 4, stock[0][lo], stock[2][lo], r + 1);
            else
                snprintf(d, sizeof(d), "wheels +0x%X..+0x%X (%d floats) at a tenth, round %d", lo * 4, hi * 4 - 4, any, r + 1);
            m[r] = round(d, 2.f, lo, hi);
            if (r == 0 && !moved(m[0])) return;
        }
        if (off || !moved(m[1])) return;
        if (hi - lo == 1) {
            found++;
            return;
        }
        probe(lo, (lo + hi) / 2);
        probe((lo + hi) / 2, hi);
    };
    for (int lo = 0; lo < kW && !off; lo += 0x40) probe(lo, (std::min)(lo + 0x40, kW));
    for (int r = 0; r < 2 && !off; r++) round("control at the end, grip 2.0", 2.f, 0, 0);
    snprintf(d, sizeof(d), "%d floats a round could scale on all four wheels, %d single floats moved the stop both rounds; control median %.1f m", nOk, found, mid);
    stInfo("wheelbrake: summary", d);
    {
        float* w[4];
        for (int i = 0, n = wheels(w); i < n; i++) w[i][0xB08 / 4] = gripStock;
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(800);
    if (a.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
    check("wheelbrake: ran to the end (see the INFO lines)", !off, off ? "the run went off" : "");
}

// ---- part "wheelbrake2": W21 research, try 5 of 5. wheelbrake (w21dbg-f2a6cfa) found two wheel floats that, at a
// tenth on all four wheels with grip held at 2.0, made the stop from 18 m/s longer: +0xC58 (1.0 on every wheel; 16.5 and
// 16.1 m against a 10.1 m median) and +0xD70 (0.997 front, 0.999 back; not stopped in 3 s, 19.7 and 19.1 m). Brake force
// or another grip? Each field here at 0.5, 0.1 and 2 times its own value, judged by braking from 20 m/s, and at a tenth
// by a pull from rest (pad RT 3 s: a brake field shouldn't change it). Then car B of the same model brakes while car A
// keeps the field at a tenth (it should brake as stock). Grip held at 2.0 on the car being driven.
void selftestWheelBrake2() {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[600];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("wheelbrake2: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    auto wheels = [&](Entity& v, float* out[4]) {
        uint8_t* obj = v.valid() && ENTITY::DOES_ENTITY_EXIST(v) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&v) : nullptr;
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) out[n++] = reinterpret_cast<float*>(wh);
        return n;
    };
    Entity a{}, b{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &a);
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y + 8.f, aside.z), 0.f, &b);
    pump(1500);
    float* wa[4];
    if (wheels(a, wa) < 4) {
        if (a.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
        if (b.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&b));
        return check("wheelbrake2: car A with four wheels", false, "fewer wheels or no car");
    }
    const uint32_t fields[] = {0xC58, 0xD70};
    float stock[2][4];
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < 4; i++) stock[k][i] = wa[i][fields[k] / 4];
    const float gripA = wa[0][0xB08 / 4];
    snprintf(d, sizeof(d), "car A's +0xC58 %.5g %.5g %.5g %.5g, +0xD70 %.5g %.5g %.5g %.5g, grip %.3g", stock[0][0], stock[0][1], stock[0][2], stock[0][3], stock[1][0], stock[1][1],
             stock[1][2], stock[1][3], gripA);
    stInfo("wheelbrake2: the fields", d);
    pipeAsk("wheelb2-connect", "pad CONNECT");
    bool off = false;
    // writes field K of car A at SCALE times its own (K < 0: nothing); true when all four wheels were written
    auto setA = [&](int k, float scale) {
        float* w[4];
        if (k < 0 || wheels(a, w) < 4) return false;
        for (int i = 0; i < 4; i++) w[i][fields[k] / 4] = stock[k][i] * scale;
        return true;
    };
    // one drive of CAR: braking from 20 m/s (pad LT 3 s), or a pull from rest (pad RT 3 s); the distance in m
    auto drive = [&](Entity& car, bool pull, const char* what) -> float {
        float stopM = -1, stopS = -1, v0 = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(car);
        PED::SET_PED_INTO_VEHICLE(p, car, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
        place(car);
        auto hold = [&] {
            float* w[4];
            for (int i = 0, n = wheels(car, w); i < n; i++) w[i][0xB08 / 4] = 2.f;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 800;) hold(), WAIT(0);
        if (!pull) {
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 20.f, FALSE);
            for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        }
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(car);
        pipeAsk(pull ? "wheelb2-pull" : "wheelb2-brake", pull ? "pad RT 3000" : "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        float v = 0;
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            v = ENTITY::GET_ENTITY_SPEED(car);
            if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 120.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            if (!pull && stopS < 0 && v < 0.3f) stopS = (GetTickCount64() - t0) / 1000.f, stopM = flat(from, now);
        }
        if (!thrown && (pull || stopS < 0)) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
        if (thrown) off = true, stInfo("wheelbrake2: the run went off", "a car gone, 120 m off or over 60 m/s: nothing more is written");
        if (pull)
            snprintf(d, sizeof(d), "%s: from rest, %.1f m and %.1f m/s after 3 s", what, stopM, v);
        else
            snprintf(d, sizeof(d), "%s: from %.1f m/s, stopped in %.2f s and %.1f m (-1: not in 3 s)", what, v0, stopS, stopM);
        stInfo(pull ? "wheelbrake2: pulling from rest" : "wheelbrake2: braking from 20 m/s", d);
        return stopM;
    };
    for (int r = 0; r < 2 && !off; r++) drive(a, false, "car A control");
    for (int r = 0; r < 2 && !off; r++) drive(a, true, "car A control");
    const float scales[] = {0.5f, 0.1f, 2.f};
    for (int k = 0; k < 2 && !off; k++) {
        for (float s : scales)
            for (int r = 0; r < 2 && !off; r++) {
                char what[96];
                snprintf(what, sizeof(what), "car A, +0x%X at %.1f times, round %d", fields[k], s, r + 1);
                const bool wrote = setA(k, s);
                drive(a, false, wrote ? what : "car A, NOT WRITTEN (wheels not found)");
                setA(k, 1.f);
            }
        for (int r = 0; r < 2 && !off; r++) {
            char what[96];
            snprintf(what, sizeof(what), "car A, +0x%X at 0.1 times, round %d", fields[k], r + 1);
            const bool wrote = setA(k, 0.1f);
            drive(a, true, wrote ? what : "car A, NOT WRITTEN (wheels not found)");
            setA(k, 1.f);
        }
        // the other car of the same model, while car A keeps the field at a tenth (A parked aside)
        if (!off && b.valid()) {
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(a, vec(aside.x - 8.f, aside.y + 8.f, aside.z), FALSE, FALSE, FALSE, 0.f);
            pump(300);
            const bool wrote = setA(k, 0.1f);
            for (int r = 0; r < 2 && !off; r++) {
                char what[128];
                snprintf(what, sizeof(what), "car B (stock) while car A has +0x%X at 0.1 times%s, round %d", fields[k], wrote ? "" : " (NOT WRITTEN)", r + 1);
                drive(b, false, what);
            }
            float* w[4];
            float held = 0;
            if (wheels(a, w) == 4) held = w[0][fields[k] / 4];
            snprintf(d, sizeof(d), "car A's +0x%X after car B's rounds: %.5g (written %.5g)", fields[k], held, stock[k][0] * 0.1f);
            stInfo("wheelbrake2: car A kept its value", d);
            setA(k, 1.f);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(b, vec(aside.x + 8.f, aside.y + 8.f, aside.z), FALSE, FALSE, FALSE, 0.f);
            pump(300);
        }
    }
    for (int r = 0; r < 2 && !off; r++) drive(a, false, "car A control at the end");
    float* w[4];
    bool back = wheels(a, w) == 4;
    for (int k = 0; k < 2 && back; k++)
        for (int i = 0; i < 4; i++) back = back && w[i][fields[k] / 4] == stock[k][i];
    for (Entity* car : {&a, &b}) {
        float* g[4];
        for (int i = 0, n = wheels(*car, g); i < n; i++) g[i][0xB08 / 4] = gripA;
    }
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(800);
    if (a.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
    if (b.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&b));
    check("wheelbrake2: ran to the end, car A's two fields as they were (see the INFO lines)", back && !off, off ? "the run went off" : back ? "" : "a field differs or the wheels are gone");
}

// ---- part "brakeforce": W21, fresh try 1 of 5 on rpf-improve's handling map (2026-12-21). The banshee's chassis record
// _0xEDF48412 in vehiclehandling.zmt has fSteeringLock 0.735 at +0x8 (the car's own chassis block starts the same),
// fBrakeForce 0.45 at +0xB4 and fBrakeBias 0.58 at +0xB8 (bytes 66 66 E6 3E E1 7A 14 3F). chassisbrake only read
// the first 0x80 bytes. Here: car A's and car B's own chassis blocks read out to 0x220, the pair found by its bytes
// (the block first, then 0x3000 bytes around the car's place), then with grip held at 2.0 car A brakes from 20 m/s
// with the force at a tenth and at 2 times and the bias at a tenth and at 1.7 times, and car B brakes while A keeps
// the force at a tenth. Each value is put back right after its round, and only written while the car and its place hold.
void selftestBrakeForce() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[1800];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("brakeforce: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    SIZE_T got = 0;
    auto objOf = [&](Entity& v) { return v.valid() && ENTITY::DOES_ENTITY_EXIST(v) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&v) : nullptr; };
    auto gearboxOf = [&](Entity& v) -> uintptr_t {
        uint8_t* obj = objOf(v);
        uint8_t* c = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        uintptr_t g = 0;
        return c && ReadProcessMemory(GetCurrentProcess(), c + 0x18, &g, sizeof(g), &got) ? g : 0;
    };
    auto grips = [&](Entity& v, float* out[4]) {
        uint8_t* obj = objOf(v);
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) {
                float* gp = reinterpret_cast<float*>(wh + 0xB08);
                if (std::isfinite(*gp) && *gp > 0.f && *gp < 10.f) out[n++] = gp;
            }
        return n;
    };
    MEMORY_BASIC_INFORMATION mi{};
    auto placesOf = [&](uintptr_t g) {
        std::vector<uintptr_t> out;
        if (!VirtualQuery((void*)g, &mi, sizeof(mi))) return out;
        const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
        for (size_t off = 0; off < mi.RegionSize && out.size() < 8; off += kChunk) {
            const size_t len = (std::min)(kChunk, mi.RegionSize - off);
            if (copyResident(base + off)) {
                const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
                for (size_t i = 0; i < len / 8; i++)
                    if (q[i] == g && out.size() < 8) out.push_back((uintptr_t)(base + off + i * 8));
            }
            WAIT(0);
        }
        return out;
    };
    auto blockAt = [&](uintptr_t place) -> uint8_t* {
        uintptr_t b = 0;
        float f[2] = {};
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(place + 0x20), &b, sizeof(b), &got) || !b) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(b + 8), f, sizeof(f), &got) || !closeTo(f[0], 0.735f)) return nullptr;
        return reinterpret_cast<uint8_t*>(b);
    };
    Entity a{}, b{};
    spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &a);
    pump(1500);
    const uintptr_t g = gearboxOf(a);
    if (!g) return check("brakeforce: car A and its gearbox block", false, a.valid() ? "no component" : "no car");
    const std::vector<uintptr_t> first = placesOf(g);
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y + 8.f, aside.z), 0.f, &b);
    pump(1500);
    const std::vector<uintptr_t> second = placesOf(g);
    uintptr_t spotA = 0, spotB = 0;
    uint8_t *blkA = nullptr, *blkB = nullptr;
    for (uintptr_t s : first)
        if (!blkA && (blkA = blockAt(s))) spotA = s;
    for (uintptr_t s : second)
        if (s != spotA && !blkB && (blkB = blockAt(s))) spotB = s;
    snprintf(d, sizeof(d), "gearbox %p; car A's place %p, chassis block %p; car B's place %p, chassis block %p (places: %zu with A, %zu with both)", (void*)g, (void*)spotA, blkA,
             (void*)spotB, blkB, first.size(), second.size());
    stInfo("brakeforce: the cars' blocks", d);
    auto cleanup = [&] {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
        pump(800);
        if (a.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&a));
        if (b.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&b));
    };
    if (!blkA) return cleanup(), check("brakeforce: car A's chassis block (+0x20 of its place, 0.735 at +0x8)", false, "not found");
    // the dump, nonzero floats only, and the pair by its bytes
    alignas(16) uint8_t blockA[0x220] = {};
    ReadProcessMemory(GetCurrentProcess(), blkA, blockA, sizeof(blockA), &got);
    for (int part = 0; part < 2; part++) {
        int n = snprintf(d, sizeof(d), "car A's, +0x%X..+0x%X:", part * 0x110, part * 0x110 + 0x10C);
        for (int o = part * 0x110; o < part * 0x110 + 0x110 && n < (int)sizeof(d) - 40; o += 4) {
            float f;
            memcpy(&f, blockA + o, 4);
            if (f != 0.f && std::isfinite(f) && fabsf(f) > 1e-6f && fabsf(f) < 1e7f) n += snprintf(d + n, sizeof(d) - n, " +0x%X %.5g", o, f);
        }
        stInfo("brakeforce: the chassis block (nonzero floats)", d);
    }
    const uint8_t pair[8] = {0x66, 0x66, 0xE6, 0x3E, 0xE1, 0x7A, 0x14, 0x3F};
    float* force = nullptr;
    std::string where;
    for (int o = 0; o + 8 <= (int)sizeof(blockA) && !force; o += 4)
        if (!memcmp(blockA + o, pair, 8)) force = reinterpret_cast<float*>(blkA + o), where = "chassis block +0x" + std::to_string(o);
    if (!force) {  // around the place
        static uint8_t win[0x3000];
        const uintptr_t lo = spotA - 0x1000;
        if (ReadProcessMemory(GetCurrentProcess(), (void*)lo, win, sizeof(win), &got) && got == sizeof(win))
            for (int o = 0; o + 8 <= (int)sizeof(win) && !force; o += 4)
                if (!memcmp(win + o, pair, 8)) {
                    force = reinterpret_cast<float*>(lo + o);
                    char s[64];
                    snprintf(s, sizeof(s), "place%+d", o - 0x1000);
                    where = s;
                }
    }
    {
        int n = snprintf(d, sizeof(d), "fBrakeForce then fBrakeBias (0.45 0.58) %s %s", force ? "found at" : "NOT found in the block or 0x3000 bytes around the place;",
                         force ? where.c_str() : "floats 0.4 to 0.6 in the block:");
        for (int o = 0; !force && o < (int)sizeof(blockA) && n < (int)sizeof(d) - 30; o += 4) {
            float f;
            memcpy(&f, blockA + o, 4);
            if (f >= 0.4f && f <= 0.6f) n += snprintf(d + n, sizeof(d) - n, " +0x%X %.5g", o, f);
        }
        stInfo("brakeforce: the pair", d);
    }
    if (!force) return cleanup(), check("brakeforce: fBrakeForce and fBrakeBias by their bytes", false, "not found");
    const size_t off = reinterpret_cast<uint8_t*>(force) - blkA;  // where B's is, if it's in the block
    float* forceB = off < 0x220 && blkB ? reinterpret_cast<float*>(blkB + off) : nullptr;
    const float stockForce = force[0], stockBias = force[1];
    auto holds = [&](Entity& v, uintptr_t spot) {
        uintptr_t q = 0;
        return objOf(v) && ReadProcessMemory(GetCurrentProcess(), (void*)spot, &q, sizeof(q), &got) && q == g;
    };
    float* gA[4];
    const int nA = grips(a, gA);
    const float gripStock = nA ? *gA[0] : 1.f;
    pipeAsk("brakef-connect", "pad CONNECT");
    bool off2 = false;
    auto round = [&](Entity& car, const char* what, const std::function<void()>& set, const std::function<void()>& unset) -> float {
        float stopM = -1, stopS = -1, v0 = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(car);
        PED::SET_PED_INTO_VEHICLE(p, car, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
        place(car);
        auto hold = [&] {
            float* gp[4];
            for (int i = 0, n = grips(car, gp); i < n; i++) *gp[i] = 2.f;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
        set();
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 300;) hold(), WAIT(0);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 20.f, FALSE);
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(car);
        pipeAsk("brakef-brake", "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            const float v = ENTITY::GET_ENTITY_SPEED(car);
            if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 90.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            if (stopS < 0 && v < 0.3f) stopS = (GetTickCount64() - t0) / 1000.f, stopM = flat(from, now);
        }
        unset();
        if (!thrown && stopS < 0) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
        if (thrown) off2 = true, stInfo("brakeforce: the run went off", "a car gone, 90 m off or over 60 m/s: nothing more is written");
        snprintf(d, sizeof(d), "%s: from %.1f m/s, stopped in %.2f s and %.1f m (-1: not in 3 s)", what, v0, stopS, stopM);
        stInfo("brakeforce: braking from 20 m/s, grip 2.0", d);
        return stopM;
    };
    auto none = [] {};
    auto setA = [&](int i, float v) {
        if (holds(a, spotA)) force[i] = v;
    };
    auto backA = [&] {
        if (holds(a, spotA)) force[0] = stockForce, force[1] = stockBias;
    };
    for (int r = 0; r < 2 && !off2; r++) round(a, "car A control", none, none);
    const struct { int i; float k; const char* what; } tries[] = {
        {0, 0.1f, "fBrakeForce at a tenth"}, {0, 2.f, "fBrakeForce at 2 times"}, {1, 0.1f, "fBrakeBias at a tenth"}, {1, 1.7f, "fBrakeBias at 1.7 times"}};
    for (const auto& t : tries)
        for (int r = 0; r < 2 && !off2; r++) {
            char what[96];
            snprintf(what, sizeof(what), "car A, %s (%.4g), round %d", t.what, (t.i ? stockBias : stockForce) * t.k, r + 1);
            round(a, what, [&] { setA(t.i, (t.i ? stockBias : stockForce) * t.k); }, backA);
        }
    if (!off2 && b.valid()) {  // the other car, while car A keeps the force at a tenth, parked aside
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(a, vec(aside.x - 8.f, aside.y + 8.f, aside.z), FALSE, FALSE, FALSE, 0.f);
        pump(300);
        setA(0, stockForce * 0.1f);
        for (int r = 0; r < 2 && !off2; r++) {
            float vb = -1;
            if (forceB && holds(b, spotB)) ReadProcessMemory(GetCurrentProcess(), forceB, &vb, sizeof(vb), &got);
            char what[160];
            snprintf(what, sizeof(what), "car B (its own fBrakeForce %.4g) while car A's is %.4g, round %d", vb, force[0], r + 1);
            round(b, what, none, none);
        }
        backA();
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(b, vec(aside.x + 8.f, aside.y + 8.f, aside.z), FALSE, FALSE, FALSE, 0.f);
        pump(300);
    }
    for (int r = 0; r < 2 && !off2; r++) round(a, "car A control at the end", none, none);
    const bool back = holds(a, spotA) && force[0] == stockForce && force[1] == stockBias;
    for (Entity* car : {&a, &b}) {
        float* gp[4];
        for (int i = 0, n = grips(*car, gp); i < n; i++) *gp[i] = gripStock;
    }
    cleanup();
    check("brakeforce: ran to the end, car A's brake force and bias as they were (see the INFO lines)", back && !off2, off2 ? "the run went off" : back ? "" : "the values differ or car A went");
}

// ---- part "brakecreate": W21, fresh try 2 of 5. brakeforce (w21dbg-393abfa) found fBrakeForce 0.45 and fBrakeBias
// 0.58 at +0xB4 of the car's own chassis block, as in the file, but a tenth or twice of either changed nothing: the game
// works the car's values out when it makes the car. So the model's own record (in the handling store: 0.735, 0, 30 from
// +0x8 and the pair at +0xB4; a car's copy has 1/0.735 at +0xC) gets the force at a tenth while car C is made, and is
// put back at once; car D is made stock. C brakes against D; then C's four wheels are compared with D's, float by
// float, for the values made from the force (about a tenth in C); up to four of those are set to a tenth on car D to
// see whether D then brakes like C. Grip held at 2.0 on the car being driven.
void selftestBrakeCreate() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    constexpr int kW = 0x1300 / 4;
    char d[1800];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("brakecreate: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    SIZE_T got = 0;
    auto objOf = [&](Entity& v) { return v.valid() && ENTITY::DOES_ENTITY_EXIST(v) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&v) : nullptr; };
    auto wheels = [&](Entity& v, float* out[4]) {
        uint8_t* obj = objOf(v);
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) out[n++] = reinterpret_cast<float*>(wh);
        return n;
    };
    Entity c{}, dcar{};
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y + 8.f, aside.z), 0.f, &dcar);  // made first, only to reach the gearbox block
    pump(1500);
    uint8_t* obj = objOf(dcar);
    uint8_t* comp = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    uintptr_t g = 0;
    MEMORY_BASIC_INFORMATION mi{};
    if (!comp || !ReadProcessMemory(GetCurrentProcess(), comp + 0x18, &g, sizeof(g), &got) || !g || !VirtualQuery((void*)g, &mi, sizeof(mi))) {
        if (dcar.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&dcar));
        return check("brakecreate: a car and its gearbox block", false, "none");
    }
    if (dcar.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&dcar));
    pump(800);
    // the model's record: 0.735, 0, 30 at +0x8, and 0.45 0.58 at +0xB4
    std::vector<float*> model;
    const uint8_t pair[8] = {0x66, 0x66, 0xE6, 0x3E, 0xE1, 0x7A, 0x14, 0x3F};
    {
        const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
        for (size_t off = 0; off < mi.RegionSize && model.size() < 4; off += kChunk) {
            const size_t len = (std::min)(kChunk, mi.RegionSize - off);
            if (copyResident(base + off)) {
                const float* f = reinterpret_cast<const float*>(g_buf);
                for (size_t i = 0; i + 0xC0 / 4 < len / 4 && model.size() < 4; i++)
                    if (f[i] == 0.735f && f[i + 1] == 0.f && f[i + 2] == 30.f && !memcmp(f + i + 0xAC / 4, pair, 8))
                        model.push_back(reinterpret_cast<float*>(const_cast<uint8_t*>(base + off + i * 4)) - 2);
            }
            WAIT(0);
        }
    }
    {
        int n = snprintf(d, sizeof(d), "%zu in the store (gearbox %p, region %p, %zu MB):", model.size(), (void*)g, mi.BaseAddress, mi.RegionSize >> 20);
        for (float* m : model) n += snprintf(d + n, sizeof(d) - n, " %p", (void*)m);
        stInfo("brakecreate: the model's chassis record", d);
    }
    if (model.empty()) return check("brakecreate: the model's chassis record", false, "not found");
    const float stockForce = model[0][0xB4 / 4];
    for (float* m : model) m[0xB4 / 4] = stockForce * 0.1f;
    spawnVehicle(kCar, vec(aside.x - 8.f, aside.y + 8.f, aside.z), 0.f, &c);
    pump(1500);
    for (float* m : model) m[0xB4 / 4] = stockForce;  // the model's record back as soon as the car is made
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y + 8.f, aside.z), 0.f, &dcar);
    pump(1500);
    bool modelBack = true;
    for (float* m : model) modelBack = modelBack && m[0xB4 / 4] == stockForce;
    float *wc[4], *wd[4];
    const int nc = wheels(c, wc), nd = wheels(dcar, wd);
    snprintf(d, sizeof(d), "car C (made with the model's fBrakeForce at %.4g) %s with %d wheels; car D (stock) %s with %d wheels", stockForce * 0.1f, c.valid() ? "made" : "NOT made", nc,
             dcar.valid() ? "made" : "NOT made", nd);
    stInfo("brakecreate: the cars", d);
    auto cleanup = [&] {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
        pump(800);
        if (c.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&c));
        if (dcar.valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&dcar));
    };
    if (nc < 4 || nd < 4) return cleanup(), check("brakecreate: two cars with four wheels", false, "fewer");
    // the wheels compared while both cars stand: floats where C is 0.05 to 0.2 of D on every wheel
    static float sc[4][kW], sd[4][kW];
    for (int i = 0; i < 4; i++) ReadProcessMemory(GetCurrentProcess(), wc[i], sc[i], sizeof(sc[i]), &got), ReadProcessMemory(GetCurrentProcess(), wd[i], sd[i], sizeof(sd[i]), &got);
    std::vector<int> cand;
    int nDiff = 0;
    {
        int n = snprintf(d, sizeof(d), "floats about a tenth in C:");
        for (int f = 0; f < kW; f++) {
            bool tenth = true, differ = false;
            for (int i = 0; i < 4; i++) {
                const float x = sc[i][f], y = sd[i][f];
                if (!(std::isfinite(x) && std::isfinite(y))) { tenth = false; continue; }
                if (fabsf(x - y) > 1e-4f * (fabsf(y) + 1.f)) differ = true;
                const float r = fabsf(y) > 1e-6f ? x / y : 0.f;
                if (!(r > 0.05f && r < 0.2f)) tenth = false;
            }
            nDiff += differ;
            if (tenth) {
                cand.push_back(f);
                if (n < (int)sizeof(d) - 80) n += snprintf(d + n, sizeof(d) - n, " +0x%X (C %.4g %.4g, D %.4g %.4g)", f * 4, sc[0][f], sc[2][f], sd[0][f], sd[2][f]);
            }
        }
        n += snprintf(d + n, sizeof(d) - n, "; %d floats differ at all", nDiff);
        stInfo("brakecreate: the wheels, C against D", d);
    }
    pipeAsk("brakec-connect", "pad CONNECT");
    bool off = false;
    auto round = [&](Entity& car, const char* what, const std::function<void()>& set, const std::function<void()>& unset) -> float {
        float stopM = -1, stopS = -1, v0 = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(car);
        PED::SET_PED_INTO_VEHICLE(p, car, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
        place(car);
        auto hold = [&] {
            float* w[4];
            for (int i = 0, n = wheels(car, w); i < n; i++) w[i][0xB08 / 4] = 2.f;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
        set();
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 300;) hold(), WAIT(0);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 20.f, FALSE);
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(car);
        pipeAsk("brakec-brake", "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            const float v = ENTITY::GET_ENTITY_SPEED(car);
            if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 90.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            if (stopS < 0 && v < 0.3f) stopS = (GetTickCount64() - t0) / 1000.f, stopM = flat(from, now);
        }
        unset();
        if (!thrown && stopS < 0) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
        if (thrown) off = true, stInfo("brakecreate: the run went off", "a car gone, 90 m off or over 60 m/s: nothing more is written");
        snprintf(d, sizeof(d), "%s: from %.1f m/s, stopped in %.2f s and %.1f m (-1: not in 3 s)", what, v0, stopS, stopM);
        stInfo("brakecreate: braking from 20 m/s, grip 2.0", d);
        return stopM;
    };
    auto none = [] {};
    auto park = [&](Entity& car, float dx) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car, vec(aside.x + dx, aside.y + 8.f, aside.z), FALSE, FALSE, FALSE, 0.f), pump(300); };
    for (int r = 0; r < 2 && !off; r++) round(dcar, "car D (stock)", none, none);
    park(dcar, 8.f);
    for (int r = 0; r < 2 && !off; r++) round(c, "car C (made with the force at a tenth)", none, none);
    park(c, -8.f);
    for (size_t k = 0; k < cand.size() && k < 4 && !off; k++) {
        const int f = cand[k];
        auto setD = [&] {
            float* w[4];
            if (wheels(dcar, w) == 4)
                for (int i = 0; i < 4; i++) w[i][f] = sd[i][f] * 0.1f;
        };
        auto backD = [&] {
            float* w[4];
            if (wheels(dcar, w) == 4)
                for (int i = 0; i < 4; i++)
                    if (w[i][f] == sd[i][f] * 0.1f) w[i][f] = sd[i][f];
        };
        for (int r = 0; r < 2 && !off; r++) {
            snprintf(d, sizeof(d), "car D with its wheels' +0x%X at a tenth, round %d", f * 4, r + 1);
            round(dcar, d, setD, backD);
        }
    }
    for (int r = 0; r < 2 && !off; r++) round(dcar, "car D (stock) at the end", none, none);
    cleanup();
    check("brakecreate: ran to the end, the model's record as it was (see the INFO lines)", modelBack && !off, off ? "the run went off" : modelBack ? "" : "the model's record differs");
}

// ---- part "brakecreate2": W21, fresh try 3 of 5. brakecreate found no model record with 0 at +0xC; and brakeforce
// (w21dbg-393abfa) saw two places pointing at the gearbox block with only car A made, and the block it wrote sat in the
// handling store just below the gearbox block, where B's own was far off: likely the model's record (its +0xC derived
// too), not A's copy. So each car's place is told apart by scanning again after it is made. Car B: its own block's
// fBrakeForce at a tenth, live, B braking against stock car C. Then every block found with only A made gets the
// force at a tenth while car D is made, and back at once: D brakes against C, and D's own value is read. Logged for
// rpf-improve: B's block's full +0x0 and the game base, and the four wheels searched for 0.26/0.775 and the split guesses.
void selftestBrakeCreate2() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[1800];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("brakecreate2: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    SIZE_T got = 0;
    auto objOf = [&](Entity& v) { return v.valid() && ENTITY::DOES_ENTITY_EXIST(v) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&v) : nullptr; };
    auto wheels = [&](Entity& v, float* out[4]) {
        uint8_t* obj = objOf(v);
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) out[n++] = reinterpret_cast<float*>(wh);
        return n;
    };
    MEMORY_BASIC_INFORMATION mi{};
    uintptr_t g = 0;
    auto placesOf = [&] {
        std::vector<uintptr_t> out;
        if (!VirtualQuery((void*)g, &mi, sizeof(mi))) return out;
        const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
        for (size_t off = 0; off < mi.RegionSize && out.size() < 12; off += kChunk) {
            const size_t len = (std::min)(kChunk, mi.RegionSize - off);
            if (copyResident(base + off)) {
                const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
                for (size_t i = 0; i < len / 8; i++)
                    if (q[i] == g && out.size() < 12) out.push_back((uintptr_t)(base + off + i * 8));
            }
            WAIT(0);
        }
        return out;
    };
    auto blockAt = [&](uintptr_t place) -> float* {
        uintptr_t b = 0;
        float f = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(place + 0x20), &b, sizeof(b), &got) || !b) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(b + 8), &f, sizeof(f), &got) || !closeTo(f, 0.735f)) return nullptr;
        return reinterpret_cast<float*>(b);
    };
    auto newPlace = [&](const std::vector<uintptr_t>& before, const std::vector<uintptr_t>& after) -> uintptr_t {
        for (uintptr_t s : after)
            if (std::find(before.begin(), before.end(), s) == before.end() && blockAt(s)) return s;
        return 0;
    };
    Entity a{}, b{}, c{}, dd{};
    auto cleanup = [&] {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
        pump(800);
        for (Entity* e : {&a, &b, &c, &dd})
            if (e->valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(e));
    };
    auto park = [&](Entity& car, float dx, float dy) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car, vec(aside.x + dx, aside.y + dy, aside.z), FALSE, FALSE, FALSE, 0.f); };
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y + 8.f, aside.z), 0.f, &a);
    pump(1500);
    uint8_t* obj = objOf(a);
    uint8_t* comp = obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    if (!comp || !ReadProcessMemory(GetCurrentProcess(), comp + 0x18, &g, sizeof(g), &got) || !g) return cleanup(), check("brakecreate2: car A and its gearbox block", false, "none");
    const std::vector<uintptr_t> s1 = placesOf();
    spawnVehicle(kCar, vec(aside.x - 8.f, aside.y + 8.f, aside.z), 0.f, &b);
    pump(1500);
    const std::vector<uintptr_t> s2 = placesOf();
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y - 8.f, aside.z), 0.f, &c);
    pump(1500);
    const std::vector<uintptr_t> s3 = placesOf();
    const uintptr_t spotB = newPlace(s1, s2), spotC = newPlace(s2, s3);
    float *blkB = spotB ? blockAt(spotB) : nullptr, *blkC = spotC ? blockAt(spotC) : nullptr;
    std::vector<float*> first;  // every chassis block found with only A made: A's own and, it seems, the model's
    {
        int n = snprintf(d, sizeof(d), "gearbox %p (region %p, %zu MB), game base %p; with A: %zu places:", (void*)g, mi.BaseAddress, mi.RegionSize >> 20, (void*)game, s1.size());
        for (uintptr_t s : s1) {
            float* k = blockAt(s);
            if (k) first.push_back(k);
            n += snprintf(d + n, sizeof(d) - n, " %p (block %p)", (void*)s, (void*)k);
        }
        uint64_t vt = 0;
        if (blkB) ReadProcessMemory(GetCurrentProcess(), blkB, &vt, sizeof(vt), &got);
        n += snprintf(d + n, sizeof(d) - n, "; B's place %p block %p (its +0x0 %016llX, game+%llX); C's place %p block %p; %zu then %zu places", (void*)spotB, (void*)blkB,
                      static_cast<unsigned long long>(vt), static_cast<unsigned long long>(vt - game), (void*)spotC, (void*)blkC, s2.size(), s3.size());
        stInfo("brakecreate2: the places", d);
    }
    if (!blkB || !blkC) return cleanup(), check("brakecreate2: B's and C's own chassis blocks", false, "not found");
    const float stockB = blkB[0xB4 / 4];
    {
        float pB[2], pC[2];
        memcpy(pB, blkB + 0xB4 / 4, 8), memcpy(pC, blkC + 0xB4 / 4, 8);
        snprintf(d, sizeof(d), "B's +0xB4 %.5g +0xB8 %.5g +0xC %.5g; C's +0xB4 %.5g +0xB8 %.5g", pB[0], pB[1], blkB[3], pC[0], pC[1]);
        stInfo("brakecreate2: brake force and bias in each car's own block", d);
    }
    // the wheels searched for the suspension's 0.26 0.775 and the split guesses (rpf-improve, corrected bytes)
    {
        float* w[4];
        const int nw = wheels(b, w);
        const struct { const char* what; uint32_t bits; } pats[] = {{"0.26", 0x3E851EB8}, {"0.775", 0x3F466666}, {"0.522", 0x3F05A1CB}, {"0.378", 0x3EC18937},
                                                                      {"0.261", 0x3E85A1CB}, {"0.189", 0x3E418937}, {"0.45", 0x3EE66666}, {"0.58", 0x3F147AE1}};
        int n = snprintf(d, sizeof(d), "car B's %d wheels (0x1300 bytes each):", nw);
        for (const auto& pt : pats) {
            n += snprintf(d + n, sizeof(d) - n, " %s at", pt.what);
            int hitN = 0;
            for (int i = 0; i < nw; i++)
                for (int f = 0; f < 0x1300 / 4 && n < (int)sizeof(d) - 40; f++)
                    if (reinterpret_cast<const uint32_t*>(w[i])[f] == pt.bits && hitN++ < 6) n += snprintf(d + n, sizeof(d) - n, " w%d+0x%X", i, f * 4);
            if (!hitN) n += snprintf(d + n, sizeof(d) - n, " none");
            n += snprintf(d + n, sizeof(d) - n, ";");
        }
        stInfo("brakecreate2: values in the wheels", d);
    }
    pipeAsk("brakec2-connect", "pad CONNECT");
    bool off = false;
    auto round = [&](Entity& car, const char* what, const std::function<void()>& set, const std::function<void()>& unset) -> float {
        float stopM = -1, stopS = -1, v0 = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(car);
        PED::SET_PED_INTO_VEHICLE(p, car, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
        place(car);
        auto hold = [&] {
            float* w[4];
            for (int i = 0, n = wheels(car, w); i < n; i++) w[i][0xB08 / 4] = 2.f;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
        set();
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 300;) hold(), WAIT(0);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 20.f, FALSE);
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(car);
        pipeAsk("brakec2-brake", "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            const float v = ENTITY::GET_ENTITY_SPEED(car);
            if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 90.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            if (stopS < 0 && v < 0.3f) stopS = (GetTickCount64() - t0) / 1000.f, stopM = flat(from, now);
        }
        unset();
        if (!thrown && stopS < 0) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
        if (thrown) off = true, stInfo("brakecreate2: the run went off", "a car gone, 90 m off or over 60 m/s: nothing more is written");
        snprintf(d, sizeof(d), "%s: from %.1f m/s, stopped in %.2f s and %.1f m (-1: not in 3 s)", what, v0, stopS, stopM);
        stInfo("brakecreate2: braking from 20 m/s, grip 2.0", d);
        return stopM;
    };
    auto none = [] {};
    auto holdsB = [&] {
        uintptr_t q = 0;
        return objOf(b) && ReadProcessMemory(GetCurrentProcess(), (void*)spotB, &q, sizeof(q), &got) && q == g;
    };
    for (int r = 0; r < 2 && !off; r++) round(c, "car C (stock)", none, none);
    park(c, 8.f, -8.f);
    for (int r = 0; r < 2 && !off; r++) round(b, "car B (stock)", none, none);
    for (int r = 0; r < 2 && !off; r++)
        round(b, r ? "car B, its own fBrakeForce at a tenth, round 2" : "car B, its own fBrakeForce at a tenth, round 1",
              [&] { if (holdsB()) blkB[0xB4 / 4] = stockB * 0.1f; }, [&] { if (holdsB()) blkB[0xB4 / 4] = stockB; });
    park(b, -8.f, 8.f);
    // the creation test: car D made while every block found with only A made has the force at a tenth
    std::vector<float> was;
    for (float* k : first) was.push_back(k[0xB4 / 4]), k[0xB4 / 4] *= 0.1f;
    spawnVehicle(kCar, vec(aside.x - 8.f, aside.y - 8.f, aside.z), 0.f, &dd);
    pump(1500);
    for (size_t i = 0; i < first.size(); i++) first[i][0xB4 / 4] = was[i];  // back as soon as the car is made
    bool firstBack = true;
    for (size_t i = 0; i < first.size(); i++) firstBack = firstBack && first[i][0xB4 / 4] == was[i];
    const std::vector<uintptr_t> s4 = off ? std::vector<uintptr_t>{} : placesOf();
    const uintptr_t spotD = newPlace(s3, s4);
    float* blkD = spotD ? blockAt(spotD) : nullptr;
    snprintf(d, sizeof(d), "car D made while %zu blocks had the force at a tenth: D %s, its place %p, its own fBrakeForce %.5g", first.size(), dd.valid() ? "made" : "NOT made",
             (void*)spotD, blkD ? blkD[0xB4 / 4] : -1.f);
    stInfo("brakecreate2: a car made after the write", d);
    if (dd.valid())
        for (int r = 0; r < 2 && !off; r++) round(dd, r ? "car D, round 2" : "car D, round 1", none, none);
    for (int r = 0; r < 2 && !off; r++) round(c, "car C (stock) at the end", none, none);
    const bool bBack = holdsB() && blkB[0xB4 / 4] == stockB;
    cleanup();
    check("brakecreate2: ran to the end, every value as it was (see the INFO lines)", bBack && firstBack && !off,
          off ? "the run went off" : !bBack ? "car B's force differs or B went" : !firstBack ? "a first block's force differs" : "");
}

// ---- part "brakepath": W21, fresh try 4 of 5. brakecreate2 (w21dbg-245b913): car B's own chassis block +0xB4 at a
// tenth made B brake from 18 m/s in over 40 m against about 10 (fBrakeForce, live, per car). A setter needs a cheap way
// from a car to its block: chassisbrake's walk saw entity+0x38>+0x178>+0x770 land 0x540 into the car's place. Here,
// for cars B and C (places told apart by scans as brakecreate2 does), every path four deep from the entity and its
// handling component that lands on the place or the chassis block is logged, and the 0x540 one checked on both. Then
// the done-when: B keeps its force at a tenth while C brakes (stock), then B brakes, then B put back and braking again.
void selftestBrakePath() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[1800];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("brakepath: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    SIZE_T got = 0;
    auto objOf = [&](Entity& v) { return v.valid() && ENTITY::DOES_ENTITY_EXIST(v) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&v) : nullptr; };
    auto compOf = [&](Entity& v) -> uint8_t* {
        uint8_t* obj = objOf(v);
        return obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    };
    auto wheels = [&](Entity& v, float* out[4]) {
        uint8_t* obj = objOf(v);
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) out[n++] = reinterpret_cast<float*>(wh);
        return n;
    };
    MEMORY_BASIC_INFORMATION mi{};
    uintptr_t g = 0;
    auto placesOf = [&] {
        std::vector<uintptr_t> out;
        if (!VirtualQuery((void*)g, &mi, sizeof(mi))) return out;
        const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
        for (size_t off = 0; off < mi.RegionSize && out.size() < 12; off += kChunk) {
            const size_t len = (std::min)(kChunk, mi.RegionSize - off);
            if (copyResident(base + off)) {
                const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
                for (size_t i = 0; i < len / 8; i++)
                    if (q[i] == g && out.size() < 12) out.push_back((uintptr_t)(base + off + i * 8));
            }
            WAIT(0);
        }
        return out;
    };
    auto blockAt = [&](uintptr_t place) -> float* {
        uintptr_t b = 0;
        float f = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(place + 0x20), &b, sizeof(b), &got) || !b) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(b + 8), &f, sizeof(f), &got) || !closeTo(f, 0.735f)) return nullptr;
        return reinterpret_cast<float*>(b);
    };
    auto newPlace = [&](const std::vector<uintptr_t>& before, const std::vector<uintptr_t>& after) -> uintptr_t {
        for (uintptr_t s : after)
            if (std::find(before.begin(), before.end(), s) == before.end() && blockAt(s)) return s;
        return 0;
    };
    Entity a{}, b{}, c{};
    auto cleanup = [&] {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
        pump(800);
        for (Entity* e : {&a, &b, &c})
            if (e->valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(e));
    };
    auto park = [&](Entity& car, float dx, float dy) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car, vec(aside.x + dx, aside.y + dy, aside.z), FALSE, FALSE, FALSE, 0.f); };
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y + 8.f, aside.z), 0.f, &a);
    pump(1500);
    uint8_t* ca = compOf(a);
    if (!ca || !ReadProcessMemory(GetCurrentProcess(), ca + 0x18, &g, sizeof(g), &got) || !g) return cleanup(), check("brakepath: car A and its gearbox block", false, "none");
    const std::vector<uintptr_t> s1 = placesOf();
    spawnVehicle(kCar, vec(aside.x - 8.f, aside.y + 8.f, aside.z), 0.f, &b);
    pump(1500);
    const std::vector<uintptr_t> s2 = placesOf();
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y - 8.f, aside.z), 0.f, &c);
    pump(1500);
    const std::vector<uintptr_t> s3 = placesOf();
    const uintptr_t spotB = newPlace(s1, s2), spotC = newPlace(s2, s3);
    float *blkB = spotB ? blockAt(spotB) : nullptr, *blkC = spotC ? blockAt(spotC) : nullptr;
    snprintf(d, sizeof(d), "B's place %p block %p; C's place %p block %p", (void*)spotB, (void*)blkB, (void*)spotC, (void*)blkC);
    stInfo("brakepath: the places", d);
    if (!blkB || !blkC) return cleanup(), check("brakepath: B's and C's own chassis blocks", false, "not found");
    // the walk: four deep from the entity and the handling component, 0x100 pointers a node
    for (int k = 0; k < 2; k++) {
        Entity& car = k ? c : b;
        const uintptr_t spot = k ? spotC : spotB, blk = (uintptr_t)(k ? blkC : blkB);
        uint8_t* obj = objOf(car);
        uint8_t* cp = compOf(car);
        struct Node { const uint8_t* a; std::string path; };
        std::vector<Node> nodes{{obj, "entity"}, {cp, "c"}};
        std::set<const uint8_t*> seen{obj, cp};
        int found = 0;
        for (size_t i = 0, depthEnd = nodes.size(), depth = 0; i < nodes.size() && nodes.size() < 60000; i++) {
            if (i == depthEnd) depth++, depthEnd = nodes.size();
            if (depth >= 4) break;
            uintptr_t slot[0x100];
            if (!nodes[i].a || !ReadProcessMemory(GetCurrentProcess(), nodes[i].a, slot, sizeof(slot), &got) || got != sizeof(slot)) continue;
            for (uint32_t o = 0; o < 0x100; o++) {
                const uintptr_t v = slot[o];
                if (v && ((v + 0x800 >= spot && v <= spot + 0x800) || (v + 0x40 >= blk && v <= blk + 0x40)) && found < 12) {
                    snprintf(d, sizeof(d), "car %c: %s+0x%X -> %s%+lld", k ? 'C' : 'B', nodes[i].path.c_str(), o * 8, (v + 0x800 >= spot && v <= spot + 0x800) ? "place" : "chassis block",
                             (long long)(v - ((v + 0x800 >= spot && v <= spot + 0x800) ? spot : blk)));
                    stInfo("brakepath: a path", d), found++;
                }
                const uint8_t* qq = reinterpret_cast<const uint8_t*>(v);
                if (v < 0x10000 || (v & 7) || v >= 0x7FF000000000ull || seen.count(qq)) continue;
                uint8_t probe;
                if (!ReadProcessMemory(GetCurrentProcess(), qq, &probe, 1, &got)) continue;
                seen.insert(qq);
                char s[24];
                snprintf(s, sizeof(s), "+0x%X>", o * 8);
                nodes.push_back({qq, nodes[i].path + s});
            }
            if ((i & 63) == 0) WAIT(0);
        }
        uintptr_t q1 = 0, q2 = 0, q3 = 0;
        const bool ok = obj && ReadProcessMemory(GetCurrentProcess(), obj + 0x38, &q1, 8, &got) && q1 && ReadProcessMemory(GetCurrentProcess(), (void*)(q1 + 0x178), &q2, 8, &got) && q2 &&
                        ReadProcessMemory(GetCurrentProcess(), (void*)(q2 + 0x770), &q3, 8, &got);
        snprintf(d, sizeof(d), "car %c: %zu nodes walked, %d paths; entity+0x38>+0x178>+0x770 = %p (%s, place%+lld)", k ? 'C' : 'B', nodes.size(), found, (void*)q3, ok ? "read" : "NOT read",
                 (long long)(q3 - spot));
        stInfo("brakepath: the walk", d);
    }
    pipeAsk("brakep-connect", "pad CONNECT");
    bool off = false;
    auto round = [&](Entity& car, const char* what) -> float {
        float stopM = -1, stopS = -1, v0 = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(car);
        PED::SET_PED_INTO_VEHICLE(p, car, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
        place(car);
        auto hold = [&] {
            float* w[4];
            for (int i = 0, n = wheels(car, w); i < n; i++) w[i][0xB08 / 4] = 2.f;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 800;) hold(), WAIT(0);
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 20.f, FALSE);
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(car);
        pipeAsk("brakep-brake", "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            const float v = ENTITY::GET_ENTITY_SPEED(car);
            if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 90.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            if (stopS < 0 && v < 0.3f) stopS = (GetTickCount64() - t0) / 1000.f, stopM = flat(from, now);
        }
        if (!thrown && stopS < 0) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
        if (thrown) off = true, stInfo("brakepath: the run went off", "a car gone, 90 m off or over 60 m/s: nothing more is written");
        snprintf(d, sizeof(d), "%s: from %.1f m/s, stopped in %.2f s and %.1f m (-1: not in 3 s)", what, v0, stopS, stopM);
        stInfo("brakepath: braking from 20 m/s, grip 2.0", d);
        return stopM;
    };
    auto holdsB = [&] {
        uintptr_t q = 0;
        return objOf(b) && ReadProcessMemory(GetCurrentProcess(), (void*)spotB, &q, sizeof(q), &got) && q == g;
    };
    const float stockB = blkB[0xB4 / 4];
    park(b, -8.f, 8.f);
    if (holdsB()) blkB[0xB4 / 4] = stockB * 0.1f;  // held at a tenth from here until put back
    for (int r = 0; r < 2 && !off; r++) {
        snprintf(d, sizeof(d), "car C (its own %.4g) while car B's is %.4g, round %d", blkC[0xB4 / 4], holdsB() ? blkB[0xB4 / 4] : -1.f, r + 1);
        round(c, d);
    }
    park(c, 8.f, -8.f);
    for (int r = 0; r < 2 && !off; r++) round(b, r ? "car B, its fBrakeForce at a tenth, round 2" : "car B, its fBrakeForce at a tenth, round 1");
    if (holdsB()) blkB[0xB4 / 4] = stockB;
    for (int r = 0; r < 2 && !off; r++) round(b, r ? "car B, put back, round 2" : "car B, put back, round 1");
    const bool back = holdsB() && blkB[0xB4 / 4] == stockB;
    cleanup();
    check("brakepath: ran to the end, car B's force as it was (see the INFO lines)", back && !off, off ? "the run went off" : back ? "" : "B's force differs or B went");
}

// ---- part "handling5": W21, fresh try 5 of 5. Brake force is a car's own chassis block +0xB4 (brakecreate2 and
// brakepath: a tenth on car B, over 41 m to stop against about 10, car C unchanged meanwhile). Two things here.
// 1. A cheap way from a car to its block: its place is a list of record pointers (+0 the shared gearbox block, +0x20
// its own chassis record cloned by the record's vtable slot 3), built when the car is made; something in the car holds
// it. brakepath read 0x800 bytes a node; here the entity's first 0x8000 bytes and 0x1000 of each pointer in them, for
// pointers into [place-0x40, place+0x40] or at the chassis block, on cars B and C. 2. The other named fields of the
// car's own block, live, on car B (rpf-improve's map): fBrakeBias +0xB8 by braking at grip 2.0, fTractionBias +0x100
// by braking and by a pull from rest, fLowSpeedTractionLossMult +0x108 and fDriveBias +0x60 / fDriveBiasFront +0x64
// (1.0: all front) by a pull from rest at stock grip. Car C is the control. Each value put back after its round.
void selftestHandling5() {
    using namespace drive;
    using namespace hscan;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    using WheelFn = uint8_t* (*)(uint8_t*, uint32_t);
    char d[1800];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("handling5: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    const uintptr_t game = (uintptr_t)getGameBase();
    SIZE_T got = 0;
    auto objOf = [&](Entity& v) { return v.valid() && ENTITY::DOES_ENTITY_EXIST(v) ? reinterpret_cast<LookupFn>(game + 0xD35050)(&v) : nullptr; };
    auto compOf = [&](Entity& v) -> uint8_t* {
        uint8_t* obj = objOf(v);
        return obj ? reinterpret_cast<CompFn>(game + 0x5056860)(*(uint32_t*)(obj + 0x9C)) : nullptr;
    };
    auto wheels = [&](Entity& v, float* out[4]) {
        uint8_t* obj = objOf(v);
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        int n = 0;
        for (uint32_t tag = 0x1E; w && tag < 0x22; tag++)
            if (uint8_t* wh = reinterpret_cast<WheelFn>(game + 0x52EB880)(w, tag)) out[n++] = reinterpret_cast<float*>(wh);
        return n;
    };
    MEMORY_BASIC_INFORMATION mi{};
    uintptr_t g = 0;
    auto placesOf = [&] {
        std::vector<uintptr_t> out;
        if (!VirtualQuery((void*)g, &mi, sizeof(mi))) return out;
        const uint8_t* base = static_cast<const uint8_t*>(mi.BaseAddress);
        for (size_t off = 0; off < mi.RegionSize && out.size() < 12; off += kChunk) {
            const size_t len = (std::min)(kChunk, mi.RegionSize - off);
            if (copyResident(base + off)) {
                const uintptr_t* q = reinterpret_cast<const uintptr_t*>(g_buf);
                for (size_t i = 0; i < len / 8; i++)
                    if (q[i] == g && out.size() < 12) out.push_back((uintptr_t)(base + off + i * 8));
            }
            WAIT(0);
        }
        return out;
    };
    auto blockAt = [&](uintptr_t place) -> float* {
        uintptr_t b = 0;
        float f = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(place + 0x20), &b, sizeof(b), &got) || !b) return nullptr;
        if (!ReadProcessMemory(GetCurrentProcess(), (void*)(b + 8), &f, sizeof(f), &got) || !closeTo(f, 0.735f)) return nullptr;
        return reinterpret_cast<float*>(b);
    };
    auto newPlace = [&](const std::vector<uintptr_t>& before, const std::vector<uintptr_t>& after) -> uintptr_t {
        for (uintptr_t s : after)
            if (std::find(before.begin(), before.end(), s) == before.end() && blockAt(s)) return s;
        return 0;
    };
    Entity a{}, b{}, c{};
    auto cleanup = [&] {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
        pump(800);
        for (Entity* e : {&a, &b, &c})
            if (e->valid()) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(e));
    };
    auto park = [&](Entity& car, float dx, float dy) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(car, vec(aside.x + dx, aside.y + dy, aside.z), FALSE, FALSE, FALSE, 0.f); };
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y + 8.f, aside.z), 0.f, &a);
    pump(1500);
    uint8_t* ca = compOf(a);
    if (!ca || !ReadProcessMemory(GetCurrentProcess(), ca + 0x18, &g, sizeof(g), &got) || !g) return cleanup(), check("handling5: car A and its gearbox block", false, "none");
    const std::vector<uintptr_t> s1 = placesOf();
    spawnVehicle(kCar, vec(aside.x - 8.f, aside.y + 8.f, aside.z), 0.f, &b);
    pump(1500);
    const std::vector<uintptr_t> s2 = placesOf();
    spawnVehicle(kCar, vec(aside.x + 8.f, aside.y - 8.f, aside.z), 0.f, &c);
    pump(1500);
    const std::vector<uintptr_t> s3 = placesOf();
    const uintptr_t spotB = newPlace(s1, s2), spotC = newPlace(s2, s3);
    float *blkB = spotB ? blockAt(spotB) : nullptr, *blkC = spotC ? blockAt(spotC) : nullptr;
    snprintf(d, sizeof(d), "B's place %p block %p; C's place %p block %p", (void*)spotB, (void*)blkB, (void*)spotC, (void*)blkC);
    stInfo("handling5: the places", d);
    if (!blkB || !blkC) return cleanup(), check("handling5: B's and C's own chassis blocks", false, "not found");
    // 1. the entity's first 0x8000 bytes, then 0x1000 of what each pointer there points at
    for (int k = 0; k < 2; k++) {
        Entity& car = k ? c : b;
        const uintptr_t spot = k ? spotC : spotB, blk = (uintptr_t)(k ? blkC : blkB);
        auto hit = [&](uintptr_t v, const std::string& path) {
            if (v + 0x40 >= spot && v <= spot + 0x40) return stInfo("handling5: a path", ("car " + std::string(k ? "C" : "B") + ": " + path + " -> place" + (v >= spot ? "+" : "-") + std::to_string(v >= spot ? v - spot : spot - v)).c_str()), true;
            if (v == blk) return stInfo("handling5: a path", ("car " + std::string(k ? "C" : "B") + ": " + path + " -> chassis block").c_str()), true;
            return false;
        };
        uint8_t* obj = objOf(car);
        static uintptr_t ent[0x8000 / 8];
        memset(ent, 0, sizeof(ent));
        size_t have = 0;
        for (size_t o = 0; o < sizeof(ent); o += 0x1000)
            if (ReadProcessMemory(GetCurrentProcess(), obj + o, reinterpret_cast<uint8_t*>(ent) + o, 0x1000, &got) && got == 0x1000) have = o + 0x1000;
            else break;
        int found = 0, nodes = 0;
        for (size_t i = 0; i < have / 8 && found < 12; i++) {
            const uintptr_t v = ent[i];
            char path[48];
            snprintf(path, sizeof(path), "entity+0x%zX", i * 8);
            if (hit(v, path)) found++;
            if (v < 0x10000 || (v & 7) || v >= 0x7FF000000000ull) continue;
            uintptr_t in[0x1000 / 8];
            if (!ReadProcessMemory(GetCurrentProcess(), (void*)v, in, sizeof(in), &got) || got != sizeof(in)) continue;
            nodes++;
            for (size_t j = 0; j < 0x1000 / 8 && found < 12; j++) {
                char p2[64];
                snprintf(p2, sizeof(p2), "entity+0x%zX>+0x%zX", i * 8, j * 8);
                if (hit(in[j], p2)) found++;
            }
            if ((i & 63) == 0) WAIT(0);
        }
        snprintf(d, sizeof(d), "car %c: entity %p, %zu bytes read, %d pointers followed, %d paths", k ? 'C' : 'B', obj, have, nodes, found);
        stInfo("handling5: the walk", d);
    }
    // 2. the other named fields, live, on car B
    pipeAsk("h5-connect", "pad CONNECT");
    bool off = false;
    auto drive = [&](Entity& car, bool pull, float grip, const char* what) -> float {
        float stopM = -1, stopS = -1, v0 = 0, v = 0;
        bool thrown = false;
        VEHICLE::SET_VEHICLE_FIXED(car);
        PED::SET_PED_INTO_VEHICLE(p, car, -1);
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
        place(car);
        auto hold = [&] {
            if (grip <= 0) return;
            float* w[4];
            for (int i = 0, n = wheels(car, w); i < n; i++) w[i][0xB08 / 4] = grip;
        };
        for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 800;) hold(), WAIT(0);
        if (!pull) {
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 20.f, FALSE);
            for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
        }
        const Vector3 from = ENTITY::GET_ENTITY_COORDS(car, FALSE);
        v0 = ENTITY::GET_ENTITY_SPEED(car);
        pipeAsk("h5-pad", pull ? "pad RT 3000" : "pad LT 3000");
        const ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) {
            hold(), WAIT(0);
            const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
            v = ENTITY::GET_ENTITY_SPEED(car);
            if (!ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(from, now) > 120.f || !(v < 60.f)) {
                thrown = true;
                break;
            }
            if (!pull && stopS < 0 && v < 0.3f) stopS = (GetTickCount64() - t0) / 1000.f, stopM = flat(from, now);
        }
        if (!thrown && (pull || stopS < 0)) stopM = flat(from, ENTITY::GET_ENTITY_COORDS(car, FALSE));
        if (thrown) off = true, stInfo("handling5: the run went off", "a car gone, 120 m off or over 60 m/s: nothing more is written");
        if (pull)
            snprintf(d, sizeof(d), "%s: from rest, %.1f m and %.1f m/s after 3 s", what, stopM, v);
        else
            snprintf(d, sizeof(d), "%s: from %.1f m/s, stopped in %.2f s and %.1f m (-1: not in 3 s)", what, v0, stopS, stopM);
        stInfo(pull ? "handling5: pulling from rest" : "handling5: braking from 20 m/s", d);
        return stopM;
    };
    auto holdsB = [&] {
        uintptr_t q = 0;
        return objOf(b) && ReadProcessMemory(GetCurrentProcess(), (void*)spotB, &q, sizeof(q), &got) && q == g;
    };
    float stock[0x110 / 4];
    memcpy(stock, blkB, sizeof(stock));
    struct T { uint32_t at; float value; bool pull; float grip; const char* what; };
    const T tests[] = {
        {0, 0, false, 2.f, "car B stock, braking, grip 2.0"},
        {0xB8, stock[0xB8 / 4] * 0.1f, false, 2.f, "car B, fBrakeBias +0xB8 at a tenth, braking, grip 2.0"},
        {0xB8, 1.f, false, 2.f, "car B, fBrakeBias +0xB8 at 1.0, braking, grip 2.0"},
        {0, 0, true, 0.f, "car B stock, pulling, stock grip"},
        {0x100, stock[0x100 / 4] * 0.1f, true, 0.f, "car B, fTractionBias +0x100 at a tenth, pulling, stock grip"},
        {0x100, 0.95f, true, 0.f, "car B, fTractionBias +0x100 at 0.95, pulling, stock grip"},
        {0x100, stock[0x100 / 4] * 0.1f, false, 0.f, "car B, fTractionBias +0x100 at a tenth, braking, stock grip"},
        {0x108, stock[0x108 / 4] * 0.1f, true, 0.f, "car B, fLowSpeedTractionLossMult +0x108 at a tenth, pulling, stock grip"},
        {0x108, stock[0x108 / 4] * 3.f, true, 0.f, "car B, fLowSpeedTractionLossMult +0x108 at 3 times, pulling, stock grip"},
        {0x64, 1.f, true, 0.f, "car B, fDriveBiasFront +0x64 at 1.0, pulling, stock grip"},
        {0x60, 1.f, true, 0.f, "car B, fDriveBias +0x60 at 1.0, pulling, stock grip"},
        {0, 0, false, 0.f, "car B stock, braking, stock grip"},
        {0, 0, true, 0.f, "car B stock, pulling, stock grip, at the end"}};
    for (int r = 0; r < 2 && !off; r++) drive(c, false, 2.f, "car C (control), braking, grip 2.0");
    for (int r = 0; r < 2 && !off; r++) drive(c, true, 0.f, "car C (control), pulling, stock grip");
    park(c, 8.f, -8.f);
    for (const T& t : tests)
        for (int r = 0; r < 2 && !off; r++) {
            if (t.at && holdsB()) blkB[t.at / 4] = t.value;
            char what[160];
            snprintf(what, sizeof(what), "%s, round %d", t.what, r + 1);
            drive(b, t.pull, t.grip, what);
            if (t.at && holdsB()) blkB[t.at / 4] = stock[t.at / 4];
        }
    const bool back = holdsB() && !memcmp(blkB, stock, sizeof(stock));
    {
        float* w[4];
        for (Entity* car : {&b, &c})
            for (int i = 0, n = wheels(*car, w); i < n; i++) w[i][0xB08 / 4] = 1.f;
    }
    cleanup();
    check("handling5: ran to the end, car B's block as it was (see the INFO lines)", back && !off, off ? "the run went off" : back ? "" : "B's block differs or B went");
}
void wheelGripRun(const char* name, const std::vector<WheelGroup>& groups) {
    using namespace drive;
    using LookupFn = uint8_t* (*)(const Entity*);
    using CompFn = uint8_t* (*)(uint32_t);
    char d[900];
    Ped p = me();
    pump(5000);
    std::string why;
    fixture("onfoot -2328.3533,-5819.5137,1.24108", L"onfoot", &why);
    alignas(16) Vector3 node{};
    alignas(16) float heading[4] = {};
    if (!vh::invoke<BOOL>(0x34DBCCABDC3002B3ull, ENTITY::GET_ENTITY_COORDS(p, FALSE), reinterpret_cast<Any>(&node), reinterpret_cast<Any>(heading), 1, 3.0f, FALSE))
        return check("wheelgrip: a road", false, "no node");
    g_node = node, g_heading = heading[0], g_dx = -sinf(heading[0]), g_dy = cosf(heading[0]);
    const Vector3 aside = vec(node.x + 6.f, node.y + 6.f, node.z + 1.f);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
    pump(1500);
    pipeAsk("wgrip-connect", "pad CONNECT");
    const uintptr_t game = (uintptr_t)getGameBase();
    auto wheelsOf = [&](Entity& car, std::vector<uint8_t*>& out) {
        out.clear();
        uint8_t* obj = car.valid() ? reinterpret_cast<LookupFn>(game + 0xD35050)(&car) : nullptr;
        uint8_t* w = obj ? reinterpret_cast<CompFn>(game + 0x515D910)(*(uint32_t*)(obj + 0x9C)) : nullptr;
        if (!w) return;
        const uint32_t n = *reinterpret_cast<uint32_t*>(w + 0x90);
        uint8_t** list = *reinterpret_cast<uint8_t***>(w + 0x98);
        for (uint32_t i = 0; list && i < n && i < 8; i++)
            if (list[i]) out.push_back(list[i]);
    };
    int left = 0;
    for (const auto& g : groups) {
        float turn[2] = {}, slip[2] = {}, v0[2] = {}, stopT[2] = {}, stopD[2] = {}, b0[2] = {};
        bool thrown[2] = {};
        int wheels = 0, scaled = 0;
        std::string firsts;  // each of A's wheels' own value at the group's first float
        for (int i = 0; i < 2; i++) {
            Entity car{};
            spawnVehicle(kCar, vec(node.x, node.y, node.z + 0.5f), g_heading, &car);
            if (!car.valid()) continue;
            VEHICLE::SET_VEHICLE_ENGINE_ON(car, TRUE, TRUE, FALSE);
            PED::SET_PED_INTO_VEHICLE(p, car, -1);
            vehicleHandlingSet(car, VH_HANDLING_SPEED_CAP, 22.f);
            pump(800);
            std::vector<std::pair<float*, float>> held;  // the place and the car's own value
            if (i == 0 && g.to) {
                std::vector<uint8_t*> ws;
                wheelsOf(car, ws);
                wheels = (int)ws.size();
                for (uint8_t* w : ws) {
                    char one[24];
                    snprintf(one, sizeof(one), "%s%.4g", firsts.empty() ? "" : " ", *reinterpret_cast<float*>(w + g.from));
                    firsts += one;
                    for (uint32_t at = g.from; at <= g.to; at += 4) {
                        float* f = reinterpret_cast<float*>(w + at);
                        if (std::isfinite(*f) && fabsf(*f) > 1e-4f && fabsf(*f) < 1e5f) held.push_back({f, *f});
                    }
                }
                scaled = (int)held.size();
            }
            auto hold = [&] {
                for (auto& h : held) *h.first = h.second * g.scale;
            };
            auto putBack = [&] {
                for (auto& h : held) *h.first = h.second;
                held.clear();
            };
            auto guard = [&](const Vector3& start) {
                const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                const float v = ENTITY::GET_ENTITY_SPEED(car);
                return !ENTITY::DOES_ENTITY_EXIST(car) || !std::isfinite(now.x) || flat(start, now) > 60.f || !(v < 50.f);
            };
            // cornering
            place(car);
            for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 500;) hold(), WAIT(0);
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 22.f, FALSE);
            for (ULONGLONG t0 = GetTickCount64(); GetTickCount64() - t0 < 200;) hold(), WAIT(0);
            v0[i] = ENTITY::GET_ENTITY_SPEED(car);
            Vector3 start = ENTITY::GET_ENTITY_COORDS(car, FALSE), was = start;
            pipeAsk(i == 0 ? "wgrip-a" : "wgrip-b", "pad LX=-1 RT 1200");
            auto angle = [&] { const Vector3 fv = ENTITY::GET_ENTITY_FORWARD_VECTOR(car); return atan2f(fv.y, fv.x) * 57.29578f; };
            float last = angle(), sum = 0;
            ULONGLONG t0 = GetTickCount64(), lastAt = t0;
            while (GetTickCount64() - t0 < 1000 && !thrown[i]) {
                hold(), WAIT(0);
                if (guard(start)) { thrown[i] = true; break; }
                const Vector3 now = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                const ULONGLONG at = GetTickCount64();
                const float a = angle();
                sum += fmodf(a - last + 540.f, 360.f) - 180.f;
                if (at > lastAt + 8) {
                    const Vector3 fv = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
                    slip[i] = std::max(slip[i], fabsf(-(now.x - was.x) * fv.y + (now.y - was.y) * fv.x) * 1000.f / static_cast<float>(at - lastAt));
                }
                last = a, lastAt = at, was = now;
            }
            turn[i] = fabsf(sum);
            // braking, if the car is still fine
            if (!thrown[i]) {
                pump(1500);
                place(car);
                for (ULONGLONG t1 = GetTickCount64(); GetTickCount64() - t1 < 500;) hold(), WAIT(0);
                VEHICLE::SET_VEHICLE_FORWARD_SPEED(car, 14.f, FALSE);
                for (ULONGLONG t1 = GetTickCount64(); GetTickCount64() - t1 < 200;) hold(), WAIT(0);
                b0[i] = ENTITY::GET_ENTITY_SPEED(car);
                start = ENTITY::GET_ENTITY_COORDS(car, FALSE);
                pipeAsk(i == 0 ? "wgrip-ba" : "wgrip-bb", "pad LT 2000");
                stopT[i] = -1.f;
                for (ULONGLONG t1 = GetTickCount64(); GetTickCount64() - t1 < 2000;) {
                    hold(), WAIT(0);
                    if (guard(start)) { thrown[i] = true; break; }
                    if (ENTITY::GET_ENTITY_SPEED(car) < 0.5f) {
                        stopT[i] = (GetTickCount64() - t1) / 1000.f, stopD[i] = flat(start, ENTITY::GET_ENTITY_COORDS(car, FALSE));
                        break;
                    }
                }
            }
            putBack();
            vehicleHandlingReset(car);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, aside, FALSE, FALSE, FALSE, 0.f);
            pump(800);
            const Entity gone = car;
            ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
            pump(800);
            if (ENTITY::DOES_ENTITY_EXIST(gone)) left++;
        }
        snprintf(d, sizeof(d),
                 "%s (%d wheels, %d floats scaled on A, each wheel's own first: %s): cornering from %.1f m/s, A turned %.1f degrees, slip %.1f; B from %.1f turned %.1f, slip %.1f | braking from about 14: A from %.1f stopped in %.2f s, %.1f m; B from %.1f in %.2f s, %.1f m%s",
                 g.what, wheels, scaled, firsts.empty() ? "-" : firsts.c_str(), v0[0], turn[0], slip[0], v0[1], turn[1], slip[1], b0[0], stopT[0], stopD[0], b0[1], stopT[1], stopD[1],
                 thrown[0] || thrown[1] ? " (a car went off: a gone car, 60 m away or over 50 m/s)" : "");
        stInfo((std::string(name) + ": a group on A's wheels").c_str(), d);
        if (left || ENTITY::IS_ENTITY_DEAD(p)) {
            stInfo((std::string(name) + ": the run went off").c_str(), left ? "a car left after delete" : "the player dead");
            break;
        }
    }
    check((std::string(name) + ": ran to the end (see the INFO lines)").c_str(), true, "");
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
void selftestRadioOff() {
    char d[400];
    const std::wstring dir = besideMe(L"radio-test");
    CreateDirectoryW(dir.c_str(), nullptr);
    writeTone(dir + L"\\1 low.wav", 220.f, 4.f), writeTone(dir + L"\\2 mid.wav", 440.f, 4.f), writeTone(dir + L"\\3 high.wav", 880.f, 4.f);
    const uint32_t ours = radioStationAdd("radio_vicehook_test", "ViceHook Test FM", dir.c_str());
    // the pipe's virtual pad plugged in first: on a fresh boot nothing has, and the layer polls an empty slot only now and
    // then, so a first press can go unread (vh-test, from b13b-24d6187)
    menuPress("radiooff-connect", "CONNECT");
    // Outdoors in a car, again until it holds: a run (homePC b13b-24d6187) left the player on foot in the loft. A seated
    // player isn't moved, and the save can start in the penthouse, where a car can't stand.
    Vehicle v{};
    for (int i = 0; i < 4 && !PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE); i++) {
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE);
        if (ENTITY::IS_ENTITY_ATTACHED(me())) ENTITY::DETACH_ENTITY(me(), TRUE, TRUE);
        INTERIOR::CLEAR_ROOM_FOR_ENTITY(me());
        WAIT(500);
        ENTITY::SET_ENTITY_COORDS(me(), vec(655.6f, 369.7f, 6.f), FALSE, FALSE, FALSE, FALSE, -1.0f);
        STREAMING::REQUEST_COLLISION_AT_COORD(vec(655.6f, 369.7f, 6.f));
        WAIT(5000);
        if (!v.valid() || !ENTITY::DOES_ENTITY_EXIST(v))
            spawnVehicle(0x4892BE1F9E76DE37ull, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0)),
                         ENTITY::GET_ENTITY_HEADING(me()), &v);
        if (v.valid()) PED::SET_PED_INTO_VEHICLE(me(), v, -1);
        WAIT(3000);
    }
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
    for (int i = 0; i < 4 && !PED::IS_PED_IN_ANY_VEHICLE(me(), FALSE, FALSE, FALSE); i++) {
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me(), FALSE, FALSE);
        if (ENTITY::IS_ENTITY_ATTACHED(me())) ENTITY::DETACH_ENTITY(me(), TRUE, TRUE);
        INTERIOR::CLEAR_ROOM_FOR_ENTITY(me());
        WAIT(500);
        ENTITY::SET_ENTITY_COORDS(me(), vec(655.6f, 369.7f, 6.f), FALSE, FALSE, FALSE, FALSE, -1.0f);
        STREAMING::REQUEST_COLLISION_AT_COORD(vec(655.6f, 369.7f, 6.f));
        WAIT(5000);
        if (!v.valid() || !ENTITY::DOES_ENTITY_EXIST(v))
            spawnVehicle(0x4892BE1F9E76DE37ull, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 6, 0)),
                         ENTITY::GET_ENTITY_HEADING(me()), &v);
        if (v.valid()) PED::SET_PED_INTO_VEHICLE(me(), v, -1);
        WAIT(3000);
    }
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
}  // namespace

