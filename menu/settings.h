// ViceMenu's saved settings (ViceMenu.ini), key names and spawn search, kept apart from menu.cpp so
// tests/settingstest.cpp can check them without the game.
#pragma once
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <system_error>
#include <vector>

namespace vm {

// The menu's own health regeneration (M15): RATE points a second, DT seconds since the last frame (at most half a
// second counts, so a pause gives no burst). CARRY keeps the fraction between frames; the health to set is returned,
// never above MAX.
inline int regenStep(float& carry, float rate, float dt, int health, int max) {
    if (rate <= 0.f || health >= max) return carry = 0.f, health;
    carry += rate * (dt < 0.5f ? dt : 0.5f);
    const int add = static_cast<int>(carry);
    carry -= static_cast<float>(add);
    return health + add < max ? health + add : max;
}

// A small ini: [section] then key=value lines, ; or # comments. Unknown and malformed lines are counted in
// `bad` and skipped, so a damaged file never stops the menu: every value it lacks keeps its default.
struct Ini {
    struct Row { std::string section, key, value; };
    std::vector<Row> rows;
    int bad = 0;

    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
        return a == std::string::npos ? "" : s.substr(a, b - a + 1);
    }

    // Where a [header]'s last ] is, 0 when there is none. A ] at the line's end is always it, so a name may hold one.
    // Otherwise it's the first ] with nothing but a ; or # comment after it.
    static size_t headerEnd(const std::string& line) {
        if (line.back() == ']') return line.size() - 1;
        for (size_t at = line.find(']'); at != std::string::npos; at = line.find(']', at + 1)) {
            const size_t next = line.find_first_not_of(" \t", at + 1);
            if (line[next] == ';' || line[next] == '#') return at;
        }
        return 0;
    }

    // One line of an ini. A Header sets SECTION, which is "?" for a broken one (BadHeader); a Pair sets KEY and VALUE.
    enum Kind { Blank, Header, BadHeader, Pair, Bad };
    static Kind readLine(const std::string& raw, std::string* section, std::string* key, std::string* value) {
        const std::string line = trim(raw);
        if (line.empty() || line[0] == ';' || line[0] == '#') return Blank;
        if (line[0] == '[') {
            const size_t end = headerEnd(line);
            if (end < 2) return *section = "?", BadHeader;
            return *section = trim(line.substr(1, end - 1)), Header;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) return Bad;
        *key = trim(line.substr(0, eq)), *value = trim(line.substr(eq + 1));
        return Pair;
    }

    static Ini parse(const std::string& text) {
        Ini ini;
        std::string section, key, value;
        size_t at = 0;
        while (at <= text.size()) {
            size_t nl = text.find('\n', at);
            const Kind kind = readLine(text.substr(at, nl == std::string::npos ? std::string::npos : nl - at), &section, &key, &value);
            at = nl == std::string::npos ? text.size() + 1 : nl + 1;
            if (kind == Pair) ini.rows.push_back({section, key, value});
            else if (kind == Bad || kind == BadHeader) ini.bad++;
        }
        return ini;
    }

    const std::string* get(const std::string& section, const std::string& key) const {
        const std::string* found = nullptr;  // the last one wins, as a hand edit appended below expects
        for (auto& r : rows)
            if (r.section == section && _stricmp(r.key.c_str(), key.c_str()) == 0) found = &r.value;
        return found;
    }

    void set(const std::string& section, const std::string& key, const std::string& value) {
        rows.push_back({section, key, value});
    }

    std::string text() const {
        std::string out, section = "\x01";
        for (auto& r : rows) {
            if (r.section != section) {
                section = r.section;
                out += (out.empty() ? "[" : "\n[") + section + "]\n";
            }
            out += r.key + "=" + r.value + "\n";
        }
        return out;
    }
};

// Whole decimal or 0x hex numbers only: "12abc" is not 12.
inline bool parseInt(const std::string& s, long long* out) {
    if (s.empty()) return false;
    char* end = nullptr;
    bool hex = s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
    long long v = static_cast<long long>(hex ? strtoull(s.c_str() + 2, &end, 16) : strtoll(s.c_str(), &end, 10));
    if (!end || *end || (hex && s.size() == 2)) return false;
    *out = v;
    return true;
}

