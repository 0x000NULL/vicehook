// What Unlock Doors decides, with no game and no ViceHook in it: tests/doors_test.cpp runs it against a made-up world.
// plugin.cpp is the World of the real game.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace doors {

using DoorId = uint64_t;

struct Pos { float x = 0, y = 0, z = 0; };
inline float metres(const Pos& a, const Pos& b) {
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return std::sqrt(x * x + y * y + z * z);
}

// The doors the game's own scripts asked for by name or wrote. Filled from the native watchers, which run on several
// of the game's threads at once: a fixed table, no locks, nothing to wait for.
class ScriptDoors {
public:
    enum : uint8_t { kAsked = 1, kWroteFree = 2, kWroteMission = 4 };  // by name; slot 0, the one we use too; slot 1

    void add(DoorId id, uint8_t how) {
        if (!id) return;
        for (size_t n = 0, i = at(id); n < kSize; n++, i = (i + 1) % kSize) {
            DoorId seen = cells_[i].id.load(std::memory_order_acquire);
            if (!seen && cells_[i].id.compare_exchange_strong(seen, id, std::memory_order_acq_rel)) seen = id;
            if (seen != id) continue;
            cells_[i].how.fetch_or(how, std::memory_order_acq_rel);
            return;
        }
        full_.store(true, std::memory_order_release);
    }
    uint8_t of(DoorId id) const {
        for (size_t n = 0, i = at(id); n < kSize; n++, i = (i + 1) % kSize) {
            const DoorId seen = cells_[i].id.load(std::memory_order_acquire);
            if (seen == id) return cells_[i].how.load(std::memory_order_acquire);
            if (!seen) return 0;
        }
        return 0;
    }
    bool full() const { return full_.load(std::memory_order_acquire); }

    static constexpr size_t kSize = 4096;  // the story's scripts know about 2,100 doors by name

private:
    struct Cell { std::atomic<DoorId> id{0}; std::atomic<uint8_t> how{0}; };
    static size_t at(DoorId id) { return static_cast<size_t>((id * 0x9E3779B97F4A7C15ull) >> 52) % kSize; }
    Cell cells_[kSize];
    std::atomic<bool> full_{false};
};

struct Thing { uint64_t a = 0, b = 0; bool valid() const { return a || b; } };  // an entity, as ViceHook hands it out

enum class Now {
    Free,     // the player walks around in free roam
    Wait,     // something is up that says nothing about doors (a menu, a fade, the map): change nothing
    Story,    // a mission or a cutscene: every door goes back
    Loading,  // a loading screen: the game makes its doors new
};

class World {
public:
    virtual ~World() = default;
    virtual Pos player() = 0;
    virtual bool inside() = 0;                // the player is in an interior
    virtual Thing ahead(Pos* where) = 0;      // what the player stands in front of
    virtual DoorId doorOf(const Thing& t) = 0;  // 0: not a door. The game keeps a place for each door asked for
    virtual bool valid(DoorId id) = 0;
    virtual bool locked(DoorId id) = 0;
    virtual void unlock(DoorId id) = 0;
    virtual void giveBack(DoorId id) = 0;
    virtual void log(const std::string& line) = 0;
};

class Keeper {
public:
    static constexpr size_t kMostHeld = 32;    // doors unlocked at one time
    static constexpr size_t kMostAsked = 200;  // the game has 1,250 places for doors and ends when they run out
    static constexpr float kFar = 60.f;        // metres from a door until it goes back

    Keeper(World& w, const ScriptDoors& s) : w_(w), scripts_(s) {}

    bool on() const { return on_; }
    size_t held() const { return held_.size(); }
    size_t asked() const { return ids_.size(); }     // doors
    size_t looked() const { return looked_; }        // every object, doors too

    void turn(bool on) {
        if (on == on_) return;
        on_ = on;
        if (on) {
            refused_.clear();
            return;
        }
        releaseAll("turned off");
        sayLooked();
    }

    // Four times a second
    void tick(Now now) {
        if (now == Now::Loading) {
            loading_ = true;
            return;
        }
        if (now == Now::Wait) return;
        if (loading_) afterLoad();
        if (now == Now::Story) {
            releaseAll("the story needs its doors");
            return;
        }
        checkHeld();
        if (on_) tryAhead();
    }

