// A mod's own .ini and its own log (B87): configGet..., configSet and modLog (src/modfiles.cpp), and vh.config and
// vh.log_file through them. The first look at an .ini reads it on the calling thread; everything after that, reads,
// saves and log lines, is done by one worker thread, so no game thread waits for the disk. A plugin reload does wait: it
// saves the waiting keys itself.
//
// The .ini: its text is kept here with the changed keys in it, and those keys wait to be saved. The worker looks at the
// file's time and size twice a second and reads a change once it has held for two looks (one that is half written is
// left alone). A save starts from the text on disk, never from an older one: when the file has moved since it was read,
// it is read again first and the waiting keys are put on that text, so a hand edit of another key stays.
//
// The log: lines wait in memory (1 MB at most, then they are counted and left out) and the worker adds them to the end
// of the file, which it opens for each batch. At 1 MB the file becomes <name>.old.log.
#pragma once
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../menu/settings.h"

class ModFiles {
public:
    using Say = void (*)(const std::string&);  // a line for ViceHook.log
    static constexpr size_t kMaxIni = 4u << 20;
    static constexpr size_t kMaxLog = 1u << 20;      // of a log file, and of the lines that wait for it
    static constexpr ULONGLONG kLook = 500, kDelay = 250, kRetry = 5000, kBatch = 200;  // ms: between looks, a save after a set, a failed save's next try, between writes to a log

    // THREAD false (tests): nothing runs by itself, the test calls step
    explicit ModFiles(Say say, bool thread = true) : say_(say), threaded_(thread) {}

    // A full path to a file a mod may have here: EXT is ".ini" or ".log". ViceHook's and ViceMenu's own files, and the
    // manifests, are refused.
    static bool pathOk(const std::wstring& path, const wchar_t* ext) {
        const size_t slash = path.find_last_of(L"\\/");
        if (slash == std::wstring::npos || path.size() >= 1024) return false;
        for (size_t at = 1; (at = path.find(L"..", at)) != std::wstring::npos; at++)  // a folder "..", not a name with two points
            if (wcschr(L"\\/", path[at - 1]) && path[at + 2] && wcschr(L"\\/", path[at + 2])) return false;
        if (!(path[1] == L':' && (path[2] == L'\\' || path[2] == L'/')) && path.compare(0, 2, L"\\\\") != 0) return false;
        const std::wstring name = path.substr(slash + 1);
        if (name.size() < 5 || _wcsicmp(name.c_str() + name.size() - 4, ext) != 0) return false;
        const std::wstring stem = name.substr(0, name.size() - 4);
        if (stem.find(L':') != std::wstring::npos) return false;
        for (const wchar_t* own : {L"ViceHook", L"ViceMenu", L"manifest"})
            if (_wcsicmp(stem.c_str(), own) == 0) return false;
        return stem.size() < 9 || _wcsicmp(stem.c_str() + stem.size() - 9, L".manifest") != 0;
    }

    bool get(const std::wstring& path, const std::string& section, const std::string& key, std::string* out) {
        std::unique_lock<std::mutex> l(m_);
        return vm::iniFind(config(path, l).ini, section, key, out);
    }
    // VALUE null takes the key out. False: a name or a value an .ini can't hold, or a file that can't be written as text.
    bool set(const std::wstring& path, const std::string& section, const std::string& key, const std::string* value) {
        if (!vm::iniNameOk(section, key) || (value && !vm::iniValueOk(*value))) return false;
        std::unique_lock<std::mutex> l(m_);
        Config& c = config(path, l);
        if (c.state == Refused) return false;
        std::string have;
        const bool there = vm::iniFind(c.ini, section, key, &have);
        if (c.state != Unreadable && (value ? there && have == *value : !there)) return true;  // as it is already
        std::string text = vm::iniSet(c.text, section, key, value);
        if (text.size() > kMaxIni) return false;
        c.text.swap(text);
        parse(c);
        Edit e{++edits_, section, key, value ? *value : "", !value};
        bool known = false;
        for (Edit& w : c.waiting)
            if (_stricmp(w.key.c_str(), key.c_str()) == 0 && _stricmp(w.section.c_str(), section.c_str()) == 0) w = e, known = true;
        if (!known) c.waiting.push_back(e);
        if (!c.saveAt) c.saveAt = clock() + kDelay;
        l.unlock();
        cv_.notify_one();
        return true;
    }
    int version(const std::wstring& path) {
        std::unique_lock<std::mutex> l(m_);
        return config(path, l).version;
    }

