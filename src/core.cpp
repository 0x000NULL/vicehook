// ViceHook core: finds the GTA VI image VIctory, darner or larp mapped, binds natives by their
// own ids, runs plugin scripts on the game's script update thread, and loads
// the .asi plugins beside this DLL.
#define VICEHOOK_BUILDING
#include <windows.h>
#include <intrin.h>
#include <psapi.h>
#include <share.h>
#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <xinput.h>

#include "MinHook.h"
#include "addoncars.h"
#include "addonpeds.h"
#include "core.h"
#include "callpatch.h"
#include "tickcall.h"
#include "logwriter.h"
#include "crash.h"
#include "savebackup.h"
#include "loadreport.h"
#include "modguard.h"
#include "gate.h"
#include "leftthreads.h"
#include "stacklook.h"
#include "../sdk/inc/main.h"

// The running fiber, read through the TEB. The Windows macro GetCurrentFiber reads gs:[0x20], which Wine on macOS
// doesn't fill, so scriptWait never yielded there and the game froze at save load (#89). gs:[0x30], the TEB itself,
// works on both. CI fails on any direct call of the macro in src.
static void* currentFiber() { return reinterpret_cast<NT_TIB*>(NtCurrentTeb())->FiberData; }

// The build's identity, from CMakeLists.txt: the commit CMake configured at, and VH_RELEASE when tools/release.ps1
// built it. The tests that #include this file get these.
#ifndef VH_COMMIT
#define VH_COMMIT "unknown"
#endif
#ifndef VH_RELEASE
#define VH_RELEASE 0
#endif

void keyTime(KeyboardHandler h, double ms);  // below: per-plugin time
std::string crashExtra();
struct LastNative { uint64_t id; HMODULE module; };
LastNative g_lastNatives[16];  // the crash report: the last natives plugins called
std::atomic<unsigned> g_lastNativeAt{0};
void pluginTimesTick();

namespace {

constexpr uint32_t kHookVersion = 0x002802;  // 0.40.2
// The game builds ViceHook knows, by PE timestamp. story: the script programs' layout that flow, cash and tasktypes
// read is known for that build. A new build (an Xbox update or a PC release) gets a row here: docs/NEW-BUILD.md.
const BuildInfo kBuilds[] = {
    {1794606036, "Xbox Series 1.0.2.1", true},
};
// Anti-cheat modules: with one in the process ViceHook stays off (or stands down if one loads later). ViceHook is
// for offline story mode only and never works around an anti-cheat.
const wchar_t* const kAntiCheat[] = {L"BEClient_x64.dll", L"BEClient.dll", L"EasyAntiCheat_EOS.dll",
                                     L"EasyAntiCheat_x64.dll", L"EasyAntiCheat.dll"};

HMODULE g_self;
bool g_off;          // another module is the ViceHook plugins use: this copy starts nothing (DllMain)
bool g_renamed;      // this copy's file name isn't ViceHook.dll, so it is off whatever else loads (DllMain)
std::wstring g_dir;  // folder of ViceHook.dll: plugins, log
// VISE's plugins folder, from the first time mods load from it. Set once and never freed: any thread may be reading it.
std::atomic<const std::wstring*> g_viseDir{nullptr};
FILE* g_log;
std::mutex g_logLock;

uint8_t* g_base;
uint32_t g_build;
std::unordered_map<uint64_t, void*> g_natives;

// The NativeDB's names, parameter types and confidence, for the console and the tracer.
const NativeInfo kTable[] = {
#include "native_table.inc"
};
// The names a native had before it got a better one. They keep working in the console, like the aliases in natives.h.
const struct { uint64_t id; const char* name; } kOldNames[] = {
#include "native_old_names.inc"
};
std::unordered_map<uint64_t, const NativeInfo*> g_infoById;
std::unordered_map<std::string, const NativeInfo*> g_infoByName;

void indexTable() {
    for (auto& n : kTable) {
        g_infoById[n.id] = &n;
        std::string key = n.name;  // callers look up upper case: unnamed natives are "_0x...", typed "_0X..."
        for (auto& c : key) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
        g_infoByName[key] = &n;
        // a native that was given a name still answers to the _0x name it had (docs/NATIVE-NAMES.md): the console, the tracer
        char typed[24];
        snprintf(typed, sizeof(typed), "_0X%016llX", static_cast<unsigned long long>(n.id));
        g_infoByName.emplace(typed, &n);
    }
    for (auto& o : kOldNames) {
        auto it = g_infoById.find(o.id);
        if (it != g_infoById.end()) g_infoByName.emplace(o.name, it->second);
    }
}

}  // namespace

thread_local bool t_ours;
thread_local HMODULE t_rowModule;

std::atomic<bool> g_perfLog{false};

double perfMs() {
    static const double perMs = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) / perMs;
}

const NativeInfo* nativeInfo(uint64_t id) {
    auto it = g_infoById.find(id);
    return it == g_infoById.end() ? nullptr : it->second;
}
const NativeInfo* nativeByName(const std::string& upper) {
    auto it = g_infoByName.find(upper);
    return it == g_infoByName.end() ? nullptr : it->second;
}
const NativeInfo* nativeTable(size_t* count) {
    *count = sizeof(kTable) / sizeof(kTable[0]);
    return kTable;
}
size_t applyNativeRemap(const NativeRemap* remap, size_t count) {
    size_t bound = 0;
    for (size_t i = 0; i < count; i++) {
        auto to = g_natives.find(remap[i].to);
        if (to != g_natives.end() && !g_natives.count(remap[i].from)) g_natives[remap[i].from] = to->second, bound++;
    }
    return bound;
}
void* nativeHandler(uint64_t id) {
    auto it = g_natives.find(id);
    return it == g_natives.end() ? nullptr : it->second;
}
uint8_t* gameBase() { return g_base; }
const std::wstring& vhDir() { return g_dir; }
std::wstring modFile(const std::wstring& relative) {
    const std::wstring ours = g_dir + L"\\" + relative;
    const std::wstring* vise = g_viseDir;
    if (!vise || GetFileAttributesW(ours.c_str()) != INVALID_FILE_ATTRIBUTES) return ours;
    const std::wstring theirs = *vise + L"\\" + relative;
    return GetFileAttributesW(theirs.c_str()) != INVALID_FILE_ATTRIBUTES ? theirs : ours;
}
int cellsOf(const char* type) {
    if (!type || !*type) return 0;
    if (*type == 'c') return atoi(type + 1);
    return *type == 'e' || *type == 'v' ? 2 : 1;
}

std::deque<std::pair<uint64_t, std::string>> g_logHistory;  // under g_logLock
uint64_t g_logSeq;

LogWriter g_logWriter;  // writes ViceHook.log on its own thread (src/logwriter.h)

void vhLog(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    std::string line(15, '\0');  // "[hh:mm:ss.mmm] " then the text
    SYSTEMTIME t;
    GetLocalTime(&t);
    snprintf(&line[0], 16, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list copy;
    va_copy(copy, ap);
    const int n = vsnprintf(nullptr, 0, fmt, copy);
    va_end(copy);
    if (n > 0) {
        line.resize(15 + n + 1);
        vsnprintf(&line[15], n + 1, fmt, ap);
        line.resize(15 + n);
    }
    va_end(ap);
    {
        std::lock_guard<std::mutex> lock(g_logLock);
        g_logHistory.emplace_back(++g_logSeq, line.substr(15, 2047));
        if (g_logHistory.size() > 512) g_logHistory.pop_front();
    }
    if (!g_log) return;
    if (g_logWriter.on()) return g_logWriter.add(std::move(line));
    std::lock_guard<std::mutex> lock(g_logLock);  // no writer yet: written here, as before B21
    fwrite(line.data(), 1, line.size(), g_log), fputc('\n', g_log), fflush(g_log);
}

uint64_t logHistory(uint64_t after, std::vector<std::pair<uint64_t, std::string>>* out) {
    std::lock_guard<std::mutex> lock(g_logLock);
    for (auto& l : g_logHistory)
        if (l.first > after) out->push_back(l);
    return g_logSeq;
}

// A path for the log, in UTF-8: %ls converts by the C locale, which stops the line at the first non-ASCII character.
static std::string utf8(const std::wstring& w) {
    std::string s(w.size() * 3, '\0');  // a UTF-16 unit takes at most 3 bytes
    s.resize(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()),
                                 nullptr, nullptr));
    return s;
}

// ---------------------------------------------------------------------------
// The game image
// ---------------------------------------------------------------------------
namespace {

IMAGE_NT_HEADERS64* ntOf(uint8_t* base) {
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    return reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
}

// The layer maps the title and the DLLs it ships (Bink, XCurl, ...) through the Windows loader, each as
// <layer>-image-<hash>[-p<hash>].dll, relocated; the game is by far the largest. VIctory and its forks
// (foxhound, ...) name them victory-image-*, darner darner-image-*, larp (CNF) larp-image-*. Layers rename
// them, so the game is also known by content: its CodeView record names game_<platform>_master.pdb
// (game_scarlett_master.pdb on Xbox Series; a PC build is expected to follow the same naming).
const wchar_t* const kImagePrefixes[] = {L"victory-image-", L"darner-image-", L"larp-image-", L"cnf-image-"};
wchar_t g_imageName[MAX_PATH] = L"";  // the module the game image was found as, for the log
const char* g_imageRule = "";         // how it was recognised, for the log
constexpr char kMainRule[] = "the main module";
constexpr char kHandlersRule[] = "its native handlers";  // findUnnamedGame
bool g_mainNotGame;                   // the main module was taken and had no native handlers: a layer's own exe

// "game_" + platform + "_master.pdb", the file name of a PDB path, any case.
bool isGamePdbName(const char* path, size_t len) {
    constexpr char kHead[] = "game_", kTail[] = "_master.pdb";
    size_t at = len;
    while (at && path[at - 1] != '\\' && path[at - 1] != '/') at--;
    const char* name = path + at;
    size_t n = len - at, h = sizeof(kHead) - 1, t = sizeof(kTail) - 1;
    return n > h + t && _strnicmp(name, kHead, h) == 0 && _stricmp(name + n - t, kTail) == 0;
}

bool namesGamePdb(uint8_t* base) {
    __try {
        auto nt = ntOf(base);
        DWORD imageSize = nt->OptionalHeader.SizeOfImage;
        auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
        if (!dir.VirtualAddress || uint64_t(dir.VirtualAddress) + dir.Size > imageSize) return false;
        auto entry = reinterpret_cast<IMAGE_DEBUG_DIRECTORY*>(base + dir.VirtualAddress);
        for (DWORD i = 0; i < dir.Size / sizeof(IMAGE_DEBUG_DIRECTORY); i++, entry++) {
            // RSDS record: "RSDS", GUID, age, then the PDB path (NUL-terminated)
            DWORD rva = entry->AddressOfRawData, n = entry->SizeOfData;
            if (entry->Type != IMAGE_DEBUG_TYPE_CODEVIEW || !rva || n <= 24 || uint64_t(rva) + n > imageSize ||
                memcmp(base + rva, "RSDS", 4) != 0)
                continue;
            auto path = reinterpret_cast<const char*>(base + rva + 24);
            size_t len = strnlen(path, n - 24);
            if (isGamePdbName(path, len)) return true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}

// A launcher that maps the game itself (Kelvaroq: kelvaroq/adapter.cpp) says where through gameImageSet
std::atomic<uint8_t*> g_givenBase;
constexpr char kGivenRule[] = "a launcher's gameImageSet";
bool looksLikeImage(uint8_t* base, uint64_t size) {
    __try {
        auto nt = ntOf(base);
        return reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_magic == IMAGE_DOS_SIGNATURE && nt->Signature == IMAGE_NT_SIGNATURE &&
               nt->OptionalHeader.SizeOfImage == size;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
VH_API BOOL gameImageSet(void* base, uint64_t size) {
    auto b = static_cast<uint8_t*>(base);
    if (!b || size < (64u << 20) || !looksLikeImage(b, size))
        return vhLog("gameImageSet: %p (%llu bytes) is not a mapped image of 64 MB or more", base, size), FALSE;
    // The start thread may be looking at the launcher's own exe at this moment (kMainRule): that one is dropped when it
    // has no native handlers, and the next look takes this image
    if (g_base == b) return TRUE;
    if (g_base && g_imageRule != kMainRule) return vhLog("gameImageSet: the game image is already found"), FALSE;
    g_givenBase = b;
    vhLog("gameImageSet: the game image given at %p (%llu bytes)", base, size);
    return TRUE;
}

// The Coroq launcher maps the game itself and calls this export of the "script hook" a player adds on its Mods tab, once,
// on its start-up thread before the game's first code (its docs, coroq.app/docs/mods: the structure is version 1, 32
// bytes, and may grow at its end). So it only notes where the game is: ViceHook's own thread, started when this DLL was
// loaded, does the rest. Not 0 back is logged by Coroq as a refusal, and this DLL stays loaded:
//   1 a structure this ViceHook doesn't know   2 this copy of ViceHook is off (renamed, or a second one)
//   3 the image is not the game (gameImageSet logs why)
struct CoroqTitle {
    uint32_t structSize;
    uint32_t version;
    void* imageBase;
    uint64_t imageSize;
    const wchar_t* exePath;
};
static_assert(sizeof(CoroqTitle) == 32);
extern "C" __declspec(dllexport) int32_t coroq_on_title_mapped(const CoroqTitle* title) {
    if (!title || title->structSize < sizeof(CoroqTitle) || title->version != 1) {
        vhLog("Coroq: its title structure is not one this ViceHook knows (size %u, version %u; needs 32 or more and version 1): "
              "ViceHook stays off", title ? title->structSize : 0, title && title->structSize >= 8 ? title->version : 0);
        return 1;
    }
    if (g_off) return vhLog("Coroq: this copy of ViceHook is off, so it does not take the game"), 2;
    if (!gameImageSet(title->imageBase, title->imageSize)) return 3;
    vhLog("running on Coroq: it loaded ViceHook as a script hook");
    return 0;
}

uint8_t* findGameImage() {
    if (uint8_t* given = g_givenBase.load()) {
        g_imageRule = kGivenRule;
        wcscpy_s(g_imageName, L"(mapped by the launcher)");
        return given;
    }
    HMODULE mods[1024];
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &need)) return nullptr;
    uint8_t* best = nullptr;
    DWORD bestSize = 0;
    auto exe = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024); i++) {
        auto base = reinterpret_cast<uint8_t*>(mods[i]);
        wchar_t name[MAX_PATH];
        if (!GetModuleBaseNameW(GetCurrentProcess(), mods[i], name, MAX_PATH)) continue;
        const char* rule = namesGamePdb(base) ? "its PDB name" : nullptr;
        for (const wchar_t* p : kImagePrefixes)
            if (!rule && _wcsnicmp(name, p, wcslen(p)) == 0) rule = "a layer's image name";
        // A PC build is the process's own exe. A layer's own exe can map to 64 MB or more too (VODKA's does): start()
        // then finds no native handlers in it, sets g_mainNotGame and waits for the layer to map the title.
        if (!rule && base == exe && !g_mainNotGame) rule = kMainRule;
        if (!rule) continue;
        DWORD size = ntOf(base)->OptionalHeader.SizeOfImage;
        if (size > bestSize) best = base, bestSize = size, wcscpy_s(g_imageName, name), g_imageRule = rule;
    }
    return bestSize >= (64u << 20) ? best : nullptr;  // under 64 MB: only the title's DLLs so far
}

IMAGE_SECTION_HEADER* textOf(uint8_t* base) {
    auto nt = ntOf(base);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (memcmp(sec[i].Name, ".text", 6) == 0) return &sec[i];
    return nullptr;
}

// Every native handler opens with `cmp dword [rcx+10h], 0` (argc) and a `js`
// to a cold block that, for a negative argc, writes the handler's 64-bit id
// with `mov r64, imm64`. Reading that id back binds natives without any
// address from a table. Checked offline against all 6,829 handlers of 1.0.2.1:
// 6,820 found, every id unique and at the expected address.
// A native handler's id, from its bytes at F (BASE the image they are in, text from T0 to T1): the handler compares the
// call's argument count (cmp dword [rcx+0x10], 0), jumps on a negative one to a block that loads its id (mov r64, imm64)
uint64_t handlerId(const uint8_t* base, const uint8_t* f, uint32_t size, uint32_t t0, uint32_t t1) {
    const uint32_t len = std::min<uint32_t>(size, 0x50);
    for (uint32_t o = 0; o + 4 <= len; o++) {
        if (f[o] != 0x83 || f[o + 1] != 0x79 || f[o + 2] != 0x10 || f[o + 3] != 0x00) continue;
        const uint8_t* tgt = nullptr;
        for (uint32_t k = o + 4; k < o + 16 && k + 6 <= size; k++) {
            if (f[k] == 0x78) { tgt = f + k + 2 + static_cast<int8_t>(f[k + 1]); break; }
            if (f[k] == 0x0F && f[k + 1] == 0x88) { tgt = f + k + 6 + *reinterpret_cast<const int32_t*>(f + k + 2); break; }
        }
        if (!tgt || tgt < base + t0 || tgt + 24 > base + t1) return 0;
        for (int k = 0; k < 14; k++)
            if ((tgt[k] == 0x48 || tgt[k] == 0x49) && tgt[k + 1] >= 0xB8 && tgt[k + 1] <= 0xBF) return *reinterpret_cast<const uint64_t*>(tgt + k + 2);
        return 0;
    }
    return 0;
}

// The game image as its file has it, mapped as an image (the same RVAs, nothing patched): another program may have
// written a jump over a handler's first bytes (#75: a mod detours four timer handlers, GET_FRAME_COUNT among them),
// and then the handler is matched on these bytes and bound at its live address. Null when the image has no file.
// Mapped again whenever g_base changes: under a layer the first scan can be of the layer's own exe (#87, larp on Wine),
// and the game's offsets read in that exe's file crashed. Used only when its file is this image's: the same time stamp
// and size, and the whole size mapped.
std::wstring g_imageFile;  // the game image's file; found from the module when empty (selftest sets it)
bool g_fileBytes = true;   // ViceHook.ini [natives] file_bytes=0 turns the clean image off
// The view lasts one scan: scanNatives unmaps it at its end (#93: left mapped, it was a second MEM_IMAGE copy of the game
// that another mod's scan for the game found first, and its VirtualProtect on that read-only copy failed).
const uint8_t* g_clean = nullptr;
const uint8_t* g_cleanFor = nullptr;
void cleanImageRelease() {
    if (g_clean) UnmapViewOfFile(g_clean);
    g_clean = nullptr, g_cleanFor = nullptr;
}
constexpr char kOtherFile[] = "its time stamp or size differ, or it is not mapped whole";
// PATH mapped as an image when it is the file of the image at g_base. Null otherwise, and WHY says it.
const uint8_t* cleanOpen(const std::wstring& path, const char** why) {
    *why = "it can't be opened";
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return nullptr;
    *why = "it is not a whole program file";
    HANDLE m = CreateFileMappingW(f, nullptr, PAGE_READONLY | SEC_IMAGE_NO_EXECUTE, 0, 0, nullptr);
    CloseHandle(f);
    if (!m) return nullptr;
    const uint8_t* v = static_cast<const uint8_t*>(MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0));
    CloseHandle(m);
    if (!v) return nullptr;
    const auto* nv = ntOf(const_cast<uint8_t*>(v));
    const auto* ng = ntOf(const_cast<uint8_t*>(g_base));
    MEMORY_BASIC_INFORMATION mb{};
    const uint32_t size = ng->OptionalHeader.SizeOfImage;
    if (nv->FileHeader.TimeDateStamp != ng->FileHeader.TimeDateStamp || nv->OptionalHeader.SizeOfImage != size ||
        !regionQuery(v + size - 1, &mb) || mb.AllocationBase != v || mb.State != MEM_COMMIT) {
        UnmapViewOfFile(v);
        *why = kOtherFile;
        return nullptr;
    }
    return v;
}
// The .exe files a command line names, without the program it starts
std::vector<std::wstring> exesOnLine(const wchar_t* line) {
    std::vector<std::wstring> out;
    int n = 0;
    wchar_t** args = CommandLineToArgvW(line, &n);
    for (int i = 1; args && i < n; i++) {
        const size_t len = wcslen(args[i]);
        if (len > 4 && !_wcsicmp(args[i] + len - 4, L".exe")) out.push_back(args[i]);
    }
    LocalFree(args);
    return out;
}
// The file of an image that is in no module list: Windows has no file name for it. A launcher that maps the game itself is
// often given the game's file on its command line, and it is taken from there only when it is this image's.
const uint8_t* g_lineFor = nullptr;  // the image the log has a line on this for
const uint8_t* cleanFromLine() {
    const bool say = std::exchange(g_lineFor, g_base) != g_base;
    std::string no;
    for (const std::wstring& path : exesOnLine(GetCommandLineW())) {
        const char* why;
        const std::string name = utf8(path.substr(path.find_last_of(L"\\/") + 1));
        if (const uint8_t* v = cleanOpen(path, &why)) {
            if (say) vhLog("the game image has no file name; its file is %s from the command line (same time stamp and size)", name.c_str());
            return v;
        }
        no += "; " + name + ": " + why;
    }
    if (say) vhLog("the game image has no file name, and the command line doesn't name its file%s", no.c_str());
    return nullptr;
}
bool imageUnlisted() {
    wchar_t p[MAX_PATH];
    return g_imageFile.empty() && !GetModuleFileNameW(reinterpret_cast<HMODULE>(g_base), p, MAX_PATH);
}
const uint8_t* cleanImage() {
    if (g_cleanFor == g_base) return g_clean;
    cleanImageRelease();
    g_cleanFor = g_base;
    if (!g_fileBytes || !g_base) return nullptr;
    if (imageUnlisted()) return g_clean = cleanFromLine();
    std::wstring path = g_imageFile;
    if (path.empty()) {
        wchar_t p[MAX_PATH];
        if (!GetModuleFileNameW(reinterpret_cast<HMODULE>(g_base), p, MAX_PATH)) return nullptr;
        path = p;
    }
    const char* why;
    g_clean = cleanOpen(path, &why);
    if (!g_clean && why == kOtherFile)
        vhLog("the game file %ls is not the mapped image (time stamp or size differ, or it is not mapped whole): "
              "natives are matched on the mapped image only", path.c_str());
    return g_clean;
}
size_t g_nativesThroughDetour;  // bound from the clean image's bytes in the last scan

