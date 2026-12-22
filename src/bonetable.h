// The table of changed bones (pose.cpp): what each bone gets, and the copy of it the game's pose threads read. No hook and
// no game address in here, so tests/selftest.cpp runs it with a made-up skeleton.
//
// The slots belong to the script side and are behind a lock. The pose threads never take it: they read a view, the bones that
// have a skeleton, grouped by skeleton and sorted by record. A change is written to a view nothing reads and that view
// is then shown, so all bones of one call show up together. A pose thread holds a view only while it builds a skeleton that has a
// changed bone.
#pragma once
#include "../sdk/inc/main.h"

#include <algorithm>
#include <atomic>
#include <bitset>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <mutex>
#include <shared_mutex>

constexpr int kMaxBones = 512;
enum : int { kBoneRot = 1, kBoneXform = 2 };  // an entry's two parts: a rotation, a position offset with a scale

struct BoneView {
    struct Bone {
        const void* record;
        float q[4], pos[3], scale[3];
        int parts;
    };
    struct Group {
        const void* skeleton;
        int first, count;
    };
    Group groups[kMaxBones];
    Bone bones[kMaxBones];
    int groupCount = 0;

    const Group* find(const void* skeleton) const {
        for (int i = 0; i < groupCount; i++)
            if (groups[i].skeleton == skeleton) return &groups[i];
        return nullptr;
    }
};

// Where a ped, its skeleton and a bone of it are. The game's own look-ups in pose.cpp, made-up ones in the test.
struct BoneLookup {
    virtual ~BoneLookup() = default;
    virtual void* entity(const Entity& ped) = 0;                              // null: the ped is gone
    virtual const void* skeleton(void* entity, uint64_t* shape) = 0;          // null: none now. SHAPE changes with the model
    virtual const void* record(const Entity& ped, const void* skeleton, int tag) = 0;  // null: no such bone
};

// One bone of a call: the parts to set or to clear, what they get, and what became of it.
struct BoneChange {
    int tag = 0, set = 0, clear = 0;
    float q[4] = {0, 0, 0, 1}, pos[3] = {0, 0, 0}, scale[3] = {1, 1, 1};
    const void* record = nullptr;
    bool done = false;
};

class BoneTable {
public:
    int used() const { return used_.load(std::memory_order_relaxed); }  // any thread

    // The bones SKELETON gets, or null. A caller that gets one calls release(VIEW) when it is done with it. Any thread.
    const BoneView* acquire(const void* skeleton, int* view, const BoneView::Group** group) {
        for (;;) {
            const int i = active_.load();
            readers_[i].fetch_add(1);
            if (active_.load() != i) {  // changed in between: the view may be written now
                readers_[i].fetch_sub(1);
                continue;
            }
            if (const BoneView::Group* g = views_[i].find(skeleton)) return *view = i, *group = g, &views_[i];
            readers_[i].fetch_sub(1);
            return nullptr;
        }
    }
    void release(int view) { readers_[view].fetch_sub(1); }

    // Makes the N changes to PED's bones, shown together. A change to set needs its record. `done` says which were made: one that
    // isn't had no slot left. How many were.
    int apply(const Entity& ped, const void* skeleton, uint64_t shape, BoneChange* changes, int n, HMODULE owner) {
        std::lock_guard<std::shared_mutex> lock(mutex_);
        int mine[kMaxBones], count = 0, made = 0, at = 0;
        std::bitset<kMaxBones> taken;
        for (int i = 0; i < kMaxBones; i++) {
            taken[i] = slots_[i].parts != 0;
            if (taken[i] && slots_[i].ped == ped) mine[count++] = i;
        }
        for (int c = 0; c < n; c++) {
            BoneChange& b = changes[c];
            Slot* s = nullptr;
            for (int i = 0; i < count && !s; i++)
                if (slots_[mine[i]].tag == b.tag) s = &slots_[mine[i]];
            if (!b.set) {
                if (s) s->parts &= ~b.clear;  // the slot stays this bone's until the call ends: a later change may set it again
                b.done = true, made++;
                continue;
            }
            if (!s) {
                while (at < kMaxBones && taken[at]) at++;
                if (at == kMaxBones) continue;
                mine[count++] = at;
                s = &slots_[at++];
                *s = Slot{};
                s->ped = ped, s->tag = b.tag;
            }
            if (b.set & kBoneRot) memcpy(s->q, b.q, sizeof(s->q)), s->rotOwner = owner;
            if (b.set & kBoneXform)
                memcpy(s->pos, b.pos, sizeof(s->pos)), memcpy(s->scale, b.scale, sizeof(s->scale)), s->xformOwner = owner;
            s->parts |= b.set;
            s->skeleton = skeleton, s->shape = shape, s->record = b.record;
            b.done = true, made++;
        }
        if (made) show();
        return made;
    }

    // Takes PARTS off PED's bones (TAG 0: all of them).
    void clear(const Entity& ped, int tag, int parts) {
        take([&](const Slot& s) { return s.ped == ped && (!tag || s.tag == tag) ? parts : 0; });
    }
    // Takes off what OWNER set.
    void dropOwner(HMODULE owner) {
        take([&](const Slot& s) { return (s.rotOwner == owner ? kBoneRot : 0) | (s.xformOwner == owner ? kBoneXform : 0); });
    }
    void dropAll() {
        take([](const Slot&) { return kBoneRot | kBoneXform; });
    }

