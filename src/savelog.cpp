// B64 slice 1: a log of what the game does with its story saves (ViceHook.ini [debug] save_log=1, off without it).
//
// It changes nothing: each hook calls the game's own function with its arguments and gives its result back. A hook
// only copies a few bytes into a ring, with no lock and no file. This file's own thread writes the lines and looks for
// the folder of each save, because the game knows a save by its container's name only.
//
// Build 1.0.2.1, read in the exe:
//   0x28D1EA0 (storage)         the one writer of a story save: header and hashes, then the hand-over to the system. 1: handed over
//   0x28D2170 (storage, block)  the system's answer: [storage] becomes 5 (written) or 1 (failed)
//   0x28D3410 (storage, block)  a save was read: [storage] becomes 7 (taken) or 1 (refused)
//   0x28BBCF0 (load)            the pause menu's save screen (0) or load screen (1)
//   0x289F220 (slot, flag)      a save in memory started (0) or finished (1)
//   0x289EA30 (slot, ...)       a save in memory put back: 1 when it was
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "savelog.h"

#include <MinHook.h>

#include <algorithm>
#include <atomic>
#include <cstring>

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

bool SaveSession::set(const std::string& name, const std::string& bytes) {
    if (!inStory_) return false;
    if (bytes.empty()) current_.erase(name);
    else current_[name] = bytes;
    return true;
}

void SaveSession::picture(Picture which) {
    if (inStory_) picture_[static_cast<int>(which)] = {true, current_};
}

SaveSession::Set SaveSession::write(const std::string& slot, const SaveKey& key, bool* noPicture) {
    Copy& p = picture_[static_cast<int>(slot == "SARC0015" ? Picture::Autosave : Picture::Pause)];
    if (noPicture) *noPicture = !p.has;
    Set out = p.has ? std::move(p.set) : current_;
    p = {};
    writing_ = true;
    writingKey_ = key;
    return out;
}

bool SaveSession::written(bool ok, SaveKey* drop) {
    if (!writing_) return false;
    writing_ = false;
    if (ok) return false;
    *drop = writingKey_;
    return true;
}

void SaveSession::loaded(bool ok, const SaveKey&, const Set& data) {
    // Known hole: the game checks the tag after this (0x4C11A2B). A save refused there leaves its data waiting, and a New
    // Game after it would get that data. Run 1's log has to show what tells the two apart, before a mod gets any data.
    waiting_ = ok;
    waitingSet_ = ok ? data : Set{};
}

SaveSession::Start SaveSession::start() {
    if (inStory_ && !waiting_) return Start::Same;
    const Start what = waiting_ ? Start::Load : Start::NewGame;
    current_ = std::move(waitingSet_);  // empty when none waited
    waitingSet_.clear();
    waiting_ = false;
    inStory_ = true;
    for (Copy& p : picture_) p = {};  // the story before this one
    return what;
}

void SaveSession::left() { inStory_ = false; }

void SaveSession::memoryStart(uint32_t slot) {
    if (slot > 1) return;
    done_[slot] = {};  // the game writes over the slot from here
    started_[slot] = {true, current_};
}

void SaveSession::memoryDone(uint32_t slot) {
    if (slot > 1 || !started_[slot].has) return;
    done_[slot] = std::move(started_[slot]);
    started_[slot] = {};
}

bool SaveSession::memoryRestore(uint32_t slot, bool ok) {
    if (slot > 1 || !ok || !done_[slot].has) return false;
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

// PATH as the disk has it: links, junctions and SUBST drives resolved. Empty when it can't be opened.
std::wstring realPath(const std::wstring& path) {
    HANDLE h = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    wchar_t s[2048];
    const DWORD n = GetFinalPathNameByHandleW(h, s, 2048, FILE_NAME_NORMALIZED);
    CloseHandle(h);
    if (!n || n >= 2048) return {};
    std::wstring r(s, n);
    return r.rfind(L"\\\\?\\UNC\\", 0) == 0 ? L"\\\\" + r.substr(8) : r.rfind(L"\\\\?\\", 0) == 0 ? r.substr(4) : r;
}

std::vector<std::wstring> foldersIn(const std::wstring& dir, const wchar_t* mask) {
    std::vector<std::wstring> out;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"\\" + mask).c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if ((d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && wcscmp(d.cFileName, L".") && wcscmp(d.cFileName, L".."))
            out.push_back(dir + L"\\" + d.cFileName);
    } while (FindNextFileW(h, &d));
    FindClose(h);
    return out;
}

