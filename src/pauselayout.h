// A plugin's rows in the game's pause menu: its layout file (data.rpf, pause_menu/screens/root/pause_menu_main.zmt) is edited in memory
// as the game reads it, so no game file is replaced. Each row is a copy of the list's Settings row that differs in its name only, and the
// game builds its list from that: it steps from row to row by the names (N49). No Windows and no game in here: selftest checks it.
#pragma once
#include "phonelayout.h"

namespace pauselayout {
using phonelayout::Tokens;

constexpr char kSettingsName[] = "PREFAB_List_Item_Settings";  // the Settings row's <Name>
constexpr char kSettingsText[] = "PM_INDX_SET";                // and its <Text>
constexpr char kRowName[] = "ViceHook_Row_";                   // our rows': this and the slot's number, from 1

inline bool says(const Tokens& t, size_t at, const char* v) { return t[at].type == phonelayout::kData && t[at].value == std::string(v, strlen(v) + 1); }

// OUT is the file IN with a row for each of the N slots after the Settings row; null, or why it was left alone. The list has 7 children in
// the game's own file and 8 when larp has put in its settings row, with Settings the 6th in both. Anything else is a file we don't know.
inline const char* addRows(const uint8_t* in, size_t size, const int* slots, int n, std::vector<uint8_t>& out) {
    Tokens t;
    if (!phonelayout::read(in, size, t)) return "it does not read as RBF0";
    size_t row = 0, found = 0;
    for (size_t i = 0; i < t.size(); i++) {
        if (t[i].type == phonelayout::kData && !t[i].value.compare(0, sizeof(kRowName) - 1, kRowName)) return "it has our rows already";
        if (t[i].type != phonelayout::kStruct || t[i].name != "Children") continue;
        const size_t end = phonelayout::past(t, i) - 1;
        size_t sixth = 0;
        int count = 0;
        for (size_t k = i + 1; k < end; k = phonelayout::past(t, k))
            if (t[k].type == phonelayout::kStruct && ++count == 6) sixth = k;
        const size_t name = sixth ? phonelayout::child(t, sixth, "Name") : 0;
        if (!name || !says(t, name + 1, kSettingsName)) continue;
        if (count != 7 && count != 8) return "its list has more or fewer rows than expected";
        row = sixth, found++;
    }
    if (found != 1) return "the Settings row is not in it once, as the sixth of a list";
    const size_t end = phonelayout::past(t, row), name = phonelayout::child(t, row, "Name") + 1;
    bool text = false;
    for (size_t i = row; i < end; i++) text |= says(t, i, kSettingsText);
    if (!text) return "the Settings row has another text";
    Tokens v(t.begin(), t.begin() + end);
    for (int i = 0; i < n; i++) {
        const size_t copy = v.size();
        v.insert(v.end(), t.begin() + row, t.begin() + end);
        v[copy + name - row].value = kRowName + std::to_string(slots[i] + 1) + '\0';
    }
    v.insert(v.end(), t.begin() + end, t.end());
    out = phonelayout::write(v);
    return nullptr;
}

// The game's buffered stream, the part its reader uses
struct Stream {
    void* device;
    uint64_t handle;
    const uint8_t* buffer;
    uint64_t start;  // where in the file the buffer's first byte is
    int at, filled, room;
    uint32_t more;
};
static_assert(sizeof(Stream) == 0x30, "the game's stream");

// The game's reader is about to be made for the file FILE of SIZE bytes, with four bytes of S read (RBF0). This is after larp's own edit:
// larp knows the file by a hash of all of it, so an edit made any earlier costs the player larp's settings row. larp hands the reader a
// stream of its own that holds the whole edited file, longer than the game's: that one is changed in place, as larp finds it again by its
// address. Otherwise S is the game's, which stays as it is, and OWN is the one to use. USE is the stream for the reader; null, or why S is.
inline const char* swapStream(Stream& s, const uint8_t* file, size_t size, const int* slots, int n, std::vector<uint8_t>& out, Stream& own, Stream*& use) {
    use = &s;
    if (!s.buffer || s.start || s.at != 4 || s.filled < 4) return "its reader does not start where expected";
    const size_t have = static_cast<size_t>(s.filled);
    const bool edited = have > size;
    if (!edited && memcmp(s.buffer, file, have)) return "it was changed on the way in a way we don't know";
    if (const char* why = edited ? addRows(s.buffer, have, slots, n, out) : addRows(file, size, slots, n, out)) return out.clear(), why;
    if (!edited) own = s, use = &own;
    use->buffer = out.data(), use->filled = use->room = static_cast<int>(out.size());
    return nullptr;
}

}  // namespace pauselayout