    // Takes a line: false when the file's lines already fill the memory they may wait in, or this one alone would.
    bool log(const std::wstring& path, const std::string& text) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        std::string line = stamp(t) + text;
        while (line.size() > 26 && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
        line += "\r\n";
        if (line.size() > kMaxLog) return false;  // not counted as left out: nothing may be waiting that would write the count
        bool first = false;
        {
            std::lock_guard<std::mutex> l(m_);
            std::unique_ptr<Log>& g = logs_[path];
            if (!g) g = std::make_unique<Log>(), first = true, start();
            if (g->leftOut || g->bytes + line.size() > kMaxLog) return g->leftOut++, false;
            g->bytes += line.size();
            g->pending.push_back(std::move(line));
        }
        if (first) say_("modLog: lines go to " + shown(path));
        cv_.notify_one();
        return true;
    }

    // Before the plugins are loaded again: files changed on disk are read now, without waiting for two looks, and what
    // waits is written.
    void reread() {
        std::lock_guard<std::mutex> io(io_);
        std::unique_lock<std::mutex> l(m_);
        work(l, clock(), true);
    }
    // For a crash: what waits, written by the caller. Nothing when a lock is held: no waiting as the game dies.
    void flushNow() {
        std::unique_lock<std::mutex> io(io_, std::try_to_lock);
        if (!io.owns_lock()) return;
        std::unique_lock<std::mutex> l(m_, std::try_to_lock);
        if (!l.owns_lock()) return;
        quiet_ = true;  // the crash may have come inside ViceHook.log's own lock
        work(l, clock(), true, 1);
        quiet_ = false;
    }

    // ---- for tests
    void step(ULONGLONG now) {
        std::lock_guard<std::mutex> io(io_);
        std::unique_lock<std::mutex> l(m_);
        work(l, now, false);
    }
    void hold(bool on) {  // the worker waits until it is let go
        { std::lock_guard<std::mutex> l(m_); held_ = on; }
        cv_.notify_one();
    }
    size_t linesWaiting() {
        std::lock_guard<std::mutex> l(m_);
        size_t n = 0;
        for (auto& g : logs_) n += g.second->pending.size();
        return n;
    }
    size_t keysWaiting() {
        std::lock_guard<std::mutex> l(m_);
        size_t n = 0;
        for (auto& c : configs_) n += c.second->waiting.size();
        return n;
    }
    DWORD writer() {  // the thread that wrote a file last
        std::lock_guard<std::mutex> l(m_);
        return writer_;
    }

private:
    enum State { Missing, Ok, Unreadable, Refused };
    struct Stamp {  // of a file; all 0 when there is none
        ULONGLONG time = 0, size = 0;
        bool operator==(const Stamp& o) const { return time == o.time && size == o.size; }
        bool operator!=(const Stamp& o) const { return !(*this == o); }
    };
    struct Edit {
        ULONGLONG id;
        std::string section, key, value;
        bool out;  // taken out
    };
    struct Config {
        State state = Missing;
        std::string disk, text;  // as the file is, and with the waiting keys in it
        vm::Ini ini;             // text, parsed
        std::vector<Edit> waiting;
        Stamp read, seen;  // of the text read last; at the last look
        int looks = 0;     // how many looks SEEN has held for
        int version = 0;
        ULONGLONG saveAt = 0;
        int moves = 0;      // saves in a row that found the file changed
        bool said = false;  // a failure is in ViceHook.log already
    };
    struct Log {
        std::vector<std::string> pending;
        size_t bytes = 0;    // of them
        size_t leftOut = 0;  // lines refused after them
        size_t lost = 0;     // lines before them that could not be written
        bool said = false;
        ULONGLONG writeAt = 0;  // not before then
    };
    struct NoCase {
        bool operator()(const std::wstring& a, const std::wstring& b) const { return _wcsicmp(a.c_str(), b.c_str()) < 0; }
    };

