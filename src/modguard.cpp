// The crash guard (src/modguard.h).
#include "modguard.h"

#include <cstdio>
#include <mutex>

#include "core.h"

namespace {
// One line of ViceHook-setaside.txt: file|stamp|kind|time|where. No '|' can be in a Windows file name.
struct Line {
    std::string file;   // "Foo.asi"
    std::string stamp;  // size and write time of the file that crashed: another one gets a new chance
    std::string kind;   // "crash": it ended the game; "script": its script faulted and was stopped
    std::string time, where;
};

std::wstring g_guardDir, g_guardCopies;
HMODULE g_guardSelf;
DWORD(WINAPI* g_guardName)(HMODULE, LPWSTR, DWORD);
std::mutex g_guardLock;                // never taken in the crash filter, which only appends to the file
std::vector<std::string> g_guardRun;   // files whose script faulted in this run: a plugin reload tries them again

std::string narrow(const std::wstring& w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
    return s;
}
std::wstring widen(const std::string& s) {
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), static_cast<int>(w.size()));
    return w;
}
bool same(const std::string& a, const std::string& b) {  // file names, as Windows compares them
    const std::wstring x = widen(a), y = widen(b);
    return CompareStringOrdinal(x.data(), static_cast<int>(x.size()), y.data(), static_cast<int>(y.size()), TRUE) == CSTR_EQUAL;
}
bool isHost(const std::string& file) {
    for (const char* h : {"ViceMenu.asi", "ViceLua.asi", "ViceLuau.asi", "ViceJS.asi", "ViceHook.NET.asi"})
        if (same(file, h)) return true;
    return false;
}

std::wstring listPath() { return g_guardDir + L"\\ViceHook-setaside.txt"; }

std::string stampOf(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d)) return "0";
    char s[64];
    snprintf(s, sizeof(s), "%llX-%08lX%08lX", (static_cast<unsigned long long>(d.nFileSizeHigh) << 32) | d.nFileSizeLow,
             d.ftLastWriteTime.dwHighDateTime, d.ftLastWriteTime.dwLowDateTime);
    return s;
}

std::string textOf(const Line& l) { return l.file + "|" + l.stamp + "|" + l.kind + "|" + l.time + "|" + l.where + "\n"; }

std::vector<Line> readLines() {
    std::string text;
    if (FILE* f = _wfopen(listPath().c_str(), L"rb")) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) text.append(b, n);
        fclose(f);
    }
    std::vector<Line> out;
    for (size_t a = 0; a < text.size();) {
        size_t end = text.find('\n', a);
        if (end == std::string::npos) end = text.size();
        std::string part[5];
        size_t n = 0;
        for (size_t p = a; p < end && n < 5; n++) {
            size_t bar = n < 4 ? text.find('|', p) : end;
            if (bar == std::string::npos || bar > end) bar = end;
            part[n] = text.substr(p, bar - p);
            p = bar + 1;
        }
        a = end + 1;
        while (!part[4].empty() && part[4].back() == '\r') part[4].pop_back();
        if (n != 5 || part[0].empty()) continue;  // a line cut short or edited: left out, so its plugin loads
        for (size_t i = 0; i < out.size(); i++)
            if (same(out[i].file, part[0])) out.erase(out.begin() + i--);  // the newest one counts
        out.push_back({part[0], part[1], part[2], part[3], part[4]});
    }
    return out;
}

void writeLines(const std::vector<Line>& lines) {
    if (lines.empty()) {
        DeleteFileW(listPath().c_str());
        return;
    }
    if (FILE* f = _wfopen(listPath().c_str(), L"wb")) {
        for (const Line& l : lines) fputs(textOf(l).c_str(), f);
        fclose(f);
    }
}

bool drop(std::vector<Line>& lines, const std::string& file) {
    for (size_t i = 0; i < lines.size(); i++)
        if (same(lines[i].file, file)) return lines.erase(lines.begin() + i), true;
    return false;
}

std::string whyOf(const Line& l) {
    return (l.kind == "crash" ? "it crashed the game at " : "its script stopped on a crash at ") + l.where + " (" + l.time + ")";
}

