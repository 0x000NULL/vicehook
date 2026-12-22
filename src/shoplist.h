// The shops' item lists with a plugin's changes in them. A shop's record in the game's catalogue holds a pointer to its list (8-byte pairs of item and
// category) at +8, a u16 count at +0x10 and a u16 capacity at +0x12: a TableSwap (core.h) for each changed shop. The game's own list is never written.
// Any thread may read a shop's list, so a list made here is never changed or freed once it was in: a reader that still holds it reads valid pairs. Each is a
// few KB. A list with the same pairs as an earlier one is that one again, so an item that goes in and out all day makes no more of them.
// A reader may read the pointer and the count in either order, with several changes between the two. So the pointer and the count change in two swaps, a
// longer list's count last and a shorter one's first. Every list made here has kSpare empty pairs after its end; the game's own has none. Each shop
// remembers the smallest room of any list and the largest count that were in since its last wait, and before a swap that would make that count larger than
// that room, kSettleMs pass. A reader would have to stand still between its two reads for that long to look past the end.
// A shop is known by its key, not by its record: the game may load the catalogue again, also in a wait, and then the old record is gone.
// No game code runs here, so the self-test uses it on made-up records. Script thread only.
#pragma once
#include "core.h"

#include <windows.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace shoplist {
constexpr uint32_t kListAt = 8, kCountAt = 0x10, kCapacityAt = 0x12;  // in a shop's record
constexpr uint32_t kSpare = 64;
constexpr DWORD kSettleMs = 2;
constexpr unsigned kMaxLists = 4096;  // after that many, an add that needs a new one is refused. Taking out isn't.

struct Pair {
    uint32_t item, category;
    bool operator==(const Pair& o) const { return item == o.item && category == o.category; }
};
using Pairs = std::vector<Pair>;

