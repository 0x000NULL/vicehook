// The phone's home screen made to scroll: its layout file (data.rpf, phone/app_homescreen/screens/homescreen_main.zmt) is
// edited in memory as the game reads it, so no game file is replaced. The panel of tiles goes into a scroll viewer that
// shows four rows; the game's own code moves it to the tile with the focus. No Windows and no game in here: selftest checks it.
//
// The file is RBF0, a stream of tokens: u16 0xFFFF closes an element, 0xFFFD is u32 length and bytes, 0xFFFB a version word,
// and anything else is a name's index (low 12 bits) with a type (high 4), the name's text following its first use. Moving
// elements moves first uses, so the file is read into tokens and written out again with the names numbered anew.
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace phonelayout {

enum : uint8_t { kStruct = 0, kInt = 1, kTrue = 2, kFalse = 3, kFloat = 4, kVec3 = 5, kString = 6, kClose = 16, kData, kVersion };
struct Token { uint8_t type; std::string name, value; };
using Tokens = std::vector<Token>;

inline bool read(const uint8_t* in, size_t size, Tokens& out) {
    if (size < 4 || memcmp(in, "RBF0", 4)) return false;
    size_t at = 4;
    std::vector<std::string> names;
    auto take = [&](size_t n, std::string& s) {
        if (n > size - at) return false;
        s.assign(reinterpret_cast<const char*>(in) + at, n), at += n;
        return true;
    };
    auto u16 = [&](uint32_t& v) { return size - at >= 2 && (v = in[at] | in[at + 1] << 8, at += 2, true); };
    int depth = 0;
    while (at < size) {
        uint32_t tag, n, hi;
        Token t{};
        if (!u16(tag)) return false;
        if (tag == 0xFFFF) {
            t.type = kClose;
            if (--depth < 0) return false;
        } else if (tag == 0xFFFB) {
            t.type = kVersion;
            if (!take(2, t.value)) return false;
        } else if (tag == 0xFFFD) {
            t.type = kData;
            if (!u16(n) || !u16(hi) || !take(n | hi << 16, t.value)) return false;
        } else {
            t.type = static_cast<uint8_t>(tag >> 12);
            const uint32_t i = tag & 0xFFF;
            if (t.type > kString || i > names.size()) return false;
            if (i == names.size()) {
                std::string s;
                if (!u16(n) || !take(n, s)) return false;
                names.push_back(s);
            }
            t.name = names[i];
            size_t len = t.type == kStruct ? 6 : t.type == kInt || t.type == kFloat ? 8 : t.type == kVec3 ? 24 : 0;
            if (t.type == kString) {
                if (!u16(n)) return false;
                len = n;
            }
            if (!take(len, t.value)) return false;
            depth += t.type == kStruct;
        }
        out.push_back(std::move(t));
    }
    return depth == 0;
}

inline std::vector<uint8_t> write(const Tokens& in) {
    std::vector<uint8_t> out{'R', 'B', 'F', '0'};
    std::map<std::string, uint32_t> names;
    auto u16 = [&](size_t v) { out.push_back(static_cast<uint8_t>(v)), out.push_back(static_cast<uint8_t>(v >> 8)); };
    auto text = [&](const std::string& s) { out.insert(out.end(), s.begin(), s.end()); };
    for (const Token& t : in) {
        if (t.type == kClose) {
            u16(0xFFFF);
        } else if (t.type == kVersion) {
            u16(0xFFFB);
        } else if (t.type == kData) {
            u16(0xFFFD), u16(t.value.size() & 0xFFFF), u16(t.value.size() >> 16);
        } else {
            const auto [it, first] = names.emplace(t.name, static_cast<uint32_t>(names.size()));
            u16(it->second | t.type << 12);
            if (first) u16(t.name.size()), text(t.name);
            if (t.type == kString) u16(t.value.size());
        }
        text(t.value);
    }
    return out;
}

// Pieces of a layout as tokens
inline Token open(const char* name, int attributes = 0) { return {kStruct, name, {0, 0, 0, 0, static_cast<char>(attributes), 0}}; }
inline Token close() { return {kClose, {}, {}}; }
inline Token type(const char* v) { return {kString, "type", v}; }
inline Token number(uint8_t kind, const char* name, int v) {
    Token t{kind, name, std::string(8, '\0')};
    const int64_t i = v;
    const double f = v;
    memcpy(&t.value[0], kind == kInt ? static_cast<const void*>(&i) : &f, 8);
    return t;
}
inline void put(Tokens& to, std::initializer_list<Token> v) { to.insert(to.end(), v); }
inline void word(Tokens& to, const char* name, const char* v) { put(to, {open(name), {kData, {}, std::string(v, strlen(v) + 1)}, close()}); }

// The token after the element (or the attribute) at AT
inline size_t past(const Tokens& t, size_t at) {
    int depth = 0;
    do depth += t[at].type == kStruct ? 1 : t[at].type == kClose ? -1 : 0;
    while (++at < t.size() && depth > 0);
    return at;
}
// The child NAME of the element at AT, or 0
inline size_t child(const Tokens& t, size_t at, const char* name) {
    const size_t end = past(t, at) - 1;
    for (size_t i = at + 1; i < end; i = past(t, i))
        if (t[i].type == kStruct && t[i].name == name) return i;
    return 0;
}

constexpr int kRow = 176;      // a tile is 144 high with 32 under it
constexpr int kRowsShown = 4;  // the room is 707 to 803, as the app's name and the widget come and go
constexpr char kPanel[] = "WPAN_AppList";

// Whether a file read by the UI can be the home screen's: cheap, for every file
inline bool maybeHome(const uint8_t* in, size_t size) {
    if (!in || size < 4096 || size > (1u << 20) || memcmp(in, "RBF0", 4)) return false;
    for (const uint8_t *p = in, *end = in + size - sizeof(kPanel); (p = static_cast<const uint8_t*>(memchr(p, 'W', end - p))) != nullptr; p++)
        if (!memcmp(p, kPanel, sizeof(kPanel))) return true;
    return false;
}

// Whether the element at AT has the number NAME with this value
inline bool has(const Tokens& t, size_t at, const char* name, double v) {
    for (size_t i = at + 1; at && t[i].type != kClose; i = past(t, i))
        if (t[i].type == kFloat && t[i].name == name) return !memcmp(t[i].value.data(), &v, 8);
    return false;
}

// OUT is the file IN with the tiles' panel in a scroll viewer; null, or why it was left alone. kScrollsAlready (compare the
// pointer) when another mod's layout has the tiles in a viewer: nothing to edit, and the home screen scrolls.
inline constexpr char kScrollsAlready[] = "its tiles are in a scroll viewer already";
inline const char* makeScroll(const uint8_t* in, size_t size, std::vector<uint8_t>& out) {
    Tokens t;
    if (!read(in, size, t)) return "it does not read as RBF0";
    size_t at = 0, found = 0;
    for (size_t i = 0; i + 1 < t.size(); i++) {
        if (t[i].type != kStruct || t[i].name != "Item" || t[i + 1].type != kString) continue;
        if (t[i + 1].value == "rage__fwuiScrollViewer") {  // another mod's layout may scroll already
            const size_t kids = child(t, i, "Children");
            for (size_t k = kids; kids && k < past(t, kids); k++)
                if (t[k].type == kData && !strcmp(t[k].value.c_str(), kPanel)) return kScrollsAlready;
        }
        if (t[i + 1].value != "rage__fwuiWrapPanel") continue;
        const size_t name = child(t, i, "Name");
        if (name && t[name + 1].type == kData && !strcmp(t[name + 1].value.c_str(), kPanel)) at = i, found++;
    }
    if (found != 1) return "the tiles' panel is not in it once";
    const size_t end = past(t, at), box = child(t, at, "LayoutParams"), acts = child(t, at, "BehaviorSet"), place = child(t, at, "DependencyLayoutParams");
    // The sizes below are right for this panel only: at another width the phone could freeze the game (see the panel's width).
    if (!box || !acts || !place || !has(t, box, "leftMargin", 64) || !has(t, box, "rightMargin", 64) ||
        !has(t, child(t, at, "SpecializedLayoutParams"), "padding", 32))
        return "the tiles' panel is not as expected";

    Tokens v(t.begin(), t.begin() + at);
    // The viewer takes the panel's place in the grid and its part in moving the focus. Its height is whole rows, and the panel's
    // is too with its margins, so both ends of the list show no part of a row.
    put(v, {open("Item", 1), type("rage__fwuiScrollViewer"), open("LayoutParams"), number(kFloat, "height", kRowsShown * kRow)});
    word(v, "widthContentMode", "CONTENT_MODE_AUTO"), word(v, "heightContentMode", "CONTENT_MODE_RAW");
    word(v, "horizontalAlignment", "HALIGN_STRETCH"), word(v, "verticalAlignment", "VALIGN_TOP");
    v.push_back(close());
    v.insert(v.end(), t.begin() + acts, t.begin() + past(t, acts));
    put(v, {open("SpecializedLayoutParams", 1), type("rage__ScrollViewerParams"), {kFalse, "scrollHorizontally", {}}, close()});
    v.insert(v.end(), t.begin() + place, t.begin() + past(t, place));
    word(v, "Name", "SV_AppList");
    v.push_back(open("Children"));
    // The panel is 16 narrower than the viewer (672 for its four tiles, 64 and 48 beside them, in 800). At the same width
    // rounding makes it 0.00003 too wide, and as sideways scrolling is off the game then turns the scroll position from 0 to
    // 0.00003 and back, laying the screen out again each time, for ever: the phone freezes the game as it opens.
    put(v, {open("Item", 1), type("rage__fwuiWrapPanel"), open("LayoutParams"), number(kFloat, "leftMargin", 64), number(kFloat, "topMargin", 16),
            number(kFloat, "rightMargin", 48), number(kFloat, "bottomMargin", 16), number(kFloat, "width", 672)});
    word(v, "widthContentMode", "CONTENT_MODE_RAW"), word(v, "heightContentMode", "CONTENT_MODE_AUTO");
    word(v, "horizontalAlignment", "HALIGN_LEFT"), word(v, "verticalAlignment", "VALIGN_TOP");
    put(v, {close(), open("BehaviorSet"), open("Behaviors"), open("Item", 1), type("rage__fwuiDisplayObjectBehavior")});
    word(v, "SymbolName", "flash.display.Sprite");
    put(v, {close(), close(), close()});
    for (size_t i = at + 2; i < end - 1; i = past(t, i))  // the rest of the panel as it was: its bindings, padding and name
        if (i != box && i != acts && i != place) v.insert(v.end(), t.begin() + i, t.begin() + past(t, i));
    put(v, {close(), close()});
    word(v, "MomentumType", "EASE_quadratic_EO"), word(v, "MomentumDurationId", "LONG_SMOOTH");
    v.push_back(close());
    v.insert(v.end(), t.begin() + end, t.end());
    out = write(v);
    return nullptr;
}

}  // namespace phonelayout
