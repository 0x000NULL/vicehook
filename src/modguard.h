// The crash guard (B66): a plugin whose own code crashed the game, stopped its script or got it switched off after three
// faults is set aside: the next start leaves it out and says which one and why. No mod file or setting is touched: the
// list is ViceHook-setaside.txt beside ViceHook.dll, and turning the plugin back on deletes its line.
// Safe mode (B67): a start with every plugin and Lua mod left out. The culprit search (B67, src/culprit.h) leaves out half
// of the suspects each start, and every mod it has no answer for yet. A mod is named by its file
// ("Foo.asi"), or "scripts\foo" for a Lua mod.
#pragma once
#include <windows.h>

#include <string>
#include <vector>

// DIR is the mods folder, COPIES where the plugins' copies are loaded from ("" for none), SELF ViceHook.dll. NAME gives
// a module's real path (GetModuleFileNameW without ViceHook's hook on it). Before this call nothing is ever blamed. Once
// for each start of the game: a culprit search goes on by one round here. Returns what to tell the player about it.
std::string modGuardStart(const std::wstring& dir, const std::wstring& copies, HMODULE self,
                          DWORD(WINAPI* name)(HMODULE, LPWSTR, DWORD));
// DIR is a second folder that plugins come from (VISE's plugins folder), known only after the start: one that crashed there
// is set aside too. The culprit search looks through the mods folder only.
void modGuardAlso(const std::wstring& dir);
// That text as at most two notices that each fit on the screen. The log has all of it.
std::vector<std::string> modGuardNotices(const std::string& say);
// The game is dying of an exception at AT: when that is in a plugin's own module, its line is added. Returns the crash
// report's text about it ("" when the address is in no plugin: the game, ViceHook, another DLL).
std::string modGuardCrash(const void* at);
// A plugin's script faulted at AT and was stopped: the same, but a plugin reload in this run tries it again. True when
// it is set aside for the next start (its line was written).
bool modGuardFault(const void* at);
// ViceHook switched FILE ("Foo.asi", running as MODULE) off after three faults, the last in WHAT ("an event handler"): the
// same as a script.
bool modGuardStrikes(const std::wstring& file, HMODULE module, const char* what);

// Safe mode, decided while the game starts and kept for the whole run: INI (ViceHook.ini) has [safe] mode=1, or KEY is
// DOWN. Call it as often as you like before the plugins load.
bool modGuardSafeLook(const std::wstring& ini, int key, bool (*down)(int));
// Whether this run is in safe mode: ask before loading anything that isn't ViceHook's own.
bool modGuardSafeMode();
void modGuardSafeKey(const std::string& name);  // the key's name for the search's texts, "" for none ("F8" until it is set)
std::string modGuardSafeSet(bool on);  // writes [safe] mode; the console's answer

// The console's "culprit" command: WORD is "" (how it stands), "start", "good", "bad" or "stop". Returns the answer.
std::string modGuardCulprit(const std::string& word);

enum class ModAside {
    no,    // load it
    aside, // leave it out; WHY says what it did
    held,  // leave it out of this start only (safe mode or the culprit search); WHY says which
    host,  // it runs other people's scripts (or is the menu), so it stays on; WHY says what it did, once
};
// FILE as in the mods folder ("Foo.asi"). LOOK only asks: without it the answer counts as a load, which uses up the new
// try after a script fault and drops the line of a changed file or of a host.
ModAside modGuardCheck(const std::wstring& file, std::string& why, bool look = false);
// FILE in UTF-8. 1 it is on again; 2 for this run only, since ViceHook-setaside.txt can't be written; 0 it wasn't set aside
int modGuardTurnOn(const std::string& file);
std::vector<std::string> modGuardList();                             // "Foo.asi: it crashed the game at ..." for each