// The #75 drill: ViceHook.ini [debug] detour_drill=1 writes a far jump (FF 25 00000000 and an 8-byte address: 14 bytes,
// as a detour from a DLL far from the game's code is written) over four handlers before the natives are bound for good,
// to a pass-through stub, as a mod that compensates script pauses does to its timers: GET_GAME_TIMER, GET_FRAME_COUNT,
// GET_FRAME_TIME and GET_ID_OF_THIS_THREAD (two of the three ViceHook can't run without). The jump covers each one's
// argument-count compare, which the scan looks for. They stay for the whole run. Test only: never in a player's ini.
constexpr uint64_t kDrillIds[4] = {0x582C0998B0981713ull, 0x030EFF3E882056A7ull, 0xEB31C3C7A18DFDD6ull, 0x9410969FAAADA3CBull};
Handler g_drillOrig[4];
template <int I> void drillDetour(NativeContext* c) { g_drillOrig[I](c); }
const Handler kDrillDetours[4] = {drillDetour<0>, drillDetour<1>, drillDetour<2>, drillDetour<3>};
void farJump(uint8_t* at, const void* to) {
    at[0] = 0xFF, at[1] = 0x25, memset(at + 2, 0, 4);
    memcpy(at + 6, &to, 8);
}
// The instructions these handlers start with, and their lengths: pushes, sub rsp, the compare, mov r64, r64, and a jcc
// (rewritten in the copy as an inverse jcc over a far jump). 0 for anything else: that handler is left alone.
int drillLength(const uint8_t* p, bool* jcc8, bool* jcc32) {
    *jcc8 = *jcc32 = false;
    if (p[0] >= 0x50 && p[0] <= 0x57) return 1;
    if (p[0] == 0x41 && p[1] >= 0x50 && p[1] <= 0x57) return 2;
    if (p[0] == 0x48 && p[1] == 0x83 && p[2] == 0xEC) return 4;
    if (p[0] == 0x48 && p[1] == 0x81 && p[2] == 0xEC) return 7;
    if (p[0] == 0x83 && p[1] == 0x79 && p[2] == 0x10 && p[3] == 0x00) return 4;
    if ((p[0] == 0x48 || p[0] == 0x49 || p[0] == 0x4C || p[0] == 0x4D) && p[1] == 0x89 && (p[2] & 0xC0) == 0xC0) return 3;
    if (p[0] >= 0x70 && p[0] <= 0x7F) return *jcc8 = true, 2;
    if (p[0] == 0x0F && p[1] >= 0x80 && p[1] <= 0x8F) return *jcc32 = true, 6;
    return 0;
}
bool drillOne(uint8_t* target, int i) {
    uint8_t* tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, 128, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!tramp) return false;
    int n = 0, t = 0;
    while (n < 14) {
        bool j8, j32;
        const int len = drillLength(target + n, &j8, &j32);
        if (!len) return VirtualFree(tramp, 0, MEM_RELEASE), false;
        if (j8 || j32) {  // jcc rel: the inverse jcc over a far jump to where it went
            const uint8_t cc = (j8 ? target[n] : target[n + 1]) & 0x0F;
            const uint8_t* dest = target + n + len + (j8 ? static_cast<int8_t>(target[n + 1]) : *reinterpret_cast<const int32_t*>(target + n + 2));
            tramp[t++] = static_cast<uint8_t>(0x70 | (cc ^ 1)), tramp[t++] = 14;
            farJump(tramp + t, dest), t += 14;
        } else {
            memcpy(tramp + t, target + n, len), t += len;
        }
        n += len;
    }
    farJump(tramp + t, target + n);  // back to the rest of the handler
    g_drillOrig[i] = reinterpret_cast<Handler>(tramp);
    DWORD old;
    if (!VirtualProtect(target, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    farJump(target, reinterpret_cast<const void*>(kDrillDetours[i]));
    memset(target + 14, 0xCC, n - 14);  // the rest of the last instruction it covers
    VirtualProtect(target, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, n);
    return true;
}
int detourDrill() {
    int placed = 0;
    for (int i = 0; i < 4; i++) {
        auto it = g_natives.find(kDrillIds[i]);
        if (it != g_natives.end() && drillOne(static_cast<uint8_t*>(it->second), i)) placed++;
    }
    return placed;
}

size_t scanNatives() {
    auto nt = ntOf(g_base);
    auto& pd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    auto funcs = reinterpret_cast<RUNTIME_FUNCTION*>(g_base + pd.VirtualAddress);
    size_t count = pd.Size / sizeof(RUNTIME_FUNCTION);
    auto text = textOf(g_base);
    uint32_t t0 = text->VirtualAddress, t1 = t0 + text->Misc.VirtualSize;
    std::unordered_map<uint64_t, int> seen;
    g_nativesThroughDetour = 0;
    for (size_t i = 0; i < count; i++) {
        uint32_t begin = funcs[i].BeginAddress, end = funcs[i].EndAddress;
        if (begin < t0 || end > t1 || end - begin < 0x10) continue;
        uint8_t* f = g_base + begin;
        uint64_t id = handlerId(g_base, f, end - begin, t0, t1);
        if (!id) {  // patched over? the same function in the clean image, when its first bytes differ
            const uint8_t* c = cleanImage();
            if (!c || !memcmp(c + begin, f, 16) || !(id = handlerId(c, c + begin, end - begin, t0, t1))) continue;
            g_nativesThroughDetour++;
        }
        if (++seen[id] == 1) g_natives[id] = f;
        else g_natives.erase(id);  // ambiguous: never bind
    }
    cleanImageRelease();  // the handlers are bound at their live addresses: the clean copy isn't needed after the scan
    return g_natives.size();
}

// ---------------------------------------------------------------------------
// A game image no name tells
// ---------------------------------------------------------------------------
// A layer can map the game itself, so that Windows has no module for it, or give its module a name ViceHook doesn't know
// and leave no PDB name in it. When findGameImage has nothing, findUnnamedGame looks at every image of 64 MB or more in
// this process, in the module list or not, and takes the one with the game's native handlers. An image can be seen while
// it is still being written or moved to its address, and other mods keep copies of the game, so it has to
//   have its whole size taken, its code and its function table mapped, and code that can run (ViceHook's own clean copy
//   can't). One allocation isn't asked for: a layer can give each section its own (VirtualAlloc2)
//   have its addresses moved to where it is (its .reloc table tells)
//   have 1,000 native handlers or more, and as many a second later
//   be the only one, or the only one whose functions Windows knows (RtlLookupFunctionEntry): a running game's have to be
constexpr uint32_t kGameSize = 64u << 20;
constexpr size_t kGameNatives = 1000;
constexpr DWORD kRuns = PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
constexpr DWORD kReads = kRuns | PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY;

struct BigImage {  // no C++ members: filled in under __try
    uint8_t* base;
    uint32_t size;
    DWORD type, codeProtect;  // MEM_IMAGE, MEM_MAPPED or MEM_PRIVATE, and the protection its code has
    bool listed, pdb, unwind;
    size_t natives;
    const char* why;  // why it isn't the game, null when it can be
};

bool regionIs(const MEMORY_BASIC_INFORMATION& mi, DWORD want) {
    return mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) && (mi.Protect & want);
}
// Asked before every read here: a read of a guard page takes the guard away, and no __except gives it back
bool mappedAs(const uint8_t* p, size_t n, DWORD want) {
    for (const uint8_t* end = p + n; p < end;) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!regionQuery(p, &mi) || !regionIs(mi, want)) return false;
        p = static_cast<const uint8_t*>(mi.BaseAddress) + mi.RegionSize;
    }
    return true;
}
bool nothingFree(const uint8_t* p, uint32_t size) {
    MEMORY_BASIC_INFORMATION mi{};
    for (const uint8_t* end = p + size; p < end; p = static_cast<const uint8_t*>(mi.BaseAddress) + mi.RegionSize)
        if (!regionQuery(p, &mi) || mi.State == MEM_FREE) return false;
    return true;
}

// The size in the 64-bit image header at P, 0 when there is none. P's page can be read.
uint32_t imageSizeAt(const uint8_t* p) {
    __try {
        auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(p);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0x40 || dos->e_lfanew > 0xC00) return 0;
        auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(p + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
            nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC || nt->FileHeader.NumberOfSections > 96)
            return 0;
        return nt->OptionalHeader.SizeOfImage;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

const IMAGE_SECTION_HEADER* sectionAt(uint8_t* base, uint32_t rva) {
    auto nt = ntOf(base);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (rva >= sec[i].VirtualAddress && rva - sec[i].VirtualAddress < sec[i].Misc.VirtualSize) return &sec[i];
    return nullptr;
}

// False when the image's own addresses still point somewhere else: it was copied and not moved yet. Looks at addresses in
// sections the game can't write to. True too when there is no table to tell by.
bool addressesMoved(uint8_t* base, uint32_t size) {
    const auto& dir = ntOf(base)->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if (!dir.VirtualAddress || uint64_t(dir.VirtualAddress) + dir.Size > size || !mappedAs(base + dir.VirtualAddress, dir.Size, kReads))
        return true;
    int asked = 0, here = 0;
    for (uint32_t at = 0; at + sizeof(IMAGE_BASE_RELOCATION) <= dir.Size && asked < 256;) {
        auto block = reinterpret_cast<const IMAGE_BASE_RELOCATION*>(base + dir.VirtualAddress + at);
        if (block->SizeOfBlock < sizeof(*block) + 2 || block->SizeOfBlock > dir.Size - at) break;
        at += block->SizeOfBlock;
        const IMAGE_SECTION_HEADER* sec = sectionAt(base, block->VirtualAddress);
        const WORD entry = *reinterpret_cast<const WORD*>(block + 1);
        const uint8_t* p = base + block->VirtualAddress + (entry & 0xFFF);
        if (!sec || (sec->Characteristics & IMAGE_SCN_MEM_WRITE) || entry >> 12 != IMAGE_REL_BASED_DIR64 || !mappedAs(p, 8, kReads)) continue;
        const uint64_t to = *reinterpret_cast<const uint64_t*>(p) - reinterpret_cast<uintptr_t>(base);
        asked++, here += to < size;
    }
    return asked < 16 || here * 10 >= asked * 9;
}

// Fills in what B's image is and why it isn't the game. It can be freed while this reads it: then it isn't.
void judgeImage(BigImage* b) {
    __try {
        b->why = "its headers can't be read";
        auto nt = ntOf(b->base);
        const auto& pd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        const auto& debug = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
        const IMAGE_SECTION_HEADER* d = debug.VirtualAddress ? sectionAt(b->base, debug.VirtualAddress) : nullptr;
        if (d && mappedAs(b->base + d->VirtualAddress, d->Misc.VirtualSize, kReads)) b->pdb = namesGamePdb(b->base);
        const IMAGE_SECTION_HEADER* text = textOf(b->base);
        b->why = "it has no code or no function table yet";
        if (!text || !pd.VirtualAddress || uint64_t(pd.VirtualAddress) + pd.Size > b->size ||
            uint64_t(text->VirtualAddress) + text->Misc.VirtualSize > b->size)
            return;
        const uint32_t t0 = text->VirtualAddress, t1 = t0 + text->Misc.VirtualSize;
        MEMORY_BASIC_INFORMATION mi{};
        if (regionQuery(b->base + t0, &mi)) b->codeProtect = mi.State == MEM_COMMIT ? mi.Protect : 0;
        b->why = "part of its size isn't taken";
        if (!nothingFree(b->base, b->size)) return;
        b->why = "its code or function table isn't all mapped";
        if (!mappedAs(b->base + t0, t1 - t0, kReads) || !mappedAs(b->base + pd.VirtualAddress, pd.Size, kReads)) return;
        const uint8_t* first = nullptr;
        auto funcs = reinterpret_cast<const RUNTIME_FUNCTION*>(b->base + pd.VirtualAddress);
        for (size_t i = 0; i < pd.Size / sizeof(RUNTIME_FUNCTION); i++) {
            const uint32_t begin = funcs[i].BeginAddress, end = funcs[i].EndAddress;
            if (begin < t0 || end > t1 || end < begin || end - begin < 0x10) continue;
            if (!handlerId(b->base, b->base + begin, end - begin, t0, t1)) continue;
            if (!b->natives++) first = b->base + begin;
        }
        b->why = "it has too few native handlers";
        if (b->natives < kGameNatives) return;
        DWORD64 owner = 0;
        b->unwind = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(first), &owner, nullptr) && owner == reinterpret_cast<DWORD64>(b->base);
        b->why = "its code can't run";
        if (!mappedAs(first, 0x10, kRuns)) return;
        b->why = "its addresses aren't moved to where it is";
        if (!addressesMoved(b->base, b->size)) return;
        b->why = nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        b->why = "it went away while it was read";
    }
}

struct Listed {
    uint8_t* base;
    wchar_t name[MAX_PATH];
};
// Every image of 64 MB or more in this process, but Windows' own (a graphics driver's). BARE gets the largest piece of
// code that is in no module and no such image, for the log: a layer that wipes the image's headers would show there.
std::vector<BigImage> bigImages(std::vector<Listed>* listed, MEMORY_BASIC_INFORMATION* bare) {
    std::vector<BigImage> out;
    std::vector<HMODULE> mods(4096);
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods.data(), static_cast<DWORD>(mods.size() * sizeof(HMODULE)), &need)) return out;
    mods.resize(std::min<size_t>(mods.size(), need / sizeof(HMODULE)));
    wchar_t windows[MAX_PATH] = L"";
    const UINT w = GetWindowsDirectoryW(windows, MAX_PATH);
    auto add = [&](uint8_t* base, uint32_t size, DWORD type, bool inList) {
        BigImage b{base, size, type};
        b.listed = inList;
        judgeImage(&b);
        out.push_back(b);
    };
    for (HMODULE m : mods) {
        auto base = reinterpret_cast<uint8_t*>(m);
        MEMORY_BASIC_INFORMATION mi{};
        const uint32_t size = regionQuery(base, &mi) && regionIs(mi, kReads) ? imageSizeAt(base) : 0;
        wchar_t path[MAX_PATH] = L"";
        if (size < kGameSize || !GetModuleFileNameW(m, path, MAX_PATH) || (w && w < MAX_PATH && _wcsnicmp(path, windows, w) == 0 && path[w] == L'\\')) continue;
        Listed l{base};
        const wchar_t* slash = wcsrchr(path, L'\\');
        wcscpy_s(l.name, slash ? slash + 1 : path);
        listed->push_back(l);
        add(base, size, mi.Type, true);
    }
    std::sort(mods.begin(), mods.end());
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const uintptr_t last = reinterpret_cast<uintptr_t>(si.lpMaximumApplicationAddress), step = si.dwAllocationGranularity;
    uintptr_t known = 0;  // the end of the last image whose code can run: the code up to there isn't BARE
    for (uintptr_t a = reinterpret_cast<uintptr_t>(si.lpMinimumApplicationAddress); a < last;) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!regionQuery(reinterpret_cast<void*>(a), &mi) || !mi.RegionSize) break;
        const uintptr_t at = reinterpret_cast<uintptr_t>(mi.BaseAddress), end = at + mi.RegionSize;
        a = end;
        if (!regionIs(mi, kReads) || std::binary_search(mods.begin(), mods.end(), static_cast<HMODULE>(mi.AllocationBase))) continue;
        // A header starts its region. In memory that is all one piece it can be further in: looked for where code can run
        const uintptr_t to = mi.Protect & kRuns ? end : at + 1;
        for (uintptr_t p = (at + step - 1) / step * step; p < to; p += step) {
            // Never on by the size in the header: the game's file mapped as plain data is smaller, and the image can be next
            const uint32_t size = imageSizeAt(reinterpret_cast<uint8_t*>(p));
            if (size < kGameSize) continue;
            add(reinterpret_cast<uint8_t*>(p), size, mi.Type, false);
            if (out.back().codeProtect & kRuns) known = std::max(known, p + size);
        }
        if (at >= known && (mi.Protect & kRuns) && mi.RegionSize > bare->RegionSize) *bare = mi;
    }
    return out;
}

// The image Windows has the functions of the code at MI for, null when it has none: for the log, when there is no header
const void* ownerOf(const MEMORY_BASIC_INFORMATION& mi) {
    for (int i = 0; i < 256; i++) {
        DWORD64 owner = 0;
        if (RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(mi.BaseAddress) + mi.RegionSize / 256 * i + 0x10, &owner, nullptr)) return reinterpret_cast<const void*>(owner);
    }
    return nullptr;
}

// For start(), when findGameImage has nothing: at most once a second, and not in the first seconds. Under VODKA and larp
// the game comes into the module list within a second, and then its name tells. SAY logs every large image.
uint8_t* findUnnamedGame(bool say) try {
    static uint8_t* lastBase;
    static size_t lastNatives;
    static ULONGLONG lastAt;
    const ULONGLONG from = GetTickCount64();
    std::vector<Listed> listed;
    MEMORY_BASIC_INFORMATION bare{};
    std::vector<BigImage> all = bigImages(&listed, &bare);
    auto nameOf = [&](const BigImage& b) -> const wchar_t* {
        for (const Listed& l : listed)
            if (l.base == b.base) return l.name;
        return L"(not in the module list)";
    };
    int can = 0, known = 0;
    for (const BigImage& b : all) can += !b.why, known += !b.why && b.unwind;
    const BigImage* one = nullptr;
    for (BigImage& b : all) {
        if (b.why) continue;
        if (can == 1 || (known == 1 && b.unwind)) one = &b;
        else b.why = known == 1 ? "another image with the same handlers is the one that runs" : "more than one image could be the game";
    }
    if (say) {
        vhLog("no game image yet: looked at %zu images of 64 MB or more in %llu ms", all.size(), GetTickCount64() - from);
        for (const BigImage& b : all)
            vhLog("  %ls at %p, %u MB, %s, code protection 0x%lX, %s, %zu native handlers, functions %s to Windows: %s", nameOf(b), b.base, b.size >> 20,
                  b.type == MEM_IMAGE ? "image" : b.type == MEM_MAPPED ? "mapped" : "private", b.codeProtect,
                  b.pdb ? "the game's PDB name" : "no game PDB name", b.natives, b.unwind ? "known" : "not known", b.why ? b.why : "looked at again in a second");
        if (bare.RegionSize >= (16u << 20))
            vhLog("  the largest code outside all of them is %zu MB at %p, without a header ViceHook can read; Windows has functions there for an image at %p",
                  bare.RegionSize >> 20, bare.BaseAddress, ownerOf(bare));
    }
    const ULONGLONG now = GetTickCount64();
    if (!one || one->base != lastBase || one->natives != lastNatives) {
        lastBase = one ? one->base : nullptr, lastNatives = one ? one->natives : 0, lastAt = now;
        return nullptr;
    }
    if (now - lastAt < 1000) return nullptr;
    wcscpy_s(g_imageName, nameOf(*one));
    g_imageRule = kHandlersRule;
    lastBase = nullptr;
    return one->base;
} catch (const std::bad_alloc&) {  // start()'s thread has nothing above it: uncaught, it ends the game. Looked at again later
    return nullptr;
}

int readFault(DWORD code) {
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}
// scanNatives on an image nobody vouches for: 0 when it goes away meanwhile. A bad_alloc goes on to scanNativesOrOff.
size_t scanNativesGuarded() {
    __try {
        return scanNatives();
    } __except (readFault(GetExceptionCode())) {
        cleanImageRelease();
        return 0;
    }
}

// The scan for start(), whose thread has nothing above it to catch a bad_alloc: that ended the game. False when there is no
// memory for the scan's tables: nothing is bound, and the line says so.
bool scanNativesOrOff(size_t* natives) {
    try {
        *natives = g_imageRule == kHandlersRule ? scanNativesGuarded() : scanNatives();
        return true;
    } catch (const std::bad_alloc&) {
        cleanImageRelease();
        g_natives.clear();
        *natives = 0;
        try {
            vhLog("out of memory while looking for the game's natives: ViceHook stays off");
        } catch (...) {  // still no memory: vhLog allocates, so the line goes straight to the file
            if (g_log) fputs("out of memory while looking for the game's natives: ViceHook stays off\n", g_log), fflush(g_log);
        }
        return false;
    }
}

// ---------------------------------------------------------------------------
// Scripts (fibers on the game's script update thread)
// ---------------------------------------------------------------------------
struct Script {
    HMODULE module;
    void (*main)();
    void* fiber = nullptr;
    ULONGLONG wakeAt = 0;
    bool dead = false;
    int inNative = 0;  // natives it is inside of: a hook or a watcher that runs there can be another plugin's
    bool held = false;  // in scriptWaitHeld
    ScriptDraws draws;
};

std::mutex g_scriptsLock;
std::vector<Script*> g_scripts;
std::vector<Script*> g_pending;  // registered, picked up at the next tick
Script* g_current;
void asScript(void (*fn)());  // below: ViceHook's own native calls outside any script
void* g_tickFiber;
DWORD g_tickThread;

// Where a script faulted: the instruction, and for an access violation the address read or written (-1: not one)
struct ScriptFault {
    DWORD code;
    uintptr_t at, data;
    int write;
};
int scriptFaultFilter(EXCEPTION_POINTERS* e, ScriptFault* f) {
    const EXCEPTION_RECORD* r = e->ExceptionRecord;
    f->code = r->ExceptionCode;
    f->at = reinterpret_cast<uintptr_t>(r->ExceptionAddress);
    const bool av = r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2;
    f->write = av ? static_cast<int>(r->ExceptionInformation[0]) : -1;
    f->data = av ? static_cast<uintptr_t>(r->ExceptionInformation[1]) : 0;
    return EXCEPTION_EXECUTE_HANDLER;
}
// "MyPlugin.asi+0x1A2B": the module an address is in and how far into it, else the address as it is.
void moduleOffset(uintptr_t a, char* out, size_t cap) {
    HMODULE m = nullptr;
    wchar_t path[MAX_PATH];
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(a), &m) && GetModuleFileNameW(m, path, MAX_PATH)) {
        const wchar_t* name = wcsrchr(path, L'\\');
        snprintf(out, cap, "%s+0x%llX", utf8(name ? name + 1 : path).c_str(),
                 static_cast<unsigned long long>(a - reinterpret_cast<uintptr_t>(m)));
    } else {
        snprintf(out, cap, "%p", reinterpret_cast<void*>(a));
    }
}
bool runScriptMainGuarded(Script* s, ScriptFault* f) {  // no C++ objects here (__try)
    __try {
        s->main();
        return true;
    } __except (scriptFaultFilter(GetExceptionInformation(), f)) {
        return false;
    }
}
bool runScriptMain(Script* s) {
    ScriptFault f{};
    if (runScriptMainGuarded(s, &f)) return true;
    char at[MAX_PATH + 32], mod[MAX_PATH + 32], data[48] = "";
    moduleOffset(f.at, at, sizeof(at));
    moduleOffset(reinterpret_cast<uintptr_t>(s->module), mod, sizeof(mod));
    if (f.write >= 0)
        snprintf(data, sizeof(data), ", %s 0x%llX", f.write == 1 ? "writing" : f.write == 8 ? "running" : "reading",
                 static_cast<unsigned long long>(f.data));
    vhLog("script of module %p (%s) faulted (0x%08lX) at %s%s and was stopped", s->module, mod, f.code, at, data);
    if (modGuardFault(reinterpret_cast<const void*>(f.at)))
        vhLog("%s: its plugin is set aside: the next start leaves it out (\"mods\" in the console lists these)", mod);
    return false;
}

void WINAPI scriptEntry(void* p) {
    auto s = static_cast<Script*>(p);
    if (!runScriptMain(s)) mapRoutesDropFor(s->module), pluginFault(s->module, "its script");
    s->dead = true;
    for (;;) SwitchToFiber(g_tickFiber);
}

std::mutex g_kbLock;
std::vector<KeyboardHandler> g_keyboard;
BYTE g_keyWas[256];
bool g_keySent[256];  // B84: the handlers got this key's press and not its release yet

// ViceHook's own keys: ` opens the console and Insert reloads the plugins, unless ViceHook.ini (beside ViceHook.dll)
// says otherwise, or a plugin changes them with setHookKey (Kerosene's Settings > Hotkeys > Reload Plugins):
// OptiScaler's overlay is on Insert too, so one press opened it and reloaded every plugin. 0: no key.
std::atomic<int> g_hookKeys[VH_KEY_COUNT] = {{VK_OEM_3}, {VK_INSERT}};
int g_safeKey = VK_F8;  // [keys] safe_key: held while the game starts, no plugin and no Lua mod is loaded (B67)
const char* const kHookKeyIni[VH_KEY_COUNT] = {"console_key", "reload_key"};
// B80: with no console_key in ViceHook.ini, the console's key is the one left of 1 on the player's keyboard: ` (VK_OEM_3)
// on a US one, the superscript 2 (VK_OEM_7) on a French one, ^ (VK_OEM_5) on a German one. A key set there or by setHookKey stays that
// virtual key on every keyboard.
std::atomic<bool> g_consoleKeyAuto{true};
std::atomic<bool> g_reloadKeyAuto{true};  // no reload_key in ViceHook.ini and none from setHookKey: reloadKeyForVise may take it
std::atomic<wchar_t> g_consoleKeyChar;  // what the keyboard prints on it, 0 for `
std::atomic<HKL> g_consoleKeyLayout;    // the layout of the game's window, which it was worked out for
std::atomic<ULONGLONG> g_hookKeysPassed;  // passHookKeys: until then the two keys go to the handlers and do nothing else

