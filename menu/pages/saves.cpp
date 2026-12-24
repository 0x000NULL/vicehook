// ViceMenu: Main > Mods > Save backups. ViceHook's copies of the saves: the last one, a new one, and putting one back at
// the next start. Included by menu.cpp before pages/modlist.cpp and built as part of it.
//
// ViceHook's saves calls read files, so none runs on the script thread, which also draws the menu. One short thread at a
// time makes them and leaves its answer for tickSaves. What the page shows and when it asks is in menu/savespage.h.

struct SavesCalls {
    decltype(&::savesState) state = hookProc<decltype(::savesState)>("savesState");
    decltype(&::savesInfo) info = hookProc<decltype(::savesInfo)>("savesInfo");
    decltype(&::savesList) list = hookProc<decltype(::savesList)>("savesList");
    decltype(&::savesBackup) backup = hookProc<decltype(::savesBackup)>("savesBackup");
    decltype(&::savesRestore) restore = hookProc<decltype(::savesRestore)>("savesRestore");
    decltype(&::savesCancel) cancel = hookProc<decltype(::savesCancel)>("savesCancel");
    bool all() const { return state && info && list && backup && restore && cancel; }
};
const SavesCalls& savesCalls() {
    static const SavesCalls c;
    return c;
}
// A ViceHook without the calls: no link to the page, and nothing here runs.
bool savesThere() { return savesCalls().all(); }

void saveSettings(bool now);
void clampCursors();
std::string g_savesTold;  // ViceMenu.ini [saves] told: the waiting restore the player was told about (vm::savesNotice)
vm::SavesDesk g_saves;
std::mutex g_savesLock;  // guards the two below: the worker writes, tickSaves reads
vm::SavesGot g_savesGot;
bool g_savesDone;

std::string savesText(int (*read)(char*, int)) {
    std::string out(16384, '\0');
    for (;;) {
        const int n = read(out.data(), static_cast<int>(out.size()));
        if (n <= 0) return {};
        if (static_cast<size_t>(n) < out.size()) return out.resize(n), out;
        out.assign(static_cast<size_t>(n) + 4096, '\0');
    }
}

struct SavesTask { vm::SavesJob job; HMODULE self; };
// Holds ViceMenu.asi loaded while it runs: a plugin reload in the middle of a call must not take its code away.
DWORD WINAPI savesThread(void* p) {
    HMODULE self;
    {
        const std::unique_ptr<SavesTask> task(static_cast<SavesTask*>(p));
        self = task->self;
        const SavesCalls& c = savesCalls();
        if (task->job.call == vm::SavesJob::BackUp) c.backup();
        else if (task->job.call == vm::SavesJob::Restore) c.restore(task->job.id.c_str());
        else if (task->job.call == vm::SavesJob::Cancel) c.cancel();
        vm::SavesGot got;
        got.state = vm::saveState(c.state());
        got.info = vm::parseSavesInfo(savesText(c.info));
        if (task->job.list) got.copies = vm::parseSavesList(savesText(c.list)), got.listed = true;
        std::lock_guard<std::mutex> l(g_savesLock);
        g_savesGot = std::move(got);
        g_savesDone = true;
    }
    FreeLibraryAndExitThread(self, 0);
}

constexpr int kSavesCols = 44;  // of a row, as the longest texts of the other pages
void savesLines(std::vector<Item>& to, const std::string& text) {
    for (auto& l : vm::wrapText(text, kSavesCols)) to.push_back(info(l));
}

std::string savesWhen(const std::string& time) {
    const vm::SaveTime t = vm::saveTime(time);
    if (!t.ok) return time;
    SYSTEMTIME n;
    GetLocalTime(&n);
    const std::string clock = vm::saveClock(t, !g_lang);  // 9:14 PM in English, 21:14 in the other languages
    switch (vm::saveDay(t, {n.wYear, n.wMonth, n.wDay, n.wHour, n.wMinute, true})) {
        case vm::SaveDay::Today: return trf("today %s", clock.c_str());
        case vm::SaveDay::Yesterday: return trf("yesterday %s", clock.c_str());
        default: return vm::saveDate(t) + " " + clock;
    }
}

