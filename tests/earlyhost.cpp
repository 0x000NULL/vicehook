// ViceHook loaded before the game, with no game: build/Release/earlyhost.exe <ViceHook.dll> [vise_core.dll]
// The order a layer like VODKA or larp uses: ViceHook.dll loads in the layer's own exe, scans it, finds it isn't the
// game and waits; the layer maps the game later. This exe is that layer's exe (64 MB or more, so ViceHook scans it as
// the main module), and the game it maps later is a made-up image handed over with gameImageSet, whose functions lie
// past the end of this exe's file. 0.25.0 to 0.27.0 read them in this exe's file and crashed (#87).
// Each case runs in a child process in a folder of its own under %TEMP%\vh-earlyhost:
//   empty   mods\ViceHook.dll and nothing else
//   guard   testplugin.asi in mods, in two runs of the program. In the first its crashNow is called and it crashes the
//           process, in the second it has to be left out. Only for a ViceHook.dll with the crash guard, and only without
//           vise_core.dll. This is the one test of the guard as the DLL itself starts it: crashtest and reloadtest call
//           modGuardStart on their own. The image has three real handler shapes in it here, so start-up gets to the plugins
//   vise    vise_core.dll beside the exe, loaded first, as VISE's loader does (only when it's given)
//   engine  this exe as enginehook.exe, which loads every .dll and .asi of mods itself, in name order, before the game:
//           one plugin before ViceHook.dll and one after it. ViceHook has to take both over, and start each once
// An empty or vise case passes when the child is still running 5 seconds after the image was handed over, ViceHook.log has its
// start line and the image's, there's no ViceHook-crash.txt, and ViceHook brought in none of kProxyNames.
// Beside each case's exe is a version.dll that can't load; the support bundle, which reads file versions, must still work.
// One pass/FAIL line per check; the exit code is the number that failed.
#include <windows.h>
#include <psapi.h>

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

// 72 MB of zeros: no file bytes, but the image is big enough for ViceHook to take it as the main module
volatile char g_big[72u << 20];

int g_failed;
void expect(bool ok, const char* what, const std::string& detail = "") {
    printf("  %s %s%s%s\n", ok ? "pass" : "FAIL", what, detail.empty() ? "" : ": ", detail.c_str());
    if (!ok) g_failed++;
}

std::string readAll(const std::wstring& path) {
    // shared read: ViceHook keeps its log open
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    std::string s;
    char buf[65536];
    DWORD n = 0;
    while (ReadFile(f, buf, sizeof(buf), &n, nullptr) && n) s.append(buf, n);
    CloseHandle(f);
    return s;
}

bool waitFor(const std::wstring& log, const char* text, DWORD ms, HANDLE child = nullptr) {
    for (DWORD t = 0; t < ms; t += 100) {
        if (readAll(log).find(text) != std::string::npos) return true;
        if (child && WaitForSingleObject(child, 0) == WAIT_OBJECT_0) return false;
        Sleep(100);
    }
    return false;
}

// The first N lines of S, for a FAIL line
std::string firstLines(const std::string& s, int n) {
    size_t at = 0;
    while (n-- > 0 && at != std::string::npos) at = s.find('\n', at ? at + 1 : 0);
    return "\n" + s.substr(0, at);
}

// The last N lines of S, for a FAIL line
std::string lastLines(const std::string& s, int n) {
    size_t at = s.size();
    if (at && s[at - 1] == '\n') at--;
    while (n-- > 0 && at) {
        size_t p = s.rfind('\n', at - 1);
        at = p == std::string::npos ? 0 : p;
    }
    return s.substr(at);
}

