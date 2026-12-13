// Offline check of plugin loading and hot reload, no game: loads testplugin.asi
// from a copy, checks the path it sees for itself, overwrites the original
// while it is loaded, reloads.
//   reloadtest.exe <testplugin.asi>
#include "../src/core.cpp"

namespace {
int g_failed;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}
void dummyKeys(DWORD, WORD, BYTE, BOOL, BOOL, BOOL, BOOL) {}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { fprintf(stderr, "usage: reloadtest <testplugin.asi>\n"); return 2; }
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
    reloadPlugins();
    expect(g_plugins.size() == 1, "one plugin after the reload");
    HMODULE second = g_plugins.empty() ? nullptr : g_plugins[0].module;
    wchar_t raw2[MAX_PATH] = {};
    if (second) g_modNameW(second, raw2, MAX_PATH);
    expect(wcscmp(raw, raw2) != 0, "the reload loaded a fresh copy");
    expect(GetModuleHandleW(raw) == nullptr, "the old copy is unloaded");
    expect(g_keyboard.size() == 1 && g_keyboard[0] == dummyKeys, "the old plugin's keyboard handler is dropped");

    reloadPlugins();  // the earlier copy folder is free now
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
    if (byLoader) FreeLibrary(byLoader);
    DeleteFileW(original.c_str());
    RemoveDirectoryW(g_dir.c_str());
    RemoveDirectoryW(g_shadowRoot.c_str());
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
