// ViceMenu's Change model page, its saved looks and the animal abilities. Included by menu.cpp before build(), and
// built as part of it: it uses the menu's state and helpers above that point.

// Change model: the Peds shelf again, each model one to become.
int modelPage() {
    Page shelf{tr("Change model"), {
        info("Save first: missions expect your own character"),
        info("A save made as a model may load another lead"),
        action("Back to my own character", [] { backToOwn(); }),
        action("Play as the nearest NPC", [] { playAs(nearestPed()); }),
        action("Wear the nearest NPC's look", [] { wearLook(nearestPed()); }),
        link("Saved looks", LOOKS_SAVED_P),
        link("Animal abilities", ANIMAL_P),
    }};
    const int addonRow = static_cast<int>(shelf.items.size());
    for (int g = 0; g < kPeds.count; g++) {
        Page group{tr(kPeds.groups[g].title), {}};
        for (int i = 0; i < kPeds.groups[g].count; i++) group.items.push_back(lookItem(&kPeds.groups[g].models[i]));
        shelf.items.push_back(link(kPeds.groups[g].title, addPage(std::move(group))));
    }
    g_pages[ANIMAL_P] = {tr("Animal abilities"), {
        info("Become an animal first (Change model, Animals)"),
        action("Jump", [] { animalJump(); }),
        action("Attack the nearest ped", [] { animalAttack(nearestPed()); }),
        action("Fly ahead (birds)", [] { animalFly(); }),
    }};
    const int page = addPage(std::move(shelf));
    addAddonPage(g_addonPages[2], page, addonRow);
    return page;
}

// The question before the first change under a ViceHook.dll that can't refuse the pause menu's Save (mayChangeModel). It
// opens on No, and Back is a No too.
bool g_modelAskOpened;  // the menu was closed when it came up (a hotkey, a Lua mod): closeAfterAsk closes it again
void savesLines(std::vector<Item>& to, const std::string& text);  // pages/saves.cpp
void forgetPresses();
void answerModelAsk(bool yes) {
    if (g_stack.back() == MODEL_ASK_P) g_stack.pop_back();
    const std::function<void()> change = std::move(g_modelAskThen);
    g_modelAskThen = nullptr;
    if (!yes) return;
    rememberRiskYes();
    if (change) change();
}

void buildModelAsk() {
    Page& p = g_pages[MODEL_ASK_P];
    p = {tr("Change model?"), {}};
    savesLines(p.items, tr("This ViceHook.dll can't refuse the pause menu's Save while you are another model. A save made then may load another lead. Change back before you save."));
    p.items.push_back(named(action("No, stay as I am", [] { answerModelAsk(false); }), ""));
    g_cursor.resize(g_pages.size(), 0);
    g_cursor[MODEL_ASK_P] = static_cast<int>(p.items.size()) - 1;
    p.items.push_back(named(action("Yes, change model", [] { answerModelAsk(true); }), ""));
}

void askModel() {
    buildModelAsk();
    if (std::find(g_stack.begin(), g_stack.end(), MODEL_ASK_P) == g_stack.end()) {  // else asked again while it is up
        g_modelAskOpened = !g_open;
        if (!g_open) g_stack = {MAIN}, g_open = true;
        g_stack.push_back(MODEL_ASK_P);
    }
    forgetPresses();  // the press that asked for the change isn't an answer
}

std::string lookName(uint64_t key) {
    int kind = -1;
    const SpawnModel* m = findByKey(key, &kind);
    return m ? m->label() : vm::hex64(key);
}

// The model the player is now, kept by its key in ViceMenu.ini ([looks] saved). The clothes a model picks can
// differ each time it is made: a saved look is the model.
bool saveLook() {
    const uint64_t key = modelKey(me());
    if (!key) return notify("Your model could not be read"), false;
    g_savedLooks.erase(std::remove(g_savedLooks.begin(), g_savedLooks.end(), key), g_savedLooks.end());
    if (g_savedLooks.size() >= kMaxLooks) return notifyf("Saved looks are full (%d): forget one first", int(kMaxLooks)), false;
    g_savedLooks.insert(g_savedLooks.begin(), key);
    g_dirtyPages = true;
    notifyf("Saved the look %s", lookName(key).c_str());
    return true;
}

void buildSavedLooks() {
    Page& p = g_pages[LOOKS_SAVED_P];
    p.title = tr("Saved looks");
    p.items.clear();
    p.items.push_back(action("Save this look", [] { saveLook(); }));
    for (uint64_t k : g_savedLooks) {
        p.items.push_back(action(lookName(k), [k] {
            static std::string name;
            name = lookName(k);
            changeModel(SpawnModel{name.c_str(), k});
        }));
        p.items.back().preview = vm::native::animal(k);
    }
    if (!g_savedLooks.empty()) p.items.push_back(link("Forget a saved look", LOOKS_FORGET_P));
    Page& f = g_pages[LOOKS_FORGET_P];
    f.title = tr("Forget a saved look");
    f.items.clear();
    for (uint64_t k : g_savedLooks) {
        f.items.push_back(action(lookName(k), [k] {
            g_savedLooks.erase(std::remove(g_savedLooks.begin(), g_savedLooks.end(), k), g_savedLooks.end());
            notify("Forgotten");
            g_dirtyPages = true;
        }));
        f.items.back().preview = vm::native::animal(k);
    }
    if (f.items.empty()) f.items.push_back(info("No saved looks"));
    for (Page* pg : {&p, &f})
        for (auto& it : pg->items) it.id.clear();  // built again as the list changes: no hotkeys here
}