inline bool parseU64(const std::string& s, uint64_t* out) {
    if (s.size() < 3 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    char* end = nullptr;
    uint64_t v = strtoull(s.c_str() + 2, &end, 16);
    if (!end || *end) return false;
    *out = v;
    return true;
}

// A choice index from the ini: the default unless the value is a whole number in [0, n).
inline int choiceOr(const std::string* v, int n, int def) {
    long long i;
    return v && parseInt(*v, &i) && i >= 0 && i < n ? static_cast<int>(i) : def;
}

inline bool boolOr(const std::string* v, bool def) {
    if (!v) return def;
    if (*v == "1" || _stricmp(v->c_str(), "true") == 0 || _stricmp(v->c_str(), "on") == 0) return true;
    if (*v == "0" || _stricmp(v->c_str(), "false") == 0 || _stricmp(v->c_str(), "off") == 0) return false;
    return def;
}

// ---- A mod's own .ini (B87): read by the parser above, changed one line at a time so comments and order stay. Names of
// sections and keys ignore case, and the last of a doubled key counts, in reading and in writing.

// Where VALUE's own text ends: a ; after a space or a tab, or at its start, begins a comment.
inline size_t iniValueEnd(const std::string& value) {
    for (size_t at = value.find(';'); at != std::string::npos; at = value.find(';', at + 1))
        if (at == 0 || value[at - 1] == ' ' || value[at - 1] == '\t') return at;
    return value.size();
}
inline bool iniFind(const Ini& ini, const std::string& section, const std::string& key, std::string* out) {
    const Ini::Row* found = nullptr;
    for (auto& r : ini.rows)
        if (_stricmp(r.key.c_str(), key.c_str()) == 0 && _stricmp(r.section.c_str(), section.c_str()) == 0) found = &r;
    if (found) *out = Ini::trim(found->value.substr(0, iniValueEnd(found->value)));
    return found != nullptr;
}
// Can these names and this value stand in an .ini and be read back as they are? VALUE null: the key is taken out.
inline bool iniNameOk(const std::string& section, const std::string& key) {
    auto plain = [](const std::string& s) { return s.size() <= 256 && s.find_first_of("\r\n\0", 0, 3) == std::string::npos && Ini::trim(s) == s; };
    return plain(section) && plain(key) && section.find(']') == std::string::npos && section != "?" && !key.empty() &&
           key.find('=') == std::string::npos && key[0] != ';' && key[0] != '#' && key[0] != '[';
}
inline bool iniValueOk(const std::string& value) {
    return value.find_first_of("\r\n\0", 0, 3) == std::string::npos && Ini::trim(value) == value && iniValueEnd(value) == value.size();
}
// TEXT with that key set (VALUE null: taken out, each time it is there). Every other byte stays. A new key goes under the
// last key of its section, a new section at the end; new lines end as the file's first one does (CRLF in an empty file).
inline std::string iniSet(const std::string& text, const std::string& section, const std::string& key, const std::string* value) {
    const size_t mark = text.rfind("\xEF\xBB\xBF", 0) == 0 ? 3 : 0;
    const size_t firstEnd = text.find('\n');
    const std::string eol = firstEnd == std::string::npos || (firstEnd && text[firstEnd - 1] == '\r') ? "\r\n" : "\n";
    std::string now, k, v, out;
    size_t from = std::string::npos, to = 0;                // the value to replace: the last one
    size_t under = section.empty() ? mark : std::string::npos;  // where a new line goes: under the header or the last key
    size_t copied = 0;
    for (size_t at = mark; at < text.size();) {
        size_t next = text.find('\n', at);
        next = next == std::string::npos ? text.size() : next + 1;
        const std::string line = text.substr(at, next - at);
        const Ini::Kind kind = Ini::readLine(line, &now, &k, &v);
        const bool here = (kind == Ini::Header || kind == Ini::Pair) && _stricmp(now.c_str(), section.c_str()) == 0;
        if (here) under = next;
        if (here && kind == Ini::Pair && _stricmp(k.c_str(), key.c_str()) == 0) {
            if (!value) {
                out.append(text, copied, at - copied), copied = next;
            } else {
                size_t a = line.find('=') + 1;
                const size_t end = line.find_last_not_of(" \t\r\n") + 1;
                while (a < end && (line[a] == ' ' || line[a] == '\t')) a++;
                size_t b = a + iniValueEnd(line.substr(a, end - a));
                while (b > a && (line[b - 1] == ' ' || line[b - 1] == '\t')) b--;
                from = at + a, to = at + b;
            }
        }
        at = next;
    }
    if (!value) return out.append(text, copied, std::string::npos);
    if (from != std::string::npos) {
        // "key = ; note": a space goes before the ; so it stays a comment
        const bool touches = to < text.size() && text[to] == ';';
        return text.substr(0, from) + *value + (touches ? " " : "") + text.substr(to);
    }
    const std::string row = key + "=" + *value + eol;
    if (under != std::string::npos) {
        const bool open = under > mark && text[under - 1] != '\n';  // the file's last line has no end
        return text.substr(0, under) + (open ? eol : "") + row + text.substr(under);
    }
    out = text;
    if (out.size() > mark && out.back() != '\n') out += eol;
    if (out.size() > mark) out += eol;
    return out + "[" + section + "]" + eol + row;
}

// A whole decimal number ("0.5", "-3", "1e3") whatever the PC's language; nothing after it, no inf or nan.
inline bool parseFloat(const std::string& s, double* out) {
    const char *a = s.data(), *end = a + s.size();
    if (a != end && *a == '+') a++;
    double v = 0;
    const auto r = std::from_chars(a, end, v);
    if (r.ec != std::errc() || r.ptr != end || !(v >= -DBL_MAX && v <= DBL_MAX)) return false;
    *out = v;
    return true;
}

// Comma-separated 0x keys; anything else in the list is skipped.
inline std::vector<uint64_t> keyList(const std::string* v, size_t cap) {
    std::vector<uint64_t> out;
    if (!v) return out;
    size_t at = 0;
    while (at <= v->size() && out.size() < cap) {
        size_t c = v->find(',', at);
        uint64_t k;
        if (parseU64(Ini::trim(v->substr(at, c == std::string::npos ? std::string::npos : c - at)), &k)) out.push_back(k);
        if (c == std::string::npos) break;
        at = c + 1;
    }
    return out;
}

inline std::string hex64(uint64_t k) {
    char b[24];
    snprintf(b, sizeof(b), "0x%016llX", static_cast<unsigned long long>(k));
    return b;
}

// ---------------------------------------------------------------------------
// Key names for [keys]: F1..F24, NUMPAD0..NUMPAD9, A..Z, 0..9, the names below, or 0xNN.
// ---------------------------------------------------------------------------
struct KeyName { const char* name; int vk; };
inline const KeyName kKeyNames[] = {
    {"RETURN", VK_RETURN}, {"ENTER", VK_RETURN}, {"ESCAPE", VK_ESCAPE}, {"SPACE", VK_SPACE}, {"TAB", VK_TAB},
    {"BACK", VK_BACK}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE}, {"HOME", VK_HOME}, {"END", VK_END},
    {"PRIOR", VK_PRIOR}, {"PAGEUP", VK_PRIOR}, {"NEXT", VK_NEXT}, {"PAGEDOWN", VK_NEXT}, {"UP", VK_UP},
    {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}, {"MULTIPLY", VK_MULTIPLY}, {"ADD", VK_ADD},
    {"SUBTRACT", VK_SUBTRACT}, {"DIVIDE", VK_DIVIDE}, {"DECIMAL", VK_DECIMAL},
};
// B84: read, never written: vkName still gives these keys as 0x10 and so on, which older ViceMenus read and vh.on_key passes
inline const KeyName kKeyAliases[] = {
    {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL}, {"ALT", VK_MENU},
    {"LBUTTON", VK_LBUTTON}, {"RBUTTON", VK_RBUTTON}, {"MBUTTON", VK_MBUTTON},
};

