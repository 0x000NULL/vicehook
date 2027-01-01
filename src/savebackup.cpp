// The start-up copy of the player's saves, and putting one back (B69). See savebackup.h.
//
// These rules hold everywhere in this file:
//  - Nothing inside the save folder is written, deleted or linked. Its files are opened for reading with every kind of
//    sharing, read into memory and closed, so the runner can replace a version while we read it.
//  - The save folder itself is only renamed, whole, and only by applyRestore, before the runner opens it.
//  - A folder of files is deleted only by dropListed, after its checks, one listed file at a time.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "savebackup.h"

#include <bcrypt.h>
#include <tlhelp32.h>

#include <algorithm>
#include <iterator>
#include <map>
#include <functional>
#include <mutex>
#include <memory>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

#include "minijson.h"

#pragma comment(lib, "bcrypt.lib")

namespace savebackup {
namespace {

constexpr size_t kKeep = 10;
constexpr size_t kKeepBefore = 3;                   // the copies from before a restore, counted apart
constexpr int kTries = 3;                           // reads of one save that keeps changing
constexpr uint64_t kMaxBytes = 128ull << 20;        // the whole set is held in memory; saves are a few MB each
constexpr size_t kMaxFiles = 20000;
constexpr int kMaxDepth = 10;
constexpr const char* kMarker = "ViceHook save backup";
constexpr const char* kQueueMarker = "ViceHook save restore";
constexpr const wchar_t* kBefore = L"before-restore";  // their folder, inside the one of the other copies
constexpr const wchar_t* kRecord = L"backup.json";
constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
constexpr DWORD kOnlineOnly =
    FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS;

// Ends the backup; the text goes in the log.
struct Stop : std::runtime_error {
    using std::runtime_error::runtime_error;
};
// The save changed or is busy: worth another try.
struct Changed : std::runtime_error {
    using std::runtime_error::runtime_error;
};

std::string utf8(const std::wstring& w) {
    std::string s(w.size() * 3, '\0');
    s.resize(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()),
                                 nullptr, nullptr));
    return s;
}

std::wstring wide(const std::string& s) {
    std::wstring w(s.size(), L'\0');
    w.resize(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size())));
    return w;
}

bool same(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), static_cast<int>(a.size()), b.c_str(), static_cast<int>(b.size()), TRUE) ==
           CSTR_EQUAL;
}

bool endsWith(const std::wstring& s, const wchar_t* end) {
    const std::wstring e = end;
    return s.size() >= e.size() && same(s.substr(s.size() - e.size()), e);
}

struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE handle) : h(handle) {}
    Handle(Handle&& o) noexcept : h(std::exchange(o.h, INVALID_HANDLE_VALUE)) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { close(); }
    void close() {
        if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
        h = INVALID_HANDLE_VALUE;
    }
    explicit operator bool() const { return h != INVALID_HANDLE_VALUE; }
};

// ---------------------------------------------------------------------------
// Paths
// ---------------------------------------------------------------------------

