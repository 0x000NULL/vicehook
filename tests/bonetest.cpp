// ViceHook's table of changed bones (src/boneslots.h) and the counter of its free slots (tests/bonecount.h), offline: no game, no ped.
// build/Release/bonetest.exe
#include "bonecount.h"

#include <cstdio>
#include <set>

using bonecount::kSlots;
using bonecount::kTags;

static int g_fails = 0;
static void check(const char* name, bool ok, int got) {
    printf("%s  %s (%d)\n", ok ? "PASS" : "FAIL", name, got);
    if (!ok) g_fails++;
}

int main() {
    constexpr int kForearm = 0xD1AB;
    static boneslots::Table table;
    Entity ped{}, other{};
    ped.a = 1, other.a = 2;
    const auto setOn = [&](const Entity& who, int tag, bool rotation = true) {
        return table.set(who, tag, nullptr, nullptr, [&](boneslots::Turn& t) { (rotation ? t.rot : t.xform) = true; });
    };
    const auto set = [&](int tag) { return setOn(ped, tag); };
    const auto clear = [&](int tag) { table.drop(ped, tag, true); };
    const auto count = [&](const auto& tags) { return static_cast<int>(bonecount::taken(tags, set, clear).size()); };

    const std::set<int> once(std::begin(kTags), std::end(kTags));
    check("the list has more than 64 bones, each one once", once.size() == std::size(kTags) && std::size(kTags) > 64u, static_cast<int>(once.size()));
    check("the list has no bone 0 and no forearm", !once.count(0) && !once.count(kForearm), 0);

    // the table itself
    int on = 0;
    for (int i = 0; i < 64; i++) on += set(kTags[i]);
    check("64 bones can be turned", on == 64 && table.used == 64, on);
    check("the 65th is refused", !set(kTags[64]) && table.used == 64, table.used);
    check("a bone that is turned already can be set again when the table is full", set(kTags[5]) && table.used == 64, table.used);
    for (int i = 1; i < 64; i++) clear(kTags[i]);
    check("63 given back leave one", table.used == 1, table.used);
    clear(kTags[0]);
    check("the last one given back leaves none", table.used == 0, table.used);

    // the counter, as the game part uses it
    const std::vector<int> tags = bonecount::taken(kTags, set, clear);
    check("an empty table counts 64", static_cast<int>(tags.size()) == kSlots && kSlots == 64, static_cast<int>(tags.size()));
    check("the counter leaves nothing on", table.used == 0, table.used);
    set(kForearm);
    check("one turn left on counts 63", count(tags) == 63, count(tags));
    check("the counter leaves that turn on", table.used == 1, table.used);
    clear(kForearm);
    check("that turn given back counts 64", count(tags) == 64, count(tags));
    setOn(other, kTags[3]);
    check("a turn left on another ped counts 63", count(tags) == 63, count(tags));
    table.drop(other, 0, true);
    constexpr int kFoot = 2718;  // PH_L_Foot, not in the list
    check("the second bone left on is not in the list", !once.count(kFoot), kFoot);
    set(kForearm), setOn(ped, kFoot, false);
    check("two left on count 62", count(tags) == 62, count(tags));
    table.dropAll();
    setOn(ped, kTags[3], false);
    check("the limit: a turn left on one of the counter's own bones still counts 64", count(tags) == 64, count(tags));
    table.dropAll();
    check("all dropped counts 64", count(tags) == 64, count(tags));
    int asked = 0;
    const auto some = bonecount::taken(kTags, [&](int tag) { return ++asked % 9 != 0 && set(tag); }, clear);
    check("bones the ped lacks are passed over", some.size() == 64, static_cast<int>(some.size()));

    // a rotation and a transform share a slot, and tag 0 is every bone of the ped
    set(kForearm), setOn(ped, kForearm, false);
    check("a rotation and a transform on one bone take one slot", table.used == 1, table.used);
    table.drop(ped, kForearm, true);
    check("the transform stays when the rotation goes", table.used == 1, table.used);
    table.drop(ped, kForearm, false);
    check("the slot is free when both are gone", table.used == 0, table.used);
    set(kForearm), set(kTags[0]), setOn(other, kForearm);
    table.drop(ped, 0, true);
    check("tag 0 clears all of one ped's and no other's", table.used == 1, table.used);

    printf(g_fails ? "%d FAILED\n" : "all passed\n", g_fails);
    return g_fails ? 1 : 0;
}