// The made-up game: 1 GB reserved, with only its headers and one .text section at 900 MB committed, and 64 functions
// there that aren't native handlers. 900 MB is far past this exe's 72 MB, and whatever lies there is unmapped or this
// image's uncommitted space, so a read of these functions in this exe's file always faults.
constexpr DWORD kImageSize = 1024u << 20, kTextAt = 900u << 20, kTextSize = 1u << 20, kFunctions = 64;
uint8_t* makeImage(bool natives = false) {
    auto b = static_cast<uint8_t*>(VirtualAlloc(nullptr, kImageSize, MEM_RESERVE, PAGE_NOACCESS));
    if (!b || !VirtualAlloc(b, 0x10000, MEM_COMMIT, PAGE_READWRITE) ||
        !VirtualAlloc(b + kTextAt, kTextSize, MEM_COMMIT, natives ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE))
        return nullptr;
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(b);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(b + dos->e_lfanew);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->FileHeader.TimeDateStamp = 0x12345678;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = kImageSize;
    nt->OptionalHeader.SizeOfHeaders = 0x1000;
    nt->OptionalHeader.NumberOfRvaAndSizes = IMAGE_NUMBEROF_DIRECTORY_ENTRIES;
    auto& pdata = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    pdata.VirtualAddress = 0x1000;
    pdata.Size = kFunctions * sizeof(RUNTIME_FUNCTION);
    auto sec = IMAGE_FIRST_SECTION(nt);
    memcpy(sec->Name, ".text", 6);
    sec->VirtualAddress = kTextAt;
    sec->Misc.VirtualSize = kTextSize;
    sec->Characteristics = IMAGE_SCN_CNT_CODE | IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ;
    auto funcs = reinterpret_cast<RUNTIME_FUNCTION*>(b + pdata.VirtualAddress);
    for (DWORD i = 0; i < kFunctions; i++) {
        funcs[i].BeginAddress = kTextAt + i * 0x100;
        funcs[i].EndAddress = funcs[i].BeginAddress + 0x40;
        memset(b + funcs[i].BeginAddress, 0xCC, 0x40);  // int3: not a handler's shape
    }
    // PLAYER_PED_ID, GET_FRAME_COUNT and GET_ID_OF_THIS_THREAD, as handlers: what start-up needs before it loads plugins
    const uint64_t ids[] = {0x6471F11FF69D8A77, 0x030EFF3E882056A7, 0x9410969FAAADA3CB};
    for (int i = 0; natives && i < 3; i++) {
        uint8_t* f = b + funcs[i].BeginAddress;
        memcpy(f, "\x83\x79\x10\x00\x78\x1A\x31\xC0\xC3", 9);  // cmp [rcx+10],0; js; xor eax,eax; ret
        memcpy(f + 0x20, "\x48\xB8", 2);                          // mov rax, its id
        memcpy(f + 0x22, &ids[i], 8);
        f[0x2A] = 0xC3;
    }
    return b;
}

// DLLs that mods such as MFG Unlocker and OptiScaler stand in for beside the program. Loaded by ViceHook, Windows' copy
// takes the name and the mod's never loads (0.21.0 to 0.28.1, version.dll). dxgi.dll and d3d12.dll aren't here: ViceHook
// draws with them, and the layers import them themselves.
const wchar_t* const kProxyNames[] = {L"version.dll", L"winhttp.dll", L"winmm.dll", L"wininet.dll", L"dbghelp.dll", L"dinput8.dll"};

std::wstring widePath(const char* utf8) {
    wchar_t w[1024] = L"";
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, ARRAYSIZE(w));
    return w;
}