struct KeyName { int vk; const char* name; };
const KeyName kKeyNames[] = {
    {VK_INSERT, "Insert"}, {VK_OEM_3, "`"}, {VK_HOME, "Home"}, {VK_END, "End"}, {VK_PRIOR, "Page Up"},
    {VK_NEXT, "Page Down"}, {VK_DELETE, "Delete"}, {VK_PAUSE, "Pause"}, {VK_SCROLL, "Scroll Lock"},
    {VK_MULTIPLY, "Num *"}, {VK_DIVIDE, "Num /"}, {VK_SUBTRACT, "Num -"}, {VK_ADD, "Num +"}, {VK_DECIMAL, "Num ."},
    {VK_OEM_1, ";"}, {VK_OEM_7, "'"}, {VK_OEM_COMMA, ","}, {VK_OEM_PERIOD, "."}, {VK_OEM_2, "/"}, {VK_OEM_4, "["},
    {VK_OEM_6, "]"}, {VK_OEM_PLUS, "="}, {VK_OEM_MINUS, "-"}, {VK_OEM_5, "\\"}, {VK_SPACE, "Space"}, {VK_TAB, "Tab"},
};
std::string keyText(int vk) {
    if (vk <= 0) return "none";
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, char(vk));
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);
    for (const KeyName& k : kKeyNames) if (k.vk == vk) return k.name;
    char b[8];
    snprintf(b, sizeof(b), "0x%02X", vk);
    return b;
}
// "Insert", "F12", "none" (or off, or 0), "0x2D"; -1 if it
// isn't a key. The 0 key is written as 0x30 (keyIniText), which both builds read as that key.
int keyFromText(std::string t) {
    while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r')) t.pop_back();
    while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.erase(0, 1);
    std::string low = t;
    for (char& c : low) c = char(tolower(static_cast<unsigned char>(c)));
    if (low.empty() || low == "none" || low == "off" || low == "0") return 0;
    if (low.size() > 2 && low[0] == '0' && low[1] == 'x') {
        const long v = strtol(low.c_str(), nullptr, 16);
        return v > 0 && v < 255 ? int(v) : -1;
    }
    for (int vk = 1; vk < 255; ++vk) {
        std::string n = keyText(vk);
        for (char& c : n) c = char(tolower(static_cast<unsigned char>(c)));
        if (n == low && n.rfind("0x", 0) != 0) return vk;
    }
    return -1;
}
// A key as setHookKey writes it into ViceHook.ini: keyText, but the 0 key as 0x30, as a plain 0 there is no key.
std::string keyIniText(int vk) { return vk == '0' ? "0x30" : keyText(vk); }
bool hookKeyUsable(int vk) {  // 0 (none), or a keyboard key: not a mouse button or a pad button
    return vk == 0 || (vk >= 0x08 && vk < 255 && !(vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT) &&
                       vk != VK_LBUTTON && vk != VK_RBUTTON && vk != VK_MBUTTON);
}
bool signKey(int vk) { return (vk >= VK_OEM_1 && vk <= VK_OEM_3) || (vk >= VK_OEM_4 && vk <= VK_OEM_8) || vk == VK_OEM_102; }
// VK: the key left of 1, CH: its character. A layout with a digit or an IME key there keeps `, and so does one where it is
// the reload key.
void consoleKeyFollow(int vk, wchar_t ch) {
    if (!g_consoleKeyAuto) return;
    const bool fallback = !signKey(vk) || vk == g_hookKeys[VH_KEY_RELOAD];
    if (fallback) vk = VK_OEM_3;
    g_consoleKeyChar = vk == VK_OEM_3 && (fallback || ch == L'`') ? 0 : ch;
    g_hookKeys[VH_KEY_CONSOLE] = vk;
}
// The key left of 1 (scan code 0x29) on a layout, and what it prints there
int keyLeftOf1(HKL layout, wchar_t* ch) {
    const int vk = static_cast<int>(MapVirtualKeyExW(0x29, MAPVK_VSC_TO_VK, layout));
    *ch = static_cast<wchar_t>(MapVirtualKeyExW(vk, MAPVK_VK_TO_CHAR, layout) & 0x7FFF);  // top bit: a dead key
    return vk;
}
void consoleKeyFollow(HKL layout) {
    if (layout == g_consoleKeyLayout) return;
    g_consoleKeyLayout = layout;  // keyToText types with it, whatever the console's key is
    if (!g_consoleKeyAuto) return;
    wchar_t ch = 0;
    const int was = g_hookKeys[VH_KEY_CONSOLE], vk = keyLeftOf1(layout, &ch);
    consoleKeyFollow(vk, ch);
    if (g_hookKeys[VH_KEY_CONSOLE] != was) vhLog("console key: %s, the key left of 1 on this keyboard", hookKeyText(VH_KEY_CONSOLE).c_str());
}
std::wstring hookIniPath() { return g_dir + L"\\ViceHook.ini"; }
// B57: [padkeys] in ViceHook.ini, KEY = BUTTON+BUTTON (F5 = LB+RB+Y): a pad combo that reads as that keyboard key to VISE plugins that poll
// GetAsyncKeyState themselves. Buttons: A B X Y START BACK LB RB UP DOWN LEFT RIGHT LT RT. At most 8 lines; none by default.
void loadPadKeys() {
    inputPadKeysClear();
    wchar_t sec[4096] = {};
    GetPrivateProfileSectionW(L"padkeys", sec, 4096, hookIniPath().c_str());
    static const struct { const char* name; WORD bit; uint8_t trig; } kNames[] = {
        {"A", XINPUT_GAMEPAD_A, 0}, {"B", XINPUT_GAMEPAD_B, 0}, {"X", XINPUT_GAMEPAD_X, 0}, {"Y", XINPUT_GAMEPAD_Y, 0},
        {"START", XINPUT_GAMEPAD_START, 0}, {"BACK", XINPUT_GAMEPAD_BACK, 0}, {"LB", XINPUT_GAMEPAD_LEFT_SHOULDER, 0},
        {"RB", XINPUT_GAMEPAD_RIGHT_SHOULDER, 0}, {"UP", XINPUT_GAMEPAD_DPAD_UP, 0}, {"DOWN", XINPUT_GAMEPAD_DPAD_DOWN, 0},
        {"LEFT", XINPUT_GAMEPAD_DPAD_LEFT, 0}, {"RIGHT", XINPUT_GAMEPAD_DPAD_RIGHT, 0}, {"LT", 0, 1}, {"RT", 0, 2}};
    int added = 0;
    for (const wchar_t* p = sec; *p; p += wcslen(p) + 1) {
        const std::string line = utf8(p);
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string name = line.substr(0, eq), combo = line.substr(eq + 1);
        const int vk = keyFromText(name);
        if (vk <= 0 || !hookKeyUsable(vk)) {
            vhLog("ViceHook.ini: [padkeys] %s is not a keyboard key ViceHook knows: ignored", line.c_str());
            continue;
        }
        WORD bits = 0;
        uint8_t trig = 0;
        bool bad = false;
        size_t from = 0;
        while (from <= combo.size() && !bad) {
            size_t plus = combo.find('+', from);
            if (plus == std::string::npos) plus = combo.size();
            std::string b = combo.substr(from, plus - from);
            while (!b.empty() && (b.back() == ' ' || b.back() == '\t' || b.back() == '\r')) b.pop_back();
            while (!b.empty() && (b.front() == ' ' || b.front() == '\t')) b.erase(0, 1);
            for (char& c : b) c = char(toupper(static_cast<unsigned char>(c)));
            bool known = false;
            for (const auto& n : kNames)
                if (b == n.name) bits |= n.bit, trig |= n.trig, known = true;
            bad = !known;
            from = plus + 1;
        }
        if (bad || (!bits && !trig)) {
            vhLog("ViceHook.ini: [padkeys] %s: the buttons are A B X Y START BACK LB RB UP DOWN LEFT RIGHT LT RT joined by +: ignored", line.c_str());
            continue;
        }
        if (added >= 8) {
            vhLog("ViceHook.ini: [padkeys] takes 8 lines, %s is ignored", line.c_str());
            continue;
        }
        inputPadKeyAdd(vk, bits, trig);
        added++;
        vhLog("padkeys: %s reads as down for VISE plugins while the pad holds %s", keyText(vk).c_str(), combo.c_str());
    }
}
void loadHookKeys() {
    if (FILE* f = _wfsopen(hookIniPath().c_str(), L"rb", _SH_DENYNO)) {  // Windows reads a UTF-8 BOM as text
        unsigned char bom[3] = {};
        if (fread(bom, 1, 3, f) == 3 && bom[0] == 0xEF && bom[1] == 0xBB && bom[2] == 0xBF)
            vhLog("ViceHook.ini starts with a UTF-8 BOM, which hides its first section: save it without one");
        fclose(f);
    }
    std::string bad[VH_KEY_COUNT];
    for (int i = 0; i < VH_KEY_COUNT; ++i) {
        wchar_t w[64] = {};
        std::wstring key(kHookKeyIni[i], kHookKeyIni[i] + strlen(kHookKeyIni[i]));
        GetPrivateProfileStringW(L"keys", key.c_str(), L"\x01", w, 64, hookIniPath().c_str());
        if (w[0] == 1) continue;  // not in the file: the default
        char a[64] = {};
        WideCharToMultiByte(CP_UTF8, 0, w, -1, a, sizeof(a), nullptr, nullptr);
        const int vk = keyFromText(a);
        if (vk < 0 || !hookKeyUsable(vk)) {
            bad[i] = a[0] ? a : "?";
            continue;
        }
        g_hookKeys[i] = vk;
        (i == VH_KEY_CONSOLE ? g_consoleKeyAuto : g_reloadKeyAuto) = false;
    }
    consoleKeyFollow(GetKeyboardLayout(0));
    for (int i = 0; i < VH_KEY_COUNT; ++i)  // now that the keyboard has had its say
        if (!bad[i].empty())
            vhLog("ViceHook.ini: %s = %s is not a key ViceHook knows; keeping %s", kHookKeyIni[i], bad[i].c_str(), hookKeyText(i).c_str());
    wchar_t safe[64] = {};
    GetPrivateProfileStringW(L"keys", L"safe_key", L"\x01", safe, 64, hookIniPath().c_str());
    if (safe[0] != 1) {
        char a[64] = {};
        WideCharToMultiByte(CP_UTF8, 0, safe, -1, a, sizeof(a), nullptr, nullptr);
        const int vk = keyFromText(a);
        if (vk < 0 || !hookKeyUsable(vk))
            vhLog("ViceHook.ini: safe_key = %s is not a key ViceHook knows; keeping %s", a, keyText(g_safeKey).c_str());
        else
            g_safeKey = vk;
    }
    if (g_hookKeys[0] && g_hookKeys[0] == g_hookKeys[1]) {
        vhLog("ViceHook.ini: console_key and reload_key are both %s: the console keeps it, reload_key is none",
              keyText(g_hookKeys[0]).c_str());
        g_hookKeys[1] = 0;
    }
}

// A ViceHook.dll that is VISE's own, which runs ViceHook mods on VISE.
bool visesHook(HMODULE m) { return GetProcAddress(m, "vise_compat_vicehook_init") != nullptr; }

// VISE opens its menu with Insert, so one press did that and reloaded every plugin. With VISE here the reload has no key,
// unless the player or a plugin picked one (Insert too). VISE can load after ViceHook, so the tick asks again.
void reloadKeyForVise() {
    int insert = VK_INSERT;
    if (!g_reloadKeyAuto || !viseHere() || !g_hookKeys[VH_KEY_RELOAD].compare_exchange_strong(insert, 0)) return;
    vhLog("VISE is here and opens its menu with Insert, so plugin reload has no key now. To pick one, set reload_key under "
          "[keys] in ViceHook.ini. The console's reload still works");
}

// ViceHook.ini [debug] perf_log=1: timings in ViceHook.log every 10 s, from the first frame.
void loadDebug() {
    if (GetPrivateProfileIntW(L"debug", L"perf_log", 0, hookIniPath().c_str()) == 0) return;
    g_perfLog = true;
    vhLog("perf: on (ViceHook.ini [debug] perf_log=1): the game thread's share and the overlay's repaints, every 10 s");
}

// Xbox pad buttons reach keyboard handlers as the VK_GAMEPAD_* keys.
const struct { WORD bit; BYTE vk; } kPadKeys[] = {
    {XINPUT_GAMEPAD_A, VK_GAMEPAD_A},
    {XINPUT_GAMEPAD_B, VK_GAMEPAD_B},
    {XINPUT_GAMEPAD_X, VK_GAMEPAD_X},
    {XINPUT_GAMEPAD_Y, VK_GAMEPAD_Y},
    {XINPUT_GAMEPAD_RIGHT_SHOULDER, VK_GAMEPAD_RIGHT_SHOULDER},
    {XINPUT_GAMEPAD_LEFT_SHOULDER, VK_GAMEPAD_LEFT_SHOULDER},
    {XINPUT_GAMEPAD_DPAD_UP, VK_GAMEPAD_DPAD_UP},
    {XINPUT_GAMEPAD_DPAD_DOWN, VK_GAMEPAD_DPAD_DOWN},
    {XINPUT_GAMEPAD_DPAD_LEFT, VK_GAMEPAD_DPAD_LEFT},
    {XINPUT_GAMEPAD_DPAD_RIGHT, VK_GAMEPAD_DPAD_RIGHT},
    {XINPUT_GAMEPAD_START, VK_GAMEPAD_MENU},
    {XINPUT_GAMEPAD_BACK, VK_GAMEPAD_VIEW},
    {XINPUT_GAMEPAD_LEFT_THUMB, VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON},
    {XINPUT_GAMEPAD_RIGHT_THUMB, VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON},
};

HMODULE g_keyModule;  // of the keyboard handler that runs now
bool callKeyHandler(KeyboardHandler h, int vk, BYTE scan, bool alt, bool down) {  // no C++ objects here (__try)
    bool ok = false;
    g_keyModule = moduleOf(reinterpret_cast<const void*>(h));
    __try {
        h(vk, 1, scan, FALSE, alt, down ? FALSE : TRUE, down ? FALSE : TRUE);
        ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    g_keyModule = nullptr;
    return ok;
}

// Shift, Ctrl or Alt held with VK, which is not one of the three itself (reload_key=0x10 is Shift). g_keyWas: a press of the
// key line that was over before a slow frame's poll, which keyPressedPoll gives once and keyPressedNow doesn't.
bool modifierHeldWith(int vk) {
    static const int kModifiers[][3] = {{VK_SHIFT, VK_LSHIFT, VK_RSHIFT}, {VK_CONTROL, VK_LCONTROL, VK_RCONTROL}, {VK_MENU, VK_LMENU, VK_RMENU}};
    for (const auto& m : kModifiers)
        if (vk != m[0] && vk != m[1] && vk != m[2] && (g_keyWas[m[0]] || keyPressedNow(m[0]) || (gameHasFocus() && keyDownRaw(m[0])))) return true;
    return false;
}

void pollKeyboard() {
    std::vector<KeyboardHandler> hs;
    {
        std::lock_guard<std::mutex> lock(g_kbLock);
        hs = g_keyboard;
    }
    bool focus = gameHasFocus();
    if (focus) consoleKeyFollow(GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr)));
    bool alt = keyDownRaw(VK_MENU);
    // Pads also while another program is in front but the game is in plain view (Discord on another monitor): a pad
    // isn't typed into that program. Keyboard keys only with the game in front.
    const bool padOk = focus || overlayGameInView();
    WORD pad = (padOk ? padButtonsRaw() : 0) | padPressedNow();  // a test script's press counts without focus too
    padPressSay();
    uint8_t triggers = (padOk ? padTriggersRaw() : 0) | (padPressedNow() >> 10 & 3);  // kPadLT, kPadRT
    inputPadKeysUpdate(pad, triggers);  // B57: [padkeys] combos
    uint32_t padHeld = 0;  // bit n: the key VK_GAMEPAD_A + n
    for (auto& k : kPadKeys) if (pad & k.bit) padHeld |= 1u << (k.vk - VK_GAMEPAD_A);
    if (triggers & 1) padHeld |= 1u << (VK_GAMEPAD_LEFT_TRIGGER - VK_GAMEPAD_A);
    if (triggers & 2) padHeld |= 1u << (VK_GAMEPAD_RIGHT_TRIGGER - VK_GAMEPAD_A);
    inputPadHeldUpdate(padHeld);  // for keyIsDown
    auto send = [&](int vk, bool down) {
        g_keySent[vk] = down;
        BYTE scan = static_cast<BYTE>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
        for (auto& h : hs)
            if (!h || (down && inputOwnerWithheld(moduleOf(reinterpret_cast<const void*>(h))))) {
                continue;  // it faulted in this poll, or B30: its owner is under another one (a release still reaches it)
            } else if (const double t0 = perfMs(); !callKeyHandler(h, vk, scan, alt, down) || (keyTime(h, perfMs() - t0), false)) {  // dropped, and counted against its plugin
                {
                    std::lock_guard<std::mutex> lock(g_kbLock);
                    g_keyboard.erase(std::remove(g_keyboard.begin(), g_keyboard.end(), h), g_keyboard.end());
                }
                HMODULE m = nullptr;
                GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCWSTR>(h), &m);
                vhLog("keyboard handler %p (module %p) faulted: unregistered", reinterpret_cast<void*>(h), m);
                pluginFault(m, "its keyboard handler");
                h = nullptr;
            }
    };
    for (int vk = 1; vk < 255; vk++) {
        const bool down = vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT
                              ? (padHeld >> (vk - VK_GAMEPAD_A) & 1) != 0
                              : (focus && keyDownRaw(vk)) || keyPressedPoll(vk);
        if (down == (g_keyWas[vk] != 0)) continue;
        g_keyWas[vk] = down;
        // B84: a release goes to the handlers when they got the press, whatever the key does by now (setHookKey can make it
        // one of ViceHook's own in between), and never without one (a key typed in the console).
        if (!down) {
            if (g_keySent[vk]) send(vk, false);
            continue;
        }
        // ViceHook's own keys: ` (left of 1) opens the console, Insert reloads the plugins (ViceHook.ini or
        // setHookKey can move either, or take it away). Their presses don't reach plugins, unless a menu waits for a key
        // (passHookKeys) and has to say that this one is taken. With Shift, Ctrl or Alt the reload key is a key like any
        // other: Shift+Insert pastes and Ctrl+Insert copies (#110).
        const bool passed = !consoleOpen() && GetTickCount64() < g_hookKeysPassed;
        if (passed) {
            send(vk, true);
        } else if (vk == g_hookKeys[VH_KEY_CONSOLE]) {
            consoleKeyTypes() ? consoleKey(vk) : consoleToggle();
        } else if (vk == g_hookKeys[VH_KEY_RELOAD] && !modifierHeldWith(vk)) {
            requestReload();
        } else if (consoleOpen()) {
            consoleKey(vk);
        } else {
            send(vk, true);
        }
    }
    // B84: the console takes the keyboard, so the keys the handlers hold as down go up for them now. Before, one let go
    // while the console was open stayed held for them until its next press.
    if (consoleOpen())
        for (int vk = 1; vk < 255; vk++)
            if (g_keySent[vk]) send(vk, false);
}

// Only while no script fiber runs: a dead script's fiber is deleted where it
// waits (its stack objects are not destroyed, as in Script Hook V).
}  // namespace

const uint8_t* unlistedGameFile() { return g_base && imageUnlisted() ? cleanImage() : nullptr; }

static std::atomic<unsigned> g_iniReading{1};  // counted up when the plugins reload
bool IniSwitch::changed() {
    const unsigned now = g_iniReading.load();
    if (read_.load() == now) return changed_;
    static std::mutex lock;
    std::lock_guard<std::mutex> hold(lock);
    if (read_.load() == now) return changed_;  // another thread just read it
    const bool changed = (GetPrivateProfileIntW(section_, key_, usual_, hookIniPath().c_str()) != 0) != usual_;
    changed_ = changed;
    read_ = now;
    if (changed) vhLog("%s", said_);
    return changed;
}
void iniSwitchesReload() { g_iniReading++; }

bool viseHere() { return GetModuleHandleW(L"vise_core.dll") != nullptr; }

std::string keyName(int vk) { return keyText(vk); }