inline int vkFromName(const std::string& raw) {
    std::string s;
    for (char c : raw) s += static_cast<char>(toupper(static_cast<unsigned char>(c)));
    if (s.size() == 1 && (isalnum(static_cast<unsigned char>(s[0])))) return s[0];  // 'A'..'Z', '0'..'9' are their VKs
    long long n = 0;
    if (s.size() > 1 && s[0] == 'F' && parseInt(s.substr(1), &n) && n >= 1 && n <= 24) return VK_F1 + static_cast<int>(n) - 1;
    if (s.size() == 7 && s.compare(0, 6, "NUMPAD") == 0 && isdigit(static_cast<unsigned char>(s[6]))) return VK_NUMPAD0 + (s[6] - '0');
    for (auto& k : kKeyNames)
        if (s == k.name) return k.vk;
    for (auto& k : kKeyAliases)
        if (s == k.name) return k.vk;
    if (s.size() > 2 && s[0] == '0' && s[1] == 'X' && parseInt(raw, &n) && n > 0 && n < 255) return static_cast<int>(n);
    return 0;
}

inline std::string vkName(int vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, static_cast<char>(vk));
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "NUMPAD" + std::to_string(vk - VK_NUMPAD0);
    for (auto& k : kKeyNames)
        if (k.vk == vk) return k.name;
    char b[8];
    snprintf(b, sizeof(b), "0x%02X", vk);
    return b;
}

// For the screen: "Num 8" rather than NUMPAD8, "Num *" rather than MULTIPLY.
inline std::string vkLabel(int vk) {
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);
    switch (vk) {
        case VK_MULTIPLY: return "Num *";
        case VK_ADD: return "Num +";
        case VK_SUBTRACT: return "Num -";
        case VK_DIVIDE: return "Num /";
        case VK_DECIMAL: return "Num .";
        case VK_RETURN: return "Enter";
        case VK_ESCAPE: return "Esc";
        case VK_BACK: return "Backspace";
        case VK_UP: return "Up";
        case VK_DOWN: return "Down";
        case VK_LEFT: return "Left";
        case VK_RIGHT: return "Right";
        case VK_HOME: return "Home";
        case VK_END: return "End";
        case VK_DELETE: return "Delete";
        case VK_PRIOR: return "Page Up";
        case VK_NEXT: return "Page Down";
        case VK_SPACE: return "Space";
        case VK_TAB: return "Tab";
        default: return vkName(vk);
    }
}

// ---------------------------------------------------------------------------
// The menu's keys. Each has two keyboard keys: [keys] up=NUMPAD8 as before, and up2=UP, so the menu works without a
// numpad (arrows, Enter, Backspace). A missing line keeps its default, so a 0.6 ini reads as before.
// ---------------------------------------------------------------------------
enum MenuKey { K_NONE, K_OPEN, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_SELECT, K_BACK, K_FAV, K_HOTKEY, K_COUNT };
inline const char* const kKeyIni[K_COUNT] = {"", "open", "up", "down", "left", "right", "select", "back", "favourite", "hotkey"};
inline const char* const kKeyTitle[K_COUNT] = {"", "Open / close", "Up", "Down", "Left (change)", "Right (change)",
                                               "Select", "Back", "Favourite", "Set a hotkey"};