    // Each frame: every ped's skeleton is looked up once, and its bones only when the skeleton isn't the one they were found in.
    // A bone's slot is given back when its ped is gone. Without a skeleton, or without that bone in it, the slot waits: a ped can
    // get another model.
    void tick(BoneLookup& look) {
        if (!used() && !late_.load(std::memory_order_relaxed)) return;
        std::lock_guard<std::shared_mutex> lock(mutex_);
        bool changed = late_.load();
        std::bitset<kMaxBones> seen;
        for (int i = 0; i < kMaxBones; i++) {
            if (seen[i] || !slots_[i].parts) continue;
            const Entity ped = slots_[i].ped;
            void* entity = look.entity(ped);
            uint64_t shape = 0;
            const void* skeleton = entity ? look.skeleton(entity, &shape) : nullptr;
            for (int k = i; k < kMaxBones; k++) {
                Slot& s = slots_[k];
                if (!s.parts || !(s.ped == ped)) continue;
                seen[k] = true;
                if (!entity) {
                    s = Slot{};
                    changed = true;
                    continue;
                }
                if (skeleton && s.skeleton == skeleton && s.shape == shape && s.record) continue;
                const void* record = skeleton ? look.record(ped, skeleton, s.tag) : nullptr;
                if (record != s.record || (record && skeleton != s.skeleton)) changed = true;
                s.skeleton = skeleton, s.shape = shape, s.record = record;
            }
        }
        if (changed) show();
    }

private:
    struct Slot {
        int parts = 0;  // 0: free
        int tag = 0;
        Entity ped{};
        HMODULE rotOwner = nullptr, xformOwner = nullptr;  // the plugin that set the part last
        float q[4] = {}, pos[3] = {}, scale[3] = {};
        const void* skeleton = nullptr;
        uint64_t shape = 0;
        const void* record = nullptr;
    };
    static constexpr int kViews = 3;

    template <class Parts>
    void take(Parts partsOf) {
        std::lock_guard<std::shared_mutex> lock(mutex_);
        bool changed = false;
        for (Slot& s : slots_) {
            const int off = s.parts ? partsOf(s) & s.parts : 0;
            if (!off) continue;
            s.parts &= ~off;
            changed = true;
        }
        if (changed) show();
    }

    // The slots written to a view nothing reads, and that view shown. mutex_ held. When both other views are still read after about
    // a millisecond the tick does it.
    void show() {
        int used = 0;
        for (const Slot& s : slots_) used += s.parts != 0;
        if (!used) used_ = 0;  // at once: the hooks look at this first
        const int active = active_.load();
        int to = -1;
        for (int tries = 0; to < 0 && tries < 20000; tries++) {
            for (int i = 0; i < kViews && to < 0; i++)
                if (i != active && !readers_[i].load()) to = i;
            if (to < 0) YieldProcessor();
        }
        late_ = to < 0;
        if (to >= 0) {
            write(views_[to]);
            active_ = to;
        }
        used_ = used;
    }

    void write(BoneView& v) const {
        v.groupCount = 0;
        int in[kMaxBones];  // each slot's group
        for (int i = 0; i < kMaxBones; i++) {
            const Slot& s = slots_[i];
            in[i] = -1;
            if (!s.parts || !s.skeleton || !s.record) continue;
            int g = 0;
            while (g < v.groupCount && v.groups[g].skeleton != s.skeleton) g++;
            if (g == v.groupCount) v.groups[v.groupCount++] = {s.skeleton, 0, 0};
            v.groups[g].count++;
            in[i] = g;
        }
        for (int g = 0, first = 0; g < v.groupCount; g++) {
            v.groups[g].first = first;
            first += v.groups[g].count;
            v.groups[g].count = 0;
        }
        for (int i = 0; i < kMaxBones; i++) {
            if (in[i] < 0) continue;
            const Slot& s = slots_[i];
            BoneView::Group& g = v.groups[in[i]];
            BoneView::Bone& b = v.bones[g.first + g.count++];
            b.record = s.record, b.parts = s.parts;
            memcpy(b.q, s.q, sizeof(b.q)), memcpy(b.pos, s.pos, sizeof(b.pos)), memcpy(b.scale, s.scale, sizeof(b.scale));
        }
        for (int g = 0; g < v.groupCount; g++)
            std::sort(v.bones + v.groups[g].first, v.bones + v.groups[g].first + v.groups[g].count,
                      [](const BoneView::Bone& a, const BoneView::Bone& b) { return a.record < b.record; });
    }

    std::shared_mutex mutex_;  // all zeros, as the rest: the table takes no room in the file
    Slot slots_[kMaxBones];
    BoneView views_[kViews];
    std::atomic<int> active_{0}, readers_[kViews]{};
    std::atomic<int> used_{0};       // slots with a part: the hooks do nothing while it is 0
    std::atomic<bool> late_{false};  // the slots are newer than the view shown
};