    // Also from the reload handler, so it does nothing but native calls and a log line
    void releaseAll(const char* why) {
        if (held_.empty()) return;
        size_t n = 0;
        for (auto& h : held_) n += release(h.first);
        held_.clear();
        w_.log("gave back " + std::to_string(n) + (n == 1 ? " door: " : " doors: ") + why);
    }

private:
    struct Held { Pos at; bool confirmed = false; };

    // A script that wrote our slot after us owns what is in it now: a release would take away the script's own lock
    bool release(DoorId id) {
        if (scripts_.of(id) & ScriptDoors::kWroteFree) return false;
        w_.giveBack(id);
        return true;
    }

    // A load puts the map's locks back. A door that still reads unlocked is given back by hand
    void afterLoad() {
        loading_ = false;
        for (auto& h : held_)
            if (w_.valid(h.first) && !w_.locked(h.first)) release(h.first);
        held_.clear();
        seen_.clear();  // the objects are new ones
        refused_.clear();
    }

    void checkHeld() {
        const Pos me = w_.player();
        const bool inside = w_.inside();
        for (auto it = held_.begin(); it != held_.end();) {
            const DoorId id = it->first;
            const char* why = nullptr;
            if (scripts_.of(id)) why = "a game script uses it";
            else if (w_.valid(id) && w_.locked(id)) why = it->second.confirmed ? "the game locked it again" : "it stayed locked";
            else if (!inside && metres(me, it->second.at) > kFar) why = "";
            if (!why) {
                it->second.confirmed = true;
                ++it;
                continue;
            }
            release(id);
            if (*why) refused_.insert(id), w_.log("gave back " + name(id) + ": " + why);
            it = held_.erase(it);
        }
    }

    void tryAhead() {
        if (scripts_.full()) return sayOnce(saidFull_, "too many doors in the game's scripts to keep apart: no more doors are unlocked");
        if (held_.size() >= kMostHeld) return;
        Pos where;
        const Thing t = w_.ahead(&where);
        if (!t.valid()) return;
        const DoorId id = idOf(t);
        if (!id || held_.count(id) || refused_.count(id) || scripts_.of(id) || !w_.valid(id) || !w_.locked(id)) return;
        w_.unlock(id);
        held_[id] = Held{where};
        w_.log("unlocked " + name(id));
    }

    // Asks the game once for each object. Each new door takes one of the game's places for good
    DoorId idOf(const Thing& t) {
        for (const Seen& s : seen_)
            if (s.t.a == t.a && s.t.b == t.b) return s.id;
        if (ids_.size() >= kMostAsked) {
            sayOnce(saidAsked_, std::to_string(kMostAsked) + " doors looked at: no new ones until the game starts again");
            return 0;
        }
        const DoorId id = w_.doorOf(t);
        if (++looked_ % 500 == 0) sayLooked();
        if (seen_.size() >= 256) seen_.erase(seen_.begin(), seen_.begin() + 128);
        seen_.push_back(Seen{t, id});
        if (id) ids_.insert(id);
        return id;
    }

    // Not known: if an object that is no door takes a place too. The log has the number in case the game ends
    void sayLooked() {
        w_.log("asked the game about " + std::to_string(looked_) + (looked_ == 1 ? " object, " : " objects, ") + std::to_string(ids_.size()) +
               (ids_.size() == 1 ? " was a door" : " were doors"));
    }
    void sayOnce(bool& said, const std::string& line) {
        if (!said) w_.log(line);
        said = true;
    }
    static std::string name(DoorId id) {
        static const char* digits = "0123456789ABCDEF";
        std::string s = "door 0x";
        for (int shift = 60; shift >= 0; shift -= 4) s += digits[(id >> shift) & 15];
        return s;
    }

    struct Seen { Thing t; DoorId id; };
    World& w_;
    const ScriptDoors& scripts_;
    bool on_ = false, loading_ = false, saidFull_ = false, saidAsked_ = false;
    std::unordered_map<DoorId, Held> held_;
    std::unordered_set<DoorId> refused_, ids_;
    std::vector<Seen> seen_;
    size_t looked_ = 0;
};

}  // namespace doors