// The layer's side, in the child: load, wait to be scanned, then hand the game over and keep running
int child(const std::wstring& dir, bool vise) {
    g_big[0] = 1;
    g_big[sizeof(g_big) - 1] = 1;
    if (vise && !LoadLibraryW((dir + L"\\vise_core.dll").c_str())) return 10;
    bool before[ARRAYSIZE(kProxyNames)];
    for (int i = 0; i < ARRAYSIZE(kProxyNames); i++) before[i] = GetModuleHandleW(kProxyNames[i]) != nullptr;
    // as loader/loadvh.h loads it
    HMODULE vh = LoadLibraryExW((dir + L"\\mods\\ViceHook.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!vh) return 11;
    if (!waitFor(dir + L"\\mods\\ViceHook.log", "is not the game", 30000)) return 12;
    for (int i = 0; i < ARRAYSIZE(kProxyNames); i++)
        if (!before[i] && GetModuleHandleW(kProxyNames[i])) std::wofstream(dir + L"\\took.txt", std::ios::app) << kProxyNames[i] << L' ';
    auto gameImageSet = reinterpret_cast<BOOL (*)(void*, uint64_t)>(GetProcAddress(vh, "gameImageSet"));
    if (!gameImageSet) return 13;
    uint8_t* image = makeImage();
    if (!image || !gameImageSet(image, kImageSize)) return 14;
    // B38/B45: a bone call with no game and off the script thread is FALSE and hooks nothing (the case below checks the log)
    struct Ref { uint64_t a, b; };
    auto setBone = reinterpret_cast<BOOL (*)(Ref, int, float, float, float, float, float, float)>(GetProcAddress(vh, "pedBoneTransformSet"));
    if (!setBone) return 15;
    if (setBone(Ref{1, 2}, 0xD1AB, 0.f, 0.f, 0.f, 1.f, 1.f, 1.f)) return 16;
    // the camera view call with no game and off the script thread: refused, nothing hooked
    auto camera = reinterpret_cast<int (*)()>(GetProcAddress(vh, "cameraViewMode"));
    if (!camera) return 17;
    if (camera() != -2) return 18;
    // a weapon number with no game and off the script thread: FALSE, nothing read or written
    auto weaponStat = reinterpret_cast<BOOL (*)(uint32_t, const char*, float*)>(GetProcAddress(vh, "weaponStatGet"));
    if (!weaponStat) return 19;
    float stat = 0.f;
    if (weaponStat(0x298D4E30u, "accuracy_spread", &stat)) return 20;
    // the first use of the delay-loaded version.dll: Windows' own copy, not the bad one beside this exe
    auto bundle = reinterpret_cast<BOOL (*)(char*, int)>(GetProcAddress(vh, "supportBundle"));
    if (!bundle) return 21;
    char zip[1024] = "";
    if (!bundle(zip, sizeof(zip))) return 22;
    const bool versions = readAll(widePath(zip)).find("  version ") != std::string::npos;
    DeleteFileW(widePath(zip).c_str());
    if (!versions) return 23;
    std::ofstream(dir + L"\\bundled.txt") << "ok";
    Sleep(INFINITE);
    return 0;
}

// The loaded copy of testplugin.asi, or null
FARPROC crashNow() {
    HMODULE mods[512];
    DWORD bytes = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &bytes)) return nullptr;
    for (DWORD i = 0; i < bytes / sizeof(HMODULE) && i < ARRAYSIZE(mods); i++)
        if (FARPROC f = GetProcAddress(mods[i], "crashNow")) return f;
    return nullptr;
}

// The guard case, in the child. Run 1 crashes in the plugin; run 2 returns 0 when the plugin was left out.
int guardChild(const std::wstring& dir, bool first) {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    g_big[0] = 1;
    g_big[sizeof(g_big) - 1] = 1;
    const std::wstring log = dir + L"\\mods\\ViceHook.log";
    HMODULE vh = LoadLibraryExW((dir + L"\\mods\\ViceHook.dll").c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!vh) return 11;
    if (!waitFor(log, "is not the game", 30000)) return 12;
    auto gameImageSet = reinterpret_cast<BOOL (*)(void*, uint64_t)>(GetProcAddress(vh, "gameImageSet"));
    uint8_t* image = makeImage(true);
    if (!gameImageSet || !image || !gameImageSet(image, kImageSize)) return 14;
    if (!first) return !waitFor(log, "is set aside", 30000) ? 32 : crashNow() ? 33 : 0;
    for (int i = 0; i < 300; i++, Sleep(100))
        if (FARPROC f = crashNow()) {
            Sleep(1000);  // past the plugin's own start
            f();
            return 31;
        }
    return 30;
}

// EngineHook leaves the game's DStorageGetFactory import unserved: a call of it ends the program.
HRESULT __stdcall storageTrap(const GUID*, void**) { ExitProcess(50); }

