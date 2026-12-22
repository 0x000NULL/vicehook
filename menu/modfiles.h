// ViceMenu's Mods page: moving an unpacked mod into the mods folder. Only Windows file calls, so tests/settingstest.cpp
// checks it without the game.
#pragma once

#include <windows.h>

#include <string>

namespace vm {

// Every file under FROM into TO (folders made), replacing files of the same name; others in TO are kept. TOP: FROM is
// the mod's own folder, where vh.store keeps the player's values in store.json. One that is already in TO stays.
inline bool moveTree(const std::wstring& from, const std::wstring& to, bool top = true) {
    CreateDirectoryW(to.c_str(), nullptr);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    do {
        const std::wstring name = fd.cFileName, a = from + L"\\" + name, b = to + L"\\" + name;
        if (name == L"." || name == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok = moveTree(a, b, false) && ok;
        else if (top && _wcsicmp(name.c_str(), L"store.json") == 0 && GetFileAttributesW(b.c_str()) != INVALID_FILE_ATTRIBUTES) continue;
        else ok = MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) && ok;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

}  // namespace vm
