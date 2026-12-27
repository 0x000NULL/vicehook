// The table of text labels (textlabel.cpp): the text a plugin or ViceHook itself gave a label, handed to the game the way its
// own texts are. No hook in here, so tests/selftest.cpp runs it as it is.
//
// The game's threads look a label up without a lock, and the game keeps the pointer to a text while the label shows. So a slot
// never moves and is never freed. A slot has three buffers used in turn, so a text just taken away is not written over by the next
// change. A cleared slot is used again last: the one cleared longest ago goes first, and one never used before that.
#pragma once
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <shared_mutex>

constexpr int kLabels = 1152;
constexpr int kLabelsKept = 128;    // of them for ViceHook's own (pause rows and pages, radio names): plugins get the other 1,024
constexpr size_t kTextMax = 512;    // bytes with the NUL, UTF-8

// An entry of the game's text: slot 1 of its table writes the text pointer to the record's +0x18.
struct TextEntry {
    const void* const* vtable;
    std::atomic<const char*> text;
};
inline bool entryNo(const TextEntry*, int, void*) { return false; }
inline bool entryGet(const TextEntry* self, int, void* record) {
    *reinterpret_cast<const char**>(static_cast<uint8_t*>(record) + 0x18) = self->text.load();
    return true;
}
inline const void* const kEntryVtable[16] = {
    reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryGet), reinterpret_cast<const void*>(&entryNo),
    reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryNo),
    reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryNo),
    reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryNo),
    reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryNo), reinterpret_cast<const void*>(&entryNo),
    reinterpret_cast<const void*>(&entryNo)};

// All zeros at the start, so its 1.8 MB take no room in the file: the entry's table is written with the first text.
class LabelTable {
public:
    // The entry of a label set here, or null. Any thread, no lock. ASKED counts the finds.
    TextEntry* find(uint32_t hash, uint32_t* asked = nullptr) {
        if (!hash || !maybe_[hash % kMaybe].load(std::memory_order_acquire)) return nullptr;
        const int i = at(hash);
        if (i < 0) return nullptr;
        if (asked) *asked = ++labels_[i].asked;
        return &labels_[i].entry;
    }
    uint32_t asked(uint32_t hash) const {
        const int i = hash ? at(hash) : -1;
        return i < 0 ? 0 : labels_[i].asked.load();
    }

    enum Result { kSet, kFull, kTooLong };
    // OWN: ViceHook's own, which may use the kept slots. OWNER is whose it is when a module is dropped.
    Result set(HMODULE owner, bool own, uint32_t hash, const char* text) {
        const size_t n = strlen(text);
        if (n >= kTextMax) return kTooLong;
        std::lock_guard<std::shared_mutex> lock(mutex_);
        int i = at(hash);
        const bool had = i >= 0;
        if (!own && (!had || labels_[i].own) && theirs_ >= kLabels - kLabelsKept) return kFull;
        if (!had) i = oldestFree();
        if (i < 0) return kFull;
        Label& l = labels_[i];
        if (!had || strcmp(text_[i][l.shown], text)) {
            const int next = (l.shown + 1) % kTexts;
            memcpy(text_[i][next], text, n + 1);
            l.entry.vtable = kEntryVtable;
            l.entry.text = text_[i][next];
            l.shown = next;
        }
        if (had && !l.own) theirs_--;
        if (!own) theirs_++;
        l.owner = owner, l.own = own;
        if (!had) {
            l.asked = 0;
            hash_[i].store(hash, std::memory_order_release);
            maybe_[hash % kMaybe].fetch_add(1, std::memory_order_release);
        }
        return kSet;
    }

    void clear(uint32_t hash) {
        std::lock_guard<std::shared_mutex> lock(mutex_);
        if (const int i = hash ? at(hash) : -1; i >= 0) free(i);
    }
    void dropOwner(HMODULE owner) {
        std::lock_guard<std::shared_mutex> lock(mutex_);
        for (int i = 0; i < kLabels; i++)
            if (hash_[i].load() && labels_[i].owner == owner) free(i);
    }
    void dropAll() {
        std::lock_guard<std::shared_mutex> lock(mutex_);
        for (int i = 0; i < kLabels; i++)
            if (hash_[i].load()) free(i);
    }

private:
    static constexpr int kTexts = 3;
    static constexpr uint32_t kMaybe = 4096;
    struct Label {
        TextEntry entry;
        HMODULE owner;
        uint64_t freed;                // when it was cleared, counted up; 0: never used
        std::atomic<uint32_t> asked;   // the game's look-ups of it
        int shown;
        bool own;
    };

    int at(uint32_t hash) const {
        for (int i = 0; i < kLabels; i++)
            if (hash_[i].load(std::memory_order_relaxed) == hash) {
                std::atomic_thread_fence(std::memory_order_acquire);
                return i;
            }
        return -1;
    }
    int oldestFree() const {  // mutex_ held
        int best = -1;
        for (int i = 0; i < kLabels; i++)
            if (!hash_[i].load() && (best < 0 || labels_[i].freed < labels_[best].freed)) best = i;
        return best;
    }
    void free(int i) {  // mutex_ held. The text stays as it was for a reader still holding it.
        maybe_[hash_[i].load() % kMaybe].fetch_sub(1, std::memory_order_release);
        hash_[i].store(0, std::memory_order_release);
        labels_[i].freed = ++freed_;
        if (!labels_[i].own) theirs_--;
    }

    std::atomic<uint32_t> hash_[kLabels];    // 0: free. Packed, as a look-up walks it
    std::atomic<uint16_t> maybe_[kMaybe];    // how many labels have a hash with these low bits: 0 ends most look-ups at once
    Label labels_[kLabels];
    char text_[kLabels][kTexts][kTextMax];
    std::shared_mutex mutex_;  // all zeros, as the rest: the table takes no room in the file
    int theirs_ = 0;       // labels that aren't ViceHook's own
    uint64_t freed_ = 0;
};
