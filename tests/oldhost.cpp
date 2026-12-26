// ViceMenu under an older ViceHook.dll or another project's build, without the game: build/Release/oldhost.exe
// Copies oldhostvh.dll (ViceHook 0.2.0's 19 exports) to %TEMP%\vh-oldhost-<process ID>\ViceHook.dll with ViceMenu.asi
// beside it, loads both, and checks that ViceMenu loads, logs what that DLL lacks, and runs the notice instead of the
// menu: a toast at start and on its open key. Then under another project's DLL (oldhostvh_other.dll), which the line and
// the toasts name as that. Then the same with oldhostvh_nolog.dll, which lacks logLine as well, so it isn't ViceHook at
// all: ViceMenu's load fails, and it calls nothing in it. Then with no ViceHook.dll at all. Last, the ViceHook.dll built
// here, loaded second beside a plugin: it stays off, and says to remove the older first one. Before that, the same with
// the stand-in for VISE's own ViceHook.dll first, each case in a process of its own (oldhost.exe vise, vise-quiet,
// vise-moved), as the copies stay loaded.
#include <windows.h>

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "../src/redact.h"
#include "tmpdir.h"

namespace {
int g_failed;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}

// A file's lines. In the stand-in's ViceHook.log: logLine's lines, "toast: " and each toast, and the name of each
// (un)registration.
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

