// B64: mod data in story saves (ViceHook.ini [saves] mod_data=1) and a log of what the game does with its story saves
// ([debug] save_log=1). Both are off without it, and then no hook goes in.
//
// The game's saves are never changed: each hook calls the game's own function with its arguments and gives its result
// back. The data goes in ViceHook's own files, one a save, found again by the save's key (savedata.cpp). A hook runs the
// rule (SaveSession) under a short lock and queues the rest: one thread reads and writes the files, in order, and another
// writes the log and looks for the folder of each save, because the game knows a save by its container's name only.
//
// Build 1.0.2.1, read in the exe:
//   0x28D1EA0 (storage)         the one writer of a story save: puts kind, time and tag into blob 0 (0x28D2030), hashes it and
//                               hands it to the system. 1: handed over. So at its start the save has no key yet.
//   0x28D2170 (storage, block)  the system's answer: [storage] becomes 5 (written) or 1 (failed)
//   0x28D3410 (storage, block)  a save was read: [storage] becomes 7 (taken) or 1 (refused)
//   0x28BBCF0 (load)            the pause menu's save screen (0) or load screen (1)
//   0x289F220 (slot, flag)      a save in memory started (0) or finished (1)
//   0x289EA30 (slot, ...)       a save in memory put back: 1 when it was
//
// What tells a load from a New Game, read by a second set of hooks. Each one is checked and left out alone:
//   0x2AFE490 (session)         the session's tick: +0x7C is its state, and in state 4 +0x1AC is 1 when a save was loaded and
//                               0 for a New Game. The tick clears the byte then, so it is read before the game's function.
//   0x98F828C                   the front-end's state: 7 New Game, 0xB loading, 0xC the load failed
//   0x21B9B90 (mode)            New Game picked while a story runs. The front-end drops the 7 on its next tick, so the
//                               session's tick can miss it.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "savelog.h"
#include "savedata.h"

#include <MinHook.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <mutex>
#include <set>
#include <utility>

// ---- the key ----

bool SaveKey::operator==(const SaveKey& o) const {
    return length == o.length && time == o.time && memcmp(tag, o.tag, sizeof(tag)) == 0;
}

bool saveKeyOf(const uint8_t* blob, size_t length, SaveKey* out) {
    if (!blob || length < kSaveBlobMin || length > kSaveBlobMax) return false;
    memcpy(out->tag, blob + length - 32, 32);
    memcpy(&out->time, blob + 0x20, 8);
    out->length = static_cast<uint32_t>(length);
    return true;
}

std::string saveKeyText(const SaveKey& k) {
    char s[80];
    int n = 0;
    for (int i = 0; i < 8; i++) n += snprintf(s + n, sizeof(s) - n, "%02x", k.tag[i]);
    snprintf(s + n, sizeof(s) - n, " length %u time %llu", k.length, static_cast<unsigned long long>(k.time));
    return s;
}

// ---- the session rule ----

int SaveSession::set(const std::string& name, const std::string& bytes) {
    if (!inStory()) return -4;
    if (bytes.empty()) {
        current_.erase(name);
        return 1;
    }
    if (bytes.size() > kValueMax) return -2;
    const bool isNew = !current_.count(name);
    if (isNew && current_.size() >= kNamesMax) return -3;
    size_t total = name.size() + bytes.size();
    for (auto& [n, b] : current_)
        if (n != name) total += n.size() + b.size();
    if (total > kTotalMax) return -6;
    current_[name] = bytes;
    return 1;
}

void SaveSession::goesOn() {
    if (!inStory_) return;
    waiting_ = 0;
    waitingSet_.clear();
}

void SaveSession::picture(Picture which) {
    goesOn();
    picture_[static_cast<int>(which)] = inStory() ? Copy{true, current_} : Copy{};  // never an older one
}

bool SaveSession::write(const std::string& slot, bool* noPicture) {
    goesOn();
    Copy& p = picture_[static_cast<int>(slot == "SARC0015" ? Picture::Autosave : Picture::Pause)];
    if (noPicture) *noPicture = !p.has;
    writing_ = true;
    writingSet_ = !inStory() ? Set{} : p.has ? std::move(p.set) : current_;
    if (!inStory() || bad_) writingSet_[kLost] = "1";  // or the next load of this save would say there was never any data
    p = {};
    return inStory();
}

bool SaveSession::written(bool ok, Set* out) {
    if (!writing_) return false;
    writing_ = false;
    if (ok) *out = std::move(writingSet_);
    writingSet_.clear();
    return ok;
}

uint32_t SaveSession::loaded(bool ok) {
    // The game can still refuse it after this (0x289DED0 decrypts it, 0x289DDE0 unpacks it) and read another one, or none.
    // So this decides nothing: start() does, with what the game says it loaded.
    waitingSet_.clear();
    waitingHere_ = waitingBad_ = false;
    return waiting_ = ok ? ++reads_ : 0;
}

void SaveSession::data(uint32_t read, const Set& set, bool bad) {
    if (!read) return;
    Set names = set;
    const bool lost = names.erase(kLost) || bad;
    if (read == waiting_) {
        waitingSet_ = std::move(names);
        waitingHere_ = true;
        waitingBad_ = lost;
    } else if (read == pending_) {
        current_ = std::move(names);
        bad_ = lost;
        pending_ = 0;
    }
}

SaveSession::Start SaveSession::start(bool saveLoaded) {
    const Start what = !saveLoaded ? Start::NewGame : waiting_ ? Start::Load : Start::Unseen;
    pending_ = what == Start::Load && !waitingHere_ ? waiting_ : 0;
    current_ = what == Start::Load ? std::move(waitingSet_) : Set{};
    bad_ = what == Start::Unseen || (what == Start::Load && !pending_ && waitingBad_);
    waitingSet_.clear();
    waiting_ = 0;
    inStory_ = true;
    for (Copy* of : {picture_, started_, done_})  // the story before this one
        of[0] = of[1] = {};
    return what;
}

void SaveSession::left() {
    goesOn();
    inStory_ = false;
    pending_ = 0;
    current_.clear();
    picture_[0] = picture_[1] = {};
}

void SaveSession::memoryStart(uint32_t slot) {
    if (slot > 1) return;
    goesOn();
    done_[slot] = {};  // the game writes over the slot from here
    started_[slot] = inStory() ? Copy{true, current_, bad_} : Copy{};
}

void SaveSession::memoryDone(uint32_t slot) {
    if (slot > 1 || !started_[slot].has) return;
    done_[slot] = std::move(started_[slot]);
    started_[slot] = {};
}

bool SaveSession::memoryRestore(uint32_t slot, bool ok) {
    left();
    if (!ok) return false;
    inStory_ = true;
    bad_ = slot > 1 || !done_[slot].has || done_[slot].bad;  // a slot nobody saw: its story can have had data
    if (slot > 1 || !done_[slot].has) return false;
    current_ = done_[slot].set;  // the slot stays: a second retry puts it back again
    return true;
}

// ---- the save's folder ----