    static ULONGLONG clock() { return GetTickCount64(); }
    static std::string stamp(const SYSTEMTIME& t) {
        char b[40];
        snprintf(b, sizeof(b), "[%04d-%02d-%02d %02d:%02d:%02d.%03d] ", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
                 t.wMilliseconds);
        return b;
    }
    // The file and its folder, for ViceHook.log
    static std::string shown(const std::wstring& path) {
        size_t at = path.find_last_of(L"\\/");
        if (at != std::wstring::npos && at) at = path.find_last_of(L"\\/", at - 1);
        const std::wstring w = path.substr(at == std::wstring::npos ? 0 : at + 1);
        std::string s(w.size() * 3 + 1, '\0');
        const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], static_cast<int>(s.size()), nullptr, nullptr);
        s.resize(n > 0 ? n : 0);
        return s;
    }
    static ULONGLONG u64(DWORD hi, DWORD lo) { return static_cast<ULONGLONG>(hi) << 32 | lo; }
    static bool gone(DWORD e) { return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND; }
    // Opens PATH for its time and size only, which works while another program holds the file
    static HANDLE peek(const std::wstring& path) {
        return CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    static Stamp stampOf(HANDLE h) {
        FILETIME t{};
        LARGE_INTEGER n{};
        GetFileTime(h, nullptr, nullptr, &t), GetFileSizeEx(h, &n);
        return Stamp{u64(t.dwHighDateTime, t.dwLowDateTime), static_cast<ULONGLONG>(n.QuadPart)};
    }
    // Through a handle, so a link gives the time and size of the file it leads to, as readFile does
    static bool stampOf(const std::wstring& path, Stamp* out) {
        *out = Stamp{};
        const HANDLE h = peek(path);
        if (h == INVALID_HANDLE_VALUE) return gone(GetLastError());
        *out = stampOf(h);
        CloseHandle(h);
        return true;
    }
    // The file a link leads to (some mod managers link a mod's files into the game's folder), else PATH: a save that
    // replaced the link would leave the real file as it was. Empty when it can't be told.
    static std::wstring realFile(const std::wstring& path) {
        const DWORD a = GetFileAttributesW(path.c_str());
        if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_REPARSE_POINT)) return path;
        const HANDLE h = peek(path);
        if (h == INVALID_HANDLE_VALUE) return L"";
        wchar_t to[2048];
        const DWORD n = GetFinalPathNameByHandleW(h, to, 2048, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        CloseHandle(h);
        return n && n < 2048 ? std::wstring(to, n) : L"";
    }
    static State readFile(const std::wstring& path, std::string* text, Stamp* st, std::string* why) {
        text->clear(), *st = Stamp{};
        HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            const DWORD e = GetLastError();
            *why = "Windows error " + std::to_string(e);
            return gone(e) ? Missing : Unreadable;
        }
        *st = stampOf(h);
        State s = Ok;
        if (st->size > kMaxIni) {
            s = Refused, *why = "it is over 4 MB";
        } else {
            text->resize(static_cast<size_t>(st->size));
            DWORD n = 0;
            if (!ReadFile(h, &(*text)[0], static_cast<DWORD>(text->size()), &n, nullptr)) s = Unreadable, *why = "Windows error " + std::to_string(GetLastError());
            else if (n != text->size() || stampOf(h) != *st) s = Unreadable, *why = "it was being written";
            else if (text->find('\0') != std::string::npos || text->rfind("\xFF\xFE", 0) == 0 || text->rfind("\xFE\xFF", 0) == 0)
                s = Refused, *why = "it is not UTF-8 text: save it as UTF-8";
        }
        CloseHandle(h);
        return s;
    }
    static void parse(Config& c) { c.ini = vm::Ini::parse(c.text.rfind("\xEF\xBB\xBF", 0) == 0 ? c.text.substr(3) : c.text); }

    // The file's text from the disk, with the waiting keys put on it. Under the lock.
    static void take(Config& c, State s, std::string text, const Stamp& st) {
        c.state = s, c.read = c.seen = st, c.said = false;
        c.disk = std::move(text), c.text = c.disk;
        for (const Edit& e : c.waiting) c.text = vm::iniSet(c.text, e.section, e.key, e.out ? nullptr : &e.value);
        parse(c);
    }
    // The state of PATH's file, read the first time (without the lock)
    Config& config(const std::wstring& path, std::unique_lock<std::mutex>& l) {
        auto it = configs_.find(path);
        if (it != configs_.end()) return *it->second;
        l.unlock();
        auto c = std::make_unique<Config>();
        std::string text, why;
        Stamp st;
        const State s = readFile(path, &text, &st, &why);
        if (s == Ok || s == Missing) take(*c, s, std::move(text), st);
        else c->state = s, c->read = s == Refused ? st : Stamp{~0ull, ~0ull}, c->said = true;
        if (c->said) say_(shown(path) + " can't be read (" + why + "): its keys have their defaults until it can");
        l.lock();
        std::unique_ptr<Config>& slot = configs_[path];
        if (!slot) slot = std::move(c), start();  // else another thread was first
        cv_.notify_one();
        return *slot;
    }

    void start() {  // under the lock
        if (threaded_ && !started_) started_ = true, std::thread([this] { run(); }).detach();
    }
    void run() {
        for (;;) {
            {
                std::unique_lock<std::mutex> l(m_);
                for (;;) {
                    const ULONGLONG now = clock(), at = held_ ? ~0ull : due();
                    if (at <= now) break;
                    if (at == ~0ull) cv_.wait(l);
                    else cv_.wait_for(l, std::chrono::milliseconds(at - now));
                }
            }
            std::lock_guard<std::mutex> io(io_);
            std::unique_lock<std::mutex> l(m_);
            work(l, clock(), false);
        }
    }
    ULONGLONG due() const {  // when there is something to do next; ~0 when nothing is known yet
        ULONGLONG at = configs_.empty() ? ~0ull : nextLook_;
        for (auto& g : logs_)
            if (!g.second->pending.empty()) at = std::min(at, g.second->writeAt);
        for (auto& c : configs_)
            if (!c.second->waiting.empty()) at = std::min(at, c.second->saveAt);
        return at;
    }

    // One round, with io_ and the lock L held; L is let go around each touch of the disk. No entry is ever taken out of the
    // maps, so the loops hold. NOW_ALL: every file is looked at and written, whatever its time. TRIES: for a rename.
    void work(std::unique_lock<std::mutex>& l, ULONGLONG now, bool nowAll, int tries = 10) {
        for (auto& g : logs_)
            if (nowAll || now >= g.second->writeAt) writeLog(g.first, *g.second, now, l);
        const bool looks = nowAll || now >= nextLook_;
        if (looks) nextLook_ = now + kLook;
        for (auto& c : configs_) {
            const Stamp before = c.second->read;
            if (looks) look(c.first, *c.second, nowAll, l);
            if (nowAll && c.second->read != before) {  // read at first sight, so it may be half written: not saved over yet
                if (!c.second->waiting.empty()) c.second->saveAt = now + 2 * kLook;
                continue;
            }
            if (!c.second->waiting.empty() && (nowAll || now >= c.second->saveAt)) save(c.first, *c.second, now, tries, l);
        }
    }

    void look(const std::wstring& path, Config& c, bool atOnce, std::unique_lock<std::mutex>& l) {
        const Stamp read = c.read;
        Stamp now, st;
        std::string text, why;
        l.unlock();
        const bool known = stampOf(path, &now);
        l.lock();
        if (!known) return;
        if (now == read) return c.seen = now, void();
        if (now != c.seen) {
            c.seen = now, c.looks = 1;
            if (!atOnce) return;
        } else {
            c.looks++;
        }
        if (now.time && !now.size && (atOnce || c.looks < 6)) return;  // emptied: about to be written, unless it stays so
        l.unlock();
        const State s = readFile(path, &text, &st, &why);
        l.lock();
        if (s == Ok || s == Missing) {
            if (st != now) return;  // moved again
            const bool changed = text != c.disk || c.state == Unreadable;
            take(c, s, std::move(text), st);
            if (changed) c.version++;
        } else if (s == Refused || c.looks > 4) {  // the values stay as they were
            if (s == Refused) c.state = s, c.read = st;
            if (!c.said) tell(l, c.said, shown(path) + " can't be read (" + why + "): its old values stay");
        }
    }

    void save(const std::wstring& path, Config& c, ULONGLONG now, int tries, std::unique_lock<std::mutex>& l) {
        if (c.state == Unreadable || c.state == Refused) return void(c.saveAt = now + kLook);
        const std::string text = c.text;
        const Stamp read = c.read;
        const ULONGLONG upTo = edits_;
        l.unlock();
        Stamp at, saved;
        DWORD err = 0;
        bool moved = !stampOf(path, &at) || at != read, ok = false;
        if (!moved) {
            const std::wstring to = realFile(path), tmp = to + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
            CreateDirectoryW(path.substr(0, path.find_last_of(L"\\/")).c_str(), nullptr);
            err = to.empty() ? ERROR_CANT_RESOLVE_FILENAME : writeNew(tmp, text);
            if (!err && !stampOf(tmp, &saved)) err = GetLastError();
            for (int i = 0; !err && !ok && i < tries; i++) {
                if (i) Sleep(20);  // a virus scanner can hold the old file for a moment
                if ((moved = !stampOf(path, &at) || at != read)) break;
                ok = MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
                if (ok) break;
                const DWORD e = GetLastError();
                if ((e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION) || i + 1 == tries) err = e;
            }
            if (!ok && !to.empty()) DeleteFileW(tmp.c_str());
        }
        l.lock();
        writer_ = GetCurrentThreadId();
        if (ok) {
            c.read = c.seen = saved, c.disk = text, c.state = Ok, c.said = false, c.saveAt = 0, c.moves = 0;
            for (size_t i = c.waiting.size(); i-- > 0;)
                if (c.waiting[i].id <= upTo) c.waiting.erase(c.waiting.begin() + static_cast<ptrdiff_t>(i));
            if (!c.waiting.empty()) c.saveAt = now + kDelay;
        } else if (moved) {
            c.saveAt = now + (++c.moves < 100 ? 50 : kRetry);  // changed outside: a look reads it first
            if (c.moves == 100) tell(l, c.said, shown(path) + " keeps changing or can't be looked at: " + std::to_string(c.waiting.size()) + " changed key(s) wait");
        } else {
            c.saveAt = now + kRetry;
            if (!c.said)
                tell(l, c.said, shown(path) + " can't be written (Windows error " + std::to_string(err) + "): " +
                                    std::to_string(c.waiting.size()) + " changed key(s) wait");
        }
    }
    static DWORD writeNew(const std::wstring& path, const std::string& text) {
        HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return GetLastError();
        DWORD e = put(h, text);
        // On the disk before it takes the old file's place: else a power cut can leave the .ini empty
        if (!e && !FlushFileBuffers(h)) {
            e = GetLastError();
            if (e == ERROR_INVALID_FUNCTION || e == ERROR_NOT_SUPPORTED || e == ERROR_CALL_NOT_IMPLEMENTED) e = 0;  // a drive that has no flush
        }
        CloseHandle(h);
        if (e) DeleteFileW(path.c_str());
        return e;
    }
    static DWORD put(HANDLE h, const std::string& s) {
        DWORD n = 0;
        if (!WriteFile(h, s.data(), static_cast<DWORD>(s.size()), &n, nullptr)) return GetLastError();
        return n == s.size() ? 0 : ERROR_DISK_FULL;
    }

    void writeLog(const std::wstring& path, Log& g, ULONGLONG now, std::unique_lock<std::mutex>& l) {
        if (g.pending.empty()) return;
        std::vector<std::string> lines;
        lines.swap(g.pending);
        const size_t before = g.lost, after = g.leftOut, count = lines.size(), bytes = g.bytes;
        g.lost = g.leftOut = g.bytes = 0;
        l.unlock();
        std::vector<std::string> notes;
        SYSTEMTIME t;
        GetLocalTime(&t);
        auto note = [&](size_t n) { return stamp(t) + "(" + std::to_string(n) + " line(s) left out)\r\n"; };
        if (before) lines.insert(lines.begin(), note(before));
        if (after) lines.push_back(note(after));
        bool opened = false;
        DWORD err = 0;
        const size_t done = append(path, lines, &opened, &err);
        l.lock();
        writer_ = GetCurrentThreadId();
        g.writeAt = now + (done == lines.size() ? kBatch : kLook);
        if (done == lines.size()) return void(g.said = false);
        if (!opened) {  // held by another program: they wait on, before the newer ones
            if (before) lines.erase(lines.begin());
            if (after) lines.pop_back();
            g.lost += before;
            if (after) {  // the ones that came meanwhile are left out too, or they would stand before the gap
                g.leftOut += after + g.pending.size(), g.pending.clear(), g.bytes = 0;
            }
            lines.insert(lines.end(), std::make_move_iterator(g.pending.begin()), std::make_move_iterator(g.pending.end()));
            g.pending = std::move(lines), g.bytes += bytes;
        } else {
            const size_t first = before ? 1 : 0;
            g.lost += (done < first ? before : 0) + (count - (done > first ? std::min(done - first, count) : 0)) + after;
        }
        if (!g.said)
            tell(l, g.said, shown(path) + (opened ? " is full and can't become its .old.log (Windows error " : " can't be opened (Windows error ") +
                                std::to_string(err) + (opened ? "): new lines are left out" : "): its lines wait"));
    }
    // Adds LINES to the end of PATH, which moves to its .old.log when it is full; returns how many are in.
    static size_t append(const std::wstring& path, const std::vector<std::string>& lines, bool* opened, DWORD* err) {
        size_t done = 0;
        while (done < lines.size()) {
            auto open = [&path] {
                return CreateFileW(path.c_str(), FILE_APPEND_DATA | SYNCHRONIZE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                   OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            };
            HANDLE h = open();
            if (h == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PATH_NOT_FOUND) {
                CreateDirectoryW(path.substr(0, path.find_last_of(L"\\/")).c_str(), nullptr);
                h = open();
            }
            if (h == INVALID_HANDLE_VALUE) return *err = GetLastError(), done;
            *opened = true;
            LARGE_INTEGER size{};
            GetFileSizeEx(h, &size);
            size_t at = static_cast<size_t>(size.QuadPart), next = done;
            std::string batch;
            while (next < lines.size() && (at + batch.size() == 0 || at + batch.size() + lines[next].size() <= kMaxLog)) batch += lines[next++];
            const DWORD e = batch.empty() ? 0 : put(h, batch);
            CloseHandle(h);
            if (e) return *err = e, done;
            done = next;
            if (done == lines.size()) break;
            if (!MoveFileExW(path.c_str(), (path.substr(0, path.size() - 4) + L".old.log").c_str(), MOVEFILE_REPLACE_EXISTING))
                return *err = GetLastError(), done;
        }
        return done;
    }
    void tell(std::unique_lock<std::mutex>& l, bool& said, const std::string& line) {  // once, without the lock
        if (quiet_) return;
        said = true;
        l.unlock();
        say_(line);
        l.lock();
    }

    const Say say_;
    const bool threaded_;
    std::mutex io_, m_;  // the disk is touched under io_ (but for a file's first read), the state under m_; io_ first
    std::condition_variable cv_;
    std::map<std::wstring, std::unique_ptr<Config>, NoCase> configs_;
    std::map<std::wstring, std::unique_ptr<Log>, NoCase> logs_;
    ULONGLONG edits_ = 0, nextLook_ = 0;
    bool started_ = false, held_ = false, quiet_ = false;
    DWORD writer_ = 0;
};