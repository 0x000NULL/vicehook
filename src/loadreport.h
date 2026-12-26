#pragma once
// B68: the load report. Every plugin of a launch ends up in ViceHook.log as Loaded, Refused with a plain reason, or
// Skipped. loadPlugins makes one call per plugin, then write(). The reasons follow the word "it" and end with what the
// player can do ("needs X.dll, which isn't on this PC. Put X.dll in the mods folder ..."). They come from reading the
// plugin's file: nothing here loads it or runs its code. The thread that loads the plugins only.
#include <windows.h>
#include <string>

namespace loadreport {
void loaded(const std::wstring& file);
// ERROR is the Windows error of the load, or VH_PLUGIN_NEEDS. KNOWN is what is already known to be wrong, without what
// to do about it; empty has the file of DIR read. Returns the whole reason.
std::string refused(const std::wstring& dir, const std::wstring& file, DWORD error, const std::string& known = {});
// Left out on purpose and not tried.
std::string skipped(const std::wstring& file, const std::string& why);
// What to do about a DLL that isn't on this PC.
std::string dllAdvice(const std::string& dll);
// The plugins switched off in DIR (X.asi.off) join the others, all go in ViceHook.log, and the next load starts empty.
// WHAT names them in the first line. An empty DIR adds none that is switched off.
void write(const std::wstring& dir, const char* what = "plugins");
}  // namespace loadreport
