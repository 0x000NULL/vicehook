// ViceMenu under an older ViceHook.dll or another project's build, without the game: build/Release/oldhost.exe
// Copies oldhostvh.dll (ViceHook 0.2.0's 19 exports) to %TEMP%\vh-oldhost\ViceHook.dll with ViceMenu.asi beside it,
// loads both, and checks that ViceMenu loads and logs what that DLL lacks. Then the same with oldhostvh_nolog.dll,
// which lacks logLine as well, so it isn't ViceHook at all: ViceMenu's load fails, and it calls nothing in it.
#include <windows.h>

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace {
int g_failed;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}

// What the stand-in wrote to its ViceHook.log: logLine's lines, and the name of each (un)registration.
std::vector<std::string> logLines(const std::wstring& file) {
    std::vector<std::string> lines;
    std::ifstream in(file.c_str());
    for (std::string l; std::getline(in, l);) lines.push_back(l);
    return lines;
}

bool has(const std::vector<std::string>& lines, const std::string& line) {
    for (auto& l : lines)
        if (l == line) return true;
    return false;
}

std::string utf8(const std::wstring& w) {
    char b[MAX_PATH * 3];
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, b, sizeof(b), nullptr, nullptr);
    return n > 0 ? std::string(b, n - 1) : std::string();
}
}  // namespace

int main() {
    wchar_t exe[MAX_PATH], tmp[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring built = exe;  // build\Release\, where the stand-ins and ViceMenu.asi are
    built.resize(built.find_last_of(L'\\') + 1);
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring dir = std::wstring(tmp) + L"vh-oldhost", host = dir + L"\\ViceHook.dll",
                       menu = dir + L"\\ViceMenu.asi", log = dir + L"\\ViceHook.log";
    const DWORD asPlugin = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS;  // as ViceHook loads one
    CreateDirectoryW(dir.c_str(), nullptr);
    DeleteFileW(log.c_str());
    expect(CopyFileW((built + L"oldhostvh.dll").c_str(), host.c_str(), FALSE) &&
               CopyFileW((built + L"ViceMenu.asi").c_str(), menu.c_str(), FALSE),
           "ViceHook 0.2.0's stand-in placed as ViceHook.dll, ViceMenu.asi beside it");

    // ViceHook.dll is loaded first, as in game: ViceMenu binds to the one already loaded. Without it, ViceMenu would
    // load the real one beside this exe, so it isn't tried then.
    HMODULE vh = LoadLibraryW(host.c_str());
    HMODULE m = vh ? LoadLibraryExW(menu.c_str(), nullptr, asPlugin) : nullptr;
    expect(vh && m, "ViceMenu loads under ViceHook 0.2.0 (it failed with Windows error 127 before)");
    std::vector<std::string> lines = logLines(log);
    std::string lacks;
    for (auto& l : lines)
        if (l.find(" lacks ") != std::string::npos) lacks = l;
    expect(lacks.find("ViceMenu: " + utf8(host) + " (it reports ViceHook 0.2.0) lacks ") == 0,
           "one log line names the ViceHook.dll ViceMenu bound to, and its version");
    expect(lacks.find("holdGameSaves") != std::string::npos && lacks.find("blockGameKey") != std::string::npos &&
               lacks.find("showNotification") == std::string::npos && lacks.find("logLine") == std::string::npos,
           "it lists what that DLL lacks, and nothing it has");
    expect(lacks.find("a mod's installer may have replaced it") != std::string::npos, "it says what may have happened");
    expect(has(lines, "scriptRegister") && has(lines, "keyboardHandlerRegister"),
           "ViceMenu registers its script (the notice) and its keyboard handler");
    if (m) FreeLibrary(m);
    lines = logLines(log);
    expect(has(lines, "scriptUnregister") && has(lines, "keyboardHandlerUnregister"), "unloaded, it unregisters both");
    FreeLibrary(vh);
    FreeLibrary(vh);  // the delay-load helper's own reference, which stays after ViceMenu is gone
    expect(!GetModuleHandleW(L"ViceHook.dll"), "the stand-in is unloaded");

    // Without logLine (or scriptRegister) it isn't ViceHook at all, such as another project's VIceHook.dll: the load
    // fails, and ViceMenu calls nothing in it, also when Windows sends DLL_PROCESS_DETACH after the failed attach.
    DeleteFileW(log.c_str());
    expect(CopyFileW((built + L"oldhostvh_nolog.dll").c_str(), host.c_str(), FALSE) != 0,
           "a stand-in without logLine placed as ViceHook.dll");
    vh = LoadLibraryW(host.c_str());
    m = vh ? LoadLibraryExW(menu.c_str(), nullptr, asPlugin) : nullptr;
    DWORD err = GetLastError();
    expect(vh && !m && err == ERROR_DLL_INIT_FAILED, "ViceMenu does not load under a DLL without logLine");
    expect(logLines(log).empty(), "and calls nothing in it");
    if (m) FreeLibrary(m);
    FreeLibrary(vh);
    FreeLibrary(vh);  // as above

    DeleteFileW(host.c_str());
    DeleteFileW(menu.c_str());
    DeleteFileW(log.c_str());
    RemoveDirectoryW(dir.c_str());
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