bool scriptKill(void (*main)()) {
    std::lock_guard<std::mutex> lock(g_scriptsLock);
    bool found = false;
    for (auto s : g_scripts)
        if (s->main == main) s->dead = true, found = true;
    g_pending.erase(std::remove_if(g_pending.begin(), g_pending.end(), [&](Script* s) {
        if (s->main != main) return false;
        delete s;
        return found = true;
    }), g_pending.end());
    return found;
}
namespace {
void purgeDead() {
    std::lock_guard<std::mutex> lock(g_scriptsLock);
    for (auto it = g_scripts.begin(); it != g_scripts.end();) {
        if ((*it)->dead) {
            if ((*it)->fiber) DeleteFiber((*it)->fiber);
            delete *it;
            it = g_scripts.erase(it);
        } else {
            ++it;
        }
    }
}

// A script that runs on without waiting holds up the whole frame. The game's hang watchdog (a thread that checks once a
// second that a frame has gone by) ends the game on purpose after 30 checks with no frame: a write to address 0 from
// the game image (B50, 2026-12-20; seen with a 20,000-record loop and a long console line). It can't be told apart from
// a real hang, so ViceHook doesn't hold it off. A thread of ViceHook's own watches the script running now and says so
// in the log before that, with the log flushed in case the game goes.
std::atomic<ULONGLONG> g_scriptRunSince{0};  // when the running script was switched to; 0 between scripts
std::atomic<HMODULE> g_scriptRunModule{nullptr};

constexpr ULONGLONG kWatchdogMs = 30000;  // the game's limit: 30 one-second checks with no frame

// The log line for a script of MODULE that has run MS without waiting: at 2 s, 15 s and 25 s, each once a run (STAGE
// keeps where it is); "" otherwise.
std::string stallWarning(HMODULE module, ULONGLONG ms, int* stage) {
    static const ULONGLONG at[] = {2000, 15000, 25000};
    if (*stage >= 3 || ms < at[*stage]) return "";
    wchar_t path[MAX_PATH] = L"";
    const wchar_t* name = module && GetModuleFileNameW(module, path, MAX_PATH) ? wcsrchr(path, L'\\') : nullptr;
    char who[MAX_PATH * 3] = "a plugin";
    if (name) WideCharToMultiByte(CP_UTF8, 0, name + 1, -1, who, sizeof(who), nullptr, nullptr);
    char line[400];
    const double left = ms < kWatchdogMs ? (kWatchdogMs - ms) / 1000.0 : 0.0;
    if ((*stage)++ == 0)
        snprintf(line, sizeof(line), "a script of %s has run %.1f s without waiting: long work must call WAIT (vh.wait in "
                 "Lua) every few hundred items. The game ends itself 30 s after its last frame", who, ms / 1000.0);
    else
        snprintf(line, sizeof(line), "a script of %s still hasn't waited after %.1f s: the game ends itself in about %.0f s",
                 who, ms / 1000.0, left);
    return line;
}

DWORD WINAPI stallWatch(void*) {
    ULONGLONG run = 0;
    int stage = 0;
    for (;;) {
        Sleep(250);
        const ULONGLONG since = g_scriptRunSince.load();
        if (!since) continue;
        if (since != run) run = since, stage = 0;
        const std::string line = stallWarning(g_scriptRunModule.load(), GetTickCount64() - since, &stage);
        if (!line.empty()) vhLog("%s", line.c_str()), g_logWriter.flushNow();
    }
}

void runScripts() {
    static std::once_flag watch;
    std::call_once(watch, [] { if (HANDLE t = CreateThread(nullptr, 0, stallWatch, nullptr, 0, nullptr)) CloseHandle(t); });
    {
        std::lock_guard<std::mutex> lock(g_scriptsLock);
        for (auto s : g_pending) g_scripts.push_back(s);
        g_pending.clear();
    }
    g_tickFiber = IsThreadAFiber() ? currentFiber() : ConvertThreadToFiber(nullptr);
    if (!g_tickFiber) return;
    ULONGLONG now = GetTickCount64();
    for (auto s : g_scripts) {
        if (s->dead || now < s->wakeAt) {
            s->draws.from = s->draws.to = 0;  // it has nothing in this frame's list, and the places it had are other scripts' now
            continue;
        }
        if (!s->fiber) s->fiber = CreateFiber(1 << 20, scriptEntry, s);
        if (!s->fiber) { s->dead = true; continue; }
        g_current = s;
        const double t0 = perfMs();
        g_scriptRunModule = s->module;
        g_scriptRunSince = GetTickCount64();
        const size_t drawn = overlayScriptStart();
        SwitchToFiber(s->fiber);
        overlayLayerStop();  // a layer left recording over a wait would take the next script's drawing
        overlayScriptDone(s->draws, drawn, s->held && !s->dead);
        g_scriptRunSince = 0;
        pluginTime(s->module, perfMs() - t0);
        g_current = nullptr;
    }
    purgeDead();
}

// ---------------------------------------------------------------------------
// The tick
// ---------------------------------------------------------------------------
// The game's scripts run on worker threads of its job system, and nearly all
// of them call PLAYER_PED_ID every frame (about 100,000 call sites in 722
// programs). ViceHook detours that native's handler and runs the plugin
// scripts there once per game frame (GET_FRAME_COUNT changes): on the game's
// update path, with a game script thread current. Fibers may resume on
// another OS thread than they last ran on. Never two ticks at once.
//
// Always inside the same game script thread: many ped and entity flags
// (visible, invincible, frozen, ignored by police, ...) are keyed by the
// current script thread's id, so a flag set under one script can only be
// cleared under that script. The thread elected is the one that calls
// PLAYER_PED_ID on the most frames; if it stops (its script ended) a new one
// is elected. Plugin scripts wait while an election runs (~2 s).
//
// The elected script doesn't need the player's ped in every frame: in the city
// up to one in five went by without a tick (B107). But the main loop the big
// scripts share asks IS_THREAD_EXIT_REQUESTED each time it wakes, so the
// elected thread ticks there too.
constexpr uint64_t kPlayerPedId = 0x6471F11FF69D8A77ull, kGetFrameCount = 0x030EFF3E882056A7ull,
                   kThisThread = 0x9410969FAAADA3CBull;  // GET_ID_OF_THIS_THREAD
constexpr int64_t kElectFrames = 60, kLostFrames = 90;
Handler g_origPlayerPedId, g_frameCount, g_thisThread;
std::atomic<bool> g_ticking{false};
std::atomic<bool> g_everTicked{false};  // a tick has run (B53: the fallback watchdog)
int64_t g_lastFrame = -1;
int64_t g_electStart = -1;
int64_t g_chosen = -1, g_chosenSeen;
std::atomic<bool> g_scriptsStarted;  // the game's scripts have run (it's in the world): skip_intro stops
struct Seen { int64_t id, frames, last; };
std::vector<Seen> g_seen;
int g_ticks, g_reports;
ULONGLONG g_reportStart;
enum Way { kLockCall, kFirstBytes, kGameTimer, kExitCheck };  // the way a call came in (B82, B107)
Way g_way;               // the call that is running onTick now
int g_tickFrom[4];           // ticks by the way they came, since g_reportStart
int64_t g_pedSeen = -1;  // the last frame PLAYER_PED_ID came in on the tick's thread, as the tick or after it
int g_pedFrames;         // how many such frames since g_reportStart
int64_t g_reportFrame;

// The first minute, and as long as perf logging is on.
void report(ULONGLONG now, int64_t frame) {
    if (g_reports >= 6 && !g_perfLog) {
        g_reportStart = 0;
        return;
    }
    const bool first = !g_reportStart;
    g_ticks++, g_tickFrom[g_way]++;
    if (!first && now - g_reportStart < 10000) return;
    if (!first) {
        vhLog("script ticks: %.1f per second over 10 s, in game script thread %lld; in %lld frames %d from the lock call, %d from "
              "the first bytes, %d from GET_GAME_TIMER; PLAYER_PED_ID came by in %d; %d ticks from IS_THREAD_EXIT_REQUESTED, "
              "%lld frames missed", g_ticks * 1000.0 / (now - g_reportStart),
              static_cast<long long>(g_chosen), static_cast<long long>(frame - g_reportFrame), g_tickFrom[kLockCall],
              g_tickFrom[kFirstBytes], g_tickFrom[kGameTimer], g_pedFrames, g_tickFrom[kExitCheck],
              static_cast<long long>(frame - g_reportFrame - g_ticks));
        g_reports++;
    }
    g_ticks = g_pedFrames = 0;
    for (int& n : g_tickFrom) n = 0;
    g_reportStart = now;
    g_reportFrame = frame;
}

int64_t callInt(Handler h) {
    uint64_t ret[4] = {};
    NativeContext ctx{nullptr, ret, 0, 1};
    h(&ctx);
    return static_cast<int64_t>(static_cast<int32_t>(ret[0]));
}

// true when this call should tick
bool elected(int64_t frame, int64_t thread) {
    if (g_chosen >= 0) {
        if (thread == g_chosen) { g_chosenSeen = frame; return true; }
        if (frame - g_chosenSeen < kLostFrames) return false;
        vhLog("game script thread %lld stopped: electing another", static_cast<long long>(g_chosen));
        g_chosen = -1;
        g_electStart = -1;
    }
    if (g_electStart < 0) { g_electStart = frame; g_seen.clear(); }
    auto it = std::find_if(g_seen.begin(), g_seen.end(), [&](const Seen& s) { return s.id == thread; });
    if (it == g_seen.end()) g_seen.push_back({thread, 1, frame});
    else if (it->last != frame) { it->frames++; it->last = frame; }
    if (frame - g_electStart < kElectFrames || g_seen.empty()) return false;
    auto best = std::max_element(g_seen.begin(), g_seen.end(), [](const Seen& x, const Seen& y) {
        return x.frames != y.frames ? x.frames < y.frames : x.id > y.id;
    });
    g_chosen = best->id;
    g_chosenSeen = frame;
    g_scriptsStarted = true;
    vhLog("plugin scripts run in game script thread %lld (calls on %lld of %lld frames, %zu threads seen)",
          static_cast<long long>(g_chosen), static_cast<long long>(best->frames),
          static_cast<long long>(frame - g_electStart), g_seen.size());
    return g_chosen == thread;
}

// EngineHook loads every .dll and .asi right in the mods folder itself, in name order, before it maps the game. It needs
// nothing of them after that, so loadPlugins takes its plugins over (the tests set this by hand).
bool programNameStarts(const wchar_t* with) {
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* slash = wcsrchr(exe, L'\\');
    return _wcsnicmp(slash ? slash + 1 : exe, with, wcslen(with)) == 0;
}
bool g_engineHook = programNameStarts(L"enginehook");

std::atomic<bool> g_loadedOnce{false};  // the first loadPlugins() has returned: until then g_plugins is the load thread's
std::atomic<bool> g_reload{false};
void reloadPlugins();
void reloadAsked() {
    if (g_loadedOnce && g_reload.exchange(false)) reloadPlugins();
}
void viseModsTick();

// The game thread's share, timed with perf_log: keys and pads, the plugins' scripts, and ViceHook's end of the frame
// (notifications, publishing the draw list). Logged every 10 s, with the VirtualQuery calls of those frames: a few now
// and then are normal. A steady number each frame is not, unless a mod uses something that asks each time (animated
// scenes, a waiting spawn; N22).
struct TickPerf {
    PerfStat keys, scripts, end;  // the pads' share comes from input.cpp (inputPerfTake)
    PerfStat queries;             // VirtualQuery calls a frame, not ms
    long queryFrames = 0;         // the frames with at least one
    double since = 0;
};
TickPerf g_tickPerf;

void tickPerf(double t0, double t1, double t2, double t3) {
    TickPerf& p = g_tickPerf;
    const uint32_t asked = g_regionQueries.exchange(0, std::memory_order_relaxed);
    if (p.since == 0) p.since = t0;       // the first frame isn't counted: most of it is from before the log was on
    else p.queries.add(asked), p.queryFrames += asked != 0;
    p.keys.add(t1 - t0);
    p.scripts.add(t2 - t1);
    p.end.add(t3 - t2);
    if (t3 - p.since < 10000) return;
    const PerfStat pads = inputPerfTake();
    vhLog("perf: game thread, %.0f s, %ld frames: keys and pads avg %.3f ms, max %.3f (of it the pads avg %.3f, "
          "max %.3f); plugins avg %.2f ms, max %.2f; end of frame avg %.3f ms, max %.3f; VirtualQuery %.0f calls, in %ld "
          "frames, most %.0f in one",
          (t3 - p.since) / 1000.0, p.keys.n, p.keys.avg(), p.keys.max, pads.avg(), pads.max, p.scripts.avg(),
          p.scripts.max, p.end.avg(), p.end.max, p.queries.sum, p.queryFrames, p.queries.max);
    p = TickPerf();
    p.since = t3;
}

// The anti-cheat module in this process, or nullptr.
const wchar_t* antiCheatLoaded() {
    for (const wchar_t* m : kAntiCheat)
        if (GetModuleHandleW(m)) return m;
    return nullptr;
}
std::atomic<bool> g_stoodDown{false};  // keyIsDown reads it from any thread
ULONGLONG g_acCheckedAt;

// The other copy may be any build: a fault in its logLine or getHookVersion is caught.
void callLogLine(FARPROC logLine, const char* line) {
    __try {
        reinterpret_cast<void (*)(const char*)>(logLine)(line);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
uint32_t callGetHookVersion(FARPROC getHookVersion) {
    __try {
        return reinterpret_cast<uint32_t (*)()>(getHookVersion)();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Other ViceHooks in the process, under any name: modules exporting scriptRegister and getHookVersion (Kerosene looks
// for them the same way). A copy of this build that loads second stays off (DllMain), but an older build or another
// project's runs in full, and plugins may then run twice. Each one is warned about once, in the log and on screen;
// returns how many were new. Called from the start thread and the tick, hence the lock.
std::mutex g_otherHooksLock;
std::vector<HMODULE> g_otherHooks;
int warnOtherHooks() {
    std::lock_guard<std::mutex> lock(g_otherHooksLock);
    std::vector<HMODULE> mods(1024);  // not on the stack: this runs on the game's thread
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods.data(), 1024 * sizeof(HMODULE), &need)) return 0;
    int found = 0;
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024); i++) {
        HMODULE m = mods[i];
        if (m == g_self || !GetProcAddress(m, "scriptRegister") || !GetProcAddress(m, "getHookVersion") ||
            std::find(g_otherHooks.begin(), g_otherHooks.end(), m) != g_otherHooks.end())
            continue;
        g_otherHooks.push_back(m);
        wchar_t path[MAX_PATH] = L"";
        GetModuleFileNameW(m, path, MAX_PATH);
        char u8[MAX_PATH * 3];
        WideCharToMultiByte(CP_UTF8, 0, path, -1, u8, sizeof(u8), nullptr, nullptr);
        found++;
        if (visesHook(m)) {  // VISE needs it, and there is nothing for the player to do: no toast
            vhLog("VISE's ViceHook.dll (%s) is loaded too. This one loaded first and keeps running. Leave VISE's file where "
                  "it is", u8);
            continue;
        }
        // A newer copy stays off and says, in this log too, to remove this one: agree with it
        const uint32_t v = callGetHookVersion(GetProcAddress(m, "getHookVersion"));
        if (v > kHookVersion && GetProcAddress(m, "getHookBuild"))
            vhLog("A newer ViceHook (%s, %u.%u.%u) is loaded and stays off while this one runs: put it in place of this "
                  "one, named ViceHook.dll", u8, v >> 16, (v >> 8) & 0xFF, v & 0xFF);
        else
            vhLog("A second ViceHook (%s) is loaded: remove it", u8);
        showNotification("A second ViceHook is loaded: see ViceHook.log");  // a toast is too narrow for the path
    }
    return found;
}

void standDown(const wchar_t* ac) {
    // shortcut: hooks off and no more ticks; a plugin's own threads, if any, keep running.
    g_stoodDown = true;
    MH_DisableHook(MH_ALL_HOOKS);
    handlingStandDown();  // its patch isn't a MinHook hook
    cursorStandDown();    // nor is the game window's procedure
    if (tickCallUndo() == 2) vhLog("the call in PLAYER_PED_ID was changed after us: that change stays, ours does nothing now");
    if (tickCallUndo(kTickExit) == 2) vhLog("the call in IS_THREAD_EXIT_REQUESTED was changed after us: that change stays, ours does nothing now");
    vhLog("anti-cheat %ls loaded: ViceHook stands down (offline story mode only)", ac);
}

Handler g_exitAsked;  // the game's own code for IS_THREAD_EXIT_REQUESTED, with no tick in it
bool pedWay() { return g_way == kLockCall || g_way == kFirstBytes; }
// B107's test: in one frame of five every call but the exit check is as if it never came, so that frame has no tick without it.
IniSwitch g_missDrill(L"debug", L"tick_miss_drill",
                      "WARNING: TEST DRILL ON (ViceHook.ini [debug] tick_miss_drill=1): one frame in five gets no tick from PLAYER_PED_ID or "
                      "GET_GAME_TIMER. For ViceHook's own tests only: take that line out of ViceHook.ini", false);

void onTick() {
    if (g_stoodDown) return;
    if (ULONGLONG now = GetTickCount64(); now - g_acCheckedAt > 5000) {
        g_acCheckedAt = now;
        if (const wchar_t* ac = antiCheatLoaded()) return standDown(ac);
        warnOtherHooks();
        reloadKeyForVise();
        if (static bool told; crashReportReclaim() && !std::exchange(told, true)) vhLog("crash report: another exception filter (the game's) took its place; back in front, that one runs after it");
    }
    int64_t frame = callInt(g_frameCount);
    if (frame % 5 == 0 && g_way != kExitCheck && g_missDrill.on()) return;
    if (frame == g_lastFrame) {  // ticked already; when the fallback came first, note that PLAYER_PED_ID comes too
        if (pedWay() && frame != g_pedSeen && callInt(g_thisThread) == g_chosen) g_pedSeen = frame, g_pedFrames++;
        return;
    }
    int64_t thread = callInt(g_thisThread);
    // The exit check takes no part in the election. It doesn't tick a script that was asked to end, nor while a reload
    // waits: a plugin may have its hook on this native, and a reload under it would find the plugin on the stack.
    if (g_way == kExitCheck && (thread != g_chosen || g_reload || callInt(g_exitAsked))) return;
    if (thread <= 0 || !elected(frame, thread)) return;
    g_lastFrame = frame;
    g_tickThread = GetCurrentThreadId();
    g_everTicked = true;
    if (pedWay()) g_pedSeen = frame, g_pedFrames++;
    report(GetTickCount64(), frame);
    const bool perf = g_perfLog.load(std::memory_order_relaxed);
    const double t0 = perf ? perfMs() : 0;
    overlayBeginFrame();
    if (gameStateWanted()) asScript(gameStateTick);  // first, so key handlers and scripts of this frame get this frame's
    pollKeyboard();
    pluginFaultsDrain();
    eventsTick(true);
    asScript(entityOwnersTick);
    const double t1 = perf ? perfMs() : 0;
    runScripts();
    if (g_way != kExitCheck) reloadAsked();
    viseModsTick();
    const double t2 = perf ? perfMs() : 0;
    traceTick();
    flowTick();
    asScript(spawnSweepTick);
    asScript(textCardTick);
    asScript(mapMarkersTick);
    asScript(mapRoutesTick);  // after the markers moved
    asScript(audioTick);
    timecycleTick();
    asScript(bankTick);
    asScript(takeTick);
    asScript(bonePosesTick);
    asScript(camViewTick);
    asScript(handlingTick);
    asScript(pedDressTick);
    asScript(radioTick);
    gravityTick();
    updatesTick();
    addonCarsTick();
    addonPedsTick();
    overlayToasts();
    inputEndFrame();
    cursorTick();
    overlayEndFrame();
    pluginTimesTick();
    if (perf) {
        tickPerf(t0, t1, t2, perfMs());
    } else if (g_tickPerf.since != 0) {  // switched off: start afresh next time
        g_tickPerf = TickPerf();
        inputPerfTake();
    }
    modulesTick();
    g_tickThread = 0;
}

void tickGuarded() {
    __try {
        onTick();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("tick faulted (0x%08X)", GetExceptionCode());
        g_tickThread = 0;
    }
}

// Every way into the tick starts it here. A negative argc is no script's call: the game asks the handler for its own id
// that way (it writes the id to args[0]), so it never starts a tick. START is where the return address into the game's part
// of this thread's stack is: a reload looks for plugin hooks from there up (stacklook.h).
uintptr_t g_tickStart;
void tickFrom(NativeContext* ctx, Way way, void* start) {
    bool idle = false;
    if (ctx->argc >= 0 && g_ticking.compare_exchange_strong(idle, true)) {
        g_way = way;
        g_tickStart = reinterpret_cast<uintptr_t>(start);
        t_ours = true;
        tickGuarded();
        t_ours = false;
        g_tickStart = 0;
        g_ticking = false;
    }
}
// Called from inside PLAYER_PED_ID, through tickcall.cpp's stub. PLAYER_PED_ID's own return address, into the game or into a
// plugin's detour on it, is 0x80 up: the way back to the stub (8), the stub's frame (28h), the way back to the handler (8),
// the handler's frame (30h) and its three pushes (18h). tickcall.cpp checks that shape. The frames in between are left out:
// an old value in them is no way back.
constexpr size_t kLockCallFrames = 0x80;
void tickEntry(NativeContext* ctx) { tickFrom(ctx, kLockCall, static_cast<uint8_t*>(_AddressOfReturnAddress()) + kLockCallFrames); }
void hkPlayerPedId(NativeContext* ctx) {  // the old way in: a MinHook hook on the first bytes
    tickFrom(ctx, kFirstBytes, _AddressOfReturnAddress());
    g_origPlayerPedId(ctx);
}

// Puts the tick in. It comes from the lock call inside PLAYER_PED_ID (tickcall.cpp), so the function's first bytes stay
// the game's. When that can't be used, or with ViceHook.ini [debug] tick_entry=1, it is a MinHook hook on those first
// bytes: then the reason is returned, and ST says how that hook went. ON false (tick_drill): made, but left off.
// [debug] tick_call_drill=1 (B82's test) first puts a counting jump on the first bytes, as another mod's hook.
const uint8_t* g_tickTarget;  // PLAYER_PED_ID in the game's code: hookInstall refuses it (hooks.cpp)
size_t g_tickTargetLen = 1;   // all of it when the tick is a call inside it: a hook past the first byte is around the tick too
const char* tickHook(uint8_t* handler, const uint8_t* file, const uint8_t* base, size_t size, bool on, MH_STATUS* st) {
    g_tickTarget = handler;
    if (GetPrivateProfileIntW(L"debug", L"tick_call_drill", 0, hookIniPath().c_str()))
        vhLog("WARNING: TEST DRILL ON (ViceHook.ini [debug] tick_call_drill=1): a counting jump %s PLAYER_PED_ID's first bytes. For ViceHook's own tests only: take that line out of ViceHook.ini",
              file && countJumpIn(handler, file) ? "is on" : "could NOT be put on");
    const char* why = "[debug] tick_entry=1";
    if (!GetPrivateProfileIntW(L"debug", L"tick_entry", 0, hookIniPath().c_str()))
        why = tickCallStart(handler, file, base, size, &tickEntry, on, &g_origPlayerPedId);
    *st = MH_OK;
    g_tickTargetLen = why ? 1 : kTickCallLen;
    if (!why) return nullptr;
    *st = MH_CreateHook(handler, reinterpret_cast<void*>(&hkPlayerPedId), reinterpret_cast<void**>(&g_origPlayerPedId));
    if (*st == MH_OK && on) *st = MH_EnableHook(handler);
    return why;
}

// B107: the tick from the same kind of call inside IS_THREAD_EXIT_REQUESTED, for the frames without a PLAYER_PED_ID. Only
// that call: when the function isn't the one we know, the ticks come as they did before. The return address into the game's
// part of the stack is 0x70 up: as in PLAYER_PED_ID, with a frame of 28h and two pushes.
constexpr uint64_t kThreadExitAsked = 0x1CF8044161B109EAull;
constexpr size_t kExitCallFrames = 0x70;
IniSwitch g_everyFrame(L"plugins", L"every_frame", "script ticks: only the frames with a PLAYER_PED_ID get one ([plugins] every_frame=0 in ViceHook.ini)");
void exitEntry(NativeContext* ctx) {
    void* start = static_cast<uint8_t*>(_AddressOfReturnAddress()) + kExitCallFrames;
    if (!g_everyFrame.off()) tickFrom(ctx, kExitCheck, start);
}
// Off at the start: the game's code stays as it is, for somebody whose game crashes with the change. Off later: only no ticks.
const char* exitTickHook(uint8_t* handler, const uint8_t* file, const uint8_t* base, size_t size, bool on) {
    if (g_everyFrame.off()) return "[plugins] every_frame=0 at the start, and turning it on takes a game restart";
    const char* why = tickCallStart(handler, file, base, size, &exitEntry, on, &g_exitAsked, kTickExit);
    // PLAYER_PED_ID's tick runs already: a stand-down in it before the line above found nothing here to take out
    if (!why && g_stoodDown) tickCallUndo(kTickExit), why = "ViceHook stood down";
    return why;
}

// B53: the fallback tick. A runner can run the game without any script calling PLAYER_PED_ID (VISE #268: its script hook
// was in, and no tick ever came), and then no plugin or Lua mod starts. If no tick has come 20 s after the hook went in,
// GET_GAME_TIMER, which nearly every script calls each frame, ticks as well. It is the same tick: on a game script
// thread, the elected one, once a frame; so turning it on during a long load, before the scripts run, costs nothing.
constexpr uint64_t kGetGameTimer = 0x582C0998B0981713ull;
constexpr DWORD kFallbackMs = 20000;
Handler g_origGameTimer;
void hkGameTimer(NativeContext* ctx) {
    tickFrom(ctx, kGameTimer, _AddressOfReturnAddress());
    g_origGameTimer(ctx);
}
DWORD WINAPI tickWatchdog(void*) {
    Sleep(kFallbackMs);
    if (g_everTicked) return 0;
    auto timer = g_natives.find(kGetGameTimer);
    if (timer == g_natives.end()) {
        vhLog("no script tick 20 s after the hook went in, and GET_GAME_TIMER isn't bound: no fallback tick");
        return 0;
    }
    void* target = timer->second;
    // Through a gate, so a hook a plugin had here and took out again isn't in the way (gate.h)
    MH_STATUS st = gateOpen(target, reinterpret_cast<void*>(&hkGameTimer), reinterpret_cast<void**>(&g_origGameTimer));
    if (st != MH_OK) {
        vhLog("no script tick 20 s after the hook went in; the fallback tick on GET_GAME_TIMER couldn't be hooked (%s)", MH_StatusToString(st));
        return 0;
    }
    timer->second = reinterpret_cast<void*>(g_origGameTimer);  // plugins' own calls skip the detour
    vhLog("no script tick 20 s after the hook went in (no game script has called PLAYER_PED_ID yet; still loading, or "
          "this runner's scripts never call it): GET_GAME_TIMER at game+0x%llX ticks as well from now on (the fallback tick)",
          static_cast<unsigned long long>(static_cast<uint8_t*>(target) - g_base));
    Sleep(kFallbackMs);
    if (!g_everTicked)
        vhLog("still no script tick 20 s after the fallback: no game script has called PLAYER_PED_ID or GET_GAME_TIMER. "
              "Plugins and Lua mods start once one does");
    return 0;
}

// ---------------------------------------------------------------------------
// Start
// ---------------------------------------------------------------------------
// Plugins load from copies in %TEMP%\ViceHook\<pid>-<n>\, so the .asi files in
// the mods folder stay free to overwrite: rebuild, then Insert reloads them.
// GetModuleFileName answers with the mods folder path for those copies, so a
// plugin still finds its own files next to its .asi.
struct Plugin {
    HMODULE module;
    uintptr_t lo, hi;
    size_t entry = 0;  // its line in g_pluginList
    int faults = 0;    // pluginFault: three and it is switched off
    bool off = false;
    double frameMs = 0, avgMs = 0, maxMs = 0;  // its time this tick; per tick, an average over about a second, the most
    ULONGLONG maxAt = 0;
    bool slowSaid = false;
};
std::vector<Plugin> g_plugins;
struct Kept {
    HMODULE module;
    std::wstring path;  // as loaded: another module can come to the same address later
    const char* why;
};
std::vector<Kept> g_kept;  // what a reload left in memory. Its scripts and hooks are gone
// What getPluginCount / getPluginInfo report, kept apart from g_plugins so a plugin's own thread can read it while
// the tick thread reloads: every .asi of the last load, loaded (error 0) or not (the Windows error).
struct PluginEntry {
    std::wstring file;
    DWORD error;
    float avgMs = -1, maxMs = -1;  // getPluginTime: -1 for one that isn't loaded
    std::string needs;             // why it isn't loaded, in plain words (loadreport.h)
};
std::vector<PluginEntry> g_pluginList;
std::mutex g_pluginListLock;
std::wstring g_shadowRoot;
int g_generation;

using ModNameW = DWORD(WINAPI*)(HMODULE, LPWSTR, DWORD);
using ModNameA = DWORD(WINAPI*)(HMODULE, LPSTR, DWORD);
ModNameW g_modNameW = GetModuleFileNameW;
ModNameA g_modNameA = GetModuleFileNameA;

// The path in the mods folder that a plugin copy came from, else empty.
std::wstring unshadow(const wchar_t* path) {
    if (g_shadowRoot.empty() || _wcsnicmp(path, g_shadowRoot.c_str(), g_shadowRoot.size()) != 0) return {};
    return g_dir + wcsrchr(path, L'\\');
}

// Why a reload left M in memory, null when it didn't.
const char* keptWhy(HMODULE m) {
    wchar_t at[MAX_PATH] = L"";
    g_modNameW(m, at, MAX_PATH);
    for (const Kept& k : g_kept)
        if (k.module == m && !_wcsicmp(k.path.c_str(), at)) return k.why;
    return nullptr;
}

template <typename C>
DWORD copyOut(const std::basic_string<C>& s, C* buf, DWORD size) {  // GetModuleFileName's truncation rules
    if (size == 0) { SetLastError(ERROR_INSUFFICIENT_BUFFER); return 0; }
    if (s.size() < size) { memcpy(buf, s.c_str(), (s.size() + 1) * sizeof(C)); return static_cast<DWORD>(s.size()); }
    memcpy(buf, s.c_str(), (size - 1) * sizeof(C));
    buf[size - 1] = 0;
    SetLastError(ERROR_INSUFFICIENT_BUFFER);
    return size;
}

std::wstring shadowedName(HMODULE m) {
    wchar_t tmp[1024];
    DWORD n = m ? g_modNameW(m, tmp, 1024) : 0;
    return n && n < 1024 ? unshadow(tmp) : std::wstring();
}

DWORD WINAPI hkModNameW(HMODULE m, LPWSTR buf, DWORD size) {
    std::wstring real = shadowedName(m);
    return real.empty() ? g_modNameW(m, buf, size) : copyOut(real, buf, size);
}

DWORD WINAPI hkModNameA(HMODULE m, LPSTR buf, DWORD size) {
    std::wstring real = shadowedName(m);
    char a[MAX_PATH * 4];
    if (real.empty() || !WideCharToMultiByte(CP_ACP, 0, real.c_str(), -1, a, sizeof(a), nullptr, nullptr))
        return g_modNameA(m, buf, size);
    return copyOut(std::string(a), buf, size);
}

void hookModuleNames() {
    HMODULE kb = GetModuleHandleW(L"kernelbase.dll");
    void* w = kb ? reinterpret_cast<void*>(GetProcAddress(kb, "GetModuleFileNameW")) : nullptr;
    void* a = kb ? reinterpret_cast<void*>(GetProcAddress(kb, "GetModuleFileNameA")) : nullptr;
    void *tw = nullptr, *ta = nullptr;
    if (w && a && MH_CreateHook(w, reinterpret_cast<void*>(&hkModNameW), &tw) == MH_OK &&
        MH_CreateHook(a, reinterpret_cast<void*>(&hkModNameA), &ta) == MH_OK) {
        g_modNameW = reinterpret_cast<ModNameW>(tw);
        g_modNameA = reinterpret_cast<ModNameA>(ta);
        if (MH_EnableHook(w) != MH_OK || MH_EnableHook(a) != MH_OK)
            vhLog("GetModuleFileName: a hook did not enable; plugins may see their copy's path");
        return;
    }
    // Nothing is hooked, so nothing reads g_shadowRoot on another thread.
    vhLog("GetModuleFileName not hooked: plugins load in place and can't be overwritten while the game runs");
    g_shadowRoot.clear();
}

// Copies left by earlier runs (folders still in use by a running game stay).
void sweepShadows() {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((g_shadowRoot + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || d.cFileName[0] == L'.') continue;
        std::wstring dir = g_shadowRoot + L"\\" + d.cFileName;
        WIN32_FIND_DATAW f;
        HANDLE hf = FindFirstFileW((dir + L"\\*").c_str(), &f);
        if (hf != INVALID_HANDLE_VALUE) {
            do DeleteFileW((dir + L"\\" + f.cFileName).c_str());
            while (FindNextFileW(hf, &f));
            FindClose(hf);
        }
        RemoveDirectoryW(dir.c_str());
    } while (FindNextFileW(h, &d));
    FindClose(h);
}

// Does the image at BASE export NAME? Read from its export table: GetProcAddress can't read an image mapped as a
// resource, as selftest maps the ViceHook.dll it checks plugins against.
bool exportsName(uint8_t* base, const char* name) {
    auto& dir = ntOf(base)->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress) return false;
    auto exp = reinterpret_cast<IMAGE_EXPORT_DIRECTORY*>(base + dir.VirtualAddress);
    auto names = reinterpret_cast<DWORD*>(base + exp->AddressOfNames);
    for (DWORD i = 0; i < exp->NumberOfNames; i++)
        if (strcmp(reinterpret_cast<char*>(base + names[i]), name) == 0) return true;
    return false;
}

// For a plugin that didn't load with Windows error 127 (an import not found): the functions the .asi at PATH imports
// from ViceHook.dll (the DLL name in any case) that the image at HOST doesn't export, as "a, b, c" in MISSING. Returns
// how many it imports from ViceHook.dll, or -1 when it can't be read. Mapped as an image resource, nothing in it runs.
// Only its import table is read: a delay-loaded import can't fail the load.
int hookImports(const wchar_t* path, uint8_t* host, char* missing, size_t cap) {
    missing[0] = 0;
    HMODULE h = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!h) return -1;
    // The handle's low bits say how it was mapped (LDR_IS_IMAGEMAPPING): the image starts at handle & ~3.
    auto base = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(h) & ~uintptr_t(3));
    int n = 0;
    size_t len = 0;
    __try {
        auto& dir = ntOf(base)->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        auto d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
        for (; dir.VirtualAddress && d->Name; d++) {
            if (_stricmp(reinterpret_cast<char*>(base + d->Name), "ViceHook.dll") != 0) continue;
            DWORD names = d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk;
            for (auto t = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + names); t->u1.AddressOfData; t++, n++) {
                if (IMAGE_SNAP_BY_ORDINAL64(t->u1.Ordinal)) continue;  // ViceHook exports by name only
                const char* name = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + t->u1.AddressOfData)->Name;
                if (exportsName(host, name)) continue;
                int k = snprintf(missing + len, cap - len, "%s%s", len ? ", " : "", name);
                if (k > 0) len = std::min(len + k, cap - 1);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = -1;
    }
    FreeLibrary(h);
    return n;
}

