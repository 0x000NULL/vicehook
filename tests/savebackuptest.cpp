// savebackuptest: the start-up copy of the saves (src/savebackup.cpp), on made-up folders in %TEMP%. The environment, the
// save folder and LOCALAPPDATA are all handed in, so it never looks at this PC's saves or its real ViceHook folder.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../src/savebackup.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace savebackup;

static int fails = 0, checks = 0;
static std::string g_case;
static void check(bool ok, const std::string& what) {
    checks++;
    if (!ok) fails++, printf("FAIL %s: %s\n", g_case.c_str(), what.c_str());
}

static fs::path g_root;  // the \\?\ form, so long paths work here too
static int g_n = 0;

static std::string narrow(const std::wstring& w) {
    std::string s;
    for (const wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
    return s;
}
static fs::path lng(const std::wstring& p) { return p.rfind(L"\\\\?\\", 0) == 0 ? p : L"\\\\?\\" + p; }
static void put(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
static std::string get(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
static bool junction(const fs::path& link, const fs::path& to) {
    const auto plain = [](const fs::path& p) { return p.wstring().substr(4); };
    return _wsystem((L"mklink /J \"" + plain(link) + L"\" \"" + plain(to) + L"\" >nul").c_str()) == 0;
}
static bool hasIn(const std::vector<std::string>& log, const std::string& s) {
    for (const auto& l : log)
        if (l.find(s) != std::string::npos) return true;
    return false;
}
// Everything under p: names, times and contents
static std::map<std::wstring, std::string> picture(const fs::path& p) {
    std::map<std::wstring, std::string> m;
    for (const auto& e : fs::recursive_directory_iterator(p))
        // The time from the file itself: a folder's listing can show an old one until somebody opens the file
        m[e.path().wstring()] = std::to_string(fs::last_write_time(e.path()).time_since_epoch().count()) + (e.is_directory() ? "" : get(e.path()));
    return m;
}

static const std::wstring kIds = L"0009000000000001\\00000000-0000-0000-0000-00007952987a\\";
static const std::wstring kPlayer = kIds + L"Player~333dc56ddffd8ea0";
static const std::wstring kAuto = kIds + L"SARC0015~f3ad35e1a05a7da0";

// One made-up PC: a save folder with two saves, and a LOCALAPPDATA
struct Pc {
    fs::path base, saves, local;
    Options opt;
    std::vector<std::string> log;
    int second = 0;
    explicit Pc(const char* name) {
        g_case = name;
        base = g_root / std::to_wstring(++g_n);
        saves = base / L"data\\7952987A\\saves";
        local = base / L"local";
        fs::create_directories(local);
        save(kPlayer, 1, "player one");
        save(kAuto, 7, "auto seven");
        opt.localAppData = local.wstring().substr(4);
        opt.runner = "larp.exe";
        opt.log = [this](const std::string& s) { log.push_back(s); };
        opt.now = [this] {
            SYSTEMTIME t{2026, 12, 0, 22, 10, static_cast<WORD>(second / 60), static_cast<WORD>(second % 60), 0};
            second++;
            return t;
        };
        opt.onlineWaitMs = 30;
        opt.retryMs = 1;
    }
    Pc(const Pc&) = delete;
    void save(const std::wstring& name, int v, const std::string& text) {
        const fs::path d = saves / name / (L"v" + std::to_wstring(v));
        put(d / L"0", text + " zero");
        put(d / L"1", text + " one");
        put(d / L"manifest", text + " manifest");
    }
    std::wstring root() const { return saves.wstring().substr(4); }
    Result run() {
        log.clear();
        return backUp(root(), opt);
    }
    fs::path own() const {  // our <8 hex> folder
        const fs::path all = local / L"ViceHook\\save-backups";
        if (fs::exists(all))
            for (const auto& e : fs::directory_iterator(all)) return e.path();
        return {};
    }
    std::set<std::wstring> copies() const {
        std::set<std::wstring> s;
        const fs::path o = own();
        if (!o.empty())
            for (const auto& e : fs::directory_iterator(o)) s.insert(e.path().filename().wstring());
        return s;
    }
    void change() { put(saves / kPlayer / L"v1\\0", "change " + std::to_string(second)); }
    bool next() { return change(), run() == Result::Made; }
    // The run made nothing, said why, and left nothing behind
    void none(const std::string& why) {
        check(run() == Result::None, "a copy was made");
        check(hasIn(log, why), "the log lacks: " + why + (log.empty() ? "" : ", it has: " + log.back()));
        check(copies().empty(), "something was left behind");
    }
};

// ---------------------------------------------------------------------------
static void rules() {
    g_case = "folder rules";
    const fs::path base = g_root / L"rules";
    const std::wstring b = base.wstring().substr(4);
    fs::create_directories(base / L"cwd");
    fs::create_directories(base / L"bin");
    std::map<std::wstring, std::wstring> env;
    int contains = 0;
    std::wstring folder;
    const auto find = [&](const wchar_t* exe) {
        Host h;
        h.exe = b + L"\\bin\\" + exe;
        h.cwd = b + L"\\cwd";
        h.folder = folder;
        h.env = [&](const wchar_t* n) { return env.count(n) ? env[n] : std::wstring(); };
        h.exeContains = [&](const std::string&) { return contains; };
        return findSaves(h);
    };
    const auto is = [&](const wchar_t* exe, const std::wstring& data, const char* what) {
        const Where w = find(exe);
        check(w.saves == data + L"\\7952987A\\saves", std::string(what) + ": " + narrow(w.saves) + " / " + w.why);
    };
    const auto isNone = [&](const wchar_t* exe, const char* what) {
        const Where w = find(exe);
        check(w.saves.empty() && !w.why.empty(), std::string(what) + ": " + narrow(w.saves));
    };
    const std::wstring local = b + L"\\local";
    const auto reset = [&] { env = {{L"LOCALAPPDATA", local}, {L"APPDATA", b + L"\\roaming"}}, contains = 0, folder.clear(); };

    struct Row { const wchar_t *exe, *var, *home; };
    for (const Row& r : {Row{L"larp.exe", L"LARP_DATA_DIR", L"larp"}, Row{L"VODKA.exe", L"LARP_DATA_DIR", L"larp"},
                         Row{L"darner.exe", L"DARNER_DATA_DIR", L"darner"},
                         Row{L"kelvaroq-engine.exe", L"KELVAROQ_DATA_DIR", L"kelvaroq"},
                         Row{L"victory.exe", L"VICTORY_DATA_DIR", L"victory"}}) {
        const std::string n = narrow(r.exe);
        reset();
        is(r.exe, local + L"\\" + r.home + L"\\data", (n + " with nothing set").c_str());
        env[r.var] = L"";
        is(r.exe, local + L"\\" + r.home + L"\\data", (n + " with an empty variable").c_str());
        env[r.var] = L"D:/my data/";
        is(r.exe, L"D:\\my data", (n + " with its variable").c_str());
        env[r.var] = L"rel";
        is(r.exe, b + L"\\cwd\\rel", (n + " with a relative variable").c_str());
        env[r.var] = L"D:rel";
        isNone(r.exe, (n + " with a path half told").c_str());
        reset();
        env.erase(L"LOCALAPPDATA");
        isNone(r.exe, (n + " without LOCALAPPDATA").c_str());
        env[L"LOCALAPPDATA"] = L"rel";
        isNone(r.exe, (n + " with a relative LOCALAPPDATA").c_str());
    }
    reset();
    env[L"DARNER_HOME"] = L"D:\\darner";
    isNone(L"darner.exe", "only DARNER_HOME");
    env[L"DARNER_DATA_DIR"] = L"D:\\d";
    is(L"darner.exe", L"D:\\d", "DARNER_HOME and DARNER_DATA_DIR");

    // GIMZZY's larp.exe
    reset();
    contains = 1;
    is(L"larp.exe", local + L"\\larp\\data", "GIMZZY without its folder");
    fs::create_directories(base / L"roaming\\GimzzyLarp\\data");
    is(L"larp.exe", b + L"\\roaming\\GimzzyLarp\\data", "GIMZZY with its folder");
    contains = 0;
    is(L"larp.exe", local + L"\\larp\\data", "larp beside GIMZZY's folder");
    contains = -1;
    isNone(L"larp.exe", "a larp.exe that can't be read");

    // VODKA's data beside it
    reset();
    fs::create_directories(base / L"bin\\data");
    is(L"vodka.exe", b + L"\\bin\\data", "data beside vodka.exe");
    put(base / L".larp-root", "");
    isNone(L"vodka.exe", "vodka.exe in a source tree");
    fs::remove(base / L".larp-root");
    fs::remove(base / L"bin\\data");
    put(base / L"bin\\data", "a file");
    isNone(L"vodka.exe", "a file named data beside vodka.exe");
    fs::remove(base / L"bin\\data");

    // VIctory and foxhound
    reset();
    env[L"VICTORY_HOME"] = L"D:\\home";
    contains = 1;
    is(L"victory.exe", L"D:\\home\\data", "VICTORY_HOME");
    contains = 0;
    is(L"victory.exe", local + L"\\victory\\data", "foxhound with VICTORY_HOME");
    check(find(L"victory.exe").why.find("D:\\home") != std::string::npos, "foxhound's line names the home it ignores");
    contains = -1;
    isNone(L"victory.exe", "a victory.exe that can't be read");
    contains = 1;
    const fs::path toml = base / L"cwd\\victory.toml";
    put(toml, "# mine\r\n[paths]\r\ngame_dir = \"D:\\\\game\"\r\ndata_dir = 'D:\\toml' # here\r\ntest_titles = [\"a\", \"b\",]\r\n");
    is(L"victory.exe", L"D:\\toml", "victory.toml with data_dir");
    put(toml, "[paths]\ngame_dir = \"D:/game\"\n");
    is(L"victory.exe", L"D:\\home\\data", "victory.toml without data_dir");
    for (const char* bad : {"[paths]\ndata_dir = D:\\x\n", "[paths]\ndata_dir = \"D:\\x\"\n", "[paths]\ndata_dir = \"\"\n",
                            "[paths]\ndata_dir = \"D:/a\"\ndata_dir = \"D:/b\"\n", "paths.data_dir = \"D:/a\"\n",
                            "[paths]\ndata_dir = \"\"\"D:/a\"\"\"\n", "[other]\ndata_dir = \"D:/a\"\n",
                            "[paths]\ndata_dir = \"D:/a", "[paths]\ndata_dir ="}) {
        put(toml, bad);
        isNone(L"victory.exe", (std::string("victory.toml: ") + bad).c_str());
    }
    put(toml, "[paths]\ndata_dir = \"D:/a\"\n");
    const HANDLE lock = CreateFileW(toml.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    isNone(L"victory.exe", "a victory.toml that is locked");
    CloseHandle(lock);
    env[L"VICTORY_DATA_DIR"] = L"D:\\var";
    is(L"victory.exe", L"D:\\var", "VICTORY_DATA_DIR goes before victory.toml");
    env.erase(L"VICTORY_DATA_DIR");
    env[L"VICTORY_CONFIG"] = b + L"\\none.toml";
    isNone(L"victory.exe", "VICTORY_CONFIG names no file");
    put(base / L"my.toml", "[paths]\ndata_dir = \"D:/mine\"\n");
    env[L"VICTORY_CONFIG"] = b + L"\\my.toml";
    is(L"victory.exe", L"D:\\mine", "VICTORY_CONFIG");

    // Others, and the player's own word
    reset();
    isNone(L"other.exe", "a runner nobody knows");
    folder = L"E:\\runner\\data\\";
    is(L"other.exe", L"E:\\runner\\data", "folder= for a runner nobody knows");
    env[L"LARP_DATA_DIR"] = L"D:\\x";
    is(L"larp.exe", L"E:\\runner\\data", "folder= goes before the rules");
    folder = L"E:\\runner\\data\\7952987a\\Saves";
    check(find(L"other.exe").saves == folder, "folder= may be the save folder itself");
    folder = L"data";
    isNone(L"other.exe", "a relative folder=");
}

// ---------------------------------------------------------------------------
static void copying() {
    {
        Pc pc("a plain copy");
        put(pc.saves / kPlayer / L"v2.new\\0", "half");
        put(pc.saves / (kIds + L"SARC0001~f3a9b5e1a0576e49.gone") / L"v1\\0", "gone");
        put(pc.saves / L"desktop.ini", "stray");
        put(pc.saves / kAuto / L"v7\\blobs\\deep", "blob");
        const auto before = picture(pc.saves);
        check(pc.run() == Result::Made, "no copy: " + (pc.log.empty() ? "" : pc.log.back()));
        check(picture(pc.saves) == before, "the save folder changed");
        check(pc.copies() == std::set<std::wstring>{L"20261222-100000"}, "one folder with the time as its name");
        const fs::path c = pc.own() / L"20261222-100000";
        check(pc.own().filename().wstring().size() == 8, "8 hex");
        check(get(c / L"saves" / kPlayer / L"v1\\manifest") == "player one manifest", "the player's file");
        check(get(c / L"saves" / kAuto / L"v7\\blobs\\deep") == "blob", "a file one deeper");
        size_t files = 0;
        for (const auto& e : fs::recursive_directory_iterator(c)) files += e.is_regular_file();
        check(files == 8, "7 files and backup.json, not the .new, .gone or stray ones: " + std::to_string(files));
        check(hasIn(pc.log, "complete: 2 saves, 7 files, ") && hasIn(pc.log, " ms, from " + narrow(pc.root()) + " to "),
              "the line with counts, time and root");
        check(hasIn(pc.log, "left out desktop.ini"), "the stray file is named");
        check(pc.run() == Result::Same && pc.copies().size() == 1, "the same saves make no second copy");
        check(hasIn(pc.log, "complete, nothing new since 20261222-100000"), "it says so");
        // A copy with a hole in it is not a reason to skip
        fs::remove(c / L"saves" / kPlayer / L"v1\\0");
        check(pc.run() == Result::Made && pc.copies().size() == 2, "a new copy when the newest lost a file");
    }
    {
        Pc pc("no saves");
        fs::remove_all(pc.saves / L"0009000000000001");
        pc.none("no saves yet");
        fs::remove_all(pc.saves);
        pc.none("no saves yet");
        check(!fs::exists(pc.local / L"ViceHook"), "no folder made for nothing");
    }
    {
        Pc pc("the runner saves while we read");
        // What a runner does: the new version under .new, a rename, then the old version goes. We have a file of the old
        // one open at that moment, and nothing of it may fail.
        bool did = false;
        std::error_code e1, e2;
        pc.opt.whileOpen = [&](const std::wstring& p) {
            if (did || p.find(L"Player~") == std::wstring::npos || p.back() != L'1') return;
            did = true;
            const fs::path d = pc.saves / kPlayer;
            put(d / L"v2.new\\0", "two zero");
            put(d / L"v2.new\\manifest", "two manifest");
            fs::rename(d / L"v2.new", d / L"v2", e1);
            fs::remove_all(d / L"v1", e2);
        };
        check(pc.run() == Result::Made, "no copy");
        check(did && !e1 && !e2, "the runner could not finish its save");
        check(!fs::exists(pc.saves / kPlayer / L"v1"), "the old version is still there");
        const fs::path c = pc.own() / L"20261222-100000\\saves" / kPlayer;
        check(!fs::exists(c / L"v1") && get(c / L"v2\\0") == "two zero" && get(c / L"v2\\manifest") == "two manifest",
              "the copy is not the new version");
    }
    {
        Pc pc("a file changes after it was read");
        bool did = false;
        pc.opt.whileOpen = [&](const std::wstring& p) {
            if (did || p.find(L"Player~") == std::wstring::npos || p.back() != L'1') return;
            did = true;
            put(pc.saves / kPlayer / L"v1\\0", "newer zero, longer");
        };
        check(pc.run() == Result::Made && did, "no copy");
        check(get(pc.own() / L"20261222-100000\\saves" / kPlayer / L"v1\\0") == "newer zero, longer", "half old, half new");
    }
    {
        Pc pc("a save that never rests");
        int n = 0;
        pc.opt.whileOpen = [&](const std::wstring& p) {
            if (p.find(L"Player~") != std::wstring::npos && p.back() == L'1')
                put(pc.saves / kPlayer / L"v1\\0", std::string(++n, 'x'));
        };
        pc.none("stayed busy for 3 tries");
        check(n == 3, "3 tries: " + std::to_string(n));
    }
    {
        Pc pc("a save that goes away");
        pc.opt.whileOpen = [&](const std::wstring& p) {
            if (p.find(L"SARC0015") != std::wstring::npos) fs::remove_all(pc.saves / kAuto);
        };
        check(pc.run() == Result::Made && hasIn(pc.log, "complete: 1 save, 3 files"), "the other save is not copied");
    }
    {
        Pc pc("a locked file");
        const HANDLE h = CreateFileW((pc.saves / kPlayer / L"v1\\0").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        pc.none("(error 32)");
        CloseHandle(h);
        check(pc.run() == Result::Made, "no copy once it is free");
    }
    {
        Pc pc("a link inside the saves");
        put(pc.base / L"elsewhere\\0", "not a save");
        check(junction(pc.saves / kPlayer / L"v9", pc.base / L"elsewhere"), "mklink failed");
        pc.none("a link inside the save folder");
        RemoveDirectoryW((pc.saves / kPlayer / L"v9").c_str());
        check(junction(pc.saves / kIds / L"SARC0002~0000000000000000", pc.base / L"elsewhere"), "mklink failed");
        pc.none("a link inside the save folder");
        RemoveDirectoryW((pc.saves / kIds / L"SARC0002~0000000000000000").c_str());
    }
    {
        Pc pc("a save that is online only");
        const fs::path f = pc.saves / kPlayer / L"v1\\0";
        SetFileAttributesW(f.c_str(), FILE_ATTRIBUTE_OFFLINE);
        bool opened = false;
        pc.opt.whileOpen = [&](const std::wstring& p) { opened |= p.find(L"Player~") != std::wstring::npos; };
        pc.none("online only");
        check(!opened, "it was opened, which would download it");
        SetFileAttributesW(f.c_str(), FILE_ATTRIBUTE_NORMAL);
    }
    {
        Pc pc("a full disk");
        pc.opt.freeBytes = [](const std::wstring&) { return 100ull; };
        pc.none("not enough free space");
        pc.opt.freeBytes = nullptr;
        int n = 0;
        pc.opt.write = [&](HANDLE h, const void* d, DWORD size) {
            DWORD put = 0;
            if (++n == 4) return SetLastError(ERROR_DISK_FULL), false;
            return WriteFile(h, d, size, &put, nullptr) && put == size;
        };
        pc.none("can't write the copy (error 112)");
        pc.opt.write = [&](HANDLE h, const void* d, DWORD size) {  // a disk that says yes and writes something else
            DWORD put = 0;
            std::string s(static_cast<const char*>(d), size);
            s[0] ^= 1;
            return WriteFile(h, s.data(), size, &put, nullptr) != 0;
        };
        pc.none("the copy reads back wrong");
    }
    {
        Pc pc("saves over 128 MB");
        const fs::path big = pc.saves / kPlayer / L"v1\\2";
        put(big, "");
        fs::resize_file(big, 129ull << 20);
        pc.none("the saves are over 128 MB");
        fs::remove(big);
        check(pc.run() == Result::Made, "no copy once they are smaller");
    }
    {
        Pc pc("long paths");
        const std::wstring deep = kPlayer + L"\\v1\\" + std::wstring(120, L'a') + L"\\" + std::wstring(120, L'b');
        put(pc.saves / deep, "deep");
        check(pc.run() == Result::Made, "no copy");
        const fs::path c = pc.own() / L"20261222-100000\\saves" / deep;
        check(c.wstring().size() > 300 && get(c) == "deep", "the long one is not there");
    }
}

// ---------------------------------------------------------------------------
static void ownFolder() {
    {
        Pc pc("our folder is a link");
        fs::create_directories(pc.base / L"elsewhere");
        fs::create_directories(pc.local / L"ViceHook");
        const fs::path all = pc.local / L"ViceHook\\save-backups";
        check(junction(all, pc.base / L"elsewhere"), "mklink failed");
        check(pc.run() == Result::None && hasIn(pc.log, "not a real folder"), "save-backups as a link was used");
        check(fs::is_empty(pc.base / L"elsewhere"), "something went through the link");
        RemoveDirectoryW(all.c_str());
        check(pc.run() == Result::Made, "no copy");
        const fs::path own = pc.own();
        fs::rename(own, pc.base / L"moved");
        check(junction(own, pc.base / L"moved"), "mklink failed");
        pc.change();
        check(pc.run() == Result::None && hasIn(pc.log, "not a real folder"), "8 hex as a link was used");
        RemoveDirectoryW(own.c_str());
    }
    {
        Pc pc("the saves and the copies share a folder");
        pc.opt.localAppData = pc.root();
        const auto before = picture(pc.saves);
        check(pc.run() == Result::None && hasIn(pc.log, "share a folder"), "a copy was made in the save folder");
        check(picture(pc.saves) == before, "the save folder changed");
    }
    {
        Pc pc("two in one second");
        check(pc.run() == Result::Made, "no copy");
        const auto first = picture(pc.own());
        pc.second = 0;
        pc.change();
        check(pc.run() == Result::None && hasIn(pc.log, "from this second"), "it wrote over a copy");
        check(picture(pc.own()) == first, "the first copy changed");
        put(pc.own() / L"20261222-100001.partial\\mine", "someone's");
        check(pc.run() == Result::None && get(pc.own() / L"20261222-100001.partial\\mine") == "someone's",
              "a .partial folder it didn't make was touched");
    }
    {
        Pc pc("the name comes last");
        bool seen = false;
        pc.opt.beforeRename = [&](const std::wstring& p) {
            seen = fs::exists(lng(p) / L"backup.json") && pc.copies() == std::set<std::wstring>{L"20261222-100000.partial"};
        };
        check(pc.run() == Result::Made && seen, "it had its final name before it was whole");
    }
}

// ---------------------------------------------------------------------------
static void pruning() {
    {
        Pc pc("12 copies");
        bool all = true;
        for (int i = 0; i < 12; i++) all &= pc.next();
        const auto left = pc.copies();
        check(all && left.size() == 10, "10 stay: " + std::to_string(left.size()));
        check(!left.count(L"20261222-100000") && !left.count(L"20261222-100001") && left.count(L"20261222-100002") &&
                  left.count(L"20261222-100011"), "the oldest two go");
        check(hasIn(pc.log, "deleted the old copy 20261222-100001"), "the log names what went");
        const auto before = picture(pc.saves);
        pc.opt.now = [] { return SYSTEMTIME{2026, 12, 0, 21, 9, 0, 0, 0}; };
        put(pc.saves / kPlayer / L"v1\\0", "clock");
        check(pc.run() == Result::Made, "no copy");
        const auto back = pc.copies();
        check(back.size() == 10 && back.count(L"20261221-090000") && !back.count(L"20261222-100002"),
              "with the clock set back the new copy went, not the oldest");
        check(before.size() == picture(pc.saves).size(), "the save folder changed");
    }

    {
        Pc pc("a copy is ahead of the clock");
        const std::string ahead = "the copy 20270101-090000 is ahead of this PC's clock, 20261222-10000";
        const auto lines = [&] {
            size_t n = 0;
            for (const auto& l : pc.log) n += l.find("is ahead of") != std::string::npos;
            return n;
        };
        const auto clock = pc.opt.now;
        pc.opt.now = [] { return SYSTEMTIME{2027, 1, 0, 1, 9, 0, 0, 0}; };
        check(pc.run() == Result::Made && lines() == 0, "a line without an older copy");
        check(pc.run() == Result::Same && lines() == 0, "a line for the same second");
        pc.opt.now = clock;
        check(pc.next() && lines() == 1 && hasIn(pc.log, ahead), "one line with a new copy");
        check(hasIn(pc.log, "counts as an old one until then"), "the line does not say how the copy counts");
        check(pc.run() == Result::Same && hasIn(pc.log, "nothing new since 20261222-100000"),
              "the same saves were copied again");
        check(lines() == 1 && hasIn(pc.log, ahead), "one line when nothing is new");
        check(pc.copies().size() == 2, "not two copies");
        fs::remove(pc.own() / L"20270101-090000\\saves" / kAuto / L"v7\\0");
        check(pc.run() == Result::Same && lines() == 1, "a file lost from the copy ahead made a new copy");
        fs::remove_all(pc.own() / L"20270101-090000");
        check(pc.next() && lines() == 0, "a line once the clock is past every copy");
    }

    {
        Pc pc("old copies go when some are ahead of the clock");
        const auto clock = pc.opt.now;
        for (WORD day = 1; day <= 3; day++) {
            pc.opt.now = [day] { return SYSTEMTIME{2027, 1, 0, day, 9, 0, 0, 0}; };
            put(pc.saves / kPlayer / L"v1\\0", "ahead " + std::to_string(day));
            check(pc.run() == Result::Made, "no copy ahead of the clock");
        }
        pc.opt.now = clock;
        for (int i = 0; i < 7; i++) check(pc.next(), "no copy");
        check(pc.copies().size() == 10 && pc.copies().count(L"20270101-090000"), "one went before there were 11");
        for (const wchar_t* gone : {L"20270101-090000", L"20270102-090000", L"20270103-090000", L"20261222-100000"}) {
            check(pc.copies().count(gone) == 1, narrow(gone) + " went too early");
            check(pc.next() && pc.copies().size() == 10 && !pc.copies().count(gone), narrow(gone) + " did not go next");
        }
        check(pc.copies().count(L"20261222-100010") == 1, "the copy just made went");
    }

    // Each of these spoils one old copy in its own way. It has to stay, with all that is in it.
    struct Spoil { const char *what, *why; void (*how)(Pc&, const fs::path&); };
    const auto record = [](const fs::path& c, const std::string& from, const std::string& to) {
        std::string t = get(c / L"backup.json");
        const size_t at = t.find(from);
        if (at == std::string::npos) return check(false, "the test did not find " + from);
        put(c / L"backup.json", t.replace(at, from.size(), to));
    };
    static const auto edit = record;
    const Spoil spoils[] = {
        {"a wrong marker", "not ViceHook's", [](Pc&, const fs::path& c) { edit(c, "ViceHook save backup", "Another save backup"); }},
        {"another source", "another save folder", [](Pc&, const fs::path& c) { edit(c, "\"source\": \"", "\"source\": \"X"); }},
        {"another name", "names another folder", [](Pc&, const fs::path& c) { edit(c, "20261222-100000", "20261222-100009"); }},
        {"a broken record", "is broken", [](Pc&, const fs::path& c) { put(c / L"backup.json", "{\"made_by\": \"ViceHook save"); }},
        {"no record", "no backup.json", [](Pc&, const fs::path& c) { fs::remove(c / L"backup.json"); }},
        {"a path that leads out", "lists a file wrong", [](Pc& pc, const fs::path& c) {
             put(pc.own() / L"mine", "mine");
             edit(c, "\"path\": \"saves\\\\", "\"path\": \"..\\\\mine\\\\");
         }},
        {"a file of the player's", "does not list", [](Pc&, const fs::path& c) { put(c / L"notes.txt", "mine"); }},
        {"a folder of the player's", "does not list", [](Pc&, const fs::path& c) { fs::create_directories(c / L"mine"); }},
        {"a changed file", "was changed", [](Pc&, const fs::path& c) { put(c / L"saves" / kAuto / L"v7\\0", "edited by hand"); }},
        {"a link in it", "a link", [](Pc& pc, const fs::path& c) {
             put(pc.base / L"elsewhere\\0", "auto seven zero");
             put(pc.base / L"elsewhere\\1", "auto seven one");
             put(pc.base / L"elsewhere\\manifest", "auto seven manifest");
             fs::remove_all(c / L"saves" / kAuto / L"v7");
             check(junction(c / L"saves" / kAuto / L"v7", pc.base / L"elsewhere"), "mklink failed");
         }},
        {"a link as the copy", "it is a link", [](Pc& pc, const fs::path& c) {
             fs::rename(c, pc.base / L"elsewhere");
             check(junction(c, pc.base / L"elsewhere"), "mklink failed");
         }},
    };
    for (const Spoil& s : spoils) {
        Pc pc(s.what);
        bool all = pc.next();
        const fs::path c = pc.own() / L"20261222-100000";
        s.how(pc, c);
        const fs::path away = pc.base / L"elsewhere";
        const auto before = fs::exists(c) ? picture(c) : std::map<std::wstring, std::string>();
        const auto beforeAway = fs::exists(away) ? picture(away) : before;
        for (int i = 0; i < 11; i++) all &= pc.next();
        check(all, "a later copy failed");
        check(fs::exists(c) && picture(c) == before, "it was touched");
        if (fs::exists(away)) check(picture(away) == beforeAway, "what the link leads to was touched");
        check(hasIn(pc.log, s.why), std::string("the log does not say: ") + s.why);
        if (fs::exists(pc.own() / L"mine")) check(get(pc.own() / L"mine") == "mine", "a file beside it was touched");
        size_t others = 0;
        for (const auto& n : pc.copies()) others += n != L"20261222-100000" && n != L"mine";
        check(others == 10 || others == 11, "the good copies: " + std::to_string(others));
        RemoveDirectoryW((c / L"saves" / kAuto / L"v7").c_str());  // the links, if any, before the clean-up
        RemoveDirectoryW(c.c_str());
    }
    {
        Pc pc("things that are not copies");
        bool all = pc.next();
        const fs::path own = pc.own();
        for (const wchar_t* n : {L"20250101-000000 keep", L"20250101-000000.partial", L"my saves", L"2025010a-000000"})
            put(own / n / L"file", "mine");
        put(own / L"20250101-000000", "a file with such a name");
        const fs::path otherId = own.parent_path() / L"00000000\\20200101-000000";
        put(otherId / L"file", "another folder's copy");
        put(pc.local / L"ViceHook\\other\\x", "ViceHook's own");
        for (int i = 0; i < 11; i++) all &= pc.next();
        check(all, "a later copy failed");
        for (const wchar_t* n : {L"20250101-000000 keep", L"20250101-000000.partial", L"my saves", L"2025010a-000000"})
            check(get(own / n / L"file") == "mine", narrow(n) + " was touched");
        check(get(own / L"20250101-000000") == "a file with such a name", "a file was touched");
        check(get(otherId / L"file") == "another folder's copy", "another <8 hex> folder was touched");
        check(get(pc.local / L"ViceHook\\other\\x") == "ViceHook's own", "a folder beside save-backups was touched");
        check(hasIn(pc.log, "left my saves alone"), "the log names what stays");
    }
}

int main() {
    std::error_code e;
    g_root = lng((fs::temp_directory_path() / (L"savebackuptest-" + std::to_wstring(GetCurrentProcessId()))).wstring());
    if (!fs::create_directory(g_root, e)) return printf("FAIL can't make the test folder\n"), 1;
    try {
        rules();
        copying();
        ownFolder();
        pruning();
    } catch (const std::exception& x) {
        check(false, x.what());
    }
    fs::remove_all(g_root, e);
    printf("%s savebackuptest: %d checks, %d failed\n", fails ? "FAIL" : "PASS", checks, fails);
    return fails ? 1 : 0;
}
