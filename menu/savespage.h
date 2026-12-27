// ViceMenu's Save backups page: what ViceHook's saves calls answered, which line and buttons the page shows for it, the
// question before a restore, and the notice after one. No game and no ViceHook call here, so tests/settingstest.cpp
// checks it. The page itself, its texts and the thread that asks ViceHook are in menu/pages/saves.cpp.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "modlist.h"  // jsonField

namespace vm {

enum class SaveState { Off = -1, Idle = 0, Busy = 1, Pending = 2, Finishing = 3, Asking = 4 };  // VH_SAVES_...
struct SavesInfo {
    std::string saves, queued, last;  // the save folder, the queued copy's id, what the last start or call did
    bool operator==(const SavesInfo& o) const { return saves == o.saves && queued == o.queued && last == o.last; }
    bool operator!=(const SavesInfo& o) const { return !(*this == o); }
};
struct SaveCopy {
    std::string id, time;  // time: YYYYMMDD-HHMMSS, the PC's own time
    bool before = false;   // made from the saves a restore set aside
    std::vector<std::string> saves;
    bool operator==(const SaveCopy& o) const { return id == o.id && time == o.time && before == o.before && saves == o.saves; }
    bool operator!=(const SaveCopy& o) const { return !(*this == o); }
};

inline SaveState saveState(int s) { return s < -1 || s > 4 ? SaveState::Busy : static_cast<SaveState>(s); }

inline SavesInfo parseSavesInfo(const std::string& text) {
    SavesInfo out;
    std::string* part[] = {&out.saves, &out.queued, &out.last};
    size_t at = 0;
    for (std::string* p : part) {
        const size_t end = text.find('\n', at);
        *p = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (end == std::string::npos) break;
        at = end + 1;
    }
    return out;
}

// savesList's lines. A line without an id is left out: nothing could be put back by it.
inline std::vector<SaveCopy> parseSavesList(const std::string& text) {
    std::vector<SaveCopy> out;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        SaveCopy c;
        c.id = jsonField(line, "id");
        c.time = jsonField(line, "time");
        c.before = line.find("\"before\": true") != std::string::npos;
        if (size_t p = line.find("\"saves\": ["); p != std::string::npos)
            for (p += 10; p < line.size() && line[p] != ']'; p++) {
                if (line[p] != '"') continue;
                std::string name;
                for (p++; p < line.size() && line[p] != '"'; p++) {
                    if (line[p] == '\\' && p + 1 < line.size()) p++;
                    name += line[p];
                }
                c.saves.push_back(name);
            }
        if (!c.id.empty()) out.push_back(std::move(c));
    }
    return out;
}

// ---- The page's line, buttons and result ----
enum class SavesLine { Reading, Off, Idle, Busy, Pending, Unreadable, Finishing, Asking };
struct SavesView {
    SavesLine line = SavesLine::Reading;
    bool backUp = false, cancel = false, putIn = false;  // buttons. putIn: the queued copy's question again
    bool choose = false;                                 // the copies can be chosen: not while one is queued
};
// WORKING: a call of the player's is on its way to ViceHook.
inline SavesView savesView(bool known, bool working, SaveState s, const SavesInfo& info) {
    if (!known) return {};
    if (working || s == SaveState::Busy) return {SavesLine::Busy};
    switch (s) {
        case SaveState::Idle: return {SavesLine::Idle, true, false, false, true};
        case SaveState::Pending:
            if (info.queued.empty()) return {SavesLine::Unreadable, false, true, false, false};
            return {SavesLine::Pending, true, true, false, false};
        case SaveState::Finishing: return {SavesLine::Finishing};
        case SaveState::Asking: return {SavesLine::Asking, true, true, true, false};
        default: return {SavesLine::Off};
    }
}

// The results the page says in the player's language. Text: any other, shown as ViceHook wrote it.
enum class SavesSaid { Nothing, Made, Same, NotMade, Queued, Cancelled, BackInPlace, Text };
inline SavesSaid savesSaid(const std::string& last) {
    auto ends = [&](const char* s) {
        const std::string t = s;
        return last.size() >= t.size() && last.compare(last.size() - t.size(), t.size(), t) == 0;
    };
    if (last.empty()) return SavesSaid::Nothing;
    if (last == "a new copy is made") return SavesSaid::Made;
    if (last == "nothing is new since the last copy") return SavesSaid::Same;
    if (last == "no copy made, ViceHook.log says why") return SavesSaid::NotMade;
    if (last == "the restore is cancelled") return SavesSaid::Cancelled;
    if (last.rfind("the copy ", 0) == 0 && ends(" is put in at the next start")) return SavesSaid::Queued;
    if (last.rfind("the copy ", 0) == 0 && ends(" is back in place")) return SavesSaid::BackInPlace;
    return SavesSaid::Text;
}