inline const int kKeyDefault[K_COUNT][2] = {
    {0, 0}, {VK_F4, 0}, {VK_NUMPAD8, VK_UP}, {VK_NUMPAD2, VK_DOWN}, {VK_NUMPAD4, VK_LEFT}, {VK_NUMPAD6, VK_RIGHT},
    {VK_NUMPAD5, VK_RETURN}, {VK_NUMPAD0, VK_BACK}, {VK_MULTIPLY, VK_END}, {VK_DIVIDE, VK_HOME}};

// A key a binding can take: not a mouse button, pad button, modifier or lock key, nor Esc (cancels), nor ViceHook's
// console and plugin reload keys (CONSOLE and RELOAD, as getHookKey gives them; 0 for none), which never reach the menu.
inline bool bindable(int vk, int console, int reload) {
    if (vk <= VK_XBUTTON2 || vk >= 0xFF || vk == VK_ESCAPE || vk == console || vk == reload) return false;
    if (vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT) return false;
    switch (vk) {
        case VK_SHIFT: case VK_CONTROL: case VK_MENU: case VK_LSHIFT: case VK_RSHIFT: case VK_LCONTROL:
        case VK_RCONTROL: case VK_LMENU: case VK_RMENU: case VK_LWIN: case VK_RWIN: case VK_CAPITAL: case VK_NUMLOCK:
        case VK_SCROLL: case VK_PAUSE: case VK_SNAPSHOT: case VK_APPS:
            return false;
        default:
            return true;
    }
}

// A hotkey: a key with Ctrl, Shift or Alt held (MODS, CH_ bits), or a pad combo (PAD: two or more buttons held
// together, bits of kPadButtons; vk 0). WHEN: 0 anywhere, 1 on foot, 2 in a vehicle. id: the menu item's English label.
enum { CH_CTRL = 1, CH_SHIFT = 2, CH_ALT = 4 };
struct Hotkey { int vk; std::string id; int mods = 0, pad = 0, when = 0; };
inline const char* const kWhen[3] = {"anywhere", "on foot", "in a vehicle"};
inline const char* const kWhenIni[3] = {"", " ON FOOT", " IN VEHICLE"};

struct PadButton { const char* name; int vk; };
inline const PadButton kPadButtons[] = {
    {"LB", VK_GAMEPAD_LEFT_SHOULDER}, {"RB", VK_GAMEPAD_RIGHT_SHOULDER},  // first: a combo reads LB+A
    {"A", VK_GAMEPAD_A}, {"B", VK_GAMEPAD_B}, {"X", VK_GAMEPAD_X}, {"Y", VK_GAMEPAD_Y}, {"UP", VK_GAMEPAD_DPAD_UP},
    {"DOWN", VK_GAMEPAD_DPAD_DOWN}, {"LEFT", VK_GAMEPAD_DPAD_LEFT}, {"RIGHT", VK_GAMEPAD_DPAD_RIGHT},
    {"START", VK_GAMEPAD_MENU}, {"BACK", VK_GAMEPAD_VIEW}, {"LS", VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON},
    {"RS", VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON}};
inline int padBit(int vk) {
    for (int i = 0; i < static_cast<int>(std::size(kPadButtons)); i++)
        if (kPadButtons[i].vk == vk) return 1 << i;
    return 0;
}
inline int bitCount(int m) { int n = 0; for (; m; m &= m - 1) n++; return n; }

