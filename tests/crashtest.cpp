// The crash report (src/crash.cpp) without the game: a child process loads testplugin.asi and calls its crashNow, which
// writes through a null pointer with nothing to catch it. The child dies; the parent reads the report it left. A second
// child sets a filter of its own after ViceHook's, as the game does (Breakpad), and doesn't pass crashes on.
//   crashtest.exe <testplugin.asi>
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <string>
#include <thread>

#include "../src/crash.h"
#include "../src/culprit.h"
#include "../src/modguard.h"

char g_logged[512];
void vhLog(const char* fmt, ...) {  // core.cpp has the real one: this one keeps the last line
    va_list args;
    va_start(args, fmt);
    vsnprintf(g_logged, sizeof(g_logged), fmt, args);
    va_end(args);
}

int g_failed;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}

std::string faultsItself(const void*) {  // the second fault, while the first one's report is being made
    volatile int* nowhere = nullptr;
    *nowhere = 1;
    return "";
}

std::wstring g_report;
LONG WINAPI gameFilter(EXCEPTION_POINTERS*) {  // the game's: leaves a mark and ends the process
    if (FILE* f = _wfopen((g_report + L".game").c_str(), L"wb")) fputs("game", f), fclose(f);
    return EXCEPTION_EXECUTE_HANDLER;
}

std::string slurp(const std::wstring& path) {
    std::string text;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        char b[4096];
        size_t n;
        while ((n = fread(b, 1, sizeof(b), f)) > 0) text.append(b, n);
        fclose(f);
    }
    return text;
}

std::string readGone(const std::wstring& path) {
    const std::string text = slurp(path);
    DeleteFileW(path.c_str());
    return text;
}

