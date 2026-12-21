// Shared by ViceHook's loaders (xinput1_4.cpp, proxy.cpp): loads ViceHook.dll from the mods folder, as
// loader/LOADER.md says. Included inside an unnamed namespace that has g_self, the loader's own module.
//
// The loaders are built without the C runtime (CMakeLists.txt: /NODEFAULTLIB), so they import only the few Win32
// functions they call. Nothing here may use the standard library: fixed buffers, Win32 calls, no new or delete.

// Appends SRC to the text in DST (CAP wide characters). False, with DST unchanged, when it does not fit.
bool wcat(wchar_t* dst, size_t cap, const wchar_t* src) {
    size_t n = 0, m = 0;
    while (dst[n]) n++;
    while (src[m]) m++;
    if (n + m + 1 > cap) return false;
    for (size_t i = 0; i <= m; i++) dst[n + i] = src[i];
    return true;
}

// Cuts PATH after its last "\" or "/" when KEEP_SEPARATOR, else before it: the folder. With no separator it
// becomes empty.
void cutFolder(wchar_t* path, bool keepSeparator) {
    size_t cut = 0;
    bool any = false;
    for (size_t i = 0; path[i]; i++)
        if (path[i] == L'\\' || path[i] == L'/') cut = i, any = true;
    path[any ? cut + (keepSeparator ? 1 : 0) : 0] = 0;
}

// DST = the folder of PATH, then SUFFIX. False if it does not fit.
bool folderThen(wchar_t* dst, size_t cap, const wchar_t* path, const wchar_t* suffix) {
    size_t n = 0;
    while (path[n] && n + 1 < cap) dst[n] = path[n], n++;
    if (path[n]) return false;
    dst[n] = 0;
    cutFolder(dst, false);
    return wcat(dst, cap, suffix);
}

bool isFile(const wchar_t* path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// The one line of ViceHookLoader.log, as plain text in the system's code page and a Windows line end (what the C
// runtime's text mode wrote before). Tries once; a log that cannot be written changes nothing else.
__declspec(noinline) void writeLog(const wchar_t* mods, const wchar_t* verb, const wchar_t* dll, const wchar_t* tail,
                                   const wchar_t* self, DWORD err, bool ok) {
    wchar_t file[MAX_PATH];
    file[0] = 0;
    if (!wcat(file, MAX_PATH, mods) || !wcat(file, MAX_PATH, L"\\ViceHookLoader.log")) return;
    // "loaded <dll> into <self>" or "could not load <dll> (error <n>)", as wide text first
    wchar_t line[2 * MAX_PATH + 64];
    line[0] = 0;
    wcat(line, ARRAYSIZE(line), verb);
    wcat(line, ARRAYSIZE(line), dll);
    wcat(line, ARRAYSIZE(line), tail);
    if (ok) wcat(line, ARRAYSIZE(line), self);
    else {
        wchar_t digits[12];
        int d = 11;
        digits[d] = 0;
        do { digits[--d] = static_cast<wchar_t>(L'0' + err % 10), err /= 10; } while (err && d > 0);
        wcat(line, ARRAYSIZE(line), digits + d);
        wcat(line, ARRAYSIZE(line), L")");
    }
    char bytes[3 * MAX_PATH + 32];
    int len = WideCharToMultiByte(CP_ACP, 0, line, -1, bytes, static_cast<int>(sizeof(bytes)) - 3, nullptr, nullptr);
    if (len <= 0) return;
    len--;  // the terminator is not written
    bytes[len++] = '\r', bytes[len++] = '\n';
    HANDLE f = CreateFileW(file, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD wrote = 0;
    WriteFile(f, bytes, static_cast<DWORD>(len), &wrote, nullptr);
    CloseHandle(f);
}

DWORD WINAPI loadViceHook(void*) {
    if (GetModuleHandleW(L"ViceHook.dll")) return 0;  // already loaded some other way
    wchar_t self[MAX_PATH];
    DWORD n = GetModuleFileNameW(g_self, self, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return 0;
    wchar_t executable[MAX_PATH];
    n = GetModuleFileNameW(nullptr, executable, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return 0;
    const wchar_t* name = executable;
    for (const wchar_t* c = executable; *c; c++)
        if (*c == L'\\') name = c + 1;
    const bool vodka = CompareStringOrdinal(name, -1, L"vodka.exe", -1, TRUE) == CSTR_EQUAL;
    wchar_t here[MAX_PATH], parent[MAX_PATH], mods[MAX_PATH], dll[MAX_PATH];
    here[0] = 0;
    if (!folderThen(here, MAX_PATH, self, L"")) return 0;
    mods[0] = 0;
    if (!wcat(mods, MAX_PATH, here) || !wcat(mods, MAX_PATH, L"\\mods")) return 0;
    if (!vodka && folderThen(parent, MAX_PATH, here, L"") && parent[0]) {
        wchar_t beside[MAX_PATH];
        beside[0] = 0;
        if (wcat(beside, MAX_PATH, parent) && wcat(beside, MAX_PATH, L"\\mods\\ViceHook.dll") && isFile(beside)) {
            mods[0] = 0;
            if (!wcat(mods, MAX_PATH, parent) || !wcat(mods, MAX_PATH, L"\\mods")) return 0;
        }
    }
    dll[0] = 0;
    if (!wcat(dll, MAX_PATH, mods) || !wcat(dll, MAX_PATH, L"\\ViceHook.dll")) return 0;
    if (!isFile(dll)) return 0;  // no ViceHook: XInput only
    HMODULE vh = LoadLibraryExW(dll, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    const DWORD err = vh ? 0 : GetLastError();
    if (vh) writeLog(mods, L"loaded ", dll, L" into ", self, 0, true);
    else writeLog(mods, L"could not load ", dll, L" (error ", self, err, false);
    return 0;
}
