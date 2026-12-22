// The table of bones that are changed (src/pose.cpp): one slot for each bone of a ped, kMaxBones in all. It calls nothing in the game, so
// tests/bonetest.cpp runs it as it is. The caller holds pose.cpp's lock for find, set, drop and dropAll. The hooks read a slot without it.
#pragma once
#include "../sdk/inc/types.h"

#include <atomic>

namespace boneslots {

constexpr int kMaxBones = 64;

struct Turn {
    std::atomic<bool> on{false};
    std::atomic<const void*> skeleton{nullptr};  // resolved on the game's thread each frame
    std::atomic<const void*> record{nullptr};
    float q[4] = {0, 0, 0, 1};                   // written only while `on` is false
    float pos[3] = {0, 0, 0}, scale[3] = {1, 1, 1};
    bool rot = false, xform = false;             // what the entry has: a rotation, a position offset and a scale
    Entity ped{};
    int tag = 0;
};

struct Table {
    Turn turns[kMaxBones];
    std::atomic<int> used{0};  // slots that are on: the hooks do nothing while it is 0

    // This bone's entry, or a free one; null when the table is full.
    Turn* find(const Entity& ped, int tag) {
        Turn* free = nullptr;
        for (Turn& t : turns) {
            if (t.on && t.ped == ped && t.tag == tag) return &t;
            if (!free && !t.on) free = &t;
        }
        return free;
    }

    void recount() {
        int n = 0;
        for (Turn& t : turns) n += t.on.load();
        used = n;
    }

    // Sets one bone's entry: FILL writes the rotation or the transform into it while the hooks skip it. False when the table is full.
    template <class Fill>
    bool set(const Entity& ped, int tag, const void* skeleton, const void* record, Fill fill) {
        Turn* slot = find(ped, tag);
        if (!slot) return false;
        const bool had = slot->on.load() && slot->ped == ped && slot->tag == tag;
        slot->on.store(false, std::memory_order_release);  // the hooks skip it while it changes
        if (!had) slot->rot = slot->xform = false;
        fill(*slot);
        slot->ped = ped, slot->tag = tag;
        slot->skeleton = skeleton, slot->record = record;
        slot->on.store(true, std::memory_order_release);
        recount();
        return true;
    }

    // Takes the rotation (ROTATION true) or the transform off a ped's bones (TAG 0: all of the ped's); an entry with neither goes off.
    void drop(const Entity& ped, int tag, bool rotation) {
        for (Turn& t : turns) {
            if (!t.on || !(t.ped == ped) || (tag != 0 && t.tag != tag)) continue;
            t.on.store(false, std::memory_order_release);
            (rotation ? t.rot : t.xform) = false;
            if (t.rot || t.xform) t.on.store(true, std::memory_order_release);
        }
        recount();
    }

    void dropAll() {
        for (Turn& t : turns) t.on = false, t.rot = t.xform = false;
        used = 0;
    }
};

}  // namespace boneslots