// VISE's ViceHook.dll runs and the one built here stays off, twice: as mods\ViceHook.dll and as a renamed copy beside it.
// Both.asi is in VISE's plugins folder too. CASE: vise; vise-quiet, with vise_message=0; vise-moved, with every mod in
// VISE's plugins folder.
int visesCopy(const std::wstring& built, const std::string& which) {
    const std::wstring dir = ownTemp(L"vh-oldhost-vise"), root = dir + L"\\VISE", plugins = root + L"\\plugins",
                       compat = root + L"\\compat", mods = dir + L"\\mods", core = root + L"\\vise_core.dll",
                       first = compat + L"\\ViceHook.dll", second = mods + L"\\ViceHook.dll",
                       renamed = mods + L"\\ViceHook - Copy.dll", log = compat + L"\\ViceHook.log";
    for (auto& d : {dir, root, plugins, compat, mods}) CreateDirectoryW(d.c_str(), nullptr);
    for (auto& f : {mods + L"\\Both.asi", mods + L"\\Other.asi", plugins + L"\\Both.asi"}) std::ofstream(f.c_str());
    if (which == "vise-moved") std::ofstream((plugins + L"\\Other.asi").c_str());
    if (which == "vise-quiet") std::ofstream((mods + L"\\ViceHook.ini").c_str()) << "[ui]\nvise_message=0\n";
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    // Any DLL does for vise_core.dll: only its name and folder are read.
    const bool placed = CopyFileW((std::wstring(sys) + L"\\version.dll").c_str(), core.c_str(), FALSE) &&
                        CopyFileW((built + L"oldhostvh_vise.dll").c_str(), first.c_str(), FALSE) &&
                        CopyFileW((built + L"ViceHook.dll").c_str(), second.c_str(), FALSE) &&
                        CopyFileW((built + L"ViceHook.dll").c_str(), renamed.c_str(), FALSE);
    HMODULE vise = placed && LoadLibraryW(core.c_str()) ? LoadLibraryW(first.c_str()) : nullptr;
    const bool loaded = vise && LoadLibraryW(second.c_str()) && LoadLibraryW(renamed.c_str());
    expect(loaded, "VISE's stand-in loaded first, then two copies of the ViceHook.dll built here");
    if (!loaded) return 1;

    const std::string off = "VISE's ViceHook.dll (" + utf8(first) + ") loaded first, so ", tail = ") stays off";
    const std::string left = "Mods in " + utf8(mods) + " that didn't start: Other.asi. To try them on VISE, put them in " +
                             utf8(plugins);
    const size_t wantLeft = which == "vise-moved" ? 0 : 2, wantScript = which == "vise" ? 1 : 0;
    auto count = [&](const std::string& start, const std::string& end = "") {
        size_t n = 0;
        for (auto& l : logLines(log))
            n += l.rfind(start, 0) == 0 && l.size() >= end.size() && l.substr(l.size() - end.size()) == end;
        return n;
    };
    auto own = [&] {  // the off copy's own log has the same lines, each after its time
        std::string s;
        for (auto& l : logLines(second + L".log")) s += l + "\n";
        return s;
    };
    for (int tries = 0; tries < 60; tries++) {
        if (count(off, tail) == 2 && count(left) == wantLeft && count("scriptRegister") == wantScript &&
            own().find(wantLeft ? left : off) != std::string::npos)
            break;
        Sleep(50);
    }
    Sleep(300);  // for a line too many
    expect(count(off + utf8(second) + " (", tail) == 1 && count(off + utf8(renamed) + " (", tail) == 1 &&
               own().find(off + utf8(second) + " (") != std::string::npos,
           "both logs say VISE's ViceHook.dll loaded first, so this copy stays off");
    expect(count(left) == wantLeft && count("Mods in ") == wantLeft &&
               (own().find("Mods in ") != std::string::npos) == (wantLeft > 0),
           wantLeft ? "both logs name the mod that didn't start and VISE's plugins folder, not the mod that is there too"
                    : "with every mod in VISE's plugins folder, no log says one didn't start");
    bool remove = own().find("remove") != std::string::npos;
    for (auto& l : logLines(log)) remove = remove || l.find("remove") != std::string::npos;
    expect(!remove, "no log gives the advice meant for an old ViceHook.dll");
    auto run = reinterpret_cast<void (*)()>(GetProcAddress(vise, "oldhostRun"));
    if (HMODULE owner = reinterpret_cast<HMODULE (*)()>(GetProcAddress(vise, "oldhostOwner"))()) {
        FreeLibrary(owner);  // the one load of it: without a pin it would be gone, with VISE's copy about to run its script
        HMODULE still = nullptr;
        expect(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                  reinterpret_cast<LPCWSTR>(owner), &still) && still == owner,
               "the copy with the message stays loaded when something unloads it");
    }
    run();
    const size_t early = count("toast: ");
    const DWORD wait = reinterpret_cast<DWORD (*)()>(GetProcAddress(vise, "oldhostWait"))();
    run();
    run();
    // VISE's overlay starts 2 seconds after the first script at the earliest
    expect(early == 0 && (wait >= 10000 && wait <= 30000) == (wantScript == 1) &&
               count("scriptRegister") == wantScript && count("toast: ") == wantScript &&
               count("toast: VISE's ViceHook is running: mods in the mods folder didn't start") == wantScript &&
               count("script returned") == 0,
           wantScript ? "the message comes once for both copies, some seconds after VISE's copy starts scripts"
                      : "there is no message on screen");
    return g_failed ? 1 : 0;
}

// This exe again with ARG, its lines among these. True when it ended with 0 within a minute.
bool passes(const wchar_t* exe, const wchar_t* arg) {
    fflush(stdout);
    std::wstring line = L"\"" + std::wstring(exe) + L"\" " + arg;
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) return false;
    DWORD code = 1;
    if (WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0) GetExitCodeProcess(pi.hProcess, &code);
    else TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}
}  // namespace

