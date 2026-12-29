// VISE's Luau scripts without the game (lua/luauhost.cpp with a stand-in game): build/Release/luautest.exe
// With no argument: writes test scripts into a temp folder and checks ticks and vise.wait, timers, events, storage,
// natives with signatures, exports, vise.hot through a reload, require, a failing script and an endless loop.
// With a folder: loads every .luau in it (modules in its lib\) and says which load and which don't.
#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../lua/luauhost.h"

#include "lua.h"

namespace {

int g_pass, g_fail;
void check(const char* what, bool ok, const std::string& detail = "") {
    printf("%s %s%s%s\n", ok ? "pass" : "FAIL", what, ok || detail.empty() ? "" : ": ", ok ? "" : detail.c_str());
    (ok ? g_pass : g_fail)++;
}

uint32_t joaat(const std::string& s) {  // the game's hash of a name
    uint32_t h = 0;
    for (char c : s) h += static_cast<uint8_t>(tolower(static_cast<uint8_t>(c))), h += h << 10, h ^= h >> 6;
    return h += h << 3, h ^= h >> 11, h + (h << 15);
}

struct FakeGame : lh::Game {
    std::vector<std::string> logs, notes;
    std::string ran;
    uint64_t now = 1000;
    uint64_t deleted[2] = {};  // the handle DELETE_ENTITY's pointer led to
    bool native(uint64_t id, const uint64_t* cells, int n, uint64_t* ret, std::string* why) override {
        if (id == 0x6471F11FF69D8A77ull) return ret[0] = 7, ret[1] = 9, true;  // PLAYER::PLAYER_PED_ID
        if (id == 0x6C660BB25792A0F9ull && n == 3) {                         // ENTITY::GET_ENTITY_COORDS
            const float v[4] = {1, 2, 3, 0};
            return memcpy(ret, v, 16), true;
        }
        if (id == 0xB0Full) {  // counts its buffers' first bytes up and says how far past a 16-byte boundary the last is
            for (int i = 0; i < n; i++) ++*reinterpret_cast<uint8_t*>(cells[i]);
            return ret[0] = cells[n - 1] % 16, true;
        }
        if (id == 0x42E65B68B32C7387ull && n == 1) {  // ENTITY::DELETE_ENTITY: a pointer to the 16-byte handle
            memcpy(deleted, reinterpret_cast<const void*>(cells[0]), 16);
            return true;
        }
        if (id == 0x51ull) {  // N51: whose code runs now, which is what ViceHook asks for after a fault
            ran += std::string(ran.empty() ? "" : " ") + (vicehookRunningMod() ? vicehookRunningMod() : "nobody");
            return ret[0] = 0, true;
        }
        if (id == 0x1111ull) return *why = "not in this game", false;
        // a ped's blackboard (each call's cells as text, the read ones answer) and texture dictionaries
        const bool put = id == 0xE734F08A346BFE06ull || id == 0xB0141D42BC83F724ull || id == 0xB3C09450A0ACFEF3ull || id == 0x30E9A1F2589D3629ull;
        const bool get = id == 0x6D246732B6ED201Bull || id == 0xBACEE1485D602FF2ull || id == 0x67070F9848E46E4Cull || id == 0x6816C417B7191100ull;
        if (put || get) {
            std::string c;
            for (int i = 0; i < n; i++) c += (i ? " " : "") + std::to_string(cells[i]);
            board.push_back(c);
            return ret[0] = id == 0x6D246732B6ED201Bull ? 1 : id == 0xBACEE1485D602FF2ull ? 0x3FC00000u : 0xFFFFFFFEu, true;
        }
        if (id == 0x883D2D2F45FE9C4Dull) return ret[0] = cells[0] < 1000, true;
        if (id == 0xEAF6001B418DA6E2ull) return ret[0] = txdLoaded.count(cells[0]), true;
        if (id == 0x4B9BA7B224E42F80ull) return txdCalls.push_back("ask " + std::to_string(cells[0]) + " " + std::to_string(cells[1])), true;
        if (id == 0x089D534D7DCD0C82ull) return txdCalls.push_back("drop " + std::to_string(cells[0])), true;
        if (id == 0xD1F0E9882BD42914ull) return ret[0] = there, true;                              // ENTITY::DOES_ENTITY_EXIST
        if (id == 0xAE6600DA1235EB35ull) return ret[0] = groups ? cells[0] + 1 : 0, true;          // WEAPON::GET_WEAPONTYPE_GROUP
        if (id == 0x70CEED7D1368EFE5ull) return ret[0] = cells[0] + 2, true;                       // WEAPON::_GET_AMMO_RECOMMENDED_TYPE_FOR_WEAPON
        if (id == 0x41A551CEC0BD72F7ull) return ret[0] = cells[2] == 0x5226 || cells[2] == 0xD3AB || cells[2] == 0xD1AB ? 5 : 0xFFFFFFFFu, true;  // PED::GET_PED_BONE_INDEX
        return ret[0] = 0, true;
    }
    std::vector<std::string> board, txdCalls;
    std::set<uint64_t> txdLoaded;
    void notify(const std::string& t) override { notes.push_back(t); }
    void log(const std::string& t) override { logs.push_back(t); }
    bool spawn(lh::ModelKind, uint64_t, Vector3, float, Entity*) override { return false; }
    bool modelInfo(uint64_t, std::string*, lh::ModelKind*) override { return false; }
    bool findModel(const std::string&, uint64_t*, lh::ModelKind*) override { return false; }
    std::vector<uint32_t> parts(Entity, bool* full) override { return *full = false, std::vector<uint32_t>{}; }
    bool addPart(Entity, uint32_t) override { return false; }
    bool removePart(Entity, uint32_t) override { return false; }
    bool changeModel(uint64_t) override { return false; }
    bool backToOwn() override { return false; }
    uint64_t session() override { return 1; }
    uint64_t ticks() override { return now; }
    uint32_t version() override { return 0x001000; }
    // What a frame drew, in pixels of a w x h window, and the mouse the test sets between frames.
    struct Rect { float x, y, w, h; uint32_t rgba; };
    struct Text { std::string s; float x, y; uint32_t rgba; };
    struct Image { int id; float x, w, opacity; };
    std::vector<Rect> rects;
    std::vector<Text> texts;
    std::vector<Image> images;
    std::vector<uint32_t> blocks;
    int w = 1280, h = 720, masks = 0, screens = 0;  // masks: open now
    bool hasMouse = true, inside = true, hasScreen = true;
    float mx = 0, my = 0;
    int buttons = 0;
    std::vector<int> fonts;  // the font each text was drawn in
    std::map<int, std::pair<int, int>> canvases;  // textures from pixels, and their size now
    std::vector<uint32_t> lastPixels;
    bool screen(int* sw, int* sh) override { return screens++, *sw = hasScreen ? w : 0, *sh = hasScreen ? h : 0, hasScreen; }
    void mask(const uint8_t* a, int, int) override { masks += a ? 1 : -1; }
    int pixels(int id, const uint32_t* px, int pw, int ph) override {
        if (id >= 0 && !canvases.count(id)) return -1;
        if (id < 0) id = static_cast<int>(canvases.size()) + 100;
        lastPixels.assign(px, px + static_cast<size_t>(pw) * ph);
        return canvases[id] = {pw, ph}, id;
    }
    const Text* text(const std::string& s) const {
        for (auto& t : texts) if (t.s == s) return &t;
        return nullptr;
    }
    std::vector<Rect> filled(uint32_t rgba) const {
        std::vector<Rect> out;
        for (auto& r : rects) if (r.rgba == rgba) out.push_back(r);
        return out;
    }
    int count(const std::string& line) const {
        int n = 0;
        for (auto& l : logs) n += l.size() >= line.size() && l.compare(l.size() - line.size(), line.size(), line) == 0;
        return n;
    }
    void drawRect(float x, float y, float rw, float rh, uint32_t c) override { rects.push_back({x * w, y * h, rw * w, rh * h, c}); }
    void drawLine(float, float, float, float, float, uint32_t) override {}
    void drawPoly(const float*, int, uint32_t) override {}
    void drawText(const std::string& s, float x, float y, float, uint32_t c, int, int f) override { texts.push_back({s, x * w, y * h, c}), fonts.push_back(f); }
    void drawImage(int id, float x, float, float iw, float, float o) override { images.push_back({id, x * w, iw * w, o}); }
    float textWidth(const std::string& s, float size) override { return static_cast<float>(s.size()) * size * 0.25f; }  // 7 px a letter
    bool radioOld = false;
    std::map<uint32_t, uint64_t> stations;
    std::vector<std::string> stationNames;
    int64_t radioAdd(const std::string& id, const std::string& name, const std::wstring& folder) override {
        if (radioOld) return -1;
        const uint32_t hash = joaat(id);
        if (stations.count(hash) || !folder.empty()) return 0;
        return stationNames.push_back(id + "|" + name), stations[hash] = 0, hash;
    }
    int radioRemove(uint32_t s) override { return stations.erase(s) != 0; }
    int radioIcon(uint32_t s, uint64_t key) override { return stations.count(s) ? (stations[s] = key, 1) : 0; }
    // pictures for the game's UI: what each key was made from, what is bound, and the calls that gave something back
    bool pictureOld = false, pictureRefused = false;
    std::map<uint64_t, std::string> pictures;
    std::map<uint64_t, uint64_t> pictureBinds;
    std::vector<std::string> pictureCalls;
    static uint64_t pictureKey(const std::string& name) { return 0x5000000000000000ull + std::hash<std::string>()(name) % 0xFFFFFF; }
    int pictureMake(const std::string& name, const std::string& from, uint64_t* key) {
        if (pictureOld || pictureRefused) return pictureOld ? -1 : 0;
        return pictures[*key = pictureKey(name)] = from, 1;
    }
    int pictureLoad(const std::wstring& path, const std::string& name, uint64_t* key) override {
        return pictureMake(name, "file " + std::to_string(GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES), key);
    }
    int picturePixels(const std::string& name, int pw, int ph, const void* px, uint64_t* key) override {
        return pictureMake(name, std::to_string(pw) + "x" + std::to_string(ph) + " " + std::string(static_cast<const char*>(px), static_cast<size_t>(pw) * ph * 4), key);
    }
    bool pictureRelease(uint64_t key) override { return pictureCalls.push_back("release"), pictures.erase(key) != 0; }
    int pictureBind(uint64_t key, uint64_t picture) override {
        if (!picture) return pictureCalls.push_back("unbind"), pictureBinds.erase(key), 1;
        return pictureBinds[key] = picture, 1;
    }
    std::wstring lastTexture;
    int texture(const std::wstring& path) override { lastTexture = path; return -1; }
    bool pad(VhPad*) override { return false; }
    bool mouse(float* x, float* y, bool* in, int* b) override {
        if (!hasMouse) return *x = *y = 0, *in = false, *b = 0, false;
        return *x = mx / w, *y = my / h, *in = inside, *b = buttons, true;
    }
    void block(uint32_t what, int) override { blocks.push_back(what); }
    int owner = 0;      // the menu that is open
    bool pinned = false;  // larp's camera has the cursor
    int inputOwnerTop() override { return owner; }
    bool cursorPinned() override { return pinned; }
    std::vector<std::string> emitted;  // name, a space, the payload as JSON
    int emit(const std::string& n, const std::string& j) override { return emitted.push_back(n + " " + j), -1; }  // no bus: the host delivers itself
    std::map<uint32_t, std::string> labels;
    std::map<int, std::string> prompts;  // hudPromptFor and prompt handles, until cleared
    int nextHud = 1, pressed = 0;
    int hudShow(int kind, const std::string&, const std::string& text, float) override {
        if (kind == 200) prompts[nextHud] = text;
        return nextHud++;
    }
    void hudClear(int kind, int id) override { if (kind == 200) prompts.erase(id); }
    bool hudPromptPressed(int id) override { return id == pressed; }
    int promptFor(const std::string& text, uint32_t) override { return prompts[nextHud] = text, nextHud++; }
    int promptId(const std::string& text) const {
        for (auto& p : prompts) if (p.second == text) return p.first;
        return -1;
    }
    bool labelSet(uint32_t id, const std::string& text) override { return labels[id] = text, true; }
    void labelClear(uint32_t id) override { labels.erase(id); }
    bool labelGet(uint32_t id, std::string* out) override { return labels.count(id) && (*out = labels[id], true); }
    // L2a: a font of 'A' and 'H' and one icon, a gradient, text in a font, and the game's alert pages
    int atlasState = 1;
    struct Part { int id; float sx, sy, sw, sh, x, y, w, h, opacity; uint32_t rgba; };
    std::vector<Part> imageParts;
    std::vector<std::string> gradients;
    int atlas(int* t, int* aw, int* ah, float* em) override { return *t = 50, *aw = 512, *ah = 256, *em = 32.f, atlasState; }
    std::string atlasError() override { return "no fonts here"; }
    bool atlasFont(int i, std::string* n, float* up, float* down) override { return !i && (*n = "pricedown", *up = 24, *down = 8, true); }
    bool atlasIconName(int i, std::string* n) override { return !i && (*n = "Main_Button_1", true); }
    bool atlasIcon(const std::string&, VhAtlasPlace* o) override { return *o = {100, 40, 30, 20, 0, 0, 0}, true; }
    int atlasSdf(const std::string&, int* t, int* aw, int* ah, float* em, float* s) override { return *t = 51, *aw = *ah = 1024, *em = 32.f, *s = 4.f, atlasState; }
    std::string atlasSdfError(const std::string&) override { return "no fonts here"; }
    bool atlasSdfGlyph(const std::string&, const std::string&, uint32_t c, VhAtlasPlace* o) override {
        if (c == ' ') return *o = {0, 0, 0, 0, 0, 0, 9}, true;
        return (c == 'A' || c == 'H') && (*o = {c == 'A' ? 10 : 60, 200, 28, 30, 4, 26, 21}, true);
    }
    void drawImagePart(int id, float sx, float sy, float sw, float sh, float x, float y, float pw, float ph, float o) override {
        imageParts.push_back({id, sx, sy, sw, sh, x * w, y * h, pw * w, ph * h, o, 0});
    }
    void drawImagePartSdf(int id, float sx, float sy, float sw, float sh, float x, float y, float pw, float ph, uint32_t c, float) override {
        imageParts.push_back({id, sx, sy, sw, sh, x * w, y * h, pw * w, ph * h, 1, c});
    }
    bool drawGradient(float x, float y, float gw, float gh, uint32_t from, uint32_t to, int across, float, float) override {
        char b[96];
        snprintf(b, sizeof(b), "%.0f %.0f %.0f %.0f %08X %08X %d", x * w, y * h, gw * w, gh * h, from, to, across);
        return gradients.push_back(b), true;
    }
    int font(const std::string& n, int weight, bool) override { return n == "Segoe UI" ? weight : -1; }
    float textHeight(const std::string&, float size, int) override { return size * 1.5f; }
    struct Page { std::string heading, body, buttons; int press = 0; };
    std::map<int, Page> pages;
    int nextPage = 1;
    bool uiOff = false;  // ViceHook turned its alert pages and pause rows off
    int alertOpen(const char* a, const char* b, const char* c) override { if (uiOff) return -2; return pages[nextPage] = {a, b, c}, nextPage++; }
    int alertUpdate(int id, const char* a, const char* b, const char* c) override {
        if (!pages.count(id)) return 0;
        Page& p = pages[id];
        if (a) p.heading = a;
        if (c) p.buttons = c;
        return p.body = b, 1;
    }
    int alertPoll(int id) override { return pages.count(id) ? std::exchange(pages[id].press, 0) : -1; }
    int alertState(int id) override { return pages.count(id) ? 1 : -1; }
    bool alertClose(int id) override { return pages.erase(id) > 0; }
    // L2a: a phone with two tiles of the game's and one of a mod's, a wardrobe, the gun counter, weapons and one add-on car
    bool there = true, groups = true, open = true, catalogs = true;
    uint32_t focus = 22;
    std::vector<std::pair<uint32_t, bool>> dots;
    VhPhoneCall call{};
    int callState = 0;
    int phoneShown(uint32_t id) override { return id == 77 ? 1 : -1; }
    int phoneBadge(uint32_t id, bool on) override { return id == 11 ? (dots.push_back({id, on}), 1) : 0; }
    int phoneOpen() override { return open; }
    int phoneHome(std::vector<uint32_t>* v) override { return *v = {11, 22}, 1; }
    int phoneFocused(uint32_t* id) override { return *id = focus, focus != 0; }
    int phoneGeneration(int* g) override { return *g = 3, 1; }
    int phoneThreads(std::vector<std::array<uint32_t, 4>>* v) override { return v->push_back({900, 0, 0, 0}), v->push_back({901, 0, 0, 0}), 2; }
    int phoneMessages(uint32_t t, std::vector<uint32_t>* v) override { return *v = t == 900 ? std::vector<uint32_t>{5, 6} : std::vector<uint32_t>{7}, 1; }
    int phoneMessageState(uint32_t m, uint32_t* f) override { return *f = m * 10, 1; }
    int phoneCall(VhPhoneCall* c) override { return *c = call, callState; }
    int wardrobeItems(Entity e, std::vector<uint32_t>* v) override { return e.a == 7 && e.b == 9 ? (*v = {100, 200, 300}, 1) : 0; }
    std::vector<uint32_t> counter{1000, 50};  // item, category
    int shopItems(uint32_t, std::vector<uint32_t>* v) override { return *v = counter, static_cast<int>(counter.size() / 2); }
    bool shopAdd(uint32_t, uint32_t i, uint32_t c) override { return counter.push_back(i), counter.push_back(c), true; }
    bool shopRemove(uint32_t, uint32_t i, uint32_t c) override {
        for (size_t k = 0; k + 1 < counter.size(); k += 2)
            if (counter[k] == i && counter[k + 1] == c) return counter.erase(counter.begin() + static_cast<ptrdiff_t>(k), counter.begin() + static_cast<ptrdiff_t>(k) + 2), true;
        return false;
    }
    int streamFiles(uint32_t type, VhStreamFile* f, int cap) override {
        if (type != 67) return 0;
        if (cap > 0) *f = {}, strcpy_s(f->name, "mod\\dance.ycd"), f->index = 4, f->flags = 2;
        return 1;
    }
    int catalog(const std::string& kind, std::string* json, std::string*) override {
        if (!catalogs) return -2;
        if (kind == "weapon") return *json = R"([{"key":"00000010","id":"w1","name":"One"},{"key":"bad","id":"w2"},{"key":"00000020","id":"w3"}])", 1;
        if (kind == "addon-vehicle") return *json = R"([{"key":"00000000000ABCDE","id":"mycar","name":"My Car"}])", 1;
        return -1;
    }
    std::vector<VhBonePose> boneCalls;
    bool bonesKnown = true;  // false: a game build ViceHook can't bend bones in
    int bonesSet(Entity, VhBonePose* b, int n) override {
        if (!bonesKnown) return -2;
        int done = 0;
        for (int i = 0; i < n; i++) b[i].result = 1, boneCalls.push_back(b[i]), done++;
        return done;
    }
    template <class T, class F> static size_t dropIf(std::vector<T>& v, F f) {
        const size_t before = v.size();
        v.erase(std::remove_if(v.begin(), v.end(), f), v.end());
        return before - v.size();
    }
    struct Row { int id, mod, tab; std::string label; };
    std::vector<Row> pauseList, settingList;
    std::vector<std::pair<int, std::string>> tabList;
    std::vector<std::pair<int, int>> fires;
    int nextRow = 1;
    int pauseRowAdd(int mod, const char* l, const char*) override { if (uiOff) return -2; return pauseList.push_back({nextRow, mod, 0, l}), nextRow++; }
    bool pauseRowRemove(int id) override { return dropIf(pauseList, [&](const Row& r) { return r.id == id; }) > 0; }
    int settingsSectionAdd(const char* l) override { return tabList.push_back({nextRow, l}), nextRow++; }
    bool settingsSectionRemove(int id) override {
        dropIf(settingList, [&](const Row& r) { return r.tab == id; });
        return dropIf(tabList, [&](const std::pair<int, std::string>& t) { return t.first == id; }) > 0;
    }
    int settingsRowAdd(int mod, int tab, const char* l) override { return settingList.push_back({nextRow, mod, tab, l}), nextRow++; }
    bool settingsRowRemove(int id) override { return dropIf(settingList, [&](const Row& r) { return r.id == id; }) > 0; }
    int settingsRowFires(std::vector<std::pair<int, int>>* v) override { return v->swap(fires), fires.clear(), 0; }
    struct MenuPage { int id; std::string title; std::vector<std::pair<std::string, int>> items; };  // -1: a line to press
    std::vector<MenuPage> menuPages;
    std::vector<lh::MenuClick> menuUsed;
    int menuCleared = 0, menuSets = 0;
    bool menuOld = false;  // a ViceHook without the pages
    MenuPage* menuOf(int id) {
        for (auto& p : menuPages)
            if (p.id == id) return &p;
        return nullptr;
    }
    int menuPageAdd(const char* t) override { return menuOld ? -1 : (menuPages.push_back({nextRow, t, {}}), nextRow++); }
    bool menuPageRemove(int id) override { return dropIf(menuPages, [&](const MenuPage& p) { return p.id == id; }) > 0; }
    bool menuPageClear(int id) override { return menuOf(id) && (menuCleared++, menuOf(id)->items.clear(), true); }
    int menuItemAdd(int id, const char* l, bool toggle, bool v) override { return menuOf(id)->items.push_back({l, toggle ? v : -1}), static_cast<int>(menuOf(id)->items.size()) - 1; }
    bool menuItemSet(int id, int i, bool v) override { return menuSets++, menuOf(id)->items.at(static_cast<size_t>(i)).second = v, true; }
    void menuClicks(std::vector<lh::MenuClick>* v) override { v->swap(menuUsed), menuUsed.clear(); }
    void menuUse(size_t page, int item) {  // the player selects it: the menu keeps a switch's new value and tells
        int& v = menuPages.at(page).items.at(static_cast<size_t>(item)).second;
        menuUsed.push_back({menuPages[page].id, item, v < 0 ? 0 : v = !v});
    }
    std::string menuAll() const {  // "Title[Label=1 Label2]" of each page
        std::string s;
        for (auto& p : menuPages) {
            s += p.title + "[";
            for (auto& i : p.items) s += (s.back() == '[' ? "" : " ") + i.first + (i.second < 0 ? "" : i.second ? "=1" : "=0");
            s += "]";
        }
        return s;
    }
    std::map<uint32_t, float> held;  // time-cycle variables; the game has only 0x1234
    std::vector<uint32_t> cleared;
    bool timecycleVarGet(uint32_t v, float* out) override { return v == 0x1234 && (*out = held.count(v) ? held[v] : 0.5f, true); }
    bool timecycleVarSet(uint32_t v, float x) override { return v == 0x1234 && (held[v] = x, true); }
    void timecycleVarClear(uint32_t v) override { cleared.push_back(v), held.erase(v); }
    bool memRead(uint64_t at, void* out, size_t n) override { return memcpy(out, reinterpret_cast<void*>(at), n), true; }
    bool logged(const std::string& s) const {
        for (auto& l : logs)
            if (l.find(s) != std::string::npos) return true;
        return false;
    }
};

std::wstring g_root;
void put(const std::wstring& rel, const std::string& text) {
    const std::wstring path = g_root + L"\\" + rel;
    for (size_t i = g_root.size() + 1; (i = path.find(L'\\', i)) != std::wstring::npos; i++)  // every folder on the way
        CreateDirectoryW(path.substr(0, i).c_str(), nullptr);
    FILE* f = _wfopen(path.c_str(), L"wb");
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}

const char* kMain = R"(
local helper = require("helper")
vise.log("hello " .. helper.name)
local n = 0
vise.on_tick(function(dt: number)
  n += 1
  if n == 1 then
    vise.wait(100)
    vise.log("waited")
  end
end)
vise.timer.after(50, function() vise.log("timer") end)
vise.events.on("t.ping", function(p) vise.log("ping " .. tostring(p.x)) end)
vise.events.emit("t.ping", {x = 3})
vise.events.on("t.bare", function(p) vise.log("bare " .. tostring(p)) end)
vise.events.emit("t.bare")
vise.storage.set("k", {a = 1})
vise.log("storage " .. tostring(vise.storage.get("k").a) .. " " .. #vise.storage.keys())
local me = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
vise.log("handle " .. #me .. " " .. tostring(vise.native.handle_valid(me)))
local x, y, z = vise.native.call("ENTITY::GET_ENTITY_COORDS", "h,b->v3", me, true)
vise.log(string.format("coords %.1f %.1f %.1f", x, y, z))
vise.log("hash " .. vise.joaat("banshee") .. " " .. vise.mm3_64("banshee"))
vise.exports.provide("add", function(a, b) return a + b end)
vise.log("export " .. vise.exports.call("add", 2, 3))
local kept = vise.hot.take()
vise.log("hot " .. tostring(kept and kept.n))
vise.hot.keep(function() return {n = 7} end)
vise.on_unload(function(why) vise.log("unload " .. why) end)
local ok = pcall(vise.wait, 10)
vise.log("wait at load " .. tostring(ok))
local ok2, why2 = vise.gameui.save_get("t")
vise.log("save_get " .. tostring(ok2) .. " " .. tostring(why2))
local gu = vise.gameui
gu.save_get("t")
for _, f in {gu.map.style_add, gu.map.style_remove, gu.phone.threads, gu.phone.select_watch, gu.glyph_atlas, vise.wardrobe.add,
             vise.weapon.register, vise.weapon.ammo_catalog, vise.spawn.add_rule} do f() f() end
local ok3, err3 = pcall(vise.native.call, "NO::SUCH", "->")
local off, count = 0, 0
for _, size in {1, 8, 12, 16, 24, 40, 100, 4096} do
    local b = buffer.create(size)
    off += vise.native.call("0xB0F", "buf->i32", b)
    count += buffer.readu8(b, 0)
end
local twice = buffer.create(16)
vise.native.call("0xB0F", "buf,buf->", twice, twice)
vise.log("buffers " .. off .. " " .. count .. " " .. buffer.readu8(twice, 0) .. " " ..
    vise.native.call("0xB0F", "sbuf->i32", buffer.create(16)))
vise.native.call("ENTITY::DELETE_ENTITY", "buf->", buffer.fromstring(vise.native.call("PLAYER::PLAYER_PED_ID", "->h")))
vise.native.call("VISE::_SET_TEXT_LABEL", "u32,str->b", 0x2226FB22, "Ours")
local key = vise.gameui.text_key("Keyed")
vise.log("labels " .. vise.native.call("VISE::_GET_TEXT_LABEL", "u32->str", 0x2226FB22) .. " " .. tostring(key > 0))
vise.log("unknown native " .. tostring(ok3))
)";

int loadFolder(const wchar_t* dir) {
    FakeGame g;
    lu::Host h(g);
    h.loadAll(dir);
    int bad = 0;
    for (auto& s : h.scripts()) {
        printf("load %s %s%s%s\n", s->on ? "PASS" : "FAIL", s->name.c_str(), s->on ? "" : ": ", s->on ? "" : s->error.substr(0, 200).c_str());
        bad += !s->on;
    }
    for (int i = 0; i < 3; i++) g.now += 16, h.frame();  // a few frames: tick handlers and ui start
    int after = 0;
    for (auto& s : h.scripts()) {
        after += s->on;
        if (!s->on && !s->error.empty() && s->L == nullptr) continue;
        if (!s->on) printf("off after frames: %s: %s\n", s->name.c_str(), s->error.substr(0, 300).c_str());
    }
    printf("%s: %d of %d load, %d still on after 3 frames\n", bad ? "FAIL" : "PASS", static_cast<int>(h.scripts().size()) - bad,
           static_cast<int>(h.scripts().size()), after);
    return bad;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc > 1) return loadFolder(argv[1]);
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_root = std::wstring(tmp) + L"vh-luautest-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(g_root.c_str(), nullptr);
    put(L"lib\\helper.luau", "return {name = \"helper\"}\n");
    put(L"main.luau", kMain);
    put(L"bad.luau", "local x = 1\nerror(\"boom\")\n");
    put(L"loop.luau", "vise.on_tick(function() while true do end end)\n");
    put(L"typo.luau", "local = 2\n");

    FakeGame g;
    lu::Host h(g);
    const int running = h.loadAll(g_root);
    check("load: main and loop run; a script that fails at load and one that doesn't compile don't", running == 2,
          std::to_string(running));
    check("load: require finds scripts/lib", g.logged("hello helper"));
    check("load: the failing script's error names its file and line", g.logged("bad.luau:2: boom"));
    check("natives: a handle comes back as 16 bytes and is valid", g.logged("handle 16 true"));
    check("natives: h,b->v3 passes the handle and gives three numbers", g.logged("coords 1.0 2.0 3.0"));
    check("natives: a buffer reaches the native on a 16-byte boundary (an sbuf 8 past) and what it writes comes back",
          g.logged("buffers 0 8 2 8"));
    check("natives: a handle in a buffer is the pointer DELETE_ENTITY wants", g.deleted[0] == 7 && g.deleted[1] == 9);
    check("natives: an unknown name is an error a script can pcall", g.logged("unknown native false"));
    check("hashes: joaat, and mm3_64 gives the game's model key", g.logged("hash 3253274834 0x4892BE1F9E76DE37"));
    check("storage: set and get a copy, keys", g.logged("storage 1 1"));
    check("exports: a script's function by name", g.logged("export 5"));
    check("text labels: VISE::_SET/_GET_TEXT_LABEL and gameui.text_key", g.logged("labels Ours true") && g.labels.size() == 2);
    check("vise.wait at load is an error; ViceHook's missing parts answer false and why",
          g.logged("wait at load false") && g.logged("save_get false not in ViceHook yet"));
    std::string wrong;  // called twice each above
    for (const char* f : {"gameui.save_get", "gameui.map.style_add", "gameui.map.style_remove", "gameui.phone.threads",
                          "gameui.phone.select_watch", "gameui.glyph_atlas", "wardrobe.add", "weapon.register",
                          "weapon.ammo_catalog", "spawn.add_rule"})
        if (const int n = g.count(std::string("Luau main: vise.") + f + " isn't in ViceHook yet, so it does nothing (logged once)"); n != 1)
            wrong += std::string(f) + " " + std::to_string(n) + " ";
    check("a call to a part ViceHook doesn't have is logged once, with its full name", wrong.empty(), wrong);
    g.now += 16, h.frame();
    check("events: emitted at load, heard in the next frame", g.logged("ping 3"));
    check("events: an emit with no payload is a null one: the script goes on, a listener gets nil", g.logged("bare nil"));
    check("loop: an endless tick handler turns its script off alone", g.logged("Luau script loop turned off") &&
          h.find("main")->on);
    g.now += 60, h.frame();
    check("timers: vise.timer.after runs when due", g.logged("timer"));
    check("ticks: vise.wait parks the handler", !g.logged("waited"));
    g.now += 100, h.frame();
    check("ticks: and it goes on when the time is up", g.logged("waited"));
    // An edit: on_unload("reload") and vise.hot.keep's value reach the new version
    Sleep(20);
    put(L"main.luau", std::string(kMain) + "\n-- edited\n");
    g.now += 600, h.frame();
    check("reload: an edited script reloads, vise.on_unload first", g.logged("unload reload") && g.logged("Luau script main reloaded"));
    check("reload: vise.hot.keep's value comes back through vise.hot.take", g.logged("hot 7"));
    std::string text;
    {
        FILE* f = _wfopen((g_root + L"\\.data\\main.json").c_str(), L"rb");
        char b[256] = "";
        if (f) fread(b, 1, sizeof(b) - 1, f), fclose(f);
        text = b;
    }
    check("storage: kept in .data\\<script>.json", text.find("\"k\":{\"a\":1}") != std::string::npos, text);

    // A store file that is broken is kept beside it; one another program holds is never saved over
    {
        const std::wstring dir = g_root + L"\\st\\scripts", file = dir + L"\\.data\\keep.json";
        auto read = [](const std::wstring& path) {
            std::string s;
            if (FILE* f = _wfopen(path.c_str(), L"rb")) {
                char b[256];
                s.assign(b, fread(b, 1, sizeof(b), f));
                fclose(f);
            }
            return s;
        };
        put(L"st\\scripts\\keep.luau", R"(
vise.on_tick(function()
  local ok, why = pcall(vise.storage.set, "n", 1)
  vise.log("set " .. tostring(ok) .. " " .. tostring(why))
  vise.log("clear " .. tostring(pcall(vise.storage.clear)) .. " get " .. tostring((pcall(vise.storage.get, "old"))))
end)
)");
        put(L"st\\scripts\\.data\\keep.json", "{\"old\": 41, broken");
        FakeGame bg;
        lu::Host bh(bg);
        bh.loadAll(dir);
        bg.now += 16, bh.frame();
        check("storage: a broken file is kept as .json.bad, and the log says so", read(file + L".bad") == "{\"old\": 41, broken" &&
              bg.logged("keep.json could not be read (not a JSON object): kept as keep.json.bad") && bg.logged("set true true"));
        put(L"st\\scripts\\.data\\keep.json", "{\"old\":41}");
        FakeGame lg;
        lu::Host lh2(lg);
        lh2.loadAll(dir);
        HANDLE held = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        lg.now += 16, lh2.frame();
        CloseHandle(held);
        check("storage: a file another program has open is an error in the script, and stays as it was",
              held != INVALID_HANDLE_VALUE && read(file) == "{\"old\":41}" && lg.logged("another program has it open") &&
                  lg.logged("clear false get false"), read(file));
        // it can be read but not replaced: the save fails, the old file stays whole and no half-written one is left beside it
        FakeGame wg;
        lu::Host wh(wg);
        wh.loadAll(dir);
        held = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        wg.now += 16, wh.frame();
        CloseHandle(held);
        check("storage: a save that can't replace the file leaves the old one and no .tmp", held != INVALID_HANDLE_VALUE && read(file) == "{\"old\":41}" &&
              wg.logged("set true false") && GetFileAttributesW((file + L".tmp").c_str()) == INVALID_FILE_ATTRIBUTES, read(file));
        put(L"st\\scripts\\keep.luau", "vise.on_tick(function() pcall(vise.storage.set, 'n', 1) end)\n");
        FakeGame ag;
        lu::Host ah(ag);
        ah.loadAll(dir);
        held = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        ag.now += 16, ah.frame();
        CloseHandle(held);
        ag.now += 16, ah.frame();
        const std::string after = read(file);
        check("storage: once the file can be read again, the next call reads it and keeps what it had",
              after.find("\"old\":41") != std::string::npos && after.find("\"n\":1") != std::string::npos, after);
    }

    // VISE packages (packages\<id>\vise.mod.json beside scripts\): the entry loads after the plain scripts, require("@/x")
    // reads the package's own scripts\lib, a bare require the shared one, vise.mod names it; bad ones are left out
    {
        put(L"pk\\scripts\\plain.luau", "vise.log(\"plain \" .. tostring(vise.mod))\n");
        put(L"pk\\scripts\\lib\\shared.luau", "return {n = \"shared\"}\n");
        put(L"pk\\packages\\vise_demo\\vise.mod.json",
            "{\"schema\": \"vise.mod.v1\", \"id\": \"vise_demo\", \"name\": \"Demo\", \"version\": \"0.4.4\", "
            "\"entry\": \"scripts/main.luau\", \"plugins\": [\"plugins/demo.asi\"], \"load_order\": 0}");
        put(L"pk\\packages\\vise_demo\\scripts\\main.luau",
            "local core = require(\"@/core\")\nlocal shared = require(\"shared\")\n"
            "vise.ui.draw_image(\"@/assets/logo.png\", 0, 0, 1, 1)\n"
            "vise.log(\"pkg \" .. vise.mod.id .. \" \" .. vise.mod.name .. \" \" .. vise.mod.version .. \" \" .. vise.mod.entry .. \" \" .. core.n .. \" \" .. shared.n)\n");
        put(L"pk\\packages\\vise_demo\\scripts\\lib\\core.luau", "return {n = \"core\"}\n");
        put(L"pk\\packages\\wrong\\vise.mod.json", "{\"schema\": \"vise.mod.v1\", \"id\": \"other\", \"entry\": \"main.luau\"}");
        put(L"pk\\packages\\wrong\\main.luau", "vise.log(\"wrong ran\")\n");
        put(L"pk\\packages\\up\\vise.mod.json", "{\"schema\": \"vise.mod.v1\", \"id\": \"up\", \"entry\": \"../scripts/plain.luau\"}");
        put(L"pk\\packages\\.disabled\\off\\vise.mod.json", "{\"schema\": \"vise.mod.v1\", \"id\": \"off\", \"entry\": \"main.luau\"}");
        put(L"pk\\packages\\.disabled\\off\\main.luau", "vise.log(\"off ran\")\n");
        FakeGame pg;
        lu::Host ph(pg);
        const int n = ph.loadAll(g_root + L"\\pk\\scripts");
        check("packages: the plain script and the package's entry run, after one another", n == 2 && ph.scripts().size() == 2 &&
              ph.scripts()[1]->name == "vise_demo", std::to_string(n));
        check("packages: vise.mod in the entry only; require \"@/x\" reads its own lib, a bare one the shared lib",
              pg.logged("plain nil") && pg.logged("pkg vise_demo Demo 0.4.4 scripts/main.luau core shared"));
        check("packages: an id that isn't the folder's name, and an entry outside the package, are left out and logged",
              pg.logged("Luau package wrong not loaded: its id isn't its folder's name") &&
              pg.logged("Luau package up not loaded: its entry isn't a .luau file in the package") && !pg.logged("wrong ran"));
        check("packages: one under packages\\.disabled doesn't load", !pg.logged("off ran"));
        check("packages: an \"@/\" file is in the package's own folder",
              pg.lastTexture == g_root + L"\\pk\\packages\\vise_demo\\assets\\logo.png");
    }

    // vise.ini.read: a script's own .ini in its own folder, a plain script's and a package's
    {
        put(L"in\\scripts\\plain.ini",
            "\xEF\xBB\xBF[Keys]\r\n; a comment\r\n# another\r\n  open  =  F7  \r\nopen2=a ; b = c\r\n[ Text ]\r\n"
            "name = Jos\xC3\xA9 \xE6\x97\xA5\r\nempty =\r\nname2=1\r\nname2=2\r\n");
        put(L"in\\scripts\\sub\\top.ini", "speed=1.5\n[a]\nx=1");
        put(L"in\\scripts\\big.ini", "[a]\nx=1\n;" + std::string(8u << 20, '.') + "\n[b]\ny=2\n");
        put(L"in\\scripts\\head.ini", "[Keys] ; my keys\nopen=F7\n[Two]# x\nx=1\n");
        put(L"in\\outside.ini", "secret=1\n");
        put(L"in\\scripts\\note.txt", "x=1\n");
        put(L"in\\scripts\\plain.luau", R"x(
local t = vise.ini.read("plain.ini")
vise.log(("ini [%s] [%s]"):format(t.Keys.open, t.Keys.open2))
vise.log(("text [%s] [%s] [%s]"):format(t.Text.name, t.Text.empty, t.Text.name2))
local s = vise.ini.read("@/sub/top.ini")
vise.log("top " .. s[""].speed .. " " .. s.a.x .. " " .. type(s.a.x))
local none, why = vise.ini.read("gone.ini")
vise.log("gone " .. tostring(none) .. " " .. why)
local big, over = vise.ini.read("big.ini")
vise.log("big " .. tostring(big) .. " " .. tostring(over))
local h = vise.ini.read("head.ini")
vise.log("head " .. tostring(h.Keys and h.Keys.open) .. " " .. tostring(h.Two and h.Two.x))
local devices = 0
for _, p in {"con.ini", "sub/nul.ini", "COM1.x.ini", "aux/x.ini", "@/prn.ini", "Lpt9 .ini", "com\u{B2}.ini", "conin$.ini"} do
  local ok, why = pcall(vise.ini.read, p)
  if not ok and why:find("is not an .ini file", 1, true) then devices += 1 end
end
vise.log("devices " .. devices .. " " .. select(2, vise.ini.read("com10.ini")) .. ", " .. select(2, vise.ini.read("console.ini")))
local refused = 0
for _, p in {"../outside.ini", "sub/../../outside.ini", "C:/x.ini", "/x.ini", "@/../outside.ini", "note.txt", ".ini", ""} do
  if not pcall(vise.ini.read, p) then refused += 1 end
end
vise.log("refused " .. refused)
)x");
        put(L"in\\packages\\ini_demo\\vise.mod.json", "{\"schema\": \"vise.mod.v1\", \"id\": \"ini_demo\", \"entry\": \"scripts/main.luau\"}");
        put(L"in\\packages\\ini_demo\\plain.ini", "[Keys]\nopen=F9\n");
        put(L"in\\packages\\ini_demo\\scripts\\main.luau",
            "vise.log(\"pkgini \" .. vise.ini.read(\"plain.ini\").Keys.open .. \" \" .. vise.ini.read(\"@/plain.ini\").Keys.open)\n");
        FakeGame ig;
        lu::Host ih(ig);
        ih.loadAll(g_root + L"\\in\\scripts");
        check("ini: comments and spaces go, a value keeps its ; and =, and a byte order mark doesn't hide the first section",
              ig.logged("ini [F7] [a ; b = c]"));
        check("ini: non-ASCII text, an empty value, and the last of two lines wins", ig.logged("text [Jos\xC3\xA9 \xE6\x97\xA5] [] [2]"));
        check("ini: keys above any section are under \"\", and every value is a string", ig.logged("top 1.5 1 string"));
        check("ini: a missing file is nil and why", ig.logged("gone nil can't read the file"));
        check("ini: a path out of the mod's folder or a file that isn't an .ini is an error", ig.logged("refused 8"));
        check("ini: a file over 8 MB is nil and why, not the first part of it", ig.logged("big nil the file is over 8 MB"));
        check("ini: a ; or # comment after a [section] is left out", ig.logged("head F7 1"));
        check("ini: a Windows device name is an error in any folder and case, com10 and console are plain names",
              ig.logged("devices 8 can't read the file, can't read the file"));
        check("ini: a package reads its own folder, not the scripts folder", ig.logged("pkgini F9 F9"));
    }

    // vise.gameui.group and a HUD message with answers: a prompt per choice, a poll that gives the one pressed
    {
        put(L"hud\\hud.luau", R"x(
local g = vise.gameui
local gid = g.group("Pick", {"Yes", "No"})
local nid = g.hud(7, "T", "Q?", nil, 30, {"A1", "A2", "A3"})
g.prompt("plain")
vise.on_tick(function() vise.log("poll " .. tostring(g.group_poll(gid)) .. " " .. tostring(g.hud_poll(nid))) end)
)x");
        FakeGame hg;
        {
            lu::Host hh(hg);
            hh.loadAll(g_root + L"\\hud");
            check("gameui.group: a prompt per choice, the heading before each", hg.promptId("Pick Yes") > 0 && hg.promptId("Pick No") > 0 &&
                  hg.promptId("A3") > 0 && hg.prompts.size() == 6, std::to_string(hg.prompts.size()));
            hg.now += 16, hh.frame();
            check("gameui.group_poll and hud_poll: 0 while nothing is pressed", hg.logged("poll 0 0"));
            hg.pressed = hg.promptId("Pick No");
            hg.now += 16, hh.frame();
            check("gameui.group_poll: the choice pressed, 1-based, and the group's prompts go", hg.logged("poll 2 0") &&
                  hg.promptId("Pick Yes") < 0 && hg.promptId("Pick No") < 0);
            hg.pressed = hg.promptId("A3");
            hg.now += 16, hh.frame();
            check("gameui.hud_poll: the answer pressed; a closed group polls false", hg.logged("poll false 3") && hg.promptId("A1") < 0);
        }
        check("gameui: a script's prompts go when it closes", hg.prompts.empty(), std::to_string(hg.prompts.size()));
    }

    // VISE::_SET/_CLEAR_TIMECYCLE_VAR_OVERRIDE and _GET_TIMECYCLE_VAR on W6's exports; held ones go when the host closes
    {
        put(L"cycle\\cycle.luau", R"x(
local SET, CLEAR, GET = "VISE::_SET_TIMECYCLE_VAR_OVERRIDE", "VISE::_CLEAR_TIMECYCLE_VAR_OVERRIDE", "VISE::_GET_TIMECYCLE_VAR"
local before = vise.native.call(GET, "u32->f32", 0x1234)
local set = vise.native.call(SET, "u32,f32->b", 0x1234, -3)
local now = vise.native.call(GET, "u32->f32", 0x1234)
local none = vise.native.call(GET, "u32->f32", 0x9999)
local c1 = vise.native.call(CLEAR, "u32->b", 0x1234)
local c2 = vise.native.call(CLEAR, "u32->b", 0x1234)
local unknown = vise.native.call(SET, "u32,f32->b", 0x9999, 1)
vise.native.call(SET, "u32,f32->b", 0x1234, 2)
vise.log(string.format("timecycle %.1f %s %.1f %s %s %s %s", before, tostring(set), now, tostring(none ~= none), tostring(c1),
  tostring(c2), tostring(unknown)))
)x");
        FakeGame cg;
        {
            lu::Host ch(cg);
            ch.loadAll(g_root + L"\\cycle");
            check("timecycle: VISE::_GET/_SET/_CLEAR on W6: read, held and read back, NaN and false for an unknown one, a second clear false",
                  cg.logged("timecycle 0.5 true -3.0 true true false false"));
            check("timecycle: _CLEAR gives back only the variable named", cg.cleared.size() == 1 && cg.cleared[0] == 0x1234);
        }
        check("timecycle: a variable still held goes back when the host closes", cg.cleared.size() == 2 && cg.held.empty());
    }

    // Exports between two scripts, one go of the event "t.go" for each line of the log.
    auto goes = [](FakeGame& eg, lu::Host& eh) { eg.logs.clear(), eh.event("t.go", "{}"), eg.now += 16, eh.frame(); };
    auto last = [](FakeGame& eg) { return eg.logs.empty() ? std::string("no log") : eg.logs.back(); };
    auto tail = [](FakeGame& eg) {  // the last lines, for a check of a whole script
        std::string t;
        for (size_t i = eg.logs.size() > 6 ? eg.logs.size() - 6 : 0; i < eg.logs.size(); i++) t += (t.empty() ? "" : " | ") + eg.logs[i];
        return t.empty() ? std::string("no log") : t;
    };

    auto said = [&](FakeGame& eg) { return last(eg).substr(last(eg).find(": ") + 2); };  // without "Luau <name>: "

    // A value that is refused doesn't stay behind and stop every save after it.
    put(L"refused\\keep.luau", R"(
local s = vise.storage
s.set("runs", 1)
s.set("name", "a")
local big = s.set("runs", string.rep("x", 70000))
vise.log("after " .. tostring(big) .. " " .. tostring(s.get("runs")) .. " " .. tostring(s.set("name", "b")) .. " " ..
  tostring(s.remove("runs")) .. " " .. tostring(s.set("runs", 2)))
s.set("t", {a = 1})
local t = s.get("t")
t.big = string.rep("x", 70000)
big = s.set("t", t)
vise.log("table " .. tostring(big) .. " " .. tostring(s.set("name", "c")) .. " " .. s.get("t").a .. " " .. tostring(s.get("t").big))
)");
    {
        FakeGame rg;
        lu::Host rh(rg);
        rh.loadAll(g_root + L"\\refused");
        check("storage: a value that is too big leaves the old one, and the next save works", rg.logged("after false 1 true true true"),
              rg.logs.empty() ? "no log" : rg.logs.front());
        check("storage: the same for a table from get that grew too big", rg.logged("table false true 1 nil"), last(rg));
        // The file can't be written: each call says so and nothing changes.
        put(L"refused\\held.luau", R"(
local s = vise.storage
s.set("runs", 1)
vise.events.on("t.go", function()
  vise.log("held " .. tostring(s.set("runs", 2)) .. " " .. tostring(s.remove("runs")) .. " " .. tostring(s.clear()) .. " " ..
    tostring(s.get("runs")))
end)
)");
        rh.loadAll(g_root + L"\\refused");
        const HANDLE held = CreateFileW((g_root + L"\\refused\\.data\\held.json").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                        OPEN_EXISTING, 0, nullptr);
        goes(rg, rh);
        CloseHandle(held);
        check("storage: a save that fails gives false and keeps what was there",
              held != INVALID_HANDLE_VALUE && said(rg) == "held false false false 1", last(rg));
    }

    // A table is written out each time it is met: 22 tables that hold the next one twice are 4 million of them, 25 MB as JSON.
    put(L"big\\bank.luau", R"(
local tree = {1}
for _ = 1, 22 do tree = {tree, tree} end
vise.exports.provide("tree", function() return tree end)
vise.exports.provide("take", function(t) return type(t) end)
)");
    put(L"big\\shop.luau", R"(
local tree = {1}
for _ = 1, 22 do tree = {tree, tree} end
local long = string.rep("\1", 3 * 1024 * 1024)
local function try(name, fn, ...)
  local ok, why = pcall(fn, ...)
  vise.log(name .. " " .. tostring(ok) .. " " .. tostring(why))
end
vise.events.on("t.go", function()
  try("result", vise.exports.call, "tree")
  try("argument", vise.exports.call, "take", tree)
  try("string", vise.exports.call, "take", long)
  try("key", vise.exports.call, "take", {[long] = 1})
  try("event", vise.events.emit, "t.tree", tree)
  try("storage", vise.storage.set, "tree", tree)
end)
)");
    {
        FakeGame eg;
        lu::Host eh(eg);
        eh.loadAll(g_root + L"\\big");
        goes(eg, eh);
        const char* names[] = {"result", "argument", "string", "key", "event", "storage"};
        for (size_t i = 0; i < std::size(names); i++) {
            const std::string got = i < eg.logs.size() ? eg.logs[i] : "no log";
            check((std::string("a copy over a script's memory limit is an error: ") + names[i]).c_str(),
                  got.find(std::string(names[i]) + " false") != std::string::npos && got.find("over 16 MB as JSON") != std::string::npos, got);
        }
        check("a copy over a script's memory limit: both scripts stay on", eh.find("bank")->on && eh.find("shop")->on, last(eg));
    }

    // N51: the name ViceHook's log gets for a native that faulted
    put(L"whose\\doors.luau", R"(
vise.native.call("0x51", "->")
vise.exports.provide("ask", function() vise.native.call("0x51", "->") end)
vise.exports.provide("fail", function() error("no") end)
)");
    put(L"whose\\houses.luau", R"(
local function call() vise.native.call("0x51", "->") end
vise.events.on("t.go", function() call() vise.exports.call("ask") call() pcall(vise.exports.call, "fail") call() end)
local once = false
vise.on_tick(function() if not once then once = true call() vise.wait(1) call() end end)
)");
    {
        FakeGame wg;
        lu::Host wh(wg);
        wh.loadAll(g_root + L"\\whose");
        check("whose code runs: a script's own while it loads, nobody's after it", wg.ran == "doors" && !vicehookRunningMod(), wg.ran);
        wg.ran.clear();
        for (int i = 0; i < 3; i++) wg.now += 16, wh.frame();
        check("whose code runs: a tick's, also after its wait", wg.ran == "houses houses" && !vicehookRunningMod(), wg.ran + "; " + tail(wg));
        wg.ran.clear();
        goes(wg, wh);
        check("whose code runs: an export is the other script's, then it's the caller's again, also after an error",
              wg.ran == "houses doors houses houses" && !vicehookRunningMod(), wg.ran + "; " + tail(wg));
        wg.ran.clear();
        lh::Running::name = "gone";  // what a fault in the host leaves, when ViceHook catches it and ~Running doesn't run
        goes(wg, wh);
        check("whose code runs: a name left by a caught fault goes with the next frame",
              wg.ran == "houses doors houses houses" && !vicehookRunningMod(), wg.ran + "; " + tail(wg));
    }

    // An export runs on what is left of its caller's instructions, and a pcall doesn't give a script more of them.
    put(L"spin\\bank.luau", R"(
vise.exports.provide("spin", function() while true do end end)
vise.exports.provide("work", function() for _ = 1, 20000000 do end end)
)");
    put(L"spin\\shop.luau", R"(
vise.events.on("t.go", function()
  local ok = {}
  for i = 1, 3 do ok[i] = tostring(pcall(vise.exports.call, "work")) end
  vise.log("work " .. table.concat(ok, " "))
end)
)");
    put(L"spin\\again.luau", R"(
vise.events.on("t.again", function()
  for _ = 1, 5 do pcall(vise.exports.call, "spin") end
  vise.log("again is done")
end)
)");
    put(L"spin\\own.luau", R"(
vise.events.on("t.again", function()
  for _ = 1, 5 do pcall(function() while true do end end) end
  vise.log("own is done")
end)
)");
    {
        FakeGame sg;
        lu::Host sh(sg);
        sh.loadAll(g_root + L"\\spin");
        goes(sg, sh);
        check("exports: what a call used comes off the caller's instructions",
              !sg.logged("work true true true") && sh.find("bank")->on && !sh.find("shop")->on &&
                  sh.find("shop")->error.find("ran too long") != std::string::npos, last(sg));
        sg.logs.clear(), sh.event("t.again", "{}"), sg.now += 16, sh.frame();
        check("exports: a script that keeps calling an endless export is turned off, the other is not",
              !sg.logged("again is done") && !sh.find("again")->on && sh.find("bank")->on, last(sg));
        check("loop: a script that catches its own endless loop each time is turned off", !sg.logged("own is done") && !sh.find("own")->on,
              last(sg));
    }

    // Two scripts that call each other. Each go gives how deep it was when the next call failed, 60 at most.
    for (const char* mod : {"ping", "pong"})
        put(std::wstring(L"ring\\") + (mod[1] == 'i' ? L"ping" : L"pong") + L".luau",
            std::string("local me, other = '") + mod + "', '" + (mod[1] == 'i' ? "pong" : "ping") + R"('
vise.exports.provide(me, function(n)
  if n == 60 then return n end
  local ok, r = pcall(vise.exports.call, other, n + 1)
  return ok and r or n
end)
if me == "ping" then
  vise.events.on("t.go", function()
    vise.log("ring " .. vise.exports.call(other, 1) .. " " .. vise.exports.call(other, 1))
  end)
end
)");
    {
        FakeGame rg;
        lu::Host rh(rg);
        rh.loadAll(g_root + L"\\ring");
        goes(rg, rh);
        check("exports: calls inside each other stop at 32 over two scripts, each time", rg.logged("ring 32 32"), last(rg));
    }

    // A nil among an export's arguments or results is kept, also at the end.
    put(L"nils\\bank.luau", R"(
vise.exports.provide("no", function() return nil, "no money" end)
vise.exports.provide("count", function(...) return select("#", ...), nil, 3, nil end)
)");
    put(L"nils\\shop.luau", R"(
vise.events.on("t.go", function()
  local a, b = vise.exports.call("no")
  vise.log("no " .. tostring(a) .. " " .. tostring(b))
  local r = table.pack(vise.exports.call("count", nil, 2, nil))
  vise.log("count " .. r.n .. " " .. tostring(r[1]) .. " " .. tostring(r[2]) .. " " .. tostring(r[3]) .. " " .. tostring(r[4]))
end)
)");
    {
        FakeGame ng;
        lu::Host nh(ng);
        nh.loadAll(g_root + L"\\nils");
        goes(ng, nh);
        check("exports: return nil, \"reason\" gives both", ng.logged("no nil no money"), last(ng));
        check("exports: nil arguments and results are counted", ng.logged("count 4 3 nil 3 nil"), last(ng));
    }

    // A script that calls its own export from a handler: both sides are the same state.
    put(L"own\\self.luau", R"(
vise.exports.provide("count", function(...) return select("#", ...), ... end)
vise.exports.provide("down", function(n) return n == 0 and "end" or vise.exports.call("down", n - 1) end)
vise.exports.provide("ring", function() local t = {} t.t = t return 1, t end)
vise.exports.provide("inf", function() return 1 / 0 end)
vise.exports.provide("boom", function() error("no") end)
vise.events.on("t.go", function()
  local r = table.pack(vise.exports.call("count", "a", nil))
  vise.log("own " .. r.n .. " " .. tostring(r[1]) .. " " .. tostring(r[2]) .. " " .. tostring(r[3]))
  vise.log("down " .. tostring(vise.exports.call("down", 20)))
  for _, name in ipairs({"ring", "inf", "boom"}) do
    local ok, why = pcall(vise.exports.call, name)
    vise.log(name .. " " .. tostring(ok) .. " " .. tostring(why))
  end
  vise.log("after " .. tostring(vise.exports.call("count", 1)))
end)
)");
    {
        FakeGame og;
        lu::Host oh(og);
        oh.loadAll(g_root + L"\\own");
        goes(og, oh);
        std::string all;
        for (auto& e : og.logs) all += e + " | ";
        check("exports: a script's call to its own export passes just its arguments", og.logged("own 3 2 a nil"), all);
        check("exports: a script's own exports can call each other", og.logged("down end"), all);
        check("exports: a result that can't be copied is an error", all.find("ring false") != std::string::npos &&
              all.find("result 2: tables nested deeper than 32") != std::string::npos &&
              all.find("result 1: a number that is not finite") != std::string::npos, all);
        check("exports: an error in an export leaves the next call right", all.find("boom false") != std::string::npos && og.logged("after 1"), all);
    }

    // An exporter with no memory left: the error is its own call's, and both scripts stay on.
    put(L"full\\bank.luau", R"(
local hold = {}
vise.exports.provide("fill", function()
  for size = 20, 4, -1 do
    while pcall(function() hold[#hold + 1] = buffer.create(2 ^ size) end) do end
  end
end)
vise.exports.provide("take", function(t) return #t end)
)");
    put(L"full\\shop.luau", R"(
local list = {}
for i = 1, 20000 do list[i] = "text " .. i end
vise.events.on("t.go", function()
  pcall(vise.exports.call, "fill")
  vise.log("take " .. tostring(pcall(vise.exports.call, "take", list)))
end)
)");
    {
        FakeGame fg;
        lu::Host fh(fg);
        fh.loadAll(g_root + L"\\full");
        const int before = lua_gettop(fh.find("bank")->L);
        goes(fg, fh);
        std::string all;
        for (auto& e : fg.logs) all += e + " | ";
        check("exports: an exporter with no memory left gives its caller an error, and nothing stays on its stack",
              fg.logged("take false") && lua_gettop(fh.find("bank")->L) == before && fh.find("bank")->on && fh.find("shop")->on, all);
    }

    // A tick handler that adds others while it runs
    put(L"ticks\\more.luau", R"(
local n = 0
vise.on_tick(function()
  for _ = 1, 7 do vise.on_tick(function() n += 1 vise.log("ticks " .. n) vise.wait(60000) end) end
  vise.wait(60000)
  vise.log("too early")
end)
)");
    {
        FakeGame tg;
        lu::Host th(tg);
        th.loadAll(g_root + L"\\ticks");
        for (int i = 0; i < 3; i++) tg.now += 16, th.frame();
        check("ticks: a handler can add others while it runs", tg.logged("ticks 7") && !tg.logged("too early") && th.find("more")->on, last(tg));
    }

    // A store from before the limit, over 64 KiB, gets smaller one key at a time.
    put(L"over\\.data\\old.json", "{\"a\":\"" + std::string(70000, 'x') + "\",\"b\":\"" + std::string(70000, 'y') + "\",\"c\":1}");
    put(L"over\\old.luau", R"(
local s = vise.storage
vise.log("over " .. tostring(s.set("d", 1)) .. " " .. tostring(s.remove("a")) .. " " .. tostring(s.remove("b")) .. " " ..
  tostring(s.set("d", 1)) .. " " .. tostring(s.get("c")))
)");
    {
        FakeGame vg;
        lu::Host vh(vg);
        vh.loadAll(g_root + L"\\over");
        check("storage: a store over 64 KiB can shrink one key at a time", vg.logged("over false true true true 1"), last(vg));
    }

    // The deepest value a store can read back is saved, and one table more is refused.
    put(L"deep\\deep.luau", R"(
local s = vise.storage
local function nest(n) local t = 5 for _ = 1, n do t = {t} end return t end
vise.log("deep " .. tostring(s.get("keep")) .. " " .. tostring(s.set("keep", 1)) .. " " .. tostring(s.set("a", nest(31))) ..
  " " .. tostring(s.set("b", nest(32))))
)");
    for (const char* want : {"deep nil true true false", "deep 1 true true false"}) {
        FakeGame dg;
        lu::Host dh(dg);
        dh.loadAll(g_root + L"\\deep");
        check((std::string("storage: what is saved can be read back: ") + want).c_str(), dg.logged(want), last(dg));
    }

    // tests/luaumods/vh-luautest.luau, the script the self-test's "luau" part drives in the game, on the stand-in
    {
        std::string text;
        if (FILE* f = fopen("tests/luaumods/vh-luautest.luau", "rb")) {
            char b[4096];
            for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) text.append(b, n);
            fclose(f);
        }
        put(L"part\\vh-luautest.luau", text);
        FakeGame pg;
        lu::Host ph(pg);
        ph.loadAll(g_root + L"\\part");
        for (int i = 0; i < 3; i++) pg.now += 200, ph.frame();
        ph.event("vhluau.start", "{}");
        for (int i = 0; i < 3; i++) pg.now += 100, ph.frame();
        int ok = 0;
        bool ready = false;
        std::string bad;
        for (auto& e : pg.emitted) {
            ready |= e.rfind("vhluau.ready ", 0) == 0;
            if (e.rfind("vhluau.check \"", 0) == 0) e[14] == '1' ? ok++ : (bad += e + "; ", 0);
        }
        check("luau part: tests/luaumods/vh-luautest.luau reports 9 checks, all pass, then ready (run from the repo's root)",
              ready && ok == 9 && bad.empty(), std::to_string(ok) + " pass; " + bad);
    }

    // tests/luaumods/vh-luaumore.luau, the script of the parts "luaumore", "luauphone" and "luaupress"
    {
        std::string text;
        if (FILE* f = fopen("tests/luaumods/vh-luaumore.luau", "rb")) {
            char b[4096];
            for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) text.append(b, n);
            fclose(f);
        }
        put(L"part2\\vh-luaumore.luau", text);
        FakeGame pg;
        lu::Host ph(pg);
        ph.loadAll(g_root + L"\\part2");
        for (int i = 0; i < 3; i++) pg.now += 200, ph.frame();
        ph.event("vhmore.start", "{}");
        for (int i = 0; i < 8; i++) pg.now += 300, ph.frame();
        for (const char* e : {"vhmore.phone", "vhmore.poll", "vhmore.unshop"}) ph.event(e, "{}");
        ph.event("vhmore.pose", "\"80\"");
        ph.event("vhmore.pose", "\"clear\"");
        for (int i = 0; i < 3; i++) pg.now += 100, ph.frame();
        int ok = 0;
        std::string bad, said;
        for (auto& e : pg.emitted) {
            if (e.rfind("vhmore.check \"", 0) == 0) e[14] == '1' ? ok++ : (bad += e + "; ", 0);
            else said += e + "; ";
        }
        check("luaumore part: tests/luaumods/vh-luaumore.luau reports 9 checks, all pass, then ready (run from the repo's root)",
              said.find("vhmore.ready ") != std::string::npos && ok == 9 && bad.empty(), std::to_string(ok) + " pass; " + bad + said + last(pg));
        const size_t phone = said.find("vhmore.phonesaid \"true\\t11,22\\t5,6,7\\t900,901\\t22\\ttrue\\t22\\t");
        check("luaumore part: it says what the phone, the page, the counter and the pose calls said",
              phone != std::string::npos && said.find("vhmore.polled \"0\"") != std::string::npos &&
                  said.find("vhmore.unshopped \"true\"") != std::string::npos && said.find("vhmore.posed \"80 true") != std::string::npos &&
                  said.find("vhmore.posed \"clear true") != std::string::npos, said);
    }

    // ---- vise.ui windows with the mouse. One script a folder; the mouse is set between frames.
    int uiN = 0;
    auto uiDir = [&](const std::string& script) {
        const std::wstring d = L"ui" + std::to_wstring(++uiN);
        put(d + L"\\w.luau", script);
        return g_root + L"\\" + d;
    };
    auto step = [](FakeGame& g, lu::Host& h) {
        g.rects.clear(), g.texts.clear(), g.images.clear(), g.blocks.clear();
        g.now += 16, h.frame();
    };
    auto press = [&](FakeGame& g, lu::Host& h, float x, float y) { g.mx = x, g.my = y, g.buttons = 1, step(g, h); };
    auto click = [&](FakeGame& g, lu::Host& h, float x, float y) { press(g, h, x, y), g.buttons = 0, step(g, h); };
    auto clickText = [&](FakeGame& g, lu::Host& h, const char* s) {
        const auto* t = g.text(s);
        if (t) click(g, h, t->x + 2, t->y + 4);
    };
    {
        FakeGame g;
        lu::Host h(g);
        h.loadAll(uiDir(R"x(vise.ui.on_hud(function() vise.ui.window("T", function()
  if vise.ui.button("Aa") then vise.log("hit A") end
  if vise.ui.button("Bb") then vise.log("hit B") end
end) end))x"));
        step(g, h);
        clickText(g, h, "Bb");
        check("ui: the second button of a window sees its click", g.count("hit B") == 1 && !g.count("hit A"));
        clickText(g, h, "Aa");
        check("ui: the first button sees its own", g.count("hit A") == 1 && g.count("hit B") == 1);
    }
    {
        FakeGame g;
        lu::Host h(g);
        h.loadAll(uiDir(R"x(vise.ui.on_hud(function() vise.ui.window("T", function()
  if vise.ui.button("Aa") then vise.log("hit A") end
  vise.ui.same_line()
  if vise.ui.button("Bb") then vise.log("hit B") end
end) end))x"));
        step(g, h);
        const auto b = g.filled(0x303840FF);
        check("ui: two same_line buttons are side by side, not one over the other",
              b.size() == 2 && b[0].y == b[1].y && b[1].x >= b[0].x + b[0].w);
        clickText(g, h, "Bb");
        check("ui: a press on the right one is not the left one's too", g.count("hit B") == 1 && !g.count("hit A"));
        clickText(g, h, "Aa");
        check("ui: a press on the left one is not the right one's too", g.count("hit A") == 1 && g.count("hit B") == 1);
    }
    {   // larp's keyboard and mouse pin the hidden cursor to the middle, where nobody aims it
        FakeGame g;
        lu::Host h(g);
        h.loadAll(uiDir(R"x(vise.ui.on_hud(function() vise.ui.window("T", function()
  if vise.ui.button("Aa") then vise.log("hit A") end
end, {x = 600, y = 330}) end))x"));
        step(g, h), step(g, h);
        const auto* a = g.text("Aa");
        const float x = a ? a->x + 2 : 0, y = a ? a->y + 4 : 0;
        g.pinned = true;
        press(g, h, x, y);
        check("ui: a window under larp's pinned cursor leaves the shots to the game", a && g.blocks.empty() && !g.count("hit A"));
        g.buttons = 0, step(g, h);
        g.owner = 7;
        press(g, h, x, y);
        check("ui: with a menu open its pointer clicks it", g.count("hit A") == 1 && g.blocks.size() == 1);
        g.owner = 0, step(g, h);
        check("ui: a press goes on being kept from the game when the menu closes", g.blocks.size() == 1 && g.count("hit A") == 1);
        g.buttons = 0, step(g, h);
        press(g, h, x, y);
        check("ui: the next one is the game's again", g.blocks.empty() && g.count("hit A") == 1);
        g.pinned = false, g.buttons = 0, step(g, h);
        click(g, h, x, y);
        check("ui: a free cursor clicks without a menu", g.count("hit A") == 2);
    }
    {   // on_menu: a mod's own settings, there while a menu is open and beside it
        FakeGame g;
        lu::Host h(g);
        h.loadAll(uiDir(R"x(vise.ui.on_hud(function() vise.ui.window("Hud", function() vise.ui.text("h") end) end)
vise.ui.on_menu(function()
  vise.ui.window("Mine", function() if vise.ui.button("Aa") then vise.log("hit A") end end)
  vise.ui.window("Put", function() vise.ui.text("p") end, {x = 500, y = 300})
end))x"));
        step(g, h);
        check("ui: on_menu draws nothing while no menu is open", g.text("Hud") && !g.text("Mine") && !g.text("Put"));
        g.owner = 7, g.pinned = true, step(g, h), step(g, h);
        const auto *hud = g.text("Hud"), *mine = g.text("Mine"), *put = g.text("Put");
        check("ui: it draws while one is", hud && mine && put);
        if (hud && mine && put)
            check("ui: a window with no place is on the right there, one with a place stays, on_hud's is where it was",
                  mine->x > 900 && mine->x < 1240 && put->x > 500 && put->x < 520 && hud->x > 40 && hud->x < 60);
        clickText(g, h, "Aa");
        check("ui: and its button works", g.count("hit A") == 1);
        g.owner = 0, step(g, h);
        check("ui: it goes with the menu", g.text("Hud") && !g.text("Mine"));
        g.owner = -1, step(g, h);
        check("ui: a ViceHook that can't say draws it always, as before", g.text("Mine") != nullptr);
    }
    const std::string sayTwo = "local G = vise.gameui\nlocal function say(n, a, b) vise.log(string.format('%s %s %s', n, tostring(a), tostring(b))) end\n";
    {  // radio stations
        FakeGame g;
        const std::wstring d = L"ui" + std::to_wstring(++uiN);
        put(d + L"\\a.luau", sayTwo + R"x(local R = G.radio
local s = R.station_add("My FM", "0x77")
say("add", type(s))
say("again", R.station_add("My FM") == s)
say("unnamed", R.station_add(""))
say("tile", R.tile_set(s, "0x88"))
say("notile", R.tile_set(s, 0))
say("notmine", R.tile_set(5, "0x88"))
local t = R.station_add("Other")
say("remove", R.station_remove(t))
say("removeagain", R.station_remove(t)))x");
        const uint32_t station = joaat("vh_luau_a_My FM");
        {
            lu::Host h(g);
            h.loadAll(g_root + L"\\" + d);
            check("radio: a station once for each name", g.count("add number nil") == 1 && g.count("again true nil") == 1 && g.stationNames.size() == 2 &&
                                                             g.stationNames[0] == "vh_luau_a_My FM|My FM" && g.count("unnamed false a station needs a name") == 1);
            check("radio: its tile", g.count("tile true nil") == 1 && g.stations[station] == 0x88 && g.count("notile false invalid_arg") == 1);
            check("radio: only your own", g.count("notmine false not_found") == 1 && g.count("remove true nil") == 1 && g.count("removeagain false not_found") == 1 && g.stations.size() == 1);
        }
        check("radio: it goes when the script closes", g.stations.empty());
        g.radioOld = true;
        lu::Host old(g);
        old.loadAll(uiDir(sayTwo + "say('old', G.radio.station_add('x'))"));
        check("radio: an older ViceHook gives a reason", g.count("old false needs a newer ViceHook") == 1);
    }
    {  // who has the phone's screen
        FakeGame g;
        const std::wstring d = L"ui" + std::to_wstring(++uiN);
        put(d + L"\\a.luau", sayTwo + R"x(local P = G.phone
say("notoken", P.overlay_set(0, true, "x"))
say("claim", P.overlay_set(7, true, string.rep("x", 62) .. "\195\169"))
local s = P.screen_state()
say("state", s.overlay_token, #s.overlay_label)
say("wrong", P.overlay_set(8, false))
vise.on_tick(function() local s = P.screen_state() say("tick", s.overlay_token, "[" .. s.overlay_label .. "]") end))x");
        {
            lu::Host h(g);
            h.loadAll(g_root + L"\\" + d);
            check("overlay: a claim needs a token and shows in screen_state, its label cut between letters",
                  g.count("notoken false invalid_arg") == 1 && g.count("claim true nil") == 1 && g.count("state 7 62") == 1);
            check("overlay: another token doesn't let it go", g.count("wrong false not_found") == 1);
            g.now += 16, h.frame();
            check("overlay: it stays while the phone is open", g.logged("tick 7 [xx"));
            g.open = false, g.now += 16, h.frame();
            g.open = true, g.logs.clear(), g.now += 16, h.frame();
            check("overlay: it is gone once the phone closed", g.count("tick 0 []") == 1, g.logs.empty() ? "" : g.logs.back());
        }
        g.open = false;
        lu::Host shut(g);
        shut.loadAll(uiDir(sayTwo + "say('shut', G.phone.overlay_set(7, true)) say('free', G.phone.overlay_set(7, false))"));
        check("overlay: no claim on a closed phone, and letting go of nothing is fine", g.count("shut false the phone isn't open") == 1 && g.count("free true nil") == 1);
    }
    {  // values on a ped's blackboard
        FakeGame g;
        const std::string s = sayTwo + R"x(local A, ped = vise.anim.graph, "0x00000000000000070000000000000009"
say("bool", A.set_bool(ped, 5, true))
say("float", A.set_float(ped, "speed", 1.5, 2))
say("int", A.set_int(ped, 5, -3))
say("hash", A.set_hash(ped, 5, "speed"))
say("noped", A.set_int(nil, 5, 1))
say("get", A.get_bool(ped, 5), A.get_float(ped, 5))
say("get2", A.get_int(ped, 5), A.get_hash(ped, 5))
say("getno", A.get_int("x", 5))
say("graphs", #A.list(), A.info("x")))x";
        lu::Host h(g);
        h.loadAll(uiDir(s));
        const std::string speed = std::to_string(joaat("speed"));
        check("graph: a value goes to the ped's blackboard with its scope, -1 when none is given",
              g.board.size() == 8 && g.board[0] == "7 9 5 1 4294967295" && g.board[1] == "7 9 " + speed + " 1069547520 2" &&
                  g.board[2] == "7 9 5 4294967293 4294967295" && g.board[3] == "7 9 5 " + speed + " 4294967295" && g.board[4] == "7 9 5",
              std::to_string(g.board.size()));
        check("graph: they answer true, and false for what isn't a ped", g.count("bool true nil") == 1 && g.count("float true nil") == 1 && g.count("int true nil") == 1 &&
                                                                             g.count("hash true nil") == 1 && g.count("noped false nil") == 1 && g.count("getno false nil") == 1);
        check("graph: values read back by type", g.count("get true 1.5") == 1 && g.count("get2 -2 4294967294") == 1 && g.count("graphs 0 nil") == 1);
        g.there = false, g.board.clear(), g.logs.clear();
        lu::Host gone(g);
        gone.loadAll(uiDir(s));
        check("graph: a ped that is gone gets no call", g.board.empty() && g.count("bool false nil") == 1);
    }
    {  // texture dictionaries
        FakeGame g;
        g.txdLoaded = {20};
        const std::wstring d = L"ui" + std::to_wstring(++uiN);
        put(d + L"\\a.luau", sayTwo + R"x(local T, R = G.texture_set, G.texture_set_release
say("ask", T(10))
say("astext", T("0xA"))
say("loaded", T(20))
say("none", T(5000))
for i, k in {0, -1, "12x", ""} do say("bad" .. i, T(k)) end
for i = 100, 130 do T(i) end
say("full", T(200))
say("letgo", R(130))
say("notheld", R(20))
say("badkey", R("x"))
say("picture", T(G.picture_rgba("pic", 1, 1, "abcd"))))x");
        put(d + L"\\b.luau", sayTwo + "say('both', G.texture_set(10))\nsay('mine', G.texture_set_release(100))");
        {
            lu::Host h(g);
            h.loadAll(g_root + L"\\" + d);
            const auto calls = [&](const char* c) { return std::count(g.txdCalls.begin(), g.txdCalls.end(), c); };
            check("textures: one that loads answers false and is asked for once, by any of its spellings",
                  g.count("ask false nil") == 1 && g.count("astext false nil") == 1 && g.count("both false nil") == 1 && calls("ask 10 0") == 1);
            check("textures: one the game has already isn't held", g.count("loaded true nil") == 1 && !calls("ask 20 0") && g.count("notheld false not_found") == 1);
            check("textures: no such one, and what isn't a key", g.count("none nil not_found") == 1 && g.count("bad1 nil invalid_arg") == 1 && g.count("bad2 nil invalid_arg") == 1 &&
                                                                     g.count("bad3 nil invalid_arg") == 1 && g.count("bad4 nil invalid_arg") == 1 &&
                                                                     g.count("badkey false invalid_arg") == 1);
            check("textures: a picture of a script's own isn't a dictionary", g.count("picture nil invalid_arg") == 1);
            check("textures: 32 at a time", g.count("full nil out_of_memory") == 1 && !calls("ask 200 0"));
            check("textures: let go once, and only by its holder", g.count("letgo true nil") == 1 && calls("drop 130") == 1 && g.count("mine false not_found") == 1 && !calls("drop 100"));
        }
        check("textures: the last script that closes gives one back",
              std::count(g.txdCalls.begin(), g.txdCalls.end(), "drop 10") == 1 && std::count(g.txdCalls.begin(), g.txdCalls.end(), "drop 100") == 1);
    }
    {   // picture_load and its kin: keys, refusals, and what goes when the scripts close
        FakeGame g;
        const std::wstring d = L"ui" + std::to_wstring(++uiN);
        put(d + L"\\pics\\icon.png", "a picture");
        put(d + L"\\a.luau", R"x(local G = vise.gameui
local function say(n, a, b) vise.log(string.format("%s %s %s", n, tostring(a), tostring(b))) end
KEY = G.picture_load("pics/icon.png", "my_icon")
say("named", KEY)
say("unnamed", G.picture_load("pics/icon.png"))
say("missing", G.picture_load("pics/none.png", "my_icon"))
say("folder", G.picture_load("pics", "my_icon"))
say("outside", pcall(G.picture_load, "../icon.png", "my_icon"))
say("empty", G.picture_load("pics/icon.png", ""))
local px = buffer.create(8)
buffer.writestring(px, 0, "ABCDEFGH")
say("buffer", G.picture_rgba("two", 2, 1, px))
say("text", G.picture_rgba("two", 1, 2, "abcdefgh"))
say("short", G.picture_rgba("two", 2, 2, px))
say("side", G.picture_rgba("two", 0, 1, ""))
say("big", G.picture_rgba("two", 4097, 1, px))
say("bind", G.picture_bind("0x1111222233334444", KEY))
say("nobody's", G.picture_bind("0x1111222233334444", "0x99"))
say("handback", G.picture_bind("0x1111222233334444", nil))
say("again", G.picture_bind("0x1111222233334444", nil))
say("release", G.picture_release(G.picture_rgba("gone", 1, 1, "abcd")))
say("twice", G.picture_release("0x99"))
G.picture_bind("0x1111222233334444", KEY))x");
        put(d + L"\\b.luau", R"x(vise.log("theirs " .. tostring(vise.gameui.picture_load("pics/icon.png", "my_icon"))))x");
        auto hex = [](const char* name) {
            char b[24];
            snprintf(b, sizeof(b), "0x%016llX", static_cast<unsigned long long>(FakeGame::pictureKey(name)));
            return std::string(b);
        };
        {
            lu::Host h(g);
            h.loadAll(g_root + L"\\" + d);
            check("pictures: a file gives the name's key as text", g.count("named " + hex("my_icon") + " nil") == 1, g.logs.empty() ? "" : g.logs.back());
            check("pictures: with no name it is the script's name and the path", g.count("unnamed " + hex("a/pics/icon.png") + " nil") == 1);
            check("pictures: no file, a folder and an empty name give false and why",
                  g.count("missing false no such file") == 1 && g.count("folder false no such file") == 1 && g.count("empty false a picture needs a name") == 1);
            check("pictures: a path outside the scripts folder is an error", g.logged("outside false") && g.logged("is not a path under the scripts folder"));
            check("pictures: pixels from a buffer and from text, the last one kept",
                  g.count("buffer " + hex("two") + " nil") == 1 && g.count("text " + hex("two") + " nil") == 1 && g.pictures[FakeGame::pictureKey("two")] == "1x2 abcdefgh");
            check("pictures: too few pixels and a side out of range are refused",
                  g.logged("short false the pixels are 4 bytes each") && g.count("side false a side is 1 to 4096 pixels") == 1 &&
                      g.count("big false a side is 1 to 4096 pixels") == 1);
            check("pictures: bind takes the script's own pictures, and nil gives the game's back once",
                  g.count("bind true nil") == 1 && g.count("nobody's false no such picture") == 1 && g.count("handback true nil") == 1 &&
                      g.count("again false no picture of yours is there") == 1);
            check("pictures: release once, and only your own", g.count("release true nil") == 1 && g.count("twice false no such picture") == 1 &&
                                                                  !g.pictures.count(FakeGame::pictureKey("gone")));
            check("pictures: another script may take the same name", g.count("theirs " + hex("my_icon")) == 1);
            g.pictureCalls.clear();
        }
        // my_icon went to b with its load: a must not give it back too
        check("pictures: they go when the scripts close, each once, and the bind with them",
              g.pictures.empty() && g.pictureBinds.empty() && std::count(g.pictureCalls.begin(), g.pictureCalls.end(), "release") == 3 &&
                  std::count(g.pictureCalls.begin(), g.pictureCalls.end(), "unbind") == 1);
        const std::string one = R"x(vise.log(select(2, vise.gameui.picture_load("pics/icon.png", "x"))))x";
        put(L"ui" + std::to_wstring(uiN + 1) + L"\\pics\\icon.png", "a picture");
        g.pictureRefused = true;
        lu::Host refused(g);
        refused.loadAll(uiDir(one));
        check("pictures: one ViceHook refuses says where to look", g.logged("the picture was not loaded, see ViceHook.log") && g.pictures.empty());
        put(L"ui" + std::to_wstring(uiN + 1) + L"\\pics\\icon.png", "a picture");
        g.pictureRefused = false, g.pictureOld = true, g.logs.clear();
        lu::Host old(g);
        old.loadAll(uiDir(one));
        check("pictures: an older ViceHook gives a reason too", !g.logs.empty() && !g.logged("error") && g.pictures.empty(), g.logs.empty() ? "no log" : g.logs.back());
    }
    // The rest of what a script can see: a press is one click on the top window, and what is hidden doesn't get it.
    const std::string two = R"x(vise.ui.on_hud(function() vise.ui.window("T", function()
  if vise.ui.button("Aa") then vise.log("hit A") end
  local v, c = vise.ui.slider_float("S", 5, 0, 10)
  if c then vise.log(string.format("slide %.1f", v)) end
end) end))x";
    {
        FakeGame g;
        lu::Host h(g);
        g.buttons = 1, g.mx = 110, g.my = 140;  // held since before the window opened
        h.loadAll(uiDir(two));
        step(g, h), step(g, h);
        const auto* a = g.text("Aa");
        if (a) press(g, h, a->x + 2, a->y + 4), step(g, h);
        check("ui: a button held when a window opens is not a click", a && !g.count("hit A"));
        g.buttons = 0, step(g, h);
        const auto box = g.filled(0x303840FF);  // the button, then the slider's track
        const float x0 = box.back().x, x1 = x0 + box.back().w, ty = box.back().y;
        press(g, h, box[0].x + 5, box[0].y + 5);
        press(g, h, x0 + 20, ty);
        check("ui: a press held from a button onto a slider doesn't move it", g.count("hit A") == 1 && !g.count("slide 0.0") &&
              std::none_of(g.logs.begin(), g.logs.end(), [](const std::string& s) { return s.find("slide") != std::string::npos; }));
        g.buttons = 0, step(g, h);
        press(g, h, x0 + (x1 - x0) * 0.8f, ty);
        const bool at8 = g.count("slide 8.0") == 1;
        press(g, h, x1 + 200, ty + 100);
        g.inside = false;
        press(g, h, x0 - 400, ty);
        check("ui: a slider follows a held press past its ends", at8 && g.count("slide 10.0") == 1 && g.count("slide 0.0") == 1);
        g.inside = true, g.buttons = 0, step(g, h);
        const size_t logs = g.logs.size();
        g.mx = x0 + 10, step(g, h);
        check("ui: a slider lets go with the button", g.logs.size() == logs);
        g.hasMouse = false, step(g, h);  // the game's window lost the front
        g.hasMouse = true;
        press(g, h, box[0].x + 5, box[0].y + 5);
        check("ui: the press that brings the game back to the front is not a click", g.count("hit A") == 1);
        g.buttons = 0, step(g, h);
        click(g, h, box[0].x + 5, box[0].y + 5);
        check("ui: the next one is", g.count("hit A") == 2);
        g.w = 2560, g.h = 1440, step(g, h);
        const auto big = g.filled(0x303840FF);
        check("ui: a window keeps its pixels when the game's window changes size",
              big.size() == 2 && std::fabs(big[0].x - box[0].x) < 0.01f && std::fabs(big[0].h - box[0].h) < 0.01f);
        click(g, h, big[0].x + 5, big[0].y + 5);
        check("ui: and its button is still where it is drawn", g.count("hit A") == 3);
        g.hasScreen = false, step(g, h);
        const auto kept = g.filled(0x303840FF);
        click(g, h, big[0].x + 5, big[0].y + 5);
        check("ui: with no size to be had the last one is kept", kept.size() == 2 && std::fabs(kept[0].x - big[0].x) < 0.01f && g.count("hit A") == 4);
        g.hasScreen = true;
        const int reads = g.screens;
        step(g, h);
        check("ui: the window's size is read once a frame", g.screens == reads + 1);
    }
    {
        FakeGame g;
        lu::Host h(g);
        h.loadAll(uiDir(R"x(local n = 0
vise.ui.on_hud(function()
  n += 1
  vise.ui.window("Under", function() if vise.ui.button("Under it") then vise.log("hit U") end end)
  vise.ui.window("Over", function()
    vise.ui.text("plain")
    if vise.ui.button("Over it") then vise.log("hit O") end
  end)
  vise.ui.window("HUD " .. n, function() vise.ui.text("speed") end, {x = 600, y = 100})
  vise.ui.window("Count " .. n, function() if vise.ui.button("Counts") then vise.log("hit C") end end, {x = 600, y = 300})
end))x"));
        step(g, h);
        const auto *under = g.text("Under it"), *over = g.text("Over it"), *plain = g.text("plain"), *speed = g.text("speed");
        const bool drawn = under && over && plain && speed;
        check("ui: the windows are drawn", drawn, g.logs.empty() ? "" : g.logs.back());
        if (drawn) {
            const float ux = under->x + 2, uy = under->y + 4, ox = over->x + 2, oy = over->y + 4, sx = speed->x + 2, sy = speed->y + 4;
            click(g, h, ux, uy);
            check("ui: a press on the top window doesn't reach the button under it", !g.count("hit U"));
            click(g, h, ox, oy);
            check("ui: the top window's button gets it", g.count("hit O") == 1);
            clickText(g, h, "Counts");
            check("ui: a window whose title changes each frame is still clicked", g.count("hit C") == 1);
            g.mx = ox, g.my = oy, step(g, h);
            check("ui: the game gets no clicks while the cursor is on a window with a button",
                  g.blocks.size() == 1 && g.blocks[0] == 4);
            g.mx = sx, g.my = sy, step(g, h);
            check("ui: a window of text alone leaves them to the game", g.blocks.empty());
            press(g, h, ox, oy), press(g, h, 1200, 700);
            check("ui: a press begun on a window stays off the game until it ends", g.blocks.size() == 1);
            g.buttons = 0, step(g, h);
            check("ui: and not after", g.blocks.empty());
        }
    }
    {
        FakeGame g;
        lu::Host h(g);
        h.loadAll(uiDir(R"x(vise.ui.on_hud(function()
  vise.ui.pop_clip_rect()
  vise.ui.window("T", function()
    vise.ui.push_clip_rect(0, 0, 1280, 140)
    if vise.ui.button("Cut") then vise.log("hit cut") end
    vise.ui.pop_clip_rect()
    vise.ui.same_line() vise.ui.same_line()
    if vise.ui.button("Next") then vise.log("hit next") end
    vise.ui.same_line()
    vise.ui.button("A label that is much too long to fit on what is left of the row")
    vise.ui.window("Inner", function() vise.ui.text("in") end, {x = 700, y = 100})
    vise.ui.text("after")
  end, {x = 100, y = 100})
  vise.ui.same_line()
end))x"));
        step(g, h);
        const auto *cut = g.text("Cut"), *next = g.text("Next"), *longer = g.text("A label that is much too long to fit on what is left of the row");
        const auto *title = g.text("T"), *after = g.text("after"), *in = g.text("in");
        const bool drawn = cut && next && longer && title && after && in;
        check("ui: clip, same_line and a window in a window are drawn", drawn && g.masks == 0, g.logs.empty() ? "" : g.logs.back());
        if (drawn) {
            check("ui: same_line twice is once", next->y == cut->y && next->x > cut->x);
            check("ui: a widget with no room left starts a new row", longer->y > next->y && longer->x == cut->x);
            check("ui: the outer window goes on after an inner one", after->x == title->x && after->y > longer->y && in->x > 700);
            const float cx = cut->x + 2, cy = cut->y;
            click(g, h, cx, 146);
            const int hidden = g.count("hit cut");
            click(g, h, cx, cy < 138 ? 138.0f : 139.0f);
            check("ui: a button is clicked where its clip box shows it, not where it is hidden", !hidden && g.count("hit cut") == 1);
        }
    }
    {
        FakeGame g;
        lu::Host h(g);
        const std::wstring d = L"ui" + std::to_wstring(++uiN);
        put(d + L"\\a.luau", R"x(local id = vise.ui.canvas_create(2, 2)
vise.ui.on_hud(function()
  vise.ui.push_clip_rect(0, 0, 10, 10)
  vise.ui.push_color("text", 1, 0, 0, 1)
  vise.ui.window("Bad", function() error("stop here") end)
end))x");
        put(d + L"\\b.luau", R"x(vise.ui.on_hud(function()
  vise.ui.window("Good", function() vise.ui.text("clean") end)
end))x");
        h.loadAll(g_root + L"\\" + d);
        step(g, h);
        const auto* t = g.text("clean");
        check("ui: a script that fails leaves no colour or clip box behind", t && t->rgba == 0xF2F2F7FF && g.masks == 0);
    }
    {
        FakeGame g;
        lu::Host h(g);
        const std::string dir8 = "local U = vise.ui\n";
        h.loadAll(uiDir(dir8 + R"x(local id = U.canvas_create(2, 2)
local b = buffer.create(16)
buffer.writeu32(b, 0, 0xFF0000FF)
buffer.writeu32(b, 12, 0xFF00FF00)
vise.log(string.format("full %s", tostring(U.canvas_update(id, b))))
vise.log(string.format("small %s", tostring(U.canvas_update(id, buffer.create(15)))))
vise.log(string.format("stride %s %s %s", tostring(U.canvas_update(id, b, 7)), tostring(U.canvas_update(id, b, -8)), tostring(U.canvas_update(id, b, 12))))
vise.log(string.format("other %s %s %s", tostring(U.canvas_update(id + 50, b)), tostring(U.canvas_draw(id + 50, 0, 0, 9, 9)), tostring(U.canvas_destroy(id + 50))))
U.canvas_update(id, b, 8)
local shown = true
U.on_hud(function()
  if not shown then return end
  shown = false
  U.canvas_draw(id, 10, 10, 20, 20)
  vise.log(string.format("drawn %s", tostring(U.canvas_draw(id, 50, 10, 40, 20, 1, 0, 0, 0.25))))
  vise.log(string.format("gone %s %s", tostring(U.canvas_destroy(id)), tostring(U.canvas_destroy(id))))
  vise.log(string.format("again %s", tostring(U.canvas_create(4, 4) == id)))
end))x"));
        check("canvas: update with no stride takes the canvas's own rows", g.count("full true") == 1, g.logs.empty() ? "" : g.logs.back());
        check("canvas: its pixels arrive as premultiplied BGRA", g.lastPixels == std::vector<uint32_t>{0xFFFF0000, 0, 0, 0xFF00FF00});
        check("canvas: a buffer that is too small is refused", g.count("small false") == 1);
        check("canvas: so are strides that don't fit", g.count("stride false false false") == 1);
        check("canvas: an id nobody has is refused", g.count("other false false false") == 1);
        step(g, h);
        check("canvas: draw takes an opacity and says true", g.count("drawn true") == 1 && g.images.size() == 2 && g.images[0].opacity == 1 &&
              g.images[1].opacity == 0.25f && std::fabs(g.images[1].w - 40) < 0.01f);
        check("canvas: destroy works once, and the texture is used again",
              g.count("gone true false") == 1 && g.count("again true") == 1 && g.canvases.size() == 1);
        h.close();
        check("canvas: a script's canvases shrink to a pixel when it closes",
              g.canvases.size() == 1 && g.canvases.begin()->second == std::pair<int, int>(1, 1));
    }

    {
        FakeGame g;
        lu::Host h(g);
        const std::wstring d = L"ui" + std::to_wstring(++uiN);
        put(d + L"\\a.luau", R"x(vise.log("made " .. tostring(vise.ui.canvas_create(2, 2) ~= nil)))x");
        put(d + L"\\b.luau", R"x(vise.ui.on_hud(function()
  local b, n = buffer.create(16), 0
  for id = 0, 200 do
    if vise.ui.canvas_update(id, b) or vise.ui.canvas_draw(id, 0, 0, 9, 9) or vise.ui.canvas_destroy(id) then n += 1 end
  end
  vise.log("taken " .. n)
end))x");
        h.loadAll(g_root + L"\\" + d);
        step(g, h);
        check("canvas: another script's canvas is not touched", g.count("made true") == 1 && g.count("taken 0") == 1 && g.images.empty() &&
              g.canvases.size() == 1 && g.canvases.begin()->first <= 200 && g.canvases.begin()->second == std::pair<int, int>(2, 2));
    }
    {
        FakeGame g;
        lu::Host h(g);
        h.loadAll(uiDir(R"x(vise.ui.on_hud(function()
  for _, v in {0/0, -1/0, 1/0} do
    vise.ui.push_clip_rect(v, v, v, v)
    vise.ui.pop_clip_rect()
    vise.ui.push_clip_rect(10, 10, v, 50)
    vise.ui.pop_clip_rect()
  end
  vise.log("clipped")
  vise.ui.window("T", function()
    if vise.ui.button("Top") then vise.log("hit top") end
    vise.ui.push_clip_rect(0, 0, 1280, 60)
    vise.ui.button("Hidden")
    vise.ui.pop_clip_rect()
  end, {x = 100, y = 100})
end))x"));
        step(g, h);
        check("ui: a clip box of no number or an endless one is no crash", g.count("clipped") == 1 && g.masks == 0);
        clickText(g, h, "Top");
        check("ui: a clipped row leaves the ones above it their clicks", g.count("hit top") == 1);
    }
    {  // a timer that starts itself again runs once a frame, and what is done with is let go
        put(L"tm\\tm.luau", R"(
local n, m = 0, 0
local function again() n += 1 if n < 50 then vise.timer.after(0, again) end end
vise.timer.after(0, again)
vise.events.on("t.count", function() vise.log("ran " .. n .. " freed " .. m) end)
local gone = setmetatable({}, {__mode = "k"})
vise.timer.after(0, (function() local t = {} gone[t] = true return function() t.x = 1 end end)())
vise.on_tick(function()
  local junk = {}
  for i = 1, 20000 do junk[i % 100] = {i} end
  m = next(gone) == nil and 1 or 0
end)
vise.storage.set("t", {a = 1, b = {c = 2}})
local t = vise.storage.get("t")
t.a, t.b.c = 9, 9
vise.log("kept " .. vise.storage.get("t").a .. " " .. vise.storage.get("t").b.c)
)");
        FakeGame tg;
        lu::Host th(tg);
        th.loadAll(g_root + L"\\tm");
        check("storage: changing what vise.storage.get gave does not change the store", tg.logged("kept 1 2"), last(tg));
        for (int i = 0; i < 3; i++) tg.now += 16, th.frame();
        th.event("t.count", "{}"), th.frame();
        check("timers: one that starts itself again with 0 ms runs once a frame", tg.logged("ran 3 "), last(tg));
        for (int i = 0; i < 30; i++) tg.now += 16, th.frame();
        th.event("t.count", "{}"), th.frame();
        check("timers: the function of a timer that has run is let go", tg.logged("freed 1"), last(tg));
    }
    {  // cancel and clear from inside a timer: the list changes under the loop that runs it
        put(L"tc\\tc.luau", R"(
local ran = ""
local function add(ms, name) return vise.timer.after(ms, function() ran ..= name end) end
local early = vise.timer.every(5000, function() ran ..= "early " end)
local never, own
vise.timer.after(0, function()
  vise.log("cancel " .. tostring(vise.timer.cancel(early)) .. " " .. tostring(vise.timer.cancel(early)) .. " " ..
    tostring(vise.timer.cancel(never)))
end)
never = add(0, "never ")
add(0, "next ")
own = vise.timer.every(0, function() ran ..= "own " .. tostring(vise.timer.cancel(own)) .. " " end)
add(0, "last ")
vise.timer.after(100, function() vise.log("clear " .. vise.timer.clear()) end)
add(100, "cleared ")
vise.timer.every(100, function() ran ..= "cleared " end)
vise.events.on("t.go", function() vise.log("ran " .. ran) end)
)");
        FakeGame cg;
        lu::Host ch(cg);
        ch.loadAll(g_root + L"\\tc");
        for (int i = 0; i < 3; i++) cg.now += 16, ch.frame();
        check("timers: cancel inside a timer is true once, also for one that is due", cg.logged("cancel true false true"), last(cg));
        // "next" runs a frame late: the cancel moved it to a place the loop had passed
        goes(cg, ch);
        check("timers: the others still run, and one that cancels itself runs once", said(cg) == "ran own true next last ", last(cg));
        cg.now += 200, ch.frame();
        check("timers: clear inside a timer takes the two left", cg.logged("clear 2"), last(cg));
        cg.now += 200, ch.frame(), goes(cg, ch);
        check("timers: nothing runs after clear", said(cg) == "ran own true next last ", last(cg));
    }
    {  // a store file over 8 MB isn't read at all: an error in the script, and the file stays
        const std::wstring file = g_root + L"\\huge\\.data\\huge.json";
        put(L"huge\\.data\\huge.json", ("{\"a\":\"" + std::string(8u << 20, 'x') + "\"}").c_str());
        put(L"huge\\huge.luau", R"(
vise.log("huge " .. tostring(pcall(vise.storage.get, "a")) .. " " .. tostring((pcall(vise.storage.set, "n", 1))))
)");
        WIN32_FILE_ATTRIBUTE_DATA was{}, is{};
        GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &was);
        FakeGame hg;
        lu::Host hh(hg);
        hh.loadAll(g_root + L"\\huge");
        GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &is);
        check("storage: a file over 8 MB is an error and stays as it was",
              hg.logged("huge false false") && was.nFileSizeLow > (8u << 20) && is.nFileSizeLow == was.nFileSizeLow &&
                  !CompareFileTime(&was.ftLastWriteTime, &is.ftLastWriteTime), last(hg));
    }
    // L2a: gradients, text at a size, the game's fonts and icons as one page, and the game's alert pages
    {
        put(L"more\\draw.luau", R"(
local A = vise.gameui.game_atlas()
vise.ui.on_hud(function()
  local grad = vise.ui.draw_rect_gradient(10, 20, 100, 50, 1,0,0,1, 0,0,1,0.5, 1)
  vise.ui.draw_rect_gradient(10, 20, 100, 50, 1,0,0,1, 0,0,1,0.5)
  local t = vise.ui.draw_text_px(5, 6, 'bold', 40, 1,1,1,1, 2, 1)
  vise.ui.draw_text_px(5, 6, 'semi', 40, 1,1,1,1, 1)
  local none = vise.ui.draw_text_px(5, 6, 'none', 0, 1,1,1,1)
  local w, h = vise.ui.measure_text_px('abcd', 40, 2)
  vise.log(string.format('%s %s %s %.0f %.0f', tostring(grad), tostring(t), tostring(none), w, h))
end)
local f = A.fonts[1]
vise.log(string.format('atlas %s %d fonts %s line %d pad %d cap %d top %d glyphs %d', A.name, #A.fonts, f.face, f.line, f.pad, f.cap, f.cap_top, #f.glyphs))
local g = {}
for i = 1, #f.glyphs, 7 do g[f.glyphs[i]] = {table.unpack(f.glyphs, i + 1, i + 6)} end
local a, icon = g[65], A.icons.Main_Button_1
vise.log(string.format('A %d %d %d %d', a[3], a[4], a[5], a[6]))
vise.ui.on_hud(function()
  local function draw(r, x, ...) return vise.ui.draw_game_atlas(x, 100, r[3], r[4], r[1] / A.width, r[2] / A.height, (r[1] + r[3]) / A.width, (r[2] + r[4]) / A.height, ...) end
  vise.log('drew ' .. tostring(draw(a, 200, 0, 0, 0, 1)) .. ' ' .. tostring(draw(icon, 300, 1, 1, 1, 0.5)))
  draw({a[1] + 14, a[2], a[3] - 14, a[4]}, 400)
end)
)");
        FakeGame mg;
        lu::Host mh(mg);
        mh.loadAll(g_root + L"\\more");
        mg.now += 16, mh.frame();
        check("ui: gradients, text at a size and its measure", mg.logged("true true false 71 60") && mg.gradients.size() == 2 &&
              mg.gradients[0] == "10 20 100 50 FF0000FF 0000FF80 0" && mg.gradients[1] == "10 20 100 50 FF0000FF 0000FF80 1" &&
              mg.fonts.size() == 2 && mg.fonts[0] == 700 && mg.fonts[1] == 0, mg.gradients.empty() ? last(mg) : mg.gradients[0] + " / " + last(mg));
        check("game_atlas: a font's line, pad and capital height", mg.logged("atlas vicehook_game_atlas 1 fonts pricedown line 32 pad 4 cap 22 top 2 glyphs 21") &&
              mg.logged("A 28 40 -4 21"), last(mg));
        auto about = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
        const auto& p = mg.imageParts;
        // the glyph's picture starts 4 (pad) + 24 (ascent) - 26 (its pen point) = 2 px down in its cell
        check("draw_game_atlas: a glyph in its colour at its place in the line", p.size() == 3 && p[0].id == 51 && p[0].rgba == 0x000000FF &&
              about(p[0].sx, 10) && about(p[0].sy, 200) && about(p[0].sw, 28) && about(p[0].sh, 30) && about(p[0].x, 200) && about(p[0].y, 102) && about(p[0].w, 28) && about(p[0].h, 30));
        check("draw_game_atlas: an icon with its opacity", p.size() == 3 && p[1].id == 50 && about(p[1].sx, 100) && about(p[1].sy, 40) && about(p[1].w, 30) &&
              about(p[1].h, 20) && about(p[1].x, 300) && std::fabs(p[1].opacity - 0.5f) < 0.01f);
        check("draw_game_atlas: half a glyph", p.size() == 3 && about(p[2].sx, 24) && about(p[2].sw, 14) && about(p[2].x, 400) && about(p[2].w, 14) && p[2].rgba == 0xFFFFFFFF);

        put(L"wait\\a.luau", "local a, why = vise.gameui.game_atlas()\nvise.log(tostring(a) .. ' ' .. tostring(why) .. ' ' .. tostring(vise.ui.draw_game_atlas(0,0,9,9,0,0,1,1)))\n");
        for (int st = 0; st > -2; st--) {
            FakeGame wg;
            wg.atlasState = st;
            lu::Host wh(wg);
            wh.loadAll(g_root + L"\\wait");
            check(st ? "game_atlas: the reason when it can't be made" : "game_atlas: building", wg.logged(st ? "nil no fonts here false" : "nil building false"), last(wg));
        }
    }
    {
        put(L"page\\a.luau", R"(
local ui = vise.gameui
local id = ui.page('Heading', 'Body', {'Yes', 'No'})
vise.exports.provide('t.page', function() return id end)
vise.log(type(id) .. ' ' .. tostring(ui.page_poll(id)))
vise.log(tostring(ui.page_update(id, nil, 'New', {'Fine'})))
local function try(...) local ok, why = ui.page(...) vise.log(tostring(ok) .. ' ' .. tostring(why)) return ok end
try('', 'b', {'x'}) try('h', 'b', {}) try('h', 'b', {'1','2','3','4','5'}) try('h', 'b', {'two\nlines'})
for i = 1, 3 do ui.page('p' .. i, 'b', {'x'}) end
try('h', 'b', {'x'})
vise.on_tick(function(dt)
  while true do
    local n = ui.page_poll(id)
    if n ~= 0 then vise.log('pressed ' .. tostring(n)) vise.log('closed ' .. tostring(ui.page_close(id)) .. ' ' .. tostring(ui.page_poll(id))) return end
    vise.wait(1)
  end
end)
)");
        put(L"page\\b.luau", "vise.timer.after(1, function()\n  local id = vise.exports.call('t.page')\n  local ok, why = vise.gameui.page_poll(id)\n"
                             "  vise.log('other ' .. tostring(ok) .. ' ' .. tostring(why) .. ' ' .. tostring(vise.gameui.page_close(id)))\nend)\n");
        FakeGame pg;
        lu::Host ph(pg);
        ph.loadAll(g_root + L"\\page");
        check("page: opened, polled and changed", pg.logged("string 0") && pg.pages.count(1) && pg.pages[1].heading == "Heading" && pg.pages[1].body == "New" &&
              pg.pages[1].buttons == "Fine", last(pg));
        check("page: refusals say why", pg.logged("false the title is 1 to 127 bytes") && pg.count("false a page has 1 to 4 buttons") == 2 &&
              pg.logged("false a button is a text of 1 to 63 bytes, on one line") && pg.logged("false a script has 4 pages at most: close one first"), last(pg));
        for (int i = 0; i < 3; i++) pg.now += 16, ph.frame();
        check("page: another script can't use the handle", pg.logged("other false no such page false") && pg.pages.count(1), last(pg));
        pg.pages[1].press = 2;
        for (int i = 0; i < 3; i++) pg.now += 16, ph.frame();
        check("page: a press, then closed", pg.logged("pressed 2") && pg.logged("closed true false") && !pg.pages.count(1) && pg.pages.size() == 3, last(pg));
        ph.close("shutdown");
        check("page: a script's pages close with it", pg.pages.empty());
    }
    {
        put(L"phone\\a.luau", R"(
local ph = vise.gameui.phone
local function say(...) local t = {...} for i = 1, select('#', ...) do t[i] = tostring(t[i]) end vise.log(table.concat(t, ' ')) end
local apps = ph.home_apps()
say('apps', #apps, apps[1].id, apps[2].slot, apps[1].custom, #ph.unlocked_apps())
local sel = ph.selected_app()
say('selected', sel.id, sel.slot)
local m = ph.messages()
say('messages', #m, m[1].slot, m[1].message_hash, m[1].thread_hash, m[2].state, m[3].thread_hash)
say('open', ph.is_open(), ph.app_dot(11, true), ph.app_dot(12, true))
say('reminders', ph.reminders())
local st = ph.screen_state()
say('screen', st.home_active, st.focused_app_id, st.focused_slot, st.focused_app_kind, st.home_change_generation)
local c = ph.call_state()
say('call', c.state, c.active_id, c.is_on_call)
)");
        auto run = [&](FakeGame& g) {
            lu::Host h(g);
            h.loadAll(g_root + L"\\phone");
            h.close("shutdown");
        };
        FakeGame g;
        run(g);
        check("phone: the tiles and the one that is picked", g.logged("apps 2 11 1 false 2") && g.logged("selected 22 1"), tail(g));
        check("phone: messages of every thread", g.logged("messages 3 0 5 900 60 901"), tail(g));
        check("phone: open, a dot on a tile, no such tile", g.logged("open true true false no such tile") && g.dots.size() == 1 && g.dots[0] == std::make_pair(11u, true), tail(g));
        check("phone: reminders say no", g.logged("reminders false not_supported"), tail(g));
        check("phone: the screen and no call", g.logged("screen true 22 1 stock_app 3") && g.logged("call idle 0 false"), tail(g));
        FakeGame mod;
        mod.focus = 77, mod.open = false, mod.callState = 1, mod.call.state = VH_CALL_TALKING, mod.call.handle = 8;
        run(mod);
        check("phone: a mod's tile and a call", mod.logged("screen false 77 -1 vise_app 3") && mod.logged("call connected 8 true"), tail(mod));
        FakeGame over;
        over.focus = 0, over.callState = 0, over.call.state = VH_CALL_ENDED, over.call.handle = 8;
        run(over);
        check("phone: nothing picked and a call that ended", !over.logged("selected ") && over.logged("attempt to index"), tail(over));
        FakeGame old;
        old.focus = 99, old.callState = -1;
        run(old);
        check("phone: a call that can't be read stops the script's use, not the game", old.logged("screen true 0 -1 none 3") && old.logged("attempt to index"), tail(old));
    }
    {
        put(L"things\\a.luau", R"(
local function say(...) local t = {...} for i = 1, select('#', ...) do t[i] = tostring(t[i]) end vise.log(table.concat(t, ' ')) end
local me, w = vise.native.call("PLAYER::PLAYER_PED_ID", "->h"), vise.wardrobe
say('ward', w.count(), w.count(me), w.get(0), w.get(me, 2), w.has(200), w.has(201))
say('ward no', w.get(3))
say('ward other', w.count(string.rep('\1', 16)))
local c = vise.anim.list_custom()
say('clips', #c, c[1].name, c[1].addon, c[1].str_index, #c[1].clips)
local va = vise.vehicle_addons
local l = va.list()
say('cars', #l, l[1].id, l[1].name, l[1].hash, va.has('MYCAR'), va.has('0xABCDE'), va.has('00000000000abcde'), va.has(0xABCDE), va.has('other'), va.has(5))
local wp = vise.weapon
local cat = wp.catalog()
say('weapons', cat.available, cat.count, cat.weapons[2].hash, cat.weapons[2].group_hash, wp.default_ammo(16), wp.find(32).hash)
say('no weapon', wp.find(33))
say('ammo', wp.ammo_catalog().available, wp.can_register())
local s = vise.shop
say('shop', s.is_available(), s.add_item(1000), s.add_item(2000, {category = 60}), s.add_item(2000, {category = 60}))
say('no category', s.add_item(3000))
say('price', s.add_item(3000, {category = 60, price = 5}))
say('mask', s.add_item(3000, {category = 60, filter_mask = 1}))
say('theirs', s.remove_item(1000))
say('ours', s.add_item(4000, {category = 61}), s.remove_item(4000))
)");
        FakeGame g;
        lu::Host h(g);
        h.loadAll(g_root + L"\\things");
        check("wardrobe: counted, read and asked", g.logged("ward 3 3 100 300 true false") && g.logged("ward no nil no item at that index") &&
              g.logged("ward other nil that wardrobe can't be read"), tail(g));
        check("anim: a mod's clip dictionary", g.logged("clips 1 dance true 4 0"), tail(g));
        check("vehicle_addons: listed and found by name, hash and number", g.logged("cars 1 mycar My Car 00000000000ABCDE true true true true false false"), tail(g));
        check("weapon: the list, a group, the ammo", g.logged("weapons true 2 32 33 18 32") && g.logged("no weapon nil no such weapon") && g.logged("ammo false false"), tail(g));
        check("shop: an item goes in once and only ours comes out", g.logged("shop true true true true") && g.logged("theirs false this script put no such item in") &&
              g.logged("ours true true") && g.counter == std::vector<uint32_t>{1000, 50, 2000, 60}, tail(g));
        check("shop: refusals say why", g.logged("no category false give the category") && g.logged("price false a price can't be set here") &&
              g.logged("mask false a filter can't be set here"), tail(g));
        h.close("shutdown");
        check("shop: what a script put in goes when it closes", g.counter == std::vector<uint32_t>{1000, 50});

        put(L"early\\a.luau", "vise.on_tick(function() local c, why = vise.weapon.catalog() vise.log('early ' .. c.count .. ' ' .. (c.weapons[1] and c.weapons[1].group_hash or -1) .. ' ' .. tostring(why)) end)\n");
        FakeGame e;
        e.catalogs = e.groups = false;
        lu::Host eh(e);
        eh.loadAll(g_root + L"\\early");
        e.now += 16, eh.frame();
        check("weapon: the list is being made", e.logged("early 0 -1 the list is being made"), tail(e));
        e.catalogs = true, e.now += 16, eh.frame();
        const bool none = e.logged("early 2 0 nil");
        e.groups = true, e.now += 16, eh.frame();
        check("weapon: groups the game had not given yet are asked again", none && e.logged("early 2 17 nil"), tail(e));
        eh.close("shutdown");
    }
    {
        put(L"rows\\a.luau", R"(
local function say(...) local t = {...} for i = 1, select('#', ...) do t[i] = tostring(t[i]) end vise.log(table.concat(t, ' ')) end
local p, s = vise.gameui.pause, vise.gameui.settings
local a, b = p.row_add('One'), p.row_add('Two')
say('pause', p.row_remove(a), p.row_remove(a))
local tab, gone = s.section_add('Mine'), s.section_add('Gone')
local row
row = s.row_add(tab, 'Switch', 'bool', true, function(v) say('changed', v) if v then s.row_remove(row) end end)
local quiet = s.row_add(tab, 'Quiet')
s.row_add(gone, 'Under it', 0, false, function() end)
say('settings', s.section_remove(gone), s.section_remove(gone))
say('no tab', s.row_add(gone, 'x'))
say('slider', s.row_add(tab, 'x', 'slider'))
)");
        put(L"rowsoff\\a.luau", "local function say(what, ok, why) vise.log(what .. ' ' .. tostring(ok) .. ' ' .. tostring(why)) end\n"
            "say('off row', vise.gameui.pause.row_add('One'))\nsay('off page', vise.gameui.page('T', 'B', {'OK'}))\n");
        FakeGame og;
        og.uiOff = true;
        lu::Host oh(og);
        oh.loadAll(g_root + L"\\rowsoff");
        check("pause and pages: says so when ViceHook has them off", og.logged("off row false pause rows are off") && og.logged("off page false alert pages are off"), tail(og));
        put(L"rows\\b.luau", "local p, s = vise.gameui.pause, vise.gameui.settings\nfor i = 1, 9 do if p.row_remove(i) or s.section_remove(i) or s.row_remove(i) then vise.log('took theirs') end end\n");
        FakeGame g;
        lu::Host h(g);
        h.loadAll(g_root + L"\\rows");
        check("pause: rows in, one out, not twice", g.logged("pause true false no such row") && g.pauseList.size() == 1 && g.pauseList[0].label == "Two", tail(g));
        check("settings: a tab takes its rows with it", g.logged("settings true false no such section") && g.tabList.size() == 1 && g.settingList.size() == 2, tail(g));
        check("settings: refusals say why", g.logged("no tab false no such section") && g.logged("slider false a row is"), tail(g));
        check("rows: another script can't take them out", !g.logged("took theirs"), tail(g));
        if (g.settingList.size() == 2) {
            const FakeGame::Row sw = g.settingList[0], quiet = g.settingList[1];
            g.fires = {{sw.mod, sw.id}, {quiet.mod, quiet.id}, {sw.mod + 100, sw.id}};
            g.now += 16, h.frame();
            const bool off = g.count("changed false") == 1 && g.count("changed true") == 0;
            g.fires = {{sw.mod, sw.id}};
            g.now += 16, h.frame();
            check("settings: a pick turns the value and calls once", off && g.count("changed true") == 1, tail(g));
            check("settings: a row taken out in its own call", g.settingList.size() == 1 && g.settingList[0].label == "Quiet", tail(g));
        }
        h.close("shutdown");
        check("rows: gone when the script closes", g.pauseList.empty() && g.tabList.empty() && g.settingList.empty());
    }
    {
        put(L"pose\\a.luau", R"(
local function say(...) local t = {...} for i = 1, select('#', ...) do t[i] = tostring(t[i]) end vise.log(table.concat(t, ' ')) end
local me, pose = vise.native.call("PLAYER::PLAYER_PED_ID", "->h"), vise.anim.pose
say('there', pose.is_available())
say('set', pose.set(me, 'skel_head', {rot = {x = 0.5, y = 0.5, z = 0.5, w = 0.5}}))
say('half', pose.set(me, 'skel_head', {rot = {x = 0, y = 0, z = 1, w = 0}, pos = {x = 0.5}, scale = 2, weight = 0.5}))
say('many', pose.set_many(me, {skel_head = {pos = {z = 0.25}}, {bone = 'skel_r_forearm', scale = {x = 2}}}, {ttl = 100}))
say('bone', pose.set(me, 'nobone', {scale = 2}))
say('number', pose.set(me, 12, {scale = 2}))
say('nothing', pose.set(me, 'skel_head', {}))
say('far', pose.set(me, 'skel_head', {pos = {x = 2}}))
say('big', pose.set(me, 'skel_head', {scale = 5}))
say('nan', pose.set(me, 'skel_head', {pos = {x = 0/0}}))
say('zero', pose.set(me, 'skel_head', {rot = {x = 0, y = 0, z = 0, w = 0}}))
say('alone', pose.set(me, 'skel_head', {scale = 2, additive = false}))
say('mixed', pose.set_many(me, {skel_head = {scale = 2, weight = 1}, skel_r_forearm = {scale = 2, weight = 0.5}}))
say('empty', pose.set_many(me, {}))
say('ped', pose.set(5, 'skel_head', {scale = 2}))
)");
        FakeGame g;
        lu::Host h(g);
        h.loadAll(g_root + L"\\pose");
        const auto& b = g.boneCalls;
        auto about = [](float x, float y) { return std::fabs(x - y) < 0.01f; };
        check("pose: a turn as X, Y and Z degrees", g.logged("there true") && g.logged("set true") && b.size() == 4 && b[0].tag == 0x5226 && b[0].flags == VH_BONE_ROTATION, tail(g));
        check("pose: half the weight is half the turn, place and size", b.size() == 4 && about(b[1].rot[0], 0) && about(b[1].rot[1], 0) && about(b[1].rot[2], 90) &&
              about(b[1].pos[0], 0.25f) && about(b[1].scale[0], 1.5f) && about(b[1].scale[2], 1.5f) && b[1].flags == (VH_BONE_ROTATION | VH_BONE_TRANSFORM),
              b.size() == 4 ? std::to_string(b[1].rot[0]) + " " + std::to_string(b[1].rot[1]) + " " + std::to_string(b[1].rot[2]) : tail(g));
        const VhBonePose* head = nullptr; const VhBonePose* arm = nullptr;
        for (size_t i = 2; i < b.size(); i++) (b[i].tag == 0x5226 ? head : arm) = &b[i];
        check("pose: many in one call, and a new pose replaces the whole old one", g.logged("many true") && head && arm && arm->tag == 0xD3AB && about(arm->scale[0], 2) && about(arm->scale[1], 1) &&
              head->flags == (VH_BONE_ROTATION | VH_BONE_TRANSFORM) && about(head->rot[2], 0) && about(head->pos[2], 0.25f), tail(g));
        check("pose: refusals say why", g.logged("bone false bone_not_found") && g.logged("number false a bone by its number") && g.logged("nothing false a bone needs") &&
              g.logged("far false a pos is") && g.logged("big false a scale is") && g.logged("nan false a pos is") && g.logged("zero false a rot is") &&
              g.logged("alone false a pose goes on top") && g.logged("mixed false pose_option_conflict") && g.logged("empty false pose batch is empty") &&
              g.logged("ped false give the ped"), tail(g));
        // the degrees given, turned back the way ViceHook turns the bone (X, then Y, then Z about its own axes), are the quaternion
        {
            put(L"turn\\a.luau", "local me = vise.native.call('PLAYER::PLAYER_PED_ID', '->h')\nlocal function r(x, y, z, w) vise.anim.pose.set(me, 'skel_head', {rot = {x = x, y = y, z = z, w = w}}) end\n"
                                 "r(0.1, 0.2, 0.3, 0.9) r(-0.7, 0.1, 0.2, -0.3) r(0.5, 0.5, 0.5, 0.5) r(0, 0.70710678, 0, 0.70710678) r(0.2, -0.67, 0.2, 0.67) r(1, 0, 0, 0)\n");
            const float in[6][4] = {{0.1f, 0.2f, 0.3f, 0.9f}, {-0.7f, 0.1f, 0.2f, -0.3f}, {0.5f, 0.5f, 0.5f, 0.5f}, {0, 0.70710678f, 0, 0.70710678f}, {0.2f, -0.67f, 0.2f, 0.67f}, {1, 0, 0, 0}};
            FakeGame t;
            lu::Host th(t);
            th.loadAll(g_root + L"\\turn");
            std::string wrong = t.boneCalls.size() == 6 ? "" : "calls " + std::to_string(t.boneCalls.size()) + " " + tail(t);
            for (size_t i = 0; i < t.boneCalls.size() && i < 6; i++) {
                const float* e = t.boneCalls[i].rot;
                const double k = 3.14159265358979 / 360, cx = std::cos(e[0] * k), sx = std::sin(e[0] * k), cy = std::cos(e[1] * k), sy = std::sin(e[1] * k), cz = std::cos(e[2] * k), sz = std::sin(e[2] * k);
                const double q[4] = {sx * cy * cz + cx * sy * sz, cx * sy * cz - sx * cy * sz, cx * cy * sz + sx * sy * cz, cx * cy * cz - sx * sy * sz};  // qx * qy * qz
                double dot = 0, len = 0;
                for (int j = 0; j < 4; j++) dot += q[j] * in[i][j], len += static_cast<double>(in[i][j]) * in[i][j];
                if (std::fabs(std::fabs(dot) / std::sqrt(len) - 1) > 1e-5) wrong += std::to_string(i) + ": " + std::to_string(e[0]) + " " + std::to_string(e[1]) + " " + std::to_string(e[2]) + "; ";
            }
            check("pose: the degrees are the quaternion's turn", wrong.empty(), wrong);
            th.close("shutdown");
            check("pose: a script's bones go back when it closes", t.boneCalls.size() == 7 && t.boneCalls[6].flags == VH_BONE_CLEAR && t.boneCalls[6].tag == 0x5226);
        }
        g.now += 50, h.frame();
        const size_t before = g.boneCalls.size();
        g.now += 60, h.frame();
        check("pose: a ttl gives the bones back", before == 4 && g.boneCalls.size() == 6 && g.boneCalls[4].flags == VH_BONE_CLEAR && g.boneCalls[5].flags == VH_BONE_CLEAR);
        h.close("shutdown");
        check("pose: nothing is given back twice", g.boneCalls.size() == 6);

        put(L"clear\\a.luau", R"(
local me, pose = vise.native.call("PLAYER::PLAYER_PED_ID", "->h"), vise.anim.pose
pose.set_many(me, {skel_head = {scale = 2}, skel_r_forearm = {scale = 2}})
pose.clear(me, 'skel_head')
pose.clear(me, 'skel_head')
vise.log('cleared ' .. tostring(pose.clear(me)) .. ' ' .. tostring(pose.clear_all()))
pose.set(me, 'skel_head', {scale = 2})
)");
        FakeGame c;
        lu::Host ch(c);
        ch.loadAll(g_root + L"\\clear");
        check("pose: clear takes back this script's own, once", c.logged("cleared true true") && c.boneCalls.size() == 5 && c.boneCalls[2].tag == 0x5226 && c.boneCalls[2].flags == VH_BONE_CLEAR &&
              c.boneCalls[3].tag == 0xD3AB && c.boneCalls[3].flags == VH_BONE_CLEAR, tail(c));
        c.there = false;
        ch.close("shutdown");
        check("pose: a ped that is gone is left alone", c.boneCalls.size() == 5);

        put(L"nobones\\nobones.luau", R"(
local me = vise.native.call("PLAYER::PLAYER_PED_ID", "->h")
vise.log('bones ' .. tostring(vise.anim.pose.is_available()))
vise.log('set ' .. table.concat({tostring(vise.anim.pose.set(me, 'skel_head', {scale = 2}))}, ' '))
vise.log('why ' .. tostring(select(2, vise.anim.pose.set(me, 'skel_head', {scale = 2}))))
)");
        FakeGame nb;
        nb.bonesKnown = false;
        lu::Host bh(nb);
        bh.loadAll(g_root + L"\\nobones");
        check("pose: a game build without it says so", nb.logged("bones false") && nb.logged("set false") && nb.logged("why anim pose service unavailable"), tail(nb));
    }
    // vise.menu: pages in ViceMenu from JSON, and the player's clicks back
    {
        put(L"vmenu\\a.luau", R"(
local step, seen = 0, nil
local function item(id, label, value) return `\{"id":"{id}","label":"{label}","description":"d","type":"{if value == nil then "action" else "toggle"}"{if value == nil then "" else `,"value":{value}`}}` end
local function menu(id, title, ...) return `\{"id":"{id}","title":"{title}","description":"","items":[{table.concat({...}, ",")}]}` end
local function sync(...) return vise.menu.sync('{"menus":[' .. table.concat({...}, ",") .. ']}') end
vise.log('first poll ' .. tostring(vise.menu.poll_cmd()))
local on, label = false, 'Go on duty'
vise.log('sync ' .. tostring(sync(menu('duty', 'Duty', item('duty', label), item('hud', 'HUD', on)), menu('gone', 'Gone', item('x', 'X')))))
vise.on_tick(function()
    local raw = vise.menu.poll_cmd()
    if raw and raw ~= seen then vise.log('click ' .. raw) end
    seen = raw
end)
vise.exports.provide('step', function(what)
    if what == 'same' then return sync(menu('duty', 'Duty', item('duty', label), item('hud', 'HUD', true)), menu('gone', 'Gone', item('x', 'X'))) end
    if what == 'off' then return sync(menu('duty', 'Duty', item('duty', label), item('hud', 'HUD', false)), menu('gone', 'Gone', item('x', 'X'))) end
    if what == 'label' then return sync(menu('duty', 'Duty', item('duty', 'Go off duty'), item('hud', 'HUD', false)), menu('gone', 'Gone', item('x', 'X'))) end
    if what == 'swap' then return sync(menu('duty', 'Duty', item('hud', 'HUD', false), item('duty', 'Go off duty')), menu('gone', 'Gone', item('x', 'X'))) end
    if what == 'less' then return sync(menu('duty', 'On duty', item('duty', 'Go off duty'))) end
end)
)");
        put(L"vmenu\\b.luau", "local seen\nvise.on_tick(function() local r = vise.menu.poll_cmd() if r and r ~= seen then seen = r vise.log('b has ' .. r) end end)\n"
            "vise.log('b ' .. tostring(vise.menu.sync('{\"menus\":[{\"id\":\"duty\",\"title\":\"Other\",\"items\":[]}]}')))\n"
            "vise.events.on('go', function(w) vise.log('go ' .. w .. ' ' .. tostring(vise.exports.call('step', w))) end)\n");
        FakeGame g;
        lu::Host h(g);
        h.loadAll(g_root + L"\\vmenu");
        const std::string first = "Duty[Go on duty HUD=0]Gone[X]Other[]";
        check("vise.menu: each menu is a page with its lines and switches", g.logged("sync true") && g.logged("b true") && g.menuAll() == first, g.menuAll() + " " + tail(g));
        check("vise.menu: no click yet is nil", g.logged("first poll nil"), tail(g));
        const auto go = [&](const char* what) { h.event("go", "\"" + std::string(what) + "\""), g.now += 16, h.frame(); };
        g.menuUse(0, 1), g.now += 16, h.frame();
        check("vise.menu: a switch gives its new value", g.logged("\"seq\":1,\"menu_id\":\"duty\",\"item_id\":\"hud\",\"type\":\"toggle\",\"value\":true}"), tail(g));
        g.menuUse(0, 0), g.now += 16, h.frame(), g.now += 16, h.frame();
        check("vise.menu: a line to press gives false, and the text stays until the next click",
              g.logged("\"seq\":2,\"menu_id\":\"duty\",\"item_id\":\"duty\",\"type\":\"action\",\"value\":false}") && last(g).find("\"seq\":2") != std::string::npos, tail(g));
        check("vise.menu: a script hears its own clicks only, also with the same menu id", !g.logged("b has"), tail(g));
        go("same");
        check("vise.menu: a sync that changes nothing touches nothing", g.logged("go same true") && !g.menuCleared && !g.menuSets, tail(g));
        go("off");
        check("vise.menu: a value the script changes is set in place", g.menuSets == 1 && !g.menuCleared && g.menuAll() == first, g.menuAll());
        g.menuUse(0, 1), go("label");  // the events come before the clicks in a frame, so the script answers without having read it
        check("vise.menu: a new label fills the same page again", g.menuCleared == 1 && g.menuPages[0].id == 1 && g.menuPages[0].items[0].first == "Go off duty", g.menuAll());
        check("vise.menu: and a switch in it keeps what the player just did", g.menuPages[0].items[1] == std::make_pair(std::string("HUD"), 1), g.menuAll());
        g.menuUse(0, 0), go("swap");
        check("vise.menu: a click is for the item that was there, also when the script moves it in the same frame",
              g.menuPages[0].items[0].first == "HUD" && last(g).find("\"item_id\":\"duty\"") != std::string::npos, g.menuAll() + " " + tail(g));
        go("less");
        check("vise.menu: a menu that is gone or has a new title goes, the other script's stays", g.menuAll() == "Other[]On duty[Go off duty]", g.menuAll());
        g.menuUsed.push_back({1, 0, 0}), g.menuUsed.push_back({g.menuPages[1].id, 7, 0});
        const size_t logs = g.logs.size();
        g.now += 16, h.frame();
        check("vise.menu: a click on a page or line that is gone is nobody's", g.logs.size() == logs, tail(g));
        put(L"vmenu\\a.luau", "vise.log('edited')\n");
        g.now += 1100, h.frame();
        check("vise.menu: an edited script's pages go", g.logged("edited") && g.menuAll() == "Other[]", g.menuAll());
        h.close();
        check("vise.menu: a closed host leaves no page", g.menuPages.empty(), g.menuAll());

        put(L"vmenubad\\a.luau", R"(
local function try(what, menus) local ok, why = vise.menu.sync(menus) vise.log(what .. ' ' .. tostring(ok) .. ' ' .. tostring(why)) end
local function one(items) return '{"menus":[{"id":"m","title":"M","items":[' .. items .. ']}]}' end
try('good', one('{"id":"a b!","label":"  Long ' .. string.rep('x', 74) .. '\u{e9} ","type":"action"}'))
try('text', 'not json')
try('list', '{"menu":[]}')
try('title', '{"menus":[{"id":"m","title":" "}]}')
try('twice', '{"menus":[{"id":"m","title":"M"},{"id":"m!","title":"N"}]}')
try('label', one('{"id":"a","type":"action"}'))
try('kind', one('{"id":"a","label":"A","type":"slider"}'))
try('items', one('{"id":"a","label":"A","type":"action"},{"id":"a","label":"B","type":"action"}'))
try('again', one('{"id":"a","label":"A","type":"slider"}'))
try('again', one('{"id":"a","label":"A","type":"slider"}'))
)");
        FakeGame bg;
        lu::Host bh(bg);
        bh.loadAll(g_root + L"\\vmenubad");
        check("vise.menu: an id and a label are cleaned as VISE does it, not inside a character", bg.logged("good true") && bg.menuAll() == "M[Long " + std::string(74, 'x') + "]", bg.menuAll());
        check("vise.menu: what it can't take is refused with why, and the pages stay",
              bg.logged("text false that isn't JSON") && bg.logged("list false it needs a list named menus") && bg.logged("title false each menu needs an id and a title") &&
                  bg.logged("twice false two menus have the same id") && bg.logged("label false each item needs an id and a label") &&
                  bg.logged("kind false an item's type is toggle or action") && bg.logged("items false two items of a menu have the same id") && bg.menuPages.size() == 1, tail(bg));
        int told = 0;
        for (auto& l : bg.logs) told += l.find("vise.menu.sync: an item's type") != std::string::npos;
        check("vise.menu: the log has a reason once, not each time", told == 2, std::to_string(told));
        put(L"vmenulimit\\a.luau", R"(
local function try(what, menus) local ok, why = vise.menu.sync(menus) vise.log(what .. ' ' .. tostring(ok) .. ' ' .. tostring(why)) end
local function many(n, text) local t = {} for i = 1, n do t[i] = (string.gsub(text, '#', tostring(i))) end return '[' .. table.concat(t, ',') .. ']' end
local menu, item = '{"id":"m#","title":"M#"}', '{"id":"i#","label":"I#","type":"action"}'
local function items(list) return '{"menus":[{"id":"m","title":"M","items":' .. list .. '}]}' end
try('501 items', items(many(501, item)))
try('500 items', items(many(500, item)))
try('65 menus', '{"menus":' .. many(65, menu) .. '}')
try('64 menus', '{"menus":' .. many(64, menu) .. '}')
try('a menu null', '{"menus":[{"id":"p","title":"P"},null,{"id":"q","title":"Q"}]}')
try('menus by name', '{"menus":{"p":{"id":"p","title":"P"}}}')
try('an item null', items('[{"id":"a","label":"A","type":"action"},null,{"id":"b","label":"B","type":"action"}]'))
try('too long', '{"menus":[' .. string.rep(' ', 256 * 1024 - 11) .. ']}')
)");
        FakeGame lg;
        lu::Host lh(lg);
        lh.loadAll(g_root + L"\\vmenulimit");
        check("vise.menu: 64 menus and 500 items are the most", lg.logged("501 items false a menu has at most 500 items") && lg.logged("500 items true") &&
              lg.logged("65 menus false a script has at most 64 menus") && lg.logged("64 menus true"), tail(lg));
        check("vise.menu: a list with a null in it or with names is refused, not cut off there", lg.logged("a menu null false") && lg.logged("menus by name false") &&
              lg.logged("an item null false") && lg.menuPages.size() == 64, std::to_string(lg.menuPages.size()) + " pages, " + tail(lg));
        check("vise.menu: more than 256 KiB is refused", lg.logged("too long false over 256 KiB"), tail(lg));
        FakeGame old;
        old.menuOld = true;
        lu::Host oh(old);
        oh.loadAll(g_root + L"\\vmenubad");
        check("vise.menu: says so under an older ViceHook", old.logged("good false needs a newer ViceHook"), tail(old));
    }
    // A script that puts things in and then errors at its top level: nothing of it stays, at the first load and after an edit
    {
        const std::string all = "local ui, me = vise.gameui, vise.native.call('PLAYER::PLAYER_PED_ID', '->h')\nlocal tab = ui.settings.section_add('Mine')\n"
            "vise.log('in ' .. tostring(ui.page('T', 'B', {'OK'}) and ui.pause.row_add('One') and tab and ui.settings.row_add(tab, 'Switch') and "
            "vise.shop.add_item(2000, {category = 60}) and vise.anim.pose.set(me, 'skel_head', {scale = 2})))\n";
        const auto inside = [](FakeGame& g) {  // pages, pause rows, tabs, rows in them, shop items, poses
            return std::to_string(g.pages.size()) + std::to_string(g.pauseList.size()) + std::to_string(g.tabList.size()) + std::to_string(g.settingList.size()) +
                   std::to_string(g.counter.size() / 2 - 1) + std::to_string(g.boneCalls.empty() || g.boneCalls.back().flags == VH_BONE_CLEAR ? 0 : 1);
        };
        put(L"half\\a.luau", all + "error('half way')\n");
        FakeGame g;
        lu::Host h(g);
        h.loadAll(g_root + L"\\half");
        check("a script that errors at load leaves nothing in the game", g.logged("in true") && g.logged("half way") && g.boneCalls.size() == 2 && inside(g) == "000000", inside(g) + " " + tail(g));
        put(L"half\\a.luau", all);
        g.now += 1100, h.frame();
        const std::string good = inside(g);
        put(L"half\\a.luau", all + "error('half way again')\n");
        g.now += 1100, h.frame();
        check("a script edited into one that errors at load leaves nothing in the game", good == "111111" && g.logged("half way again") && g.count("in true") == 3 && inside(g) == "000000",
              good + " " + inside(g) + " " + tail(g));
    }
    // A script at its memory cap: what the host makes in its state fails too, and that turns the script off. Outside a
    // protected call it would end the game.
    {
        const std::pair<const char*, const char*> cases[] = {
            {"event", "vise.events.on('t.go', function() end)"},
            {"tick handler", "local held, n = table.create(9999), 0\nvise.events.on('t.go', function()\n"
                             "  repeat local ok, co = pcall(coroutine.create, print) n += 1 held[n] = co until not ok or n == 9999\nend)\n"
                             "vise.on_tick(function() end)"},  // takes the last places a thread fits in
            // the reason and the value are big, as a small one can fit in memory the script already has
            {"reason in vise.on_unload", "vise.on_unload(function() end)"},
            {"vise.hot.keep", "vise.hot.keep(function() return {string.rep('x', 50000)} end)"}};
        int n = 0;
        for (auto& [what, code] : cases) {
            const std::wstring dir = L"full" + std::to_wstring(n);
            put(dir + L"\\full.luau", std::string(code) + "\n");
            FakeGame fg;
            lu::Host fh(fg);
            fh.loadAll(g_root + L"\\" + dir);
            const bool on = fh.scripts().size() == 1 && fh.scripts()[0]->on;
            if (on) fh.scripts()[0]->mem = size_t{1} << 30;  // every new allocation fails from here
            std::string why;
            if (n < 2) {
                fh.event("t.go", n ? "{}" : ("{\"a\":\"" + std::string(5000, 'x') + "\"}").c_str()), fg.now += 16, fh.frame();
                why = on && !fh.scripts()[0]->on ? fh.scripts()[0]->error : "still on";
            } else {
                fg.logs.clear();
                fh.close(n == 2 ? std::string(5000, 'r').c_str() : "reload");
                why = last(fg);
                if (n == 3) {  // nothing was kept, so the next load takes nil
                    put(dir + L"\\full.luau", "vise.log('took ' .. tostring(vise.hot.take()))\n");
                    fh.loadAll(g_root + L"\\" + dir);
                    why = fg.logged("took nil") ? "not enough memory" : fg.logged("took table") ? "the value was kept" : last(fg);
                }
            }
            check((std::string("full: a script with no memory left does no harm, for a ") + what).c_str(),
                  on && why.find("not enough memory") != std::string::npos, why);
            n++;
        }
    }

    std::wstring cmd = L"cmd /c rmdir /s /q \"" + g_root + L"\"";
    STARTUPINFOW si{sizeof(si)};
    PROCESS_INFORMATION pi;
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 10000);
        CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
    }
    printf("%s: %d passed, %d failed\n", g_fail ? "FAIL" : "PASS", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
