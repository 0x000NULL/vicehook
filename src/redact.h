// Takes the Windows user's name out of paths in a text that may be posted: the support zip (bundle.cpp), ViceMenu's
// messages about another ViceHook.dll, and Copy for bug report.
#pragma once
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <string>

// The profile folder of the Windows user, written as %USERPROFILE%, in either slash and any case, also in its short form
// (C:\Users\JOHNSM~1)
inline std::string redact(std::string text) {
    wchar_t prof[MAX_PATH] = L"";
    if (!GetEnvironmentVariableW(L"USERPROFILE", prof, MAX_PATH)) return text;
    wchar_t brief[MAX_PATH] = L"";
    if (GetShortPathNameW(prof, brief, MAX_PATH) >= MAX_PATH) brief[0] = 0;
    std::string needles[4];
    for (int k = 0; k < 2; k++) {
        char u8[MAX_PATH * 3] = "";
        WideCharToMultiByte(CP_UTF8, 0, k ? brief : prof, -1, u8, sizeof(u8), nullptr, nullptr);
        needles[k * 2] = needles[k * 2 + 1] = u8;
        std::replace(needles[k * 2 + 1].begin(), needles[k * 2 + 1].end(), '\\', '/');
    }
    for (const std::string& needle : needles) {
        if (needle.size() < 4) continue;
        for (size_t i = 0; i + needle.size() <= text.size();) {
            if (_strnicmp(text.c_str() + i, needle.c_str(), needle.size()) == 0) {
                text.replace(i, needle.size(), "%USERPROFILE%");
                i += 13;
            } else {
                i++;
            }
        }
    }
    return text;
}