inline bool copy(void* to, const void* from, size_t n) {
    __try {
        memcpy(to, from, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline void waitMs() {  // kSettleMs at least: Sleep alone may come back sooner
    LARGE_INTEGER hz{}, from{}, now{};
    QueryPerformanceFrequency(&hz), QueryPerformanceCounter(&from);
    do Sleep(kSettleMs), QueryPerformanceCounter(&now);
    while ((now.QuadPart - from.QuadPart) * 1000 < static_cast<LONGLONG>(kSettleMs) * hz.QuadPart);
}

class ShopLists {
public:
    // RECORDOF finds a shop's record by its key now (null: none). SETTLE is the wait; the self-test looks at the record in it.
    explicit ShopLists(std::function<uint8_t*(uint32_t)> recordOf, unsigned max = kMaxLists, std::function<void()> settle = waitMs)
        : recordOf_(std::move(recordOf)), max_(max), settle_(std::move(settle)) {}

    unsigned made() const { return static_cast<unsigned>(lists_.size()); }  // lists left allocated so far
    bool changed(uint32_t shop) const {
        return std::any_of(shops_.begin(), shops_.end(), [&](const Shop& s) { return s.key == shop; });
    }

    // The count and capacity of SHOP's own list, the game's, while it is changed.
    bool own(uint32_t shop, uint32_t* count, uint32_t* capacity) const {
        for (const Shop& s : shops_)
            if (s.key == shop) return *count = s.swap.origCount, *capacity = s.swap.origCap, true;
        return false;
    }

    // Puts the pair P at the end of SHOP's list. "" when it is in the list afterwards, else why not.
    std::string add(uint32_t shop, Pair p) {
        Shop s;
        if (const std::string why = open(shop, &s); !why.empty()) return why;
        if (std::find(s.pairs.begin(), s.pairs.end(), p) != s.pairs.end()) return "";
        if (s.pairs.size() >= 0xFFFF) return "the shop's list is full";
        Pairs pairs = s.pairs;
        pairs.push_back(p);
        return publish(s, pairs, true);
    }
    // Takes ITEM out of SHOP's list, under CATEGORY or (0) under any. FOUND says whether it was there. "" unless it couldn't be taken out.
    std::string remove(uint32_t shop, uint32_t item, uint32_t category, bool* found) {
        Shop s;
        *found = false;
        if (const std::string why = open(shop, &s); !why.empty()) return why;
        Pairs pairs = s.pairs;
        pairs.erase(std::remove_if(pairs.begin(), pairs.end(), [&](const Pair& q) { return q.item == item && (!category || q.category == category); }), pairs.end());
        *found = pairs.size() < s.pairs.size();
        return *found ? publish(s, pairs, false) : "";
    }
    // Gives every shop the game's own list back and forgets the changes. A record that doesn't hold our list is left as it is. Returns how many shops
    // didn't get theirs back; one whose record can't be read or written now stays known, for the next drop.
    int drop() {
        int left = 0;
        for (Shop s : std::vector<Shop>(shops_)) left += !open(s.key, &s).empty() || (!s.swap.ours && s.in == s.swap.origCount) || !publish(s, s.own, false).empty();
        return left;
    }

private:
    struct List {
        uint8_t* at;
        Pairs pairs;
    };
    struct Shop {
        uint32_t key = 0;
        TableSwap swap{"shop", kListAt, kCountAt, kCapacityAt};
        Pairs own, pairs;  // the game's own list, and the IN pairs the shop offers now
        uint32_t room = 0, in = 0;     // the pairs that can be read in the list that is in, and the count that is in
        uint32_t least = 0, most = 0;  // the smallest room and the largest count that were in since the last wait
    };
    std::function<uint8_t*(uint32_t)> recordOf_;
    unsigned max_;
    std::function<void()> settle_;
    std::vector<Shop> shops_;  // those that aren't as the game made them
    std::vector<List> lists_;  // every list made here

    void forget(uint32_t shop) {
        shops_.erase(std::remove_if(shops_.begin(), shops_.end(), [&](const Shop& s) { return s.key == shop; }), shops_.end());
    }
    // The list, count and capacity in the record REC.
    static bool read(const uint8_t* rec, uint8_t** list, uint16_t* count, uint16_t* capacity) {
        return rec && copy(list, rec + kListAt, sizeof(*list)) && copy(count, rec + kCountAt, sizeof(*count)) && copy(capacity, rec + kCapacityAt, sizeof(*capacity));
    }
    // S becomes SHOP as it is now: what is known of its changes, or its record's own list when there are none (the game may have loaded the catalogue
    // again since). A record that can't be read forgets nothing: it may come back as it was.
    std::string open(uint32_t shop, Shop* s) {
        uint8_t *rec = recordOf_(shop), *list = nullptr;
        uint16_t count = 0, capacity = 0;
        if (!read(rec, &list, &count, &capacity)) return "the shop's record could not be read";
        const auto known = std::find_if(shops_.begin(), shops_.end(), [&](const Shop& k) { return k.key == shop; });
        if (known != shops_.end()) {
            // With the game's own list in and its own count, there is nothing left of the changes: perhaps a new list in the place of a freed one
            if (list == (known->swap.ours ? known->swap.ours : known->swap.origBase) && (known->swap.ours || count != known->swap.origCount)) {
                const uint16_t in = static_cast<uint16_t>(known->in);
                if (count != in) known->most = std::max<uint32_t>(known->most, count), copy(rec + kCountAt, &in, sizeof(in));  // not from here: put right first, but a reader may hold it
                *s = *known;
                return "";
            }
            if (known->swap.ours) vhLog("shop 0x%08X: the game has loaded its item catalogue again, so what was changed in the old list is gone; change it again", shop);
            shops_.erase(known);
        }
        *s = Shop{};
        s->key = shop;
        if (capacity && capacity < count) return "the shop's capacity is smaller than its count, so its layout isn't the known one";
        s->own.resize(count);
        if (count && (!list || !copy(s->own.data(), list, count * sizeof(Pair)))) return "the shop's list could not be read";
        s->pairs = s->own, s->room = s->in = s->least = s->most = count;
        s->swap.origBase = list, s->swap.origCount = count, s->swap.origCap = capacity;
        return "";
    }
    // A list with PAIRS and kSpare empty ones after them: one made before, else a new one. Null when memory is short.
    uint8_t* listOf(const Pairs& pairs, bool mayMake, bool* spent) {
        for (const List& l : lists_)
            if (l.pairs == pairs) return l.at;
        if ((*spent = !mayMake)) return nullptr;
        auto* at = static_cast<uint8_t*>(calloc(pairs.size() + kSpare, sizeof(Pair)));
        if (!at) return nullptr;
        if (!pairs.empty()) memcpy(at, pairs.data(), pairs.size() * sizeof(Pair));
        lists_.push_back({at, pairs});
        return at;
    }
    // One swap: LIST, which holds PAIRS, with the first COUNT of them in S's record, which is looked up again each time. After a wait when a reader may
    // hold a count that LIST has no room for, or a list that has no room for COUNT.
    bool put(Shop& s, uint8_t* list, const Pairs& pairs, uint32_t count, bool grows) {
        const uint32_t room = static_cast<uint32_t>(pairs.size()) + (list == s.swap.origBase ? 0 : kSpare);
        const bool wait = s.most > room || count > s.least;
        if (wait) settle_();
        uint8_t *rec = recordOf_(s.key), *now = nullptr;
        uint16_t in = 0, capacity = 0;
        if (!read(rec, &now, &in, &capacity)) return false;  // before swapPublish, which would take it for a catalogue loaded again
        if (wait) s.least = s.room, s.most = std::max<uint32_t>(s.in, in);
        if (!swapPublish(s.swap, rec, list, static_cast<uint16_t>(count), grows)) return false;
        s.room = room, s.in = count, s.pairs = Pairs(pairs.begin(), pairs.begin() + count);
        s.least = std::min(s.least, room), s.most = std::max(s.most, count);
        return true;
    }
    // Makes PAIRS the list of S's shop. ADDS: a pair was put in. Only that is refused at the cap.
    std::string publish(Shop& s, const Pairs& pairs, bool adds) {
        bool spent = false;
        const bool back = pairs == s.own;
        uint8_t* const to = back ? s.swap.origBase : listOf(pairs, !adds || made() < max_, &spent);
        if (!to) return spent ? "this session has made as many changes as it can (each keeps a list in memory)" : "no memory for the new list";
        if (!s.swap.origBase) {  // a shop with no list at all: an empty one of ours stands for it from now on, as a TableSwap needs an array to give back
            uint8_t *rec = recordOf_(s.key), *none = listOf({}, true, &spent);
            const uint16_t zero = 0;
            if (!rec || !none || !copy(rec + kCapacityAt, &zero, sizeof(zero))) return "the shop's list could not be swapped in";
            if (!copy(rec + kListAt, &none, sizeof(none))) return copy(rec + kCapacityAt, &s.swap.origCap, sizeof(zero)), "the shop's list could not be swapped in";
            s.swap.origBase = none, s.swap.origCap = 0;
        }
        const Pairs before = s.pairs;
        uint8_t* const from = s.swap.ours ? s.swap.ours : s.swap.origBase;
        const uint32_t n = static_cast<uint32_t>(pairs.size()), was = s.in;
        const bool grows = n > was;
        const bool ok = grows ? put(s, to, pairs, was, true) && put(s, to, pairs, n, true) : put(s, from, before, n, false) && put(s, to, pairs, n, false);
        if (!ok && s.swap.origBase) put(s, from, before, was, !grows);  // as it was
        forget(s.key);
        // Also after a failure: our list may still be in, or the game's own with a smaller count, and must not be taken for the game's state later
        if (s.swap.ours || (s.swap.origBase && s.in != s.swap.origCount)) shops_.push_back(s);
        if (ok) return "";
        return s.swap.origBase ? "the shop's list could not be swapped in" : "the game has loaded its shop lists again, and its new list is left as it is";
    }
};
}  // namespace shoplist
