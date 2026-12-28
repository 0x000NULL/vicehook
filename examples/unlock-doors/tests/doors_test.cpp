// doors.h against a made-up world: no game, no ViceHook. doors_test.exe exits 0 when every check holds.
#include <cstdio>
#include <map>
#include <memory>
#include <thread>

#include "../src/doors.h"

using namespace doors;

static int g_bad, g_all;
#define CHECK(x) (g_all++, (x) ? (void)0 : (void)(g_bad++, printf("FAIL %s:%d %s\n", __func__, __LINE__, #x)))

struct Door {
    Pos at;
    bool map = true;             // locked in the map
    int slot0 = -1, slot1 = -1;  // what each slot asks for: -1 nothing, 0 unlocked, 1 locked
    bool loaded = true, stuck = false;
    bool locked() const { return stuck || (slot1 >= 0 ? slot1 == 1 : slot0 >= 0 ? slot0 == 1 : map); }
};
struct Fake : World {
    std::map<DoorId, Door> doors;
    std::map<uint64_t, DoorId> things;  // an entity's a -> its door
    Pos me;
    bool in = false;
    Thing front;
    int asks = 0, writes = 0;
    std::vector<std::string> lines;
    Pos player() override { return me; }
    bool inside() override { return in; }
    Thing ahead(Pos* where) override { return *where = me, front; }
    bool isDoor(const Thing& t) override { return things.count(t.a) != 0; }
    DoorId doorOf(const Thing& t) override { return asks++, things.count(t.a) ? things[t.a] : 0; }
    bool valid(DoorId id) override { return doors.count(id) && doors[id].loaded; }
    bool locked(DoorId id) override { return doors[id].locked(); }
    void unlock(DoorId id) override { writes++, doors[id].slot0 = 0; }
    void giveBack(DoorId id) override { writes++, doors[id].slot0 = -1; }
    void log(const std::string& l) override { lines.push_back(l); }
    bool said(const char* t) const {
        for (auto& l : lines) if (l.find(t) != std::string::npos) return true;
        return false;
    }
    void door(DoorId id, uint64_t thing) { doors[id] = Door{}, things[thing] = id; }
    void face(uint64_t thing) { front = Thing{thing, 1}; }
};
struct Set {
    Fake w;
    std::unique_ptr<ScriptDoors> s = std::make_unique<ScriptDoors>();
    Keeper k{w, *s};
    Set() { w.door(100, 1), w.door(200, 2), w.face(1); }
    void ticks(int n, Now now = Now::Free) { while (n--) k.tick(now); }
};

