// B68: the load report (loadreport.h).
#include "loadreport.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "core.h"
#include "../sdk/inc/main.h"

namespace {

struct Line {
    const char* state;
    std::string file, why;
};
std::vector<Line> g_lines;

std::string narrow(const std::wstring& w) {
    std::string s(w.size() * 3 + 1, 0);
    s.resize(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()),
                                 nullptr, nullptr));
    return s;
}

// A program file read from disk as plain bytes. Every offset in it is checked, so a damaged one is only "not found".
class PeFile {
public:
    explicit PeFile(const std::wstring& path) {
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;
        LARGE_INTEGER size{};
        opened = GetFileSizeEx(h, &size) && size.QuadPart <= kMaxFile;
        if (opened && size.QuadPart > 0) {
            bytes_.resize(static_cast<size_t>(size.QuadPart));
            DWORD got = 0;
            if (!ReadFile(h, bytes_.data(), static_cast<DWORD>(bytes_.size()), &got, nullptr)) got = 0;
            bytes_.resize(got);
        }
        CloseHandle(h);
        auto* dos = raw<IMAGE_DOS_HEADER>(0);
        if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0) return;
        const size_t at = static_cast<size_t>(dos->e_lfanew);
        auto* sig = raw<DWORD>(at);
        auto* head = raw<IMAGE_FILE_HEADER>(at + 4);
        if (!sig || *sig != IMAGE_NT_SIGNATURE || !head) return;
        machine = head->Machine;
        const size_t opt = at + 4 + sizeof(IMAGE_FILE_HEADER);
        auto* o = raw<IMAGE_OPTIONAL_HEADER64>(opt);
        if (o && o->Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) nt_ = o;
        sections_ = raw<IMAGE_SECTION_HEADER>(opt + head->SizeOfOptionalHeader, head->NumberOfSections);
        count_ = sections_ ? head->NumberOfSections : 0;
    }

    static constexpr long long kMaxFile = 64ll << 20;  // up to 9 are held at once, a bigger one counts as not opened
    bool opened = false;
    WORD machine = 0;  // 0: not a program file

    struct Import {
        std::string dll;
        std::vector<std::string> names;  // those imported by number are left out
    };
    // What Windows has to find before the file loads. Delay-loaded DLLs can't stop a load and aren't in it.
    std::vector<Import> imports() const {
        std::vector<Import> out;
        const DWORD at = directory(IMAGE_DIRECTORY_ENTRY_IMPORT);
        for (DWORD i = 0; at && i < 4096; i++) {
            auto* d = rva<IMAGE_IMPORT_DESCRIPTOR>(at + i * sizeof(IMAGE_IMPORT_DESCRIPTOR));
            if (!d || !d->Name) break;
            Import im{text(d->Name), {}};
            const DWORD thunks = d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk;
            for (DWORD t = 0; t < 65536; t++) {
                auto* v = rva<uint64_t>(thunks + t * 8);
                if (!v || !*v) break;
                if (!(*v & IMAGE_ORDINAL_FLAG64)) im.names.push_back(text(static_cast<DWORD>(*v) + 2));
            }
            out.push_back(std::move(im));
        }
        return out;
    }

    bool exports(const std::string& name) const {
        auto* e = rva<IMAGE_EXPORT_DIRECTORY>(directory(IMAGE_DIRECTORY_ENTRY_EXPORT));
        for (DWORD i = 0; e && i < e->NumberOfNames; i++) {
            auto* n = rva<DWORD>(e->AddressOfNames + i * 4);
            if (!n) break;
            if (text(*n) == name) return true;
        }
        return false;
    }

private:
    template <class T>
    const T* raw(size_t at, size_t n = 1) const {
        if (at > bytes_.size() || n * sizeof(T) > bytes_.size() - at) return nullptr;
        return reinterpret_cast<const T*>(bytes_.data() + at);
    }
    // The file offset of an address in the loaded file, else past the end.
    size_t offset(DWORD at) const {
        for (WORD i = 0; at && i < count_; i++) {
            const auto& s = sections_[i];
            if (at >= s.VirtualAddress && at - s.VirtualAddress < s.SizeOfRawData)
                return static_cast<size_t>(s.PointerToRawData) + (at - s.VirtualAddress);
        }
        return bytes_.size() + 1;
    }
    template <class T>
    const T* rva(DWORD at) const { return raw<T>(offset(at)); }
    std::string text(DWORD at) const {
        const size_t from = offset(at);
        if (from >= bytes_.size()) return {};
        auto* s = reinterpret_cast<const char*>(bytes_.data() + from);
        return std::string(s, strnlen(s, (std::min)(kMaxName, bytes_.size() - from)));
    }
    DWORD directory(int which) const {
        return nt_ && static_cast<DWORD>(which) < nt_->NumberOfRvaAndSizes ? nt_->DataDirectory[which].VirtualAddress : 0;
    }

    static constexpr size_t kMaxName = 512;
    std::vector<uint8_t> bytes_;
    const IMAGE_OPTIONAL_HEADER64* nt_ = nullptr;
    const IMAGE_SECTION_HEADER* sections_ = nullptr;
    WORD count_ = 0;
};

