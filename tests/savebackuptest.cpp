// savebackuptest: the start-up copy of the saves and putting one back (src/savebackup.cpp), on made-up folders in %TEMP%. The environment, the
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
#include <memory>
#include <set>
#include <string>
#include <thread>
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
// Renames a file or folder. A virus scanner can have a file of it open for a moment, so it tries for half a second
static void moveTo(const fs::path& from, const fs::path& to) {
    for (int i = 0; i < 25; i++) {
        std::error_code e;
        fs::rename(from, to, e);
        if (!e) return;
        if (e.value() != ERROR_ACCESS_DENIED && e.value() != ERROR_SHARING_VIOLATION) break;
        Sleep(20);
    }
    fs::rename(from, to);  // the last try says why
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
    explicit Pc(const char* name, const std::wstring& folder = std::to_wstring(++g_n)) {
        g_case = name;
        base = g_root / folder;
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
        opt.renameMs = 20;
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
                         Row{L"larp-znver5.exe", L"LARP_DATA_DIR", L"larp"}, Row{L"Larp-AlderLake.exe", L"LARP_DATA_DIR", L"larp"},
                         Row{L"darner.exe", L"DARNER_DATA_DIR", L"darner"},
                         Row{L"kelvaroq-engine.exe", L"KELVAROQ_DATA_DIR", L"kelvaroq"},
                         Row{L"coroq-engine.exe", L"COROQ_DATA_DIR", L"Coroq"},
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
    for (const wchar_t* n : {L"larp-znver5.exe", L"larp-alderlake.exe"})  // GIMZZY's build has no program of these names
        is(n, local + L"\\larp\\data", "larp-more-better beside GIMZZY's folder");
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

    // EngineHook: its variable, its settings file, then data beside it. LOCALAPPDATA plays no part
    reset();
    env.erase(L"LOCALAPPDATA");
    is(L"EngineHook.exe", b + L"\\bin\\data\\saves", "EngineHook with nothing set");
    const fs::path engine = base / L"bin\\enginehook.toml";
    put(engine, "[paths]\ngame_dir = 'C:\\Games\\GTA6'\n");
    is(L"enginehook.exe", b + L"\\bin\\data\\saves", "enginehook.toml without data_dir");
    put(engine, "# mine\r\n[shaders.savings]\r\nsun-march = true # on\r\n\r\n[paths]\r\ngame_data_dir = 'F:\\big'\r\ndata_dir = 'E:\\eh'\r\n"
                "[diagnostics]\r\ngpu_events = false\r\n");
    is(L"enginehook.exe", L"E:\\eh\\saves", "enginehook.toml with data_dir and its other tables");
    put(engine, "[paths]\ndata_dir = \"mine/data\"\n");
    is(L"enginehook.exe", b + L"\\bin\\mine\\data\\saves", "a relative data_dir starts at the file's folder");
    put(engine, "[paths]\ndata_dir = \"\"\n");
    is(L"enginehook.exe", b + L"\\bin\\data\\saves", "an empty data_dir is not set");
    for (const char* bad : {"[paths]\ndata_dir = E:\\x\n", "[other]\na = true\n", "[paths]\n[paths]\n", "[diagnostics]\ngpu_events = 1\n",
                            "data_dir = 'E:\\x'\n", "[paths]\ndata_dir = 'E:\\x'\ndata_dir = 'E:\\y'\n", "[paths"}) {
        put(engine, bad);
        isNone(L"enginehook.exe", (std::string("enginehook.toml: ") + bad).c_str());
    }
    env[L"ENGINEHOOK_HOME"] = L"D:\\eh home";
    is(L"enginehook.exe", L"D:\\eh home\\saves", "ENGINEHOOK_HOME goes before enginehook.toml");
    env.erase(L"ENGINEHOOK_HOME");
    fs::remove(engine);
    env[L"ENGINEHOOK_CONFIG"] = b + L"\\none.toml";
    isNone(L"enginehook.exe", "ENGINEHOOK_CONFIG names no file");
    put(base / L"cwd\\eh.toml", "[paths]\ndata_dir = 'there'\n");
    env[L"ENGINEHOOK_CONFIG"] = L"eh.toml";
    is(L"enginehook.exe", b + L"\\cwd\\there\\saves", "ENGINEHOOK_CONFIG");
    env.erase(L"ENGINEHOOK_CONFIG");
    for (const wchar_t* mark : {L".enginehook-root", L".rustc_info.json"}) {
        put(base / mark, "");
        isNone(L"enginehook.exe", "enginehook.exe in a build folder");
        fs::remove(base / mark);
    }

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
// Coroq on a made-up PC, from its program name to the copy
static void coroq() {
    const auto start = [](Pc& pc, const std::wstring& picked) {
        Host h;
        h.exe = pc.base.wstring().substr(4) + L"\\coroq\\coroq-engine.exe";
        h.cwd = pc.base.wstring().substr(4);
        h.env = [&pc, picked](const wchar_t* n) {
            if (!wcscmp(n, L"LOCALAPPDATA")) return pc.local.wstring().substr(4);
            return wcscmp(n, L"COROQ_DATA_DIR") ? std::wstring() : picked;
        };
        h.exeContains = [](const std::string&) { return 0; };
        check(noRestoreHere(h, L"C:\\x\\mods").find("not checked") != std::string::npos, "it would put saves back");
        pc.log.clear();
        const Where w = findSaves(h);
        return w.saves.empty() ? Result::None : backUp(w.saves, pc.opt);
    };
    const auto player = [](Pc& pc) { return get(pc.own() / *pc.copies().begin() / L"saves" / kPlayer / L"v1\\0"); };
    const auto toDefault = [](Pc& pc) {
        fs::create_directories(pc.local / L"Coroq");
        fs::rename(pc.base / L"data", pc.local / L"Coroq\\data");
    };
    {
        Pc pc("Coroq, its default folder");
        toDefault(pc);
        const auto before = picture(pc.local / L"Coroq");
        check(start(pc, L"") == Result::Made && player(pc) == "player one zero", "no copy of the saves");
        check(picture(pc.local / L"Coroq") == before, "Coroq's folder changed");
    }
    {
        Pc pc("Coroq, a folder picked in its settings");
        const auto before = picture(pc.base / L"data");
        check(start(pc, pc.base.wstring().substr(4) + L"\\data") == Result::Made && player(pc) == "player one zero", "no copy of the saves");
        check(picture(pc.base / L"data") == before && !fs::exists(pc.local / L"Coroq"), "a folder of Coroq's changed");
    }
    {
        Pc pc("Coroq, saves in both folders");
        toDefault(pc);
        pc.save(kPlayer, 1, "picked");
        check(start(pc, pc.base.wstring().substr(4) + L"\\data") == Result::Made && player(pc) == "picked zero", "not the picked one");
        check(pc.copies().size() == 1, "more than one copy");
    }
    {
        Pc pc("Coroq, the picked folder has no saves and the default one does");
        toDefault(pc);
        check(start(pc, pc.base.wstring().substr(4) + L"\\empty") == Result::None, "it copied the other folder");
        check(hasIn(pc.log, "no saves yet at ") && pc.copies().empty() && !fs::exists(pc.base / L"empty"), "it left something, or no line");
    }
    {
        Pc pc("Coroq, no folder");
        fs::remove_all(pc.base / L"data");
        check(start(pc, L"") == Result::None && hasIn(pc.log, "no saves yet at ") && pc.copies().empty(), "a copy of nothing");
        check(!fs::exists(pc.local / L"Coroq"), "it made Coroq's folder");
    }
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
        moveTo(own, pc.base / L"moved");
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
             moveTo(c, pc.base / L"elsewhere");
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

// ---------------------------------------------------------------------------
// A restore. Every start here is what DllMain and the worker do: applyRestore, the start-up copy, finishRestore.

using Files = std::map<std::wstring, std::string>;
static Files contents(const fs::path& p) {  // files only, the paths inside p
    Files m;
    if (fs::exists(p))
        for (const auto& e : fs::recursive_directory_iterator(p))
            if (!e.is_directory()) m[e.path().wstring().substr(p.wstring().size() + 1)] = get(e.path());
    return m;
}

struct Restore : Pc {  // one copy with the first saves in it, and newer saves in place
    fs::path mods;
    std::string first;  // the copy's id
    Files older, newer;
    std::unique_ptr<InUse> use;
    int contains = 0;
    std::wstring exe = L"larp.exe", folder;
    // They are all at the same path, one after another, so the slow disk writes are done once and copied after that
    struct Ready { fs::path mods; std::wstring folder; std::string first; Files older, newer; int second; };
    static inline std::unique_ptr<Ready> ready;
    explicit Restore(const char* name, const wchar_t* deeper = L"") : Pc(name, *deeper ? std::to_wstring(++g_n) : L"restore") {
        if (ready && !*deeper) {
            fs::remove_all(base);
            fs::copy(g_root / L"ready", base, fs::copy_options::recursive);
            mods = ready->mods, folder = ready->folder, first = ready->first;
            opt.mods = m();
            older = ready->older, newer = ready->newer, second = ready->second;
            return;
        }
        if (*deeper) {
            const fs::path to = base / deeper / L"data\\7952987A";
            fs::create_directories(to);
            moveTo(saves, to / L"saves");
            saves = to / L"saves";
        }
        folder = saves.parent_path().parent_path().wstring().substr(4);
        mods = base / L"mods";
        opt.mods = m();
        fs::create_directories(mods);
        older = contents(saves);
        check(run() == Result::Made, "the first copy failed");
        first = listBackups(root(), opt).at(0).id;
        put(saves / kPlayer / L"v1\\0", "played on");
        save(kIds + L"SARC0016~00000000000000aa", 2, "a later save");
        newer = contents(saves);
        put(saves.parent_path() / L"storage\\x", "not ours");
        log.clear();
        if (*deeper) return;
        fs::copy(base, g_root / L"ready", fs::copy_options::recursive);
        ready.reset(new Ready{mods, folder, first, older, newer, second});
    }
    std::wstring m() const { return mods.wstring().substr(4); }
    Host host() {
        Host h;
        h.exe = m() + L"\\" + exe;
        h.cwd = m();
        h.folder = folder;
        h.env = [](const wchar_t*) { return std::wstring(); };
        h.exeContains = [this](const std::string&) { return contains; };
        return h;
    }
    std::string queue(const std::string& id) { return queueRestore(m(), root(), id, opt); }
    Applied apply() {
        use.reset();
        return applyRestore(m(), host(), use, opt);
    }
    Applied start(bool copy = true) {
        const Applied a = apply();
        if (a.outcome == Applied::Stuck) return a;
        if (copy) backUp(root(), opt);
        finishRestore(m(), root(), a, opt);
        return a;
    }
    std::vector<std::wstring> beside(const wchar_t* start = L"vicehook-") const {
        std::vector<std::wstring> v;
        for (const auto& e : fs::directory_iterator(saves.parent_path()))
            if (e.path().filename().wstring().rfind(start, 0) == 0) v.push_back(e.path().filename().wstring());
        return v;
    }
    bool clean() const { return beside().empty() && fs::is_empty(mods); }
    // Somewhere on the disk these files are whole: in place, set aside, or in a finished copy
    bool somewhere(const Files& f) const {
        if (contents(saves) == f) return true;
        for (const wchar_t* n : {L"vicehook-before-", L"vicehook-old-"})
            for (const auto& b : beside(n))
                if (contents(saves.parent_path() / b) == f) return true;
        for (const fs::path& all : {own(), own() / L"before-restore"}) {
            if (!fs::exists(all)) continue;
            for (const auto& c : fs::directory_iterator(all))  // a name with a dot is not finished
                if (!c.path().has_extension() && fs::exists(c.path() / L"backup.json") && contents(c.path() / L"saves") == f) return true;
        }
        return false;
    }
    bool storage() const { return get(saves.parent_path() / L"storage\\x") == "not ours"; }
    std::string beforeId() {
        for (const Backup& b : listBackups(root(), opt))
            if (b.before) return b.id;
        return {};
    }
};

static std::string said(const Applied& a) { return std::to_string(a.outcome) + " " + a.text; }

static void restoring() {
    {
        Restore r("restore and undo");
        const auto live = picture(r.saves);
        const std::string why = r.queue(r.first);
        check(why.empty(), "not queued: " + why);
        check(picture(r.saves) == live, "queueing changed the save folder");
        check(queuedRestore(r.m()) == r.first, "the queue gives no id");
        check(r.queue("20200101-000000").find("queued already") != std::string::npos, "a second one was queued");
        Applied a = r.start();
        check(a.outcome == Applied::Done, "not put in: " + said(a));
        check(contents(r.saves) == r.older, "the saves are not the copy's");
        check(r.clean() && r.storage(), "something is left beside the saves, or storage changed");
        check(hasIn(r.log, "storage"), "the log doesn't name storage");
        check(r.somewhere(r.newer), "the saves from before are not kept");
        check(r.start().outcome == Applied::None && contents(r.saves) == r.older, "the next start did something");

        const std::string undo = r.beforeId();
        check(undo.rfind("before-", 0) == 0, "no before restore copy is listed");
        check(r.queue(undo).empty(), "the undo was not queued");
        a = r.start();
        check(a.outcome == Applied::Done && contents(r.saves) == r.newer, "the undo didn't bring them back: " + said(a));
        check(r.clean() && r.somewhere(r.older), "the undo left something, or lost the older ones");
    }
    {
        Restore r("before copies are counted apart");
        for (int i = 0; i < 5; i++) {
            put(r.saves / kAuto / L"v7\\1", "round " + std::to_string(i));
            check(r.queue(r.first).empty(), "not queued");
            check(r.start(false).outcome == Applied::Done, "not put in");
        }
        int before = 0, plain = 0;
        for (const Backup& b : listBackups(r.root(), r.opt)) (b.before ? before : plain)++;
        check(before == 3 && plain == 1, "kept " + std::to_string(before) + " and " + std::to_string(plain));
        for (int i = 0; i < 12; i++) check(r.next(), "a later copy failed");
        before = plain = 0;
        for (const Backup& b : listBackups(r.root(), r.opt)) (b.before ? before : plain)++;
        check(before == 3 && plain == 10, "then kept " + std::to_string(before) + " and " + std::to_string(plain));
    }
    {
        Restore r("no save folder in place");
        check(r.queue(r.first).empty(), "not queued");
        fs::remove_all(r.saves);
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.clean(), "not put in");
    }
    {
        Restore r("a long path", (std::wstring(120, L'a') + L"\\" + std::wstring(120, L'b')).c_str());
        check(r.root().size() > 260, "the path is not long");
        const std::string why = r.queue(r.first);
        const Applied a = r.start();
        check(why.empty() && a.outcome == Applied::Done && contents(r.saves) == r.older && r.clean(), "not put in: " + why + said(a));
        check(r.somewhere(r.newer), "the saves from before are not kept");
    }
    {
        Restore r("cancel");
        const auto live = picture(r.saves);
        check(!cancelRestore(r.m(), r.opt).empty(), "nothing to cancel gave no reason");
        check(r.queue(r.first).empty() && cancelRestore(r.m(), r.opt).empty(), "not cancelled");
        check(r.clean() && picture(r.saves) == live, "the cancel left something");
        check(r.start().outcome == Applied::None && picture(r.saves) == live, "the next start did something");
        check(r.queue(r.first).empty() && r.apply().outcome == Applied::Done, "not put in");
        check(cancelRestore(r.m(), r.opt).find("too late") != std::string::npos, "a begun one was cancelled");
        check(contents(r.saves) == r.older && r.somewhere(r.newer), "the late cancel lost saves");
    }
}

// The start touched nothing and the restore still waits, or it is called off and cleaned up. Then nothing is lost
static void untouched(Restore& r, Applied::Outcome want, const std::string& why, const Files& live) {
    const Applied a = r.start(false);
    check(a.outcome == want && a.text.find(why) != std::string::npos, "it says: " + said(a));
    check(contents(r.saves) == live, "the saves changed");
    check((want == Applied::Kept) == fs::exists(r.mods / L"ViceHook-restore.json"), "the queue is wrong after it");
}

static void refusing() {
    {
        Restore r("another root");
        check(r.queue(r.first).empty(), "not queued");
        const std::wstring right = r.folder;
        const fs::path other = r.base / L"other";
        fs::create_directories(other / L"7952987A");
        fs::copy(r.saves, other / L"7952987A\\saves", fs::copy_options::recursive);
        r.folder = other.wstring().substr(4);
        untouched(r, Applied::Kept, "it is for the saves at", r.newer);
        check(contents(other / L"7952987A\\saves") == r.newer, "the other root changed");
        r.folder = right;
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older, "the right root doesn't take it");
    }
    {
        Restore r("a second game");
        check(r.queue(r.first).empty(), "not queued");
        auto game = std::make_unique<InUse>(r.root());
        check(game->alone, "the first game is not alone");
        untouched(r, Applied::Kept, "another game", r.newer);
        r.use.reset();
        game.reset();
        check(r.start().outcome == Applied::Done, "not put in once it is closed");
    }
    {
        Restore r("a runner that isn't checked");
        check(r.queue(r.first).empty(), "not queued");
        for (const wchar_t* n : {L"darner.exe", L"larp-znver5.exe", L"larp-alderlake.exe", L"other.exe"}) {
            r.exe = n;
            untouched(r, Applied::Kept, "not checked", r.newer);
        }
        r.exe = L"larp.exe";
        r.contains = 1;
        untouched(r, Applied::Kept, "GIMZZY", r.newer);
        r.contains = -1;
        untouched(r, Applied::Kept, "can't tell", r.newer);
        check(noRestoreHere(r.host(), L"C:\\x\\loader").find("loader") != std::string::npos, "a loader folder is fine");
    }
    {
        Restore r("a bad hash in the copy");
        const fs::path f = r.own() / r.first / L"saves" / kAuto / L"v7\\0";
        std::string t = get(f);
        t[0] ^= 1;  // the same size
        put(f, t);
        const std::string why = r.queue(r.first);
        check(why.find("no use") != std::string::npos, "it says: " + why);
        check(r.clean() && contents(r.saves) == r.newer, "something is left");
        check(!r.queue("20200101-000000").empty() && !r.queue("..\\x").empty() && !r.queue("").empty(), "a wrong id was queued");
    }
    {
        Restore r("a file that isn't a save");
        const fs::path stray = r.saves / L"0009000000000001\\notes.txt";
        put(stray, "mine");
        check(r.queue(r.first).find("not part of a save") != std::string::npos, "queued beside a stray file");
        fs::remove(stray);
        check(r.clean() && r.queue(r.first).empty(), "not queued");
        put(stray, "mine");
        Files live = r.newer;
        live[L"0009000000000001\\notes.txt"] = "mine";
        untouched(r, Applied::CalledOff, "not part of a save", live);
        check(r.clean(), "the stage stays");
    }
    {
        Restore r("a changed stage");
        check(r.queue(r.first).empty(), "not queued");
        const fs::path extra = r.saves.parent_path() / r.beside().at(0) / L"0009000000000001\\extra";
        put(extra, "mine");
        untouched(r, Applied::CalledOff, "was not staged", r.newer);
        check(get(extra) == "mine", "a file that isn't ours was deleted");
    }
    {
        Restore r("a link for a folder");
        const fs::path kept = r.base / L"kept";
        check(r.queue(r.first).empty(), "not queued");
        moveTo(r.saves, kept);
        check(junction(r.saves, kept), "no junction");
        untouched(r, Applied::CalledOff, "a link or a file", r.newer);
        check(contents(kept) == r.newer, "the folder behind the link changed");
        check(r.queue(r.first).find("link") != std::string::npos, "queued through a link");
        fs::remove(r.saves);
        moveTo(kept, r.saves);
        check(r.queue(r.first).empty(), "not queued again");
        const fs::path stage = r.saves.parent_path() / r.beside().at(0);
        const fs::path real = r.base / L"real";
        moveTo(stage, real);
        check(junction(stage, real), "no junction for the stage");
        untouched(r, Applied::CalledOff, "a link or a file", r.newer);
        check(contents(real) == r.older, "the folder behind the stage's link was emptied");
        fs::remove(stage);
    }
    {
        Restore r("a full disk");
        r.opt.freeBytes = [](const std::wstring&) { return 100ull; };
        check(r.queue(r.first).find("free space") != std::string::npos, "queued without the room");
        r.opt.freeBytes = nullptr;
        for (int at = 0; at < 8; at++) {  // the disk fills up at each file in turn: the plan, then the staged ones
            int n = 0;
            r.opt.write = [&](HANDLE f, const void* d, DWORD size) {
                DWORD done = 0;
                if (n++ == at) return SetLastError(ERROR_DISK_FULL), false;
                return WriteFile(f, d, size, &done, nullptr) && done == size;
            };
            const std::string why = r.queue(r.first);
            if (n <= at) break;
            check(!why.empty() && r.clean() && contents(r.saves) == r.newer, "write " + std::to_string(at) + " left something: " + why);
            check(at < 7, "it never ran without a full disk");
        }
        r.opt.write = nullptr;
        check(!queuedRestore(r.m()).empty(), "not queued with the room back");
    }
    {
        Restore r("a rename that fails");
        const auto hold = [](const fs::path& p) {
            return CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        };
        check(r.queue(r.first).empty(), "not queued");
        HANDLE h = hold(r.saves / kPlayer / L"v1\\0");
        untouched(r, Applied::CalledOff, "in use", r.newer);
        CloseHandle(h);
        check(r.clean() && r.queue(r.first).empty(), "not queued again");
        h = hold(r.saves.parent_path() / r.beside().at(0) / kPlayer / L"v1\\0");  // the second rename
        const Applied a = r.apply();
        check(a.outcome == Applied::CalledOff && a.text.find("staged copy is in use") != std::string::npos, "it says: " + said(a));
        check(contents(r.saves) == r.newer && r.beside(L"vicehook-before-").empty(), "the first rename was not taken back");
        CloseHandle(h);
        finishRestore(r.m(), r.root(), a, r.opt);
        check(r.clean(), "the stage stays");
    }
    {
        Restore r("neither rename can be taken back");
        check(r.queue(r.first).empty(), "not queued");
        HANDLE stage = CreateFileW((r.saves.parent_path() / r.beside().at(0) / kPlayer / L"v1\\0").c_str(), GENERIC_READ, FILE_SHARE_READ,
                                   nullptr, OPEN_EXISTING, 0, nullptr), aside = INVALID_HANDLE_VALUE;
        r.opt.step = [&](const char* what) {
            if (std::string(what) == "set aside")
                aside = CreateFileW((r.saves.parent_path() / r.beside(L"vicehook-before-").at(0) / kPlayer / L"v1\\0").c_str(),
                                    GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        };
        const Applied a = r.start();
        r.opt.step = nullptr;
        CloseHandle(stage);
        CloseHandle(aside);
        check(a.outcome == Applied::Stuck && r.somewhere(r.newer), "it says: " + said(a));
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.somewhere(r.newer) && r.clean(), "the next start");
    }
    {
        Restore r("new saves after a stop");
        check(r.queue(r.first).empty(), "not queued");
        const fs::path before = r.saves.parent_path() / (L"vicehook-before-" + r.beside().at(0).substr(17));
        moveTo(r.saves, before);  // stopped between the renames, then a start without ViceHook made a save
        r.save(kPlayer, 1, "a new game");
        const Files made = contents(r.saves);
        untouched(r, Applied::CalledOff, "made new saves", made);
        check(r.clean() && r.somewhere(r.newer), "the older saves are not kept");
    }
    {
        Restore r("a broken record");
        check(r.queue(r.first).empty(), "not queued");
        for (const auto& e : fs::directory_iterator(r.mods)) put(e.path(), "{ \"stamp\": \"..\\\\..\\\\x\"");
        untouched(r, Applied::Kept, "can't start", r.newer);
        check(r.beside().size() == 1 && cancelRestore(r.m(), r.opt).empty() && fs::is_empty(r.mods), "not cancelled");
    }
    {
        g_case = "folder= without the profile calls";
        const fs::path ini = g_root / L"ini" / L"ViceHook.ini";
        const std::wstring plain = ini.wstring().substr(4);
        const auto same = [&](const std::string& text) {
            put(ini, text);
            wchar_t v[600] = {};
            GetPrivateProfileStringW(L"saves", L"folder", L"", v, 600, plain.c_str());
            check(iniFolder(plain) == v, "Windows reads " + narrow(v) + ", we read " + narrow(iniFolder(plain)));
        };
        same("");
        same("[saves]\r\nfolder=D:\\a b\r\n");
        same("[other]\nfolder=D:\\no\n[SAVES]\n;folder=D:\\no\n Folder = \"D:\\q r\" \nfolder=D:\\late");
        same("[saves]\r\nbackup=0\r\n[x]\r\nfolder=D:\\no\r\n[saves]\r\nfolder=D:\\second\r\n");
        same("[saves]\r\nfolder=D:\\a;b\r\n");
        same(std::string("\xFF\xFE", 2) + std::string("[\0s\0a\0v\0e\0s\0]\0\n\0f\0o\0l\0d\0e\0r\0=\0D\0:\0\\\0\xE9\0\n\0", 40));
    }
}

// A stop between the two renames, made by hand: the saves are set aside and nothing is in their place
static fs::path halfway(Restore& r) {
    check(r.queue(r.first).empty(), "not queued");
    const fs::path before = r.saves.parent_path() / (L"vicehook-before-" + r.beside().at(0).substr(17));
    moveTo(r.saves, before);
    return before;
}

static HANDLE holdFile(const fs::path& p) {
    return CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
}

// Starts that have to wait, folders in use, and what a stop leaves
static void waiting() {
    {
        Restore r("the queued copy is the oldest of 10");
        check(r.queue(r.first).empty(), "not queued");
        r.opt.otherGame = [] { return std::string("vodka.exe"); };  // so it waits, start after start
        for (int i = 0; i < 9; i++) check(r.next(), "no copy");
        check(r.copies().size() == 10, "not 10 copies");
        put(r.saves / kPlayer / L"v1\\0", "one more");
        check(r.start().outcome == Applied::Kept, "it doesn't wait");
        const auto left = r.copies();
        check(left.size() == 10 && left.count(std::wstring(r.first.begin(), r.first.end())), "the queued copy is gone, or not 10 stay");
        r.opt.otherGame = nullptr;
        r.newer = contents(r.saves);
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.somewhere(r.newer) && r.clean(), "not put in later");
    }
    {
        g_case = "another runner in the process list";
        using All = std::vector<Program>;
        const auto is = [](const All& all, DWORD self, const std::string& want) {
            const std::string got = otherRunner(all, self);
            check(got == want, "it gives \"" + got + "\", not \"" + want + "\"");
        };
        is({{4, 0, L"System"}, {10, 4, L"explorer.exe"}, {20, 10, L"larp.exe"}, {30, 10, L"other.exe"}}, 20, "");
        is({{10, 4, L"cmd.exe"}, {20, 10, L"larp.exe"}, {21, 20, L"LARP.EXE"}}, 21, "");  // it started itself again
        is({{20, 21, L"larp.exe"}, {21, 20, L"larp.exe"}}, 20, "");                       // a number used twice makes a ring
        is({{20, 10, L"larp.exe"}, {22, 10, L"larp.exe"}}, 20, "larp.exe");               // a second one beside us
        is({{20, 10, L"vodka.exe"}, {21, 20, L"larp.exe"}}, 21, "vodka.exe");
        const Program engine{20, 10, L"kelvaroq-engine.exe"}, watcher{21, 20, L"Kelvaroq-Engine.exe"};  // --watch-shutdown
        is({engine, watcher}, 20, "");
        is({engine, watcher, {31, 30, L"kelvaroq-engine.exe"}}, 20, "kelvaroq-engine.exe");  // somebody else's child
        is({{20, 10, L"enginehook.exe"}, {21, 20, L"enginehook.exe"}}, 21, "");  // EngineHook's launcher starts itself as the game
        is({engine, {21, 20, L"larp.exe"}}, 20, "larp.exe");                                // our child, but another runner
        for (const wchar_t* n : {L"Vodka.exe", L"Vodka-Continued.exe", L"VIctory-NVIDIA.exe", L"darner.exe", L"kelvaroq-engine.exe",
                                 L"Coroq-Engine.exe", L"EngineHook.exe", L"larp-nerr.exe", L"Larp-Znver5.exe", L"larp-alderlake.exe", L"cnf.exe",
                                 L"game_scarlett_master.exe"})
            is({{20, 10, L"larp.exe"}, {30, 10, n}}, 20, narrow(n));

        Restore r("another runner runs");
        check(r.queue(r.first).empty(), "not queued");
        r.opt.otherGame = [] { return std::string("vodka.exe"); };
        untouched(r, Applied::Kept, "vodka.exe", r.newer);
        r.opt.otherGame = [] { return std::string(kNoProcessList); };
        {
            const Applied a = r.start(false);
            check(a.outcome == Applied::Kept && contents(r.saves) == r.newer && a.text.find("can't tell if another game") != std::string::npos,
                  "with no process list it says: " + said(a));
            check(a.text.find("Close") == std::string::npos, "it asks to close something it doesn't know: " + a.text);
        }
        r.opt.otherGame = [] { return std::string(); };
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older, "not put in once it is closed");
    }
    for (const bool live : {true, false}) {  // it starts after the first look, so before the first rename
        Restore r(live ? "another runner starts in between" : "another runner starts in between, with no saves in place");
        check(r.queue(r.first).empty(), "not queued");
        if (!live) fs::remove_all(r.saves);
        const auto all = picture(r.base);
        int looks = 0;
        r.opt.otherGame = [&looks] { return std::string(looks++ ? "vodka.exe" : ""); };
        const Applied a = r.start(false);
        check(a.outcome == Applied::Kept && a.text.find("vodka.exe") != std::string::npos, "it says: " + said(a));
        check(looks == 2 && picture(r.base) == all, "something moved after " + std::to_string(looks) + " looks");
        r.opt.otherGame = nullptr;
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.clean(), "not put in later");
    }
    {
        Restore r("another runner starts before the old saves go back");
        check(r.queue(r.first).empty(), "not queued");
        const HANDLE stage = holdFile(r.saves.parent_path() / r.beside().at(0) / kPlayer / L"v1\\0");
        int looks = 0;
        r.opt.otherGame = [&looks] { return std::string(++looks > 2 ? "vodka.exe" : ""); };
        const Applied a = r.start();
        CloseHandle(stage);
        const auto aside = r.beside(L"vicehook-before-");
        check(a.outcome == Applied::Stuck && a.text.find("vodka.exe") != std::string::npos, "it says: " + said(a));
        check(looks == 3 && !fs::exists(r.saves) && aside.size() == 1 && contents(r.saves.parent_path() / aside.at(0)) == r.newer,
              "the old saves are not set aside whole");
        r.opt.otherGame = nullptr;
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.somewhere(r.newer) && r.clean(), "not put in later");
    }
    {
        Restore r("a save and its folder are read-only");
        const auto lock = [](const fs::path& p) { check(SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_READONLY) != 0, "can't set read-only"); };
        lock(r.saves / kPlayer / L"v1\\0");
        lock(r.saves / kPlayer / L"v1");
        check(r.queue(r.first).empty(), "not queued");
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.somewhere(r.newer) && r.clean(), "not put in, or not clean");
        check(r.start().outcome == Applied::None && contents(r.saves) == r.older, "the next start did something");
        const std::string why = r.queue(r.beforeId());
        check(why.empty() && r.start().outcome == Applied::Done && contents(r.saves) == r.newer && r.clean(), "the next restore: " + why);
    }
    for (const bool stage : {false, true}) {
        Restore r(stage ? "a staged copy in use for a moment" : "a save in use for a moment");
        check(r.queue(r.first).empty(), "not queued");
        r.opt.renameMs = 10000;
        const HANDLE h = holdFile((stage ? r.saves.parent_path() / r.beside().at(0) : r.saves) / kPlayer / L"v1\\0");
        check(h != INVALID_HANDLE_VALUE, "can't hold the file");
        std::thread closes([h] { Sleep(200), CloseHandle(h); });
        const Applied a = r.start();
        closes.join();
        check(a.outcome == Applied::Done && contents(r.saves) == r.older && r.somewhere(r.newer) && r.clean(), "it says: " + said(a));
    }
    // The queue's record in use, for a moment or for longer than the wait
    for (const bool moment : {true, false}) {
        const std::string held = moment ? ", its record in use for a moment" : ", its record in use for too long";
        HANDLE h = INVALID_HANDLE_VALUE;
        std::thread closes;
        const auto hold = [&](Restore& r, const wchar_t* name) {
            h = holdFile(r.mods / name);
            check(h != INVALID_HANDLE_VALUE, "can't hold the record");
            if (moment) r.opt.renameMs = 10000, closes = std::thread([&h] { Sleep(200), CloseHandle(h); });
        };
        const auto letGo = [&](Restore& r) {
            if (closes.joinable()) closes.join();
            else CloseHandle(h);
            h = INVALID_HANDLE_VALUE;
            r.opt.step = nullptr;
            check(contents(r.saves) == r.newer, "the saves changed");
        };
        {
            const std::string name = "queue" + held;
            Restore r(name.c_str());
            size_t written = 0;
            r.opt.step = [&](const char* what) {  // the last staged file is written, the rename is next
                if (std::string(what) == "file written" && ++written == r.older.size() + 1) hold(r, L"ViceHook-restore.json.partial");
            };
            const std::string why = r.queue(r.first);
            letGo(r);
            check(written == r.older.size() + 1, "it wrote " + std::to_string(written) + " files");
            check(moment ? why.empty() : why.find("can't queue it") != std::string::npos, "it says: " + why);
            check(moment == !queuedRestore(r.m()).empty(), moment ? "not queued" : "queued all the same");
            if (!moment) check(r.beside().empty() && r.queue(r.first).empty(), "it can't be queued after that");
            check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.clean(), "not put in after that");
        }
        {
            const std::string name = "queue again" + held;
            Restore r(name.c_str());
            check(r.queue(r.first).empty(), "not queued");
            r.opt.step = [&](const char* what) {
                if (std::string(what) == "new record written") hold(r, L"ViceHook-restore.json");
            };
            const std::string why = r.queue(r.first);
            letGo(r);
            check(moment ? why.empty() : why.find("can't change") != std::string::npos, "it says: " + why);
            check(!queuedRestore(r.m()).empty() && !fs::exists(r.mods / L"ViceHook-restore.json.new"), "not queued, or something is left");
            check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.clean(), "not put in after that");
        }
        {
            const std::string name = "cancel" + held;
            Restore r(name.c_str());
            check(r.queue(r.first).empty(), "not queued");
            hold(r, L"ViceHook-restore.json");
            const std::string why = cancelRestore(r.m(), r.opt);
            letGo(r);
            check(moment ? why.empty() : why.find("can't change") != std::string::npos, "it says: " + why);
            check(moment == queuedRestore(r.m()).empty(), moment ? "still queued" : "not queued any more");
            check(cancelRestore(r.m(), r.opt) == (moment ? "no restore is queued" : "") && r.clean(), "not cancelled, or not clean");
        }
    }
    {
        Restore r("a new game after a stuck start");
        check(r.queue(r.first).empty(), "not queued");
        const HANDLE stage = holdFile(r.saves.parent_path() / r.beside().at(0) / kPlayer / L"v1\\0");
        HANDLE aside = INVALID_HANDLE_VALUE;
        r.opt.step = [&](const char* what) {
            if (std::string(what) == "set aside")
                aside = holdFile(r.saves.parent_path() / r.beside(L"vicehook-before-").at(0) / kPlayer / L"v1\\0");
        };
        Applied a = r.start();
        r.opt.step = nullptr;
        const std::string before = narrow(r.beside(L"vicehook-before-").at(0));
        check(a.outcome == Applied::Stuck && a.text.find(before) != std::string::npos, "it says: " + said(a));
        check(a.text.find("Close the game without saving") != std::string::npos, "it gives no way out: " + a.text);
        a = r.start();
        check(a.outcome == Applied::Stuck && a.text.find(before) != std::string::npos, "still in use, it says: " + said(a));
        CloseHandle(stage);
        CloseHandle(aside);
        r.save(kPlayer, 1, "a new game");
        const Files made = contents(r.saves);
        a = r.start();
        check(a.outcome == Applied::CalledOff && contents(r.saves) == made, "the new game's saves changed: " + said(a));
        const std::string id = r.beforeId();
        check(!id.empty() && a.text.find(id + ".") != std::string::npos, "it doesn't name the copy " + id + ": " + a.text);
        check(r.queue(id).empty() && r.start().outcome == Applied::Done && contents(r.saves) == r.newer, "that copy doesn't bring them back");
        check(r.somewhere(made) && r.clean(), "the new game's saves are not kept");
    }
    {
        Restore r("stopped halfway, then an unchecked runner");
        halfway(r);
        r.exe = L"darner.exe";
        untouched(r, Applied::Kept, "not checked", r.newer);
        check(r.beside(L"vicehook-before-").empty(), "the old saves are still set aside");
        r.exe = L"larp.exe";
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.somewhere(r.newer) && r.clean(), "not put in later");
    }
    for (const char* other : {"vodka.exe", kNoProcessList}) {  // the old saves never go back in under a running program
        Restore r("stopped halfway, then another runner runs");
        const fs::path before = halfway(r);
        const auto all = picture(r.base);
        r.opt.otherGame = [other] { return std::string(other); };
        const Applied a = r.start();
        check(a.outcome == Applied::Stuck, "it goes on: " + said(a));
        for (const std::string& s : {std::string(other), narrow(before.wstring().substr(4)), std::string("Close this game without saving")})
            check(a.text.find(s) != std::string::npos, "the text doesn't say \"" + s + "\": " + a.text);
        check(!fs::exists(r.saves) && contents(before) == r.newer && picture(r.base) == all, "something changed");
        check(cancelRestore(r.m(), r.opt).find("too late") != std::string::npos, "it can be cancelled");
        r.opt.otherGame = nullptr;
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.somewhere(r.newer) && r.clean(), "not put in later");
    }
    {
        Restore r("stopped halfway, then the staged copy is gone");
        halfway(r);
        fs::remove_all(r.saves.parent_path() / r.beside(L"vicehook-restore-").at(0));
        untouched(r, Applied::CalledOff, "staged copy is gone", r.newer);
        check(r.clean(), "something is left");
    }
    {
        Restore r("a stop while the old saves are put back");
        halfway(r);
        const fs::path snap = g_root / L"snap";
        fs::remove_all(snap);
        r.opt.step = [&](const char* what) {
            if (std::string(what) == "put back") fs::copy(r.base, snap, fs::copy_options::recursive);
        };
        r.apply();
        r.opt.step = nullptr;
        r.use.reset();
        check(fs::exists(snap), "nothing was put back");
        fs::remove_all(r.base);
        moveTo(snap, r.base);
        check(contents(r.saves) == r.newer, "the old saves are not in place");
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older && r.somewhere(r.newer) && r.clean(), "the next start");
    }
    {
        Restore r("a refusal names the folder set aside");
        const fs::path before = halfway(r);
        const std::string name = narrow(before.wstring().substr(4));
        const auto names = [&](const char* why, int outcome = Applied::Kept) {
            const Applied a = r.start(false);
            check(a.outcome == outcome && a.text.find(why) != std::string::npos, "it says: " + said(a));
            check(a.text.find(name) != std::string::npos, std::string(why) + ", but not where the saves are: " + a.text);
            check(contents(before) == r.newer && !fs::exists(r.saves), std::string(why) + ", but a folder moved");
            if (outcome == Applied::Stuck)
                for (const char* s : {"Close this game without saving", "they become the copy before-"})
                    check(a.text.find(s) != std::string::npos, "the text doesn't say \"" + std::string(s) + "\": " + a.text);
        };
        auto game = std::make_unique<InUse>(r.root());
        names("another game uses these saves", Applied::Stuck);
        r.use.reset();
        game.reset();
        const std::wstring right = r.folder;
        r.folder = (r.base / L"other").wstring().substr(4);
        fs::create_directories(r.base / L"other\\7952987A\\saves");
        names("it is for the saves at");
        r.folder = right;
        for (const auto& e : fs::directory_iterator(r.mods)) put(e.path(), "{ broken");
        names("can't start");
        r.log.clear();
        check(cancelRestore(r.m(), r.opt, r.root()).empty() && fs::is_empty(r.mods), "the broken record was not cancelled");
        check(hasIn(r.log, name), "the cancel doesn't name the folder");
        check(contents(before) == r.newer, "the cancel touched the old saves");
    }
    {
        Restore r("the drive of the saves is away");
        const fs::path title = r.saves.parent_path(), away = r.base / L"away";
        const fs::path record = r.mods / L"ViceHook-restore.json", plan = r.mods / L"ViceHook-restore.json.partial";
        check(r.queue(r.first).empty(), "not queued");
        moveTo(title, away);
        Applied a = r.apply();
        check(a.outcome == Applied::Kept && a.text.find("is not there") != std::string::npos, "it says: " + said(a));
        for (const auto o : {Applied::Kept, Applied::Done, Applied::CalledOff}) {
            a.outcome = o;
            finishRestore(r.m(), r.root(), a, r.opt);
            check(fs::exists(record), "the record is gone after outcome " + std::to_string(o));
        }
        check(cancelRestore(r.m(), r.opt).find("Connect its drive") != std::string::npos && fs::exists(record), "it was cancelled");
        check(!restoreBegun(r.m()), "it looks begun");
        moveTo(away, title);
        check(r.apply().outcome == Applied::Done && contents(r.saves) == r.older, "not put in once the drive is back");
        moveTo(title, away);  // it goes away in the middle of a session
        a.outcome = Applied::Done;
        finishRestore(r.m(), r.root(), a, r.opt);
        check(fs::exists(record), "the record of a begun one is gone");
        moveTo(away, title);
        check(r.start().outcome == Applied::Done && r.somewhere(r.newer) && r.clean(), "not finished once the drive is back");

        check(r.queue(r.first).empty(), "not queued again");
        moveTo(record, plan);  // a cancel that stopped
        moveTo(title, away);
        finishRestore(r.m(), r.root(), {}, r.opt);
        check(!cancelRestore(r.m(), r.opt).empty() && fs::exists(plan), "the record of a cancelled one is gone");
        moveTo(away, title);
        finishRestore(r.m(), r.root(), {}, r.opt);
        check(r.clean(), "the cancel is not finished");
    }
    {
        Restore r("a staged file changed or gone");
        check(r.queue(r.first).empty(), "not queued");
        put(r.saves.parent_path() / r.beside().at(0) / kPlayer / L"v1\\0", "longer than what was staged");
        untouched(r, Applied::CalledOff, "a file in it was changed", r.newer);
    }
    {
        Restore r("a staged file is gone");
        check(r.queue(r.first).empty(), "not queued");
        fs::remove(r.saves.parent_path() / r.beside().at(0) / kPlayer / L"v1\\0");
        untouched(r, Applied::CalledOff, "a file in it is gone", r.newer);
    }
    for (const wchar_t* end : {L".new", L".gone"}) {
        Restore r("a half written save");
        const fs::path half = r.saves / (kPlayer + end);
        put(half / L"0", "half");
        r.log.clear();
        check(r.queue(r.first).empty(), "not queued");
        check(hasIn(r.log, "half written") && hasIn(r.log, "calls the restore off"), "queueing says nothing of it");
        Files live = r.newer;
        live[kPlayer + end + L"\\0"] = "half";
        untouched(r, Applied::CalledOff, "half written", live);
        fs::remove_all(half);
        r.log.clear();
        check(r.queue(r.first).empty() && !hasIn(r.log, "half written"), "it still says so with the folder gone");
        check(r.start().outcome == Applied::Done && contents(r.saves) == r.older, "not put in with the folder gone");
    }
    {
        Restore r("queued or begun");
        check(!restoreBegun(r.m()), "begun with nothing queued");
        check(r.queue(r.first).empty() && !restoreBegun(r.m()), "begun when it is only queued");
        const Applied a = r.apply();
        check(restoreBegun(r.m()), "not begun after the swap");
        finishRestore(r.m(), r.root(), a, r.opt);
        check(!restoreBegun(r.m()) && r.clean(), "still begun when it is finished");
    }
    {
        Restore r("begun, and no room to finish");
        check(r.queue(r.first).empty(), "not queued");
        r.opt.freeBytes = [](const std::wstring&) { return 100ull; };
        for (int i = 0; i < 2; i++) {
            const Applied a = r.apply();
            const std::string why = finishRestore(r.m(), r.root(), a, r.opt);
            check(why.find("not enough free space") != std::string::npos && why.find("The next start tries again") != std::string::npos,
                  "it doesn't say why: " + why);
            check(restoreBegun(r.m()) && queuedRestore(r.m()) == r.first, "not begun while the old saves are not kept yet");
            check(cancelRestore(r.m(), r.opt).find("too late") != std::string::npos, "it can still be cancelled");
            check(r.queue(r.first).find("queued already") != std::string::npos, "it was queued again halfway");
            check(contents(r.saves) == r.older && r.somewhere(r.newer), "a set of saves is gone");
        }
        r.opt.freeBytes = nullptr;
        r.start(false);
        check(!restoreBegun(r.m()) && r.clean() && r.somewhere(r.newer), "not finished with room again");
    }
}