// A plugin's optional ViceHookOnLoad (main.h), called once LoadLibraryExW returned: outside the loader lock. The first
// load runs on the start thread, which has no fault guard, and on a reload a fault would stop the loading midway, so a
// fault is caught here. Returns 0, or the exception code. What it adds in its last statement belongs to MODULE
// (callbackModule).
DWORD callOnLoad(FARPROC onLoad, HMODULE module) {
    const HMODULE was = t_rowModule;
    DWORD fault = 0;
    t_rowModule = module;
    __try {
        reinterpret_cast<void (*)()>(onLoad)();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        fault = GetExceptionCode();
    }
    t_rowModule = was;
    return fault;
}

// Asked a few times while the game starts, so the key counts whenever it is held before the plugins load (B67).
bool safeLook() {
    return modGuardSafeLook(hookIniPath(), g_safeKey, [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; });
}

// The crash guard's word (src/modguard.h) on a plugin about to be loaded: which one, what it did, how to get it back.
void tellSetAside(const char* name, const std::string& why, ModAside aside) {
    if (aside == ModAside::host) {
        vhLog("plugin %s: %s. It runs the menu or other mods' scripts, so it stays on: look at the mods it runs", name, why.c_str());
        showNotification((std::string(name) + ": " + why + ". It stays on, so look at the mods it runs.").c_str());
        return;
    }
    vhLog("plugin %s is set aside: %s. Not loaded. To turn it back on: ViceMenu's Mods page, or \"mods on %s\" in the console",
          name, why.c_str(), name);
    showNotification((std::string(name) + " is set aside: " + why +
                      ". Turn it back on on the Mods page, or type \"mods on " + name + "\" in the console.").c_str());
}

// ---- The ViceHook mods in VISE's plugins folder. VISE 0.9.8 leaves them out while this ViceHook runs, so they load here.
// Never twice: not one that is in the mods folder too, on or off, under this name or another, nor one that runs already.
// They load from that folder itself, not from a copy: if VISE loads one later, Windows gives it the module that is there.

// Two files with the same bytes
bool sameFile(const std::wstring& a, const std::wstring& b) {
    WIN32_FILE_ATTRIBUTE_DATA da, db;
    if (!GetFileAttributesExW(a.c_str(), GetFileExInfoStandard, &da) || !GetFileAttributesExW(b.c_str(), GetFileExInfoStandard, &db) ||
        da.nFileSizeLow != db.nFileSizeLow || da.nFileSizeHigh != db.nFileSizeHigh)
        return false;
    FILE* fa = _wfsopen(a.c_str(), L"rb", _SH_DENYNO);
    FILE* fb = _wfsopen(b.c_str(), L"rb", _SH_DENYNO);
    bool same = fa && fb;
    std::vector<char> ba(1 << 16), bb(1 << 16);
    while (same) {
        const size_t n = fread(ba.data(), 1, ba.size(), fa);
        same = n == fread(bb.data(), 1, bb.size(), fb) && !memcmp(ba.data(), bb.data(), n) && !ferror(fa) && !ferror(fb);
        if (n < ba.size()) break;
    }
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return same;
}

// The size in memory of the .asi at PATH, whether it is VISE's own kind of plugin, and whether it has ScriptHook VI's
// entry. 0 when it can't be read.
DWORD asiImage(const wchar_t* path, bool* visePlugin, bool* shviPlugin) {
    HMODULE h = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!h) return 0;
    auto base = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(h) & ~uintptr_t(3));
    DWORD size = 0;
    __try {
        *visePlugin = exportsName(base, "vise_plugin_init");
        *shviPlugin = exportsName(base, "shvi_plugin_load");
        size = ntOf(base)->OptionalHeader.SizeOfImage;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        size = 0;
    }
    FreeLibrary(h);
    return size;
}

// The path under which a file with the bytes of the .asi at PATH (IMAGE bytes in memory) runs already, loaded by VISE or
// an ASI loader, or with OURS by this ViceHook. Empty when none does. One of ours that stayed in memory after a reload
// doesn't count: its scripts are gone. Nor does BUT, the module of PATH itself when EngineHook loaded it.
std::wstring runsAs(const std::wstring& path, DWORD image, bool ours, HMODULE but = nullptr) {
    std::vector<HMODULE> mods(4096);
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods.data(), 4096 * sizeof(HMODULE), &need)) need = 0;
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 4096); i++) {
        MODULEINFO mi{};
        wchar_t at[MAX_PATH] = L"";
        if (mods[i] == but || !GetModuleInformation(GetCurrentProcess(), mods[i], &mi, sizeof(mi)) || mi.SizeOfImage != image ||
            !g_modNameW(mods[i], at, MAX_PATH))
            continue;
        const std::wstring from = unshadow(at);
        const bool loaded = std::any_of(g_plugins.begin(), g_plugins.end(), [&](const auto& p) { return p.module == mods[i]; });
        if ((loaded && !ours) || (!loaded && (!from.empty() || keptWhy(mods[i]))) || !sameFile(path, at)) continue;
        return from.empty() ? std::wstring(at) : from;
    }
    return {};
}

// Does the FILE in VISE's plugins folder DIR load here? Only a mod made for ViceHook does. The log says why one doesn't,
// except for files that are VISE's own business.
bool viseModLoads(const std::wstring& dir, const wchar_t* file) {
    const std::wstring path = dir + L"\\" + file;
    const std::string name = utf8(file);
    char missing[1024];
    bool visePlugin = false, shviPlugin = false;
    const DWORD image = asiImage(path.c_str(), &visePlugin, &shviPlugin);
    if (!image || hookImports(path.c_str(), reinterpret_cast<uint8_t*>(g_self), missing, sizeof(missing)) <= 0) return false;
    auto no = [&](const std::string& why) {
        vhLog("plugin %s in VISE's plugins folder not loaded: %s", name.c_str(), why.c_str());
        return false;
    };
    if (visePlugin) return no("it's a VISE plugin, so it's left to VISE. It uses ViceHook too, and VISE 0.9.8 skips those while ViceHook runs");
    HMODULE const there = GetModuleHandleW(path.c_str());
    const bool kept = there && keptWhy(there);
    if (there && !kept) return no("VISE runs it already");
    const std::wstring ours = g_dir + L"\\" + file;
    if (GetFileAttributesW(ours.c_str()) != INVALID_FILE_ATTRIBUTES) return no("the one in the mods folder is used");
    for (const wchar_t* off : {L".off", L".disabled"})
        if (GetFileAttributesW((ours + off).c_str()) != INVALID_FILE_ATTRIBUTES) return no("it's switched off in the mods folder");
    // VISE calls shvi_plugin_load itself, and a module that runs here already doesn't stop it
    if (shviPlugin) return no("it's a ScriptHook VI plugin, so VISE may start it itself. Move it to the mods folder to use it here");
    auto ends = [](const std::wstring& s, const wchar_t* e) {
        const size_t n = wcslen(e);
        return s.size() > n && _wcsicmp(s.c_str() + s.size() - n, e) == 0;
    };
    std::wstring twin;
    WIN32_FIND_DATAW fd;
    if (HANDLE h = FindFirstFileW((g_dir + L"\\*.asi*").c_str(), &fd); h != INVALID_HANDLE_VALUE) {
        do {
            const std::wstring other = fd.cFileName;
            if ((ends(other, L".asi") || ends(other, L".asi.off") || ends(other, L".asi.disabled")) && sameFile(path, g_dir + L"\\" + other)) twin = other;
        } while (twin.empty() && FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!twin.empty()) return no("it's the same file as " + utf8(twin.c_str()) + " in the mods folder");
    if (kept) return true;  // loadPlugins says why it can't load again
    // Loaded by VISE or an ASI loader, or from this folder a moment ago under another name
    if (const std::wstring as = runsAs(path, image, true); !as.empty()) return no("the same file is loaded already, as " + utf8(as.c_str()));
    return true;
}

// The folder VISE loads plugins from: "plugins" beside vise_core.dll, or plugins_dir in the vise.ini there. The key stands
// above every [section], where Windows' ini functions don't find it, or under [vise]. VISE takes only a folder inside its
// own, and it uses none of a file that has a section it doesn't know.
std::wstring visePluginsDir(const std::wstring& root) {
    const std::wstring usual = root + L"\\plugins";
    std::wstring dir = L"plugins";
    bool mine = true;
    std::string text;
    if (FILE* f = _wfsopen((root + L"\\vise.ini").c_str(), L"rb", _SH_DENYNO)) {
        text.resize((256 << 10) + 1);  // VISE takes no bigger file
        text.resize(fread(text.data(), 1, text.size(), f));
        fclose(f);
    }
    if (text.size() > (256 << 10) || text.find('\0') != std::string::npos) return usual;
    if (!text.compare(0, 3, "\xEF\xBB\xBF")) text.erase(0, 3);
    auto trim = [](std::string s) {
        s.erase(0, s.find_first_not_of(" \t\r\n"));
        s.erase(s.find_last_not_of(" \t\r\n") + 1);
        return s;
    };
    for (size_t from = 0, end; from < text.size(); from = end + 1) {
        end = std::min(text.find('\n', from), text.size());
        const std::string s = trim(text.substr(from, end - from));
        if (!s.empty() && s[0] == '[') {
            const std::string head = trim(s.substr(0, s.find_first_of("#;")));
            if (head.size() < 2 || head.back() != ']') return usual;
            const std::string name = trim(head.substr(1, head.size() - 2));
            mine = !_stricmp(name.c_str(), "vise");
            if (!mine && _stricmp(name.c_str(), "luau") && _stricmp(name.c_str(), "dev_bridge") && head != "[tracer]") return usual;
            continue;
        }
        const size_t eq = s.find('=');
        if (!mine || eq == std::string::npos) continue;
        if (_stricmp(trim(s.substr(0, eq)).c_str(), "plugins_dir")) continue;
        std::string v = trim(s.substr(eq + 1));
        if (!v.empty() && v[0] == '"') v = v.substr(1, v.find('"', 1) - 1);
        else v = trim(v.substr(0, v.find_first_of("#;")));
        wchar_t w[512] = L"";
        MultiByteToWideChar(CP_UTF8, 0, v.c_str(), -1, w, 512);
        std::wstring d = w;
        std::replace(d.begin(), d.end(), L'/', L'\\');
        while (!d.empty() && d.back() == L'\\') d.pop_back();
        const bool inside = !d.empty() && d[0] != L'\\' && d.find(L':') == std::wstring::npos &&
                            (L"\\" + d + L"\\").find(L"\\..\\") == std::wstring::npos;
        if (inside) dir = d;
    }
    return root + L"\\" + dir;
}

// VISE's plugins folder, empty without VISE.
std::wstring viseFolder() {
    HMODULE core = GetModuleHandleW(L"vise_core.dll");
    wchar_t at[MAX_PATH] = L"";
    if (!core || !g_modNameW(core, at, MAX_PATH)) return {};
    *wcsrchr(at, L'\\') = 0;
    return visePluginsDir(at);
}

// The path of a module named FILE that VISE runs from its plugins folder or one below it, else empty. One that this
// ViceHook loaded from there doesn't count, also when a reload left it in memory.
std::wstring viseRuns(const wchar_t* file) {
    std::wstring dir = viseFolder();
    if (dir.empty() || !_wcsicmp(dir.c_str(), g_dir.c_str())) return {};
    dir += L'\\';
    std::vector<HMODULE> mods(4096);
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods.data(), 4096 * sizeof(HMODULE), &need)) need = 0;
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 4096); i++) {
        wchar_t at[MAX_PATH] = L"";
        if (!g_modNameW(mods[i], at, MAX_PATH) || _wcsnicmp(at, dir.c_str(), dir.size()) || _wcsicmp(wcsrchr(at, L'\\') + 1, file)) continue;
        if (!keptWhy(mods[i]) && std::none_of(g_plugins.begin(), g_plugins.end(), [&](const auto& p) { return p.module == mods[i]; })) return at;
    }
    return {};
}

// Loads what is in the mods folder, or with VISE the ViceHook mods in VISE's plugins folder, after those of the mods folder.
size_t loadPlugins(const std::wstring* vise = nullptr) {
    const std::wstring& dir = vise ? *vise : g_dir;
    std::vector<PluginEntry> list;
    if (vise) {
        std::lock_guard<std::mutex> lock(g_pluginListLock);
        list = g_pluginList;
    }
    struct Publish {  // whichever way this returns, the list is what was tried
        std::vector<PluginEntry>& list;
        bool vise;
        ~Publish() {
            if (vise) loadreport::write({}, "plugins from VISE's folder");  // what is switched off there is VISE's business
            else loadreport::write(g_dir);
            std::lock_guard<std::mutex> lock(g_pluginListLock);
            g_pluginList.swap(list);
            g_loadedOnce = true;
        }
    } publish{list, vise != nullptr};
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*.asi").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) {
        if (vise) return g_plugins.size();
        vhLog("no .asi plugins in %s (ViceMenu.asi and other plugins go beside ViceHook.dll)", utf8(g_dir).c_str());
        return 0;
    }
    std::wstring copies;  // not for VISE's folder: VISE would load the file beside our copy, and the mod would run twice
    if (!vise && !g_shadowRoot.empty()) {
        copies = g_shadowRoot + L"\\" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++g_generation);
        CreateDirectoryW(g_shadowRoot.c_str(), nullptr);
        CreateDirectoryW(copies.c_str(), nullptr);
    }
    do {
        if (vise && !viseModLoads(dir, fd.cFileName)) continue;
        std::wstring path = dir + L"\\" + fd.cFileName;
        char name[MAX_PATH];
        WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, MAX_PATH, nullptr, nullptr);
        // Under an ASI loader (a PC build) the loader may have loaded the .asi files already: none is loaded twice.
        // ViceHook itself is never one of them: a copy named other than ViceHook.dll stays off (DllMain).
        HMODULE const there = GetModuleHandleW(path.c_str());
        // EngineHook's are taken over further down, after the same checks as any other. One that they leave out stays in
        // memory and isn't started, and the next look at the folder checks it again.
        const bool engines = there && g_engineHook && !vise;
        auto leftInMemory = [&] {
            if (engines) vhLog("plugin %s: EngineHook loaded it before the game, so it is in memory and its DllMain has run. ViceHook doesn't start it", name);
        };
        if (there) {
            if (const char* kept = keptWhy(there)) {  // loaded in place, and kept by a reload
                vhLog("plugin %s needs a game restart to reload: %s, so it stays in memory", name, kept);
                showNotification((std::string(name) + " needs a game restart to reload").c_str());
                const std::string why = std::string("needs a game restart to reload: ") + kept;
                list.push_back({fd.cFileName, VH_PLUGIN_NEEDS, -1, -1, why});
                loadreport::skipped(fd.cFileName, why + ".");
                continue;
            }
        }
        if (there && !engines) {
            vhLog("plugin %s is already loaded (by the layer or an ASI loader): not loaded again", name);
            std::string why;
            if (const ModAside aside = modGuardCheck(fd.cFileName, why); aside == ModAside::aside || aside == ModAside::held) {
                vhLog("plugin %s should stay out (%s), but something else loaded it, so ViceHook can't leave it out", name, why.c_str());
                showNotification((std::string(name) + " is still on: another ASI loader loaded it, so ViceHook can't leave it out. "
                                  "Move it out of that loader's folder to play without it.").c_str());
            }
            loadreport::loaded(fd.cFileName);
            continue;
        }
        // VISE may have started the same file from its own folder, before this ViceHook looked
        bool isVise = false, isShvi = false;
        if (const DWORD image = !vise && viseHere() ? asiImage(path.c_str(), &isVise, &isShvi) : 0) {
            if (const std::wstring as = runsAs(path, image, false, there); !as.empty()) {
                const std::string same = "the same file is loaded already, as " + utf8(as.c_str());
                vhLog("plugin %s not loaded: %s", name, same.c_str());
                leftInMemory();
                loadreport::skipped(fd.cFileName, "is left out: " + same + ".");
                continue;
            }
        }
        // Another version of a mod that VISE runs: both at once would do everything twice
        if (const std::wstring as = vise ? std::wstring() : viseRuns(fd.cFileName); !as.empty()) {
            const std::string other = "VISE runs one with the same name already, " + utf8(as.c_str()) + ". Keep only the one you want";
            vhLog("plugin %s in the mods folder not loaded: %s", name, other.c_str());
            leftInMemory();
            loadreport::skipped(fd.cFileName, "is left out: " + other + ".");
            continue;
        }
        std::string why;
        if (const ModAside aside = modGuardCheck(fd.cFileName, why); aside != ModAside::no) {  // B66
            if (aside == ModAside::held) {  // B67
                vhLog("plugin %s is left out of this start: %s", name, why.c_str());
                leftInMemory();
                list.push_back({fd.cFileName, VH_PLUGIN_HELD, -1, -1, why});
                loadreport::skipped(fd.cFileName, "is left out: " + why + ".");
                continue;
            }
            tellSetAside(name, why, aside);
            if (aside == ModAside::aside) {
                leftInMemory();
                list.push_back({fd.cFileName, VH_PLUGIN_SET_ASIDE, -1, -1, why});
                loadreport::skipped(fd.cFileName, "is set aside: " + why + ". Turn it back on on the Mods page.");
                continue;
            }
        }
        if (const std::string needs = pluginNeeds(dir, fd.cFileName, kHookVersion, g_self); !needs.empty()) {
            vhLog("plugin %s not loaded: it %s", name, needs.c_str());
            leftInMemory();
            showNotification((std::string(name) + " not loaded: it " + needs).c_str());
            list.push_back({fd.cFileName, VH_PLUGIN_NEEDS, -1, -1, loadreport::refused(dir, fd.cFileName, VH_PLUGIN_NEEDS, needs)});
            continue;
        }
        if (!engines && !copies.empty()) {
            std::wstring copy = copies + L"\\" + fd.cFileName;
            if (CopyFileW(path.c_str(), copy.c_str(), FALSE)) path = copy;
        }
        // The mods folder (AddDllDirectory) stays on the search path for DLLs a plugin depends on.
        // No "Entry Point Not Found" box from Windows for a plugin that lacks an import: the log says it below. The box
        // stops the game until it is closed, and a process with no window to show it in waits for good.
        DWORD mode = 0;
        SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, &mode);
        HMODULE m = engines ? there : LoadLibraryExW(path.c_str(), nullptr,
                                                     LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        DWORD err = GetLastError();  // at once: a later call may change it
        SetThreadErrorMode(mode, nullptr);
        if (!m) {
            char missing[1024] = "";
            if (err == ERROR_PROC_NOT_FOUND)
                hookImports(path.c_str(), reinterpret_cast<uint8_t*>(g_self), missing, sizeof(missing));
            if (*missing) {
                vhLog("plugin %s did not load (Windows error 127): it needs %s, which this ViceHook doesn't have (it was "
                      "built for another ViceHook build)", name, missing);
                showNotification((std::string(name) + " did not load: see ViceHook.log").c_str());
            } else {  // any other error, or a 127 for another DLL's import
                vhLog("plugin %s did not load (Windows error %lu)", name, err);
            }
            if (!err) err = ERROR_DLL_INIT_FAILED;
            const std::string known = *missing ? "needs " + std::string(missing) + ", which this ViceHook doesn't have" : "";
            list.push_back({fd.cFileName, err, -1, -1, loadreport::refused(dir, fd.cFileName, err, known)});
            continue;
        }
        MODULEINFO mi{};
        GetModuleInformation(GetCurrentProcess(), m, &mi, sizeof(mi));
        auto lo = reinterpret_cast<uintptr_t>(mi.lpBaseOfDll);
        g_plugins.push_back({m, lo, lo + mi.SizeOfImage, list.size()});
        g_kept.erase(std::remove_if(g_kept.begin(), g_kept.end(), [&](const Kept& k) { return k.module == m; }), g_kept.end());
        list.push_back({fd.cFileName, 0});
        loadreport::loaded(fd.cFileName);
        FARPROC onLoad = GetProcAddress(m, "ViceHookOnLoad");
        vhLog("plugin %s %s%s", name, engines ? "was loaded by EngineHook before the game: ViceHook runs it from here on" : "loaded", onLoad ? ", calling its ViceHookOnLoad" : "");
        DWORD fault = onLoad ? callOnLoad(onLoad, m) : 0;
        if (fault) vhLog("plugin %s: its ViceHookOnLoad faulted (0x%08lX)", name, fault);
        // One host per plugin: VISE's (vise_plugin_init) first, else ScriptHook VI's (shvi_plugin_load). A plugin that
        // exports both (Modmee) would otherwise run twice.
        if (!viseLoad(m, name)) shviLoad(m, name);
        else if (GetProcAddress(m, "shvi_plugin_load"))
            vhLog("plugin %s has ScriptHook VI's entry too: started once, on the VISE host", name);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return g_plugins.size();
}

// With VISE in the process, loads the ViceHook mods in its plugins folder. On the tick thread. Returns how many plugins
// are loaded in all.
size_t loadViseMods() {
    if (!viseHere()) return g_plugins.size();
    if (!GetPrivateProfileIntW(L"plugins", L"vise_folder", 1, hookIniPath().c_str())) {
        vhLog("VISE is here. Its plugins folder is left alone (ViceHook.ini [plugins] vise_folder=0)");
        return g_plugins.size();
    }
    std::vector<HMODULE> mods(1024);
    DWORD need = 0;
    if (!EnumProcessModules(GetCurrentProcess(), mods.data(), 1024 * sizeof(HMODULE), &need)) need = 0;
    for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024); i++) {
        if (!visesHook(mods[i])) continue;  // that one may run them on VISE
        vhLog("VISE's own ViceHook.dll is loaded too, so the ViceHook mods in VISE's plugins folder are left to VISE");
        return g_plugins.size();
    }
    if (!g_viseDir) {
        const std::wstring dir = viseFolder();
        if (dir.empty() || _wcsicmp(dir.c_str(), g_dir.c_str()) == 0) return g_plugins.size();
        AddDllDirectory(dir.c_str());
        modGuardAlso(dir);
        g_viseDir = new std::wstring(dir);
    }
    const std::wstring* dir = g_viseDir;
    const size_t before = g_plugins.size(), after = loadPlugins(dir);
    if (after > before)
        vhLog("%zu ViceHook %s loaded from VISE's plugins folder (%s). To leave that folder alone, set vise_folder=0 under "
              "[plugins] in ViceHook.ini", after - before, after - before == 1 ? "mod" : "mods", utf8(dir->c_str()).c_str());
    return after;
}

// VISE can load after ViceHook, so this looks every 5 seconds until it has seen VISE twice: by then VISE has gone through
// its folder itself. Once per game; a plugin reload loads them again.
bool g_viseSeen, g_viseLoaded;
ULONGLONG g_viseAskedAt;
void viseModsTick() {
    if (g_viseLoaded || !g_loadedOnce) return;
    const ULONGLONG now = GetTickCount64();
    if (now - g_viseAskedAt < 5000) return;
    g_viseAskedAt = now;
    if (!viseHere() || !std::exchange(g_viseSeen, true)) return;
    g_viseLoaded = true;
    loadViseMods();
}

// unloadHandlerRegister: what a plugin wants run before ViceHook unloads it.
struct UnloadHandler {
    HMODULE module;
    void (*fn)();
};
std::vector<UnloadHandler> g_unload;
std::mutex g_unloadLock;

void callUnloadHandler(const UnloadHandler& h) {
    __try {
        h.fn();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("unload handler of module %p faulted (0x%08X)", h.module, GetExceptionCode());
    }
}

// Runs and forgets MODULE's unload handlers, on the tick thread with no script running. nativeCall takes them for a
// script (a stand-in without a fiber, so scriptWait returns at once). No lock is held while they run.
// ViceHook's own native calls on the tick thread outside any script (the map markers' follow and drop): callNative
// takes them for a script, as for an unload handler.
void asScript(void (*fn)()) {
    Script standIn{g_self, nullptr};
    g_current = &standIn;
    fn();
    g_current = nullptr;
}

}  // namespace

void asScriptOf(HMODULE module, void (*fn)(void*), void* arg) {
    Script standIn{module ? module : g_self, nullptr};
    Script* was = g_current;
    g_current = &standIn;
    const double t0 = perfMs();
    fn(arg);
    if (module) pluginTime(module, perfMs() - t0);
    g_current = was;
}