// ---- The notice after the restart ----
// The start left the saves set aside, so a save made now is made in their place: src/savebackup.cpp Applied::Stuck.
inline bool savesStuck(const SavesInfo& info) { return info.last.rfind("the saves are ", 0) == 0; }
// True when this start has something to say about a restore. TOLD is kept in ViceMenu.ini: a restore that still waits
// is told once, not at every start, but saves that are set aside are told every time. One that ended is told at the
// start that ended it: the next start's text is empty.
inline bool savesNotice(SaveState s, const SavesInfo& info, std::string& told) {
    if (s == SaveState::Busy) return false;
    if (savesStuck(info)) return told.clear(), true;
    const auto starts = [&](const char* t) { return info.last.rfind(t, 0) == 0; };
    const bool restore = starts("the copy ") || starts("the restore ");
    if (!restore) {  // nothing to say, a copy's own text, or (Off) why the folder is not known
        if (s == SaveState::Idle) told.clear();
        return false;
    }
    if (s == SaveState::Idle) {
        told.clear();
        return true;
    }
    const std::string now = (info.queued.empty() ? "?" : info.queued) + " " + std::to_string(static_cast<int>(s));
    if (told == now) return false;
    told = now;
    return true;
}

// ---- When to ask ViceHook, and the question ----
struct SavesJob {
    enum Call { None, BackUp, Restore, Cancel } call = None;
    std::string id;
    bool list = false;  // read the list too
};
struct SavesGot {
    SaveState state = SaveState::Busy;
    SavesInfo info;
    bool listed = false;
    std::vector<SaveCopy> copies;
};
constexpr uint64_t kSavesEvery = 500;  // ms between two looks

struct SavesDesk {
    SaveState state = SaveState::Busy;
    SavesInfo info;
    std::vector<SaveCopy> copies;
    bool known = false;     // ViceHook answered at least once
    bool haveList = false;
    bool dirty = true;      // the page has something new to show
    bool starting = false;  // the start's result is still to come: look until ViceHook is done with it
    std::string ask;        // the copy the question is about

    void opened() { wantList_ = true; at_ = 0; }
    bool working() const { return want_.call != SavesJob::None || (running_ && call_ != SavesJob::None); }
    SavesView view() const { return savesView(known, working(), state, info); }

    void choose(const std::string& id) {
        const SavesView v = view();
        if (v.choose || (v.putIn && id == info.queued)) ask = id;
    }
    void no() { ask.clear(); }
    bool yes() {
        const std::string id = ask;
        ask.clear();
        return !id.empty() && call(SavesJob::Restore, id);
    }
    bool backUp() { return view().backUp && call(SavesJob::BackUp, {}); }
    bool cancel() { return view().cancel && call(SavesJob::Cancel, {}); }

    // The next job for the worker thread, one at a time. OPEN: the page or its question is shown.
    bool next(uint64_t now, bool open, SavesJob& job) {
        if (running_) return false;
        if (want_.call == SavesJob::None && !((open || starting) && (!at_ || now - at_ >= kSavesEvery))) return false;
        job = want_;
        want_ = {};
        job.list = open && wantList_ && job.call == SavesJob::None;
        if (job.list) wantList_ = false;
        if (job.call != SavesJob::None) wantList_ = true;
        call_ = job.call;
        at_ = now ? now : 1;
        running_ = true;
        return true;
    }
    void got(SavesGot g) {
        const bool was = working();
        running_ = false;
        if (g.listed) {
            if (!haveList || g.copies != copies) dirty = true;
            copies = std::move(g.copies);
            haveList = true;
        }
        if (known && (g.state != state || !(g.info == info))) wantList_ = true;
        if (!known || g.state != state || !(g.info == info) || was) dirty = true;
        known = true;
        state = g.state;
        info = std::move(g.info);
    }
    void failed() {  // no thread for the job
        running_ = false;
        if (call_ == SavesJob::None) wantList_ = true;
        dirty = true;
    }

private:
    bool call(SavesJob::Call c, const std::string& id) {
        if (working()) return false;
        want_ = {c, id, false};
        return dirty = true;
    }
    SavesJob want_;
    SavesJob::Call call_ = SavesJob::None;
    bool running_ = false, wantList_ = true;
    uint64_t at_ = 0;
};