// A hotkey's keys: "CTRL+SHIFT+F5" or "PAD LB+A" for ViceMenu.ini; "Ctrl+Shift+F5" or "LB+A" (LABEL) for the screen.
inline std::string chordName(const Hotkey& h, bool label) {
    std::string s;
    if (h.pad) {
        for (int i = 0; i < static_cast<int>(std::size(kPadButtons)); i++)
            if (h.pad & (1 << i)) s += (s.empty() ? (label ? "" : "PAD ") : "+") + std::string(kPadButtons[i].name);
        return s;
    }
    if (h.mods & CH_CTRL) s += label ? "Ctrl+" : "CTRL+";
    if (h.mods & CH_SHIFT) s += label ? "Shift+" : "SHIFT+";
    if (h.mods & CH_ALT) s += label ? "Alt+" : "ALT+";
    return s + (label ? vkLabel(h.vk) : vkName(h.vk));
}
// A [hotkeys] line's key back into H's keys and condition: "F5", "CTRL+F5 ON FOOT", "PAD LB+A IN VEHICLE".
inline bool parseChord(std::string s, Hotkey& h) {
    for (auto& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    h.vk = h.mods = h.pad = h.when = 0;
    for (int w = 1; w < 3; w++) {
        const size_t n = strlen(kWhenIni[w]);
        if (s.size() > n && s.compare(s.size() - n, n, kWhenIni[w]) == 0) h.when = w, s.resize(s.size() - n);
    }
    const bool pad = s.rfind("PAD ", 0) == 0;
    if (pad) s = s.substr(4);
    for (size_t at = 0; at <= s.size();) {
        size_t plus = s.find('+', at);
        const std::string part = s.substr(at, plus == std::string::npos ? std::string::npos : plus - at);
        at = plus == std::string::npos ? s.size() + 1 : plus + 1;
        if (pad) {
            int bit = 0;
            for (int i = 0; i < static_cast<int>(std::size(kPadButtons)); i++)
                if (part == kPadButtons[i].name) bit = 1 << i;
            if (!bit) return false;
            h.pad |= bit;
        } else if (plus != std::string::npos) {
            const int m = part == "CTRL" ? CH_CTRL : part == "SHIFT" ? CH_SHIFT : part == "ALT" ? CH_ALT : 0;
            if (!m) return false;
            h.mods |= m;
        } else if (!(h.vk = vkFromName(part))) return false;
    }
    return pad ? bitCount(h.pad) >= 2 : h.vk != 0;
}
inline bool sameKeys(const Hotkey& a, const Hotkey& b) { return a.vk == b.vk && a.mods == b.mods && a.pad == b.pad; }
inline bool sameTime(int a, int b) { return a == 0 || b == 0 || a == b; }

// Why a key can't be ViceHook's console or reload key: a code, so the menu says it in the player's language.
enum HookClashWhy { HC_NONE, HC_BUTTON, HC_KEY, HC_OTHER, HC_MENU, HC_HOTKEY };
struct HookClash {
    HookClashWhy why = HC_NONE;
    int menuKey = K_NONE;            // HC_MENU: the menu key it is
    const Hotkey* hotkey = nullptr;  // HC_HOTKEY: the hotkey it is part of
};

struct Bindings {
    int key[K_COUNT][2];
    std::vector<Hotkey> hot;
    int hookKey[2] = {VK_OEM_3, VK_INSERT};  // ViceHook's console and reload keys, as ViceMenu last read them

    Bindings() { reset(); }
    void reset() { memcpy(key, kKeyDefault, sizeof(key)); }
    // The menu keys back to the defaults; a hotkey on one of those keys is dropped.
    void resetKeys() {
        reset();
        hot.erase(std::remove_if(hot.begin(), hot.end(), [&](const Hotkey& h) { return !h.mods && !h.pad && menuKey(h.vk) != K_NONE; }),
                  hot.end());
    }

    int menuKey(int vk) const {
        for (int k = K_OPEN; k < K_COUNT; k++)
            if (vk && (key[k][0] == vk || key[k][1] == vk)) return k;
        return K_NONE;
    }
    // The hotkey on these keys that works WHEN (1 on foot, 2 in a vehicle; -1: any of them).
    const Hotkey* hotkey(int vk, int mods = 0, int pad = 0, int when = -1) const {
        const Hotkey keys{vk, "", mods, pad};
        for (auto& h : hot)
            if (sameKeys(h, keys) && (when < 0 || sameTime(h.when, when))) return &h;
        return nullptr;
    }
    // What pressing VK with MODS held runs: the hotkey on exactly those keys, else the plain key's (Shift held to
    // sprint still runs F5's). WHEN as hotkey's.
    const Hotkey* match(int vk, int mods, int pad, int when) const {
        const Hotkey* h = hotkey(vk, mods, pad, when);
        return h || pad || !mods ? h : hotkey(vk, 0, 0, when);
    }
    const Hotkey* hotkeyFor(const std::string& id) const {
        for (auto& h : hot)
            if (h.id == id) return &h;
        return nullptr;
    }

    // Why VK can't be menu key K (its first or second key), or the hotkey of item ID (k == K_NONE): "" when it can.
    // A hotkey's keys can be a chord (MODS, PAD) and work only WHEN: a menu key clashes only with a plain key, and
    // two hotkeys only when one works at a time the other does.
    std::string conflict(int vk, int k, const std::string& id, int mods = 0, int pad = 0, int when = 0) const {
        if (pad) {
            if (bitCount(pad) < 2) return "hold two or more buttons";
            const int open = padBit(VK_GAMEPAD_RIGHT_SHOULDER) | padBit(VK_GAMEPAD_DPAD_RIGHT);
            if ((pad & open) == open) return "RB + d-pad right opens the menu";
        } else {
            if (!bindable(vk, hookKey[0], hookKey[1])) return "that key can't be bound";
            for (int o = K_OPEN; o < K_COUNT && !mods; o++)
                if (o != k && (key[o][0] == vk || key[o][1] == vk)) return std::string("already the menu key ") + kKeyTitle[o];
        }
        const Hotkey keys{vk, "", mods, pad};
        for (auto& h : hot)
            if (sameKeys(h, keys) && sameTime(h.when, when) && (k != K_NONE || h.id != id)) return "already the hotkey of " + h.id;
        return "";
    }

    // Sets the hotkey of ID (vk 0 removes it); false, with WHY, when the key is taken.
    bool setHotkey(const std::string& id, int vk, std::string* why, int mods = 0, int pad = 0, int when = 0) {
        if (vk || pad) {
            std::string c = conflict(vk, K_NONE, id, mods, pad, when);
            if (!c.empty()) { if (why) *why = c; return false; }
        }
        hot.erase(std::remove_if(hot.begin(), hot.end(), [&](const Hotkey& h) { return h.id == id; }), hot.end());
        if (vk || pad) hot.push_back({pad ? 0 : vk, id, pad ? 0 : mods, pad, when});
        return true;
    }
    // When the hotkey of ID works: 0 anywhere, 1 on foot, 2 in a vehicle; false, with WHY, when that clashes.
    bool setWhen(const std::string& id, int when, std::string* why) {
        const Hotkey* h = hotkeyFor(id);
        return h && setHotkey(id, h->vk, why, h->mods, h->pad, when);
    }

    // What is in the way of VK as ViceHook's key WHICH (0 the console, 1 the reload): a mouse or pad button, a key no binding
    // takes, ViceHook's other key, a menu key, or a hotkey. A hotkey with Ctrl, Shift or Alt counts too: ViceHook takes the
    // key whatever is held with it. OTHER: ViceHook's other key, -1 for the one it has now.
    HookClash hookClash(int which, int vk, int other = -1) const {
        if (vk <= VK_XBUTTON2 || (vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT)) return {HC_BUTTON};
        if (!bindable(vk, 0, 0)) return {HC_KEY};
        if (vk == (other < 0 ? hookKey[1 - which] : other)) return {HC_OTHER};
        if (const int k = menuKey(vk)) return {HC_MENU, k};
        for (auto& h : hot)
            if (!h.pad && h.vk == vk) return {HC_HOTKEY, K_NONE, &h};
        return {};
    }

    bool setMenuKey(int k, int slot, int vk, std::string* why) {
        if (vk || slot == 0) {  // the second key can be cleared; the first can't
            std::string c = conflict(vk, k, "");
            if (!c.empty()) { if (why) *why = c; return false; }
        }
        key[k][slot] = vk;
        return true;
    }

    // [keys] and [hotkeys] (F5=God mode: the key's name, then the item). BAD counts lines that were not used. A hotkey on
    // one of ViceHook's keys is kept: it does nothing while ViceHook has the key, and works again once a plugin moves
    // that key (only the Keys page refuses it). Dropped here, it would be gone from the file at the next save.
    void read(const Ini& ini, int* bad) {
        for (int k = K_OPEN; k < K_COUNT; k++)
            for (int s = 0; s < 2; s++) {
                const std::string* v = ini.get("keys", std::string(kKeyIni[k]) + (s ? "2" : ""));
                if (!v) continue;
                int vk = vkFromName(*v);
                if (s == 1 && (_stricmp(v->c_str(), "none") == 0 || v->empty())) vk = 0;
                else if (!vk) { (*bad)++; continue; }
                key[k][s] = vk;
            }
        hot.clear();
        const int hook[2] = {hookKey[0], hookKey[1]};
        hookKey[0] = hookKey[1] = 0;
        for (auto& r : ini.rows) {
            if (r.section != "hotkeys") continue;
            Hotkey h;
            if (!parseChord(r.key, h) || r.value.empty() || !setHotkey(r.value, h.vk, nullptr, h.mods, h.pad, h.when)) (*bad)++;
        }
        hookKey[0] = hook[0], hookKey[1] = hook[1];
    }
    void write(Ini& ini) const {
        for (int k = K_OPEN; k < K_COUNT; k++) {
            ini.set("keys", kKeyIni[k], vkName(key[k][0]));
            ini.set("keys", std::string(kKeyIni[k]) + "2", key[k][1] ? vkName(key[k][1]) : "none");
        }
        for (auto& h : hot) ini.set("hotkeys", chordName(h, false) + kWhenIni[h.when], h.id);
    }
};

// Where a key goes. Menu open: its keys work the menu and are kept from the game, hotkeys wait. Menu closed: the game
// gets every key; the open key opens the menu, and a hotkey acts.
// MODS: Ctrl, Shift and Alt held with the key; a hotkey with them wins over the open key.
struct Route { int menuKey; const Hotkey* hot; bool keepFromGame; };
inline Route route(const Bindings& b, int vk, bool menuOpen, int mods = 0) {
    int k = b.menuKey(vk);
    if (menuOpen) return {k, nullptr, k != K_NONE};
    if (mods && b.hotkey(vk, mods)) return {K_NONE, b.hotkey(vk, mods), false};
    if (k == K_OPEN) return {K_OPEN, nullptr, false};
    return {K_NONE, b.match(vk, mods, 0, -1), false};
}

// A numpad key is a menu key, and NumLock is off: the numpad then sends the arrows (and Num 0 Insert), so the menu
// says so.
inline bool numLockHint(const Bindings& b, bool numLockOn) {
    if (numLockOn) return false;
    for (int k = K_OPEN; k < K_COUNT; k++)
        for (int vk : b.key[k])
            if ((vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) || vk == VK_DECIMAL) return true;
    return false;
}

// [menu] checkUpdates: 1 yes, 0 no, -1 not answered (missing or unreadable): the menu asks once, and checks nothing
// until the answer is yes.
inline int updateAnswer(const std::string* v) {
    if (!v) return -1;
    bool a = boolOr(v, true), b = boolOr(v, false);
    return a == b ? (a ? 1 : 0) : -1;
}

// A line cut into rows of at most WIDTH characters, after a space, \ or ; where there is one; rows after the first are
// indented. For About's layer and log path, wider than the menu's panel.
inline std::vector<std::string> wrapRows(std::string line, size_t width) {
    std::vector<std::string> rows;
    for (bool first = true; !line.empty(); first = false) {
        size_t room = first ? width : width - 4, cut = line.size();
        if (cut > room) {
            cut = line.find_last_of(" \\;", room - 1);
            cut = cut == std::string::npos || cut < room / 4 ? room : cut + 1;
        }
        rows.push_back((first ? "" : "    ") + line.substr(0, cut));
        line.erase(0, cut);
        line.erase(0, std::min(line.size(), line.find_first_not_of(' ')));  // a row never starts with a space
    }
    return rows;
}
// Puts UTF-8 text on the clipboard as plain (Unicode) text: the About page's "Copy for bug report".
inline bool copyText(const std::string& utf8) {
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    HGLOBAL g = n > 0 ? GlobalAlloc(GMEM_MOVEABLE, static_cast<size_t>(n) * sizeof(wchar_t)) : nullptr;
    if (!g) return false;
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, static_cast<wchar_t*>(GlobalLock(g)), n);
    GlobalUnlock(g);
    bool opened = OpenClipboard(nullptr) != FALSE;
    bool ok = opened && EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, g);
    if (opened) CloseClipboard();
    if (!ok) GlobalFree(g);  // the clipboard owns it once set
    return ok;
}
// ---------------------------------------------------------------------------
// Spawn search: every word of the query (split on spaces) is in the name, any case.
// ---------------------------------------------------------------------------
inline bool matchesQuery(const char* name, const std::string& query) {
    std::string n;
    for (const char* p = name; *p; p++) n += static_cast<char>(tolower(static_cast<unsigned char>(*p)));
    bool any = false;
    size_t at = 0;
    while (at < query.size()) {
        size_t sp = query.find(' ', at);
        std::string w = query.substr(at, sp == std::string::npos ? std::string::npos : sp - at);
        at = sp == std::string::npos ? query.size() : sp + 1;
        if (w.empty()) continue;
        for (auto& c : w) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
        if (n.find(w) == std::string::npos) return false;
        any = true;
    }
    return any;
}
// Favourite options, by the English names hotkeys use: "|" between them in ViceMenu.ini's [favourites] items.
// Empty names and repeats are dropped, and at most CAP are kept.
inline std::vector<std::string> splitNames(const std::string& s, size_t cap) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at <= s.size() && out.size() < cap) {
        size_t bar = s.find('|', at);
        std::string n = s.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
        n.erase(0, n.find_first_not_of(' '));
        n.erase(n.find_last_not_of(' ') + 1);
        if (!n.empty() && std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
        if (bar == std::string::npos) break;
        at = bar + 1;
    }
    return out;
}
inline std::vector<std::string> splitNames(const std::string* s, size_t cap) {  // Ini::get's answer, null when none
    return s ? splitNames(*s, cap) : std::vector<std::string>{};
}
inline std::string joinNames(const std::vector<std::string>& names) {
    std::string s;
    for (auto& n : names) s += (s.empty() ? "" : "|") + n;
    return s;
}
// The game's 32-bit name hash (joaat) of TEXT, lowercase: how scripts name an animation dictionary and a clip.
inline uint32_t joaat(const char* text) {
    uint32_t h = 0;
    for (; *text; text++) {
        const char c = *text >= 'A' && *text <= 'Z' ? *text + 32 : *text;
        h += static_cast<uint8_t>(c), h += h << 10, h ^= h >> 6;
    }
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
// The menu's rows on screen. menuRowAt: the row under height Y (rows start at TOP, ROW high, FIRST shown first, SHOWN of
// them), -1 for none. menuFirstRow: the row shown first, WANTED by the mouse's scrolling (-1: none, the cursor centred);
// a cursor the keys moved out of view centres it again.
inline int menuRowAt(float y, float top, float row, int first, int shown) {
    if (y < top || row <= 0) return -1;
    const int i = static_cast<int>((y - top) / row);
    return i < shown ? first + i : -1;
}
inline int menuFirstRow(int wanted, int cur, int n, int rows) {
    if (n <= rows) return 0;
    int first = wanted >= 0 && cur >= wanted && cur < wanted + rows ? wanted : cur - rows / 2;
    return std::max(0, std::min(first, n - rows));
}
// The wheel over the rows, NOTCHES turned (up is more than 0): a long page scrolls 3 rows a notch and the cursor stays
// in view; a page that fits moves the cursor a row a notch, as it has nothing to scroll. FIRST is the row shown first.
inline void menuWheel(int notches, int& first, int& cur, int n, int rows) {
    if (n <= 0 || !notches) return;
    if (n <= rows) return void(cur = std::max(0, std::min(cur - notches, n - 1)));
    first = std::max(0, std::min(first - notches * 3, n - rows));
    cur = std::max(first, std::min(cur, first + rows - 1));
}
// A language file (lang/<code>.txt, or ViceMenu-lang\<code>.txt beside ViceMenu.asi): "# key: value" header lines
// (language, code, machine-made), then the English text, a tab and the translation on each line. False without a
// language name and a code; BAD counts lines without exactly one tab.
struct Language {
    std::string name, code;
    bool machine = false;
    std::map<std::string, std::string> text;  // English -> translation
};
inline bool parseLanguage(const std::string& file, Language& out, int* bad = nullptr) {
    out = {};
    int wrong = 0;
    size_t at = 0;
    if (file.compare(0, 3, "\xEF\xBB\xBF") == 0) at = 3;  // a byte-order mark from Notepad
    while (at < file.size()) {
        size_t end = file.find('\n', at);
        std::string line = file.substr(at, end == std::string::npos ? std::string::npos : end - at);
        at = end == std::string::npos ? file.size() : end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '#') {
            size_t colon = line.find(':');
            if (colon == std::string::npos) continue;
            std::string k = line.substr(1, colon - 1), v = line.substr(colon + 1);
            k.erase(0, k.find_first_not_of(' ')), k.erase(k.find_last_not_of(' ') + 1);
            v.erase(0, v.find_first_not_of(' ')), v.erase(v.find_last_not_of(' ') + 1);
            if (k == "language") out.name = v;
            else if (k == "code") out.code = v;
            else if (k == "machine-made") out.machine = v == "yes";
            continue;
        }
        size_t tab = line.find('\t');
        if (tab == std::string::npos || line.find('\t', tab + 1) != std::string::npos || tab + 1 == line.size()) {
            wrong++;
            continue;
        }
        out.text[line.substr(0, tab)] = line.substr(tab + 1);
    }
    if (bad) *bad = wrong;
    return !out.name.empty() && !out.code.empty();
}