namespace {

void runUnloadHandlers(HMODULE module) {
    auto take = [&] {
        std::lock_guard<std::mutex> lock(g_unloadLock);
        auto mine = std::stable_partition(g_unload.begin(), g_unload.end(),
                                          [&](const UnloadHandler& h) { return h.module != module; });
        std::vector<UnloadHandler> out(mine, g_unload.end());
        g_unload.erase(mine, g_unload.end());
        return out;
    };
    Script standIn{module, nullptr};
    g_current = &standIn;
    for (auto& h : take()) callUnloadHandler(h);
    g_current = nullptr;
    take();  // one registered by a handler: the module is about to go, it is never run
}

// Where the last plugins were that a reload freed, for the crash report
struct Gone { uintptr_t lo, hi; char plugin[96]; };
Gone g_gone[64];
size_t g_goneNext;
std::string goneCrashNote(const void* at) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(at, &mbi, sizeof(mbi)) && mbi.Type == MEM_IMAGE) return {};
    const auto a = reinterpret_cast<uintptr_t>(at);
    for (const Gone& g : g_gone)
        if (a >= g.lo && a < g.hi) return "\nThe plugin " + std::string(g.plugin) + " was at that address until a reload unloaded it. Something still called into it.\n";
    return {};
}

// The plugin NAME was just freed, and had threads of its own (OWN): names it when one of them still runs.
void saidLeftThreads(HMODULE module, const std::string& name, const std::vector<leftthreads::Slot*>& own) {
    MEMORY_BASIC_INFORMATION mbi{};
    const bool gone = !VirtualQuery(module, &mbi, sizeof(mbi)) || mbi.Type != MEM_IMAGE;
    std::string ids;
    const int n = leftthreads::left(own, gone, ids);
    if (!n) return;
    if (!gone) {  // a thread of the C++ library's holds the DLL it started in
        vhLog("plugin %s: its own thread still runs (%s), so its old copy stays in memory. Its DllMain wasn't told. The plugin has "
              "to end it in an unload handler", name.c_str(), ids.c_str());
    } else {
        vhLog("plugin %s: its own thread (%s) was still there after the plugin was gone. ViceHook ends it when it wakes up. The plugin "
              "has to end it itself before a reload", name.c_str(), ids.c_str());
    }
    showNotification((name + " left something running when it was unloaded. " + (gone ? "ViceHook stops it" : "It still runs") +
                      ". Its author should fix this: see ViceHook.log").c_str());
}

// Frees the old plugins, but keeps one that a game thread is still in (stacklook.h): it stays until the game closes, and its
// DllMain isn't told, because the thread may still use what that would free. Their hooks are out already. One loaded in
// place also stays when something else has loaded it too, or it keeps itself in memory.
void freePlugins(uintptr_t myStart) {
    StackLook look;
    if (g_base) look.game = StackLook::codeOf(g_base);
    size_t hooked = 0;
    for (auto& p : g_plugins) hooked += hooksHad(p.module);
    // One with a hook is enough to look for all of them: a detour can call into a plugin that has none itself.
    if (hooked && g_base)
        for (auto& p : g_plugins) look.mods.push_back({p.module, StackLook::codeOf(p.module)});
    look.run(myStart);
    const std::vector<leftthreads::Thread> threads = leftthreads::all();
    for (auto& p : g_plugins) {
        const auto kept = std::find_if(look.mods.begin(), look.mods.end(), [&](const StackLook::Mod& m) { return m.module == p.module; });
        wchar_t at[MAX_PATH] = L"";
        g_modNameW(p.module, at, MAX_PATH);
        std::string name;
        {
            std::lock_guard<std::mutex> lock(g_pluginListLock);
            if (p.entry < g_pluginList.size()) name = utf8(g_pluginList[p.entry].file);
        }
        if (kept == look.mods.end()) {
            const auto own = leftthreads::watch(threads, p.lo, p.hi, name.c_str());
            FreeLibrary(p.module);
            if (!own.empty()) saidLeftThreads(p.module, name, own);
            if (unshadow(at).empty() && GetModuleHandleW(at) == p.module)
                g_kept.push_back({p.module, at, "something still uses it"});
            else viseFreed(p.module);
            Gone& g = g_gone[g_goneNext++ % std::size(g_gone)];
            snprintf(g.plugin, sizeof(g.plugin), "%s", name.c_str()), g.lo = p.lo, g.hi = p.hi;
            continue;
        }
        g_kept.push_back({p.module, at, "a game thread was still in its hook"});
        if (!look.total) continue;  // no list of the threads: the line below says every copy stays
        vhLog("plugin %s: a game thread is still in one of its hooks, so its old copy stays in memory until the game closes. "
              "Its DllMain wasn't told. (thread %lu, +0x%llx, stack %+lld)", name.c_str(), kept->thread,
              static_cast<unsigned long long>(kept->value - reinterpret_cast<uintptr_t>(p.module)),
              kept->slot ? static_cast<long long>(kept->slot - myStart) : 0LL);
    }
    for (const auto& t : threads) CloseHandle(t.handle);
    leftthreads::rest();
    if (!hooked || !g_base) return;
    if (!look.total) vhLog("reload: couldn't list the game's threads, so every old copy stays");
    vhLog("reload: looked at %d of %d threads (%zu plugins had hooks), %zu old copies stay. The game stood still for up to %.1f ms, "
          "the largest stack was %zu KB, %d were cut at %zu KB", look.threads, look.total, hooked, look.mods.size(), look.ms,
          look.largest / 1024, look.cut, StackLook::kMost / 1024);
}

// On the tick thread after the scripts ran, so no script of a plugin is running. A hook of one can be: on another thread,
// or on this one, further up the stack (freePlugins).
// A plugin's own threads have to end in its DllMain (DLL_PROCESS_DETACH). One that doesn't: leftthreads.h.
void reloadPlugins() {
    size_t before = g_plugins.size();
    for (auto& p : g_plugins) runUnloadHandlers(p.module);
    for (auto& p : g_plugins)  // their shutdown functions may call natives, like an unload handler
        asScriptOf(p.module, [](void* m) { viseUnload(static_cast<HMODULE>(m)), shviUnload(static_cast<HMODULE>(m)); }, p.module);
    for (auto& p : g_plugins) {
        {
            std::lock_guard<std::mutex> lock(g_scriptsLock);
            for (auto s : g_scripts) if (s->module == p.module) s->dead = true;
            g_pending.erase(std::remove_if(g_pending.begin(), g_pending.end(), [&](Script* s) {
                if (s->module != p.module) return false;
                delete s;
                return true;
            }), g_pending.end());
        }
        std::lock_guard<std::mutex> lock(g_kbLock);  // for a plugin that forgets to unregister
        g_keyboard.erase(std::remove_if(g_keyboard.begin(), g_keyboard.end(), [&](KeyboardHandler k) {
            auto a = reinterpret_cast<uintptr_t>(k);
            return a >= p.lo && a < p.hi;
        }), g_keyboard.end());
    }
    for (auto& p : g_plugins) eventsDrop(p.module), menuDrop(p.module), hooksDrop(p.module), frameDrop(p.module), textLabelsDrop(p.module), texturesDrop(p.module), inputClaimsDrop(p.module), inputOwnersDrop(p.module), radioDrop(p.module), phoneScreenDrop(p.module), pauseDrop(p.module), animScenesDrop(p.module), gravityDrop(p.module);
    overlayPreloadStop();  // its queue holds the old plugins' textures (one drawn later is decoded then)
    watchersDrop();
    phoneAppsDrop();
    asScript(textCardsDrop);
    asScript(mapRoutesDrop);
    asScript(mapMarkersDrop);
    audioDropAll();
    timecycleVarsDrop();
    asScript(shopItemsDrop);
    asScript(wheelItemsDrop);
    bonePosesDrop();
    camViewDrop();
    heatFieldsDrop();
    weaponStatsDrop();
    itemInfoDrop();
    awardDrop();
    costDrop();
    asScript(picturesDrop);
    asScript(handlingDrop);
    iniSwitchesReload();
    textLabelsReload();
    purgeDead();
    modFilesReread();
    freePlugins(g_tickStart ? g_tickStart : reinterpret_cast<uintptr_t>(_AddressOfReturnAddress()));
    g_plugins.clear();
    if (!g_shadowRoot.empty()) sweepShadows();  // the old copies are free now: reloads don't pile them up in %TEMP%
    vhLog("plugins unloaded (%zu), loading them again", before);
    size_t after = loadPlugins();
    if (g_viseLoaded) after = loadViseMods();
    g_reload = false;  // asked for during the load (a DllMain calling pluginsReload): not again, or it would never end
    char msg[96];
    snprintf(msg, sizeof(msg), "Plugins reloaded: %zu unloaded, %zu loaded", before, after);
    showNotification(msg);
}