const vm::SaveCopy* savesCopy(const std::string& id) {
    for (auto& c : g_saves.copies)
        if (c.id == id) return &c;
    return nullptr;
}

// The question. It opens on No, and Back is a No too.
void buildSavesAsk() {
    Page& p = g_pages[SAVES_ASK_P];
    p = {tr("Put these saves back?"), {}};
    savesLines(p.items, tr("Put these saves back at the next start? Saves made since then are kept as a backup."));
    if (const vm::SaveCopy* c = savesCopy(g_saves.ask)) {
        std::string names;
        for (auto& s : c->saves) names += (names.empty() ? "" : ", ") + s;
        savesLines(p.items, savesWhen(c->time) + ": " + names);
    }
    p.items.push_back(named(action("No, keep my saves", [] {
        g_saves.no();
        if (g_stack.back() == SAVES_ASK_P) g_stack.pop_back();
    }), ""));
    g_cursor.resize(g_pages.size(), 0);
    g_cursor[SAVES_ASK_P] = static_cast<int>(p.items.size()) - 1;
    p.items.push_back(named(action("Yes, put them back", [] {
        if (g_saves.yes() && !g_savesTold.empty()) g_savesTold.clear(), saveSettings(true);  // a new restore, a new notice
        if (g_stack.back() == SAVES_ASK_P) g_stack.pop_back();
    }), ""));
}

void askSaves(const std::string& id) {
    g_saves.choose(id);
    if (g_saves.ask.empty()) return;
    buildSavesAsk();
    g_stack.push_back(SAVES_ASK_P);
}

void buildSaves() {
    Page& p = g_pages[SAVES_P];
    p = {tr("Save backups"), {}};
    g_saves.dirty = false;
    const vm::SavesView v = g_saves.view();
    if (!g_saves.haveList) {
        if (v.line != vm::SavesLine::Off) p.items.push_back(info("Reading the backups..."));
    } else if (g_saves.copies.empty()) {
        p.items.push_back(info("No backups yet"));
    } else {
        const vm::SaveCopy& c = g_saves.copies.front();
        const std::string when = savesWhen(c.time);
        p.items.push_back(info(c.saves.size() == 1 ? trf("Last backup: %s, 1 save", when.c_str())
                                                   : trf("Last backup: %s, %d saves", when.c_str(), static_cast<int>(c.saves.size()))));
    }
    if (v.backUp) p.items.push_back(named(action("Back up now", [] { g_saves.backUp(); }), ""));

    const char* line = nullptr;
    switch (v.line) {
        case vm::SavesLine::Off: line = tr("Off: ViceHook doesn't know the save folder"); break;
        case vm::SavesLine::Busy: line = tr("Working on the backups..."); break;
        case vm::SavesLine::Pending: line = tr("Restart the game to finish"); break;
        case vm::SavesLine::Unreadable: line = tr("The record of the restore can't be read. Cancel the restore to delete it."); break;
        case vm::SavesLine::Finishing: line = tr("The next start finishes the restore. It is too late to cancel it."); break;
        case vm::SavesLine::Asking:
            line = tr("Not put back yet: your saves are newer than your choice, or the PC's clock was set back. Put them back anyway?");
            break;
        default: break;
    }
    if (line) savesLines(p.items, line);
    if (v.line == vm::SavesLine::Pending || v.line == vm::SavesLine::Asking)
        if (const vm::SaveCopy* c = savesCopy(g_saves.info.queued))
            p.items.push_back(info(trf("Chosen backup: %s", savesWhen(c->time).c_str())));
    if (v.putIn) {
        const std::string id = g_saves.info.queued;
        p.items.push_back(named(action("Put the chosen backup back", [id] { askSaves(id); }), ""));
    }
    if (v.cancel) p.items.push_back(named(action("Cancel the restore", [] { g_saves.cancel(); }), ""));

    if (v.line != vm::SavesLine::Reading && v.line != vm::SavesLine::Busy) switch (vm::savesSaid(g_saves.info.last)) {
        case vm::SavesSaid::Made: p.items.push_back(info("A new backup is made")); break;
        case vm::SavesSaid::Same: p.items.push_back(info("Nothing is new since the last backup")); break;
        case vm::SavesSaid::NotMade: p.items.push_back(info("No backup made: ViceHook.log says why")); break;
        case vm::SavesSaid::Cancelled: p.items.push_back(info("The restore is cancelled")); break;
        case vm::SavesSaid::BackInPlace: p.items.push_back(info("Your saves are back in place")); break;
        case vm::SavesSaid::Text: savesLines(p.items, g_saves.info.last); break;  // ViceHook's own words, as in its log
        default: break;                                                           // Queued: the Pending line says it
    }

    const bool pick = v.choose;
    if (!g_saves.copies.empty()) p.items.push_back(info(pick ? "Choose one to put it back:" : "Backups"));
    for (auto& c : g_saves.copies) {
        std::string label = savesWhen(c.time);
        if (c.before) label = trf("%s (before a restore)", label.c_str());
        label += ": " + vm::fitNames(c.saves, kSavesCols - vm::textCols(label) - 2);
        if (v.choose) p.items.push_back(named(action(label, [id = c.id] { askSaves(id); }), ""));
        else p.items.push_back(info(label));
    }
    if (p.items.empty()) p.items.push_back(info("Reading the backups..."));
}

