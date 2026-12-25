// ViceMenu's Spawn page. Included by menu.cpp just before build(), and built as part of it: it uses the
// menu's state and helpers above that point. build() calls these in a fixed order, as each addPage() call
// takes the next page number.

// Spawn, and its Props shelf.
void buildSpawnPage() {
    const int vehicles = shelfPage(kVehicles, SPAWN_VEHICLE);
    addAddonPage(g_addonPages[0], vehicles, 0);
    const int peds = shelfPage(kPeds, SPAWN_PED);
    addAddonPage(g_addonPages[1], peds, 0);
    g_pages[SPAWN_P] = {tr("Spawn"), {
        named(action("Search", [] { g_query.clear(); g_dirtyPages = true; g_stack.push_back(SEARCH_P); }), ""),
        link("Favourites", FAV_P),
        link("Recently spawned", RECENT_P),
        link("Prop editor", PROPS_P),
        toggle("Put me in spawned vehicles", &S.enterSpawned),
        link("Vehicles", vehicles),
        link("Peds", peds),
        link("Bodyguards", guardsPage()),
        action("Spawn by name or key (type it)", [] { startNaming(NAME_SPAWN, ""); }),
    }};
    {
        Page props{tr("Props"), {}};
        for (auto& s : kProps) props.items.push_back(link(s.title, shelfPage(s, SPAWN_OBJECT)));
        g_propShelf = addPage(std::move(props));
        g_pages[SPAWN_P].items.push_back(link("Props", g_propShelf));
    }
}