constexpr uint64_t kHour = 3600ull * 10'000'000;  // as a FILETIME number
static void writeAt(const fs::path& p, uint64_t t) {
    fs::last_write_time(p, fs::file_time_type(fs::file_time_type::duration(static_cast<long long>(t))));
}

struct Aged : Restore {  // a copy is queued at `at`, when the newest save is an hour old
    uint64_t at, clockNow;
    explicit Aged(const char* name) : Restore(name) {
        FILETIME t{};
        GetSystemTimeAsFileTime(&t);
        at = clockNow = (static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
        opt.clock = [this] { return clockNow; };
        opt.now = [] { return SYSTEMTIME{2026, 12, 2, 22, 18, 30, 5, 0}; };
        dated(at - kHour);
        check(queue(first).empty(), "not queued");
        log.clear();
    }
    void dated(uint64_t t) {
        for (const auto& e : fs::recursive_directory_iterator(saves))
            if (!e.is_directory()) writeAt(e.path(), t);
    }
    void plays(uint64_t after) {  // one autosave that long after the queue, and the next start a minute later
        put(saves / kAuto / L"v7\\1", "played " + std::to_string(after));
        writeAt(saves / kAuto / L"v7\\1", at + after);
        newer = contents(saves);
        clockNow = at + after + kHour / 60;
    }
    void requeued() {  // a minute later, so under another name
        opt.now = [] { return SYSTEMTIME{2026, 12, 4, 24, 20, 0, 0, 0}; };
        const std::string why = queue(first);
        check(why.empty(), "the same copy can't be queued again: " + why);
        check(beside(L"vicehook-restore-").size() == 1, "the old staged copy is still there");
        check(restoreAsks(m(), opt).empty(), "it still asks: " + restoreAsks(m(), opt));
    }
    void goesIn() {
        const Applied a = start();
        check(a.outcome == Applied::Done && contents(saves) == older, "not put in: " + said(a));
        check(clean() && somewhere(newer), "not clean, or the newer saves are lost");
    }
    void asks(const char* why) {  // twice, with not a byte or a date changed anywhere
        const auto all = picture(base);
        for (int i = 0; i < 2; i++) {
            const Applied a = apply();
            finishRestore(m(), root(), a, opt);
            check(a.outcome == Applied::Kept, "it doesn't wait: " + said(a));
            for (const std::string& s : {std::string(why), first, std::string("2026-12-22 at 18:30"), std::string("Queue the same copy again"), "saves restore " + first})
                check(a.text.find(s) != std::string::npos, "the text doesn't say \"" + s + "\": " + a.text);
            check(a.text.find('\n') == std::string::npos, "more than one line");
            check(a.text.find(restoreAsks(m(), opt)) != std::string::npos && !restoreAsks(m(), opt).empty(), "the state doesn't agree");
        }
        check(picture(base) == all, "something changed");
        check(queuedRestore(m()) == first && !restoreBegun(m()), "it is not queued any more");
    }
    void inRecord(const std::string& from, const std::string& to) {  // from: the start of a line, which is replaced or cut out
        std::string s = get(mods / L"ViceHook-restore.json");
        const size_t i = s.find("  \"" + from + "\"");
        if (i == std::string::npos) return check(false, "the record has no " + from);
        s.replace(i, s.find('\n', i) + 1 - i, to);
        put(mods / L"ViceHook-restore.json", s);
    }
};

static void aged() {
    {
        Aged r("queued, then played on");
        r.plays(5 * kHour);
        r.goesIn();
    }
    {
        Aged r("a day later to the tick");
        r.plays(24 * kHour);
        r.goesIn();
    }
    {
        Aged r("a month later with no newer save");
        r.clockNow += 30 * 24 * kHour;
        r.goesIn();
    }
    {
        Aged r("past the limit, then queued again");
        r.plays(24 * kHour + 1);
        r.asks("the saves are newer");
        r.requeued();
        r.goesIn();
    }
    {
        Aged r("past the limit, and its copy is deleted by another mods folder");
        r.plays(72 * kHour);
        fs::remove_all(r.own() / std::wstring(r.first.begin(), r.first.end()));
        check(r.copies().empty(), "the copy is still there");
        r.asks("the saves are newer");
        r.requeued();
        r.goesIn();
    }
    {
        Aged r("past the limit, then cancelled");
        r.plays(72 * kHour);
        r.asks("the saves are newer");
        check(cancelRestore(r.m(), r.opt).empty() && r.clean(), "not cancelled");
        check(r.start().outcome == Applied::None && contents(r.saves) == r.newer, "the next start did something");
    }
    {
        Aged r("past the limit, and another copy");
        r.plays(72 * kHour);
        check(r.run() == Result::Made, "no second copy");
        const std::string other = listBackups(r.root(), r.opt).at(0).id;
        check(other != r.first && r.queue(other).find("queued already") != std::string::npos, "another copy took its place");
        r.asks("the saves are newer");
    }
    {
        Aged r("queued again, and the disk fails");
        r.plays(72 * kHour);
        const auto now = r.opt.now;
        r.opt.now = [] { return SYSTEMTIME{2026, 12, 4, 24, 20, 0, 0, 0}; };
        r.opt.write = [](HANDLE, const void*, DWORD) { return SetLastError(ERROR_DISK_FULL), false; };
        check(!r.queue(r.first).empty(), "queued with no room");
        r.opt.write = nullptr;
        r.asks("the saves are newer");  // the old one is still queued, and its staged copy is there
        r.opt.freeBytes = [](const std::wstring&) { return 100ull; };
        r.requeued();  // the staged copy stays, so it needs no room
        r.opt.freeBytes = nullptr;
        r.goesIn();
        r.opt.now = now;
    }
    {
        Aged r("queued again, then past the limit once more");
        r.plays(72 * kHour);
        r.requeued();
        r.clockNow += 48 * kHour;
        put(r.saves / kAuto / L"v7\\1", "played on again");
        writeAt(r.saves / kAuto / L"v7\\1", r.clockNow);
        const Applied a = r.apply();
        check(a.outcome == Applied::Kept && a.text.find("2026-12-24 at 20:00") != std::string::npos, "not the last time: " + said(a));
    }
    for (const bool room : {true, false}) {
        Aged r("queued again with a damaged staged copy");
        r.plays(72 * kHour);
        const fs::path stage = r.saves.parent_path() / r.beside(L"vicehook-restore-").at(0);
        std::string text = get(stage / kPlayer / L"v1\\0");
        text[0] ^= 1;  // the same size
        put(stage / kPlayer / L"v1\\0", text);
        if (room) {
            r.requeued();
            r.goesIn();
            continue;
        }
        r.opt.freeBytes = [](const std::wstring&) { return 100ull; };
        check(!r.queue(r.first).empty(), "queued with no room");
        r.opt.freeBytes = nullptr;
        r.asks("the saves are newer");
    }
    for (const char* t : {"", "  \"queued\": \"\",\n", "  \"queued\": \"soon\",\n", "  \"queued\": 5,\n", "  \"queued\": \"-1\",\n",
                          "  \"queued\": \"99999999999999999999999\",\n", "  \"queued\": \"9999999999999999999\",\n"}) {
        Aged r("a record without a time");
        r.inRecord("queued", t);
        // The last one is a time far ahead, so the first start takes it out of the record
        if (std::string(t).find("\"9999999999999999999\"") != std::string::npos) r.apply();
        r.asks("the time of the queue is lost");
        r.requeued();
        r.goesIn();
    }
    {
        Aged r("a record without the newest save");
        r.inRecord("newest", "");
        r.plays(5 * kHour);
        r.goesIn();
    }
    {
        Aged r("a clock set back");
        r.clockNow = r.at - kHour;
        const Applied a = r.apply();
        check(a.outcome == Applied::Kept && contents(r.saves) == r.newer, "it doesn't wait: " + said(a));
        r.clockNow = r.at + kHour;  // it is past that time again
        r.asks("clock was set back");
        r.requeued();
        r.goesIn();
    }
    {
        Aged r("a clock set back, and the record can't change");
        r.clockNow = r.at - kHour;
        fs::create_directory(r.mods / L"ViceHook-restore.json.new");
        r.asks("clock was set back");
    }
    {
        Aged r("a save dated far ahead");
        r.plays(24 * 400 * kHour);
        r.clockNow = r.at + kHour;
        r.asks("the saves are newer");
        r.requeued();
        r.goesIn();
    }
    {
        Aged r("a save dated far ahead, and days later");
        r.plays(24 * 400 * kHour);
        r.clockNow = r.at + kHour;
        r.requeued();
        r.clockNow += 25 * kHour;
        check(r.apply().outcome == Applied::Kept && contents(r.saves) == r.newer, "put in with no word on newer saves");
    }
    {
        Aged r("no saves to lose");
        r.clockNow = r.at - kHour;
        fs::remove_all(r.saves);
        const Applied a = r.start();
        check(a.outcome == Applied::Done && contents(r.saves) == r.older && r.clean(), "not put in: " + said(a));
    }
    {
        Aged r("stopped halfway, past the limit");
        r.plays(72 * kHour);
        moveTo(r.saves, r.saves.parent_path() / L"vicehook-before-20261222-183005");
        const Applied a = r.apply();
        check(contents(r.saves) == r.newer, "the saves are not put back: " + said(a));
        check(a.outcome == Applied::Kept && a.text.find("the saves are newer") != std::string::npos, "it doesn't wait: " + said(a));
        r.requeued();
        r.goesIn();
    }
}

// The PC stops right after each change in turn, in queueing, applying and finishing. After every one the disk is looked at,
// then the next start runs, and once more. The saves in place are always a whole set: the older or the newer.
static void stopped() {
    struct Leg { const char* name; int leg; };
    for (const Leg& l : {Leg{"stopped while queueing", 0}, Leg{"stopped while applying", 1}, Leg{"stopped while finishing", 2},
                         Leg{"stopped while cancelling", 3}, Leg{"stopped while queueing again", 4},
                         Leg{"stopped while queueing again over a damaged copy", 5}}) {
        Restore r(l.name);
        std::vector<std::string> steps;  // the disk after each one is kept in the folder snap0, snap1 and so on
        const auto snap = [](size_t n) { return g_root / (L"snap" + std::to_wstring(n)); };
        if (l.leg) check(r.queue(r.first).empty(), "not queued");
        Applied a;
        if (l.leg == 2) a = r.apply();
        if (l.leg == 5) put(r.saves.parent_path() / r.beside(L"vicehook-restore-").at(0) / kPlayer / L"v1\\0", "damaged");
        if (l.leg >= 4) r.opt.now = [] { return SYSTEMTIME{2030, 1, 2, 1, 0, 0, 0, 0}; };
        r.opt.step = [&](const char* what) {
            fs::copy(r.base, snap(steps.size()), fs::copy_options::recursive);
            steps.push_back(what);
        };
        if (l.leg == 0 || l.leg >= 4) check(r.queue(r.first).empty(), "not queued");
        if (l.leg == 1) r.apply();
        if (l.leg == 2) finishRestore(r.m(), r.root(), a, r.opt);
        if (l.leg == 3) check(cancelRestore(r.m(), r.opt).empty(), "not cancelled");
        r.opt.step = nullptr;
        check(!steps.empty(), "no steps at all");
        for (size_t cut = 0; cut < steps.size(); cut++) {
            r.use.reset();
            fs::remove_all(r.base);
            moveTo(snap(cut), r.base);

            const std::string where = "step " + std::to_string(cut) + ", " + steps[cut] + ": ";
            Files now = contents(r.saves);
            check(now == r.older || now == r.newer || (!fs::exists(r.saves) && l.leg == 1), where + "the saves in place are not whole");
            check(r.somewhere(r.older) && r.somewhere(r.newer), where + "a set of saves is gone");
            const bool queued = !queuedRestore(r.m()).empty();
            r.log.clear();
            a = r.apply();
            now = contents(r.saves);
            check(now == (l.leg == 1 || l.leg == 2 || ((l.leg == 0 || l.leg == 4) && queued) ? r.older : r.newer) ||
                      ((l.leg == 3 || l.leg == 5) && now == r.older && queued),
                  where + "the game would read the wrong saves, " + said(a));
            backUp(r.root(), r.opt);
            finishRestore(r.m(), r.root(), a, r.opt);
            check(contents(r.saves) == now, where + "finishing changed the saves");
            check(r.somewhere(r.older) && r.somewhere(r.newer), where + "a set of saves is gone after the next start");
            r.start();
            check(contents(r.saves) == now && r.clean() && r.storage(),
                  where + "the start after it is not clean" + (r.log.empty() ? "" : ": " + r.log.back()));
        }
        printf("%s: %d steps\n", l.name, static_cast<int>(steps.size()));
    }
}

// "savebackuptest stopped" runs that part only. It writes to the disk after every step, so it runs beside the others.
int main(int argc, char**) {
    const bool child = argc > 1;
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!child) {
        wchar_t self[MAX_PATH];
        GetModuleFileNameW(nullptr, self, MAX_PATH);
        std::wstring line = L"\"" + std::wstring(self) + L"\" stopped";
        if (!CreateProcessW(self, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi))
            return printf("FAIL can't start the second part\n"), 1;
    }
    std::error_code e;
    g_root = lng((fs::temp_directory_path() / (L"savebackuptest-" + std::to_wstring(GetCurrentProcessId()))).wstring());
    if (!fs::create_directory(g_root, e)) return printf("FAIL can't make the test folder\n"), 1;
    try {
        if (child) {
            stopped();
        } else {
            rules();
            coroq();
            copying();
            ownFolder();
            pruning();
            restoring();
            refusing();
            waiting();
            aged();
        }
    } catch (const std::exception& x) {
        check(false, x.what());
    }
    fs::remove_all(g_root, e);
    if (!child) {
        DWORD code = 1;
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &code);
        check(code == 0, "the second part, savebackuptest stopped, failed");
    }
    printf("%s savebackuptest: %d checks, %d failed\n", fails ? "FAIL" : "PASS", checks, fails);
    return fails ? 1 : 0;
}