// Something new came in while the page or its question is shown. The highlight stays on its row when lines come or go.
// Copies of one minute have the same text, so it counts how many of them are below: new ones come in above.
void refreshSaves() {
    if (!g_saves.dirty || !g_open || g_stack.empty() || (g_stack.back() != SAVES_P && g_stack.back() != SAVES_ASK_P)) return;
    clampCursors();
    auto& items = g_pages[SAVES_P].items;
    const std::string on = items[g_cursor[SAVES_P]].label;
    auto below = std::count_if(items.begin() + g_cursor[SAVES_P] + 1, items.end(), [&](const Item& it) { return it.label == on; });
    buildSaves();
    for (size_t i = items.size(); i-- > 0;)
        if (items[i].label == on) {
            g_cursor[SAVES_P] = static_cast<int>(i);
            if (!below--) break;
        }
    clampCursors();
}

// The start's result is told by one ViceMenu per game: a plugin reload starts this code again in the same game.
void startSaves() {
    wchar_t was[32] = L"";
    GetEnvironmentVariableW(L"VICEMENU_SAVES_START", was, 32);
    const std::wstring now = std::to_wstring(GetCurrentProcessId());
    g_saves.starting = savesThere() && now != was;
    SetEnvironmentVariableW(L"VICEMENU_SAVES_START", now.c_str());
}

// The script thread, every frame: takes the worker's answer, then starts the next one when it is due.
void tickSaves() {
    if (!savesThere()) return;
    static bool wasOpen;
    const int top = g_open && !g_stack.empty() ? g_stack.back() : -1;
    const bool open = top == SAVES_P || top == SAVES_ASK_P;
    if (open && !wasOpen) g_saves.opened();
    wasOpen = open;
    if (g_open && top != SAVES_ASK_P) g_saves.no();
    bool done;
    vm::SavesGot got;
    {
        std::lock_guard<std::mutex> l(g_savesLock);
        done = g_savesDone;
        g_savesDone = false;
        if (done) got = std::move(g_savesGot);
    }
    if (done) g_saves.got(std::move(got));
    if (done && g_saves.starting && g_saves.state != vm::SaveState::Busy) {
        g_saves.starting = false;
        const std::string told = g_savesTold;
        if (vm::savesNotice(g_saves.state, g_saves.info, g_savesTold)) {
            if (vm::savesSaid(g_saves.info.last) == vm::SavesSaid::BackInPlace) notify("Your saves are back in place");
            else if (vm::savesStuck(g_saves.info)) notify("Close the game without saving! See Save backups");  // the path is on the page
            else notifyf("Restoring your saves: %s", g_saves.info.last.c_str());
        }
        if (told != g_savesTold) saveSettings(true);
    }
    vm::SavesJob job;
    if (!g_saves.next(GetTickCount64(), open, job)) return;
    HMODULE self = nullptr;
    HANDLE t = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&savesThread), &self)) {
        auto task = std::make_unique<SavesTask>(SavesTask{job, self});
        t = CreateThread(nullptr, 0, savesThread, task.get(), 0, nullptr);
        if (t) task.release(), CloseHandle(t);
        else FreeLibrary(self);
    }
    if (!t) g_saves.failed();
}
