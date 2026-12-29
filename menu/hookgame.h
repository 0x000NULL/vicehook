// What a Lua mod reaches of the game through ViceHook's exports alone (menu/luahost.h's Game). ViceMenu's MenuGame
// builds on it with what only the menu has; ViceLua.asi (lua/vicelua.cpp) runs mods with it as it is.
#pragma once
#include <windows.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "../sdk/inc/natives.h"
#include "../src/minijson.h"
#include "../src/redact.h"
#include "hash64.h"
#include "luahost.h"
#include "spawnlist.h"
#include "storylist.h"
#include "whosehook.h"

// An export newer than ViceHook 0.10.0, from the ViceHook.dll this module bound to, or null. Imported, one a
// ViceHook.dll lacks would turn the whole module off (DllMain).
template <class F>
F* hookProc(const char* name) {
    HMODULE host = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&scriptRegister), &host);
    return host ? reinterpret_cast<F*>(GetProcAddress(host, name)) : nullptr;
}

// The path of the ViceHook.dll this module bound to when it's another project's, else "". To show, not to open: the
// user's folder in it is %USERPROFILE%.
inline std::string otherHookPath() {
    static const std::string path = [] {
        HMODULE host = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&scriptRegister), &host);
        if (!host || ourHook(host, getHookVersion())) return std::string();
        std::wstring file(32768, L'\0');
        file.resize(GetModuleFileNameW(host, file.data(), static_cast<DWORD>(file.size())));
        std::string out(WideCharToMultiByte(CP_UTF8, 0, file.data(), static_cast<int>(file.size()), nullptr, 0, nullptr, nullptr), 0);
        WideCharToMultiByte(CP_UTF8, 0, file.data(), static_cast<int>(file.size()), out.data(), static_cast<int>(out.size()), nullptr, nullptr);
        return out.empty() ? std::string("ViceHook.dll") : redact(out);
    }();
    return path;
}

// The size of the game's window: this process's biggest visible top-level window (the layer's), ViceHook's overlay and a
// console left out.
inline bool gameWindowSize(int* w, int* h) {
    struct Best { HWND hwnd = nullptr; long area = 0; } best;
    EnumWindows([](HWND hw, LPARAM p) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(hw, &pid);
        RECT r;
        if (pid != GetCurrentProcessId() || !IsWindowVisible(hw) || GetWindow(hw, GW_OWNER) || !GetClientRect(hw, &r))
            return TRUE;
        char cls[64] = "";
        GetClassNameA(hw, cls, sizeof(cls));
        if (!strcmp(cls, "ConsoleWindowClass") || !strcmp(cls, "ViceHookOverlay")) return TRUE;
        auto& b = *reinterpret_cast<Best*>(p);
        if (r.right * r.bottom > b.area) b.area = r.right * r.bottom, b.hwnd = hw;
        return TRUE;
    }, reinterpret_cast<LPARAM>(&best));
    RECT r;
    if (!best.hwnd || !GetClientRect(best.hwnd, &r)) return false;
    return *w = r.right, *h = r.bottom, true;
}

// Why ViceHook leaves the Lua mod in scripts\FOLDER out (safe mode, the culprit search), or "" when it may run.
inline std::string modAsideWhy(const std::string& folder) {
    static auto ask = hookProc<decltype(::getModAside)>("getModAside");
    char why[256] = "";
    return ask && ask(("scripts\\" + folder).c_str(), why, sizeof(why)) ? why : "";
}

// True when this ViceHook has the export NAME and says it can't work in this game (getHookFeature, itself since 0.12.0)
inline bool hookFeatureOff(const char* name) {
    static auto fn = hookProc<decltype(::getHookFeature)>("getHookFeature");
    return fn && fn(name) == 0;
}

// B12: the picks of pause rows. The game calls a row's function on its UI thread: it only queues {mod number, row id} (menu/luahost.h
// PauseFires), and the host calls Lua on its own tick.
inline lh::PauseFires& pauseFires() {
    static lh::PauseFires q;
    return q;
}
inline void pauseRowPicked(int id, void* ctx) { pauseFires().push(static_cast<int>(reinterpret_cast<intptr_t>(ctx)), id); }
inline lh::PauseFires& settingsFires() {  // the same for rows on Settings tabs
    static lh::PauseFires q;
    return q;
}
inline void settingsRowPicked(int id, void* ctx) { settingsFires().push(static_cast<int>(reinterpret_cast<intptr_t>(ctx)), id); }

inline std::vector<lh::MenuClick>& menuClicked() {  // clicks on the scripts' pages in ViceMenu. Script thread, as the menu calls it there
    static std::vector<lh::MenuClick> q;
    return q;
}
inline void menuItemClicked(int page, int item, int value, void*) { menuClicked().push_back({page, item, value}); }

// B73: the add-on models of KIND the game has now, as ViceHook's catalogGet("addon-vehicle") gives the cars; none under a
// ViceHook.dll that doesn't know the kind. Asked again after a second at the earliest. A model stays good for the whole run,
// also when its mod's car or ped is gone. A ped whose name ViceHook doesn't know has its key as its name ("0x" and 16 digits),
// until the name is known. Script thread.
inline std::vector<const SpawnModel*> addonModels(lh::ModelKind kind) {
    static struct List {
        const char* catalog;
        std::deque<std::string> names;
        std::deque<SpawnModel> known;
        std::vector<const SpawnModel*> now;
        ULONGLONG at = 0;
    } lists[] = {{"addon-vehicle"}, {"addon-ped"}};  // by lh::ModelKind
    static_assert(lh::VEHICLE == 0 && lh::PED == 1);
    if (static_cast<size_t>(kind) >= std::size(lists)) return {};
    auto& [catalog, names, known, now, at] = lists[kind];
    static auto fn = hookProc<decltype(::catalogGet)>("catalogGet");
    if (!fn || (at && GetTickCount64() - at < 1000)) return now;
    at = GetTickCount64();
    const int n = fn(catalog, nullptr, 0);
    std::string text(n > 0 ? n + 1 : 1, '\0');
    minijson::Json list;
    if (n > 0 && fn(catalog, text.data(), n + 1) != n) return now;  // it changed in between: next time
    if (n > 0 && !minijson::Parser(text.data(), n).value(list)) return now;
    now.clear();
    for (const minijson::Json& model : list.arr) {
        const uint64_t key = strtoull(model["key"].str.c_str(), nullptr, 16);
        std::string name = model["id"].str;
        if (name.empty()) {
            char hex[24];
            snprintf(hex, sizeof(hex), "0x%016llX", static_cast<unsigned long long>(key));
            name = hex;
        }
        std::string shown = model["name"].str;
        if (shown.empty()) shown = name;
        auto it = std::find_if(known.begin(), known.end(), [&](const SpawnModel& m) { return m.key == key && name == m.name && shown == m.label(); });
        if (it == known.end()) {
            names.push_back(name);
            known.push_back({names.back().c_str(), key});
            if (shown != name) names.push_back(shown), known.back().shown = names.back().c_str();
            it = known.end() - 1;
        }
        now.push_back(&*it);
    }
    return now;
}

struct HookGame : lh::Game {
    explicit HookGame(const char* who) : who_(who) {}

    // Every model of the spawn lists (menu/spawnlist.h) and the add-on models, with the kind it spawns as.
    template <typename F> static void eachModel(F f) {
        auto shelf = [&](const SpawnShelf& s, lh::ModelKind kind) {
            for (int g = 0; g < s.count; g++)
                for (int i = 0; i < s.groups[g].count; i++) f(s.groups[g].models[i], kind);
        };
        shelf(kVehicles, lh::VEHICLE);
        shelf(kPeds, lh::PED);
        for (auto& s : kProps) shelf(s, lh::OBJECT);
        for (lh::ModelKind kind : {lh::VEHICLE, lh::PED})
            for (const SpawnModel* m : addonModels(kind)) f(*m, kind);
    }