namespace {

std::wstring envDir(const wchar_t* name) {
    wchar_t s[MAX_PATH * 2];
    const DWORD n = GetEnvironmentVariableW(name, s, MAX_PATH * 2);
    std::wstring d = n && n < MAX_PATH * 2 ? std::wstring(s, n) : std::wstring();
    while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
    return d;
}

// GetFinalPathNameByHandle's answer without its \\?\ prefix.
std::wstring plainPath(const wchar_t* s) {
    const std::wstring r(s);
    return r.rfind(L"\\\\?\\UNC\\", 0) == 0 ? L"\\\\" + r.substr(8) : r.rfind(L"\\\\?\\", 0) == 0 ? r.substr(4) : r;
}

// PATH as the disk has it: links, junctions and SUBST drives resolved. Empty when it can't be opened.
std::wstring realPath(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    wchar_t s[2048];
    const DWORD n = GetFinalPathNameByHandleW(h, s, 2048, FILE_NAME_NORMALIZED);
    CloseHandle(h);
    return n && n < 2048 ? plainPath(s) : std::wstring();
}

std::vector<std::wstring> foldersIn(const std::wstring& dir, const wchar_t* mask) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"\\" + mask).c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return out;
    struct Close { HANDLE h; ~Close() { FindClose(h); } } close{h};
    do {
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && wcscmp(d.cFileName, L".") && wcscmp(d.cFileName, L".."))
            out.push_back(dir + L"\\" + d.cFileName);
    } while (FindNextFileW(h, &d));
    return out;
}

// The layer builds a new version in v<N>.new and renames it to v<N> when it is whole. A folder can't be renamed while a
// file in it is open, whatever the sharing, so nothing but a finished v<N> is ever opened.
bool finishedVersion(const std::wstring& folder) {
    size_t i = folder.find_last_of(L'\\') + 1;
    if (i >= folder.size() || (folder[i] != L'v' && folder[i] != L'V') || i + 1 == folder.size()) return false;
    while (++i < folder.size())
        if (folder[i] < L'0' || folder[i] > L'9') return false;
    return true;
}

enum class Blob { Other, Match, Busy };
constexpr DWORD kPathMax = 2048;

// Has blob 0 at FILE this KEY? REAL (kPathMax) gets its resolved path. One short open: the thread runs first while the
// file is open, nothing in between allocates or waits, and Busy comes back unopened while the game writes a save. What
// is left is a write or a delete that starts in the microseconds of that one open, and this only opens finished versions.
Blob blobMatch(const wchar_t* file, const SaveKey& key, wchar_t* real) {
    const HANDLE me = GetCurrentThread();
    const int priority = GetThreadPriority(me);
    SetThreadPriority(me, THREAD_PRIORITY_TIME_CRITICAL);
    Blob r = saveWriting() ? Blob::Busy : Blob::Other;
    const HANDLE h = r == Blob::Busy ? INVALID_HANDLE_VALUE
                                     : CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size{}, tail{};
        SaveKey k{};
        DWORD a = 0, b = 0;
        tail.QuadPart = static_cast<LONGLONG>(key.length) - 32;
        k.length = key.length;
        bool ok = GetFileSizeEx(h, &size) && size.QuadPart == key.length && key.length >= kSaveBlobMin;
        ok = ok && SetFilePointerEx(h, LARGE_INTEGER{{0x20, 0}}, nullptr, FILE_BEGIN) && ReadFile(h, &k.time, 8, &a, nullptr) && a == 8;
        ok = ok && SetFilePointerEx(h, tail, nullptr, FILE_BEGIN) && ReadFile(h, k.tag, 32, &b, nullptr) && b == 32;
        if (ok && k == key) {
            r = Blob::Match;
            const DWORD n = GetFinalPathNameByHandleW(h, real, kPathMax, FILE_NAME_NORMALIZED);
            if (!n || n >= kPathMax) real[0] = 0;
        }
        CloseHandle(h);
    }
    SetThreadPriority(me, priority == THREAD_PRIORITY_ERROR_RETURN ? THREAD_PRIORITY_NORMAL : priority);
    return r;
}

}  // namespace

bool pathInside(const std::wstring& path, const std::wstring& dir) {
    if (dir.empty() || path.size() <= dir.size()) return false;
    const size_t n = dir.size();
    if (_wcsnicmp(path.c_str(), dir.c_str(), n) != 0) return false;
    return dir.back() == L'\\' || path[n] == L'\\';
}

std::vector<SaveHome> saveHomes() {
    std::vector<SaveHome> out;
    auto add = [&](const std::wstring& dir, const std::wstring& from, bool own) {
        if (dir.empty()) return;
        for (auto& h : out)
            if (!_wcsicmp(h.dir.c_str(), dir.c_str())) return;
        out.push_back({dir, from, own});
    };
    // what rt.ps1 and live.ps1 set for a test run, by layer family (larp and VODKA, darner, VIctory)
    add(envDir(L"LARP_DATA_DIR"), L"LARP_DATA_DIR", true);
    add(envDir(L"DARNER_DATA_DIR"), L"DARNER_DATA_DIR", true);
    if (const std::wstring v = envDir(L"VICTORY_HOME"); !v.empty()) add(v + L"\\data", L"VICTORY_HOME\\data", true);
    // A test run may only read its own copies, so with one of those set no other folder is ever listed or opened.
    if (!out.empty()) return out;
    // without one, where a layer keeps its data for this process
    if (const std::wstring local = envDir(L"LOCALAPPDATA"); !local.empty())
        for (const wchar_t* layer : {L"larp", L"vodka", L"victory", L"foxhound", L"darner", L"nerr", L"gimzzy"}) {
            add(local + L"\\" + layer + L"\\data", std::wstring(L"LOCALAPPDATA\\") + layer + L"\\data", false);
            add(local + L"\\" + layer, std::wstring(L"LOCALAPPDATA\\") + layer, false);
        }
    return out;
}

std::wstring saveFolderFind(const std::wstring& root, const std::string& name, const SaveKey& key, bool* cut) {
    if (root.empty() || name.empty()) return {};
    for (char c : name)  // it goes into a file mask
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-')) return {};
    const std::wstring mask = std::wstring(name.begin(), name.end()) + L"~*";
    for (auto& user : foldersIn(root + L"\\7952987A\\saves", L"*"))
        for (auto& title : foldersIn(user, L"*"))
            for (auto& save : foldersIn(title, mask.c_str()))
                for (auto& version : foldersIn(save, L"v*")) {
                    if (!finishedVersion(version)) continue;
                    wchar_t at[kPathMax];
                    const Blob b = blobMatch((version + L"\\0").c_str(), key, at);
                    if (b == Blob::Busy) {
                        if (cut) *cut = true;
                        return {};
                    }
                    if (b != Blob::Match) continue;
                    const std::wstring real = plainPath(at);
                    return real.size() > 2 ? real.substr(0, real.size() - 2) : version;
                }
    return {};
}

SavePlace savePlaceOf(const std::vector<SaveHome>& homes, const std::string& name, const SaveKey& key) {
    SavePlace p;
    std::vector<std::wstring> own;
    for (auto& h : homes)
        if (h.own)
            if (std::wstring r = realPath(h.dir); !r.empty()) own.push_back(r);
    for (auto& h : homes) {
        p.folder = saveFolderFind(h.dir, name, key, &p.cut);
        if (p.cut || !p.folder.empty()) break;  // half a search can't say where a save is, and one that has it is enough
    }
    // by the resolved path, so a link in the run's folder that leads out of it counts as outside
    p.own = std::any_of(own.begin(), own.end(), [&](const std::wstring& o) { return pathInside(p.folder, o); });
    return p;
}

// ---- the hooks ----

