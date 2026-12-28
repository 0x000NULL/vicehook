// Whole small files (settings, a mod's store): read in one go, told apart from one that is there but can't be read
// now, so nothing is saved over data nobody has seen; and written so that a write that fails keeps the old file. tests/settingstest.cpp checks it without the game.
#pragma once
#include <windows.h>

#include <cstdio>
#include <string>

namespace vm {

enum class FileRead { Missing, Read, Unreadable };

// Reads PATH into OUT. Missing: no such file or folder. Unreadable: it is there, but another program has it locked,
// Windows says no, or it is over MAX bytes; WHY then says which. A locked file is tried TRIES times, 20 ms apart.
inline FileRead readWhole(const std::wstring& path, std::string* out, size_t max, int tries, std::string* why) {
    out->clear();
    DWORD err = 0;
    for (int i = 0; i < tries; i++) {
        if (i) Sleep(20);
        HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f == INVALID_HANDLE_VALUE) {
            err = GetLastError();
            if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) return FileRead::Missing;
        } else {
            char b[16384];
            DWORD n = 0;
            BOOL ok;
            while ((ok = ReadFile(f, b, sizeof(b), &n, nullptr)) != 0 && n && out->size() <= max) out->append(b, n);
            err = ok ? 0 : GetLastError();
            CloseHandle(f);
            if (ok && out->size() <= max) return FileRead::Read;
            out->clear();
            if (ok) return *why = "it is over " + std::to_string(max >> 20) + " MB", FileRead::Unreadable;
        }
        if (err != ERROR_SHARING_VIOLATION && err != ERROR_LOCK_VIOLATION && err != ERROR_ACCESS_DENIED) break;
    }
    if (err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION) *why = "another program has it open";
    else if (err == ERROR_ACCESS_DENIED) *why = "Windows denied access to it";
    else *why = "Windows error " + std::to_string(err);
    return FileRead::Unreadable;
}

// Writes TEXT to a new file next to PATH and puts it in PATH's place, so a full disk or a crash half way leaves the old
// file whole. False: PATH is as it was. A virus scanner can hold the old file for a moment after it was written: a file
// in use is tried TRIES times, 20 ms apart.
inline bool writeWhole(const std::wstring& path, const std::string& text, int tries) {
    const std::wstring tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = fclose(f) == 0 && ok;
    for (int i = 0; ok && i < tries; i++) {
        if (i) Sleep(20);
        if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        if (GetLastError() != ERROR_ACCESS_DENIED && GetLastError() != ERROR_SHARING_VIOLATION) break;
    }
    DeleteFileW(tmp.c_str());
    return false;
}

// Whether the file PATH is there and can be written now. It writes nothing.
inline bool canWrite(const std::wstring& path) {
    const HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    CloseHandle(f);
    return true;
}

// ViceMenu.ini at start: until it was read once, or is known not to be there, what ViceMenu holds is only its
// defaults, and saving them would wipe the player's settings.
struct FirstRead {
    bool known = false;      // read, or no such file: a save may write it
    bool told = false;       // said once that it can't be read
    // One look. True when TEXT is the file's and is to be applied.
    bool look(const std::wstring& path, std::string* text, size_t max, std::string* why) {
        const FileRead got = readWhole(path, text, max, 1, why);
        if (got != FileRead::Unreadable) known = true;
        return got == FileRead::Read;
    }
    bool tell() { return !known && !told ? told = true : false; }  // true once, while it can't be read
};

}  // namespace vm
