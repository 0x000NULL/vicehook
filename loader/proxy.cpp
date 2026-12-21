// ViceHook's proxy loaders: version.dll, winmm.dll, dinput8.dll and dxgi.dll (loader/LOADER.md). Built once per name
// (PROXY_NAME, PROXY_INC from CMake), with loader/gen/<name>.def, .asm and .inc from tools/loadergen.py.
//
// Placed beside the program, it is loaded in place of the system DLL of that name. Each export is a stub that jumps
// through vh_table, which DllMain fills from the DLL this one stands in front of:
//   - <name>.next.dll beside it, when there is one: a proxy of the same name that was there first (an ASI loader, or
//     another mod's), renamed so both run;
//   - else the system's <name>.dll, by its full path.
// An export that DLL lacks answers 0. Then it loads ViceHook.dll as the XInput loader does (loadvh.h).
// It is built without the C runtime (CMakeLists.txt), so it imports only the Win32 functions it calls.
#include <windows.h>

#include "nocrt.h"

extern "C" void* vh_table[];  // the .asm's table, one entry a stub

namespace {

HMODULE g_self;

#include "loadvh.h"

struct Export {
    WORD ordinal;
    const char* name;
};
const Export kExports[] = {
#include PROXY_INC
};

extern "C" INT_PTR missing() { return 0; }

// The earlier proxy's path beside this one (<name>.next.dll) in CHAINED; false when this DLL's own path is unknown.
bool chainedPath(wchar_t* chained, size_t cap) {
    wchar_t self[MAX_PATH];
    const DWORD n = GetModuleFileNameW(g_self, self, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    size_t i = 0;
    while (self[i] && i + 1 < cap) chained[i] = self[i], i++;
    chained[i] = 0;
    cutFolder(chained, true);
    return wcat(chained, cap, PROXY_NAME L".next.dll");
}

// The DLL to hand calls on to: the earlier proxy beside this one, or the system's.
HMODULE next() {
    wchar_t chained[MAX_PATH];
    if (chainedPath(chained, MAX_PATH) && GetFileAttributesW(chained) != INVALID_FILE_ATTRIBUTES)
        if (HMODULE m = LoadLibraryExW(chained, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) return m;
    wchar_t sys[MAX_PATH];
    const UINT s = GetSystemDirectoryW(sys, MAX_PATH);
    if (!s || s > MAX_PATH - 32) return nullptr;
    if (!wcat(sys, MAX_PATH, L"\\" PROXY_NAME L".dll")) return nullptr;
    HMODULE m = LoadLibraryExW(sys, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return m == g_self ? nullptr : m;
}

}  // namespace

extern "C" BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void*) {  // the entry point: no C runtime
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    g_self = inst;
    DisableThreadLibraryCalls(inst);
    // Filled here, before the program can call any export. A proxy loads the DLL it stands for from DllMain, as
    // every proxy loader does: the system DLLs here take no loader lock of their own when they load.
    HMODULE real = next();
    for (size_t i = 0; i < sizeof(kExports) / sizeof(kExports[0]); i++) {
        FARPROC f = real ? GetProcAddress(real, kExports[i].name ? kExports[i].name : MAKEINTRESOURCEA(kExports[i].ordinal))
                         : nullptr;
        vh_table[i] = f ? reinterpret_cast<void*>(f) : reinterpret_cast<void*>(&missing);
    }
    if (HANDLE t = CreateThread(nullptr, 0, loadViceHook, nullptr, 0, nullptr)) CloseHandle(t);
    return TRUE;
}

// Tests: where this proxy sends its calls.
extern "C" __declspec(dllexport) int vhProxyNext(wchar_t* out, int cap) {
    wchar_t chained[MAX_PATH];
    const bool c = chainedPath(chained, MAX_PATH) && GetModuleHandleW(chained) != nullptr;
    const wchar_t* word = c ? L"next" : L"system";
    int n = 0;
    while (word[n]) n++;
    if (cap <= n) return -1;  // does not fit
    for (int i = 0; i <= n; i++) out[i] = word[i];
    return n;
}
