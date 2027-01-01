// unnamedtest: ViceHook.dll finds the game when neither a module's name nor a PDB name tells it (src/core.cpp,
// findUnnamedGame). This program is 64 MB, like a layer's own exe, and plays the layer: it starts itself once per case,
// each with a copy of ViceHook.dll in a folder of its own, puts images with 1,100 made-up native handlers into memory,
// in the module list or not, and reads ViceHook.log.
// Usage: unnamedtest <ViceHook.dll> <bigmodule.dll> [an exe to map by hand, like the game's]
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

static char g_big[64 << 20];

constexpr uint32_t kSize = 64u << 20, kText = 0x1000, kTextSize = 0x20000, kData = 0x30000, kFuncs = 0x40000, kRelocs = 0x50000;
constexpr uint32_t kStep = 0x40, kPointers = 64;
constexpr int kAll = 1100;

std::wstring g_dir, g_dll, g_module, g_game;
HMODULE g_hook;
int g_fail;
void check(const char* what, bool ok) {
    printf("  %s %s\n", ok ? "pass" : "FAIL", what);
    g_fail += !ok;
}

std::string logText() {
    std::ifstream f(g_dir + L"\\ViceHook.log");
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
bool logHas(const std::string& text) { return logText().find(text) != std::string::npos; }
bool waitLog(const std::string& text, int seconds) {
    for (int i = 0; i < seconds * 10; i++, Sleep(100))
        if (logHas(text)) return true;
    return false;
}
bool taken() { return logHas("game image at "); }
std::string at(const void* base) {
    char s[40];
    sprintf_s(s, "%p", base);
    return s;
}
bool foundAs(const void* base, const char* name, const char* rule, int seconds) {
    return waitLog("game image at " + at(base) + " (" + name + ", found by " + rule + ")", seconds);
}
constexpr char kNotListed[] = "(not in the module list)", kRule[] = "its native handlers";

void startHook() {
    const std::wstring to = g_dir + L"\\ViceHook.dll";
    CopyFileW(g_dll.c_str(), to.c_str(), FALSE);
    g_hook = LoadLibraryExW(to.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    check("ViceHook.dll loads", g_hook != nullptr);
}

// The first N handlers and their rows in the function table. The table has its full size from the start.
void writeHandlers(uint8_t* base, int n) {
    for (int i = 0; i < n; i++) {
        uint8_t f[0x20] = {0x83, 0x79, 0x10, 0x00, 0x78, 0x02, 0xC3, 0x90, 0x48, 0xB8};  // cmp, js +2, ret, nop, mov rax, id
        const uint64_t id = 0x5A5A000000000000ull + i;
        memcpy(f + 10, &id, 8), f[18] = 0xC3;
        const uint32_t rva = kText + i * kStep;
        memcpy(base + rva, f, sizeof(f));
        const RUNTIME_FUNCTION row{rva, rva + kStep, {kData + 0x1000}};
        memcpy(base + kFuncs + i * sizeof(row), &row, sizeof(row));
    }
}
// Its addresses, as if the image were at TO
void writeAddresses(uint8_t* base, const uint8_t* to) {
    for (uint32_t i = 0; i < kPointers; i++) {
        const uint64_t p = reinterpret_cast<uintptr_t>(to) + kText + i * kStep;
        memcpy(base + kData + i * 0x1000 / 8, &p, 8);
    }
}
void writeHeaders(uint8_t* base) {
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    dos->e_lfanew = 0x80;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + 0x80);
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->FileHeader.NumberOfSections = 4;
    nt->FileHeader.TimeDateStamp = 12345;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(nt->OptionalHeader);
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = kSize;
    nt->OptionalHeader.NumberOfRvaAndSizes = 16;
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION] = {kFuncs, kAll * sizeof(RUNTIME_FUNCTION)};
    // one block per pointer: a block of the real table covers a page, this one only has to be read the same way
    nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC] = {kRelocs, kPointers * 12};
    for (uint32_t i = 0; i < kPointers; i++) {
        const uint32_t rva = kData + i * 0x1000 / 8;
        const IMAGE_BASE_RELOCATION block{rva & ~0xFFFu, 12};
        const WORD entry[2] = {WORD(IMAGE_REL_BASED_DIR64 << 12 | (rva & 0xFFF)), 0};
        memcpy(base + kRelocs + i * 12, &block, 8), memcpy(base + kRelocs + i * 12 + 8, entry, 4);
    }
    auto sec = IMAGE_FIRST_SECTION(nt);
    const struct { const char* name; uint32_t rva, size; DWORD flags; } parts[] = {
        {".text", kText, kTextSize, IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ}, {".rdata", kData, 0xF000, IMAGE_SCN_MEM_READ},
        {".pdata", kFuncs, 0xF000, IMAGE_SCN_MEM_READ}, {".reloc", kRelocs, 0x1000, IMAGE_SCN_MEM_READ}};
    for (int i = 0; i < 4; i++) {
        memcpy(sec[i].Name, parts[i].name, strlen(parts[i].name));
        sec[i].VirtualAddress = parts[i].rva, sec[i].Misc.VirtualSize = parts[i].size, sec[i].Characteristics = parts[i].flags;
    }
    nt->Signature = IMAGE_NT_SIGNATURE, dos->e_magic = IMAGE_DOS_SIGNATURE;
}
uint8_t* reserve() {
    auto base = static_cast<uint8_t*>(VirtualAlloc(nullptr, kSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!base) check("64 MB for an image", false), exit(1);
    return base;
}
void protectText(uint8_t* base, DWORD protect) {
    DWORD old;
    VirtualProtect(base + kText, kTextSize, protect, &old);
}
// 64 MB right behind a view of the game's file as plain data, which is smaller than the size in its header
uint8_t* behindView() {
    constexpr uint32_t kFile = 40u << 20;
    HANDLE m = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, kFile, nullptr);
    auto room = static_cast<uint8_t*>(VirtualAlloc(nullptr, kFile + kSize, MEM_RESERVE, PAGE_NOACCESS));
    VirtualFree(room, 0, MEM_RELEASE);
    auto view = static_cast<uint8_t*>(MapViewOfFileEx(m, FILE_MAP_WRITE, 0, 0, 0, room));
    auto base = static_cast<uint8_t*>(VirtualAlloc(room + kFile, kSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    const bool ok = view && base == view + kFile;
    check("memory right behind a view of the file", ok);
    if (!ok) exit(1);
    writeHeaders(view);
    return base;
}
uint8_t* image(DWORD protect, int n = kAll) {
    uint8_t* base = reserve();
    writeHandlers(base, n), writeAddresses(base, base), protectText(base, protect), writeHeaders(base);
    return base;
}
void tellWindows(uint8_t* base) {  // as a layer has to, for the game's own exceptions
    RtlAddFunctionTable(reinterpret_cast<RUNTIME_FUNCTION*>(base + kFuncs), kAll, reinterpret_cast<DWORD64>(base));
}

// ---- the cases ----
void mapped() {
    uint8_t* base = image(PAGE_EXECUTE_READ);
    void* guard = VirtualAlloc(nullptr, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE | PAGE_GUARD);
    void* none = VirtualAlloc(nullptr, 0x10000, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
    startHook();
    Sleep(4000);
    check("the module list has its time first: nothing taken after 4 s", !taken());
    check("an image in no module list is found", foundAs(base, kNotListed, kRule, 15));
    check("all its handlers are bound", waitLog("natives bound: 1100", 5));
    MEMORY_BASIC_INFORMATION mi{};
    VirtualQuery(guard, &mi, sizeof(mi));
    check("a guard page elsewhere still has its guard", none && (mi.Protect & PAGE_GUARD));
}
void late() {
    startHook();
    Sleep(4000);
    uint8_t* base = reserve();
    writeAddresses(base, base), writeHeaders(base);
    Sleep(3000);
    check("headers without code aren't taken", !taken());
    writeHandlers(base, 1000), protectText(base, PAGE_EXECUTE_READWRITE);
    for (int n = 1000; n < kAll; n += 5, Sleep(200)) writeHandlers(base, n);  // 4 s
    check("code that is still being written isn't taken", !taken());
    writeHandlers(base, kAll);
    check("it is taken once it is whole", foundAs(base, kNotListed, kRule, 10) && waitLog("natives bound: 1100", 5));
}
// Every part its own allocation, as with VirtualAlloc2's placeholders, and no function table given to Windows
void pieces() {
    auto base = static_cast<uint8_t*>(VirtualAlloc(nullptr, kSize, MEM_RESERVE, PAGE_NOACCESS));
    VirtualFree(base, 0, MEM_RELEASE);
    bool all = true;
    for (uint32_t from : {0u, kData, kFuncs, kRelocs, 0x60000u}) {
        const uint32_t to = from == 0 ? kData : from == kData ? kFuncs : from == kFuncs ? kRelocs : from == kRelocs ? 0x60000 : kSize;
        all = all && VirtualAlloc(base + from, to - from, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) == base + from;
    }
    check("five allocations side by side", all);
    if (!all) return;
    writeHandlers(base, kAll), writeAddresses(base, base), protectText(base, PAGE_EXECUTE_READ), writeHeaders(base);
    startHook();
    check("an image of several allocations is found", foundAs(base, kNotListed, kRule, 15));
}
void rawview() {
    uint8_t* base = behindView();
    writeHandlers(base, kAll), writeAddresses(base, base), protectText(base, PAGE_EXECUTE_READ), writeHeaders(base);
    startHook();
    check("the image right behind the file's view is found", foundAs(base, kNotListed, kRule, 15));
}
// The layer wiped the header: not found, and the log says where the code is
void headless() {
    uint8_t* base = behindView();
    DWORD old;
    writeHandlers(base, kAll);
    VirtualProtect(base + kText, 32 << 20, PAGE_EXECUTE_READ, &old);
    tellWindows(base);
    startHook();
    check("the log says where code without a header is, and the image Windows knows there",
          waitLog("is 32 MB at " + at(base + kText) + ", without a header ViceHook can read; Windows has functions there for an image at " + at(base), 15));
    check("it isn't taken", !taken());
}
void unmoved() {
    uint8_t* base = reserve();
    writeHandlers(base, kAll), writeAddresses(base, reinterpret_cast<uint8_t*>(0x140000000)), protectText(base, PAGE_EXECUTE_READ), writeHeaders(base);
    startHook();
    check("the log says its addresses aren't moved", waitLog("its addresses aren't moved to where it is", 15) && !taken());
    writeAddresses(base, base);
    check("it is taken once they are", foundAs(base, kNotListed, kRule, 10));
}
void copies() {
    uint8_t *copy = image(PAGE_EXECUTE_READ), *base = image(PAGE_EXECUTE_READ), *copy2 = image(PAGE_EXECUTE_READ);
    tellWindows(base);
    startHook();
    check("of three the one Windows knows the functions of is taken", copy && copy2 && foundAs(base, kNotListed, kRule, 15));
}
void alike() {
    uint8_t *one = image(PAGE_EXECUTE_READ), *two = image(PAGE_EXECUTE_READ);
    startHook();
    check("of two alike none is taken, and the log has both", waitLog("more than one image could be the game", 15) && logHas("  " + std::string(kNotListed) + " at " + at(one)) &&
              logHas("  " + std::string(kNotListed) + " at " + at(two)) && !taken());
    auto give = g_hook ? reinterpret_cast<BOOL (*)(void*, uint64_t)>(GetProcAddress(g_hook, "gameImageSet")) : nullptr;
    check("gameImageSet still decides", give && give(two, kSize) && foundAs(two, "(mapped by the launcher)", "a launcher's gameImageSet", 5));
}
void noexec() {
    image(PAGE_READONLY);
    startHook();
    check("the log says why a copy that can't run isn't taken", waitLog("its code can't run", 15));
    Sleep(3000);
    check("it isn't taken later either", !taken());
}
void freed() {
    startHook();
    Sleep(4500);
    const ULONGLONG end = GetTickCount64() + 9000;
    for (int n = 0; GetTickCount64() < end; n++) {  // another count each time, so that no two looks see the same image
        uint8_t* p = image(PAGE_EXECUTE_READ, 1000 + n % 97);
        Sleep(n % 4);
        VirtualFree(p, 0, MEM_RELEASE);
    }
    check("images that come and go aren't taken", !taken());
    uint8_t* base = image(PAGE_EXECUTE_READ);
    check("ViceHook still looks: one that stays is found", foundAs(base, kNotListed, kRule, 15));
}
void listed() {
    HMODULE m = LoadLibraryW(g_module.c_str());
    check("bigmodule.dll loads", m != nullptr);
    startHook();
    check("a listed module of a name nobody knows is found", foundAs(m, "bigmodule.dll", kRule, 20));
    check("all its handlers are bound", waitLog("natives bound: 1100", 5));
}
void named() {
    startHook();
    Sleep(5300);
    const std::wstring to = g_dir + L"\\larp-image-test.dll";
    CopyFileW(g_module.c_str(), to.c_str(), FALSE);
    HMODULE m = LoadLibraryW(to.c_str());
    check("a module that comes late is found by its name, not by its handlers", m && foundAs(m, "larp-image-test.dll", "a layer's image name", 5));
}
// PATH mapped by hand the way a layer can: its sections copied, its addresses moved, nothing started. Writable until runText.
uint8_t* mapByHand(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    std::vector<char> head(0x1000);
    f.read(head.data(), head.size());
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(head.data() + reinterpret_cast<IMAGE_DOS_HEADER*>(head.data())->e_lfanew);
    const auto& opt = nt->OptionalHeader;
    auto base = static_cast<uint8_t*>(VirtualAlloc(nullptr, opt.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    check("memory for the exe", f && base);
    if (!base) exit(1);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        f.seekg(sec[i].PointerToRawData);
        f.read(reinterpret_cast<char*>(base + sec[i].VirtualAddress), std::min(sec[i].SizeOfRawData, sec[i].Misc.VirtualSize));
        f.clear();
    }
    const uint64_t delta = reinterpret_cast<uintptr_t>(base) - opt.ImageBase;
    const auto& dir = opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    for (uint32_t at = 0; at + 8 < dir.Size;) {
        auto block = reinterpret_cast<IMAGE_BASE_RELOCATION*>(base + dir.VirtualAddress + at);
        if (block->SizeOfBlock < 8) break;
        auto e = reinterpret_cast<WORD*>(block + 1);
        for (uint32_t i = 0; i < (block->SizeOfBlock - 8) / 2; i++)
            if (e[i] >> 12 == IMAGE_REL_BASED_DIR64) *reinterpret_cast<uint64_t*>(base + block->VirtualAddress + (e[i] & 0xFFF)) += delta;
        at += block->SizeOfBlock;
    }
    memcpy(base, head.data(), head.size());
    return base;
}
void runText(uint8_t* base) {
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    DWORD old;
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
        if (sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) VirtualProtect(base + sec[i].VirtualAddress, sec[i].Misc.VirtualSize, PAGE_EXECUTE_READ, &old);
}
void farJump(uint8_t* at) {  // jmp [rip+0] and an address: what a launcher writes over a function it has its own code for
    const uint8_t jump[14] = {0xFF, 0x25, 0, 0, 0, 0, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11};
    memcpy(at, jump, sizeof(jump));
}
void real() {
    uint8_t* base = mapByHand(g_game);
    // All places are 1.0.2.1's. The code for the weather schedule's time, whose first bytes are in our pattern; the function
    // veh_unregister, whose bytes also name two globals; and the six places that name the next
    // eight of kOff by a call. The last of the six is the start of settings_select.
    for (uint32_t rva : {0x23710A0, 0x32E4E20, 0x13017A0, 0x100C6E0, 0x27E2304, 0x57A930D, 0x239DC44, 0x23ACCD0}) farJump(base + rva);
    const char* const kOff[] = {"veh_unregister", "sprite_record", "ui_is_panel", "alert_manager", "alert_push", "shop_capacity",
                                "settings_rows_count", "settings_rows_notify", "settings_row_at", "settings_select"};
    runText(base);
    startHook();
    check("the exe is found", foundAs(base, kNotListed, kRule, 30) && waitLog("natives bound: ", 20));
    check("the file is the one on the command line", logHas("the game image has no file name; its file is "));
    const std::string from = " (from the game's file: the code that names it is changed in memory)";
    check("globals whose code is changed in memory are read in the file",
          waitLog("pattern weather_dayoff: game+0xAB46140" + from, 20) && waitLog("pattern weather_timeoff: game+0xAB46144" + from, 5) &&
              waitLog("pattern veh_catalog: game+0x", 5) && waitLog("pattern veh_items: game+0x", 5));
    check("both ticks are on", waitLog("tick on IS_THREAD_EXIT_REQUESTED at game+0x", 20) && waitLog("tick on PLAYER_PED_ID at game+0x", 5));
    const std::string log = logText();
    const auto count = [&](const std::string& s) {
        size_t n = 0;
        for (size_t i = log.find(s); i != log.npos; i = log.find(s, i + 1)) n++;
        return n;
    };
    for (const char* name : kOff)
        check((std::string(name) + ", a function, isn't taken from the file").c_str(), count("pattern " + std::string(name) + ": not found") == 1);
    check("the four globals are the only ones from the file, and every other place is found", count(from) == 4 && count("; off: ") == std::size(kOff));
}

// ---- an image in no module list, three of its handlers patched, and what the command line names ----
constexpr char kLine[] = "the game image has no file name";
std::wstring besides(const wchar_t* name) { return g_dir + L"\\" + name; }
uint8_t* patched() {
    uint8_t* base = mapByHand(g_module);
    const uint8_t open[] = {0x83, 0x79, 0x10, 0x00, 0x78, 0x01, 0xC3, 0x48, 0xB8};
    int n = 0;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    for (uint8_t *p = base + nt->OptionalHeader.BaseOfCode, *end = p + nt->OptionalHeader.SizeOfCode - 32; n < 3 && p < end; p++)
        if (!memcmp(p, open, sizeof(open))) farJump(p), n++, p += 16;
    check("three handlers are patched", n == 3);
    runText(base);
    return base;
}
// The same file with another time stamp
void otherStamp(const std::wstring& to) {
    CopyFileW(g_module.c_str(), to.c_str(), FALSE);
    std::fstream f(to, std::ios::binary | std::ios::in | std::ios::out);
    int32_t nt = 0;
    f.seekg(0x3C), f.read(reinterpret_cast<char*>(&nt), 4);
    DWORD stamp = 0;
    f.seekg(nt + 8), f.read(reinterpret_cast<char*>(&stamp), 4), stamp++;
    f.seekp(nt + 8), f.write(reinterpret_cast<char*>(&stamp), 4);
}
void fromLine(uint8_t* base, const std::string& name, const std::wstring& file) {
    startHook();
    check("the image is found", foundAs(base, kNotListed, kRule, 15));
    check("the log names the file", waitLog(std::string(kLine) + "; its file is " + name + " from the command line (same time stamp and size)", 5));
    check("the patched handlers are bound too", waitLog("natives bound through another program's patch on their first bytes: 3", 40) && logHas("natives bound: 1100"));
    const std::string log = logText();
    check("one line on it, however often ViceHook looks", log.find(kLine) == log.rfind(kLine));
    bool free = false;
    for (int i = 0; !free && i < 100; i++, Sleep(50)) free = DeleteFileW(file.c_str());
    check("the file isn't held", free);
}
void notFromLine(const std::string& why) {
    uint8_t* base = patched();
    startHook();
    check("the image is found", foundAs(base, kNotListed, kRule, 15));
    check("the log says why no file is taken", waitLog(std::string(kLine) + ", and the command line doesn't name its file" + why + "\n", 5));
    check("the other handlers are bound, as before", waitLog("natives bound: 1097", 40) && !logHas("through another program's patch"));
}
void filepath() {
    CreateDirectoryW(besides(L"Spiel \u00FC").c_str(), nullptr);
    const std::wstring file = besides(L"Spiel \u00FC\\game \u00FC.EXE");
    otherStamp(besides(L"other.exe"));
    CopyFileW(g_module.c_str(), file.c_str(), FALSE);
    fromLine(patched(), "game \xC3\xBC.EXE", file);
}
void filerel() {
    CopyFileW(g_module.c_str(), besides(L"game file.exe").c_str(), FALSE);
    fromLine(patched(), "game file.exe", besides(L"game file.exe"));
}
void fileother() {
    otherStamp(besides(L"other.exe"));
    CopyFileW(g_module.c_str(), besides(L"short.exe").c_str(), FALSE);
    HANDLE h = CreateFileW(besides(L"short.exe").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    SetFilePointer(h, 0x1200, nullptr, FILE_BEGIN), SetEndOfFile(h), CloseHandle(h);
    notFromLine("; gone.exe: it can't be opened; other.exe: its time stamp or size differ, or it is not mapped whole; "
                "short.exe: it is not a whole program file");
}
void fileno() { notFromLine(""); }

// LINE: what the case has on its command line after its own arguments; its current folder is its own
struct Case { const wchar_t* name; void (*run)(); const wchar_t* line = L""; };
const Case kCases[] = {{L"mapped", mapped}, {L"late", late}, {L"pieces", pieces}, {L"rawview", rawview}, {L"headless", headless}, {L"unmoved", unmoved}, {L"copies", copies}, {L"alike", alike},
                       {L"noexec", noexec}, {L"freed", freed}, {L"listed", listed}, {L"named", named}, {L"real", real},
                       {L"filepath", filepath, L" -w \"other.exe\" \"%s\\Spiel \u00FC\\game \u00FC.EXE\" -x"}, {L"filerel", filerel, L" \"game file.exe\""},
                       {L"fileother", fileother, L" gone.exe other.exe short.exe"}, {L"fileno", fileno, L" game.exe.txt -exe"}};

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return printf("usage: unnamedtest <ViceHook.dll> <bigmodule.dll> [exe]\n"), 2;
    g_dll = argv[1], g_module = argv[2], g_game = argc > 3 ? argv[3] : L"";
    if (argc > 5) {  // one case: dll, module, exe or "-", the case, its folder
        g_dir = argv[5];
        for (const Case& c : kCases)
            if (!wcscmp(c.name, argv[4])) c.run();
        check("ViceHook ruled this program itself out", logHas("is not the game: waiting for the layer to map it"));
        fflush(stdout);
        TerminateProcess(GetCurrentProcess(), g_fail ? 1 : 0);  // ViceHook's start thread is still working on the image
    }
    for (std::wstring* p : {&g_dll, &g_module, &g_game}) {  // a case runs in its own folder
        wchar_t whole[MAX_PATH];
        if (!p->empty() && GetFullPathNameW(p->c_str(), MAX_PATH, whole, nullptr)) *p = whole;
    }
    wchar_t exe[MAX_PATH], tmp[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring top = std::wstring(tmp) + L"vhunnamed-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(top.c_str(), nullptr);
    g_big[1] = 1;
    HANDLE runs[std::size(kCases)]{};
    for (size_t i = 0; i < std::size(kCases); i++) {
        if (kCases[i].run == real && g_game.empty()) continue;
        const std::wstring dir = top + L"\\" + kCases[i].name;
        CreateDirectoryW(dir.c_str(), nullptr);
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE out = CreateFileW((dir + L"\\out.txt").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, 0, nullptr);
        STARTUPINFOW si{sizeof(si)};
        si.dwFlags = STARTF_USESTDHANDLES, si.hStdOutput = si.hStdError = out;
        PROCESS_INFORMATION pi{};
        std::wstring line = L"\"" + std::wstring(exe) + L"\" \"" + g_dll + L"\" \"" + g_module + L"\" \"" + (kCases[i].run == real ? g_game : L"-") + L"\" " + kCases[i].name + L" \"" + dir + L"\"" + kCases[i].line;
        if (const size_t at = line.find(L"%s"); at != line.npos) line.replace(at, 2, dir);
        if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, dir.c_str(), &si, &pi)) runs[i] = pi.hProcess, CloseHandle(pi.hThread);
        CloseHandle(out);
    }
    for (size_t i = 0; i < std::size(kCases); i++) {
        if (kCases[i].run == real && g_game.empty()) continue;
        DWORD code = 99;
        if (!runs[i]) code = 98;
        else if (WaitForSingleObject(runs[i], 120000) != WAIT_OBJECT_0) TerminateProcess(runs[i], 97), code = 97;
        else GetExitCodeProcess(runs[i], &code);
        printf("%s %ls (exit code 0x%lX)\n", code ? "FAIL" : "pass", kCases[i].name, code);
        const std::wstring dir = top + L"\\" + kCases[i].name;
        for (const wchar_t* file : {L"\\out.txt", L"\\ViceHook.log"}) {
            if (!code && file[1] == L'V' && kCases[i].run != real) continue;  // the whole log only when it failed
            std::ifstream f(dir + file);
            std::stringstream ss;
            ss << f.rdbuf();
            printf("%s\n", ss.str().c_str());
        }
        g_fail += code != 0;
    }
    std::error_code ec;
    if (!g_fail) std::filesystem::remove_all(top, ec);
    printf(g_fail ? "FAIL\n" : "PASS\n");
    return g_fail ? 1 : 0;
}