// The message on screen when VISE's ViceHook.dll runs and the mods beside this copy didn't start. It is a script on VISE's
// copy, so it comes once the game runs scripts. A toast is up for 4.5 seconds, and VISE's overlay starts 2 seconds after the
// first script at the earliest, with the loading screen still up. So it waits first, or it is over before anyone sees it.
constexpr DWORD kViseToastAfter = 15000;
FARPROC g_viseToast;
FARPROC g_viseWait;
void viseToastMain() {
    static std::atomic<bool> told;  // VISE can start its scripts again, also during the wait
    reinterpret_cast<void (*)(DWORD)>(g_viseWait)(kViseToastAfter);
    if (!told.exchange(true)) callLogLine(g_viseToast, "VISE's ViceHook is running: mods in the mods folder didn't start");
    for (;;) reinterpret_cast<void (*)(DWORD)>(g_viseWait)(60000);  // a script must not return
}
void callScriptRegister(FARPROC scriptRegister) {
    HMODULE pinned;  // VISE's copy keeps calling into this DLL from here on, so it must never be unloaded
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(viseToastMain), &pinned))
        return;
    __try {
        reinterpret_cast<void (*)(HMODULE, void (*)())>(scriptRegister)(g_self, viseToastMain);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// "a.asi, b.asi": the plugins beside this copy, without those that are in the folder HAVE too.
std::string asiBeside(const std::wstring& have = L"") {
    std::string asi;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((g_dir + L"\\*.asi").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return asi;
    do {
        if (have.empty() || GetFileAttributesW((have + L"\\" + fd.cFileName).c_str()) == INVALID_FILE_ATTRIBUTES)
            asi += (asi.empty() ? "" : ", ") + utf8(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return asi;
}

// tellRunningCopy when the first copy is VISE's own. VISE needs that file, so the lines only say where mods go. FIRST: its
// path, ME: this copy's path and build.
void tellVisesCopy(HMODULE first, const std::string& firstPath, const std::string& me) {
    FARPROC logLine = GetProcAddress(first, "logLine");
    auto both = [&](const std::string& line) {
        vhLog("%s", line.c_str());
        callLogLine(logLine, line.c_str());
    };
    both("VISE's ViceHook.dll (" + firstPath + ") loaded first, so " + me + " stays off");
    std::wstring plugins;  // VISE loads mods from the plugins folder beside vise_core.dll
    wchar_t path[MAX_PATH] = L"";
    if (HMODULE core = GetModuleHandleW(L"vise_core.dll"); core && GetModuleFileNameW(core, path, MAX_PATH))
        plugins = std::wstring(path).substr(0, std::wstring(path).find_last_of(L'\\')) + L"\\plugins";
    const std::string asi = asiBeside(plugins);
    if (asi.empty()) return;
    both("Mods in " + utf8(g_dir) + " that didn't start: " + asi + ". To try them on VISE, put them in " +
         (plugins.empty() ? "VISE's plugins folder" : utf8(plugins)));
    if (!GetPrivateProfileIntW(L"ui", L"vise_message", 1, hookIniPath().c_str())) return;
    // Once per start, also with two copies that stay off. The event is this process's own and closes with it.
    const std::wstring once = L"Local\\ViceHook-vise-message-" + std::to_wstring(GetCurrentProcessId());
    if (!CreateEventW(nullptr, TRUE, FALSE, once.c_str()) || GetLastError() == ERROR_ALREADY_EXISTS) return;
    g_viseToast = GetProcAddress(first, "showNotification");
    g_viseWait = GetProcAddress(first, "scriptWait");
    FARPROC reg = GetProcAddress(first, "scriptRegister");
    if (g_viseToast && g_viseWait && reg) callScriptRegister(reg);
}

// An off copy (DllMain) says so in the log of the ViceHook.dll plugins use, if that one is a ViceHook: a module of that
// name without getHookVersion is another program. That one loads only the plugins beside itself, so any beside this
// copy, in another folder, are named in both logs (before 0.9.1 a second copy loaded them). When the first copy is
// older than this one, or another project's build (no getHookBuild), the first is the one to remove.
void tellRunningCopy() {
    HMODULE first = GetModuleHandleW(L"ViceHook.dll");
    if (!first) return;
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(first, path, MAX_PATH);
    FARPROC logLine = GetProcAddress(first, "logLine"), version = GetProcAddress(first, "getHookVersion");
    if (!logLine || !version) {
        vhLog("%s is another program named ViceHook.dll, not ViceHook: plugins can't load under it. Move that file out "
              "of the way%s", utf8(path).c_str(), g_renamed ? ", and rename this one ViceHook.dll" : ", not this one");
        return;
    }
    const uint32_t v = callGetHookVersion(version);
    const bool removeFirst = v < kHookVersion || !GetProcAddress(first, "getHookBuild");
    const std::string firstPath = utf8(path);
    const wchar_t* slash = wcsrchr(path, L'\\');
    const std::wstring usedDir(path, slash ? slash - path : 0);
    const std::string asi = _wcsicmp(usedDir.c_str(), g_dir.c_str()) ? asiBeside() : "";
    GetModuleFileNameW(g_self, path, MAX_PATH);
    char self[MAX_PATH * 3], build[64], line[MAX_PATH * 6 + 512];
    WideCharToMultiByte(CP_UTF8, 0, path, -1, self, sizeof(self), nullptr, nullptr);
    getHookBuild(build, sizeof(build));
    if (visesHook(first)) return tellVisesCopy(first, firstPath, std::string(self) + " (" + build + ")");
    if (removeFirst) {
        // An older Leonida Undead (ZombieMode.asi) needs its own ViceHook.dll, which the installer keeps for it too
        const bool zombie = GetFileAttributesW((usedDir + L"\\ZombieMode.asi").c_str()) != INVALID_FILE_ATTRIBUTES;
        snprintf(line, sizeof(line),
                 "%s (ViceHook %u.%u.%u) loaded first, so plugins use it, and %s (%s) stays off: remove or move the "
                 "first%s%s", firstPath.c_str(), v >> 16, (v >> 8) & 0xFF, v & 0xFF, self, build,
                 g_renamed ? ", and rename the second ViceHook.dll" : ", and the second runs",
                 zombie ? ". But an older Leonida Undead (ZombieMode.asi beside the first) needs that one: update it, "
                          "or remove the second instead"
                        : "");
        vhLog("%s", line);
    } else {
        snprintf(line, sizeof(line), "A second ViceHook (%s, %s) is loaded and stays off: remove it", self, build);
        vhLog("remove this file");
    }
    callLogLine(logLine, line);
    if (asi.empty()) return;
    const std::string lost = removeFirst ? "The plugins beside the second (" + asi + ") load once it runs"
                                         : "ViceHook does not load the plugins beside it (" + asi + "): move them to " +
                                               utf8(usedDir);
    vhLog("%s", lost.c_str());
    callLogLine(logLine, lost.c_str());
}

DWORD WINAPI start(void*) {
    if (g_off) {  // no hooks, input, overlay, console or plugins
        tellRunningCopy();
        return 0;
    }
    savebackup::startSaveBackup(hookIniPath(), vhLog);  // on its own thread; the game does not wait for it
    crashReportStart(g_dir + L"\\ViceHook-crash.txt", crashExtra);
    crashReportExtraAt([](const void* at) { return camViewCrashNote(at) + goneCrashNote(at) + modGuardCrash(at); });
    loadHookKeys();
    loadPadKeys();
    loadDebug();
    safeLook();
    if (!GetPrivateProfileIntW(L"natives", L"file_bytes", 1, hookIniPath().c_str())) {
        g_fileBytes = false;
        vhLog("natives: file_bytes=0: a handler another program patched is not matched on the game file's bytes (ViceHook.ini [natives])");
    }
    if (GetPrivateProfileIntW(L"overlay", L"in_frame", 0, hookIniPath().c_str())) {
        vhLog("overlay: in_frame=1: drawn in the game's own frame once frames are seen, else in its window");
        frameInFrameSetting(true);
        frameHdrNits(static_cast<int>(GetPrivateProfileIntW(L"overlay", L"hdr_nits", 200, hookIniPath().c_str())));
    }
    winmacStart();
    fdsStart();
    if (GetPrivateProfileIntW(L"pipe", L"on", 0, hookIniPath().c_str())) pipeStart(pipeNameSetting(hookIniPath()));
    size_t natives = 0;
    const ULONGLONG waitFrom = GetTickCount64();
    ULONGLONG lookAt = waitFrom + 5000;  // findUnnamedGame's next look
    uint8_t* refused = nullptr;  // logged once
    constexpr ULONGLONG kSayAt[] = {10000, 60000, 300000};  // a layer's first start can convert files for minutes first
    size_t said = 0;
    for (int i = 0;; i++) {
        g_base = findGameImage();
        if (const ULONGLONG now = GetTickCount64(); !g_base && now >= lookAt) {
            const bool say = said < std::size(kSayAt) && now - waitFrom >= kSayAt[said];
            said += say;
            g_base = findUnnamedGame(say);
            lookAt = GetTickCount64() + (now - waitFrom < 120000 ? 1000 : 5000);
        }
        if (g_base) {
            if (!scanNativesOrOff(&natives)) return 0;
            // the game has about 6,800; a layer's exe at most a few chance matches of the handler shape
            if (natives >= kGameNatives || (g_imageRule != kMainRule && g_imageRule != kHandlersRule)) break;
            if (g_imageRule == kMainRule) {
                vhLog("the main module (%ls) has %zu native handlers, so it is not the game: waiting for the layer to map it",
                      g_imageName, natives);
                g_mainNotGame = true;
                lookAt = GetTickCount64() + 5000;
            } else if (std::exchange(refused, g_base) != g_base) {
                vhLog("the image at %p (%ls) has only %zu native handlers now, so it is not taken: still waiting", g_base, g_imageName, natives);
            }
            g_natives.clear();
            g_base = nullptr;
        }
        if (i == 6000) {
            vhLog("no game image (a module naming game_*_master.pdb, a victory-image-* / darner-image-* / larp-image-* / "
                  "cnf-image-* module, a main module of 64 MB or more, or an image with the game's native handlers) after "
                  "10 minutes: ViceHook stays off");
            return 0;
        }
        safeLook();
        Sleep(100);
    }
    if (const wchar_t* ac = antiCheatLoaded()) {
        vhLog("anti-cheat %ls in the process: ViceHook stays off (offline story mode only)", ac);
        return 0;
    }
    g_build = ntOf(g_base)->FileHeader.TimeDateStamp;
    // The unknown-build drill (docs/NEW-BUILD.md): ViceHook.ini [debug] pretend_build=<stamp> takes the game for that
    // build, so every feature tied to a build's layout must switch itself off and say why
    if (const UINT pretend = GetPrivateProfileIntW(L"debug", L"pretend_build", 0, hookIniPath().c_str())) {
        vhLog("debug: the game is taken for build %u, not %u (ViceHook.ini [debug] pretend_build)", pretend, g_build);
        g_build = pretend;
    }
    const BuildInfo* known = knownBuild();
    vhLog("game image at %p (%ls, found by %s), build %u (%s), size 0x%lX", g_base, g_imageName, g_imageRule, g_build,
          known ? known->name : "UNKNOWN build: natives bind by id, may still work", ntOf(g_base)->OptionalHeader.SizeOfImage);
    if (GetPrivateProfileIntW(L"debug", L"detour_drill", 0, hookIniPath().c_str())) {
        const int placed = detourDrill();
        g_natives.clear();
        if (!scanNativesOrOff(&natives)) return 0;
        vhLog("WARNING: TEST DRILL ON (ViceHook.ini [debug] detour_drill=1): %d of 4 game handlers given a far jump by ViceHook itself before the natives are bound. For ViceHook's own tests only: take that line out of ViceHook.ini", placed);
    }
    size_t remapped = known && known->remaps ? applyNativeRemap(known->remap, known->remaps) : 0;
    // larp-more-better sometimes finishes its handlers after the game image is mapped, and then the scan misses a few,
    // the tick's among them (#75): scan again for up to 30 s before giving up
    auto tickNatives = [] { return g_natives.count(kPlayerPedId) && g_natives.count(kGetFrameCount) && g_natives.count(kThisThread); };
    for (int i = 0; !tickNatives() && i < 60; i++) {
        if (!i) vhLog("natives bound: %zu, without PLAYER_PED_ID, GET_FRAME_COUNT or GET_ID_OF_THIS_THREAD: scanning again for up to 30 s", natives);
        Sleep(500);
        g_natives.clear();
        if (!scanNativesOrOff(&natives)) return 0;
        if (known && known->remaps) remapped = applyNativeRemap(known->remap, known->remaps);
    }
    vhLog("natives bound: %zu", natives);
    if (g_nativesThroughDetour) vhLog("natives bound through another program's patch on their first bytes: %zu (matched on the game file's bytes)", g_nativesThroughDetour);
    if (known && known->remaps) vhLog("natives bound by their 1.0.2.1 id: %zu of %zu", remapped, known->remaps);
    patternsResolve(g_base);
    cleanImageRelease();
    indexTable();

    auto ped = g_natives.find(kPlayerPedId), frames = g_natives.find(kGetFrameCount),
         thread = g_natives.find(kThisThread);
    if (ped == g_natives.end() || frames == g_natives.end() || thread == g_natives.end()) {
        vhLog("PLAYER_PED_ID, GET_FRAME_COUNT or GET_ID_OF_THIS_THREAD missing after 30 s: ViceHook stays off");
        return 0;
    }
    g_frameCount = reinterpret_cast<Handler>(frames->second);
    g_thisThread = reinterpret_cast<Handler>(thread->second);
    void* target = ped->second;
    MH_STATUS st = MH_Initialize();
    if (st != MH_OK) { vhLog("MinHook did not start (%s): ViceHook stays off", MH_StatusToString(st)); return 0; }
    // [debug] tick_drill=1 (B53's test): the PLAYER_PED_ID hook is made but left off, as on a runner whose scripts never
    // enter it, so only the fallback tick can start the plugins.
    const bool tickDrill = GetPrivateProfileIntW(L"debug", L"tick_drill", 0, hookIniPath().c_str()) != 0;
    auto* handler = static_cast<uint8_t*>(target);
    const uint8_t* file = cleanImage();
    const char* why = tickHook(handler, file ? file + (handler - g_base) : nullptr, g_base, ntOf(g_base)->OptionalHeader.SizeOfImage,
                               !tickDrill, &st);
    if (st == MH_OK) {
        auto exit = g_natives.find(kThreadExitAsked);
        auto* at = exit == g_natives.end() ? nullptr : static_cast<uint8_t*>(exit->second);
        const char* no = !at ? "it isn't bound" : exitTickHook(at, file ? file + (at - g_base) : nullptr, g_base,
                                                             ntOf(g_base)->OptionalHeader.SizeOfImage, !tickDrill);
        if (no) vhLog("no tick from IS_THREAD_EXIT_REQUESTED (%s): plugins run in the frames with a PLAYER_PED_ID, as in older versions", no);
        else if (!tickDrill) vhLog("tick on IS_THREAD_EXIT_REQUESTED at game+0x%llX too, for the frames without a PLAYER_PED_ID", static_cast<unsigned long long>(at - g_base));
    }
    cleanImageRelease();
    if (tickDrill) vhLog("WARNING: TEST DRILL ON (ViceHook.ini [debug] tick_drill=1): the PLAYER_PED_ID tick is off, so only the fallback tick runs. For ViceHook's own tests only: take that line out of ViceHook.ini");
    if (st != MH_OK) { vhLog("hooking the tick failed (%s): ViceHook stays off", MH_StatusToString(st)); return 0; }
    ped->second = reinterpret_cast<void*>(g_origPlayerPedId);  // plugins' own calls skip the detour
    vhLog("%s PLAYER_PED_ID at game+0x%llX (%s%s)", tickDrill ? "tick hook made but left off (drill) on" : "tick on",
          static_cast<unsigned long long>(handler - g_base),
          why ? "a hook on its first bytes: " : "the lock call inside it, its first bytes left alone", why ? why : "");
    if (HANDLE w = CreateThread(nullptr, 0, tickWatchdog, nullptr, 0, nullptr)) CloseHandle(w);

    addonCarsStart();
    addonPedsStart();
    texturesStart();
    textLabelsStart();
    pauseStart();
    inputStart();
    if (!GetPrivateProfileIntW(L"input", L"pad_holds", 1, hookIniPath().c_str())) {
        padHoldsFree(true);
        vhLog("input: ViceHook.ini [input] pad_holds=0: no plugin can keep pad buttons or sticks from the game");
    }
    if (GetPrivateProfileIntW(L"phone", L"scroll", 1, hookIniPath().c_str())) phoneScrollStart();
    if (GetPrivateProfileIntW(L"debug", L"pause_probe", 0, hookIniPath().c_str())) pauseProbeStart();
    if (GetPrivateProfileIntW(L"debug", L"pad_probe", 0, hookIniPath().c_str())) padProbeStart();
    if (GetPrivateProfileIntW(L"ui", L"hide_cursor", 0, hookIniPath().c_str())) cursorStart();
    if (GetPrivateProfileIntW(L"ui", L"skip_intro", 0, hookIniPath().c_str())) introSkipStart();
    overlayStart();
    consoleStart();
    scriptRegister(g_self, wheelItemsMain);
    wchar_t temp[MAX_PATH];
    if (GetTempPathW(MAX_PATH, temp)) {
        g_shadowRoot = std::wstring(temp) + L"ViceHook";
        hookModuleNames();
        if (!g_shadowRoot.empty()) sweepShadows();
    }
    AddDllDirectory(g_dir.c_str());
    safeLook();
    modGuardSafeKey(g_safeKey ? keyName(g_safeKey) : "");
    if (const std::string search = modGuardStart(g_dir, g_shadowRoot, g_self, g_modNameW); !search.empty()) {
        vhLog("%s", search.c_str());
        for (const std::string& s : modGuardNotices(search)) showNotification(s.c_str());
    }
    if (modGuardSafeMode()) {
        const bool ini = GetPrivateProfileIntW(L"safe", L"mode", 0, hookIniPath().c_str()) != 0;
        const std::string say = std::string("Safe mode: ViceHook loads no plugin and no Lua mod. ") +
                                (ini ? "To leave it, type \"mods safe off\" in the console or set mode=0 under [safe] in ViceHook.ini, "
                                       "then start the game again."
                                     : "Start the game again without the key to leave it.");
        vhLog("%s", say.c_str());
        showNotification(say.c_str());
    }
    modulesStart(g_shadowRoot);
    loadPlugins();
    warnOtherHooks();
    reloadKeyForVise();
    vhLog("ready: console key %s, plugin reload key %s (ViceHook.ini [keys] console_key, reload_key)",
          hookKeyText(VH_KEY_CONSOLE).c_str(), keyText(g_hookKeys[VH_KEY_RELOAD]).c_str());
    return 0;
}

}  // namespace

// A NaN or an infinity stays out of the game. Some calls run every frame, so each one's reason is logged once.
std::mutex g_notFiniteLock;
std::vector<std::string> g_notFinite;  // the calls that logged it
bool finiteFor(const char* what, std::initializer_list<double> v) {
    if (std::all_of(v.begin(), v.end(), [](double d) { return std::isfinite(d); })) return true;
    {
        std::lock_guard<std::mutex> lock(g_notFiniteLock);
        if (std::find(g_notFinite.begin(), g_notFinite.end(), what) != g_notFinite.end()) return false;
        g_notFinite.push_back(what);
    }
    vhLog("%s: a number is NaN or infinite, refused", what);
    return false;
}

bool scriptCanWait() { return GetCurrentThreadId() == g_tickThread && g_current && g_current->fiber; }
HMODULE scriptCaller(void* ret) {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(ret), &m);
    return (!m || m == g_self) && g_current ? g_current->module : m;
}
bool scriptCanCall() { return GetCurrentThreadId() == g_tickThread && g_current; }
bool onScriptThread() { return GetCurrentThreadId() == g_tickThread; }
HMODULE callbackModule() {
    if (t_rowModule) return t_rowModule;
    if (!onScriptThread()) return nullptr;
    return !g_current ? g_keyModule : g_current->inNative ? nullptr : g_current->module;
}
bool scriptsStarted() { return g_scriptsStarted.load(); }

// ---------------------------------------------------------------------------
// Exports
// ---------------------------------------------------------------------------
void requestReload() { g_reload = true; }
bool nativeHooked(uint64_t id) { return id == kPlayerPedId; }
bool tickTarget(const void* p) {
    const auto* at = static_cast<const uint8_t*>(p);
    return at && g_tickTarget && at >= g_tickTarget && at < g_tickTarget + g_tickTargetLen;
}

VH_API void scriptRegister(HMODULE module, void (*main)()) {
    if (!main) return;  // its fiber would run address 0
    std::lock_guard<std::mutex> lock(g_scriptsLock);
    g_pending.push_back(new Script{module, main});
    vhLog("script registered by module %p", module);
}

// Script Hook V's name for a module's second (third, ...) script: scriptRegister already gives each its own fiber, and
// scriptUnregister ends them all.
VH_API void scriptRegisterAdditionalThread(HMODULE module, void (*main)()) { scriptRegister(module, main); }

VH_API void scriptUnregister(HMODULE module) {
    mapRoutesDropFor(module);
    std::lock_guard<std::mutex> lock(g_scriptsLock);
    for (auto s : g_scripts) if (s->module == module) s->dead = true;
    g_pending.erase(std::remove_if(g_pending.begin(), g_pending.end(), [&](Script* s) {
        if (s->module != module) return false;
        delete s;
        return true;
    }), g_pending.end());
}

VH_API void unloadHandlerRegister(HMODULE module, void (*handler)()) {
    if (!handler) return;
    std::lock_guard<std::mutex> lock(g_unloadLock);
    g_unload.push_back({module, handler});
}

void scriptWaitHeld() {
    Script* s = g_current;
    if (!s) return;
    s->held = true;
    scriptWait(0);
    s->held = false;
}

VH_API void scriptWait(DWORD ms) {
    Script* s = g_current;
    if (!s || !s->fiber || currentFiber() != s->fiber) return;  // not inside a script fiber (an unload handler: no fiber)
    s->wakeAt = GetTickCount64() + ms;
    SwitchToFiber(g_tickFiber);
}

namespace {
uint64_t g_args[32];
uint64_t g_ret[16];
int g_argc;
uint64_t g_id;
int g_lastFault;
std::unordered_map<uint64_t, bool> g_warned;
// Issue #9: a native that faults this many plugin calls in a row is not called again this session.
// Each fault is caught, but the game is left mid-call; hundreds of them made the game assert.
constexpr int kFaultCutoff = 3;
std::unordered_map<uint64_t, int> g_faultRun;

void warnOnce(uint64_t id, const char* what) {
    if (g_warned[id]) return;
    g_warned[id] = true;
    vhLog("native 0x%016llX: %s", static_cast<unsigned long long>(id), what);
}

// N51: who called a native that faulted. A Lua host exports the name of the mod it is running (menu/luahost.h). All of
// this runs after a fault only. The guard: another plugin's export could have the same name, and the pointer can be old.
bool runningMod(HMODULE host, char* out, size_t size) {
    __try {
        const auto ask = reinterpret_cast<const char* (*)()>(GetProcAddress(host, "vicehookRunningMod"));
        const char* name = ask ? ask() : nullptr;
        return name && *name && (strncpy_s(out, size, name, _TRUNCATE), true);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
std::string faultCaller(HMODULE module) {  // "MyMod.asi", "mymod in ViceLua.asi", or "" when nobody knows
    wchar_t path[MAX_PATH];
    if (!module || !GetModuleFileNameW(module, path, MAX_PATH)) return {};
    const wchar_t* slash = wcsrchr(path, L'\\');
    const std::string file = utf8(slash ? slash + 1 : path);
    char mod[128];
    return runningMod(module, mod, sizeof(mod)) ? std::string(mod) + " in " + file : file;
}
std::string nativeInBrackets(uint64_t id) {
    const NativeInfo* const info = nativeInfo(id);
    return info && info->name ? std::string(" (") + info->name + ")" : "";
}
std::unordered_map<std::string, bool> g_faultSaid;  // a fault is logged once for each native and mod

// Where the last handler fault was: the instruction, and for an access violation the address read (0) or written (1)
uintptr_t g_faultAt, g_faultData;
int g_faultWrite = -1;
int faultFilter(EXCEPTION_POINTERS* e) {
    const EXCEPTION_RECORD* r = e->ExceptionRecord;
    g_faultAt = reinterpret_cast<uintptr_t>(r->ExceptionAddress);
    const bool av = r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2;
    g_faultWrite = av ? static_cast<int>(r->ExceptionInformation[0]) : -1;
    g_faultData = av ? static_cast<uintptr_t>(r->ExceptionInformation[1]) : 0;
    return EXCEPTION_EXECUTE_HANDLER;
}
int callHandler(void* handler, NativeContext* ctx) {
    __try {
        reinterpret_cast<Handler>(handler)(ctx);
        return 0;
    } __except (faultFilter(GetExceptionInformation())) {
        return static_cast<int>(GetExceptionCode());
    }
}
void nativeFaulted(int code, uint32_t held, HMODULE module) {  // g_id faulted in MODULE's script
    const auto id = static_cast<unsigned long long>(g_id);
    const std::string name = nativeInBrackets(g_id);
    // A handler that faulted after taking the natives' lock left it held: the game's next native would hang
    if (const int n = nativeLockReleaseTo(held))
        vhLog("native 0x%016llX: faulted holding the natives' lock: given back (%d)%s", id, n, name.c_str());
    const std::string by = faultCaller(module);
    if (!g_faultSaid.emplace(std::to_string(g_id) + " " + by, true).second) return;
    char at[64], data[48] = "";
    const uintptr_t base = reinterpret_cast<uintptr_t>(g_base);
    // shortcut: an address 0x10000000 or more past the image's start is shown as it is, not as game+
    if (base && g_faultAt >= base && g_faultAt - base < 0x10000000) snprintf(at, sizeof(at), "game+0x%llX", static_cast<unsigned long long>(g_faultAt - base));
    else snprintf(at, sizeof(at), "%p", reinterpret_cast<void*>(g_faultAt));
    if (g_faultWrite >= 0)
        snprintf(data, sizeof(data), ", %s 0x%llX", g_faultWrite == 1 ? "writing" : g_faultWrite == 8 ? "running" : "reading",
                 static_cast<unsigned long long>(g_faultData));
    vhLog("native 0x%016llX: faulted (0x%08X) at %s%s. %s called it%s. ViceHook caught it, but the game may hang now", id,
          static_cast<unsigned>(code), at, data, by.empty() ? "A script" : by.c_str(), name.c_str());
}
}  // namespace

// The call state is one set of globals for the script thread: another thread (a nativeWatch watcher runs on the game's
// worker threads) must not touch it, or it would change a script's call in progress.
VH_API void nativeInit(uint64_t id) {
    if (GetCurrentThreadId() != g_tickThread) return;
    g_id = id;
    g_argc = 0;
}

VH_API void nativePush64(uint64_t cell) {
    if (GetCurrentThreadId() == g_tickThread && g_argc < 32) g_args[g_argc++] = cell;
}

bool g_answered = false;  // nativeAnswered; the tick thread's
uint64_t* callNative(bool counted) {
    if (GetCurrentThreadId() != g_tickThread) {
        thread_local uint64_t none[16];
        memset(none, 0, sizeof(none));
        static std::atomic<bool> said{false};
        if (!said.exchange(true)) vhLog("a native was called off the script thread (a nativeWatch watcher?): refused");
        return none;
    }
    memset(g_ret, 0, sizeof(g_ret));
    g_lastFault = 0;
    g_answered = false;
    if (!g_current) {
        warnOnce(g_id, "called outside a script fiber: refused");
        return g_ret;
    }
    auto it = g_natives.find(g_id);
    if (it == g_natives.end()) {
        warnOnce(g_id, "not in this game build");
        return g_ret;
    }
    if (g_current->module != g_self) {  // for the crash report: the last natives plugins called, and by which
        const unsigned at = g_lastNativeAt.fetch_add(1) % 16;
        g_lastNatives[at] = {g_id, g_current->module};
    }
    int& run = g_faultRun[g_id];
    if (counted && run >= kFaultCutoff) return g_ret;
    NativeContext ctx{g_args, g_ret, g_argc, 4};
    const uint32_t held = nativeLockHeld();
    Script* const caller = g_current;
    const HMODULE row = t_rowModule;
    caller->inNative++, t_rowModule = nullptr;
    int code = callHandler(it->second, &ctx);  // a fault comes back here too
    caller->inNative--, t_rowModule = row;
    g_answered = !code;
    if (code) {
        nativeFaulted(code, held, caller->module);
        memset(g_ret, 0, sizeof(g_ret));
        g_lastFault = code;
    }
    if (counted && (run = code ? run + 1 : 0) == kFaultCutoff)
        vhLog("native 0x%016llX: faulted %d calls in a row: not called again this session%s",
              static_cast<unsigned long long>(g_id), kFaultCutoff, nativeInBrackets(g_id).c_str());
    return g_ret;
}

VH_API uint64_t* nativeCall() { return callNative(true); }
uint64_t* nativeCallUncounted() { return callNative(false); }

int nativeLastFault() { return g_lastFault; }
bool nativeAnswered() { return g_answered; }

VH_API BOOL nativeExists(uint64_t id) { return g_natives.count(id) ? TRUE : FALSE; }

VH_API void keyboardHandlerRegister(KeyboardHandler handler) {
    std::lock_guard<std::mutex> lock(g_kbLock);
    g_keyboard.push_back(handler);
}

VH_API void keyboardHandlerUnregister(KeyboardHandler handler) {
    std::lock_guard<std::mutex> lock(g_kbLock);
    g_keyboard.erase(std::remove(g_keyboard.begin(), g_keyboard.end(), handler), g_keyboard.end());
}

VH_API int getHookKey(int which) { return which >= 0 && which < VH_KEY_COUNT ? g_hookKeys[which].load() : -1; }

VH_API BOOL setHookKey(int which, int vk) {
    if (!onScriptThread() || which < 0 || which >= VH_KEY_COUNT || !hookKeyUsable(vk)) return FALSE;
    if (vk && g_hookKeys[1 - which] == vk) return FALSE;  // the console and the reload can't share a key
    const std::string was = hookKeyText(which);
    (which == VH_KEY_CONSOLE ? g_consoleKeyAuto : g_reloadKeyAuto) = false;
    g_hookKeys[which] = vk;
    if (vk) g_keyWas[vk] = 1;  // the press that picked it (if it's still down) isn't one for the new job
    const std::wstring key(kHookKeyIni[which], kHookKeyIni[which] + strlen(kHookKeyIni[which]));
    const std::string text = keyIniText(vk);
    const std::wstring wtext(text.begin(), text.end());
    const BOOL saved = WritePrivateProfileStringW(L"keys", key.c_str(), wtext.c_str(), hookIniPath().c_str());
    vhLog("%s: %s -> %s%s", kHookKeyIni[which], was.c_str(), text.c_str(),
          saved ? " (ViceHook.ini)" : " (ViceHook.ini couldn't be written: for this game run only)");
    return TRUE;
}

VH_API int getHookKeyDefault(int which) {
    if (which == VH_KEY_RELOAD) return viseHere() ? 0 : VK_INSERT;  // reloadKeyForVise
    if (which != VH_KEY_CONSOLE) return -1;
    wchar_t ch = 0;
    const int vk = keyLeftOf1(keyboardLayout(), &ch);
    return signKey(vk) ? vk : VK_OEM_3;
}

VH_API BOOL resetHookKeys() {
    if (!onScriptThread()) return FALSE;
    const std::wstring ini = hookIniPath();
    bool saved = true;
    for (const char* name : kHookKeyIni) {
        const std::wstring key(name, name + strlen(name));
        wchar_t had[4] = {};
        GetPrivateProfileStringW(L"keys", key.c_str(), L"\x01", had, 4, ini.c_str());
        if (had[0] != 1 && !WritePrivateProfileStringW(L"keys", key.c_str(), nullptr, ini.c_str())) saved = false;  // takes the line out
    }
    g_consoleKeyAuto = g_reloadKeyAuto = true;
    g_hookKeys[VH_KEY_RELOAD] = getHookKeyDefault(VH_KEY_RELOAD);
    wchar_t ch = 0;
    const int vk = keyLeftOf1(keyboardLayout(), &ch);
    consoleKeyFollow(vk, ch);
    for (const auto& k : g_hookKeys)
        if (k) g_keyWas[k] = 1;  // as setHookKey: a press that is still held isn't one for the new job
    vhLog("console_key and reload_key: back to the defaults, %s and %s%s", hookKeyText(VH_KEY_CONSOLE).c_str(),
          hookKeyText(VH_KEY_RELOAD).c_str(), saved ? "" : " (ViceHook.ini couldn't be written: for this game run only)");
    return TRUE;
}

VH_API int getHookKeyName(int which, char* out, int cap) {
    const std::string s = which >= 0 && which < VH_KEY_COUNT ? hookKeyText(which) : "";
    if (out && cap > 0) snprintf(out, static_cast<size_t>(cap), "%s", s.c_str());
    return static_cast<int>(s.size());
}

VH_API void passHookKeys(int ms) { g_hookKeysPassed = ms > 0 ? GetTickCount64() + std::min(ms, 1000) : 0; }

VH_API void requestPluginReload() {
    vhLog("plugin reload asked for by a plugin");
    requestReload();
}

// The game in front, or in plain view behind another program (nothing of it over the game's picture): pad buttons reach
// keyboard handlers then, keyboard keys only with the game in front (overlay.cpp works it out).
VH_API BOOL gameInView() { return overlayGameInView() ? TRUE : FALSE; }

HKL keyboardLayout() {
    const HKL layout = g_consoleKeyLayout;
    return layout ? layout : GetKeyboardLayout(0);
}

// An Italian keyboard has \ on the key left of 1: it types once the console's line has text. A ` never does, on VK_OEM_3
// (no character kept) or on VK_OEM_8, where a UK keyboard has it.
bool consoleKeyTypes() {
    const int vk = g_hookKeys[VH_KEY_CONSOLE];
    const wchar_t ch = g_consoleKeyChar;
    char typed[32];
    return g_consoleKeyAuto && ch != L'`' && (vk != VK_OEM_3 || ch) && !consoleInput().empty() && keyToText(vk, typed, sizeof(typed)) > 0;
}

std::string hookKeyText(int which) {
    const wchar_t ch = which == VH_KEY_CONSOLE && g_consoleKeyAuto ? g_consoleKeyChar.load() : 0;
    char b[8] = {};
    if (ch > 0x20 && WideCharToMultiByte(CP_UTF8, 0, &ch, 1, b, sizeof(b) - 1, nullptr, nullptr) > 0) return b;
    return keyText(getHookKey(which));
}

VH_API uint32_t getGameVersion() { return g_build; }

const BuildInfo* knownBuild() {
    for (const BuildInfo& b : kBuilds)
        if (b.timestamp == g_build) return &b;
    return nullptr;
}
bool storyLayoutKnown() { return knownBuild() && knownBuild()->story; }

VH_API uint32_t getHookVersion() { return kHookVersion; }
VH_API void logLine(const char* utf8) { vhLog("%s", utf8); }
VH_API void setPerfLog(BOOL on) {
    if (g_perfLog.exchange(on != FALSE) == (on != FALSE)) return;
    vhLog(on ? "perf: on (a plugin asked): the game thread's share and the overlay's repaints, every 10 s"
             : "perf: off (a plugin asked)");
}
VH_API void* getGameBase() { return g_base; }

// A plugin's code faulted (WHAT: where) and was stopped there. On the third fault since it loaded the plugin is
// switched off: its scripts end, and its key handlers, event subscriptions, menu pages and hooks go. The DLL stays
// loaded until the next reload. getPluginInfo then reports VH_PLUGIN_SWITCHED_OFF for it.
std::mutex g_laterLock;
struct LaterFault {
    HMODULE module;
    std::string what;
};
std::vector<LaterFault> g_faultedLater;  // watchers' faults, from the game's worker threads, and those during the first load
void faultLater(HMODULE module, const char* what) {
    std::lock_guard<std::mutex> lock(g_laterLock);
    if (g_faultedLater.size() < 64) g_faultedLater.push_back({module, what});
}
void pluginFaultLater(HMODULE module) { faultLater(module, "a native watcher"); }
void pluginFaultsDrain() {
    if (!g_loadedOnce) return;
    std::vector<LaterFault> m;
    {
        std::lock_guard<std::mutex> lock(g_laterLock);
        m.swap(g_faultedLater);
    }
    for (const LaterFault& f : m) pluginFault(f.module, f.what.c_str());
}

void pluginTime(HMODULE module, double ms) {
    if (!g_loadedOnce) return;
    for (auto& p : g_plugins)
        if (p.module == module) return void(p.frameMs += ms);
}
void keyTime(KeyboardHandler h, double ms) {
    if (!g_loadedOnce) return;
    auto a = reinterpret_cast<uintptr_t>(h);
    for (auto& p : g_plugins)
        if (a >= p.lo && a < p.hi) return void(p.frameMs += ms);
}

// The end of a tick: each plugin's time in it goes into its average; one over 5 ms a tick is named once.
void pluginTimesTick() {
    if (!g_loadedOnce) return;
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_pluginListLock);
    for (auto& p : g_plugins) {
        p.avgMs += (p.frameMs - p.avgMs) / 30;
        if (p.frameMs >= p.maxMs || now - p.maxAt > 2000) p.maxMs = p.frameMs, p.maxAt = now;
        p.frameMs = 0;
        if (p.entry >= g_pluginList.size()) continue;
        g_pluginList[p.entry].avgMs = static_cast<float>(p.avgMs), g_pluginList[p.entry].maxMs = static_cast<float>(p.maxMs);
        if (!p.slowSaid && p.avgMs > 5.0) {
            p.slowSaid = true;
            vhLog("plugin %ls takes %.1f ms a frame (over 5 ms): the game may stutter (console: perf)",
                  g_pluginList[p.entry].file.c_str(), p.avgMs);
        }
    }
}

// The crash report's own lines. It runs as the game dies: no waiting on a lock another thread may hold.
std::string crashExtra() {
    g_logWriter.flushNow();  // the log's last lines, before the game is gone
    modFilesFlush();         // and the plugins' own
    std::string s = "ViceHook: " + std::to_string(kHookVersion >> 16) + "." + std::to_string((kHookVersion >> 8) & 0xFF) +
                    "." + std::to_string(kHookVersion & 0xFF) + "; game build " + std::to_string(g_build) + "\nPlugins loaded:";
    if (g_pluginListLock.try_lock()) {
        for (auto& e : g_pluginList)
            if (e.error == 0 || e.error == VH_PLUGIN_SWITCHED_OFF)
                s += " " + utf8(e.file) + (e.error ? " (switched off)" : "");
        g_pluginListLock.unlock();
    } else {
        s += " (the list was busy)";
    }
    s += "\nThe last natives plugins called, newest last:\n";
    const unsigned end = g_lastNativeAt.load();
    for (unsigned i = end > 16 ? end - 16 : 0; i < end; i++) {
        const LastNative& n = g_lastNatives[i % 16];
        const NativeInfo* info = nativeInfo(n.id);
        wchar_t mod[MAX_PATH] = L"?";
        GetModuleFileNameW(n.module, mod, MAX_PATH);
        const wchar_t* base = wcsrchr(mod, L'\\') ? wcsrchr(mod, L'\\') + 1 : mod;
        char line[256];
        snprintf(line, sizeof(line), "  %016llX %s, from %s\n", static_cast<unsigned long long>(n.id),
                 info && info->name ? info->name : "", utf8(base).c_str());
        s += line;
    }
    return s;
}

std::string pluginTimesText() {  // the console's perf
    std::lock_guard<std::mutex> lock(g_pluginListLock);
    std::string s;
    for (auto& e : g_pluginList) {
        if (e.avgMs < 0) continue;
        char b[160];
        snprintf(b, sizeof(b), "%s%s %.2f ms a frame (most %.2f)", s.empty() ? "" : "\n", utf8(e.file).c_str(), e.avgMs, e.maxMs);
        s += b;
    }
    return s.empty() ? "no plugins loaded" : s;
}

void pluginFault(HMODULE module, const char* what) {
    if (!g_loadedOnce) return faultLater(module, what);
    for (auto& p : g_plugins) {
        if (p.module != module || p.off) continue;
        if (++p.faults < 3) {
            vhLog("plugin %p: %s faulted (%d of 3 before it is switched off)", module, what, p.faults);
            return;
        }
        p.off = true;
        {
            std::lock_guard<std::mutex> lock(g_scriptsLock);
            for (auto s : g_scripts) if (s->module == module) s->dead = true;
        }
        {
            std::lock_guard<std::mutex> lock(g_kbLock);
            g_keyboard.erase(std::remove_if(g_keyboard.begin(), g_keyboard.end(), [&](KeyboardHandler k) {
                auto a = reinterpret_cast<uintptr_t>(k);
                return a >= p.lo && a < p.hi;
            }), g_keyboard.end());
        }
        eventsDrop(module), menuDrop(module), hooksDrop(module), frameDrop(module), textLabelsDrop(module), bonePosesDropFor(module), texturesDrop(module), radioDrop(module), phoneScreenDrop(module), pauseDrop(module), animScenesDrop(module), gravityDrop(module), mapRoutesDropFor(module);
        std::wstring file;
        {
            std::lock_guard<std::mutex> lock(g_pluginListLock);
            if (p.entry < g_pluginList.size()) g_pluginList[p.entry].error = VH_PLUGIN_SWITCHED_OFF, file = g_pluginList[p.entry].file;
        }
        vhLog("plugin %s switched off: it faulted 3 times (the last in %s); reload plugins to try it again", utf8(file).c_str(), what);
        if (modGuardStrikes(file, module, what)) vhLog("plugin %s is set aside: the next start leaves it out", utf8(file).c_str());
        char msg[160];
        snprintf(msg, sizeof(msg), "Plugin %s switched off: it kept crashing (see ViceHook.log)", utf8(file).c_str());
        showNotification(msg);
        return;
    }
}
bool stoodDown() { return g_stoodDown; }

VH_API void* getGameImage(size_t* size) {
    if (size) *size = g_base ? ntOf(g_base)->OptionalHeader.SizeOfImage : 0;
    return g_base;
}

// ---- Guarded memory (memRead, memWrite) ------------------------------------------------------------------------

namespace {
constexpr DWORD kReadable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                            PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
constexpr DWORD kWritable = PAGE_READWRITE | PAGE_WRITECOPY;  // data pages only: code is never written here

// The quick yes for a few pages: all of them are in the working set with one of WANT's protections. VirtualQuery walks
// the rest of the region to size it, 44 us in a 64 MB one; this asks about the pages alone. A guard, no-access, free
// or never touched page is never in the working set, so false only means "ask VirtualQuery". Nothing is remembered
// between calls (another thread can change a page), and no page is touched to find out: that would clear a guard bit,
// and a thread's stack could not grow after it.
bool pagesInSetAre(uintptr_t a, size_t n, DWORD want) {
    constexpr uintptr_t kPage = 4096;
    PSAPI_WORKING_SET_EX_INFORMATION ws[16];
    const uintptr_t first = a / kPage, count = (a + n - 1) / kPage - first + 1;
    if (count > ARRAYSIZE(ws)) return false;
    for (uintptr_t i = 0; i < count; ++i) {
        ws[i].VirtualAddress = reinterpret_cast<void*>((first + i) * kPage);
        ws[i].VirtualAttributes.Flags = 0;
    }
    if (!QueryWorkingSetEx(GetCurrentProcess(), ws, static_cast<DWORD>(count * sizeof(ws[0])))) return false;
    for (uintptr_t i = 0; i < count; ++i) {
        const auto& v = ws[i].VirtualAttributes;
        if (!v.Valid || v.LargePage || !(v.Win32Protection & want)) return false;  // large pages: untested, so the long way
    }
    return true;
}
// Every page of [p, p+n) is committed, not a guard page, and has one of WANT's protections.
bool pagesAre(const void* p, size_t n, DWORD want) {
    auto a = reinterpret_cast<uintptr_t>(p);
    if (!a || n == 0 || n > (64u << 20) || a + n < a) return false;
    if (pagesInSetAre(a, n, want)) return true;
    for (uintptr_t end = a + n; a < end;) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!regionQuery(reinterpret_cast<void*>(a), &mi) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & want))
            return false;
        a = reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
    }
    return true;
}
}  // namespace

