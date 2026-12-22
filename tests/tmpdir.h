// A test's own folder or file name in %TEMP%: the name plus this process's ID, so two runs at once (two worktrees, or
// two copies of one test) never write each other's files.
#pragma once
#include <windows.h>

#include <cwchar>
#include <filesystem>
#include <string>

// %TEMP%\<name>-<process ID>, no backslash at the end; nothing is created. What earlier runs left under this name is
// deleted first when their process has ended: a test that still has its DLLs loaded can't delete its own folder.
inline std::wstring ownTemp(const std::wstring& name) {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring base = std::wstring(tmp) + name + L"-";
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((base + L"*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring found = fd.cFileName;
            const std::wstring id = found.size() > name.size() + 1 ? found.substr(name.size() + 1) : L"";
            if (id.empty() || id.size() > 10 || id.find_first_not_of(L"0123456789") != std::wstring::npos) continue;
            const DWORD pid = static_cast<DWORD>(_wcstoui64(id.c_str(), nullptr, 10));
            if (pid != GetCurrentProcessId()) {
                HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, pid);
                const bool running = p ? WaitForSingleObject(p, 0) == WAIT_TIMEOUT : GetLastError() == ERROR_ACCESS_DENIED;
                if (p) CloseHandle(p);
                if (running) continue;
            }
            std::error_code ec;
            std::filesystem::remove_all(std::wstring(tmp) + found, ec);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return base + std::to_wstring(GetCurrentProcessId());
}