// The plugin whose own code AT is in. Only a .asi loaded from the mods folder, or from a copy of it, is one: an address
// in the game, in ViceHook, in Windows or in a DLL a plugin brought along names nobody.
bool blame(const void* at, const char* kind, Line& out) {
    HMODULE m = nullptr;
    if (g_guardDir.empty() || !at ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCWSTR>(at), &m) || !m || m == g_guardSelf || m == GetModuleHandleW(nullptr))
        return false;
    wchar_t p[MAX_PATH] = L"";
    const DWORD n = (g_guardName ? g_guardName : GetModuleFileNameW)(m, p, MAX_PATH);
    if (!n || n >= MAX_PATH) return false;
    const std::wstring path = p;
    const size_t slash = path.rfind(L'\\');
    if (slash == std::wstring::npos || path.size() < slash + 6 || _wcsicmp(path.c_str() + path.size() - 4, L".asi")) return false;
    const std::wstring dir = path.substr(0, slash), copies = g_guardCopies + L"\\";
    if (_wcsicmp(dir.c_str(), g_guardDir.c_str()) &&
        (g_guardCopies.empty() || _wcsnicmp(dir.c_str(), copies.c_str(), copies.size())))
        return false;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char when[32], off[32];
    snprintf(when, sizeof(when), "%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    snprintf(off, sizeof(off), "+0x%llX", static_cast<unsigned long long>(static_cast<const uint8_t*>(at) - reinterpret_cast<uint8_t*>(m)));
    const std::string file = narrow(path.substr(slash + 1));
    out = {file, stampOf(path), kind, when, file + off};
    return true;
}

bool append(const Line& l) {
    FILE* f = _wfopen(listPath().c_str(), L"ab");
    if (!f) return false;
    const bool ok = fputs(textOf(l).c_str(), f) >= 0;
    return fclose(f) == 0 && ok;
}
}  // namespace

void modGuardStart(const std::wstring& dir, const std::wstring& copies, HMODULE self,
                   DWORD(WINAPI* name)(HMODULE, LPWSTR, DWORD)) {
    g_guardCopies = copies;
    g_guardSelf = self;
    g_guardName = name;
    g_guardDir = dir;
}

std::string modGuardCrash(const void* at) {
    Line l;
    if (!blame(at, "crash", l) || !append(l)) return "";
    if (isHost(l.file))
        return "The crash is in " + l.file + ", which runs the menu or other mods' scripts, so it stays on. The last thing a "
               "script did is the likelier cause.\n";
    return "ViceHook sets " + l.file + " aside: the next start leaves it out. Turn it back on on ViceMenu's Mods page, or with "
           "\"mods on " + l.file + "\" in the console.\n";
}

bool modGuardFault(const void* at) {
    Line l;
    if (!blame(at, "script", l) || isHost(l.file)) return false;
    std::lock_guard<std::mutex> lock(g_guardLock);
    std::vector<Line> lines = readLines();
    drop(lines, l.file);
    lines.push_back(l);
    writeLines(lines);
    g_guardRun.push_back(l.file);
    return true;
}

ModAside modGuardCheck(const std::wstring& file, std::string& why) {
    if (g_guardDir.empty()) return ModAside::no;
    const std::string name = narrow(file);
    std::lock_guard<std::mutex> lock(g_guardLock);
    std::vector<Line> lines = readLines();
    for (const Line& l : lines) {
        if (!same(l.file, name)) continue;
        const Line found = l;
        bool again = false;
        for (size_t i = 0; i < g_guardRun.size(); i++)
            if (same(g_guardRun[i], name)) g_guardRun.erase(g_guardRun.begin() + i--), again = true;
        const bool changed = found.stamp != stampOf(g_guardDir + L"\\" + file), host = isHost(name);
        if (!again && !changed && !host) return why = whyOf(found), ModAside::aside;
        drop(lines, name);
        writeLines(lines);
        if (changed) vhLog("plugin %s was set aside, but its file has changed since: loaded again", name.c_str());
        if (!host || changed) return ModAside::no;
        return why = whyOf(found), ModAside::host;
    }
    return ModAside::no;
}

bool modGuardTurnOn(const std::string& file) {
    if (g_guardDir.empty()) return false;
    std::lock_guard<std::mutex> lock(g_guardLock);
    std::vector<Line> lines = readLines();
    if (!drop(lines, file)) return false;
    writeLines(lines);
    vhLog("plugin %s turned back on: the next plugin load tries it again", file.c_str());
    return true;
}

std::vector<std::string> modGuardList() {
    std::vector<std::string> out;
    if (g_guardDir.empty()) return out;
    std::lock_guard<std::mutex> lock(g_guardLock);
    for (const Line& l : readLines()) out.push_back(l.file + ": " + whyOf(l));
    return out;
}
