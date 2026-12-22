// The start-up copy of the player's saves (B69). See savebackup.h.
//
// Two rules hold everywhere in this file:
//  - Nothing in the save folder is written, renamed, deleted or linked. Its files are opened for reading with every kind
//    of sharing, read into memory and closed, so the runner can replace a version while we read it.
//  - A backup folder is deleted only by dropBackup, after its checks, one listed file at a time.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "savebackup.h"

#include <bcrypt.h>

#include <algorithm>
#include <iterator>
#include <map>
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
constexpr int kTries = 3;                           // reads of one save that keeps changing
constexpr uint64_t kMaxBytes = 128ull << 20;        // the whole set is held in memory; saves are a few MB each
constexpr size_t kMaxFiles = 20000;
constexpr int kMaxDepth = 10;
constexpr const char* kMarker = "ViceHook save backup";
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

std::string because(DWORD error) { return " (error " + std::to_string(error) + ")"; }

// ---------------------------------------------------------------------------
// victory.toml
// ---------------------------------------------------------------------------

// The [paths] data_dir line of a victory.toml. False when the file holds anything this small reader doesn't know: then
// nobody guesses. The runner's own file has one table, [paths], with strings and one list of strings.
class TomlPaths {
    const std::string& t;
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
    explicit TomlPaths(const std::string& text) : t(text) {}
    bool read(std::string& dataDir, bool& found) {
        static const std::set<std::string> known{"game_dir", "physical_pages_dir", "cache_dir", "data_dir", "test_titles"};
        std::set<std::string> seen;
        found = false;
        bool inPaths = false;
        while (skipBlank(true)) {
            if (t[p] == '[') {
                if (inPaths || t.compare(p, 7, "[paths]") != 0) return false;
                inPaths = true, p += 7;
            } else {
                const size_t from = p;
                while (p < t.size() && (isalnum(static_cast<unsigned char>(t[p])) || t[p] == '_')) p++;
                const std::string key = t.substr(from, p - from);
                if (!inPaths || !known.count(key) || !seen.insert(key).second) return false;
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

// One rule for each runner, checked against its source on 2026-12-22. Every runner reads an empty variable as not set.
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
    CharLowerBuffW(exe.data(), static_cast<DWORD>(exe.size()));
    const std::wstring beside = parentOf(host.exe);

    if (exe == L"larp.exe" || exe == L"vodka.exe") {
        if (const auto v = env(L"LARP_DATA_DIR"); !v.empty()) return at(v, "LARP_DATA_DIR");
    }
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

std::string recordText(const std::wstring& name, const std::wstring& source, const std::string& runner, const Record& r) {
    std::string t = "{\n  \"made_by\": \"" + std::string(kMarker) + "\",\n  \"version\": 1,\n  \"name\": " + quoted(name) +
                    ",\n  \"source\": " + quoted(source) + ",\n  \"runner\": " + quoted(wide(runner)) + ",\n  \"files\": [";
    const char* comma = "\n";
    for (const auto& [path, f] : r.files) {
        t += comma + ("    {\"path\": " + quoted(path) + ", \"size\": " + std::to_string(f.first) + ", \"sha256\": \"" +
                      f.second + "\"}");
        comma = ",\n";
    }
    return t + "\n  ]\n}\n";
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

// Reads dir\backup.json. Gives why it is not the record of a backup we made there from source, or nothing.
std::string readRecord(const std::wstring& dir, const std::wstring& source, Record& out) {
    std::string text;
    if (const DWORD e = readFile(dir + L"\\" + kRecord, 16 << 20, text)) return "no backup.json it can read" + because(e);
    minijson::Json j;
    if (!minijson::Parser(text.data(), text.size()).value(j) || j.kind != minijson::Json::Obj) return "its backup.json is broken";
    if (j["made_by"].str != kMarker) return "its backup.json is not ViceHook's";
    if (wide(j["name"].str) != nameOf(dir)) return "its backup.json names another folder";
    if (!same(wide(j["source"].str), source)) return "its backup.json names another save folder";
    if (j["files"].kind != minijson::Json::Arr || j["files"].arr.empty()) return "its backup.json lists no files";
    for (const auto& f : j["files"].arr) {
        const std::wstring path = wide(f["path"].str);
        if (!plainPath(path) || f["size"].kind != minijson::Json::Num || f["size"].num < 0 || f["sha256"].str.size() != 64)
            return "its backup.json lists a file wrong";
        out.files[path] = {static_cast<uint64_t>(f["size"].num), f["sha256"].str};
    }
    return {};
}

// A folder's name exactly as backUp makes them, yyyymmdd-hhmmss.
bool isStamp(const std::wstring& n) {
    if (n.size() != 15 || n[8] != L'-') return false;
    for (size_t i = 0; i < n.size(); i++)
        if (i != 8 && (n[i] < L'0' || n[i] > L'9')) return false;
    return true;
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

bool removeHeld(HANDLE h) {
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
    Handle h = holdFolder(rel.empty() ? dir : dir + L"\\" + rel, DELETE | FILE_LIST_DIRECTORY);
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

// Checks 1 to 4 of the design, then deletes. own is our <8 hex> folder, which the caller holds. The order: the listed
// files by name, the emptied folders, backup.json, the backup's own folder. So a delete that stops halfway leaves a
// folder the next start knows. Gives why the backup stays, or nothing.
std::string dropBackup(const std::wstring& own, const std::wstring& name, const std::wstring& source) {
    if (!isStamp(name)) return "its name is not one of ours";  // 1: a plain name, so directly inside own
    const std::wstring dir = own + L"\\" + name;
    Held tree;
    if (std::string why = holdTree(dir, {}, 0, tree); !why.empty()) return why;  // 2: real folders all the way down
    Record record;
    if (std::string why = readRecord(dir, source, record); !why.empty()) return why;  // 3: ours, this name, this source
    std::set<std::wstring> folders{L""};
    for (const auto& [path, f] : record.files)
        for (std::wstring up = parentOf(path); !up.empty(); up = parentOf(up)) folders.insert(up);
    for (const auto& [path, size] : tree.files) {  // 4: nothing in it that the record doesn't list
        if (path == kRecord) continue;
        const auto f = record.files.find(path);
        if (f == record.files.end()) return "it holds a file its backup.json does not list: " + utf8(path);
        if (f->second.first != size) return "a file in it was changed: " + utf8(path);
    }
    for (const std::wstring& path : tree.paths)
        if (!folders.count(path)) return "it holds a folder its backup.json does not list: " + utf8(path);

    const auto dropFile = [&](const std::wstring& path) {
        const Handle f(CreateFileW(longPath(dir + L"\\" + path).c_str(), DELETE | FILE_READ_ATTRIBUTES, kShareAll, nullptr,
                                   OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
        FILE_ATTRIBUTE_TAG_INFO info{};
        return f && GetFileInformationByHandleEx(f.h, FileAttributeTagInfo, &info, sizeof info) &&
               !(info.FileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) && removeHeld(f.h);
    };
    for (const auto& [path, size] : tree.files)
        if (path != kRecord && !dropFile(path)) return "can't delete " + utf8(path) + because(GetLastError());
    for (size_t i = tree.folders.size(); --i > 0;) {  // the deepest first; Windows refuses one that isn't empty
        if (!removeHeld(tree.folders[i].h)) return "can't delete " + utf8(tree.paths[i]) + because(GetLastError());
        tree.folders[i].close();
    }
    if (!dropFile(kRecord)) return "can't delete backup.json" + because(GetLastError());
    if (!removeHeld(tree.folders[0].h)) return "can't delete its folder" + because(GetLastError());
    return {};
}

// Keeps the backup just made and the newest others, 10 in all. A name later than justMade is from a clock that was wrong,
// so those count as the oldest. Runs only after a new backup is whole.
void prune(const std::wstring& own, const std::wstring& justMade, const std::wstring& source, const Options& opt) {
    std::vector<Item> items;
    if (const DWORD e = listFolder(own, items)) return opt.log("old copies not looked at, can't list them" + because(e));
    std::vector<std::wstring> ours;
    for (const Item& i : items) {
        if (i.name == justMade) continue;
        Record r;
        std::string why;
        if (!isStamp(i.name)) why = "its name is not one of ours";
        else if (!i.folder() || i.reparse) why = "it is a link or a file";
        else why = readRecord(own + L"\\" + i.name, source, r);
        if (why.empty()) ours.push_back(i.name);
        else opt.log("left " + utf8(i.name) + " alone: " + why);
    }
    std::sort(ours.begin(), ours.end(), [&](const std::wstring& a, const std::wstring& b) {  // the ones to keep first
        const bool aheadA = a > justMade, aheadB = b > justMade;
        return aheadA != aheadB ? aheadB : a > b;
    });
    for (size_t i = kKeep - 1; i < ours.size(); i++) {
        const std::string why = dropBackup(own, ours[i], source);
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
        return true;
    }
    void folder(const std::wstring& rel) {
        if (rel.empty()) return;
        const std::wstring path = dir + L"\\" + rel;
        if (std::find(folders.begin(), folders.end(), path) != folders.end()) return;
        folder(parentOf(rel));
        if (!CreateDirectoryW(longPath(path).c_str(), nullptr)) throw Stop("can't make a folder" + because(GetLastError()));
        folders.push_back(path);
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

Result backUpOrStop(const std::wstring& saves, const Options& opt) {
    const ULONGLONG began = GetTickCount64();
    if (isMissing(saves)) {
        opt.log("no saves yet at " + utf8(saves) + ", nothing to copy");
        return Result::None;
    }
    const std::wstring local = fullPath(opt.localAppData, {});
    if (local.empty() || !isFolder(local)) throw Stop("LOCALAPPDATA is not a folder");
    std::wstring lower = saves;
    CharLowerBuffW(lower.data(), static_cast<DWORD>(lower.size()));
    const std::wstring base = local + L"\\ViceHook\\save-backups";
    const std::wstring own = base + L"\\" + wide(sha256(utf8(lower)).substr(0, 8));
    if (inside(own, saves) || inside(saves, local + L"\\ViceHook")) throw Stop("the saves and the copies share a folder");

    uint64_t bytes = 0;
    std::vector<Saved> files = readSaves(saves, opt, bytes);
    if (files.empty()) {
        opt.log("no saves yet at " + utf8(saves) + ", nothing to copy");
        return Result::None;
    }
    Record record;
    std::set<std::wstring> containers;
    for (Saved& f : files) {
        f.hash = sha256(f.data);
        f.path = L"saves\\" + f.path;
        record.files[f.path] = {f.data.size(), f.hash};
        size_t cut = 0;
        for (int i = 0; i < 4 && cut != std::wstring::npos; i++) cut = f.path.find(L'\\', cut + 1);
        containers.insert(f.path.substr(0, cut));
    }
    const std::string what = counted(containers.size(), "save") + ", " + counted(files.size(), "file") + ", " +
                             std::to_string(bytes) + " bytes";
    const auto took = [&] { return std::to_string(GetTickCount64() - began) + " ms"; };

    // Our own folders, held for the rest of this function so that none of them can become a link
    std::vector<Handle> hold;
    for (const std::wstring& dir : {local + L"\\ViceHook", base, own}) {
        if (!CreateDirectoryW(longPath(dir).c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
            throw Stop("can't make " + utf8(dir) + because(GetLastError()));
        hold.push_back(holdFolder(dir, FILE_LIST_DIRECTORY));
        if (!hold.back()) throw Stop("not a real folder, or in use: " + utf8(dir));
    }

    SYSTEMTIME now{};
    if (opt.now) now = opt.now();
    else GetLocalTime(&now);
    const std::wstring name = stampOf(now);

    Record before;
    std::wstring newest, ahead;
    const bool whole = newestWhole(own, saves, name, newest, before, ahead);
    if (!ahead.empty())  // the clock was ahead once, or was set back
        opt.log("the copy " + utf8(ahead) + " is ahead of this PC's clock, " + utf8(name) +
                ", and counts as an old one until then");
    if (whole && before.files == record.files) {
        opt.log("complete, nothing new since " + utf8(newest) + ": " + what + " in " + took() + ", from " + utf8(saves));
        return Result::Same;
    }

    ULARGE_INTEGER room{};
    if (opt.freeBytes) room.QuadPart = opt.freeBytes(own);
    else if (!GetDiskFreeSpaceExW(longPath(own).c_str(), &room, nullptr, nullptr)) throw Stop("can't tell the free space");
    if (room.QuadPart / 3 < bytes)
        throw Stop("not enough free space for " + std::to_string(bytes) + " bytes, it wants three times that");

    if (!isMissing(own + L"\\" + name)) throw Stop("a copy from this second is there already");
    Partial partial(own + L"\\" + name + L".partial", opt);
    if (!partial.make()) throw Stop("another copy from this second is being made");
    for (const Saved& f : files) partial.file(f.path, f.data, f.hash);
    const std::string text = recordText(name, saves, opt.runner, record);
    partial.file(kRecord, text, sha256(text));
    if (opt.beforeRename) opt.beforeRename(own + L"\\" + name + L".partial");
    for (int tries = 0;; tries++) {  // a virus scanner can still have a file of it open
        if (MoveFileExW(longPath(own + L"\\" + name + L".partial").c_str(), longPath(own + L"\\" + name).c_str(), 0)) break;
        if (tries >= 10) throw Stop("can't name the finished copy" + because(GetLastError()));
        Sleep(opt.retryMs);
    }
    partial.done();
    opt.log("complete: " + what + " in " + took() + ", from " + utf8(saves) + " to " + utf8(own + L"\\" + name));
    prune(own, name, saves, opt);
    return Result::Made;
}

}  // namespace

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

struct Job {
    Host host;
    Options opt;
    HMODULE self = nullptr;  // our own reference on ViceHook.dll, so its code stays while the thread runs
};

void run(Job& job) noexcept {
    try {
        const Where w = findSaves(job.host);
        if (w.saves.empty()) return job.opt.log("no copy made, " + w.why);
        job.opt.log("the saves are found by " + w.why);
        backUp(w.saves, job.opt);
    } catch (...) {  // /EHa: also an access violation. The game carries on without a backup
        OutputDebugStringA("ViceHook: the save backup failed\n");
    }
}

DWORD WINAPI worker(void* p) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    HMODULE self = nullptr;
    {
        const std::unique_ptr<Job> job(static_cast<Job*>(p));
        self = job->self;
        run(*job);
    }
    // When the game closes first, Windows ends this thread where it stands. That leaves a .partial folder, never one that
    // looks finished: the name without .partial comes last.
    if (self) FreeLibraryAndExitThread(self, 0);
    return 0;
}

std::wstring environment(const wchar_t* name) {
    std::wstring v(32768, L'\0');
    v.resize(std::min<DWORD>(GetEnvironmentVariableW(name, v.data(), static_cast<DWORD>(v.size())), 32767));
    return v;
}

}  // namespace

void startSaveBackup(const std::wstring& ini, void (*log)(const char* fmt, ...)) {
    try {
        if (!GetPrivateProfileIntW(L"saves", L"backup", 1, ini.c_str())) return log("save backup: off, backup=0 in ViceHook.ini");
        auto job = std::make_unique<Job>();
        job->opt.log = [log](const std::string& line) { log("save backup: %s", line.c_str()); };
        std::wstring text(32768, L'\0');
        text.resize(GetPrivateProfileStringW(L"saves", L"folder", L"", text.data(), static_cast<DWORD>(text.size()), ini.c_str()));
        job->host.folder = text;
        text.assign(32768, L'\0');
        text.resize(GetModuleFileNameW(nullptr, text.data(), static_cast<DWORD>(text.size())));
        job->host.exe = text;
        // The runner's own environment and folder, read now: the game may change its folder later
        std::map<std::wstring, std::wstring> env;
        for (const wchar_t* n : {L"LOCALAPPDATA", L"APPDATA", L"LARP_DATA_DIR", L"DARNER_DATA_DIR", L"DARNER_HOME",
                                 L"KELVAROQ_DATA_DIR", L"VICTORY_DATA_DIR", L"VICTORY_CONFIG", L"VICTORY_HOME"})
            env[n] = environment(n);
        text.assign(32768, L'\0');
        text.resize(std::min<DWORD>(GetCurrentDirectoryW(static_cast<DWORD>(text.size()), text.data()), 32767));
        job->host.cwd = text;
        job->opt.localAppData = env[L"LOCALAPPDATA"];
        job->opt.runner = utf8(nameOf(job->host.exe));
        job->host.env = [env](const wchar_t* n) {
            const auto v = env.find(n);
            return v == env.end() ? std::wstring() : v->second;
        };
        job->host.exeContains = [exe = job->host.exe](const std::string& t) { return fileContains(exe, t); };
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&worker), &job->self);
        const HMODULE self = job->self;
        if (const HANDLE t = CreateThread(nullptr, 0, worker, job.get(), 0, nullptr)) {
            job.release();
            CloseHandle(t);
        } else {
            if (self) FreeLibrary(self);
            log("save backup: no copy made, no thread for it");
        }
    } catch (...) {
        log("save backup: no copy made, out of memory");
    }
}

}  // namespace savebackup
