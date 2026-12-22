// Offline check of plugin loading and hot reload, no game: loads testplugin.asi
// from a copy, checks the path it sees for itself, overwrites the original
// while it is loaded, reloads.
//   reloadtest.exe <testplugin.asi>
#include "../src/core.cpp"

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
std::string env(const char* name) {
    char b[64] = "";
    GetEnvironmentVariableA(name, b, sizeof(b));
    return b;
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
    if (argc < 2) { fprintf(stderr, "usage: reloadtest <testplugin.asi>\n"); return 2; }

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
    expect(loadPlugins() == 1, "one plugin loaded");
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
    reloadPlugins();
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
        for (int i = 0; i < 90; i++) pluginTimesTick();
        expect(getPluginTime(which, nullptr) < 1, "perf: back near 0 once the slow handler stops");
    }
    {   // Fault isolation: the new copy's "boom" handler faults (1), two more faults switch the plugin off.
        HMODULE now = g_plugins.empty() ? nullptr : g_plugins[0].module;
        uint32_t err = 1;
        char nm[64];
        eventEmit("boom", "{}");
        eventsTick(false);
        getPluginInfo(0, nm, sizeof(nm), &err);
        const bool still = err == 0 && !g_plugins[0].off && g_plugins[0].faults == 1;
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
    // A ViceHookOnLoad that faults (the first load's start thread has no other guard): caught, the plugin stays loaded.
    SetEnvironmentVariableA("VH_TEST_ONLOAD_FAULT", "1");
    expect(loadPlugins() == 1 && onLoads(g_plugins[0].module) == 1, "a ViceHookOnLoad that faults is caught");
    SetEnvironmentVariableA("VH_TEST_ONLOAD_FAULT", nullptr);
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
    loadReportTest(argv[1]);
    sweepShadows();
    RemoveDirectoryW(g_dir.c_str());
    RemoveDirectoryW(g_shadowRoot.c_str());
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
