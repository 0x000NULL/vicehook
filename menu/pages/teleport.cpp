// ViceMenu's Teleport page. Included by menu.cpp just before build(), and built as part of it: it uses the
// menu's state and helpers above that point. build() calls these in a fixed order, as each addPage() call
// takes the next page number.

// Places: the map's own regions (menu/placelist.h), by kind, and the larger kinds' places by the region they lie in.
const char* const kPlaceKindTitles[] = {"State", "Counties", "Districts", "Cities and towns", "Neighbourhoods",
                                        "Smaller areas", "Water"};
Item placeItem(const MapPlace& p) {
    Item it = named(action(p.name, [&p] { teleportToward(vec(p.x, p.y, 0.f), p.name, 20000); }), "");  // far ground streams in slowly
    it.label = p.name;  // the game's own name, not a menu text
    return it;
}
int placesPage() {
    Page top{tr("Places (the map's regions)"), {
        action("Back to where I was", [] {
            if (g_undo.empty()) return notify("No teleport to undo");
            Vector3 v = g_undo.back();
            g_undo.pop_back();
            teleport(mover(), v);  // not remembered itself: only teleportToward is
        }),
        action("Go to coordinates (type x y z)", [] { startNaming(NAME_COORDS, ""); }),
        link("Nearest places", PLACES_NEAR_P),
    }};
    const auto titles = names(kPlaceKindTitles, std::size(kPlaceKindTitles));
    for (int k = 0; k < static_cast<int>(std::size(kPlaceKindTitles)); k++) {
        Page kind{titles[k], {}};
        std::vector<std::string> regions;  // in the order of first use
        for (const MapPlace& p : kPlaces)
            if (p.kind == k && std::find(regions.begin(), regions.end(), p.in ? p.in : "") == regions.end())
                regions.push_back(p.in ? p.in : "");
        int count = 0;
        for (const MapPlace& p : kPlaces) count += p.kind == k;
        if (count <= 40) {
            for (const MapPlace& p : kPlaces)
                if (p.kind == k) kind.items.push_back(placeItem(p));
        } else {
            std::sort(regions.begin(), regions.end());
            for (const std::string& r : regions) {
                Page sub{r.empty() ? "Leonida" : r, {}};
                for (const MapPlace& p : kPlaces)
                    if (p.kind == k && r == (p.in ? p.in : "")) sub.items.push_back(placeItem(p));
                Item l = link(r.empty() ? "Leonida" : r, addPage(std::move(sub)));
                l.label = r.empty() ? "Leonida" : r;
                l.id.clear();
                kind.items.push_back(std::move(l));
            }
        }
        if (!kind.items.empty()) top.items.push_back(link(kPlaceKindTitles[k], addPage(std::move(kind))));
    }
    return addPage(std::move(top));
}

// The 20 places nearest the player, built each time the menu's pages are (buildDynamic).
void buildNearest() {
    Page& p = g_pages[PLACES_NEAR_P];
    p.title = tr("Nearest places");
    p.items.clear();
    Vector3 at = ENTITY::GET_ENTITY_COORDS(mover(), FALSE);
    std::vector<std::pair<float, const MapPlace*>> by;
    for (const MapPlace& pl : kPlaces)
        if (pl.kind >= 3) by.push_back({(pl.x - at.x) * (pl.x - at.x) + (pl.y - at.y) * (pl.y - at.y), &pl});
    std::partial_sort(by.begin(), by.begin() + std::min<size_t>(20, by.size()), by.end());
    for (size_t i = 0; i < by.size() && i < 20; i++) {
        Item it = placeItem(*by[i].second);
        it.label = trf("%s (%.0f m)", by[i].second->name, std::sqrt(by[i].first));
        p.items.push_back(std::move(it));
    }
}

// Teleport, and Landmarks.
void buildTeleportPage() {
    g_pages[TELEPORT_P] = {tr("Teleport"), {
        action("To map waypoint", [] { startWaypointTeleport(); }),
        link("Saved positions", PLACES_P),
        link("Landmarks (mission starts)", LANDMARKS_P),
        link("Places (the map's regions)", placesPage()),
        action("Into the nearest vehicle", [] { enterNearestVehicle(); }),
        action("To the other character", [] { goToOtherCharacter(); }),
        action("Forward 5 m", [] { step(5, 0); }),
        action("Up 5 m", [] { step(0, 5); }),
        action("Down 5 m", [] { step(0, -5); }),
        toggle("No-clip (W/S, Space/Ctrl, Shift)", &S.noclip, [](bool on) { if (!on) stopNoclip(); }),
    }};
    g_pages[LANDMARKS_P].title = tr("Landmarks (mission starts)");
    for (const Landmark& l : kLandmarks)  // held above, then lowered onto the ground once it loads, as the waypoint
        g_pages[LANDMARKS_P].items.push_back(action(l.name, [&l] { teleportToward(vec(l.x, l.y, l.z), l.name); }));
}