bool blobHasKey(const std::wstring& file, const SaveKey& key) {
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    SaveKey k{};
    DWORD a = 0, b = 0;
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart == key.length && key.length >= kSaveBlobMin;
    ok = ok && SetFilePointerEx(h, LARGE_INTEGER{{0x20, 0}}, nullptr, FILE_BEGIN) && ReadFile(h, &k.time, 8, &a, nullptr) && a == 8;
    LARGE_INTEGER tail{};
    tail.QuadPart = static_cast<LONGLONG>(key.length) - 32;
    ok = ok && SetFilePointerEx(h, tail, nullptr, FILE_BEGIN) && ReadFile(h, k.tag, 32, &b, nullptr) && b == 32;
    CloseHandle(h);
    k.length = key.length;
    return ok && k == key;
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
    // where a layer goes for what its variables don't name: this process's LOCALAPPDATA, then the player's real one
    const std::wstring user = envDir(L"USERPROFILE");
    const std::pair<std::wstring, std::wstring> locals[] = {
        {envDir(L"LOCALAPPDATA"), L"LOCALAPPDATA"},
        {envDir(L"HOMEGUARD_REAL_LOCAL"), L"the real LOCALAPPDATA"},
        {user.empty() ? user : user + L"\\AppData\\Local", L"the real LOCALAPPDATA"}};
    for (auto& [local, from] : locals) {
        if (local.empty()) continue;
        for (const wchar_t* layer : {L"larp", L"vodka", L"victory", L"foxhound", L"darner", L"nerr", L"gimzzy"}) {
            add(local + L"\\" + layer + L"\\data", from + L"\\" + layer + L"\\data", false);
            add(local + L"\\" + layer, from + L"\\" + layer, false);
        }
    }
    return out;
}

std::wstring saveFolderFind(const std::wstring& root, const std::string& name, const SaveKey& key) {
    if (root.empty() || name.empty()) return {};
    for (char c : name)  // it goes into a file mask
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-')) return {};
    const std::wstring mask = std::wstring(name.begin(), name.end()) + L"~*";
    for (auto& user : foldersIn(root + L"\\7952987A\\saves", L"*"))
        for (auto& title : foldersIn(user, L"*"))
            for (auto& save : foldersIn(title, mask.c_str()))
                for (auto& version : foldersIn(save, L"v*"))
                    if (blobHasKey(version + L"\\0", key)) {
                        std::wstring real = realPath(version + L"\\0");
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
        const std::wstring at = saveFolderFind(h.dir, name, key);
        if (at.empty()) continue;
        // by the resolved path, so a link in the run's folder that leads out of it counts as outside
        const bool in = std::any_of(own.begin(), own.end(), [&](const std::wstring& o) { return pathInside(at, o); });
        if (in && p.folder.empty()) p.folder = at;
        if (!in && p.other.empty()) p.other = at;
    }
    p.own = !p.folder.empty() && p.other.empty();
    if (p.folder.empty()) p.folder.swap(p.other);
    return p;
}

// ---- the hooks ----