// Search over the menu's options: every word of the query is in "page label", in the shown language or in English.
inline bool matchesItem(const std::string& page, const std::string& label, const std::string& english,
                        const std::string& query) {
    return matchesQuery((page + " " + label).c_str(), query) || (!english.empty() && matchesQuery((page + " " + english).c_str(), query));
}

// The character a key types into the search field: model names are lower case, digits and underscores.
inline char searchChar(int vk) {
    if (vk >= 'A' && vk <= 'Z') return static_cast<char>(vk - 'A' + 'a');
    if (vk >= '0' && vk <= '9') return static_cast<char>(vk);
    if (vk == VK_OEM_MINUS) return '_';
    if (vk == VK_SPACE) return ' ';
    return 0;
}

// Only static catalogue names or keys become filenames. The same key can occur on several pages.
struct Preview {
    enum Kind { None, Vehicle, Prop, Weapon, Rim, Animal } kind = None;
    uint64_t key = 0;
    const char* model = nullptr;

    std::string stem() const {
        switch (kind) {
        case Vehicle: return std::string("VicePreviews\\vehicles\\") + model;
        case Prop: return std::string("VicePreviews\\props\\") + model;
        case Weapon: {
            char id[9];
            snprintf(id, sizeof(id), "%08x", static_cast<unsigned>(key));
            return std::string("VicePreviews\\weapons\\") + id;
        }
        default: return {};
        }
    }
};

