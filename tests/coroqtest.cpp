// coroqtest: ViceHook.dll's coroq_on_title_mapped (src/core.cpp) called the way Coroq's docs say: the DLL is loaded, then
// the export is called once with the title's structure. A copy of ViceHook.dll in a folder of its own is given a null
// structure, another version, a short one, an image under 64 MB and one whose size doesn't match, and says why it
// refuses each. Then a 64 MB image, with a structure longer than today's: taken, and ViceHook's own thread finds it.
// Last, a renamed copy beside it is off and refuses.
// Usage: coroqtest <ViceHook.dll>
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

struct Title {
    uint32_t structSize, version;
    void* imageBase;
    uint64_t imageSize;
    const wchar_t* exePath;
    uint64_t later[2];  // fields a later Coroq may add
};
constexpr uint32_t kToday = 32;
using Entry = int32_t (*)(const Title*);

int g_fail;
void check(const char* what, bool ok, long got) {
    printf("%s %s (got %ld)\n", ok ? "pass" : "FAIL", what, got);
    g_fail += !ok;
}
void refuses(Entry entry, const char* what, const Title* title, int32_t code) {
    const int32_t got = entry(title);
    check(what, got == code, got);
}

Entry loadCopy(const wchar_t* dll, const std::wstring& to) {
    if (!CopyFileW(dll, to.c_str(), FALSE)) return nullptr;
    HMODULE m = LoadLibraryExW(to.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    return m ? reinterpret_cast<Entry>(GetProcAddress(m, "coroq_on_title_mapped")) : nullptr;
}

// Waits up to 10 s for TEXT in the log at PATH
bool logSays(const std::wstring& path, const char* text) {
    for (int i = 0; i < 100; i++, Sleep(100)) {
        std::ifstream f(path);
        std::stringstream ss;
        ss << f.rdbuf();
        if (ss.str().find(text) != std::string::npos) return true;
    }
    return false;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return printf("usage: coroqtest <ViceHook.dll>\n"), 2;
    wchar_t exe[MAX_PATH], tmp[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring dir = std::wstring(tmp) + L"vhcoroq-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring log = dir + L"\\ViceHook.log";
    Entry entry = loadCopy(argv[1], dir + L"\\ViceHook.dll");
    if (!entry) return printf("FAIL ViceHook.dll would not load or has no coroq_on_title_mapped\n"), 1;

    // A 64 MB image: this program's headers, SizeOfImage set to the region's size
    auto self = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(self + reinterpret_cast<IMAGE_DOS_HEADER*>(self)->e_lfanew);
    const uint64_t size = 64ull << 20;
    auto big = static_cast<uint8_t*>(VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!big) return printf("FAIL no 64 MB for the image\n"), 1;
    memcpy(big, self, nt->OptionalHeader.SizeOfHeaders);
    reinterpret_cast<IMAGE_NT_HEADERS*>(big + reinterpret_cast<IMAGE_DOS_HEADER*>(big)->e_lfanew)->OptionalHeader.SizeOfImage =
        static_cast<DWORD>(size);
    const Title good{kToday, 1, big, size, exe, {}};

    refuses(entry, "a null structure: refused (1)", nullptr, 1);
    Title t = good;
    t.version = 2;
    refuses(entry, "a structure of another version: refused (1)", &t, 1);
    t = good, t.structSize = kToday - 8;
    refuses(entry, "a structure under 32 bytes: refused (1)", &t, 1);
    t = good, t.imageBase = nullptr;
    refuses(entry, "no image: refused (3)", &t, 3);
    t = good, t.imageBase = self, t.imageSize = nt->OptionalHeader.SizeOfImage;
    refuses(entry, "an image under 64 MB: refused (3)", &t, 3);
    t = good, t.imageSize = size - 4096;
    refuses(entry, "an image whose size doesn't match its header: refused (3)", &t, 3);
    check("ViceHook.log says why a structure is refused", logSays(log, "Coroq: its title structure is not one"), 0);

    t = good, t.structSize = sizeof(Title);
    refuses(entry, "a 64 MB image, and a structure longer than today's: taken (0)", &t, 0);
    check("ViceHook.log says it runs on Coroq", logSays(log, "running on Coroq"), 0);
    check("ViceHook's own thread finds that image", logSays(log, "found by a launcher's gameImageSet"), 0);
    refuses(entry, "the same image a second time: still taken (0)", &good, 0);

    Entry renamed = loadCopy(argv[1], dir + L"\\Renamed.dll");
    if (renamed) refuses(renamed, "a renamed copy beside it is off: refused (2)", &good, 2);
    else check("a renamed copy loads", false, 0);
    printf(g_fail ? "FAIL\n" : "PASS\n");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), g_fail ? 1 : 0);  // ViceHook's start thread is still looking at the image
    return 0;
}