// The image's import of it, as the game has it
void importStorage(uint8_t* image) {
    constexpr DWORD at = 0x4000, names = at + 0x100, slots = at + 0x200, dll = at + 0x300, symbol = at + 0x400;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(image + reinterpret_cast<IMAGE_DOS_HEADER*>(image)->e_lfanew);
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT] = {at, 2 * sizeof(IMAGE_IMPORT_DESCRIPTOR)};
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT] = {slots, 16};
    auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(image + at);
    d->OriginalFirstThunk = names, d->FirstThunk = slots, d->Name = dll;
    memcpy(image + dll, "XCRDAPI.dll", 12);
    memcpy(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(image + symbol)->Name, "DStorageGetFactory", 19);
    *reinterpret_cast<uint64_t*>(image + names) = symbol;
    *reinterpret_cast<void**>(image + slots) = reinterpret_cast<void*>(&storageTrap);
}

// The engine case, in the child. 0 when both plugins were taken over and nothing called the storage import.
int engineChild(const std::wstring& dir) {
    g_big[0] = 1;
    g_big[sizeof(g_big) - 1] = 1;
    const std::wstring mods = dir + L"\\mods\\", log = mods + L"ViceHook.log";
    HMODULE at[3] = {};
    const wchar_t* const names[] = {L"early.asi", L"ViceHook.dll", L"zlate.asi"};
    for (int i = 0; i < 3; i++)
        if (!(at[i] = LoadLibraryW((mods + names[i]).c_str()))) return 11;  // as EngineHook 3.5.1's plugins.rs does
    if (!waitFor(log, "is not the game", 30000)) return 12;
    auto gameImageSet = reinterpret_cast<BOOL (*)(void*, uint64_t)>(GetProcAddress(at[1], "gameImageSet"));
    uint8_t* image = makeImage(true);
    if (image) importStorage(image);
    if (!gameImageSet || !image || !gameImageSet(image, kImageSize)) return 14;
    if (!waitFor(log, "] ready: ", 30000)) return 40;
    auto count = reinterpret_cast<int (*)()>(GetProcAddress(at[1], "getPluginCount"));
    if (!count || count() != 2) return 41;
    for (int i : {0, 2}) {
        auto calls = reinterpret_cast<int (*)()>(GetProcAddress(at[i], "onLoadCalls"));
        if (!calls || calls() != 1) return 42;
    }
    // A mod's texture swap is refused, not tried
    auto swap = reinterpret_cast<int (*)(const char*, uint64_t, uint32_t, uint32_t, const void*)>(GetProcAddress(at[1], "textureSwapAdd"));
    if (!swap || swap(nullptr, 0x1000, 4, 4, "abc")) return 44;
    char layer[512] = "";
    auto name = reinterpret_cast<int (*)(char*, int)>(GetProcAddress(at[1], "getLayerName"));
    return name && name(layer, sizeof(layer)) && !strncmp(layer, "EngineHook (", 12) ? 0 : 43;
}

std::wstring here() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(nullptr, p, MAX_PATH);
    return p;
}