// ViceHook owns registered textures for the session. Remember misses as well so a partial pack
// never causes repeated disk lookups while the cursor stays on one row.
class PreviewCache {
    std::map<std::pair<Preview::Kind, uint64_t>, int> ids;

public:
    template <typename Load> int texture(const Preview& p, Load load) {
        if (p.kind == Preview::None || p.kind == Preview::Rim || p.kind == Preview::Animal) return -1;
        auto [it, first] = ids.try_emplace(std::make_pair(p.kind, p.key), -1);
        if (first) {
            const std::string stem = p.stem();
            it->second = load(stem + ".webp");
            if (it->second < 0) it->second = load(stem + ".png");
        }
        return it->second;
    }
};

// ViceMenu.ini changed by something else (a mod manager, or by hand) while the game runs. Fed the file's last-write
// time at each look: true once a time not read yet has held for two looks in a row (a file still being written is
// left alone), and the caller reads it; changed() then says whether the text differs from what ViceMenu itself wrote
// or read last. The file as loaded at start is read once more that way, so an edit made while the game loaded counts.
struct FileWatch {
    uint64_t time = 0, seen = 0;  // the time read last; the time seen at the last look
    bool moved(uint64_t now) {
        if (now == time) return false;
        if (now != seen) {
            seen = now;
            return false;
        }
        time = now;
        return true;
    }
    void retry() { time = 0; }  // the read failed: the same time is read again at the next look
    static bool changed(const std::string& text, const std::string& lastSaved) {
        return !text.empty() && text != lastSaved;
    }
};

