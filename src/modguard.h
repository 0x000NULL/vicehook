// The crash guard (B66): a plugin whose own code crashed the game, or stopped its script, is set aside: the next start
// leaves it out and says which one and why. No mod file or setting is touched: the list is ViceHook-setaside.txt beside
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
// it is set aside for the next start.
bool modGuardFault(const void* at);

enum class ModAside {
    no,    // load it
    aside, // leave it out; WHY says what it did
    host,  // it runs other people's scripts (or is the menu), so it stays on; WHY says what it did, once
};
ModAside modGuardCheck(const std::wstring& file, std::string& why);  // FILE as in the mods folder ("Foo.asi")
bool modGuardTurnOn(const std::string& file);                        // UTF-8; false when it wasn't set aside
std::vector<std::string> modGuardList();                             // "Foo.asi: it crashed the game at ..." for each