const char* machineName(WORD m) {
    return m == IMAGE_FILE_MACHINE_I386 ? "a 32-bit file" : m == IMAGE_FILE_MACHINE_ARM64 ? "a file for ARM PCs" : "for another kind of PC";
}

bool exists(const std::wstring& path) {
    const DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring folderOf(HMODULE m) {
    wchar_t p[1024] = L"";
    GetModuleFileNameW(m, p, 1024);
    std::wstring s = p;
    return s.substr(0, s.find_last_of(L'\\') == std::wstring::npos ? 0 : s.find_last_of(L'\\'));
}

struct Search {
    std::vector<std::wstring> dirs;
    std::wstring system;
    bool exports;  // look for missing functions too, not only missing files
    std::vector<std::string> seen;
};

// The first thing wrong with what PE needs, and what to do about it, or empty. The same places as the real load: DLLs
// already loaded, the mods folder, the game's folder, System32. A DLL's own DLLs are read too.
std::string dependencyFault(const PeFile& pe, Search& s, int depth) {
    for (const auto& im : pe.imports()) {
        // Sets of Windows functions, not files
        if (im.dll.empty() || !_strnicmp(im.dll.c_str(), "api-ms-", 7) || !_strnicmp(im.dll.c_str(), "ext-ms-", 7)) continue;
        bool again = false;
        for (auto& x : s.seen) again |= !_stricmp(x.c_str(), im.dll.c_str());
        if (again && depth) continue;
        s.seen.push_back(im.dll);
        std::wstring name(im.dll.begin(), im.dll.end()), path;
        const HMODULE here = GetModuleHandleW(name.c_str());
        if (here) path = folderOf(here) + L"\\" + name;
        for (size_t i = 0; !here && path.empty() && i < s.dirs.size(); i++)
            if (exists(s.dirs[i] + L"\\" + name)) path = s.dirs[i] + L"\\" + name;
        if (path.empty()) return "needs " + im.dll + ", which isn't on this PC. " + loadreport::dllAdvice(im.dll);
        const PeFile dll(path);
        if (!dll.opened) continue;
        if (dll.machine != IMAGE_FILE_MACHINE_AMD64)
            return "needs " + im.dll + ", but the one here " +
                   (dll.machine ? std::string("is ") + machineName(dll.machine) : "is damaged") +
                   ". Get the 64-bit " + im.dll + " and put it in the mods folder";
        const bool windows = !_wcsnicmp(path.c_str(), s.system.c_str(), s.system.size());
        for (const auto& f : s.exports ? im.names : std::vector<std::string>()) {
            if (f.empty() || dll.exports(f)) continue;
            const std::string needs = "needs " + f + " from " + im.dll;
            // Never send a player to look for a DLL of Windows or another ViceHook.dll
            if (windows) return needs + ", which this Windows doesn't have. Update Windows, or look for another version of the mod";
            if (!_stricmp(im.dll.c_str(), "ViceHook.dll"))
                return needs + ", which this ViceHook doesn't have. Get the newest ViceHook and run its install.bat, and look for a "
                               "newer version of the mod";
            return needs + ", and the " + im.dll + " here doesn't have it. Get the " + im.dll + " that comes with the mod, or update both";
        }
        if (!here && !windows && depth < 8)
            if (std::string why = dependencyFault(dll, s, depth + 1); !why.empty())
                return "needs " + im.dll + ", and " + im.dll + " " + why;
    }
    return {};
}

std::string readWhy(const std::wstring& dir, const std::wstring& file, DWORD error) {
    const PeFile pe(dir + L"\\" + file);
    if (pe.opened && !pe.machine) return "isn't a complete plugin file. Download the mod again";
    if (pe.machine && pe.machine != IMAGE_FILE_MACHINE_AMD64)
        return std::string("is ") + machineName(pe.machine) + ", and the game only takes 64-bit ones. Get the 64-bit version of the mod";
    if (error == ERROR_MOD_NOT_FOUND || error == ERROR_PROC_NOT_FOUND || error == ERROR_BAD_EXE_FORMAT) {
        wchar_t sys[MAX_PATH] = L"";
        GetSystemDirectoryW(sys, MAX_PATH);
        // Windows looks for every file before any function, so a function missing here isn't why a file wasn't found
        Search s{{dir, folderOf(nullptr), sys}, sys, error == ERROR_PROC_NOT_FOUND, {}};
        if (std::string why = dependencyFault(pe, s, 0); !why.empty()) return why;
    }
    switch (error) {
    case ERROR_MOD_NOT_FOUND:
        return "needs a DLL that isn't on this PC, and its file doesn't say which. Look at the mod's page for what else it needs";
    case ERROR_PROC_NOT_FOUND:
        return "needs a function that no DLL here has. Look for a newer version of the mod";
    case ERROR_BAD_EXE_FORMAT:
        return "isn't a file Windows can load. Download the mod again";
    case ERROR_DLL_INIT_FAILED:
        return "stopped its own start. Read the mod's own log or page, it may need a file or a setting";
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION:
        return "can't be opened, because Windows or another program holds it. Close other programs, then start the game again";
    case ERROR_VIRUS_INFECTED:
        return "was blocked by Windows Security. Delete it, and only get mods from their author's own page";
    default:
        return "was refused by Windows (error " + std::to_string(error) + "). Download the mod again, or tell its author that number";
    }
}

}  // namespace

