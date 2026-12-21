// The delay-load helper's notify hook in ViceHook.dll and ViceMenu.asi: version.dll and winhttp.dll come from Windows'
// folder by their full path. By name alone the helper takes a mod's file of that name beside the layer's program, and a
// blocked or incomplete one there raises 0xC06D007E at the first call. Include it in one source file of each.
#pragma once
#include <windows.h>

#include <delayimp.h>

static FARPROC WINAPI systemDllForDelayLoad(unsigned what, PDelayLoadInfo d) {
    if (what != dliNotePreLoadLibrary || (_stricmp(d->szDll, "version.dll") && _stricmp(d->szDll, "winhttp.dll"))) return nullptr;
    char path[MAX_PATH];
    const UINT n = GetSystemDirectoryA(path, MAX_PATH);
    if (!n || n > MAX_PATH - 16) return nullptr;
    path[n] = '\\';
    strcpy_s(path + n + 1, MAX_PATH - n - 1, d->szDll);
    return reinterpret_cast<FARPROC>(LoadLibraryExA(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
}
extern "C" const PfnDliHook __pfnDliNotifyHook2 = systemDllForDelayLoad;
