// The crash guard, safe mode and the culprit search (src/modguard.h).
#include "modguard.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <mutex>

#include "core.h"
#include "culprit.h"

namespace {
// One line of ViceHook-setaside.txt: file|stamp|kind|time|where. No '|' can be in a Windows file name.
struct Line {
    std::string file;   // "Foo.asi"
    std::string stamp;  // size and write time of the file that crashed: another one gets a new chance
    std::string kind;   // "crash": it ended the game; "script": its script faulted; "search": the culprit search found it
    std::string time, where;
};

std::wstring g_guardDir, g_guardCopies;
HMODULE g_guardSelf;
DWORD(WINAPI* g_guardName)(HMODULE, LPWSTR, DWORD);
std::mutex g_guardLock;                // never taken in the crash filter, which only appends to the file
std::vector<std::string> g_guardRun;   // files whose code faulted in this run: a plugin reload tries them again
std::vector<std::string> g_guardOn;    // turned back on, but their line couldn't be taken out of the file: on for this run
bool g_safe = false;                   // safe mode, for this whole run
Culprit g_round;                       // the search as this start runs it: an answer changes the file, not this
std::atomic<int> g_roundLive{0};       // its round while a crash still counts for it, else 0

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

std::wstring searchPath() { return g_guardDir + L"\\ViceHook-culprit.txt"; }
std::wstring iniPath() { return g_guardDir + L"\\ViceHook.ini"; }

std::string slurp(const std::wstring& path) {
    std::string text;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) text.append(b, n);
        fclose(f);
    }
    return text;
}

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
    const std::string text = slurp(listPath());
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