bool memReadable(const void* p, size_t n) { return pagesAre(p, n, kReadable); }

bool memCopyGuarded(void* to, const void* from, size_t n) {  // no C++ objects here (__try)
    __try {
        memcpy(to, from, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void memPagesCheck(uintptr_t first, uint8_t* wanted, size_t n, bool quick) {
    constexpr uintptr_t kPage = 4096;
    PSAPI_WORKING_SET_EX_INFORMATION ws[256];
    uintptr_t from = 0, to = 0;  // the region VirtualQuery was asked about last, and its answer
    bool good = false;
    for (size_t i = 0; i < n;) {
        DWORD count = 0;
        for (; i < n && count < ARRAYSIZE(ws); ++i) {
            if (!wanted[i]) continue;
            ws[count].VirtualAddress = reinterpret_cast<void*>(first + i * kPage);
            ws[count++].VirtualAttributes.Flags = 0;
        }
        if (!count) return;
        const bool asked = quick && QueryWorkingSetEx(GetCurrentProcess(), ws, static_cast<DWORD>(count * sizeof(ws[0])));
        for (DWORD k = 0; k < count; ++k) {
            const auto& v = ws[k].VirtualAttributes;
            if (asked && v.Valid && !v.LargePage && (v.Win32Protection & kReadable)) continue;
            const uintptr_t a = reinterpret_cast<uintptr_t>(ws[k].VirtualAddress);
            if (a < from || a >= to) {
                MEMORY_BASIC_INFORMATION mi{};
                const bool known = regionQuery(ws[k].VirtualAddress, &mi) != 0;
                from = known ? reinterpret_cast<uintptr_t>(mi.BaseAddress) : a;
                to = known ? from + mi.RegionSize : a + kPage;
                good = known && mi.State == MEM_COMMIT && !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) && (mi.Protect & kReadable);
            }
            if (!good) wanted[(a - first) / kPage] = 0;
        }
    }
}

VH_API BOOL memRead(const void* address, void* out, size_t size) {
    if (!out || !memReadable(address, size)) return FALSE;
    return memCopyGuarded(out, address, size) ? TRUE : FALSE;
}

VH_API BOOL memWrite(void* address, const void* in, size_t size) {
    if (g_stoodDown || !in || !pagesAre(address, size, kWritable)) return FALSE;
    return memCopyGuarded(address, in, size) ? TRUE : FALSE;
}

VH_API int getNativeCount() { return static_cast<int>(g_natives.size()); }

static int copyOutUtf8(const std::wstring& w, char* out, int cap) {
    char b[1024];
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, b, sizeof(b), nullptr, nullptr);
    if (n <= 0) b[0] = 0;
    if (out && cap > 0) snprintf(out, static_cast<size_t>(cap), "%s", b);
    return static_cast<int>(strlen(b));
}

bool onEngineHook() { return g_engineHook; }

// The layer, from the host exe and the module the game image was found as.
VH_API int getLayerName(char* out, int cap) {
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* base = wcsrchr(exe, L'\\');
    base = base ? base + 1 : exe;
    const wchar_t* layer = L"unknown layer";
    if (_wcsnicmp(base, L"vodka", 5) == 0) layer = L"VODKA";
    else if (_wcsnicmp(base, L"kelvaroq", 8) == 0) layer = L"Kelvaroq";
    else if (_wcsnicmp(base, L"coroq", 5) == 0) layer = L"Coroq";
    else if (_wcsicmp(base, L"cnf.exe") == 0 || _wcsnicmp(g_imageName, L"cnf-image-", 10) == 0) layer = L"CNF";
    else if (_wcsnicmp(base, L"enginehook", 10) == 0) layer = L"EngineHook";
    else if (_wcsnicmp(base, L"larp", 4) == 0 || _wcsnicmp(g_imageName, L"larp-image-", 11) == 0) layer = L"larp";
    else if (_wcsnicmp(g_imageName, L"darner-image-", 13) == 0) layer = L"darner";
    else if (_wcsnicmp(g_imageName, L"victory-image-", 14) == 0) layer = L"VIctory (or a fork)";
    return copyOutUtf8(std::wstring(layer) + L" (" + base + L"; game image " + (g_imageName[0] ? g_imageName : L"not found") + L")",
                       out, cap);
}

VH_API void pluginsReload() { requestReload(); }

VH_API int turnPluginOn(const char* file) { return file ? modGuardTurnOn(file) : 0; }
VH_API int getModAside(const char* id, char* why, int cap) {
    if (why && cap > 0) why[0] = 0;
    wchar_t w[MAX_PATH];
    if (!id || !MultiByteToWideChar(CP_UTF8, 0, id, -1, w, MAX_PATH)) return 0;
    std::string text;
    const ModAside aside = modGuardCheck(w, text, true);
    if (aside != ModAside::aside && aside != ModAside::held) return 0;
    if (why && cap > 0) snprintf(why, cap, "%s", text.c_str());
    return aside == ModAside::aside ? 1 : 2;
}

VH_API int getPluginCount() {
    std::lock_guard<std::mutex> lock(g_pluginListLock);
    return static_cast<int>(g_pluginList.size());
}

VH_API int getPluginInfo(int index, char* name, int cap, uint32_t* error) {
    std::wstring file;
    DWORD err = 0;
    {
        std::lock_guard<std::mutex> lock(g_pluginListLock);
        if (index < 0 || index >= static_cast<int>(g_pluginList.size())) {
            if (name && cap > 0) name[0] = 0;
            if (error) *error = ERROR_NOT_FOUND;
            return -1;
        }
        file = g_pluginList[index].file;
        err = g_pluginList[index].error;
    }
    if (error) *error = err;
    return copyOutUtf8(file, name, cap);
}

VH_API int getPluginNeeds(int index, char* out, int cap) {
    std::string needs;
    {
        std::lock_guard<std::mutex> lock(g_pluginListLock);
        if (index >= 0 && index < static_cast<int>(g_pluginList.size())) needs = g_pluginList[index].needs;
    }
    if (out && cap > 0) {
        const size_t n = std::min(needs.size(), static_cast<size_t>(cap - 1));
        memcpy(out, needs.data(), n), out[n] = 0;
    }
    return static_cast<int>(needs.size());
}

// ---- B33: a plugin's manifest, <name>.manifest.ini beside its .asi:
//   [plugin]
//   min_vicehook = 0.21.0
//   exports = textStyleCreate, layerDraw
//   tools = vicerpf.exe
// A tool is found as ViceHook finds it (vicerpf.exe as the vicerpf mods do), else in the mods folder, beside
// ViceHook.dll or on PATH.
std::string pluginNeeds(const std::wstring& dir, const std::wstring& file, uint32_t hook, HMODULE self) {
    const size_t dot = file.rfind(L'.');
    const std::wstring ini = dir + L"\\" + file.substr(0, dot) + L".manifest.ini";
    if (GetFileAttributesW(ini.c_str()) == INVALID_FILE_ATTRIBUTES) return "";
    auto get = [&](const wchar_t* key) {
        wchar_t w[2048] = L"";
        GetPrivateProfileStringW(L"plugin", key, L"", w, 2048, ini.c_str());
        char u[4096] = "";
        WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof(u), nullptr, nullptr);
        return std::string(u);
    };
    auto list = [](const std::string& s) {
        std::vector<std::string> out;
        for (size_t at = 0; at <= s.size();) {
            size_t end = s.find(',', at);
            if (end == std::string::npos) end = s.size();
            std::string w = s.substr(at, end - at);
            w.erase(0, w.find_first_not_of(" \t"));
            w.erase(w.find_last_not_of(" \t") + 1);
            if (!w.empty()) out.push_back(w);
            at = end + 1;
        }
        return out;
    };
    std::vector<std::string> why;
    if (const std::string min = get(L"min_vicehook"); !min.empty()) {
        unsigned a = 0, b = 0, c = 0;
        if (sscanf_s(min.c_str(), "%u.%u.%u", &a, &b, &c) < 2) why.push_back("has a min_vicehook that isn't a version (" + min + ")");
        else if ((a << 16 | b << 8 | c) > hook) {
            char v[96];
            snprintf(v, sizeof(v), "needs ViceHook %u.%u.%u or newer (this is %u.%u.%u)", a, b, c, hook >> 16, (hook >> 8) & 255, hook & 255);
            why.push_back(v);
        }
    }
    std::vector<std::string> missing;
    for (const std::string& e : list(get(L"exports")))
        if (!GetProcAddress(self, e.c_str())) missing.push_back(e);
    if (!missing.empty()) {
        std::string t = "needs " + std::string(missing.size() > 1 ? "exports" : "the export") + " ";
        for (size_t i = 0; i < missing.size(); i++) t += (i ? ", " : "") + missing[i];
        why.push_back(t + ", which this ViceHook doesn't have");
    }
    for (const std::string& tool : list(get(L"tools"))) {
        std::wstring w(tool.begin(), tool.end());
        bool found = _stricmp(tool.c_str(), "vicerpf.exe") == 0 && !vicerpfExe().empty();
        for (const std::wstring& at : {dir, vhDir()})
            found = found || GetFileAttributesW((at + L"\\" + w).c_str()) != INVALID_FILE_ATTRIBUTES;
        wchar_t buf[MAX_PATH];
        found = found || SearchPathW(nullptr, w.c_str(), nullptr, MAX_PATH, buf, nullptr) != 0;
        if (!found) why.push_back("needs " + tool + ", which isn't here (the mods folder, beside ViceHook.dll or on PATH)");
    }
    std::string out;
    for (size_t i = 0; i < why.size(); i++) out += (i ? "; it " : "") + why[i];
    return out;
}

VH_API float getPluginTime(int index, float* most) {
    std::lock_guard<std::mutex> lock(g_pluginListLock);
    if (index < 0 || index >= static_cast<int>(g_pluginList.size())) return -1;
    if (most) *most = g_pluginList[index].maxMs;
    return g_pluginList[index].avgMs;
}

VH_API int getLogPath(char* out, int cap) { return copyOutUtf8(g_dir + L"\\ViceHook.log", out, cap); }
VH_API int getGameBuildName(char* out, int cap) {
    const BuildInfo* b = knownBuild();
    return copyOutUtf8(b ? std::wstring(b->name, b->name + strlen(b->name)) : std::wstring(), out, cap);
}
VH_API bool gameStoryKnown() { return storyLayoutKnown(); }
VH_API int getHookFeature(const char* name) {
    if (!name || !*name || !GetProcAddress(g_self, name)) return -1;
    if (g_off || g_stoodDown) return 0;
    auto found = [](std::initializer_list<EnginePattern> ps) { return patternNeed(ps).empty(); };
    // The exports that need more than the export: an engine function found by pattern, or the story programs' layout.
    static const char* const kSpawn[] = {"spawnObject", "spawnVehicle", "spawnPed", "giveWeapon"};
    static const char* const kStory[] = {"addStoryCash", "flowRun", "getFlowState", "setFlowRunning", "getFlowActiveNodes"};
    for (const char* s : kSpawn)  // and the task layout of a known build
        if (!strcmp(name, s)) return knownBuild() && found({P_PIN, P_UNPIN});
    if (!strncmp(name, "pauseRow", 8)) return pauseRowsWork();
    if (!strncmp(name, "alert", 5)) return alertPagesWork();
    if (!strncmp(name, "settingsSection", 15)) return found({P_SETTINGS_TABS, P_SETTINGS_ADD_TAB});
    if (!strncmp(name, "gravity", 7)) return gravityWorks();
    if (!strncmp(name, "animScene", 9)) return found({P_PIN, P_UNPIN, P_SCENE_METHODS});
    if (!strncmp(name, "settingsRow", 11))
        return found({P_SETTINGS_TABS, P_SETTINGS_ADD_TAB, P_SETTINGS_ROWS_BUILD, P_SETTINGS_GROUP, P_SETTINGS_ROW_ADD, P_SETTINGS_GROUP_SHOWN,
                      P_SETTINGS_ROWS_COUNT, P_SETTINGS_ROWS_NOTIFY});
    const bool tile = !strcmp(name, "phoneAppAdd") || !strcmp(name, "phoneAppBadge");
    if (tile && phoneTilesOff()) return 0;
    if (tile) return storyLayoutKnown() && found({P_NEWOBJ, P_YOUNG_SPACE});
    if (!strcmp(name, "phoneCall")) return storyLayoutKnown() && found({P_OLD_SPACE, P_YOUNG_SPACE});
    if (!strncmp(name, "audio", 5)) return audioReady();  // Windows' sound, not the game's
    if (!strcmp(name, "giveItem")) return knownBuild() && found({P_PIN, P_UNPIN});
    if (!strcmp(name, "holdPauseSave") || !strcmp(name, "pauseSavesRefused")) return found({P_PAUSE_SAVE});
    if (!strcmp(name, "outfitApply")) return found({P_OUTFIT_REQUEST});
    if (!strcmp(name, "textLabelSet") && textLabelsOff()) return 0;
    if (!strncmp(name, "textLabel", 9)) return found({P_TEXT_LOOKUP, P_TEXT_OF_LABEL});
    if (!strcmp(name, "spawnPedOutfit")) return knownBuild() && found({P_PIN, P_UNPIN, P_OUTFIT_REQUEST});
    if (!strcmp(name, "moneyGet")) return knownBuild() != nullptr;
    if (!strcmp(name, "timecycleVarGet")) return found({P_TC_VARS, P_TC_MANAGER});
    if (!strcmp(name, "timecycleVarSet")) return found({P_TC_VARS, P_TC_MANAGER, P_TC_PUSH});
    if (!strcmp(name, "itemCount")) return knownBuild() != nullptr;
    if (!strcmp(name, "takeItem"))
        return knownBuild() && storyLayoutKnown() && found({P_LOCAL_INVENTORY, P_ITEM_DEFINITION, P_INVENTORY_FOR_EACH, P_INVENTORY_READY, P_NO_TRANSACTION,
                                                            P_NEWOBJ, P_NEW_ARRAY, P_YOUNG_SPACE});
    if (!strcmp(name, "wardrobeItems")) return knownBuild() && found({P_LOCAL_INVENTORY});
    if (!strcmp(name, "shopItems")) return found({P_SHOP_CATALOG, P_CATALOG_READY, P_ITEM_INFO_MGR});
    if (!strncmp(name, "shopItem", 8)) return found({P_SHOP_CATALOG, P_CATALOG_READY, P_ITEM_INFO_MGR}) && shopCapacityKnown();
    if (!strcmp(name, "vehiclePedal")) return found({P_VEH_CONTROL, P_PEDAL_WRITE});
    if (!strcmp(name, "itemInfoAdd")) return found({P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR, P_CATALOG_READY, P_ITEM_CAPACITY});
    if (!strcmp(name, "itemInfoRemove") || !strcmp(name, "itemInfoHas")) return found({P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR});
    if (!strcmp(name, "awardAdd")) return found({P_AWARD_LOOKUP, P_AWARD_MGR, P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR, P_CATALOG_READY, P_AWARD_CAPACITY});
    if (!strcmp(name, "awardRemove") || !strcmp(name, "awardHas")) return found({P_AWARD_LOOKUP, P_AWARD_MGR, P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR});
    if (!strcmp(name, "itemPriceAdd")) return found({P_COST_LOOKUP, P_COST_MGR, P_ITEM_INFO_MGR, P_CATALOG_READY, P_COST_CAPACITY});
    if (!strcmp(name, "itemPriceRemove") || !strcmp(name, "itemPriceHas")) return found({P_COST_LOOKUP, P_COST_MGR});
    if (!strcmp(name, "pedSpeech")) {
        SpeechCalls c{};
        return found({P_ENTITY_REF, P_SPEECH_NATIVE, P_SPEECH_TIMES}) && speechCalls(&c) && !speechOff();
    }
    if (!strncmp(name, "pedAmmo", 7)) return found({P_ENTITY_REF, P_AMMO_POOL, P_AMMO_VT});
    if (!strncmp(name, "weaponStat", 10)) return found({P_ITEM_DEF_BY_HASH, P_WSTAT_SPREAD, P_WSTAT_RMAX, P_WSTAT_RERR, P_WSTAT_RREC});
    if (!strncmp(name, "cameraViewMode", 14)) return found({P_CAM_SWITCH, P_CAM_SITE});
    if (!strcmp(name, "raycast")) return nativeExists(0x5CE1AA79C886F927ull) && nativeExists(0xAEF704E212175383ull);
    if (!strcmp(name, "worldToScreen")) return nativeExists(0x3374F13934AF2850ull);
    if (!strncmp(name, "pedBone", 7)) return found({P_ENTITY_REF, P_SKELETON, P_POSE_PASS, P_POSE_LOCAL});
    if (!strcmp(name, "pedWorn")) return found({P_ENTITY_REF, P_METAPED});
    if (!strcmp(name, "pedWornRemove")) return found({P_ENTITY_REF, P_METAPED, P_METAPED_REMOVE_ITEM});
    if (!strcmp(name, "pedWornRemoveCategories")) return found({P_ENTITY_REF, P_METAPED, P_METAPED_REMOVE});
    if (!strcmp(name, "pedWornKeys")) return found({P_ENTITY_REF, P_METAPED, P_ITEM_KEY});
    if (!strcmp(name, "pedWornEquip")) return found({P_ENTITY_REF, P_METAPED, P_ASSET_RESIDENT, P_ASSET_REQUEST});
    if (!strcmp(name, "pedBody")) return found({P_ENTITY_REF, P_ECS_ENTITY, P_COMP_BY_TYPE, P_COMP_TYPE_A, P_COMP_TYPE_B});
    if (!strcmp(name, "pedBodySet")) return found({P_ENTITY_REF, P_ECS_ENTITY, P_COMP_BY_TYPE, P_COMP_TYPE_A, P_COMP_TYPE_B, P_PARAM_SET});
    if (!strncmp(name, "mapSprite", 9) || !strcmp(name, "pictureDictionaryLoad")) return found({P_TXD_IMAGE, P_UI_STORE_IMAGE, P_SPRITE_RECORD});
    if (!strncmp(name, "uiPicture", 9)) return found({P_TXD_IMAGE, P_UI_STORE_IMAGE, P_SPRITE_RECORD});
    if (!strncmp(name, "vehiclePlate", 12)) return moduleOpen(MODULE_PLATES) && found({P_PLATE_SETUP, P_VEHICLE_POOL, P_ENTITY_HANDLE});
    if (!strncmp(name, "radioStation", 12)) return found({P_RADIO_MANAGER, P_RADIO_BUILD, P_RADIO_EMITTER});
    if (!strcmp(name, "itemAwardGrant")) return knownBuild() && found({P_NEWOBJ, P_NEW_ARRAY, P_YOUNG_SPACE, P_NO_TRANSACTION});
    if (!strncmp(name, "hudObjective", 12)) return found({P_OBJECTIVE_SET, P_OBJECTIVE_CLEAR});
    if (!strncmp(name, "hudSubtitle", 11)) return found({P_SUBTITLE_ADD, P_SUBTITLE_REMOVE, P_SUBTITLE_DATA});
    if (!strcmp(name, "hudNotice")) return found({P_OBJECTIVE_SET, P_OBJECTIVE_CLEAR, P_HINT_BUILDER, P_TIP_CTOR, P_TOAST_CTOR});
    if (!strncmp(name, "hudTextCard", 11)) return found({P_OBJECTIVE_SET, P_OBJECTIVE_CLEAR, P_HINT_BUILDER, P_CARD_CTOR});
    if (!strcmp(name, "hudPrompt")) return found({P_OBJECTIVE_SET, P_OBJECTIVE_CLEAR, P_PROMPT_LOOKUP, P_PROMPT_SET_TEXT});
    if (!strcmp(name, "mapMarkerInfo")) return found({P_BLIP_POOL});
    if (!strcmp(name, "mapMarkerScale")) return knownBuild() && found({P_BLIP_POOL});
    if (!strncmp(name, "mapRoute", 8)) return mapRoutesKnown();
    if (!strcmp(name, "hudHint")) return found({P_OBJECTIVE_SET, P_OBJECTIVE_CLEAR, P_HINT_BUILDER});
    if (!strcmp(name, "worldGetAll")) return found({P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL, P_ENTITY_HANDLE, P_PICKUP_RESOLVE});
    if (!strcmp(name, "worldGetNear")) return found({P_PED_POOL, P_VEHICLE_POOL, P_OBJECT_POOL, P_ENTITY_HANDLE});
    if (!strcmp(name, "moneyAdd")) return knownBuild() && found({P_PAY_CREDIT, P_PAY_OUT, P_NO_TRANSACTION, P_LOCAL_INVENTORY});
    for (const char* s : kStory)
        if (!strcmp(name, s)) return storyLayoutKnown() && found({P_SCRIPT_CALL, P_YOUNG_SPACE, P_OLD_SPACE});
    return 1;
}
VH_API int getHookBuild(char* out, int cap) {
    char b[128];
    snprintf(b, sizeof(b), "%d.%d.%d %s %s", kHookVersion >> 16, (kHookVersion >> 8) & 0xFF, kHookVersion & 0xFF,
             VH_RELEASE ? "release" : "dev", VH_COMMIT);
    return copyOutUtf8(std::wstring(b, b + strlen(b)), out, cap);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, void* exiting) {
    // unloaded: the game must not call into a DLL that is gone. This never waits for the start thread: that would hang here,
    // under the loader lock.
    if (reason == DLL_PROCESS_DETACH && !exiting) tickCallUndo(), tickCallUndo(kTickExit);
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    g_self = inst;
    DisableThreadLibraryCalls(inst);
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(inst, path, MAX_PATH);
    g_dir = path;
    g_dir.resize(g_dir.find_last_of(L"\\/"));
    // Two ViceHooks in one process: plugins bind by file name, to the first module loaded as ViceHook.dll (the one
    // GetModuleHandleW finds). Any other copy, renamed or a second ViceHook.dll, is never the one they use: it stays
    // off and starts nothing. Decided before a log is opened, as "w" would empty the running copy's ViceHook.log.
    // Every documented layout loads ViceHook as ViceHook.dll (a layer's mods folder; on a PC build the exe's folder,
    // through ViceMenu.asi's import: docs/NEW-BUILD.md), so the name rule can't turn off the only copy there. A copy
    // loaded as an .asi would serve no plugin either: they import ViceHook.dll.
    std::wstring name = path + g_dir.size() + 1, log = g_dir + L"\\ViceHook.log";
    HMODULE first = GetModuleHandleW(L"ViceHook.dll");
    g_renamed = _wcsicmp(name.c_str(), L"ViceHook.dll") != 0;
    g_off = g_renamed || (first && first != inst);
    if (g_off) {  // its own log, <name>.log, but never a ViceHook.log: that may be the running copy's
        std::wstring stem = name.substr(0, name.rfind(L'.'));
        log = g_dir + L"\\" + (_wcsicmp(stem.c_str(), L"ViceHook") ? stem : name) + L".log";
    }
    g_log = _wfsopen(log.c_str(), L"w", _SH_DENYNO);  // readable while the game runs
    if (g_log) g_logWriter.start(g_log);
    vhLog("ViceHook %d.%d.%d (%s %s) in %s", kHookVersion >> 16, (kHookVersion >> 8) & 0xFF, kHookVersion & 0xFF,
          VH_RELEASE ? "release" : "dev", VH_COMMIT, utf8(g_dir).c_str());
    if (g_off) {
        wchar_t used[MAX_PATH] = L"none loaded yet";
        if (first) GetModuleFileNameW(first, used, MAX_PATH);
        vhLog("this copy (%s) stays off: plugins use only the first ViceHook loaded as ViceHook.dll (%s)",
              utf8(name).c_str(), utf8(used).c_str());
        if (!first) vhLog("remove this file, or rename it ViceHook.dll if it is your only ViceHook");  // else: start()
    }
    if (!g_off) savebackup::applySavedRestore(g_dir, vhLog);  // before the runner can read a save
    if (HANDLE t = CreateThread(nullptr, 0, start, nullptr, 0, nullptr)) CloseHandle(t);
    return TRUE;
}
