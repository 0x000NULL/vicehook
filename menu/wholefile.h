// Whole small files (settings, a mod's store): read in one go, told apart from one that is there but can't be read
// now, so nothing is saved over data nobody has seen. tests/settingstest.cpp checks it without the game.
#pragma once
#include <windows.h>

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
