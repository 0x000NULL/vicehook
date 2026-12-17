// ViceMenu's Teleport page. Included by menu.cpp just before build(), and built as part of it: it uses the
// menu's state and helpers above that point. build() calls these in a fixed order, as each addPage() call
// takes the next page number.

void buildInteriors();  // below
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
        action("Interiors (the game's own)", [] { buildInteriors(); g_stack.push_back(INTERIORS_P); }),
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

// Interiors: the game's own, walked at run time. An interior's id is (index << 8) | 1 (seen in game 2026-12-16: 2,590 of
// them under 8,192, each with its position and the name64 of its name); menu/interiornames.h names them.
struct FoundInterior { int id; Vector3 at; uint64_t key; };
std::vector<FoundInterior> g_interiors;
const char* interiorName(uint64_t key) {
    auto it = std::lower_bound(std::begin(kInteriorNames), std::end(kInteriorNames), key,
                               [](const InteriorName& n, uint64_t k) { return n.key < k; });
    return it != std::end(kInteriorNames) && it->key == key ? it->name : nullptr;
}
void scanInteriors() {
    g_interiors.clear();
    for (int i = 0; i < 8192; i++) {
        const int id = (i << 8) | 1;
        uint64_t pos[4] = {}, h[2] = {};
        INTERIOR::GET_INTERIOR_LOCATION_AND_NAMEHASH(id, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(h));
        if (!h[0]) continue;
        const float* f = reinterpret_cast<const float*>(pos);
        g_interiors.push_back({id, vec(f[0], f[1], f[2]), h[0]});
    }
}
// Into an interior: held in memory until it is ready (up to 5 s), then at its position, 1 m up.
bool goIntoInterior(const FoundInterior& in) {
    rememberSpot();
    INTERIOR::PIN_INTERIOR_IN_MEMORY(in.id);
    teleport(mover(), vec(in.at.x, in.at.y, in.at.z + 1.f));
    for (ULONGLONG end = GetTickCount64() + 5000; !INTERIOR::IS_INTERIOR_READY(in.id) && GetTickCount64() < end;) WAIT(0);
    teleport(mover(), vec(in.at.x, in.at.y, in.at.z + 1.f));
    INTERIOR::UNPIN_INTERIOR(in.id);
    return INTERIOR::IS_INTERIOR_READY(in.id) != FALSE;
}
// The kind of an interior: the three letters before its number (nm04_clt_3_gf: clt, clothes). Kinds with no plain
// meaning known are shown by their letters.
const char* interiorKind(const std::string& n) {
    static const std::pair<const char*, const char*> kinds[] = {
        {"apt", "Apartments"}, {"bar", "Bars"}, {"bnk", "Banks"}, {"clb", "Clubs"}, {"clt", "Clothes shops"},
        {"cnv", "Convenience stores"}, {"ffd", "Fast food"}, {"gas", "Gas stations"}, {"gun", "Gun shops"},
        {"gym", "Gyms"}, {"hng", "Hangars"}, {"hot", "Hotels"}, {"hse", "Houses"}, {"hsp", "Hospitals"},
        {"jwl", "Jewellers"}, {"lqr", "Liquor stores"}, {"mod", "Mod shops"}, {"mot", "Motels"}, {"off", "Offices"},
        {"pol", "Police"}, {"pwn", "Pawn shops"}, {"str", "Stores"}, {"tat", "Tattoo parlours"}, {"whs", "Warehouses"}};
    static std::vector<std::string> codes;
    std::string code;  // the last "_abc_<digit>" in the name
    for (size_t i = 0; i + 5 < n.size(); i++)
        if (n[i] == '_' && n[i + 4] == '_' && isdigit(static_cast<unsigned char>(n[i + 5])) &&
            islower(static_cast<unsigned char>(n[i + 1])) && islower(static_cast<unsigned char>(n[i + 2])) &&
            islower(static_cast<unsigned char>(n[i + 3])))
            code = n.substr(i + 1, 3);
    for (auto& k : kinds)
        if (code == k.first) return k.second;
    if (std::find(codes.begin(), codes.end(), code) == codes.end()) codes.push_back(code);
    return std::find(codes.begin(), codes.end(), code)->c_str();
}
void buildInteriors() {
    Page& p = g_pages[INTERIORS_P];
    p.title = tr("Interiors");
    if (!p.items.empty()) return;  // walked once: the game's interiors stay the same
    scanInteriors();
    std::map<std::string, Page> byKind;
    for (const FoundInterior& in : g_interiors) {
        const char* n = interiorName(in.key);
        const std::string name = n ? n : vm::hex64(in.key);
        Page& k = byKind[n ? interiorKind(name) : "?"];
        Item it = named(action(name, [in] { goIntoInterior(in); }), "");
        it.label = name;
        k.items.push_back(std::move(it));
    }
    p.items.push_back(info(trf("%d interiors", static_cast<int>(g_interiors.size()))));
    for (auto& [kind, page] : byKind) {
        page.title = kind;
        Item l = link(kind, addPage(std::move(page)));
        l.label = kind;
        l.id.clear();
        p.items.push_back(std::move(l));
    }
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