bool writeLines(const std::vector<Line>& lines) {
    bool ok = true;
    if (lines.empty()) {
        ok = DeleteFileW(listPath().c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    } else if (FILE* f = _wfopen(listPath().c_str(), L"wb")) {
        for (const Line& l : lines) ok = fputs(textOf(l).c_str(), f) >= 0 && ok;
        ok = fclose(f) == 0 && ok;
    } else {
        ok = false;
    }
    if (!ok) vhLog("ViceHook-setaside.txt can't be written: is it read-only, or open in another program?");
    return ok;
}

bool take(std::vector<std::string>& names, const std::string& file) {  // out of the list; false when it wasn't in it
    const size_t before = names.size();
    for (size_t i = 0; i < names.size(); i++)
        if (same(names[i], file)) names.erase(names.begin() + i--);
    return names.size() != before;
}
bool has(const std::vector<std::string>& names, const std::string& file) {
    for (const std::string& n : names)
        if (same(n, file)) return true;
    return false;
}

bool drop(std::vector<Line>& lines, const std::string& file) {
    for (size_t i = 0; i < lines.size(); i++)
        if (same(lines[i].file, file)) return lines.erase(lines.begin() + i), true;
    return false;
}

std::string whyOf(const Line& l) {
    if (l.kind == "search") return "the culprit search found it (" + l.time + ")";
    return (l.kind == "crash"    ? "it crashed the game at "
            : l.kind == "faults" ? "it was switched off after three faults, the last in "
                                 : "its script stopped on a crash at ") +
           l.where + " (" + l.time + ")";
}

std::string timeNow() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char when[32];
    snprintf(when, sizeof(when), "%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
    return when;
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
    char off[32];
    snprintf(off, sizeof(off), "+0x%llX", static_cast<unsigned long long>(static_cast<const uint8_t*>(at) - reinterpret_cast<uint8_t*>(m)));
    const std::string file = narrow(path.substr(slash + 1));
    out = {file, stampOf(path), kind, timeNow(), file + off};
    return true;
}

bool append(const Line& l) {
    FILE* f = _wfopen(listPath().c_str(), L"ab");
    if (!f) return false;
    const bool ok = fputs(textOf(l).c_str(), f) >= 0;
    return fclose(f) == 0 && ok;
}

// Its line goes in for the next start; a plugin reload in this run tries it again
bool setAside(const Line& l) {
    std::lock_guard<std::mutex> lock(g_guardLock);
    std::vector<Line> lines = readLines();
    drop(lines, l.file);
    lines.push_back(l);
    take(g_guardOn, l.file);
    take(g_guardRun, l.file);
    g_guardRun.push_back(l.file);
    return writeLines(lines);
}

// ---- B67: the culprit search. The rules are src/culprit.h's; here are its file and its words. Call with the lock held.
constexpr const char* kAnswer = "Look for the problem, then type \"culprit bad\" in the console if it happened, or "
                                "\"culprit good\" if it didn't. A crash with a crash report counts as bad by itself.";

std::string g_safeKeyName = "F8";  // "" when safe_key=none

// How to get to the next start: with [safe] mode=1 that one would be in safe mode again, and the search would stand still
std::string restart() {
    return GetPrivateProfileIntW(L"safe", L"mode", 0, iniPath().c_str())
               ? "Type \"mods safe off\" first, then close the game and start it again"
               : "Close the game and start it again";
}

std::string count(size_t n, const char* one, const char* more) { return std::to_string(n) + " " + (n == 1 ? one : more); }

bool saveSearch(const Culprit& c) {
    const std::wstring path = searchPath(), fresh = path + L".new";  // a game that dies in here leaves the old file whole
    FILE* f = _wfopen(fresh.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fputs(culpritText(c).c_str(), f) >= 0;
    if (fclose(f) == 0 && ok && MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(fresh.c_str());
    return false;
}

void endSearch() {
    g_roundLive = 0;
    DeleteFileW(searchPath().c_str());
}

// The search came to an end: what it says about it. A mod it found is set aside like one that crashed, from START on
// ("This start" or "The next start").
std::string closeSearch(const Culprit& c, const std::string& start) {
    endSearch();
    if (c.end == CulpritEnd::noMod)
        return "The culprit search is over: the problem happens with all of these mods off too, so none of them is at fault. "
               "What is left is ViceMenu, ViceHook, the game itself, or a plugin that another ASI loader loads.";
    if (c.end == CulpritEnd::notAgain)
        return "The culprit search is over: the problem never came back, so it names no mod. Type \"culprit start\" when it "
               "happens again.";
    const std::string mod = c.suspects[0];
    std::vector<Line> lines = readLines();
    drop(lines, mod);
    lines.push_back({mod, mod.find('\\') == std::string::npos ? stampOf(g_guardDir + L"\\" + widen(mod)) : "-", "search", timeNow(), "-"});
    take(g_guardOn, mod);
    if (!writeLines(lines))
        return "The culprit search is over: it is " + mod + ". ViceHook-setaside.txt in the mods folder can't be written, so "
               "ViceHook can't leave it out: switch it off yourself.";
    return "The culprit search is over: it is " + mod + ". " + start + " leaves it out and has every other mod back. To turn it "
           "back on: ViceMenu's Mods page, or \"mods on " + mod + "\" in the console. If the problem still happens, type "
           "\"culprit start\" again: a second mod may cause it too.";
}

// A line that really keeps its mod off (a host that crashed stays on, unless the search found it).
bool isOff(const Line& l) { return !isHost(l.file) || l.kind == "search"; }

// Every mod a start can leave out: the .asi files but ViceMenu and ViceLua (their Lua mods are listed one by one), and
// the Lua mods. One that is set aside already is off in every start, so it can't be the cause.
std::vector<std::string> searchable() {
    std::vector<std::string> out;
    const std::vector<Line> lines = readLines();
    auto add = [&](const std::string& mod) {
        for (const Line& l : lines)
            if (same(l.file, mod) && isOff(l)) return;
        out.push_back(mod);
    };
    WIN32_FIND_DATAW fd;
    if (HANDLE h = FindFirstFileW((g_guardDir + L"\\*.asi").c_str(), &fd); h != INVALID_HANDLE_VALUE) {
        do {
            const std::string file = narrow(fd.cFileName);
            if (!same(file, "ViceMenu.asi") && !same(file, "ViceLua.asi")) add(file);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (HANDLE h = FindFirstFileW((g_guardDir + L"\\scripts\\*").c_str(), &fd); h != INVALID_HANDLE_VALUE) {
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.' &&
                GetFileAttributesW((g_guardDir + L"\\scripts\\" + fd.cFileName + L"\\main.lua").c_str()) != INVALID_FILE_ATTRIBUTES)
                add("scripts\\" + narrow(fd.cFileName));
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return out;
}

size_t offNow(const Culprit& c) { return c.suspects.size() - culpritOn(c).size() + c.dropped.size(); }

bool gone(const std::string& mod) {  // the player removed it, or switched it off
    return GetFileAttributesW((g_guardDir + L"\\" + widen(mod)).c_str()) == INVALID_FILE_ATTRIBUTES;
}

// In safe mode the search stands still, but the start before it may still need its answer.
std::string waitingSearch() {
    const Culprit c = culpritRead(slurp(searchPath()));
    if (!c.round || c.ran < c.round || c.crashed == c.round) return "";
    return "The culprit search waits for an answer about start " + std::to_string(c.round) + ". Type \"culprit bad\" in the "
           "console if the problem happened, or if the game hung or closed by itself. Type \"culprit good\" if it didn't.";
}

// This start's round. Returns what to tell the player.
std::string runSearch() {
    Culprit c = culpritRead(slurp(searchPath()));
    if (!c.round) return "";
    std::string say;
    const std::vector<Line> lines = readLines();
    for (const auto* list : {&c.suspects, &c.cleared})
        for (const std::string& mod : *list)
            for (const Line& l : lines)
                if (same(l.file, mod) && isOff(l)) {
                    endSearch();
                    return "The culprit search stopped: " + mod + " is set aside, because " + whyOf(l) +
                           ". If the problem is still there, type \"culprit start\" again.";
                }
    if (c.crashed == c.round) {
        culpritAnswer(c, true);
        say = "The last start crashed, so it counts as bad. ";
        if (c.end != CulpritEnd::searching) return say + closeSearch(c, "This start");
    } else if (c.ran == c.round) {  // the same mods again: a hang or a closed game answers nothing by itself
        say = "The last start got no answer, so this one runs the same mods. If the game hung or closed by itself, " +
              (g_safeKeyName.empty() ? std::string("set mode=1 under [safe] in ViceHook.ini, start the game")
                                     : "hold " + g_safeKeyName + " while the game starts") +
              " and type \"culprit bad\". ";
    }
    for (const std::string& mod : searchable())  // added since the search began: off, or it could hide what is at fault
        if (!has(c.suspects, mod) && !has(c.cleared, mod) && !has(c.dropped, mod)) c.dropped.push_back(mod);
    for (auto* list : {&c.suspects, &c.dropped}) list->erase(std::remove_if(list->begin(), list->end(), gone), list->end());
    if (c.suspects.empty()) {
        endSearch();
        return say + "The culprit search stopped: the mods it still had to try are gone from the mods folder.";
    }
    c.ran = c.round;
    if (!saveSearch(c)) {
        g_roundLive = 0;
        return "The culprit search can't write ViceHook-culprit.txt in the mods folder, so every mod is on.";
    }
    g_round = c;
    g_roundLive = c.round;
    const int more = culpritLeft(c) - 1;
    return say + "Culprit search, start " + std::to_string(c.round) + ": " + count(offNow(c), "mod is", "mods are") + " off, " +
           (more > 0 ? "at most " + count(static_cast<size_t>(more), "start", "starts") + " after this one. " : "the last start. ") + kAnswer;
}
}  // namespace

std::string modGuardStart(const std::wstring& dir, const std::wstring& copies, HMODULE self,
                          DWORD(WINAPI* name)(HMODULE, LPWSTR, DWORD)) {
    std::lock_guard<std::mutex> lock(g_guardLock);
    g_guardRun.clear();
    g_guardOn.clear();
    g_guardCopies = copies;
    g_guardSelf = self;
    g_guardName = name;
    g_guardDir = dir;
    g_round = {};
    g_roundLive = 0;
    if (dir.empty()) g_safe = false;
    return dir.empty() ? "" : g_safe ? waitingSearch() : runSearch();
}

bool modGuardSafeLook(const std::wstring& ini, int key, bool (*down)(int)) {
    if (g_safe) return true;
    if (GetPrivateProfileIntW(L"safe", L"mode", 0, ini.c_str())) {
        vhLog("safe mode: on (ViceHook.ini [safe] mode=1)");
        return g_safe = true;
    }
    if (key && down(key)) {
        vhLog("safe mode: on for this start (its key was held)");
        return g_safe = true;
    }
    return false;
}

bool modGuardSafeMode() { return g_safe; }

void modGuardSafeKey(const std::string& name) { g_safeKeyName = name; }

std::string modGuardSafeSet(bool on) {
    if (g_guardDir.empty()) return "safe mode isn't ready yet";
    if (!WritePrivateProfileStringW(L"safe", L"mode", on ? L"1" : L"0", iniPath().c_str()))
        return "ViceHook.ini couldn't be written: set mode=" + std::string(on ? "1" : "0") + " under [safe] in it yourself";
    if (on) return "safe mode is on from the next start: no plugin and no Lua mod is loaded until \"mods safe off\"";
    return "safe mode is off from the next start";
}

std::string modGuardCulprit(const std::string& word) {
    if (g_guardDir.empty()) return "the culprit search isn't ready yet";
    std::lock_guard<std::mutex> lock(g_guardLock);
    Culprit c = culpritRead(slurp(searchPath()));
    if (word == "start") {
        if (c.round) return "a search is going already: \"culprit\" shows it, \"culprit stop\" ends it";
        const std::vector<std::string> mods = searchable();
        if (mods.empty()) return "there is no mod to look through: only ViceMenu and ViceLua, or none";
        c = culpritBegin(mods);
        if (!saveSearch(c)) return "ViceHook-culprit.txt couldn't be written in the mods folder: no search";
        return "looking through " + count(mods.size(), "mod", "mods") + ", at most " +
               count(static_cast<size_t>(culpritLeft(c)), "start", "starts") + ". " + restart() + ": it says what to do";
    }
    if (!c.round) return "no search is going: \"culprit start\" looks for the mod behind a problem by leaving half of them out of each start";
    if (word == "stop") {
        endSearch();
        return "the search is over, and every mod is back from the next start";
    }
    const bool bad = word == "bad";
    if (c.ran < c.round)
        return bad || word == "good" ? "that start is answered already. " + restart()
                                     : "start " + std::to_string(c.round) + " is next, at most " +
                                           count(static_cast<size_t>(culpritLeft(c)), "start", "starts") + " to go. " + restart();
    if (c.crashed == c.round && word.empty())
        return "start " + std::to_string(c.round) + " crashed, so it counts as bad. " + restart();
    if (!bad && word != "good") {
        std::string off;
        for (const auto* list : {&c.suspects, &c.dropped})
            for (const std::string& m : *list)
                if (culpritHolds(c, m)) off += (off.empty() ? "" : ", ") + m;
        return "start " + std::to_string(c.round) + ", with these off: " + (off.empty() ? "none" : off) + ". " + kAnswer;
    }
    culpritAnswer(c, bad);
    g_roundLive = 0;
    if (c.end != CulpritEnd::searching) return closeSearch(c, "The next start");
    if (!saveSearch(c)) return "ViceHook-culprit.txt couldn't be written in the mods folder: try that again";
    return "noted: " + count(c.suspects.size(), "mod", "mods") + " left, at most " +
           count(static_cast<size_t>(culpritLeft(c)), "start", "starts") + " to go. " + restart();
}

std::string modGuardCrash(const void* at) {
    if (const int round = g_roundLive)  // any crash answers the search's start, wherever it was
        if (FILE* f = _wfopen(searchPath().c_str(), L"ab")) fprintf(f, "crashed|%d\n", round), fclose(f);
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
    return blame(at, "script", l) && !isHost(l.file) && setAside(l);
}

bool modGuardStrikes(const std::wstring& file, const char* what) {
    const std::string name = narrow(file);
    if (g_guardDir.empty() || name.empty() || isHost(name)) return false;
    return setAside({name, stampOf(g_guardDir + L"\\" + file), "faults", timeNow(), what});
}

ModAside modGuardCheck(const std::wstring& file, std::string& why, bool look) {
    if (g_guardDir.empty()) return ModAside::no;
    if (g_safe) return why = "safe mode is on", ModAside::held;
    const std::string name = narrow(file);
    std::lock_guard<std::mutex> lock(g_guardLock);
    if (has(g_guardOn, name)) return ModAside::no;
    std::vector<Line> lines = readLines();
    for (const Line& l : lines) {
        if (!same(l.file, name)) continue;
        const Line found = l;
        const bool again = look ? has(g_guardRun, name) : take(g_guardRun, name);
        const bool changed = found.stamp != "-" && found.stamp != stampOf(g_guardDir + L"\\" + file);
        const bool host = isHost(name) && found.kind != "search";
        if (!again && !changed && !host) return why = whyOf(found), ModAside::aside;
        if (look) break;
        drop(lines, name);
        writeLines(lines);
        if (changed) vhLog("plugin %s was set aside, but its file has changed since: loaded again", name.c_str());
        if (host && !changed) return why = whyOf(found), ModAside::host;
        break;
    }
    if (culpritHolds(g_round, name)) return why = "the culprit search has it off for this start", ModAside::held;
    return ModAside::no;
}

int modGuardTurnOn(const std::string& file) {
    if (g_guardDir.empty()) return 0;
    std::lock_guard<std::mutex> lock(g_guardLock);
    std::vector<Line> lines = readLines();
    if (has(g_guardOn, file) || !drop(lines, file)) return 0;
    if (writeLines(lines)) {
        vhLog("plugin %s turned back on: the next plugin load tries it again", file.c_str());
        return 1;
    }
    g_guardOn.push_back(file);
    vhLog("plugin %s turned back on for this run only: the next start leaves it out again", file.c_str());
    return 2;
}

std::vector<std::string> modGuardList() {
    std::vector<std::string> out;
    if (g_guardDir.empty()) return out;
    std::lock_guard<std::mutex> lock(g_guardLock);
    for (const Line& l : readLines())
        if (!has(g_guardOn, l.file)) out.push_back(l.file + ": " + whyOf(l));
    return out;
}
