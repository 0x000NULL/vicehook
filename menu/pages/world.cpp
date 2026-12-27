// ViceMenu's World page. Included by menu.cpp just before build(), and built as part of it: it uses the
// menu's state and helpers above that point. build() calls these in a fixed order, as each addPage() call
// takes the next page number.

// Gravity, an index into kGravity. The game's own SET_GRAVITY_LEVEL does nothing, so it is ViceHook's gravitySet. ViceHook puts normal gravity
// back when ViceMenu is switched off or reloaded. Normal is a gravitySet too: gravityReset only works for the plugin that set it last.
void setGravity(int i) {
    static auto set = hookProc<decltype(::gravitySet)>("gravitySet");
    static auto reset = hookProc<decltype(::gravityReset)>("gravityReset");
    if (set && set(g_module, kGravityStrength[i])) return;
    S.gravity = 0;
    if (i && reset) reset(g_module);
    if (set) notify("Gravity can't be changed on this version of the game");
    else notify("Gravity needs a newer ViceHook");
}

// World.
void buildWorldPage() {
    g_pages[WORLD_P] = {tr("World"), {
        choice("Traffic", &S.traffic, floats(kDensity, "x%.2f")),
        choice("Pedestrians", &S.peds, floats(kDensity, "x%.2f")),
        toggle("No random police", &S.noCops, [](bool on) { if (!on) PED::SET_CREATE_RANDOM_COPS(TRUE); }),
        toggle("No random trains", &S.noTrains, [](bool on) { if (!on) VEHICLE::SET_RANDOM_TRAINS(TRUE); }),
        toggle("No random boats", &S.noBoats, [](bool on) { if (!on) VEHICLE::SET_RANDOM_BOATS(TRUE); }),
        toggle("Pedestrians flee", &S.fleePeds),
        choice("Gravity", &S.gravity, names(kGravity, std::size(kGravity)), setGravity),
        action("Clear the area (50 m)", [] { MISC::CLEAR_AREA(ENTITY::GET_ENTITY_COORDS(me(), FALSE), 50.f, 0); }),
        action("Explosion ahead", [] {
            Vector3 p = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), vec(0, 12, 0));
            FIRE::ADD_EXPLOSION(p, 2, 1.0f, TRUE, FALSE, 1.0f);
        }),
    }};
}
