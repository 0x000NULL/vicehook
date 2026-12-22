// ViceMenu's Mods page: an unpacked mod's folder, checked, moved into the mods folder and removed. Only Windows file
// calls, so tests/settingstest.cpp checks it without the game.
#pragma once

#include <windows.h>

#include <string>

namespace vm {

// The file name S as Windows takes it. The menu keeps names in UTF-8; CP is for a name that came in another code page.
inline std::wstring wideName(const std::string& s, UINT cp = CP_UTF8) {
    std::wstring w(static_cast<size_t>(MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), &w[0], static_cast<int>(w.size()));
    return w;
}

// True when everything under DIR can be read and is a plain file or folder, DIR too.
inline bool plainTree(const std::wstring& dir) {
    const DWORD at = GetFileAttributesW(dir.c_str());
    if (at == INVALID_FILE_ATTRIBUTES || (at & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    do {
        const std::wstring name = fd.cFileName;
        if (name == L"." || name == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ok = false;
        else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok = plainTree(dir + L"\\" + name);
    } while (ok && FindNextFileW(h, &fd));
    ok = ok && GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(h);
    return ok;
}

// PATH, a file or a folder with all that is in it, gone for good. A link goes, what it leads to stays. True when it is
// gone.
inline bool removeTree(const std::wstring& path) {
    const DWORD at = GetFileAttributesW(path.c_str());
    if (at == INVALID_FILE_ATTRIBUTES) return true;
    const bool link = (at & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    if ((at & FILE_ATTRIBUTE_READONLY) && !link) SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    if (!(at & FILE_ATTRIBUTE_DIRECTORY)) return DeleteFileW(path.c_str()) != 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = link ? INVALID_HANDLE_VALUE : FindFirstFileW((path + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring name = fd.cFileName;
            if (name != L"." && name != L"..") removeTree(path + L"\\" + name);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return RemoveDirectoryW(path.c_str()) != 0;
}

// Every file under FROM into TO (folders made), replacing files of the same name; others in TO are kept. TOP: FROM is
// the mod's own folder, where vh.store keeps the player's values in store.json and config.ini has their settings. One that is already in TO stays. A link
// is not moved, and the answer is false.
inline bool moveTree(const std::wstring& from, const std::wstring& to, bool top = true) {
    const DWORD at = GetFileAttributesW(from.c_str());
    if (at == INVALID_FILE_ATTRIBUTES || (at & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    CreateDirectoryW(to.c_str(), nullptr);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    do {
        const std::wstring name = fd.cFileName, a = from + L"\\" + name, b = to + L"\\" + name;
        if (name == L"." || name == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ok = false;
        else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok = moveTree(a, b, false) && ok;
        else if (top && (_wcsicmp(name.c_str(), L"store.json") == 0 || _wcsicmp(name.c_str(), L"config.ini") == 0) && GetFileAttributesW(b.c_str()) != INVALID_FILE_ATTRIBUTES) continue;
        else ok = MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) && ok;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return ok;
}

}  // namespace vm