DWORD runChild(const wchar_t* self, const wchar_t* plugin, const wchar_t* mode, const std::wstring& report) {
    std::wstring cmd = L"\"" + std::wstring(self) + L"\" \"" + plugin + L"\" " + mode + L" \"" + report + L"\"";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi;
    DeleteFileW(report.c_str());
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 0;
    WaitForSingleObject(pi.hProcess, 30000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    return code;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return fprintf(stderr, "usage: crashtest <testplugin.asi>\n"), 2;
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring report = std::wstring(tmp) + L"vh-crashtest-" + std::to_wstring(GetCurrentProcessId()) + L".txt";
    wchar_t full[MAX_PATH];  // modguard compares whole paths, as ViceHook has them
    if (!GetFullPathNameW(argv[1], MAX_PATH, full, nullptr)) return 2;
    const std::wstring plugin = full, dir = plugin.substr(0, plugin.find_last_of(L"\\/")), aside = dir + L"\\ViceHook-setaside.txt";
    if (argc >= 4 && !wcsncmp(argv[2], L"child", 5)) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // no Windows error dialog for the child
        crashReportStart(argv[3], [] { return std::string("Plugins loaded: testplugin.asi\nLast natives: none\n"); });
        modGuardStart(dir, L"", nullptr, nullptr);
        crashReportExtraAt(wcscmp(argv[2], L"child-twice") ? modGuardCrash : faultsItself);
        if (!wcscmp(argv[2], L"child-exe")) {
            volatile int* nowhere = nullptr;
            *nowhere = 1;
        }
        if (!wcscmp(argv[2], L"child-late")) {
            g_report = argv[3];
            SetUnhandledExceptionFilter(gameFilter);
            if (!crashReportReclaim() || crashReportReclaim()) return 4;  // took the place back once, then had it
        }
        HMODULE m = LoadLibraryW(argv[1]);
        auto crash = m ? reinterpret_cast<void (*)()>(GetProcAddress(m, "crashNow")) : nullptr;
        if (crash) crash();
        return 3;  // not reached when it crashed
    }
    DWORD code = runChild(argv[0], argv[1], L"child", report);
    std::string text = readGone(report);
    printf("child exit 0x%08lX\n%s", code, text.c_str());
    expect(code == EXCEPTION_ACCESS_VIOLATION, "the child died of the access violation (nothing else handled it)");
    expect(text.find("Exception: 0xC0000005") != std::string::npos && text.find("It wrote to address 0x0") != std::string::npos,
           "the report has the exception and what it did");
    expect(text.find("In module: testplugin.asi+0x") != std::string::npos, "the report names the plugin it happened in, with the offset");
    expect(text.find("Plugins loaded: testplugin.asi") != std::string::npos, "the report has ViceHook's own lines (plugins, natives)");
    std::string line = readGone(aside);
    printf("%s", line.c_str());
    expect(line.find("testplugin.asi|") == 0 && line.find("|crash|") != std::string::npos &&
               text.find("ViceHook sets testplugin.asi aside") != std::string::npos,
           "the crash sets the plugin aside for the next start, and the report says so");
    code = runChild(argv[0], argv[1], L"child-exe", report);
    text = readGone(report);
    line = readGone(aside);
    expect(code == EXCEPTION_ACCESS_VIOLATION && text.find("In module: crashtest.exe+0x") != std::string::npos && line.empty(),
           "a crash in the game's own exe sets nothing aside");
    const std::wstring search = dir + L"\\ViceHook-culprit.txt";
    if (FILE* f = _wfopen(search.c_str(), L"wb")) fputs(culpritText(culpritBegin({"testplugin.asi", "crashtest.exe"})).c_str(), f), fclose(f);
    code = runChild(argv[0], argv[1], L"child-exe", report);
    readGone(report);
    readGone(aside);
    const Culprit after = culpritRead(readGone(search));
    expect(code == EXCEPTION_ACCESS_VIOLATION && after.ran == 1 && after.crashed == 1,
           "a crash anywhere answers the culprit search's start");
    code = runChild(argv[0], argv[1], L"child-late", report);
    text = readGone(report);
    readGone(aside);
    const bool game = readGone(report + L".game") == "game";
    printf("child with the game's filter exit 0x%08lX\n", code);
    expect(code == EXCEPTION_ACCESS_VIOLATION && text.find("In module: testplugin.asi+0x") != std::string::npos && game,
           "a filter set after ViceHook's (the game's): ViceHook takes the place back, writes its report, then that one runs");

    runChild(argv[0], argv[1], L"child-twice", report);
    text = readGone(report);
    readGone(aside);
    expect(text.find("In module: testplugin.asi+0x") != std::string::npos && text.find("Last natives: none") != std::string::npos,
           "a second fault while the plugin's line is written doesn't lose the report");

    // The culprit search over starts that end in ways nobody can count. Each start() is a new start of the game.
    {
        const std::wstring mods = std::wstring(tmp) + L"vh-crashtest-mods-" + std::to_wstring(GetCurrentProcessId()), ini = mods + L"\\ViceHook.ini";
        CreateDirectoryW(mods.c_str(), nullptr);
        auto touch = [&](const wchar_t* name) {
            if (FILE* f = _wfopen((mods + L"\\" + name).c_str(), L"wb")) fclose(f);
        };
        for (const wchar_t* m : {L"A.asi", L"B.asi", L"C.asi", L"D.asi"}) touch(m);
        auto start = [&] {
            modGuardStart(L"", L"", nullptr, nullptr);
            modGuardSafeLook(ini, 0, [](int) { return false; });
            const std::string say = modGuardStart(mods, L"", nullptr, nullptr);
            printf("  %s\n", say.c_str());
            return say;
        };
        auto type = [](const char* word) {
            const std::string say = modGuardCulprit(word);
            printf("  > culprit %s\n  %s\n", word, say.c_str());
            return say;
        };
        auto off = [](const wchar_t* m) {
            std::string why;
            return modGuardCheck(m, why, true) == ModAside::held;
        };
        auto in = [](const std::string& s, const char* what) { return s.find(what) != std::string::npos; };
        start();
        type("start");
        const std::string first = start(), again = start();
        expect(!in(first, "hold F8") && in(again, "hold F8") && in(again, "culprit bad"),
               "a start that ended with no answer (a hang): the next one says to hold F8 and type \"culprit bad\"");
        WritePrivateProfileStringW(L"safe", L"mode", L"1", ini.c_str());
        const std::string safe = start();
        expect(modGuardSafeMode() && in(safe, "culprit bad"), "safe mode says a start still waits for its answer");
        expect(in(type("bad"), "mods safe off"), "with mode=1 in the ini, the answer says to type \"mods safe off\" first");
        WritePrivateProfileStringW(L"safe", L"mode", L"0", ini.c_str());
        touch(L"New.asi");
        const std::string second = start();
        expect(!off(L"A.asi") && off(L"B.asi") && off(L"C.asi") && off(L"D.asi"), "after \"bad\", the half that was off stays off");
        expect(off(L"New.asi") && in(second, "4 mods are off"), "a mod added during a search is off until it ends");
        type("stop");
        WritePrivateProfileStringW(L"safe", L"mode", L"1", ini.c_str());
        expect(in(type("start"), "mods safe off"), "\"culprit start\" says so too");
        type("stop");
        modGuardStart(L"", L"", nullptr, nullptr);
        WritePrivateProfileStringW(nullptr, nullptr, nullptr, ini.c_str());
        for (const wchar_t* m : {L"A.asi", L"B.asi", L"C.asi", L"D.asi", L"New.asi", L"ViceHook.ini", L"ViceHook-culprit.txt"})
            DeleteFileW((mods + L"\\" + m).c_str());
        expect(RemoveDirectoryW(mods.c_str()), "the search leaves no other file behind");
    }

    // The same search when the player changes the mods, or when its files can't be read, written or deleted.
    {
        const std::wstring mods = std::wstring(tmp) + L"vh-crashtest-lost-" + std::to_wstring(GetCurrentProcessId()),
                           state = mods + L"\\ViceHook-culprit.txt", list = mods + L"\\ViceHook-setaside.txt",
                           menu = mods + L"\\ViceMenu.ini", x = mods + L"\\scripts\\x", y = mods + L"\\scripts\\y";
        const wchar_t* const all[] = {L"A.asi", L"B.asi", L"C.asi", L"D.asi", L"E.asi", L"F.asi", L"G.asi", L"H.asi"};
        auto put = [](const std::wstring& path, const char* text, const wchar_t* mode = L"wb") {
            if (FILE* f = _wfopen(path.c_str(), mode)) fputs(text, f), fclose(f);
        };
        auto exists = [](const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; };
        auto in = [](const std::string& s, const char* what) { return s.find(what) != std::string::npos; };
        auto start = [&] {
            modGuardStart(L"", L"", nullptr, nullptr);
            const std::string say = modGuardStart(mods, L"", nullptr, nullptr);
            printf("  %s\n", say.c_str());
            return say;
        };
        auto type = [](const char* word) {
            const std::string say = modGuardCulprit(word);
            printf("  > culprit %s\n  %s\n", word, say.c_str());
            return say;
        };
        auto off = [](const wchar_t* m) {
            std::string why;
            return modGuardCheck(m, why, true) != ModAside::no;
        };
        auto clear = [&] {
            for (const wchar_t* m : all) DeleteFileW((mods + L"\\" + m).c_str());
            for (const std::wstring& f : {state, list, menu, mods + L"\\B.asi.off", x + L"\\main.lua", y + L"\\main.lua"}) {
                SetFileAttributesW(f.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(f.c_str());
            }
            for (const std::wstring& d : {x, y, mods + L"\\scripts"}) RemoveDirectoryW(d.c_str());
        };
        // COUNT plugins, and a search whose first start runs
        auto search = [&](int count) {
            clear();
            for (int i = 0; i < count; i++) put(mods + L"\\" + all[i], "");
            start();
            type("start");
            start();
        };
        auto stopped = [&](const std::string& say, const char* why) {
            return in(say, "search stopped") && in(say, why) && in(say, "culprit start") && !exists(state);
        };
        CreateDirectoryW(mods.c_str(), nullptr);

        search(8);  // B is at fault: A to D are on, and it happens
        type("bad");
        DeleteFileW((mods + L"\\B.asi").c_str());
        expect(stopped(start(), "B.asi is gone"), "a suspect removed between two starts stops the search, by name");
        bool anyOff = false;
        for (const wchar_t* m : all) anyOff |= off(m);
        expect(!anyOff, "that start has every other mod on");
        bool named = false;
        for (int i = 0; i < 4; i++) named |= in(type("good"), "over: it is"), start();
        expect(!named && !exists(list), "no other mod is named or set aside for what the removed one did");

        for (const char* word : {"good", "bad"}) {
            search(8);
            DeleteFileW((mods + L"\\B.asi").c_str());
            expect(stopped(type(word), "B.asi is gone"), "a suspect removed while the game runs stops the search at the answer");
        }
        search(8);
        put(state, "crashed|1\n", L"ab");
        DeleteFileW((mods + L"\\B.asi").c_str());
        expect(stopped(start(), "B.asi is gone"), "a suspect removed after a crash stops the search too");
        search(8);
        MoveFileW((mods + L"\\B.asi").c_str(), (mods + L"\\B.asi.off").c_str());
        expect(stopped(start(), "B.asi is switched off"), "a suspect switched off on the Mods page (Foo.asi.off) stops the search");

        auto lua = [&] {
            clear();
            CreateDirectoryW((mods + L"\\scripts").c_str(), nullptr);
            for (const std::wstring& d : {x, y}) CreateDirectoryW(d.c_str(), nullptr), put(d + L"\\main.lua", "");
            for (int i = 0; i < 2; i++) put(mods + L"\\" + all[i], "");
            put(menu, "[mods]\r\noff=y\r\n");
            start();
            const std::string say = type("start");
            start();
            return say;
        };
        expect(in(lua(), "looking through 3 mods"), "a Lua mod that is switched off already isn't looked through");
        put(menu, "[mods]\r\noff=\r\n");
        expect(off(L"scripts\\y"), "a Lua mod switched on while a round runs is off in that start");
        put(menu, "[mods]\r\noff=y|X\r\n");
        expect(stopped(type("good"), "scripts\\x is switched off"), "a Lua mod switched off while the game runs stops the search at the answer");
        lua();
        put(menu, "[mods]\r\noff=y|x\r\n");
        expect(stopped(start(), "scripts\\x is switched off"), "a Lua mod switched off stops the search at the next start");
        lua();
        DeleteFileW((x + L"\\main.lua").c_str());
        expect(stopped(start(), "scripts\\x is gone"), "a Lua mod whose main.lua is gone stops the search");
        lua();
        put(menu, "[mods]\r\noff=\r\n");
        expect(in(start(), "Culprit search, start 1") && off(L"scripts\\y"), "a Lua mod switched on during a search is off until it ends");

        search(4);
        SetFileAttributesW(state.c_str(), FILE_ATTRIBUTE_READONLY);
        std::string say = type("stop");
        expect(exists(state) && in(say, "can't be deleted") && !in(say, "every mod is back"),
               "\"culprit stop\" says so when its file can't be deleted");
        SetFileAttributesW(state.c_str(), FILE_ATTRIBUTE_NORMAL);
        expect(in(type("stop"), "every mod is back") && !exists(state), "and ends the search once it can");

        search(4);
        HANDLE held = CreateFileW(state.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        expect(in(start(), "can't be read") && !off(L"C.asi"), "a search file that can't be read is said, and every mod is on");
        expect(in(type("start"), "can't be read"), "\"culprit start\" says so too");
        CloseHandle(held);
        expect(!in(type("bad"), "noted"), "a start with every mod on doesn't answer the round");
        expect(in(start(), "Culprit search, start 1") && off(L"C.asi"), "the next start goes on with that round");

        search(2);  // it happens with A on and B off, and not with both off
        type("bad");
        start();
        held = CreateFileW(state.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        say = type("good");
        expect(in(say, "over: it is A.asi") && in(say, "can't be deleted") && exists(state) && exists(list),
               "a found mod is set aside when the search file stays, and that is said");
        CloseHandle(held);
        say = start();
        expect(in(say, "A.asi is set aside, because the culprit search found it") && !exists(state) && off(L"A.asi") && !off(L"B.asi"),
               "the start after that keeps the answer and ends the search");
        expect(!exists(list + L".new") && !exists(state + L".new"), "no half written file is left");

        // A crash answers by itself, and one crash can be chance: a driver's, the game's own
        auto crash = [&] { put(state, ("crashed|" + std::to_string(culpritRead(slurp(state)).round) + "\n").c_str(), L"ab"); };
        auto onlyC = [&] {  // A and B went well, and the start with C on and D off crashed
            search(4);
            type("good");
            start();
            crash();
            return start();
        };
        say = onlyC();
        expect(!in(say, "over: it is") && in(say, "checked once more") && !off(L"C.asi") && off(L"D.asi") && !exists(list),
               "a crash that leaves one mod doesn't name it yet: the same mods run once more");
        const std::vector<std::string> notices = modGuardNotices(say);
        std::string shown;
        bool fits = notices.size() <= 2;
        for (const std::string& n : notices) fits &= n.size() <= 190, shown += n + "\n";
        printf("%s", shown.c_str());
        expect(fits && in(shown, "culprit bad") && in(shown, "culprit good"),
               "on the screen that is two short notices, and they say what to type");
        say = type("good");
        expect(!in(say, "over: it is") && in(say, "names no mod") && !exists(state) && !exists(list),
               "one chance crash in A B C D doesn't name C, and sets nothing aside");
        start();
        anyOff = false;
        for (int i = 0; i < 4; i++) anyOff |= off(all[i]);
        expect(!anyOff, "and every mod is on after it");

        onlyC();
        crash();
        say = start();
        expect(in(say, "over: it is C.asi") && !exists(state) && off(L"C.asi") && !off(L"D.asi"),
               "a mod that crashes the game both times is named and set aside");
        onlyC();
        DeleteFileW((mods + L"\\C.asi").c_str());
        expect(stopped(start(), "C.asi is gone") && !exists(list), "removed between the two runs, it stops the search and names no mod");
        onlyC();
        DeleteFileW((mods + L"\\C.asi").c_str());
        expect(stopped(type("bad"), "C.asi is gone") && !exists(list), "and the same when it is removed while the second one runs");

        // A start that hung or closed with no report is answered in the next one, with or without F8: that can be chance too
        for (const bool key : {true, false}) {
            for (const bool back : {false, true}) {
                search(4);
                type("good");
                start();
                auto lost = [&] {
                    if (!key) return void(start());
                    modGuardStart(L"", L"", nullptr, nullptr);
                    modGuardSafeLook(mods + L"\\ViceHook.ini", 'Q', [](int) { return true; });
                    modGuardStart(mods, L"", nullptr, nullptr);
                };
                lost();
                say = type("bad");
                expect(!in(say, "over: it is") && in(say, "checked once more") && !exists(list),
                       key ? "one hang answered under F8 names no mod yet" : "one hang answered in the next start names no mod yet");
                start();
                if (back) lost();
                say = type(back ? "bad" : "good");
                expect(back ? in(say, "over: it is C.asi") && exists(list) : in(say, "names no mod") && !exists(list),
                       back ? "the mod is named when it hangs again" : "and none is when it doesn't come back");
            }
        }
        search(4);
        put(mods + L"\\E.asi", "");
        std::string why;
        expect(off(L"E.asi") && modGuardCheck(L"E.asi", why) == ModAside::held, "a mod that comes in while a round runs is off in that start too");
        expect(!off(L"A.asi") && !off(L"ViceMenu.asi") && !off(L"scripts\\builtin"), "the round's own mods, ViceMenu and its Lua mods stay on");
        type("stop");
        start();
        expect(!off(L"E.asi"), "and it is on again after the search");

        search(4);  // A is set aside while the second start runs, so that start went well without it
        type("bad");
        start();
        put(list, "A.asi|-|script|2026-12-22 00:00|A.asi+0x10\n");
        expect(stopped(type("good"), "A.asi is set aside") && !in(slurp(list), "B.asi"),
               "a mod set aside while a round runs stops the search at the answer, and B isn't named");

        clear();
        for (int i = 0; i < 5; i++) put(mods + L"\\" + all[i], "");
        put(list, "E.asi|-|crash|then|E.asi+0x1\n");
        start();
        type("start");
        start();
        SetFileAttributesW(list.c_str(), FILE_ATTRIBUTE_READONLY);
        expect(modGuardTurnOn("E.asi") == 2 && off(L"E.asi"), "a mod turned on for this run only is off while a round runs");
        SetFileAttributesW(list.c_str(), FILE_ATTRIBUTE_NORMAL);
        put(list, "A.asi|-|script|then|A.asi+0x1\n");
        SetFileAttributesW(list.c_str(), FILE_ATTRIBUTE_READONLY);
        expect(off(L"A.asi") && modGuardTurnOn("A.asi") == 2 && !off(L"A.asi"), "one of the round's own mods is on again");
        expect(stopped(type("good"), "A.asi is set aside"), "and the search still stops at the answer");
        SetFileAttributesW(list.c_str(), FILE_ATTRIBUTE_NORMAL);

        // Three faults of a plugin that runs from a copy: the line is about that copy, not about what is in the mods folder
        const std::wstring copies = mods + L"\\copies", copy = copies + L"\\A.asi", a = mods + L"\\A.asi";
        CreateDirectoryW(copies.c_str(), nullptr);
        CopyFileW(plugin.c_str(), copy.c_str(), FALSE);
        const HMODULE old = LoadLibraryExW(copy.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
        clear();
        CopyFileW(plugin.c_str(), a.c_str(), FALSE);
        start();
        expect(old && modGuardStrikes(L"A.asi", old, "a hook") && exists(list), "three faults set a plugin aside");
        start();
        expect(off(L"A.asi"), "the same file stays out at the next start");
        clear();
        put(a, "fixed");
        start();
        modGuardStrikes(L"A.asi", old, "a hook");
        start();
        expect(!off(L"A.asi"), "a fixed file copied over the old one while that still ran loads at the next start");

        clear();
        for (int i = 0; i < 3; i++) put(mods + L"\\" + all[i], "");
        put(list, "A.asi|1-1|crash|then|A.asi+0x1\n");
        start();
        expect(in(type("start"), "looking through 3 mods"), "a set-aside plugin whose file changed since is looked through, as it loads");

        clear();
        for (int i = 0; i < 3; i++) put(mods + L"\\" + all[i], "");
        put(list, "B.asi|-|crash|then|B.asi+0x1\n");
        start();
        held = CreateFileW(list.c_str(), GENERIC_READ, FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        expect(in(type("start"), "can't be read") && !exists(state), "no search begins while the set-aside list can't be read");
        expect(modGuardTurnOn("B.asi") == 2, "a plugin turned on then is on for this run only");
        modGuardStrikes(L"A.asi", old, "a hook");
        CloseHandle(held);
        start();
        const std::string kept = slurp(list);
        expect(off(L"B.asi") && in(kept, "B.asi|-|crash") && in(kept, "A.asi|"), "a list that can't be read keeps the lines it has");
        search(4);
        put(list, "H.asi|-|crash|then|H.asi+0x1\n");
        held = CreateFileW(list.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        expect(in(start(), "stands still") && !off(L"C.asi"), "a search stands still with every mod on while that list can't be read");
        CloseHandle(held);
        expect(in(start(), "Culprit search, start 1") && off(L"C.asi"), "and goes on at the next start");

        // Another program has the file open, as a virus scanner does for a few ms after a write: it can be read, not replaced
        auto hold = [](const std::wstring& path) {
            return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        };
        auto letGoSoon = [](HANDLE h) { return std::thread([h] { Sleep(60), CloseHandle(h); }); };
        search(4);
        held = hold(state);
        std::thread soon = letGoSoon(held);
        const bool noted = in(type("good"), "noted: ");
        soon.join();
        expect(held != INVALID_HANDLE_VALUE && noted, "an answer is written once a program that had the file open for a moment lets go");

        start();
        const std::string before = slurp(state);
        held = hold(state);
        g_logged[0] = 0;
        ULONGLONG from = GetTickCount64();
        const std::string refused = type("good");
        const ULONGLONG waited = GetTickCount64() - from;
        printf("  %llu ms, log: %s\n", waited, g_logged);
        expect(in(refused, "couldn't be written") && waited >= 450 && waited < 3000, "a file that stays open is given up on after half a second");
        expect(!before.empty() && slurp(state) == before && !exists(state + L".new"), "the old file is whole then, with nothing left beside it");
        expect(in(g_logged, "ViceHook-culprit.txt can't be written") && in(g_logged, "Windows error 5"), "and the log says so");
        from = GetTickCount64();
        type("good");
        expect(GetTickCount64() - from < 400, "the next try doesn't wait again");
        CloseHandle(held);
        expect(in(type("good"), "noted: "), "and the answer is written once the file is free");

        clear();
        put(list, "G.asi|-|crash|then|G.asi+0x1\nH.asi|-|crash|then|H.asi+0x1\n");
        start();
        held = hold(list);
        soon = letGoSoon(held);
        const int on = modGuardTurnOn("H.asi");
        soon.join();
        expect(on == 1 && in(slurp(list), "G.asi|") && !in(slurp(list), "H.asi|"), "the set-aside list waits for that moment too");
        if (old) FreeLibrary(old);
        DeleteFileW(copy.c_str());
        RemoveDirectoryW(copies.c_str());

        modGuardStart(L"", L"", nullptr, nullptr);
        clear();
        expect(RemoveDirectoryW(mods.c_str()), "and no other file");
    }
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
