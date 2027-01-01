// Offline check of plugin loading and hot reload, no game: loads testplugin.asi
// from a copy, checks the path it sees for itself, overwrites the original
// while it is loaded, reloads.
//   reloadtest.exe <testplugin.asi>         everything
//   reloadtest.exe <testplugin.asi> <case>  one case of a reload while a hook is in use (kHookCases)
#include "../src/core.cpp"
#include "hold.h"

#include <fstream>

namespace {
// A stand-in for a game function, for the hook checks.
__declspec(noinline) int addTen(int x) {
    volatile int ten = 10;
    return x + ten;
}
int (*g_addTenOriginal)(int);
int addTenDetour(int x) { return g_addTenOriginal(x) * 2; }
int g_failed;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}
void dummyKeys(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL) {}
// Unload handlers: what the first saw, in "order" each one's letter.
HMODULE g_unloadModule;
bool g_unloadWaited;
std::string g_unloadOrder;
void unloadA() {
    g_unloadModule = g_current ? g_current->module : nullptr;
    ULONGLONG t = GetTickCount64();
    scriptWait(2000);
    g_unloadWaited = GetTickCount64() - t >= 1000;
    g_unloadOrder += "A";  // not reached if scriptWait tried to switch fibers
}
void unloadFaults() {
    g_unloadOrder += "f";
    int* volatile nowhere = nullptr;
    *nowhere = 1;
}
void unloadB() {
    g_unloadOrder += "B";
    unloadHandlerRegister(g_unloadModule, unloadA);  // too late: never run
}
int g_unloads;
void unloadCounts() { g_unloads++; }
std::string env(const char* name) {
    char b[64] = "";
    GetEnvironmentVariableA(name, b, sizeof(b));
    return b;
}
// The ViceHook mods in VISE's plugins folder: they load after VISE is there, each one once, and VISE's own files never.
// BUILT is the folder with the stand-ins: viseplug.asi, viseplug_vise.asi, testplugin.asi, fakehook_lean.dll (ViceHook.dll),
// fakehook_vise.dll (VISE's own ViceHook.dll).
void viseFolderTest(const std::wstring& built) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring top = std::wstring(tmp) + L"vh-reloadtest-vise", root = top + L"\\VISE", plugins = root + L"\\plugins",
                       compat = root + L"\\compat", hook = top + L"\\ViceHook.dll", core = root + L"\\vise_core.dll",
                       visesOwn = compat + L"\\ViceHook.dll", log = top + L"\\log.txt", ini = g_dir + L"\\ViceHook.ini";
    auto clear = [](const std::wstring& dir) {  // the files in DIR
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return;
        do DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
        while (FindNextFileW(h, &fd));
        FindClose(h);
    };
    for (auto& d : {plugins, compat, root, top}) clear(d);  // from a run that was stopped
    for (auto& d : {top, root, plugins, compat, g_dir}) CreateDirectoryW(d.c_str(), nullptr);
    auto put = [&](const wchar_t* from, const std::wstring& to, char extra = 0) {  // EXTRA: a byte more, so other content
        bool ok = CopyFileW((built + from).c_str(), to.c_str(), FALSE) != 0;
        if (extra) {
            FILE* f = _wfopen(to.c_str(), L"ab");
            ok = f && fputc(extra, f) != EOF && ok;
            if (f) fclose(f);
        }
        return ok;
    };
    auto unload = [] {
        for (auto& p : g_plugins) FreeLibrary(p.module);
        g_plugins.clear();
        sweepShadows();
    };
    auto fresh = [&] {  // no plugin loaded, both folders empty, VISE not seen yet
        unload();
        clear(g_dir), clear(plugins);
        SetEnvironmentVariableW(L"VISEPLUG_STARTS", nullptr);
        g_viseSeen = g_viseLoaded = false;
        g_viseAskedAt = 0;
    };
    auto tick = [] { g_viseAskedAt = 0, viseModsTick(); };  // as if 5 seconds had gone by
    auto start = [&] { loadPlugins(), tick(), tick(); };    // a whole start with VISE there
    auto where = [](size_t i) {  // the path plugin I sees for itself
        wchar_t w[MAX_PATH] = L"";
        auto path = i < g_plugins.size() ? GetProcAddress(g_plugins[i].module, "pluginPathW") : nullptr;
        if (path) reinterpret_cast<DWORD (*)(wchar_t*, DWORD)>(path)(w, MAX_PATH);
        return std::wstring(w);
    };
    auto logged = [&](const std::string& what) {  // since the last call
        static long from;
        std::string text;
        fflush(g_log);
        if (FILE* f = _wfsopen(log.c_str(), L"rb", _SH_DENYNO)) {
            char b[4096];
            fseek(f, from, SEEK_SET);
            while (size_t n = fread(b, 1, sizeof(b), f)) text.append(b, n);
            from = ftell(f);
            fclose(f);
        }
        const bool found = text.find(what) != std::string::npos;
        if (!found) printf("  not in the log: %s\n  the log: %s\n", what.c_str(), text.c_str());
        return found;
    };
    HMODULE const self = g_self;
    g_log = _wfsopen(log.c_str(), L"wb", _SH_DENYNO);
    const bool placed = g_log && put(L"fakehook_lean.dll", hook) && put(L"testplugin.asi", core) && put(L"fakehook_vise.dll", visesOwn);
    HMODULE const host = placed ? LoadLibraryW(hook.c_str()) : nullptr;  // plugins bind to it by its name
    expect(host != nullptr, "VISE's folder: the stand-ins are in place");
    if (!host) {
        if (g_log) fclose(g_log), g_log = nullptr;
        return;
    }
    g_self = host;
    const std::wstring a = plugins + L"\\A.asi";

    // VISE comes late. Nothing before it, nothing the first time it is seen, then A once
    fresh();
    put(L"viseplug.asi", a);
    loadPlugins();
    tick(), tick();
    const bool none = g_plugins.empty() && !g_viseSeen;
    HMODULE vise = LoadLibraryW(core.c_str());
    tick();
    const bool notYet = g_plugins.empty() && g_viseSeen;
    viseModsTick();  // no 5 seconds later
    const bool waits = g_plugins.empty();
    tick();
    expect(none && vise && notYet && waits && g_plugins.size() == 1,
           "VISE's folder: a mod there loads once VISE has been seen twice, 5 seconds apart, not before");
    tick(), tick();
    expect(g_plugins.size() == 1, "VISE's folder: it loads once, however long the game runs");
    expect(where(0) == a, "VISE's folder: the mod sees its path there, so its own files are found");
    expect(logged("1 ViceHook mod loaded from VISE's plugins folder"), "VISE's folder: the log says so");
    char name[64];
    uint32_t err = 1;
    expect(getPluginCount() == 1 && getPluginInfo(0, name, sizeof(name), &err) == 5 && !strcmp(name, "A.asi") && !err,
           "VISE's folder: the mod is in the plugin list");
    // A file named without a folder: in the mods folder first, then in VISE's
    std::ofstream((plugins + L"\\one.png").c_str()) << "1";
    std::ofstream((plugins + L"\\two.png").c_str()) << "1";
    std::ofstream((g_dir + L"\\two.png").c_str()) << "2";
    expect(modFile(L"one.png") == plugins + L"\\one.png" && modFile(L"two.png") == g_dir + L"\\two.png" &&
               modFile(L"three.png") == g_dir + L"\\three.png",
           "VISE's folder: a picture or font beside the mod is found, one in the mods folder goes first");
    // A reload: the mod comes back once. While it runs, Windows keeps its file from being written over, but not from a new name
    const bool locked = !put(L"viseplug.asi", a, 'x');
    const bool replaced = MoveFileW(a.c_str(), (a + L".old").c_str()) && put(L"viseplug.asi", a, 'x');
    reloadPlugins();
    expect(locked && replaced && g_plugins.size() == 1 && where(0) == a && getPluginCount() == 1 && env("VISEPLUG_STARTS") == "2" &&
               DeleteFileW((a + L".old").c_str()),
           "VISE's folder: a reload loads the new file, once");
    // Copied to the mods folder too, then a reload: only that one
    put(L"viseplug.asi", g_dir + L"\\A.asi");
    logged("");
    reloadPlugins();
    expect(g_plugins.size() == 1 && where(0) == g_dir + L"\\A.asi" &&
               logged("plugin A.asi in VISE's plugins folder not loaded: the one in the mods folder is used"),
           "VISE's folder: with the same name in both, also with other content, the mods folder's loads");

    // VISE goes through its folder only after ViceHook loaded from it: the mod still starts once
    for (const wchar_t* file : {L"\\A.asi", L"\\a.ASI"}) {
        fresh();
        put(L"viseplug.asi", a);
        start();
        HMODULE late = LoadLibraryW((plugins + file).c_str());
        const std::string starts = env("VISEPLUG_STARTS");
        printf("  VISE loads it late as %s: started %s time(s)\n", utf8(file + 1).c_str(), starts.c_str());
        expect(late && g_plugins.size() == 1 && starts == "1", "VISE's folder: a mod starts once when VISE loads it after ViceHook did");
        if (late) FreeLibrary(late);
    }

    // The same file under two names
    fresh();
    put(L"viseplug.asi", g_dir + L"\\Mine.asi"), put(L"viseplug.asi", plugins + L"\\Other name.asi");
    logged("");
    start();
    expect(g_plugins.size() == 1 && where(0) == g_dir + L"\\Mine.asi" &&
               logged("plugin Other name.asi in VISE's plugins folder not loaded: it's the same file as Mine.asi in the mods folder"),
           "VISE's folder: the same file under another name in the mods folder loads once");
    reloadPlugins();
    expect(g_plugins.size() == 1 && where(0) == g_dir + L"\\Mine.asi", "VISE's folder: also after a reload");
    fresh();
    put(L"viseplug.asi", a), put(L"viseplug.asi", plugins + L"\\B.asi");
    logged("");
    start();
    expect(g_plugins.size() == 1 && where(0) == a && logged("plugin B.asi in VISE's plugins folder not loaded: the same file is loaded already"),
           "VISE's folder: the same file twice in VISE's folder loads once");
    fresh();
    put(L"viseplug.asi", a), put(L"viseplug.asi", plugins + L"\\B.asi", 'x');
    start();
    expect(g_plugins.size() == 2, "VISE's folder: two mods that differ both load");

    // Switched off in the mods folder, by name or by content
    fresh();
    put(L"viseplug.asi", g_dir + L"\\A.asi.off", 'x'), put(L"viseplug.asi", a);
    logged("");
    start();
    const bool offByName = g_plugins.empty() && logged("plugin A.asi in VISE's plugins folder not loaded: it's switched off in the mods folder");
    fresh();
    put(L"viseplug.asi", g_dir + L"\\Mine.asi.off"), put(L"viseplug.asi", a);
    start();
    expect(offByName && g_plugins.empty(), "VISE's folder: a mod switched off in the mods folder stays off");
    fresh();
    put(L"viseplug.asi", g_dir + L"\\A.asi.disabled", 'x'), put(L"viseplug.asi", a);
    logged("");
    start();
    const bool disabledByName = g_plugins.empty() && logged("plugin A.asi in VISE's plugins folder not loaded: it's switched off in the mods folder");
    fresh();
    put(L"viseplug.asi", g_dir + L"\\Mine.asi.disabled"), put(L"viseplug.asi", a);
    start();
    expect(disabledByName && g_plugins.empty() && logged("it's the same file as Mine.asi.disabled"),
           "VISE's folder: also one that is named .asi.disabled");

    // Files that are VISE's business, or nobody's
    fresh();
    put(L"viseplug_vise.asi", plugins + L"\\V.asi"), put(L"testplugin.asi", plugins + L"\\T.asi");
    std::ofstream((plugins + L"\\broken.asi").c_str()) << "not a dll";
    logged("");
    start();
    expect(logged("plugin V.asi in VISE's plugins folder not loaded: it's a VISE plugin"), "VISE's folder: the log names a VISE plugin that uses ViceHook too");
    expect(g_viseLoaded && g_plugins.empty() && getPluginCount() == 0,
           "VISE's folder: a VISE plugin, a plugin that doesn't use ViceHook and a broken file are left to VISE");

    // VISE or an ASI loader loaded the file itself, from there or from a copy
    fresh();
    put(L"viseplug.asi", a), put(L"viseplug.asi", root + L"\\copy.asi");
    for (const std::wstring& from : {a, root + L"\\copy.asi"}) {
        HMODULE by = LoadLibraryW(from.c_str());
        g_viseSeen = g_viseLoaded = false;
        start();
        expect(by && g_plugins.empty(), from == a ? "VISE's folder: a mod that runs from there already isn't loaded again"
                                                  : "VISE's folder: nor one that runs from a copy of it");
        if (by) FreeLibrary(by);
    }
    // VISE loaded it before the mods folder was read, and the mods folder has the same file under another name
    fresh();
    put(L"viseplug.asi", a), put(L"viseplug.asi", g_dir + L"\\Mine.asi");
    HMODULE first = LoadLibraryW(a.c_str());
    logged("");
    start();
    const bool once = first && g_plugins.empty() && logged("plugin Mine.asi not loaded: the same file is loaded already, as " + utf8(a.c_str()));
    reloadPlugins();
    expect(once && g_plugins.empty(), "VISE's folder: a mod VISE runs doesn't load from the mods folder too, also after a reload");
    if (first) FreeLibrary(first);
    // The same with another version of the mod in the mods folder: the name decides, the first time that folder is read too
    fresh();
    put(L"viseplug.asi", a), put(L"viseplug.asi", g_dir + L"\\a.ASI", 'x'), put(L"viseplug.asi", g_dir + L"\\B.asi", 'y');
    first = LoadLibraryW(a.c_str());
    const std::wstring* known = g_viseDir.exchange(nullptr);  // not worked out yet at that time
    logged("");
    loadPlugins();
    g_viseDir = known;
    const std::string runs = "plugin a.ASI in the mods folder not loaded: VISE runs one with the same name already, " + utf8(a.c_str());
    expect(first && g_plugins.size() == 1 && where(0) == g_dir + L"\\B.asi" && logged(runs),
           "VISE's folder: a mod with the name of one VISE runs doesn't load, one with another name does");
    tick(), tick();
    const bool left = g_plugins.size() == 1 && logged("plugin A.asi in VISE's plugins folder not loaded: VISE runs it already");
    reloadPlugins();
    expect(left && g_plugins.size() == 1 && where(0) == g_dir + L"\\B.asi" && logged(runs), "VISE's folder: also after a reload");
    if (first) FreeLibrary(first);
    reloadPlugins();
    expect(g_plugins.size() == 2 && where(0) == g_dir + L"\\a.ASI", "VISE's folder: with VISE's gone, the mods folder's loads");
    // A copy of ours that stays in memory after a reload doesn't stop the mod
    fresh();
    put(L"viseplug.asi", g_dir + L"\\A.asi");
    start();
    wchar_t copy[MAX_PATH] = L"";
    if (!g_plugins.empty()) g_modNameW(g_plugins[0].module, copy, MAX_PATH);
    HMODULE held = LoadLibraryW(copy);
    reloadPlugins();
    expect(held && g_plugins.size() == 1 && where(0) == g_dir + L"\\A.asi" && g_plugins[0].module != held,
           "VISE's folder: a mod of the mods folder that stays in memory still reloads");
    if (held) FreeLibrary(held);
    // One of VISE's folder that VISE has loaded too can't leave memory, so it doesn't start again until VISE lets it go
    fresh();
    put(L"viseplug.asi", a), put(L"viseplug.asi", plugins + L"\\B.asi", 'x');
    start();
    held = LoadLibraryW(a.c_str());
    logged("");
    for (const char* again : {"VISE's folder: a mod VISE has loaded too needs a game restart to reload, others reload", "VISE's folder: also at the next reload"}) {
        SetEnvironmentVariableW(L"VISEPLUG_STARTS", nullptr);
        reloadPlugins();
        expect(held && g_plugins.size() == 1 && where(0) == plugins + L"\\B.asi" && env("VISEPLUG_STARTS") == "1" &&
                   logged("plugin A.asi needs a game restart to reload: something still uses it") &&
                   getPluginInfo(0, name, sizeof(name), &err) == 5 && !strcmp(name, "A.asi") && err == VH_PLUGIN_NEEDS,
               again);
    }
    if (held) FreeLibrary(held);
    reloadPlugins();
    expect(g_plugins.size() == 2 && where(0) == a, "VISE's folder: once VISE lets it go, a reload loads it");
    held = LoadLibraryW(a.c_str());
    put(L"viseplug.asi", g_dir + L"\\A.asi", 'y');
    logged("");
    reloadPlugins();
    expect(held && g_plugins.size() == 2 && where(0) == g_dir + L"\\A.asi" &&
               logged("plugin A.asi in VISE's plugins folder not loaded: the one in the mods folder is used"),
           "VISE's folder: with a new one in the mods folder, that one loads");
    if (held) FreeLibrary(held);
    // A ScriptHook VI plugin that uses ViceHook: VISE calls its entry itself, also when the module is there already
    fresh();
    put(L"viseplug_shvi.asi", plugins + L"\\S.asi"), put(L"viseplug.asi", a);
    logged("");
    start();
    expect(g_plugins.size() == 1 && where(0) == a && logged("plugin S.asi in VISE's plugins folder not loaded: it's a ScriptHook VI plugin"),
           "VISE's folder: a ScriptHook VI plugin there is left to VISE, other mods load");

    // One that crashed the game is left out from the next start on, until its file changes
    fresh();
    put(L"viseplug.asi", a);
    auto nextStart = [&] {  // the set-aside list in the mods folder stays, so no fresh()
        unload();
        g_viseSeen = g_viseLoaded = false;
        g_viseDir = nullptr;  // not known yet at a start
        modGuardStart(g_dir, g_shadowRoot, nullptr, g_modNameW);
        start();
    };
    nextStart();
    const std::string blamed = g_plugins.size() == 1 ? modGuardCrash(reinterpret_cast<const void*>(GetProcAddress(g_plugins[0].module, "pluginPathW"))) : "";
    nextStart();
    std::string because;
    const bool out = g_plugins.empty() && getPluginInfo(0, name, sizeof(name), &err) >= 0 && !strcmp(name, "A.asi") && err == VH_PLUGIN_SET_ASIDE;
    nextStart();
    expect(blamed.find("sets A.asi aside") != std::string::npos && out && g_plugins.empty() && modGuardCheck(L"A.asi", because) == ModAside::aside &&
               because.find("it crashed the game at A.asi+0x") != std::string::npos,
           "VISE's folder: a mod there that crashed the game is set aside, at the second start after it too");
    put(L"viseplug.asi", a, 'x');
    reloadPlugins();
    expect(g_plugins.size() == 1 && modGuardList().empty(), "VISE's folder: a new version of its file loads again");
    modGuardStart(L"", L"", nullptr, nullptr);
    DeleteFileW((g_dir + L"\\ViceHook-setaside.txt").c_str());

    // vise_folder=0, and VISE's own ViceHook.dll beside this one
    fresh();
    put(L"viseplug.asi", a);
    std::ofstream(ini.c_str()) << "[plugins]\nvise_folder=0\n";
    logged("");
    start();
    const bool offByIni = g_plugins.empty() && logged("Its plugins folder is left alone");
    reloadPlugins();
    expect(offByIni && g_plugins.empty(), "VISE's folder: vise_folder=0 leaves it alone, also after a reload");
    fresh();
    put(L"viseplug.asi", a);
    HMODULE own = LoadLibraryW(visesOwn.c_str());
    logged("");
    start();
    expect(own && g_plugins.empty() && logged("left to VISE"), "VISE's folder: with VISE's own ViceHook.dll loaded, VISE runs its mods");
    if (own) FreeLibrary(own);

    // vise.ini's plugins_dir
    auto folder = [&](const char* text) {
        std::ofstream((root + L"\\vise.ini").c_str(), std::ios::binary) << text;
        const std::wstring d = visePluginsDir(root);
        return d.compare(0, root.size() + 1, root + L"\\") ? d : d.substr(root.size() + 1);
    };
    expect(folder("log = 1\r\nplugins_dir = \"my mods\" # mine\r\n") == L"my mods" && folder("\xEF\xBB\xBFplugins_dir=a/b/ ; two\n") == L"a\\b" &&
               folder("# plugins_dir = x\n") == L"plugins" && folder("[x]\nplugins_dir = y\n") == L"plugins" && folder("plugins_dir =\n") == L"plugins" &&
               folder("plugins_dir = \"open\n") == L"open",
           "VISE's folder: plugins_dir in vise.ini is read, with quotes and comments");
    expect(folder("plugins_dir = ..\\x\n") == L"plugins" && folder("plugins_dir = a/../../x\n") == L"plugins" &&
               folder("plugins_dir = C:\\x\n") == L"plugins" && folder("plugins_dir = \\\\pc\\x\n") == L"plugins",
           "VISE's folder: a plugins_dir outside VISE's own folder isn't used");
    expect(folder("[vise]\nplugins_dir = a\n") == L"a" && folder("[Vise] # mine\nPlugins_Dir = a\n") == L"a" &&
               folder("[luau]\nplugins_dir = x\n[dev_bridge]\nplugins_dir = x\n[tracer]\nplugins_dir = x\n[ VISE ]\nplugins_dir = a\n") == L"a" &&
               folder("[luau]\nplugins_dir = x\n") == L"plugins",
           "VISE's folder: plugins_dir is read under [vise] too, not under VISE's other sections");
    expect(folder("plugins_dir = a\n[x]\n") == L"plugins" && folder("plugins_dir = a\n[vise\n") == L"plugins" &&
               folder("plugins_dir = a\n[Tracer]\n") == L"plugins" && folder(("plugins_dir = a\n#" + std::string(256 << 10, 'x')).c_str()) == L"plugins",
           "VISE's folder: a vise.ini VISE uses nothing of gives the usual folder");
    expect(folder("plugins_dir = a\nplugins_dir = b\nplugins_dir = ..\n") == L"b" &&
               folder(("#" + std::string(1500, 'x') + "plugins_dir = x\nplugins_dir = a").c_str()) == L"a",
           "VISE's folder: the last plugins_dir that works counts, also after a long line");

    fresh();
    fclose(g_log);
    g_log = nullptr;
    if (vise) FreeLibrary(vise);
    FreeLibrary(host);
    g_self = self;
    for (auto& d : {plugins, compat, root, top}) clear(d), RemoveDirectoryW(d.c_str());
    expect(GetFileAttributesW(top.c_str()) == INVALID_FILE_ATTRIBUTES, "VISE's folder: nothing is left in %TEMP%");
}
}  // namespace