namespace {

constexpr uint64_t kFlow = 0x22844F89B113115Eull, kAuto = 0xC558FB942845F764ull, kQueue = 0x25B9A814D864F969ull;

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

// What a hook saw. Plain bytes: it is copied through the ring.
struct Seen {
    uint32_t order, thread;
    uint64_t ms;
    uint64_t native;       // a watched native's id (HOOK is -1)
    int hook;
    bool after;            // the game's function has returned
    uint64_t a, b, result;
    bool object, hasKey;   // STATE and SLOT were read; KEY and KIND too
    uint32_t state, kind;
    char slot[24];
    SaveKey key;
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
std::atomic<uint32_t> g_order;

Seen seen(int hook, uint64_t a, uint64_t b) {
    Seen s;
    memset(&s, 0, sizeof(s));
    s.order = ++g_order;
    s.thread = GetCurrentThreadId();
    s.ms = GetTickCount64();
    s.hook = hook;
    s.a = a;
    s.b = b;
    return s;
}

// The storage object's state, slot name and blob 0. Any of it can be gone or half made: a fault leaves it out.
void readObject(Seen* s, uint64_t object, uint32_t nameAt, uint32_t blobAt) {
    __try {
        const uint8_t* o = reinterpret_cast<const uint8_t*>(object);
        if (!o) return;
        memcpy(&s->state, o, 4);
        for (size_t i = 0; i + 1 < sizeof(s->slot); i++) {
            const char c = static_cast<char>(o[nameAt + i]);
            if (c < 0x21 || c > 0x7E) break;
            s->slot[i] = c;
        }
        s->object = true;
        const uint8_t* blob;
        uint32_t length;
        memcpy(&blob, o + blobAt, 8);
        memcpy(&length, o + 0x758, 4);
        if (!saveKeyOf(blob, length, &s->key)) return;
        memcpy(&s->kind, blob + 8, 4);
        s->hasKey = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
constexpr uint32_t kWriteName = 0x3D8, kReadName = 0x420, kWriteBlob = 0x648, kReadBlob = 0x650;

uint64_t __fastcall hkWrite(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    Seen before = seen(kSaveWrite, a, b);
    readObject(&before, a, kWriteName, kWriteBlob);
    g_ring.push(before);
    const uint64_t r = g_orig[kSaveWrite](a, b, c, d);
    Seen s = seen(kSaveWrite, a, b);
    s.after = true;
    s.result = r;
    readObject(&s, a, kWriteName, kWriteBlob);
    g_ring.push(s);
    return r;
}

// The block in B is freed by the game's function, so nothing here reads it.
uint64_t __fastcall hkWritten(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    const uint64_t r = g_orig[kSaveWritten](a, b, c, d);
    Seen s = seen(kSaveWritten, a, b);
    s.after = true;
    s.result = r;
    readObject(&s, a, kWriteName, kWriteBlob);
    g_ring.push(s);
    return r;
}

uint64_t __fastcall hkRead(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    const uint64_t r = g_orig[kSaveRead](a, b, c, d);
    Seen s = seen(kSaveRead, a, b);
    s.after = true;
    s.result = r;
    readObject(&s, a, kReadName, kReadBlob);
    g_ring.push(s);
    return r;
}

template <int Which>
uint64_t __fastcall hkPlain(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    // The memory flag's setter only sets it. The other two get a line before the call as well: a save they start can be
    // written on another thread before they return.
    if constexpr (Which != kSaveMemoryFlag) g_ring.push(seen(Which, a, b));
    const uint64_t r = g_orig[Which](a, b, c, d);
    Seen s = seen(Which, a, b);
    s.after = true;
    s.result = r;
    g_ring.push(s);
    return r;
}

const SaveFn kDetours[kSaveHooks] = {&hkWrite, &hkWritten, &hkRead, &hkPlain<kSavePause>, &hkPlain<kSaveMemoryFlag>,
                                     &hkPlain<kSaveMemoryRestore>};

void onNative(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret) {
    Seen s = seen(-1, argc > 0 ? args[0] : 0, argc > 1 ? args[1] : 0);
    s.native = id;
    s.after = true;
    s.result = ret ? ret[0] : 0;
    g_ring.push(s);
}

// ---- the log thread ----

SaveSession g_rule;  // run on what the log shows, to see whether it would have been right. It gives a mod nothing.
uint64_t g_writing;  // the storage object of the story save being written, 0 none

std::string lineOf(const Seen& s) {
    const auto num = [](uint64_t v) { return std::to_string(static_cast<unsigned long long>(v)); };
    std::string l = "savelog #" + num(s.order) + " ms " + num(s.ms) + " thread " + num(s.thread) + " ";
    if (s.hook < 0)
        return l + (s.native == kFlow ? "story flow native" : s.native == kAuto ? "autosave native" : "memory save native") + " (" +
               num(static_cast<uint32_t>(s.a)) + ", " + num(static_cast<uint32_t>(s.b)) + ") gave " + num(static_cast<uint32_t>(s.result));
    l += kTargets[s.hook].name;
    if (s.hook == kSavePause || s.hook == kSaveMemoryFlag || s.hook == kSaveMemoryRestore) {
        l += " (" + num(static_cast<uint32_t>(s.a));
        if (s.hook == kSaveMemoryFlag) l += ", " + num(static_cast<uint8_t>(s.b));
        return l + ")" + (s.hook == kSaveMemoryFlag ? "" : s.after ? " end, gave " + num(static_cast<uint8_t>(s.result)) : " start");
    }
    if (s.hook == kSaveWrite) l += s.after ? " end, gave " + num(static_cast<uint32_t>(s.result)) : " start";
    if (!s.object) return l + ", the storage object can't be read";
    l += ", state " + num(s.state) + ", slot " + (s.slot[0] ? s.slot : "(none)");
    return l + (s.hasKey ? ", kind " + num(s.kind) + ", key " + saveKeyText(s.key) : ", no key");
}

// The rule's own answer to one line, or "".
std::string ruleOf(const Seen& s) {
    if (s.hook < 0) {
        if (s.native == kAuto) g_rule.picture(SaveSession::Picture::Autosave);
        if (s.native != kFlow || !static_cast<uint32_t>(s.a)) return "";
        switch (g_rule.start()) {
        case SaveSession::Start::Load: return "a story start, with the save that was read";
        case SaveSession::Start::NewGame: return "a story start with no save: New Game";
        default: return "the same story goes on";
        }
    }
    const bool story = s.hasKey && s.kind == 1;
    switch (s.hook) {
    case kSaveWrite: {
        // At the start: blob 0 is finished by then, and the system's answer can come before the writer returns
        if (s.after) {
            if (static_cast<uint32_t>(s.result) || g_writing != s.a) return "";
            g_writing = 0;
            SaveKey drop;
            return g_rule.written(false, &drop) ? "the write was not handed over: its data goes" : "";
        }
        if (!story) return "";
        g_writing = s.a;
        bool none = false;
        g_rule.write(s.slot, s.key, &none);
        return none ? "this save had no picture: the data as it is now" : "this save goes with its picture";
    }
    case kSaveWritten: {
        if (g_writing != s.a) return "";  // by the object: after a failure its blob may be gone
        g_writing = 0;
        SaveKey drop;
        return g_rule.written(s.state == 5, &drop) ? "the write failed: its data goes" : "";
    }
    case kSaveRead:
        if (s.state == 7 && !story) return "";
        // a refused settings or player save says nothing about the story
        if (s.state != 7 && s.slot[0] && strncmp(s.slot, "SARC", 4) != 0) return "";
        g_rule.loaded(s.state == 7, s.key, {});
        return s.state == 7 ? "a story save waits for the story start" : "a refused read: no save waits";
    case kSavePause:
        if (!s.after && !static_cast<uint32_t>(s.a)) g_rule.picture(SaveSession::Picture::Pause);
        return "";
    case kSaveMemoryFlag:
        if (static_cast<uint8_t>(s.b)) g_rule.memoryDone(static_cast<uint32_t>(s.a));
        else g_rule.memoryStart(static_cast<uint32_t>(s.a));
        return "";
    case kSaveMemoryRestore:
        return s.after && g_rule.memoryRestore(static_cast<uint32_t>(s.a), static_cast<uint8_t>(s.result) != 0) ? "the data of that memory save is back" : "";
    }
    return "";
}

// Lines for what waits in the ring. LOOK is called for each save that was written or read.
template <class Say, class Look>
void drain(Say say, Look look) {
    static Seen last;
    static uint32_t repeats;
    Seen s;
    while (g_ring.pop(&s)) {
        // a script can ask for the same thing every frame
        if (s.hook < 0 && last.hook < 0 && s.native == last.native && s.a == last.a && s.b == last.b && s.result == last.result) {
            repeats++;
            continue;
        }
        if (repeats) say("savelog: that native call came " + std::to_string(repeats) + " more times");
        repeats = 0;
        last = s;
        say(lineOf(s));
        if (std::string r = ruleOf(s); !r.empty()) say("savelog #" + std::to_string(s.order) + " rule: " + r);
        if (s.hasKey && ((s.hook == kSaveWritten && s.state == 5) || (s.hook == kSaveRead && s.state == 7))) look(s);
    }
    if (const uint32_t n = g_ring.dropped.exchange(0)) say("savelog: " + std::to_string(n) + " lines were dropped, the ring was full");
}

// "savelog SETUP:" is what a run looks for: this run can't be trusted, and it stops there.
void logFolder(const std::vector<SaveHome>& homes, const Seen& s) {
    SavePlace p;
    for (int i = 0; i < 20 && p.folder.empty(); i++) {  // the layer may still be putting the folder in place
        if (i) Sleep(100);
        p = savePlaceOf(homes, s.slot, s.key);
    }
    if (p.own) vhLog("savelog #%u folder, inside the run's: %ls", s.order, p.folder.c_str());
    else if (p.folder.empty()) vhLog("savelog SETUP: #%u %s: no folder with this save was found", s.order, s.slot);
    else if (p.other.empty()) vhLog("savelog SETUP: #%u %s is outside the run's save folder: %ls", s.order, s.slot, p.folder.c_str());
    else vhLog("savelog SETUP: #%u %s is in the run's save folder (%ls) and also outside it: %ls", s.order, s.slot, p.folder.c_str(), p.other.c_str());
}

DWORD WINAPI logThread(void*) {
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

}  // namespace

std::string saveLogFind(void** out) {
    if (!knownBuild()) return "this game build isn't known";
    for (int i = 0; i < kSaveHooks; i++) {
        int n = 0;
        out[i] = patternFind(kTargets[i].bytes, &n);
        if (n != 1) return std::string("the ") + kTargets[i].name + " function was found " + std::to_string(n) + " times";
        if (static_cast<uint8_t*>(out[i]) != gameBase() + kTargets[i].rva)
            return std::string("the ") + kTargets[i].name + " function isn't where build 1.0.2.1 has it";
    }
    return "";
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

void saveLogStart() {
    if (std::string why = saveLogInstall(); !why.empty()) {
        vhLog("savelog SETUP: off, %s. No save hook is in", why.c_str());
        return;
    }
    vhLog("savelog: %d hooks are in (ViceHook.ini [debug] save_log=1). They only log", kSaveHooks);
    if (HANDLE h = CreateThread(nullptr, 0, logThread, nullptr, 0, nullptr)) CloseHandle(h);
}

// The tick: the natives are watched again after a plugin reload, which drops every watcher.
void saveLogTick() {
    if (!g_hooked.load(std::memory_order_relaxed)) return;
    static ULONGLONG next;
    static bool said;
    const ULONGLONG now = GetTickCount64();
    if (now < next) return;
    next = now + 1000;
    int on = 0;
    for (uint64_t id : {kFlow, kAuto, kQueue}) on += nativeWatch(id, &onNative) ? 1 : 0;
    if (!said) vhLog("savelog: %d of 3 natives watched (story flow, autosave, memory save)", on);
    said = true;
}

uint64_t saveLogCallForTest(SaveHook which, SaveFn original, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    const SaveFn was = g_orig[which];
    g_orig[which] = original;
    const uint64_t r = kDetours[which](a, b, c, d);
    g_orig[which] = was;
    return r;
}

std::vector<std::string> saveLogDrainForTest() {
    std::vector<std::string> out;
    drain([&](const std::string& l) { out.push_back(l); }, [](const Seen&) {});
    return out;
}