    bool native(uint64_t id, const uint64_t* cells, int n, uint64_t* ret, std::string* why) override {
        if (!nativeExists(id)) return *why = "not in this game", false;
        nativeInit(id);
        for (int i = 0; i < n; i++) nativePush64(cells[i]);
        memcpy(ret, nativeCall(), 4 * sizeof(uint64_t));
        return true;
    }
    void notify(const std::string& t) override {
        showNotification(t.c_str());
        log(t);
    }
    void log(const std::string& t) override { logLine((who_ + ": " + t).c_str()); }
    bool spawn(lh::ModelKind k, uint64_t model, Vector3 at, float h, Entity* out) override {
        return (k == lh::VEHICLE ? spawnVehicle(model, at, h, out) : k == lh::PED ? spawnPed(model, at, h, out)
                                                                                   : spawnObject(model, at, out)) != FALSE;
    }
    bool modelInfo(uint64_t key, std::string* name, lh::ModelKind* kind) override {
        bool found = false;
        eachModel([&](const SpawnModel& m, lh::ModelKind k) {
            if (!found && m.key == key) found = true, *name = m.name, *kind = k;
        });
        return found;
    }
    bool findModel(const std::string& name, uint64_t* key, lh::ModelKind* kind) override {
        bool found = false;
        eachModel([&](const SpawnModel& m, lh::ModelKind k) {
            if (!found && name == m.name) found = true, *key = m.key, *kind = k;
        });
        if (found) return true;
        // an add-on ped whose name ViceHook doesn't know: the game's key for a name comes from the name alone
        const uint64_t typed = vm::typedModelKey(name);
        for (const SpawnModel* m : addonModels(lh::PED))
            if (m->key == typed) return *key = typed, *kind = lh::PED, true;
        return false;
    }
    static std::vector<lh::ListedModel> listed(const SpawnShelf& s, lh::ModelKind kind) {
        std::vector<lh::ListedModel> v;
        for (int g = 0; g < s.count; g++)
            for (int i = 0; i < s.groups[g].count; i++) v.push_back({s.groups[g].models[i].name, s.groups[g].models[i].key, false});
        for (const SpawnModel* m : addonModels(kind)) v.push_back({m->name, m->key, true, m->label()});
        return v;
    }
    std::vector<lh::VehicleModel> vehicles() override { return listed(kVehicles, lh::VEHICLE); }
    std::vector<lh::ListedModel> peds() override { return listed(kPeds, lh::PED); }
    bool changeModel(uint64_t) override { return false; }  // ViceMenu's Change model only
    bool backToOwn() override { return false; }
    // Every part the vehicle has, read from the game (getVehicleParts).
    std::vector<uint32_t> parts(Entity v, bool* full) override {
        std::vector<uint32_t> ids(512);
        int n = v.valid() ? getVehicleParts(v, ids.data(), static_cast<int>(ids.size())) : -1;
        if (n > static_cast<int>(ids.size())) ids.resize(n), n = getVehicleParts(v, ids.data(), n);
        if (n >= 0 && n <= static_cast<int>(ids.size())) return *full = true, ids.resize(n), ids;
        *full = false;
        return {};
    }
    bool addPart(Entity v, uint32_t id) override { return v.valid() && addVehiclePart(v, id); }
    bool removePart(Entity v, uint32_t id) override {
        if (!v.valid() || !id) return false;
        if (!removeVehiclePart(v, id)) _UNNAMED::_0xBAF45734DD937C4E(v, static_cast<int>(id));
        return true;
    }
    // When the game process started: one value per run of the game.
    uint64_t session() override {
        FILETIME made, ended, kernel, user;
        if (!GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user)) return GetCurrentProcessId();
        return (static_cast<uint64_t>(made.dwHighDateTime) << 32 | made.dwLowDateTime) ^ GetCurrentProcessId();
    }
    uint64_t ticks() override { return GetTickCount64(); }
    uint32_t version() override { return getHookVersion(); }
    std::string otherHook() override { return otherHookPath(); }
    // vh.draw. Line, polygon and fonts are ViceHook 0.11.0's: under an older ViceHook.dll they draw nothing.
    void drawRect(float x, float y, float w, float h, uint32_t rgba) override { ::drawRect(x, y, w, h, rgba); }
    void drawLine(float x1, float y1, float x2, float y2, float width, uint32_t rgba) override {
        static auto fn = hookProc<decltype(::drawLine)>("drawLine");
        if (fn) fn(x1, y1, x2, y2, width, rgba);
    }
    void drawPoly(const float* xy, int n, uint32_t rgba) override {
        static auto fn = hookProc<decltype(::drawPoly)>("drawPoly");
        if (fn) fn(xy, n, rgba);
    }
    void drawText(const std::string& s, float x, float y, float size, uint32_t rgba, int align, int font) override {
        static auto fn = hookProc<decltype(::drawTextFont)>("drawTextFont");
        if (font == 0) ::drawText(s.c_str(), x, y, size, rgba, align);
        else if (fn) fn(s.c_str(), x, y, size, rgba, align, font);
    }
    void drawImage(int id, float x, float y, float w, float h, float opacity) override {
        ::drawImage(id, x, y, w, h, opacity);
    }
    float textWidth(const std::string& s, float size) override { return getTextWidth(s.c_str(), size); }
    float textWidthFont(const std::string& s, float size, int font) override {
        static auto fn = hookProc<decltype(::getTextWidthFont)>("getTextWidthFont");
        return font && fn ? fn(s.c_str(), size, font) : getTextWidth(s.c_str(), size);
    }
    float textHeight(const std::string& s, float size, int font) override {
        static auto fn = hookProc<decltype(::getTextHeight)>("getTextHeight");
        return fn ? fn(s.c_str(), size, font) : -1;
    }
    static std::string utf8(const std::wstring& w) {
        std::string u(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr), '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, u.data(), static_cast<int>(u.size()), nullptr, nullptr);
        return u;
    }
    int texture(const std::wstring& path) override {
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return -1;  // createTexture logs a missing file
        return createTexture(utf8(path).c_str());
    }
    int gameTexture(const std::string& name) override { return createTexture(name.c_str()); }
    bool pad(VhPad* out) override { return getPadState(out) != FALSE; }
    // The cursor over the game's window, while it is in front.
    bool mouse(float* x, float* y, bool* inside, int* buttons) override {
        VhMouse m{};
        m.size = sizeof(m);
        if (!getMouseState(&m)) return false;  // its buttons count clicks kept from the game too
        *x = m.x, *y = m.y, *inside = m.inside != FALSE, *buttons = static_cast<int>(m.buttons);
        return true;
    }
    void block(uint32_t what, int vk) override { what ? blockGameInput(what) : blockGameKey(vk); }
    int blockPad(const std::string& owner, uint32_t mask) override {
        static auto fn = hookProc<decltype(::holdGamePad)>("holdGamePad");
        static const HMODULE self = [] {  // the host's own plugin: ViceHook lets go when it unloads
            HMODULE m = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&hookProc<decltype(::holdGamePad)>), &m);
            return m;
        }();
        return fn ? (fn(self, owner.c_str(), mask) != FALSE) : -2;
    }
    int markerAdd(Vector3 p, uint32_t s) override { return mapMarkerAdd(p, s); }
    int markerAddFor(Entity e, uint32_t s) override { return mapMarkerAddForEntity(e, s); }
    bool markerMove(int id, Vector3 p) override { return mapMarkerMove(id, p) != FALSE; }
    bool markerRemove(int id) override { return mapMarkerRemove(id) != FALSE; }
    bool markerName(int id, uint32_t label) override { return mapMarkerName(id, label) != FALSE; }
    bool markerSprite(int id, uint32_t s) override { return mapMarkerSprite(id, s) != FALSE; }
    bool markerColour(int id, uint32_t c) override { return mapMarkerColour(id, c) != FALSE; }
    bool markerScale(int id, float s) override { return mapMarkerScale(id, s) != FALSE; }
    bool markerInfo(int id, VhMarkerInfo* out) override { return mapMarkerInfo(id, out) != FALSE; }
    int routeAdd(Vector3 p, uint32_t c) override {
        static auto fn = hookProc<decltype(::mapRouteAdd)>("mapRouteAdd");
        return fn ? fn(p, c) : 0;
    }
    int routeAddFor(Entity e, uint32_t c) override {
        static auto fn = hookProc<decltype(::mapRouteAddForEntity)>("mapRouteAddForEntity");
        return fn ? fn(e, c) : 0;
    }
    int routeAddForMarker(int marker, uint32_t c) override {
        static auto fn = hookProc<decltype(::mapRouteAddForMarker)>("mapRouteAddForMarker");
        return fn ? fn(marker, c) : 0;
    }
    bool routeInfo(int id, VhRouteInfo* out) override {
        static auto fn = hookProc<decltype(::mapRouteInfo)>("mapRouteInfo");
        return fn && fn(id, out) != FALSE;
    }
    bool routeRemove(int id) override {
        static auto fn = hookProc<decltype(::mapRouteRemove)>("mapRouteRemove");
        return fn && fn(id) != FALSE;
    }
    bool phoneAdd(uint32_t id, uint64_t icon) override { return phoneAppAdd(id, icon) != FALSE; }
    bool phoneRemove(uint32_t id) override { return phoneAppRemove(id) != FALSE; }
    int phoneShown(uint32_t id) override { return phoneAppShown(id); }
    int phoneBadge(uint32_t id, bool on) override {
        static auto fn = hookProc<decltype(::phoneAppBadge)>("phoneAppBadge");
        return fn ? fn(id, on) != FALSE : -1;
    }
    bool flowState(VhFlow* f) override { return getFlowState(f) != FALSE; }
    int flowActive(std::vector<uint32_t>* ids) override {
        ids->resize(512);
        const int n = getFlowActiveNodes(ids->data(), 512);
        ids->resize(static_cast<size_t>(std::clamp(n, 0, 512)));
        return n;
    }
    int flowRun(const std::string& line, std::string* out) override {
        std::string buf(8192, '\0');
        const int ok = ::flowRun(line.c_str(), buf.data(), static_cast<int>(buf.size()));
        buf.resize(strlen(buf.c_str()));
        *out = buf;
        return ok;
    }
    uint32_t holdSaves(uint32_t ms) override { return holdGameSaves(ms); }
    int autosaveRunning() override { return ::autosaveRunning(); }
    bool giveWeapon(Entity ped, uint32_t key) override { return ::giveWeapon(ped, key) != FALSE; }
    int wheelItemAdd(uint32_t key) override {
        static auto fn = hookProc<decltype(::wheelItemAdd)>("wheelItemAdd");
        return fn ? (fn(key) != FALSE) : -2;
    }
    int wheelItemRemove(uint32_t key) override {
        static auto fn = hookProc<decltype(::wheelItemRemove)>("wheelItemRemove");
        return fn ? (fn(key) != FALSE) : -2;
    }
    int wheelItemHas(uint32_t key) override {
        static auto fn = hookProc<decltype(::wheelItemHas)>("wheelItemHas");
        return fn ? (fn(key) != FALSE) : -2;
    }
    int pedWorn(Entity ped, std::vector<std::pair<uint32_t, uint32_t>>* out) override {
        static auto fn = hookProc<decltype(::pedWorn)>("pedWorn");
        if (!fn) return -2;
        std::vector<VhWornPiece> v(512);
        const int n = fn(ped, v.data(), static_cast<int>(v.size()));
        if (n < 0) return -1;
        for (int i = 0; i < n && i < static_cast<int>(v.size()); i++) out->push_back({v[i].item, v[i].category});
        return n;
    }
    int pedWornKeys(Entity ped, std::vector<WornKey>* out) override {
        static auto fn = hookProc<decltype(::pedWornKeys)>("pedWornKeys");
        if (!fn) return -2;
        const int n = fn(ped, nullptr, 0);
        if (n < 0) return -1;
        std::vector<VhWornKey> v(static_cast<size_t>(n));
        if (n && fn(ped, v.data(), n) < 0) return -1;
        for (const VhWornKey& k : v)
            out->push_back({k.item, k.category, k.hasKey ? std::string(reinterpret_cast<const char*>(k.key), 12) : std::string()});
        return n;
    }
    int pedWornEquip(Entity ped, const std::string& key) override {
        static auto fn = hookProc<decltype(::pedWornEquip)>("pedWornEquip");
        if (!fn) return -2;
        return key.size() == 12 && fn(ped, reinterpret_cast<const uint8_t*>(key.data())) != FALSE;
    }
    int pedWornRemove(Entity ped, uint32_t item) override {
        static auto fn = hookProc<decltype(::pedWornRemove)>("pedWornRemove");
        return fn ? (fn(ped, item) != FALSE) : -2;
    }
    int pedWornRemoveCategories(Entity ped, const std::vector<uint32_t>& cats) override {
        static auto fn = hookProc<decltype(::pedWornRemoveCategories)>("pedWornRemoveCategories");
        return fn ? (fn(ped, cats.data(), static_cast<int>(cats.size())) != FALSE) : -2;
    }
    int pedBody(Entity ped, std::vector<std::pair<uint32_t, float>>* out) override {
        static auto fn = hookProc<decltype(::pedBody)>("pedBody");
        if (!fn) return -2;
        const int n = fn(ped, nullptr, 0);
        if (n < 0) return -1;
        std::vector<VhBodyControl> v(static_cast<size_t>(n));
        if (n && fn(ped, v.data(), n) < 0) return -1;
        for (const VhBodyControl& c : v) out->push_back({c.id, c.value});
        return n;
    }
    int pedBodySet(Entity ped, uint32_t id, float value) override {
        static auto fn = hookProc<decltype(::pedBodySet)>("pedBodySet");
        return fn ? (fn(ped, id, value) != FALSE) : -2;
    }
    bool memRead(uint64_t at, void* out, size_t n) override {
        static auto fn = hookProc<decltype(::memRead)>("memRead");
        return fn && fn(reinterpret_cast<const void*>(at), out, n) != FALSE;
    }
    uint64_t gameBase() override { return reinterpret_cast<uint64_t>(getGameBase()); }
    int soundPlay(const std::wstring& path, float v, bool loop, const Vector3* at, float range, std::string* why) override {
        const int id = at ? audioPlayAt(path.c_str(), *at, range, v, loop) : audioPlay(path.c_str(), v, loop);
        if (!id) {
            char b[256];
            audioError(b, sizeof(b));
            *why = b;
        }
        return id;
    }
    bool soundStop(int id) override { return audioStop(id) != FALSE; }
    bool soundVolume(int id, float v) override { return audioVolume(id, v) != FALSE; }
    int soundPlaying(int id) override { return audioPlaying(id); }
    int hudShow(int kind, const std::string& title, const std::string& text, float s) override {
        switch (kind) {
        case 0: return hudObjective(text.c_str(), static_cast<int>(s * 1000)) ? 1 : 0;
        case 7: return ::hudHint(title.empty() ? nullptr : title.c_str(), text.c_str(), s);
        case 100: return static_cast<int>(::hudSubtitle(text.c_str(), static_cast<int>(s * 1000)));
        case 200: return ::hudPrompt(text.c_str());
        default: return hudNotice(kind, text.c_str(), s);
        }
    }
    void hudClear(int kind, int id) override {
        if (kind == 0) hudObjectiveClear();
        else if (kind == 7) hudHintClear(id);
        else if (kind == 100) hudSubtitleClear(static_cast<uint32_t>(id));
        else if (kind == 200) hudPromptDelete(id);
        else hudNoticeClear(kind, id);
    }
    bool hudPromptPressed(int id) override { return ::hudPromptPressed(id) != FALSE; }
    std::string hudObjectiveText() override {
        char b[300] = "";
        hudObjectiveGet(b, sizeof(b));
        return b;
    }
    int emit(const std::string& name, const std::string& json) override {
        static auto fn = hookProc<decltype(::eventEmit)>("eventEmit");
        return fn ? fn(name.c_str(), json.c_str()) != FALSE : -1;
    }
    bool soundMove(int id, Vector3 at) override {
        static auto fn = hookProc<decltype(::audioMove)>("audioMove");
        return fn && fn(id, at) != FALSE;
    }
    int padKind() override {
        static auto fn = hookProc<decltype(::getPadKind)>("getPadKind");
        return fn ? fn() : 0;
    }
    int font(const std::string& what, int weight, bool italic) override {
        static auto fn = hookProc<decltype(::createFont)>("createFont");
        return fn ? fn(what.c_str(), weight, italic) : -1;
    }
    int pixels(int texture, const uint32_t* bgra, int w, int h) override {
        static auto make = hookProc<decltype(::createTextureFromPixels)>("createTextureFromPixels");
        static auto set = hookProc<decltype(::setTexturePixels)>("setTexturePixels");
        if (texture < 0) return make ? make(bgra, w, h) : -1;
        return set && set(texture, bgra, w, h) ? texture : -1;
    }
    int pictureLoad(const std::wstring& path, const std::string& name, uint64_t* key) override {
        static auto fn = hookProc<decltype(::uiPictureLoad)>("uiPictureLoad");
        return fn ? (*key = fn(utf8(path).c_str(), name.c_str())) != 0 : -1;
    }
    int picturePixels(const std::string& name, int w, int h, const void* rgba, uint64_t* key) override {
        static auto fn = hookProc<decltype(::uiPicturePixels)>("uiPicturePixels");
        return fn ? (*key = fn(name.c_str(), w, h, rgba)) != 0 : -1;
    }
    bool pictureRelease(uint64_t key) override {
        static auto fn = hookProc<decltype(::uiPictureRelease)>("uiPictureRelease");
        return fn && fn(key) != FALSE;
    }
    int pictureBind(uint64_t key, uint64_t picture) override {
        static auto fn = hookProc<decltype(::uiPictureBind)>("uiPictureBind");
        return fn ? fn(key, picture) != FALSE : -1;
    }
    bool screen(int* w, int* h) override { return gameWindowSize(w, h); }
    void mask(const uint8_t* alpha, int w, int h) override {
        static auto begin = hookProc<decltype(::beginMask)>("beginMask");
        static auto end = hookProc<decltype(::endMask)>("endMask");
        if (alpha && begin) begin(alpha, w, h);
        else if (!alpha && end) end();
    }
    int promptFor(const std::string& text, uint32_t action) override {
        static auto fn = hookProc<decltype(::hudPromptFor)>("hudPromptFor");
        return fn ? fn(text.c_str(), action) : 0;
    }
    bool labelSet(uint32_t label, const std::string& text) override {
        static auto fn = hookProc<decltype(::textLabelSet)>("textLabelSet");
        return fn && fn(label, text.c_str()) != FALSE;
    }
    void labelClear(uint32_t label) override {
        static auto fn = hookProc<decltype(::textLabelClear)>("textLabelClear");
        if (fn) fn(label);
    }
    bool labelGet(uint32_t label, std::string* out) override {
        static auto fn = hookProc<decltype(::textLabelGet)>("textLabelGet");
        char b[512] = "";
        if (!fn || fn(label, b, sizeof(b)) <= 0) return false;
        return *out = b, true;
    }
    bool timecycleVarGet(uint32_t var, float* v) override {
        static auto fn = hookProc<decltype(::timecycleVarGet)>("timecycleVarGet");
        return fn && fn(var, v) != FALSE;
    }
    bool timecycleVarSet(uint32_t var, float v) override {
        static auto fn = hookProc<decltype(::timecycleVarSet)>("timecycleVarSet");
        return fn && fn(var, v) != FALSE;
    }
    void timecycleVarClear(uint32_t var) override {
        static auto fn = hookProc<decltype(::timecycleVarClear)>("timecycleVarClear");
        if (fn) fn(var);
    }
    bool gameFieldGet(Entity e, const char* name, double* v) override {
        static auto fn = hookProc<decltype(::gameFieldGet)>("gameFieldGet");
        return fn && fn(e, name, v);
    }
    bool gameFieldSet(Entity e, const char* name, double v) override {
        static auto fn = hookProc<decltype(::gameFieldSet)>("gameFieldSet");
        return fn && fn(e, name, v);
    }
    int gameFieldInfo(const char* name, std::string* text) override {
        static auto fn = hookProc<decltype(::gameFieldInfo)>("gameFieldInfo");
        if (!fn) return *text = "unavailable: this ViceHook is older than game fields", 0;
        char buf[200] = "";
        const int r = fn(name, buf, sizeof(buf));
        return *text = buf, r;
    }
    int boneSet(Entity ped, int tag, float x, float y, float z) override {
        static auto fn = hookProc<decltype(::pedBoneRotationSet)>("pedBoneRotationSet");
        return fn ? fn(ped, tag, x, y, z) != FALSE : -1;
    }
    void boneClear(Entity ped, int tag) override {
        static auto fn = hookProc<decltype(::pedBoneRotationClear)>("pedBoneRotationClear");
        if (fn) fn(ped, tag);
    }
    int boneTransformSet(Entity ped, int tag, const float t[3], const float s[3]) override {
        static auto fn = hookProc<decltype(::pedBoneTransformSet)>("pedBoneTransformSet");
        return fn ? fn(ped, tag, t[0], t[1], t[2], s[0], s[1], s[2]) != FALSE : -1;
    }
    int bonesSet(Entity ped, VhBonePose* bones, int n) override {
        static auto fn = hookProc<decltype(::pedBonesSet)>("pedBonesSet");
        if (!fn) return -1;
        if (n <= 0) {  // only asked whether it can: the export looks at its patterns after the bones
            static auto feature = hookProc<decltype(::getHookFeature)>("getHookFeature");
            return feature && feature("pedBonesSet") > 0 ? 0 : -2;
        }
        const int r = fn(ped, bones, n, sizeof(VhBonePose));
        return r < 0 ? -2 : r;
    }
    int weaponStatGet(uint32_t weapon, const char* stat, double* v) override {
        static auto fn = hookProc<decltype(::weaponStatGet)>("weaponStatGet");
        if (!fn) return -3;
        float f = 0;
        if (!fn(weapon, stat, &f)) return 0;
        return *v = f, 1;
    }
    int weaponStatSet(uint32_t weapon, const char* stat, double v) override {
        static auto fn = hookProc<decltype(::weaponStatSet)>("weaponStatSet");
        return fn ? (fn(weapon, stat, static_cast<float>(v)) != FALSE) : -3;
    }
    int pedAmmo(Entity ped, std::vector<Ammo>* out) override {
        static auto fn = hookProc<decltype(::pedAmmo)>("pedAmmo");
        if (!fn) return -2;
        const int n = fn(ped, nullptr, 0);
        if (n < 0) return -1;
        std::vector<VhAmmo> v(static_cast<size_t>(n) + 8);
        const int got = fn(ped, v.data(), static_cast<int>(v.size()));
        if (got < 0) return -1;
        for (int i = 0; i < got && i < static_cast<int>(v.size()); i++) out->push_back({v[i].weapon, v[i].magazineSize, v[i].rounds, v[i].total});
        return got;
    }
    int vehicleWheels(Entity vehicle, std::vector<Wheel>* out) override {
        static auto fn = hookProc<decltype(::vehicleWheels)>("vehicleWheels");
        if (!fn) return -2;
        VhWheel v[8] = {};
        const int n = fn(vehicle, v, 8);
        if (n < 0) return -1;
        for (int i = 0; i < n && i < 8; i++) out->push_back({v[i].radius, v[i].rotationSpeed, v[i].load, v[i].driveShare, v[i].driven != 0});
        return n;
    }
    int vehiclePedal(Entity vehicle, int pedal, float value, int ms) override {
        static auto fn = hookProc<decltype(::vehiclePedal)>("vehiclePedal");
        return fn ? (fn(vehicle, pedal, value, ms) != FALSE) : -2;
    }
    int pedAmmoSet(Entity ped, uint32_t weapon, int rounds, int total) override {
        static auto fn = hookProc<decltype(::pedAmmoSet)>("pedAmmoSet");
        return fn ? (fn(ped, weapon, rounds, total) != FALSE) : -2;
    }
    int weaponStatClear(uint32_t weapon, const char* stat) override {
        static auto fn = hookProc<decltype(::weaponStatClear)>("weaponStatClear");
        return fn && fn(weapon, stat) != FALSE;
    }
    int cameraViewMode() override {
        static auto fn = hookProc<decltype(::cameraViewMode)>("cameraViewMode");
        return fn ? fn() : -3;
    }
    int cameraViewModeSet(int mode) override {
        static auto fn = hookProc<decltype(::cameraViewModeSet)>("cameraViewModeSet");
        return fn ? (fn(mode) != FALSE) : -3;
    }
    bool cameraViewModeKnown() override { return hookProc<decltype(::cameraViewModeSet)>("cameraViewModeSet") != nullptr; }
    int raycast(const Vector3& from, const Vector3& to, int flags, Entity ignore, int options, VhRayHit* hit) override {
        static auto fn = hookProc<decltype(::raycast)>("raycast");
        return fn ? fn(&from, &to, flags, ignore, options, hit) : -2;
    }
    int worldToScreen(const Vector3& at, float* x, float* y) override {
        static auto fn = hookProc<decltype(::worldToScreen)>("worldToScreen");
        return fn ? (fn(&at, x, y) != FALSE) : -2;
    }
    int64_t moneyGet(int which) override {
        static auto fn = hookProc<decltype(::moneyGet)>("moneyGet");
        return fn ? fn(which) : -2;
    }
    int moneyAdd(int which, int64_t amount) override {
        static auto fn = hookProc<decltype(::moneyAdd)>("moneyAdd");
        return fn ? (fn(which, amount) != FALSE) : -2;
    }
    void boneTransformClear(Entity ped, int tag) override {
        static auto fn = hookProc<decltype(::pedBoneTransformClear)>("pedBoneTransformClear");
        if (fn) fn(ped, tag);
    }
    int plateGet(Entity v, std::string* text) override {
        static auto fn = hookProc<decltype(::vehiclePlateGet)>("vehiclePlateGet");
        if (!fn) return -1;
        char buf[16] = "";
        if (!fn(v, buf, sizeof(buf))) return 0;
        return *text = buf, 1;
    }
    int plateSet(Entity v, const std::string& text) override {
        static auto fn = hookProc<decltype(::vehiclePlateSet)>("vehiclePlateSet");
        return fn ? fn(v, text.c_str()) != FALSE : -1;
    }
    int paintNearest(bool apply, Entity v, int slot, uint32_t rgb, PaintPick* out) override {
        static auto look = hookProc<decltype(::paintNearest)>("paintNearest");
        static auto put = hookProc<decltype(::vehiclePaintNearest)>("vehiclePaintNearest");
        if (apply ? !put : !look) return -1;
        const BOOL ok = apply ? put(v, slot, rgb, &out->part, &out->colour, &out->distance) : look(slot, rgb, &out->part, &out->colour, &out->distance);
        return ok != FALSE;
    }
    int phoneShow(int layer) override {
        static auto fn = hookProc<decltype(::phoneScreenShow)>("phoneScreenShow");
        return fn ? fn(layer) != FALSE : -1;
    }
    int phoneOpen() override {
        static auto fn = hookProc<decltype(::phoneScreenOpen)>("phoneScreenOpen");
        return fn ? fn() != FALSE : -1;
    }
    int textCard(const std::string& sender, const std::string& text, uint64_t picture, float seconds, int layer) override {
        static auto fn = hookProc<decltype(::hudTextCard)>("hudTextCard");
        return fn ? fn(sender.c_str(), text.c_str(), picture, seconds, layer) : -1;
    }
    void textCardClear(int id) override {
        static auto fn = hookProc<decltype(::hudTextCardClear)>("hudTextCardClear");
        if (fn) fn(id);
    }
    int gameState(uint32_t* on, uint32_t* known) override {
        static auto fn = hookProc<decltype(::gameState)>("gameState");
        return fn ? (*on = fn(known), 1) : -1;
    }
    int phoneHome(std::vector<uint32_t>* ids) override {
        static auto fn = hookProc<decltype(::phoneHomeApps)>("phoneHomeApps");
        if (!fn) return -1;
        ids->clear();
        int n = fn(nullptr, 0);  // the count first; the list may grow between the two calls, so read again when it did
        for (int tries = 0; tries < 3 && n > static_cast<int>(ids->size()); tries++) {
            ids->resize(static_cast<size_t>(n));
            n = fn(ids->data(), n);
        }
        ids->resize(n > 0 ? std::min(static_cast<size_t>(n), ids->size()) : 0);
        return ids->empty() ? 0 : 1;  // an export that can't tell (a game build it doesn't know) says -1: nothing seen
    }
    int phoneStatus(std::vector<uint32_t>* ids, std::vector<uint32_t>* flags) override {
        static auto fn = hookProc<decltype(::phoneHomeStatus)>("phoneHomeStatus");
        if (!fn) return -1;
        ids->clear(), flags->clear();
        int n = fn(nullptr, nullptr, 0);  // the count first; the list may grow before the read, so read again when it did
        for (int tries = 0; tries < 3 && n > static_cast<int>(ids->size()); tries++) {
            ids->resize(static_cast<size_t>(n)), flags->resize(static_cast<size_t>(n));
            n = fn(ids->data(), flags->data(), n);  // both arrays from one pass: an id has its own flags
        }
        const size_t got = n > 0 ? std::min(static_cast<size_t>(n), ids->size()) : 0;
        ids->resize(got), flags->resize(got);
        return got ? 1 : 0;  // an export that can't tell (a game build it doesn't know) says -1: nothing seen
    }
    int phoneThreads(std::vector<std::array<uint32_t, 4>>* out) override {
        static auto fn = hookProc<decltype(::phoneThreads)>("phoneThreads");
        if (!fn) return -1;
        out->clear();
        std::vector<VhPhoneThread> t;
        int n = fn(nullptr, 0);  // the count first; a thread may start between the two calls, so read again when it did
        for (int tries = 0; tries < 3 && n > static_cast<int>(t.size()); tries++) t.resize(static_cast<size_t>(n)), n = fn(t.data(), n);
        if (n < 0) return 0;
        for (size_t i = 0; i < t.size() && i < static_cast<size_t>(n); i++)
            out->push_back({t[i].thread, static_cast<uint32_t>(t[i].messages), t[i].newest, static_cast<uint32_t>(t[i].unread)});
        return 1;
    }
    int phoneCall(VhPhoneCall* out) override {
        static auto fn = hookProc<decltype(::phoneCall)>("phoneCall");
        return fn ? fn(out) : -1;
    }
    int phoneMessageState(uint32_t message, uint32_t* flags) override {
        static auto fn = hookProc<decltype(::phoneMessageState)>("phoneMessageState");
        if (!fn) return -1;
        const int f = fn(message);
        return f < 0 ? 0 : (*flags = static_cast<uint32_t>(f), 1);
    }
    int phoneMessages(uint32_t thread, std::vector<uint32_t>* out) override {
        static auto fn = hookProc<decltype(::phoneMessages)>("phoneMessages");
        if (!fn) return -1;
        out->clear();
        int n = fn(thread, nullptr, 0);
        for (int tries = 0; tries < 3 && n > static_cast<int>(out->size()); tries++) out->resize(static_cast<size_t>(n)), n = fn(thread, out->data(), n);
        if (n < 0) return out->clear(), 0;
        out->resize(std::min(out->size(), static_cast<size_t>(n)));
        return 1;
    }
    int phoneContacts(std::vector<std::array<uint32_t, 6>>* out) override {
        static auto fn = hookProc<decltype(::phoneContacts)>("phoneContacts");
        if (!fn) return -1;
        out->clear();
        std::vector<VhPhoneContact> c;
        int n = fn(nullptr, 0);  // the count first, then again when it grew between the calls
        for (int tries = 0; tries < 3 && n > static_cast<int>(c.size()); tries++) c.resize(static_cast<size_t>(n)), n = fn(c.data(), n);
        if (n < 0) return 0;
        for (size_t i = 0; i < c.size() && i < static_cast<size_t>(n); i++)
            out->push_back({c[i].contact, static_cast<uint32_t>(c[i].simCount), c[i].sims[0], c[i].sims[1], c[i].sims[2], c[i].sims[3]});
        return 1;
    }
    int phoneSims(std::vector<std::array<uint32_t, 3>>* out) override {
        static auto fn = hookProc<decltype(::phoneSims)>("phoneSims");
        if (!fn) return -1;
        out->clear();
        std::vector<VhPhoneSim> s;
        int n = fn(nullptr, 0);
        for (int tries = 0; tries < 3 && n > static_cast<int>(s.size()); tries++) s.resize(static_cast<size_t>(n)), n = fn(s.data(), n);
        if (n < 0) return 0;
        for (size_t i = 0; i < s.size() && i < static_cast<size_t>(n); i++) out->push_back({s[i].sim, s[i].lead, s[i].newest});
        return 1;
    }
    int phoneSimThreads(uint32_t sim, std::vector<uint32_t>* out) override {
        static auto fn = hookProc<decltype(::phoneSimThreads)>("phoneSimThreads");
        if (!fn) return -1;
        out->clear();
        int n = fn(sim, nullptr, 0);
        for (int tries = 0; tries < 3 && n > static_cast<int>(out->size()); tries++) out->resize(static_cast<size_t>(n)), n = fn(sim, out->data(), n);
        if (n < 0) return out->clear(), 0;
        out->resize(std::min(out->size(), static_cast<size_t>(n)));
        return 1;
    }
    int configGet(const std::string& path, const char* section, const char* key, std::string* out) override {
        static auto fn = hookProc<decltype(::configGetStringIn)>("configGetStringIn");
        if (!fn) return -1;
        std::string s(256, '\0');
        for (;;) {
            const int n = fn(path.c_str(), section, key, nullptr, &s[0], static_cast<int>(s.size()));
            if (n < 0) return 0;
            const bool all = static_cast<size_t>(n) < s.size();
            s.resize(static_cast<size_t>(n) + (all ? 0 : 1));
            if (all) return *out = std::move(s), 1;
        }
    }
    int configSet(const std::string& path, const char* section, const char* key, const char* value) override {
        static auto fn = hookProc<decltype(::configSetIn)>("configSetIn");
        return fn ? fn(path.c_str(), section, key, value) != FALSE : -1;
    }
    int modLog(const std::string& path, const std::string& text) override {
        static auto fn = hookProc<decltype(::modLogIn)>("modLogIn");
        return fn ? fn(path.c_str(), text.c_str()) != FALSE : -1;
    }
    int phoneReminders(std::vector<std::array<uint32_t, 4>>* out) override {
        static auto fn = hookProc<decltype(::phoneReminders)>("phoneReminders");
        if (!fn) return -1;
        out->clear();
        std::vector<VhPhoneReminder> r;
        int n = fn(nullptr, 0);  // the count first, then again when it grew between the calls
        for (int tries = 0; tries < 3 && n > static_cast<int>(r.size()); tries++) r.resize(static_cast<size_t>(n)), n = fn(r.data(), n);
        if (n < 0) return 0;  // this game build's phone isn't known: none, as phoneContacts
        for (size_t i = 0; i < r.size() && i < static_cast<size_t>(n); i++) out->push_back({r[i].source, r[i].title, r[i].action, static_cast<uint32_t>(r[i].kind)});
        return 1;
    }
    int phoneGeneration(int* gen) override {
        static auto fn = hookProc<decltype(::phoneHomeGeneration)>("phoneHomeGeneration");
        if (!fn) return -1;
        const int v = fn();
        return *gen = v < 0 ? 0 : v, 1;  // an export that can't tell (a game build it doesn't know) says -1: no grid seen, 0
    }
    int pauseRowAdd(int mod, const char* label, const char* text) override {
        static auto fn = hookProc<decltype(::pauseRowAdd)>("pauseRowAdd");
        if (!fn) return -1;
        const int id = fn(label, text, &pauseRowPicked, reinterpret_cast<void*>(static_cast<intptr_t>(mod)));
        return !id && hookFeatureOff("pauseRowAdd") ? -2 : id;
    }
    bool pauseRowRemove(int id) override {
        static auto fn = hookProc<decltype(::pauseRowRemove)>("pauseRowRemove");
        return fn && fn(id) != FALSE;
    }
    int pauseRowInfo(int id, int* out) override {
        static auto fn = hookProc<decltype(::pauseRowInfo)>("pauseRowInfo");
        if (!fn) return -1;
        VhPauseRowInfo in{};
        if (!fn(id, &in)) return 0;
        out[0] = in.ready, out[1] = in.inList, out[2] = in.focused, out[3] = in.opened, out[4] = in.pageOpen;
        return 1;
    }
    int pauseRowPass(int id, bool pass) override {
        static auto fn = hookProc<decltype(::pauseRowPass)>("pauseRowPass");
        if (!fn) return -1;
        return fn(id, pass ? TRUE : FALSE) ? 1 : 0;
    }
    int pauseRowFires(std::vector<std::pair<int, int>>* out) override { return pauseFires().take(out); }
    int settingsSectionAdd(const char* label) override {
        static auto fn = hookProc<decltype(::settingsSectionAdd)>("settingsSectionAdd");
        return fn ? fn(label) : -1;
    }
    bool settingsSectionRemove(int id) override {
        static auto fn = hookProc<decltype(::settingsSectionRemove)>("settingsSectionRemove");
        return fn && fn(id) != FALSE;
    }
    int settingsRowAdd(int mod, int tab, const char* label) override {
        static auto fn = hookProc<decltype(::settingsRowAdd)>("settingsRowAdd");
        if (!fn) return -1;
        return fn(tab, label, &settingsRowPicked, reinterpret_cast<void*>(static_cast<intptr_t>(mod)));
    }
    bool settingsRowRemove(int id) override {
        static auto fn = hookProc<decltype(::settingsRowRemove)>("settingsRowRemove");
        return fn && fn(id) != FALSE;
    }
    int settingsRowFires(std::vector<std::pair<int, int>>* out) override { return settingsFires().take(out); }
    int menuPageAdd(const char* title) override {
        static auto fn = hookProc<decltype(::menuPageAdd)>("menuPageAdd");
        static const bool whole = hookProc<decltype(::menuPageClear)>("menuPageClear") != nullptr;  // else a page could never change
        static const HMODULE self = [] {  // the host's own plugin: its pages go when ViceHook unloads it
            HMODULE m = nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(&menuItemClicked), &m);
            return m;
        }();
        return fn && whole ? fn(self, title) : -1;
    }
    bool menuPageRemove(int page) override {
        static auto fn = hookProc<decltype(::menuPageRemove)>("menuPageRemove");
        return fn && fn(page) != FALSE;
    }
    bool menuPageClear(int page) override {
        static auto fn = hookProc<decltype(::menuPageClear)>("menuPageClear");
        return fn && fn(page) != FALSE;
    }
    int menuItemAdd(int page, const char* label, bool toggle, bool value) override {
        static auto fn = hookProc<decltype(::menuItemAdd)>("menuItemAdd");
        VhMenuItem it{sizeof(VhMenuItem), toggle ? VH_ITEM_TOGGLE : VH_ITEM_ACTION, label};
        it.value = value, it.callback = &menuItemClicked;
        return fn ? fn(page, &it) : -1;
    }
    bool menuItemSet(int page, int item, bool value) override {
        static auto fn = hookProc<decltype(::menuItemSet)>("menuItemSet");
        return fn && fn(page, item, value) != FALSE;
    }
    void menuClicks(std::vector<lh::MenuClick>* out) override { out->swap(menuClicked()), menuClicked().clear(); }
    int animSceneMake(uint32_t scene, const float* origin) override {
        static auto fn = hookProc<decltype(::animSceneMake)>("animSceneMake");
        return fn ? fn(scene, origin) : -1;
    }
    bool animSceneRelease(int id) override {
        static auto fn = hookProc<decltype(::animSceneRelease)>("animSceneRelease");
        return fn && fn(id) != FALSE;
    }
    int animSceneBind(int id, uint32_t entry, Entity e) override {
        static auto fn = hookProc<decltype(::animSceneBind)>("animSceneBind");
        return fn ? (fn(id, entry, e) != FALSE) : -1;
    }
    int animSceneStart(int id) override {
        static auto fn = hookProc<decltype(::animSceneStart)>("animSceneStart");
        return fn ? (fn(id) != FALSE) : -1;
    }
    int animSceneEnter(int id, Entity ped, uint32_t entry) override {
        static auto fn = hookProc<decltype(::animSceneEnter)>("animSceneEnter");
        return fn ? (fn(id, ped, entry) != FALSE) : -1;
    }
    int animSceneState(int id, uint32_t* state) override {
        static auto fn = hookProc<decltype(::animSceneState)>("animSceneState");
        return fn ? fn(id, state) : -2;
    }
    int animSceneSet(int id, uint32_t var, int kind, double v) override {
        static auto fn = hookProc<decltype(::animSceneSet)>("animSceneSet");
        return fn ? (fn(id, var, kind, v) != FALSE) : -1;
    }
    int animSceneGet(int id, uint32_t var, int kind, double* out) override {
        static auto fn = hookProc<decltype(::animSceneGet)>("animSceneGet");
        return fn ? (fn(id, var, kind, out) != FALSE) : -1;
    }
    int alertOpen(const char* heading, const char* body, const char* buttons) override {
        static auto fn = hookProc<decltype(::alertOpen)>("alertOpen");
        if (!fn) return -1;
        const int id = fn(heading, body, buttons);
        return !id && hookFeatureOff("alertOpen") ? -2 : id;
    }
    int alertUpdate(int id, const char* heading, const char* body, const char* buttons) override {
        static auto fn = hookProc<decltype(::alertUpdate)>("alertUpdate");
        return fn ? (fn(id, heading, body, buttons) != FALSE) : -1;
    }
    int alertPoll(int id) override {
        static auto fn = hookProc<decltype(::alertPoll)>("alertPoll");
        return fn ? fn(id) : -2;
    }
    int alertState(int id) override {
        static auto fn = hookProc<decltype(::alertState)>("alertState");
        return fn ? fn(id) : -2;
    }
    bool alertClose(int id) override {
        static auto fn = hookProc<decltype(::alertClose)>("alertClose");
        return fn && fn(id) != FALSE;
    }
    int phoneFocused(uint32_t* id) override {
        static auto fn = hookProc<decltype(::phoneFocusedApp)>("phoneFocusedApp");
        if (!fn) return -1;
        return (*id = fn()) != 0;
    }
    int thumb(const std::string& kind, const std::string& key, int size, std::string* why) override {
        static auto get = hookProc<decltype(::thumbGet)>("thumbGet");
        static auto error = hookProc<decltype(::thumbGetError)>("thumbGetError");
        if (!get) return -3;
        const int id = get(kind.c_str(), key.c_str(), size);
        if (id == -1) {
            char b[300] = "";
            if (error) error(b, sizeof(b));
            *why = b[0] ? b : "no picture";
        }
        return id;
    }
    int catalog(const std::string& kind, std::string* json, std::string* why) override {
        static auto get = hookProc<decltype(::catalogGet)>("catalogGet");
        static auto error = hookProc<decltype(::catalogGetError)>("catalogGetError");
        if (!get) return -3;
        int n = get(kind.c_str(), nullptr, 0);
        for (int size = 0; n > size;) {  // the names are read again on each call: a longer answer than the last one is asked for again
            json->resize(static_cast<size_t>(size = n) + 1);
            n = get(kind.c_str(), json->data(), size + 1);
        }
        json->resize(n > 0 ? n : 0);
        if (n > 0) return 1;
        if (!n) return -2;
        char b[400] = "";
        if (error) error(b, sizeof(b));
        *why = b[0] ? b : "no catalogue";
        return -1;
    }
    int inputClaim(const std::string& owner, const std::vector<int>& keys, const std::string& label) override {
        static auto fn = hookProc<decltype(::inputClaim)>("inputClaim");
        return fn && !keys.empty() ? fn(nullptr, owner.c_str(), keys.data(), static_cast<int>(keys.size()), label.c_str()) : 0;
    }
    void inputRelease(int id) override {
        static auto fn = hookProc<decltype(::inputRelease)>("inputRelease");
        if (fn) fn(id);
    }
    int inputConflicts(int id, std::string* with) override {
        static auto fn = hookProc<decltype(::inputConflicts)>("inputConflicts");
        char b[600] = "";
        const int n = fn ? fn(id, b, sizeof(b)) : -1;
        return *with = b, n;
    }
    std::string inputClaimsText() override {
        static auto fn = hookProc<decltype(::inputClaimsText)>("inputClaimsText");
        if (!fn) return "";
        std::string s(static_cast<size_t>(fn(nullptr, 0)) + 1, '\0');
        fn(s.data(), static_cast<int>(s.size()));
        s.resize(strlen(s.c_str()));
        return s;
    }
    int itemCount(Entity ped, uint32_t item) override {
        static auto fn = hookProc<decltype(::itemCount)>("itemCount");
        return fn ? fn(ped, item) : -1;
    }
    int wardrobeItems(Entity ped, std::vector<uint32_t>* out) override {
        static auto fn = hookProc<decltype(::wardrobeItems)>("wardrobeItems");
        if (!fn) return -1;
        out->clear();
        int n = fn(ped, nullptr, 0);  // the count first, then again when it grew between the calls
        for (int tries = 0; tries < 3 && n > static_cast<int>(out->size()); tries++) out->resize(static_cast<size_t>(n)), n = fn(ped, out->data(), n);
        if (n < 0) return out->clear(), 0;
        out->resize(std::min(out->size(), static_cast<size_t>(n)));
        return 1;
    }
    int itemInfoAdd(uint32_t newKey, uint32_t cloneKey) override {
        static auto fn = hookProc<decltype(::itemInfoAdd)>("itemInfoAdd");
        return fn ? (fn(newKey, cloneKey) != FALSE) : -2;
    }
    int itemInfoRemove(uint32_t key) override {
        static auto fn = hookProc<decltype(::itemInfoRemove)>("itemInfoRemove");
        return fn ? (fn(key) != FALSE) : -2;
    }
    int itemInfoHas(uint32_t key) override {
        static auto fn = hookProc<decltype(::itemInfoHas)>("itemInfoHas");
        return fn ? (fn(key) != FALSE) : -2;
    }
    int awardAdd(uint32_t newKey, uint32_t item, uint32_t like) override {
        static auto fn = hookProc<decltype(::awardAdd)>("awardAdd");
        return fn ? (fn(newKey, item, like) != FALSE) : -2;
    }
    int awardRemove(uint32_t key) override {
        static auto fn = hookProc<decltype(::awardRemove)>("awardRemove");
        return fn ? (fn(key) != FALSE) : -2;
    }
    int awardHas(uint32_t key) override {
        static auto fn = hookProc<decltype(::awardHas)>("awardHas");
        return fn ? (fn(key) != FALSE) : -2;
    }
    int itemPriceAdd(uint32_t item, uint32_t like) override {
        static auto fn = hookProc<decltype(::itemPriceAdd)>("itemPriceAdd");
        return fn ? (fn(item, like) != FALSE) : -2;
    }
    int itemPriceRemove(uint32_t item) override {
        static auto fn = hookProc<decltype(::itemPriceRemove)>("itemPriceRemove");
        return fn ? (fn(item) != FALSE) : -2;
    }
    int itemPriceHas(uint32_t item) override {
        static auto fn = hookProc<decltype(::itemPriceHas)>("itemPriceHas");
        return fn ? (fn(item) != FALSE) : -2;
    }
    uint32_t itemAward(uint32_t award) override {
        static auto fn = hookProc<decltype(::itemAwardGrant)>("itemAwardGrant");
        return fn ? fn(award) : 0;
    }
    int shopItems(uint32_t shop, std::vector<uint32_t>* out) override {
        static auto fn = hookProc<decltype(::shopItems)>("shopItems");
        if (!fn) return -1;
        const int n = fn(shop, nullptr, 0);
        if (n <= 0) return out->clear(), n;
        out->assign(static_cast<size_t>(n) * 2, 0);
        const int got = fn(shop, out->data(), n);
        out->resize(static_cast<size_t>(got < n ? (got < 0 ? 0 : got) : n) * 2);
        return got < 0 ? -1 : static_cast<int>(out->size() / 2);
    }
    bool shopAdd(uint32_t shop, uint32_t item, uint32_t category) override {
        static auto fn = hookProc<decltype(::shopItemAdd)>("shopItemAdd");
        return fn && fn(shop, item, category) != FALSE;
    }
    bool shopRemove(uint32_t shop, uint32_t item, uint32_t category) override {
        static auto fn = hookProc<decltype(::shopItemRemove)>("shopItemRemove");
        return fn && fn(shop, item, category) != FALSE;
    }
    int streamFiles(uint32_t type, VhStreamFile* out, int cap) override {
        static auto fn = hookProc<decltype(::streamFiles)>("streamFiles");
        return fn ? fn(type, out, cap) : -1;
    }
    int atlas(int* texture, int* w, int* h, float* em) override {
        static auto fn = hookProc<decltype(::gameAtlas)>("gameAtlas");
        return fn ? fn(texture, w, h, em) : -1;
    }
    std::string atlasError() override {
        static auto fn = hookProc<decltype(::gameAtlasError)>("gameAtlasError");
        char b[512] = "";
        if (!fn) return "this ViceHook has no gameAtlas";
        return fn(b, sizeof(b)), b;
    }
    bool atlasFont(int i, std::string* name, float* ascent, float* descent) override {
        static auto fn = hookProc<decltype(::gameAtlasFont)>("gameAtlasFont");
        char b[128] = "";
        if (!fn || !fn(i, b, sizeof(b), ascent, descent)) return false;
        return *name = b, true;
    }
    bool atlasGlyph(const std::string& font, uint32_t code, VhAtlasPlace* out) override {
        static auto fn = hookProc<decltype(::gameAtlasGlyph)>("gameAtlasGlyph");
        return fn && fn(font.c_str(), code, out) != FALSE;
    }
    bool atlasIcon(const std::string& name, VhAtlasPlace* out) override {
        static auto fn = hookProc<decltype(::gameAtlasIcon)>("gameAtlasIcon");
        return fn && fn(name.c_str(), out) != FALSE;
    }
    bool atlasIconName(int i, std::string* name) override {
        static auto fn = hookProc<decltype(::gameAtlasIconName)>("gameAtlasIconName");
        char b[128] = "";
        if (!fn || !fn(i, b, sizeof(b))) return false;
        return *name = b, true;
    }
    void drawImagePart(int t, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float o) override {
        static auto fn = hookProc<decltype(::drawImagePart)>("drawImagePart");
        if (fn) fn(t, sx, sy, sw, sh, x, y, w, h, o);
    }
    bool imageSize(int t, int* w, int* h) override { return getImageInfo(t, w, h, nullptr, nullptr) != FALSE; }
    int pictureDictionaryLoad(const std::string& dictionary) override {
        static auto fn = hookProc<decltype(::pictureDictionaryLoad)>("pictureDictionaryLoad");
        return fn ? fn(dictionary.c_str()) : -2;
    }
    int64_t mapSpriteAdd(const std::string& dictionary, const std::string& texture) override {
        static auto fn = hookProc<decltype(::mapSpriteAdd)>("mapSpriteAdd");
        return fn ? static_cast<int64_t>(fn(dictionary.c_str(), texture.c_str())) : -1;
    }
    int mapSpriteSwap(uint32_t sprite, const std::string& dictionary, const std::string& texture) override {
        static auto fn = hookProc<decltype(::mapSpriteSwap)>("mapSpriteSwap");
        return fn ? fn(sprite, dictionary.c_str(), texture.c_str()) != FALSE : -1;
    }
    void mapSpriteRestore(uint32_t sprite) override {
        static auto fn = hookProc<decltype(::mapSpriteRestore)>("mapSpriteRestore");
        if (fn && sprite) fn(sprite);  // never 0: that is every sprite, other mods' too
    }
    int uiPictureSwap(uint64_t key, const std::string& dictionary, const std::string& texture) override {
        static auto fn = hookProc<decltype(::uiPictureSwap)>("uiPictureSwap");
        return fn ? fn(key, dictionary.c_str(), texture.c_str()) != FALSE : -1;
    }
    int64_t radioAdd(const std::string& id, const std::string& name, const std::wstring& folder) override {
        static auto fn = hookProc<decltype(::radioStationAdd)>("radioStationAdd");
        return fn ? static_cast<int64_t>(fn(id.c_str(), name.c_str(), folder.c_str())) : -1;
    }
    int radioRemove(uint32_t station) override {
        static auto fn = hookProc<decltype(::radioStationRemove)>("radioStationRemove");
        return fn ? (fn(station) != FALSE) : -1;
    }
    int radioIcon(uint32_t station, uint64_t key) override {
        static auto fn = hookProc<decltype(::radioStationIcon)>("radioStationIcon");
        return fn ? (fn(station, key) != FALSE) : -1;
    }
    int radioTune(uint32_t station) override {
        static auto fn = hookProc<decltype(::radioStationTune)>("radioStationTune");
        return fn ? (fn(station) != FALSE) : -1;
    }
    int64_t radioNow() override {
        static auto fn = hookProc<decltype(::radioStationNow)>("radioStationNow");
        return fn ? static_cast<int64_t>(fn()) : -1;
    }
    void uiPictureRestore(uint64_t key) override {
        static auto fn = hookProc<decltype(::uiPictureRestore)>("uiPictureRestore");
        if (fn && key) fn(key);
    }
    int atlasAt(const std::string& font, float em, int* texture, int* w, int* h) override {
        static auto fn = hookProc<decltype(::gameAtlasAt)>("gameAtlasAt");
        return fn ? fn(font.c_str(), em, texture, w, h) : -1;
    }
    std::string atlasAtError(const std::string& font, float em) override {
        static auto fn = hookProc<decltype(::gameAtlasAtError)>("gameAtlasAtError");
        char b[512] = "";
        if (!fn) return "this ViceHook has no gameAtlasAt";
        return fn(font.c_str(), em, b, sizeof(b)), b;
    }
    bool atlasAtGlyph(const std::string& atlasFont, float em, const std::string& font, uint32_t code, VhAtlasPlace* out) override {
        static auto fn = hookProc<decltype(::gameAtlasAtGlyph)>("gameAtlasAtGlyph");
        return fn && fn(atlasFont.c_str(), em, font.c_str(), code, out) != FALSE;
    }
    int atlasSdf(const std::string& font, int* texture, int* w, int* h, float* em, float* spread) override {
        static auto fn = hookProc<decltype(::gameAtlasSdf)>("gameAtlasSdf");
        return fn ? fn(font.c_str(), texture, w, h, em, spread) : -1;
    }
    std::string atlasSdfError(const std::string& font) override {
        static auto fn = hookProc<decltype(::gameAtlasSdfError)>("gameAtlasSdfError");
        char b[512] = "";
        if (!fn) return "this ViceHook has no gameAtlasSdf";
        return fn(font.c_str(), b, sizeof(b)), b;
    }
    bool atlasSdfGlyph(const std::string& atlasFont, const std::string& font, uint32_t code, VhAtlasPlace* out) override {
        static auto fn = hookProc<decltype(::gameAtlasSdfGlyph)>("gameAtlasSdfGlyph");
        return fn && fn(atlasFont.c_str(), font.c_str(), code, out) != FALSE;
    }
    void drawImagePartSdf(int t, float sx, float sy, float sw, float sh, float x, float y, float w, float h, uint32_t rgba, float spread) override {
        static auto fn = hookProc<decltype(::drawImagePartSdf)>("drawImagePartSdf");
        if (fn) fn(t, sx, sy, sw, sh, x, y, w, h, rgba, spread);
    }
    int entityOwnerSet(Entity e, const std::string& owner) override {
        static auto fn = hookProc<decltype(::entityOwnerSet)>("entityOwnerSet");
        return fn ? (fn(e, owner.c_str()) ? 1 : 0) : -2;
    }
    std::string entityOwnerGet(Entity e) override {
        static auto fn = hookProc<decltype(::entityOwnerGet)>("entityOwnerGet");
        char b[80] = "";
        return fn && fn(e, b, sizeof(b)) > 0 ? b : "";
    }
    std::vector<Entity> entitiesOwnedBy(const std::string& owner) override {
        static auto fn = hookProc<decltype(::entitiesOwnedBy)>("entitiesOwnedBy");
        std::vector<Entity> out(256);
        const int n = fn ? fn(owner.c_str(), out.data(), static_cast<int>(out.size())) : 0;
        out.resize(std::min(n, static_cast<int>(out.size())));
        return out;
    }
    int world(int kind, const Vector3* pos, float radius, std::vector<Entity>* out) override {
        static auto all = hookProc<decltype(::worldGetAll)>("worldGetAll");
        static auto near_ = hookProc<decltype(::worldGetNear)>("worldGetNear");  // near is a Windows macro
        if (pos ? !near_ : !all) return -2;
        auto ask = [&] {
            const int cap = static_cast<int>(out->size());
            return pos ? near_(kind, pos, radius, out->data(), cap) : all(kind, out->data(), cap);
        };
        out->resize(1024);
        int n = ask();
        if (n > static_cast<int>(out->size())) out->resize(n), n = ask();
        out->resize(std::clamp(n, 0, static_cast<int>(out->size())));
        if (n >= 0) return 0;
        static auto feature = hookProc<decltype(::getHookFeature)>("getHookFeature");
        return feature && feature(pos ? "worldGetNear" : "worldGetAll") == 0 ? -3 : -1;
    }
    int inputOwnerPush(const std::string& name, uint32_t block) override {
        static auto fn = hookProc<decltype(::inputOwnerPush)>("inputOwnerPush");
        HMODULE self = nullptr;  // the host's own plugin: its keyboard handler is the one ViceHook holds back
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&hookProc<decltype(::inputOwnerPush)>), &self);
        return fn ? fn(self, name.c_str(), block) : -2;
    }
    bool inputOwnerPop(int id) override {
        static auto fn = hookProc<decltype(::inputOwnerPop)>("inputOwnerPop");
        return fn && fn(id) != FALSE;
    }
    bool inputOwnerIsTop(int id) override {
        static auto fn = hookProc<decltype(::inputOwnerIsTop)>("inputOwnerIsTop");
        return !fn || fn(id) != FALSE;
    }
    int inputOwnerTop() override {
        static auto fn = hookProc<decltype(::inputOwnerTop)>("inputOwnerTop");
        char name[8];
        return fn ? fn(name, sizeof(name)) : -1;
    }
    bool cursorPinned() override {  // larp's box is 1 by 1. Hidden alone isn't it: ViceHook's hide_cursor hides a still one
        RECT c{};
        return GetClipCursor(&c) && c.right - c.left <= 4 && c.bottom - c.top <= 4;
    }
    int layerBegin(int layer) override {
        static auto fn = hookProc<decltype(::layerBegin)>("layerBegin");
        return fn ? fn(layer) : -2;
    }
    void layerEnd() override {
        static auto fn = hookProc<decltype(::layerEnd)>("layerEnd");
        if (fn) fn();
    }
    void layerDraw(int layer, float dx, float dy) override {
        static auto fn = hookProc<decltype(::layerDraw)>("layerDraw");
        if (fn) fn(layer, dx, dy);
    }
    void layerFree(int layer) override {
        static auto fn = hookProc<decltype(::layerFree)>("layerFree");
        if (fn) fn(layer);
    }
    bool drawGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float radius,
                      float line) override {
        static auto fn = hookProc<decltype(::drawGradient)>("drawGradient");
        if (fn) fn(x, y, w, h, from, to, across, radius, line);
        return fn != nullptr;
    }
    bool clipBegin(float x, float y, float w, float h) override {
        static auto fn = hookProc<decltype(::clipBegin)>("clipBegin");
        if (fn) fn(x, y, w, h);
        return fn != nullptr;
    }
    void clipEnd() override {
        static auto fn = hookProc<decltype(::clipEnd)>("clipEnd");
        if (fn) fn();
    }
    void drawBlur(float x, float y, float w, float h, float strength, uint32_t tint) override {
        static auto fn = hookProc<decltype(::drawBlur)>("drawBlur");
        if (fn) fn(x, y, w, h, strength, tint);
    }
    int textStyle(const VhTextStyle& st) override {
        static auto fn = hookProc<decltype(::textStyleCreate)>("textStyleCreate");
        return fn ? fn(&st) : -2;
    }
    void drawTextStyled(const std::string& text, float x, float y, float w, float h, int style) override {
        static auto fn = hookProc<decltype(::drawTextStyled)>("drawTextStyled");
        if (fn) fn(text.c_str(), x, y, w, h, style);
    }
    void drawGameText(const std::string& font, const std::string& text, float x, float y, float w, float h, int style) override {
        static auto fn = hookProc<decltype(::drawGameText)>("drawGameText");
        if (fn) fn(font.c_str(), text.c_str(), x, y, w, h, style);
    }
    bool atlasAtIcon(float em, const std::string& name, VhAtlasPlace* out) override {
        static auto fn = hookProc<decltype(::gameAtlasAtIcon)>("gameAtlasAtIcon");
        return fn && fn(em, name.c_str(), out) != FALSE;
    }
    std::vector<Mission> missions() override {
        std::vector<Mission> out;
        for (const StoryMission& s : kStory) out.push_back({s.node, s.title, s.id, s.kind, s.chapter, s.order, s.selfStart});
        return out;
    }

private:
    std::string who_;  // the log lines' prefix
};