// For failstub.asi: what its hooks go on (each its own number, or the linker makes them one function), and the hosts'
// unload asked for once more from inside its shutdown.
extern "C" __declspec(dllexport) __declspec(noinline) int failVise(int x) { volatile int n = 101; return x + n; }
extern "C" __declspec(dllexport) __declspec(noinline) int failShvi(int x) { volatile int n = 202; return x + n; }
extern "C" __declspec(dllexport) __declspec(noinline) int failOwn(int x) { volatile int n = 303; return x + n; }
extern "C" __declspec(dllexport) void failAgain(HMODULE m, int shvi) { shvi ? shviUnload(m) : viseUnload(m); }

// ---- A reload while a game thread is in a plugin's hook ------------------------------------------------------------
// Each case runs in a process of its own (a crash is that case's FAIL line), with hookstub.asi. Its detour calls
// stubInside, where the next caller stays until the test lets it go.
namespace {
Hold g_hold, g_threadHold;
std::atomic<bool> g_park, g_hasThread;
std::atomic<int> g_detached;
HANDLE g_caller;
HANDLE g_threadEnded = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}  // namespace
extern "C" __declspec(dllexport) __declspec(noinline) int hookedFn(int x) { volatile int n = 7; return x + n; }
extern "C" __declspec(dllexport) void stubInside() { if (g_park.exchange(false)) g_hold.stay(); }
namespace {
int (*volatile g_hookedFn)(int) = hookedFn;
DWORD WINAPI callHooked(void*) {
    volatile int n = g_hookedFn(100);
    return static_cast<DWORD>(n);
}
}  // namespace
// A thread goes into the detour and stays there
extern "C" __declspec(dllexport) bool stubPark() {
    g_park = true;
    g_caller = CreateThread(nullptr, 0, callHooked, nullptr, 0, nullptr);
    return g_hold.entered();
}
extern "C" __declspec(dllexport) void stubThread() {  // the plugin's own thread; it never goes back into the plugin
    g_hasThread = true;
    g_threadHold.stay();
    SetEvent(g_threadEnded);
    ExitThread(0);
}
extern "C" __declspec(dllexport) void stubThreadLeft() {  // the same, but it goes back into the plugin, and no DllMain waits for it
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_caller, 0, FALSE, DUPLICATE_SAME_ACCESS);
    g_threadHold.stay();
}
extern "C" __declspec(dllexport) void stubThreadBusy() {  // the same, but it goes back at once
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_caller, 0, FALSE, DUPLICATE_SAME_ACCESS);
    SetEvent(g_threadEnded);
}
extern "C" __declspec(dllexport) void stubDetached() {
    if (g_hasThread) g_threadHold.letGo(), WaitForSingleObject(g_threadEnded, 60000);
    g_detached++;
}
// A game function whose original runs the tick, so the detour is further up the tick's own stack
namespace {
void nothing(NativeContext*) {}
void aFrame(NativeContext* ctx) { static int frame; ctx->ret[0] = static_cast<uint64_t>(++frame); }
void aThread(NativeContext* ctx) { ctx->ret[0] = 1; }
}  // namespace
extern "C" __declspec(dllexport) __declspec(noinline) int hookedTick(int x) {
    volatile int n = 9;
    uint64_t ret[4] = {};
    NativeContext ctx{nullptr, ret, 0, 1};
    hkPlayerPedId(&ctx);
    return x + n;
}
// B82's tick, from the lock call inside PLAYER_PED_ID, with a plugin's hook on a function that calls it: a stand-in
// for the handler with its own bytes and distances, as in tests/selftest.cpp. This program's code calls it.
namespace {
uint8_t* g_pedHandler;
constexpr size_t kStandSize = 0xAAE0000, kStandFn = 0x4504480;
constexpr uint8_t kPedBytes[0x59] = {
    0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x37, 0x48, 0x8D, 0x3D, 0x49, 0x00, 0x5D, 0x06,
    0x48, 0x89, 0xF9, 0xE8, 0xA1, 0x06, 0xB0, 0xFB, 0x48, 0x8D, 0x5C, 0x24, 0x20, 0x48, 0x89, 0xD9, 0xE8, 0x94, 0xE4, 0xC6, 0x00, 0xC5, 0xF8,
    0x10, 0x03, 0x48, 0x8B, 0x46, 0x08, 0x48, 0x89, 0xF9, 0xC5, 0xF8, 0x11, 0x00, 0x48, 0x83, 0xC4, 0x30, 0x5B, 0x5F, 0x5E, 0xE9, 0xE9, 0x95,
    0x89, 0x00, 0x48, 0x8B, 0x06, 0x48, 0xB9, 0x77, 0x8A, 0x9D, 0xF6, 0x1F, 0xF1, 0x71, 0x64, 0x48, 0x89, 0x08, 0xEB, 0xB7};
void standLock(void*) {}
void standFetch(uint64_t* out) { out[0] = 0x1111, out[1] = 0x2222; }
// and IS_THREAD_EXIT_REQUESTED's tick (B107), whose handler a plugin may hook
uint8_t* g_exitHandler;
constexpr size_t kStandExit = 0x4460600;
constexpr uint8_t kExitBytes[0x4D] = {
    0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x2C, 0x48, 0x8D, 0x3D, 0xCA, 0x3E, 0x67, 0x06, 0x48,
    0x89, 0xF9, 0xE8, 0x22, 0x45, 0xBA, 0xFB, 0xE8, 0x2D, 0x18, 0xB0, 0x00, 0x48, 0x8B, 0x4E, 0x08, 0x0F, 0xB6, 0xC0, 0x48, 0x89, 0x01, 0x48,
    0x89, 0xF9, 0x48, 0x83, 0xC4, 0x28, 0x5F, 0x5E, 0xE9, 0x75, 0xD4, 0x93, 0x00, 0x48, 0x8B, 0x06, 0x48, 0xB9, 0xEA, 0x09, 0xB1, 0x61, 0x41,
    0x04, 0xF8, 0x1C, 0x48, 0x89, 0x08, 0xEB, 0xC2};
bool standNoExit() { return false; }
bool exitIn() {  // after standIn: the second handler in place, and the tick on its lock call
    uint8_t* at = g_pedHandler - kStandFn;
    for (size_t page : {kStandExit, size_t(0x4F61E50)}) VirtualAlloc(at + (page & ~size_t(0xFFF)), 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    farJump(at + 0x4F61E50, reinterpret_cast<const void*>(&standNoExit));
    g_exitHandler = at + kStandExit;
    memcpy(g_exitHandler, kExitBytes, sizeof(kExitBytes));
    return !exitTickHook(g_exitHandler, kExitBytes, at, kStandSize, true);
}
__declspec(noinline) bool exitCall() {
    uint64_t args[4]{}, ret[4]{0xEE};
    NativeContext c{args, ret, 0, 1};
    reinterpret_cast<Handler>(g_exitHandler)(&c);
    return ret[0] == 0;
}
bool standIn() {  // the handler in place, and the tick on its lock call
    auto* at = static_cast<uint8_t*>(VirtualAlloc(nullptr, kStandSize, MEM_RESERVE, PAGE_NOACCESS));
    if (!at) return false;
    for (size_t page : {size_t(0x4B40), kStandFn, size_t(0x5172940), size_t(0x4D9DAB0), size_t(0xAAD44E0)})
        VirtualAlloc(at + (page & ~size_t(0xFFF)), 0x1000, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
    farJump(at + 0x4B40, reinterpret_cast<const void*>(&standLock));
    farJump(at + 0x5172940, reinterpret_cast<const void*>(&standFetch));
    farJump(at + 0x4D9DAB0, reinterpret_cast<const void*>(&standLock));
    g_pedHandler = at + kStandFn;
    memcpy(g_pedHandler, kPedBytes, sizeof(kPedBytes));
    MH_STATUS st = MH_OK;
    return !tickHook(g_pedHandler, kPedBytes, at, kStandSize, true, &st);  // null: on the lock call, not the first bytes
}
__declspec(noinline) bool pedCall() {  // one call, as a script makes it, and whether its answer is the handler's
    uint64_t args[4]{}, ret[4]{};
    NativeContext c{args, ret, 0, 1};
    reinterpret_cast<Handler>(g_pedHandler)(&c);
    return ret[0] == 0x1111 && ret[1] == 0x2222;
}
}  // namespace
extern "C" __declspec(dllexport) __declspec(noinline) int pedCaller(int x) {  // what the plugin hooks
    volatile int n = pedCall() ? 9 : -1000;
    return x + n;
}
extern "C" __declspec(dllexport) __declspec(noinline) int exitCaller(int x) {  // what the plugin hooks
    volatile int n = exitCall() ? 9 : -1000;
    return x + n;
}
namespace {

const wchar_t* const kHookCases[] = {L"parked", L"parked-vise", L"tick", L"ped", L"ped-first", L"exit", L"tick-slots", L"locked", L"init-vise", L"init-shvi", L"free", L"own-thread", L"thread-left", L"thread-busy", L"thread-holds", L"again", L"slots", L"detach-log", L"refused", L"stale"};
int parked() {  // what the parked thread's call returns once it may go on
    g_hold.letGo();
    DWORD n = 0;
    if (WaitForSingleObject(g_caller, 60000) == WAIT_OBJECT_0) GetExitCodeThread(g_caller, &n);
    return static_cast<int>(n);
}
std::wstring caseDir(const wchar_t* what) {
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    return std::wstring(t) + L"vh-reloadtest-case-" + what;
}
size_t logged(const char* what) {  // how many log lines have it
    std::ifstream f(caseDir(L"log.txt"));
    size_t n = 0;
    for (std::string line; std::getline(f, line);) n += line.find(what) != std::string::npos;
    return n;
}
int (*g_hookedFnOriginal)(int);
int hookedFnTwice(int x) { return g_hookedFnOriginal(x) * 2; }  // a detour of ViceHook's own
constexpr const char* kKept = "a game thread is still in one of its hooks";
bool sawAll() {  // the last reload's line: it saw every thread there was
    std::ifstream f(caseDir(L"log.txt"));
    int n = 0, of = 0;
    for (std::string line; std::getline(f, line);)
        if (const size_t at = line.find("reload: looked at "); at != std::string::npos) sscanf(line.c_str() + at, "reload: looked at %d of %d threads", &n, &of);
    return n > 1 && n == of;
}

int hookCase(const std::wstring& name, const std::wstring& stub) {
    g_dir = caseDir(L"mods"), g_shadowRoot = caseDir(L"copies");
    CreateDirectoryW(g_dir.c_str(), nullptr);
    g_log = _wfsopen(caseDir(L"log.txt").c_str(), L"w", _SH_DENYNO);
    g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));  // the test program stands in for the game
    const std::wstring asi = g_dir + L"\\hookstub.asi";
    expect(MH_Initialize() == MH_OK && CopyFileW(stub.c_str(), asi.c_str(), FALSE), "MinHook, and the stub in the mods folder");
    hookModuleNames();
    auto set = [](const char* what, const char* to) { SetEnvironmentVariableA(what, to); };
    auto is = [&](const wchar_t* n) { return name == n; };
    set("HOOK_ON", "hookedFn"), set("HOOK_ADD", "10"), set("HOOK_WAY", "own");
    if (is(L"init-vise") || is(L"init-shvi")) {
        set("HOOK_WAY", is(L"init-vise") ? "vise" : "shvi"), set("HOOK_INIT", "fail");
        loadPlugins();
        expect(g_hold.entered() && g_hookedFn(100) == 107, "the start failed with a thread in the hook: the hook is out");
        expect(parked() == 117, "and the thread in it comes back with the right number");
    } else if (is(L"free") || is(L"own-thread")) {
        if (is(L"own-thread")) set("HOOK_THREAD", "1");
        loadPlugins();
        const void* old = g_plugins.empty() ? nullptr : g_plugins[0].module;
        if (is(L"own-thread")) expect(g_threadHold.entered(), "the plugin's own thread runs");
        expect(old && g_hookedFn(100) == 117, "the hook runs");
        DeleteFileW(asi.c_str());
        reloadPlugins();
        MEMORY_BASIC_INFORMATION mbi{};
        VirtualQuery(old, &mbi, sizeof(mbi));
        expect(g_detached == 1 && mbi.Type != MEM_IMAGE && !logged(kKept), "nobody in the hook: the DLL is gone, and its DllMain was told");
        expect(g_hookedFn(100) == 107, "the function is the game's again");
        if (is(L"own-thread")) expect(WaitForSingleObject(g_threadEnded, 0) == WAIT_OBJECT_0, "its thread ended in its DllMain"), expect(!logged("its own thread") && !leftthreads::g_handler, "and the log has nothing to say about it");
    } else if (is(L"thread-left") || is(L"thread-busy")) {
        // A thread of the plugin's own that nobody ends. It used to take the game down when it came back into the plugin
        const bool busy = is(L"thread-busy");
        set("HOOK_THREAD", busy ? "3" : "2");
        bool right = true;
        for (int i = 1; i <= 2; i++) {
            loadPlugins();
            right = g_plugins.size() == 1 && (busy ? WaitForSingleObject(g_threadEnded, 60000) == WAIT_OBJECT_0 : g_threadHold.entered()) && right;
            HMODULE old = g_plugins.empty() ? nullptr : g_plugins[0].module;
            const HANDLE its = g_caller;
            DeleteFileW(asi.c_str());  // switched off
            reloadPlugins();
            MEMORY_BASIC_INFORMATION mbi{};
            VirtualQuery(old, &mbi, sizeof(mbi));
            right = g_plugins.empty() && g_detached == i && mbi.State == MEM_RESERVE && mbi.Type == MEM_PRIVATE && g_hookedFn(100) == 107 && right;
            right = goneCrashNote(old).find("The plugin hookstub.asi was at that address") != std::string::npos && right;  // the crash report's line
            if (!busy) g_threadHold.letGo();
            DWORD n = 1;
            right = WaitForSingleObject(its, 60000) == WAIT_OBJECT_0 && GetExitCodeThread(its, &n) && n == 0 && right;
            right = logged("woke up after the plugin was gone, so ViceHook ended it") == static_cast<size_t>(i) && right;
            for (HANDLE again : {g_threadEnded, g_threadHold.in, g_threadHold.out}) ResetEvent(again);
            right = CopyFileW(stub.c_str(), asi.c_str(), FALSE) && right;  // and on again
        }
        expect(right, "switched off twice: the DLL is gone, its DllMain was told, its addresses are held, and its thread is ended when it comes back, with its locks");
        expect(logged("plugin hookstub.asi: its own thread") == 4, "the log names the plugin each time");
    } else if (is(L"thread-holds")) {
        set("HOOK_THREAD", "4");
        loadPlugins();
        expect(g_plugins.size() == 1 && g_threadHold.entered(), "the plugin's own thread runs and holds its DLL");
        DeleteFileW(asi.c_str());
        reloadPlugins();
        expect(g_plugins.empty() && g_detached == 0 && logged("so its old copy stays in memory") == 1, "the old copy stays, and the log names the plugin");
        g_threadHold.letGo();
        DWORD n = 0;
        expect(WaitForSingleObject(g_caller, 60000) == WAIT_OBJECT_0 && GetExitCodeThread(g_caller, &n) && n == 6 && !logged("ViceHook ended it"), "the thread goes on and ends by itself");
    } else if (is(L"again") || is(L"slots")) {
        // More reloads than the VISE host has slots
        set("HOOK_WAY", is(L"slots") ? "vise" : "own");
        loadPlugins();
        bool right = g_hookedFn(100) == 117;
        for (int i = 1; i <= 20; i++) {
            char add[8];
            snprintf(add, sizeof(add), "%d", 10 + i);
            set("HOOK_ADD", add);
            reloadPlugins();
            right = right && g_plugins.size() == 1 && g_hookedFn(100) == 117 + i;
        }
        expect(right && g_detached == 20 && !logged(kKept), "20 reloads: the new copy's detour runs each time, and each old copy went");
    } else if (is(L"detach-log")) {
        set("HOOK_WAY", "vise");
        loadPlugins();
        DeleteFileW(asi.c_str());
        reloadPlugins();
        expect(g_detached == 1 && logged("copy 10 detached") == 1, "a VISE plugin can still log from its DllMain as it goes");
    } else if (is(L"parked") || is(L"parked-vise")) {
        set("HOOK_WAY", is(L"parked") ? "own" : "vise");
        loadPlugins();
        expect(g_plugins.size() == 1 && stubPark(), "a thread is in the detour");
        set("HOOK_ADD", "20");
        reloadPlugins();
        expect(g_plugins.size() == 1 && g_hookedFn(100) == 127, "the new copy's hook runs while the thread is still there");
        expect(parked() == 117, "the parked thread comes back with the right number");
        expect(logged(kKept) == 1 && g_detached == 0, "the log says the old copy stays, and its DllMain wasn't called");
        expect(sawAll(), "and that it looked at every thread");
        if (is(L"parked-vise")) expect(logged("copy 10 woke") == 1, "and it could still use the host's log after it woke");
        set("HOOK_ADD", "30");
        reloadPlugins();
        expect(g_hookedFn(100) == 137 && g_detached == 1 && logged(kKept) == 1, "the next reload frees the second copy, which nobody is in");
    } else if (is(L"tick")) {
        set("HOOK_ON", "hookedTick");
        g_frameCount = aFrame, g_thisThread = aThread, g_origPlayerPedId = nothing, g_chosen = 1;
        loadPlugins();
        set("HOOK_ADD", "20");
        g_reload = true;
        int (*volatile call)(int) = hookedTick;
        expect(call(100) == 119, "a reload under the detour, on the tick's own stack: it comes back with the right number");
        expect(!g_reload && g_plugins.size() == 1 && logged(kKept) == 1 && g_detached == 0, "the reload ran, and the log says the old copy stays");
        expect(call(100) == 129, "the new copy's hook runs");
    } else if (is(L"ped") || is(L"ped-first")) {
        // A hook on a function that calls PLAYER_PED_ID: the tick, and so every reload, runs inside the plugin's detour
        const bool lockCall = is(L"ped");
        set("HOOK_ON", "pedCaller");
        g_frameCount = aFrame, g_thisThread = aThread, g_chosen = 1;
        if (!lockCall) WritePrivateProfileStringW(L"debug", L"tick_entry", L"1", hookIniPath().c_str());
        expect(standIn() == lockCall, lockCall ? "the tick is on the lock call" : "the tick is on the first bytes");
        if (!lockCall) DeleteFileW(hookIniPath().c_str());
        loadPlugins();
        void* original = nullptr;
        expect(!hookInstall(g_plugins.empty() ? nullptr : g_plugins[0].module, g_pedHandler, reinterpret_cast<void*>(&nothing), &original, nullptr, 0) &&
                   !original && logged("asked for a hook on PLAYER_PED_ID: refused") == 1,
               "a hook on PLAYER_PED_ID itself is refused, and the log says so");
        int (*volatile call)(int) = pedCaller;
        bool right = call(100) == 119;
        expect(right, "the plugin's detour runs on its caller, and the tick inside it");
        constexpr int kReloads = 20;
        for (int i = 1; i <= kReloads; i++) {
            char add[8];
            snprintf(add, sizeof(add), "%d", 10 + i);
            set("HOOK_ADD", add);
            g_reload = true;
            right = call(100) == 119 + i - 1 && !g_reload && g_plugins.size() == 1 && right;  // comes back through the old copy
            right = call(100) == 119 + i && right;                                            // the next call goes through the new one only
        }
        expect(right, "20 reloads from inside the detour: each call comes back with its answer, and the new copy's detour runs");
        expect(logged(kKept) == kReloads && g_detached == 0, "each reload keeps the copy it ran in, and the log says so");
        DeleteFileW(asi.c_str());
        g_reload = true;
        expect(call(100) == 119 + kReloads && g_plugins.empty() && call(100) == 109, "the plugin's file gone: the hook is out, and the tick goes on");
        if (lockCall) expect(tickCallUndo() == 1 && memcmp(g_pedHandler, kPedBytes, sizeof(kPedBytes)) == 0 && call(100) == 109, "and the tick's own change comes out");
    } else if (is(L"exit")) {
        // B107: the tick from IS_THREAD_EXIT_REQUESTED inside a plugin's detour. Here a reload waits for PLAYER_PED_ID's tick,
        // where the plugin isn't on the stack, so no old copy stays
        set("HOOK_ON", "exitCaller");
        static int64_t s_frame;
        g_frameCount = [](NativeContext* c) { c->ret[0] = static_cast<uint64_t>(s_frame); };
        g_thisThread = aThread, g_chosen = 1;
        expect(standIn() && exitIn(), "both ticks are in");
        loadPlugins();
        int (*volatile call)(int) = exitCaller;
        s_frame++;
        expect(call(100) == 119 && g_lastFrame == s_frame, "the plugin's detour runs on its caller, and the tick inside it");
        void* original = nullptr;
        const int own = hookInstall(g_plugins.empty() ? nullptr : g_plugins[0].module, g_exitHandler, reinterpret_cast<void*>(&nothing), &original, kExitBytes, 64);
        expect(own > 0 && hookRemove(own) && logged("the bytes there are not the ones it expects") == 0, "a plugin's hook on the function itself goes in, with the game's bytes expected");
        s_frame++;
        expect(call(100) == 119 && g_lastFrame == s_frame, "and with that hook out again the tick still comes");
        bool right = true, waits = true;
        constexpr int kReloads = 20;
        for (int i = 1; i <= kReloads; i++) {
            char add[8];
            snprintf(add, sizeof(add), "%d", 10 + i);
            set("HOOK_ADD", add);
            g_reload = true, s_frame++;
            right = call(100) == 119 + i - 1 && right;
            waits = g_reload && g_lastFrame != s_frame && waits;
            right = pedCall() && !g_reload && g_lastFrame == s_frame && g_plugins.size() == 1 && right;
            s_frame++;
            right = call(100) == 119 + i && g_lastFrame == s_frame && right;
        }
        expect(waits, "20 reloads asked for: none runs in that tick");
        expect(right && g_detached == kReloads && !logged(kKept), "each runs in PLAYER_PED_ID's tick of the same frame, and no old copy stays");
        expect(tickCallUndo(kTickExit) == 1 && tickCallUndo() == 1 && memcmp(g_exitHandler, kExitBytes, sizeof(kExitBytes)) == 0, "both come out");
    } else if (is(L"tick-slots")) {
        // A VISE plugin with a hook the tick runs inside of: each kept copy keeps its place in the host (16)
        set("HOOK_ON", "hookedTick"), set("HOOK_WAY", "vise");
        g_frameCount = aFrame, g_thisThread = aThread, g_origPlayerPedId = nothing, g_chosen = 1;
        loadPlugins();
        int (*volatile call)(int) = hookedTick;
        int kept = 0;
        for (; kept < 40 && call(100) == 119; kept++) g_reload = true, call(100);
        expect(kept == 16 && logged("no room (16 VISE plugins at most)") == 1 && call(100) == 109, "the 16th reload finds no room for it, says so, and the game goes on");
    } else if (is(L"locked")) {
        g_shadowRoot.clear();  // GetModuleFileName couldn't be hooked: plugins load in place
        loadPlugins();
        expect(g_plugins.size() == 1 && stubPark(), "loaded in place, a thread is in the detour");
        reloadPlugins();
        expect(g_plugins.empty() && logged(kKept) == 1 && logged("hookstub.asi needs a game restart to reload") == 1, "its file is still in use: not loaded again, and the log says to restart");
        char listed[64] = "";
        uint32_t error = 0;
        expect(getPluginCount() == 1 && getPluginInfo(0, listed, sizeof(listed), &error) >= 0 && !_stricmp(listed, "hookstub.asi") && error == VH_PLUGIN_NEEDS,
               "and the plugin list has it, with why");
        expect(parked() == 117 && g_hookedFn(100) == 107, "the parked thread comes back, the hook is out");
        reloadPlugins();
        expect(g_plugins.empty() && logged("hookstub.asi needs a game restart to reload") == 2, "the next reload says it again");
    } else if (is(L"refused")) {
        // ViceHook's own late hooks (the bone poses, pedsDressed, the pictures) on a function a plugin has hooked
        int (*volatile ten)(int) = addTen;
        const OwnHook own[] = {{reinterpret_cast<void*>(&addTen), reinterpret_cast<void*>(&addTenDetour), reinterpret_cast<void**>(&g_addTenOriginal)},
                               {reinterpret_cast<void*>(&hookedFn), reinterpret_cast<void*>(&hookedFnTwice), reinterpret_cast<void**>(&g_hookedFnOriginal)}};
        loadPlugins();
        expect(stubPark(), "a thread is in the plugin's detour");
        expect(hookAll(own, 2) == MH_ERROR_ALREADY_CREATED && ten(5) == 15, "ViceHook's two hooks are refused, and its first is out again");
        expect(!gateLeadsTo(own[1].target, own[1].detour) && g_hookedFn(100) == 117, "the plugin's hook still runs");
        DeleteFileW(asi.c_str());
        reloadPlugins();
        expect(hookAll(own, 2) == MH_OK && gateLeadsTo(own[1].target, own[1].detour) && g_hookedFn(100) == 214 && ten(5) == 30,
               "with the plugin gone both go on");
        expect(parked() == 117 && logged(kKept) == 1, "the parked thread comes back with the right number");
    } else if (is(L"stale")) {
        HMODULE m = LoadLibraryW(asi.c_str());
        void* fn = reinterpret_cast<void*>(GetProcAddress(m, "stubFn"));
        int (*volatile call)(int) = reinterpret_cast<int (*)(int)>(fn);
        auto open = [&](int (**way)(int)) { return gateOpen(fn, reinterpret_cast<void*>(&addTenDetour), reinterpret_cast<void**>(way)); };
        expect(open(&g_addTenOriginal) == MH_OK && call(100) == 218 && gateClose(fn) == MH_OK && call(100) == 109, "a hook on a function in a DLL, and out again");
        int (*first)(int) = g_addTenOriginal;  // a thread that is still in the detour goes back through this
        DWORD was;
        VirtualProtect(fn, 1, PAGE_EXECUTE_READWRITE, &was);
        *static_cast<uint8_t*>(fn) = 0xCC;  // as another mod's hook changes them
        expect(open(&g_addTenOriginal) == MH_OK && first(100) == 109 && call(100) == 218, "its first bytes changed: the way back from the first hook stays");
        gateClose(fn);
        FreeLibrary(m);
        void* page = reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(fn) & ~uintptr_t(0xFFFF));
        const bool there = VirtualAlloc(page, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE) == page;
        expect(there, "other code where the DLL was");
        if (there) {
            memset(fn, 0xCC, 32);
            memcpy(fn, "\x8D\x41\x03\xC3", 4);  // x + 3
            expect(open(&g_addTenOriginal) == MH_OK && g_addTenOriginal(100) == 103 && call(100) == 206, "a hook there leads to the new code");
        }
    } else {
        expect(false, "no such case");
    }
    fflush(stdout);
    return g_failed ? 1 : 0;
}

