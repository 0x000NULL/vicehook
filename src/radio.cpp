// Radio stations of a plugin's own (radioStationAdd; sdk/inc/main.h), from B13's probes on build 1.0.2.1
// (work/b13-radio.md). The game builds a station from a record of its audio metadata: a 0x660-byte object made by the
// function after `mov ecx, 0x660` (the record kept at +0x360), put in the radio manager's array at +0x40 (count +0x840),
// counted and sorted again when +0x978 is set. The radio wheel's list of names and icons is at manager+0x08 (u16 count
// +0x10, room +0x12; 0x18 bytes each: {station hash, label hash, icon name64, 0}). A station of ours is a copy of
// Symphony FM's record under its own hash and row place, with its volume offset turned down, given the per-station
// setup the game runs at boot (radio_init): the game streams it (the radio row skips a station without a stream), and
// ViceHook plays the station's files with audioPlay while the player's radio is on it.
// A car's radio takes the first request of its list (+0x294 count, +0x298 data) when it has one: radioStationTune puts
// one there for our station.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "../sdk/inc/natives.h"
#include "core.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

void stationInsert(uint8_t** arr, int32_t& count, int32_t& unlocked, uint8_t* station);
bool stationErase(uint8_t** arr, int32_t& count, int32_t& unlocked, const uint8_t* station);
bool wheelListTake(uint8_t* mgr);
void wheelListErase(uint8_t* mgr, uint32_t hash);
bool wheelListGiveBack(uint8_t* mgr);
bool radioStationStreams(uint64_t added, uint64_t now);
bool radioFileEnded(bool heard, size_t& failed, size_t tracks);