// The \\?\ form of a full path: save names are long, and past 260 characters Windows wants it.
std::wstring longPath(const std::wstring& p) {
    if (p.rfind(L"\\\\?\\", 0) == 0) return p;
    if (p.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + p.substr(2);
    return L"\\\\?\\" + p;
}

bool hasDrive(const std::wstring& p) {
    return p.size() >= 2 && p[1] == L':' && ((p[0] | 32) >= L'a' && (p[0] | 32) <= L'z');
}

// p as a full path without a trailing backslash. A relative one starts at cwd, as in the runners. Empty when it can't be
// told for sure: "C:x" and "\x" depend on more than cwd, and "\\.\" and "\\?\" paths are not ones a person sets.
std::wstring fullPath(std::wstring p, const std::wstring& cwd) {
    std::replace(p.begin(), p.end(), L'/', L'\\');
    if (p.empty() || p.rfind(L"\\\\?\\", 0) == 0 || p.rfind(L"\\\\.\\", 0) == 0) return {};
    const bool unc = p.rfind(L"\\\\", 0) == 0;
    const bool drive = hasDrive(p);
    if (!unc && (p[0] == L'\\' || (drive && (p.size() < 3 || p[2] != L'\\')))) return {};
    if (!unc && !drive) {
        if (!hasDrive(cwd) && cwd.rfind(L"\\\\", 0) != 0) return {};
        p = cwd + L"\\" + p;
    }
    std::wstring out(32768, L'\0');
    const DWORD n = GetFullPathNameW(p.c_str(), static_cast<DWORD>(out.size()), out.data(), nullptr);
    if (!n || n >= out.size()) return {};
    out.resize(n);
    while (out.size() > 3 && out.back() == L'\\') out.pop_back();
    return out;
}

bool isFolder(const std::wstring& p) {
    const DWORD a = GetFileAttributesW(longPath(p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

// Surely not there, as opposed to can't tell.
bool isMissing(const std::wstring& p) {
    if (GetFileAttributesW(longPath(p).c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    const DWORD e = GetLastError();
    return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
}

bool inside(const std::wstring& path, const std::wstring& folder) {
    return path.size() >= folder.size() && same(path.substr(0, folder.size()), folder) &&
           (path.size() == folder.size() || path[folder.size()] == L'\\' || folder.back() == L'\\');
}

std::wstring parentOf(const std::wstring& p) {
    const size_t cut = p.find_last_of(L'\\');
    return cut == std::wstring::npos ? std::wstring() : p.substr(0, cut);
}

std::wstring nameOf(const std::wstring& p) { return p.substr(p.find_last_of(L'\\') + 1); }

// ---------------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------------

struct Item {
    std::wstring name;
    DWORD attributes = 0;
    bool link = false;     // a junction, a symbolic link or the like: its name leads somewhere else
    bool reparse = false;  // any reparse point, also one that is no link, like a OneDrive folder
    uint64_t size = 0;
    uint64_t written = 0;
    bool folder() const { return attributes & FILE_ATTRIBUTE_DIRECTORY; }
};

// One folder's entries. The list is read whole and its handle closed before this returns. Gives Windows' error, or 0.
DWORD listFolder(const std::wstring& dir, std::vector<Item>& out) {
    out.clear();
    WIN32_FIND_DATAW f{};
    const HANDLE h = FindFirstFileExW((longPath(dir) + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch,
                                      nullptr, 0);
    if (h == INVALID_HANDLE_VALUE) return GetLastError();
    const std::unique_ptr<void, decltype(&FindClose)> closer(h, FindClose);
    do {
        Item i;
        i.name = f.cFileName;
        if (i.name == L"." || i.name == L"..") continue;
        i.attributes = f.dwFileAttributes;
        i.reparse = i.attributes & FILE_ATTRIBUTE_REPARSE_POINT;
        i.link = i.reparse && IsReparseTagNameSurrogate(f.dwReserved0);
        i.size = (static_cast<uint64_t>(f.nFileSizeHigh) << 32) | f.nFileSizeLow;
        i.written = (static_cast<uint64_t>(f.ftLastWriteTime.dwHighDateTime) << 32) | f.ftLastWriteTime.dwLowDateTime;
        out.push_back(std::move(i));
    } while (FindNextFileW(h, &f));
    const DWORD e = GetLastError();
    return e == ERROR_NO_MORE_FILES ? 0 : e;
}

// A whole file, opened with every kind of sharing and closed before this returns, so the runner can replace a version
// meanwhile. Only a rename of the save's own folder fails while a file in it is open. Gives Windows' error, or 0.
DWORD readFile(const std::wstring& path, uint64_t most, std::string& out,
               const std::function<void(const std::wstring&)>& whileOpen = {}) {
    out.clear();
    const Handle f(CreateFileW(longPath(path).c_str(), GENERIC_READ, kShareAll, nullptr, OPEN_EXISTING,
                               FILE_FLAG_SEQUENTIAL_SCAN | FILE_FLAG_OPEN_NO_RECALL, nullptr));
    if (!f) return GetLastError();
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(f.h, &size)) return GetLastError();
    if (static_cast<uint64_t>(size.QuadPart) > most) return ERROR_FILE_TOO_LARGE;
    if (whileOpen) whileOpen(path);
    out.resize(static_cast<size_t>(size.QuadPart));
    for (size_t at = 0; at < out.size();) {
        DWORD got = 0;
        const DWORD want = static_cast<DWORD>(std::min<size_t>(out.size() - at, 1 << 20));
        if (!ReadFile(f.h, out.data() + at, want, &got, nullptr)) return GetLastError();
        if (!got) return ERROR_HANDLE_EOF;
        at += got;
    }
    return 0;
}

std::string sha256(const std::string& data) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    UCHAR hash[32] = {};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) throw Stop("Windows gave no SHA-256");
    const NTSTATUS s = BCryptHash(alg, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
                                  static_cast<ULONG>(data.size()), hash, sizeof hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (s < 0) throw Stop("the SHA-256 of a save failed");
    std::string hex;
    for (const UCHAR b : hash) hex += "0123456789abcdef"[b >> 4], hex += "0123456789abcdef"[b & 15];
    return hex;
}

void step(const Options& opt, const char* what) {  // for the tests: something on the disk just changed
    if (opt.step) opt.step(what);
}

std::string because(DWORD error) { return " (error " + std::to_string(error) + ")"; }

// ---------------------------------------------------------------------------
// victory.toml
// ---------------------------------------------------------------------------

// The [paths] data_dir line of a victory.toml. False when the file holds anything this small reader doesn't know: then
// nobody guesses. The runner's own file has one table, [paths], with strings and one list of strings.
// EngineHook's enginehook.toml has one more folder, and tables of on and off switches after or before [paths].
class TomlPaths {
    const std::string& t;
    const bool engineHook;
    size_t p = 0;
    bool skipBlank(bool lines) {  // blanks and comments; also line ends when lines is set
        for (; p < t.size(); p++) {
            if (t[p] == '#')
                while (p < t.size() && t[p] != '\n') p++;
            if (p >= t.size()) break;
            if (t[p] == ' ' || t[p] == '\t' || t[p] == '\r') continue;
            if (t[p] != '\n' || !lines) break;
        }
        return p < t.size();
    }
    bool string(std::string& out) {
        out.clear();
        const char q = t[p];
        if ((q != '"' && q != '\'') || t.compare(p, 3, std::string(3, q)) == 0) return false;  // no """ strings
        for (p++; p < t.size() && t[p] != q; p++) {
            if (static_cast<unsigned char>(t[p]) < 32) return false;
            if (t[p] != '\\' || q == '\'') {
                out += t[p];
                continue;
            }
            if (++p >= t.size() || (t[p] != '\\' && t[p] != '"')) return false;  // no \t or \u in a path
            out += t[p];
        }
        return p++ < t.size();
    }
    bool list() {
        std::string s;
        for (p++; skipBlank(true) && t[p] != ']';) {
            if (!string(s) || !skipBlank(true)) return false;
            if (t[p] == ',') p++;
            else if (t[p] != ']') return false;
        }
        return p++ < t.size();
    }

public:
    explicit TomlPaths(const std::string& text, bool isEngineHook = false) : t(text), engineHook(isEngineHook) {}
    bool read(std::string& dataDir, bool& found) {
        static const std::set<std::string> known{"game_dir", "physical_pages_dir", "cache_dir", "data_dir", "test_titles"};
        std::set<std::string> seen;  // keys of [paths], and tables with their [
        found = false;
        bool inPaths = false, inSwitches = false;
        while (skipBlank(true)) {
            if (t[p] == '[') {
                const std::string table = t.substr(p, t.find(']', p) - p + 1);
                inPaths = table == "[paths]";
                inSwitches = engineHook && (table == "[shaders]" || table == "[shaders.savings]" || table == "[diagnostics]");
                if ((!inPaths && !inSwitches) || !seen.insert(table).second) return false;
                p += table.size();
            } else if (inSwitches) {
                while (p < t.size() && (isalnum(static_cast<unsigned char>(t[p])) || t[p] == '_' || t[p] == '-')) p++;
                if (!skipBlank(false) || t[p] != '=') return false;
                p++;
                if (!skipBlank(false)) return false;
                if (t.compare(p, 4, "true") == 0) p += 4;
                else if (t.compare(p, 5, "false") == 0) p += 5;
                else return false;
            } else {
                const size_t from = p;
                while (p < t.size() && (isalnum(static_cast<unsigned char>(t[p])) || t[p] == '_')) p++;
                const std::string key = t.substr(from, p - from);
                if (!inPaths || !(known.count(key) || (engineHook && key == "game_data_dir")) || !seen.insert(key).second) return false;
                if (!skipBlank(false) || t[p] != '=') return false;
                p++;
                if (!skipBlank(false)) return false;
                std::string value;
                if (!(key == "test_titles" ? t[p] == '[' && list() : string(value))) return false;
                if (key == "data_dir") dataDir = value, found = true;
            }
            if (skipBlank(false) && t[p] != '\n') return false;
        }
        return true;
    }
};

}  // namespace

// ---------------------------------------------------------------------------
// Where the saves are
// ---------------------------------------------------------------------------

// One rule for each runner, checked against its source on 2026-12-22 (Coroq 1.5.1 on 2026-12-25,
// larp-more-better 0.9.1 on 2026-12-28). Every runner reads an empty variable as not set.
// Without LOCALAPPDATA they fall back to Unix variables or a relative folder; we don't follow them there.
Where findSaves(const Host& host) {
    const auto env = [&](const wchar_t* n) { return host.env(n); };
    const auto no = [](std::string why) { return Where{{}, std::move(why)}; };
    const auto at = [&](const std::wstring& data, std::string why) {
        const std::wstring full = fullPath(data, host.cwd);
        if (full.empty()) return Where{{}, why + " is not a full path: " + utf8(data)};
        return Where{full + L"\\7952987A\\saves", std::move(why)};
    };
    const std::wstring local = env(L"LOCALAPPDATA");
    const auto inLocal = [&](const wchar_t* rest, std::string why) {
        if (fullPath(local, {}).empty()) return no("LOCALAPPDATA is not a full path");
        return at(local + rest, std::move(why));
    };

    if (!host.folder.empty()) {  // the player's word goes before every rule
        const std::wstring full = fullPath(host.folder, {});
        if (full.empty()) return no("[saves] folder= in ViceHook.ini is not a full path");
        const bool isSaves = endsWith(full, L"\\7952987A\\saves");
        return Where{isSaves ? full : full + L"\\7952987A\\saves", "[saves] folder="};
    }

    std::wstring exe = nameOf(host.exe);
    for (wchar_t& c : exe)  // no user32 call: a queued restore asks this in DllMain
        if (c >= L'A' && c <= L'Z') c |= 32;
    const std::wstring beside = parentOf(host.exe);

    // larp-more-better has a larp.exe and these two, and its launcher picks one by the processor. All three keep larp's rule.
    const bool moreBetter = exe == L"larp-znver5.exe" || exe == L"larp-alderlake.exe";
    if (exe == L"larp.exe" || exe == L"vodka.exe" || moreBetter) {
        if (const auto v = env(L"LARP_DATA_DIR"); !v.empty()) return at(v, "LARP_DATA_DIR");
    }
    if (moreBetter) return inLocal(L"\\larp\\data", "larp-more-better's data folder in LOCALAPPDATA");
    if (exe == L"larp.exe") {
        // GIMZZY's build is a larp.exe too. It keeps its data in Roaming once that folder is there, and the larp folder
        // until then. A PC can have both runners, so with that folder there the program's own text decides.
        if (const auto roaming = env(L"APPDATA"); !roaming.empty()) {
            const std::wstring data = roaming + L"\\GimzzyLarp\\data";
            const std::wstring full = fullPath(data, {});
            if (full.empty()) return no("APPDATA is not a full path");
            if (!isMissing(full)) {
                const int gimzzy = host.exeContains("GimzzyLarp");
                if (gimzzy < 0 || (gimzzy && !isFolder(full))) return no("can't tell larp from GIMZZY's build");
                if (gimzzy) return at(data, "GIMZZY's data folder in APPDATA");
            }
        }
        return inLocal(L"\\larp\\data", "larp's data folder in LOCALAPPDATA");
    }
    if (exe == L"vodka.exe") {
        const std::wstring data = beside + L"\\data";
        if (!isMissing(data)) {
            // VODKA leaves a data folder in its own source tree alone, and marks such a tree with this file
            for (std::wstring up = beside; !up.empty(); up = parentOf(up))
                if (!isMissing(up + L"\\.larp-root")) return no("vodka.exe runs from a source tree");
            if (!isFolder(data)) return no("data beside vodka.exe is not a folder");
            return at(data, "data beside vodka.exe");
        }
        return inLocal(L"\\larp\\data", "VODKA's data folder in LOCALAPPDATA");
    }
    if (exe == L"darner.exe") {
        if (const auto v = env(L"DARNER_DATA_DIR"); !v.empty()) return at(v, "DARNER_DATA_DIR");
        // Darner sets DARNER_DATA_DIR itself when DARNER_HOME moves it, so this pair should not happen
        if (!env(L"DARNER_HOME").empty()) return no("DARNER_HOME is set and DARNER_DATA_DIR is not");
        return inLocal(L"\\darner\\data", "Darner's data folder in LOCALAPPDATA");
    }
    if (exe == L"kelvaroq-engine.exe") {
        if (const auto v = env(L"KELVAROQ_DATA_DIR"); !v.empty()) return at(v, "KELVAROQ_DATA_DIR");
        return inLocal(L"\\kelvaroq\\data", "Kelvaroq's data folder in LOCALAPPDATA");
    }
    if (exe == L"coroq-engine.exe") {  // its launcher always sets the variable, also for a folder picked in its settings
        if (const auto v = env(L"COROQ_DATA_DIR"); !v.empty()) return at(v, "COROQ_DATA_DIR");
        return inLocal(L"\\Coroq\\data", "Coroq's data folder in LOCALAPPDATA");
    }
    if (exe == L"enginehook.exe") {  // 3.5.1's config.rs, read on 2027-01-01. The saves are in saves inside its data folder
        const auto inData = [&](const std::wstring& data, std::string why) { return at(data + L"\\saves", std::move(why)); };
        if (const auto v = env(L"ENGINEHOOK_HOME"); !v.empty()) return inData(v, "ENGINEHOOK_HOME");
        // One that was built from source keeps its data beside the source code, or beside the code it was built from
        for (std::wstring up = beside; !up.empty(); up = parentOf(up))
            for (const wchar_t* mark : {L"\\.enginehook-root", L"\\.rustc_info.json", L"\\.cargo-lock"})
                if (!isMissing(up + mark)) return no("enginehook.exe runs from a build folder");
        const std::wstring named = env(L"ENGINEHOOK_CONFIG");
        const std::wstring config = fullPath(named.empty() ? beside + L"\\enginehook.toml" : named, host.cwd);
        if (config.empty()) return no("can't tell where enginehook.toml is");
        if (!named.empty() || !isMissing(config)) {
            std::string text, dir;
            bool found = false;
            if (isFolder(config) || readFile(config, 1 << 20, text) != 0) return no("can't read " + utf8(config));
            if (!TomlPaths(text, true).read(dir, found)) return no("can't make out " + utf8(config));
            if (found && !dir.empty()) {  // an empty one is not set; a relative one starts at the file's folder
                const std::wstring data = fullPath(wide(dir), parentOf(config));
                if (data.empty()) return no("data_dir in " + utf8(config) + " is not a full path");
                return inData(data, "data_dir in " + utf8(config));
            }
        }
        return inData(beside + L"\\data", "data beside enginehook.exe");
    }
    if (exe == L"victory.exe") {
        if (const auto v = env(L"VICTORY_DATA_DIR"); !v.empty()) return at(v, "VICTORY_DATA_DIR");
        const std::wstring named = env(L"VICTORY_CONFIG");
        const std::wstring config = fullPath(named.empty() ? L"victory.toml" : named, host.cwd);
        if (config.empty()) return no("can't tell where victory.toml is");
        if (!named.empty() || !isMissing(config)) {
            std::string text, dir;
            bool found = false;
            if (isFolder(config) || readFile(config, 1 << 20, text) != 0) return no("can't read " + utf8(config));
            if (!TomlPaths(text).read(dir, found) || (found && dir.empty())) return no("can't make out " + utf8(config));
            if (found) return at(wide(dir), "data_dir in " + utf8(config));
        }
        if (const auto v = env(L"VICTORY_HOME"); !v.empty()) {
            // foxhound is a victory.exe too, and it doesn't read VICTORY_HOME
            const int reads = host.exeContains("VICTORY_HOME");
            if (reads < 0) return no("can't tell VIctory from foxhound");
            if (reads) return at(v + L"\\data", "VICTORY_HOME");
            return inLocal(L"\\victory\\data",
                           "foxhound's data folder in LOCALAPPDATA; it does not read VICTORY_HOME, " + utf8(v));
        }
        return inLocal(L"\\victory\\data", "VIctory's data folder in LOCALAPPDATA");
    }
    return no(utf8(exe) + " is not a runner ViceHook knows; name its data folder with [saves] folder= in ViceHook.ini");
}

namespace {

// ---------------------------------------------------------------------------
// The copy in memory
// ---------------------------------------------------------------------------

struct Saved {
    std::wstring path;  // inside the save folder
    std::string data;
    std::string hash;
};

// The files under root\rel, not the ones in a *.new or *.gone folder: the runner is still writing or deleting those.
void walkSaves(const std::wstring& root, const std::wstring& rel, int depth, std::map<std::wstring, Item>& out) {
    std::vector<Item> items;
    if (const DWORD e = listFolder(root + L"\\" + rel, items)) throw Changed("can't list " + utf8(rel) + because(e));
    for (const Item& i : items) {
        const std::wstring path = rel + L"\\" + i.name;
        if (i.link) throw Stop("a link inside the save folder: " + utf8(path));
        if (!i.folder()) {
            out[path] = i;
            if (out.size() > kMaxFiles) throw Stop("too many files in the save folder");
        } else if (!endsWith(i.name, L".new") && !endsWith(i.name, L".gone")) {
            if (depth >= kMaxDepth) throw Stop("the save folder is too deep at " + utf8(path));
            walkSaves(root, path, depth + 1, out);
        }
    }
}

bool sameFiles(const std::map<std::wstring, Item>& a, const std::map<std::wstring, Item>& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](const auto& x, const auto& y) {
               return x.first == y.first && x.second.size == y.second.size && x.second.written == y.second.written;
           });
}

// One save as it was at one moment: listed, read, and listed again. When the runner put a
// new version in or took one out meanwhile, all of it is read again. Its folder may also go away: then it adds nothing.
void readSave(const std::wstring& root, const std::wstring& rel, const Options& opt, ULONGLONG onlineUntil,
              uint64_t& total, std::vector<Saved>& out) {
    std::string last;
    for (int tries = 0; tries < kTries;) {
        std::vector<Saved> files;
        uint64_t bytes = 0;
        try {
            if (isMissing(root + L"\\" + rel)) return;
            std::map<std::wstring, Item> before, after;
            walkSaves(root, rel, 3, before);
            const auto online = std::find_if(before.begin(), before.end(),
                                             [](const auto& f) { return f.second.attributes & kOnlineOnly; });
            if (online != before.end()) {  // reading it would download it, which changes the player's folder
                if (GetTickCount64() >= onlineUntil)
                    throw Stop("a save is online only, like OneDrive keeps them: " + utf8(online->first));
                Sleep(std::min<DWORD>(2000, opt.onlineWaitMs));
                continue;
            }
            for (const auto& [path, item] : before) {
                Saved s;
                s.path = path;
                const DWORD e = readFile(root + L"\\" + path, kMaxBytes - std::min(kMaxBytes, total + bytes), s.data,
                                         opt.whileOpen);
                if (e == ERROR_FILE_TOO_LARGE) throw Stop("the saves are over 128 MB");
                if (e) throw Changed("can't read " + utf8(path) + because(e));
                if (s.data.size() != item.size) throw Changed("it changed while it was read: " + utf8(path));
                bytes += s.data.size();
                files.push_back(std::move(s));
            }
            walkSaves(root, rel, 3, after);
            if (!sameFiles(before, after)) throw Changed("it changed while it was read: " + utf8(rel));
            total += bytes;
            std::move(files.begin(), files.end(), std::back_inserter(out));
            return;
        } catch (const Changed& c) {
            last = c.what();
        }
        if (++tries < kTries) Sleep(opt.retryMs);
    }
    if (isMissing(root + L"\\" + rel)) return;
    throw Stop("a save stayed busy for " + std::to_string(kTries) + " tries, " + last);
}

// Every save. They are at <user>\<id>\<Name~hash>, each one a folder with its versions.
std::vector<Saved> readSaves(const std::wstring& root, const Options& opt, uint64_t& total) {
    const ULONGLONG onlineUntil = GetTickCount64() + opt.onlineWaitMs;
    std::vector<Saved> out;
    std::vector<std::wstring> level{L""};
    for (int depth = 1; depth <= 3; depth++) {
        std::vector<std::wstring> next;
        for (const std::wstring& rel : level) {
            std::vector<Item> items;
            const DWORD e = listFolder(rel.empty() ? root : root + L"\\" + rel, items);
            if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) continue;
            if (e) throw Stop("can't list the save folder" + because(e));
            for (const Item& i : items) {
                const std::wstring path = rel.empty() ? i.name : rel + L"\\" + i.name;
                if (i.link) throw Stop("a link inside the save folder: " + utf8(path));
                if (!i.folder()) opt.log("left out " + utf8(path) + ", it is not part of a save");
                else if (!endsWith(i.name, L".new") && !endsWith(i.name, L".gone")) next.push_back(path);
            }
        }
        level = std::move(next);
    }
    for (const std::wstring& rel : level) readSave(root, rel, opt, onlineUntil, total, out);
    return out;
}

// ---------------------------------------------------------------------------
// A backup's own record, backup.json
// ---------------------------------------------------------------------------

struct Record {
    std::map<std::wstring, std::pair<uint64_t, std::string>> files;  // path inside the backup: size and SHA-256
    std::string runner;
};

std::string quoted(const std::wstring& w) {
    const std::string s = utf8(w);
    if (wide(s) != w) throw Stop("a name Windows can't write as text: " + s);
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

std::string fileLines(const Record& r) {
    std::string t;
    const char* comma = "\n";
    for (const auto& [path, f] : r.files) {
        t += comma + ("    {\"path\": " + quoted(path) + ", \"size\": " + std::to_string(f.first) + ", \"sha256\": \"" +
                      f.second + "\"}");
        comma = ",\n";
    }
    return t;
}

std::string recordText(const std::wstring& name, const std::wstring& source, const std::string& runner, const Record& r) {
    return "{\n  \"made_by\": \"" + std::string(kMarker) + "\",\n  \"version\": 1,\n  \"name\": " + quoted(name) +
           ",\n  \"source\": " + quoted(source) + ",\n  \"runner\": " + quoted(wide(runner)) + ",\n  \"files\": [" +
           fileLines(r) + "\n  ]\n}\n";
}

// A path that stays inside its backup folder.
bool plainPath(const std::wstring& p) {
    if (p.empty() || p.find_first_of(L"/:*?\"<>|") != std::wstring::npos) return false;
    for (size_t from = 0; from <= p.size();) {
        const size_t end = std::min(p.find(L'\\', from), p.size());
        const std::wstring part = p.substr(from, end - from);
        if (part.empty() || part.back() == L'.' || part.back() == L' ') return false;
        from = end + 1;
    }
    return true;
}

// The files a record lists. Gives what is wrong with them, or nothing.
std::string readFiles(minijson::Json& j, Record& out) {
    if (j["files"].kind != minijson::Json::Arr || j["files"].arr.empty()) return " lists no files";
    for (auto& f : j["files"].arr) {
        const std::wstring path = wide(f["path"].str);
        if (!plainPath(path) || f["size"].kind != minijson::Json::Num || f["size"].num < 0 || f["sha256"].str.size() != 64)
            return " lists a file wrong";
        out.files[path] = {static_cast<uint64_t>(f["size"].num), f["sha256"].str};
    }
    return {};
}

// Reads dir\backup.json. Gives why it is not the record of a backup we made there from source, or nothing.
std::string readRecord(const std::wstring& dir, const std::wstring& source, Record& out) {
    std::string text;
    if (const DWORD e = readFile(dir + L"\\" + kRecord, 16 << 20, text)) return "no backup.json it can read" + because(e);
    minijson::Json j;
    if (!minijson::Parser(text.data(), text.size()).value(j) || j.kind != minijson::Json::Obj) return "its backup.json is broken";
    if (j["made_by"].str != kMarker) return "its backup.json is not ViceHook's";
    if (wide(j["name"].str) != nameOf(dir)) return "its backup.json names another folder";
    if (!same(wide(j["source"].str), source)) return "its backup.json names another save folder";
    out.runner = j["runner"].str;
    const std::string why = readFiles(j, out);
    return why.empty() ? why : "its backup.json" + why;
}

// A folder's name exactly as backUp makes them, yyyymmdd-hhmmss.
bool isStamp(const std::wstring& n) {
    if (n.size() != 15 || n[8] != L'-') return false;
    for (size_t i = 0; i < n.size(); i++)
        if (i != 8 && (n[i] < L'0' || n[i] > L'9')) return false;
    return true;
}

enum class There { No, Folder, Other };  // Other: a file, a link, or Windows can't tell

There look(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(longPath(path).c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return isMissing(path) ? There::No : There::Other;
    return (a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT) ? There::Folder : There::Other;
}

// ---------------------------------------------------------------------------
// Deleting: only from here down, and only in our own folder
// ---------------------------------------------------------------------------

// Opens a real folder and holds it: while the handle is open nobody can rename it, delete it or put a link in its place.
// Empty when it is a link, not a folder, or can't be held.
Handle holdFolder(const std::wstring& path, DWORD access) {
    Handle h(CreateFileW(longPath(path).c_str(), access | FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    FILE_ATTRIBUTE_TAG_INFO info{};
    if (h && (!GetFileInformationByHandleEx(h.h, FileAttributeTagInfo, &info, sizeof info) ||
              !(info.FileAttributes & FILE_ATTRIBUTE_DIRECTORY) || (info.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)))
        h.close();
    return h;
}

// The handle needs DELETE, FILE_READ_ATTRIBUTES and FILE_WRITE_ATTRIBUTES.
bool removeHeld(HANDLE h) {
    // Windows deletes nothing that is read-only, and some players protect a save that way
    if (FILE_BASIC_INFO b{}; GetFileInformationByHandleEx(h, FileBasicInfo, &b, sizeof b) && (b.FileAttributes & FILE_ATTRIBUTE_READONLY)) {
        FILE_BASIC_INFO to{};  // a time of 0 stays as it is
        to.FileAttributes = b.FileAttributes & ~static_cast<DWORD>(FILE_ATTRIBUTE_READONLY);
        if (!to.FileAttributes) to.FileAttributes = FILE_ATTRIBUTE_NORMAL;
        if (!SetFileInformationByHandle(h, FileBasicInfo, &to, sizeof to)) return false;
    }
    FILE_DISPOSITION_INFO gone{TRUE};
    return SetFileInformationByHandle(h, FileDispositionInfo, &gone, sizeof gone);
}

struct Held {
    std::vector<Handle> folders;        // a folder comes before the ones in it
    std::vector<std::wstring> paths;    // of folders, inside the backup
    std::map<std::wstring, uint64_t> files;
};

// Every folder of a backup, held, and every file's size. Gives why the backup stays, or nothing.
std::string holdTree(const std::wstring& dir, const std::wstring& rel, int depth, Held& out) {
    Handle h = holdFolder(rel.empty() ? dir : dir + L"\\" + rel, DELETE | FILE_LIST_DIRECTORY | FILE_WRITE_ATTRIBUTES);
    if (!h) return rel.empty() ? "it is a link or in use" : "a link or a folder in use is in it: " + utf8(rel);
    out.folders.push_back(std::move(h));
    out.paths.push_back(rel);
    std::vector<Item> items;
    if (const DWORD e = listFolder(rel.empty() ? dir : dir + L"\\" + rel, items)) return "can't list it" + because(e);
    for (const Item& i : items) {
        const std::wstring path = rel.empty() ? i.name : rel + L"\\" + i.name;
        if (i.reparse) return "a link is in it: " + utf8(path);
        if (!i.folder()) {
            out.files[path] = i.size;
        } else {
            if (depth >= kMaxDepth + 2) return "it is too deep";
            if (std::string why = holdTree(dir, path, depth + 1, out); !why.empty()) return why;
        }
    }
    return {};
}

// Deletes a folder of ours whose files record lists. Checked first: real folders all the way down, and no file that isn't
// listed or has another size. ownRecord: its backup.json is in it too, and goes last, so that a delete that stops
// halfway leaves a folder the next start knows. staging: the copy may have stopped in the middle, so a file can be
// shorter. An empty folder that isn't listed holds nothing to lose; in a backup it still stops the delete. Gives why the
// folder stays, or nothing.
std::string dropListed(const std::wstring& dir, const Record& record, bool ownRecord, bool staging, const Options& opt) {
    Held tree;
    if (std::string why = holdTree(dir, {}, 0, tree); !why.empty()) return why;
    std::set<std::wstring> folders{L""};
    for (const auto& [path, f] : record.files)
        for (std::wstring up = parentOf(path); !up.empty(); up = parentOf(up)) folders.insert(up);
    for (const auto& [path, size] : tree.files) {
        if (ownRecord && path == kRecord) continue;
        const auto f = record.files.find(path);
        if (f == record.files.end()) return "it holds a file its record does not list: " + utf8(path);
        if (staging ? f->second.first < size : f->second.first != size) return "a file in it was changed: " + utf8(path);
    }
    for (const std::wstring& path : tree.paths)
        if (ownRecord && !folders.count(path)) return "it holds a folder its record does not list: " + utf8(path);
    const auto dropFile = [&](const std::wstring& path) {
        {
            const Handle f(CreateFileW(longPath(dir + L"\\" + path).c_str(), DELETE | FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                                       kShareAll, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
            FILE_ATTRIBUTE_TAG_INFO info{};
            if (!f || !GetFileInformationByHandleEx(f.h, FileAttributeTagInfo, &info, sizeof info) ||
                (info.FileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) || !removeHeld(f.h))
                return false;
        }
        step(opt, "file deleted");
        return true;
    };
    for (const auto& [path, size] : tree.files)
        if (!(ownRecord && path == kRecord) && !dropFile(path)) return "can't delete " + utf8(path) + because(GetLastError());
    for (size_t i = tree.folders.size(); --i > 0;) {  // the deepest first; Windows refuses one that isn't empty
        if (!removeHeld(tree.folders[i].h)) return "can't delete " + utf8(tree.paths[i]) + because(GetLastError());
        tree.folders[i].close();
        step(opt, "folder deleted");
    }
    if (ownRecord && !dropFile(kRecord)) return "can't delete backup.json" + because(GetLastError());
    if (!removeHeld(tree.folders[0].h)) return "can't delete its folder" + because(GetLastError());
    tree.folders[0].close();
    step(opt, "folder deleted");
    return {};
}

// Checks 1 to 4 of the design, then deletes. own is our <8 hex> folder, which the caller holds. Gives why the backup
// stays, or nothing.
std::string dropBackup(const std::wstring& own, const std::wstring& name, const std::wstring& source, const Options& opt) {
    if (!isStamp(name)) return "its name is not one of ours";  // 1: a plain name, so directly inside own
    const std::wstring dir = own + L"\\" + name;
    if (look(dir) != There::Folder) return "it is a link or in use";
    Record record;
    if (std::string why = readRecord(dir, source, record); !why.empty()) return why;  // 3: ours, this name, this source
    return dropListed(dir, record, true, false, opt);  // 2 and 4: real folders, and nothing it doesn't list
}

// Keeps the backup just made and the newest others, keep in all. A name later than justMade is from a clock that was wrong,
// so those count as the oldest. The queued copy, if there is one, is always kept: a restore may wait for many starts. Runs
// only after a new backup is whole.
void prune(const std::wstring& own, const std::wstring& justMade, const std::wstring& queued, const std::wstring& source,
           size_t keep, const Options& opt) {
    std::vector<Item> items;
    if (const DWORD e = listFolder(own, items)) return opt.log("old copies not looked at, can't list them" + because(e));
    std::vector<std::wstring> ours;
    for (const Item& i : items) {
        if (i.name == justMade || i.name == kBefore) continue;
        Record r;
        std::string why;
        if (!isStamp(i.name)) why = "its name is not one of ours";
        else if (!i.folder() || i.reparse) why = "it is a link or a file";
        else why = readRecord(own + L"\\" + i.name, source, r);
        if (why.empty()) ours.push_back(i.name);
        else opt.log("left " + utf8(i.name) + " alone: " + why);
    }
    std::sort(ours.begin(), ours.end(), [&](const std::wstring& a, const std::wstring& b) {  // the ones to keep first
        if ((a == queued) != (b == queued)) return a == queued;
        const bool aheadA = a > justMade, aheadB = b > justMade;
        return aheadA != aheadB ? aheadB : a > b;
    });
    for (size_t i = keep - 1; i < ours.size(); i++) {
        const std::string why = dropBackup(own, ours[i], source, opt);
        opt.log(why.empty() ? "deleted the old copy " + utf8(ours[i]) : "left " + utf8(ours[i]) + " alone: " + why);
    }
}

// ---------------------------------------------------------------------------
// Writing one backup
// ---------------------------------------------------------------------------

// The .partial folder of this run. Until done() it takes back what it wrote: its own files and folders, by name.
class Partial {
    std::wstring dir;
    std::vector<std::wstring> files, folders;
    bool keep = false;
    const Options& opt;

public:
    Partial(std::wstring path, const Options& o) : dir(std::move(path)), opt(o) {}
    Partial(const Partial&) = delete;
    Partial& operator=(const Partial&) = delete;
    ~Partial() {
        if (keep) return;
        for (const auto& f : files) DeleteFileW(longPath(f).c_str());
        for (size_t i = folders.size(); i-- > 0;) RemoveDirectoryW(longPath(folders[i]).c_str());
    }
    bool make() {  // false: somebody already has a folder of this name, which is then not ours to touch
        if (!CreateDirectoryW(longPath(dir).c_str(), nullptr)) {
            if (GetLastError() == ERROR_ALREADY_EXISTS) return false;
            throw Stop("can't make " + utf8(dir) + because(GetLastError()));
        }
        folders.push_back(dir);
        step(opt, "folder made");
        return true;
    }
    void folder(const std::wstring& rel) {
        if (rel.empty()) return;
        const std::wstring path = dir + L"\\" + rel;
        if (std::find(folders.begin(), folders.end(), path) != folders.end()) return;
        folder(parentOf(rel));
        if (!CreateDirectoryW(longPath(path).c_str(), nullptr)) throw Stop("can't make a folder" + because(GetLastError()));
        folders.push_back(path);
        step(opt, "folder made");
    }
    // Writes a file, flushes it, and reads it back.
    void file(const std::wstring& rel, const std::string& data, const std::string& hash) {
        folder(parentOf(rel));
        const std::wstring path = dir + L"\\" + rel;
        Handle f(CreateFileW(longPath(path).c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!f) throw Stop("can't make a file" + because(GetLastError()));
        files.push_back(path);
        for (size_t at = 0; at < data.size();) {
            const DWORD n = static_cast<DWORD>(std::min<size_t>(data.size() - at, 1 << 20));
            DWORD put = 0;
            const bool ok = opt.write ? opt.write(f.h, data.data() + at, n)
                                      : WriteFile(f.h, data.data() + at, n, &put, nullptr) && put == n;
            if (!ok) throw Stop("can't write the copy" + because(GetLastError()));
            at += n;
        }
        if (!FlushFileBuffers(f.h)) throw Stop("can't write the copy" + because(GetLastError()));
        f.close();
        std::string back;
        if (const DWORD e = readFile(path, kMaxBytes, back)) throw Stop("can't read the copy back" + because(e));
        if (sha256(back) != hash) throw Stop("the copy reads back wrong: " + utf8(rel));
        step(opt, "file written");
    }
    void done() { keep = true; }
};

// Finds the newest backup with a record of ours that is not later than now. True when it is whole: every file in it is
// there with its size. ahead is the latest one past now, or empty.
bool newestWhole(const std::wstring& own, const std::wstring& source, const std::wstring& now, std::wstring& newest,
                 Record& record, std::wstring& ahead) {
    std::vector<Item> items;
    if (listFolder(own, items)) return false;
    for (const Item& i : items) {
        Record r;
        const bool late = i.name > now;
        if (!isStamp(i.name) || !i.folder() || i.reparse || i.name <= (late ? ahead : newest)) continue;
        if (!readRecord(own + L"\\" + i.name, source, r).empty()) continue;
        if (late) ahead = i.name;
        else newest = i.name, record = std::move(r);
    }
    for (const auto& [path, f] : record.files) {
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (!GetFileAttributesExW(longPath(own + L"\\" + newest + L"\\" + path).c_str(), GetFileExInfoStandard, &a) ||
            ((static_cast<uint64_t>(a.nFileSizeHigh) << 32) | a.nFileSizeLow) != f.first)
            return false;
    }
    return !newest.empty();
}

std::wstring stampOf(const SYSTEMTIME& t) {
    wchar_t s[32];
    swprintf_s(s, L"%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return s;
}

std::string counted(size_t n, const char* what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); }

SYSTEMTIME timeNow(const Options& opt) {
    SYSTEMTIME now{};
    if (opt.now) now = opt.now();
    else GetLocalTime(&now);
    return now;
}

// Where the copies of this save folder are. Not made here.
std::wstring ownPath(const std::wstring& saves, bool before, const Options& opt) {
    const std::wstring local = fullPath(opt.localAppData, {});
    if (local.empty() || !isFolder(local)) throw Stop("LOCALAPPDATA is not a folder");
    std::wstring lower = saves;
    CharLowerBuffW(lower.data(), static_cast<DWORD>(lower.size()));
    const std::wstring own = local + L"\\ViceHook\\save-backups\\" + wide(sha256(utf8(lower)).substr(0, 8));
    if (inside(own, saves) || inside(saves, local + L"\\ViceHook")) throw Stop("the saves and the copies share a folder");
    return before ? own + L"\\" + kBefore : own;
}

// The same folder, made where it is missing. hold keeps every folder of ours on the way, so that none can become a link.
std::wstring makeOwn(const std::wstring& saves, bool before, const Options& opt, std::vector<Handle>& hold) {
    const std::wstring own = ownPath(saves, before, opt);
    std::vector<std::wstring> dirs{own};
    while (!same(nameOf(dirs.back()), L"ViceHook")) dirs.push_back(parentOf(dirs.back()));
    for (size_t i = dirs.size(); i-- > 0;) {
        if (CreateDirectoryW(longPath(dirs[i]).c_str(), nullptr)) step(opt, "folder made");
        else if (GetLastError() != ERROR_ALREADY_EXISTS) throw Stop("can't make " + utf8(dirs[i]) + because(GetLastError()));
        hold.push_back(holdFolder(dirs[i], FILE_LIST_DIRECTORY));
        if (!hold.back()) throw Stop("not a real folder, or in use: " + utf8(dirs[i]));
    }
    return own;
}

std::wstring containerOf(const std::wstring& path) {  // saves\<user>\<id>\<Name~hash>
    size_t cut = 0;
    for (int i = 0; i < 4 && cut != std::wstring::npos; i++) cut = path.find(L'\\', cut + 1);
    return path.substr(0, cut);
}

struct Set {  // every save in a folder, read, as a backup lists it
    std::vector<Saved> files;
    Record record;
    uint64_t bytes = 0;
    std::string what;
};

Set readSet(const std::wstring& saves, const Options& opt) {
    Set s;
    s.files = readSaves(saves, opt, s.bytes);
    std::set<std::wstring> containers;
    for (Saved& f : s.files) {
        f.hash = sha256(f.data);
        f.path = L"saves\\" + f.path;
        s.record.files[f.path] = {f.data.size(), f.hash};
        containers.insert(containerOf(f.path));
    }
    s.what = counted(containers.size(), "save") + ", " + counted(s.files.size(), "file") + ", " + std::to_string(s.bytes) + " bytes";
    return s;
}

void needRoom(const std::wstring& dir, uint64_t bytes, const Options& opt) {
    ULARGE_INTEGER room{};
    if (opt.freeBytes) room.QuadPart = opt.freeBytes(dir);
    else if (!GetDiskFreeSpaceExW(longPath(dir).c_str(), &room, nullptr, nullptr)) throw Stop("can't tell the free space");
    if (room.QuadPart / 3 < bytes)
        throw Stop("not enough free space for " + std::to_string(bytes) + " bytes, it wants three times that");
}

// Writes one backup as own\name. It has that name only once it is whole and checked.
void store(const std::wstring& own, const std::wstring& name, const std::wstring& saves, const Set& set, const Options& opt) {
    needRoom(own, set.bytes, opt);
    if (!isMissing(own + L"\\" + name)) throw Stop("a copy from this second is there already");
    Partial partial(own + L"\\" + name + L".partial", opt);
    if (!partial.make()) throw Stop("another copy from this second is being made");
    for (const Saved& f : set.files) partial.file(f.path, f.data, f.hash);
    const std::string text = recordText(name, saves, opt.runner, set.record);
    partial.file(kRecord, text, sha256(text));
    if (opt.beforeRename) opt.beforeRename(own + L"\\" + name + L".partial");
    for (int tries = 0;; tries++) {  // a virus scanner can still have a file of it open
        if (MoveFileExW(longPath(own + L"\\" + name + L".partial").c_str(), longPath(own + L"\\" + name).c_str(),
                        MOVEFILE_WRITE_THROUGH))
            break;
        if (tries >= 10) throw Stop("can't name the finished copy" + because(GetLastError()));
        Sleep(opt.retryMs);
    }
    partial.done();
    step(opt, "copy named");
}

Result backUpOrStop(const std::wstring& saves, const Options& opt) {
    const ULONGLONG began = GetTickCount64();
    const auto nothing = [&] {
        opt.log("no saves yet at " + utf8(saves) + ", nothing to copy");
        return Result::None;
    };
    if (isMissing(saves)) return nothing();
    ownPath(saves, false, opt);
    const Set set = readSet(saves, opt);
    if (set.files.empty()) return nothing();
    const auto took = [&] { return std::to_string(GetTickCount64() - began) + " ms"; };
    std::vector<Handle> hold;
    const std::wstring own = makeOwn(saves, false, opt, hold);
    const std::wstring name = stampOf(timeNow(opt));
    Record before;
    std::wstring newest, ahead;
    const bool whole = newestWhole(own, saves, name, newest, before, ahead);
    if (!ahead.empty())  // the clock was ahead once, or was set back
        opt.log("the copy " + utf8(ahead) + " is ahead of this PC's clock, " + utf8(name) +
                ", and counts as an old one until then");
    if (whole && before.files == set.record.files) {
        opt.log("complete, nothing new since " + utf8(newest) + ": " + set.what + " in " + took() + ", from " + utf8(saves));
        return Result::Same;
    }
    store(own, name, saves, set, opt);
    opt.log("complete: " + set.what + " in " + took() + ", from " + utf8(saves) + " to " + utf8(own + L"\\" + name));
    prune(own, name, opt.mods.empty() ? std::wstring() : wide(queuedRestore(opt.mods)), saves, kKeep, opt);
    return Result::Made;
}

// ---------------------------------------------------------------------------
// Putting a copy back
//
// ViceHook-restore.json, beside ViceHook.dll, says that a restore is queued. Its stamp names the folders beside "saves":
//   vicehook-restore-<stamp>  the copy, staged and checked, to be put in at the next start
//   vicehook-before-<stamp>   the saves it replaced. Always a whole set
//   vicehook-old-<stamp>      the same after it was copied to the backups and checked. Only ever deleted
// ViceHook-restore.json.partial is the same record while the copy is being staged or taken away again.
// ---------------------------------------------------------------------------

struct Queue {
    std::wstring stamp, root;
    std::wstring again;  // the local time when it was queued once more, as a stamp. Empty: it was not
    std::string backup;
    uint64_t queued = 0;  // when, as a UTC FILETIME number. 0: not known
    uint64_t newest = 0;  // the newest write in the saves at that time. 0: not known
    Record record;  // paths inside the save folder
    std::wstring beside(const wchar_t* what) const { return parentOf(root) + L"\\vicehook-" + what + L"-" + stamp; }
    std::wstring staged() const { return beside(L"restore"); }
    std::wstring before() const { return beside(L"before"); }
    std::wstring old() const { return beside(L"old"); }
};

std::wstring queuedAt(const std::wstring& mods) { return mods + L"\\ViceHook-restore.json"; }
std::wstring planAt(const std::wstring& mods) { return queuedAt(mods) + L".partial"; }

std::string queueText(const Queue& q) {
    return "{\n  \"made_by\": \"" + std::string(kQueueMarker) + "\",\n  \"version\": 1,\n  \"name\": " + quoted(q.stamp) +
           ",\n  \"again\": " + quoted(q.again) + ",\n  \"source\": " + quoted(q.root) + ",\n  \"backup\": " +
           quoted(wide(q.backup)) + ",\n  \"queued\": \"" + std::to_string(q.queued) + "\",\n  \"newest\": \"" +
           std::to_string(q.newest) + "\",\n  \"files\": [" + fileLines(q.record) + "\n  ]\n}\n";
}

uint64_t fileTime(const std::string& s) {  // a time in a record. 0 when it is missing or broken
    if (s.empty() || s.size() > 19) return 0;
    uint64_t v = 0;
    for (const char c : s) {
        if (c < '0' || c > '9') return 0;
        v = v * 10 + static_cast<uint64_t>(c - '0');
    }
    return v;
}

// Gives why it is not a record of ours, or nothing.
std::string readQueue(const std::wstring& path, Queue& q) {
    std::string text;
    if (const DWORD e = readFile(path, 16 << 20, text)) return "can't read " + utf8(path) + because(e);
    minijson::Json j;
    if (!minijson::Parser(text.data(), text.size()).value(j) || j.kind != minijson::Json::Obj || j["made_by"].str != kQueueMarker)
        return utf8(path) + " is broken";
    q.stamp = wide(j["name"].str);
    q.again = wide(j["again"].str);
    if (!isStamp(q.again)) q.again.clear();
    q.root = wide(j["source"].str);
    q.backup = j["backup"].str;
    q.queued = fileTime(j["queued"].str);
    q.newest = fileTime(j["newest"].str);
    if (!isStamp(q.stamp) || !endsWith(q.root, L"\\7952987A\\saves") || fullPath(q.root, {}) != q.root)
        return utf8(path) + " is broken";
    const std::string why = readFiles(j, q.record);
    return why.empty() ? why : utf8(path) + why;
}

// Every file under dir, with nothing left out. Gives what makes it no plain tree, or nothing.
std::string listTree(const std::wstring& dir, const std::wstring& rel, int depth, std::map<std::wstring, uint64_t>& out) {
    std::vector<Item> items;
    if (const DWORD e = listFolder(rel.empty() ? dir : dir + L"\\" + rel, items)) return "can't list " + utf8(dir) + because(e);
    for (const Item& i : items) {
        const std::wstring path = rel.empty() ? i.name : rel + L"\\" + i.name;
        if (i.reparse) return "a link is in it: " + utf8(path);
        if (!i.folder()) out[path] = i.size;
        else if (depth >= kMaxDepth + 2) return "it is too deep at " + utf8(path);
        else if (std::string why = listTree(dir, path, depth + 1, out); !why.empty()) return why;
        if (out.size() > kMaxFiles) return "it holds too many files";
    }
    return {};
}

// What a copy of the save folder would leave out: a file that is in no save, a link, and with halves also a version the
// runner never finished. Such a folder is not swapped, as that part would be lost. Nothing when there is none.
std::string leftOut(const std::wstring& dir, const std::wstring& rel, int depth, bool halves) {
    std::vector<Item> items;
    if (const DWORD e = listFolder(rel.empty() ? dir : dir + L"\\" + rel, items)) return "can't list the save folder" + because(e);
    for (const Item& i : items) {
        const std::wstring path = rel.empty() ? i.name : rel + L"\\" + i.name;
        if (i.reparse) return "a link is in the save folder: " + utf8(path);
        if (!i.folder()) {
            if (depth <= 3) return "a file in the save folder is not part of a save: " + utf8(path);
        } else if (endsWith(i.name, L".new") || endsWith(i.name, L".gone")) {
            if (halves) return "a save in the save folder is half written: " + utf8(path);
        } else if (depth >= kMaxDepth + 2) {
            return "the save folder is too deep at " + utf8(path);
        } else if (std::string why = leftOut(dir, path, depth + 1, halves); !why.empty()) {
            return why;
        }
    }
    return {};
}

std::string stagedWrong(const Queue& q) {
    std::map<std::wstring, uint64_t> files;
    if (std::string why = listTree(q.staged(), {}, 0, files); !why.empty()) return why;
    for (const auto& [path, size] : files) {
        const auto f = q.record.files.find(path);
        if (f == q.record.files.end()) return "it holds a file that was not staged: " + utf8(path);
        if (f->second.first != size) return "a file in it was changed: " + utf8(path);
    }
    return files.size() == q.record.files.size() ? "" : "a file in it is gone";
}

// A folder of saves, or the queue's record. Never over something without a flag for it, never to another disk. Both are
// long paths already: applyRestore must not run out of memory between its two renames. A virus scanner, a sync program or
// the search index can have a file open for a moment, so it tries for opt.renameMs.
DWORD renameFolder(const std::wstring& from, const std::wstring& to, const Options& opt, DWORD flags = 0) {
    for (const ULONGLONG began = GetTickCount64();;) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH | flags)) return 0;
        const DWORD e = GetLastError();
        if (e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION) return e;
        if (GetTickCount64() - began >= opt.renameMs) return e;
        Sleep(opt.renameMs / 20 + 1);
    }
}

// The folders a restore set aside and nothing finished, as the end of a line in the log. Nothing when there is none.
std::string setAside(const std::wstring& saves) {
    std::string out;
    std::vector<Item> items;
    if (saves.empty() || listFolder(parentOf(saves), items)) return out;
    for (const Item& i : items)
        if (i.folder() && i.name.rfind(L"vicehook-before-", 0) == 0 && isStamp(i.name.substr(16)))
            out += (out.empty() ? ". Older saves are set aside in " : " and ") + utf8(parentOf(saves) + L"\\" + i.name);
    return out;
}

// A save that the runner never finished. A start does not swap such a folder. Nothing when there is none.
std::string halfWritten(const std::wstring& saves) {
    return look(saves) == There::Folder ? leftOut(saves, {}, 1, true) : std::string();
}

// False when the drive of the saves is not connected. Then nothing beside them can be judged. The title folder may be a link.
bool reachable(const Queue& q) { return isFolder(parentOf(q.root)); }

uint64_t utcNow(const Options& opt) {
    if (opt.clock) return opt.clock();
    FILETIME t{};
    GetSystemTimeAsFileTime(&t);
    return (static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

// The newest write of a file under dir. Links are not followed: a folder with one is never swapped. Gives Windows' error, or 0.
DWORD newestWrite(const std::wstring& dir, int depth, uint64_t& newest) {
    std::vector<Item> items;
    if (const DWORD e = listFolder(dir, items)) return e;
    for (const Item& i : items) {
        if (i.reparse) continue;
        if (!i.folder()) newest = std::max(newest, i.written);
        else if (depth < kMaxDepth + 2)
            if (const DWORD e = newestWrite(dir + L"\\" + i.name, depth + 1, newest)) return e;
    }
    return 0;
}

// How much newer than the queued restore the saves may be before it needs a new yes. The normal case is to queue a copy,
// play on, let the game save, quit and start again, some of it on the next evening. A day fits that. Saves from later
// belong to a player who went on without the copy, for example with ViceHook off, and may have forgotten it.
constexpr uint64_t kAskAfter = 24ull * 3600 * 10'000'000;

// Why a queued restore needs a new yes, or nothing. The same copy queued again is that yes. Runs in DllMain too.
std::string asksAgain(const Queue& q, const Options& opt) {
    if (look(q.root) != There::Folder) return {};  // no saves to lose
    const std::string s = utf8(q.again.empty() ? q.stamp : q.again);
    const std::string rest = "The copy " + q.backup + " was queued on " + s.substr(0, 4) + "-" + s.substr(4, 2) + "-" + s.substr(6, 2) +
                             " at " + s.substr(9, 2) + ":" + s.substr(11, 2);
    const std::string end = ". Nothing is changed. Queue the same copy again (type saves restore " + q.backup + " in the console) to put it in, or cancel it (saves cancel)";
    const uint64_t now = utcNow(opt);
    if (!q.queued || now < q.queued)
        return "the PC's clock was set back, or the time of the queue is lost, so the saves may be newer. " + rest + end;
    uint64_t newest = 0;
    if (const DWORD e = newestWrite(q.root, 1, newest)) return "can't tell if the saves are newer" + because(e) + ". " + rest;
    if (newest <= q.queued || newest - q.queued <= kAskAfter) return {};
    // A save from a wrong clock can be dated far ahead already when the copy is queued. Then the PC's clock decides
    if (newest == q.newest && now - q.queued <= kAskAfter) return {};
    return "the saves are newer. " + rest + ", and a save was written more than a day after that" + end;
}

std::wstring newAt(const std::wstring& mods) { return longPath(queuedAt(mods)) + L".new"; }

// Puts q in place of the queue's record, in one rename. The record is the old one or the new one, never half of one. Gives
// Windows' error, or 0. Runs in DllMain too.
DWORD replaceRecord(const std::wstring& mods, const Queue& q, const Options& opt) {
    const std::string text = queueText(q);
    const DWORD size = static_cast<DWORD>(text.size());
    const std::wstring from = newAt(mods);
    DWORD e = 0;
    {
        const Handle f(CreateFileW(from.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!f) return GetLastError();
        DWORD put = size;
        if (!(opt.write ? opt.write(f.h, text.data(), size) : WriteFile(f.h, text.data(), size, &put, nullptr)) ||
            put != size || !FlushFileBuffers(f.h))
            e = GetLastError() ? GetLastError() : ERROR_WRITE_FAULT;
    }
    if (!e) {
        step(opt, "new record written");
        e = renameFolder(from, longPath(queuedAt(mods)), opt, MOVEFILE_REPLACE_EXISTING);
        if (!e) return 0;
    }
    DeleteFileW(from.c_str());
    return e;
}

// The clock is behind the queue time. It may pass that time again later, so the time is taken out of the record for good.
// When this fails the next start sees the same clock, or asks by the dates of the saves.
void forgetTime(const std::wstring& mods, Queue q, const Options& opt) {
    q.queued = 0;
    replaceRecord(mods, q, opt);
}

bool removeFile(const std::wstring& path, const Options& opt, const char* what) {
    if (!DeleteFileW(longPath(path).c_str()) && !isMissing(path)) {
        opt.log("can't delete " + utf8(path) + because(GetLastError()));
        return false;
    }
    step(opt, what);
    return true;
}

// Takes a staged copy away, as ViceHook-restore.json.partial lists it. When it can't: forget leaves the folder for the
// player to delete, otherwise the next start tries again. False when the record is still there.
bool clearPlan(const std::wstring& mods, bool forget, const Options& opt) {
    if (isMissing(planAt(mods))) return true;
    Queue q;
    // Staging starts only after the record is whole on the disk, so a broken one has no folder
    const std::string broken = readQueue(planAt(mods), q);
    if (broken.empty() && !reachable(q)) {
        opt.log("the record of a restore stays, the folder of its saves is not there: " + utf8(parentOf(q.root)));
        return false;
    }
    if (broken.empty() && look(q.staged()) != There::No) {
        const std::string left = dropListed(q.staged(), q.record, false, true, opt);
        if (!left.empty()) {
            opt.log("left " + utf8(q.staged()) + " alone: " + left);
            if (!forget) return false;
        }
    }
    return removeFile(planAt(mods), opt, "record deleted");
}

// A queued restore becomes one that is being taken away, in one rename. Then the staged copy goes.
std::string unqueue(const std::wstring& mods, bool forget, const Options& opt) {
    if (const DWORD e = renameFolder(longPath(queuedAt(mods)), longPath(planAt(mods)), opt, MOVEFILE_REPLACE_EXISTING))
        return "can't change " + utf8(queuedAt(mods)) + because(e);
    step(opt, "record taken back");
    clearPlan(mods, forget, opt);
    return {};
}

Record withoutPrefix(const Record& r) {  // a backup lists saves\<path>
    Record out;
    for (const auto& [path, f] : r.files)
        if (path.rfind(L"saves\\", 0) == 0) out.files[path.substr(6)] = f;
    return out;
}

// Reads a backup's every file and compares its hash. Gives what is wrong, or nothing.
std::string readBackup(const std::wstring& dir, const Record& record, std::vector<Saved>* files) {
    uint64_t total = 0;
    for (const auto& [path, f] : record.files) {
        Saved s;
        if (const DWORD e = readFile(dir + L"\\" + path, kMaxBytes - total, s.data)) return "can't read " + utf8(path) + because(e);
        total += s.data.size();
        if (s.data.size() != f.first || sha256(s.data) != f.second) return "a file in it is damaged: " + utf8(path);
        s.path = path;
        s.hash = f.second;
        if (files) files->push_back(std::move(s));
    }
    return {};
}

// The replaced saves go to the backups as "before restore" and are checked there. Only then the folder is renamed to
// vicehook-old, which says that it may go. Gives why it stays, or nothing.
std::string keepBefore(const Queue& q, const Options& opt) {
    std::map<std::wstring, uint64_t> all;
    if (std::string why = listTree(q.before(), {}, 0, all); !why.empty()) return why;
    if (!all.empty()) {
        Set set = readSet(q.before(), opt);
        const Record inside = withoutPrefix(set.record);
        for (const auto& [path, size] : all)
            if (!inside.files.count(path)) return "a copy would leave out " + utf8(path);
        std::vector<Handle> hold;
        const std::wstring own = makeOwn(q.root, true, opt, hold);
        const std::wstring copy = own + L"\\" + q.stamp;
        if (!isMissing(copy + L".partial")) {  // an earlier try stopped in the middle
            Record half = set.record;
            half.files[kRecord] = {recordText(q.stamp, q.root, opt.runner, set.record).size(), {}};
            if (std::string why = dropListed(copy + L".partial", half, false, true, opt); !why.empty())
                return "a half made copy of it is in the way, " + why;
        }
        if (isMissing(copy)) store(own, q.stamp, q.root, set, opt);
        Record record;
        if (std::string why = readRecord(copy, q.root, record); !why.empty()) return why;
        if (record.files != set.record.files) return "the copy of it is not the same";
        if (std::string why = readBackup(copy, record, nullptr); !why.empty()) return why;
        opt.log("the saves from before the restore are kept as before-" + utf8(q.stamp) + ": " + set.what);
    }
    if (const DWORD e = renameFolder(longPath(q.before()), longPath(q.old()), opt)) return "can't rename it" + because(e);
    step(opt, "before is old");
    return {};
}

std::string dropOld(const Queue& q, const Options& opt) {
    const std::wstring own = ownPath(q.root, true, opt);
    Record record;
    if (!isMissing(own + L"\\" + q.stamp))
        if (std::string why = readRecord(own + L"\\" + q.stamp, q.root, record); !why.empty()) return why;
    return dropListed(q.old(), withoutPrefix(record), false, false, opt);
}

std::wstring backupFolder(const std::wstring& saves, const std::string& id, const Options& opt) {
    const bool before = id.rfind("before-", 0) == 0;
    const std::wstring name = wide(before ? id.substr(7) : id);
    if (!isStamp(name)) throw Stop("there is no copy " + id);
    return ownPath(saves, before, opt) + L"\\" + name;
}

void queueOrStop(const std::wstring& mods, const std::wstring& saves, const std::string& id, const Options& opt) {
    const bool again = !isMissing(queuedAt(mods));  // the same copy may be queued again, which renews its time
    Queue old;
    if (again && (!readQueue(queuedAt(mods), old).empty() || !same(old.root, saves) || old.backup != id || restoreBegun(mods)))
        throw Stop("a restore is queued already, cancel it first");
    if (Queue last; readQueue(planAt(mods), last).empty() && !same(last.root, saves))
        throw Stop("an old one for " + utf8(last.root) + " is not cleaned up yet, cancel it first");
    if (!clearPlan(mods, true, opt)) throw Stop("the last restore is not cleaned up yet");
    if (look(saves) == There::Other) throw Stop("the save folder is a link");
    if (look(saves) == There::Folder)
        if (const std::string why = leftOut(saves, {}, 1, false); !why.empty()) throw Stop(why);

    Queue q;
    q.stamp = stampOf(timeNow(opt));
    q.root = saves;
    q.backup = id;
    q.queued = utcNow(opt);
    if (look(saves) == There::Folder && newestWrite(saves, 1, q.newest)) q.newest = 0;
    if (!endsWith(saves, L"\\7952987A\\saves")) throw Stop("the save folder is not the game's");
    // The staged copy is still right, so only its time is new. The backup may be gone by now: another mods folder with the
    // same saves doesn't know that it is queued here. A failure leaves everything as it was
    if (again && stagedWrong(old).empty() && readBackup(old.staged(), old.record, nullptr).empty()) {
        old.again = q.stamp;
        old.queued = q.queued;
        old.newest = q.newest;
        if (const DWORD e = replaceRecord(mods, old, opt)) throw Stop("can't change " + utf8(queuedAt(mods)) + because(e));
        step(opt, "queued again");
        opt.log("the copy " + id + " is queued again. It is put in at the next start");
        if (const std::string half = halfWritten(saves); !half.empty())
            opt.log(half + ". While that is there, the next start calls the restore off");
        return;
    }
    const std::wstring from = backupFolder(saves, id, opt);
    Record listed;
    if (isMissing(from)) throw Stop("there is no copy " + id);
    if (const std::string why = readRecord(from, saves, listed); !why.empty()) throw Stop("the copy " + id + " is no use: " + why);
    std::vector<Saved> files;
    if (const std::string why = readBackup(from, listed, &files); !why.empty())
        throw Stop("the copy " + id + " is no use: " + why);
    q.record = withoutPrefix(listed);
    if (q.record.files.empty() || q.record.files.size() != listed.files.size()) throw Stop("the copy " + id + " is not only saves");
    for (const std::wstring& path : {q.staged(), q.before(), q.old(), ownPath(saves, true, opt) + L"\\" + q.stamp})
        if (!isMissing(path)) throw Stop("another restore has this second's name, try again");
    uint64_t bytes = 0;
    for (const Saved& f : files) bytes += f.data.size();
    needRoom(parentOf(saves), bytes, opt);
    if (again) {  // its staged copy is damaged, so nothing is lost with it
        if (const std::string why = unqueue(mods, true, opt); !why.empty()) throw Stop(why);
        if (!isMissing(planAt(mods))) throw Stop("the last restore is taken back, but not cleaned up yet");
    }

    const std::string text = queueText(q);
    Partial plan(mods, opt);
    plan.file(nameOf(planAt(mods)), text, sha256(text));
    Partial stage(q.staged(), opt);
    if (!stage.make()) throw Stop("another restore has this second's name, try again");
    for (const Saved& f : files) stage.file(f.path.substr(6), f.data, f.hash);
    if (const DWORD e = renameFolder(longPath(planAt(mods)), longPath(queuedAt(mods)), opt))
        throw Stop("can't queue it" + because(e));
    stage.done();
    plan.done();
    step(opt, "queued");
    opt.log("the copy " + id + " is queued: " + counted(files.size(), "file") + ", " + std::to_string(bytes) +
            " bytes. It is put in at the next start");
    if (const std::string half = halfWritten(saves); !half.empty())
        opt.log(half + ". While that is there, the next start calls the restore off");
}

}  // namespace

InUse::InUse(const std::wstring& folder) : saves(folder) {
    // Not our SHA-256: this runs in DllMain, and bcrypt may load a DLL
    std::wstring key(saves.size() * 2 + 1, L'\0');
    key.resize(std::max(0, LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, saves.data(), static_cast<int>(saves.size()),
                                         key.data(), static_cast<int>(key.size()), nullptr, nullptr, 0)));
    uint64_t hash = 14695981039346656037ull;
    for (const wchar_t c : key) hash = (hash ^ c) * 1099511628211ull;
    wchar_t name[64];
    swprintf_s(name, L"Global\\ViceHook-saves-%016llx", static_cast<unsigned long long>(hash));
    handle = CreateMutexW(nullptr, FALSE, name);
    alone = handle && GetLastError() != ERROR_ALREADY_EXISTS;
}

InUse::~InUse() {
    if (handle) CloseHandle(handle);
}

std::string otherRunner(const std::vector<Program>& all, DWORD self) {
    const auto find = [&](DWORD pid) -> const Program* {
        for (const Program& p : all)
            if (p.pid == pid) return &p;
        return nullptr;
    };
    std::set<DWORD> own{self};
    if (const Program* const me = find(self)) {
        for (const Program* p = find(me->parent); p && same(p->name, me->name) && own.insert(p->pid).second;) p = find(p->parent);
        for (const Program& p : all)
            if (p.parent == self && same(p.name, me->name)) own.insert(p.pid);
    }
    for (const Program& p : all) {
        if (own.count(p.pid)) continue;
        for (const wchar_t* n : {L"larp.exe", L"larp-znver5.exe", L"larp-alderlake.exe", L"larp-nerr.exe", L"cnf.exe", L"vodka.exe",
                                 L"vodka-continued.exe", L"kovak.exe", L"minixs.exe",
                                 L"victory.exe", L"victory-amd.exe", L"victory-nvidia.exe", L"victory-intel.exe", L"vesper.exe",
                                 L"kelvaroq-engine.exe", L"coroq-engine.exe", L"enginehook.exe", L"leonida.exe", L"darner.exe",
                                 L"game_scarlett_master.exe"})
            if (same(p.name, n)) return utf8(p.name);
    }
    return {};
}

std::string noRestoreHere(const Host& host, const std::wstring& mods) {
    // Only runners whose code loads ViceHook before the game can read a save (docs/INSTALL.md)
    const std::wstring exe = nameOf(host.exe);
    if (same(nameOf(mods), L"loader")) return "ViceHook is in a loader folder, which may be too late for the saves";
    if (same(exe, L"larp.exe")) {
        const int gimzzy = host.exeContains("GimzzyLarp");
        if (gimzzy) return gimzzy < 0 ? "can't tell larp from GIMZZY's build" : "GIMZZY's build is not checked for it";
        return {};
    }
    for (const wchar_t* n : {L"vodka.exe", L"victory.exe", L"kelvaroq-engine.exe"})
        if (same(exe, n)) return {};
    return utf8(exe) + " is not checked for it";
}

std::string queueRestore(const std::wstring& mods, const std::wstring& saves, const std::string& id, const Options& opt) {
    try {
        queueOrStop(mods, saves, id, opt);
        return {};
    } catch (const std::exception& e) {
        opt.log(std::string("nothing new queued, ") + e.what());
        return e.what();
    }
}

std::string cancelRestore(const std::wstring& mods, const Options& opt, const std::wstring& saves) {
    const std::string absent = "the folder of its saves is not there. Connect its drive and cancel again, or delete the record: ";
    try {
        if (isMissing(queuedAt(mods))) {
            if (isMissing(planAt(mods))) return "no restore is queued";
            if (Queue plan; readQueue(planAt(mods), plan).empty() && !reachable(plan)) return absent + utf8(planAt(mods));
            return clearPlan(mods, true, opt) ? "" : "can't delete its record";
        }
        Queue q;
        if (const std::string why = readQueue(queuedAt(mods), q); !why.empty()) {
            // Without the record no folder is known to be ours, so none is touched
            opt.log(why + ", so it is deleted. A vicehook- folder beside the saves stays, look in it before you delete it" + setAside(saves));
            return removeFile(queuedAt(mods), opt, "record deleted") ? "" : "can't delete its record";
        }
        if (!reachable(q)) return absent + utf8(queuedAt(mods));
        if (restoreBegun(mods))
            return "it is too late to cancel, the restore has begun. The next start finishes it";
        if (std::string why = unqueue(mods, true, opt); !why.empty()) return why;
        opt.log("the restore of " + q.backup + " is cancelled");
        return {};
    } catch (const std::exception& e) {
        return e.what();
    }
}

std::string queuedRestore(const std::wstring& mods) {
    Queue q;
    return isMissing(queuedAt(mods)) || !readQueue(queuedAt(mods), q).empty() ? std::string() : q.backup;
}

bool restoreBegun(const std::wstring& mods) {
    Queue q;
    if (isMissing(queuedAt(mods)) || !readQueue(queuedAt(mods), q).empty() || !reachable(q)) return false;
    return look(q.before()) != There::No || look(q.old()) != There::No || look(q.staged()) == There::No;
}

std::string restoreAsks(const std::wstring& mods, const Options& opt) {
    Queue q;
    if (isMissing(queuedAt(mods)) || !readQueue(queuedAt(mods), q).empty() || !reachable(q) || restoreBegun(mods)) return {};
    return asksAgain(q, opt);
}

// Runs in DllMain: kernel32 calls and the heap only. No hash, no thread, no profile call, no other DLL. It waits only while
// a folder in use blocks a rename, and for a few seconds at most.
Applied applyRestore(const std::wstring& mods, const Host& host, std::unique_ptr<InUse>& use, const Options& opt) {
    if (isMissing(queuedAt(mods))) return {};
    Queue q;
    const Where where = findSaves(host);
    if (std::string why = readQueue(queuedAt(mods), q); !why.empty())
        return {Applied::Kept, "the restore can't start, " + why + setAside(where.saves)};
    const auto waits = [&](const std::string& why) {
        return Applied{Applied::Kept, "the restore waits: " + why + setAside(q.root)};
    };
    if (!reachable(q)) return waits("the folder of its saves is not there, " + utf8(parentOf(q.root)));
    if (!same(where.saves, q.root))
        return waits("it is for the saves at " + utf8(q.root) + ", and this start uses " +
                     (where.saves.empty() ? "none it can find, " + where.why : utf8(where.saves)));
    if (!use || !same(use->saves, q.root)) use = std::make_unique<InUse>(q.root);

    const std::wstring root = longPath(q.root), staged = longPath(q.staged()), before = longPath(q.before());
    There live = look(root), aside = look(before);
    const There stage = look(staged);
    const auto off = [](const std::string& why) {
        return Applied{Applied::CalledOff, "the restore was called off: " + why + ". The saves are as before"};
    };
    const std::string saved = ". If this game saves first, they become the copy before-" + utf8(q.stamp);
    const auto stuck = [&](DWORD e) {
        return Applied{Applied::Stuck, "the saves are in " + utf8(q.before()) + " and can't be put back" + because(e) +
                                           ". Close the game without saving. The next start puts them back, or rename that "
                                           "folder to saves yourself" + saved};
    };
    const bool halfway = live == There::No && aside == There::Folder;  // the PC stopped between the two renames
    // gone: the saves are set aside and this game has none, so the player must not save
    const auto blocked = [&](const std::string& why, bool gone, bool blind) {
        if (gone)
            return Applied{Applied::Stuck, "the saves are still in " + utf8(q.before()) + ": " + why + ". Close this game without saving" +
                                               (blind ? "" : ", and close the other one") + ". The next start puts them back" + saved};
        return waits(why + (blind ? ". The next start tries again" : ". Close it, then start again"));
    };
    // Asked again right before each rename, as a rename and the checks can take seconds. None: nothing else runs
    const auto otherRuns = [&](bool gone) {
        const std::string other = opt.otherGame ? opt.otherGame() : std::string();
        if (other.empty()) return Applied{};
        const bool blind = other == kNoProcessList;
        return blocked(blind ? other + ", so ViceHook can't tell if another game uses these saves"
                             : "another game may use these saves, " + other, gone, blind);
    };
    // These come first. Nothing goes back in under a program that may use the folder, also not the old saves
    if (!use->alone) return blocked("another game uses these saves", halfway, false);
    if (Applied a = otherRuns(halfway); a.outcome != Applied::None) return a;
    // Before every other reason to wait, or the game starts with no saves
    if (halfway) {
        if (const DWORD e = renameFolder(before, root, opt)) return stuck(e);
        step(opt, "put back");
        opt.log("the last start stopped halfway, so the old saves were put back first");
        live = There::Folder;
        aside = There::No;
    }
    if (const std::string why = noRestoreHere(host, mods); !why.empty()) return waits(why);
    if (halfway && stage == There::No) return off("the staged copy is gone");
    if (live == There::Other || aside == There::Other || stage == There::Other)
        return off("a link or a file is where a folder should be, " +
                   utf8(live == There::Other ? q.root : aside == There::Other ? q.before() : q.staged()));
    if (stage == There::No) return {Applied::Done, "the restore of " + q.backup + " is over, nothing is staged any more"};
    if (aside == There::Folder)
        return {Applied::CalledOff, "the restore was called off: it stopped halfway, and the game made new saves since. Those "
                                    "stay in place. The older ones are in " + utf8(q.before()) + " and become the copy before-" +
                                        utf8(q.stamp) + ". Restore that one to get them back"};
    if (const std::string why = stagedWrong(q); !why.empty()) return off("the staged copy is not right, " + why);
    if (live == There::Folder) {
        if (const std::string why = asksAgain(q, opt); !why.empty()) {
            if (q.queued && utcNow(opt) < q.queued) forgetTime(mods, q, opt);
            return waits(why);
        }
        if (const std::string why = leftOut(q.root, {}, 1, true); !why.empty()) return off(why);
        if (Applied a = otherRuns(false); a.outcome != Applied::None) return a;
        if (const DWORD e = renameFolder(root, before, opt)) return off("the save folder is in use" + because(e));
        step(opt, "set aside");
    } else if (Applied a = otherRuns(false); a.outcome != Applied::None) {
        return a;
    }
    if (const DWORD e = renameFolder(staged, root, opt)) {
        if (live == There::Folder) {
            if (Applied a = otherRuns(true); a.outcome != Applied::None) return a;
            if (const DWORD back = renameFolder(before, root, opt)) return stuck(back);
            step(opt, "put back");
        }
        return off("the staged copy is in use" + because(e));
    }
    step(opt, "put in");
    if (!isMissing(parentOf(q.root) + L"\\storage")) opt.log("the storage folder beside the saves was left as it is");
    return {Applied::Done, "the copy " + q.backup + " is back in place"};
}

std::string finishRestore(const std::wstring& mods, const std::wstring& saves, const Applied& applied, const Options& opt) {
    const auto left = [&](const std::string& why) {
        opt.log(why);
        return why;
    };
    try {
        Queue q;
        DeleteFileW(newAt(mods).c_str());  // the PC stopped before it became the record
        if (isMissing(queuedAt(mods))) {
            if (!isMissing(planAt(mods)) && (!readQueue(planAt(mods), q).empty() || same(q.root, saves))) clearPlan(mods, false, opt);
            return {};
        }
        if ((applied.outcome != Applied::Done && applied.outcome != Applied::CalledOff) ||
            !readQueue(queuedAt(mods), q).empty() || !same(q.root, saves) || !reachable(q))
            return {};
        if (look(q.before()) == There::Folder && look(q.root) == There::Folder)
            if (const std::string why = keepBefore(q, opt); !why.empty())
                return left("the saves from before the restore stay in " + utf8(q.before()) + ": " + why +
                            ". The next start tries again");
        if (look(q.before()) != There::No) return left("left " + utf8(q.before()) + " alone");
        if (look(q.old()) != There::No) {
            if (const std::string why = dropOld(q, opt); !why.empty()) return left("left " + utf8(q.old()) + " alone: " + why);
            std::vector<Handle> hold;
            prune(makeOwn(saves, true, opt, hold), q.stamp, {}, saves, kKeepBefore, opt);
        }
        if (look(q.staged()) == There::No) {
            removeFile(queuedAt(mods), opt, "record deleted");
        } else if (const std::string why = unqueue(mods, false, opt); !why.empty()) {
            return left(why);
        }
    } catch (const std::exception& e) {
        return left(std::string("the restore is not cleaned up yet, ") + e.what() + ". The next start tries again");
    }
    return {};
}

std::vector<Backup> listBackups(const std::wstring& saves, const Options& opt) {
    std::vector<Backup> out;
    try {
        for (const bool before : {false, true}) {
            const std::wstring own = ownPath(saves, before, opt);
            std::vector<Item> items;
            if (listFolder(own, items)) continue;
            for (const Item& i : items) {
                Record r;
                if (!isStamp(i.name) || !i.folder() || i.reparse || !readRecord(own + L"\\" + i.name, saves, r).empty()) continue;
                Backup b;
                b.stamp = utf8(i.name);
                b.id = (before ? "before-" : "") + b.stamp;
                b.before = before;
                b.runner = r.runner;
                std::set<std::string> names;
                for (const auto& [path, f] : r.files) {
                    b.bytes += f.first;
                    const std::wstring save = nameOf(containerOf(path));
                    names.insert(utf8(save.substr(0, save.find(L'~'))));
                }
                b.saves.assign(names.begin(), names.end());
                out.push_back(std::move(b));
            }
        }
    } catch (const std::exception& e) {
        opt.log(std::string("can't list the copies, ") + e.what());
    }
    std::sort(out.begin(), out.end(), [](const Backup& a, const Backup& b) { return a.stamp != b.stamp ? a.stamp > b.stamp : a.id < b.id; });
    return out;
}

Result backUp(const std::wstring& saves, const Options& opt) {
    try {
        return backUpOrStop(saves, opt);
    } catch (const std::exception& e) {
        opt.log(std::string("no copy made, ") + e.what() + "; the saves are at " + utf8(saves));
    }
    return Result::None;
}

// ---------------------------------------------------------------------------
// The one start-up run
// ---------------------------------------------------------------------------
namespace {

// Whether a program's file holds text. -1 when it can't be read.
int fileContains(const std::wstring& path, const std::string& text) {
    const Handle f(CreateFileW(longPath(path).c_str(), GENERIC_READ, kShareAll, nullptr, OPEN_EXISTING,
                               FILE_FLAG_SEQUENTIAL_SCAN, nullptr));
    if (!f) return -1;
    std::string buf;
    for (;;) {
        const size_t kept = std::min(buf.size(), text.size() - 1);
        buf.erase(0, buf.size() - kept);
        buf.resize(kept + (1 << 20));
        DWORD got = 0;
        if (!ReadFile(f.h, buf.data() + kept, 1 << 20, &got, nullptr)) return -1;
        buf.resize(kept + got);
        if (buf.find(text) != std::string::npos) return 1;
        if (!got) return 0;
    }
}

std::wstring environment(const wchar_t* name) {
    std::wstring v(32768, L'\0');
    v.resize(std::min<DWORD>(GetEnvironmentVariableW(name, v.data(), static_cast<DWORD>(v.size())), 32767));
    return v;
}

// The runner's program, environment and folder as they are now: the game may change its folder later.
Host hostNow(const std::wstring& iniFolder) {
    Host h;
    h.folder = iniFolder;
    h.exe.assign(32768, L'\0');
    h.exe.resize(GetModuleFileNameW(nullptr, h.exe.data(), static_cast<DWORD>(h.exe.size())));
    h.cwd.assign(32768, L'\0');
    h.cwd.resize(std::min<DWORD>(GetCurrentDirectoryW(static_cast<DWORD>(h.cwd.size()), h.cwd.data()), 32767));
    std::map<std::wstring, std::wstring> env;
    for (const wchar_t* n : {L"LOCALAPPDATA", L"APPDATA", L"LARP_DATA_DIR", L"DARNER_DATA_DIR", L"DARNER_HOME",
                             L"KELVAROQ_DATA_DIR", L"COROQ_DATA_DIR", L"ENGINEHOOK_HOME", L"ENGINEHOOK_CONFIG",
                             L"VICTORY_DATA_DIR", L"VICTORY_CONFIG", L"VICTORY_HOME"})
        env[n] = environment(n);
    h.env = [env](const wchar_t* n) {
        const auto v = env.find(n);
        return v == env.end() ? std::wstring() : v->second;
    };
    // One answer for the whole run: DllMain and the worker both ask, and each answer reads the whole program
    static const auto known = std::make_shared<std::map<std::string, int>>();
    h.exeContains = [exe = h.exe, seen = known](const std::string& t) {
        const auto was = seen->find(t);
        return was != seen->end() ? was->second : (*seen)[t] = fileContains(exe, t);
    };
    return h;
}

// Another runner in Windows' process list, or nothing.
std::string gameBeside() {
    const HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (list == INVALID_HANDLE_VALUE) return kNoProcessList;
    std::vector<Program> all;
    PROCESSENTRY32W p{sizeof p};
    for (BOOL more = Process32FirstW(list, &p); more; more = Process32NextW(list, &p))
        all.push_back({p.th32ProcessID, p.th32ParentProcessID, p.szExeFile});
    CloseHandle(list);
    return all.empty() ? kNoProcessList : otherRunner(all, GetCurrentProcessId());
}

// What this start knows. ready and busy are guarded by lock; the thread that set busy owns the rest until it clears it.
struct Live {
    std::mutex lock;
    bool ready = false, busy = false;
    std::wstring mods, saves;
    std::string why, last;  // guarded by lock too
    Host host;
    Options opt;
    std::unique_ptr<InUse> use;  // for as long as the game runs
    Applied applied;
};

Live& live() {
    static Live* const l = new Live;  // never freed: a thread may still use it when the game closes
    return *l;
}

struct Task {
    std::function<std::string(Live&)> work;  // gives the line for status().last
    HMODULE self = nullptr;                  // our own reference on ViceHook.dll, so its code stays while the thread runs
};

std::string run(Task& task) noexcept {
    try {
        return task.work(live());
    } catch (...) {  // /EHa: also an access violation. The game carries on
        OutputDebugStringA("ViceHook: the save backup failed\n");
    }
    return {};
}

DWORD WINAPI worker(void* p) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    HMODULE self = nullptr;
    {
        const std::unique_ptr<Task> task(static_cast<Task*>(p));
        self = task->self;
        std::string last = run(*task);
        Live& l = live();
        std::lock_guard<std::mutex> hold(l.lock);
        l.last = std::move(last);
        l.busy = false;
    }
    // When the game closes first, Windows ends this thread where it stands. Every step before that leaves a folder the
    // next start knows: a copy gets its real name last, and a queued restore its record.
    if (self) FreeLibraryAndExitThread(self, 0);
    return 0;
}

// Runs work on a thread of its own. The caller has set busy. False: no thread, and busy is off again.
bool launch(std::function<std::string(Live&)> work) {
    auto task = std::make_unique<Task>();
    task->work = std::move(work);
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&worker), &task->self);
    const HMODULE self = task->self;
    if (const HANDLE t = CreateThread(nullptr, 0, worker, task.get(), 0, nullptr)) {
        task.release();
        CloseHandle(t);
        return true;
    }
    if (self) FreeLibrary(self);
    std::lock_guard<std::mutex> hold(live().lock);
    live().busy = false;
    return false;
}

std::string startUp(Live& l, bool copy) {
    const Where w = findSaves(l.host);
    {
        std::lock_guard<std::mutex> hold(l.lock);
        l.saves = w.saves;
        l.why = w.why;
        l.ready = true;
    }
    if (w.saves.empty()) {
        l.opt.log("no copy made, " + w.why);
        return {};
    }
    l.opt.log("the saves are found by " + w.why);
    if (!l.use || !l.use->alone || !same(l.use->saves, w.saves)) {  // a parent that started us may be gone by now
        l.use.reset();
        l.use = std::make_unique<InUse>(w.saves);
    }
    if (l.applied.outcome == Applied::Stuck) return l.applied.text;  // the saves are not in their place: touch nothing
    if (copy) backUp(w.saves, l.opt);
    const std::string left = l.use->alone ? finishRestore(l.mods, w.saves, l.applied, l.opt) : std::string();
    return l.applied.text + (left.empty() || l.applied.text.empty() ? "" : ". ") + left;
}

// Why no command can run now, or nothing. Sets busy when it can.
std::string begin(bool alone) {
    Live& l = live();
    std::lock_guard<std::mutex> hold(l.lock);
    if (l.busy) return "busy with the saves, try again in a moment";
    if (!l.ready || l.saves.empty()) return "the save folder is not known" + (l.why.empty() ? "" : ", " + l.why);
    if (alone && !l.use->alone) return "another game used these saves when this one started. Close it, then start this one again";
    if (alone && l.applied.outcome == Applied::Stuck) return l.applied.text;
    l.busy = true;
    return {};
}

std::string started(std::function<std::string(Live&)> work) {
    return launch(std::move(work)) ? "" : "no thread for it";
}

}  // namespace

std::wstring iniFolder(const std::wstring& ini) {
    std::string raw;
    if (readFile(ini, 1 << 20, raw)) return {};
    std::wstring text;
    if (raw.size() >= 2 && raw[0] == '\xFF' && raw[1] == '\xFE') {
        text.resize(raw.size() / 2 - 1);
        memcpy(text.data(), raw.data() + 2, text.size() * 2);
    } else if (!raw.empty()) {
        text.resize(MultiByteToWideChar(CP_ACP, 0, raw.data(), static_cast<int>(raw.size()), nullptr, 0));
        MultiByteToWideChar(CP_ACP, 0, raw.data(), static_cast<int>(raw.size()), text.data(), static_cast<int>(text.size()));
    }
    const auto trim = [](const std::wstring& s) {
        const size_t a = s.find_first_not_of(L" \t\r"), z = s.find_last_not_of(L" \t\r");
        return a == std::wstring::npos ? std::wstring() : s.substr(a, z - a + 1);
    };
    bool here = false;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(L'\n', at), text.size());
        const std::wstring line = trim(text.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line[0] == L';') continue;
        if (line[0] == L'[') {
            if (here) break;  // Windows reads the first [saves] only
            here = same(trim(line.substr(1, line.find(L']') - 1)), L"saves");
            continue;
        }
        const size_t eq = line.find(L'=');
        if (!here || eq == std::wstring::npos || !same(trim(line.substr(0, eq)), L"folder")) continue;
        std::wstring v = trim(line.substr(eq + 1));
        if (v.size() >= 2 && (v[0] == L'"' || v[0] == L'\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
        return v;
    }
    return {};
}

void applySavedRestore(const std::wstring& mods, void (*log)(const char* fmt, ...)) {
    try {
        Options opt;
        opt.log = [log](const std::string& line) { log("saves: %s", line.c_str()); };
        opt.otherGame = gameBeside;
        Live& l = live();
        const Host host = hostNow(iniFolder(mods + L"\\ViceHook.ini"));
        // Another ViceHook that starts from now on sees that these saves are in use, also when nothing is queued here
        if (const Where w = findSaves(host); !w.saves.empty()) l.use = std::make_unique<InUse>(w.saves);
        l.applied = applyRestore(mods, host, l.use, opt);
        if (!l.applied.text.empty()) opt.log(l.applied.text);
    } catch (...) {
        try {
            log("saves: the restore did not run, something failed. The next start tries again");
        } catch (...) {  // the game starts anyway
        }
    }
}

void startSaveBackup(const std::wstring& ini, void (*log)(const char* fmt, ...)) {
    try {
        const bool copy = GetPrivateProfileIntW(L"saves", L"backup", 1, ini.c_str()) != 0;
        if (!copy) log("save backup: off, backup=0 in ViceHook.ini");
        std::wstring folder(32768, L'\0');
        folder.resize(GetPrivateProfileStringW(L"saves", L"folder", L"", folder.data(), static_cast<DWORD>(folder.size()), ini.c_str()));
        Live& l = live();
        l.mods = l.opt.mods = parentOf(ini);
        l.host = hostNow(folder);
        l.opt.log = [log](const std::string& line) { log("save backup: %s", line.c_str()); };
        l.opt.localAppData = l.host.env(L"LOCALAPPDATA");
        l.opt.runner = utf8(nameOf(l.host.exe));
        {
            std::lock_guard<std::mutex> hold(l.lock);
            l.busy = true;
        }
        if (!launch([copy](Live& at) { return startUp(at, copy); })) log("save backup: no copy made, no thread for it");
    } catch (...) {
        log("save backup: no copy made, out of memory");
    }
}

Status status() {
    Live& l = live();
    std::lock_guard<std::mutex> hold(l.lock);
    Status s;
    s.saves = utf8(l.saves);
    s.last = !l.last.empty() || !l.saves.empty() ? l.last : l.why;
    if (l.busy) s.state = Status::Busy;
    else if (!l.ready || l.saves.empty()) s.state = Status::Off;
    else {
        s.queued = queuedRestore(l.mods);
        s.asks = restoreAsks(l.mods, l.opt);
        s.state = isMissing(queuedAt(l.mods)) ? Status::Idle : restoreBegun(l.mods) ? Status::Finishing : s.asks.empty() ? Status::Pending : Status::Asking;
    }
    return s;
}

std::vector<Backup> listNow() {
    Live& l = live();
    std::wstring saves;
    {
        std::lock_guard<std::mutex> hold(l.lock);
        saves = l.saves;
    }
    return saves.empty() ? std::vector<Backup>() : listBackups(saves, l.opt);
}

std::string backUpNow() {
    if (std::string why = begin(false); !why.empty()) return why;
    return started([](Live& l) -> std::string {
        switch (backUp(l.saves, l.opt)) {
            case Result::Made: return "a new copy is made";
            case Result::Same: return "nothing is new since the last copy";
            default: return "no copy made, ViceHook.log says why";
        }
    });
}

std::string restoreNext(const std::string& id) {
    if (std::string why = begin(true); !why.empty()) return why;
    return started([id](Live& l) {
        std::string why = noRestoreHere(l.host, l.mods);
        if (why.empty()) why = queueRestore(l.mods, l.saves, id, l.opt);
        if (!why.empty()) return "nothing new queued, " + why;
        const std::string half = halfWritten(l.saves);
        return "the copy " + id + " is put in at the next start" + (half.empty() ? "" : ", but not while this is so: " + half);
    });
}

std::string cancelNow() {
    if (std::string why = begin(true); !why.empty()) return why;
    return started([](Live& l) {
        const std::string why = cancelRestore(l.mods, l.opt, l.saves);
        return why.empty() ? "the restore is cancelled" + setAside(l.saves) : why;
    });
}

}  // namespace savebackup