void clearCase() {  // from the parent: a copy that stays in memory can only go once its process has
    std::wstring old = std::exchange(g_shadowRoot, caseDir(L"copies"));
    sweepShadows();
    RemoveDirectoryW(g_shadowRoot.c_str());
    g_shadowRoot = old;
    DeleteFileW((caseDir(L"mods") + L"\\hookstub.asi").c_str());
    RemoveDirectoryW(caseDir(L"mods").c_str());
    DeleteFileW(caseDir(L"log.txt").c_str());
}

void hookCases(const wchar_t* testplugin) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    for (const wchar_t* name : kHookCases) {
        clearCase();
        printf("-- %ls\n", name);
        fflush(stdout);
        std::wstring line = L"\"" + std::wstring(exe) + L"\" \"" + testplugin + L"\" " + name;
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        DWORD code = 1;
        if (CreateProcessW(exe, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
            if (WaitForSingleObject(pi.hProcess, 180000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, WAIT_TIMEOUT), WaitForSingleObject(pi.hProcess, 10000);
            GetExitCodeProcess(pi.hProcess, &code);
            CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
        }
        char what[128];
        snprintf(what, sizeof(what), "reload with a hook, case %ls (exit 0x%lX)", name, code);
        expect(code == 0, what);
        clearCase();
    }
}
}  // namespace