void runCase(const char* name, const std::wstring& hook, const std::wstring& vise) {
    printf("%s\n", name);
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring root = std::wstring(tmp) + L"vh-earlyhost", dir = root + L"\\" + std::wstring(name, name + strlen(name));
    CreateDirectoryW(root.c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW((dir + L"\\mods").c_str(), nullptr);
    for (const wchar_t* f : {L"\\mods\\ViceHook.log", L"\\mods\\ViceHook-crash.txt", L"\\mods\\ViceHook.ini", L"\\took.txt", L"\\bundled.txt"})
        DeleteFileW((dir + f).c_str());
    std::wstring exe = dir + L"\\earlyhost.exe";
    bool copied = CopyFileW(here().c_str(), exe.c_str(), FALSE) &&
                  CopyFileW(hook.c_str(), (dir + L"\\mods\\ViceHook.dll").c_str(), FALSE) &&
                  (vise.empty() || CopyFileW(vise.c_str(), (dir + L"\\vise_core.dll").c_str(), FALSE));
    std::ofstream(dir + L"\\version.dll") << "not a DLL";
    expect(copied, "the case's folder is set up");
    if (!copied) return;

    std::wstring cmd = L"\"" + exe + L"\" --child " + (vise.empty() ? L"plain" : L"vise");
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) {
        expect(false, "the child starts");
        return;
    }
    std::wstring log = dir + L"\\mods\\ViceHook.log";
    bool scanned = waitFor(log, "is not the game", 30000, pi.hProcess);
    bool handed = scanned && waitFor(log, "gameImageSet: the game image given", 10000, pi.hProcess);
    if (handed) WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    bool alive = code == STILL_ACTIVE;
    if (alive) TerminateProcess(pi.hProcess, 0), WaitForSingleObject(pi.hProcess, 5000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    std::string text = readAll(log);
    char codeText[32];
    snprintf(codeText, sizeof(codeText), "exit code 0x%08lX", code);
    expect(text.find("] ViceHook ") != std::string::npos && text.find("] ViceHook ") < text.find('\n'),
           "ViceHook.log starts with ViceHook's version line");
    expect(scanned, "ViceHook scanned this exe and waited for the game", scanned ? "" : lastLines(text, 3));
    expect(handed, "the game image was handed over with gameImageSet", handed ? "" : lastLines(text, 3));
    const std::string took = readAll(dir + L"\\took.txt");
    expect(took.empty(), "ViceHook loaded no DLL that another mod may stand in for", took);
    expect(alive, "the process is still running 5 seconds later", alive ? "" : codeText);
    expect(text.find("bone poses:") == std::string::npos, "no bone poses line: nothing set a bone, so the pose code is not hooked");
    expect(text.find("camera view mode:") == std::string::npos, "no camera view mode line: the view call was refused off the script thread, so the camera call is not touched");
    expect(!readAll(dir + L"\\bundled.txt").empty(), "a support bundle has file versions with a version.dll that can't load beside the exe");
    bool crashFile = GetFileAttributesW((dir + L"\\mods\\ViceHook-crash.txt").c_str()) != INVALID_FILE_ATTRIBUTES;
    expect(!crashFile, "no ViceHook-crash.txt", crashFile ? firstLines(readAll(dir + L"\\mods\\ViceHook-crash.txt"), 4) : "");
}

void runGuard(const std::wstring& hook) {
    // an older ViceHook.dll has no crash guard (tests/earlyold.ps1 runs one)
    if (readAll(hook).find("turnPluginOn") == std::string::npos) return;
    printf("guard\n");
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring root = std::wstring(tmp) + L"vh-earlyhost", dir = root + L"\\guard", mods = dir + L"\\mods\\";
    for (const std::wstring& d : {root, dir, dir + L"\\mods"}) CreateDirectoryW(d.c_str(), nullptr);
    for (const wchar_t* f : {L"ViceHook.log", L"ViceHook-crash.txt", L"ViceHook-setaside.txt", L"ViceHook.ini"}) DeleteFileW((mods + f).c_str());
    const std::wstring exe = dir + L"\\earlyhost.exe", self = here();
    const bool copied = CopyFileW(self.c_str(), exe.c_str(), FALSE) && CopyFileW(hook.c_str(), (mods + L"ViceHook.dll").c_str(), FALSE) &&
                        CopyFileW((self.substr(0, self.find_last_of(L'\\') + 1) + L"testplugin.asi").c_str(), (mods + L"testplugin.asi").c_str(), FALSE);
    expect(copied, "the case's folder is set up, with testplugin.asi in it");
    if (!copied) return;
    auto run = [&](const wchar_t* mode) -> DWORD {
        DeleteFileW((mods + L"ViceHook.log").c_str());
        std::wstring cmd = L"\"" + exe + L"\" --child " + mode;
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) return 1;
        if (WaitForSingleObject(pi.hProcess, 90000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 2), WaitForSingleObject(pi.hProcess, 5000);
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return code;
    };
    auto detail = [&](DWORD code) {
        char s[32];
        snprintf(s, sizeof(s), "exit code 0x%08lX", code);
        return s + lastLines(readAll(mods + L"ViceHook.log"), 8);
    };
    DWORD code = run(L"guard1");
    expect(code == EXCEPTION_ACCESS_VIOLATION, "run 1: the plugin loads, and its crash ends the process", code == EXCEPTION_ACCESS_VIOLATION ? "" : detail(code));
    const std::string report = readAll(mods + L"ViceHook-crash.txt"), list = readAll(mods + L"ViceHook-setaside.txt");
    expect(list.find("testplugin.asi|") != std::string::npos, "run 1: the crash put the plugin in ViceHook-setaside.txt", list);
    expect(report.find("sets testplugin.asi aside") != std::string::npos, "run 1: ViceHook-crash.txt says the plugin is set aside", firstLines(report, 4));
    code = run(L"guard2");
    expect(!code, "run 2: the plugin is left out, and ViceHook.log says so", code ? detail(code) : "");
}

void runEngine(const std::wstring& hook) {
    if (readAll(hook).find("was loaded by EngineHook") == std::string::npos) return;  // an older ViceHook.dll (tests/earlyold.ps1)
    printf("engine\n");
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring root = std::wstring(tmp) + L"vh-earlyhost", dir = root + L"\\engine", mods = dir + L"\\mods\\";
    for (const std::wstring& d : {root, dir, dir + L"\\mods"}) CreateDirectoryW(d.c_str(), nullptr);
    for (const wchar_t* f : {L"ViceHook.log", L"ViceHook-crash.txt", L"ViceHook-setaside.txt", L"ViceHook.ini"}) DeleteFileW((mods + f).c_str());
    const std::wstring exe = dir + L"\\enginehook.exe", self = here(), plugin = self.substr(0, self.find_last_of(L'\\') + 1) + L"testplugin.asi";
    const bool copied = CopyFileW(self.c_str(), exe.c_str(), FALSE) && CopyFileW(hook.c_str(), (mods + L"ViceHook.dll").c_str(), FALSE) &&
                        CopyFileW(plugin.c_str(), (mods + L"early.asi").c_str(), FALSE) && CopyFileW(plugin.c_str(), (mods + L"zlate.asi").c_str(), FALSE);
    expect(copied, "the case's folder is set up, with a plugin before ViceHook.dll and one after it");
    if (!copied) return;
    std::wstring cmd = L"\"" + exe + L"\" --child engine";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, dir.c_str(), &si, &pi)) return expect(false, "the child starts");
    if (WaitForSingleObject(pi.hProcess, 90000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 2), WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    const std::string text = readAll(mods + L"ViceHook.log");
    expect(!code, "both plugins that EngineHook loaded are taken over and started once", code ? "exit code " + std::to_string(code) + lastLines(text, 12) : "");
    for (const char* n : {"early.asi", "zlate.asi"})
        expect(text.find(std::string("plugin ") + n + " was loaded by EngineHook before the game") != std::string::npos, "ViceHook.log says so", n);
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc >= 3 && !wcscmp(argv[1], L"--child")) {
        std::wstring dir = here();
        dir.resize(dir.find_last_of(L'\\'));
        if (!wcsncmp(argv[2], L"guard", 5)) return guardChild(dir, argv[2][5] == L'1');
        if (!wcscmp(argv[2], L"engine")) return engineChild(dir);
        return child(dir, !wcscmp(argv[2], L"vise"));
    }
    if (argc < 2) {
        printf("usage: earlyhost.exe <ViceHook.dll> [vise_core.dll]\n");
        return 2;
    }
    wchar_t hook[MAX_PATH], vise[MAX_PATH] = L"";
    GetFullPathNameW(argv[1], MAX_PATH, hook, nullptr);
    if (argc >= 3) GetFullPathNameW(argv[2], MAX_PATH, vise, nullptr);
    runCase("empty", hook, L"");
    if (*vise) runCase("vise", hook, vise);
    else runGuard(hook), runEngine(hook);
    printf("%d failed\n", g_failed);
    return g_failed;
}
