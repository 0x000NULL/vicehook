// configGet..., configSet, configVersion and modLog: a plugin's own <plugin>.ini and <plugin>.log beside its .asi (B87).
// The work is in modfiles.h; here is whose file it is. The ...In ones take the file's path, for hosts that run scripts.
#define VICEHOOK_BUILDING
#include <windows.h>

#include <intrin.h>

#include <atomic>
#include <cfloat>
#include <climits>
#include <cstring>
#include <string>

#include "../sdk/inc/main.h"
#include "core.h"
#include "modfiles.h"

namespace {
// Never destroyed: its thread runs until the process ends.
ModFiles& files() {
    static ModFiles* f = new ModFiles([](const std::string& line) { vhLog("%s", line.c_str()); });
    return *f;
}
std::atomic<bool> g_used{false};  // files() was called: a crash must not be the first to make it

// Is M ViceHook itself, the game, a DLL of Windows, or nothing: no plugin that could have a file here? PATH gets its file.
bool noPlugin(HMODULE m, wchar_t (&path)[1024]) {
    wchar_t windows[MAX_PATH];
    const DWORD n = m ? GetModuleFileNameW(m, path, 1024) : 0;
    const UINT w = GetWindowsDirectoryW(windows, MAX_PATH);
    return !n || n >= 1024 || m == moduleOf(&g_used) || m == GetModuleHandleW(nullptr) || m == reinterpret_cast<HMODULE>(gameBase()) ||
           (w && w < MAX_PATH && _wcsnicmp(path, windows, w) == 0 && path[w] == L'\\');
}
// The plugin that CODE is in, null for none, and its file in PATH. When a handler's last statement is the call, the compiler
// may make it a jump: CODE is then in ViceHook, which called the handler, so the plugin it is running counts. Only then: a
// function put in with hookInstall is called by the game, and may run while ViceHook runs some other plugin. Inside a native
// that plugin called nobody counts: the call can be from another plugin's hook on the native, or from its watcher.
HMODULE pluginAt(const void* code, wchar_t (&path)[1024]) {
    HMODULE m = moduleOf(code);
    if (m && m == moduleOf(&g_used)) m = callbackModule();
    return noPlugin(m, path) ? nullptr : m;
}
// The file of the plugin that CODE is in, with EXT for .asi. A plugin runs from a copy; GetModuleFileNameW gives its place
// in the mods folder (core.cpp's hook on it).
bool fileOf(const void* code, const wchar_t* ext, std::wstring* out) {
    wchar_t path[1024];
    if (pluginAt(code, path)) {
        std::wstring p = path;
        const size_t dot = p.find_last_of(L'.'), slash = p.find_last_of(L"\\/");
        if (dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash)) p.resize(dot);
        p += ext;
        if (ModFiles::pathOk(p, ext)) return g_used = true, *out = std::move(p), true;
    }
    static std::atomic<bool> said{false};
    if (!said.exchange(true))
        vhLog("configGet, configSet, modLog: a call that is no plugin's got its default. ViceHook's and ViceMenu's names are "
              "taken, and a call that ends a thread's main function or a hook's function can look like Windows' or the game's own");
    return false;
}
bool pathOf(const char* utf8, const wchar_t* ext, std::wstring* out) {
    wchar_t path[1024];
    if (!utf8 || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8, -1, path, 1024) || !ModFiles::pathOk(path, ext)) return false;
    for (wchar_t* c = path; *c; c++)
        if (*c == L'/') *c = L'\\';  // one file, one name
    return g_used = true, *out = path, true;
}
bool valueOf(const void* code, const char* section, const char* key, std::string* out) {
    std::wstring path;
    return key && fileOf(code, L".ini", &path) && files().get(path, section ? section : "", key, out);
}
int give(bool found, const std::string& value, const char* def, char* out, int cap) {
    const char* s = found ? value.c_str() : def ? def : "";
    size_t n = strlen(s);
    if (out && cap > 0) {
        size_t cut = n < static_cast<size_t>(cap) ? n : static_cast<size_t>(cap) - 1;
        while (cut && cut < n && (s[cut] & 0xC0) == 0x80) cut--;  // never half a character
        memcpy(out, s, cut), out[cut] = 0;
    }
    return found || def ? static_cast<int>(n) : -1;
}
BOOL put(const std::wstring& path, const char* section, const char* key, const char* value) {
    const std::string v = value ? value : "";
    return files().set(path, section ? section : "", key, value ? &v : nullptr) ? TRUE : FALSE;
}
}  // namespace

HMODULE pluginOf(const void* code) {
    wchar_t path[1024];
    return pluginAt(code, path);
}

void modFilesReread() {
    if (g_used) files().reread();
}
void modFilesFlush() {
    if (g_used) files().flushNow();
}

VH_API int configGetInt(const char* section, const char* key, int def) {
    std::string s;
    long long n;
    return valueOf(_ReturnAddress(), section, key, &s) && vm::parseInt(s, &n) && n >= INT_MIN && n <= INT_MAX ? static_cast<int>(n) : def;
}
VH_API float configGetFloat(const char* section, const char* key, float def) {
    std::string s;
    double d;
    long long n;
    if (!valueOf(_ReturnAddress(), section, key, &s)) return def;
    if (!vm::parseFloat(s, &d)) {
        if (!vm::parseInt(s, &n)) return def;  // 0x hex
        d = static_cast<double>(n);
    }
    return d >= -FLT_MAX && d <= FLT_MAX ? static_cast<float>(d) : def;
}
VH_API BOOL configGetBool(const char* section, const char* key, BOOL def) {
    std::string s;
    return valueOf(_ReturnAddress(), section, key, &s) ? vm::boolOr(&s, def != FALSE) : def;
}
VH_API int configGetString(const char* section, const char* key, const char* def, char* out, int cap) {
    std::string s;
    const bool found = valueOf(_ReturnAddress(), section, key, &s);
    return give(found, s, def, out, cap);
}
VH_API BOOL configSet(const char* section, const char* key, const char* value) {
    std::wstring path;
    return key && fileOf(_ReturnAddress(), L".ini", &path) ? put(path, section, key, value) : FALSE;
}
VH_API int configVersion() {
    std::wstring path;
    return fileOf(_ReturnAddress(), L".ini", &path) ? files().version(path) : 0;
}
VH_API BOOL modLog(const char* utf8) {
    std::wstring path;
    return utf8 && fileOf(_ReturnAddress(), L".log", &path) && files().log(path, utf8) ? TRUE : FALSE;
}

VH_API int configGetStringIn(const char* iniPath, const char* section, const char* key, const char* def, char* out, int cap) {
    std::wstring path;
    std::string s;
    const bool found = key && pathOf(iniPath, L".ini", &path) && files().get(path, section ? section : "", key, &s);
    return give(found, s, def, out, cap);
}
VH_API BOOL configSetIn(const char* iniPath, const char* section, const char* key, const char* value) {
    std::wstring path;
    return key && pathOf(iniPath, L".ini", &path) ? put(path, section, key, value) : FALSE;
}
VH_API int configVersionIn(const char* iniPath) {
    std::wstring path;
    return pathOf(iniPath, L".ini", &path) ? files().version(path) : 0;
}
VH_API BOOL modLogIn(const char* logPath, const char* utf8) {
    std::wstring path;
    return utf8 && pathOf(logPath, L".log", &path) && files().log(path, utf8) ? TRUE : FALSE;
}