namespace {
constexpr uint32_t kSymphony = 0x52D5C2C4;  // joaat("radio_symphony_fm"): the record ours are copies of
constexpr size_t kRecord = 0x200, kEntry = 0x18, kListRoom = 64;
constexpr float kQuiet = -60.f;  // our copy's volume offset, dB

struct Station {
    uint32_t hash;
    HMODULE module;
    std::vector<std::wstring> tracks;
    uint8_t* object;  // shortcut: never freed (the game's radio may still point at it), a few KB per station added
    uint8_t* record;
    uint32_t title;   // the row's title label: the playing file's name ("" until one plays)
    uint64_t icon;    // the wheel's, kept so the entry can be made again
    uint64_t added;   // GetTickCount64 then: radioStationStreams
};
std::mutex g_lock;  // the list; the game's structures are touched on the script thread only
std::vector<Station> g_stations;
uint8_t* g_list;  // our copy of the wheel's list, room kListRoom (the game's own has no room); kept once made
uint8_t* g_gameList;  // the game's own list and its room while ours is in its place: given back with the last station
uint16_t g_gameRoom;
// The car radio's own first request, retuned in place: its station pointer swapped for ours and given back by untune.
// (A request of our own put in its list made the game hit a breakpoint when the car's menu switched the radio, with any
// station in it: B13, homePC b13c and three runs on this PC, 2026-12-19.)
struct Tuned { uint8_t* radio; uint8_t* request; uint8_t* was; uint8_t* object; } g_tuned;
TuneHold g_hold;  // a station of ours tuned before it has its stream: radioTick tunes it once it has
int g_sound;
bool g_heard;  // g_sound decoded and played: a file that never does counts as failed
size_t g_track;
uint32_t g_hearing;
size_t g_failed;        // files in a row that didn't play
ULONGLONG g_nextStart;  // no file starts before this: one that ends or fails at once can't start another every frame
// The car radio row's track text: the game's scripts read the title and the artist through two natives on the car
// (game+0x4C0BC70 / +0x4C0BDA0 on the station's current track). Ours streams Symphony FM's tracks, turned down, so
// while the player's radio is on one of ours the row would show those: ViceHook gives its own labels instead (B13).
constexpr uint64_t kRowTitle = 0x2698153DBC2B0B9Aull, kRowArtist = 0x4561E0BA4D1CE9CAull;
std::atomic<uint32_t> g_rowTitle{0}, g_rowArtist{0};
void rowTitle(uint64_t, const uint64_t*, int, const uint64_t* ret) {
    // ViceHook's own watcher, not a plugin's: the result is rewritten, which nativeWatch tells plugins not to do
    if (const uint32_t l = g_rowTitle.load(std::memory_order_relaxed); l && ret) const_cast<uint64_t*>(ret)[0] = l;
}
void rowArtist(uint64_t, const uint64_t*, int, const uint64_t* ret) {
    if (const uint32_t l = g_rowArtist.load(std::memory_order_relaxed); l && ret) const_cast<uint64_t*>(ret)[0] = l;
}
std::string utf8(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}
// A track's title for the row: its file name, without the folder and the extension
std::string titleOf(const std::wstring& path) {
    std::wstring f = path.substr(path.find_last_of(L"\\/") + 1);
    if (const size_t dot = f.find_last_of(L'.'); dot != std::wstring::npos && dot) f.resize(dot);
    return utf8(f);
}

uint32_t joaatLower(const std::string& s) {
    uint32_t h = 0;
    for (unsigned char c : s) h += static_cast<unsigned char>(tolower(c)), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11, h += h << 15;
    return h;
}
uint8_t* manager() {
    const PatternResult& p = pattern(P_RADIO_MANAGER);
    uint8_t* m = nullptr;
    return p.at && memRead(p.at, &m, sizeof(m)) ? m : nullptr;
}
uint8_t* radioOf(uint8_t* mgr) {
    const PatternResult& p = pattern(P_RADIO_EMITTER);
    return p.at && mgr ? reinterpret_cast<uint8_t* (*)(uint8_t*)>(p.at)(mgr) : nullptr;
}
uint32_t hashOf(uint8_t* object) {
    uint8_t* rec = nullptr;
    uint32_t h = 0;
    return object && memRead(object + 0x360, &rec, 8) && rec && memRead(rec + 8, &h, 4) ? h : 0;
}
uint8_t* objectOf(uint8_t* mgr, uint32_t hash) {
    const int32_t n = *reinterpret_cast<int32_t*>(mgr + 0x840);
    for (int i = 0; i < n && i < 256; i++)
        if (uint8_t* s = reinterpret_cast<uint8_t**>(mgr + 0x40)[i]; hashOf(s) == hash) return s;
    return nullptr;
}
bool ready(const char* what) {
    if (!scriptCanWait()) return vhLog("%s: from a script only", what), false;
    const std::string off = patternNeed({P_RADIO_MANAGER, P_RADIO_BUILD, P_RADIO_EMITTER, P_RADIO_INIT});
    if (!off.empty()) return vhLog("%s: off on this game build (%s not found)", what, off.c_str()), false;
    // the patterns find the functions, not the manager's fields: those are only known on the builds in the table
    if (!knownBuild()) return vhLog("%s: off, ViceHook doesn't know this game build", what), false;
    if (!manager()) return vhLog("%s: the radio isn't made yet", what), false;
    return true;
}
std::vector<std::wstring> tracksIn(const wchar_t* folder) {
    std::vector<std::wstring> out;
    if (!folder || !*folder) return out;
    WIN32_FIND_DATAW f;
    const std::wstring dir = folder;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return out;
    static const wchar_t* const kinds[] = {L".wav", L".mp3", L".flac", L".wma", L".m4a", L".aac"};
    do {
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const wchar_t* dot = wcsrchr(f.cFileName, L'.');
        for (const wchar_t* k : kinds)
            if (dot && !_wcsicmp(dot, k)) out.push_back(dir + L"\\" + f.cFileName);
    } while (FindNextFileW(h, &f));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}
// Nothing waits any more, and the log says WHY if something did
void letGo(const char* why) {
    const uint32_t station = g_hold.station;
    if (tuneHoldTake(g_hold, 0, nullptr, {})) vhLog("radioStationTune: 0x%08X no longer waits (%s)", station, why);
}
Vehicle playerCar() {  // a native: outside g_lock, a plugin's hook on it may call in here
    return PED::GET_VEHICLE_PED_IS_USING(PLAYER::PLAYER_PED_ID(), FALSE);
}
void untune() {
    if (!g_tuned.radio) return;
    uint8_t* r = g_tuned.radio;
    uint8_t* data = nullptr;
    uint8_t* station = nullptr;
    // only while that request is still there and still ours: the game may have rebuilt its list since
    if (memRead(r + 0x298, &data, 8) && data == g_tuned.request && memRead(data, &station, 8) && station == g_tuned.object)
        memcpy(data, &g_tuned.was, 8);
    g_tuned = {};
}
// A car's radio takes the first request of its list (+0x294 count, +0x298 data, 0x18 bytes each, the station pointer
// first): its own one is retuned in place. RETUNE false only looks whether that would work. After untune.
bool tuneLocked(uint8_t* mgr, uint32_t station, bool retune) {
    uint8_t* object = objectOf(mgr, station);
    uint8_t* radio = radioOf(mgr);
    if (!object || !radio) return vhLog("radioStationTune: %s", object ? "no radio playing for the player" : "no such station"), false;
    uint32_t count = 0;
    uint8_t* data = nullptr;
    uint8_t* was = nullptr;
    if (!memRead(radio + 0x294, &count, 4) || !memRead(radio + 0x298, &data, 8) || !count || !data || !memRead(data, &was, 8))
        return vhLog("radioStationTune: the car's radio has no request of its own to retune"), false;
    if (!retune) return true;
    memcpy(data, &object, 8);
    g_tuned = {radio, data, was, object};
    return true;
}
uint8_t* wheelEntry(uint8_t* mgr, uint32_t hash) {  // in the list the game uses now, ours or its own
    uint8_t* list = *reinterpret_cast<uint8_t**>(mgr + 0x08);
    for (int i = 0; list && i < *reinterpret_cast<uint16_t*>(mgr + 0x10); i++)
        if (*reinterpret_cast<uint32_t*>(list + i * kEntry) == hash) return list + i * kEntry;
    return nullptr;
}
bool wheelAdd(uint8_t* mgr, uint32_t hash, uint64_t icon) {  // after wheelListTake
    uint16_t& n = *reinterpret_cast<uint16_t*>(mgr + 0x10);
    if (n >= kListRoom) return false;
    uint8_t* e = g_list + n * kEntry;
    memset(e, 0, kEntry);
    memcpy(e, &hash, 4), memcpy(e + 4, &hash, 4), memcpy(e + 8, &icon, 8);
    n++;
    return true;
}
// Our list in the game's place, with every station of ours in it (the game may have put a list of its own back since)
bool wheelReady(uint8_t* mgr) {
    if (!wheelListTake(mgr)) return false;
    for (const Station& s : g_stations)
        if (!wheelEntry(mgr, s.hash) && !wheelAdd(mgr, s.hash, s.icon)) return false;
    return true;
}
void stopSound() {
    if (g_sound) audioStop(g_sound);
    g_sound = 0, g_heard = false, g_hearing = 0, g_track = 0, g_failed = 0, g_nextStart = 0;
}
// MGR null: the radio is gone, so only our own side is cleared
bool removeLocked(uint8_t* mgr, uint32_t hash) {
    auto it = std::find_if(g_stations.begin(), g_stations.end(), [&](const Station& s) { return s.hash == hash; });
    if (it == g_stations.end()) return false;
    if (g_tuned.radio && g_tuned.object == it->object) untune();
    if (g_hold.station == hash) letGo("removed");
    if (g_hearing == hash) stopSound();
    if (g_rowArtist == hash) g_rowTitle = 0, g_rowArtist = 0;
    if (mgr) {
        stationErase(reinterpret_cast<uint8_t**>(mgr + 0x40), *reinterpret_cast<int32_t*>(mgr + 0x840),
                     *reinterpret_cast<int32_t*>(mgr + 0x964), it->object);
        wheelListErase(mgr, hash);
        *reinterpret_cast<uint8_t*>(mgr + 0x978) = 1;
    }
    textLabelClearFor(hash), textLabelClearFor(it->title);
    g_stations.erase(it);
    if (mgr && g_stations.empty() && g_gameList && !wheelListGiveBack(mgr))
        vhLog("radio: the wheel's list stays ViceHook's copy (the game changed it since)");
    return true;
}
}  // namespace