// [lua] memory_mb, each Lua mod's memory cap. No page shows it, so the line is kept as the player wrote it and every
// save writes it back.
struct LuaMemory {
    static constexpr int kDefault = 64;
    std::string line;  // empty: not in the file
    int mb = kDefault;
    void read(const Ini& ini, int* bad) {
        const std::string* v = ini.get("lua", "memory_mb");
        long long n = 0;
        const bool ok = v && parseInt(*v, &n) && n >= 8 && n <= 1024;
        if (v && !ok) ++*bad;
        line = v ? *v : "";
        mb = ok ? static_cast<int>(n) : kDefault;
    }
    void write(Ini& ini) const {
        if (!line.empty()) ini.set("lua", "memory_mb", line);
    }
};

// The open pages (STACK, page numbers) that are still there after the menu was built again: up to the first one that is
// gone or has no rows. ROWS is each page's number of rows. The main page, 0, always stays.
inline std::vector<int> pagesKept(const std::vector<int>& stack, const std::vector<size_t>& rows) {
    std::vector<int> kept;
    for (int p : stack) {
        if (p < 0 || static_cast<size_t>(p) >= rows.size() || !rows[p]) break;
        kept.push_back(p);
    }
    if (kept.empty()) kept.push_back(0);
    return kept;
}

}  // namespace vm
