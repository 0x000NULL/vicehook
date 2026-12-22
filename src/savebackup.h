// Copies the player's saves once when ViceHook starts and keeps the last 10 copies (B69). core.cpp calls startSaveBackup
// and nothing else. The rest is here so tests/savebackuptest.cpp can run it on a made-up folder tree: nothing below
// reads the environment, the clock or the disk's free space except through what the caller passes in.
//
// The save folder is only ever listed and read. Everything written or deleted is under our own
// <LOCALAPPDATA>\ViceHook\save-backups\<8 hex of the save folder's path>.
#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <string>

namespace savebackup {

// What decides where the runner keeps its saves.
struct Host {
    std::wstring exe;                                    // the runner's program, full path
    std::wstring cwd;                                    // its current folder when it started
    std::wstring folder;                                 // ViceHook.ini [saves] folder=, or empty
    std::function<std::wstring(const wchar_t*)> env;     // an environment variable; not set reads as empty
    std::function<int(const std::string&)> exeContains;  // 1 the program's file holds this text, 0 it doesn't, -1 can't tell
};

struct Where {
    std::wstring saves;  // <data>\7952987A\saves. Empty: not known for sure, so no backup
    std::string why;     // the rule that gave it, or why there is none
};
Where findSaves(const Host& host);

struct Options {
    std::wstring localAppData;
    std::string runner;                                                   // for backup.json only
    std::function<void(const std::string&)> log;                          // one UTF-8 line
    std::function<SYSTEMTIME()> now;                                      // empty: the PC's local time
    std::function<uint64_t(const std::wstring&)> freeBytes;               // empty: asks Windows
    std::function<bool(HANDLE, const void*, DWORD)> write;                // empty: WriteFile
    std::function<void(const std::wstring&)> whileOpen;                   // tests: a save file is open and not yet read
    std::function<void(const std::wstring&)> beforeRename;                // tests: the .partial folder is whole
    DWORD onlineWaitMs = 60000;                                           // how long files kept online only get to arrive
    DWORD retryMs = 250;                                                  // the wait before a save is read again
};

enum class Result { Made, Same, None };  // None: no backup, and the log says why
Result backUp(const std::wstring& saves, const Options& opt);

// Starts the one backup on a thread of its own and returns at once. ini is ViceHook.ini's path.
void startSaveBackup(const std::wstring& ini, void (*log)(const char* fmt, ...));

}  // namespace savebackup