// Whether a station of ours added at ADDED has its stream by NOW (ms). One picked within about 10 s of the add got no
// stream and the game switched the radio off; one picked after 60 s streamed (B13). Where between is not known.
bool radioStationStreams(uint64_t added, uint64_t now) { return now - added >= 60000; }
// STATION waits for its stream, asked on RADIO in CAR; 0 for none. True when that changed what waits: a mod that asks
// again each frame gets false, and no second log line.
bool tuneHoldTake(TuneHold& hold, uint32_t station, const void* radio, Vehicle car) {
    if (!station) radio = nullptr, car = {};
    if (hold.station == station && hold.radio == radio && hold.car == car) return false;
    hold = {station, radio, car};
    return true;
}
// What to do with the waiting tune now that the player has RADIO in CAR: 0 wait, 1 tune, 2 drop it, the player left the
// car it was asked in. Not on another station: the game changes a car's station by itself too, and nothing tells that from
// the player's pick (B13).
int tuneHoldStep(const TuneHold& hold, const void* radio, Vehicle car, bool streams) {
    if (!radio || hold.radio != radio || hold.car != car) return 2;
    return streams ? 1 : 0;
}
// A file of a station's TRACKS ended, HEARD or not; FAILED counts the ones in a row that weren't. False once a whole
// round of them failed: the station then starts no more files until the radio leaves it.
bool radioFileEnded(bool heard, size_t& failed, size_t tracks) {
    failed = heard ? 0 : failed + 1;
    return failed < tracks;
}