namespace {

constexpr uint64_t kFlow = 0x22844F89B113115Eull, kAuto = 0xC558FB942845F764ull, kQueue = 0x25B9A814D864F969ull,
                   kRetry = 0x067CE418333A1B8Aull;

struct Target {
    const char* name;
    uint32_t rva;
    const char* bytes;
};
const Target kTargets[kSaveHooks] = {
    {"write", 0x28D1EA0, "56 57 53 48 81 EC 50 01 00 00 48 8D 5C 24 28 48 89 CE 48 89 D9 E8 ? ? ? ? 41 B8 28 01 00 00"},
    {"written", 0x28D2170,
     "56 57 53 48 83 EC 20 48 89 CF 48 89 D1 48 89 D6 E8 ? ? ? ? 48 8D 0D ? ? ? ? 89 C3 E8 ? ? ? ? B8 05 00 00 00 85 DB 78"},
    {"read", 0x28D3410, "41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC B8 01 00 00 48 89 CD"},
    {"pause screen", 0x28BBCF0,
     "48 83 EC 28 85 C9 74 29 83 3D ? ? ? ? 01 74 3E 8B 15 ? ? ? ? 48 8D 0D ? ? ? ? E8 ? ? ? ? E8 ? ? ? ? 48 8D 0D "
     "? ? ? ? EB 15 83 3D ? ? ? ? 01 74 15"},
    {"memory save", 0x289F220,
     "53 48 83 EC 20 89 D3 E8 ? ? ? ? 83 F8 01 77 0C 89 C0 48 8D 0D ? ? ? ? 88 1C 08 48 83 C4 20 5B C3"},
    {"memory restore", 0x289EA30,
     "56 57 48 83 EC 28 89 D7 E8 ? ? ? ? 83 F8 05 74 4B 89 C1 89 C6 E8 ? ? ? ? 84 C0 74 3E 85 F6 74 12 83 FE 01 75 35"},
};

SaveFn g_orig[kSaveHooks];
std::atomic<int> g_hooked;

const Target kSignalTargets[kSaveSignals] = {
    {"session tick", 0x2AFE490, "56 57 53 48 83 EC 20 8B 41 7C 48 83 F8 09 0F 87 27 02 00 00 48 8D 15 ? ? ? ? 48 63 04 82 48 01 D0 FF E0"},
    {"New Game", 0x21B9B90,
     "56 48 83 EC 20 89 CE E8 ? ? ? ? 84 C0 75 06 48 83 C4 20 5E C3 B9 07 00 00 00 E8 ? ? ? ? 89 35 ? ? ? ? E8 ? ? ? ? 89 F1 "
     "E8 ? ? ? ? 90 48 83 C4 20 5E E9"},
};
// Both places name +0x1AC: the tick clears it in state 4 and goes to 7, and the end of a load sets it.
const Target kLoadByte[] = {
    {"tick's state 4", 0x2AFE682, "C7 41 78 04 00 00 00 48 89 CE B1 01 E8 ? ? ? ? C6 86 AC 01 00 00 00 C7 46 7C 07 00 00 00"},
    {"end of a load", 0x21B9DC0,
     "48 83 EC 28 49 89 D0 89 CA 48 8B 0D ? ? ? ? E8 ? ? ? ? E8 ? ? ? ? 48 8B 05 ? ? ? ? 31 C9 C6 80 AC 01 00 00 01 E8"},
};
constexpr uint32_t kFrontSet = 0x1AC7760, kFrontRead = 0x2AFE4DE, kFront = 0x98F828C;
constexpr uint32_t kFrontNewGame = 7, kFrontLoading = 0xB, kFrontLoadFailed = 0xC;

SaveFn g_signalOrig[kSaveSignals];
const uint32_t* g_front;  // null: its place wasn't proved, not read. Set before a hook goes in, like g_loadByte
bool g_loadByte;
std::atomic<uint64_t> g_tickLast{~0ull};

// How many writes each slot has had, so the folder search knows when the save it looks for was written over: the story's
// slots by number, then the player's and the settings', which the game writes often.
constexpr uint32_t kStorySlots = 32;
std::atomic<uint32_t> g_slotWrites[kStorySlots + 2];

std::atomic<uint32_t>* slotWrites(const char* slot) {
    if (strcmp(slot, "Player") == 0) return &g_slotWrites[kStorySlots];
    if (strcmp(slot, "SettingsProfileSettings") == 0) return &g_slotWrites[kStorySlots + 1];
    if (strncmp(slot, "SARC", 4) != 0) return nullptr;
    uint32_t n = 0;
    int digits = 0;
    for (const char* c = slot + 4; *c; c++, digits++) {
        if (*c < '0' || *c > '9' || digits == 4) return nullptr;
        n = n * 10 + static_cast<uint32_t>(*c - '0');
    }
    return digits && n < kStorySlots ? &g_slotWrites[n] : nullptr;
}

uint32_t slotWriteCount(const char* slot) {
    const std::atomic<uint32_t>* n = slotWrites(slot);
    return n ? n->load() : 0;
}

// The storage objects with a write on its way, from the writer's call to the system's answer: the folder search stays off
// the disk until then. One without a place, or an answer that never comes, keeps it off for good.
std::atomic<uint64_t> g_busy[8];
std::atomic<bool> g_busyFull;

void busyOn(uint64_t object) {
    if (!object) return;
    for (auto& b : g_busy) {
        uint64_t none = 0;
        if (b.compare_exchange_strong(none, object) || none == object) return;
    }
    g_busyFull = true;
}

void busyOff(uint64_t object) {
    for (auto& b : g_busy) {
        uint64_t was = object;
        if (object) b.compare_exchange_strong(was, 0);
    }
}

// What a hook saw. Plain bytes: it is copied through the ring.
struct Seen {
    uint32_t order, thread;
    uint64_t ms;
    uint64_t native;       // a watched native's id (HOOK is -1)
    int hook;
    bool after;            // the game's function has returned
    uint64_t a, b, result;
    bool held;             // a watched native that a plugin holds (holdGameSaves): the game didn't run it
    bool object, hasKind, hasKey;  // STATE and SLOT were read; KIND; KEY
    uint32_t state, kind;
    char slot[24];
    SaveKey key;
    uint32_t writes;       // of SLOT so far, this one too
    bool hasFront, frontNew, hasLoaded;  // the signals: FRONT was read, and it changed; LOADED was read
    uint8_t loaded;
    uint32_t front;
    bool stateNew;         // the session's state changed
    const char* rule;      // ruleOf's answer
};

struct Cell {
    std::atomic<uint32_t> turn;
    Seen seen;
};
constexpr uint32_t kCells = 512;
struct Ring {
    Cell cell[kCells];
    std::atomic<uint32_t> tail{0}, dropped{0};
    uint32_t head = 0;  // the log thread's
    Ring() {
        for (uint32_t i = 0; i < kCells; i++) cell[i].turn = i;
    }
    // Any thread. Never waits: a full ring drops the line and counts it.
    void push(const Seen& s) {
        uint32_t at = tail.load(std::memory_order_relaxed);
        for (;;) {
            Cell& c = cell[at % kCells];
            const int32_t d = static_cast<int32_t>(c.turn.load(std::memory_order_acquire) - at);
            if (d < 0) { dropped++; return; }
            if (d > 0) { at = tail.load(std::memory_order_relaxed); continue; }
            if (!tail.compare_exchange_weak(at, at + 1, std::memory_order_relaxed)) continue;
            c.seen = s;
            c.turn.store(at + 1, std::memory_order_release);
            return;
        }
    }
    bool pop(Seen* out) {
        Cell& c = cell[head % kCells];
        if (c.turn.load(std::memory_order_acquire) != head + 1) return false;
        *out = c.seen;
        c.turn.store(head + kCells, std::memory_order_release);
        head++;
        return true;
    }
};
Ring g_ring;
uint32_t g_order;  // under g_ruleLock

Seen seen(int hook, uint64_t a, uint64_t b) {
    Seen s;
    memset(&s, 0, sizeof(s));
    s.thread = GetCurrentThreadId();
    s.ms = GetTickCount64();
    s.hook = hook;
    s.a = a;
    s.b = b;
    return s;
}

// ---- the rule, run as the hooks see things ----

// Any thread. Held for a few copies only: never while the game's own function, a file, the log or a mod's handler runs.
std::mutex g_ruleLock;
SaveSession g_rule;
uint64_t g_writing;                // the storage object of the story save being written, 0 none
std::string g_waitSlot, g_slot;    // the slot of the save that waits, and of the running story's ("" for a New Game)
bool g_newGame;

struct Job {
    enum What { Read, Write, Started } what;
    uint32_t read;
    SaveKey key;
    std::string slot;
    SaveSession::Set set;
    uint32_t story = 0;  // Started: g_story when it was queued
};
// saveDataSet answers -4 from the start of a story, or a memory save put back, until its story_started reaches the
// handlers: a plugin that doesn't know of the new story yet can't put the old one's values in it.
uint32_t g_story;                  // its number
bool g_told;                       // that one was told
std::deque<Job> g_jobs;            // for the file thread, in order
HANDLE g_jobsWait;                 // null in the tests
std::atomic<bool> g_dataOn;        // [saves] mod_data=1 and every hook is in
std::wstring g_dataDir;            // set before the hooks go in

void queueJob(Job job) {
    if (!g_dataOn) return;
    g_jobs.push_back(std::move(job));
    if (g_jobsWait) SetEvent(g_jobsWait);
}

void newStory() {
    g_story++;
    g_told = false;
}

void queueStarted() {
    Job job{Job::Started};
    job.story = g_story;
    queueJob(std::move(job));
}

const char* startRule(bool saveLoaded) {
    newStory();
    const SaveSession::Start what = g_rule.start(saveLoaded);
    g_newGame = what == SaveSession::Start::NewGame;
    g_slot = what == SaveSession::Start::Load ? g_waitSlot : "";
    switch (what) {
    case SaveSession::Start::Load: return "a story start, with the last save that was read";
    case SaveSession::Start::NewGame: return "a story start with no save: New Game";
    default: return "a story start with a save this log never saw: no data";
    }
}

// What one line changes, in words, or "". WRITTEN: the data of the write that S answers.
const char* ruleOf(const Seen& s, SaveSession::Set* written) {
    if (s.hook < 0) {
        // held or refused, the game took no picture
        if (s.held || !(s.result & 0xFF)) return "";
        if (s.native == kAuto) g_rule.picture(SaveSession::Picture::Autosave);
        if (s.native != kRetry) return "";  // the flow native says nothing: missions call it too
        // Restart Mission too, if it comes this way. A memory save is put back a moment later, and that one brings its data.
        g_rule.left();
        return "a retry: no data until a memory save is put back or a story starts";
    }
    if (s.hook >= kSaveHooks) {
        const char* failed = "";
        if (s.hasFront && s.frontNew && s.front == kFrontLoadFailed) {
            g_rule.loaded(false);
            failed = "the load failed: no save waits";
        }
        // Its first tick in state 4 only: that tick clears the byte
        if (s.object && s.stateNew && s.state == 4 && s.hasLoaded) {
            const char* r = startRule(s.loaded != 0);
            queueStarted();
            return r;
        }
        const bool picked = s.hasFront && s.front == kFrontNewGame && (s.frontNew || s.hook == kSaveHooks + kSignalNewGame);
        return picked ? startRule(false) : failed;  // state 4 follows, and that one tells the mods
    }
    const bool story = s.hasKind && s.kind == 1;
    switch (s.hook) {
    case kSaveWrite: {
        // The rule follows one write at a time. The game starts the next one after the answer to this one
        const bool lost = !s.after && g_writing && (story || g_writing == s.a);
        // At the start: the system's answer can come before the writer returns
        if (s.after ? !static_cast<uint32_t>(s.result) && g_writing == s.a : g_writing == s.a) {
            g_writing = 0;
            g_rule.written(false, nullptr);
            if (s.after) return "the write was not handed over: its data goes";
        }
        if (s.after || !story)
            return lost ? "the story save before this one was never answered: it gets no data" : "";
        bool none = false;
        g_writing = s.a;
        if (!g_rule.write(s.slot, &none))
            return lost ? "the story save before this one was never answered: it gets no data. No story's data is known: this save gets none"
                        : "no story's data is known: this save gets none";
        if (lost)
            return none ? "the story save before this one was never answered: it gets no data. This save had no picture: the data as it is now"
                        : "the story save before this one was never answered: it gets no data. This save goes with its picture";
        return none ? "this save had no picture: the data as it is now" : "this save goes with its picture";
    }
    case kSaveWritten:
        if (!written) return "";
        if (!s.object || s.state != 5) return "the write failed: its data goes";
        if (!s.hasKey || !story) return "the write went through, but its key can't be read";
        if (!written->empty()) queueJob({Job::Write, 0, s.key, s.slot, std::move(*written)});
        return "the write went through: its data goes with this key";
    case kSaveRead: {
        if (s.hasKind && !story && s.state == 7) return "";
        // a refused settings or player save says nothing about the story
        if ((s.state != 7 || !story) && s.slot[0] && strncmp(s.slot, "SARC", 4) != 0) return "";
        const uint32_t read = g_rule.loaded(s.state == 7 && story);
        if (s.state != 7) return "a refused read: it changes nothing in the running story, and no save waits";
        if (!read) return "a read whose key can't be read: no save waits";
        g_waitSlot = s.slot;
        if (g_dataOn) queueJob({Job::Read, read, s.key});
        else g_rule.data(read, {});
        return "a story save waits for the story start";
    }
    case kSavePause:
        if (!s.after && !static_cast<uint32_t>(s.a)) g_rule.picture(SaveSession::Picture::Pause);
        return "";
    case kSaveMemoryFlag:
        if (static_cast<uint8_t>(s.b)) g_rule.memoryDone(static_cast<uint32_t>(s.a));
        else g_rule.memoryStart(static_cast<uint32_t>(s.a));
        return "";
    case kSaveMemoryRestore: {
        if (!s.after) return "";
        const bool ok = static_cast<uint8_t>(s.result) != 0, back = g_rule.memoryRestore(static_cast<uint32_t>(s.a), ok);
        if (!ok) return "that memory save was not put back: no data until the next story start";
        g_newGame = false;
        newStory();
        queueStarted();
        return back ? "the data of that memory save is back" : "a memory save this log never saw is back: no data";
    }
    }
    return "";
}

// Every line goes through here: the rule and the log see them in one order.
void note(Seen* s, SaveSession::Set* written = nullptr) {
    std::lock_guard lock(g_ruleLock);
    s->order = ++g_order;
    s->rule = ruleOf(*s, written);
    g_ring.push(*s);
}

// The data of the write that the system answers now, if it is the one the rule follows.
bool takeWritten(uint64_t object, SaveSession::Set* out) {
    std::lock_guard lock(g_ruleLock);
    if (!object || g_writing != object) return false;
    g_writing = 0;
    return g_rule.written(true, out);
}

// Where a storage object keeps the slot's name (0: not read), the kind (0: in blob 0, at 8) and blob 0's address (0: not read).
struct Layout {
    uint32_t name;
    bool nameIsPointer;
    uint32_t kind, blob;
};
constexpr Layout kWriteStart{0x3D8, false, 0x2B8, 0}, kWriteDone{0x3D8, false, 0x2B8, 0x648}, kReadStart{0x420, true, 0, 0},
    kReadDone{0, false, 0, 0x650};

// Any of it can be gone or half made: a fault leaves the rest out.
void readObject(Seen* s, uint64_t object, const Layout& at) {
    __try {
        const uint8_t* o = reinterpret_cast<const uint8_t*>(object);
        if (!o) return;
        memcpy(&s->state, o, 4);
        s->object = true;
        const char* name = at.name ? reinterpret_cast<const char*>(o + at.name) : nullptr;
        if (at.nameIsPointer) memcpy(&name, o + at.name, 8);
        for (size_t i = 0; name && i + 1 < sizeof(s->slot); i++) {
            const char c = name[i];
            if (c < 0x21 || c > 0x7E) break;
            s->slot[i] = c;
        }
        if (at.kind) {
            memcpy(&s->kind, o + at.kind, 4);
            s->hasKind = true;
        }
        if (!at.blob) return;
        const uint8_t* blob;
        uint32_t length;
        memcpy(&blob, o + at.blob, 8);
        memcpy(&length, o + 0x758, 4);
        if (!saveKeyOf(blob, length, &s->key)) return;
        if (!at.kind) memcpy(&s->kind, blob + 8, 4);
        s->hasKind = s->hasKey = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// No key in either line. Before the call blob 0 still has the last save's time and tag; after it the system may have
// answered already, and the object can be on its next write.
uint64_t __fastcall hkWrite(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    Seen before = seen(kSaveWrite, a, b);
    readObject(&before, a, kWriteStart);
    note(&before);
    std::atomic<uint32_t>* const writes = slotWrites(before.slot);
    if (writes) (*writes)++;
    busyOn(a);
    const uint64_t r = g_orig[kSaveWrite](a, b, c, d);
    if (!static_cast<uint32_t>(r)) {  // not handed over: no answer comes, and the slot keeps what it had
        if (writes) (*writes)--;
        busyOff(a);
    }
    Seen s = seen(kSaveWrite, a, b);
    s.after = true;
    s.result = r;
    readObject(&s, a, kWriteStart);
    note(&s);
    return r;
}

// Slot, kind and key are read before the game's function: once it has set the state, the game can start the next write
// on the same object, so the data that goes with this one is taken out before it too. The state is there only after it, and
// a quick reader in the game can have reset it by then: this save then gets no data. The block in B is freed by the game's function, so nothing here reads it.
uint64_t __fastcall hkWritten(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    Seen before;
    memset(&before, 0, sizeof(before));
    readObject(&before, a, kWriteDone);
    before.writes = slotWriteCount(before.slot);
    busyOff(a);
    SaveSession::Set data;
    const bool ours = takeWritten(a, &data);
    const uint64_t r = g_orig[kSaveWritten](a, b, c, d);
    Seen s = seen(kSaveWritten, a, b);
    s.after = true;
    s.result = r;
    readObject(&s, a, kWriteStart);  // the state
    memcpy(s.slot, before.slot, sizeof(s.slot));
    s.kind = before.kind;
    s.hasKind = before.hasKind;
    s.key = before.key;
    s.hasKey = before.hasKey;
    s.writes = before.writes;
    note(&s, ours ? &data : nullptr);
    return r;
}

// The slot's name is the caller's, and it can be gone once the state is set, so it is read before. The game's function
// fills in blob 0, so the kind and the key are read after. The state: as in hkWritten.
uint64_t __fastcall hkRead(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    Seen before;
    memset(&before, 0, sizeof(before));
    readObject(&before, a, kReadStart);
    before.writes = slotWriteCount(before.slot);
    const uint64_t r = g_orig[kSaveRead](a, b, c, d);
    Seen s = seen(kSaveRead, a, b);
    s.after = true;
    s.result = r;
    readObject(&s, a, kReadDone);
    memcpy(s.slot, before.slot, sizeof(s.slot));
    s.writes = before.writes;
    note(&s);
    return r;
}

template <int Which>
uint64_t __fastcall hkPlain(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    // The memory flag's setter only sets it. The other two get a line before the call as well: a save they start can be
    // written on another thread before they return.
    if constexpr (Which != kSaveMemoryFlag) {
        Seen before = seen(Which, a, b);
        note(&before);
    }
    const uint64_t r = g_orig[Which](a, b, c, d);
    Seen s = seen(Which, a, b);
    s.after = true;
    s.result = r;
    note(&s);
    return r;
}

const SaveFn kDetours[kSaveHooks] = {&hkWrite, &hkWritten, &hkRead, &hkPlain<kSavePause>, &hkPlain<kSaveMemoryFlag>,
                                     &hkPlain<kSaveMemoryRestore>};

void readFront(Seen* s) {
    __try {
        if (!g_front) return;
        memcpy(&s->front, g_front, 4);
        s->hasFront = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void readSession(Seen* s, uint64_t session) {
    __try {
        const uint8_t* o = reinterpret_cast<const uint8_t*>(session);
        if (!o) return;
        memcpy(&s->state, o + 0x7C, 4);
        s->object = true;
        if (!g_loadByte) return;
        s->loaded = o[0x1AC];
        s->hasLoaded = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Every frame, so it gives a line only when something in it changed. Before the game's function, which clears the byte.
uint64_t __fastcall hkTick(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    Seen s;
    memset(&s, 0, sizeof(s));
    readSession(&s, a);
    readFront(&s);
    const uint64_t now = uint64_t{s.front} << 32 | uint64_t{s.hasFront} << 31 | uint64_t{s.object} << 30 |
                         uint64_t{s.hasLoaded} << 29 | uint64_t{s.loaded} << 16 | (s.state & 0xFFFF);
    const uint64_t was = g_tickLast.exchange(now, std::memory_order_relaxed);
    if (now != was) {
        Seen line = seen(kSaveHooks + kSignalTick, a, 0);
        line.state = s.state;
        line.object = s.object;
        line.loaded = s.loaded;
        line.hasLoaded = s.hasLoaded;
        line.front = s.front;
        line.hasFront = s.hasFront;
        line.stateNew = was == ~0ull || !(was >> 30 & 1) || (was & 0xFFFF) != (s.state & 0xFFFF);
        line.frontNew = s.hasFront && (was == ~0ull || static_cast<uint32_t>(was >> 32) != s.front);
        note(&line);
    }
    return g_signalOrig[kSignalTick](a, b, c, d);
}

// The game asks first whether it may start one: only a front-end at 7 after the call says it did.
uint64_t __fastcall hkNewGame(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    const uint64_t from = reinterpret_cast<uint64_t>(_ReturnAddress());
    const uint64_t r = g_signalOrig[kSignalNewGame](a, b, c, d);
    Seen s = seen(kSaveHooks + kSignalNewGame, a, from - reinterpret_cast<uint64_t>(gameBase()));
    s.after = true;
    s.result = r;
    readFront(&s);
    note(&s);
    return r;
}

const SaveFn kSignalDetours[kSaveSignals] = {&hkTick, &hkNewGame};

void onNative(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret) {
    Seen s = seen(-1, argc > 0 ? args[0] : 0, argc > 1 ? args[1] : 0);
    s.native = id;
    s.after = true;
    s.result = ret ? ret[0] : 0;
    s.held = nativeHeld();
    note(&s);
}

// ---- the log thread ----

const char* nativeName(uint64_t id) {
    return id == kFlow ? "story flow native" : id == kAuto ? "autosave native" : id == kRetry ? "retry native" : "memory save native";
}

std::string lineOf(const Seen& s) {
    const auto num = [](uint64_t v) { return std::to_string(static_cast<unsigned long long>(v)); };
    std::string l = "savelog #" + num(s.order) + " ms " + num(s.ms) + " thread " + num(s.thread) + " ";
    if (s.hook < 0)
        return l + nativeName(s.native) + " (" +
               num(static_cast<uint32_t>(s.a)) + ", " + num(static_cast<uint32_t>(s.b)) + ") " +
               (s.held ? "held by a plugin, not made" : "gave " + num(static_cast<uint32_t>(s.result))) +
               (s.native != kRetry ? "" : static_cast<uint32_t>(s.a) == 1 ? ", a checkpoint retry" : static_cast<uint32_t>(s.a) == 0 ? ", the mission's start" : "");
    if (s.hook >= kSaveHooks) {
        const bool tick = s.hook == kSaveHooks + kSignalTick;
        l += tick ? "session tick" : "New Game function (" + num(static_cast<uint32_t>(s.a)) + ")";
        if (!tick) {
            char from[24];
            snprintf(from, sizeof(from), "%llX", static_cast<unsigned long long>(s.b));
            l += std::string(" called from ") + from;
        } else if (!s.object) l += ", the session can't be read";
        else l += ", state " + num(s.state) + (s.hasLoaded ? ", save loaded " + num(s.loaded) : ", save loaded not read");
        if (!s.hasFront) return l + ", front-end not read";
        return l + ", front-end " + num(s.front) + (s.front == kFrontNewGame ? " (New Game)" : s.front == kFrontLoading ? " (loading)" :
               s.front == kFrontLoadFailed ? " (the load failed)" : "");
    }
    l += kTargets[s.hook].name;
    if (s.hook == kSavePause || s.hook == kSaveMemoryFlag || s.hook == kSaveMemoryRestore) {
        l += " (" + num(static_cast<uint32_t>(s.a));
        if (s.hook == kSaveMemoryFlag) l += ", " + num(static_cast<uint8_t>(s.b));
        return l + ")" + (s.hook == kSaveMemoryFlag ? "" : s.after ? " end, gave " + num(static_cast<uint8_t>(s.result)) : " start");
    }
    if (s.hook == kSaveWrite) l += s.after ? " end, gave " + num(static_cast<uint32_t>(s.result)) : " start";
    if (!s.object) return l + ", the storage object can't be read";
    l += ", state " + num(s.state) + ", slot " + (s.slot[0] ? s.slot : "(none)");
    if (s.hasKind) l += ", kind " + num(s.kind);
    return s.hook == kSaveWrite ? l : l + (s.hasKey ? ", key " + saveKeyText(s.key) : ", no key");
}

// Lines for what waits in the ring. LOOK is called for each save that was written or read.
// BRIEF, for data without the log: only what the rule says.
template <class Say, class Look>
void drain(Say say, Look look, bool brief = false) {
    static Seen last;
    static uint32_t repeats;
    Seen s;
    while (g_ring.pop(&s)) {
        if (brief) {
            if (*s.rule) say(std::string("save data: ") + s.rule);
            continue;
        }
        // a script can ask for the same thing every frame
        if (s.hook < 0 && last.hook < 0 && s.native == last.native && s.a == last.a && s.b == last.b && s.result == last.result &&
            s.held == last.held && !*s.rule) {
            repeats++;
            continue;
        }
        if (repeats) say("savelog: that native call came " + std::to_string(repeats) + " more times");
        repeats = 0;
        last = s;
        say(lineOf(s));
        if (*s.rule) say("savelog #" + std::to_string(s.order) + " rule: " + s.rule);
        if (s.hasKey && ((s.hook == kSaveWritten && s.state == 5) || (s.hook == kSaveRead && s.state == 7))) look(s);
    }
    if (const uint32_t n = g_ring.dropped.exchange(0); n && !brief) say("savelog SETUP: " + std::to_string(n) + " lines were dropped, the ring was full");
}

// The line on where a save is. "savelog SETUP:" is what a run looks for: this run can't be trusted, and it stops there.
std::wstring folderLine(const std::vector<SaveHome>& homes, const Seen& s, int most, DWORD pause) {
    SavePlace p;
    for (int tries = 0, waits = 0; tries < most && waits < most * 15;) {
        p = savePlaceOf(homes, s.slot, s.key);
        if (!p.folder.empty()) break;
        (p.cut ? waits : tries)++;
        Sleep(pause);
    }
    const std::wstring number = L"#" + std::to_wstring(s.order) + L" ";
    const std::wstring name = number + std::wstring(s.slot, s.slot + strlen(s.slot));
    if (p.cut) return L"savelog SETUP: " + name + L": not looked for, the game was still writing a save";
    if (p.own) return L"savelog " + number + L"folder, inside the run's: " + p.folder;
    if (!p.folder.empty()) return L"savelog SETUP: " + name + L" is outside the run's save folder: " + p.folder;
    // a later write to the slot took this save's place
    return slotWriteCount(s.slot) != s.writes ? L"savelog " + name + L": no folder has this save any more, the slot was written again since"
                                              : L"savelog SETUP: " + name + L": no folder with this save was found";
}

void logFolder(const std::vector<SaveHome>& homes, const Seen& s) {
    Sleep(300);  // the layer may still be putting the folder in place or tidying up behind it
    vhLog("%ls", folderLine(homes, s, 20, 100).c_str());
}

bool g_logOn;  // [debug] save_log=1, set before the thread starts

void logLoop() {
    while (!g_logOn) {
        drain([](const std::string& l) { vhLog("%s", l.c_str()); }, [](const Seen&) {}, true);
        Sleep(50);
    }
    const std::vector<SaveHome> homes = saveHomes();
    bool own = false;
    for (auto& h : homes)
        if (h.own) vhLog("savelog: the run's save folder is %ls (%ls)", h.dir.c_str(), h.from.c_str()), own = true;
    if (!own) vhLog("savelog SETUP: LARP_DATA_DIR, DARNER_DATA_DIR and VICTORY_HOME are not set, so this run has no save folder of its own");
    for (;;) {
        drain([](const std::string& l) { vhLog("%s", l.c_str()); }, [&](const Seen& s) { logFolder(homes, s); });
        Sleep(50);
    }
}

// An error in here ends the log, not the game.
DWORD WINAPI logThread(void*) {
    __try {
        logLoop();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("savelog SETUP: the log thread failed, nothing more is logged");
    }
    return 0;
}

// ---- the file thread ----

// "N names", and whether the set is marked as one with data missing.
std::string namesText(const SaveSession::Set& set) {
    const size_t marks = set.count(SaveSession::kLost);
    return std::to_string(set.size() - marks) + " names" + (marks ? " and the mark that older data can't be read" : "");
}

// One job, with the lock held only to take it and to give the session what was read. False: none waits.
template <class Say, class Emit>
bool runJob(Say say, Emit emit) {
    Job job;
    {
        std::lock_guard lock(g_ruleLock);
        if (g_jobs.empty()) return false;
        job = std::move(g_jobs.front());
        g_jobs.pop_front();
    }
    if (job.what == Job::Write) {
        const std::string why = saveDataWrite(g_dataDir, job.key, job.slot, job.set);
        say("save data: " + (why.empty() ? namesText(job.set) + " kept for " : "not kept, " + why + ", for ") + job.slot + ", key " +
            saveKeyText(job.key));
    } else if (job.what == Job::Read) {
        SaveSession::Set set;
        const std::string why = saveDataRead(g_dataDir, job.key, &set);
        say("save data: " + (why.empty() ? namesText(set) : "no data, " + why + ",") + " for key " + saveKeyText(job.key));
        std::lock_guard lock(g_ruleLock);
        g_rule.data(job.read, set, !why.empty());
    } else {
        // As the story is now: the read before it in the queue is done
        std::string json;
        {
            std::lock_guard lock(g_ruleLock);
            if (!g_rule.inStory() || job.story != g_story) return true;  // it ended, or another one started and tells it
            for (const char c : g_slot)
                if (isalnum(static_cast<unsigned char>(c))) json += c;
            json = std::string("{\"new_game\": ") + (g_newGame ? "true" : "false") + ", \"slot\": \"" + json + "\", \"data\": " +
                   (g_rule.current().empty() ? "false" : "true") + ", \"unreadable\": " + (g_rule.unreadable() ? "true" : "false") + "}";
        }
        emit(json, job.story);
    }
    return true;
}

void tellStory(const std::string& json, uint32_t story) {
    if (!eventEmitFrom("story_started", json.c_str(), nullptr, story)) saveDataTold(story);  // no handler will hear of it
}

void fileLoop() {
    for (;; WaitForSingleObject(g_jobsWait, INFINITE))
        while (runJob([](const std::string& l) { vhLog("%s", l.c_str()); }, tellStory)) {}
}

DWORD WINAPI fileThread(void*) {
    __try {
        fileLoop();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_dataOn = false;
        vhLog("save data: off, its thread failed. The files that were written stay");
    }
    return 0;
}

}  // namespace

void saveDataTold(uint32_t story) {
    std::lock_guard lock(g_ruleLock);
    if (story == g_story) g_told = true;  // an older one's event opens nothing
}

bool saveWriting() {
    if (g_busyFull) return true;
    for (auto& b : g_busy)
        if (b.load()) return true;
    return false;
}

namespace {

// "" when T is in the exe once and at its place.
std::string findTarget(const Target& t, void** out) {
    int n = 0;
    *out = patternFind(t.bytes, &n);
    if (n != 1) return std::string("the ") + t.name + " function was found " + std::to_string(n) + " times";
    if (static_cast<uint8_t*>(*out) != gameBase() + t.rva)
        return std::string("the ") + t.name + " function isn't where build 1.0.2.1 has it";
    return "";
}

// The address an instruction with a 4-byte distance names: BYTES, the distance, LAST, and END bytes long. 0: not that one.
uint32_t namedBy(uint32_t rva, uint16_t bytes, uint8_t last) {
    __try {
        const uint8_t* at = gameBase() + rva;
        int32_t off;
        memcpy(&off, at + 2, 4);
        return memcmp(at, &bytes, 2) == 0 && at[6] == last ? rva + static_cast<uint32_t>(off) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

}  // namespace

std::string saveLogFind(void** out) {
    if (!knownBuild()) return "this game build isn't known";
    for (int i = 0; i < kSaveHooks; i++)
        if (std::string why = findTarget(kTargets[i], &out[i]); !why.empty()) return why;
    return "";
}

std::vector<std::string> saveSignalFind(SaveSignals* out) {
    *out = {};
    if (!knownBuild()) return {"this game build isn't known"};
    std::vector<std::string> why;
    for (int i = 0; i < kSaveSignals; i++)
        if (std::string w = findTarget(kSignalTargets[i], &out->at[i]); !w.empty()) {
            out->at[i] = nullptr;
            why.push_back(w);
        }
    out->loadByte = true;
    for (auto& t : kLoadByte) {
        void* at;
        if (std::string w = findTarget(t, &at); !w.empty()) {
            out->loadByte = false;
            why.push_back("the save-loaded byte: " + w);
        }
    }
    // The setter (mov [front], ecx; ret) ends its mov at 6, the tick's compare with 0xC ends at 7
    const uint32_t set = namedBy(kFrontSet, 0x0D89, 0xC3), read = namedBy(kFrontRead, 0x3D83, 0x0C);
    if (set && read && set + 6 == kFront && read + 7 == kFront) out->front = reinterpret_cast<const uint32_t*>(gameBase() + kFront);
    else why.push_back("the front-end's state isn't where build 1.0.2.1 has it");
    return why;
}

std::string saveLogInstall() {
    void* at[kSaveHooks]{};
    if (std::string why = saveLogFind(at); !why.empty()) return why;
    MH_STATUS st = MH_OK;
    int made = 0;
    for (; made < kSaveHooks; made++) {
        st = MH_CreateHook(at[made], reinterpret_cast<void*>(kDetours[made]), reinterpret_cast<void**>(&g_orig[made]));
        if (st != MH_OK) break;
    }
    if (st == MH_OK) {
        for (void* f : at)
            if (st = MH_EnableHook(f); st != MH_OK) break;
        if (st == MH_OK) {
            g_hooked = kSaveHooks;
            return "";
        }
        // Off again, but not removed: a game thread can still be inside one of them
        for (void* f : at) MH_DisableHook(f);
        return std::string("a hook didn't go in (") + MH_StatusToString(st) + ")";
    }
    for (int i = 0; i < made; i++) MH_RemoveHook(at[i]);  // none was ever on
    return std::string("a hook couldn't be made (") + MH_StatusToString(st) + ")";
}

int saveLogHooked() { return g_hooked; }

std::vector<std::string> saveSignalInstall() {
    SaveSignals found;
    std::vector<std::string> why = saveSignalFind(&found);
    g_front = found.front;
    g_loadByte = found.loadByte;
    for (int i = 0; i < kSaveSignals; i++) {
        if (!found.at[i]) continue;
        MH_STATUS st = MH_CreateHook(found.at[i], reinterpret_cast<void*>(kSignalDetours[i]), reinterpret_cast<void**>(&g_signalOrig[i]));
        if (st == MH_OK && (st = MH_EnableHook(found.at[i])) != MH_OK) MH_RemoveHook(found.at[i]);  // it was never on
        if (st != MH_OK) why.push_back(std::string("the ") + kSignalTargets[i].name + " hook didn't go in (" + MH_StatusToString(st) + ")");
    }
    return why;
}

std::string saveNotReadLine(const std::string& why) { return "savelog SETUP: not read, " + why; }
std::string saveNativesLine(int on) {
    return std::string(on == 4 ? "savelog: " : "savelog SETUP: ") + std::to_string(on) +
           " of 4 natives watched (story flow, autosave, memory save, retry)";
}

namespace {
constexpr int kStarting = -1;
std::atomic<int> g_natives{kStarting};  // how many of the 4 are watched. The first tick looks
std::atomic<bool> g_watchNow{true};     // at the next tick, not a second after the last look
int g_nativesSaid = kStarting;          // the number the log has
bool startThread(LPTHREAD_START_ROUTINE f) {
    HANDLE h = CreateThread(nullptr, 0, f, nullptr, 0, nullptr);
    if (h) CloseHandle(h);
    return h != nullptr;
}
}  // namespace

void saveLogStart(bool log, const std::wstring& dataDir) {
    bool data = !dataDir.empty();
    const auto dataOff = [&](const std::string& why) {
        if (data) vhLog("save data: off, %s", why.c_str());
        g_dataOn = data = false;
    };
    if (data) {  // it needs every one of them, so on another build it puts nothing in
        SaveSignals found;
        if (const std::vector<std::string> why = saveSignalFind(&found); !why.empty()) dataOff(why[0]);
    }
    if (data) {
        g_dataDir = dataDir;
        g_jobsWait = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        g_dataOn = g_jobsWait != nullptr;  // before the hooks: they queue the first read
        if (!g_dataOn || !startThread(fileThread)) dataOff("its thread didn't start");
    }
    if (!log && !data) return;
    if (std::string why = saveLogInstall(); !why.empty()) {
        if (log) vhLog("savelog SETUP: off, %s. No save hook is in", why.c_str());
        dataOff(why);
        return;
    }
    if (log) vhLog("savelog: %d hooks are in (ViceHook.ini [debug] save_log=1)%s", kSaveHooks, data ? "" : ". They only log");
    // The saves are still logged without these, but the run can't answer what it is for
    const std::vector<std::string> unread = saveSignalInstall();
    if (log)
        for (const std::string& why : unread) vhLog("%s", saveNotReadLine(why).c_str());
    if (log && unread.empty()) vhLog("savelog: the session's state, the front-end's state and New Game are read too");
    if (!unread.empty()) dataOff(unread[0]);
    if (!log && !data) return;
    g_logOn = log;
    if (!startThread(logThread)) vhLog("savelog SETUP: the log thread didn't start (%lu), nothing is logged", GetLastError());
}

// ---- the calls for mods ----

namespace {
bool goodName(const char* name) {
    if (!name) return false;
    const size_t n = strnlen(name, 65);
    return n && n <= 64 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, static_cast<int>(n), nullptr, 0);
}

// Once for each name and limit, and no more than 100 lines.
void sayLimit(const std::string& name, int r) {
    static std::set<std::pair<std::string, int>> said;
    {
        std::lock_guard lock(g_ruleLock);
        if (said.size() >= 100 || !said.insert({name, r}).second) return;
    }
    vhLog("save data: \"%s\" was not set, %s", name.c_str(),
          r == -2 ? "it is over 16 KB" : r == -3 ? "the story has 128 names already" : "the save would go over 256 KB in total");
}
}  // namespace

VH_API int saveDataSet(const char* name, const void* data, uint32_t size) {
    if (!g_dataOn) return 0;
    if (g_natives != 4) return g_natives == kStarting ? -4 : 0;
    if (!goodName(name) || (size && !data)) return -1;
    int r;
    if (size > SaveSession::kValueMax) r = -2;
    else {
        const std::string bytes(static_cast<const char*>(size ? data : ""), size);
        std::lock_guard lock(g_ruleLock);
        r = g_told ? g_rule.set(name, bytes) : -4;
    }
    if (r == -2 || r == -3 || r == -6) sayLimit(name, r);
    return r;
}

VH_API int saveDataGet(const char* name, void* out, uint32_t cap) {
    if (!g_dataOn) return -5;
    if (g_natives != 4) return g_natives == kStarting ? -4 : -5;
    if (!goodName(name)) return -1;
    std::lock_guard lock(g_ruleLock);
    if (!g_rule.inStory()) return -4;
    const auto it = g_rule.current().find(name);
    if (it == g_rule.current().end()) return g_rule.unreadable() ? -7 : 0;
    if (out) memcpy(out, it->second.data(), std::min<size_t>(cap, it->second.size()));
    return static_cast<int>(it->second.size());
}

// A save native that was held and is made again: releaseHeldSaves calls the game's handler itself, past the watchers.
void saveLogReleased(uint64_t id, uint64_t arg, uint64_t result) {
    if (!g_hooked.load(std::memory_order_relaxed)) return;
    Seen s = seen(-1, arg, 0);
    s.native = id;
    s.after = true;
    s.result = result;
    note(&s);
}

// The answers are "still starting" until the next tick has looked.
void saveLogWatchAgain() {
    if (!g_hooked.load(std::memory_order_relaxed)) return;
    g_natives = kStarting;
    g_watchNow = true;
}

// The tick: the natives are watched again after a plugin reload, which drops every watcher.
void saveLogTick() {
    if (!g_hooked.load(std::memory_order_relaxed)) return;
    static ULONGLONG next;
    const ULONGLONG now = GetTickCount64();
    if (!g_watchNow.exchange(false) && now < next) return;
    next = now + 1000;
    int on = 0;
    for (uint64_t id : {kFlow, kAuto, kQueue, kRetry}) on += nativeWatch(id, &onNative) ? 1 : 0;
    if (on != g_nativesSaid) {  // again only when it changes
        if (g_logOn) vhLog("%s", saveNativesLine(on).c_str());
        if (g_dataOn && on == 4) vhLog("save data: on (ViceHook.ini [saves] mod_data=1), the files go in %ls", g_dataDir.c_str());
        else if (g_dataOn) vhLog("save data: off, %d of 4 natives watched", on);
    }
    g_nativesSaid = on;
    g_natives = on;
}

SaveFn saveLogOriginalForTest(SaveHook which, SaveFn original) { return std::exchange(g_orig[which], original); }
uint64_t saveLogCallForTest(SaveHook which, uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return kDetours[which](a, b, c, d); }
void saveLogOnForTest(bool on) { g_hooked = on ? kSaveHooks : 0; }

uint64_t saveSignalCallForTest(SaveSignal which, uint64_t a, uint64_t b, uint64_t c, uint64_t d) { return kSignalDetours[which](a, b, c, d); }
void saveSignalSetForTest(SaveFn tick, SaveFn newGame, const uint32_t* front, bool loadByte) {
    g_signalOrig[kSignalTick] = tick;
    g_signalOrig[kSignalNewGame] = newGame;
    g_front = front;
    g_loadByte = loadByte;
    g_tickLast = ~0ull;
}

std::vector<std::string> saveLogDrainForTest(const std::vector<SaveHome>* homes, const std::function<void()>& beforeLook) {
    std::vector<std::string> out;
    drain([&](const std::string& l) { out.push_back(l); }, [&](const Seen& s) {
        if (!homes) return;
        if (beforeLook) beforeLook();
        std::string line;
        for (wchar_t w : folderLine(*homes, s, 1, 0)) line += w < 0x80 ? static_cast<char>(w) : '?';
        out.push_back(line);
    });
    return out;
}

void saveDataOnForTest(const std::wstring& dir) {
    std::lock_guard lock(g_ruleLock);
    g_rule = {};
    g_writing = 0;
    g_story = 0;
    g_told = false;
    g_jobs.clear();
    g_dataDir = dir;
    g_dataOn = !dir.empty();
    g_natives = dir.empty() ? 0 : 4;
    g_nativesSaid = kStarting;
}
void saveNativesForTest(int on) { g_natives = on; }
std::vector<std::string> saveDataRunForTest(bool bus) {
    std::vector<std::string> out;
    while (runJob([&](const std::string& l) { out.push_back(l); }, [&](const std::string& json, uint32_t story) {
        out.push_back("event: " + json);
        if (bus) tellStory(json, story);
        else saveDataTold(story);
    })) {}
    return out;
}