// B68: one plugin per way to fail, one that loads and one switched off. The log lists each with its reason, and
// getPluginNeeds gives the same reason to the menu.
static void loadReportTest(const std::wstring& good) {
    const std::wstring built = good.substr(0, good.find_last_of(L"\\/") + 1), dir = g_dir, at = g_dir + L"\\report",
                       log = at + L"\\ViceHook.log";
    CreateDirectoryW(at.c_str(), nullptr);
    std::vector<std::wstring> files;
    auto put = [&](const std::wstring& from, const wchar_t* as) {
        files.push_back(at + L"\\" + as);
        if (!CopyFileW(from.c_str(), files.back().c_str(), FALSE)) printf("  no %ls\n", from.c_str());
    };
    auto text = [&](const wchar_t* as, const char* what) {
        files.push_back(at + L"\\" + as);
        if (FILE* f = _wfopen(files.back().c_str(), L"wb")) fputs(what, f), fclose(f);
    };
    wchar_t wow[MAX_PATH] = L"";
    GetSystemWow64DirectoryW(wow, MAX_PATH);
    g_dir = at;
    std::string report;
    auto load = [&] {
        g_log = _wfsopen(log.c_str(), L"w", _SH_DENYNO);
        reloadPlugins();
        fclose(g_log);
        g_log = nullptr;
        report.clear();
        if (FILE* f = _wfopen(log.c_str(), L"r")) {
            char b[1024];
            while (fgets(b, sizeof(b), f)) report += b;
            fclose(f);
        }
        report.erase(0, report.find("load report"));
        printf("%s", report.c_str());
    };
    auto why = [](const char* file) {
        for (int i = 0; i < getPluginCount(); i++) {
            char name[128] = "", b[1024] = "";
            getPluginInfo(i, name, sizeof(name), nullptr);
            if (!strcmp(name, file) && getPluginNeeds(i, b, sizeof(b)) > 0) return std::string(b);
        }
        return std::string();
    };
    // The mods folder is one Windows searches, as in the game
    const DLL_DIRECTORY_COOKIE cookie = AddDllDirectory(at.c_str());
    auto error = [](const char* file) {
        uint32_t e = 0;
        for (int i = 0; i < getPluginCount(); i++) {
            char name[128] = "";
            uint32_t one = 0;
            getPluginInfo(i, name, sizeof(name), &one);
            if (!strcmp(name, file)) e = one;
        }
        return e;
    };
    auto refused = [&](const char* file, uint32_t code, const char* reason, const char* advice) {
        const std::string w = why(file);
        const uint32_t got = error(file);
        if (got != code) printf("  %s: error %u, expected %u\n", file, got, code);
        expect(got == code && w.find(reason) != std::string::npos && w.find(advice) != std::string::npos &&
                   report.find(std::string("  Refused  ") + file + ": it " + w) != std::string::npos,
               (std::string("load report: ") + file + ": it " + w).c_str());
    };
    put(good, L"good.asi");
    put(good, L"off.asi.off");
    put(built + L"loadfix\\fixneed.dll", L"nodll.asi");
    put(std::wstring(wow) + L"\\version.dll", L"old32.asi");
    text(L"broken.asi", "<html>not a plugin</html>");
    put(good, L"newer.asi");
    text(L"newer.manifest.ini", "[plugin]\nmin_vicehook = 99.0.0\n");
    put(built + L"loadfix\\fixchain.dll", L"chain.asi");
    put(built + L"loadfix\\fixneed.dll", L"fixneed.dll");
    loadreport::skipped(L"left.asi", "was left out on purpose.");
    load();
    expect(report.find("load report, plugins: 1 loaded, 5 refused, 2 skipped") == 0, "load report: the counts");
    expect(report.find("  Loaded  good.asi\n") != std::string::npos && why("good.asi").empty(), "load report: the good plugin is Loaded");
    expect(report.find("  Skipped  left.asi: it was left out on purpose.") != std::string::npos,
           "load report: a plugin left out on purpose is Skipped");
    expect(report.find("  Skipped  off.asi: it is switched off") != std::string::npos, "load report: a switched off plugin is Skipped");
    refused("nodll.asi", ERROR_MOD_NOT_FOUND, "needs fixdep.dll, which isn't on this PC", "Put fixdep.dll in the mods folder");
    refused("chain.asi", ERROR_MOD_NOT_FOUND, "needs fixneed.dll, and fixneed.dll needs fixdep.dll, which isn't on this PC", "Put fixdep.dll");
    refused("old32.asi", ERROR_BAD_EXE_FORMAT, "is a 32-bit file", "Get the 64-bit version of the mod");
    refused("broken.asi", ERROR_BAD_EXE_FORMAT, "isn't a complete plugin file", "Download the mod again");
    refused("newer.asi", VH_PLUGIN_NEEDS, "needs ViceHook 99.0.0 or newer", "run its install.bat");
    for (auto& f : files) DeleteFileW(f.c_str());
    files.clear();
    put(built + L"loadfix\\fixneed.dll", L"noexport.asi");
    put(good, L"fixdep.dll");
    load();
    refused("noexport.asi", ERROR_PROC_NOT_FOUND, "needs fixDep from fixdep.dll", "Get the fixdep.dll that comes with the mod");
    for (auto& f : files) DeleteFileW(f.c_str());
    files.clear();
    // The same for a DLL of Windows, and for ViceHook.dll when a DLL of the mod needs a newer one: neither is one to go
    // and look for
    put(built + L"loadfix\\fixdep.dll", L"fixdep.dll");
    put(built + L"loadfix\\fixtask.dll", L"task.asi");
    put(built + L"loadfix\\fixnew.dll", L"fixnew.dll");
    put(built + L"loadfix\\fixuse.dll", L"helper.asi");
    load();
    refused("task.asi", ERROR_PROC_NOT_FOUND, "needs TaskDialogIndirect from COMCTL32.dll, which this Windows doesn't have", "Update Windows");
    refused("helper.asi", ERROR_PROC_NOT_FOUND, "needs fixnew.dll, and fixnew.dll needs fixHook from ViceHook.dll, which this ViceHook doesn't have",
            "Get the newest ViceHook and run its install.bat");
    for (auto& f : files) DeleteFileW(f.c_str());
    files.clear();
    // Two DLLs needed, the first one there and the second not: only the second is named. The first is a ViceHook or a
    // comctl32.dll without the function asked for, a DLL of System32, or one loaded already from another folder.
    put(built + L"loadfix\\fixnew.dll", L"newhook.asi");
    put(built + L"loadfix\\fixtask.dll", L"task.asi");
    put(built + L"loadfix\\fixsys.dll", L"system.asi");
    expect(!GetModuleHandleW(L"cabinet.dll"), "load report: the System32 DLL of the next case isn't loaded yet");
    load();
    for (const char* f : {"newhook.asi", "task.asi", "system.asi"})
        refused(f, ERROR_MOD_NOT_FOUND, "needs fixdep.dll, which isn't on this PC", "Put fixdep.dll in the mods folder");
    put(built + L"loadfix\\fixtwo.dll", L"two.asi");
    const HMODULE elsewhere = LoadLibraryW((built + L"loadfix\\fixdep.dll").c_str());
    load();
    refused("two.asi", ERROR_MOD_NOT_FOUND, "needs fixneed.dll, which isn't on this PC", "Put fixneed.dll in the mods folder");
    if (elsewhere) FreeLibrary(elsewhere);
    for (auto& f : files) DeleteFileW(f.c_str());
    files.clear();
    // A DLL over 64 MB isn't read, so nothing is said about it
    put(built + L"loadfix\\fixneed.dll", L"big.asi");
    text(L"fixdep.dll", "");
    if (HANDLE h = CreateFileW(files.back().c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr); h != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER end;
        end.QuadPart = (64ll << 20) + 1;
        SetFilePointerEx(h, end, nullptr, FILE_BEGIN), SetEndOfFile(h), CloseHandle(h);
    }
    load();
    refused("big.asi", ERROR_BAD_EXE_FORMAT, "isn't a file Windows can load", "Download the mod again");
    // What to do about a missing file of the Visual C++ runtime
    const struct { const char *dll, *advice; } kAdvice[] = {
        {"VCRUNTIME140_1.dll", "Visual C++ Redistributable"}, {"vcomp140.dll", "Visual C++ Redistributable"},
        {"mfc140u.dll", "Visual C++ Redistributable"}, {"vccorlib140.dll", "Visual C++ Redistributable"},
        {"MSVCR90.dll", "Visual C++ 2008 Redistributable"}, {"MSVCR100.dll", "Visual C++ 2010 Redistributable"}, {"msvcp110.dll", "Visual C++ 2012 Redistributable"},
        {"mfc120.dll", "Visual C++ 2013 Redistributable"}, {"msvcr120d.dll", "only developers have"},
        {"ucrtbased.dll", "only developers have"}, {"mfcplayer.dll", "Put mfcplayer.dll in the mods folder"}};
    for (auto& a : kAdvice)
        expect(loadreport::dllAdvice(a.dll).find(a.advice) != std::string::npos,
               (std::string("load report: ") + a.dll + ": " + loadreport::dllAdvice(a.dll)).c_str());
    put(good, L"good.asi");  // the next load has one that works
    // B66's crash guard sets a plugin aside: the next load lists it as Skipped with what it did.
    put(good, L"aside.asi");
    modGuardStart(at, g_shadowRoot, nullptr, g_modNameW);
    load();
    for (Plugin& p : g_plugins) {
        char name[128] = "";
        getPluginInfo(static_cast<int>(p.entry), name, sizeof(name), nullptr);
        if (!strcmp(name, "aside.asi")) modGuardCrash(reinterpret_cast<const void*>(GetProcAddress(p.module, "crashNow")));
    }
    load();
    expect(report.find("  Skipped  aside.asi: it is set aside: it crashed the game at aside.asi+0x") != std::string::npos &&
               report.find("Turn it back on on the Mods page.") != std::string::npos,
           "load report: a plugin the crash guard set aside is Skipped");
    std::string zip, said, info;
    if (supportBundleMake(&zip, &said)) {
        const std::string name = zip.substr(zip.find_last_of('\\'));
        files.push_back(at + std::wstring(name.begin(), name.end()));
        if (FILE* f = _wfopen(files.back().c_str(), L"rb")) {
            char b[4096];
            for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) info.append(b, n);
            fclose(f);
        }
    }
    expect(info.find("\n    it crashed the game at aside.asi+0x") != std::string::npos, "support bundle: a set aside plugin's reason says \"it\" once");
    modGuardStart(L"", L"", nullptr, nullptr);
    files.push_back(at + L"\\ViceHook-setaside.txt");
    g_dir = dir;
    reloadPlugins();
    if (cookie) RemoveDllDirectory(cookie);
    for (auto& f : files) DeleteFileW(f.c_str());
    DeleteFileW(log.c_str());
    RemoveDirectoryW(at.c_str());
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { fprintf(stderr, "usage: reloadtest <testplugin.asi> [case]\n"); return 2; }
    if (argc > 2) {
        const std::wstring plugin(argv[1]);
        const size_t cut = plugin.find_last_of(L"/\\");
        SetErrorMode(SEM_NOGPFAULTERRORBOX | SEM_FAILCRITICALERRORS);
        return hookCase(argv[2], (cut == std::wstring::npos ? L"" : plugin.substr(0, cut + 1)) + L"hookstub.asi");
    }

    // What counts as a return address: only what is right behind a call instruction (stacklook.h).
    {
        using B = uint8_t[7];
        const B calls[] = {{0x90, 0x90, 0xE8, 1, 2, 3, 4}, {0x90, 0xFF, 0x15, 1, 2, 3, 4}, {0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xFF, 0xD0},
                           {0xCC, 0xCC, 0xCC, 0xCC, 0x41, 0xFF, 0xD2}, {0xCC, 0xCC, 0xCC, 0xCC, 0xFF, 0x50, 0x08}, {0x90, 0xFF, 0x90, 1, 2, 3, 4},
                           {0x90, 0x90, 0x90, 0xFF, 0x54, 0x24, 0x20}, {0xFF, 0x94, 0x24, 1, 2, 3, 4}, {0x90, 0x90, 0x90, 0x90, 0xFF, 0x14, 0xC8},
                           {0xFF, 0x14, 0xC5, 1, 2, 3, 4}, {0x90, 0x90, 0x90, 0x90, 0x90, 0xFF, 0x10}};
        const B others[] = {{0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}, {0x90, 0xFF, 0x25, 1, 2, 3, 4}, {0x90, 0x90, 0x90, 0x90, 0x90, 0xFF, 0xE0},
                            {0x90, 0x90, 0x90, 0xE8, 1, 2, 3}, {0x90, 0xE8, 1, 2, 3, 4, 5}, {0x90, 0x90, 0x90, 0x90, 0xFF, 0xD0, 0x90},
                            {0x90, 0x90, 0x90, 0x90, 0x90, 0xFF, 0x50}, {0x90, 0x90, 0x90, 0x90, 0xE9, 1, 2}};
        bool right = true;
        for (const B& b : calls) right = StackLook::callEnds(b) && right;
        for (const B& b : others) right = !StackLook::callEnds(b) && right;
        expect(right, "11 forms of a call are seen as one, and 8 other endings aren't");
    }

    // Two scripts of one module, the second through scriptRegisterAdditionalThread (Script Hook V's name): both run,
    // each in its own fiber, and scriptUnregister ends both. A null script is ignored.
    {
        static int runsA, runsB;
        HMODULE mod = reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x51000));
        scriptRegister(mod, [] { for (;;) { runsA++; scriptWait(0); } });
        scriptRegisterAdditionalThread(mod, [] { for (;;) { runsB++; scriptWait(0); } });
        scriptRegisterAdditionalThread(mod, nullptr);
        runScripts();
        runScripts();
        const bool both = runsA == 2 && runsB == 2 && g_scripts.size() == 2;
        scriptUnregister(mod);
        runScripts();
        expect(both && runsA == 2 && runsB == 2 && g_scripts.empty(),
               "scriptRegisterAdditionalThread: two scripts of one module both run; scriptUnregister ends both");
    }
    // B99: a call that waits for the game (a spawn) keeps the script's last whole frame on the screen, and the frame it ends in
    // has all of its drawing. Another script goes on as before; a plain scriptWait shows nothing, as it always has.
    {
        static int step;
        step = 0;
        HMODULE mod = reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x51000));
        scriptRegister(mod, [] {
            for (;; scriptWait(0)) {
                step++;
                drawRect(0.1f, 0.1f, 0.1f, 0.1f, 0xFF0000FF);  // one mod's
                if (step == 2) scriptWaitHeld(), scriptWaitHeld();
                if (step == 4) scriptWait(0);
                drawRect(0.2f, 0.2f, 0.1f, 0.1f, 0x00FF00FF), drawRect(0.3f, 0.3f, 0.1f, 0.1f, 0x0000FFFF);  // the next mod's
            }
        });
        scriptRegisterAdditionalThread(mod, [] { for (;; scriptWait(0)) drawRect(0.5f, 0.5f, 0.1f, 0.1f, 0xFFFFFFFF); });
        std::string seen;
        for (int frame = 0; frame < 8; frame++) overlayBeginFrame(), runScripts(), overlayEndFrame(), seen += std::to_string(overlayPublishedForTest()) + " ";
        scriptUnregister(mod);
        overlayBeginFrame(), runScripts(), overlayEndFrame();
        seen += std::to_string(overlayPublishedForTest());
        printf("  items a frame: %s\n", seen.c_str());
        // whole, held, held, whole (the wait ends), whole, the plain wait's two halves, whole; none once the scripts are gone
        expect(seen == "4 4 4 4 4 2 3 4 0", "a wait inside a ViceHook call keeps the script's last whole frame on the screen");
    }
    // A script that slept has nothing on the screen to keep: a held wait right after must not take the other script's items.
    {
        HMODULE mod = reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x52000));
        scriptRegister(mod, [] {
            drawRect(0.1f, 0.1f, 0.1f, 0.1f, 0xFF0000FF);
            scriptWait(300);
            scriptWaitHeld();
            for (;; scriptWait(0)) drawRect(0.1f, 0.1f, 0.1f, 0.1f, 0xFF0000FF);
        });
        scriptRegisterAdditionalThread(mod, [] { for (;; scriptWait(0)) drawRect(0.5f, 0.5f, 0.1f, 0.1f, 0xFFFFFFFF), drawRect(0.6f, 0.6f, 0.1f, 0.1f, 0xFFFFFFFF); });
        std::string seen;
        for (int frame = 0; frame < 4; frame++) {
            overlayBeginFrame(), runScripts(), overlayEndFrame(), seen += std::to_string(overlayPublishedForTest()) + " ";
            if (frame == 1) Sleep(400);
        }
        scriptUnregister(mod);
        overlayBeginFrame(), runScripts(), overlayEndFrame();
        printf("  items a frame after a sleep: %s\n", seen.c_str());
        // its one and the other's two, asleep, awake and held, whole
        expect(seen == "3 2 2 3 ", "a held wait right after a sleep takes nothing of another script's drawing");
    }
    // One registered by a script that runs already starts the next frame. When one of a module's scripts faults, the
    // other goes on.
    {
        static int runsA, runsB;
        static HMODULE mod = reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x52000));
        scriptRegister(mod, [] {
            scriptRegisterAdditionalThread(mod, [] {
                runsB++;
                scriptWait(0);
                *reinterpret_cast<volatile int*>(static_cast<uintptr_t>(0x10)) = 1;
            });
            for (;;) { runsA++; scriptWait(0); }
        });
        runScripts();
        const bool later = runsA == 1 && runsB == 0;
        runScripts();
        const bool both = runsA == 2 && runsB == 1;
        runScripts();
        runScripts();
        expect(later && both && runsA == 4 && runsB == 1 && g_scripts.size() == 1,
               "scriptRegisterAdditionalThread: from a running script it starts the next frame; its fault leaves the module's other script running");
        scriptUnregister(mod);
        runScripts();
        expect(runsA == 4 && g_scripts.empty(), "scriptUnregister ends the script that was left");
    }
    // A script that faults: the log says where, as module+offset, and the address it wrote.
    {
        wchar_t t[MAX_PATH];
        GetTempPathW(MAX_PATH, t);
        const std::wstring flog = std::wstring(t) + L"vh-reloadtest-fault.log";
        g_log = _wfsopen(flog.c_str(), L"w", _SH_DENYNO);
        HMODULE exe = GetModuleHandleW(nullptr);
        scriptRegister(exe, [] {
            *reinterpret_cast<volatile int*>(static_cast<uintptr_t>(0x10)) = 1;
            for (;;) scriptWait(0);
        });
        runScripts();
        runScripts();
        fclose(g_log);
        g_log = nullptr;
        scriptUnregister(exe);
        runScripts();
        std::string text;
        if (FILE* f = _wfopen(flog.c_str(), L"r")) {
            char b[1024];
            while (fgets(b, sizeof(b), f)) text += b;
            fclose(f);
        }
        const size_t at = text.find("script of module");
        const std::string line = at == std::string::npos ? "no line" : text.substr(at, text.find('\n', at) - at);
        expect(line.find("(reloadtest.exe+0x0) faulted (0xC0000005) at reloadtest.exe+0x") != std::string::npos &&
                   line.find(", writing 0x10 and was stopped") != std::string::npos,
               ("a script's fault names where, as module+offset, and the address: " + line).c_str());
    }
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_dir = std::wstring(tmp) + L"vh-reloadtest-mods";
    g_shadowRoot = std::wstring(tmp) + L"vh-reloadtest-copies";
    std::wstring original = g_dir + L"\\testplugin.asi";
    CreateDirectoryW(g_dir.c_str(), nullptr);
    expect(CopyFileW(argv[1], original.c_str(), FALSE) != 0, "plugin placed in the mods folder");
    expect(MH_Initialize() == MH_OK, "MinHook");
    hookModuleNames();
    expect(!g_shadowRoot.empty(), "GetModuleFileName hooked");
    sweepShadows();

    // A file that is no DLL: listed, with the error, and the real plugin still loads.
    {
        HANDLE bad = CreateFileW((g_dir + L"\\broken.asi").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD n0 = 0;
        WriteFile(bad, "not a dll", 9, &n0, nullptr);
        CloseHandle(bad);
    }
    // The game's tick can run while the first load is still going: it leaves the plugin list alone until that is done.
    Plugin early{};
    early.module = reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x54000));  // no script above has it: their faults wait too
    g_plugins.push_back(early);
    pluginTime(early.module, 7), pluginFault(early.module, "a test"), pluginFaultsDrain();
    expect(g_plugins[0].frameMs == 0 && g_plugins[0].faults == 0, "before the first load ended: no plugin time or fault is counted");
    g_plugins.clear();
    g_reload = true;
    reloadAsked();
    expect(g_reload && g_plugins.empty(), "before the first load ended: a reload asked for waits");
    expect(loadPlugins() == 1, "one plugin loaded");
    expect(g_reload.exchange(false), "and is still asked for after it");
    g_plugins.push_back(early);
    pluginFaultsDrain();
    expect(g_plugins.back().faults == 1, "a fault from before the first load ended is counted after it");
    g_plugins.pop_back();
    {
        char name[64];
        uint32_t err = 0, err2 = 0;
        int count = getPluginCount();
        int a = getPluginInfo(0, name, sizeof(name), &err);
        std::string first(name);
        int b = getPluginInfo(1, name, sizeof(name), &err2);
        std::string second(name);
        expect(count == 2, "getPluginCount: both .asi files");
        bool brokenFirst = first == "broken.asi";
        expect(a > 0 && b > 0 && (brokenFirst ? second == "testplugin.asi" : first == "testplugin.asi" && second == "broken.asi"),
               "getPluginInfo: their names");
        expect(brokenFirst ? err != 0 && err2 == 0 : err == 0 && err2 != 0, "getPluginInfo: 0 for the loaded one, the error for the other");
        expect(getPluginInfo(2, name, sizeof(name), &err) == -1 && name[0] == 0, "getPluginInfo: -1 past the end");
        char tiny[5];
        expect(getPluginInfo(brokenFirst ? 1 : 0, tiny, sizeof(tiny), nullptr) == 14 && strlen(tiny) == 4,
               "getPluginInfo: a short buffer is cut, the whole length returned");
    }
    DeleteFileW((g_dir + L"\\broken.asi").c_str());
    HMODULE first = g_plugins.empty() ? nullptr : g_plugins[0].module;
    if (!first) return 1;
    auto onLoads = [](HMODULE m) {  // the plugin's count of ViceHookOnLoad calls
        auto calls = reinterpret_cast<int (*)()>(GetProcAddress(m, "onLoadCalls"));
        return calls ? calls() : -1;
    };
    expect(onLoads(first) == 1, "ViceHookOnLoad ran once after the plugin loaded");
    // Events: the plugin answers a ping with a pong (it subscribed in ViceHookOnLoad).
    static int pongs;
    static std::string pongJson;
    eventSubscribe(GetModuleHandleW(nullptr), "pong", [](const char*, const char* json, void*) { pongs++, pongJson = json; },
                   nullptr);
    auto pingPong = [] {
        pongs = 0;
        eventEmit("ping", "{\"n\":7}");
        eventsTick(false);  // the plugin gets the ping and emits a pong
        eventsTick(false);  // the pong reaches us
        return pongs;
    };
    expect(pingPong() == 1 && pongJson == "{\"n\":7}", "events: a plugin and the host exchange events (ping, pong)");
    // Hooks: a detour on a function, the original still callable; expected bytes; one hook a function; reload drops.
    {
        int (*volatile call)(int) = addTen;
        uint8_t head[8];
        memcpy(head, reinterpret_cast<void*>(&addTen), 8);
        uint8_t wrong[8];
        memcpy(wrong, head, 8);
        wrong[0] ^= 0xFF;
        const int refused = hookInstall(first, reinterpret_cast<void*>(&addTen), reinterpret_cast<void*>(&addTenDetour),
                                        reinterpret_cast<void**>(&g_addTenOriginal), wrong, 8);
        const int id = hookInstall(first, reinterpret_cast<void*>(&addTen), reinterpret_cast<void*>(&addTenDetour),
                                   reinterpret_cast<void**>(&g_addTenOriginal), head, 8);
        expect(!refused && id > 0 && call(1) == 22, "hooks: the bytes must be the expected ones; then the detour runs and calls the original");
        expect(!hookInstall(first, reinterpret_cast<void*>(&addTen), reinterpret_cast<void*>(&addTenDetour),
                            reinterpret_cast<void**>(&g_addTenOriginal), nullptr, 0),
               "hooks: one hook a function");
        expect(hookRemove(id) && !hookRemove(id) && call(1) == 11 && !memcmp(head, reinterpret_cast<void*>(&addTen), 8),
               "hooks: hookRemove puts the function's bytes back");
        expect(hookInstall(first, reinterpret_cast<void*>(&addTen), reinterpret_cast<void*>(&addTenDetour),
                           reinterpret_cast<void**>(&g_addTenOriginal), nullptr, 0) > 0 && call(2) == 24,
               "hooks: installed again, for the reload check below");
        expect(!hookInstall(first, nullptr, reinterpret_cast<void*>(&addTenDetour), reinterpret_cast<void**>(&g_addTenOriginal), nullptr, 0),
               "hooks: a null target is refused");
    }
    // Refused hooks are logged once each, with the names of both modules.
    {
        const HMODULE exe = GetModuleHandleW(nullptr);
        static uint64_t seen;
        auto logged = [] {  // the hook lines since the last look, one after the other
            std::vector<std::pair<uint64_t, std::string>> lines;
            seen = logHistory(seen, &lines);
            std::string s;
            for (auto& l : lines)
                if (l.second.find("hooks: ") != std::string::npos) s += l.second + "\n";
            return s;
        };
        auto has = [](const std::string& s, const char* what) { return s.find(what) != std::string::npos; };
        logged();  // what the checks above logged
        void* const target = reinterpret_cast<void*>(&addTen);
        void* const detour = reinterpret_cast<void*>(&addTenDetour);
        int (*original)(int) = nullptr;
        void** const out = reinterpret_cast<void**>(&original);
        const uint8_t wrong[4] = {0xDE, 0xAD, 0xBE, 0xEF};

        expect(!hookInstall(exe, target, detour, out, nullptr, 0), "hooks: another module's hook on a hooked function is refused");
        std::string s = logged();
        expect(has(s, "reloadtest.exe can't hook ") && has(s, "testplugin.asi has hooked it already"),
               ("hooks: the log names the module that asked and the one that has it: " + s).c_str());
        hookInstall(exe, target, detour, out, nullptr, 0);
        hookInstall(exe, target, detour, out, wrong, 4);
        expect(logged().empty(), "hooks: the same refusal is logged once, with expected bytes too");

        // A patch no hookInstall made: a jump to a stub, and from there into testplugin.asi. Never called.
        auto page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x20000, MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_EXECUTE_READWRITE);
        memset(page, 0xCC, 4096);
        const void* theirs = reinterpret_cast<const void*>(GetProcAddress(first, "menuCalls"));
        const uint8_t jmp[5] = {0xE9, 0x3B, 0, 0, 0}, relay[6] = {0xFF, 0x25, 0, 0, 0, 0};
        memcpy(page, jmp, 5);
        memcpy(page + 0x40, relay, 6);
        memcpy(page + 0x46, &theirs, 8);
        expect(!hookInstall(exe, page, detour, out, wrong, 4), "hooks: a function another module patched, with expected bytes: refused");
        s = logged();
        expect(has(s, "the bytes there are not the ones it expects (they are a jump into testplugin.asi)"),
               ("hooks: the log names the module the patch leads to: " + s).c_str());
        const int over = hookInstall(exe, page, detour, out, nullptr, 0);
        s = logged();
        expect(over > 0 && has(s, "which starts with a jump into testplugin.asi already"),
               ("hooks: without expected bytes it is hooked, and the log says what was there: " + s).c_str());
        hookRemove(over);
        // Bytes that look like a jump, but to memory with no code in it (another build's code, read in the middle)
        const uint8_t nowhere[5] = {0xE9, 0, 0, 1, 0};
        memcpy(page + 0x80, nowhere, 5);
        expect(!hookInstall(exe, page + 0x80, detour, out, wrong, 4) && has(logged(), "(another game build, or something changed them)"),
               "hooks: a jump to nowhere is not taken for another module's patch");
        // A hook of ViceHook's own (here the test program is ViceHook), through MinHook's way and the gate.
        const uint8_t one[6] = {0xB8, 1, 0, 0, 0, 0xC3};  // mov eax, 1; ret
        memcpy(page + 0x100, one, 6);
        void* way = nullptr;
        expect(gateOpen(page + 0x100, detour, &way) == MH_OK && !hookInstall(exe, page + 0x100, detour, out, one, 6) &&
                   has(logged(), "(they are a jump into reloadtest.exe)"),
               "hooks: the bytes differ because of ViceHook's own hook: the log names ViceHook's file");
        expect(!hookInstall(exe, page + 0x100, detour, out, nullptr, 0) && has(logged(), "ViceHook itself has hooked it"),
               "hooks: ViceHook's own hook, no expected bytes: refused, and the log says who has it");
        gateClose(page + 0x100);
        VirtualFree(page, 0, MEM_RELEASE);

        // Plain code that differs, and a function hooked without hookInstall (as ViceHook does for itself).
        static int (*volatile plain)(int) = [](int x) { volatile int y = x * 3; return y + 7; };
        void* const other = reinterpret_cast<void*>(plain);
        expect(!hookInstall(exe, other, detour, out, wrong, 4) && has(logged(), "(another game build, or something changed them)"),
               "hooks: bytes that differ and are no jump: the log says so");
        void* before = nullptr;
        const bool own = MH_CreateHook(other, detour, &before) == MH_OK;
        expect(own && !hookInstall(exe, other, detour, out, nullptr, 0) && has(logged(), "ViceHook itself has hooked it (one hook a function)"),
               "hooks: a function ViceHook has hooked for itself: refused, and the log says so");
        MH_RemoveHook(other);
    }
    // The menu registry: the plugin's page, read as a menu would, used, and a value kept.
    auto pageNow = [] {
        int ids[8];
        return menuPageList(ids, 8) == 1 ? ids[0] : 0;
    };
    const int page1 = pageNow();
    char title[64] = {}, label[64] = {};
    VhMenuItem info{sizeof(VhMenuItem)};
    const int items = menuPageInfo(page1, title, sizeof(title));
    const int kind = menuItemInfo(page1, 2, &info, label, sizeof(label), nullptr, 0);
    expect(page1 > 0 && items == 3 && !strcmp(title, "Test plugin") && kind == VH_ITEM_SLIDER && !strcmp(label, "Speed") &&
               info.value == 5 && info.min == 0 && info.max == 10 && !info.callback,
           "menu: the plugin's page and items, read as a menu reads them");
    auto calls = [](HMODULE m) { return reinterpret_cast<int (*)()>(GetProcAddress(m, "menuCalls"))(); };
    const uint32_t v0 = menuRegistryVersion();
    expect(menuItemUse(page1, 0, 0) && menuItemUse(page1, 1, 1) && menuItemUse(page1, 2, 42) && calls(first) == 100 + 201 + 310,
           "menu: using an item calls the plugin (a slider's value is kept in range: 42 became 10)");
    menuItemInfo(page1, 1, &info, nullptr, 0, nullptr, 0);
    expect(info.value == 1 && menuRegistryVersion() != v0, "menu: a toggle's new value is kept, and the registry says it changed");
    expect(menuItemSet(page1, 2, -5) && menuItemInfo(page1, 2, &info, nullptr, 0, nullptr, 0) == VH_ITEM_SLIDER && info.value == 0,
           "menu: the plugin sets a value (clamped)");
    expect(menuPageOpen(page1) && menuTakeOpen() == page1 && menuTakeOpen() == 0, "menu: a page the plugin asks to open is taken once");
    VhMenuItem bad{sizeof(VhMenuItem), VH_ITEM_CHOICE, "No options"};
    expect(menuItemAdd(page1, &bad) == -1 && menuPageAdd(nullptr, "") == 0 && menuItemAdd(999, &info) == -1,
           "menu: a choice without options, an empty title, an unknown page are refused");
    {   // Two pages of another module: each kind's values, what a menu may use, a callback that faults, and the clean-up
        static HMODULE mod = reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x53000));
        static int used, usedPage, usedItem, usedValue;
        auto use = [](int page, int item, int value, void* ctx) { ++*static_cast<int*>(ctx), usedPage = page, usedItem = item, usedValue = value; };
        auto item = [](int k, const char* text, VhMenuCallback fn = nullptr) {
            VhMenuItem i{sizeof(VhMenuItem), k, text};
            i.callback = fn, i.ctx = &used;
            return i;
        };
        const int a = menuPageAdd(mod, "A"), b = menuPageAdd(mod, "B");
        VhMenuItem choice = item(VH_ITEM_CHOICE, "Colour", use), link = item(VH_ITEM_LINK, "To B", use), note = item(VH_ITEM_INFO, "Note", use);
        VhMenuItem slide = item(VH_ITEM_SLIDER, "Size", use), toggle = item(VH_ITEM_TOGGLE, "Lights");
        choice.options = "red\ngreen\nblue", choice.value = 9;
        link.link = b;
        slide.min = -5, slide.max = 5, slide.step = 1, slide.value = -99;
        VhMenuItem noLink = link, noStep = slide, crossed = slide, small = choice;
        noLink.link = 999, noStep.step = 0, crossed.min = 6, small.size--;
        const bool made = menuItemAdd(a, &choice) == 0 && menuItemAdd(a, &link) == 1 && menuItemAdd(a, &note) == 2 && menuItemAdd(a, &slide) == 3 &&
                          menuItemAdd(a, &toggle) == 4;
        auto kindOnly = item(VH_ITEM_INFO + 1, "No kind"), below = item(VH_ITEM_ACTION - 1, "No kind"), blank = item(VH_ITEM_ACTION, "");
        const uint32_t before = menuRegistryVersion();
        expect(made && menuItemAdd(a, &noLink) == -1 && menuItemAdd(a, &noStep) == -1 && menuItemAdd(a, &crossed) == -1 && menuItemAdd(a, &small) == -1 &&
                   menuItemAdd(a, &kindOnly) == -1 && menuItemAdd(a, &below) == -1 && menuItemAdd(a, &blank) == -1 && menuItemAdd(a, nullptr) == -1 &&
                   menuPageInfo(a, nullptr, 0) == 5 && menuRegistryVersion() == before,
               "menu: a link to no page, a slider without a step or with its ends crossed, a short struct, an unknown kind and no label are refused and add nothing");
        auto value = [&](int i) {
            VhMenuItem o{sizeof(VhMenuItem)};
            return menuItemInfo(a, i, &o, nullptr, 0, nullptr, 0) < 0 ? -1000 : o.value;
        };
        const bool first3 = value(0) == 2 && value(3) == -5;
        const bool set = menuItemSet(a, 0, 1) && value(0) == 1 && menuItemSet(a, 0, -1) && value(0) == 0 && menuItemSet(a, 3, 99) && value(3) == 5 &&
                         menuItemSet(a, 4, 55) && value(4) == 1;
        const uint32_t v1 = menuRegistryVersion();
        const bool told = v1 != before;
        const bool same = menuItemSet(a, 3, 5) && menuItemSet(a, 4, 1) && menuRegistryVersion() == v1;
        expect(first3 && set && told && same && used == 0 && !menuItemSet(a, 5, 1) && !menuItemSet(a, -1, 1) && !menuItemSet(999, 0, 1) && menuRegistryVersion() == v1,
               "menu: menuItemSet keeps a choice, a slider and a toggle in range and calls no callback; the version changes with a value, not when it is the same");
        const bool picked = menuItemUse(a, 0, 7) && used == 1 && usedPage == a && usedItem == 0 && usedValue == 2 && value(0) == 2;
        expect(picked && !menuItemUse(a, 1, 0) && !menuItemUse(a, 2, 0) && !menuItemUse(a, 5, 0) && !menuItemUse(a, -1, 0) && !menuItemUse(999, 0, 0) && used == 1 &&
                   menuItemUse(a, 4, 0) && value(4) == 0 && used == 1,
               "menu: menuItemUse gives the callback the value it kept; a link, a note and an unknown item are refused; an item without a callback is fine");
        char l[4] = "", o[6] = "";
        VhMenuItem out{sizeof(VhMenuItem)}, tooSmall{sizeof(VhMenuItem) - 1};
        expect(menuItemInfo(a, 0, &out, l, sizeof(l), o, sizeof(o)) == VH_ITEM_CHOICE && !strcmp(l, "Col") && !strcmp(o, "red\ng") && !out.label && !out.options &&
                   !out.callback && !out.ctx && menuItemInfo(a, 0, &tooSmall, nullptr, 0, nullptr, 0) == -1 && menuItemInfo(a, 0, nullptr, nullptr, 0, nullptr, 0) == -1 &&
                   menuItemInfo(a, 5, &out, nullptr, 0, nullptr, 0) == -1,
               "menu: menuItemInfo cuts the texts to their buffers and gives no pointer of the plugin's");
        {   // A page that is filled again keeps its id and its place, and one that is taken out leaves the others
            const int c = menuPageAdd(mod, "C"), d = menuPageAdd(mod, "D");
            VhMenuItem row = item(VH_ITEM_ACTION, "Row", use);
            menuItemAdd(c, &row), menuItemAdd(c, &row);
            const uint32_t w0 = menuRegistryVersion();
            const bool cleared = menuPageClear(c) && menuPageInfo(c, nullptr, 0) == 0 && menuRegistryVersion() != w0 && !menuItemUse(c, 0, 0);
            const uint32_t w1 = menuRegistryVersion();
            const bool twice = menuPageClear(c) && menuRegistryVersion() == w1 && menuItemAdd(c, &row) == 0;
            int all[8];
            const bool place = menuPageList(all, 8) == 5 && all[3] == c && all[4] == d;
            expect(cleared && twice && place && used == 1, "menu: menuPageClear takes the items out, and the page keeps its id and its place");
            const uint32_t w2 = menuRegistryVersion();
            const bool gone = menuPageOpen(c) && menuPageRemove(c) && menuRegistryVersion() != w2 && menuTakeOpen() == 0 && menuPageInfo(c, nullptr, 0) == -1;
            const uint32_t w3 = menuRegistryVersion();
            expect(gone && !menuPageRemove(c) && !menuPageClear(c) && menuRegistryVersion() == w3 && menuPageInfo(d, nullptr, 0) == 0 && menuPageRemove(d) &&
                       menuPageList(nullptr, 0) == 3,
                   "menu: menuPageRemove takes one page out; a page that is gone is refused and changes nothing");
        }
        const bool last = menuPageOpen(a) && menuPageOpen(b) && !menuPageOpen(999) && menuTakeOpen() == b && menuTakeOpen() == 0;
        VhMenuItem boom = item(VH_ITEM_ACTION, "Boom", [](int, int, int, void*) { *reinterpret_cast<volatile int*>(static_cast<uintptr_t>(0x10)) = 1; });
        const int at = menuItemAdd(b, &boom);
        const bool asked = menuPageOpen(b);
        const uint32_t v2 = menuRegistryVersion();
        const bool faulted = !menuItemUse(b, at, 0);
        expect(last && at == 0 && asked && faulted && menuPageInfo(b, nullptr, 0) == -1 && menuPageInfo(a, nullptr, 0) == 5 && menuRegistryVersion() != v2 && menuTakeOpen() == 0,
               "menu: the last page asked for opens; a callback that faults removes its page only, and a page that is gone doesn't open");
        const bool open = menuPageOpen(a);
        const uint32_t v3 = menuRegistryVersion();
        menuDrop(mod);
        const uint32_t v4 = menuRegistryVersion();
        menuDrop(mod);
        expect(open && menuTakeOpen() == 0 && pageNow() == page1 && v4 != v3 && menuRegistryVersion() == v4, "menu: an unloaded module's pages go, the other plugin's stays");
    }
    wchar_t raw[MAX_PATH];
    g_modNameW(first, raw, MAX_PATH);
    expect(_wcsnicmp(raw, g_shadowRoot.c_str(), g_shadowRoot.size()) == 0, "loaded from a copy");

    auto pathW = reinterpret_cast<DWORD (*)(wchar_t*, DWORD)>(GetProcAddress(first, "pluginPathW"));
    auto pathA = reinterpret_cast<DWORD (*)(char*, DWORD)>(GetProcAddress(first, "pluginPathA"));
    wchar_t w[MAX_PATH];
    DWORD n = pathW(w, MAX_PATH);
    expect(n == original.size() && original == w, "the plugin sees its mods folder path (W)");
    char a[MAX_PATH], want[MAX_PATH];
    WideCharToMultiByte(CP_ACP, 0, original.c_str(), -1, want, MAX_PATH, nullptr, nullptr);
    n = pathA(a, MAX_PATH);
    expect(n == strlen(want) && strcmp(a, want) == 0, "the plugin sees its mods folder path (A)");
    SetLastError(0);
    n = pathW(w, 5);
    expect(n == 5 && wcslen(w) == 4 && GetLastError() == ERROR_INSUFFICIENT_BUFFER, "a short buffer truncates as Windows does");
    wchar_t exe[MAX_PATH];
    expect(GetModuleFileNameW(nullptr, exe, MAX_PATH) > 0 && wcsstr(exe, L"reloadtest"), "other modules are untouched");

    expect(CopyFileW(argv[1], original.c_str(), FALSE) != 0, "the original can be overwritten while loaded");
    keyboardHandlerRegister(reinterpret_cast<KeyboardHandler>(GetProcAddress(first, "pluginPathW")));  // never called
    keyboardHandlerRegister(dummyKeys);
    unloadHandlerRegister(first, unloadA);
    unloadHandlerRegister(first, nullptr);
    unloadHandlerRegister(first, unloadFaults);
    unloadHandlerRegister(first, unloadB);
    unloadHandlerRegister(first, reinterpret_cast<void (*)()>(GetProcAddress(first, "onUnload")));
    unloadHandlerRegister(GetModuleHandleW(nullptr), unloadB);  // not a plugin: never run
    // Scripts of the plugin: two that run, one that faults, one that is still waiting for its first frame. One fault of a
    // script and one of a menu callback count, and take only that script and that page.
    static int pluginRuns[3];
    scriptRegister(first, [] { for (;;) { pluginRuns[0]++; scriptWait(0); } });
    scriptRegisterAdditionalThread(first, [] { for (;;) { pluginRuns[1]++; scriptWait(0); } });
    scriptRegisterAdditionalThread(first, [] { *reinterpret_cast<volatile int*>(static_cast<uintptr_t>(0x10)) = 1; });
    runScripts();
    const int faultsScript = g_plugins[0].faults;
    const int itsPage = pageNow(), boomPage = menuPageAdd(first, "Boom");
    VhMenuItem boomItem{sizeof(VhMenuItem), VH_ITEM_ACTION, "Boom"};
    boomItem.callback = [](int, int, int, void*) { *reinterpret_cast<volatile int*>(static_cast<uintptr_t>(0x10)) = 1; };
    const bool boomed = menuItemAdd(boomPage, &boomItem) == 0 && !menuItemUse(boomPage, 0, 0);
    expect(g_plugins[0].module == first && faultsScript == 1 && boomed && g_plugins[0].faults == 2 && !g_plugins[0].off && menuPageInfo(boomPage, nullptr, 0) == -1 &&
               itsPage > 0 && menuPageInfo(itsPage, nullptr, 0) > 0 && g_scripts.size() == 2,
           "faults: a plugin's script and its menu callback each count one; its other scripts and its other page stay");
    runScripts();
    scriptRegisterAdditionalThread(first, [] { for (;;) { pluginRuns[2]++; scriptWait(0); } });
    reloadPlugins();
    runScripts();
    runScripts();
    expect(pluginRuns[0] == 2 && pluginRuns[1] == 2 && pluginRuns[2] == 0 && g_scripts.empty() && g_pending.empty(),
           "scriptRegisterAdditionalThread: a reload ends every script of the unloaded plugin, one that hasn't started too");
    expect(g_unloadOrder == "AfB", "unload handlers ran once, in order, past the one that faulted");
    expect(g_unloadModule == first && !g_current, "an unload handler runs as a script of its module");
    expect(!g_unloadWaited, "scriptWait returns at once in an unload handler");
    expect(env("VH_TEST_DETACH") == "after onUnload", "the plugin's unload handler ran before its DLL_PROCESS_DETACH");
    expect(g_plugins.size() == 1, "one plugin after the reload");
    HMODULE second = g_plugins.empty() ? nullptr : g_plugins[0].module;
    wchar_t raw2[MAX_PATH] = {};
    if (second) g_modNameW(second, raw2, MAX_PATH);
    expect(wcscmp(raw, raw2) != 0, "the reload loaded a fresh copy");
    expect(second && onLoads(second) == 1, "ViceHookOnLoad ran once after the reload loaded it again");
    expect(GetModuleHandleW(raw) == nullptr, "the old copy is unloaded");
    expect(g_keyboard.size() == 1 && g_keyboard[0] == dummyKeys, "the old plugin's keyboard handler is dropped");
    expect(pingPong() == 1, "events: after a reload only the new copy answers (the old copy's subscription went with it)");
    {
        int (*volatile call)(int) = addTen;
        expect(call(2) == 12, "hooks: a reload removed the unloaded plugin's hook (the function is as it was)");
    }
    {   // Time per plugin per frame: a 7 ms event handler each frame is over 5 ms, and named once
        int which = -1;
        char nm[64];
        uint32_t err;
        for (int i = 0; i < getPluginCount(); i++)
            if (getPluginInfo(i, nm, sizeof(nm), &err) > 0 && !strcmp(nm, "testplugin.asi")) which = i;
        for (int i = 0; i < 40; i++) eventEmit("slow", "{}"), eventsTick(false), pluginTimesTick();
        float most = 0;
        const float avg = getPluginTime(which, &most);
        expect(avg > 5 && most >= 6 && g_plugins[0].slowSaid && getPluginTime(99, nullptr) == -1 &&
                   pluginTimesText().find("testplugin.asi") != std::string::npos,
               "perf: a plugin's time per frame, over 5 ms here, flagged; console perf lists it");
        // One stalled frame on a busy PC raises the average, so wait for it. 300 frames bring even 20 s under 1 ms
        for (int i = 0; i < 300 && getPluginTime(which, nullptr) >= 1; i++) pluginTimesTick();
        expect(getPluginTime(which, nullptr) < 1, "perf: back near 0 once the slow handler stops");
    }
    {   // Fault isolation: the new copy's "boom" handler faults (1), two more faults switch the plugin off.
        HMODULE now = g_plugins.empty() ? nullptr : g_plugins[0].module;
        uint32_t err = 1;
        char nm[64];
        const int screen = layerBegin(0);
        layerEnd();
        const bool shown = phoneScreenLayer(screen, now);
        eventEmit("boom", "{}");
        eventsTick(false);
        getPluginInfo(0, nm, sizeof(nm), &err);
        const bool still = err == 0 && !g_plugins[0].off && g_plugins[0].faults == 1, stillShown = phoneScreenLayerNow() == screen;
        pluginFault(now, "a test");
        pluginFault(now, "a test");
        int which = -1;
        for (int i = 0; i < getPluginCount(); i++) {
            getPluginInfo(i, nm, sizeof(nm), &err);
            if (!strcmp(nm, "testplugin.asi")) which = i;
        }
        getPluginInfo(which, nm, sizeof(nm), &err);
        expect(still && err == VH_PLUGIN_SWITCHED_OFF && g_plugins[0].off && pingPong() == 0,
               "faults: a faulting event handler counts; the third fault switches the plugin off (getPluginInfo says so, its events go)");
        expect(shown && stillShown && phoneScreenLayerNow() == 0, "faults: the third fault takes the plugin's layer off the phone's screen");
        layerFree(screen);
        reloadPlugins();
        getPluginInfo(which, nm, sizeof(nm), &err);
        expect(err == 0 && pingPong() == 1, "faults: a reload gives it a fresh start");
    }
    expect(pageNow() != 0 && pageNow() != page1 && menuPageInfo(page1, nullptr, 0) == -1,
           "menu: after a reload the old copy's page is gone and the new copy's is there");
    {   // The conformance plugin, loaded under this host: it finds every export of sdk/abi/exports.txt
        std::wstring asi = argv[1];
        asi = asi.substr(0, asi.find_last_of(L"\\/") + 1) + L"ViceHookConformance.asi";
        std::wstring report = asi.substr(0, asi.find_last_of(L"\\/") + 1) + L"ViceHook-conformance.txt";
        DeleteFileW(report.c_str());
        HMODULE c = LoadLibraryW(asi.c_str());
        for (int i = 0; i < 3; i++) runScripts();
        std::string text;
        if (FILE* f = _wfopen(report.c_str(), L"rb")) {
            char b[8192];
            text.assign(b, fread(b, 1, sizeof(b), f));
            fclose(f);
        }
        int have = 0, all = -1;  // the behaviour checks need the game: only the export count counts here
        if (size_t at = text.find("\nPASS "); at != std::string::npos) sscanf(text.c_str() + at, "\nPASS %d of %d", &have, &all);
        expect(c && have == all && have > 70,
               "conformance plugin: every listed export is present under this build");
        if (c) scriptUnregister(c), purgeDead();
    }

    reloadPlugins();  // the earlier copy folder is free now
    expect(g_unloadOrder == "AfB" && env("VH_TEST_DETACH") == "no onUnload" && g_unload.size() == 1,
           "unload handlers are forgotten with their plugin: the next reload runs none");
    {   // requestPluginReload: any code may call it, so nothing is unloaded inside the call. The next tick reloads, once
        g_frameCount = [](NativeContext* c) { static int frame; c->ret[0] = ++frame; };
        g_thisThread = [](NativeContext* c) { c->ret[0] = 1; };
        g_chosen = 1, g_chosenSeen = 0, g_acCheckedAt = GetTickCount64();
        const HMODULE was = g_plugins.empty() ? nullptr : g_plugins[0].module;
        unloadHandlerRegister(was, unloadCounts);
        requestPluginReload();
        requestPluginReload();
        expect(was && g_plugins.size() == 1 && g_plugins[0].module == was && !g_unloads, "requestPluginReload: the plugins stay loaded until the tick");
        tickGuarded();
        expect(g_unloads == 1 && g_plugins.size() == 1 && onLoads(g_plugins[0].module) == 1, "requestPluginReload: the next tick unloads the plugin and loads it again");
        if (!g_plugins.empty()) unloadHandlerRegister(g_plugins[0].module, unloadCounts);
        const int64_t frame = g_lastFrame;
        tickGuarded();
        expect(g_lastFrame == frame + 1 && g_unloads == 1 && g_plugins.size() == 1, "requestPluginReload: asked twice before a tick, it is one reload");
        reloadPlugins();
        expect(g_unloads == 2, "requestPluginReload: the handler that counts was there for the second tick");
        g_frameCount = g_thisThread = nullptr, g_chosen = -1;
    }
    for (auto& p : g_plugins) FreeLibrary(p.module);
    g_plugins.clear();
    sweepShadows();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_shadowRoot + L"\\*-*").c_str(), &fd);
    expect(h == INVALID_HANDLE_VALUE, "copies swept once unloaded");
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    // An ASI loader (a PC build) loaded the .asi from the mods folder itself: ViceHook does not load it again.
    HMODULE byLoader = LoadLibraryW(original.c_str());
    expect(byLoader && loadPlugins() == 0 && g_plugins.empty(), "an .asi already loaded by an ASI loader is not loaded twice");
    expect(byLoader && onLoads(byLoader) == 0, "ViceHookOnLoad is not called for an .asi ViceHook didn't load");
    if (byLoader) FreeLibrary(byLoader);
    // EngineHook loads it before the game and never touches it again: it is taken over, and a reload makes it a plugin
    // like any other.
    g_engineHook = true;
    HMODULE byEngine = LoadLibraryW(original.c_str());
    expect(byEngine && loadPlugins() == 1 && g_plugins.size() == 1 && g_plugins[0].module == byEngine && onLoads(byEngine) == 1,
           "EngineHook: an .asi it loaded is taken over, and its ViceHookOnLoad is called once");
    reloadPlugins();
    expect(!GetModuleHandleW(original.c_str()) && g_plugins.size() == 1 && onLoads(g_plugins[0].module) == 1,
           "EngineHook: a reload unloads that one and loads a fresh copy");
    for (auto& p : g_plugins) FreeLibrary(p.module);
    g_plugins.clear();
    byEngine = LoadLibraryW(original.c_str());
    HMODULE again = LoadLibraryW(original.c_str());  // something else holds it too
    loadPlugins();
    reloadPlugins();
    expect(byEngine && again == byEngine && g_plugins.empty() && GetModuleHandleW(original.c_str()) == byEngine,
           "EngineHook: one that something else holds too stays in memory after a reload, and isn't started twice");
    if (again) FreeLibrary(again);
    g_kept.clear();
    {   // The checks before a load count for EngineHook's too. What they leave out stays in memory, isn't started, and is
        // started by a later look once nothing holds it back.
        uint32_t err = 0;
        char why[512] = "", file[64];
        auto state = [&](HMODULE m) {  // the one entry's error, or 1 when the module's start was called all the same
            err = 0, why[0] = 0;
            if (getPluginCount() != 1 || getPluginInfo(0, file, sizeof(file), &err) <= 0) return 2u;
            getPluginNeeds(0, why, sizeof(why));
            return GetModuleHandleW(original.c_str()) == m && g_plugins.empty() && !onLoads(m) ? err : 1u;
        };
        auto guard = [] { modGuardStart(L"", L"", nullptr, nullptr), modGuardStart(g_dir, g_shadowRoot, nullptr, g_modNameW); };  // a new start of the game
        const std::wstring ini = original.substr(0, original.rfind(L'.')) + L".manifest.ini";
        byEngine = LoadLibraryW(original.c_str());
        WritePrivateProfileStringW(L"plugin", L"min_vicehook", L"99.0.0", ini.c_str());
        for (int look = 0; look < 2; look++) {
            look ? reloadPlugins() : static_cast<void>(loadPlugins());
            expect(byEngine && state(byEngine) == VH_PLUGIN_NEEDS && strstr(why, "needs ViceHook 99.0.0 or newer"),
                   look ? "EngineHook: a reload doesn't start that one either" : "EngineHook: one that needs a newer ViceHook isn't started, and the list says why");
        }
        DeleteFileW(ini.c_str());
        reloadPlugins();
        expect(g_plugins.size() == 1 && g_plugins[0].module == byEngine && onLoads(byEngine) == 1, "EngineHook: with nothing missing any more a reload starts it, once");

        const std::wstring aside = g_dir + L"\\ViceHook-setaside.txt";
        guard();
        modGuardCrash(reinterpret_cast<const void*>(GetProcAddress(byEngine, "crashNow")));
        for (auto& p : g_plugins) FreeLibrary(p.module);
        g_plugins.clear();
        byEngine = LoadLibraryW(original.c_str());  // the next start of the game
        guard();
        loadPlugins();
        expect(byEngine && state(byEngine) == VH_PLUGIN_SET_ASIDE && strstr(why, "it crashed the game at "), "EngineHook: one that is set aside isn't started, and the list says why");
        expect(turnPluginOn(file) == 1, "EngineHook: it is turned back on by its name");
        modGuardSafeSet(true);
        guard();
        modGuardSafeLook(hookIniPath(), 0, [](int) { return false; });
        loadPlugins();
        expect(state(byEngine) == VH_PLUGIN_HELD, "EngineHook: safe mode leaves it out of the start");
        modGuardSafeSet(false);
        guard();
        modGuardSafeLook(hookIniPath(), 0, [](int) { return false; });
        loadPlugins();
        expect(g_plugins.size() == 1 && g_plugins[0].module == byEngine && onLoads(byEngine) == 1, "EngineHook: without safe mode it is started, once");
        for (auto& p : g_plugins) FreeLibrary(p.module);
        g_plugins.clear();
        modGuardStart(L"", L"", nullptr, nullptr);
        DeleteFileW(aside.c_str());
        WritePrivateProfileStringW(L"safe", nullptr, nullptr, hookIniPath().c_str());
    }
    g_engineHook = false;
    // A ViceHookOnLoad that faults (the first load's start thread has no other guard): caught, the plugin stays loaded.
    SetEnvironmentVariableA("VH_TEST_ONLOAD_FAULT", "1");
    expect(loadPlugins() == 1 && onLoads(g_plugins[0].module) == 1, "a ViceHookOnLoad that faults is caught");
    SetEnvironmentVariableA("VH_TEST_ONLOAD_FAULT", nullptr);
    expect(!t_rowModule, "after that fault no plugin counts as running");
    // A pause row without a function, added in the last statement of ViceHookOnLoad, goes with its plugin.
    auto pauseRows = [] {
        VhPauseRowInfo info;
        int n = 0;
        for (int id = 1; id <= 16; id++) n += pauseRowInfo(id, &info) ? 1 : 0;
        return n;
    };
    pauseHooksForTest(false);  // no game here: as before ViceHook has searched one, so the row waits
    SetEnvironmentVariableA("VH_TEST_ONLOAD_ROW", "1");
    reloadPlugins();
    SetEnvironmentVariableA("VH_TEST_ONLOAD_ROW", nullptr);
    const int added = pauseRows();
    reloadPlugins();
    expect(added == 1 && pauseRows() == 0, "a pause row from the last statement of ViceHookOnLoad goes when its plugin is unloaded");
    pauseHooksForTest();
    for (auto& p : g_plugins) FreeLibrary(p.module);
    g_plugins.clear();
    DeleteFileW(original.c_str());

    // A plugin built for another ViceHook build: SpawnLab.asi (built beside testplugin.asi) under a ViceHook.dll that
    // lacks its imports (testplugin.asi under that name) fails with Windows error 127, and the log says what it needs.
    std::wstring built(argv[1]), lab = g_dir + L"\\SpawnLab.asi", hostDir = std::wstring(tmp) + L"vh-reloadtest-host",
                 fake = hostDir + L"\\ViceHook.dll", log = g_dir + L"\\ViceHook.log";
    built.resize(built.find_last_of(L"\\/") + 1);
    CreateDirectoryW(hostDir.c_str(), nullptr);
    if (CopyFileW(argv[1], fake.c_str(), FALSE) && CopyFileW((built + L"SpawnLab.asi").c_str(), lab.c_str(), FALSE)) {
        g_self = LoadLibraryW(fake.c_str());  // plugins bind to the ViceHook.dll already loaded, by its name
        g_log = _wfsopen(log.c_str(), L"w", _SH_DENYNO);
        loadPlugins();
        fclose(g_log);
        g_log = nullptr;
        std::string text;
        if (FILE* f = _wfopen(log.c_str(), L"r")) {
            char b[1024];
            while (fgets(b, sizeof(b), f)) text += b;
            fclose(f);
        }
        uint32_t err = 0;
        getPluginInfo(0, nullptr, 0, &err);
        expect(g_self && err == ERROR_PROC_NOT_FOUND, "a plugin missing ViceHook imports: getPluginInfo gives error 127");
        size_t at = text.find("plugin SpawnLab.asi did not load"), npos = std::string::npos;
        std::string line = at == npos ? "no log line for SpawnLab.asi" : text.substr(at, text.find('\n', at) - at);
        expect(line.find("(Windows error 127): it needs ") != npos &&
                   line.find(", which this ViceHook doesn't have (it was built for another ViceHook build)") != npos,
               ("the log names what it needs: " + line).c_str());
        FreeLibrary(g_self);
        DeleteFileW(log.c_str());
    } else {
        printf("skip a plugin missing ViceHook imports: no SpawnLab.asi beside %ls\n", argv[1]);
    }
    DeleteFileW(fake.c_str());
    RemoveDirectoryW(hostDir.c_str());
    DeleteFileW(lab.c_str());

    // B87: two plugins with one code each have their own .ini and log, named after their file in the mods folder and not
    // after the copy they run from. A handler whose last statement is modLog still writes to its plugin's log.
    {
        const wchar_t* stems[] = {L"\\ownone", L"\\owntwo"};
        const char* said[] = {"one", "two"};
        for (auto s : stems) {
            CopyFileW(argv[1], (g_dir + s + L".asi").c_str(), FALSE);
            DeleteFileW((g_dir + s + L".ini").c_str()), DeleteFileW((g_dir + s + L".log").c_str());
        }
        reloadPlugins();
        int took = 0;
        for (auto& p : g_plugins) {
            wchar_t path[MAX_PATH] = {};
            GetModuleFileNameW(p.module, path, MAX_PATH);
            auto own = reinterpret_cast<BOOL (*)(const char*)>(GetProcAddress(p.module, "ownFiles"));
            for (int i = 0; i < 2; i++)
                if (own && _wcsicmp(path, (g_dir + stems[i] + L".asi").c_str()) == 0) took += own(said[i]) ? 1 : 0;
        }
        const DWORD was = g_tickThread;
        g_tickThread = GetCurrentThreadId();
        eventEmit("lastline", "{\"last\":1}");
        eventsTick(false);
        g_tickThread = was;
        // A row's function that ends in configSet, on the menu's own thread
        bool cleared = true;
        for (auto& p : g_plugins)
            if (auto row = reinterpret_cast<void (*)(int, void*)>(GetProcAddress(p.module, "ownRow")))
                std::thread([&] { pauseRowCall(row, 1, const_cast<char*>("picked"), p.module), cleared = cleared && !callbackModule(); }).join();
        modFilesReread();  // written now
        auto text = [](const std::wstring& path) {
            std::string t;
            if (FILE* f = _wfopen(path.c_str(), L"rb")) {
                char b[4096];
                t.assign(b, fread(b, 1, sizeof(b), f));
                fclose(f);
            }
            return t;
        };
        int inis = 0, logs = 0, last = 0;
        for (int i = 0; i < 2; i++) {
            inis += text(g_dir + stems[i] + L".ini") == std::string("[own]\r\nwho=") + said[i] + "\r\nrow=picked\r\n";
            const std::string log = text(g_dir + stems[i] + L".log");
            logs += log.find(std::string("] ") + said[i] + "\r\n") == 24;  // after "[date time"
            last += log.find("] {\"last\":1}\r\n") != std::string::npos;
        }
        expect(took == 2 && inis == 2 && logs == 2, "own files: two plugins, two .ini files and two logs, beside their .asi");
        expect(inis == 2 && cleared, "own files: a row's function that ends in configSet saves to its own plugin's .ini");
        expect(last == 2, "own files: a handler that ends in modLog writes to its own plugin's log");
        expect(!configSet("own", "who", "nobody") && configGetInt("own", "who", 7) == 7 && !modLog("nobody"),
               "own files: a call that comes from no plugin is refused and gets its default");
        HMODULE owner = nullptr;
        for (auto& p : g_plugins)
            if (auto own = GetProcAddress(p.module, "ownFiles"))
                if (pluginOf(reinterpret_cast<const void*>(own)) == p.module) owner = p.module;
        expect(owner && !pluginOf(reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "Sleep"))) &&
                   !pluginOf(reinterpret_cast<const void*>(&reloadPlugins)) && !pluginOf(nullptr),
               "pluginOf: a plugin's code is that plugin's; Windows', ViceHook's own and none are nobody's");
        const int screen = layerBegin(0);
        layerEnd();
        const bool shown = phoneScreenLayer(screen, owner) && phoneScreenLayerNow() == screen;
        for (auto s : stems) DeleteFileW((g_dir + s + L".asi").c_str());
        reloadPlugins();
        expect(shown && phoneScreenLayerNow() == 0, "phone screen: a reload takes an unloaded plugin's layer off it");
        layerFree(screen);
        for (auto s : stems) DeleteFileW((g_dir + s + L".ini").c_str()), DeleteFileW((g_dir + s + L".log").c_str());
        DeleteFileW((g_dir + L"\\testplugin.log").c_str());
    }

    // B33: a plugin whose manifest asks for a newer ViceHook, an export ViceHook hasn't and a tool that isn't there is
    // not loaded; the plugin list says why. The same plugin without its manifest loads.
    {
        const std::wstring needs = g_dir + L"\\needs.asi", ini = g_dir + L"\\needs.manifest.ini";
        CopyFileW(argv[1], needs.c_str(), FALSE);
        FILE* f = _wfopen(ini.c_str(), L"w");
        if (f) fputs("[plugin]\nmin_vicehook = 99.0.0\nexports = noSuchExport\ntools = no-such-tool.exe\n", f), fclose(f);
        reloadPlugins();
        int at = -1;
        char name[64], why[512] = "";
        uint32_t err = 0;
        for (int i = 0; i < getPluginCount(); i++)
            if (getPluginInfo(i, name, sizeof(name), &err) > 0 && !strcmp(name, "needs.asi")) at = i;
        uint32_t needsErr = 0;
        if (at >= 0) getPluginInfo(at, name, sizeof(name), &needsErr);
        const int len = at >= 0 ? getPluginNeeds(at, why, sizeof(why)) : 0;
        printf("  needs.asi: error 0x%08X, %s\n", needsErr, why);
        expect(at >= 0 && needsErr == VH_PLUGIN_NEEDS && len > 0 && strstr(why, "needs ViceHook 99.0.0 or newer") &&
                   strstr(why, "noSuchExport") && strstr(why, "no-such-tool.exe"),
               "manifest: a plugin needing a newer ViceHook, a missing export and a missing tool isn't loaded; getPluginNeeds says each");
        const size_t loaded = g_plugins.size();
        DeleteFileW(ini.c_str());
        reloadPlugins();
        expect(g_plugins.size() == loaded + 1, "manifest: without it the same plugin loads");
        DeleteFileW(needs.c_str());
        reloadPlugins();
    }

    // B66: a plugin whose own code crashed is left out by the next load, with the reason, until it is turned back on or
    // its file changes. What a crash filter would do is done here by calling modGuardCrash with an address in the plugin.
    {
        const std::wstring bad = g_dir + L"\\Bad one.asi", host = g_dir + L"\\ViceLua.asi", aside = g_dir + L"\\ViceHook-setaside.txt",
                           sub = g_dir + L"\\ViceHookModules", inSub = sub + L"\\feature.asi";
        auto find = [](const char* file, uint32_t* err) {  // its place in the plugin list, -1 when it isn't there
            char name[64];
            for (int i = 0; i < getPluginCount(); i++)
                if (getPluginInfo(i, name, sizeof(name), err) > 0 && !strcmp(name, file)) return i;
            return -1;
        };
        auto codeOf = [](int entry) {
            for (Plugin& p : g_plugins)
                if (static_cast<int>(p.entry) == entry) return reinterpret_cast<void (*)()>(GetProcAddress(p.module, "crashNow"));
            return static_cast<void (*)()>(nullptr);
        };
        CopyFileW(argv[1], bad.c_str(), FALSE);
        CopyFileW(argv[1], host.c_str(), FALSE);
        CreateDirectoryW(sub.c_str(), nullptr);
        CopyFileW(argv[1], inSub.c_str(), FALSE);
        modGuardStart(g_dir, g_shadowRoot, nullptr, g_modNameW);  // g_self is freed by now, and a plugin may be at its address
        reloadPlugins();
        uint32_t err = 1;
        int at = find("Bad one.asi", &err);
        expect(at >= 0 && !err && find("feature.asi", &err) < 0, "crash guard: with nothing set aside the plugin loads, and mods\\ViceHookModules isn't looked into");
        expect(modGuardCrash(reinterpret_cast<const void*>(&reloadPlugins)).empty() &&
                   modGuardCrash(reinterpret_cast<const void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtClose"))).empty() &&
                   modGuardCrash(nullptr).empty() && GetFileAttributesW(aside.c_str()) == INVALID_FILE_ATTRIBUTES,
               "crash guard: a crash in the exe, in Windows or at no known place blames nobody");
        const std::string said = modGuardCrash(reinterpret_cast<const void*>(codeOf(at)));
        expect(said.find("sets Bad one.asi aside") != std::string::npos, ("crash guard: the report says so: " + said).c_str());
        reloadPlugins();
        char why[256] = "";
        at = find("Bad one.asi", &err);
        const size_t without = g_plugins.size();
        getPluginNeeds(at, why, sizeof(why));
        printf("  Bad one.asi: error 0x%08X, %s\n", err, why);
        expect(at >= 0 && err == VH_PLUGIN_SET_ASIDE && !codeOf(at) && strstr(why, "it crashed the game at Bad one.asi+0x"),
               "crash guard: the next load leaves it out and says what it did");
        expect(modGuardList().size() == 1 && !turnPluginOn("testplugin.asi") && turnPluginOn("bad ONE.asi") && !turnPluginOn("Bad one.asi"),
               "crash guard: it is turned back on by its name, once");
        reloadPlugins();
        at = find("Bad one.asi", &err);
        expect(at >= 0 && !err && g_plugins.size() == without + 1, "crash guard: turned back on it loads");
        reloadPlugins();
        at = find("Bad one.asi", &err);
        expect(at >= 0 && !err, "crash guard: the old crash doesn't set it aside again");

        modGuardCrash(reinterpret_cast<const void*>(codeOf(at)));
        HANDLE f = CreateFileW(bad.c_str(), GENERIC_READ | FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        FILETIME t{};
        if (f != INVALID_HANDLE_VALUE) GetFileTime(f, nullptr, nullptr, &t), t.dwHighDateTime++, SetFileTime(f, nullptr, nullptr, &t), CloseHandle(f);
        reloadPlugins();
        at = find("Bad one.asi", &err);
        expect(at >= 0 && !err && modGuardList().empty(), "crash guard: a new version of its file loads again by itself");

        Script script{};
        script.main = codeOf(at);
        expect(script.main && !runScriptMain(&script) && modGuardList().size() == 1 &&
                   modGuardList()[0].find("Bad one.asi: its script stopped on a crash at ") == 0,
               "crash guard: a script that faults in its plugin's code sets the plugin aside too");
        std::string line;
        modGuardCheck(L"other.asi", line);
        expect(line.empty() && modGuardCheck(L"Bad one.asi", line) == ModAside::no && modGuardList().empty(),
               "crash guard: a plugin reload in the same run tries a stopped script again");

        // the same on a new start, which modGuardStart is
        runScriptMain(&script);
        modGuardStart(g_dir, g_shadowRoot, nullptr, g_modNameW);
        reloadPlugins();
        at = find("Bad one.asi", &err);
        why[0] = 0;
        getPluginNeeds(at, why, sizeof(why));
        expect(at >= 0 && err == VH_PLUGIN_SET_ASIDE && !codeOf(at) && strstr(why, "its script stopped on a crash at Bad one.asi+0x"),
               "crash guard: a stopped script leaves the plugin out of the next start");

        // a list that can't be written: turned back on, the plugin loads in this run all the same
        SetFileAttributesW(aside.c_str(), FILE_ATTRIBUTE_READONLY);
        expect(turnPluginOn("Bad one.asi") == 2 && modGuardList().empty() && turnPluginOn("Bad one.asi") == 0,
               "crash guard: with a read-only list it is turned on for this run only, and that is said");
        for (int i = 0; i < 2; i++) reloadPlugins();
        at = find("Bad one.asi", &err);
        expect(at >= 0 && !err && codeOf(at), "crash guard: with a read-only list it loads, at each reload");
        modGuardStart(g_dir, g_shadowRoot, nullptr, g_modNameW);
        reloadPlugins();
        at = find("Bad one.asi", &err);
        expect(at >= 0 && err == VH_PLUGIN_SET_ASIDE, "crash guard: with a read-only list the next start leaves it out again");
        SetFileAttributesW(aside.c_str(), FILE_ATTRIBUTE_NORMAL);
        expect(turnPluginOn("Bad one.asi") == 1, "crash guard: with a list that can be written again it is turned on for good");
        reloadPlugins();
        at = find("Bad one.asi", &err);

        // three faults in a handler: switched off, and left out of the next start too
        HMODULE faulty = nullptr;
        for (Plugin& p : g_plugins)
            if (static_cast<int>(p.entry) == at) faulty = p.module;
        for (int i = 0; i < 2; i++) pluginFault(faulty, "an event handler");
        expect(faulty && modGuardList().empty(), "crash guard: two faults in a handler set nothing aside");
        pluginFault(faulty, "an event handler");
        expect(modGuardList().size() == 1 &&
                   modGuardList()[0].find("Bad one.asi: it was switched off after three faults, the last in an event handler (") == 0,
               "crash guard: a plugin switched off after three faults is set aside");
        reloadPlugins();
        at = find("Bad one.asi", &err);
        expect(at >= 0 && !err && modGuardList().empty(), "crash guard: a plugin reload in the same run tries it again");
        for (Plugin& p : g_plugins)
            if (static_cast<int>(p.entry) == at) faulty = p.module;
        for (int i = 0; i < 3; i++) pluginFault(faulty, "an event handler");
        modGuardStart(g_dir, g_shadowRoot, nullptr, g_modNameW);
        reloadPlugins();
        at = find("Bad one.asi", &err);
        expect(at >= 0 && err == VH_PLUGIN_SET_ASIDE, "crash guard: three faults leave it out of the next start");
        turnPluginOn("Bad one.asi");

        at = find("ViceLua.asi", &err);
        modGuardCrash(reinterpret_cast<const void*>(codeOf(at)));
        expect(modGuardList().size() == 1, "crash guard: a crash in ViceLua itself is noted");
        reloadPlugins();
        at = find("ViceLua.asi", &err);
        expect(at >= 0 && !err && modGuardList().empty(), "crash guard: ViceLua is named, but stays on");
        for (const std::wstring& p : {bad, host, inSub, aside}) DeleteFileW(p.c_str());
        RemoveDirectoryW(sub.c_str());
        reloadPlugins();
        modGuardStart(L"", L"", nullptr, nullptr);
    }

    // B67: safe mode loads nothing, by the ini line or the key, and the culprit search names the mod at fault and sets it
    // aside. Each modGuardStart is a new start of the game.
    {
        const std::wstring ini = g_dir + L"\\ViceHook.ini", one = g_dir + L"\\One.asi", two = g_dir + L"\\Two.asi",
                           scripts = g_dir + L"\\scripts", foo = scripts + L"\\foo", lua = foo + L"\\main.lua",
                           aside = g_dir + L"\\ViceHook-setaside.txt", search = g_dir + L"\\ViceHook-culprit.txt";
        auto start = [] {
            modGuardStart(L"", L"", nullptr, nullptr);
            return modGuardStart(g_dir, g_shadowRoot, nullptr, g_modNameW);
        };
        auto errorOf = [](const char* file) {
            char name[64];
            uint32_t err = 0;
            for (int i = 0; i < getPluginCount(); i++)
                if (getPluginInfo(i, name, sizeof(name), &err) > 0 && !strcmp(name, file)) return err;
            return ~0u;
        };
        auto noKey = [](int) { return false; };
        const bool hadIni = GetFileAttributesW(ini.c_str()) != INVALID_FILE_ATTRIBUTES;
        CopyFileW(argv[1], one.c_str(), FALSE);
        CopyFileW(argv[1], two.c_str(), FALSE);
        CreateDirectoryW(scripts.c_str(), nullptr);
        CreateDirectoryW(foo.c_str(), nullptr);
        if (FILE* f = _wfopen(lua.c_str(), L"wb")) fputs("-- a mod\n", f), fclose(f);

        start();
        expect(!modGuardSafeLook(ini, 'Q', noKey) && !modGuardSafeMode(), "safe mode: off without the line and the key");
        reloadPlugins();
        const size_t all = g_plugins.size();
        expect(all >= 2 && !errorOf("One.asi") && !errorOf("Two.asi") && !getModAside("scripts\\foo", nullptr, 0),
               "safe mode: off, every plugin loads and the Lua mod may run");
        modGuardSafeSet(true);
        expect(!modGuardSafeMode(), "safe mode: \"mods safe on\" counts from the next start");
        start();
        expect(modGuardSafeLook(ini, 0, noKey) && modGuardSafeMode(), "safe mode: on by the ini line");
        reloadPlugins();
        char why[256] = "";
        expect(g_plugins.empty() && errorOf("One.asi") == VH_PLUGIN_HELD && errorOf("Two.asi") == VH_PLUGIN_HELD &&
                   getModAside("scripts\\foo", why, sizeof(why)) == 2 && !strcmp(why, "safe mode is on"),
               "safe mode: no plugin is loaded, each is listed as held, and the Lua mod may not run");
        modGuardSafeSet(false);
        start();
        expect(modGuardSafeLook(ini, 'Q', [](int vk) { return vk == 'Q'; }) && modGuardSafeLook(ini, 'Q', noKey),
               "safe mode: on by the held key, and it stays on when the key is let go");
        reloadPlugins();
        expect(g_plugins.empty(), "safe mode: by the key no plugin is loaded either");
        start();
        modGuardSafeLook(ini, 'Q', noKey);
        reloadPlugins();
        expect(g_plugins.size() == all, "safe mode: the next start has every plugin back");

        for (const char* guilty : {"Two.asi", "scripts\\foo"}) {
            printf("  %s\n", modGuardCulprit("start").c_str());
            int starts = 0;
            bool held = false;
            for (; starts < 12 && modGuardList().empty() && GetFileAttributesW(search.c_str()) != INVALID_FILE_ATTRIBUTES; starts++) {
                start();
                reloadPlugins();
                const int state = getModAside(guilty, why, sizeof(why));
                if (state == 2) held = true;
                if (strstr(guilty, ".asi")) expect((errorOf(guilty) == VH_PLUGIN_HELD) == (state == 2), "culprit search: held is not loaded");
                printf("  %s\n", modGuardCulprit(state ? "good" : "bad").c_str());
            }
            const auto found = modGuardList();
            expect(found.size() == 1 && found[0].find(guilty) == 0 && held && GetFileAttributesW(search.c_str()) == INVALID_FILE_ATTRIBUTES,
                   (std::string("culprit search: it names ") + guilty + " after " + std::to_string(starts) + " starts").c_str());
            start();
            reloadPlugins();
            expect(getModAside(guilty, why, sizeof(why)) == 1 && !getModAside("One.asi", nullptr, 0) && !errorOf("One.asi"),
                   (std::string("culprit search: the next start leaves out only that one: ") + why).c_str());
            expect(turnPluginOn(guilty) == 1 && !getModAside(guilty, nullptr, 0), "culprit search: it is turned back on by its name");
        }
        modGuardCulprit("start");
        start();
        modGuardCulprit("stop");
        start();
        reloadPlugins();
        expect(g_plugins.size() == all && GetFileAttributesW(search.c_str()) == INVALID_FILE_ATTRIBUTES, "culprit search: stopped, every mod is back");
        for (const std::wstring& p : {one, two, lua, aside, search}) DeleteFileW(p.c_str());
        if (!hadIni) DeleteFileW(ini.c_str());
        RemoveDirectoryW(foo.c_str());
        RemoveDirectoryW(scripts.c_str());
        reloadPlugins();
        modGuardStart(L"", L"", nullptr, nullptr);
    }
    // Plugin hosts: a plugin (failstub.asi) whose init registers everything and then fails keeps none of it, and what it
    // registered itself before that goes on. The second host starts clean after the first one failed.
    {
        const std::wstring mine = g_dir, mods = std::wstring(tmp) + L"vh-reloadtest-fail", stub = mods + L"\\failstub.asi";
        uint8_t* const wasBase = g_base;
        CreateDirectoryW(mods.c_str(), nullptr);
        expect(CopyFileW((built + L"failstub.asi").c_str(), stub.c_str(), FALSE) == TRUE, "failed init: failstub.asi is there");
        g_dir = mods, g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
        enum { viseScript, viseKey, viseEvent, viseHook, viseTick, viseHud, shviScript, shviTick, shviKey, shviHook, ownScript, ownEvent, ownHook };
        auto of = [](const char* name) { return g_plugins.empty() ? nullptr : GetProcAddress(g_plugins[0].module, name); };
        auto ran = [&](int from, int to) {  // one letter a handler: x it ran, - it didn't
            auto count = reinterpret_cast<int (*)(int)>(of("failCount"));
            std::string s;
            for (int i = from; count && i <= to; i++) s += count(i) ? "x" : "-";
            return s;
        };
        auto pages = [] {
            int ids[64], n = std::min(menuPageList(ids, 64), 64), found = 0;
            char t[160];
            for (int i = 0; i < n; i++) found += menuPageInfo(ids[i], t, sizeof(t)) >= 0 && !strcmp(t, "Stub page");
            return found;
        };
        int (*volatile vise)(int) = failVise;
        int (*volatile shvi)(int) = failShvi;
        int (*volatile own)(int) = failOwn;
        auto poke = [&] {
            for (int i = 0; i < 4; i++) runScripts();
            const std::vector<KeyboardHandler> keys = g_keyboard;
            for (KeyboardHandler k : keys) k('A', 0, 0, FALSE, FALSE, FALSE, FALSE);
            vise(1), shvi(1), own(1);
        };
        auto ping = [] {
            fflush(stdout);
            eventEmit("stub.ping", "null");
            eventsTick(false);
        };
        for (const char* v : {"FAILSTUB_VISE", "FAILSTUB_SHVI", "FAILSTUB_SHUT", "FAILSTUB_UNLOADS"}) SetEnvironmentVariableA(v, nullptr);
        reloadPlugins();
        poke();
        printf("  both fail: registered %s, VISE %s, ScriptHook VI %s, own %s, %d pages\n", env("FAILSTUB_REGISTERED").c_str(),
               ran(viseScript, viseHud).c_str(), ran(shviScript, shviHook).c_str(), ran(ownScript, ownHook).c_str(), pages());
        expect(g_plugins.size() == 1 && env("FAILSTUB_REGISTERED") == "6", "failed init: the plugin is loaded and its init could register everything");
        expect(ran(viseScript, viseHud) == "------", "failed init: its VISE script, key, hook, tick and hud handlers don't run");
        expect(ran(shviScript, shviHook) == "----", "failed init: its ScriptHook VI script, tick, key and hook don't run");
        expect(vise(1) == 102 && shvi(1) == 203, "failed init: the functions its hosts hooked are the plain ones again");
        expect(ran(ownScript, ownScript) == "x" && ran(ownHook, ownHook) == "x" && own(1) == 608, "failed init: its own script and hook go on");
        expect(pages() == 0, "failed init: its menu page is gone");
        auto late = reinterpret_cast<int (*)()>(of("failLate"));
        const int refused = late ? late() : -2;
        printf("  registered late: %d of 6 refused\n", refused);
        expect(refused == 6, "failed init: registering through the table it kept is refused");
        poke();
        expect(ran(viseScript, viseHud) == "------" && vise(1) == 102, "failed init: and nothing of that runs");
        ping();
        expect(ran(viseEvent, viseEvent) == "-" && ran(ownEvent, ownEvent) == "x", "failed init: its VISE event handler isn't called, its own is");

        SetEnvironmentVariableA("FAILSTUB_SHVI", "ok");
        reloadPlugins();
        poke();
        ping();
        printf("  VISE fails, ScriptHook VI works: VISE %s, ScriptHook VI %s, own %s\n", ran(viseScript, viseHud).c_str(),
               ran(shviScript, shviHook).c_str(), ran(ownScript, ownHook).c_str());
        expect(ran(viseScript, viseHud) == "------" && ran(shviScript, shviHook) == "xxxx" && ran(ownScript, ownHook) == "xxx",
               "failed init: the second host starts clean and everything registered there runs");

        SetEnvironmentVariableA("FAILSTUB_SHVI", nullptr);
        SetEnvironmentVariableA("FAILSTUB_VISE", "ok");
        SetEnvironmentVariableA("FAILSTUB_SHUT", nullptr);
        reloadPlugins();
        printf("  a reload after ScriptHook VI worked: %s shvi_plugin_unload\n", env("FAILSTUB_UNLOADS").c_str());
        expect(env("FAILSTUB_SHUT").empty(), "shutdown: a plugin whose init failed had it then, not again at the reload");
        expect(env("FAILSTUB_UNLOADS") == "1", "shutdown: shvi_plugin_unload runs once, also when an unload is asked for inside it");
        poke();
        ping();
        printf("  VISE works: VISE %s, ScriptHook VI %s, own %s, %d pages\n", ran(viseScript, viseHud).c_str(), ran(shviScript, shviHook).c_str(),
               ran(ownScript, ownHook).c_str(), pages());
        // the last one is a HUD, which needs the overlay
        expect(ran(viseScript, viseHud) == "xxxxx-" && ran(shviScript, shviHook) == "----" && ran(ownScript, ownHook) == "xxx" && pages() == 1,
               "a plugin whose init works keeps all of it");
        DeleteFileW(stub.c_str());
        reloadPlugins();
        printf("  shutdown at the reload: %s\n", env("FAILSTUB_SHUT").c_str());
        expect(env("FAILSTUB_SHUT") == "1 joined", "shutdown: it can wait for its own thread that calls the host, and runs once");
        expect(g_plugins.empty() && vise(1) == 102 && shvi(1) == 203 && own(1) == 304 && pages() == 0, "and loses all of it with the module");
        SetEnvironmentVariableA("FAILSTUB_VISE", nullptr);
        RemoveDirectoryW(mods.c_str());
        g_dir = mine, g_base = wasBase;
    }
    CopyFileW(argv[1], (g_dir + L"\\asked.asi").c_str(), FALSE);
    g_reload = true;
    reloadAsked();
    expect(!g_reload && g_plugins.size() == 1, "a reload asked for later is done by the next tick");
    DeleteFileW((g_dir + L"\\asked.asi").c_str());
    reloadPlugins();
    loadReportTest(argv[1]);
    viseFolderTest(built);
    sweepShadows();
    RemoveDirectoryW(g_dir.c_str());
    RemoveDirectoryW(g_shadowRoot.c_str());
    hookCases(argv[1]);
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
