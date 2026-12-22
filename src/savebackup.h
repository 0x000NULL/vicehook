// Copies the player's saves once when ViceHook starts and keeps the last 10 copies, and puts a copy back at the next start
// (B69). core.cpp calls applySavedRestore and startSaveBackup, console.cpp the commands at the end. The rest is here so
// tests/savebackuptest.cpp can run it on a made-up folder tree: it reads the environment, the clock and the disk's free
// space only through what the caller passes in.
//
// Nothing in the save folder is ever written or deleted. A restore renames the whole folder, only in applyRestore and
// only before the runner has read it. The copies are under our own
// <LOCALAPPDATA>\ViceHook\save-backups\<8 hex of the save folder's path>.
#pragma once

#include <windows.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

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
    std::function<uint64_t()> clock;                                      // the UTC time as a FILETIME number. Empty: the PC's
    std::function<uint64_t(const std::wstring&)> freeBytes;               // empty: asks Windows
    std::function<bool(HANDLE, const void*, DWORD)> write;                // empty: WriteFile
    std::function<void(const std::wstring&)> whileOpen;                   // tests: a save file is open and not yet read
    std::function<void(const std::wstring&)> beforeRename;                // tests: the .partial folder is whole
    std::function<void(const char*)> step;                                // tests: something on the disk just changed
    DWORD onlineWaitMs = 60000;                                           // how long files kept online only get to arrive
    DWORD retryMs = 250;                                                  // the wait before a save is read again
    DWORD renameMs = 2000;                                                // how long a folder in use may block a rename
    std::function<std::string()> otherGame;                               // another game that runs. Empty: not asked
    std::wstring mods;                                                    // the folder with the queue, whose copy is not deleted
};

enum class Result { Made, Same, None };  // None: no backup, and the log says why
Result backUp(const std::wstring& saves, const Options& opt);

struct Backup {
    std::string id, stamp;           // before-<stamp> for one from before a restore, else the stamp
    bool before = false;
    std::string runner;
    uint64_t bytes = 0;
    std::vector<std::string> saves;  // SARC0015 and so on
};
std::vector<Backup> listBackups(const std::wstring& saves, const Options& opt);  // the newest first

// Tells whether another ViceHook uses this save folder. It holds the name until it is deleted.
struct InUse {
    explicit InUse(const std::wstring& folder);
    ~InUse();
    InUse(const InUse&) = delete;
    InUse& operator=(const InUse&) = delete;
    std::wstring saves;
    HANDLE handle = nullptr;
    bool alone = false;
};

// One line of the process list.
struct Program {
    DWORD pid = 0, parent = 0;
    std::wstring name;
};
// The name of another runner's program in the list, or nothing. A runner may start itself again as a child, so the
// programs that started this one don't count when they have its name. Nor do the ones this one started: Kelvaroq keeps a
// second kelvaroq-engine.exe that waits for the end of the game.
std::string otherRunner(const std::vector<Program>& all, DWORD self);

// What Options::otherGame gives when Windows can't say what runs.
inline constexpr const char* kNoProcessList = "Windows gives no process list";

// The steps of a restore. mods is the folder ViceHook.dll is in. Those that give text give why not, or nothing.
std::string noRestoreHere(const Host& host, const std::wstring& mods);  // a runner that may read a save before us
std::string queueRestore(const std::wstring& mods, const std::wstring& saves, const std::string& id, const Options& opt);
// saves: the save folder of this start, to name what a broken record leaves beside it.
std::string cancelRestore(const std::wstring& mods, const Options& opt, const std::wstring& saves = {});
std::string queuedRestore(const std::wstring& mods);  // the queued copy's id, or nothing
bool restoreBegun(const std::wstring& mods);          // the copy is not only queued: a start has moved a folder already

// Why the next start won't put the queued copy in until the player queues it again, or nothing: the saves are more than a
// day newer than the queue, or the clock can't tell.
std::string restoreAsks(const std::wstring& mods, const Options& opt);

struct Applied {
    // Kept: waits for another start. CalledOff: the saves are as they were. Stuck: they are still set aside
    enum Outcome { None, Kept, CalledOff, Done, Stuck } outcome = None;
    std::string text;
};
Applied applyRestore(const std::wstring& mods, const Host& host, std::unique_ptr<InUse>& use, const Options& opt);
// Keeps the replaced saves as a copy and takes the queue away. Gives why it is not finished, or nothing.
std::string finishRestore(const std::wstring& mods, const std::wstring& saves, const Applied& applied, const Options& opt);
std::wstring iniFolder(const std::wstring& ini);  // [saves] folder= without the profile calls, which read the registry

// ---- The running game ----

// Tells other ViceHooks that this game uses its saves, and puts a queued copy in. Only from DllMain: later the runner may
// have read a save.
void applySavedRestore(const std::wstring& mods, void (*log)(const char* fmt, ...));

// Starts the start-up copy, and the end of a restore, on a thread of its own and returns at once. ini is ViceHook.ini's path.
void startSaveBackup(const std::wstring& ini, void (*log)(const char* fmt, ...));

struct Status {
    enum { Off = -1, Idle, Busy, Pending, Finishing, Asking } state = Off;
    std::string saves, queued, last;  // the folder, the queued copy's id, what the last command or start did
    std::string asks;                 // with Asking: why the next start won't put the copy in
};
Status status();  // reads the queue file, and with a copy queued the dates of the saves, so not in every frame
std::vector<Backup> listNow();
// Each runs on a thread of its own. They give why it did not start, or nothing; status().last then has the result.
std::string backUpNow();
std::string restoreNext(const std::string& id);
std::string cancelNow();

}  // namespace savebackup
