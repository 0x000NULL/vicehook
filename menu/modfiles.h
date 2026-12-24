// ViceMenu's Mods page: an unpacked mod's folder, checked, moved into the mods folder and removed. Only Windows file
// calls, so tests/settingstest.cpp checks it without the game.
#pragma once

#include <windows.h>

#include <string>
#include <utility>
#include <vector>

#include "modlist.h"
#include "wholefile.h"

namespace vm {

// The file name S as Windows takes it. The menu keeps names in UTF-8; CP is for a name that came in another code page.
inline std::wstring wideName(const std::string& s, UINT cp = CP_UTF8) {
    std::wstring w(static_cast<size_t>(MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(cp, 0, s.data(), static_cast<int>(s.size()), &w[0], static_cast<int>(w.size()));
    return w;
}

// A zip's file name as UTF-8. Explorer writes a name with an accent in the PC's OEM code page and doesn't say so, other
// programs write UTF-8. Open-Zip in installer/install.ps1 is the same rule.
inline std::string entryName(const std::string& name, bool utf8, UINT cp = CP_OEMCP) {
    const int size = static_cast<int>(name.size());
    if (utf8 || name.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), size, nullptr, 0)) return name;
    if (cp == CP_OEMCP && GetOEMCP() == CP_UTF8) cp = 437;  // Windows set to UTF-8 everywhere
    const std::wstring w = wideName(name, cp);
    std::string out(static_cast<size_t>(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
    if (!out.empty()) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &out[0], static_cast<int>(out.size()), nullptr, nullptr);
    return out;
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

// The plugins that the records of the other packages in DIR name. READ gives a file's text. GONE: the lines that ID's own
// record gives up. Where the plugin there is still the one ID put there (HASHOF), the others' records get its SHA-256, so
// the last package that has it can take it out.
template <class Read, class HashOf>
std::vector<std::string> othersPlugins(const std::wstring& dir, const std::string& id,
                                       const std::vector<std::pair<std::string, std::string>>& gone, Read read, HashOf hashOf) {
    std::vector<std::string> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\ViceHook-mods\\*.json").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (_wcsicmp(fd.cFileName, (wideName(id) + L".json").c_str()) == 0) continue;
        const std::wstring path = dir + L"\\ViceHook-mods\\" + fd.cFileName;
        std::string text = read(path);
        bool changed = false;
        for (const auto& x : recordedMod(text).asi) {
            out.push_back(x.first);
            for (const auto& g : gone) {
                const std::wstring w = wideName(x.first);
                if (x.second.empty() || g.second.empty() || !plainPart(x.first) || _wcsicmp(wideName(g.first).c_str(), w.c_str()) != 0 ||
                    _stricmp(g.second.c_str(), x.second.c_str()) == 0) continue;
                bool here = false;
                for (const wchar_t* off : {L"", L".off", L".disabled"})
                    here = here || _stricmp(hashOf(dir + L"\\" + w + off).c_str(), g.second.c_str()) == 0;
                // The writers put the hash right after the file's name.
                const size_t name = text.find("\"" + x.first + "\""), at = name == std::string::npos ? name : text.find("\"" + x.second + "\"", name);
                if (!here || at == std::string::npos || at > text.find('}', name)) continue;
                text.replace(at + 1, x.second.size(), g.second);
                changed = true;
            }
        }
        if (changed) writeWhole(path, text, 10);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return out;
}

// The plugins in DIR that WAS, the last version's record, names and NOW, the file names to keep, doesn't have,
// deleted, turned off or not, when HASHOF says they are still the ones it put there. ANY: something was deleted. Gives
// back the lines of those that are in use.
template <class HashOf>
std::vector<std::pair<std::string, std::string>> removeOldPlugins(const std::wstring& dir, const RecordedMod& was,
                                                                  const std::vector<std::string>& now, HashOf hashOf, bool* any) {
    std::vector<std::pair<std::string, std::string>> left;
    for (const auto& x : was.asi) {
        const std::wstring w = wideName(x.first);
        bool keep = !plainPart(x.first) || x.first.find('/') != std::string::npos || !pluginFile(x.first) || x.second.empty(), stuck = false;
        for (const std::string& n : now) keep = keep || _wcsicmp(wideName(n).c_str(), w.c_str()) == 0;
        if (keep) continue;
        for (const wchar_t* off : {L"", L".off", L".disabled"}) {
            const std::wstring p = dir + L"\\" + w + off;
            const DWORD at = GetFileAttributesW(p.c_str());
            if (at == INVALID_FILE_ATTRIBUTES || (at & FILE_ATTRIBUTE_DIRECTORY)) continue;
            const std::string h = hashOf(p);
            if (!h.empty() && _stricmp(h.c_str(), x.second.c_str()) != 0) continue;  // the player changed it
            if (!h.empty() && removeTree(p)) *any = true;
            else stuck = true;
        }
        if (stuck) left.push_back(x);
    }
    return left;
}

}  // namespace vm