int main(int argc, char** argv) {
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring built = exe;  // build\Release\, where the stand-ins and ViceMenu.asi are
    built.resize(built.find_last_of(L'\\') + 1);
    if (argc > 1) return visesCopy(built, argv[1]);
    for (const wchar_t* which : {L"vise", L"vise-quiet", L"vise-moved"}) {
        printf("oldhost %ls\n", which);
        expect(passes(exe, which), "that case, in a process of its own");
    }
    const std::wstring dir = ownTemp(L"vh-oldhost"), host = dir + L"\\ViceHook.dll",
                       menu = dir + L"\\ViceMenu.asi", log = dir + L"\\ViceHook.log", ini = dir + L"\\ViceMenu.ini";
    const DWORD asPlugin = LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS;  // as ViceHook loads one
    CreateDirectoryW(dir.c_str(), nullptr);
    expect(CopyFileW((built + L"oldhostvh.dll").c_str(), host.c_str(), FALSE) &&
               CopyFileW((built + L"ViceMenu.asi").c_str(), menu.c_str(), FALSE),
           "ViceHook 0.2.0's stand-in placed as ViceHook.dll, ViceMenu.asi beside it");
    // English, whatever this PC's language, and F6 opens the menu instead of F4.
    const std::vector<std::string> iniLines = {"[menu]", "language=en", "[keys]", "open=F6"};
    {
        std::ofstream out(ini.c_str());
        for (auto& l : iniLines) out << l << "\n";
    }

    // ViceHook.dll is loaded first, as in game: ViceMenu binds to the one already loaded. Without it, ViceMenu would
    // load the real one beside this exe, so it isn't tried then.
    HMODULE vh = LoadLibraryW(host.c_str());
    HMODULE m = vh ? LoadLibraryExW(menu.c_str(), nullptr, asPlugin) : nullptr;
    expect(vh && m, "ViceMenu loads under ViceHook 0.2.0 (it failed with Windows error 127 before)");
    std::vector<std::string> lines = logLines(log);
    std::string lacks;
    for (auto& l : lines)
        if (l.find(" lacks ") != std::string::npos) lacks = l;
    expect(lacks.find("ViceMenu: " + redact(utf8(host)) + " (it reports ViceHook 0.2.0) lacks ") == 0,
           "one log line names the ViceHook.dll ViceMenu bound to, and its version");
    expect(lacks.find("holdGameSaves") != std::string::npos && lacks.find("blockGameKey") != std::string::npos &&
               lacks.find("showNotification") == std::string::npos && lacks.find("logLine") == std::string::npos,
           "it lists what that DLL lacks, and nothing it has");
    expect(lacks.find("a mod's installer may have replaced it") != std::string::npos, "it says what may have happened");
    expect(has(lines, "scriptRegister") && has(lines, "keyboardHandlerRegister"),
           "ViceMenu registers a script and its keyboard handler");

    // The script runs as ViceHook runs one, up to each scriptWait, with keys pressed in between. It must be the notice:
    // the menu would call the exports this DLL lacks.
    auto run = [&] { if (m) reinterpret_cast<void (*)()>(GetProcAddress(vh, "oldhostRun"))(); };
    auto key = [&](DWORD vk) { if (m) reinterpret_cast<void (*)(DWORD)>(GetProcAddress(vh, "oldhostKey"))(vk); };
    const std::vector<std::string> notice = {"ViceHook 0.2.0 can't run this ViceMenu: see ViceHook.log",
                                             "Get ViceHook from github.com/0x000NULL/vicehook/releases"};
    auto toasts = [&] {
        std::vector<std::string> t;
        for (auto& l : logLines(log))
            if (l.rfind("toast: ", 0) == 0) t.push_back(l.substr(7));
        return t;
    };
    auto twice = notice;
    twice.insert(twice.end(), notice.begin(), notice.end());
    run();
    lines = logLines(log);
    expect(toasts() == notice && has(lines, "ViceMenu: " + notice[0]) && has(lines, "ViceMenu: " + notice[1]),
           "its script is the notice: two toasts at start, and the same lines in the log");
    run();
    key(VK_F4);
    run();
    expect(toasts().size() == 2, "nothing more on a run without a key, nor on F4, no longer its open key");
    key(VK_F6);
    run();
    expect(toasts() == twice, "its open key from ViceMenu.ini (F6) shows it again");
    if (m) FreeLibrary(m);
    lines = logLines(log);
    expect(has(lines, "scriptUnregister") && has(lines, "keyboardHandlerUnregister"), "unloaded, it unregisters both");
    expect(logLines(ini) == iniLines, "ViceMenu.ini is left as it was");
    FreeLibrary(vh);
    FreeLibrary(vh);  // the delay-load helper's own reference, which stays after ViceMenu is gone
    expect(!GetModuleHandleW(L"ViceHook.dll"), "the stand-in is unloaded");

    // Another project's ViceHook.dll with some of the exports: the line and the toasts name it, with no advice to get ours.
    DeleteFileW(log.c_str());
    expect(CopyFileW((built + L"oldhostvh_other.dll").c_str(), host.c_str(), FALSE) != 0,
           "another project's stand-in placed as ViceHook.dll");
    vh = LoadLibraryW(host.c_str());
    m = vh ? LoadLibraryExW(menu.c_str(), nullptr, asPlugin) : nullptr;
    expect(vh && m, "ViceMenu loads under it");
    run();
    lacks.clear();
    std::string all;
    for (auto& l : logLines(log)) {
        all += l + "\n";
        if (l.find("doesn't have what this ViceMenu needs") != std::string::npos) lacks = l;
    }
    const std::string shown = redact(utf8(host));
    expect(lacks.find("ViceMenu: another ViceHook is running (" + shown + "), and it doesn't have what this ViceMenu needs: ") == 0 &&
               lacks.find("holdGameSaves") != std::string::npos,
           "the log line names that file and what it lacks");
    wchar_t prof[MAX_PATH] = L"", whole[MAX_PATH] = L"";  // %TEMP% can give the folder in its short form
    GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH);
    GetLongPathNameW(host.c_str(), whole, MAX_PATH);
    if (prof[0] && _wcsnicmp(whole, prof, wcslen(prof)) == 0) {
        const std::string rest = utf8(whole + wcslen(prof));  // \AppData\...
        expect(shown == "%USERPROFILE%" + rest && lacks.find("(" + shown + ")") != std::string::npos,
               "the user's folder in it is %USERPROFILE%");
        expect(redact(utf8(prof) + rest) == shown && redact("a " + utf8(host) + " b") == "a " + shown + " b",
               "in its long form and in its short one");
    } else
        printf("skip the user's folder in it is %%USERPROFILE%%: %s isn't in it\n", utf8(host).c_str());
    expect(toasts() == std::vector<std::string>{"ViceMenu is off: another ViceHook is running",
                                                "It doesn't have what ViceMenu needs: see its log"},
           "two toasts say so");
    expect(all.find("github.com") == std::string::npos && all.find("Get ViceHook") == std::string::npos,
           "nothing tells the player to get ViceHook, which wouldn't change that file");
    if (m) FreeLibrary(m);
    FreeLibrary(vh);
    FreeLibrary(vh);  // as above

    // Without logLine (or scriptRegister) it isn't ViceHook at all, such as another project's ViceHook.dll: the load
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

    // No ViceHook.dll at all, as when an ASI loader loads ViceMenu alone: the delay-load helper raises inside DllMain,
    // and the load fails without a crash. (The case above checks that DLL_PROCESS_DETACH calls nothing: an exception
    // raised there doesn't show here.) The helper searches the default directories, which would find the real
    // ViceHook.dll beside this exe, so they become System32 alone. That is process-wide: this case comes last.
    DeleteFileW(host.c_str());
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    m = LoadLibraryExW(menu.c_str(), nullptr, asPlugin);
    err = GetLastError();
    expect(!m && err == ERROR_DLL_INIT_FAILED && !GetModuleHandleW(L"ViceHook.dll"),
           "with no ViceHook.dll at all, ViceMenu does not load, and nothing crashes");
    if (m) FreeLibrary(m);

    // Last, as both stay loaded: the 0.2.0 stand-in loaded first as ViceHook.dll, then the ViceHook.dll built here from
    // another folder, with a plugin beside it. The built one stays off. Its start thread writes into both logs that
    // the first, being older, is the one to remove, and that the plugin beside the second loads once that one runs.
    DeleteFileW(log.c_str());
    const std::wstring second = dir + L"\\bin\\ViceHook.dll";
    CreateDirectoryW((dir + L"\\bin").c_str(), nullptr);
    std::ofstream((dir + L"\\bin\\Other.asi").c_str());  // empty: only its name is read
    vh = CopyFileW((built + L"oldhostvh.dll").c_str(), host.c_str(), FALSE) ? LoadLibraryW(host.c_str()) : nullptr;
    const bool placed = vh && CopyFileW((built + L"ViceHook.dll").c_str(), second.c_str(), FALSE);
    HMODULE off = placed ? LoadLibraryW(second.c_str()) : nullptr;
    const std::string first = utf8(host) + " (ViceHook 0.2.0) loaded first, so plugins use it, and " + utf8(second) +
                              " (", plugin = "The plugins beside the second (Other.asi) load once it runs";
    const std::string tail = ") stays off: remove or move the first, and the second runs";
    bool toldFirst = false;
    std::string own;  // the built copy's own log, bin\ViceHook.dll.log
    for (int tries = 0; off && tries < 60 && !(toldFirst && own.find(plugin) != std::string::npos); tries++) {
        Sleep(50);
        lines = logLines(log);
        toldFirst = lines.size() == 2 && lines[0].rfind(first, 0) == 0 &&
                    lines[0].size() > tail.size() && lines[0].substr(lines[0].size() - tail.size()) == tail &&
                    lines[1] == plugin;
        own.clear();
        for (auto& l : logLines(second + L".log")) own += l + "\n";
    }
    expect(vh && off && toldFirst, "a ViceHook.dll loaded after an older one stays off, and says in the older one's log "
                                   "to remove or move that one, and that the plugin beside it loads then");
    expect(own.find(first) != std::string::npos && own.find(tail) != std::string::npos &&
               own.find(plugin) != std::string::npos && own.find("remove this file") == std::string::npos,
           "its own log says the same, and not to remove itself");
    // A renamed copy beside the first, with Leonida Undead's ZombieMode.asi there too: removing the first isn't enough
    // (a renamed copy stays off by its name), and an older one needs the first.
    const std::wstring renamed = dir + L"\\ViceHook (2).dll", zombie = dir + L"\\ZombieMode.asi";
    std::ofstream(zombie.c_str());
    const bool placed2 = CopyFileW((built + L"ViceHook.dll").c_str(), renamed.c_str(), FALSE) != 0;
    HMODULE off2 = placed2 ? LoadLibraryW(renamed.c_str()) : nullptr;
    const std::string renamedLine = utf8(host) + " (ViceHook 0.2.0) loaded first, so plugins use it, and " +
                                    utf8(renamed) + " (";
    const std::string renamedTail = ") stays off: remove or move the first, and rename the second ViceHook.dll. But "
                                    "an older Leonida Undead (ZombieMode.asi beside the first) needs that one: update "
                                    "it, or remove the second instead";
    bool toldRename = false;
    for (int tries = 0; off2 && tries < 60 && !toldRename; tries++) {
        Sleep(50);
        for (auto& l : logLines(log))
            if (l.rfind(renamedLine, 0) == 0 && l.size() > renamedTail.size() &&
                l.substr(l.size() - renamedTail.size()) == renamedTail)
                toldRename = true;
    }
    expect(toldRename,
           "a renamed copy after an older one says to rename it too, and that ZombieMode.asi needs the first");
    DeleteFileW(zombie.c_str());

    DeleteFileW(menu.c_str());
    DeleteFileW(log.c_str());
    DeleteFileW(ini.c_str());
    RemoveDirectoryW(dir.c_str());
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