static void offDoesNothing() {
    Set t;
    t.ticks(8);
    CHECK(t.w.writes == 0 && t.w.asks == 0 && t.w.doors[100].locked());
}
static void unlocksOnlyTheOneInFront() {
    Set t;
    t.k.turn(true), t.ticks(8);
    CHECK(!t.w.doors[100].locked() && t.w.doors[200].locked());
    CHECK(t.w.writes == 1 && t.w.asks == 1 && t.k.held() == 1);
    t.k.turn(false);
    CHECK(t.w.doors[100].locked() && t.w.doors[100].slot0 == -1 && t.k.held() == 0);
}
static void openDoorsAndOtherThings() {
    Set t;
    t.w.doors[100].map = false;
    t.k.turn(true), t.ticks(4);
    t.w.face(77), t.ticks(4);
    t.w.front = Thing{}, t.ticks(4);
    CHECK(t.w.writes == 0 && t.w.asks == 1);  // the thing that is no door isn't asked for an id
    CHECK(t.k.looked() == 2 && t.k.asked() == 1);
    t.k.turn(false);
    CHECK(t.w.said("looked at 2 objects, 1 was a door"));
}
static void scriptDoorsStay() {
    for (uint8_t how : {ScriptDoors::kAsked, ScriptDoors::kWroteFree, ScriptDoors::kWroteMission}) {
        Set t;
        t.s->add(100, how);
        t.k.turn(true), t.ticks(8);
        CHECK(t.w.writes == 0);
    }
}
static void scriptAsksLater() {
    Set t;
    t.k.turn(true), t.ticks(2);
    t.s->add(100, ScriptDoors::kAsked), t.ticks(4);
    CHECK(t.w.doors[100].slot0 == -1 && t.w.writes == 2 && t.w.said("a game script uses it"));
}
static void scriptWroteOurSlot() {
    Set t;
    t.k.turn(true), t.ticks(2);
    t.w.doors[100].slot0 = 1, t.s->add(100, ScriptDoors::kWroteFree), t.ticks(4);
    CHECK(t.w.doors[100].slot0 == 1 && t.w.writes == 1 && t.k.held() == 0);
    Set u;  // the same just before it is turned off
    u.k.turn(true), u.ticks(2);
    u.w.doors[100].slot0 = 1, u.s->add(100, ScriptDoors::kWroteFree), u.k.turn(false);
    CHECK(u.w.doors[100].slot0 == 1);
}
static void missionLockWins() {
    Set t;
    t.k.turn(true), t.ticks(2);
    t.w.doors[100].slot1 = 1, t.ticks(8);
    CHECK(t.w.doors[100].slot0 == -1 && t.w.writes == 2 && t.w.said("locked it again"));
    t.w.doors[100].slot1 = -1, t.ticks(8);
    CHECK(t.w.writes == 2);  // left alone until it is turned on again
    t.k.turn(false), t.k.turn(true), t.ticks(2);
    CHECK(t.w.writes == 3 && !t.w.doors[100].locked());
}
static void stuckDoor() {
    Set t;
    t.w.doors[100].stuck = true;
    t.k.turn(true), t.ticks(8);
    CHECK(t.w.writes == 2 && t.w.doors[100].slot0 == -1 && t.w.said("it stayed locked"));
}
static void farAway() {
    Set t;
    t.k.turn(true), t.ticks(2), t.w.front = Thing{};
    t.w.me.x = 59, t.ticks(4);
    CHECK(t.k.held() == 1);
    t.w.in = true, t.w.me.x = 500, t.ticks(4);
    CHECK(t.k.held() == 1);  // inside: nobody gets locked in
    t.w.in = false, t.w.doors[100].loaded = false, t.ticks(1);
    CHECK(t.k.held() == 0 && t.w.doors[100].slot0 == -1);
    t.w.me.x = 0, t.w.doors[100].loaded = true, t.w.face(1), t.ticks(2);
    CHECK(!t.w.doors[100].locked() && t.w.asks == 1);  // back again, and not asked twice
}
static void storyAndWaiting() {
    Set t;
    t.k.turn(true), t.ticks(2), t.ticks(4, Now::Wait);
    CHECK(t.k.held() == 1 && t.w.writes == 1);
    t.ticks(4, Now::Story);
    CHECK(t.k.held() == 0 && t.w.doors[100].locked() && t.w.writes == 2);
    t.ticks(2);
    CHECK(!t.w.doors[100].locked());
}
static void aLoad() {
    Set t;
    t.k.turn(true), t.ticks(2), t.ticks(3, Now::Loading);
    t.w.doors[100].slot0 = -1;  // the load put the lock back
    t.w.things.clear(), t.w.things[9] = 100, t.w.front = Thing{};
    t.ticks(2, Now::Wait), t.ticks(2);
    CHECK(t.k.held() == 0 && t.w.writes == 1 && t.w.doors[100].locked());
    t.w.face(9), t.ticks(2);
    CHECK(!t.w.doors[100].locked());
    Set u;  // a load that kept our unlock
    u.k.turn(true), u.ticks(2), u.ticks(3, Now::Loading), u.w.front = Thing{}, u.ticks(2);
    CHECK(u.w.doors[100].locked() && u.k.held() == 0);
}
static void limits() {
    Set t;
    for (uint64_t i = 0; i < 400; i++) t.w.door(1000 + i, 1000 + i);
    t.k.turn(true);
    for (uint64_t i = 0; i < 400; i++) t.w.face(1000 + i), t.ticks(1);
    CHECK(t.k.held() == Keeper::kMostHeld && t.k.asked() == Keeper::kMostHeld);
    for (uint64_t i = 0; i < 400; i++) t.w.me.x += 100, t.w.face(1000 + i), t.ticks(1);
    CHECK(t.k.asked() == Keeper::kMostAsked && t.w.said("200 doors looked at"));
    int said = 0;
    for (auto& l : t.w.lines) said += l.find("looked at") != std::string::npos;
    CHECK(said == 1);
    t.ticks(1), t.k.turn(false);
    for (auto& d : t.w.doors) CHECK(d.second.slot0 == -1);
}
static void thousandsOfOtherThings() {
    Set t;
    t.k.turn(true);
    for (uint64_t i = 0; i < 3000; i++) t.w.face(5000 + i), t.ticks(1);
    CHECK(t.w.asks == 0 && t.k.asked() == 0 && t.k.looked() == 3000);
    t.w.face(1), t.ticks(1);
    CHECK(t.w.asks == 1 && !t.w.doors[100].locked());
}
static void fullTable() {
    Set t;
    for (uint64_t i = 1; i <= ScriptDoors::kSize; i++) t.s->add(i * 7919, ScriptDoors::kAsked);
    CHECK(!t.s->full() && t.s->of(7919) == ScriptDoors::kAsked && t.s->of(5) == 0);
    t.s->add(5, ScriptDoors::kAsked);
    CHECK(t.s->full());
    t.k.turn(true), t.ticks(4);
    CHECK(t.w.writes == 0 && t.w.said("too many doors"));
}
static void manyThreads() {
    auto s = std::make_unique<ScriptDoors>();
    std::vector<std::thread> all;
    for (int n = 0; n < 8; n++)
        all.emplace_back([&s, n] { for (uint64_t i = 1; i <= 2000; i++) s->add(i * 1000003, static_cast<uint8_t>(1 << (n % 3))); });
    for (auto& a : all) a.join();
    int wrong = 0;
    for (uint64_t i = 1; i <= 2000; i++) wrong += s->of(i * 1000003) != 7;
    CHECK(wrong == 0 && !s->full());
}

int main() {
    offDoesNothing(), unlocksOnlyTheOneInFront(), openDoorsAndOtherThings(), scriptDoorsStay(), scriptAsksLater();
    scriptWroteOurSlot(), missionLockWins(), stuckDoor(), farAway(), storyAndWaiting(), aLoad(), limits(), thousandsOfOtherThings(), fullTable(), manyThreads();
    printf("%s: %d of %d checks\n", g_bad ? "FAIL" : "PASS", g_all - g_bad, g_all);
    return g_bad != 0;
}
