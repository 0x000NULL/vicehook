// The crash guard (B66): a plugin whose own code crashed the game, stopped its script or got it switched off after three
// faults is set aside: the next start leaves it out and says which one and why. No mod file or setting is touched: the list is ViceHook-setaside.txt beside
// ViceHook.dll, and turning the plugin back on deletes its line.
#pragma once
#include <windows.h>

#include <string>
#include <vector>

// DIR is the mods folder, COPIES where the plugins' copies are loaded from ("" for none), SELF ViceHook.dll. NAME gives
// a module's real path (GetModuleFileNameW without ViceHook's hook on it). Before this call nothing is ever blamed.
void modGuardStart(const std::wstring& dir, const std::wstring& copies, HMODULE self,
                   DWORD(WINAPI* name)(HMODULE, LPWSTR, DWORD));
// The game is dying of an exception at AT: when that is in a plugin's own module, its line is added. Returns the crash
// report's text about it ("" when the address is in no plugin: the game, ViceHook, another DLL).
std::string modGuardCrash(const void* at);
// A plugin's script faulted at AT and was stopped: the same, but a plugin reload in this run tries it again. True when
// it is set aside for the next start (its line was written).
bool modGuardFault(const void* at);
// ViceHook switched FILE ("Foo.asi") off after three faults, the last in WHAT ("an event handler"): the same as a script.
bool modGuardStrikes(const std::wstring& file, const char* what);

enum class ModAside {
    no,    // load it
    aside, // leave it out; WHY says what it did
    host,  // it runs other people's scripts (or is the menu), so it stays on; WHY says what it did, once
};
ModAside modGuardCheck(const std::wstring& file, std::string& why);  // FILE as in the mods folder ("Foo.asi")
// FILE in UTF-8. 1 it is on again; 2 for this run only, since ViceHook-setaside.txt can't be written; 0 it wasn't set aside
int modGuardTurnOn(const std::string& file);
std::vector<std::string> modGuardList();                             // "Foo.asi: it crashed the game at ..." for each