// ---- Words ----
struct SaveTime { int y = 0, m = 0, d = 0, h = 0, min = 0; bool ok = false; };
inline SaveTime saveTime(const std::string& s) {  // YYYYMMDD-HHMMSS
    SaveTime t;
    if (s.size() != 15 || s[8] != '-') return t;
    for (size_t i = 0; i < s.size(); i++)
        if (i != 8 && (s[i] < '0' || s[i] > '9')) return t;
    auto n = [&](size_t at, size_t len) { return atoi(s.substr(at, len).c_str()); };
    t = {n(0, 4), n(4, 2), n(6, 2), n(9, 2), n(11, 2), true};
    t.ok = t.m >= 1 && t.m <= 12 && t.d >= 1 && t.d <= 31 && t.h < 24 && t.min < 60;
    return t;
}
inline int dayNumber(int y, int m, int d) {  // days in a row, so yesterday is one less over months and years too
    y -= m <= 2;
    const int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy;
}
enum class SaveDay { Today, Yesterday, Other };
inline SaveDay saveDay(const SaveTime& t, const SaveTime& now) {
    const int ago = dayNumber(now.y, now.m, now.d) - dayNumber(t.y, t.m, t.d);
    return ago == 0 ? SaveDay::Today : ago == 1 ? SaveDay::Yesterday : SaveDay::Other;
}
inline std::string saveClock(const SaveTime& t, bool twelve) {
    char b[32];
    if (twelve) snprintf(b, sizeof(b), "%d:%02d %s", t.h % 12 ? t.h % 12 : 12, t.min, t.h < 12 ? "AM" : "PM");
    else snprintf(b, sizeof(b), "%d:%02d", t.h, t.min);
    return b;
}
inline std::string saveDate(const SaveTime& t) {
    char b[48];
    snprintf(b, sizeof(b), "%04d-%02d-%02d", t.y, t.m, t.d);
    return b;
}

// The UTF-8 character at S[I]: its bytes, and how wide it is drawn (2 for Chinese, Japanese and Korean).
inline size_t charAt(const std::string& s, size_t i, int& wide) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (i + n > s.size()) n = s.size() - i;
    wide = n == 4 || (n == 3 && c >= 0xE3) || (n == 3 && c == 0xE1 && static_cast<unsigned char>(s[i + 1]) == 0x84) ? 2 : 1;
    return n;
}
inline int textCols(const std::string& s) {
    int cols = 0, w = 0;
    for (size_t i = 0; i < s.size(); i += charAt(s, i, w), cols += w) {}
    return cols;
}
// S in lines of at most COLS: at a space, else beside a wide character, else (a path) in the middle of the word.
inline std::vector<std::string> wrapText(const std::string& s, int cols) {
    std::vector<std::string> out;
    size_t from = 0;
    while (from < s.size()) {
        size_t i = from, cut = 0;
        int used = 0;
        while (i < s.size()) {
            int w = 0;
            const size_t n = charAt(s, i, w);
            if (s[i] == ' ' || (w == 2 && i > from)) cut = i;
            if (used + w > cols) break;
            used += w, i += n;
        }
        if (i >= s.size()) cut = s.size();
        else if (!cut || cut <= from) cut = i > from ? i : from + 1;
        out.push_back(s.substr(from, cut - from));
        for (from = cut; from < s.size() && s[from] == ' ';) from++;
    }
    return out;
}
// "Player, SARC0001 +3": as many names as fit in COLS, at least one.
inline std::string fitNames(const std::vector<std::string>& names, int cols) {
    std::string out;
    size_t i = 0;
    for (; i < names.size(); i++) {
        const std::string more = (i ? ", " : "") + names[i];
        if (i && textCols(out + more) + (i + 1 < names.size() ? 4 : 0) > cols) break;
        out += more;
    }
    if (i < names.size()) out += " +" + std::to_string(names.size() - i);
    return out;
}
// A copy's row: LABEL with the names that fit in COLS after it, or LABEL alone when not one does. The question page has them all.
inline std::string copyRow(const std::string& label, const std::vector<std::string>& names, int cols) {
    const std::string row = label + ": " + fitNames(names, cols - textCols(label) - 2);
    return names.empty() || textCols(row) > cols ? label : row;
}

}  // namespace vm