namespace loadreport {

std::string dllAdvice(const std::string& dll) {
    std::string low = dll;
    for (char& c : low) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    // The Visual C++ runtime's files carry its version: msvcp140_1.dll, mfc120u.dll
    int version = !low.rfind("ucrtbase", 0) ? 140 : 0;
    for (const char* name : {"vcruntime", "msvcp", "msvcr", "concrt", "vcomp", "vccorlib", "mfcm", "mfc"})
        if (!version && !low.rfind(name, 0)) version = atoi(low.c_str() + strlen(name));
    const char* year = version == 90 ? "2008 " : version == 100 ? "2010 " : version == 110 ? "2012 " : version == 120 ? "2013 " : "";
    if (*year || version == 140) {
        const size_t dot = low.rfind('.');
        if (dot && dot != std::string::npos && low[dot - 1] == 'd')
            return "That is a file only developers have, so tell the mod's author to send out a release build";
        return std::string("Install the Microsoft Visual C++ ") + year +
               "Redistributable (x64) from microsoft.com, then start the game again";
    }
    return "Put " + dll + " in the mods folder. It usually comes in the mod's own download";
}

void loaded(const std::wstring& file) { g_lines.push_back({"Loaded", narrow(file), {}}); }

std::string refused(const std::wstring& dir, const std::wstring& file, DWORD error, const std::string& known) try {
    std::string why = known;
    if (why.empty()) why = readWhy(dir, file, error);
    else if (why.find("this ViceHook") != std::string::npos)
        why += ". Get the newest ViceHook and run its install.bat, and look for a newer version of the mod";
    else if (why.find("needs ViceHook") != std::string::npos) why += ". Get the newest ViceHook and run its install.bat";
    else if (why.find("isn't here") != std::string::npos) why += ". Look at the mod's page for where to get it";
    else why += ". Tell the mod's author";
    why += '.';
    g_lines.push_back({"Refused", narrow(file), why});
    return why;
} catch (...) {  // no memory, or a file that broke the reading of it: the launch goes on
    const std::string why = "was refused by Windows (error " + std::to_string(error) + ").";
    try {
        g_lines.push_back({"Refused", narrow(file), why});
    } catch (...) {
    }
    return why;
}

std::string skipped(const std::wstring& file, const std::string& why) {
    g_lines.push_back({"Skipped", narrow(file), why});
    return g_lines.back().why;
}

void write(const std::wstring& dir, const char* what) {  // never throws: it runs in a destructor
    WIN32_FIND_DATAW fd;
    HANDLE h = dir.empty() ? INVALID_HANDLE_VALUE : FindFirstFileW((dir + L"\\*.asi.off").c_str(), &fd);
    for (BOOL more = h != INVALID_HANDLE_VALUE; more; more = FindNextFileW(h, &fd)) try {
            const std::wstring f = fd.cFileName;
            skipped(f.substr(0, f.size() - 4), "is switched off. Switch it on again on the Mods page.");
        } catch (...) {  // no memory for this line: the others still go in the log
        }
    if (h != INVALID_HANDLE_VALUE) FindClose(h);
    if (g_lines.empty()) return;
    int n[3] = {};
    for (auto& l : g_lines) n[*l.state == 'L' ? 0 : *l.state == 'R' ? 1 : 2]++;
    try {
        vhLog("load report, %s: %d loaded, %d refused, %d skipped", what, n[0], n[1], n[2]);
        for (auto& l : g_lines)
            vhLog("  %s  %s%s%s", l.state, l.file.c_str(), l.why.empty() ? "" : ": it ", l.why.c_str());
    } catch (...) {
    }
    g_lines.clear();
}

}  // namespace loadreport
