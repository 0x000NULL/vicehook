// The crash report (src/crash.cpp) without the game: a child process loads testplugin.asi and calls its crashNow, which
// writes through a null pointer with nothing to catch it. The child dies; the parent reads the report it left.
//   crashtest.exe <testplugin.asi>
#include <windows.h>

#include <cstdio>
#include <string>

#include "../src/crash.h"

int g_failed;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return fprintf(stderr, "usage: crashtest <testplugin.asi>\n"), 2;
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring report = std::wstring(tmp) + L"vh-crashtest-" + std::to_wstring(GetCurrentProcessId()) + L".txt";
    if (argc >= 4 && !wcscmp(argv[2], L"child")) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);  // no Windows error dialog for the child
        crashReportStart(argv[3], [] { return std::string("Plugins loaded: testplugin.asi\nLast natives: none\n"); });
        HMODULE m = LoadLibraryW(argv[1]);
        auto crash = m ? reinterpret_cast<void (*)()>(GetProcAddress(m, "crashNow")) : nullptr;
        if (crash) crash();
        return 3;  // not reached when it crashed
    }
    std::wstring cmd = L"\"" + std::wstring(argv[0]) + L"\" \"" + argv[1] + L"\" child \"" + report + L"\"";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi;
    DeleteFileW(report.c_str());
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 2;
    WaitForSingleObject(pi.hProcess, 30000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    std::string text;
    if (FILE* f = _wfopen(report.c_str(), L"rb")) {
        char b[4096];
        size_t n;
        while ((n = fread(b, 1, sizeof(b), f)) > 0) text.append(b, n);
        fclose(f);
    }
    DeleteFileW(report.c_str());
    printf("child exit 0x%08lX\n%s", code, text.c_str());
    expect(code == EXCEPTION_ACCESS_VIOLATION, "the child died of the access violation (nothing else handled it)");
    expect(text.find("Exception: 0xC0000005") != std::string::npos && text.find("It wrote to address 0x0") != std::string::npos,
           "the report has the exception and what it did");
    expect(text.find("In module: testplugin.asi+0x") != std::string::npos, "the report names the plugin it happened in, with the offset");
    expect(text.find("Plugins loaded: testplugin.asi") != std::string::npos, "the report has ViceHook's own lines (plugins, natives)");
    printf(g_failed ? "FAIL (%d)\n" : "PASS\n", g_failed);
    return g_failed ? 1 : 0;
}