// The game's station array (+0x40) holds its unlocked stations first, UNLOCKED of them (+0x964): STATION goes in at the
// end of those, so every unlocked one keeps its place, and stationErase takes it out and puts the order back exactly
void stationInsert(uint8_t** arr, int32_t& count, int32_t& unlocked, uint8_t* station) {
    const int32_t at = std::clamp(unlocked, 0, count);
    memmove(arr + at + 1, arr + at, sizeof(*arr) * (count - at));
    arr[at] = station;
    unlocked = at + 1, count++;
}
bool stationErase(uint8_t** arr, int32_t& count, int32_t& unlocked, const uint8_t* station) {
    for (int32_t i = 0; i < count; i++)
        if (arr[i] == station) {
            if (i < unlocked) unlocked--;
            memmove(arr + i, arr + i + 1, sizeof(*arr) * (count - i - 1));
            arr[--count] = nullptr;
            return true;
        }
    return false;
}

// The wheel's list (MGR+0x08, u16 count +0x10, room +0x12): the game's own is full, so ours with more room takes its
// place while a station of ours is in, and the game's goes back when the last one is out. The pointer goes in before the
// bigger room and comes out after it, so the room is never more than the list has.
bool wheelListTake(uint8_t* mgr) {
    uint8_t*& list = *reinterpret_cast<uint8_t**>(mgr + 0x08);
    const uint16_t n = *reinterpret_cast<uint16_t*>(mgr + 0x10);
    uint16_t& room = *reinterpret_cast<uint16_t*>(mgr + 0x12);
    if (g_list && list == g_list) return true;
    if (!list || n > kListRoom) return false;
    if (!g_list) g_list = static_cast<uint8_t*>(VirtualAlloc(nullptr, kEntry * kListRoom, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!g_list || !memRead(list, g_list, kEntry * n)) return false;
    g_gameList = list, g_gameRoom = room;
    list = g_list;
    room = static_cast<uint16_t>(kListRoom);
    return true;
}
void wheelListErase(uint8_t* mgr, uint32_t hash) {
    uint16_t& n = *reinterpret_cast<uint16_t*>(mgr + 0x10);
    if (uint8_t* e = wheelEntry(mgr, hash)) {
        uint8_t* end = *reinterpret_cast<uint8_t**>(mgr + 0x08) + n * kEntry;
        memmove(e, e + kEntry, end - e - kEntry);
        n--;
    }
}
bool wheelListGiveBack(uint8_t* mgr) {
    uint8_t*& list = *reinterpret_cast<uint8_t**>(mgr + 0x08);
    const uint16_t n = *reinterpret_cast<uint16_t*>(mgr + 0x10);
    if (!g_gameList || list != g_list || n > g_gameRoom) return false;
    memcpy(g_gameList, g_list, kEntry * n);
    *reinterpret_cast<uint16_t*>(mgr + 0x12) = g_gameRoom;
    list = g_gameList;
    g_gameList = nullptr, g_gameRoom = 0;
    return true;
}

// Two reads a station, whatever is looked for: its record's address, then the record's hash (+8) and row place (+0x0C)
StationsLook stationsLook(uint8_t* mgr, uint32_t hash, BOOL (*read)(const void*, void*, size_t)) {
    StationsLook look;
    const int32_t n = *reinterpret_cast<int32_t*>(mgr + 0x840);
    for (; look.stations < n && look.stations < 256; look.stations++) {
        uint8_t* s = reinterpret_cast<uint8_t**>(mgr + 0x40)[look.stations];
        uint8_t* rec = nullptr;
        uint32_t of[2] = {};  // hash, row place
        if (!s || !read(s + 0x360, &rec, 8) || !rec || !read(rec + 8, of, 8)) continue;
        if (of[0] == hash && !look.found) look.found = s;
        if (of[0] == kSymphony && !look.symphonyRecord) look.symphonyRecord = rec;
        look.last = std::max(look.last, of[1]);
    }
    return look;
}

VH_API uint32_t radioStationAdd(const char* id, const char* name, const wchar_t* folder) {
    if (!id || !*id || !name || !*name) return vhLog("radioStationAdd: an id and a name"), 0;
    const double began = perfMs();
    double last = began;
    std::string took;
    auto step = [&](const char* what) {  // the time since the step before, for the log: a script's add holds the whole frame
        const double now = perfMs();
        char b[64];
        snprintf(b, sizeof(b), "%s%s %.2f", took.empty() ? "" : ", ", what, now - last);
        took += b;
        last = perfMs();
    };
    if (!ready("radioStationAdd")) return 0;
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(_ReturnAddress()), &module);
    const uint32_t hash = joaatLower(id);
    uint8_t* mgr = manager();
    std::lock_guard<std::mutex> lock(g_lock);
    step("ready");
    const StationsLook look = stationsLook(mgr, hash, memRead);
    step("stations");
    if (look.found) return vhLog("radioStationAdd: %s is a station already", id), 0;
    if (!look.symphonyRecord) return vhLog("radioStationAdd: Symphony FM's station isn't there"), 0;
    if (*reinterpret_cast<int32_t*>(mgr + 0x840) >= 256) return vhLog("radioStationAdd: no room for another station"), 0;
    uint8_t* record = static_cast<uint8_t*>(VirtualAlloc(nullptr, kRecord, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    auto fail = [&](const char* why) {  // nothing of it stays in the game
        if (record) VirtualFree(record, 0, MEM_RELEASE);
        if (g_stations.empty()) wheelListGiveBack(mgr);
        return vhLog("radioStationAdd: %s", why), 0u;
    };
    if (!record || !memRead(look.symphonyRecord, record, kRecord)) return fail("Symphony FM's record unreadable");
    memcpy(record + 8, &hash, 4);
    // Its place on the radio row (+0x0C, unique per station, 1000 apart in the game's data): after every other one
    const uint32_t order = look.last + 1000;
    memcpy(record + 0x0C, &order, 4);
    // The game streams a station's track lists or the row skips it (B13), so ours keeps Symphony FM's, turned down by
    // the record's volume offset (+0x10, dB): ViceHook's own files are what the player hears.
    // shortcut: -60 dB is the quietest that still streamed (B13, 2026-12-20; -100 is skipped); a silent track list of
    // our own would need audio in the game's files
    memcpy(record + 0x10, &kQuiet, 4);
    step("record");
    // the wheel's list: ours from now on, with room; the new entry borrows Symphony FM's icon
    if (!wheelReady(mgr) || *reinterpret_cast<uint16_t*>(mgr + 0x10) >= kListRoom) return fail("no room on the radio wheel for another station");
    uint64_t icon = 0;
    if (const uint8_t* e = wheelEntry(mgr, kSymphony)) memcpy(&icon, e + 8, 8);
    step("wheel list");
    const PatternResult& b = pattern(P_RADIO_BUILD);
    auto alloc = reinterpret_cast<void* (*)(size_t)>(b.at + 10 + *reinterpret_cast<const int32_t*>(b.at + 6));
    auto build = reinterpret_cast<void (*)(void*, const void*)>(b.at + 29 + *reinterpret_cast<const int32_t*>(b.at + 25));
    uint8_t* object = static_cast<uint8_t*>(alloc(0x660));
    if (!object) return fail("the game gave no memory for it");
    step("alloc");
    build(object, record);
    step("build");
    reinterpret_cast<void (*)(void*)>(pattern(P_RADIO_INIT).at)(object);  // the setup the game gives each station at boot
    step("init");
    wheelAdd(mgr, hash, icon);
    // Among the unlocked stations: the game tunes only the first +0x964 of its array (the unlocked ones, counted when it
    // sorts them), and moves the car's radio on from any station past them, ours too when picked on the car's radio row
    // (B13). The game doesn't sort again after it starts, so ours goes in at the end of the unlocked ones.
    stationInsert(reinterpret_cast<uint8_t**>(mgr + 0x40), *reinterpret_cast<int32_t*>(mgr + 0x840),
                  *reinterpret_cast<int32_t*>(mgr + 0x964), object);
    *reinterpret_cast<uint8_t*>(mgr + 0x978) = 1;  // the game counts and sorts the stations again
    step("insert");
    textLabelSetFor(module, hash, name);
    step("name label");
    const uint32_t title = joaatLower("vh_radio_title_" + std::to_string(hash));
    textLabelSetFor(module, title, "");
    step("title label");
    g_stations.push_back({hash, module, tracksIn(folder), object, record, title, icon, GetTickCount64()});
    vhLog("radioStationAdd: %s (0x%08X) \"%s\", %zu tracks, row place %u", id, hash, name, g_stations.back().tracks.size(), order);
    step("files and log");
    vhLog("radioStationAdd times, 0x%08X: %.2f ms over %d stations (%s)", hash, last - began, look.stations, took.c_str());
    return hash;
}

VH_API BOOL radioStationRemove(uint32_t station) {
    if (!ready("radioStationRemove")) return FALSE;
    std::lock_guard<std::mutex> lock(g_lock);
    return removeLocked(manager(), station) ? TRUE : FALSE;
}

// The wheel's icon of one of ours: a UI picture's name64
VH_API BOOL radioStationIcon(uint32_t station, uint64_t icon) {
    if (!ready("radioStationIcon")) return FALSE;
    uint8_t* mgr = manager();
    std::lock_guard<std::mutex> lock(g_lock);
    auto it = std::find_if(g_stations.begin(), g_stations.end(), [&](const Station& s) { return s.hash == station; });
    if (it == g_stations.end() || !wheelReady(mgr)) return FALSE;
    it->icon = icon;
    return memcpy(wheelEntry(mgr, station) + 8, &icon, 8), TRUE;
}

// The player's car radio to STATION (any of the game's, or ours), as the car's own request list asks for it; 0 gives
// the car its own choice back
VH_API BOOL radioStationTune(uint32_t station) {
    if (!ready("radioStationTune")) return FALSE;
    uint8_t* mgr = manager();
    const Vehicle car = playerCar();
    std::lock_guard<std::mutex> lock(g_lock);
    untune();
    if (!station) return letGo("tuned off"), TRUE;
    if (g_hold.station != station) letGo("another tune");
    auto it = std::find_if(g_stations.begin(), g_stations.end(), [&](const Station& s) { return s.hash == station; });
    const bool streams = it == g_stations.end() || radioStationStreams(it->added, GetTickCount64());
    if (!tuneLocked(mgr, station, streams)) return letGo("asked again, and refused"), FALSE;
    if (streams) tuneHoldTake(g_hold, 0, nullptr, {});  // tuned now, so it has nothing to wait for
    else if (tuneHoldTake(g_hold, station, radioOf(mgr), car))
        vhLog("radioStationTune: 0x%08X has no stream yet, tuned a minute after its add", station);
    return TRUE;
}

// The station the player's radio plays now, 0 for none
VH_API uint32_t radioStationNow() {
    uint8_t* mgr = knownBuild() ? manager() : nullptr;
    uint8_t* radio = mgr && pattern(P_RADIO_EMITTER).at ? radioOf(mgr) : nullptr;
    uint8_t* cur = nullptr;
    return radio && memRead(radio + 0x1C0, &cur, 8) ? hashOf(cur) : 0;
}

// Whether the player's radio is switched on. Its station at +0x1C0 stays the selected one when it's off. The u32 at
// +0x200 is 1 while it's on and 2 while it's off, but 1 too in a car whose radio nobody has switched yet, with it off
// (B46). The byte at +0x3d8 is 1 only while it's on, fresh cars included: read against the car menu's TURN ON / TURN
// OFF in five cars of four models, fresh and switched (homePC b46a-7a853d0). shortcut: both must say on.
bool radioOn() {
    uint8_t* mgr = manager();
    uint8_t* radio = mgr && pattern(P_RADIO_EMITTER).at ? radioOf(mgr) : nullptr;
    uint32_t state = 0;
    uint8_t playing = 0;
    return radio && memRead(radio + 0x200, &state, 4) && state == 1 && memRead(radio + 0x3d8, &playing, 1) && playing == 1;
}

// Each frame, on the script thread: while the player's radio is on and on one of ours, its files play one after another
void radioTick() {
    bool waits;
    {
        std::lock_guard<std::mutex> lock(g_lock);
        waits = g_hold.station != 0;
        if (g_stations.empty() && !g_sound) return g_rowTitle = 0, g_rowArtist = 0, void();
    }
    const ULONGLONG t = GetTickCount64();
    static ULONGLONG watched;  // a plugin reload drops every watcher, ours too: put them back now and then
    if (t - watched > 1000) {
        watched = t;
        static bool failed;
        const bool title = nativeWatch(kRowTitle, &rowTitle), artist = nativeWatch(kRowArtist, &rowArtist);
        if (!(title && artist) && !failed) vhLog("radio: the radio row's %s native can't be watched, so the row shows the game's own text", title ? "artist" : "title");
        failed = !(title && artist);
    }
    const bool on = radioOn();
    const uint32_t now = on ? radioStationNow() : 0;
    const Vehicle car = waits ? playerCar() : Vehicle{};
    std::lock_guard<std::mutex> lock(g_lock);
    if (waits && g_hold.station) {
        const uint32_t station = g_hold.station;
        auto h = std::find_if(g_stations.begin(), g_stations.end(), [&](const Station& s) { return s.hash == station; });
        uint8_t* mgr = manager();
        const int step = tuneHoldStep(g_hold, radioOf(mgr), car, h != g_stations.end() && radioStationStreams(h->added, t));
        if (step == 2) letGo("the player left that car");
        else if (step == 1) {
            tuneHoldTake(g_hold, 0, nullptr, {});
            if (tuneLocked(mgr, station, true)) vhLog("radioStationTune: 0x%08X tuned now", station);
            else vhLog("radioStationTune: 0x%08X given up, a minute after its add", station);
        }
    }
    auto it = std::find_if(g_stations.begin(), g_stations.end(), [&](const Station& s) { return s.hash == now; });
    if (it == g_stations.end()) g_rowTitle = 0, g_rowArtist = 0;
    else g_rowArtist = it->hash, g_rowTitle = it->title;  // the station's name label; the playing file's, set below
    if (it == g_stations.end() || it->tracks.empty()) {
        if (g_hearing) vhLog("radio: 0x%08X stops (%s)", g_hearing, on ? "another station" : "the radio is off");
        return stopSound();
    }
    if (g_hearing != now) stopSound(), g_hearing = now;
    const size_t count = it->tracks.size();
    // One file ended or failed. Stops with one line after a whole round of failures, until the radio leaves the station.
    auto ended = [&](bool heard, const std::wstring& file) {
        if (!heard) vhLog("radio: %ls won't play on 0x%08X", file.c_str(), now);
        if (!radioFileEnded(heard, g_failed, count)) vhLog("radio: none of 0x%08X's %zu files plays, so it stays quiet until it is picked again", now, count);
    };
    if (g_sound) {
        const std::wstring& file = it->tracks[(g_track - 1) % count];
        uint64_t samples = 0;
        if (!g_heard && audioState(g_sound, &samples, nullptr) && samples) {  // decoded, and playing for real
            g_heard = true;
            textLabelSetFor(it->module, it->title, titleOf(file).c_str());
            vhLog("radio: %ls plays on 0x%08X", file.c_str(), now);
        }
        if (audioPlaying(g_sound) == 1) return;
        audioStop(g_sound);  // frees the decoded file, about 10 MB a minute
        g_sound = 0;
        ended(g_heard, file);
    }
    if (g_failed >= count || t < g_nextStart) return;
    const std::wstring& file = it->tracks[g_track++ % count];
    g_sound = audioPlay(file.c_str(), 1.0f, FALSE), g_heard = false;
    g_nextStart = t + (g_sound ? 1000 : 5000);
    if (!g_sound) ended(false, file);
}

// A plugin's stations go when it is unloaded (on the script thread, through the tick: see core.cpp)
void radioDrop(HMODULE module) {
    uint8_t* mgr = manager();
    std::lock_guard<std::mutex> lock(g_lock);
    for (size_t i = g_stations.size(); i-- > 0;)
        if (g_stations[i].module == module) removeLocked(mgr, g_stations[i].hash);
}

// Every station out, the car's own request and the wheel's own list back (on the script thread, from the tick)
void radioStandDown() {
    uint8_t* mgr = manager();
    std::lock_guard<std::mutex> lock(g_lock);
    letGo("ViceHook stands down");
    untune();  // it may be on one of the game's stations, which no removal gives back
    while (!g_stations.empty()) removeLocked(mgr, g_stations.back().hash);
    stopSound();
    g_rowTitle = 0, g_rowArtist = 0;
}
