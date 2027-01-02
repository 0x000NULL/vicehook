// Lua mods without the game: menu/luahost.cpp with a stand-in game. Writes test mods into a temp folder, then checks
// load, the menu items, hotkeys, frames, files, reload, a failing mod turned off alone (file and line in the log), and
// the sandbox. build/Release/luatest.exe; prints PASS or FAIL.
#include <algorithm>
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <map>
#include <string>
#include <set>
#include <vector>

#include "../menu/hash64.h"
#include "../menu/luahost.h"
#include "../menu/luanatives.h"
#include "../menu/settings.h"
#include "../menu/whosehook.h"
#include "../lua/runner.h"
#include "lua.h"

namespace {

int g_fail, g_pass;
void check(const char* what, bool ok, const std::string& detail = "") {
    printf("%s %s%s%s\n", ok ? "pass" : "FAIL", what, ok || detail.empty() ? "" : ": ", ok ? "" : detail.c_str());
    (ok ? g_pass : g_fail)++;
}

struct FakeGame : lh::Game {
    std::vector<std::string> notes, logs;
    DWORD spawnMs = 0;
    std::vector<std::pair<uint64_t, std::vector<uint64_t>>> calls;
    std::map<uint64_t, std::vector<uint64_t>> results;  // native id -> result cells
    std::vector<uint64_t> spawned;
    std::vector<std::pair<uint64_t, uint64_t>> deleted;  // the handles DELETE_ENTITY's pointer led to
    bool deletedAligned = true;
    int ray = -2, onScreen = -2;  // what raycast and worldToScreen answer (-2: a ViceHook without them)
    VhRayHit rayHit{};
    struct Ray { Vector3 from, to; int flags; Entity ignore; int options; };
    std::vector<Ray> rays;
    int raycast(const Vector3& from, const Vector3& to, int flags, Entity ignore, int options, VhRayHit* hit) override {
        rays.push_back({from, to, flags, ignore, options});
        if (ray == 1) *hit = rayHit;
        return ray;
    }
    int worldToScreen(const Vector3& at, float* x, float* y) override {
        if (onScreen == 1) *x = at.x / 4, *y = at.y / 4;
        return onScreen;
    }
    uint64_t now = 1000;
    // Every native call comes through here. One with the wrong number of cells for the native's arguments fails the
    // test and names it: the game itself reads whatever is there. An Entity or a Vector3 is two cells.
    std::string ran;  // N51: whose code ran at each call of native 0x51, which is what ViceHook asks for after a fault
    bool countFails = true;  // false: the check of this check itself, which reads badCount
    std::string badCount;
    bool native(uint64_t id, const uint64_t* cells, int n, uint64_t* ret, std::string* why) final {
        for (const LuaNative& k : kLuaNatives) {
            if (k.id != id) continue;
            int want = 0;
            for (const char* s = k.sig + 1; *s; s++) want += *s == 'E' || *s == 'V' ? 2 : 1;
            if (n == want) break;
            badCount = std::string(k.name) + " takes " + std::to_string(want) + " cells, not " + std::to_string(n);
            if (countFails) check("a native gets the arguments it takes", false, badCount);
            break;
        }
        return call(id, cells, n, ret, why);
    }
    // A ped, for the functions that refuse anything else as the game does: not the spawned car, and not nothing.
    static bool isPed(Entity e) { return e.a && e.a != 7; }
    virtual bool call(uint64_t id, const uint64_t* cells, int n, uint64_t* ret, std::string* why) {
        if (id == 0x1111111111111111ull) return *why = "not in this game", false;
        if (id == 0xF111EDull && n >= 1 && cells[n - 1]) memcpy(reinterpret_cast<void*>(cells[n - 1]), "\x2A\0\0\0", 4);  // fills its pointer argument with 42
        if (id == 0x42E65B68B32C7387ull && n == 1 && cells[0]) {  // DELETE_ENTITY: a pointer to the 16-byte handle
            std::pair<uint64_t, uint64_t> e;
            memcpy(&e, reinterpret_cast<const void*>(cells[0]), 16);
            deleted.push_back(e);
            deletedAligned = deletedAligned && cells[0] % 16 == 0;
        }
        calls.push_back({id, std::vector<uint64_t>(cells, cells + n)});
        if (id == 0x51ull) ran += std::string(ran.empty() ? "" : " ") + (vicehookRunningMod() ? vicehookRunningMod() : "nobody");
        auto r = results.find(id);
        for (int i = 0; i < 4; i++) ret[i] = r != results.end() && i < static_cast<int>(r->second.size()) ? r->second[i] : 0;
        return true;
    }
    void notify(const std::string& t) override { notes.push_back(t); }
    void log(const std::string& t) override { logs.push_back(t); }
    bool spawn(lh::ModelKind kind, uint64_t model, Vector3, float, Entity* out) override {
        Sleep(spawnMs);  // the game makes it over many frames
        if (model != 0xABCDEF0123ull || kind != lh::VEHICLE) return false;  // the one model is a car: no ped comes of it
        spawned.push_back(model);
        out->a = 7, out->b = 9;
        return true;
    }
    bool modelInfo(uint64_t key, std::string* name, lh::ModelKind* kind) override {
        if (key != 0xABCDEF0123ull) return false;
        *name = "Test car", *kind = lh::VEHICLE;
        return true;
    }
    bool findModel(const std::string& name, uint64_t* key, lh::ModelKind* kind) override {
        if (name != "Test car") return false;
        *key = 0xABCDEF0123ull, *kind = lh::VEHICLE;
        return true;
    }
    std::vector<lh::VehicleModel> vehicles() override {
        return {{"Test car", 0xABCDEF0123ull, false}, {"addon_car", 0xF000000000000001ull, true, "Shown Car"}};
    }
    std::vector<lh::ListedModel> peds() override {
        return {{"Test ped", 0xBEEF, false}, {"addon_ped", 0xF000000000000002ull, true}};
    }
    std::vector<uint32_t> parts(Entity, bool* full) override { return *full = true, std::vector<uint32_t>{11, 22}; }
    bool addPart(Entity, uint32_t id) override { return id == 33; }
    bool removePart(Entity, uint32_t id) override { return id == 11; }
    int changes = 0, backs = 0;
    bool changeModel(uint64_t key) override { return key == 0xBEEF && ++changes; }
    bool backToOwn() override { return ++backs; }
    uint64_t session() override { return 0x1234567890ull; }
    uint64_t ticks() override { return now; }
    uint32_t version() override { return 0x000900; }
    std::vector<std::string> draws;  // vh.draw calls, as text
    void put(const char* fmt, ...) {
        char b[512];
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(b, sizeof(b), fmt, ap);
        va_end(ap);
        draws.push_back(b);
    }
    void drawRect(float x, float y, float w, float h, uint32_t c) override { put("rect %.2f %.2f %.2f %.2f %08X", x, y, w, h, c); }
    void drawLine(float x1, float y1, float x2, float y2, float wd, uint32_t c) override {
        put("line %.2f %.2f %.2f %.2f %.3f %08X", x1, y1, x2, y2, wd, c);
    }
    void drawPoly(const float* xy, int n, uint32_t c) override { put("poly %d %.2f %.2f %08X", n, xy[0], xy[2 * n - 1], c); }
    void drawText(const std::string& s, float x, float y, float size, uint32_t c, int align, int font) override {
        put("text %s %.2f %.2f %.2f %08X %d %d", s.c_str(), x, y, size, c, align, font);
    }
    void drawImage(int id, float x, float y, float w, float h, float o) override { put("image %d %.2f %.2f %.2f %.2f %.2f", id, x, y, w, h, o); }
    float textWidth(const std::string& s, float size) override { return static_cast<float>(s.size()) * size; }
    int texture(const std::wstring& path) override { return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ? -1 : 3; }
    // the game's UI store: one picture by name, one by key, one name pending while the store opens
    int gameTexture(const std::string& name) override {
        return name == "game-picture:GRID_SML_L_VEH_FLAMINGO" ? 7 : name == "game-picture:#0132d0f02d2ee1ee" ? 8
               : name == "game-picture:SLOW" ? -2 : -1;
    }
    bool hasPad = false;
    VhPad padState{};
    bool pad(VhPad* out) override { return hasPad && (*out = padState, true); }
    float mouseX = 0.25f, mouseY = 1.5f;
    int mouseButtons = 5;
    bool mouse(float* x, float* y, bool* inside, int* buttons) override {
        return *x = mouseX, *y = mouseY, *inside = mouseY < 1, *buttons = mouseButtons, true;
    }
    std::vector<std::pair<uint32_t, int>> blocks;
    void block(uint32_t what, int vk) override { blocks.push_back({what, vk}); }
    std::vector<std::pair<std::string, uint32_t>> padBlocks;  // vh.block_pad: the owner and the mask
    int padBlockAnswer = 1;                                   // -2: a ViceHook without holdGamePad
    int blockPad(const std::string& owner, uint32_t mask) override {
        if (padBlockAnswer == 1) padBlocks.push_back({owner, mask});
        return padBlockAnswer;
    }
    std::vector<std::string> emitted;  // with bus: what went onto it
    bool bus = false;
    int emit(const std::string& name, const std::string& json) override {
        if (!bus) return -1;
        emitted.push_back(name + " " + json);
        return 1;
    }
    bool drew(const std::string& s) const {
        for (auto& d : draws)
            if (d == s) return true;
        return false;
    }

    bool noted(const std::string& s, bool prefix = false) const {
        for (auto& n : notes)
            if (prefix ? n.rfind(s, 0) == 0 : n.find(s) != std::string::npos) return true;
        return false;
    }
    bool logged(const std::string& s) const {
        for (auto& n : logs)
            if (n.find(s) != std::string::npos) return true;
        return false;
    }
};

std::wstring g_root;
void put(const std::wstring& rel, const std::string& text) {
    std::wstring path = g_root + L"\\" + rel;
    CreateDirectoryW(path.substr(0, path.rfind(L'\\')).c_str(), nullptr);
    FILE* f = _wfopen(path.c_str(), L"wb");
    fwrite(text.data(), 1, text.size(), f);
    fclose(f);
}
bool exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

lh::Mod* find(lh::Host& h, const char* folder) {
    for (auto& m : h.mods())
        if (m->folder == folder) return m.get();
    return nullptr;
}

size_t index(lh::Host& h, const char* folder) {
    for (size_t i = 0; i < h.mods().size(); i++)
        if (h.mods()[i]->folder == folder) return i;
    return SIZE_MAX;
}

const char* kAlpha = R"(
local page = vh.page("Alpha")
local runs, frames = 0, 0
page:action("Run", function() runs = runs + 1 vh.notify("ran " .. runs) end)
page:toggle("Flag", false, function(on) vh.notify("flag " .. tostring(on)) end)
page:choice("Pick", {"one", "two", "three"}, 2, function(i) vh.notify("picked " .. i) end)
local sub = vh.page("Alpha more")
page:link("More", sub)
sub:info("hello")
vh.hotkey("F7", function() vh.notify("F7 pressed") end)
vh.on_frame(function() frames = frames + 1 end)
page:action("Frames", function() vh.notify("frames " .. frames) end)
page:action("Save", function() vh.write_file("data.txt", "count=" .. runs) end)
page:action("Load", function() vh.notify("file " .. tostring(vh.read_file("data.txt"))) end)
page:action("Natives", function()
  local me = vh.native("PLAYER::PLAYER_PED_ID")
  local at = vh.native("ENTITY::GET_ENTITY_COORDS", me, true)
  vh.native("ENTITY::SET_ENTITY_HEADING", me, 1.5)
  vh.notify(string.format("at %.1f %.1f %.1f %s", at.x, at.y, at.z, tostring(me ~= nil)))
end)
page:action("Spawn", function()
  local key = vh.find_model("Test car")
  local car = vh.spawn_vehicle(key, {x = 1, y = 2, z = 3}, 0.5)
  local name, kind = vh.model_name(key)
  local parts, full = vh.vehicle_parts(car)
  vh.notify(string.format("spawned %s %s %d parts %s %s", name, kind, #parts, tostring(vh.add_part(car, 33)),
    tostring(vh.spawn_vehicle(5, {x = 0, y = 0, z = 0}))))
  local cars = vh.vehicles()
  vh.notify("shown " .. cars[1].shown .. ", " .. cars[2].shown .. ", " .. vh.peds()[2].shown)
  vh.notify(string.format("vehicles %d %s %s %s %X %s", #cars, cars[1].name, tostring(cars[1].addon), cars[2].name, cars[2].key,
    tostring(cars[2].addon)))
  local peds = vh.peds()
  vh.notify(string.format("peds %d %s %s %s %X %s", #peds, peds[1].name, tostring(peds[1].addon), peds[2].name, peds[2].key,
    tostring(peds[2].addon)))
  vh.notify(string.format("full %s removed %s %s session %X", tostring(full), tostring(vh.remove_part(car, 11)),
    tostring(vh.remove_part(car, 12)), vh.session()))
  vh.notify(string.format("model %s %s back %s", tostring(vh.change_model(0xBEEF)), tostring(vh.change_model(5)),
    tostring(vh.back_to_own())))
end)
page:action("Ask", function() vh.ask_text("Name it", "start", function(t) vh.notify("named " .. t) end) end)
page:action("Open", function() sub:open() vh.back() end)
vh.notify("alpha " .. vh.mod.name .. " " .. vh.mod.version .. " on " .. vh.version())
)";

}  // namespace

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps every line before it
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_root = std::wstring(tmp) + L"vh-luatest-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(g_root.c_str(), nullptr);
    std::wstring scripts = g_root + L"\\scripts";
    CreateDirectoryW(scripts.c_str(), nullptr);

    put(L"scripts\\alpha\\manifest.ini", "# test\nname = Alpha Mod\nversion = 1.2.3\nauthor = Tester\nmin_vicehook = 0.9.0\n");
    put(L"scripts\\alpha\\main.lua", kAlpha);
    // Fails on its third frame.
    put(L"scripts\\gamma\\main.lua", "local n = 0\nvh.page('Gamma'):info('x')\nvh.on_frame(function()\n  n = n + 1\n  if n == 3 then error('boom') end\nend)\n");
    put(L"scripts\\delta\\main.lua", "local x = 1\nlocal = 2\n");                       // syntax error, line 2
    put(L"scripts\\epsilon\\main.lua", "local t = nil\n\nprint(t.field)\n");             // runtime error at load, line 3
    put(L"scripts\\newer\\manifest.ini", "name = Newer\nmin_vicehook = 9.0.0\n");
    put(L"scripts\\newer\\main.lua", "vh.notify('newer ran')\n");
    put(L"scripts\\noscript\\readme.txt", "not a mod\n");
    std::string marker = "C:\\Windows\\Temp\\vh-luatest-os-execute.txt";
    DeleteFileA(marker.c_str());
    put(L"scripts\\sandbox\\main.lua", R"(
local r = {}
local function try(name, f) local ok, e = pcall(f) r[#r + 1] = name .. "=" .. (ok and "allowed" or "blocked") end
try("os.execute", function() os.execute("echo x > C:\\Windows\\Temp\\vh-luatest-os-execute.txt") end)
try("io.open", function() io.open("C:\\Windows\\win.ini") end)
try("io.popen", function() io.popen("dir") end)
try("package.loadlib", function() package.loadlib("kernel32.dll", "*") end)
try("require", function() require("os") end)
try("debug", function() debug.getinfo(1) end)
try("dofile", function() dofile("x.lua") end)
try("loadfile", function() loadfile("x.lua") end)
try("bytecode", function() assert(load(string.dump(function() end))) end)
try("text load", function() assert(load("return 1"))() end)
try("parent folder", function() vh.write_file("../escape.txt", "x") end)
try("absolute path", function() vh.read_file("C:\\Windows\\win.ini") end)
try("subfolder", function() vh.write_file("sub\\x.txt", "x") end)
try("device", function() vh.write_file("CON", "x") end)
try("own file", function() vh.write_file("ok.txt", "fine") end)
try("unknown native", function() vh.native("ENTITY::NO_SUCH_NATIVE") end)
try("wrong argument count", function() vh.native("PLAYER::PLAYER_PED_ID", 1) end)
vh.notify("sandbox " .. table.concat(r, " "))
)");
    // A finalizer that calls the game when the state closes (a reload, or a DLL unload off the script thread).
    put(L"scripts\\zgc\\main.lua", "setmetatable({}, {__gc = function() vh.native('PLAYER::PLAYER_PED_ID') end})\n");
    put(L"scripts\\zloop\\main.lua", "vh.page('Loop'):action('Spin', function() while true do end end)\n");
    put(L"scripts\\zmem\\main.lua", "vh.page('Mem'):action('Eat', function() local t = {} for i = 1, 1e9 do t[i] = string.rep('x', 1000) .. i end end)\n");
    put(L"scripts\\zexec\\main.lua", "vh.on_frame(function() os.execute('echo x > C:\\\\Windows\\\\Temp\\\\vh-luatest-os-execute.txt') end)\n");

    FakeGame g;
    g.results[0x6471F11FF69D8A77ull] = {5, 6};  // PLAYER_PED_ID: entity 5:6
    float xyz[4] = {10.5f, -20.25f, 30.f, 0};
    uint64_t v2[2];
    memcpy(v2, xyz, 16);
    g.results[0x6C660BB25792A0F9ull] = {v2[0], v2[1]};  // GET_ENTITY_COORDS
    lh::Host h(g);

    // ---- load
    int running = h.loadAll(scripts);
    check("load: the mods with a main.lua are listed (not noscript)", h.mods().size() == 10, std::to_string(h.mods().size()));
    lh::Mod* alpha = find(h, "alpha");
    check("load: alpha runs, with its manifest", alpha && alpha->on && alpha->name == "Alpha Mod" && alpha->version == "1.2.3" &&
                                                  alpha->author == "Tester");
    check("load: alpha's main.lua ran", g.noted("alpha Alpha Mod 1.2.3 on 0.9.0"));
    check("load: alpha made 2 pages with its items", alpha && alpha->pages.size() == 2 && alpha->pages[0].items.size() == 11);
    check("load: a mod that needs a newer ViceHook is not run", !find(h, "newer")->on && !g.noted("newer ran") &&
                                                                 find(h, "newer")->error.find("needs ViceHook 9.0.0") != std::string::npos);
    check("load report: a mod that runs", g.logged("  Loaded  alpha"));
    check("load report: a mod that needs a newer ViceHook, and what to do",
          g.logged("  Refused  newer: it needs ViceHook 9.0.0") && g.logged("Get the newest ViceHook and run its install.bat"));
    check("load report: a mod with a mistake in its script, and what to do",
          g.logged("  Refused  delta: it has a mistake in its script (") && g.logged("send its author this line"));
    {
        CreateDirectoryW((g_root + L"\\unread").c_str(), nullptr);
        put(L"unread\\locked\\main.lua", "vh.notify('ran')\n");
        const HANDLE hold = CreateFileW((g_root + L"\\unread\\locked\\main.lua").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        FakeGame ug, mg;
        lh::Host uh(ug), mh(mg);
        uh.loadAll(g_root + L"\\unread");
        CloseHandle(hold);
        check("load report: a main.lua another program holds can't be read, not a mistake in it",
              ug.logged("  Refused  locked: it can't be read (locked/main.lua") && !ug.logged("a mistake in its script"));
        mh.setMemoryCap(64);
        mh.loadAll(g_root + L"\\unread");
        check("load report: a mod that gets no memory says so, not a mistake in it",
              mg.logged("  Refused  locked: it got no memory to run in") && !mg.logged("a mistake in its script"));
    }
    check("load: the log counts the mods", g.logged("Lua mods: ") && running == 7, std::to_string(running));
    check("load: the menu is told to build the pages", h.takeDirty());

    // ---- error isolation: file and line in the log, the mod alone turned off
    check("error: a syntax error turns delta off with file and line", !find(h, "delta")->on && g.logged("delta/main.lua:2:"));
    check("error: an error at load turns epsilon off with file and line", !find(h, "epsilon")->on && g.logged("epsilon/main.lua:3:"));
    check("error: the player is told", g.noted("Lua mod epsilon turned off: epsilon/main.lua:3:"));
    for (int i = 0; i < 5; i++) h.frame();
    check("error: gamma fails on its third frame, with file and line", !find(h, "gamma")->on && g.logged("gamma/main.lua:5: boom"));
    check("error: the log has a traceback", g.logged("stack traceback"));
    check("error: gamma's pages are gone from the menu", find(h, "gamma")->pages.empty());
    h.select(h.generation(), 0, 0, 4);  // alpha: Frames
    check("error: alpha still runs every frame", g.noted("frames 5"));

    // ---- the sandbox
    std::string box;
    for (auto& n : g.notes)
        if (n.rfind("sandbox ", 0) == 0) box = n;
    for (const char* blocked : {"os.execute", "io.open", "io.popen", "package.loadlib", "require", "debug", "dofile",
                                "loadfile", "bytecode", "parent folder", "absolute path", "subfolder", "device",
                                "unknown native", "wrong argument count"})
        check((std::string("sandbox blocks ") + blocked).c_str(), box.find(std::string(blocked) + "=blocked") != std::string::npos, box);
    check("sandbox allows a text chunk and the mod's own file",
          box.find("text load=allowed") != std::string::npos && box.find("own file=allowed") != std::string::npos);
    check("sandbox: nothing was written outside the mod folder", !exists(scripts + L"\\escape.txt") && !exists(g_root + L"\\escape.txt"));
    check("sandbox: the mod's own file is in its folder", exists(scripts + L"\\sandbox\\ok.txt"));
    check("sandbox: os.execute in a frame turns zexec off", !find(h, "zexec")->on && g.logged("zexec/main.lua:1:"));
    check("sandbox: os.execute never ran", !exists(std::wstring(marker.begin(), marker.end())));

    // ---- menu items, natives, hotkeys, files
    uint32_t gen = h.generation();
    h.select(gen, 0, 0, 0);
    h.select(gen, 0, 0, 0);
    check("item: an action runs", g.noted("ran 2"));
    *alpha->pages[0].items[1].on = true;
    h.select(gen, 0, 0, 1);
    check("item: a toggle gets its new state", g.noted("flag true"));
    check("item: a choice starts where the mod said", *alpha->pages[0].items[2].value == 1);
    *alpha->pages[0].items[2].value = 2;
    h.select(gen, 0, 0, 2);
    check("item: a choice gets its 1-based option", g.noted("picked 3"));
    check("item: a link names the other page", alpha->pages[0].items[3].kind == lh::Item::LINK && alpha->pages[0].items[3].page == 1);
    check("hotkey: F7 is bound", h.bound(VK_F7) && !h.bound(VK_F8));
    check("hotkey: F7 runs the mod's function", h.hotkey(VK_F7) && g.noted("F7 pressed"));
    g.calls.clear();
    h.select(gen, 0, 0, 7);  // Natives
    check("native: an entity and a vector come back", g.noted("at 10.5 -20.2 30.0 true"));
    check("native: the arguments are cells (entity: two, BOOL, float)",
          g.calls.size() == 3 && g.calls[1].second == std::vector<uint64_t>{5, 6, 1} &&
              g.calls[2].second.size() == 3 && g.calls[2].second[2] == 0x3FC00000ull);
    h.select(gen, 0, 0, 8);  // Spawn
    check("vehicles, peds: the shown name, or the model's", g.noted("shown Test car, Shown Car, addon_ped"));
    check("vehicles: the game's own and the add-on cars", g.noted("vehicles 2 Test car false addon_car F000000000000001 true"));
    check("peds: the game's own and the add-on peds", g.noted("peds 2 Test ped false addon_ped F000000000000002 true"));
    check("spawn, model and parts reach the game", g.noted("spawned Test car vehicle 2 parts true nil") && g.spawned.size() == 1);
    check("parts: the full list flag, remove_part, the game session",
          g.noted("full true removed true false session 1234567890"));
    check("change model: a ped key goes to the game, another key is refused, and back",
          g.noted("model true false back true") && g.changes == 1 && g.backs == 1);
    h.select(gen, 0, 0, 5);   // Save
    h.select(gen, 0, 0, 6);   // Load
    check("file: written and read back in the mod's folder", g.noted("file count=2") && exists(scripts + L"\\alpha\\data.txt"));
    h.select(gen, 0, 0, 9);   // Ask
    std::string title, start;
    check("ask_text: the menu is asked for a name", h.takeAsk(&title, &start) && title == "Name it" && start == "start");
    h.answer("My car");
    check("ask_text: the mod gets the text", g.noted("named My car"));
    h.select(gen, 0, 0, 10);  // Open
    size_t om, op;
    check("page:open and vh.back reach the menu", h.takeOpen(&om, &op) && om == 0 && op == 1 && h.takeBack());
    lh::Mod* loop = find(h, "zloop");
    h.select(gen, index(h, "zloop"), 0, 0);
    check("limit: an endless loop is stopped and the mod turned off, at its line", loop && !loop->on && g.logged("zloop/main.lua:1: ran too long"));
    lh::Mod* mem = find(h, "zmem");
    h.select(gen, index(h, "zmem"), 0, 0);
    check("limit: a mod that eats memory is turned off", mem && !mem->on && g.logged("not enough memory"));
    check("limit: alpha is still on", alpha->on);

    size_t before = g.calls.size();
    // ---- reload: a changed main.lua, its file kept; the old menu's items do nothing
    put(L"scripts\\alpha\\main.lua", "vh.notify('alpha v2 read ' .. vh.read_file('data.txt'))\nvh.page('Alpha v2'):info('new')\n");
    put(L"scripts\\gamma\\main.lua", "vh.notify('gamma fixed')\n");
    g.notes.clear();
    running = h.loadAll(scripts);
    check("reload: a closing mod's __gc does not reach the game", g.calls.size() == before);
    alpha = find(h, "alpha");
    check("reload: the new main.lua runs and reads the kept file", g.noted("alpha v2 read count=2"));
    check("reload: alpha's pages are the new ones", alpha->pages.size() == 1 && alpha->pages[0].title == "Alpha v2");
    check("reload: a fixed mod runs again", find(h, "gamma")->on && g.noted("gamma fixed"));
    check("reload: hotkeys of the old load are gone", !h.bound(VK_F7));
    g.notes.clear();
    h.select(gen, 0, 0, 0);
    check("reload: an item of the old menu does nothing", g.notes.empty() && h.generation() != gen);

    // ---- vh.draw, vh.texture, vh.text_width (a host of their own, so the counts above stay)
    std::wstring drawDir = g_root + L"\\drawing";
    CreateDirectoryW(drawDir.c_str(), nullptr);
    put(L"drawing\\hud\\icon.png", "not really a png");
    put(L"drawing\\hud\\main.lua", R"(
local icon, none = vh.texture("icon.png"), vh.texture("none.png")
vh.notify("textures " .. tostring(icon) .. " " .. tostring(none) .. " width " .. vh.text_width("abcd", 0.5))
vh.on_frame(function()
  vh.draw.rect(0.1, 0.2, 0.3, 0.4, 0x11223344)
  vh.draw.line(0.1, 0.2, 0.3, 0.4, 0.005, 0xFF8000FF)
  vh.draw.poly({0.1, 0.1, 0.2, 0.1, 0.15, 0.3}, 0x00FF00FF)
  vh.draw.text("hello", 0.5, 0.5, 0.04, 0xFFFFFFFF)
  vh.draw.text("right", 0.9, 0.5, 0.04, 0xFFFFFFFF, 2, 4)
  vh.draw.image(icon, 0.1, 0.1, 0.05)
  vh.draw.image(icon, 0.1, 0.1, 0.05, 0.08, 0.5)
end)
local r = {}
local function try(name, f) local ok = pcall(f) r[#r + 1] = name .. "=" .. (ok and "allowed" or "blocked") end
try("poly of 2 points", function() vh.draw.poly({0, 0, 1, 1}, 0xFF) end)
try("poly of 65 points", function() local t = {} for i = 1, 130 do t[i] = 0 end vh.draw.poly(t, 0xFF) end)
try("poly odd count", function() vh.draw.poly({0, 0, 1, 1, 1}, 0xFF) end)
try("poly not numbers", function() vh.draw.poly({0, 0, 1, "x", 1, 1}, 0xFF) end)
try("align 3", function() vh.draw.text("x", 0, 0, 0.1, 0xFF, 3) end)
try("font 6", function() vh.draw.text("x", 0, 0, 0.1, 0xFF, 0, 6) end)
try("colour not an integer", function() vh.draw.rect(0, 0, 1, 1, 0.5) end)
try("texture outside the folder", function() vh.texture("../icon.png") end)
try("texture in a subfolder", function() vh.texture("sub\\icon.png") end)
vh.notify("drawing " .. table.concat(r, " "))
local function both(a, b) return tostring(a) .. "/" .. tostring(b) end
vh.notify("game pictures " .. both(vh.texture("game-picture:GRID_SML_L_VEH_FLAMINGO")) .. " " ..
  both(vh.texture("game-picture:#0132d0f02d2ee1ee")) .. " " .. both(vh.texture("game-picture:SLOW")) .. " " ..
  both(vh.texture("game-picture:NONE")))
)");
    {
        FakeGame dg;
        lh::Host dh(dg);
        dh.loadAll(drawDir);
        dh.frame();
        check("draw: a mod's picture gets a texture id, a missing one nil, text_width the game's",
              dg.noted("textures 3 nil width 2.0"), dg.notes.empty() ? "" : dg.notes[0]);
        check("draw: rect", dg.drew("rect 0.10 0.20 0.30 0.40 11223344"));
        check("draw: line", dg.drew("line 0.10 0.20 0.30 0.40 0.005 FF8000FF"));
        check("draw: poly of 3 points", dg.drew("poly 3 0.10 0.30 00FF00FF"));
        check("draw: text left in font 0 by default", dg.drew("text hello 0.50 0.50 0.04 FFFFFFFF 0 0"));
        check("draw: text right-aligned in font 4", dg.drew("text right 0.90 0.50 0.04 FFFFFFFF 2 4"));
        check("draw: image with its aspect kept and full opacity by default", dg.drew("image 3 0.10 0.10 0.05 0.00 1.00"));
        check("draw: image stretched at half opacity", dg.drew("image 3 0.10 0.10 0.05 0.08 0.50"));
        std::string res;
        for (auto& n : dg.notes)
            if (n.rfind("drawing ", 0) == 0) res = n;
        for (const char* bad : {"poly of 2 points", "poly of 65 points", "poly odd count", "poly not numbers", "align 3",
                                "font 6", "colour not an integer", "texture outside the folder", "texture in a subfolder"})
            check((std::string("draw: refused: ") + bad).c_str(), res.find(std::string(bad) + "=blocked") != std::string::npos, res);
        check("draw: the mod is still on after its refused calls", dh.mods().size() == 1 && dh.mods()[0]->on);
        check("draw: vh.texture takes a game picture by name or key, says pending while the store opens, nil without one",
              dg.noted("game pictures 7/nil 8/nil nil/pending nil/no such picture"));
    }

    // ---- input: vh.key_down, key_pressed, on_key, pad, mouse, block_input
    std::wstring inDir = g_root + L"\\input";
    CreateDirectoryW(inDir.c_str(), nullptr);
    put(L"input\\keys\\main.lua", R"(
local seen = {}
vh.on_key(function(name, down) seen[#seen + 1] = name .. (down and "+" or "-") end)
vh.on_frame(function()
  vh.notify(string.format("frame K down %s pressed %s; F7 down %s", tostring(vh.key_down("K")), tostring(vh.key_pressed("k")),
    tostring(vh.key_down("F7"))))
  if #seen > 0 then vh.notify("keys " .. table.concat(seen, " ")) seen = {} end
end)
local keys = vh.page("Keys")
keys:action("Pad", function()
  local p = vh.pad()
  if not p then return vh.notify("no pad") end
  vh.notify(string.format("pad a %s b %s up %s lx %.2f ly %.2f lt %.2f rt %.2f buttons %d", tostring(p.a), tostring(p.b),
    tostring(p.up), p.lx, p.ly, p.lt, p.rt, p.buttons))
end)
keys:action("Mouse", function()
  local m = vh.mouse()
  vh.notify(string.format("mouse %.2f %.2f %s %s %s %s", m.x, m.y, tostring(m.inside), tostring(m.left), tostring(m.right),
    tostring(m.middle)))
end)
keys:action("Block", function()
  vh.block_input("keyboard") vh.block_input("pad") vh.block_input("W")
  vh.notify("unknown key " .. tostring(pcall(vh.block_input, "NOPE")) .. " " .. tostring(pcall(vh.key_down, "NOPE")))
end)
keys:action("Hold", function()
  local one = vh.block_pad("rs", "lb")
  local p = vh.pad()
  vh.notify("held " .. tostring(one) .. ", pad rs " .. tostring(p.rs) .. " lb " .. tostring(p.lb) .. " a " .. tostring(p.a))
  vh.block_pad("lt", "rt", "lstick", "rstick")
  vh.block_pad("up", "down", "left", "right", "back", "ls", "rb", "a", "b", "x", "y")
end)
keys:action("Hold wrong", function()
  for _, names in ipairs({{"nope"}, {"start"}, {"rs", "start"}, {"RS"}, {}}) do
    local ok, why = pcall(vh.block_pad, table.unpack(names))
    vh.notify("wrong " .. (names[2] or names[1] or "none") .. ": " .. tostring(ok) .. " " .. tostring(why))
  end
end)
keys:action("Hold old", function() vh.notify("old " .. table.concat({tostring(vh.block_pad("rs")), tostring(select(2, vh.block_pad("rs")))}, " ")) end)
)");
    {
        FakeGame ig;
        lh::Host ih(ig);
        ih.loadAll(inDir);
        auto last = [&](const char* prefix) {
            for (auto it = ig.notes.rbegin(); it != ig.notes.rend(); ++it)
                if (it->rfind(prefix, 0) == 0) return *it;
            return std::string();
        };
        ih.key('K', true, false);
        ih.frame();
        check("input: key_down and key_pressed in the frame after K went down",
              last("frame") == "frame K down true pressed true; F7 down false", last("frame"));
        check("input: on_key gets the key by its ViceMenu.ini name", last("keys") == "keys K+", last("keys"));
        ig.notes.clear();
        ih.frame();
        check("input: key_pressed only in that one frame, key_down while held",
              last("frame") == "frame K down true pressed false; F7 down false", last("frame"));
        ih.key('K', false, false);
        ih.key(VK_F7, true, true);  // the menu has it (open, or typing)
        ih.frame();
        check("input: on_key gets K going up, and nothing of a key the menu had", last("keys") == "keys K-", last("keys"));
        check("input: key_down still sees a key the menu had", last("frame") == "frame K down false pressed false; F7 down true",
              last("frame"));
        ih.select(ih.generation(), 0, 0, 0);
        check("input: pad is nil without a pad", last("no pad") == "no pad");
        ig.hasPad = true;
        ig.padState.buttons = 0x1000 | 0x0001;  // A, d-pad up
        ig.padState.thumbLX = 32767, ig.padState.thumbLY = -32768, ig.padState.leftTrigger = 255;
        ih.select(ih.generation(), 0, 0, 0);
        check("input: pad buttons, sticks -1..1, triggers 0..1",
              last("pad") == "pad a true b false up true lx 1.00 ly -1.00 lt 1.00 rt 0.00 buttons 4097", last("pad"));
        ih.select(ih.generation(), 0, 0, 1);
        check("input: mouse position and buttons", last("mouse") == "mouse 0.25 1.50 false true false true", last("mouse"));
        ih.select(ih.generation(), 0, 0, 2);
        check("input: block_input keyboard, pad and one key",
              ig.blocks.size() == 3 && ig.blocks[0] == std::make_pair(1u, 0) && ig.blocks[1] == std::make_pair(2u, 0) &&
                  ig.blocks[2] == std::make_pair(0u, static_cast<int>('W')));
        check("input: an unknown key name is an error", last("unknown key") == "unknown key false false", last("unknown key"));
        // vh.block_pad. The control: neither the calls above nor block_input("pad") held a button
        const size_t others = ig.blocks.size();
        check("input: nothing is held with vh.block_pad before a mod calls it", ig.padBlocks.empty());
        ig.padState.buttons = 0x0080 | 0x0100;  // RS and LB
        ih.select(ih.generation(), 0, 0, 3);
        const lh::Mod* km = ih.find("keys");
        const std::string owner = km ? km->name : "?";
        check("input: block_pad holds RS and LB under the mod's name, the triggers and sticks, and every other button",
              ig.padBlocks.size() == 3 && ig.padBlocks[0] == std::make_pair(owner, 0x0180u) &&
                  ig.padBlocks[1] == std::make_pair(owner, 0xF0000u) && ig.padBlocks[2] == std::make_pair(owner, 0xF26Fu),
              ig.padBlocks.empty() ? "nothing held" : ig.padBlocks[0].first.c_str());
        check("input: vh.pad still sees the buttons block_pad holds", last("held") == "held true, pad rs true lb true a false", last("held"));
        check("input: block_pad doesn't touch block_input", ig.blocks.size() == others);
        ig.padBlocks.clear();
        ih.select(ih.generation(), 0, 0, 4);
        check("input: block_pad's error names an unknown name",
              last("wrong nope").find("wrong nope: false") == 0 && last("wrong nope").find("unknown pad name \"nope\"") != std::string::npos &&
                  last("wrong RS").find("unknown pad name \"RS\"") != std::string::npos, last("wrong nope"));
        check("input: block_pad's error names start, alone or after a good name, and nothing is held",
              ig.padBlocks.empty() && last("wrong start").find("wrong start: false") == 0 && last("wrong start").find("\"start\"") != std::string::npos,
              last("wrong start"));
        check("input: block_pad with no name is an error", last("wrong none").find("wrong none: false") == 0, last("wrong none"));
        ig.padBlockAnswer = -2;
        ih.select(ih.generation(), 0, 0, 5);
        check("input: block_pad on a ViceHook without it gives nil and why", last("old") == "old nil needs a newer ViceHook", last("old"));
    }

    // ---- built-in mods (addBuiltin): loaded from memory, a folder of the same name replaces one, vh.store makes its folder
    {
        std::wstring bDir = g_root + L"\\builtin";
        CreateDirectoryW(bDir.c_str(), nullptr);
        static const char kManifest[] = "name = Clock\nversion = 1.0.0\n";
        static const char kMain[] = "vh.page('Clock'):action('Tick', function() end)\nvh.store.set('n', 1)\nvh.notify('built in')\n";
        FakeGame bg;
        lh::Host bh(bg);
        bh.addBuiltin("clock", kManifest, kMain);
        bh.addBuiltin("other", kManifest, "vh.notify('other built in')\n");
        put(L"builtin\\other\\main.lua", "vh.notify('other from its folder')\n");
        const int bRunning = bh.loadAll(bDir);
        lh::Mod* clock = bh.find("clock");
        lh::Mod* other = bh.find("other");
        check("built-in: loads from memory, with its manifest's name, and keeps its store in scripts\\clock",
              bRunning == 2 && clock && clock->builtin() && clock->name == "Clock" && clock->pages.size() == 1 &&
                  bg.noted("built in") && exists(bDir + L"\\clock\\store.json"));
        check("built-in: a folder of its name runs in its place", other && !other->builtin() && bg.noted("other from its folder") &&
                                                                     !bg.noted("other built in", true));
        bh.setOff({"clock"});
        bh.loadAll(bDir);
        clock = bh.find("clock");
        check("off: a mod switched off is listed, its manifest read, and not run", clock && !clock->on && clock->switchedOff &&
                                                                                    clock->name == "Clock" && clock->pages.empty());
        bh.setOff({});
        bh.loadAll(bDir);
        check("off: switched on again, it runs", bh.find("clock") && bh.find("clock")->on);
        bh.setAside([](const std::string& f) { return std::string(f == "clock" ? "safe mode is on" : ""); });
        bh.loadAll(bDir);
        const auto* held = bh.find("clock");
        check("aside: a mod ViceHook leaves out is listed with the reason and not run, the others run",
              held && !held->on && held->switchedOff && held->aside && held->error == "safe mode is on" && bh.find("other") &&
                  bh.find("other")->on);
        bh.setAside(nullptr);
        bh.loadAll(bDir);
        check("aside: let back in, it runs", bh.find("clock") && bh.find("clock")->on && !bh.find("clock")->aside);
    }

    // ---- time: vh.after, vh.every, vh.cancel, vh.wait, vh.game_time
    std::wstring timeDir = g_root + L"\\time";
    CreateDirectoryW(timeDir.c_str(), nullptr);
    put(L"time\\clock\\main.lua", R"(
vh.after(100, function() vh.notify("after 100") end)
local n = 0
local id = vh.every(50, function() n = n + 1 vh.notify("every " .. n) end)
vh.after(0, function()
  vh.notify("step 1")
  vh.wait(200)
  vh.notify("step 2 at " .. vh.ticks())
  vh.wait()
  vh.notify("step 3 at " .. vh.ticks())
end)
vh.page("Clock"):action("Stop", function() vh.notify("cancel " .. tostring(vh.cancel(id)) .. " " .. tostring(vh.cancel(id))) end)
vh.notify("wait outside " .. tostring(pcall(vh.wait, 10)))
vh.notify("game time " .. vh.game_time())
vh.notify("bad times " .. tostring(pcall(vh.every, 0, print)) .. " " .. tostring(pcall(vh.after, -1, print)))
)");
    put(L"time\\later\\main.lua", "vh.after(10, function()\n  vh.wait(10)\n  error('late boom')\nend)\n");
    put(L"time\\spin\\main.lua", "vh.after(0, function() vh.wait(5) while true do end end)\n");
    {
        FakeGame tg;
        tg.results[0x582C0998B0981713ull] = {123456};
        lh::Host th(tg);
        th.loadAll(timeDir);
        auto count = [&](const std::string& s) {
            int c = 0;
            for (auto& n : tg.notes) c += n == s;
            return c;
        };
        check("time: vh.wait outside a timer is an error", tg.noted("wait outside false"));
        check("time: vh.game_time is the game's timer", tg.noted("game time 123456"));
        check("time: every 0 ms and a negative time are errors", tg.noted("bad times false false"));
        th.frame();  // the frame the mods load in
        th.frame();  // now 1000: after(0) runs to its wait
        check("time: after(0) runs in the next frame and stops at vh.wait", tg.noted("step 1") && !tg.noted("step 2", true));
        tg.now = 1060, th.frame();
        check("time: every(50) ran once at 1060, after(100) not yet", count("every 1") == 1 && !tg.noted("after 100"));
        tg.now = 1100, th.frame();
        check("time: after(100) ran once", count("after 100") == 1 && tg.noted("every 2"));
        tg.now = 1200, th.frame();
        check("time: vh.wait(200) went on at 1200", tg.noted("step 2 at 1200") && !tg.noted("step 3", true));
        tg.now = 1201, th.frame();
        check("time: vh.wait() goes on in the next frame", tg.noted("step 3 at 1201"));
        tg.now = 1300, th.frame();
        check("time: after ran only once", count("after 100") == 1);
        check("time: a timer's error turns its mod off with file and line, after its wait",
              !th.mods()[1]->on && tg.logged("later/main.lua:3: late boom"));
        check("time: an endless loop in a timer, after a wait, is stopped and its mod turned off",
              !th.mods()[2]->on && tg.logged("spin/main.lua:1: ran too long"));
        check("time: the other mod runs on", th.mods()[0]->on);
        th.select(th.generation(), 0, 0, 0);
        check("time: vh.cancel stops an every timer, and says false the second time", tg.noted("cancel true false"));
        const size_t everies = tg.notes.size();
        tg.now = 2000, th.frame();
        check("time: a cancelled timer stays quiet", tg.notes.size() == everies);
    }

    std::wstring zeroDir = g_root + L"\\zero";
    CreateDirectoryW(zeroDir.c_str(), nullptr);
    put(L"zero\\parts\\main.lua", R"(
vh.after(0, function()
  vh.notify("part 1") vh.wait(0)
  vh.notify("part 2") vh.wait(0)
  vh.notify("part 3")
end)
vh.on("go", function() vh.after(0, function() vh.notify("after event") end) end)
vh.on_key(function(_, down) if down then vh.after(0, function() vh.notify("after key") end) end end)
vh.hotkey("F7", function() vh.after(0, function() vh.notify("after hotkey") end) end)
vh.page("Zero"):action("Go", function() vh.after(0, function() vh.notify("after item") end) end)
)");
    {
        FakeGame zg;  // its clock stands still: only the frames count
        lh::Host zh(zg);
        zh.loadAll(zeroDir);
        zh.frame();
        check("time: a vh.after(0) made while the mod loads runs in the next frame", !zg.noted("part 1", true));
        zh.frame();
        const bool one = zg.noted("part 1") && !zg.noted("part 2", true);
        zh.frame();
        const bool two = zg.noted("part 2") && !zg.noted("part 3", true);
        zh.frame();
        check("time: every vh.wait(0) in a timer goes on in the next frame, the first one too", one && two && zg.noted("part 3"),
              std::to_string(one) + " " + std::to_string(two));
        zh.event("go", "{}");
        zh.key('K', true, false);
        zh.frame();
        const bool early = zg.noted("after event", true) || zg.noted("after key", true);
        zh.frame();
        check("time: vh.after(0) in an event or key handler runs in the next frame",
              !early && zg.noted("after event") && zg.noted("after key"), early ? "in the same frame" : "");
        zh.select(zh.generation(), 0, 0, 0);  // the menu runs its items and hotkeys just before frame(), in the same frame
        zh.hotkey(VK_F7);
        zh.frame();
        const bool soon = zg.noted("after item", true) || zg.noted("after hotkey", true);
        zh.frame();
        check("time: vh.after(0) in a menu item or a hotkey runs in the next frame",
              !soon && zg.noted("after item") && zg.noted("after hotkey"), soon ? "in the same frame" : "");
        put(L"zero\\parts\\main.lua", "vh.after(0, function() vh.notify('after reload') end)\n");
        zg.now += 600, zh.frame();  // reloads the mod first
        const bool reloaded = zg.logged("parts reloaded"), same = zg.noted("after reload", true);
        zh.frame();
        check("time: a mod reloaded at the start of a frame gets its vh.after(0) in the next one",
              reloaded && !same && zg.noted("after reload"), same ? "in the same frame" : "");
    }

    // ---- vh.json and events: vh.on, vh.off, vh.emit
    std::wstring evDir = g_root + L"\\events";
    CreateDirectoryW(evDir.c_str(), nullptr);
    put(L"events\\json\\main.lua", R"(
local e = vh.json.encode
vh.notify("enc " .. e({1, 2, "x"}) .. " " .. e({}) .. " " .. e(true) .. " " .. e(nil) .. " " .. e(1.5) .. " " .. e(3.0) ..
  " " .. e("a\"b\n\1") .. " " .. e({k = {1}}))
local t = vh.json.decode('{"a":[1,2.5,"s\\u00e9\\ud83d\\ude00",true,null,{"b":{}}],"n":-3e2}')
vh.notify(string.format("dec %d %s %s %s %s %s %s", t.a[1], tostring(t.a[2]), t.a[3], tostring(t.a[4]), tostring(t.a[5]),
  type(t.a[6].b), tostring(t.n)))
local bad = {}
for _, s in ipairs({"{", "[1,]", "{'a':1}", "1 2", "\"\\x\"", "nul", "\"\\ud800\"", string.rep("[", 70) .. string.rep("]", 70)}) do
  local v, why = vh.json.decode(s)
  bad[#bad + 1] = (v == nil and why and "nil" or "?")
end
vh.notify("badjson " .. table.concat(bad, ","))
local enc = {}
for _, v in ipairs({function() end, {[1] = 1, [3] = 3}, {1, x = 2}, 0/0}) do enc[#enc + 1] = tostring(pcall(e, v)) end
local deep = {} local d = deep for i = 1, 70 do d[1] = {} d = d[1] end
enc[#enc + 1] = tostring(pcall(e, deep))
vh.notify("bad enc " .. table.concat(enc, ","))
)");
    put(L"events\\talk\\main.lua", R"(
local got = {}
local ping = vh.on("ping", function(name, v) got[#got + 1] = name .. ":" .. vh.json.encode(v) end)
vh.on("*", function(name, v) if name ~= "ping" and name ~= "mod_loaded" then got[#got + 1] = "*" .. name .. ":" .. (type(v) == "table" and "table" or tostring(v)) end end)
vh.on("mod_loaded", function(_, v) got[#got + 1] = "loaded " .. v.mod end)
vh.on_frame(function() if #got > 0 then vh.notify("got " .. table.concat(got, " ")) got = {} end end)
local p = vh.page("Talk")
p:action("Ping", function() vh.notify("emit " .. tostring(vh.emit("ping", {n = 1, list = {"a"}}))) end)
p:action("Off", function() vh.notify("off " .. tostring(vh.off(ping)) .. " " .. tostring(vh.off(ping))) end)
p:action("Bad", function()
  vh.notify("bad emit " .. tostring(pcall(vh.emit, "*")) .. " " .. tostring(pcall(vh.emit, "x y")) .. " " ..
    tostring(pcall(vh.emit, "big", string.rep("x", 40000))) .. " " .. tostring(pcall(vh.on, "", print)))
end)
)");
    {
        FakeGame eg;
        lh::Host eh(eg);
        eh.loadAll(evDir);
        auto last = [&](const char* prefix) {
            for (auto it = eg.notes.rbegin(); it != eg.notes.rend(); ++it)
                if (it->rfind(prefix, 0) == 0) return *it;
            return std::string();
        };
        check("json: encode lists, an empty table, values, floats that stay floats, escapes, objects",
              last("enc") == "enc [1,2,\"x\"] [] true null 1.5 3.0 \"a\\\"b\\n\\u0001\" {\"k\":[1]}", last("enc"));
        check("json: decode objects, lists, numbers, \\u escapes with a surrogate pair, true, null, nesting",
              last("dec") == "dec 1 2.5 s\xC3\xA9\xF0\x9F\x98\x80 true nil table -300.0", last("dec"));
        check("json: bad JSON gives nil and a reason, never an error (8 kinds, 70 deep among them)",
              last("badjson") == "badjson nil,nil,nil,nil,nil,nil,nil,nil", last("badjson"));
        check("json: a function, a list with a hole, mixed keys, nan and 70 deep are errors to encode",
              last("bad enc") == "bad enc false,false,false,false,false", last("bad enc"));
        check("events: a mod with a \"*\" handler wants the mission events (ViceMenu subscribes them for it)",
              eh.wantsEvent("mission_started") && eh.wantsEvent("mission_ended"));
        {
            FakeGame ng;
            lh::Host none(ng);
            check("events: with no handlers, no mod wants the mission events", !none.wantsEvent("mission_started"));
        }
        eh.frame();
        check("events: mod_loaded reaches the mods (without a bus, from the host itself)",
              last("got") == "got loaded json loaded talk", last("got"));
        eh.select(eh.generation(), 1, 0, 0);
        check("events: vh.emit without a bus still reaches this host's mods, and says true", last("emit") == "emit true");
        eh.frame();
        check("events: vh.on gets the name and the payload as a Lua value", last("got") == "got ping:{\"list\":[\"a\"],\"n\":1}" ||
              last("got") == "got ping:{\"n\":1,\"list\":[\"a\"]}", last("got"));
        eh.event("wanted_changed", "{\"level\":2,\"was\":0}");
        eh.event("plain", "not json");
        eh.frame();
        check("events: from the bus to \"*\": a JSON payload decoded, other text as it is",
              last("got") == "got *wanted_changed:table *plain:not json", last("got"));
        eh.select(eh.generation(), 1, 0, 1);
        check("events: vh.off once", last("off") == "off true false");
        eh.select(eh.generation(), 1, 0, 0);
        eh.frame();
        check("events: an off handler is not called", last("got") != "got ping:{\"list\":[\"a\"],\"n\":1}" || eg.notes.back().rfind("got", 0) != 0);
        eh.select(eh.generation(), 1, 0, 2);
        check("events: \"*\" or a bad name can't be emitted, a payload over 32 KiB is refused, an empty name to vh.on",
              last("bad emit") == "bad emit false false false false", last("bad emit"));
        eg.bus = true;
        eh.select(eh.generation(), 1, 0, 0);
        check("events: with a bus, vh.emit sends the name and JSON to it", last("emit") == "emit true" && !eg.emitted.empty() &&
              eg.emitted.back().rfind("ping {", 0) == 0, eg.emitted.empty() ? "" : eg.emitted.back());
        eh.loadAll(evDir);
        check("events: a reload sends mods_reloading, then mod_loaded for each mod, onto the bus",
              eg.emitted.size() >= 4 && eg.emitted[eg.emitted.size() - 3] == "mods_reloading {}" &&
                  eg.emitted.back() == "mod_loaded {\"mod\":\"talk\"}", eg.emitted.back());
    }

    // ---- vh.store: values in store.json survive a reload and a restart; a bad file never stops the mod
    std::wstring stDir = g_root + L"\\store";
    CreateDirectoryW(stDir.c_str(), nullptr);
    put(L"store\\keep\\main.lua", R"(
local n = vh.store.get("runs", 0) + 1
vh.store.set("runs", n)
vh.store.set("cfg", {speed = 2, list = {1, 2}, name = "x"})
local cfg = {a = 1}
vh.store.set("copy", cfg)
cfg.a = 2
vh.store.set("gone", true)
vh.store.delete("gone")
vh.notify(string.format("runs %d cfg %d %d %s missing %s %s copy %d gone %s", n, vh.store.get("cfg").speed,
  vh.store.get("cfg").list[2], vh.store.get("cfg").name, tostring(vh.store.get("missing")), vh.store.get("missing", "def"),
  vh.store.get("copy").a, tostring(vh.store.get("gone"))))
vh.notify("store errors " .. tostring(pcall(vh.store.set, "f", print)) .. " " .. tostring(pcall(vh.store.set, "", 1)) ..
  " " .. tostring(pcall(vh.store.get, string.rep("k", 257))))
)");
    {
        auto runs = [&](FakeGame& g) {
            for (auto it = g.notes.rbegin(); it != g.notes.rend(); ++it)
                if (it->rfind("runs ", 0) == 0) return *it;
            return std::string();
        };
        FakeGame sg;
        {
            lh::Host sh(sg);
            sh.loadAll(stDir);
            check("store: set and get, a default, a copy is stored, delete",
                  runs(sg) == "runs 1 cfg 2 2 x missing nil def copy 1 gone nil", runs(sg));
            check("store: a function, an empty key and a 257-byte key are errors",
                  sg.noted("store errors false false false"));
            sh.loadAll(stDir);
            check("store: values survive Reload Lua mods", runs(sg).rfind("runs 2 ", 0) == 0, runs(sg));
        }
        lh::Host sh2(sg);
        sh2.loadAll(stDir);
        check("store: values survive a restart (a new host)", runs(sg).rfind("runs 3 ", 0) == 0, runs(sg));
        put(L"store\\keep\\store.json", "{\"runs\": 41, broken");
        sh2.loadAll(stDir);
        check("store: a broken store.json is kept as store.json.bad, the mod still loads with an empty store",
              runs(sg).rfind("runs 1 ", 0) == 0 && sh2.mods()[0]->on && exists(stDir + L"\\keep\\store.json.bad") &&
                  sg.logged("store.json could not be read"), runs(sg) + " / " + sh2.mods()[0]->error);
        put(L"store\\keep\\store.json", "[1, 2]");
        sh2.loadAll(stDir);
        check("store: a store.json that is not an object is set aside too", runs(sg).rfind("runs 1 ", 0) == 0, runs(sg));
    }
    // another program has store.json open: every call is an error, nothing is saved over it, and a later call reads it
    {
        const std::wstring lkDir = g_root + L"\\storelock", file = lkDir + L"\\held\\store.json";
        CreateDirectoryW(lkDir.c_str(), nullptr);
        put(L"storelock\\held\\main.lua", R"(
function try()
  local ok, why = pcall(vh.store.set, "new", 1)
  vh.notify("set " .. tostring(ok) .. " " .. tostring(why) .. " get " .. tostring((pcall(vh.store.get, "old", 0))) ..
    " clear " .. tostring((pcall(vh.store.clear))))
end
function again() vh.store.set("new", 2) vh.notify("again " .. tostring(vh.store.get("old"))) end
local n = 0
vh.on_frame(function() n = n + 1 if n == 1 then try() elseif n == 2 then again() end end)
)");
        put(L"storelock\\held\\store.json", "{\"old\":41}");
        auto read = [&] {
            std::string s;
            if (FILE* f = _wfopen(file.c_str(), L"rb")) {
                char b[256];
                s.assign(b, fread(b, 1, sizeof(b), f));
                fclose(f);
            }
            return s;
        };
        FakeGame kg;
        lh::Host kh(kg);
        kh.loadAll(lkDir);
        HANDLE held = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        kh.frame();
        CloseHandle(held);
        check("store: a store.json another program has open is an error that says so, and stays as it was",
              held != INVALID_HANDLE_VALUE && read() == "{\"old\":41}" && kg.noted("set false") &&
                  kg.noted("another program has it open") && kg.noted("get false clear false"),
              read() + " / " + (kg.notes.empty() ? "" : kg.notes[0]) + " / " + kh.mods()[0]->error);
        kh.frame();
        const std::string after = read();
        check("store: the next call reads it again and keeps what it had", kg.noted("again 41") &&
              after.find("\"old\":41") != std::string::npos && after.find("\"new\":2") != std::string::npos, after);
        for (const bool good : {false, true}) {  // the load after the wait can fail by itself: the log says "can be read now" only when it ran
            put(L"storelock\\held\\main.lua", good ? "vh.store.get('old')\n" : "vh.store.get('old')\nerror('other')\n");
            FakeGame rg;
            lh::Host rh(rg);
            held = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            rh.loadAll(lkDir);
            CloseHandle(held);
            for (int i = 0; i < 4; i++) rg.now += 600, rh.frame();
            check(good ? "store: the log says when the mod runs again" : "store: a second load that fails is not logged as loaded again",
                  rh.mods()[0]->on == good && rg.logged("loaded again: store.json can be read now") == good, rh.mods()[0]->error);
            check(good ? "store: and it doesn't say that load failed" : "store: the log says that second load failed",
                  rg.logged("was loaded again after its store.json wait, and did not load") == !good, rh.mods()[0]->error);
        }
        // read in main.lua: the mod is turned off, and loaded again when the file can be read within 5 seconds
        for (const bool late : {false, true}) {
            put(L"storelock\\held\\main.lua", "local old = vh.store.get('old')\nvh.on_frame(function() vh.notify('alive ' .. old) end)\n");
            FakeGame rg;
            lh::Host rh(rg);
            held = CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            rh.loadAll(lkDir);
            const bool off = !rh.mods()[0]->on;
            for (int i = 0; i < (late ? 14 : 4); i++) rg.now += 600, rh.frame();
            const bool still = !rh.mods()[0]->on;
            CloseHandle(held);
            for (int i = 0; i < 4; i++) rg.now += 600, rh.frame();
            const auto lines = std::count_if(rg.logs.begin(), rg.logs.end(), [](const std::string& s) { return s.find("turned off") != std::string::npos; });
            check(late ? "store: a mod whose store.json stays in use for longer stays off" : "store: a mod turned off by a store.json in use runs once it can be read",
                  off && still && lines == 1 && rh.mods()[0]->on == !late && rg.noted("alive 41") == !late, rh.mods()[0]->error);
        }
    }

    std::wstring bigDir = g_root + L"\\bigstore";
    CreateDirectoryW(bigDir.c_str(), nullptr);
    put(L"bigstore\\big\\main.lua", R"(
local mb = string.rep("x", 1 << 20)
vh.store.set("a", mb)
vh.store.set("b", "small")
local ok, why = pcall(vh.store.set, "b", string.rep(mb, 4))
vh.notify("big " .. tostring(ok) .. " " .. tostring(why))
vh.notify("new key " .. tostring(pcall(vh.store.set, "c", string.rep(mb, 4))))
vh.notify("kept " .. #vh.store.get("a") .. " " .. #vh.store.get("b") .. " " .. tostring(vh.store.get("c")))
vh.notify("next set " .. tostring(pcall(vh.store.set, "d", 1)) .. " " .. tostring(vh.store.get("d")))
vh.store.set("t", {n = 1, list = {1, 2}})
local function kept() local t = vh.store.get("t") return t.n .. " " .. #t.list .. " " .. type(t.more) end
local t = vh.store.get("t")
t.n, t.list[3] = 2, 3
vh.notify("in place " .. kept())
t.more = string.rep(mb, 4)
vh.notify("in place big " .. tostring(pcall(vh.store.set, "t", t)) .. " " .. kept())
t.more = print
vh.notify("in place function " .. tostring(pcall(vh.store.set, "t", t)) .. " " .. kept())
t.more = true
vh.notify("in place good " .. tostring(pcall(vh.store.set, "t", t)) .. " " .. kept())
local page = vh.page("Big")
page:action("Delete", function() vh.notify("delete " .. tostring(pcall(vh.store.delete, "b")) .. " " .. tostring(vh.store.get("b"))) end)
page:action("Clear", function() vh.notify("clear " .. tostring(pcall(vh.store.clear)) .. " " .. #vh.store.keys()) end)
)");
    put(L"bigstore\\two\\main.lua", R"(
vh.store.set("settings", {a = false, b = false})
local function told() local s = vh.store.get("settings") vh.notify("two pages " .. tostring(s.a) .. " " .. tostring(s.b)) end
vh.settings({{key = "a", label = "A", default = false}}, told)
vh.settings({{key = "b", label = "B", default = false}}, told)
)");
    {
        FakeGame bg;
        lh::Host bh(bg);
        bh.loadAll(bigDir);
        std::string all;
        for (auto& n : bg.notes) all += n.substr(0, 80) + " / ";
        check("store: a set past 4 MB is an error", bg.noted("big false") && bg.noted("over 4 MB") && bg.noted("new key false"), all);
        check("store: the refused value is not kept, and the next set works", bg.noted("kept 1048576 5 nil") && bg.noted("next set true 1"), all);
        check("store: a table from get is a copy, so a change to it is kept only by a set that works",
              bg.noted("in place 1 2 nil") && bg.noted("in place big false 1 2 nil") && bg.noted("in place function false 1 2 nil") &&
                  bg.noted("in place good true 2 3 boolean"), all);
        const std::wstring block = bigDir + L"\\big\\store.json.tmp";  // a folder in the way: nothing can be written
        auto pick = [&](size_t item) { bh.select(bh.generation(), 0, 0, item); return bg.notes.back(); };
        CreateDirectoryW(block.c_str(), nullptr);
        std::string del = pick(0), clear = pick(1);
        check("store: a delete or a clear that can't be written keeps the values", del == "delete false small" && clear == "clear false 4", del + " / " + clear);
        RemoveDirectoryW(block.c_str());
        for (size_t p = 0; p < 2; p++) *bh.find("two")->pages[p].items[0].on = true, bh.select(bh.generation(), 1, p, 0);
        check("settings: two settings pages of a mod both keep their values", bg.noted("two pages true true"), bg.notes.back());
        del = pick(0), clear = pick(1);
        check("store: a delete and a clear that are written still work", del == "delete true nil" && clear == "clear true 0", del + " / " + clear);
    }

    // ---- vh.config and vh.log_file (B87): each mod its own config.ini and mod.log; the default's type picks the reading
    struct ConfigGame : FakeGame {
        std::map<std::string, std::string> inis;
        std::vector<std::pair<std::string, std::string>> lines;
        bool has = true, takes = true;
        int configGet(const std::string& path, const char* section, const char* key, std::string* out) override {
            return has ? vm::iniFind(vm::Ini::parse(inis[path]), section, key, out) : -1;
        }
        int configSet(const std::string& path, const char* section, const char* key, const char* value) override {
            if (!has || !takes) return has ? 0 : -1;
            const std::string v = value ? value : "";
            return inis[path] = vm::iniSet(inis[path], section, key, value ? &v : nullptr), 1;
        }
        int modLog(const std::string& path, const std::string& text) override {
            if (has && takes) lines.push_back({path, text});
            return has ? takes : -1;
        }
        std::string ini(const char* folder) const {
            for (auto& i : inis)
                if (i.first.find(std::string("\\") + folder + "\\config.ini") != std::string::npos) return i.second;
            return "none";
        }
    };
    CreateDirectoryW((g_root + L"\\config").c_str(), nullptr);
    put(L"config\\one\\manifest.ini", "name = One\nversion = 1.0.0\n");
    put(L"config\\one\\main.lua", R"(
local c = vh.config
local function show(...)
  local t = table.pack(...)
  for i = 1, t.n do t[i] = math.type(t[i]) == "float" and string.format("%.17g f", t[i]) or tostring(t[i]) end
  return table.concat(t, "|")
end
vh.notify("read " .. show(c.get("car", "speed", 5), c.get("CAR", "Speed"), c.get("car", "speed", 0.5), c.get("car", "grip", 1),
  c.get("car", "colour", 1), c.get("car", "flags", 0.5), c.get("car", "on", false), c.get("car", "colour", true)))
vh.notify("none " .. show(c.get("car", "none"), c.get("car", "none", 7), c.get(nil, "none", "x"), c.get("no", "speed", false),
  c.get("a]b", "speed", 3), c.get(nil, "top", 0)))
vh.notify("set " .. show(c.set("car", "speed", 80), c.set("car", "grip", 0.1), c.set("car", "on", false), c.set("car", "colour", nil),
  c.set("new", "name", "Vinny's")))
vh.notify("back " .. show(c.get("car", "speed", 5), c.get("car", "grip", 1), c.get("car", "on", true), c.get("car", "colour", "gone")))
vh.notify("bad " .. show(c.set("car", "a=b", 1)) .. " " .. show(c.set("car", "a", "x\ny")) .. " " .. show(c.set("car", "a", "x ; y")) ..
  " " .. show(c.set("car", "a", 0 / 0)) .. " " .. show(c.set("car", "a", "x\0y")))
vh.notify("errors " .. show(pcall(c.set, "car", "a") == false, pcall(c.set, "car", "a", {}) == false, pcall(c.get, "car") == false,
  pcall(c.get, "car", "a", {}) == false))
vh.notify("log " .. show(vh.log_file("hello", 1, true)))
)");
    put(L"config\\three\\main.lua", "for i, v in ipairs({100000.0, 0.00001, -2.5, 1e20, 0.0}) do vh.config.set('', 'n' .. i, v) end\n");
    put(L"config\\two\\main.lua", "vh.config.set('car', 'speed', 1)\nvh.log_file('from two')\n");
    {
        auto last = [](const FakeGame& g, const char* head) {
            for (auto it = g.notes.rbegin(); it != g.notes.rend(); ++it)
                if (it->rfind(head, 0) == 0) return *it;
            return std::string("none");
        };
        const std::string kIni = "top = 4\r\n; mine\r\n[car]\r\nspeed = 60 ; km/h\r\ngrip = 1.25\r\ncolour = red\r\nflags = 0x10\r\non = yes\r\nON = true\r\n";
        const std::string kNoValue = "nil|not a value an .ini can hold: no line breaks, no space at either end, no ; at the start or after a space";
        ConfigGame g;
        lh::Host h(g);
        const std::wstring cfgDir = g_root + L"\\config";
        char dir[MAX_PATH * 3];
        WideCharToMultiByte(CP_UTF8, 0, cfgDir.c_str(), -1, dir, sizeof(dir), nullptr, nullptr);
        const std::string one = std::string(dir) + "\\one\\", two = std::string(dir) + "\\two\\";
        g.inis[one + "config.ini"] = kIni;
        h.loadAll(cfgDir);
        check("config: a number for a number default, text for none, a wrong kind of text gives the default",
              last(g, "read ") == "read 60|60|60 f|1.25 f|1|16 f|true|true", last(g, "read "));
        check("config: a key or section that isn't there gives the default, a key before the first section reads",
              last(g, "none ") == "none nil|7|x|false|3|4", last(g, "none "));
        check("config: set gives true for a number, a boolean, text and nil", last(g, "set ") == "set true|true|true|true|true", last(g, "set "));
        check("config: what was set reads back", last(g, "back ") == "back 80|0.10000000000000001 f|false|gone", last(g, "back "));
        check("config: set changes its keys only, comments and order stay",
              g.ini("one") == "top = 4\r\n; mine\r\n[car]\r\nspeed = 80 ; km/h\r\ngrip = 0.1\r\nflags = 0x10\r\non = yes\r\nON = 0\r\n\r\n[new]\r\nname=Vinny's\r\n",
              g.ini("one"));
        check("config: names and values an .ini can't hold give nil and why",
              last(g, "bad ") == "bad nil|not a section and key an .ini can hold " + kNoValue + " " + kNoValue + " nil|the number is not finite " + kNoValue,
              last(g, "bad "));
        check("config: no value, a table, no key, a table default are errors", last(g, "errors ") == "errors true|true|true|true", last(g, "errors "));
        check("config: two mods have a config.ini and a mod.log each, manifest.ini isn't one",
              g.ini("two") == "[car]\r\nspeed=1\r\n" && g.inis.size() == 3 && g.lines.size() == 2 && g.lines[0].first == one + "mod.log" &&
                  g.lines[0].second == "hello\t1\ttrue" && g.lines[1].first == two + "mod.log" && g.lines[1].second == "from two" &&
                  last(g, "log ") == "log true", last(g, "log "));
        check("config: a decimal number is written without an exponent, unless it is very large or small",
              g.ini("three") == "n1=100000\r\nn2=0.00001\r\nn3=-2.5\r\nn4=1e+20\r\nn5=0\r\n", g.ini("three"));
        g.takes = false;
        h.loadAll(cfgDir);
        check("config: a refused save and a refused line give nil and why",
              last(g, "set ") == "set nil|nil|nil|nil|nil|config.ini is not UTF-8 text, or over 4 MB" &&
                  last(g, "log ") == "log nil|too many lines wait to be written, or this one is over 1 MB", last(g, "set ") + " / " + last(g, "log "));
        g.takes = true, g.has = false;
        h.loadAll(cfgDir);
        check("config: a ViceHook without the exports gives the defaults, and nil and \"needs a newer ViceHook\"",
              last(g, "back ") == "back 5|1|true|gone" && last(g, "log ") == "log nil|needs a newer ViceHook", last(g, "back ") + " / " + last(g, "log "));
    }

    // ---- require (the mod's folder, then scripts\lib) and vh.exports / vh.import between mods
    std::wstring rqDir = g_root + L"\\require";
    CreateDirectoryW(rqDir.c_str(), nullptr);
    put(L"require\\lib\\shared.lua", "return {hello = function() return 'shared hi' end}\n");
    put(L"require\\bank\\main.lua", R"(
local balance = 0
vh.exports.deposit = function(n, note) balance = balance + n return balance, {note = note, at = balance} end
vh.exports.fail = function() error("no money") end
vh.exports.gone = function() end
vh.exports.gone = nil
local util = require("util")
vh.notify("own util " .. util.twice(4) .. " " .. util.name .. " " .. require("ui.list"))
)");
    put(L"require\\bank\\util.lua", "local name = ... return {twice = function(x) return x * 2 end, name = name}\n");
    put(L"require\\bank\\ui\\list.lua", "return 'list module'\n");
    put(L"require\\shop\\main.lua", R"(
local util = require("util")
vh.notify("util " .. tostring(util))
)");
    put(L"require\\zshop\\main.lua", R"(
local r = {}
local function try(name, f) local ok, e = pcall(f) r[#r + 1] = name .. "=" .. (ok and "allowed" or "blocked") end
try("parent", function() require("..bank.util") end)
try("slash", function() require("bank/util") end)
try("drive", function() require("C:x") end)
try("empty part", function() require("a..b") end)
try("missing", function() require("nothere") end)
vh.notify("require " .. table.concat(r, " "))
vh.notify("lib " .. require("shared").hello() .. " same " .. tostring(require("shared") == require("shared")))
local bank = vh.import("bank")
vh.notify("import missing " .. tostring(vh.import("nobank")))
vh.page("Shop"):action("Buy", function()
  local note = {"keep"}
  local bal, rec = bank.deposit(5, note)
  local bal2 = bank.deposit(10, "x")
  local ok, e = pcall(bank.fail)
  local ok2, e2 = pcall(bank.gone)
  local ok3 = pcall(bank.deposit, function() end)
  vh.notify(string.format("bank %d %d %s %s | %s %s | %s %s | %s", bal, bal2, rec.note[1], tostring(rec.note ~= note),
    tostring(ok), e:match("bank.fail failed: [^:]+:%d+: no money") or e, tostring(ok2), e2:match("exports no gone") or e2,
    tostring(ok3)))
end)
)");
    put(L"require\\bank\\nested.lua", "");
    {
        FakeGame rg;
        lh::Host rh(rg);
        rh.loadAll(rqDir);
        auto last = [&](const char* prefix) {
            for (auto it = rg.notes.rbegin(); it != rg.notes.rend(); ++it)
                if (it->rfind(prefix, 0) == 0) return *it;
            return std::string();
        };
        check("require: a module from another mod's folder is not found (each mod has its own)",
              !rh.find("shop")->on && rg.logged("shop/main.lua:2: require \"util\": no util.lua"), rg.logs.back());
        check("require: a parent folder, a slash, a drive, an empty part, a missing module are refused",
              last("require") == "require parent=blocked slash=blocked drive=blocked empty part=blocked missing=blocked", last("require"));
        check("require: scripts\\lib's modules, loaded once", last("lib") == "lib shared hi same true", last("lib"));
        check("import: an unknown mod gives nil", last("import missing") == "import missing nil");
        check("require: modules in the mod's own folder and subfolders (ui.list), given their name", last("own util") == "own util 8 util list module", last("own util"));
        rh.select(rh.generation(), 2, 0, 0);  // zshop: Buy
        check("exports: calls run in the other mod with copies; an error there is an error here; unknown and unpassable",
              last("bank") == "bank 5 15 keep true | false bank.fail failed: bank/main.lua:4: no money | false exports no gone | false",
              last("bank"));
        check("exports: the other mod stays on after its function failed", rh.find("bank")->on);
    }
    // N51: the name ViceHook's log gets for a native that faulted
    CreateDirectoryW((g_root + L"\\whose").c_str(), nullptr);
    put(L"whose\\doors\\main.lua", R"(
vh.native(0x51)
vh.exports.ask = function() vh.native(0x51) end
vh.exports.fail = function() error("no") end
)");
    put(L"whose\\houses\\main.lua", R"(
local doors = vh.import("doors")
vh.on("go", function() vh.native(0x51) doors.ask() vh.native(0x51) pcall(doors.fail) vh.native(0x51) end)
vh.on("bad", function() vh.native(0x51) error("stop") end)
vh.on("slow", function() vh.native(0x51) vh.wait(0) vh.native(0x51) end)
)");
    {
        FakeGame wg;
        wg.bus = true;
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\whose");
        check("whose code runs: a mod's own while it loads, nobody's after it", wg.ran == "doors" && !vicehookRunningMod(), wg.ran);
        auto run = [&](const char* event, const char* json) {
            wg.ran.clear();
            wh.event(event, json);
            for (int i = 0; i < 3; i++) wg.now += 16, wh.frame();
            return wg.ran + (vicehookRunningMod() ? " and it stayed" : "");
        };
        std::string r = run("go", "{}");
        check("whose code runs: an export is the other mod's, then it's the caller's again, also after an error", r == "houses doors houses houses", r);
        r = run("vicehook.lua.run", R"x({"id":1,"code":"vh.native(0x51)"})x");
        check("whose code runs: a console line is the console's", r == "the console", r);
        r = run("vicehook.lua.run", R"x({"id":2,"mod":"doors","code":"vh.native(0x51)"})x");
        check("whose code runs: a console line for a mod is that mod's", r == "doors", r);
        lh::Running::name = "gone";  // what a fault in the host leaves, when ViceHook catches it and ~Running doesn't run
        r = run("go", "{}");
        check("whose code runs: a name left by a caught fault goes with the next frame", r == "houses doors houses houses", r);
        r = run("bad", "{}");
        check("whose code runs: nobody's after a mod's error", r == "houses", r);
    }
    {   // the libraries built into the host (lua/lib): used when neither folder has the name
        const std::wstring bl = g_root + L"\\builtinlib", sl = g_root + L"\\sharedlib";
        CreateDirectoryW(bl.c_str(), nullptr);
        CreateDirectoryW(sl.c_str(), nullptr);
        put(L"builtinlib\\plain\\main.lua", R"(
local mission = require("mission")
vh.notify("built in " .. type(mission.start) .. " same " .. tostring(require("mission") == mission))
local dd = require("debugdraw")
vh.notify("debugdraw " .. type(dd.line) .. " " .. tostring(dd.shown()))
vh.notify("nav " .. type(require("nav").walk) .. " " .. select(2, pcall(require("nav").road)):match("^[^:]+"))
local bad = setmetatable({}, {__index = function() error("here", 2) end})
vh.notify("names " .. select(2, pcall(dd.project, bad)):match("^[^:]+"))
local kit = require("hudkit")
vh.notify("hudkit " .. type(kit.bar) .. " " .. tostring(kit.label("one"):shown()))
vh.notify("names " .. select(2, pcall(kit.label, "two", bad)):match("^[^:]+"))
vh.notify("npc " .. type(require("npc").group) .. " " .. select(2, pcall(require("npc").spawn, 1, bad)):match("^[^:]+"))
local n = 0
mission.start{
  mission.step("one", function() n = n + 1 return n == 2 end),
  mission.step("two", function() return true end),
  on_done = function() vh.notify("mission done after " .. n) end,
}
)");
        put(L"builtinlib\\own\\main.lua", "vh.notify('own mission ' .. require('mission'))\n");
        put(L"builtinlib\\own\\mission.lua", "return 'mine'\n");
        put(L"sharedlib\\lib\\mission.lua", "return 'shared'\n");
        put(L"sharedlib\\user\\main.lua", "vh.notify('lib mission ' .. require('mission'))\n");
        FakeGame bg, sg;
        lh::Host bh(bg), sh(sg);
        bh.loadAll(bl);
        sh.loadAll(sl);
        for (int i = 0; i < 4; i++) bh.frame();
        const std::string err = bh.find("plain") ? bh.find("plain")->error : "not loaded";
        check("require: mission is built in, loaded once", bg.noted("built in function same true"), err);
        check("require: debugdraw is built in and starts off", bg.noted("debugdraw function false"), err);
        check("require: nav is built in", bg.noted("nav function lib/nav.lua"), err);
        check("require: npc is built in", bg.noted("npc function lib/npc.lua"), err);
        check("require: an error in debugdraw names the library's file", bg.noted("names lib/debugdraw.lua"), err);
        check("require: hudkit is built in and shows a label", bg.noted("hudkit function true"), err);
        check("require: an error in hudkit names the library's file", bg.noted("names lib/hudkit.lua"), err);
        check("require: the built-in mission runs its steps and on_done", bg.noted("mission done after 2") && bh.find("plain")->on, err);
        check("require: a mod's own mission.lua is used instead of the built-in one", bg.noted("own mission mine"));
        check("require: scripts\\lib's mission.lua is used instead of the built-in one", sg.noted("lib mission shared"));
    }
    std::wstring manyDir = g_root + L"\\many";
    CreateDirectoryW(manyDir.c_str(), nullptr);
    put(L"many\\give\\main.lua", R"(
local t = {}
for i = 1, 600000 do t[i] = i end
vh.exports.many = function(n) return table.unpack(t, 1, n) end
)");
    put(L"many\\take\\main.lua", R"(
local give = vh.import("give")
local function sum(...)
  local s = 0
  for _, v in ipairs({...}) do s = s + v end
  return select("#", ...) .. " " .. s
end
local page = vh.page("Take")
page:action("Few", function() vh.notify("many " .. sum(give.many(5000))) end)
page:action("Too many", function()
  local function full(...) return pcall(give.many, 600000) end  -- with 500000 values of its own on the stack
  local t = {}
  for i = 1, 500000 do t[i] = i end
  local ok, e = full(table.unpack(t))
  vh.notify("too many " .. tostring(ok) .. " " .. tostring(e))
end)
)");
    {
        FakeGame mg;
        lh::Host mh(mg);
        mh.loadAll(manyDir);
        auto pick = [&](int item) { mh.select(mh.generation(), 1, 0, item); return mg.notes.empty() ? "no notes" : mg.notes.back(); };
        std::string got = pick(0);
        check("exports: 5000 results come back whole", got == "many 5000 12502500", got);
        got = pick(1);
        check("exports: more results than the caller's stack holds are an error naming the mod and the export",
              got.rfind("too many false ", 0) == 0 && got.find("give.many: too many results (600000)") != std::string::npos, got);
        got = pick(0);
        check("exports: both mods still work after it", got == "many 5000 12502500" && mh.find("give")->on && mh.find("take")->on, got);
    }
    // What an export gets is made in its own mod's Lua, and what it gives back is read there. An error in either is the
    // caller's error: no other mod's Lua is running there, so nothing else would catch it and the game would close.
    std::wstring errDir = g_root + L"\\exporterrors";
    CreateDirectoryW(errDir.c_str(), nullptr);
    put(L"exporterrors\\bank\\main.lua", R"(
local function fails(what) return function() error("no " .. what) end end
vh.exports.len = function() return setmetatable({1}, {__len = fails("length")}) end
vh.exports.loop = function() return setmetatable({1}, {__len = function() while true do end end}) end
vh.exports.half = function() return setmetatable({1}, {__len = function() return 1.5 end}) end
vh.exports.deep = function() local t = {} for _ = 1, 50 do t = {t} end return t end
vh.exports.other = function() return setmetatable({1, 2}, {__pairs = fails("pairs"), __index = fails("index")}) end
)");
    put(L"exporterrors\\full\\main.lua", R"(
hold = {("x"):rep(20 << 20), ("y"):rep(18 << 20)}  -- 38 MB of the 64 MB a mod has
vh.exports.take = function(s) return #s end
vh.exports.many = function() return table.unpack({}, 1, 900000) end
)");
    put(L"exporterrors\\shop\\main.lua", R"(
local bank, full, page = vh.import("bank"), vh.import("full"), vh.page("Shop")
local function item(name, fn) page:action(name, function() vh.notify(name .. " " .. tostring(select(2, pcall(fn)))) end) end
item("len", function() return bank.len() end)
item("loop", function() return bank.loop() end)
item("half", function() return bank.half() end)
item("other", function() return #bank.other() end)
item("many", function() return full.many() end)
item("big", function() local s = ("x"):rep(20 << 20); s = s .. s; return full.take(s) end)
item("small", function() return full.take("abc") end)
-- With nearly all of its 1,000,000 stack slots in use, a mod has room for the call but not always for the answer.
local pad = {}
for i = 1, 1000 do pad[i] = "pad" end
local function tight(...)
  local fine, unread, wrong = 0, 0, 0
  for n = 850, 1000 do
    local ok, a = pcall(function() return (bank.deep(table.unpack(pad, 1, n))) end)
    if ok and type(a) == "table" then fine = fine + 1 elseif ok then wrong = wrong + 1
    elseif tostring(a):find("bank.deep: a result can't be read", 1, true) then unread = unread + 1 end
  end
  return fine > 0 and unread > 0 and wrong == 0 and "good" or fine .. " fine " .. unread .. " unread " .. wrong .. " wrong"
end
item("tight", function() return tight(table.unpack({}, 1, 999000)) end)
)");
    {
        FakeGame eg;
        lh::Host eh(eg);
        eh.loadAll(errDir);
        // The answer of one call. Both mods have to stay on, and the other mod's stack has to be as it was.
        auto pick = [&](size_t item) {
            auto tops = [&] { return std::make_pair(lua_gettop(eh.find("bank")->L), lua_gettop(eh.find("full")->L)); };
            const auto before = tops();
            eg.notes.clear();
            eh.select(eh.generation(), 2, 0, item);
            std::string got = eg.notes.empty() ? "no notes" : eg.notes.back();
            if (tops() != before) got += " (stack not as it was)";
            for (const char* mod : {"bank", "full", "shop"})
                if (!eh.find(mod)->on) got += std::string(" (off: ") + mod + ")";
            return got;
        };
        auto isError = [&](const std::string& got, const char* name, const char* why) {
            return got.find(name) != std::string::npos && got.find(why) != std::string::npos && got.find(" (stack") == std::string::npos &&
                   got.find(" (off") == std::string::npos;
        };
        std::string got = pick(0);
        check("exports: a result whose __len fails is an error naming the export", isError(got, "bank.len", "no length"), got);
        got = pick(1);
        check("exports: a result whose __len never ends is stopped", isError(got, "bank.loop", "ran too long"), got);
        got = pick(2);
        check("exports: a result whose __len is no whole number is an error", isError(got, "bank.half", "not an integer"), got);
        got = pick(3);
        check("exports: __pairs and __index of a result are not used", got == "other 2", got);
        got = pick(7);
        check("exports: results there is no room to read are an error, never other values", got == "tight good", got);
        got = pick(4);
        check("exports: 900,000 results of a mod short of memory come back", got == "many nil", got);
        got = pick(5);
        check("exports: an argument the other mod has no memory for is an error", isError(got, "full.take", "not enough memory"), got);
        got = pick(6);
        check("exports: the full mod still takes a call that fits", got == "small 3", got);
    }
    std::wstring nilDir = g_root + L"\\nils";
    CreateDirectoryW(nilDir.c_str(), nullptr);
    put(L"nils\\bank\\main.lua", R"(
vh.exports.pay = function() return nil, "no money" end
vh.exports.gaps = function() return 1, nil, {a = 3}, nil end
vh.exports.back = function(...) return select("#", ...), ... end
vh.exports.none = function() end
)");
    put(L"nils\\shop\\main.lua", R"(
local bank = vh.import("bank")
local function say(...)
  local t = {...}
  for i = 1, select("#", ...) do t[i] = type(t[i]) == "table" and "a=" .. t[i].a or tostring(t[i]) end
  return select("#", ...) .. ":" .. table.concat(t, ",")
end
vh.page("Shop"):action("Go", function()
  vh.notify("nils " .. say(bank.pay()) .. " " .. say(bank.gaps()) .. " " .. say(bank.back(nil, "b", nil)) .. " " .. say(bank.none()))
end)
)");
    {
        FakeGame ng;
        lh::Host nh(ng);
        nh.loadAll(nilDir);
        nh.select(nh.generation(), 1, 0, 0);
        const std::string got = ng.notes.empty() ? "no notes" : ng.notes.back();
        check("exports: nil among the arguments and the results is passed, and the count is kept",
              got == "nils 2:nil,no money 4:1,nil,a=3,nil 4:3,nil,b,nil 0:" && nh.find("shop")->on, got);
    }
    // A table is written out each time it is met, so 22 tables that hold the next one twice are 4 million of them as JSON. With
    // 8 MB for a mod every copy of that has to be an error. (Without the limit it is about 25 MB of text.)
    std::wstring treeDir = g_root + L"\\exportbig";
    CreateDirectoryW(treeDir.c_str(), nullptr);
    put(L"exportbig\\bank\\main.lua", R"(
vh.exports.tree = function() local t = {1} for _ = 1, 22 do t = {t, t} end return t end
vh.exports.take = function(t) return type(t) end
vh.exports.long = function() return ("\1"):rep(2 << 20) end
vh.exports.fits = function() return ("x"):rep(1 << 20) end
)");
    put(L"exportbig\\shop\\main.lua", R"(
local bank, page = vh.import("bank"), vh.page("Shop")
local tree = {1}
for _ = 1, 22 do tree = {tree, tree} end
local function item(name, fn)
  page:action(name, function()
    local _, r = pcall(fn)
    vh.notify(name .. " " .. tostring(r))
  end)
end
item("result", function() return type(bank.tree()) end)
item("argument", function() return bank.take(tree) end)
item("json", function() return #vh.json.encode(tree) end)
item("emit", function() return vh.emit("shop:tree", tree) end)
item("store", function() return vh.store.set("tree", tree) end)
item("keep", function() return vh.keep("tree", tree) end)
item("string", function() return #bank.long() end)
item("key", function() return vh.json.encode({[("\1"):rep(2 << 20)] = 1}) end)
item("fits", function() return #bank.fits() end)
)");
    {
        FakeGame bg;
        lh::Host bh(bg);
        bh.setMemoryCap(8u << 20);
        bh.loadAll(treeDir);
        const char* names[] = {"result", "argument", "json", "emit", "store", "keep", "string", "key"};
        for (size_t i = 0; i < std::size(names); i++) {
            bg.notes.clear();
            bh.select(bh.generation(), 1, 0, i);
            const std::string got = bg.notes.empty() ? "no notes" : bg.notes.back();
            check((std::string("a copy over the memory limit is an error: ") + names[i]).c_str(),
                  got.find("over 8 MB as JSON") != std::string::npos && bh.find("shop")->on && bh.find("bank")->on, got.substr(0, 200));
        }
        bh.select(bh.generation(), 1, 0, std::size(names));
        check("a copy of 1 MB still comes back", bg.notes.back() == "fits 1048576", bg.notes.back().substr(0, 200));
    }
    // An export runs on what is left of its caller's 50 million instructions. (Without that, "again" is 20 calls of 50 million.)
    std::wstring spinDir = g_root + L"\\exportbudget";
    CreateDirectoryW(spinDir.c_str(), nullptr);
    put(L"exportbudget\\bank\\main.lua", R"(
vh.exports.spin = function() while true do end end
vh.exports.work = function() for _ = 1, 20000000 do end end
vh.exports.back = function() return vh.import("shop").work() end
)");
    put(L"exportbudget\\shop\\main.lua", R"(
local bank, me, page = vh.import("bank"), vh.import("shop"), vh.page("Shop")
vh.exports.work = function() for _ = 1, 20000000 do end end
local function thrice(name, fn)
  page:action(name, function() vh.notify(name .. " " .. tostring(pcall(fn)) .. " " .. tostring(pcall(fn)) .. " " .. tostring(pcall(fn))) end)
end
thrice("work", bank.work)
thrice("back", bank.back)
thrice("own", me.work)
page:action("again", function()
  for _ = 1, 20 do pcall(bank.spin) for _ = 1, 10000 do end end
  vh.notify("again is done")
end)
)");
    {
        FakeGame sg;
        lh::Host sh(sg);
        sh.loadAll(spinDir);
        const char* names[] = {"work", "back", "own"};
        for (size_t i = 0; i < std::size(names); i++) {
            sg.notes.clear();
            sh.select(sh.generation(), 1, 0, i);
            const std::string got = sg.notes.empty() ? "no notes" : sg.notes.back();
            check((std::string("exports: what a call used comes off the caller's instructions: ") + names[i]).c_str(),
                  got == std::string(names[i]) + " true true false" && sh.find("shop")->on && sh.find("bank")->on, got);
        }
        sg.notes.clear();
        sh.select(sh.generation(), 1, 0, 3);
        check("exports: a mod that keeps calling an endless export is turned off, the other mod is not",
              !sg.noted("again is done") && !sh.find("shop")->on && sh.find("shop")->error.find("ran too long") != std::string::npos &&
                  sh.find("bank")->on, sg.notes.empty() ? "no notes" : sg.notes.back());
    }
    // What vh.import gives has nothing in it a mod can break. (Without the check, the nil key closes this program.)
    std::wstring nameDir = g_root + L"\\exportnames";
    CreateDirectoryW(nameDir.c_str(), nullptr);
    put(L"exportnames\\bank\\main.lua", "vh.exports.who = function() return 'bank' end\n");
    put(L"exportnames\\other\\main.lua", "vh.exports.who = function() return 'other' end\n");
    put(L"exportnames\\shop\\main.lua", R"(
local bank, page = vh.import("bank"), vh.page("Shop")
local function item(name, fn) page:action(name, function() vh.notify(name .. " " .. tostring(select(2, pcall(fn)))) end) end
item("changed", function() bank.__mod = "other" return bank.who() end)
item("gone", function() local b = vh.import("bank") b.__mod = nil return b.who() end)
item("nil", function() return vh.import("bank")[nil]() end)
item("table", function() return vh.import("bank")[{}]() end)
)");
    {
        FakeGame ng;
        lh::Host nh(ng);
        nh.loadAll(nameDir);
        const char* want[] = {"changed bank", "gone bank", "the name of an export is a string, not nil", "the name of an export is a string, not table"};
        for (size_t i = 0; i < std::size(want); i++) {
            ng.notes.clear();
            nh.select(nh.generation(), 2, 0, i);
            const std::string got = ng.notes.empty() ? "no notes" : ng.notes.back();
            check((std::string("exports: a wrong name or a changed import is safe: ") + want[i]).c_str(),
                  got.find(want[i]) != std::string::npos && nh.find("shop")->on, got);
        }
    }
    // Three mods that call each other round and round. Each go gives how deep it was when the next call failed, 60 at most.
    std::wstring ringDir = g_root + L"\\exportring";
    CreateDirectoryW(ringDir.c_str(), nullptr);
    const std::pair<const wchar_t*, const char*> ring[] = {{L"a", "b"}, {L"b", "c"}, {L"c", "a"}};
    for (auto& [mod, next] : ring)
        put(std::wstring(L"exportring\\") + mod + L"\\main.lua", std::string("local nextMod = '") + next + R"('
vh.exports.go = function(n)
  if n == 60 then return n end
  local ok, r = pcall(vh.import(nextMod).go, n + 1)
  if ok then return r end
  why = r
  return n
end
vh.exports.fall = function(n) if n < 60 then vh.import(nextMod).fall(n + 1) end end
vh.page("Ring"):action("Go", function()
  local fell = pcall(vh.import(nextMod).fall, 1)
  vh.notify(tostring(fell) .. " " .. vh.import(nextMod).go(1) .. " " .. vh.import(nextMod).go(1))
end)
)");
    {
        FakeGame rg;
        lh::Host rh(rg);
        rh.loadAll(ringDir);
        rh.select(rh.generation(), 0, 0, 0);
        const std::string got = rg.notes.empty() ? "no notes" : rg.notes.back();
        check("exports: calls inside each other stop at 32 over several mods, each time", got == "false 32 32", got);
    }
    // A __gc runs when its mod closes. No other mod is on by then, whichever closes first.
    std::wstring gcDir = g_root + L"\\exportclose";
    CreateDirectoryW(gcDir.c_str(), nullptr);
    for (const wchar_t* mod : {L"first", L"last"})
        put(std::wstring(L"exportclose\\") + mod + L"\\main.lua", R"(
vh.exports.hit = function() vh.notify("hit") end
local function hit() for _, mod in ipairs({"first", "last"}) do pcall(function() vh.import(mod).hit() end) end end
vh.page("Close"):action("Go", hit)
hold = setmetatable({}, {__gc = hit})
)");
    {
        FakeGame cg;
        lh::Host ch(cg);
        ch.loadAll(gcDir);
        ch.select(ch.generation(), 0, 0, 0);
        const size_t before = cg.notes.size();
        ch.close();
        check("exports: a __gc that runs while the mods close reaches no other mod", before == 2 && cg.notes.size() == before,
              std::to_string(before) + " before, " + std::to_string(cg.notes.size()) + " after");
    }
    // An event's payload is made in each mod's Lua before its handler runs: a mod with no memory left for it must not close the game.
    std::wstring fullDir = g_root + L"\\fullevents";
    CreateDirectoryW(fullDir.c_str(), nullptr);
    put(L"fullevents\\full\\main.lua", R"(
hold = {}  -- a global, or it is collected when the file is done
while pcall(function() hold[#hold + 1] = ("x"):rep(65536) .. #hold end) do end
vh.on("news", function() vh.notify("full got the news") end)
)");
    put(L"fullevents\\shop\\main.lua", R"(
vh.on("news", function(_, t) vh.notify("shop got " .. (type(t) == "table" and #t or t)) end)
)");
    {
        FakeGame eg;
        lh::Host eh(eg);
        eh.setMemoryCap(16u << 20);
        eh.loadAll(fullDir);
        eh.event("news", "\"small\"");
        eh.frame();
        const bool small = eh.find("full")->on && eg.noted("full got the news") && eg.noted("shop got small");
        std::string news = "[[]";
        for (int i = 1; i < 50000; i++) news += ",[]";
        eg.notes.clear();
        eh.event("news", news + "]");
        eh.frame();
        check("events: a mod with no memory for a payload is turned off, and the next mod still gets the event",
              small && !eh.find("full")->on && eh.find("full")->error.find("event news: not enough memory") != std::string::npos &&
                  !eg.noted("full got the news") && eh.find("shop")->on && eg.noted("shop got 50000"), eh.find("full")->error);
    }
    {   // examples/exports, the real files, in a copy (the bank writes store.json)
        std::wstring ex = g_root + L"\\examples";
        CreateDirectoryW(ex.c_str(), nullptr);
        bool copied = true;
        for (const wchar_t* m : {L"bank", L"shop"}) {
            CreateDirectoryW((ex + L"\\" + m).c_str(), nullptr);
            copied &= CopyFileW((std::wstring(L"examples\\exports\\") + m + L"\\main.lua").c_str(),
                                (ex + L"\\" + m + L"\\main.lua").c_str(), FALSE) != 0;
        }
        FakeGame xg;
        lh::Host xh(xg);
        xh.loadAll(ex);
        xh.select(xh.generation(), 1, 0, 0);
        xh.select(xh.generation(), 1, 0, 0);
        check("examples/exports: the shop pays into the bank through vh.import, and the bank keeps it",
              copied && xg.noted("Sold. The bank has 1000") && exists(ex + L"\\bank\\store.json"),
              xg.notes.empty() ? "no notes (run from the repo's root)" : xg.notes.back());
    }

    // ---- natives by id, buffers for pointer arguments, vh.api, vh.has, min_api, vh.joaat
    std::wstring apiDir = g_root + L"\\api";
    CreateDirectoryW(apiDir.c_str(), nullptr);
    put(L"api\\newer\\manifest.ini", "min_api = 99\n");
    put(L"api\\newer\\main.lua", "vh.notify('newer api ran')\n");
    put(L"api\\use\\manifest.ini", "min_api = 2\n");
    put(L"api\\use\\main.lua", R"(
local me = vh.native(0x6471F11FF69D8A77)
vh.notify("by id " .. tostring(me ~= nil))
local buf = vh.buffer(16)
local r = vh.native(0xF111ED, 1, 2.5, true, buf)
vh.notify(string.format("raw %d filled %d size %d", r, buf:i32(0), buf:size()))
buf:set_f32(4, 1.5) buf:set_i64(8, -2) buf:set_u8(0, 255)
vh.notify(string.format("buf %.1f %d %d %d", buf:f32(4), buf:i64(8), buf:u8(0), buf:u32(0)))
local ends = 0
for _, n in ipairs({1, 4, 7, 8, 12, 16, 17, 24, 40, 100, 4096, 65536}) do
  local b = vh.buffer(n)
  vh.native(0xA11641, b)
  b:set_u8(0, 1) b:set_u8(n - 1, 200)
  if b:size() == n and b:u8(n - 1) == 200 and not pcall(b.u8, b, n) and not pcall(b.set_u8, b, n, 1) and
     not pcall(b.i32, b, n - 3) and not pcall(b.u8, b, -1) then ends = ends + 1 end
end
vh.notify("buf ends " .. ends)
local b2 = vh.buffer(16)
b2:set_i32(8, 77) b2:set_i32(0, -1) b2:set_u32(4, 4294967295) b2:set_i32(12, -7)
vh.notify(string.format("buf wide %d %d %d %d %d %d", b2:i32(0), b2:u32(0), b2:i32(4), b2:u32(4), b2:u32(8), b2:i32(12)))
b2:set_f32(4, 1.5) b2:set_f32(8, -2.25) b2:set_f32(12, 64)
local bv = b2:vector(4)
vh.notify(string.format("buf vector %.2f %.2f %.2f", bv.x, bv.y, bv.z))
vh.notify("buf past " .. tostring(pcall(b2.set_i32, b2, 13, 1)) .. " " .. tostring(pcall(b2.set_u32, b2, 13, 1)) .. " " ..
  tostring(pcall(b2.vector, b2, 5)) .. " " .. tostring(pcall(b2.set_u32, b2, -1, 1)) .. " " .. b2:f32(12))
vh.notify("buf errors " .. tostring(pcall(buf.i32, buf, 13)) .. " " .. tostring(pcall(buf.i32, buf, -1)) .. " " ..
  tostring(pcall(vh.buffer, 0)) .. " " .. tostring(pcall(vh.buffer, 70000)))
vh.notify(string.format("api %d has %s %s %s %s", vh.api, tostring(vh.has("draw.rect")), tostring(vh.has("api")),
  tostring(vh.has("nope.x")), tostring(vh.has("draw.nope"))))
vh.notify(string.format("joaat %d %d %d", vh.joaat("banshee"), vh.joaat("BANSHEE"), vh.model_hash("PLAYER_ZERO")))
for _, h in ipairs({0x8F8AD1211E7CA63B, 0x4892BE1F9E76DE37, 0xB779A091, -1216765807, 0, -1, 0xFFFFFFFF}) do vh.native("STREAMING::IS_MODEL_VALID", h) end
local car = vh.spawn_vehicle(0xABCDEF0123, {x = 1, y = 2, z = 3}, 0)
local held = vh.buffer(32)
held:set_entity(16, car)
vh.notify(string.format("handle %d %d %d back %s", held:i64(0), held:i64(16), held:i64(24), tostring(held:entity(16) == car)))
vh.native("ENTITY::DELETE_ENTITY", held)
held:set_entity(16, nil)
vh.notify(string.format("handle nil %d %s errors %s %s", held:i64(16), tostring(held:entity(16)), tostring(pcall(held.set_entity, held, 17, car)),
  tostring(pcall(held.set_entity, held, 0, 5))))
vh.notify("deleted " .. tostring(vh.delete_entity(car)) .. " nil " .. tostring(vh.delete_entity(nil)) .. " number " ..
  tostring(pcall(vh.delete_entity, 5)))
vh.notify("deleted player " .. tostring(vh.delete_entity(vh.native("PLAYER::PLAYER_PED_ID"))))
)");
    {
        FakeGame ag;
        ag.results[0xF111EDull] = {7};
        ag.results[0x6471F11FF69D8A77ull] = {5, 6};
        ag.results[0xD1F0E9882BD42914ull] = {1};  // DOES_ENTITY_EXIST
        lh::Host ah(ag);
        ah.loadAll(apiDir);
        check("api: a mod that needs a newer Lua API is not run, and says so",
              !ah.find("newer")->on && !ag.noted("newer api ran") && ah.find("newer")->error.find("needs Lua API 99") != std::string::npos);
        check("api: a mod with min_api 2 runs (and the others, with none, too)", ah.find("use")->on);
        check("natives: by id, with natives.h's signature (an entity back)", ag.noted("by id true"));
        bool cells = false;
        for (auto& c : ag.calls)
            if (c.first == 0xF111EDull) {
                float f = 0;
                memcpy(&f, &c.second[1], 4);
                cells = c.second.size() == 4 && c.second[0] == 1 && f == 2.5f && c.second[2] == 1 && c.second[3] != 0;
            }
        check("natives: an unknown id takes an integer, a float, a boolean and a buffer's address as cells", cells);
        std::vector<uint64_t> hashes;
        for (auto& c : ag.calls)
            if (c.first == 0xF848F103C6D37271ull && c.second.size() == 1) hashes.push_back(c.second[0]);
        check("natives: a model's 64-bit key goes in whole, also one with its top bit set; a 32-bit hash goes in as before, also a negative one (N72)",
              hashes == std::vector<uint64_t>{0x8F8AD1211E7CA63Bull, 0x4892BE1F9E76DE37ull, 0xB779A091ull, 0xB779A091ull, 0, 0xFFFFFFFFull, 0xFFFFFFFFull});
        check("natives: the game fills a buffer through its pointer; the raw result comes back", ag.noted("raw 7 filled 42 size 16"));
        int buffers = 0, aligned = 0;
        for (auto& c : ag.calls)
            if (c.first == 0xA11641ull) buffers++, aligned += c.second[0] % 16 == 0;
        check("buffer: its memory starts on a 16-byte boundary, whatever its size", buffers == 12 && aligned == 12, std::to_string(aligned));
        check("buffer: the first and the last byte are the mod's, one past either end is an error", ag.noted("buf ends 12"));
        check("buffer: set and read back f32, i64, u8, u32", ag.noted("buf 1.5 -2 255 255"));
        check("buffer: set_i32 and set_u32 keep all 32 bits, read back signed and unsigned, and only their own bytes",
              ag.noted("buf wide -1 4294967295 -1 4294967295 77 -7"));
        check("buffer: vector reads three floats from its offset", ag.noted("buf vector 1.50 -2.25 64.00"));
        check("buffer: set_i32, set_u32 and vector one byte past the end are errors and write nothing", ag.noted("buf past false false false false 64.0"));
        check("buffer: reads past it, a negative offset, sizes 0 and over 64 KiB are errors", ag.noted("buf errors false false false false"));
        check("buffer: set_entity writes the 16-byte handle and entity reads it back", ag.noted("handle 0 7 9 back true"));
        check("buffer: set_entity takes nil as the empty handle; past the end and a number are errors", ag.noted("handle nil 0 nil errors false false"));
        const std::pair<uint64_t, uint64_t> none{0, 0}, car{7, 9};
        int mission = 0;
        for (auto& c : ag.calls) mission += c.first == 0xF7D1A79123E63D77ull && c.second == std::vector<uint64_t>{7, 9, 1, 1};
        check("vh.delete_entity: DELETE_ENTITY gets an aligned pointer to the handle, once it is a mission entity; nil is false, a number an error",
              ag.noted("deleted true nil false number false") && ag.deleted.size() == 2 && ag.deleted[0] == none && ag.deleted[1] == car &&
                  ag.deletedAligned && mission == 1, std::to_string(ag.deleted.size()) + " deleted, " + std::to_string(mission) + " made mission entities");
        FakeGame gone;  // the entity is gone already: false, and no DELETE_ENTITY
        lh::Host gh(gone);
        gh.loadAll(apiDir);
        check("vh.delete_entity: false for an entity that is gone, and the native isn't called",
              gone.noted("deleted false nil false number false") && gone.deleted.size() == 1);
        const std::pair<uint64_t, uint64_t> me{5, 6};
        check("vh.delete_entity: false for the player's own ped, and the native isn't called",
              ag.noted("deleted player false") && std::count(ag.deleted.begin(), ag.deleted.end(), me) == 0);
        FakeGame sits;  // the player sits in the car the mod spawned
        sits.results[0xD1F0E9882BD42914ull] = {1};
        sits.results[0x6471F11FF69D8A77ull] = {5, 6};
        sits.results[0xE5D157829F6B52FEull] = {7, 9};  // GET_VEHICLE_PED_IS_USING
        lh::Host sh(sits);
        sh.loadAll(apiDir);
        check("vh.delete_entity: false for the car the player sits in, and the native isn't called",
              sits.noted("deleted false nil false number false") && std::count(sits.deleted.begin(), sits.deleted.end(), car) == 0);
        check("api: vh.api is 2; vh.has finds functions and values, not what isn't there",
              ag.noted("api 2 has true true false false"));
        check("hash: vh.joaat lowercases (banshee 0xC1E908D2), vh.model_hash the same", ag.noted("joaat 3253274834 3253274834 225514697"));
    }

    // ---- B86: vh.raycast and vh.world_to_screen
    const std::wstring rayDir = g_root + L"\\ray";
    CreateDirectoryW(rayDir.c_str(), nullptr);
    put(L"ray\\ray\\main.lua", R"(
local a, b = {x = 1, y = 2, z = 3}, {x = 1, y = 2, z = -3}
local function say(what, hit, why)
  if not hit then return vh.notify(what .. " nil " .. tostring(why)) end
  vh.notify(string.format("%s pos %.1f %.1f %.1f normal %.1f %.1f %.1f entity %s", what, hit.pos.x, hit.pos.y, hit.pos.z,
    hit.normal.x, hit.normal.y, hit.normal.z, tostring(hit.entity ~= nil and hit.entity == vh.native("PLAYER::PLAYER_PED_ID"))))
end
say("plain", vh.raycast(a, b))
say("given", vh.raycast(a, b, {flags = 2, options = 7, ignore = vh.native("PLAYER::PLAYER_PED_ID")}))
say("none", vh.raycast(a, b, {ignore = false}))
vh.notify("results " .. select("#", vh.raycast(a, b)))
vh.notify("bad " .. tostring(pcall(vh.raycast, a)) .. " " .. tostring(pcall(vh.raycast, a, {x = 1})) .. " " ..
  tostring(pcall(vh.raycast, a, b, {flags = 1.5})) .. " " .. tostring(pcall(vh.raycast, a, b, {ignore = true})) .. " " ..
  tostring(pcall(vh.raycast, a, b, {ignore = 5})) .. " " .. tostring(pcall(vh.raycast, a, b, 5)) .. " " .. tostring(pcall(vh.world_to_screen)))
local x, y = vh.world_to_screen({x = 1, y = 2, z = 3})
vh.notify("screen " .. tostring(x) .. " " .. tostring(y))
)");
    auto rayRun = [&](FakeGame& g) {
        g.results[0x6471F11FF69D8A77ull] = {5, 6};  // PLAYER_PED_ID
        lh::Host h(g);
        h.loadAll(rayDir);
    };
    {
        FakeGame hit;
        hit.ray = hit.onScreen = 1;
        hit.rayHit.pos.x = 1, hit.rayHit.pos.y = 2, hit.rayHit.pos.z = 0.5f, hit.rayHit.normal.z = 1;
        hit.rayHit.entity.a = 5, hit.rayHit.entity.b = 6;
        rayRun(hit);
        check("vh.raycast: a hit is its point, its normal and the entity", hit.noted("plain pos 1.0 2.0 0.5 normal 0.0 0.0 1.0 entity true"));
        check("vh.raycast: a bad vector, option or ignore is an error, and no ray is sent for it",
              hit.noted("bad false false false false false false false") && hit.rays.size() == 4);
        const bool four = hit.rays.size() == 4;
        check("vh.raycast: by default it sees everything, glass stops it and the player's ped is ignored",
              four && hit.rays[0].flags == -1 && hit.rays[0].options == 4 && hit.rays[0].ignore.a == 5 && hit.rays[0].ignore.b == 6 &&
                  hit.rays[0].from.x == 1 && hit.rays[0].from.y == 2 && hit.rays[0].from.z == 3 && hit.rays[0].to.z == -3);
        check("vh.raycast: flags, options and ignore are passed on; ignore = false ignores nothing",
              four && hit.rays[1].flags == 2 && hit.rays[1].options == 7 && hit.rays[1].ignore.a == 5 && hit.rays[2].flags == -1 &&
                  hit.rays[2].ignore.a == 0 && hit.rays[2].ignore.b == 0);
        check("vh.world_to_screen: x and y of a point on the screen", hit.noted("screen 0.25 0.5"));

        FakeGame world;
        world.ray = 1, world.onScreen = 0;
        rayRun(world);
        check("vh.raycast: a hit on the map has no entity", world.noted("plain pos 0.0 0.0 0.0 normal 0.0 0.0 0.0 entity false"));
        check("vh.world_to_screen: nil for a point off the screen", world.noted("screen nil nil"));

        FakeGame miss;
        miss.ray = 0;
        rayRun(miss);
        check("vh.raycast: a miss is one nil", miss.noted("plain nil nil") && miss.noted("results 1"));

        FakeGame failed;
        failed.ray = -1;
        rayRun(failed);
        check("vh.raycast: a ray that could not run is nil and why", failed.noted("plain nil the ray could not run") && failed.noted("results 2"));

        FakeGame old;
        rayRun(old);
        check("vh.raycast, vh.world_to_screen: an older ViceHook is nil and why",
              old.noted("plain nil needs a newer ViceHook") && old.noted("screen nil needs a newer ViceHook"));
    }

    // ---- reload on edit: only that mod, the last good version kept when the edit fails, vh.keep
    std::wstring hotDir = g_root + L"\\hot";
    CreateDirectoryW(hotDir.c_str(), nullptr);
    put(L"hot\\counter\\main.lua", "local n = (vh.kept('n') or 0) + 1\nvh.keep('n', n)\nvh.notify('counter v1 load ' .. n)\n");
    put(L"hot\\other\\main.lua", "vh.notify('other loaded')\n");
    {
        FakeGame hg;
        lh::Host hh(hg);
        hh.loadAll(hotDir);
        auto count = [&](const std::string& s) {
            int c = 0;
            for (auto& n : hg.notes) c += n.rfind(s, 0) == 0;
            return c;
        };
        hh.frame();
        check("hot: nothing reloads while the files stay as they are", count("counter v1 load") == 1 && count("other loaded") == 1);
        // A size of its own: a file system with coarse write times (CI's) can give two quick writes the same time
        put(L"hot\\counter\\main.lua", "local n = (vh.kept('n') or 0) + 1\nvh.keep('n', n)\nvh.notify('counter v2 load ' .. n)\n-- v2\n");
        hg.now += 600, hh.frame();
        check("hot: an edited main.lua reloads that mod alone, and vh.kept carries a value over",
              hg.noted("counter v2 load 2") && count("other loaded") == 1 && hg.logged("counter reloaded after its files changed"));
        const uint32_t gen = hh.generation();
        put(L"hot\\counter\\main.lua", "local n = = 1\n");
        hg.now += 600, hh.frame();
        check("hot: an edit with a syntax error leaves the last good version running, and says so",
              hh.find("counter")->on && hg.logged("did not load, so the last good version keeps running") &&
                  hg.noted("the edit did not load") && hh.generation() == gen);
        hg.now += 600, hh.frame();
        check("hot: the broken edit is not tried again until the files change", count("Lua mod counter: the edit did not load") == 1);
        put(L"hot\\counter\\util.lua", "return 3\n");
        put(L"hot\\counter\\main.lua", "local n = (vh.kept('n') or 0) + require('util')\nvh.keep('n', n)\nvh.notify('counter v3 load ' .. n)\n");
        hg.now += 600, hh.frame();
        check("hot: fixed again, it reloads (a new module too)", hg.noted("counter v3 load 5"));
    }

    // ---- game features from Lua (A10): markers, phone tiles, the story flow, saves, weapons, memory
    struct FeatureGame : FakeGame {
        std::vector<std::string> did;
        int markerAdd(Vector3 p, uint32_t s) override { return did.push_back("add " + std::to_string(int(p.x)) + " " + std::to_string(s)), 11; }
        int markerAddFor(Entity e, uint32_t s) override { return did.push_back("for " + std::to_string(e.a) + " " + std::to_string(s)), 12; }
        bool markerMove(int id, Vector3 p) override { return did.push_back("move " + std::to_string(id) + " " + std::to_string(int(p.y))), id == 11; }
        bool markerRemove(int id) override { return did.push_back("remove " + std::to_string(id)), id == 11; }
        bool markerName(int id, uint32_t label) override { return did.push_back("name " + std::to_string(id) + " " + std::to_string(label)), true; }
        bool phoneAdd(uint32_t id, uint64_t icon) override { return did.push_back("phone " + std::to_string(id) + " " + std::to_string(icon)), true; }
        int phoneShown(uint32_t id) override { return id == 5 ? 2 : -1; }
        bool flowState(VhFlow* f) override { return f->running = TRUE, f->ticking = FALSE, f->activeNodes = 3, true; }
        int flowActive(std::vector<uint32_t>* ids) override { return *ids = {7, 8, 9}, 3; }
        int flowRun(const std::string& line, std::string* out) override { return *out = "ran " + line, 1; }
        uint32_t holdSaves(uint32_t ms) override { return did.push_back("hold " + std::to_string(ms)), 4; }
        int autosaveRunning() override { return 1; }
        bool giveWeapon(Entity e, uint32_t key) override { return did.push_back("weapon " + std::to_string(e.a) + " " + std::to_string(key)), isPed(e); }
        bool memRead(uint64_t at, void* out, size_t n) override { return at == 0x1000 && (memcpy(out, "ABCD", n < 4 ? n : 4), true); }
        uint64_t gameBase() override { return 0x140000000ull; }
    };
    std::wstring ftDir = g_root + L"\\features";
    CreateDirectoryW(ftDir.c_str(), nullptr);
    put(L"features\\f\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a = vh.marker_add({x = 3, y = 0, z = 0}, "objective")
local b = vh.marker_add_for(me)
local s = vh.flow_state()
local act = vh.flow_active()
local ok, text = vh.flow("pass 0x1234")
vh.notify(string.format("features %d %d %s %s %s %s %s|%s %d %d %d|%s %s|%s %d %s|%s %s|%s %s %d",
  a, b, tostring(vh.marker_move(a, {x = 0, y = 7, z = 0})), tostring(vh.marker_remove(b)),
  tostring(vh.marker_name(a, "CT_CONTACTS")), tostring(vh.phone_app_add(5, 0x77)), tostring(vh.phone_app_shown(5)),
  tostring(s.running), s.active, #act, act[3], tostring(ok), text,
  tostring(vh.hold_saves(5000)), vh.joaat("weapon_pistol"), tostring(vh.give_weapon(me, "weapon_pistol")),
  tostring(vh.autosave_running()), tostring(vh.phone_app_shown(6)),
  vh.mem_read(0x1000, 4), tostring(vh.mem_read(0x2000, 4)), vh.game_base()))
vh.notify("feature errors " .. tostring(pcall(vh.marker_add, {x = 0, y = 0, z = 0}, "nope")) .. " " ..
  tostring(pcall(vh.mem_read, 0x1000, 5000)) .. " " .. tostring(pcall(vh.hold_saves, -1)))
local dot, why = vh.phone_app_badge(5, true)
vh.notify("dot " .. tostring(dot) .. " " .. tostring(why) .. " " .. tostring(vh.phone_app_badge(6, true)))
)");
    {
        FeatureGame fg;
        fg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host fh(fg);
        fh.loadAll(ftDir);
        std::string line;
        for (auto& n : fg.notes)
            if (n.rfind("features ", 0) == 0) line = n;
        check("features: markers, phone tiles, the flow, save holds, give weapon and memory reach the game from Lua",
              line == "features 11 12 true false true true 2|true 3 3 9|true ran pass 0x1234|4 453432689 true|true nil|ABCD nil 5368709120",
              line);
        bool calls = false;
        for (size_t i = 0; i + 1 < fg.did.size(); i++) calls |= fg.did[i] == "add 3 408396114" && fg.did[i + 1] == "for 5 2244253819";
        check("features: a style by name (objective) and the waypoint by default", calls);
        check("features: a dot on the mod's tile says when ViceHook is too old for it, and false for a tile it didn't add", fg.noted("dot nil needs a newer ViceHook false"));
        check("features: an unknown style, a read over 4096 bytes and a negative hold are errors",
              fg.noted("feature errors false false false"));
        fg.did.clear();
        fh.loadAll(ftDir);
        bool dropped = fg.did.size() >= 2 && fg.did[0] == "remove 11";
        check("features: a mod's markers and tiles go when it reloads (marker 11 was still there)", dropped,
              fg.did.empty() ? "" : fg.did[0]);
    }

    // ---- vh.give_weapon says in the log which name gave nothing, once each; a name of the list, a hash and a give that worked say nothing
    struct NoWeaponGame : FakeGame {
        bool giveWeapon(Entity, uint32_t key) override { return key == 7 || key == 0x1B06D571; }  // 0x1B06D571: "weapon_pistol"
    };
    CreateDirectoryW((g_root + L"\\noweapon").c_str(), nullptr);
    put(L"noweapon\\n\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local got = {}
for _, w in ipairs({"weapon_smg", "weapon_smg", "WEAPON_SMG", "weapon_rpg", "WEAPONSPEC_PISTOL_SERVICE_DEFAULT", 0x1234, 7, "weapon_pistol", ("x"):rep(500), ("x"):rep(79) .. "\u{e9}", "two\nlines"}) do
  got[#got + 1] = tostring(vh.give_weapon(me, w))
end
vh.notify("gave " .. table.concat(got, " "))
for i = 1, 40 do vh.give_weapon(me, "many" .. i) end
)");
    {
        NoWeaponGame ng;
        ng.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host nh(ng);
        nh.loadAll(g_root + L"\\noweapon");
        std::vector<std::string> said;
        for (auto& l : ng.logs)
            if (l.find("vh.give_weapon") != std::string::npos) said.push_back(l);
        const auto has = [&](size_t i, const std::string& s) { return i < said.size() && said[i].find(s) != std::string::npos; };
        check("give weapon: the answers are the game's", ng.noted("gave false false false false false false true true false false false"), ng.notes.empty() ? "" : ng.notes[0]);
        check("give weapon: the log names each unknown name once, with the mod, and no known name, hash or weapon that was given",
              has(0, "Lua n: ") && has(0, "\"weapon_smg\" (0x") && has(1, "\"weapon_rpg\"") && has(2, "\"" + std::string(80, 'x') + "\"") &&
                  has(5, "\"many1\""), said.empty() ? "nothing" : said[0]);
        check("give weapon: a long name is not cut inside a character, and a name stays on one line",
              has(3, "\"" + std::string(79, 'x') + "\"") && has(4, "\"two lines\""), said.size() > 4 ? said[3] + " | " + said[4] : "");
        check("give weapon: at most 32 names for each mod", said.size() == 32 && has(31, "\"many27\""), std::to_string(said.size()));
    }

    // ---- marker sprite, colour, size and what the game holds (B15's exports): false for an id the game doesn't know
    struct MarkerGame : FakeGame {
        std::vector<std::string> did;
        int markerAdd(Vector3, uint32_t) override { return 21; }
        bool markerSprite(int id, uint32_t s) override { return did.push_back("sprite " + std::to_string(id) + " " + std::to_string(s)), id == 21; }
        bool markerColour(int id, uint32_t c) override { return did.push_back("colour " + std::to_string(id) + " " + std::to_string(c)), id == 21; }
        bool markerScale(int id, float s) override { return did.push_back("scale " + std::to_string(id) + " " + std::to_string(int(s * 100))), id == 21; }
        bool markerInfo(int id, VhMarkerInfo* i) override { return id == 21 && (*i = VhMarkerInfo{1, 2, 3, 1.5f}, true); }
    };
    CreateDirectoryW((g_root + L"\\markers").c_str(), nullptr);
    put(L"markers\\m\\main.lua", R"(
local a = vh.marker_add({x = 0, y = 0, z = 0})
local i = vh.marker_info(a)
vh.notify(string.format("marker %s %s %s %s %s %s %s|%d %d %d %.1f|%s", tostring(vh.marker_sprite(a, 0x8A7166BC)),
  tostring(vh.marker_sprite(a, "BLIP_BANK")), tostring(vh.marker_colour(a, "red")), tostring(vh.marker_colour(a)),
  tostring(vh.marker_colour(a, 0x1234)), tostring(vh.marker_scale(a, 1.5)), tostring(vh.marker_sprite(99, 1)),
  i.style, i.sprite, i.category, i.scale, tostring(vh.marker_info(99))))
vh.notify("marker errors " .. tostring(pcall(vh.marker_colour, a, "teal")) .. " " .. tostring(pcall(vh.marker_scale, a)))
vh.notify("bank " .. vh.joaat("BLIP_BANK"))
)");
    {
        MarkerGame mg;
        lh::Host mh(mg);
        mh.loadAll(g_root + L"\\markers");
        std::string bank;
        for (auto& n : mg.notes)
            if (n.rfind("bank ", 0) == 0) bank = n.substr(5);
        check("markers: sprite, colour by name, by hash and back to the style's own, size, info; false and nil for id 99",
              mg.noted("marker true true true true true true false|1 2 3 1.5|nil"));
        const std::vector<std::string> want = {"sprite 21 2322687676", "sprite 21 " + bank, "colour 21 1241754690",
                                               "colour 21 0", "colour 21 4660", "scale 21 150", "sprite 99 1"};
        check("markers: what reaches the game (a sprite name hashed, red is its blip modifier)", mg.did == want,
              mg.did.empty() ? "" : mg.did[0]);
        check("markers: an unknown colour and a missing size are errors", mg.noted("marker errors false false"));
    }

    // ---- routes: one for each mod, to a place, an entity or a marker; taken off when the mod goes
    struct RouteGame : FakeGame {
        std::vector<std::string> did;
        int last = 40;
        int add(const std::string& what, uint32_t c) { return did.push_back(what + " " + std::to_string(c)), ++last; }
        int routeAdd(Vector3 p, uint32_t c) override { return p.x == 5 ? 0 : add("place " + std::to_string(int(p.x)), c); }
        int routeAddFor(Entity e, uint32_t c) override { return add("entity " + std::to_string(e.a), c); }
        int routeAddForMarker(int m, uint32_t c) override { return add("marker " + std::to_string(m), c); }
        bool routeInfo(int id, VhRouteInfo* i) override {
            return id == last && (*i = VhRouteInfo{last - 41, 12.5f, last != 41}, true);
        }
        bool routeRemove(int id) override { return did.push_back("remove " + std::to_string(id)), id == last; }
    };
    CreateDirectoryW((g_root + L"\\routes").c_str(), nullptr);
    put(L"routes\\m\\main.lua", R"(
local function say(id)
  local i = vh.route_info(id)
  return i and string.format("%d %s %.1f %s", id, i.state, i.metres, tostring(i.shown)) or "nil"
end
local a = vh.route_add({x = 1, y = 2, z = 3})
local one = say(a)
local b = vh.route_add(21, "red")
local two = say(b)
local c = vh.route_add(21, 0x1234)
vh.notify("route " .. one .. "|" .. two .. "|" .. say(c) .. "|" .. say(a))
vh.notify("route errors " .. tostring(pcall(vh.route_add, {x = 1}, "red")) .. " " .. tostring(pcall(vh.route_add, 21, "teal")) .. " " .. tostring(pcall(vh.route_info)))
vh.notify("route none " .. tostring(vh.route_add(nil)) .. " " .. tostring(vh.route_add({x = 5, y = 0, z = 0})))
vh.notify("route off " .. tostring(vh.route_remove(99)) .. " " .. tostring(vh.route_remove(vh.route_add(7, "waypoint"))))
vh.route_add(8)
)");
    {
        RouteGame rg;
        {
            lh::Host rh(rg);
            rh.loadAll(g_root + L"\\routes");
            check("routes: working, ready and no path, with the metres and whether it is shown; nil for one that is gone",
                  rg.noted("route 41 working 12.5 false|42 ready 12.5 true|43 no_path 12.5 true|nil"));
            check("routes: a bad place, an unknown colour and a missing id are errors", rg.noted("route errors false false false"));
            check("routes: nil for no target and for a route the game refuses", rg.noted("route none nil nil"));
            check("routes: remove says whether it was there", rg.noted("route off false true"));
            const std::vector<std::string> want = {"place 1 76603059", "remove 41", "marker 21 859817522", "remove 42", "marker 21 4660",
                                                   "remove 43", "marker 7 664388451", "remove 44", "marker 8 76603059"};
            check("routes: what reaches the game (a new one takes the old one off first, an error takes nothing off)", rg.did == want,
                  [&] { std::string s; for (auto& d : rg.did) s += d + ", "; return s; }());
            rg.did.clear();
            rh.close("reload");
        }
        check("routes: a mod that goes takes its route off", rg.did == std::vector<std::string>{"remove 45"}, rg.did.empty() ? "" : rg.did[0]);
    }
    // An edit while the route is on: as in the game, there is room for one
    struct OneRoute : FakeGame {
        int on = 0, last = 0;
        std::string to;
        int add(const std::string& what, uint32_t c) { return on ? 0 : (to = what + " " + std::to_string(c), on = ++last); }
        int routeAdd(Vector3 p, uint32_t c) override { return add("place " + std::to_string(int(p.x)), c); }
        int routeAddFor(Entity e, uint32_t c) override { return add("entity " + std::to_string(e.a), c); }
        int routeAddForMarker(int m, uint32_t c) override { return add("marker " + std::to_string(m), c); }
        bool routeInfo(int id, VhRouteInfo* i) override { return id == on && (*i = VhRouteInfo{VH_ROUTE_READY, 1, 1}, true); }
        bool routeRemove(int id) override { return id && id == on && (on = 0, true); }
    };
    CreateDirectoryW((g_root + L"\\routehot").c_str(), nullptr);
    put(L"routehot\\m\\main.lua", "id = vh.route_add({x = 1, y = 2, z = 3})\nvh.notify('v1 ' .. tostring(id))\nvh.every(100, function() vh.notify('has ' .. tostring(vh.route_info(id) ~= nil)) end)\n");
    put(L"routehot\\n\\main.lua", "vh.every(100, function() vh.notify('n ' .. tostring(vh.route_info(1)) .. ' ' .. tostring(vh.route_remove(1)) .. ' ' .. tostring(vh.route_add({x = 4, y = 5, z = 6}))) end)\n");
    {
        OneRoute og;
        lh::Host oh(og);
        oh.loadAll(g_root + L"\\routehot");
        oh.frame(), og.now += 200, oh.frame();
        check("routes: another mod can't read it, take it off or add one beside it", og.on == 1 && og.noted("v1 1") && og.noted("n nil false nil") && og.noted("has true"));
        put(L"routehot\\m\\main.lua", "vh.notify('v2 ' .. tostring(vh.route_add({x = 7, y = 8, z = 9})))\n-- longer than it was, so the size tells the edit from the first version even with the same time\n-- and again\n-- and again\n-- v2\n");
        og.now += 600, oh.frame();
        check("routes: an edited main.lua that adds its route again has one", og.on == 2 && og.noted("v2 2"));
        put(L"routehot\\m\\main.lua", "error('stops before it adds one')\n");
        og.now += 600, oh.frame();
        check("routes: an edit that doesn't load leaves the last good version its route", og.on == 2 && og.logged("the last good version keeps running"));
        put(L"routehot\\n\\main.lua", "-- idle\n");
        og.now += 600, oh.frame();
        put(L"routehot\\m\\main.lua", "vh.notify('v3 ' .. tostring(vh.route_add({x = 9, y = 8, z = 9}, 'red')))\nerror('stops after it added one')\n");
        og.now += 600, oh.frame();
        check("routes: an edit that adds one and then doesn't load gives the last good version its route back", og.on == 4 && og.noted("v3 3") && og.to == "place 7 76603059",
              std::to_string(og.on) + " " + og.to);
        put(L"routehot\\m\\main.lua",
            "local mark = vh.route_add(21, 'red')\nvh.notify('v4 ' .. tostring(mark))\nvh.every(100, function() vh.notify('v4 has ' .. tostring(vh.route_info(mark) ~= nil)) end)\n"
            "vh.on('off', function() vh.notify('v4 off ' .. tostring(vh.route_remove(mark)) .. ' ' .. tostring(vh.route_remove(mark))) end)\n");
        og.now += 600, oh.frame();
        put(L"routehot\\m\\main.lua", "vh.route_add({x = 9, y = 8, z = 9})\nvh.route_add({x = 6, y = 8, z = 9})\nerror('stops after it added two')\n");
        og.now += 600, oh.frame();
        og.notes.clear();
        og.now += 200, oh.frame();
        check("routes: the good version still knows it by the id it had", og.on == 8 && og.to == "marker 21 859817522" && og.noted("v4 has true"), std::to_string(og.on) + " " + og.to);
        oh.event("off", "{}"), oh.frame();
        check("routes: and takes it off by that id, once", og.on == 0 && og.noted("v4 off true false"));
        put(L"routehot\\m\\main.lua", "vh.notify('v5 ' .. tostring(vh.route_add({x = 3, y = 8, z = 9})))\n");
        og.now += 600, oh.frame();
        og.on = 0;  // a mission took the room
        put(L"routehot\\m\\main.lua", "vh.route_add({x = 9, y = 8, z = 9})\nerror('stops after it added one, and the good version had lost its own')\n");
        og.now += 600, oh.frame();
        check("routes: a route the good version had lost already is not put back", og.on == 0 && og.last == 10, std::to_string(og.on) + " " + std::to_string(og.last));
        put(L"routehot\\m\\main.lua", "vh.notify('v6 ' .. tostring(vh.route_add({x = 2, y = 8, z = 9})))\n-- v6\n");
        og.now += 600, oh.frame();
        put(L"routehot\\m\\main.lua", "vh.notify('v4 has no route')\n-- v4\n");
        og.now += 600, oh.frame();
        check("routes: an edit without a route takes the old one off", og.on == 0 && og.noted("v4 has no route"));
        // While an edit loads it can call what the version before it exports, and that can change the route too
        const std::string offers = "local id = vh.route_add({x = 11, y = 8, z = 9})\nvh.exports.drop = function() vh.route_remove(id) end\n"
                                   "vh.exports.other = function() id = vh.route_add({x = 12, y = 8, z = 9}) return id end\nvh.on('drop', function() vh.notify('dropped ' .. tostring(vh.route_remove(id))) end)\n";
        put(L"routehot\\m\\main.lua", offers);
        og.now += 600, oh.frame();
        put(L"routehot\\m\\main.lua", "vh.route_add({x = 13, y = 8, z = 9})\nvh.import('m').drop()\nerror('stops after the good version took its own off')\n");
        og.now += 600, oh.frame();
        check("routes: one that the good version takes off while an edit loads is not put back", og.on == 0 && og.to == "place 13 76603059", std::to_string(og.on) + " " + og.to);
        put(L"routehot\\m\\main.lua", offers + "-- once more\n");
        og.now += 600, oh.frame();
        put(L"routehot\\m\\main.lua", "vh.route_remove(vh.route_add({x = 13, y = 8, z = 9}))\nvh.notify('other ' .. tostring(vh.import('m').other() ~= nil))\nerror('stops after the good version added another')\n");
        og.now += 600, oh.frame();
        check("routes: one that the good version adds while an edit loads stays", og.on != 0 && og.on == og.last && og.noted("other true") && og.to == "place 12 76603059", std::to_string(og.on) + " " + og.to);
        oh.event("drop", "{}"), oh.frame();
        check("routes: and the good version can still take it off", og.on == 0 && og.noted("dropped true"), std::to_string(og.on));
    }

    // ---- time-cycle variables (W6): by name or hash, nil/false for one the game doesn't have, a mod's own given back
    struct CycleGame : FakeGame {
        std::map<uint32_t, float> held;
        std::vector<uint32_t> cleared;
        uint32_t known = 0;
        bool timecycleVarGet(uint32_t v, float* out) override {
            if (v != known) return false;
            return *out = held.count(v) ? held[v] : 0.25f, true;
        }
        bool timecycleVarSet(uint32_t v, float x) override { return v == known && (held[v] = x, true); }
        void timecycleVarClear(uint32_t v) override { cleared.push_back(v), held.erase(v); }
    };
    CreateDirectoryW((g_root + L"\\cycle").c_str(), nullptr);
    put(L"cycle\\c\\main.lua", R"(
vh.notify("cycle key " .. vh.joaat("postfx_exposure"))
local before = vh.timecycle_var("postfx_exposure")
local set = vh.timecycle_var_set("postfx_exposure", -3)
local now = vh.timecycle_var(vh.joaat("postfx_exposure"))
vh.notify(string.format("cycle %.2f %s %.2f %s %s|%s", before, tostring(set), now, tostring(vh.timecycle_var("no_such_var")),
  tostring(vh.timecycle_var_set("no_such_var", 1)), tostring(pcall(vh.timecycle_var_set, "postfx_exposure"))))
vh.notify("cycle not mine " .. tostring(vh.timecycle_var_clear("color_temperature_tint")))
)");
    {
        CycleGame cg;
        lh::Host ch(cg);
        {  // the game knows postfx_exposure: learn its hash the way the mod makes it
            FakeGame probe;
            lh::Host ph(probe);
            ph.loadAll(g_root + L"\\cycle");
            for (auto& n : probe.notes)
                if (n.rfind("cycle key ", 0) == 0) cg.known = static_cast<uint32_t>(std::stoul(n.substr(10)));
        }
        ch.loadAll(g_root + L"\\cycle");
        check("timecycle: vh.timecycle_var reads, _set holds (read back), nil and false for a name the game hasn't, a missing value is an error",
              cg.noted("cycle 0.25 true -3.00 nil false|false"), cg.notes.empty() ? std::to_string(cg.known) : cg.notes[0]);
        check("timecycle: clearing a value the mod doesn't hold says false and leaves the game alone (another mod's)",
              cg.noted("cycle not mine false") && cg.cleared.empty());
        cg.cleared.clear();
        ch.loadAll(g_root + L"\\cycle");
        check("timecycle: a mod's held variable is given back when it reloads, and only that one",
              cg.cleared.size() == 1 && cg.cleared[0] == cg.known && cg.known != 0);
    }

    // ---- items and awards (W5): a count by name or hash, nil when unreadable; an award's id, nil when refused
    struct ItemGame : FakeGame {
        std::vector<std::string> did;
        int itemCount(Entity e, uint32_t item) override {
            return did.push_back("count " + std::to_string(e.a) + " " + std::to_string(item)), !isPed(e) || item == 7 ? -1 : item == 0x28B9713Fu ? 1 : 0;
        }
        int takeItem(Entity e, uint32_t item, int count) override {
            return did.push_back("take " + std::to_string(e.a) + " " + std::to_string(item) + " " + std::to_string(count)), isPed(e) && item == 0x28B9713Fu && count <= 2;
        }
        uint32_t itemAward(uint32_t award) override { return did.push_back("award " + std::to_string(award)), award == 0xA7328FCCu ? 0x55u : 0; }
    };
    CreateDirectoryW((g_root + L"\\items").c_str(), nullptr);
    put(L"items\\i\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
vh.notify(string.format("items %s %s %s %s %s|%s", tostring(vh.item_count(me, 0x28B9713F)), tostring(vh.item_count(me, 0xE3C07CEB)),
  tostring(vh.item_count(me, 7)), tostring(vh.item_award(0xA7328FCC)), tostring(vh.item_award("no_such_award")),
  tostring(pcall(vh.item_count, me))))
vh.notify(string.format("items hash %s %s %s %s", tostring(pcall(vh.item_count, me, 65.5)), tostring(pcall(vh.item_count, me, 0x100000001)),
  tostring(pcall(vh.timecycle_var, 1.5)), tostring(pcall(vh.text_label_get, 0x100000000))))
vh.notify("items key " .. vh.joaat("no_such_award"))
vh.notify(string.format("items take %s %s %s %s %s %s", tostring(vh.take_item(me, 0x28B9713F)), tostring(vh.take_item(me, 0x28B9713F, 2)),
  tostring(vh.take_item(me, 0x28B9713F, 3)), tostring(pcall(vh.take_item, me, 0x28B9713F, 0)), tostring(pcall(vh.take_item, me, 0x28B9713F, 65536)),
  tostring(pcall(vh.take_item, me, 0x28B9713F, 1.5))))
)");
    {
        ItemGame ig;
        ig.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ih(ig);
        ih.loadAll(g_root + L"\\items");
        std::string key;
        for (auto& n : ig.notes)
            if (n.rfind("items key ", 0) == 0) key = n.substr(10);
        check("items: vh.item_count gives a count (nil when unreadable), vh.item_award the game's id (nil when refused), a missing item is an error",
              ig.noted("items 1 0 nil 85 nil|false"), ig.notes.empty() ? "" : ig.notes[0]);
        const std::vector<std::string> want = {"count 5 683241791", "count 5 3821042923", "count 5 7", "award 2805108684", "award " + key,
                                               "take 5 683241791 1", "take 5 683241791 2", "take 5 683241791 3"};
        check("items: a fraction or a number over 32 bits is an error for an item, a time-cycle variable and a label, not a hash of its text",
              ig.noted("items hash false false false false"));
        check("items: vh.take_item says whether they were taken, takes 1 without a count, and a count that isn't 1 to 65535 is an error",
              ig.noted("items take true true false false false false"));
        check("items: the ped and the hashes reach the game (an award by name hashed)", ig.did == want, ig.did.empty() ? "" : ig.did[0]);
    }

    // ---- key claims (B26): a mod claims keys as itself, sees what else has them, and its claims go when it unloads
    struct KeyGame : FakeGame {
        std::vector<std::string> did;
        int next = 1;
        int inputClaim(const std::string& owner, const std::vector<int>& keys, const std::string& label) override {
            std::string k;
            for (int v : keys) k += std::to_string(v) + ",";
            did.push_back("claim " + owner + " " + k + " " + label);
            return keys.empty() ? 0 : next++;
        }
        void inputRelease(int id) override { did.push_back("release " + std::to_string(id)); }
        int inputConflicts(int id, std::string* with) override { return *with = id == 2 ? "larp: its menu" : "", id == 2; }
        std::string inputClaimsText() override { return "F7: spawn (keys)\n--\n--\n"; }
    };
    CreateDirectoryW((g_root + L"\\keys").c_str(), nullptr);
    put(L"keys\\k\\main.lua", R"(
local a, aw = vh.input_claim({0x76}, "spawn")
local b, bw = vh.input_claim({0x12, 0x50}, "duty")
local c, cw = vh.input_claim({}, "none")
local other = vh.input_release(99)
local mine = vh.input_release(a)
vh.notify(string.format("keys %s [%s] %s [%s] %s %s|%s %s|%s|%s", tostring(a), aw, tostring(b), bw, tostring(c), cw,
  tostring(other), tostring(mine), vh.input_claims(), tostring(pcall(vh.input_claim, 7))))
)");
    {
        KeyGame kg;
        {
        lh::Host kh(kg);
        kh.loadAll(g_root + L"\\keys");
        check("key claims: vh.input_claim gives an id and what else has the keys; bad keys nil and why; only the mod's own release",
              kg.noted("keys 1 [] 2 [larp: its menu] nil keys are 1 to 3 virtual-key codes, 1 to 254|false true|F7: spawn (keys)\n--\n--\n|false"),
              kg.notes.empty() ? "" : kg.notes[0]);
        }  // the host closes its mods
        const std::vector<std::string> want = {"claim k 118, spawn", "claim k 18,80, duty", "release 1", "release 2"};
        std::string got;
        for (auto& d : kg.did) got += d + "|";
        check("key claims: the mod's name and keys reach ViceHook, and its claims are released when it unloads", kg.did == want, got.c_str());
    }

    // ---- game fields (B25): read and write by name; nil and the reason when unavailable or the entity isn't one
    struct FieldGame : FakeGame {
        std::map<std::string, double> v;
        std::vector<std::string> did;
        bool gameFieldGet(Entity e, const char* name, double* out) override {
            if (e.a != 5 || !v.count(name)) return false;
            return *out = v[name], true;
        }
        bool gameFieldSet(Entity e, const char* name, double x) override {
            did.push_back(std::string(name) + "=" + std::to_string(static_cast<int>(x)) + " on " + std::to_string(e.a));
            if (e.a != 5 || !v.count(name)) return false;
            return v[name] = x, true;
        }
        int gameFieldInfo(const char* name, std::string* text) override {
            if (!strcmp(name, "vehicle.siren.state")) return *text = "unavailable: the siren code has changed", 0;
            if (v.count(name)) return *text = "a float of a vehicle", 1;
            return *text = "no game field of that name", -1;
        }
    };
    CreateDirectoryW((g_root + L"\\fields").c_str(), nullptr);
    put(L"fields\\f\\main.lua", R"(
local car = vh.native("PLAYER::PLAYER_PED_ID")
local a = vh.game_field(car, "vehicle.top_speed_modifier")
local set = vh.game_field_set(car, "vehicle.top_speed_modifier", 30)
local b = vh.game_field(car, "vehicle.top_speed_modifier")
local c, cwhy = vh.game_field(car, "vehicle.siren.state")
local d, dwhy = vh.game_field(car, "vehicle.nothing")
local ok, what = vh.game_field_info("vehicle.top_speed_modifier")
vh.notify(string.format("fields %s %s %s %s|%s %s|%s %s %s|%s", tostring(a), tostring(set), tostring(b), tostring(c), cwhy,
  tostring(d), dwhy, tostring(ok), what, tostring(pcall(vh.game_field, car))))
)");
    {
        FieldGame fg;
        fg.v["vehicle.top_speed_modifier"] = 1;
        fg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host fh(fg);
        fh.loadAll(g_root + L"\\fields");
        check("game fields: vh.game_field reads and writes by name; nil and the reason when unavailable or no such field; info says what it is",
              fg.noted("fields 1.0 true 30.0 nil|unavailable: the siren code has changed nil|no game field of that name true a float of a vehicle|false"),
              fg.notes.empty() ? "" : fg.notes[0]);
        check("game fields: the entity and the value reach the game", fg.did.size() == 1 && fg.did[0] == "vehicle.top_speed_modifier=30 on 5",
              fg.did.empty() ? "" : fg.did[0]);
    }

    // ---- what a ped wears (B38): the pieces as {item, category}, one taken off by its item (a name or a hash), a few by
    // category; nil and the reason when ViceHook can't tell (-1) or has no export (-2); the ped and the values reach the game
    struct WornGame : FakeGame {
        std::vector<std::pair<uint32_t, uint32_t>> worn{{0x11111111u, 0xAAAA0001u}, {0x22222222u, 0xAAAA0002u}, {0x33333333u, 0xAAAA0002u}};
        std::vector<std::string> did;
        int mode = 0;  // 0 works, -1 can't tell, -2 not in this ViceHook
        int pedWorn(Entity e, std::vector<std::pair<uint32_t, uint32_t>>* out) override {
            if (mode) return mode;
            if (e.a != 5) return -1;
            *out = worn;
            return static_cast<int>(worn.size());
        }
        int pedWornRemove(Entity e, uint32_t item) override {
            did.push_back("item " + std::to_string(item) + " on " + std::to_string(e.a));
            if (mode) return mode;
            if (!isPed(e)) return 0;
            for (size_t i = 0; i < worn.size(); i++)
                if (worn[i].first == item) return worn.erase(worn.begin() + i), 1;
            return 0;
        }
        int pedWornRemoveCategories(Entity e, const std::vector<uint32_t>& cats) override {
            std::string s = "cats";
            for (uint32_t c : cats) s += " " + std::to_string(c);
            did.push_back(s + " on " + std::to_string(e.a));
            if (mode) return mode;
            if (!isPed(e)) return 0;
            bool gone = false;
            for (size_t i = worn.size(); i-- > 0;)
                for (uint32_t c : cats)
                    if (worn[i].second == c) { worn.erase(worn.begin() + i), gone = true; break; }
            return gone ? 1 : 0;
        }
    };
    CreateDirectoryW((g_root + L"\\worn").c_str(), nullptr);
    put(L"worn\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a = vh.ped_worn(me)
local item, cat = a[2].item, a[2].category
local r1 = vh.ped_worn_remove(me, 0x11111111)
local r2 = vh.ped_worn_remove(me, 0x11111111)
local r3 = vh.ped_worn_remove_categories(me, {0xAAAA0002})
local r4 = vh.ped_worn_remove_categories(me, {0xAAAA0002})
local b = vh.ped_worn(me)
local bad, why = pcall(vh.ped_worn_remove_categories, me, {})
vh.notify(string.format("worn %d %d %d|%s %s %s %s|%d|%s", #a, item, cat, tostring(r1), tostring(r2), tostring(r3), tostring(r4), #b, tostring(bad)))
)");
    {
        WornGame wg;
        wg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\worn");
        check("ped worn: vh.ped_worn lists {item, category}, vh.ped_worn_remove takes one off, vh.ped_worn_remove_categories takes a category off; false when nothing was worn",
              wg.noted("worn 3 572662306 2863267842|true false true false|0|false"), wg.notes.empty() ? "" : wg.notes[0]);
        check("ped worn: the ped and the values reach the game", wg.did.size() == 4 && wg.did[0] == "item 286331153 on 5",
              wg.did.empty() ? "" : wg.did[0]);
    }
    {
        WornGame wg;
        wg.results[0x6471F11FF69D8A77ull] = {5, 6};
        CreateDirectoryW((g_root + L"\\worn2").c_str(), nullptr);
        put(L"worn2\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a, why = vh.ped_worn(me)
local r, why2 = vh.ped_worn_remove(me, "x")
vh.notify(string.format("%s|%s|%s|%s", tostring(a), tostring(why), tostring(r), tostring(why2)))
)");
        wg.mode = -2;
        lh::Host oh(wg);
        oh.loadAll(g_root + L"\\worn2");
        check("ped worn: nil and 'needs a newer ViceHook' when ViceHook has no export", wg.noted("nil|needs a newer ViceHook|nil|needs a newer ViceHook"),
              wg.notes.empty() ? "" : wg.notes[0]);
    }

    // ---- a ped's body controls (B38): the {id, value} list, a set by id (a name or a hash) that reads back, a value out of range
    // refused by the binding; nil and the reason when ViceHook can't tell (-1) or has no export (-2); the ped and the values reach the game
    struct BodyGame : FakeGame {
        std::vector<std::pair<uint32_t, float>> controls{{0x11111111u, 0.0f}, {0x22222222u, 0.5f}};
        std::vector<std::string> did;
        int mode = 0;  // 0 works, -1 can't tell, -2 not in this ViceHook
        int pedBody(Entity e, std::vector<std::pair<uint32_t, float>>* out) override {
            if (mode) return mode;
            if (e.a != 5) return -1;
            *out = controls;
            return static_cast<int>(controls.size());
        }
        int pedBodySet(Entity e, uint32_t id, float v) override {
            did.push_back("set " + std::to_string(id) + " " + std::to_string(static_cast<int>(v * 100)) + " on " + std::to_string(e.a));
            if (mode) return mode;
            if (!isPed(e)) return 0;
            for (auto& c : controls)
                if (c.first == id) return c.second = v, 1;
            return 0;
        }
    };
    CreateDirectoryW((g_root + L"\\body").c_str(), nullptr);
    put(L"body\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a = vh.ped_body(me)
local r1 = vh.ped_body_set(me, 0x22222222, -0.25)
local r2 = vh.ped_body_set(me, 0x33333333, 0.1)
local b = vh.ped_body(me)
local bad, why = pcall(vh.ped_body_set, me, 0x22222222, 11)
vh.notify(string.format("body %d %d %.2f|%s %s|%.2f|%s", #a, a[2].id, a[2].value, tostring(r1), tostring(r2), b[2].value, tostring(bad)))
)");
    {
        BodyGame bg;
        bg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host bh(bg);
        bh.loadAll(g_root + L"\\body");
        check("ped body: vh.ped_body lists {id, value}, vh.ped_body_set sets one by id and says false for a control the ped does not have; a value over 10 is refused",
              bg.noted("body 2 572662306 0.50|true false|-0.25|false"), bg.notes.empty() ? "" : bg.notes[0]);
        check("ped body: the ped, the id and the value reach the game", bg.did.size() == 2 && bg.did[0] == "set 572662306 -25 on 5",
              bg.did.empty() ? "" : bg.did[0]);
    }
    {
        BodyGame bg;
        bg.results[0x6471F11FF69D8A77ull] = {5, 6};
        CreateDirectoryW((g_root + L"\\body2").c_str(), nullptr);
        put(L"body2\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a, why = vh.ped_body(me)
local r, why2 = vh.ped_body_set(me, "x", 0)
vh.notify(string.format("%s|%s|%s|%s", tostring(a), tostring(why), tostring(r), tostring(why2)))
)");
        bg.mode = -2;
        lh::Host oh(bg);
        oh.loadAll(g_root + L"\\body2");
        check("ped body: nil and 'needs a newer ViceHook' when ViceHook has no export", bg.noted("nil|needs a newer ViceHook|nil|needs a newer ViceHook"),
              bg.notes.empty() ? "" : bg.notes[0]);
    }

    // ---- a car's wheels (B38): vh.vehicle_wheels lists {radius, rotation_speed, load, drive_share, driven}; nil and the reason for a vehicle it can't tell (-1) and an old ViceHook (-2)
    struct WheelGame : FakeGame {
        int mode = 0;
        int vehicleWheels(Entity e, std::vector<Wheel>* out) override {
            if (mode) return mode;
            if (e.a != 7) return -1;
            out->push_back({0.38f, 27.5f, 3570.f, 0.f, false});
            out->push_back({0.38f, 27.5f, 4100.f, 0.5f, true});
            return 2;
        }
    };
    for (int mode : {0, -1, -2}) {
        WheelGame wg;
        wg.mode = mode;
        wg.results[0x6471F11FF69D8A77ull] = {7, 6};
        const std::wstring dir = L"wheels" + std::to_wstring(-mode);
        CreateDirectoryW((g_root + L"\\" + dir).c_str(), nullptr);
        put((dir + L"\\w\\main.lua").c_str(), R"(
local car = vh.native("PLAYER::PLAYER_PED_ID")
local w, why = vh.vehicle_wheels(car)
if w then
  vh.notify(string.format("wheels %d %.2f %.1f %.0f %s %s %s", #w, w[1].radius, w[1].rotation_speed, w[2].load, tostring(w[1].driven), tostring(w[2].driven), tostring(w[2].drive_share)))
else
  vh.notify(string.format("%s|%s", tostring(w), tostring(why)))
end
)");
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\" + dir);
        const char* want = mode == 0 ? "wheels 2 0.38 27.5 4100 false true 0.5" : mode == -1 ? "nil|can't tell: not a vehicle, or a game build ViceHook doesn't know" : "nil|needs a newer ViceHook";
        check(mode == 0 ? "vehicle wheels: vh.vehicle_wheels lists each wheel's radius, rotation speed, load, drive share and whether it is driven"
                        : mode == -1 ? "vehicle wheels: nil and the reason when ViceHook can't tell for the vehicle" : "vehicle wheels: nil and 'needs a newer ViceHook' when ViceHook has no export",
              wg.noted(want), wg.notes.empty() ? "" : wg.notes[0]);
    }

    // ---- an item the game knows (B54): vh.item_info_add makes an item from another's info, vh.item_info_remove takes out only this mod's, vh.item_info_has asks the game; the mod's items go when it closes; nil and the reason for an old ViceHook
    struct ItemInfoGame : FakeGame {
        std::set<uint32_t> known{0xCA00E972u}, made;
        std::vector<std::string> did;
        int mode = 0;
        int itemInfoAdd(uint32_t n, uint32_t c) override {
            did.push_back("add " + std::to_string(n) + " " + std::to_string(c));
            if (mode) return mode;
            if (known.count(n) || made.count(n) || !(known.count(c) || made.count(c))) return 0;
            return made.insert(n), 1;
        }
        int itemInfoRemove(uint32_t k) override {
            did.push_back("remove " + std::to_string(k));
            if (mode) return mode;
            return made.erase(k) ? 1 : 0;
        }
        int itemInfoHas(uint32_t k) override { return mode ? mode : known.count(k) + made.count(k) ? 1 : 0; }
    };
    for (int mode : {0, -2}) {
        ItemInfoGame ig;
        ig.mode = mode;
        const std::wstring dir = L"iteminfo" + std::to_wstring(-mode);
        CreateDirectoryW((g_root + L"\\" + dir).c_str(), nullptr);
        put((dir + L"\\w\\main.lua").c_str(), R"(
local a, why = vh.item_info_add("vh_new_a", 0xCA00E972)
local again = vh.item_info_add("vh_new_a", 0xCA00E972)
local nosrc = vh.item_info_add("vh_new_b", 0x12345679)
local has = vh.item_info_has("vh_new_a")
local other = vh.item_info_remove(0xCA00E972)
vh.item_info_add("vh_new_c", 0xCA00E972)
local gone = vh.item_info_remove("vh_new_a")
vh.notify(string.format("%s|%s|%s|%s|%s|%s|%s", tostring(a), tostring(why), tostring(again), tostring(nosrc), tostring(has), tostring(other), tostring(gone)))
)");
        {
            lh::Host ih(ig);
            ih.loadAll(g_root + L"\\" + dir);
            const char* want = mode == 0 ? "true|nil|false|false|true|false|true" : "nil|needs a newer ViceHook|nil|nil|nil|false|false";
            check(mode == 0 ? "item info: vh.item_info_add makes an item from another's, refuses a repeat and a missing source, vh.item_info_has asks the game, and vh.item_info_remove only takes out this mod's"
                            : "item info: nil and 'needs a newer ViceHook' when ViceHook has no export",
                  ig.noted(want), ig.notes.empty() ? "" : ig.notes[0]);
            ih.close();
        }
        if (mode == 0) check("item info: the item a mod still has when it closes is taken out again", ig.made.empty() && ig.did.back().rfind("remove ", 0) == 0, ig.did.empty() ? "" : ig.did.back());
    }

    // ---- an award for the wardrobe (B54): vh.award_add makes an award that gives an item, vh.award_remove takes out only this mod's, vh.award_has asks the game; the mod's awards go when it closes, before its items; nil and the reason for an old ViceHook
    struct AwardGame : FakeGame {
        std::set<uint32_t> known{0xA7328FCCu}, made, items{0xCA00E972u}, likes{0xCA00E972u};
        std::vector<std::string> did;
        int mode = 0;
        int awardAdd(uint32_t n, uint32_t item, uint32_t like) override {
            did.push_back("add " + std::to_string(n));
            if (mode) return mode;
            if (known.count(n) || made.count(n) || !items.count(item) || !likes.count(like)) return 0;
            return made.insert(n), 1;
        }
        int awardRemove(uint32_t k) override {
            did.push_back("remove " + std::to_string(k));
            if (mode) return mode;
            return made.erase(k) ? 1 : 0;
        }
        int awardHas(uint32_t k) override { return mode ? mode : known.count(k) + made.count(k) ? 1 : 0; }
    };
    for (int mode : {0, -2}) {
        AwardGame ag;
        ag.mode = mode;
        const std::wstring dir = L"award" + std::to_wstring(-mode);
        CreateDirectoryW((g_root + L"\\" + dir).c_str(), nullptr);
        put((dir + L"\\w\\main.lua").c_str(), R"(
local a, why = vh.award_add("vh_award_a", 0xCA00E972, 0xCA00E972)
local again = vh.award_add("vh_award_a", 0xCA00E972, 0xCA00E972)
local noitem = vh.award_add("vh_award_b", 0x12345679, 0xCA00E972)
local nolike = vh.award_add("vh_award_c", 0xCA00E972, 0x12345679)
local has = vh.award_has("vh_award_a")
local other = vh.award_remove(0xA7328FCC)
vh.award_add("vh_award_d", "vh_no_item_name", 0xCA00E972)
local gone = vh.award_remove("vh_award_a")
vh.notify(string.format("%s|%s|%s|%s|%s|%s|%s|%s", tostring(a), tostring(why), tostring(again), tostring(noitem), tostring(nolike), tostring(has), tostring(other), tostring(gone)))
)");
        {
            lh::Host ih(ag);
            ih.loadAll(g_root + L"\\" + dir);
            const char* want = mode == 0 ? "true|nil|false|false|false|true|false|true" : "nil|needs a newer ViceHook|nil|nil|nil|nil|false|false";
            check(mode == 0 ? "award: vh.award_add makes an award, refuses a repeat, a missing item and a missing like, vh.award_has asks the game, and vh.award_remove only takes out this mod's"
                            : "award: nil and 'needs a newer ViceHook' when ViceHook has no export",
                  ag.noted(want), ag.notes.empty() ? "" : ag.notes[0]);
            ih.close();
        }
    }
    {
        // a mod that still holds an award when it closes: the award goes
        AwardGame ag;
        const std::wstring dir = L"award_left";
        CreateDirectoryW((g_root + L"\\" + dir).c_str(), nullptr);
        put((dir + L"\\w\\main.lua").c_str(), "vh.award_add('vh_award_left', 0xCA00E972, 0xCA00E972)\n");
        lh::Host ih(ag);
        ih.loadAll(g_root + L"\\" + dir);
        ih.close();
        check("award: the award a mod still has when it closes is taken out again", ag.made.empty() && !ag.did.empty() && ag.did.back().rfind("remove ", 0) == 0, ag.did.empty() ? "" : ag.did.back());
    }

    // ---- a price the store finds (B54): vh.item_price_add gives an item the price of another, vh.item_price_remove takes out only this mod's, vh.item_price_has asks the game; the mod's prices go when it closes; nil and the reason for an old ViceHook
    struct PriceGame : FakeGame {
        std::set<uint32_t> known{0xCA00E972u}, made;
        std::vector<std::string> did;
        int mode = 0;
        int itemPriceAdd(uint32_t n, uint32_t c) override {
            did.push_back("add " + std::to_string(n));
            if (mode) return mode;
            if (known.count(n) || made.count(n) || !(known.count(c) || made.count(c))) return 0;
            return made.insert(n), 1;
        }
        int itemPriceRemove(uint32_t k) override {
            did.push_back("remove " + std::to_string(k));
            if (mode) return mode;
            return made.erase(k) ? 1 : 0;
        }
        int itemPriceHas(uint32_t k) override { return mode ? mode : known.count(k) + made.count(k) ? 1 : 0; }
    };
    for (int mode : {0, -2}) {
        PriceGame pg;
        pg.mode = mode;
        const std::wstring dir = L"price" + std::to_wstring(-mode);
        CreateDirectoryW((g_root + L"\\" + dir).c_str(), nullptr);
        put((dir + L"\\w\\main.lua").c_str(), R"(
local a, why = vh.item_price_add("vh_price_a", 0xCA00E972)
local again = vh.item_price_add("vh_price_a", 0xCA00E972)
local nolike = vh.item_price_add("vh_price_b", 0x12345679)
local has = vh.item_price_has("vh_price_a")
local other = vh.item_price_remove(0xCA00E972)
vh.item_price_add("vh_price_c", "vh_price_a")
local gone = vh.item_price_remove("vh_price_a")
vh.notify(string.format("%s|%s|%s|%s|%s|%s|%s", tostring(a), tostring(why), tostring(again), tostring(nolike), tostring(has), tostring(other), tostring(gone)))
)");
        {
            lh::Host ih(pg);
            ih.loadAll(g_root + L"\\" + dir);
            const char* want = mode == 0 ? "true|nil|false|false|true|false|true" : "nil|needs a newer ViceHook|nil|nil|nil|false|false";
            check(mode == 0 ? "price: vh.item_price_add gives an item a price, refuses a repeat and a like with none, vh.item_price_has asks the game, and vh.item_price_remove only takes out this mod's"
                            : "price: nil and 'needs a newer ViceHook' when ViceHook has no export",
                  pg.noted(want), pg.notes.empty() ? "" : pg.notes[0]);
            ih.close();
        }
        if (mode == 0) check("price: the price a mod still has when it closes is taken out again", pg.made.empty() && pg.did.back().rfind("remove ", 0) == 0, pg.did.empty() ? "" : pg.did.back());
    }

    // ---- wheel items (W26): vh.wheel_item_add/remove/has reach the game with the key (a name hashed), true or false as it says, nil and the reason for an old ViceHook
    struct WheelItemGame : FakeGame {
        std::vector<std::string> did;
        int mode = 0;
        bool in = false;
        int wheelItemAdd(uint32_t key) override { did.push_back("add " + std::to_string(key)); return mode ? mode : (in = true); }
        int wheelItemRemove(uint32_t key) override { did.push_back("remove " + std::to_string(key)); if (mode) return mode; const bool was = in; in = false; return was; }
        int wheelItemHas(uint32_t key) override { did.push_back("has " + std::to_string(key)); return mode ? mode : in; }
    };
    for (int mode : {0, -2}) {
        WheelItemGame wg;
        wg.mode = mode;
        const std::wstring dir = L"wheel" + std::to_wstring(-mode);
        CreateDirectoryW((g_root + L"\\" + dir).c_str(), nullptr);
        put((dir + L"\\w\\main.lua").c_str(), R"(
local a, why = vh.wheel_item_add("weapon_egg_copy")
local h = vh.wheel_item_has(0xC00C2F64)
local r1 = vh.wheel_item_remove("weapon_egg_copy")
local r2 = vh.wheel_item_remove("weapon_egg_copy")
local e = pcall(vh.wheel_item_add, {})
vh.notify(string.format("%s|%s|%s|%s|%s|%s", tostring(a), tostring(why), tostring(h), tostring(r1), tostring(r2), tostring(e)))
)");
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\" + dir);
        const char* want = mode == 0 ? "true|nil|true|true|false|false" : "nil|needs a newer ViceHook|nil|nil|nil|false";
        check(mode == 0 ? "wheel items: vh.wheel_item_add, _has and _remove say what the game says, and a table is an error"
                        : "wheel items: nil and 'needs a newer ViceHook' when ViceHook has no export",
              wg.noted(want), wg.notes.empty() ? "" : wg.notes[0]);
        if (mode == 0) check("wheel items: the name is hashed, and only a remove of its own item reaches the game", std::count_if(wg.did.begin(), wg.did.end(), [](const std::string& d) { return d.rfind("remove ", 0) == 0; }) == 1 && wg.did[1] == "has " + std::to_string(0xC00C2F64u),
                             wg.did.empty() ? "" : wg.did[0]);
    }
    {  // a mod's wheel items go when the mod stops (a reload stops it first)
        WheelItemGame wg;
        CreateDirectoryW((g_root + L"\\wheelstop").c_str(), nullptr);
        put(L"wheelstop\\w\\main.lua", R"(
vh.wheel_item_add(0xC00C2F64)
vh.wheel_item_add(0x29E48687)
vh.wheel_item_remove(0x29E48687)
)");
        {
            lh::Host sh(wg);
            sh.loadAll(g_root + L"\\wheelstop");
        }
        const std::string want = "remove " + std::to_string(0xC00C2F64u);
        check("wheel items: a mod's item is taken out when the mod stops, and one it removed itself isn't asked again",
              wg.did.size() == 4 && wg.did[3] == want, wg.did.empty() ? "" : wg.did.back());
    }

    // ---- a car's pedals (B38): vh.vehicle_pedal reaches the game with the vehicle, the pedal, the value and the time; a bad pedal, value or time is an error; nil and the reason for an old ViceHook
    struct PedalGame : FakeGame {
        std::vector<std::string> did;
        int mode = 0;
        int vehiclePedal(Entity e, int pedal, float value, int ms) override {
            did.push_back(std::to_string(e.a) + " " + std::to_string(pedal) + " " + std::to_string(static_cast<int>(value * 100)) + " " + std::to_string(ms));
            if (mode) return mode;
            return e.a == 9;
        }
    };
    for (int mode : {0, -2}) {
        PedalGame pg;
        pg.mode = mode;
        pg.results[0x6471F11FF69D8A77ull] = {9, 6};
        const std::wstring dir = L"pedal" + std::to_wstring(-mode);
        CreateDirectoryW((g_root + L"\\\\" + dir).c_str(), nullptr);
        put((dir + L"\\\\w\\\\main.lua").c_str(), R"(
local car = vh.native("PLAYER::PLAYER_PED_ID")
local a, why = vh.vehicle_pedal(car, "gas", 0.5, 80)
local b = vh.vehicle_pedal(car, "brake", 1)
local e1 = pcall(vh.vehicle_pedal, car, "clutch", 0.5)
local e2 = pcall(vh.vehicle_pedal, car, "gas", 1.5)
local e3 = pcall(vh.vehicle_pedal, car, "gas", 0.5, 0)
vh.notify(string.format("%s|%s|%s|%s|%s|%s", tostring(a), tostring(why), tostring(b), tostring(e1), tostring(e2), tostring(e3)))
)");
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\\\" + dir);
        const char* want = mode == 0 ? "true|nil|true|false|false|false" : "nil|needs a newer ViceHook|nil|false|false|false";
        check(mode == 0 ? "vehicle pedal: vh.vehicle_pedal sends a pedal, true when the game took it, and a bad pedal, value or time is an error"
                        : "vehicle pedal: nil and 'needs a newer ViceHook' when ViceHook has no export",
              pg.noted(want), pg.notes.empty() ? "" : pg.notes[0]);
        if (mode == 0) check("vehicle pedal: the vehicle, the pedal, the value and the time reach the game (55 ms by default), and the errors never do", pg.did.size() == 2 && pg.did[0] == "9 0 50 80" && pg.did[1] == "9 1 100 55", pg.did.empty() ? "" : pg.did[0]);
    }

    // ---- B89: vh.money and vh.money_add
    struct MoneyGame : FakeGame {
        std::vector<std::string> did;
        int mode = 1;
        int64_t moneyGet(int which) override { return mode == -2 ? -2 : which == VH_MONEY_SAVINGS ? -1 : 100 + which; }
        int moneyAdd(int which, int64_t amount) override {
            did.push_back(std::to_string(which) + " " + std::to_string(amount));
            return mode;
        }
    };
    CreateDirectoryW((g_root + L"\\money").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\money\\money").c_str(), nullptr);
    put(L"money\\money\\main.lua", R"(
vh.notify(string.format("has %s %s %s", vh.money("wallet"), vh.money("stash"), vh.money("checking")))
local n, why = vh.money("savings")
vh.notify("savings " .. tostring(n) .. " " .. tostring(why))
local ok, no = vh.money_add("checking", -500)
vh.notify("out " .. tostring(ok) .. " " .. tostring(no))
vh.money_add("wallet", 500)
vh.notify("bad " .. tostring(pcall(vh.money, "pocket")) .. " " .. tostring(pcall(vh.money)) .. " " .. tostring(pcall(vh.money_add, "wallet", 0)) ..
  " " .. tostring(pcall(vh.money_add, "wallet", 1.5)) .. " " .. tostring(pcall(vh.money_add, "wallet", 1000000000)) .. " " .. tostring(pcall(vh.money_add, 5, 5)))
)");
    {
        auto run = [&](int mode) {
            MoneyGame g;
            g.mode = mode;
            lh::Host h(g);
            h.loadAll(g_root + L"\\money");
            return std::make_pair(g.notes, g.did);
        };
        auto has = [](const std::vector<std::string>& notes, const char* text) {
            return std::any_of(notes.begin(), notes.end(), [&](const std::string& n) { return n.find(text) != std::string::npos; });
        };
        const auto [notes, did] = run(1);
        check("vh.money: each kind reads its own balance, nil and why for one that can't be read",
              has(notes, "has 100 101 102") && has(notes, "savings nil the balance can't be read now"));
        check("vh.money_add: the kind and the signed amount reach the game, true when it took it",
              has(notes, "out true nil") && did.size() == 2 && did[0] == "2 -500" && did[1] == "0 500");
        check("vh.money, vh.money_add: another kind, 0, a fraction or too much is an error, and nothing is sent", has(notes, "bad false false false false false false"));
        const auto refused = run(0);
        check("vh.money_add: false and why when it's refused", has(refused.first, "out false refused, ViceHook.log says why"));
        const auto old = run(-2);
        check("vh.money, vh.money_add: nil and why with an older ViceHook",
              has(old.first, "savings nil needs a newer ViceHook") && has(old.first, "out nil needs a newer ViceHook"));
    }

    // ---- the line a ped says (N50): vh.ped_speech gives a table while it talks, nil alone when it is silent, nil and the reason for a ped it can't tell (-1) and an old ViceHook (-2)
    struct SpeechGame : FakeGame {
        int mode = 1;
        int pedSpeech(Entity e, VhPedSpeech* out) override {
            if (mode == 1 && e.a != 9) return -1;
            if (mode == 1) *out = {0xF25114D5u, 0x02333B10u, 0xA7D938A5u, 0xFFFFFFF0u, 350, 1800};
            return mode;
        }
    };
    for (int mode : {1, 0, -1, -2}) {
        SpeechGame sg;
        sg.mode = mode;
        sg.results[0x6471F11FF69D8A77ull] = {9, 6};
        const std::wstring dir = L"speech" + std::to_wstring(mode + 2);
        CreateDirectoryW((g_root + L"\\" + dir).c_str(), nullptr);
        put((dir + L"\\w\\main.lua").c_str(), R"(
local ped = vh.native("PLAYER::PLAYER_PED_ID")
local s, why = vh.ped_speech(ped)
if s then vh.notify(string.format("%d|%d|%d|%d|%d|%d", s.line, s.recording, s.voice, s.play, s.position, s.length))
else vh.notify(tostring(s) .. "|" .. tostring(why)) end
)");
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\" + dir);
        const char* want = mode == 1 ? "4065400021|36911888|2816030885|4294967280|350|1800" : mode == 0 ? "nil|nil" : mode == -1 ? "nil|can't tell: not a ped, a game build ViceHook doesn't know, or the call is off (ViceHook.log says why)" : "nil|needs a newer ViceHook";
        check(mode == 1    ? "ped speech: vh.ped_speech gives the line, the recording, the voice, the play, the position and the length, the hashes as whole numbers"
              : mode == 0  ? "ped speech: a silent ped gives nil and no reason"
              : mode == -1 ? "ped speech: nil and the reason for a ped ViceHook can't tell"
                           : "ped speech: nil and 'needs a newer ViceHook' when ViceHook has no export",
              sg.noted(want), sg.notes.empty() ? "" : sg.notes[0]);
    }
    // the mod that reads it in the game, tests/luamods/vh-fields: two silent frames, eight of a line, two silent ones. mode 0: nobody stands at the place
    struct SpeechModGame : FakeGame {
        int mode = 1, at = 0;
        std::vector<std::string> sent;
        uint32_t version() override { return 0x001300; }  // the mod asks for 0.19.0
        int world(int kind, const Vector3* pos, float radius, std::vector<Entity>* out) override {
            if (kind != VH_WORLD_PEDS || !pos || pos->x != 10.5f || pos->y != -20.25f || pos->z != 3.f || radius > 2) return -1;
            if (mode) out->push_back(Entity{9, 6}), out->push_back(Entity{8, 6});
            return static_cast<int>(out->size());
        }
        int pedSpeech(Entity e, VhPedSpeech* out) override {
            if (e.a != 9) return -1;
            if (++at <= 2 || at > 10) return 0;
            *out = {0xF25114D5u, 0x02333B10u, 0xA7D938A5u, 5, (at - 2) * 100, 1000};
            return 1;
        }
        int emit(const std::string& name, const std::string& json) override { return sent.push_back(name + " " + json), 1; }
    };
    CreateDirectoryW((g_root + L"\\speechmod").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\speechmod\\vh-fields").c_str(), nullptr);
    bool speechMod = true;
    for (const wchar_t* f : {L"main.lua", L"manifest.ini"}) speechMod &= CopyFileW((std::wstring(L"tests\\luamods\\vh-fields\\") + f).c_str(), (g_root + L"\\speechmod\\vh-fields\\" + f).c_str(), FALSE) != 0;
    check("vh-fields: the mod is copied (run luatest from the repo's folder)", speechMod);
    for (int mode : {1, 0}) {
        SpeechModGame mg;
        mg.mode = mode;
        lh::Host mh(mg);
        mh.loadAll(g_root + L"\\speechmod");
        mh.event("vhfields.speechwatch", R"({"x":10.500,"y":-20.250,"z":3.000})");
        for (int i = 0; i < 12; i++) mh.frame();
        mh.event("vhfields.speech", "{}");
        mh.frame();
        const std::string want = mode ? "\"1\\tN50 lua: vh.ped_speech gives a talking ped's line with a position that goes up, and nil for a silent one\\t12 frames, 8 answers, 0 of them bad, the position rose 7 times, 4 silent; first line f25114d5 "
                                        "recording 02333b10 voice a7d938a5 play 5, 100 of 1000 ms\""
                                      : "\"0\\tN50 lua: vh.ped_speech gives a talking ped's line with a position that goes up, and nil for a silent one\\t0 frames, 0 answers, 0 of them bad, the position rose 0 times, 0 silent; first no ped at the place\"";
        std::string all;
        for (const std::string& s : mg.sent) all += s + " | ";
        for (const std::string& s : mg.logs) all += s + " | ";
        check(mode ? "vh-fields: the game's test mod reads the line of the ped at the place, and reports it" : "vh-fields: nobody at the place is told as that",
              mg.sent.size() == 3 && mg.sent[1] == "vhfields.check " + want && mg.sent[2].rfind("vhfields.speechready", 0) == 0, all);
    }

    // ---- a ped's ammo (B38): vh.ped_ammo lists {weapon, magazine_size, rounds, total}, vh.ped_ammo_set reaches the game with the ped, the weapon and both numbers, a
    // weapon the game has no object for is false, numbers out of range are an error, and nil and the reason for a ped it can't tell (-1) and an old ViceHook (-2)
    struct AmmoGame : FakeGame {
        std::vector<std::string> did;
        int mode = 0;
        int pedAmmo(Entity e, std::vector<Ammo>* out) override {
            if (mode) return mode;
            if (e.a != 5) return -1;
            out->push_back({0x298D4E30u, 30, 30, 97});
            out->push_back({0xF2FB85F4u, 100, 20, 25000});
            return 2;
        }
        int pedAmmoSet(Entity e, uint32_t w, int rounds, int total) override {
            did.push_back("set " + std::to_string(e.a) + " " + std::to_string(w) + " " + std::to_string(rounds) + " " + std::to_string(total));
            if (mode) return mode;
            return e.a == 5 && w == 0x298D4E30u;
        }
    };
    CreateDirectoryW((g_root + L"\\ammo").c_str(), nullptr);
    put(L"ammo\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local list = vh.ped_ammo(me)
local set = vh.ped_ammo_set(me, 0x298D4E30, 10, 50)
local no = vh.ped_ammo_set(me, 0x12345678, 1, 2)
local bad = pcall(vh.ped_ammo_set, me, 0x298D4E30, 5, 4)
local big = pcall(vh.ped_ammo_set, me, 0x298D4E30, 1, 100001)
vh.notify(string.format("ammo %d %d %d %d %d %s %s %s %s", #list, list[1].weapon, list[1].magazine_size, list[1].rounds, list[1].total, tostring(set), tostring(no), tostring(bad), tostring(big)))
)");
    {
        AmmoGame ag;
        ag.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ah(ag);
        ah.loadAll(g_root + L"\\ammo");
        check("ped ammo: vh.ped_ammo lists a ped's weapons with the magazine size, rounds and total, vh.ped_ammo_set says true for a weapon the game has an object for and false for one it hasn't, a total below the rounds or over 100000 is an error",
              ag.noted("ammo 2 697126448 30 30 97 true false false false"), ag.notes.empty() ? "" : ag.notes[0]);
        check("ped ammo: the ped, the weapon and both numbers reach the game, and the errors never do", ag.did.size() == 2 && ag.did[0] == "set 5 697126448 10 50", ag.did.empty() ? "" : ag.did[0]);
    }
    for (int mode : {-1, -2}) {
        AmmoGame ag;
        ag.mode = mode;
        ag.results[0x6471F11FF69D8A77ull] = {5, 6};
        const std::wstring dir = L"ammo" + std::to_wstring(-mode);
        CreateDirectoryW((g_root + L"\\" + dir).c_str(), nullptr);
        put((dir + L"\\w\\main.lua").c_str(), R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a, why = vh.ped_ammo(me)
local s, why2 = vh.ped_ammo_set(me, 0x298D4E30, 1, 2)
vh.notify(string.format("%s|%s|%s|%s", tostring(a), tostring(why), tostring(s), tostring(why2)))
)");
        lh::Host oh(ag);
        oh.loadAll(g_root + L"\\" + dir);
        const char* want = mode == -2 ? "nil|needs a newer ViceHook|nil|needs a newer ViceHook" : "nil|can't tell: not a ped, or a game build ViceHook doesn't know|false|nil";
        check(mode == -2 ? "ped ammo: nil and 'needs a newer ViceHook' when ViceHook has no export" : "ped ammo: nil and the reason when ViceHook can't tell for the ped", ag.noted(want), ag.notes.empty() ? "" : ag.notes[0]);
    }

    // ---- a weapon type's aim numbers (B38): vh.weapon_stat by weapon (a name or a hash) and stat; the set reads back and is given back when the mod
    // closes; a number out of range is an error; nil and the reason for an old ViceHook (-3)
    struct StatGame : FakeGame {
        std::vector<std::string> did;
        double spread = 2.5;
        int mode = 0;
        int weaponStatGet(uint32_t w, const char* s, double* v) override {
            if (mode) return mode;
            if (w != 0x298D4E30u || strcmp(s, "accuracy_spread") != 0) return 0;
            return *v = spread, 1;
        }
        int weaponStatSet(uint32_t w, const char* s, double v) override {
            did.push_back("set " + std::to_string(w) + " " + s + " " + std::to_string(static_cast<int>(v * 100)));
            if (mode) return mode;
            if (w != 0x298D4E30u || strcmp(s, "accuracy_spread") != 0) return 0;
            return spread = v, 1;
        }
        int weaponStatClear(uint32_t w, const char* s) override {
            did.push_back(std::string("clear ") + std::to_string(w) + " " + s);
            spread = 2.5;
            return 1;
        }
    };
    CreateDirectoryW((g_root + L"\\wstat").c_str(), nullptr);
    put(L"wstat\\w\\main.lua", R"(
local a = vh.weapon_stat(0x298D4E30, "accuracy_spread")
local set = vh.weapon_stat_set(0x298D4E30, "accuracy_spread", 0.5)
local b = vh.weapon_stat(0x298D4E30, "accuracy_spread")
local no = vh.weapon_stat_set(0x298D4E30, "recoil_error_time", 1)
local unknown, why = vh.weapon_stat(0x12345678, "accuracy_spread")
local bad = pcall(vh.weapon_stat_set, 0x298D4E30, "accuracy_spread", 101)
local c = vh.weapon_stat_clear(0x298D4E30, "accuracy_spread")
local d = vh.weapon_stat_clear(0x298D4E30, "accuracy_spread")
vh.notify(string.format("stat %s %s %s %s %s %s %s %s", tostring(a), tostring(set), tostring(b), tostring(no), tostring(unknown), tostring(bad), tostring(c), tostring(d)))
vh.weapon_stat_set(0x298D4E30, "accuracy_spread", 0.25)
)");
    {
        StatGame sg;
        {
            lh::Host sh(sg);
            sh.loadAll(g_root + L"\\wstat");
            check("weapon stats: vh.weapon_stat reads a weapon's number, vh.weapon_stat_set changes it and says false for a weapon or stat the game refuses, a number over 100 is an error, the clear gives back only the mod's own",
                  sg.noted("stat 2.5 true 0.5 false nil false true false"), sg.notes.empty() ? "" : sg.notes[0]);
            sh.close();
        }
        check("weapon stats: a number still changed when the mod closes is given back", sg.did.size() >= 4 && sg.did.back() == "clear 697126448 accuracy_spread",
              sg.did.empty() ? "" : sg.did.back());
    }
    {
        StatGame sg;
        sg.mode = -3;
        CreateDirectoryW((g_root + L"\\wstat2").c_str(), nullptr);
        put(L"wstat2\\w\\main.lua", R"(
local a, why = vh.weapon_stat(0x298D4E30, "accuracy_spread")
local s, why2 = vh.weapon_stat_set(0x298D4E30, "accuracy_spread", 1)
vh.notify(string.format("%s|%s|%s|%s", tostring(a), tostring(why), tostring(s), tostring(why2)))
)");
        lh::Host oh(sg);
        oh.loadAll(g_root + L"\\wstat2");
        check("weapon stats: nil and 'needs a newer ViceHook' when ViceHook has no export", sg.noted("nil|needs a newer ViceHook|nil|needs a newer ViceHook"),
              sg.notes.empty() ? "" : sg.notes[0]);
    }

    // ---- the on-foot camera view (B38): vh.camera_view_mode reads 0 or 2 (nil and a reason for not yet, refused and an old ViceHook), the set asks for
    // a view and gives it back, a view that isn't one is an error, and a request still on when the mod closes is given back
    struct CamGame : FakeGame {
        std::vector<std::string> did;
        int view = 0, mode = 0;  // MODE: what cameraViewMode says when it can't give the view: 0 the view, -1 not yet, -2 refused, -3 old
        int reads = 0;
        int cameraViewMode() override { return reads++, mode ? mode : view; }
        bool cameraViewModeKnown() override { return mode != -3; }
        int cameraViewModeSet(int m) override {
            did.push_back("set " + std::to_string(m));
            if (mode == -3) return -3;
            if (mode == -2) return 0;
            view = m == -1 ? 0 : m;
            return 1;
        }
    };
    CreateDirectoryW((g_root + L"\\camview").c_str(), nullptr);
    put(L"camview\\w\\main.lua", R"(
local a = vh.camera_view_mode()
local set = vh.camera_view_mode_set(2)
local b = vh.camera_view_mode()
local bad = pcall(vh.camera_view_mode_set, 1)
vh.notify(string.format("cam %s %s %s %s", tostring(a), tostring(set), tostring(b), tostring(bad)))
)");
    {
        CamGame cg;
        {
            lh::Host ch(cg);
            ch.loadAll(g_root + L"\\camview");
            check("camera view: vh.camera_view_mode reads the view, vh.camera_view_mode_set asks for one, a view that isn't one is an error",
                  cg.noted("cam 0 true 2 false"), cg.notes.empty() ? "" : cg.notes[0]);
            ch.close();
        }
        check("camera view: the request still on when the mod closes is given back", cg.did.size() == 2 && cg.did[0] == "set 2" && cg.did[1] == "set -1",
              cg.did.empty() ? "" : cg.did.back());
    }
    {
        CamGame cg;
        CreateDirectoryW((g_root + L"\\camview2").c_str(), nullptr);
        put(L"camview2\\w\\main.lua", R"(
local a, why = vh.camera_view_mode()
local set, why2 = vh.camera_view_mode_set(2)
vh.notify(string.format("%s|%s|%s|%s", tostring(a), tostring(why):sub(1, 11), tostring(set), tostring(why2)))
)");
        cg.mode = -3;
        lh::Host oh(cg);
        oh.loadAll(g_root + L"\\camview2");
        check("camera view: nil and 'needs a newer ViceHook' when ViceHook has no export", cg.noted("nil|needs a new|nil|needs a newer ViceHook"),
              cg.notes.empty() ? "" : cg.notes[0]);
    }
    CreateDirectoryW((g_root + L"\\camview3").c_str(), nullptr);
    put(L"camview3\\w\\main.lua", "local ok, why = vh.camera_view_mode_set(-1)\nvh.notify('back ' .. tostring(ok) .. ' ' .. tostring(why))\n");
    for (const bool old : {false, true}) {  // reading the view starts the watch for the camera component (src/camview.cpp)
        CamGame cg;
        cg.mode = old ? -3 : 0;
        lh::Host oh(cg);
        oh.loadAll(g_root + L"\\camview3");
        check(old ? "camera view: -1 with no view to give back still says when ViceHook is too old" : "camera view: -1 with no view to give back asks the game nothing",
              cg.noted(old ? "back nil needs a newer ViceHook" : "back false nil") && cg.reads == 0 && cg.did.empty(),
              std::to_string(cg.reads) + (cg.notes.empty() ? "" : " " + cg.notes[0]));
    }

    // ---- a piece put on by its key (B38): vh.ped_worn_equip takes the 12-byte string of vh.ped_worn_keys; the ped and the key reach the game;
    // a string of another length is an error; nil and the reason when ViceHook has no export (-2)
    struct EquipGame : FakeGame {
        std::vector<std::string> did;
        int mode = 0;  // 0 works, -2 not in this ViceHook
        int pedWornEquip(Entity e, const std::string& key) override {
            did.push_back("equip " + std::to_string(e.a) + " " + std::to_string(static_cast<uint8_t>(key[0])) + " " + std::to_string(key.size()));
            if (mode) return mode;
            return isPed(e) && static_cast<uint8_t>(key[11]) == 0xFF;
        }
    };
    CreateDirectoryW((g_root + L"\\equip").c_str(), nullptr);
    put(L"equip\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local key = string.pack("<I4I4I4", 0x11111111, 0x44E21C90, 0xFF000000)
local a = vh.ped_worn_equip(me, key)
local b = vh.ped_worn_equip(me, string.pack("<I4I4I4", 0x11111111, 0x44E21C90, 0))
local bad = pcall(vh.ped_worn_equip, me, "short")
vh.notify(string.format("equip %s %s %s", tostring(a), tostring(b), tostring(bad)))
)");
    {
        EquipGame eg;
        eg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host eh(eg);
        eh.loadAll(g_root + L"\\equip");
        check("ped worn equip: vh.ped_worn_equip says true for a piece the game put on and false for one it did not; a key of another length is an error",
              eg.noted("equip true false false"), eg.notes.empty() ? "" : eg.notes[0]);
        check("ped worn equip: the ped and the key reach the game", eg.did.size() == 2 && eg.did[0] == "equip 5 17 12", eg.did.empty() ? "" : eg.did[0]);
    }
    {
        EquipGame eg;
        eg.results[0x6471F11FF69D8A77ull] = {5, 6};
        CreateDirectoryW((g_root + L"\\equip2").c_str(), nullptr);
        put(L"equip2\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a, why = vh.ped_worn_equip(me, string.pack("<I4I4I4", 1, 2, 0xFF000000))
vh.notify(string.format("%s|%s", tostring(a), tostring(why)))
)");
        eg.mode = -2;
        lh::Host oh(eg);
        oh.loadAll(g_root + L"\\equip2");
        check("ped worn equip: nil and 'needs a newer ViceHook' when ViceHook has no export", eg.noted("nil|needs a newer ViceHook"),
              eg.notes.empty() ? "" : eg.notes[0]);
    }

    // ---- bone transforms (B38): vh.bone_transform by tag or name, the offsets and scales reach the game, a refusal is false, the clears
    // give back only the mod's own transform and the turn stays, and the mod's transform is given back when it closes
    struct XformGame : FakeGame {
        std::vector<std::string> did;
        bool call(uint64_t id, const uint64_t* cells, int n, uint64_t* ret, std::string* why) override {
            if (id != 0xD1F0E9882BD42914ull) return FakeGame::call(id, cells, n, ret, why);
            return ret[0] = 1, true;  // DOES_ENTITY_EXIST: the ped is there when the mod closes
        }
        int boneSet(Entity e, int tag, float, float, float) override { did.push_back("turn " + std::to_string(e.a) + " " + std::to_string(tag)); return isPed(e); }
        void boneClear(Entity e, int tag) override { did.push_back("unturn " + std::to_string(e.a) + " " + std::to_string(tag)); }
        int boneTransformSet(Entity e, int tag, const float t[3], const float s[3]) override {
            did.push_back("xform " + std::to_string(e.a) + " " + std::to_string(tag) + " " + std::to_string(int(t[0] * 100)) + " " + std::to_string(int(s[2] * 100)));
            return isPed(e) && (tag == 0xD1AB || tag == 0x93F1) ? ((t[0] < 0 ? -t[0] : t[0]) <= 1.f && s[2] <= 4.f) : 0;
        }
        void boneTransformClear(Entity e, int tag) override { did.push_back("unxform " + std::to_string(e.a) + " " + std::to_string(tag)); }
    };
    CreateDirectoryW((g_root + L"\\bonex").c_str(), nullptr);
    put(L"bonex\\b\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
vh.bone_rotation(me, "SKEL_L_FOREARM", 0, 0, 80)
local a = vh.bone_transform(me, "SKEL_L_FOREARM", 0.1, 0, 0, 1, 1, 2)
local b = vh.bone_transform(me, 0x93F1, 0, 0, 0, 1, 1, 1)
local c = vh.bone_transform(me, 0x1234, 0, 0, 0, 1, 1, 1)
local d = vh.bone_transform(me, 0xD1AB, 2, 0, 0, 1, 1, 1)
local bad = pcall(vh.bone_transform, me, "SKEL_HEAD", 0, 0, 0, 1, 1)
local e = vh.bone_transform_clear(me, "SKEL_L_FOREARM")
local f = vh.bone_transform_clear(me, "SKEL_L_FOREARM")
local g = vh.bone_rotation_clear(me, "SKEL_L_FOREARM")
vh.notify(string.format("bonex %s %s %s %s %s|%s %s %s", tostring(a), tostring(b), tostring(c), tostring(d), tostring(bad), tostring(e), tostring(f), tostring(g)))
vh.bone_transform(me, "SKEL_L_FOREARM", 0.1, 0, 0, 1, 1, 1)
)");
    {
        XformGame xg;
        xg.results[0x6471F11FF69D8A77ull] = {5, 6};
        {
            lh::Host xh(xg);
            xh.loadAll(g_root + L"\\bonex");
            const std::string told = xg.notes.empty() ? "" : xg.notes[0];
            xh.close();
            check("bone transforms: vh.bone_transform says true for a bone the game took, false for one it refused or a value out of range; a missing scale is an error; the clears give back only the mod's own transform",
                  told == "bonex true true false false false|true false true", told.c_str());
        }
        const std::vector<std::string> want = {"turn 5 53675", "xform 5 53675 10 200", "xform 5 37873 0 100", "xform 5 4660 0 100", "xform 5 53675 200 100",
                                               "unxform 5 53675", "unturn 5 53675"};
        bool same = xg.did.size() >= want.size() && std::equal(want.begin(), want.end(), xg.did.begin());
        check("bone transforms: the bone, the offset and the scale reach the game, the transform clear is not the turn clear", same, xg.did.empty() ? "" : xg.did[0]);
        check("bone transforms: a transform still set when the mod closes is given back", !xg.did.empty() && xg.did.back() == "unxform 5 53675",
              xg.did.empty() ? "" : xg.did.back());
    }

    // ---- many bones in one call (B91): vh.bones reads the whole list first, sends it as one call, says which bones were refused, clears
    // only the mod's own, and what is still set when the mod closes is given back
    struct BonesGame : XformGame {
        int answer = 0;  // -1: not in this ViceHook, -2: this game build isn't known
        int bonesSet(Entity e, VhBonePose* b, int n) override {
            if (answer) return answer;
            std::string line = "bones " + std::to_string(e.a);
            int done = 0;
            for (int i = 0; i < n; i++) {
                line += " " + std::to_string(b[i].tag) + ":" + std::to_string(b[i].flags) + ":" + std::to_string(int(b[i].rot[2])) + ":" +
                        std::to_string(int(b[i].pos[0] * 100)) + ":" + std::to_string(int(b[i].scale[2] * 100));
                b[i].result = b[i].tag == 0xD1AB || b[i].tag == 0x93F1 || b[i].tag == 0x872E;
                done += b[i].result != 0;
            }
            did.push_back(line);
            return done;
        }
    };
    CreateDirectoryW((g_root + L"\\bonesx").c_str(), nullptr);
    put(L"bonesx\\b\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local n, no = vh.bones(me, {
  {bone = "SKEL_L_FOREARM", rot = {0, 0, 80}},
  {bone = 0x93F1, pos = {0.5, 0, 0}},
  {bone = 0x1234, rot = {1, 2, 3}, scale = {1, 1, 2}},
  {bone = 0x1235, clear = true},
  {bone = "NO_SUCH_BONE", rot = {0, 0, 1}},
})
vh.notify(string.format("bones %s %d %s %s", tostring(n), #no, tostring(no[1]), tostring(no[2])))
n, no = vh.bones(me, {{bone = 0xD1AB, clear = true}, {bone = 0x872E, rot = {0, 0, 7}}})
vh.notify(string.format("then %s %d", tostring(n), #no))
n, no = vh.bones(me, {})
vh.notify(string.format("none %s %d", tostring(n), #no))
local many = {}
for i = 1, 1025 do many[i] = {bone = i, rot = {0, 0, 0}} end
local good = {bone = 1, rot = {0, 0, 0}}
local wrong = {
  {{good, 5}, "bone 2 is not a table"},
  {{good, {rot = {0, 0, 0}}}, "bone 2 has no bone tag or name"},
  {{good, {bone = "SKEL_HEAD", rot = {0, 0, 0}}, {bone = 1, rot = {0, 0, 0}}}, "bone 3 is the same bone as bone 1"},
  {{good, {bone = 2, rot = {0, 0}}}, "bone 2: rot is a table of three numbers"},
  {{good, {bone = 2, pos = 5}}, "bone 2: pos is a table of three numbers"},
  {{good, {bone = 2, scale = {1, 1, 1}, clear = true}}, "bone 2 has clear and also rot, pos or scale"},
  {{good, {bone = 2}}, "bone 2 needs rot, pos, scale or clear"},
  {{good, {bone = 70000, rot = {0, 0, 0}}}, "bone 2: not a bone tag"},
  {{good, {bone = 1.5, rot = {0, 0, 0}}}, "bone 2: not a bone tag"},
  {many, "at most 1024 bones"},
}
local said = 0
for _, w in ipairs(wrong) do
  local ok, err = pcall(vh.bones, me, w[1])
  if not ok and tostring(err):find(w[2], 1, true) then said = said + 1 else vh.notify("wrong: " .. w[2] .. " / " .. tostring(err)) end
end
vh.notify("errors " .. said .. " of " .. #wrong)
)");
    CreateDirectoryW((g_root + L"\\bonesx2").c_str(), nullptr);
    put(L"bonesx2\\b\\main.lua", R"(
local n, why = vh.bones(vh.native("PLAYER::PLAYER_PED_ID"), {{bone = 1, rot = {0, 0, 0}}})
vh.notify(string.format("%s|%s", tostring(n), tostring(why)))
)");
    {
        BonesGame bg;
        bg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host bh(bg);
        bh.loadAll(g_root + L"\\bonesx");
        auto line = [](const std::vector<std::string>& v, size_t i) { return i < v.size() ? v[i] : std::string(); };
        check("bones: vh.bones returns how many were done and the refused ones as the list names them; a clear of a bone the mod never set is done",
              line(bg.notes, 0) == "bones 3 2 4660 NO_SUCH_BONE" && line(bg.notes, 1) == "then 2 0" && line(bg.notes, 2) == "none 0 0",
              line(bg.notes, 0) + " / " + line(bg.notes, 1) + " / " + line(bg.notes, 2));
        check("bones: a list with a mistake in it is an error that names the entry", line(bg.notes, 3) == "errors 10 of 10", line(bg.notes, 3));
        const std::string all = "bones 5 53675:1:80:0:100 37873:2:0:50:100 4660:3:3:0:200 ";
        check("bones: the list reaches the game in one call, a pos without a scale has scale 1, and a list with a mistake doesn't reach it",
              bg.did.size() == 2 && bg.did[0].rfind(all, 0) == 0 && bg.did[1] == "bones 5 53675:5:0:0:100 34606:1:7:0:100",
              line(bg.did, 0) + " / " + line(bg.did, 1) + " / " + line(bg.did, 2));
        bg.did.clear();
        bh.close();
        std::sort(bg.did.begin(), bg.did.end());
        check("bones: what is still set when the mod closes is given back, and nothing else", bg.did == std::vector<std::string>{"unturn 5 34606", "unxform 5 37873"},
              line(bg.did, 0) + " / " + line(bg.did, 1) + " / " + line(bg.did, 2));
    }
    // Two mods on one ped, one of them on the root bone, whose tag is 0: the plain clears take 0 as every bone, whoever set it
    struct RootGame : FakeGame {
        std::set<std::string> set;
        bool lists = true;  // false: a ViceHook without pedBonesSet
        static std::string key(const char* what, int tag) { return what + std::to_string(tag); }
        void drop(const std::string& what, int tag) {
            for (auto it = set.begin(); it != set.end();) it = !it->rfind(what, 0) && (!tag || *it == what + std::to_string(tag)) ? set.erase(it) : std::next(it);
        }
        int boneSet(Entity, int tag, float, float, float) override { return set.insert(key("turn", tag)), 1; }
        int boneTransformSet(Entity, int tag, const float*, const float*) override { return set.insert(key("move", tag)), 1; }
        void boneClear(Entity, int tag) override { drop("turn", tag); }
        void boneTransformClear(Entity, int tag) override { drop("move", tag); }
        int bonesSet(Entity, VhBonePose* b, int n) override {
            if (!lists) return -1;
            for (int i = 0; i < n; i++) {
                if (b[i].flags & VH_BONE_CLEAR && b[i].flags & VH_BONE_ROTATION) set.erase(key("turn", b[i].tag));
                if (b[i].flags & VH_BONE_CLEAR && b[i].flags & VH_BONE_TRANSFORM) set.erase(key("move", b[i].tag));
                b[i].result = 1;
            }
            return n;
        }
        std::string all() const {
            std::string t;
            for (const auto& s : set) t += s + " ";
            return t;
        }
    };
    {
        RootGame rg;
        rg.results[0x6471F11FF69D8A77ull] = {5, 6};
        rg.results[0xD1F0E9882BD42914ull] = {1};  // DOES_ENTITY_EXIST
        const std::string bend = "local ped = vh.native('PLAYER::PLAYER_PED_ID')\nvh.bone_rotation(ped, TAG, 1, 0, 0)\nvh.bone_transform(ped, TAG, 0.1, 0, 0, 1, 1, 1)\n";
        CreateDirectoryW((g_root + L"\\bonesroot").c_str(), nullptr);
        put(L"bonesroot\\a\\main.lua", "TAG = 0\n" + bend);
        put(L"bonesroot\\b\\main.lua", "TAG = 5\n" + bend);
        lh::Host rh(rg);
        rh.loadAll(g_root + L"\\bonesroot");
        const std::string both = rg.all();
        put(L"bonesroot\\a\\main.lua", "-- nothing\n");
        rh.reloadMod(0);
        check("bones: a mod that bent the root bone (tag 0) and stops leaves another mod's bones on that ped", both == "move0 move5 turn0 turn5 " && rg.all() == "move5 turn5 ",
              both + "/ " + rg.all());
        put(L"bonesroot\\a\\main.lua", "TAG = 0\n" + bend + "vh.notify(tostring(vh.bone_rotation_clear(ped, 0)))\n");
        rh.reloadMod(0);
        const std::string turned = rg.all();
        put(L"bonesroot\\a\\main.lua", "TAG = 0\n" + bend + "vh.notify(tostring(vh.bone_transform_clear(ped)))\n");
        rh.reloadMod(0);
        check("bones: the clears of the root bone, by its tag and by no bone, leave them too",
              turned == "move0 move5 turn5 " && rg.all() == "move5 turn0 turn5 " && rg.noted("true") && !rg.noted("false"), turned + "/ " + rg.all());
        rg.lists = false;
        put(L"bonesroot\\a\\main.lua", "-- nothing\n");
        rh.reloadMod(0);
        check("bones: a ViceHook without the list call still takes the root bone's turn back", !rg.set.count("turn0"), rg.all());
    }
    const std::pair<int, const char*> no[] = {{-1, "nil|needs a newer ViceHook"}, {-2, "nil|not on this game build"}};
    for (const auto& [answer, want] : no) {
        BonesGame bg;
        bg.results[0x6471F11FF69D8A77ull] = {5, 6};
        bg.answer = answer;
        lh::Host bh(bg);
        bh.loadAll(g_root + L"\\bonesx2");
        const std::string told = bg.notes.empty() ? "" : bg.notes[0];
        check("bones: nil and the reason when this ViceHook or this game build can't do it", told == want, told);
    }

    // ---- a ped's pieces with their keys (B38): {item, category, key}, the key a 12-byte string and absent for a piece with none; nil and
    // the reason when ViceHook can't tell (-1) or has no export (-2)
    struct WornKeyGame : FakeGame {
        int mode = 0;  // 0 works, -1 can't tell, -2 not in this ViceHook
        int pedWornKeys(Entity e, std::vector<WornKey>* out) override {
            if (mode) return mode;
            if (e.a != 5) return -1;
            out->push_back({0x11111111u, 0xAAAA0001u, std::string("\x11\x11\x11\x11\x22\x22\x22\x22\x13\x00\x0F\xFF", 12)});
            out->push_back({0x33333333u, 0xAAAA0002u, std::string()});
            return 2;
        }
    };
    CreateDirectoryW((g_root + L"\\wornkey").c_str(), nullptr);
    put(L"wornkey\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a = vh.ped_worn_keys(me)
local k = a[1].key
vh.notify(string.format("keys %d %d %d|%d %d %d|%s", #a, a[1].item, a[1].category, #k, k:byte(1), k:byte(12), tostring(a[2].key)))
)");
    {
        WornKeyGame kg;
        kg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host kh(kg);
        kh.loadAll(g_root + L"\\wornkey");
        check("ped worn keys: vh.ped_worn_keys lists {item, category, key} with a 12-byte key, and no key for a piece that has none",
              kg.noted("keys 2 286331153 2863267841|12 17 255|nil"), kg.notes.empty() ? "" : kg.notes[0]);
    }
    {
        WornKeyGame kg;
        kg.results[0x6471F11FF69D8A77ull] = {5, 6};
        CreateDirectoryW((g_root + L"\\wornkey2").c_str(), nullptr);
        put(L"wornkey2\\w\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local a, why = vh.ped_worn_keys(me)
vh.notify(string.format("%s|%s", tostring(a), tostring(why)))
)");
        kg.mode = -2;
        lh::Host oh(kg);
        oh.loadAll(g_root + L"\\wornkey2");
        check("ped worn keys: nil and 'needs a newer ViceHook' when ViceHook has no export", kg.noted("nil|needs a newer ViceHook"),
              kg.notes.empty() ? "" : kg.notes[0]);
    }

    // ---- bone poses (W9): a bone by tag or name (the tags W9 read from the game), one entry per (ped, tag), the mod's
    // own given back on reload, a ped that is gone left alone
    struct BoneGame : FakeGame {
        std::vector<std::string> did;
        uint64_t gone = 0;  // a ped handle that no longer exists
        bool call(uint64_t id, const uint64_t* cells, int n, uint64_t* ret, std::string* why) override {
            if (id != 0xD1F0E9882BD42914ull) return FakeGame::call(id, cells, n, ret, why);
            return ret[0] = cells[0] != gone, true;  // DOES_ENTITY_EXIST
        }
        int boneSet(Entity e, int tag, float x, float, float z) override {
            did.push_back("set " + std::to_string(e.a) + " " + std::to_string(tag) + " " + std::to_string(int(x)) + " " + std::to_string(int(z)));
            return isPed(e) && (tag == 0xD1AB || tag == 0x93F1 || tag == 0x872E);
        }
        void boneClear(Entity e, int tag) override { did.push_back("clear " + std::to_string(e.a) + " " + std::to_string(tag)); }
    };
    CreateDirectoryW((g_root + L"\\bone").c_str(), nullptr);
    put(L"bone\\b\\main.lua", R"(
local me = vh.native("PLAYER::PLAYER_PED_ID")
local other = vh.native("PLAYER::GET_PLAYER_PED", 0)
local s1 = vh.bone_rotation(me, "SKEL_L_FOREARM", 0, 0, 80)
for _ = 1, 3 do vh.bone_rotation(me, 0xD1AB, 0, 0, 80) end
local s2 = vh.bone_rotation(me, "skel_l_upperarm", 10, 0, 0)
local s3 = vh.bone_rotation(me, 0x1234, 0, 0, 1)
vh.bone_rotation(other, "SKEL_L_HAND", 0, 0, 5)
vh.notify(string.format("bone %s %s %s|%s %s %s", tostring(s1), tostring(s2), tostring(s3),
  tostring(pcall(vh.bone_rotation, me, 1.5, 0, 0, 0)), tostring(pcall(vh.bone_rotation, me, 0x10000, 0, 0, 0)),
  tostring(pcall(vh.bone_rotation, me, "SKEL_HEAD", 0, 0))))
vh.notify(string.format("bone clear %s %s", tostring(vh.bone_rotation_clear(me, "SKEL_L_UPPERARM")),
  tostring(vh.bone_rotation_clear(me, "SKEL_HEAD"))))
)");
    {
        BoneGame bg;
        bg.results[0x6471F11FF69D8A77ull] = {5, 6};
        bg.results[0x2DFE46C8D8A0DAA1ull] = {9, 6};
        lh::Host bh(bg);
        bh.loadAll(g_root + L"\\bone");
        check("bones: vh.bone_rotation says true for a bone the game turned, false for one it refused; a float tag, one over "
              "16 bits and a missing angle are errors", bg.noted("bone true true false|false false false"), bg.notes.empty() ? "" : bg.notes[0]);
        const std::vector<std::string> want = {"set 5 53675 0 80", "set 5 53675 0 80", "set 5 53675 0 80", "set 5 53675 0 80",
                                               "set 5 37873 10 0", "set 5 4660 0 1"};
        bool sets = bg.did.size() > want.size() && std::equal(want.begin(), want.end(), bg.did.begin());
        check("bones: names hash to the tags W9 read from the game (SKEL_L_FOREARM 0xD1AB, skel_l_upperarm 0x93F1)", sets,
              bg.did.empty() ? "" : bg.did[0]);
        check("bones: clearing gives back only the mod's own bone (false for one it never set)",
              bg.noted("bone clear true false") && std::count(bg.did.begin(), bg.did.end(), "clear 5 37873") == 1);
    }
    {  // the reload: the forearm set four times is given back once; a ped that is gone is left alone
        BoneGame bg;
        bg.results[0x6471F11FF69D8A77ull] = {5, 6};
        bg.results[0x2DFE46C8D8A0DAA1ull] = {9, 6};
        lh::Host bh(bg);
        bh.loadAll(g_root + L"\\bone");
        bg.did.clear();
        bg.gone = 9;
        bh.close();
        const std::vector<std::string> want = {"clear 5 53675"};
        check("bones: a closing mod gives back its own bones once each, and leaves a ped that no longer exists alone",
              bg.did == want, bg.did.empty() ? "none" : bg.did[0]);
    }

    // ---- license plates (W23): the 8 characters come back as the game gave them (the blanks kept), a set is the game's
    // yes or no (no once the plate is drawn) and the text goes through as given, an older ViceHook says so
    struct PlateGame : FakeGame {
        std::vector<std::string> did;
        bool old = false, made = true, drawn = false;
        int plateGet(Entity, std::string* t) override {
            if (old) return -1;
            if (made) *t = "AH3  76Y";
            return made;
        }
        int plateSet(Entity, const std::string& t) override {
            did.push_back(t);
            return old ? -1 : !drawn && !t.empty() && t.size() <= 8;
        }
    };
    CreateDirectoryW((g_root + L"\\plate").c_str(), nullptr);
    put(L"plate\\p\\main.lua", R"(
local car = vh.native("PLAYER::PLAYER_PED_ID")
local p, why = vh.vehicle_plate(car)
local a, awhy = vh.vehicle_plate_set(car, "kt7  42z")
local b = vh.vehicle_plate_set(car, "A\0B")
vh.notify(string.format("plate [%s] %s|%s %s|%s", tostring(p), tostring(why), tostring(a), tostring(awhy), tostring(b)))
)");
    {
        PlateGame pg;
        pg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\plate");
        check("plates: vh.vehicle_plate gives the 8 characters with the blanks kept, vh.vehicle_plate_set says true and passes the "
              "text on as given, text with a NUL in it is false without asking the game",
              pg.noted("plate [AH3  76Y] nil|true nil|false") && pg.did == std::vector<std::string>{"kt7  42z"},
              pg.notes.empty() ? "" : pg.notes[0]);
    }
    {
        PlateGame pg;
        pg.made = false;
        pg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\plate");
        check("plates: a car with no plate object yet is nil and \"no plate yet\"", pg.noted("plate [nil] no plate yet|true nil|false"),
              pg.notes.empty() ? "" : pg.notes[0]);
    }
    {
        PlateGame pg;
        pg.drawn = true;
        pg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\plate");
        check("plates: a plate the game has drawn is a false from vh.vehicle_plate_set, not hidden",
              pg.noted("plate [AH3  76Y] nil|false nil|false"), pg.notes.empty() ? "" : pg.notes[0]);
    }
    {
        PlateGame pg;
        pg.old = true;
        pg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\plate");
        check("plates: a ViceHook without the calls gives nil and \"needs a newer ViceHook\"",
              pg.noted("plate [nil] needs a newer ViceHook|nil needs a newer ViceHook|false"), pg.notes.empty() ? "" : pg.notes[0]);
    }
    // W28: vh.paint_nearest and vh.vehicle_paint_nearest
    struct PaintGame : FakeGame {
        bool old = false, refuse = false;
        std::vector<std::string> did;
        int paintNearest(bool apply, Entity, int slot, uint32_t rgb, PaintPick* out) override {
            did.push_back(std::string(apply ? "put " : "look ") + std::to_string(slot) + " " + std::to_string(rgb));
            if (old) return -1;
            if (apply && refuse) return 0;
            out->part = 0xC2526BAEu, out->colour = 0xB31B37u, out->distance = 2.5f;
            return 1;
        }
    };
    CreateDirectoryW((g_root + L"\\paint").c_str(), nullptr);
    put(L"paint\\p\\main.lua", R"(
local car = vh.native("PLAYER::PLAYER_PED_ID")
local a, b, c = vh.paint_nearest(1, 0xB31B37)
local d, e = vh.paint_nearest(1, "#b31b37")
local f, g = vh.paint_nearest(6, 0)
local h, i, j = vh.vehicle_paint_nearest(car, 3, "ff00ff")
local ok, err = pcall(vh.paint_nearest, 1, 0x1000000)
local ok2, err2 = pcall(vh.paint_nearest, 1, "pink")
vh.notify(string.format("paint %s %s %.1f|%s %s|%s %s|%s %s %.1f|%s|%s", tostring(a), tostring(b), c or -1, tostring(d), tostring(e), tostring(f), tostring(g), tostring(h), tostring(i), j or -1, tostring(ok), tostring(ok2)))
)");
    {
        PaintGame pg;
        pg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\paint");
        check("paint: vh.paint_nearest gives the part, the colour and the distance for a number or a #rrggbb string, a slot outside 1 to 5 is nil and a reason "
              "without asking the game, vh.vehicle_paint_nearest puts it on a car, and a colour out of range or not a colour is an error",
              pg.noted("paint 3260181422 11737911 2.5|3260181422 11737911|nil slot is 1 to 5 (Paint 1 to Paint 5)|3260181422 11737911 2.5|false|false") &&
                  pg.did == std::vector<std::string>{"look 1 11737911", "look 1 11737911", "put 3 16711935"},
              pg.notes.empty() ? "" : pg.notes[0]);
    }
    {
        PaintGame pg;
        pg.old = true;
        pg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\paint");
        check("paint: a ViceHook without the calls gives nil and \"needs a newer ViceHook\"",
              pg.noted("paint nil needs a newer ViceHook -1.0|nil needs a newer ViceHook|nil slot is 1 to 5 (Paint 1 to Paint 5)|nil needs a newer ViceHook -1.0|false|false"),
              pg.notes.empty() ? "" : pg.notes[0]);
    }
    {
        PaintGame pg;
        pg.refuse = true;
        pg.results[0x6471F11FF69D8A77ull] = {5, 6};
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\paint");
        check("paint: a car the game won't take the part for is nil and a reason, the lookup still works",
              pg.noted("paint 3260181422 11737911 2.5|3260181422 11737911|nil slot is 1 to 5 (Paint 1 to Paint 5)|nil the game would not put that part on this vehicle -1.0|false|false"),
              pg.notes.empty() ? "" : pg.notes[0]);
    }

    // ---- thumbnails (W19): the export's answer is the Lua answer: an id (0 is one), nil and "pending", nil and the export's
    // reason, nil and "needs a newer ViceHook"; the size defaults to 256 and the range is the export's to check
    struct ThumbGame : FakeGame {
        std::vector<std::string> did;
        bool old = false;
        int thumb(const std::string& kind, const std::string& key, int size, std::string* why) override {
            did.push_back(kind + " " + key + " " + std::to_string(size));
            if (old) return -3;
            if (kind == "ped") return *why = "no pictures of kind ped", -1;
            return key == "4892be1f9e76de37" ? (size == 128 ? -2 : 0) : 7;
        }
    };
    CreateDirectoryW((g_root + L"\\thumb").c_str(), nullptr);
    put(L"thumb\\t\\main.lua", R"(
local a, aw = vh.thumb("vehicle", "4892be1f9e76de37", 128)
local b, bw = vh.thumb("vehicle", "4892be1f9e76de37")
local c, cw = vh.thumb("weapon", "01b42dd9", 64)
local d, dw = vh.thumb("ped", "01b42dd9", 64)
vh.thumb("vehicle", "4892be1f9e76de37", 4294967552)  -- 2^32 + 256: not 256
vh.notify(string.format("thumb %s %s|%s %s|%s %s|%s %s", tostring(a), tostring(aw), tostring(b), tostring(bw), tostring(c), tostring(cw),
  tostring(d), tostring(dw)))
)");
    {
        ThumbGame tg;
        lh::Host th(tg);
        th.loadAll(g_root + L"\\thumb");
        const std::vector<std::string> want = {"vehicle 4892be1f9e76de37 128", "vehicle 4892be1f9e76de37 256", "weapon 01b42dd9 64", "ped 01b42dd9 64",
                                               "vehicle 4892be1f9e76de37 -1"};  // a size over the int range goes on as -1, not wrapped
        check("thumbs: vh.thumb gives the export's id (0 is one), nil and \"pending\" for -2, nil and the export's reason for -1; the size is 256 "
              "when left out and goes on as given", tg.noted("thumb nil pending|0 nil|7 nil|nil no pictures of kind ped") && tg.did == want,
              tg.notes.empty() ? "" : tg.notes[0]);
    }
    {
        ThumbGame tg;
        tg.old = true;
        lh::Host th(tg);
        th.loadAll(g_root + L"\\thumb");
        check("thumbs: a ViceHook without thumbGet gives nil and \"needs a newer ViceHook\"",
              tg.noted("thumb nil needs a newer ViceHook|nil needs a newer ViceHook|nil needs a newer ViceHook|nil needs a newer ViceHook"),
              tg.notes.empty() ? "" : tg.notes[0]);
    }

    // ---- is the player free (B83): a field for each state that can be told, the first one on as the reason
    struct StateGame : FakeGame {
        uint32_t on = 0, known = 0;
        bool old = false;
        int gameState(uint32_t* o, uint32_t* k) override { return old ? -1 : (*o = on, *k = known, 1); }
    };
    CreateDirectoryW((g_root + L"\\gamestate").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\gamestate\\p").c_str(), nullptr);
    put(L"gamestate\\p\\main.lua", R"(
local s, why = vh.game_state()
if not s then vh.notify("state nil " .. why) return end
vh.notify(string.format("state %s %s|%s %s %s %s", tostring(s.free), tostring(s.reason), tostring(s.cutscene), tostring(s.phone), tostring(s.map), tostring(s.not_ready)))
)");
    auto stateSays = [&](uint32_t on, uint32_t known, bool old, const char* want) {
        StateGame sg;
        sg.on = on, sg.known = known, sg.old = old;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\gamestate");
        check((std::string("game_state: ") + want).c_str(), sg.noted(want), sg.notes.empty() ? "" : sg.notes[0]);
        sh.close();
    };
    const uint32_t kTold = VH_STATE_CUTSCENE | VH_STATE_PHONE | VH_STATE_NOT_READY;
    stateSays(0, kTold, false, "state true nil|false false nil false");
    stateSays(VH_STATE_PHONE | VH_STATE_CUTSCENE, kTold, false, "state false cutscene|true true nil false");
    stateSays(VH_STATE_NOT_READY, VH_STATE_NOT_READY, false, "state false not_ready|nil nil nil true");
    stateSays(0, 0, true, "state nil needs a newer ViceHook");

    // ---- the weapons and a text's height (B93)
    struct WeaponGame : FakeGame {
        int state = 1;
        std::string asked, sized;
        int catalog(const std::string& kind, std::string* json, std::string* why) override {
            asked += kind + " ";
            if (state == -1) *why = "vicerpf was not found";
            if (state == 1)
                *json = R"([{"kind":"weapon","key":"00000001","id":"Weapon_B","label":"00000001","name":""},)"
                        R"({"kind":"weapon","key":"f2345678","id":"","label":"f2345678","name":"weapon_b"},)"
                        R"({"kind":"weapon","key":"298d4e30","id":"","label":"298d4e30","name":"\u00c9pe \"X\""}])";
            return state;
        }
        float textWidthFont(const std::string& s, float size, int font) override { return sized += "w" + std::to_string(font) + " ", static_cast<float>(s.size()) * size * 2; }
        float textHeight(const std::string& s, float size, int font) override {
            sized += "h" + std::to_string(font) + " ";
            return state == -3 ? -1 : s.empty() ? 0 : size * 1.5f;
        }
    };
    CreateDirectoryW((g_root + L"\\weapons").c_str(), nullptr);
    put(L"weapons\\w\\main.lua", R"(
local list, why = vh.weapons()
local function show(w, y) return w and string.format("%08x", w.hash) or tostring(y) end
if list then
  local e = list[2]
  vh.notify(string.format("list %d: %s %d [%s] %s %s", #list, e.key, e.hash, e.id, e.label, e.name))
  vh.notify(table.concat({show(vh.find_weapon("WEAPON_B")), show(vh.find_weapon("\xC3\xA9PE \"x\"")), show(vh.find_weapon(0x298D4E30)),
    show(vh.find_weapon(1)), show(vh.find_weapon("")), show(vh.find_weapon("none"))}, " "))
else
  vh.notify("list " .. tostring(why) .. "|" .. show(vh.find_weapon("weapon_b")))
end
local h, hw = vh.text_height("Ag", 0.5)
vh.notify(string.format("height %s %s, empty %s, widths %.1f %.1f", tostring(h), tostring(hw), tostring(vh.text_height("", 0.5, 3)),
  vh.text_width("ab", 0.5), vh.text_width("ab", 0.5, 64)))
vh.notify("refused " .. tostring(pcall(vh.text_height, "a", 0.5, 6)) .. " " .. tostring(pcall(vh.text_width, "a", 0.5, -1)) .. " " ..
  tostring(pcall(vh.find_weapon)) .. " " .. tostring(pcall(vh.find_weapon, 1.5)))
)");
    {
        WeaponGame wg;
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\weapons");
        const std::string all = [&] { std::string s; for (auto& n : wg.notes) s += n + " / "; return s; }();
        check("weapons: vh.weapons gives the catalogue's weapons, each with its key as a number", wg.noted("list 3: f2345678 4063516280 [] f2345678 weapon_b") && wg.asked.rfind("weapon ", 0) == 0,
              all);
        check("weapons: vh.find_weapon takes a name first, then an id, then a hash, whatever the case; none is nil and a reason",
              wg.noted("f2345678 298d4e30 298d4e30 00000001 no such weapon no such weapon"), all);
        check("text height: vh.text_height and vh.text_width with a font ask for that font, without one for font 0",
              wg.noted("height 0.75 nil, empty 0.0, widths 1.0 2.0") && wg.sized == "h0 h3 w64 ", all + wg.sized);
        check("text height: a font that isn't one is an error, as are no name and half a hash", wg.noted("refused false false false false"), all);
    }
    for (const auto& [state, want] : {std::pair<int, const char*>{-2, "list pending|pending"}, {-1, "list vicerpf was not found|vicerpf was not found"},
                                      {-3, "list needs a newer ViceHook|needs a newer ViceHook"}}) {
        WeaponGame wg;
        wg.state = state;
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\weapons");
        check("weapons: no list is nil and why", wg.noted(want) && (state != -3 || wg.noted("height nil needs a newer ViceHook")), wg.notes.empty() ? "" : wg.notes[0]);
    }

    // ---- the phone's screen (B14): show takes only a layer of the mod's own (a foreign one is nil and a reason, not an error),
    // hide only the mod's own, a layer freed while it is the phone's screen is taken off first, a mod's close takes its layer off
    // the phone before it frees the layer, and a ViceHook without the exports gives nil and "needs a newer ViceHook" (is_open false)
    struct PhoneGame : FakeGame {
        std::vector<std::string> did;
        bool old = false, open = true;
        int next = 4;
        int layerBegin(int l) override { return l ? l : next++; }
        void layerEnd() override {}
        void layerFree(int l) override { did.push_back("free " + std::to_string(l)); }
        int phoneShow(int l) override { did.push_back("show " + std::to_string(l)); return old ? -1 : 1; }
        int phoneOpen() override { return old ? -1 : open; }
        int textCard(const std::string& who, const std::string& text, uint64_t picture, float s, int layer) override {
            did.push_back("card " + who + "|" + text + "|" + std::to_string(picture) + "|" + std::to_string(int(s * 10)) + "|" + std::to_string(layer));
            return old ? -1 : text == "None" ? 0 : ++card;
        }
        void textCardClear(int id) override { did.push_back("clear " + std::to_string(id)); }
        int card = 40;
    };
    CreateDirectoryW((g_root + L"\\phone").c_str(), nullptr);
    put(L"phone\\p\\main.lua", R"(
local foreign, why = vh.phone.show(99)
local a = vh.layer_begin()
vh.layer_end()
local shown, shownWhy = vh.phone.show(a)
local isOpen = vh.phone.is_open()
local size = vh.phone.screen()
local hid, hid2 = vh.phone.hide(), vh.phone.hide()
vh.phone.show(a)
vh.layer_free(a)
local b = vh.layer_begin()
vh.layer_end()
vh.phone.show(b)
vh.notify(string.format("phone %s %s|%s %s|%s|%d %d|%s %s", tostring(foreign), tostring(why), tostring(shown), tostring(shownWhy), tostring(isOpen), size.w, size.h, tostring(hid), tostring(hid2)))
)");
    {
        PhoneGame pg;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\phone");
        const std::vector<std::string> want = {"show 4", "show 0", "show 4", "show 0", "free 4", "show 5"};
        check("phone: vh.phone.show takes a layer of the mod's own (a foreign one is nil and a reason), is_open and screen answer, hide is the mod's own, "
              "a layer freed on the phone comes off first", pg.noted("phone nil that isn't one of this mod's layers (vh.layer_begin makes one)|true nil|true|512 1024|true false") && pg.did == want,
              pg.notes.empty() ? "" : pg.notes[0]);
        pg.did.clear();
        ph.close();
        const std::vector<std::string> wantClose = {"show 0", "free 5"};
        check("phone: a mod's close takes its layer off the phone before it frees the layer", pg.did == wantClose, pg.did.empty() ? "none" : pg.did[0]);
    }
    {
        PhoneGame pg;
        pg.old = true;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\phone");
        check("phone: a ViceHook without the exports gives nil and \"needs a newer ViceHook\", is_open is false",
              pg.noted("phone nil that isn't one of this mod's layers (vh.layer_begin makes one)|nil needs a newer ViceHook|false|512 1024|false false"), pg.notes.empty() ? "" : pg.notes[0]);
    }
    // vh.phone.text: the card's texts, picture (a name's name64 or a number), time and layer; nil and a reason for a layer that isn't
    // the mod's and when the game takes none; wrong arguments are errors; a card is cleared by hand once, and by the mod's close
    CreateDirectoryW((g_root + L"\\phonecard").c_str(), nullptr);
    put(L"phonecard\\p\\main.lua", R"(
local a = vh.phone.text("Brian", "Come over")
local page = vh.layer_begin()
vh.layer_end()
local b = vh.phone.text("Cal", "Look", {picture = "abc", seconds = 2.5, layer = page})
local c = vh.phone.text("Cal", "Look", {picture = 7})
vh.notify(string.format("cards %s %s %s", a, b, c))
local none, why = vh.phone.text("Cal", "None")
local foreign, whyNot = vh.phone.text("Cal", "Look", {layer = 99})
vh.notify(string.format("refused %s %s|%s %s", tostring(none), tostring(why), tostring(foreign), tostring(whyNot)))
vh.notify("errors " .. tostring(pcall(vh.phone.text, "", "x")) .. " " .. tostring(pcall(vh.phone.text, "x")) .. " " ..
  tostring(pcall(vh.phone.text, "x", "a\nb")) .. " " .. tostring(pcall(vh.phone.text, "x", "y", {seconds = 61})) .. " " ..
  tostring(pcall(vh.phone.text, "x", "y", {picture = 0})) .. " " .. tostring(pcall(vh.phone.text, "x", "y", 5)))
vh.hud.clear(a, "card")
)");
    {
        PhoneGame pg;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\phonecard");
        const std::vector<std::string> want = {"card Brian|Come over|0|80|0", "card Cal|Look|" + std::to_string(vm::name64("abc")) + "|25|4", "card Cal|Look|7|80|0",
                                               "card Cal|None|0|80|0", "clear 41"};
        check("phone text: a card reaches ViceHook with its sender, text, picture, time and layer, and vh.hud.clear takes it down",
              pg.noted("cards 41 42 43") && pg.did == want, pg.did.empty() ? "none" : pg.did.back());
        check("phone text: nil and a reason when the game takes no card and for a layer that isn't the mod's",
              pg.noted("refused nil the game took no card (ViceHook.log says why)|nil that isn't one of this mod's layers (vh.layer_begin makes one)"), pg.notes.empty() ? "" : pg.notes.back());
        check("phone text: an empty or missing text, a control character, over 60 s, a picture of 0 and options that are no table are errors",
              pg.noted("errors false false false false false false"), pg.notes.empty() ? "" : pg.notes.back());
        pg.did.clear();
        ph.close();
        const std::vector<std::string> wantClose = {"clear 42", "clear 43", "free 4"};
        check("phone text: a mod's close clears its cards before it frees their layer", pg.did == wantClose, pg.did.empty() ? "none" : pg.did[0]);
    }
    {
        PhoneGame pg;
        pg.old = true;
        lh::Host ph(pg);
        CreateDirectoryW((g_root + L"\\phonecardold").c_str(), nullptr);
        put(L"phonecardold\\p\\main.lua", "local id, why = vh.phone.text('Cal', 'Look')\nvh.notify('old ' .. tostring(id) .. ' ' .. why)");
        ph.loadAll(g_root + L"\\phonecardold");
        check("phone text: a ViceHook without the export gives nil and a reason", pg.noted("old nil needs a newer ViceHook"), pg.notes.empty() ? "" : pg.notes.back());
    }

    // ---- reading the phone: vh.phone.home_apps and selected_app, the three outcomes apart
    struct PhoneReadGame : FakeGame {
        int mode = 1;  // 1 something seen, 0 nothing seen, -1 not in this ViceHook
        int phoneHome(std::vector<uint32_t>* ids) override {
            if (mode == 1) *ids = {0x11111111u, 0xA4FEB6F7u};
            return mode;
        }
        int phoneFocused(uint32_t* id) override { return mode == 1 ? (*id = 0xA4FEB6F7u, 1) : mode; }
        int phoneStatus(std::vector<uint32_t>* ids, std::vector<uint32_t>* flags) override {
            if (mode == 1) *ids = {0x11111111u, 0xA4FEB6F7u}, *flags = {0x101u, 0x100u};
            return mode;
        }
        int phoneThreads(std::vector<std::array<uint32_t, 4>>* t) override {
            if (mode == 1) *t = {{0xEC065CF0u, 2u, 0xE4D917AFu, 1u}, {0x12125E23u, 1u, 0x8E59D04Du, 0xFFFFFFFFu}};
            return mode;
        }
        int phoneMessageState(uint32_t key, uint32_t* f) override {
            if (mode == 1 && key == 0xE4D917AFu) return *f = 0x401020u, 1;
            if (mode == 1 && key == 0x11111111u) return *f = 0x402042u, 1;
            return mode == -1 ? -1 : 0;
        }
        int phoneMessages(uint32_t thread, std::vector<uint32_t>* keys) override {
            if (mode == 1 && thread == 0xEC065CF0u) return *keys = {0x11111111u, 0xE4D917AFu}, 1;
            return mode == -1 ? -1 : 0;
        }
        int phoneContacts(std::vector<std::array<uint32_t, 6>>* c) override {
            if (mode == 1) *c = {{0xDFA7F6E3u, 1u, 0x87435872u, 0, 0, 0}, {0x2913C629u, 5u, 0x87435872u, 0x1786051Bu, 3u, 4u}};
            return mode;
        }
        int phoneSims(std::vector<std::array<uint32_t, 3>>* s) override {
            if (mode == 1) *s = {{0x87435872u, 0x072B3FF4u, 0x32420F57u}, {0x1786051Bu, 0u, 0u}};
            return mode;
        }
        int phoneSimThreads(uint32_t sim, std::vector<uint32_t>* t) override {
            if (mode == 1 && sim == 0x87435872u) return *t = {0x32420F57u, 0x12125E23u}, 1;
            return mode == -1 ? -1 : 0;
        }
        int phoneReminders(std::vector<std::array<uint32_t, 4>>* r) override {
            if (mode == 1) *r = {{0x32420F57u, 0x21D4D8A8u, 0u, 1u}, {0x1C36C2D2u, 0xC75F82E5u, 0x146B6807u, 2u}, {0xD00A3366u, 0xFFAF9F30u, 0x12345678u, 9u}};
            return mode;  // 0: this game build's phone isn't known, which Lua sees as {}
        }
        bool labelGet(uint32_t id, std::string* out) override {
            if (id == 0x21D4D8A8u) return *out = "Vinny, Jason, Lucia", true;
            if (id == 0xC75F82E5u) return *out = "@Cal_zone", true;
            if (id == 0x146B6807u) return *out = "View recent posts", true;
            if (id == 0xFFAF9F30u) return *out = "Breaking News!", true;
            return false;
        }
    };
    CreateDirectoryW((g_root + L"\\phoneread").c_str(), nullptr);
    put(L"phoneread\\p\\main.lua", R"(
local apps, why = vh.phone.home_apps()
local sel, selWhy = vh.phone.selected_app()
local list = {}
if apps then for i, id in ipairs(apps) do list[i] = string.format("%X", id) end end
vh.notify(string.format("phoneread %s %s|%s %s|%s", apps and ("#" .. #apps) or "nil", tostring(why), sel and string.format("%X", sel) or "nil", tostring(selWhy), table.concat(list, ",")))
local st, stWhy = vh.phone.home_status()
local rows = {}
if st then for i, t in ipairs(st) do rows[i] = string.format("%X=%s", t.id, tostring(t.badge)) end end
vh.notify(string.format("phonestat %s %s|%s", st and ("#" .. #st) or "nil", tostring(stWhy), table.concat(rows, ",")))
local th, thWhy = vh.phone.threads()
local tr = {}
if th then for i, t in ipairs(th) do tr[i] = string.format("%X:%d:%X:%s", t.thread, t.messages, t.newest, tostring(t.unread)) end end
local m, mWhy = vh.phone.messages(0xEC065CF0)
local none, noneWhy = vh.phone.messages(0x12345678)
vh.notify(string.format("phonetexts %s %s|%s|%s %s|%s %s", th and ("#" .. #th) or "nil", tostring(thWhy), table.concat(tr, ","),
  m and table.concat({string.format("%X", m[1] or 0), string.format("%X", m[2] or 0)}, ",") or "nil", tostring(mWhy), tostring(none), tostring(noneWhy)))
local function st(key)
  local s, why = vh.phone.message_state(key)
  if not s then return "nil " .. tostring(why) end
  return string.format("%s %s %s %X", tostring(s.read), s.reply, tostring(s.choice), s.flags)
end
vh.notify("phonestate " .. st(0xE4D917AF) .. "|" .. st(0x11111111) .. "|" .. st(0x12345678))
local c, cWhy = vh.phone.contacts()
local cr = {}
if c then for i, x in ipairs(c) do local s = {} for k, v in ipairs(x.sims) do s[k] = string.format("%X", v) end cr[i] = string.format("%X:%d:%s", x.contact, x.sim_count, table.concat(s, "+")) end end
local s, sWhy = vh.phone.sims()
local sr = {}
if s then for i, x in ipairs(s) do sr[i] = string.format("%X:%s:%X", x.sim, x.lead and string.format("%X", x.lead) or "nil", x.newest) end end
local st2, stWhy2 = vh.phone.sim_threads(0x87435872)
local stn, stnWhy = vh.phone.sim_threads(0x12345678)
local rm, rmWhy = vh.phone.reminders()
local rr = {}
if rm then for i, x in ipairs(rm) do rr[i] = string.format("%X:%s:%s:%s:%s", x.source, tostring(x.title), tostring(x.action), tostring(x.action_key and string.format("%X", x.action_key)), tostring(x.kind)) end end
vh.notify(string.format("phonereminders %s %s|%s", rm and ("#" .. #rm) or "nil", tostring(rmWhy), table.concat(rr, ",")))
vh.notify(string.format("phonesims %s %s|%s|%s %s|%s|%s %s|%s %s", c and ("#" .. #c) or "nil", tostring(cWhy), table.concat(cr, ","),
  s and ("#" .. #s) or "nil", tostring(sWhy), table.concat(sr, ","),
  st2 and table.concat({string.format("%X", st2[1] or 0), string.format("%X", st2[2] or 0)}, ",") or "nil", tostring(stWhy2), tostring(stn), tostring(stnWhy)))
)");
    for (int mode : {1, 0, -1}) {
        PhoneReadGame pg;
        pg.mode = mode;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\phoneread");
        const char* want = mode == 1   ? "phoneread #2 nil|A4FEB6F7 nil|11111111,A4FEB6F7"
                           : mode == 0 ? "phoneread #0 nil|nil nil|"
                                       : "phoneread nil needs a newer ViceHook|nil needs a newer ViceHook|";
        check(mode == 1   ? "phone: vh.phone.home_apps gives the ids and selected_app the focused one"
              : mode == 0 ? "phone: nothing seen yet is {} for home_apps and nil for selected_app, with no reason"
                          : "phone: a ViceHook without the exports gives nil and \"needs a newer ViceHook\" for both",
              pg.noted(want), pg.notes.empty() ? "" : pg.notes[0]);
        const char* wantStat = mode == 1   ? "phonestat #2 nil|11111111=true,A4FEB6F7=false"
                               : mode == 0 ? "phonestat #0 nil|"
                                           : "phonestat nil needs a newer ViceHook|";
        check(mode == 1   ? "phone: vh.phone.home_status gives each tile's id with its own badge (bit 0 of its flags)"
              : mode == 0 ? "phone: nothing seen yet is {} for home_status, with no reason"
                          : "phone: a ViceHook without the export gives nil and \"needs a newer ViceHook\" for home_status",
              pg.noted(wantStat), pg.notes.size() > 1 ? pg.notes[1] : "");
        const char* wantTexts = mode == 1   ? "phonetexts #2 nil|EC065CF0:2:E4D917AF:1,12125E23:1:8E59D04D:nil|11111111,E4D917AF nil|nil no such thread"
                                : mode == 0 ? "phonetexts #0 nil||nil no such thread|nil no such thread"
                                            : "phonetexts nil needs a newer ViceHook||nil needs a newer ViceHook|nil needs a newer ViceHook";
        check(mode == 1   ? "phone: vh.phone.threads gives {thread, messages, newest, unread} (unread nil when it can't be read) and messages a thread's keys oldest first; a missing thread is nil and a reason"
              : mode == 0 ? "phone: no store readable is {} for threads and \"no such thread\" for messages"
                          : "phone: a ViceHook without the exports gives nil and \"needs a newer ViceHook\" for threads and messages",
              pg.noted(wantTexts), pg.notes.size() > 2 ? pg.notes[2] : "");
        const char* wantState = mode == 1   ? "phonestate false waiting nil 401020|true replied 2 402042|nil no such message"
                                : mode == 0 ? "phonestate nil no such message|nil no such message|nil no such message"
                                            : "phonestate nil needs a newer ViceHook|nil needs a newer ViceHook|nil needs a newer ViceHook";
        check(mode == 1   ? "phone: vh.phone.message_state reads the flags: unread and waiting for a reply, read and replied with choice 2; a key that isn't a message is nil and a reason"
              : mode == 0 ? "phone: no state readable is nil and \"no such message\" for message_state"
                          : "phone: a ViceHook without the export gives nil and \"needs a newer ViceHook\" for message_state",
              pg.noted(wantState), pg.notes.size() > 3 ? pg.notes[3] : "");
        const char* wantSims = mode == 1   ? "phonesims #2 nil|DFA7F6E3:1:87435872,2913C629:5:87435872+1786051B+3+4|#2 nil|87435872:72B3FF4:32420F57,1786051B:nil:0|32420F57,12125E23 nil|nil no such SIM"
                               : mode == 0 ? "phonesims #0 nil||#0 nil||nil no such SIM|nil no such SIM"
                                           : "phonesims nil needs a newer ViceHook||nil needs a newer ViceHook||nil needs a newer ViceHook|nil needs a newer ViceHook";
        check(mode == 1   ? "phone: vh.phone.contacts gives {contact, sim_count, sims} (sims the first 4), sims {sim, lead, newest} (lead nil when 0) and sim_threads a SIM's threads; a missing SIM is nil and a reason"
              : mode == 0 ? "phone: none readable is {} for contacts and sims, and \"no such SIM\" for sim_threads"
                          : "phone: a ViceHook without the exports gives nil and \"needs a newer ViceHook\" for contacts, sims and sim_threads",
              pg.noted(wantSims), pg.notes.size() > 5 ? pg.notes[5] : "");
        const char* wantRem = mode == 1   ? "phonereminders #3 nil|32420F57:Vinny, Jason, Lucia:nil:nil:text,1C36C2D2:@Cal_zone:View recent posts:146B6807:social,D00A3366:Breaking News!:nil:12345678:nil"
                              : mode == 0 ? "phonereminders #0 nil|"
                                          : "phonereminders nil needs a newer ViceHook|";
        check(mode == 1   ? "phone: vh.phone.reminders gives {source, title, action, kind} with the texts (an action with no text keeps its key; a kind not known is nil)"
              : mode == 0 ? "phone: no reminders seen yet is {} for reminders"
                          : "phone: a ViceHook without the export gives nil and \"needs a newer ViceHook\" for reminders",
              pg.noted(wantRem), pg.notes.size() > 4 ? pg.notes[4] : "");
    }

    // ---- vh.phone.state: the snapshot, from what the other calls read; kind from the list of tiles plugins added, not from the id
    struct PhoneStateGame : FakeGame {
        int mode = 1;  // 1 the phone open with a tile focused, 0 not opened yet, -1 not in this ViceHook
        uint32_t focus = 0xA4FEB6F7u;
        int phoneOpen() override { return mode == -1 ? -1 : mode == 1; }
        int phoneGeneration(int* g) override { return mode == -1 ? -1 : (*g = mode == 1 ? 7 : 0, 1); }
        int phoneFocused(uint32_t* id) override { return mode == -1 ? -1 : mode == 1 ? (*id = focus, 1) : 0; }
        int phoneHome(std::vector<uint32_t>* ids) override { return mode == -1 ? -1 : mode == 1 ? (*ids = {0x11111111u, 0xA4FEB6F7u}, 1) : 0; }
        int phoneShown(uint32_t id) override { return id == 0x56485401u ? 3 : -1; }  // a plugin's tile, shown 3 times
    };
    CreateDirectoryW((g_root + L"\\phonestate").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\phonestate\\p").c_str(), nullptr);
    put(L"phonestate\\p\\main.lua", R"(
local s, why = vh.phone.state()
if not s then vh.notify("phonestate nil " .. tostring(why)) return end
vh.notify(string.format("phonestate open=%s app=%s slot=%s kind=%s gen=%d", tostring(s.open), s.focused_app and string.format("%X", s.focused_app) or "nil", tostring(s.focused_slot), s.focused_kind, s.generation))
)");
    {
        struct Case { int mode; uint32_t focus; const char* want; const char* what; };
        const Case cases[] = {
            {1, 0xA4FEB6F7u, "phonestate open=true app=A4FEB6F7 slot=2 kind=stock_app gen=7", "one of the game's tiles: its slot and stock_app"},
            {1, 0x56485401u, "phonestate open=true app=56485401 slot=nil kind=mod_app gen=7", "a tile a plugin added: mod_app, decided from the added list"},
            {1, 0x99999999u, "phonestate open=true app=nil slot=nil kind=none gen=7", "a focus on a tile that is neither: none, not a guess"},
            {0, 0, "phonestate open=false app=nil slot=nil kind=none gen=0", "before the phone has been opened: a table with open false and nothing focused"},
            {-1, 0, "phonestate nil needs a newer ViceHook", "a ViceHook without the exports: nil and a reason"},
        };
        for (const Case& c : cases) {
            PhoneStateGame sg;
            sg.mode = c.mode, sg.focus = c.focus;
            lh::Host sh(sg);
            sh.loadAll(g_root + L"\\phonestate");
            check((std::string("phone: vh.phone.state, ") + c.what).c_str(), sg.noted(c.want), sg.notes.empty() ? "" : sg.notes[0]);
        }
    }

    // ---- B12: a mod's rows in the pause menu. The game runs a row's function on its UI thread: the host only gets {mod number, row id}
    // from a bounded queue and calls Lua on its own tick; a pick after the row or the mod is gone is dropped.
    struct PauseRowGame : FakeGame {
        int mode = 1;  // 1 the exports are there, -1 not in this ViceHook, -2 rows are off in this game
        int nextId = 10, room = 4, lastMod = 0;
        std::vector<int> rows;  // what the "engine" holds
        lh::PauseFires fires;
        int pauseRowAdd(int mod, const char*, const char*) override {
            lastMod = mod;
            if (mode < 0) return mode;
            if (static_cast<int>(rows.size()) >= room) return 0;
            return rows.push_back(nextId), nextId++;
        }
        bool pauseRowRemove(int id) override {
            auto it = std::find(rows.begin(), rows.end(), id);
            return it != rows.end() && (rows.erase(it), true);
        }
        int pauseRowInfo(int id, int* out) override {
            if (mode < 0) return -1;
            if (std::find(rows.begin(), rows.end(), id) == rows.end()) return 0;
            out[0] = 1, out[1] = 1, out[2] = 0, out[3] = 2, out[4] = 0;
            return 1;
        }
        int pauseRowPass(int id, bool pass) override {
            if (mode < 0) return -1;
            if (std::find(rows.begin(), rows.end(), id) == rows.end()) return 0;
            return passed[id] = pass, 1;
        }
        std::map<int, bool> passed;
        int pauseRowFires(std::vector<std::pair<int, int>>* o) override { return fires.take(o); }
        int count(const char* note) const { return static_cast<int>(std::count(notes.begin(), notes.end(), std::string(note))); }
    };
    CreateDirectoryW((g_root + L"\\pauserow").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\pauserow\\p").c_str(), nullptr);
    put(L"pauserow\\p\\main.lua", R"(
local id, why = vh.pause.row_add("Row one", "Body", function(i) vh.notify("picked " .. i) end)
vh.notify("add " .. tostring(id) .. " " .. tostring(why))
local id2 = vh.pause.row_add("Row two", nil, function(i) vh.notify("picked2 " .. i) end)
local id3, why3 = vh.pause.row_add("Row three")
vh.notify("third " .. tostring(id3) .. " " .. tostring(why3))
local idl, whyl = vh.pause.row_add(("x"):rep(128))
vh.notify("long " .. tostring(idl) .. " " .. tostring(whyl))
local st = id and vh.pause.row_state(id)
vh.notify("state " .. (st and (tostring(st.ready) .. " " .. tostring(st.in_list) .. " " .. st.opened) or "none"))
local nst, nwhy = vh.pause.row_state(9999)
vh.notify("nostate " .. tostring(nst) .. " " .. tostring(nwhy))
local pok = id and vh.pause.row_pass(id, true)
local pno, pwhy = vh.pause.row_pass(9999, true)
vh.notify("pass " .. tostring(pok) .. " " .. tostring(pno) .. " " .. tostring(pwhy))
vh.on("rm2", function() vh.notify("rm2 " .. tostring(vh.pause.row_remove(id2)) .. " " .. tostring(vh.pause.row_remove(id2))) end)
)");
    for (const int off : {-1, -2}) {
        PauseRowGame pg;
        pg.mode = off;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\pauserow");
        const char* why = off == -2 ? "add nil pause rows are off (ViceHook.log says why)" : "add nil needs a newer ViceHook";
        check(off == -2 ? "pause: with rows off in this game, row_add gives nil and says they're off" : "pause: without the export, row_add gives nil and asks for a newer ViceHook",
              pg.noted(why) && pg.rows.empty(), pg.notes.empty() ? "" : pg.notes[0]);
    }
    {
        PauseRowGame pg;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\pauserow");
        const int uid = pg.lastMod;
        check("pause: row_add gives the engine's ids, two rows per mod, and nil with a reason past that or for a label too long",
              pg.noted("add 10 nil") && pg.noted("third nil a mod has at most 2 pause rows") && pg.noted("long nil the label is 1 to 127 bytes") && pg.rows.size() == 2,
              pg.notes.empty() ? "" : pg.notes[0]);
        check("pause: row_state is a table for the mod's own row, and nil and \"no such row\" for any other id",
              pg.noted("state true true 2") && pg.noted("nostate nil no such row"), "");
        check("pause: row_pass reaches the engine for the mod's own row and gives nil and \"no such row\" for any other id",
              pg.noted("pass true nil no such row") && pg.passed.count(10) && pg.passed[10] && !pg.passed.count(9999), "");
        pg.fires.push(uid, 10);
        ph.frame();
        check("pause: a picked row's function runs on the host's tick with the row's id", pg.count("picked 10") == 1, "");
        ph.event("rm2", "{}");
        ph.frame();
        check("pause: row_remove takes the row out of the engine, true once and false for a row already gone", pg.noted("rm2 true false") && pg.rows.size() == 1, "");
        pg.fires.push(uid, 11);
        ph.frame();
        check("pause: a pick of a row removed before the tick is dropped", pg.count("picked2 11") == 0, "");
        ph.reloadMod(0);
        pg.fires.push(uid, 10);
        ph.frame();
        check("pause: a pick naming the mod's number from before a reload is dropped, and the reload took its old rows out",
              pg.count("picked 10") == 1 && pg.rows.size() == 2 && pg.noted("add 12 nil"), "");
        ph.close();
        pg.fires.push(pg.lastMod, 12);
        ph.frame();
        check("pause: a mod's close takes its rows out, and a pick after the mod is gone is dropped", pg.rows.empty() && pg.count("picked 12") == 0, "");
    }
    // ---- B12: a mod's tabs in the game's Settings screen (vh.settings_tab_add). vh.settings stays the ViceMenu page maker.
    struct SettingsTabGame : FakeGame {
        int mode = 1, nextId = 20;  // mode -1: not in this ViceHook
        std::vector<int> tabs;      // what the "engine" holds (4 from every plugin)
        int settingsSectionAdd(const char*) override {
            if (mode < 0) return -1;
            if (tabs.size() >= 4) return 0;
            return tabs.push_back(nextId), nextId++;
        }
        bool settingsSectionRemove(int id) override {
            auto it = std::find(tabs.begin(), tabs.end(), id);
            return it != tabs.end() && (tabs.erase(it), true);
        }
    };
    CreateDirectoryW((g_root + L"\\settingstab").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\settingstab\\s").c_str(), nullptr);
    put(L"settingstab\\s\\main.lua", R"(
local id, why = vh.settings_tab_add("Tab one")
vh.notify("add " .. tostring(id) .. " " .. tostring(why))
local id2 = vh.settings_tab_add("Tab two")
local id3, why3 = vh.settings_tab_add("Tab three")
vh.notify("third " .. tostring(id3) .. " " .. tostring(why3))
local idl, whyl = vh.settings_tab_add(("x"):rep(64))
vh.notify("long " .. tostring(idl) .. " " .. tostring(whyl))
local ide, whye = vh.settings_tab_add("")
vh.notify("empty " .. tostring(ide) .. " " .. tostring(whye))
vh.notify("page " .. type(vh.settings))
vh.on("rm2", function() vh.notify("rm2 " .. tostring(vh.settings_tab_remove(id2)) .. " " .. tostring(vh.settings_tab_remove(id2)) .. " " .. tostring(vh.settings_tab_remove(9999))) end)
)");
    {
        SettingsTabGame sg;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\settingstab");
        check("settings_tab_add gives the engine's ids, two tabs per mod, and nil with a reason past that or for a label of 0 or 64 bytes",
              sg.noted("add 20 nil") && sg.noted("third nil a mod has at most 2 Settings tabs") && sg.noted("long nil the label is 1 to 63 bytes") &&
                  sg.noted("empty nil the label is 1 to 63 bytes") && sg.tabs.size() == 2,
              sg.notes.empty() ? "" : sg.notes[0]);
        check("settings_tab_add: vh.settings is still the function that makes a mod's page", sg.noted("page function"), "");
        sh.event("rm2", "{}");
        sh.frame();
        check("settings_tab_remove takes the tab out of the engine, true once, false for a tab already gone or not the mod's",
              sg.noted("rm2 true false false") && sg.tabs.size() == 1, "");
        sh.reloadMod(0);
        check("settings_tab_add: a reload takes the mod's old tabs out before it adds new ones", sg.tabs.size() == 2 && sg.noted("add 22 nil"), "");
        sh.close();
        check("settings_tab_add: a mod's close takes its tabs out", sg.tabs.empty(), "");
        SettingsTabGame og;
        og.mode = -1;
        lh::Host oh(og);
        oh.loadAll(g_root + L"\\settingstab");
        check("settings_tab_add: nil and \"needs a newer ViceHook\" without the export", og.noted("add nil needs a newer ViceHook"), "");
    }
    // ---- B54: the player's wardrobe as a list (vh.wardrobe)
    struct WardrobeGame : FakeGame {
        int mode = 1;  // 1 a list, 0 refused (not the player), -1 not in this ViceHook
        int wardrobeItems(Entity e, std::vector<uint32_t>* out) override {
            if (mode == 1 && e.a != 5) return 0;  // the player's ped only
            if (mode == 1) *out = {0xE3C07CEBu, 0x12345678u, 0xFFFFFFFFu};
            return mode;
        }
    };
    CreateDirectoryW((g_root + L"\\wardrobe").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\wardrobe\\w").c_str(), nullptr);
    put(L"wardrobe\\w\\main.lua", R"(
local w, why = vh.wardrobe(vh.native("PLAYER::PLAYER_PED_ID"))
vh.notify(string.format("wardrobe %s %s %s %s", w and #w or "nil", w and string.format("%X", w[1]) or "-", w and tostring(w[3]) or "-", tostring(why)))
)");
    for (int mode : {1, 0, -1}) {
        WardrobeGame wg;
        wg.mode = mode;
        wg.results[0x6471F11FF69D8A77ull] = {5, 6};  // PLAYER_PED_ID
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\wardrobe");
        const char* want = mode == 1 ? "wardrobe 3 E3C07CEB 4294967295 nil" : mode == 0 ? "wardrobe nil - - not the player's ped, or the wardrobe can't be read yet"
                                                                                       : "wardrobe nil - - needs a newer ViceHook";
        check(mode == 1 ? "wardrobe: vh.wardrobe gives the keys in the game's order, as whole numbers"
              : mode == 0 ? "wardrobe: a ped that isn't the player (or a wardrobe not readable yet) gives nil and why"
                          : "wardrobe: nil and \"needs a newer ViceHook\" without the export",
              wg.noted(want), wg.notes.empty() ? "" : wg.notes[0]);
    }
    // ---- the fake game refuses what the real one refuses: a native with the wrong number of arguments, a ped made from
    // a car's key, and a car's handle in a call that wants a ped
    {
        FakeGame cg;
        cg.countFails = false;
        uint64_t cells[4] = {5, 6, 0, 0}, ret[4] = {};
        std::string why;
        cg.native(0x6471F11FF69D8A77ull, cells, 0, ret, &why);  // PLAYER_PED_ID: none
        cg.native(0x6DEF2C9A2589560Cull, cells, 2, ret, &why);  // GET_ENTITY_MODEL: one entity
        const std::string right = cg.badCount;
        cg.native(0x6DEF2C9A2589560Cull, cells, 1, ret, &why);
        check("fake game: a native with the wrong number of arguments is seen and named",
              right.empty() && cg.badCount.find("GET_ENTITY_MODEL takes 2 cells, not 1") != std::string::npos, right + "|" + cg.badCount);
    }
    CreateDirectoryW((g_root + L"\\notaped").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\notaped\\w").c_str(), nullptr);
    auto notAPed = [&](FakeGame&& game, const char* what, const std::string& calls, const char* want) {
        put(L"notaped\\w\\main.lua", ("local car = vh.spawn_vehicle(0xABCDEF0123, {x = 1, y = 2, z = 3}, 0)\nlocal r = {}\n"
                                       "local function say(v) r[#r + 1] = tostring(v) end\n" + calls + "\nvh.notify(table.concat(r, ' '))\n").c_str());
        lh::Host nh(game);
        nh.loadAll(g_root + L"\\notaped");
        check(what, game.noted(want), game.notes.empty() ? "" : game.notes[0]);
    };
    notAPed(FakeGame{}, "fake game: a car's key makes no ped", "say(vh.spawn_ped(0xABCDEF0123, {x = 1, y = 2, z = 3}, 0)) say(car ~= nil)", "nil true");
    notAPed(FeatureGame{}, "fake game: a car takes no weapon", "say(vh.give_weapon(car, 'weapon_pistol'))", "false");
    notAPed(ItemGame{}, "fake game: a car holds no items", "say(vh.item_count(car, 0x28B9713F)) say(vh.take_item(car, 0x28B9713F))", "nil false");
    notAPed(WornGame{}, "fake game: a car wears nothing",
            "say(vh.ped_worn(car)) say(vh.ped_worn_remove(car, 0x11111111)) say(vh.ped_worn_remove_categories(car, {0xAAAA0002}))", "nil false false");
    notAPed(BodyGame{}, "fake game: a car has no body controls", "say(vh.ped_body(car)) say(vh.ped_body_set(car, 0x11111111, 1))", "nil false");
    notAPed(AmmoGame{}, "fake game: a car has no ammo", "say(vh.ped_ammo(car)) say(vh.ped_ammo_set(car, 0x298D4E30, 1, 2))", "nil false");
    notAPed(SpeechGame{}, "fake game: a car says nothing", "say(vh.ped_speech(car))", "nil");
    notAPed(EquipGame{}, "fake game: a car puts nothing on", "say(vh.ped_worn_equip(car, string.pack('<I4I4I4', 1, 2, 0xFF000000)))", "false");
    notAPed(WornKeyGame{}, "fake game: a car's pieces have no keys", "say(vh.ped_worn_keys(car))", "nil");
    notAPed(XformGame{}, "fake game: a car has no ped's bones",
            "say(vh.bone_rotation(car, 'SKEL_L_FOREARM', 0, 0, 80)) say(vh.bone_transform(car, 'SKEL_L_FOREARM', 0, 0, 0, 1, 1, 1))", "false false");
    notAPed(BoneGame{}, "fake game: a car's bone doesn't turn", "say(vh.bone_rotation(car, 'SKEL_L_FOREARM', 0, 0, 80))", "false");
    notAPed(WardrobeGame{}, "fake game: a car has no wardrobe", "say(vh.wardrobe(car))", "nil");
    // ---- W8: anim scenes (vh.anim_scene). A mod reaches only its own scenes; they go when it reloads or closes.
    struct SceneGame : FakeGame {
        int mode = 1, nextId = 70, lastStart = 0;  // mode -1: not in this ViceHook
        std::map<int, std::map<uint32_t, double>> scenes;  // what the "engine" holds: id -> variables
        std::vector<uint32_t> made;
        float lastOrigin[4] = {};
        int animSceneMake(uint32_t scene, const float* origin) override {
            if (mode < 0) return -1;
            if (scenes.size() >= 16 || scene == 0xDEAD) return 0;
            made.push_back(scene);
            if (origin) memcpy(lastOrigin, origin, sizeof(lastOrigin));
            return scenes[nextId], nextId++;
        }
        bool animSceneRelease(int id) override { return scenes.erase(id) > 0; }
        int animSceneBind(int id, uint32_t entry, Entity) override { return mode < 0 ? -1 : (scenes.count(id) && entry == 0x34D90761u) ? 1 : 0; }
        int animSceneStart(int id) override { return mode < 0 ? -1 : scenes.count(id) ? (lastStart = id, 1) : 0; }
        int animSceneEnter(int id, Entity, uint32_t) override { return mode < 0 ? -1 : scenes.count(id) ? 1 : 0; }
        int animSceneState(int id, uint32_t* state) override {
            if (mode < 0) return -2;
            if (!scenes.count(id)) return -1;
            return *state = id == lastStart ? 0x2F486730u : 0, id == lastStart ? 7 : 1;
        }
        int animSceneSet(int id, uint32_t var, int kind, double v) override {
            if (mode < 0) return -1;
            if (!scenes.count(id) || kind < 1 || kind > 4) return 0;
            return scenes[id][var * 8 + kind] = v, 1;
        }
        int animSceneGet(int id, uint32_t var, int kind, double* out) override {
            if (mode < 0) return -1;
            if (!scenes.count(id)) return 0;
            auto& s = scenes[id];
            auto it = s.find(var * 8 + kind);
            return *out = it == s.end() ? 0 : it->second, 1;
        }
    };
    CreateDirectoryW((g_root + L"\\animscene").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\animscene\\s").c_str(), nullptr);
    put(L"animscene\\s\\main.lua", R"(
local s, why = vh.anim_scene.make("scripted@activities@gym@squat")
vh.notify("make " .. tostring(s) .. " " .. tostring(why))
local p = vh.anim_scene.make(0x85707E08, {x = 1.5, y = 2.5, z = 3.5, heading = 90})
local me = vh.native("PLAYER::PLAYER_PED_ID")
vh.notify("bind " .. tostring(vh.anim_scene.bind(s, "ped", me)) .. " " .. tostring(vh.anim_scene.bind(s, "nobody", me)) .. " start " ..
  tostring(vh.anim_scene.start(s)) .. " enter " .. tostring(vh.anim_scene.enter(p, me, "ped")))
local st = vh.anim_scene.state(s)
vh.notify(string.format("state %s %s %s %X", tostring(st.loaded), tostring(st.started), tostring(st.playing), st.state))
vh.notify("sets " .. tostring(vh.anim_scene.set_bool(s, 0xE130BA46, true)) .. " " .. tostring(vh.anim_scene.set_int(s, "count", 7)) .. " " ..
  tostring(vh.anim_scene.set_float(s, "speed", 2.5)) .. " " .. tostring(vh.anim_scene.set_hash(s, "look", "banshee")))
vh.notify(string.format("gets %s %s %s %d %s", tostring(vh.anim_scene.get_bool(s, 0xE130BA46)), tostring(vh.anim_scene.get_int(s, "count")),
  tostring(vh.anim_scene.get_float(s, "speed")), vh.anim_scene.get_hash(s, "look"), tostring(vh.anim_scene.get_bool(p, 0xE130BA46))))
vh.notify("int type " .. math.type(vh.anim_scene.get_int(s, "count")) .. " float type " .. math.type(vh.anim_scene.get_float(s, "speed")))
local okf = pcall(vh.anim_scene.set_int, s, "count", 1.5)
vh.notify("set_int 1.5 errors " .. tostring(not okf))
local l = vh.anim_scene.list()
vh.notify("list " .. #l .. " " .. tostring(l[1]) .. " " .. tostring(l[2]) .. " has " .. tostring(vh.anim_scene.has(s)) .. " " .. tostring(vh.anim_scene.has(9999)))
local n3 = vh.anim_scene.make("three"); local n4 = vh.anim_scene.make("four")
local n5, why5 = vh.anim_scene.make("five")
vh.notify("fifth " .. tostring(n5) .. " " .. tostring(why5))
vh.on("rm", function()
  vh.notify("rm " .. tostring(vh.anim_scene.release(p)) .. " " .. tostring(vh.anim_scene.release(p)) .. " " .. tostring(vh.anim_scene.has(p)))
  local ns, nwhy = vh.anim_scene.state(p)
  vh.notify("gone " .. tostring(ns) .. " " .. tostring(nwhy) .. " set " .. tostring(vh.anim_scene.set_bool(p, 1, true)))
  local bad, bwhy = vh.anim_scene.make(0xDEAD)
  vh.notify("bad " .. tostring(bad) .. " " .. tostring(bwhy))
end)
)");
    {
        SceneGame sg;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\animscene");
        check("anim_scene: make takes a name or a hash and gives the engine's id; an origin goes as x, y, z, heading",
              sg.noted("make 70 nil") && sg.made.size() >= 2 && sg.made[0] == 0x85707E08u && sg.made[1] == 0x85707E08u && sg.lastOrigin[0] == 1.5f &&
                  sg.lastOrigin[1] == 2.5f && sg.lastOrigin[2] == 3.5f && sg.lastOrigin[3] == 90.f,
              sg.notes.empty() ? "" : sg.notes[0]);
        check("anim_scene: bind, start and enter reach the engine (true, or false when it refuses)", sg.noted("bind true false start true enter true"), "");
        check("anim_scene: state is {loaded, started, playing, state}", sg.noted("state true true true 2F486730"), "");
        check("anim_scene: set_bool, set_int, set_float and set_hash take names or hashes, and get_* read them back with the right Lua types",
              sg.noted("sets true true true true") && sg.noted("gets true 7 2.5 3253274834 false") && sg.noted("int type integer float type float") &&
                  sg.noted("set_int 1.5 errors true"),
              "");
        check("anim_scene: list gives the mod's own scenes, has the mod's own live ones", sg.noted("list 2 70 71 has true false"), "");
        check("anim_scene: a mod holds at most 4 scenes", sg.noted("fifth nil a mod holds at most 4 anim scenes"), "");
        sh.event("rm", "{}");
        sh.frame();
        check("anim_scene: release takes it out once; after that the scene is gone for state, has and set",
              sg.noted("rm true false false") && sg.noted("gone nil no such scene set false") && sg.scenes.size() == 3, "");
        check("anim_scene: nil and a reason when the game makes no scene", sg.noted("bad nil the game made no scene (16 in all from every plugin, an unknown scene, or not on the script thread; ViceHook.log says which)"), "");
        sh.reloadMod(0);
        check("anim_scene: a reload releases the mod's old scenes before it makes new ones", sg.scenes.size() == 4, std::to_string(sg.scenes.size()).c_str());
        sh.close();
        check("anim_scene: a mod's close releases its scenes", sg.scenes.empty(), "");
        SceneGame og;
        og.mode = -1;
        lh::Host oh(og);
        oh.loadAll(g_root + L"\\animscene");
        check("anim_scene: nil and \"needs a newer ViceHook\" without the export", og.noted("make nil needs a newer ViceHook"), "");
    }
    // ---- L2: vh.radio. A mod reaches only its own stations; they go once each when it reloads, closes or is turned off.
    struct RadioGame : FakeGame {
        int mode = 1;  // mode -1: not in this ViceHook
        struct St { std::string id, name; std::wstring folder; uint64_t icon; };
        std::map<uint32_t, St> stations;  // what the "game" holds
        uint32_t now = 0;
        bool slow = false;  // the radio hasn't followed a tune yet: radioNow still gives the station from before
        std::vector<std::string> did;  // "add id", "remove id", "tune n"
        int64_t radioAdd(const std::string& id, const std::string& name, const std::wstring& folder) override {
            if (mode < 0) return -1;
            uint32_t h = 0;
            for (char c : id) h += static_cast<uint8_t>(tolower(c)), h += h << 10, h ^= h >> 6;
            h += h << 3, h ^= h >> 11, h += h << 15;
            if (id == "refuse_me" || stations.count(h)) return 0;
            stations[h] = {id, name, folder, 0};
            did.push_back("add " + id);
            return h;
        }
        int radioRemove(uint32_t s) override {
            if (mode < 0) return -1;
            did.push_back("remove " + (stations.count(s) ? stations[s].id : "nothing"));
            if (now == s) now = 0;
            return stations.erase(s) ? 1 : 0;
        }
        int radioIcon(uint32_t s, uint64_t key) override { return mode < 0 ? -1 : stations.count(s) ? (stations[s].icon = key, 1) : 0; }
        int radioTune(uint32_t s) override {
            if (mode < 0) return -1;
            did.push_back("tune " + (!s ? "0" : stations.count(s) ? stations[s].id : "other"));
            if (slow) return !s || stations.count(s) || s == 0x1234;
            now = 0;  // as the export: the car has its own station back before anything else
            if (s && !stations.count(s) && s != 0x1234) return 0;
            return now = s, 1;
        }
        int64_t radioNow() override { return mode < 0 ? -1 : static_cast<int64_t>(now); }
        int count(const char* what) const { return static_cast<int>(std::count(did.begin(), did.end(), what)); }
    };
    for (const wchar_t* d : {L"\\radio", L"\\radio\\a", L"\\radio\\a\\music", L"\\radio\\a\\empty", L"\\radio\\b"}) CreateDirectoryW((g_root + d).c_str(), nullptr);
    put(L"radio\\a\\music\\one.WAV", "x");
    put(L"radio\\a\\empty\\readme.txt", "x");
    const std::string radioA = R"(
local s, why = vh.radio.add("My_Station", "My Station FM", "music")
vh.notify("add " .. tostring(s == vh.joaat("my_station")) .. " " .. math.type(s) .. " " .. tostring(why))
local function no(...) local v, w = vh.radio.add(...) return tostring(v) .. " " .. tostring(w) end
vh.notify("twice " .. no("my_station", "Again", "music"))
vh.notify("empty " .. no("e", "E", "empty"))
vh.notify("missing " .. no("m", "M", "nowhere"))
vh.notify("own " .. no("o", "O"))
vh.notify("a file " .. no("f", "F", "main.lua"))
vh.notify("refused " .. no("refuse_me", "R", "music"))
for _, bad in ipairs({"..", "..\\b", "music/deep", "C:\\Windows", "a\\music"}) do
  if pcall(vh.radio.add, "out", "Out", bad) then vh.notify("outside let in " .. bad) end
end
vh.notify("noid " .. tostring(pcall(vh.radio.add, "", "x", "music")) .. " " .. tostring(pcall(vh.radio.add, "x", "", "music")))
vh.notify("icon " .. tostring(vh.radio.icon(s, "radio_icon")) .. " " .. tostring(vh.radio.icon(s, 77)) .. " " .. tostring(vh.radio.icon(5, 77)) .. " " ..
  tostring(pcall(vh.radio.icon, s, 0)) .. " " .. tostring(pcall(vh.radio.icon, s, 1.5)))
vh.radio.icon("my_station", "radio_icon")
vh.notify("now " .. tostring(vh.radio.now()) .. " " .. tostring(vh.radio.tune(s)) .. " " .. tostring(vh.radio.now() == s) .. " " .. tostring(vh.radio.tune(0)) .. " " ..
  tostring(vh.radio.now()) .. " " .. tostring(vh.radio.tune(99)))
vh.notify("no id " .. tostring(pcall(vh.radio.tune, "")))
vh.on("rm", function() vh.notify("rm " .. tostring(vh.radio.remove(s)) .. " " .. tostring(vh.radio.remove(s)) .. " " .. tostring(vh.radio.icon(s, 77))) end)
vh.on("tune", function() vh.radio.tune(s) end)
vh.on("stock", function() vh.radio.tune(0x1234) end)
vh.on("die", function() error("on purpose") end)
)";
    put(L"radio\\a\\main.lua", radioA);
    put(L"radio\\b\\main.lua", R"(
vh.on("steal", function()
  vh.notify("b " .. tostring(vh.radio.remove("my_station")) .. " " .. tostring(vh.radio.icon("my_station", 5)) .. " " .. tostring(vh.radio.tune("my_station")))
end)
vh.on("bstock", function() vh.radio.tune(0x1234) end)
vh.on("btune", function() vh.radio.tune("my_station") end)
)");
    {
        RadioGame rg;
        lh::Host rh(rg);
        rh.loadAll(g_root + L"\\radio");
        const uint32_t mine = rg.stations.empty() ? 0 : rg.stations.begin()->first;
        const auto fire = [&](const char* e) { rg.did.clear(); rh.event(e, "{}"); rh.frame(); };
        check("radio: add gives the station's number, and the game gets the id, the name and the folder's full path",
              rg.noted("add true integer nil") && rg.stations.size() == 1 && rg.stations[mine].id == "My_Station" && rg.stations[mine].name == "My Station FM" &&
                  rg.stations[mine].folder == g_root + L"\\radio\\a\\music",
              rg.notes.empty() ? "" : rg.notes[0]);
        check("radio: a second add with the same id gives nil and why", rg.noted("twice nil the mod has a station with this id already"), "");
        const std::string noMusic = "nil no music in the folder (wav, mp3, flac, wma, m4a or aac files, not in folders inside it)";
        check("radio: a missing folder, a file, and a folder without music give nil and why; with no folder it is the mod's own",
              rg.noted("missing nil no such folder in the mod's folder") && rg.noted("a file nil no such folder in the mod's folder") &&
                  rg.noted("empty " + noMusic) && rg.noted("own " + noMusic),
              "");
        bool letIn = false;
        for (auto& n : rg.notes) letIn = letIn || n.find("outside let in") != std::string::npos;
        check("radio: a folder outside the mod's folder, or inside one of its folders, is an error", !letIn, "");
        check("radio: a station the game refuses is nil and why; an empty id or name is an error",
              rg.noted("refused nil refused (ViceHook.log says why): the id is taken, the game's radio isn't ready yet, there is no room for one more, or ViceHook doesn't know this game build's radio") && rg.noted("noid false false"), "");
        check("radio: icon takes a picture's name or number; 0 and a fraction are errors, a station that isn't the mod's is false",
              rg.noted("icon true true false false false") && rg.stations[mine].icon == vm::name64("radio_icon"), "");
        check("radio: tune with an empty id is an error, not the car's own station", rg.noted("no id false"), "");
        check("radio: tune and now; 0 gives the car its own station back, no such station is false", rg.noted("now nil true true true nil false"), "");
        check("radio: none of that touched the game twice", rg.count("add My_Station") == 1 && rg.did.size() == 4, std::to_string(rg.did.size()).c_str());
        fire("steal");
        check("radio: another mod can tune to a station but not remove it or set its icon", rg.noted("b false false true") && rg.now == mine && rg.stations.size() == 1, "");
        fire("tune");
        fire("bstock");
        rg.did.clear();
        rh.reloadMod(0);
        check("radio: a reload takes the old station off once, adds the new one, and leaves the car alone when another mod tuned it last",
              rg.count("remove My_Station") == 1 && rg.count("add My_Station") == 1 && rg.stations.size() == 1 && rg.did.size() >= 2 && rg.did[0] == "remove My_Station" &&
                  rg.did[1] == "add My_Station",
              rg.did.empty() ? "" : rg.did[0].c_str());
        fire("tune");
        rg.did.clear();
        put(L"radio\\a\\main.lua", radioA + "\nerror('bad edit')\n");
        rh.reloadMod(0);
        check("radio: an edit that doesn't load leaves the last good version its station, its icon and its tune",
              rg.stations.size() == 1 && rg.stations[mine].icon == vm::name64("radio_icon") && rg.now == mine && rg.count("remove My_Station") == 2, "");
        fire("stock");
        rg.now = 0x777;
        rg.did.clear();
        rh.reloadMod(0);
        check("radio: such an edit doesn't tune the car again when the player has picked another station since",
              rg.now == 0 && rg.count("add My_Station") == 2 && rg.did.back() == "add My_Station", rg.did.back().c_str());
        rg.slow = true;
        fire("stock");
        rg.did.clear();
        rh.reloadMod(0);
        check("radio: such an edit right after a tune, before the radio follows it, still tunes again", rg.did.back() == "tune other", rg.did.back().c_str());
        fire("btune");
        rg.did.clear();
        rh.reloadMod(0);
        check("radio: so does another mod's tune to the mod's station that the radio doesn't follow yet", rg.did.back() == "tune My_Station", rg.did.back().c_str());
        rg.slow = false;
        fire("btune");
        rg.did.clear();
        rh.reloadMod(0);
        check("radio: such an edit leaves another mod's tune to the mod's station", rg.now == mine && rg.did.back() == "tune My_Station", rg.did.back().c_str());
        rg.did.clear();
        fire("die");  // b holds the tune still, so a's end is one remove and no tune 0
        check("radio: that tune is still the other mod's", rg.did == std::vector<std::string>{"remove My_Station"}, std::to_string(rg.did.size()).c_str());
        const std::string gone = radioA + "\nvh.on_unload(function() vh.radio.remove(s) vh.radio.tune(0) end)\n";
        put(L"radio\\a\\main.lua", gone);
        rh.reloadMod(0);
        fire("tune");
        put(L"radio\\a\\main.lua", radioA + "\nerror('bad edit')\n");
        rh.reloadMod(0);
        check("radio: such an edit gives back the station and the tune the last good version's vh.on_unload took away",
              rg.stations.size() == 1 && rg.stations[mine].icon == vm::name64("radio_icon") && rg.now == mine, std::to_string(rg.stations.size()).c_str());
        fire("rm");
        check("radio: remove takes a station off once, and only this mod's", rg.noted("rm true false false") && rg.stations.empty() && rg.did == std::vector<std::string>{"remove My_Station"}, "");
        rg.did.clear();
        put(L"radio\\a\\main.lua", radioA);
        rh.reloadMod(0);
        fire("stock");
        fire("die");
        check("radio: an error in a mod gives the car its own station back first, then takes the mod's station off",
              rg.stations.empty() && rg.now == 0 && rg.did == std::vector<std::string>{"tune 0", "remove My_Station"}, "");
        rh.loadAll(g_root + L"\\radio");
        fire("tune");
        rg.did.clear();
        rh.close();
        check("radio: a mod's close gives the car back and takes off its station, once each",
              rg.stations.empty() && rg.did == std::vector<std::string>{"tune 0", "remove My_Station"}, std::to_string(rg.did.size()).c_str());
        // Another mod's tune outlives a failed load and a good save
        for (const wchar_t* d : {L"\\radio2", L"\\radio2\\a", L"\\radio2\\a\\music", L"\\radio2\\b", L"\\radio2\\c"}) CreateDirectoryW((g_root + d).c_str(), nullptr);
        put(L"radio2\\a\\music\\one.wav", "x");
        const std::string adds = "vh.radio.add('My_Station', 'My Station FM', 'music')\nvh.on('adie', function() error('x') end)\n";
        put(L"radio2\\a\\main.lua", adds);
        put(L"radio2\\b\\main.lua", "vh.radio.tune(0x1234)\nvh.on('bstock', function() vh.radio.tune(0x1234) end)\nvh.on('bmine', function() vh.radio.tune('my_station') end)\n");
        put(L"radio2\\c\\main.lua", "vh.radio.tune('my_station')\nerror('x')\n");
        RadioGame tg;
        lh::Host th(tg);
        th.loadAll(g_root + L"\\radio2");
        const uint32_t theirs = tg.stations.empty() ? 0 : tg.stations.begin()->first;
        const auto send = [&](const char* e) { th.event(e, "{}"); th.frame(); tg.did.clear(); };
        check("radio: a mod that tunes and fails its first load gives the car back to the mod that had it",
              theirs && tg.now == 0x1234 && tg.did.back() == "tune other", tg.did.back().c_str());
        tg.did.clear();
        th.reloadMod(2);
        check("radio: so does an edit of a mod that was off", tg.now == 0x1234 && tg.count("tune My_Station") == 1 && tg.did.back() == "tune other", tg.did.back().c_str());
        put(L"radio2\\c\\main.lua", "error('x')\n");
        tg.did.clear();
        th.reloadMod(2);
        check("radio: a load that fails without a tune doesn't touch the radio", tg.did.empty() && tg.now == 0x1234, "");
        send("bmine");
        th.reloadMod(0);
        check("radio: a good edit gives another mod its tune to the mod's station back",
              tg.now == theirs && tg.did == std::vector<std::string>{"remove My_Station", "add My_Station", "tune My_Station"}, std::to_string(tg.did.size()).c_str());
        put(L"radio2\\a\\main.lua", adds + "vh.on_unload(function() vh.radio.tune(0) end)\n");
        th.reloadMod(0);
        send("bstock");
        th.reloadMod(0);
        check("radio: a vh.on_unload that tunes to 0 doesn't end another mod's tune", tg.now == 0x1234 && tg.did.back() == "tune other", tg.did.back().c_str());
        put(L"radio2\\a\\main.lua", adds);
        th.reloadMod(0);
        send("bmine");
        tg.now = 0x777;
        th.reloadMod(0);
        check("radio: a good edit doesn't tune the car again when the player has picked another station", tg.did.back() == "add My_Station", tg.did.back().c_str());
        send("bmine");
        put(L"radio2\\a\\main.lua", adds + "vh.radio.tune(0)\n");
        th.reloadMod(0);
        check("radio: a new version that tunes the car itself has the last word", tg.now == 0 && tg.did.back() == "tune 0", tg.did.back().c_str());
        put(L"radio2\\a\\main.lua", adds);
        send("bmine");
        th.reloadMod(0);
        tg.did.clear();
        th.event("adie", "{}");
        th.frame();
        check("radio: a tune that was given back is still the other mod's", tg.did == std::vector<std::string>{"remove My_Station"}, std::to_string(tg.did.size()).c_str());
        RadioGame og;
        og.mode = -1;
        put(L"radio\\a\\main.lua", R"(
local function two(a, b) return tostring(a) .. " " .. tostring(b) end
vh.notify("old add " .. two(vh.radio.add("x", "X", "music")))
vh.notify("old tune " .. two(vh.radio.tune(5)))
vh.notify("old now " .. two(vh.radio.now()))
vh.notify("old remove " .. two(vh.radio.remove("x")))
vh.notify("old icon " .. two(vh.radio.icon("x", 5)))
)");
        lh::Host oh(og);
        oh.loadAll(g_root + L"\\radio");
        const char* newer = "nil needs a newer ViceHook";
        check("radio: nil and \"needs a newer ViceHook\" without the exports",
              og.noted((std::string("old add ") + newer).c_str()) && og.noted((std::string("old tune ") + newer).c_str()) && og.noted((std::string("old now ") + newer).c_str()) &&
                  og.noted((std::string("old remove ") + newer).c_str()) && og.noted((std::string("old icon ") + newer).c_str()),
              og.notes.empty() ? "no notes" : og.notes.back());
    }
    // A failed edit that set names and stations: both go back to what was there, and what only the edit added goes.
    {
        struct BothGame : RadioGame {
            std::map<uint32_t, std::string> labels;
            bool labelSet(uint32_t l, const std::string& t) override { return labels[l] = t, true; }
            void labelClear(uint32_t l) override { labels.erase(l); }
        } bg;
        for (const wchar_t* d : {L"\\radioname", L"\\radioname\\a", L"\\radioname\\a\\music", L"\\radioname\\b"}) CreateDirectoryW((g_root + d).c_str(), nullptr);
        put(L"radioname\\a\\music\\one.wav", "x");
        put(L"radioname\\a\\main.lua", R"(
vh.text_label(31, "good")
vh.radio.add("one", "One", "music")
vh.radio.icon("one", 77)
vh.radio.tune("one")
)");
        put(L"radioname\\b\\main.lua", "vh.text_label(32, 'b')\n");
        lh::Host bh(bg);
        bh.loadAll(g_root + L"\\radioname");
        const bool set = bg.labels == std::map<uint32_t, std::string>{{31, "good"}, {32, "b"}} && bg.stations.size() == 1;
        bg.did.clear();
        put(L"radioname\\a\\main.lua", R"(
vh.text_label(31, "bad")
vh.text_label(32, "bad")
vh.text_label(33, "bad")
vh.radio.add("one", "Bad", "music")
vh.radio.add("two", "Two", "music")
vh.radio.tune("two")
error("bad edit")
)");
        const bool loaded = bh.reloadMod(0);
        check("radio: an edit that fails after it set names and stations leaves both mods' names and the last good version's station",
              set && !loaded && bh.mods()[0]->on && bg.labels == std::map<uint32_t, std::string>{{31, "good"}, {32, "b"}} && bg.stations.size() == 1 &&
                  bg.stations.begin()->second.name == "One" && bg.stations.begin()->second.icon == 77 && bg.now == bg.stations.begin()->first,
              bh.mods()[0]->error);
        std::string order;
        for (const auto& d : bg.did) order += d + ", ";
        check("radio: the failed version's stations are off before the old one comes back",
              order == "tune 0, remove one, add one, add two, tune two, tune 0, remove one, remove two, add one, tune one, ", order);
        bh.close();
        check("radio: and all of it goes when the mods close", bg.labels.empty() && bg.stations.empty() && bg.now == 0, "");
    }
    // ---- B12: rows on a mod's Settings tabs (vh.settings_row_add). Picks reach Lua as for pause rows: queued, then run on the host's tick.
    struct SettingsRowGame : SettingsTabGame {
        int rowMode = 1, nextRow = 50, lastMod = 0;
        std::vector<std::pair<int, int>> rows;  // what the "engine" holds: {row id, tab id}
        lh::PauseFires fires;
        int settingsRowAdd(int mod, int tab, const char*) override {
            lastMod = mod;
            if (rowMode < 0) return -1;
            if (std::find(tabs.begin(), tabs.end(), tab) == tabs.end() || rows.size() >= 16) return 0;
            return rows.push_back({nextRow, tab}), nextRow++;
        }
        bool settingsRowRemove(int id) override {
            auto it = std::find_if(rows.begin(), rows.end(), [&](const std::pair<int, int>& r) { return r.first == id; });
            return it != rows.end() && (rows.erase(it), true);
        }
        bool settingsSectionRemove(int id) override {  // the engine takes the tab's rows with it
            rows.erase(std::remove_if(rows.begin(), rows.end(), [&](const std::pair<int, int>& r) { return r.second == id; }), rows.end());
            return SettingsTabGame::settingsSectionRemove(id);
        }
        int settingsRowFires(std::vector<std::pair<int, int>>* o) override { return fires.take(o); }
        int count(const char* note) const { return static_cast<int>(std::count(notes.begin(), notes.end(), std::string(note))); }
    };
    CreateDirectoryW((g_root + L"\\settingsrow").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\settingsrow\\s").c_str(), nullptr);
    put(L"settingsrow\\s\\main.lua", R"(
local tab = vh.settings_tab_add("Tab one")
local tab2 = vh.settings_tab_add("Tab two")
local r1, why = vh.settings_row_add(tab, "Row one", function(i) vh.notify("picked " .. i) end)
vh.notify("add " .. tostring(r1) .. " " .. tostring(why))
local r2 = vh.settings_row_add(tab2, "Row two", function(i) vh.notify("picked2 " .. i) end)
local rn, whyn = vh.settings_row_add(9999, "Row")
vh.notify("notab " .. tostring(rn) .. " " .. tostring(whyn))
local rl, whyl = vh.settings_row_add(tab, ("x"):rep(64))
vh.notify("long " .. tostring(rl) .. " " .. tostring(whyl))
local more = 0
for i = 1, 8 do if vh.settings_row_add(tab, "More " .. i) then more = more + 1 end end
local r9, why9 = vh.settings_row_add(tab, "Ninth")
vh.notify("more " .. more .. " " .. tostring(r9) .. " " .. tostring(why9))
vh.on("rm", function() vh.notify("rm " .. tostring(vh.settings_row_remove(r1)) .. " " .. tostring(vh.settings_row_remove(r1)) .. " " .. tostring(vh.settings_row_remove(9999))) end)
vh.on("rmtab", function() vh.notify("rmtab " .. tostring(vh.settings_tab_remove(tab2))) end)
)");
    {
        SettingsRowGame rg;
        lh::Host rh(rg);
        rh.loadAll(g_root + L"\\settingsrow");
        const int uid = rg.lastMod;
        check("settings_row_add gives the engine's ids, 8 rows per mod, and nil with a reason for a tab not the mod's, a label of 64 bytes or a ninth row",
              rg.noted("add 50 nil") && rg.noted("notab nil no such tab") && rg.noted("long nil the label is 1 to 63 bytes") &&
                  rg.noted("more 6 nil a mod has at most 8 Settings rows") && rg.rows.size() == 8,
              rg.notes.empty() ? "" : rg.notes[0]);
        rg.fires.push(uid, 50);
        rh.frame();
        check("settings_row_add: a picked row's function runs on the host's tick with the row's id", rg.count("picked 50") == 1, "");
        rh.event("rm", "{}");
        rh.frame();
        check("settings_row_remove takes the row out of the engine, true once, false for a row already gone or not the mod's",
              rg.noted("rm true false false") && rg.rows.size() == 7, "");
        rg.fires.push(uid, 50);
        rh.frame();
        check("settings_row_add: a pick of a row removed before the tick is dropped", rg.count("picked 50") == 1, "");
        rh.event("rmtab", "{}");
        rh.frame();
        rg.fires.push(uid, 51);
        rh.frame();
        check("settings_row_add: a tab taken out takes its rows, and a pick of one of them is dropped", rg.noted("rmtab true") && rg.rows.size() == 6 && rg.count("picked2 51") == 0, "");
        rh.reloadMod(0);
        check("settings_row_add: a reload takes the mod's old rows out before it adds new ones", rg.rows.size() == 8 && rg.noted("add 58 nil"), "");
        rh.close();
        check("settings_row_add: a mod's close takes its rows out", rg.rows.empty(), "");
        SettingsRowGame og;
        og.rowMode = -1;
        lh::Host oh(og);
        oh.loadAll(g_root + L"\\settingsrow");
        check("settings_row_add: nil and \"needs a newer ViceHook\" without the export", og.noted("add nil needs a newer ViceHook"), "");
    }
    {
        lh::PauseFires q;
        int kept = 0;
        for (int i = 0; i < 40; i++) kept += q.push(1, i);
        std::vector<std::pair<int, int>> got;
        const int dropped = q.take(&got);
        std::vector<std::pair<int, int>> again;
        check("pause: the queue of picks holds 32, drops the newest, and says how many it dropped once",
              kept == 32 && got.size() == 32 && got.front().second == 0 && got.back().second == 31 && dropped == 8 && q.take(&again) == 0 && again.empty(), "");
        PauseRowGame pg;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\pauserow");
        for (int round = 0; round < 2; round++) {
            for (int i = 0; i < 40; i++) pg.fires.push(pg.lastMod, 10);
            ph.frame();
        }
        int said = 0;
        for (auto& l : pg.logs) said += l.find("queue of picked rows was full") != std::string::npos;
        check("pause: a full queue is logged once, and the picks that fit still run", said == 1 && pg.count("picked 10") == 64, "said " + std::to_string(said));
    }
    {
        PauseRowGame pg;
        pg.mode = -1;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\pauserow");
        check("pause: a ViceHook without the exports gives nil and \"needs a newer ViceHook\" and holds no row", pg.noted("add nil needs a newer ViceHook") && pg.rows.empty(), "");
    }

    // ---- B12: the game's alert pages. The engine holds a page; a press shows only to vh.alert.poll and state, on the mod's own call.
    struct AlertGame : FakeGame {
        int mode = 1;  // -1: not in this ViceHook, -2 pages are off in this game
        int nextId = 20, room = 2;
        struct Page {
            int id;
            bool open;
            int pressed;
            std::string heading, body, buttons;
            bool buttonsNull;
        };
        std::vector<Page> pages;  // what the "engine" holds
        Page* find(int id) {
            for (auto& p : pages)
                if (p.id == id) return &p;
            return nullptr;
        }
        int alertOpen(const char* h, const char* b, const char* btn) override {
            if (mode < 0) return mode;
            if (static_cast<int>(pages.size()) >= room) return 0;
            pages.push_back({nextId, true, 0, h, b, btn ? btn : "", btn == nullptr});
            return nextId++;
        }
        int alertUpdate(int id, const char* h, const char* b, const char* btn) override {
            if (mode < 0) return -1;
            Page* p = find(id);
            if (!p) return 0;
            if (h) p->heading = h;
            p->body = b;
            if (btn) p->buttons = btn;
            p->open = true;
            return 1;
        }
        int alertPoll(int id) override {
            if (mode < 0) return -2;
            Page* p = find(id);
            if (!p) return -1;
            const int s = p->pressed;
            return p->pressed = 0, s;
        }
        int alertState(int id) override {
            if (mode < 0) return -2;
            Page* p = find(id);
            return p ? (p->open ? 1 : 0) | (p->pressed ? 2 : 0) : -1;
        }
        bool alertClose(int id) override {
            for (size_t i = 0; i < pages.size(); i++)
                if (pages[i].id == id) return pages.erase(pages.begin() + i), true;
            return false;
        }
    };
    CreateDirectoryW((g_root + L"\\alert").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\alert\\p").c_str(), nullptr);
    put(L"alert\\p\\main.lua", R"(
local id, why = vh.alert.open("Heading", "Body\nline", {"Yes", "No", "Maybe"})
vh.notify("open " .. tostring(id) .. " " .. tostring(why))
vh.notify("noheading " .. tostring(select(2, vh.alert.open("", "Body", {"A"}))))
vh.notify("nobody " .. tostring(select(2, vh.alert.open("H", "", {"A"}))))
vh.notify("longbody " .. tostring(select(2, vh.alert.open("H", ("x"):rep(4096), {"A"}))))
vh.notify("nobuttons " .. tostring(select(2, vh.alert.open("H", "B", {}))))
vh.notify("five " .. tostring(select(2, vh.alert.open("H", "B", {"1", "2", "3", "4", "5"}))))
vh.notify("linebreak " .. tostring(select(2, vh.alert.open("H", "B", {"a\nb"}))))
vh.notify("notstring " .. tostring(select(2, vh.alert.open("H", "B", {1}))))
local id2 = vh.alert.open("Two", "Body")
vh.notify("two " .. tostring(id2))
local id3, why3 = vh.alert.open("Three", "Body")
vh.notify("third " .. tostring(id3) .. " " .. tostring(why3))
local st = vh.alert.state(id)
vh.notify("state " .. tostring(st.open) .. " " .. tostring(st.pressed))
vh.on("poll", function()
  local a, b = vh.alert.poll(id)
  local c = vh.alert.poll(id)
  local s = vh.alert.state(id)
  vh.notify("poll " .. tostring(a) .. " " .. tostring(b) .. " " .. tostring(c) .. " " .. tostring(s.open) .. " " .. tostring(s.pressed))
end)
vh.on("upd", function()
  vh.notify("upd " .. tostring(vh.alert.update(id, nil, "New body")) .. " " .. tostring(vh.alert.update(id, "New", "B2", {"Only"})) .. " " .. tostring(select(2, vh.alert.update(id, nil, ""))) .. " " .. tostring(select(2, vh.alert.update(777, nil, "x"))))
end)
vh.on("close", function()
  vh.notify("close " .. tostring(vh.alert.close(id)) .. " " .. tostring(vh.alert.close(id)) .. " " .. tostring(select(2, vh.alert.poll(id))) .. " " .. tostring(select(2, vh.alert.state(id))))
end)
vh.on("cap", function()
  local n, why = 0, nil
  for i = 1, 6 do
    local id, w = vh.alert.open("Cap", "Body")
    if id then n = n + 1 else why = w break end
  end
  vh.notify("cap " .. n .. " " .. tostring(why))
end)
vh.on("other", function() vh.notify("other " .. tostring(vh.alert.close(1)) .. " " .. tostring(select(2, vh.alert.poll(1)))) end)
)");
    CreateDirectoryW((g_root + L"\\alertoff").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\alertoff\\p").c_str(), nullptr);
    put(L"alertoff\\p\\main.lua", R"(
local id, why = vh.alert.open("Heading", "Body")
vh.notify("open " .. tostring(id) .. " " .. tostring(why))
)");
    for (const int off : {-1, -2}) {
        AlertGame ag;
        ag.mode = off;
        lh::Host ah(ag);
        ah.loadAll(g_root + L"\\alertoff");
        const char* why = off == -2 ? "open nil alert pages are off (ViceHook.log says why)" : "open nil needs a newer ViceHook";
        check(off == -2 ? "alert: with pages off in this game, open gives nil and says they're off" : "alert: without the export, open gives nil and asks for a newer ViceHook",
              ag.noted(why) && ag.pages.empty(), ag.notes.empty() ? "" : ag.notes[0]);
    }
    {
        AlertGame ag;
        lh::Host ah(ag);
        ah.loadAll(g_root + L"\\alert");
        check("alert: open gives the engine's id with the buttons one per line, and nil with a reason for a bad heading, body or buttons",
              ag.noted("open 20 nil") && ag.pages.size() == 2 && ag.pages[0].buttons == "Yes\nNo\nMaybe" && ag.pages[0].body == "Body\nline" &&
                  ag.noted("noheading the heading is 1 to 127 bytes") && ag.noted("nobody the text is 1 to 4095 bytes") && ag.noted("longbody the text is 1 to 4095 bytes") &&
                  ag.noted("nobuttons a page has 1 to 4 buttons") && ag.noted("five a page has 1 to 4 buttons") &&
                  ag.noted("linebreak a button label is 1 to 63 bytes, with no line break") && ag.noted("notstring every button is a string"),
              ag.notes.empty() ? "" : ag.notes[0]);
        check("alert: no buttons given reaches the engine as none (it adds Back), and a page the engine refuses gives nil and a reason",
              ag.noted("two 21") && ag.pages[1].buttonsNull && ag.noted("third nil the game took no page"), "");
        check("alert: state says the game holds the page and no press waits", ag.noted("state true false"), "");
        ag.pages[0].open = false, ag.pages[0].pressed = 2;  // the player pressed No: the game closed the page
        ah.event("poll", "{}");
        ah.frame();
        check("alert: poll gives the slot of a press once, then 0, and state shows the page closed", ag.noted("poll 2 nil 0 false false"), "");
        ah.event("upd", "{}");
        ah.frame();
        check("alert: update keeps what is nil, changes the rest and shows a closed page again, and refuses an empty text or another page's id",
              ag.noted("upd true true the text is 1 to 4095 bytes no such page") && ag.pages[0].heading == "New" && ag.pages[0].body == "B2" && ag.pages[0].buttons == "Only" && ag.pages[0].open, "");
        ah.event("close", "{}");
        ah.frame();
        check("alert: close takes the page out once, and poll and state of that id then say no such page",
              ag.noted("close true false no such page no such page") && ag.pages.size() == 1, "");
        ah.event("other", "{}");
        ah.frame();
        check("alert: another mod's page, or one never opened, is not this mod's to close or poll", ag.noted("other false no such page"), "");
        ag.room = 8;  // the new script loads before the old one's pages are taken away, so both sets are held for a moment
        ah.reloadMod(0);
        ah.event("cap", "{}");
        ah.frame();
        check("alert: a mod holds at most 4 pages open, and the ninth refusal says why", ag.noted("cap 1 a mod has at most 4 pages open or unread") && ag.pages.size() == 4, "");
        std::string held;
        for (auto& pg : ag.pages) held += std::to_string(pg.id) + " ";
        check("alert: a reload closes the pages the old mod opened (page 21 was still held), and the new script's three and the cap's one are open",
              ag.pages.size() == 4 && ag.pages[0].id == 22 && ag.pages[2].id == 24 && !ag.find(21), "held " + held);
        ah.close();
        check("alert: a close takes every page of the mod out", ag.pages.empty(), "");
    }
    {
        AlertGame ag;
        ag.mode = -1;
        lh::Host ah(ag);
        ah.loadAll(g_root + L"\\alert");
        check("alert: a ViceHook without the exports gives nil and \"needs a newer ViceHook\" and holds no page", ag.noted("open nil needs a newer ViceHook") && ag.pages.empty(), "");
    }

    // ---- the phone's wallpaper: vh.phone.wallpaper_set and wallpaper_restore are the UI picture swap on one key, by the same rules
    struct WallGame : FakeGame {
        std::vector<std::string> did;
        bool old = false;
        int uiPictureSwap(uint64_t k, const std::string& d, const std::string& t) override {
            if (old) return -1;
            return did.push_back("ui " + std::to_string(k) + " " + d + " " + t), 1;
        }
        void uiPictureRestore(uint64_t k) override { did.push_back("uirestore " + std::to_string(k)); }
    };
    CreateDirectoryW((g_root + L"\\wall").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\wall\\a").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\wall\\b").c_str(), nullptr);
    put(L"wall\\a\\main.lua", R"(
local a, aWhy = vh.phone.wallpaper_set("vh", "magenta")
local r1, r2 = vh.phone.wallpaper_restore(), vh.phone.wallpaper_restore()
local c = vh.phone.wallpaper_set("vh", "white")
vh.notify(string.format("wall a %s %s|%s %s|%s", tostring(a), tostring(aWhy), tostring(r1), tostring(r2), tostring(c)))
local done = false
vh.on_frame(function()
  if not done then done = true vh.notify("wall a restores after b " .. tostring(vh.phone.wallpaper_restore())) end
end)
)");
    put(L"wall\\b\\main.lua", R"(
vh.notify("wall b sets " .. tostring(vh.phone.wallpaper_set("vh", "cyan")))
)");
    {
        WallGame wg;
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\wall");
        const std::string key = std::to_string(0xC58E8A5D46542B25ull);
        check("wallpaper: wallpaper_set gives true, wallpaper_restore true and then false, and a second set is held until the mod closes",
              wg.noted("wall a true nil|true false|true"), wg.notes.empty() ? "" : wg.notes[0]);
        check("wallpaper: a mod can only restore what it swapped last (another mod's set takes it over)", wg.noted("wall b sets true"), "");
        wg.did.clear();
        wh.frame();
        check("wallpaper: the first mod's restore after the second took the key says false and leaves the game alone",
              wg.noted("wall a restores after b false") && wg.did.empty(), wg.did.empty() ? "" : wg.did[0]);
        wh.close();
        const std::vector<std::string> wantClose = {"uirestore " + key};
        check("wallpaper: a mod's close gives back the wallpaper it holds, once", wg.did == wantClose, wg.did.empty() ? "none" : wg.did[0]);
    }
    {
        WallGame wg;
        wg.old = true;
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\wall");
        check("wallpaper: a ViceHook without the export gives nil and \"needs a newer ViceHook\"", wg.noted("wall a nil needs a newer ViceHook|false false|nil"), wg.notes.empty() ? "" : wg.notes[0]);
    }

    // ---- picture swaps (W12): a dictionary loads, sprites by name or hash, the same swap twice is one entry, a mod gives
    // back only its own and only while it swapped last, no argument gives back all of its own, a close gives back the rest
    struct PicGame : FakeGame {
        std::vector<std::string> did;
        int pictureDictionaryLoad(const std::string& d) override { return d == "gone" ? -1 : d == "slow" ? 0 : 1; }
        int64_t mapSpriteAdd(const std::string& d, const std::string& t) override { return did.push_back("add " + d + " " + t), t == "white" ? 777 : 0; }
        int mapSpriteSwap(uint32_t s, const std::string& d, const std::string& t) override {
            return did.push_back("swap " + std::to_string(s) + " " + d + " " + t), 1;
        }
        void mapSpriteRestore(uint32_t s) override { did.push_back("restore " + std::to_string(s)); }
        int uiPictureSwap(uint64_t k, const std::string& d, const std::string& t) override {
            return did.push_back("ui " + std::to_string(k) + " " + d + " " + t), 1;
        }
        void uiPictureRestore(uint64_t k) override { did.push_back("uirestore " + std::to_string(k)); }
    };
    CreateDirectoryW((g_root + L"\\pics").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\pics\\a").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\pics\\b").c_str(), nullptr);
    CreateDirectoryW((g_root + L"\\pics\\c").c_str(), nullptr);
    {   // map sprites can draw one picture, where the last swap shows: a failed edit leaves the running version's swaps in their order
        const auto edit = [](const std::string& text) { put(L"sharedpic\\m\\main.lua", text.c_str()); };
        CreateDirectoryW((g_root + L"\\sharedpic").c_str(), nullptr);
        CreateDirectoryW((g_root + L"\\sharedpic\\m").c_str(), nullptr);
        edit("vh.map_sprite_swap(5001, 'vh', 'one')\nvh.map_sprite_swap(5002, 'vh', 'two')\nvh.map_sprite_swap(5001, 'vh', 'three')\n");
        PicGame sg;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\sharedpic");
        sg.did.clear();
        edit("vh.map_sprite_swap(5002, 'vh', 'bad')\nerror('x')\n");
        const bool loaded = sh.reloadMod(0);
        check("pictures: after an edit that fails the running version's swaps are made again in their order, the last one last",
              !loaded && sg.did == std::vector<std::string>{"swap 5002 vh bad", "restore 5002", "swap 5002 vh two", "swap 5001 vh three"},
              [&] { std::string t; for (auto& x : sg.did) t += x + "; "; return t; }());
        sg.did.clear();
        sh.close();
        check("pictures: and each goes back once when the mod closes", sg.did == std::vector<std::string>{"restore 5002", "restore 5001"},
              [&] { std::string t; for (auto& x : sg.did) t += x + "; "; return t; }());
    }
    put(L"pics\\a\\main.lua", R"(
local d1, d2, w2 = vh.picture_dictionary("vh"), vh.picture_dictionary("slow")
local d3, w3 = vh.picture_dictionary("gone")
vh.notify(string.format("pic dict %s %s %s %s", tostring(d1), tostring(d2), tostring(d3), w3))
local s = vh.map_sprite("vh", "white")
local none, why = vh.map_sprite("vh", "nothing")
vh.notify(string.format("pic add %s %s %s", tostring(s), tostring(none), why))
vh.map_sprite_swap(1001, "vh", "white")
vh.map_sprite_swap(1001, "vh", "white")
vh.map_sprite_swap("blip_x", "vh", "white")
vh.notify("pic hash " .. vh.joaat("blip_x"))
vh.ui_picture_swap("app_icon_default", "vh", "magenta")
vh.map_sprite_swap(3333, "vh", "white")
vh.notify(string.format("pic errors %s %s %s %s", tostring(pcall(vh.map_sprite_swap, 1.5, "vh", "white")), tostring(pcall(vh.map_sprite_swap, 0, "vh", "white")),
  tostring(pcall(vh.ui_picture_swap, 2.5, "vh", "white")), tostring(pcall(vh.map_sprite_restore, {}))))
local done = false
vh.on_frame(function()
  if not done then done = true vh.notify("pic a restores 3333 " .. tostring(vh.map_sprite_restore(3333))) end
end)
)");
    put(L"pics\\b\\main.lua", R"(
vh.map_sprite_swap(3333, "vh", "white")
vh.notify("pic b restores a's 1001 " .. tostring(vh.map_sprite_restore(1001)))
vh.map_sprite_swap(2002, "vh", "white")
vh.ui_picture_swap(77, "vh", "x")
)");
    put(L"pics\\c\\main.lua", R"(
vh.map_sprite_swap(4001, "vh", "white")
vh.map_sprite_swap(4002, "vh", "white")
vh.ui_picture_swap(88, "vh", "x")
vh.notify(string.format("pic c all %s %s", tostring(vh.map_sprite_restore()), tostring(vh.map_sprite_restore())))
)");
    {
        PicGame pg;
        lh::Host ph(pg);
        ph.loadAll(g_root + L"\\pics");
        std::string h;
        for (auto& n : pg.notes)
            if (n.rfind("pic hash ", 0) == 0) h = n.substr(9);
        check("pictures: a dictionary loads (true), still loading and gone give nil and the reason; a sprite is made, or nil and why",
              pg.noted("pic dict true nil nil no such dictionary") && pg.noted("pic add 777 nil the dictionary isn't loaded yet, or has no such picture"),
              pg.notes.empty() ? "" : pg.notes[0]);
        check("pictures: a float or 0 for a sprite or key, and a table, are errors", pg.noted("pic errors false false false false"));
        const std::string key = std::to_string(0x7F76BAFA77B67264ull);  // name64("app_icon_default"), the key W12's part swaps
        const std::vector<std::string> want = {"add vh white", "add vh nothing", "swap 1001 vh white", "swap 1001 vh white", "swap " + h + " vh white",
                                               "ui " + key + " vh magenta", "swap 3333 vh white", "swap 3333 vh white", "swap 2002 vh white",
                                               "ui 77 vh x", "swap 4001 vh white", "swap 4002 vh white", "ui 88 vh x", "restore 4001", "restore 4002"};
        check("pictures: what reaches the game (a name hashed, a UI picture's name as its name64, the same swap twice is sent twice)",
              pg.did == want, [&] { std::string t; for (auto& x : pg.did) t += x + "; "; return t; }());
        check("pictures: a mod's restore of a sprite it didn't swap, or that another mod swapped since, says false and leaves the game alone",
              pg.noted("pic b restores a's 1001 false"));
        pg.did.clear();
        pg.now += 16, ph.frame();
        check("pictures: restoring the sprite another mod took over since says false, and nothing reaches the game",
              pg.noted("pic a restores 3333 false") && pg.did.empty());
        check("pictures: a restore with no argument gives back all of the mod's own map sprites (then false), and not its UI pictures",
              pg.noted("pic c all true false"));
        pg.did.clear();
        ph.close();
        const std::vector<std::string> closing = {"restore 777", "restore 1001", "restore " + h, "uirestore " + key,
                                                   "restore 3333", "restore 2002", "uirestore 77", "uirestore 88"};
        check("pictures: a close gives back what each mod still holds, once each, the map sprites it added too",
              pg.did == closing, [&] { std::string t; for (auto& x : pg.did) t += x + "; "; return t; }());
    }

    // ---- shop lists (W4): read, add, remove; a mod undoes only the pairs it changed, and only while still as it left them
    struct ShopGame : FakeGame {
        std::vector<uint32_t> gun = {0x10, 0x200, 0x11, 0x200};  // the gun counter's stock pairs
        std::vector<std::string> did;
        int shopItems(uint32_t shop, std::vector<uint32_t>* out) override { return shop == 0x15812A9Bu ? (*out = gun, int(gun.size() / 2)) : -1; }
        bool shopAdd(uint32_t shop, uint32_t item, uint32_t cat) override {
            if (shop != 0x15812A9Bu) return false;
            did.push_back("add " + std::to_string(item) + " " + std::to_string(cat));
            return gun.push_back(item), gun.push_back(cat), true;
        }
        bool shopRemove(uint32_t shop, uint32_t item, uint32_t cat) override {
            if (shop != 0x15812A9Bu) return false;
            did.push_back("remove " + std::to_string(item) + " " + std::to_string(cat));
            bool any = false;
            for (size_t i = 0; i + 1 < gun.size();)
                if (gun[i] == item && (!cat || gun[i + 1] == cat)) gun.erase(gun.begin() + i, gun.begin() + i + 2), any = true;
                else i += 2;
            return any;
        }
        bool has(uint32_t item, uint32_t cat) const {
            for (size_t i = 0; i + 1 < gun.size(); i += 2)
                if (gun[i] == item && gun[i + 1] == cat) return true;
            return false;
        }
    };
    CreateDirectoryW((g_root + L"\\shops").c_str(), nullptr);
    put(L"shops\\s\\main.lua", R"(
local G = 0x15812A9B
local before = #vh.shop_items(G)
vh.notify(string.format("shop %d %s %s %s %s %s %s %d", before, tostring(vh.shop_item_add(G, 0x100, 0x200)),
  tostring(vh.shop_item_add(G, 0x10, 0x200)), tostring(vh.shop_item_remove(G, 0x10)), tostring(vh.shop_item_remove(G, 0x999)),
  tostring(vh.shop_items(1)), tostring(vh.shop_item_add(1, 1, 1)), #vh.shop_items(G)))
)");
    {
        ShopGame sg;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\shops");
        check("shops: read a list, add (one already there says true), remove under any category, false for one not there, nil for no such shop",
              sg.noted("shop 2 true true true false nil false 2"), sg.notes.empty() ? "" : sg.notes[0]);
        check("shops: the adds and removes reach the game (no add for a pair already there; a remove with no category is 0)",
              sg.did == std::vector<std::string>{"add 256 512", "remove 16 0"} && sg.has(0x100, 0x200) && !sg.has(0x10, 0x200),
              [&] { std::string t; for (auto& x : sg.did) t += x + "; "; return t; }());
        sg.did.clear();
        sh.loadAll(g_root + L"\\shops");  // reload: undo first, then the mod runs again
        check("shops: a reload undoes the mod's own changes, newest first (its removal put back, its add removed)",
              sg.did.size() >= 2 && sg.did[0] == "add 16 512" && sg.did[1] == "remove 256 512", sg.did.empty() ? "" : sg.did[0]);
        sg.gun = {0x11, 0x200, 0x10, 0x200};  // another mod puts back the pair this one took out, and takes out the one it added
        sg.did.clear();
        sh.loadAll(g_root + L"\\shops");
        check("shops: a pair another mod changed since is left alone on reload",
              !sg.did.empty() && sg.did[0] == "add 256 512", sg.did.empty() ? "" : sg.did[0]);
    }

    // ---- the loader's loose streamed files (W15): by type, a page at a time, nil without the loader's list
    struct StreamGame : FakeGame {
        bool loader = true;
        int streamFiles(uint32_t type, VhStreamFile* out, int cap) override {
            if (!loader) return -1;
            static const VhStreamFile all[] = {{"vh_dance.zcd", 0x11, 67, 0x1111, 0, 2}, {"walk.zcd", 0x22, 67, 0x2222, 1, 1},
                                               {"car.yft", 0x33, 5, 0x3333, 2, 2}};
            int n = 0;
            for (auto& f : all)
                if (!type || f.type == type) {
                    if (n < cap) out[n] = f;
                    n++;
                }
            return n;
        }
    };
    CreateDirectoryW((g_root + L"\\stream").c_str(), nullptr);
    put(L"stream\\s\\main.lua", R"(
local all, n = vh.stream_files()
if not all then vh.notify("stream nil " .. tostring(n)) return end
local clips, cn = vh.stream_files("clip_dictionary")
local page, pn = vh.stream_files(nil, 2, 1)
vh.notify(string.format("stream %d %d %d %d %s %s %s %s %s %d|%s %s", #all, n, #clips, cn, clips[1].name, tostring(clips[1].added),
  tostring(clips[2].replaced), tostring(clips[2].added), page[1].name, pn, tostring(pcall(vh.stream_files, nil, 1, 257)),
  tostring(pcall(vh.stream_files, "nope"))))
)");
    {
        StreamGame stg;
        lh::Host sth(stg);
        sth.loadAll(g_root + L"\\stream");
        check("stream files: every type and clip dictionaries, replaced and added, a page of one, count over 256 and a bad type are errors",
              stg.noted("stream 3 3 2 2 vh_dance.zcd true true false walk.zcd 3|false false"), stg.notes.empty() ? "" : stg.notes[0]);
        StreamGame none;
        none.loader = false;
        lh::Host nh(none);
        nh.loadAll(g_root + L"\\stream");
        check("stream files: nil without the loader's list", none.noted("stream nil nil"), none.notes.empty() ? "" : none.notes[0]);
    }

    // ---- the game atlas (W13): making, failed, ready with its fonts and icons; glyphs by character or code; image_part
    struct AtlasGame : FakeGame {
        int state = 0;
        std::vector<std::string> parts;
        int atlas(int* t, int* w, int* h, float* em) override { return state == 1 && (*t = 7, *w = 2048, *h = 1024, *em = 32), state; }
        std::string atlasError() override { return "no vicerpf.exe"; }
        bool atlasFont(int i, std::string* n, float* a, float* d) override { return i == 0 && (*n = "pricedown", *a = 28, *d = 6, true); }
        bool atlasIconName(int i, std::string* n) override { return i < 2 && (*n = "Main_Button_" + std::to_string(i + 1), true); }
        bool atlasGlyph(const std::string& f, uint32_t c, VhAtlasPlace* p) override {
            return f == "pricedown" && (c == 65 || c == 233) && (*p = VhAtlasPlace{int(c), 2, 24, 30, 1.5f, 26, 22}, true);
        }
        bool atlasIcon(const std::string& n, VhAtlasPlace* p) override { return n == "Main_Button_2" && (*p = VhAtlasPlace{100, 0, 40, 40, 0, 0, 40}, true); }
        bool imageSize(int t, int* w, int* h) override { return (t == 7 && (*w = 2048, *h = 1024, true)) || (t == 21 && (*w = 1024, *h = 512, true)); }
        void drawImagePart(int t, float sx, float sy, float sw, float sh, float x, float, float, float, float) override {
            char b[96];
            snprintf(b, sizeof(b), "%d %g %g %g %g %g", t, sx, sy, sw, sh, x);
            parts.push_back(b);
        }
        // W16: em 77 is still being made, font "nope" failed; a glyph's x is the em it was asked at, y 1 every font, 2 alone
        int atlasAt(const std::string& f, float em, int* t, int* w, int* h) override {
            if (em == 77) return 0;
            if (f == "nope") return -1;
            return *t = f.empty() ? 8 : 9, *w = int(em) * 10, *h = int(em) * 5, 1;
        }
        std::string atlasAtError(const std::string& f, float) override { return "no font " + f; }
        bool atlasAtGlyph(const std::string& af, float em, const std::string& f, uint32_t c, VhAtlasPlace* p) override {
            return f == "pricedown" && c == 65 && (*p = VhAtlasPlace{int(em), af.empty() ? 1 : 2, 10, 10, 0, 0, 9}, true);
        }
        bool atlasAtIcon(float em, const std::string& n, VhAtlasPlace* p) override {
            return n == "Main_Button_2" && (*p = VhAtlasPlace{1000 + int(em), 0, 40, 40, 0, 0, 40}, true);
        }
        // W17: a font alone is 48 px with a reach of 6, every font 32 with 4; "making" for font "slow"; a glyph's x is 500 + the reach
        int atlasSdf(const std::string& f, int* t, int* w, int* h, float* em, float* spread) override {
            if (f == "slow") return 0;
            if (f == "nope") return -1;
            *t = f.empty() ? 20 : 21, *w = 1024, *h = 512, *em = f.empty() ? 32.f : 48.f, *spread = f.empty() ? 4.f : 6.f;
            return 1;
        }
        std::string atlasSdfError(const std::string& f) override { return "no sdf " + f; }
        bool atlasSdfGlyph(const std::string& af, const std::string& f, uint32_t c, VhAtlasPlace* p) override {
            return f == "pricedown" && c == 65 && (*p = VhAtlasPlace{500 + (af.empty() ? 4 : 6), 0, 20, 20, 0, 0, 9}, true);
        }
        void drawImagePartSdf(int t, float sx, float sy, float sw, float sh, float x, float, float w, float, uint32_t rgba, float spread) override {
            char b[120];
            snprintf(b, sizeof(b), "sdf %d %g %g %g %g %g %g %08X %g", t, sx, sy, sw, sh, x, w, rgba, spread);
            parts.push_back(b);
        }
        // B28: styles kept as given (their number their place); the draws noted
        std::vector<VhTextStyle> styles;
        int textStyle(const VhTextStyle& st) override { return styles.push_back(st), int(styles.size() - 1); }
        // B32: entity tags; entity .a 99 doesn't exist
        std::vector<std::pair<uint64_t, std::string>> tags;
        int entityOwnerSet(Entity e, const std::string& owner) override {
            if (e.a == 99) return 0;
            const auto it = std::find_if(tags.begin(), tags.end(), [&](auto& t) { return t.first == e.a; });
            if (owner.empty()) return it == tags.end() ? 0 : (tags.erase(it), 1);
            if (it != tags.end()) it->second = owner;
            else tags.push_back({e.a, owner});
            return 1;
        }
        std::string entityOwnerGet(Entity e) override {
            for (auto& t : tags)
                if (t.first == e.a) return t.second;
            return "";
        }
        std::vector<Entity> entitiesOwnedBy(const std::string& owner) override {
            std::vector<Entity> out;
            for (auto& t : tags)
                if (owner.empty() || t.second == owner) out.push_back(Entity{t.first, 0});
            return out;
        }
        // B85: what was asked; entities 5 and 6 of the peds, none of the vehicles, WORLD_FAIL for the objects
        int worldFail = -3;
        int world(int kind, const Vector3* pos, float radius, std::vector<Entity>* out) override {
            char b[100];
            if (pos) snprintf(b, sizeof(b), "near %d %g %g %g %g", kind, pos->x, pos->y, pos->z, radius);
            else snprintf(b, sizeof(b), "world %d", kind);
            parts.push_back(b);
            if (kind == VH_WORLD_OBJECTS) return worldFail;
            if (kind == VH_WORLD_PEDS) *out = {Entity{5, 0}, Entity{6, 0}};
            return 0;
        }
        // B30: input owners, the last pushed on top
        std::vector<int> owners;
        int nextOwner = 1;
        int inputOwnerPush(const std::string& name, uint32_t block) override {
            parts.push_back("owner " + name + " " + std::to_string(block));
            return owners.push_back(nextOwner), nextOwner++;
        }
        bool inputOwnerPop(int id) override {
            const auto it = std::find(owners.begin(), owners.end(), id);
            if (it == owners.end()) return false;
            owners.erase(it);
            parts.push_back("pop " + std::to_string(id));
            return true;
        }
        bool inputOwnerIsTop(int id) override { return !owners.empty() && owners.back() == id; }
        // B29: layers numbered from 1; begin, end, draw and free noted
        int nextLayer = 1, recording = 0;
        int layerBegin(int l) override {
            if (recording) return -1;
            recording = l ? l : nextLayer++;
            parts.push_back("begin " + std::to_string(recording));
            return recording;
        }
        void layerEnd() override { parts.push_back("end " + std::to_string(recording)), recording = 0; }
        void layerDraw(int l, float dx, float dy) override {
            char b[80];
            snprintf(b, sizeof(b), "layer %d %g %g", l, dx, dy);
            parts.push_back(b);
        }
        void layerFree(int l) override { parts.push_back("free " + std::to_string(l)); }
        void drawBlur(float x, float y, float w, float h, float s, uint32_t tint) override {
            char b[100];
            snprintf(b, sizeof(b), "blur %g %g %g %g %g %08X", x, y, w, h, s, tint);
            parts.push_back(b);
        }
        bool drawGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float r, float line) override {
            char b[120];
            snprintf(b, sizeof(b), "grad %g %g %g %g %08X %08X %d %g %g", x, y, w, h, from, to, across, r, line);
            parts.push_back(b);
            return true;
        }
        bool clipBegin(float x, float y, float w, float h) override {
            char b[80];
            snprintf(b, sizeof(b), "clip %g %g %g %g", x, y, w, h);
            parts.push_back(b);
            return true;
        }
        void clipEnd() override { parts.push_back("clipend"); }
        void drawTextStyled(const std::string& t, float x, float y, float w, float h, int style) override {
            char b[160];
            snprintf(b, sizeof(b), "styled %s %g %g %g %g %d", t.c_str(), x, y, w, h, style);
            parts.push_back(b);
        }
        void drawGameText(const std::string& f, const std::string& t, float x, float y, float w, float h, int style) override {
            char b[160];
            snprintf(b, sizeof(b), "game %s %s %g %g %g %g %d", f.c_str(), t.c_str(), x, y, w, h, style);
            parts.push_back(b);
        }
    };
    CreateDirectoryW((g_root + L"\\tags").c_str(), nullptr);
    put(L"tags\\a\\main.lua", R"(
local function ent(n) local b = vh.buffer(16) b:set_i64(0, n) return b:entity(0) end
local car, ped, gone = ent(5), ent(6), ent(99)
local s1, s2, s3 = vh.entity_owner(car, "Patrol"), vh.entity_owner(ped, "Garage"), vh.entity_owner(gone, "Patrol")
vh.notify(string.format("tags %s %s %s %s %s %s", tostring(s1), tostring(s2), tostring(s3), tostring(vh.entity_owner(car)),
  tostring(vh.entity_owner(gone)), tostring(pcall(vh.entity_owner, car, string.rep("x", 65)))))
vh.notify(string.format("owned %d %d %d", #vh.entities_owned("Patrol"), #vh.entities_owned(), #vh.entities_owned("nobody")))
vh.entity_owner(car, "")
vh.notify("untagged " .. tostring(vh.entity_owner(car)) .. " " .. #vh.entities_owned())
)");
    CreateDirectoryW((g_root + L"\\world").c_str(), nullptr);
    put(L"world\\a\\main.lua", R"(
local at = {x = -1, y = 2, z = 3}
local function ent(n) local b = vh.buffer(16) b:set_i64(0, n) return b:entity(0) end
local n, w = vh.nearby("ped", at, 7.5), vh.world("ped")
vh.notify(string.format("near %d %s %s", #n, tostring(n[1] == ent(5)), tostring(n[2] == ent(6))))
vh.notify(string.format("world %d none %d %d", #w, #vh.nearby("vehicle", at, 1), #vh.world("vehicle")))
vh.notify(string.format("off %s %s", tostring((vh.nearby("object", at, 1))), select(2, vh.world("object"))))
local errors = 0
for _, f in ipairs({
  function() vh.world("pickup") end, function() vh.world() end, function() vh.nearby("car", at, 1) end,
  function() vh.nearby("ped", nil, 1) end, function() vh.nearby("ped", {x = 1, y = 2}, 1) end,
  function() vh.nearby("ped", {x = 0/0, y = 2, z = 3}, 1) end, function() vh.nearby("ped", at) end,
  function() vh.nearby("ped", at, 0) end, function() vh.nearby("ped", at, -1) end,
  function() vh.nearby("ped", at, 0/0) end, function() vh.nearby("ped", at, math.huge) end,
}) do if not pcall(f) then errors = errors + 1 end end
vh.notify("world errors " .. errors)
)");
    CreateDirectoryW((g_root + L"\\entkeys").c_str(), nullptr);
    put(L"entkeys\\a\\main.lua", R"(
local at = {x = -1, y = 2, z = 3}
local seen = {}
for _, e in ipairs(vh.nearby("ped", at, 7.5)) do seen[e] = tostring(e) end
local found, same = 0, 0
for i, e in ipairs(vh.nearby("ped", at, 7.5)) do
  if seen[e] == tostring(e) then found = found + 1 end
  if e == vh.world("ped")[i] then same = same + 1 end
end
vh.notify(string.format("keys equal %d found %d", same, found))
local n = 0
for _ in pairs(seen) do n = n + 1 end
vh.notify("keys in the table " .. n)
-- an entity nobody holds is let go: 2000 different ones don't pile up
local function ent(id) local b = vh.buffer(16) b:set_i64(0, id) return b:entity(0) end
collectgarbage() collectgarbage()
local before = collectgarbage("count")
for i = 1000, 2999 do ent(i) end
collectgarbage() collectgarbage()
vh.notify("keys kept " .. tostring(collectgarbage("count") - before < 40))
-- both halves count
local function two(a, b) local m = vh.buffer(16) m:set_i64(0, a) m:set_i64(8, b) return m:entity(0) end
vh.notify("keys halves " .. tostring(two(5, 1) == two(5, 2)) .. " " .. tostring(rawequal(two(5, 1), two(5, 2))))
-- a key stays the old entity's: a new one with other bytes never finds it
local gone = {[ent(7)] = "old"}
collectgarbage() collectgarbage()
vh.notify("keys gone " .. tostring(gone[ent(8)]) .. " " .. tostring(gone[ent(7)]))
)");
    CreateDirectoryW((g_root + L"\\owners").c_str(), nullptr);
    put(L"owners\\a\\main.lua", R"(
presses = 0
owner = vh.input_owner("Window A", "keyboard,pad")
vh.on_key(function(k, down) if down and k == "K" then presses = presses + 1 end end)
vh.on_frame(function() vh.notify(string.format("a %d %s %s", presses, tostring(vh.key_down("K")), tostring(vh.input_is_top(owner)))) end)
vh.on("owners.close", function() vh.notify("a closed " .. tostring(vh.input_owner_close(owner)) .. " " .. tostring(vh.input_owner_close(owner))) end)
)");
    put(L"owners\\b\\main.lua", R"(
presses = 0
vh.on("owners.open", function() owner = vh.input_owner("Window B") end)
vh.on("owners.shut", function() vh.input_owner_close(owner) end)
vh.on_key(function(k, down) if down and k == "K" then presses = presses + 1 end end)
vh.on_frame(function() vh.notify(string.format("b %d %s", presses, tostring(vh.key_down("K")))) end)
vh.notify(string.format("b errors %s %s", tostring(pcall(vh.input_owner, "x", "screen")), tostring(vh.input_owner_close(1))))
)");
    CreateDirectoryW((g_root + L"\\layers").c_str(), nullptr);
    put(L"layers\\a\\main.lua", R"(
local a = vh.layer_begin()
vh.layer_end()
local b = vh.layer_begin()
vh.notify(string.format("layers %d %d %s %s %s", a, b, tostring(vh.layer_free(99)), tostring(pcall(vh.layer_begin, 99)), tostring(vh.layer_free(a))))
error("stops while recording")
)");
    put(L"layers\\b\\main.lua", R"(
local l = vh.layer_begin()
vh.draw.rect(0, 0, 0.1, 0.1, 0xFFFFFFFF)
vh.layer_end()
vh.on_frame(function()
  vh.draw.layer(l, 0.1, 0.2)
  vh.draw.layer(42, 0, 0)
  vh.draw.blur(0.1, 0.2, 0.3, 0.4, 0.01, 0x00000080)
  vh.draw.blur(0.1, 0.2, 0.3, 0.4, 0.01)
  vh.draw.gradient(0.1, 0.2, 0.3, 0.4, 0xFF0000FF, 0x0000FFFF, true, 0.01, 0.002)
  vh.draw.gradient(0.1, 0.2, 0.3, 0.4, 0xFF0000FF, 0x0000FFFF)
  vh.draw.clip()
  vh.draw.clip(0.1, 0.1, 0.5, 0.5)
  vh.draw.clip(0.2, 0.2, 0.1, 0.1)
  vh.draw.clip()
end)
)");
    CreateDirectoryW((g_root + L"\\textstyle").c_str(), nullptr);
    put(L"textstyle\\a\\main.lua", R"(
local a = vh.text_style{size = 0.05, color = 0xFFFFFFFF, gradient = 0xFF0000FF, outline = 0.004, outline_color = 0x000000FF,
  shadow_x = 0.002, shadow_y = 0.003, shadow_blur = 0.001, shadow_color = 0x00000080, tracking = 0.1, kerning = false,
  align = 1, fit = "shrink", line_spacing = 1.5, font = 2}
local b = vh.text_style{}
vh.notify(string.format("textstyle %d %d %s %s %s %s", a, b, tostring(pcall(vh.text_style, {colour = 1})),
  tostring(pcall(vh.text_style, {fit = "squash"})), tostring(pcall(vh.text_style, {align = 3})), tostring(pcall(vh.text_style, {font = 9}))))
vh.on_frame(function()
  vh.draw.text_styled("Hello", 0.1, 0.2, 0.3, 0.4, a)
  vh.draw.game_text("pricedown", "VICE", 0.5, 0.5, 0, 0, b)
end)
)");
    CreateDirectoryW((g_root + L"\\atlas").c_str(), nullptr);
    put(L"atlas\\a\\main.lua", R"(
local a, why = vh.game_atlas()
if not a then vh.notify("atlas nil " .. tostring(why)) return end
local g, e, c, i = vh.game_atlas_glyph("pricedown", "A"), vh.game_atlas_glyph("pricedown", "\u{e9}"), vh.game_atlas_glyph("pricedown", 65.0),
  vh.game_atlas_icon("Main_Button_2")
vh.notify(string.format("atlas edge %s %s", tostring(vh.game_atlas_glyph("pricedown", "\x80A")), tostring(pcall(vh.game_atlas_glyph, "pricedown", 65.5))))
vh.notify(string.format("atlas %d %d %d %g %s %d %s %d|%d %g %g %d %d %s %d %s", a.texture, a.width, a.height, a.em, a.fonts[1].name,
  #a.icons, a.icons[2], g.x, e.x, g.origin_x, g.advance, c.x, i.x, tostring(vh.game_atlas_glyph("pricedown", "Z")),
  #a.fonts, tostring(vh.game_atlas_icon("nope"))))
vh.on_frame(function()
  vh.draw.image_part(a.texture, g.x, g.y, g.w, g.h, 10, 10, 24, 30)
  vh.draw.image_part(a.texture, 2040, -5, 30, 20, 20, 10, 24, 30)
  vh.draw.image_part(a.texture, 5, 5, 0, 10, 30, 10, 24, 30)
  vh.draw.image_part(a.texture, 0 / 0, 5, 10, 10, 40, 10, 24, 30)
  vh.draw.image_part(99, 5, 5, 0 / 0, 10, 50, 10, 24, 30)
end)
)");
    CreateDirectoryW((g_root + L"\\atlasat").c_str(), nullptr);
    put(L"atlasat\\a\\main.lua", R"(
local big, all, d = vh.game_atlas("pricedown", 180), vh.game_atlas(nil, 64), vh.game_atlas()
local function x(p) return p and p.x .. "/" .. p.y or "nil" end
vh.notify(string.format("atlasat %s %d %d %d %g %g %d %d|%s %s %s|%s %s %s", big.font, big.size, big.texture, big.width, big.em,
  big.fonts[1].ascent, #big.icons, #all.icons, x(vh.game_atlas_glyph("pricedown", "A", big)), x(vh.game_atlas_glyph("pricedown", "A", all)),
  x(vh.game_atlas_glyph("pricedown", "A", d)), x(vh.game_atlas_icon("Main_Button_2", all)), x(vh.game_atlas_icon("Main_Button_2", big)),
  x(vh.game_atlas_icon("Main_Button_2", d))))
local m1, m2 = vh.game_atlas("pricedown", 77)
local f1, f2 = vh.game_atlas("nope", 64)
vh.notify(string.format("atlasat states %s %s %s %s", tostring(m1), m2, tostring(f1), f2))
vh.notify(string.format("atlasat errors %s %s %s %s %s %s", tostring(pcall(vh.game_atlas, "pricedown", 600)), tostring(pcall(vh.game_atlas, "pricedown", 64.5)),
  tostring(pcall(vh.game_atlas, "pricedown")), tostring(pcall(vh.game_atlas_glyph, "pricedown", "A", {})),
  tostring(pcall(vh.game_atlas_glyph, "pricedown", "A", {texture = 9, font = "pricedown"})), tostring(pcall(vh.game_atlas_icon, "x", 5))))
)");
    CreateDirectoryW((g_root + L"\\atlassdf").c_str(), nullptr);
    put(L"atlassdf\\a\\main.lua", R"(
local all, one = vh.game_atlas_sdf(), vh.game_atlas_sdf("pricedown")
local sized = vh.game_atlas(nil, 64)
local function x(p) return p and p.x or "nil" end
vh.notify(string.format("atlassdf %s %g %g %d %s|%s %g %g %d|%s %s %s %s", tostring(all.sdf), all.em, all.spread, all.texture, all.font == "",
  one.font, one.em, one.spread, one.texture, x(vh.game_atlas_glyph("pricedown", "A", all)), x(vh.game_atlas_glyph("pricedown", "A", one)),
  x(vh.game_atlas_glyph("pricedown", "A", sized)), x(vh.game_atlas_icon("Main_Button_2", one))))
local slow, why = vh.game_atlas_sdf("slow")
local bad, why2 = vh.game_atlas_sdf("nope")
vh.notify(string.format("atlassdf states %s %s %s %s", tostring(slow), why, tostring(bad), why2))
vh.notify(string.format("atlassdf errors %s %s %s %s %s %s", tostring(pcall(vh.game_atlas_glyph, "pricedown", "A", {texture = 21, sdf = true})),
  tostring(pcall(vh.game_atlas_glyph, "pricedown", "A", {texture = 21, sdf = true, font = "pricedown", size = 48})),
  tostring(pcall(vh.game_atlas_glyph, "pricedown", "A", {texture = 21, font = "pricedown", size = 48, sdf = false})),
  tostring(pcall(vh.game_atlas_glyph, "pricedown", "A", {texture = 21, font = "pricedown", size = 48, sdf = 5})),
  tostring(pcall(vh.game_atlas_glyph, "pricedown", "A", {texture = 8, font = "pricedown", size = 100000})),
  tostring(pcall(vh.game_atlas_glyph, "pricedown", "A", {texture = 8, font = "pricedown", size = 0}))))
vh.on_frame(function()
  vh.draw.image_part_sdf(21, 5, 6, 20, 20, 0.1, 0.2, 0.3, 0.1, 0xFF8800FF, one.spread)
  vh.draw.image_part_sdf(21, 5, 6, 0, 20, 0.2, 0.2, 0.3, 0.1, 0xFF8800FF, 6)
  vh.draw.image_part_sdf(21, 0 / 0, 6, 20, 20, 0.3, 0.2, 0.3, 0.1, 0xFF8800FF, 6)
  vh.draw.image_part_sdf(21, 5, 6, 20, 20, 0.4, 0.2, 0, 0.1, 0xFF8800FF, 6)
  vh.draw.image_part_sdf(21, 5, 6, 20, 20, 0.5, 0.2, 0.3, 0.1, 0xFF8800FF, 0 / 0)
  vh.draw.image_part_sdf(21, 5, 6, 20, 20, 0.6, 0.2, 0.3, 0.1, 0xFF8800FF, 500)
  vh.draw.image_part_sdf(21, 1020, 508, 30, 30, 0.7, 0.2, 0.3, 0.1, 0xFF8800FF, 6)
end)
)");
    {
        AtlasGame sd;
        sd.state = 1;
        lh::Host sh(sd);
        sh.loadAll(g_root + L"\\atlassdf");
        sd.now += 16, sh.frame();
        check("atlas sdf: every font at 32 px with a reach of 4, one font alone at 48 with 6, each marked sdf; a glyph is read in the "
              "SDF atlas its table names, and a sized or sdf table has no icons for one font alone",
              sd.noted("atlassdf true 32 4 20 true|pricedown 48 6 21|504 506 64 nil"),
              sd.notes.empty() ? "" : sd.notes[0]);
        check("atlas sdf: nil and \"making\" while one is made, nil and the reason when it failed",
              sd.noted("atlassdf states nil making nil no sdf nope"));
        check("atlas sdf: a table with sdf and no font, with sdf and a size, or with sdf false or 5, or a size of 0 or 100000 is an error, not a read",
              sd.noted("atlassdf errors false false false false false false"), sd.notes.size() > 2 ? sd.notes[2] : "");
        check("atlas sdf: vh.draw.image_part_sdf passes the part, colour and reach through, keeps the part in the picture, and draws "
              "nothing for no size, NaN, a zero width or a negative reach; a reach over 64 counts as 64",
              sd.parts == std::vector<std::string>{"sdf 21 5 6 20 20 0.1 0.3 FF8800FF 6", "sdf 21 5 6 20 20 0.6 0.3 FF8800FF 64",
                                                   "sdf 21 1020 508 4 4 0.7 0.3 FF8800FF 6"},
              [&] { std::string t; for (auto& x : sd.parts) t += x + "; "; return t; }());
    }
    {
        AtlasGame tg;
        lh::Host th(tg);
        th.loadAll(g_root + L"\\tags");
        check("entity tags: vh.entity_owner tags and reads; nil for none, false for an entity that's gone, an owner over 64 bytes is an "
              "error; vh.entities_owned by owner or all; \"\" takes a tag off",
              tg.noted("tags true true false Patrol nil false") && tg.noted("owned 1 2 0") && tg.noted("untagged nil 1"),
              [&] { std::string t; for (auto& x : tg.notes) t += x + "; "; return t; }());
    }
    {
        AtlasGame kg;
        lh::Host kh(kg);
        kh.loadAll(g_root + L"\\entkeys");
        check("an entity as a table key: the same entity from a second call finds it, and one nobody holds is let go",
              kg.noted("keys equal 2 found 2") && kg.noted("keys in the table 2") && kg.noted("keys kept true") && kg.noted("keys halves false false") &&
                  kg.noted("keys gone nil old"),
              [&] { std::string t; for (auto& x : kg.notes) t += x + "; "; return t; }());
    }
    for (int fail : {-1, -2, -3}) {
        AtlasGame wg;
        wg.worldFail = fail;
        lh::Host wh(wg);
        wh.loadAll(g_root + L"\\world");
        const char* why = fail == -1 ? "off nil the game's list can't be read now (ViceHook.log says why)" : fail == -2 ? "off nil needs a newer ViceHook" : "off nil not in this game build";
        auto asked = [&](const char* s) { return std::find(wg.parts.begin(), wg.parts.end(), s) != wg.parts.end(); };
        check("vh.nearby and vh.world: lists of entities in the game's order, an empty one for none, nil and why when it can't; an "
              "unknown kind, a bad position and a radius not above 0 are errors",
              wg.noted("near 2 true true") && wg.noted("world 2 none 0 0") && wg.noted(why) && wg.noted("world errors 11") &&
                  asked("near 0 -1 2 3 7.5") && asked("world 0") && asked("world 1"),
              [&] { std::string t; for (auto& x : wg.notes) t += x + "; "; return t; }());
    }
    {
        AtlasGame og;
        {
            lh::Host oh(og);
            oh.loadAll(g_root + L"\\owners");
            auto press = [&] { oh.key('K', true, false), og.now += 16, oh.frame(), oh.key('K', false, false), og.now += 16, oh.frame(); };
            press();
            const bool alone = og.noted("a 1 false true") && og.noted("b 1 false") && og.noted("b errors false false");
            oh.event("owners.open", "{}"), og.now += 16, oh.frame();
            og.notes.clear();
            oh.key('K', true, false), og.now += 16, oh.frame();
            const bool under = og.noted("a 1 false false") && og.noted("b 2 true");
            oh.key('K', false, false), og.now += 16, oh.frame();
            oh.event("owners.shut", "{}"), og.now += 16, oh.frame();
            og.notes.clear();
            press();
            const bool back = og.noted("a 2 false true") && og.noted("b 3 false");
            check("input owners: with Window B over Window A, only B gets the press (on_key and key_down); a mod with no owner left "
                  "gets it too; B closing hands input back to A; a bad block is an error, closing another's owner false",
                  alone && under && back && og.parts.size() >= 3 && og.parts[0] == "owner Window A 3" && og.parts[1] == "owner Window B 0",
                  [&] { std::string t; for (auto& x : og.notes) t += x + "; "; for (auto& x : og.parts) t += x + "; "; return t; }());
            oh.event("owners.close", "{}"), og.now += 16, oh.frame();
            check("input owners: vh.input_owner_close takes the mod's own out once", og.noted("a closed true false"));
        }
    }
    {
        AtlasGame lg;
        {
            lh::Host lhost(lg);
            lhost.loadAll(g_root + L"\\layers");
            lg.now += 16, lhost.frame();
            check("layers: vh.layer_begin makes one, vh.layer_free only the mod's own, recording another's is an error",
                  lg.noted("layers 1 2 false false true"), lg.notes.empty() ? "" : lg.notes[0]);
            const auto has = [&](const char* p) { return std::find(lg.parts.begin(), lg.parts.end(), p) != lg.parts.end(); };
            check("layers: a mod that fails while recording has its recording ended; vh.draw.layer of a layer not its own draws nothing; "
                  "vh.draw.blur passes the rectangle, strength and tint (none: 0)",
                  has("end 2") && has("layer 3 0.1 0.2") && !has("layer 42 0 0") && has("blur 0.1 0.2 0.3 0.4 0.01 00000080") &&
                      has("blur 0.1 0.2 0.3 0.4 0.01 00000000"),
                  [&] { std::string t; for (auto& x : lg.parts) t += x + "; "; return t; }());
            check("B36: vh.draw.gradient passes both colours, across, radius and line (none: 0); vh.draw.clip nests on clipBegin, "
                  "a vh.draw.clip() with none open does nothing, and one left open is ended when the function returns",
                  has("grad 0.1 0.2 0.3 0.4 FF0000FF 0000FFFF 1 0.01 0.002") && has("grad 0.1 0.2 0.3 0.4 FF0000FF 0000FFFF 0 0 0") &&
                      has("clip 0.1 0.1 0.5 0.5") && has("clip 0.2 0.2 0.1 0.1") &&
                      std::count(lg.parts.begin(), lg.parts.end(), "clipend") == 2,
                  [&] { std::string t; for (auto& x : lg.parts) t += x + "; "; return t; }());
            lg.parts.clear();
        }
        check("layers: a mod's layers are freed when it closes", std::find(lg.parts.begin(), lg.parts.end(), "free 3") != lg.parts.end(),
              [&] { std::string t; for (auto& x : lg.parts) t += x + "; "; return t; }());
    }
    {
        AtlasGame ts;
        lh::Host th(ts);
        th.loadAll(g_root + L"\\textstyle");
        ts.now += 16, th.frame();
        const VhTextStyle* a = ts.styles.empty() ? nullptr : &ts.styles[0];
        check("text style: each field by its name; the defaults are white at 0.025; an unknown field, fit, align or font is an error",
              ts.noted("textstyle 0 1 false false false false") && ts.styles.size() == 2 && a->size == sizeof(VhTextStyle) &&
                  a->textSize == 0.05f && a->rgba == 0xFFFFFFFF && a->rgbaBottom == 0xFF0000FF && a->outline == 0.004f &&
                  a->outlineRgba == 0x000000FF && a->shadowX == 0.002f && a->shadowY == 0.003f && a->shadowBlur == 0.001f &&
                  a->shadowRgba == 0x00000080 && a->tracking == 0.1f && a->noKerning == 1 && a->align == 1 &&
                  a->fit == VH_TEXT_SHRINK && a->lineSpacing == 1.5f && a->font == 2 && ts.styles[1].textSize == 0.025f &&
                  ts.styles[1].rgba == 0xFFFFFFFF && ts.styles[1].noKerning == 0,
              ts.notes.empty() ? "" : ts.notes[0]);
        check("text style: vh.draw.text_styled and vh.draw.game_text pass the text, box and style through",
              ts.parts == std::vector<std::string>{"styled Hello 0.1 0.2 0.3 0.4 0", "game pricedown VICE 0.5 0.5 0 0 1"},
              [&] { std::string t; for (auto& x : ts.parts) t += x + "; "; return t; }());
    }
    {
        AtlasGame at;
        at.state = 1;
        lh::Host ah(at);
        ah.loadAll(g_root + L"\\atlasat");
        check("atlas sizes: pricedown alone at 180 px and every font at 64; font and size in the table, ascent scaled, icons only "
              "with every font; glyphs and icons read in the atlas the table names (the default one too)",
              at.noted("atlasat pricedown 180 9 1800 180 157.5 0 2|180/2 64/1 65/2|1064/0 nil 100/0"), at.notes.empty() ? "" : at.notes[0]);
        check("atlas sizes: nil and \"making\" while one is made, nil and the reason when it failed",
              at.noted("atlasat states nil making nil no font nope"));
        check("atlas sizes: a size outside 8 to 512, a fraction, a font with no size, and a table not from vh.game_atlas are errors",
              at.noted("atlasat errors false false false false false false"));
    }
    {
        AtlasGame making, failed, ready;
        failed.state = -1, ready.state = 1;
        lh::Host mh2(making), fh2(failed), rh(ready);
        mh2.loadAll(g_root + L"\\atlas"), fh2.loadAll(g_root + L"\\atlas"), rh.loadAll(g_root + L"\\atlas");
        check("atlas: nil and \"making\" while it's made, nil and the reason when it failed",
              making.noted("atlas nil making") && failed.noted("atlas nil no vicerpf.exe"));
        check("atlas: the picture, its fonts and icons; a glyph by character (UTF-8 too) or code, an icon, nil for what isn't there",
              ready.noted("atlas 7 2048 1024 32 pricedown 2 Main_Button_2 65|233 1.5 22 65 100 nil 1 nil"), ready.notes.empty() ? "" : ready.notes[0]);
        ready.now += 16, rh.frame();
        check("atlas: a code as a float (65.0) is a code, 65.5 is an error, and a stray UTF-8 continuation byte gives nil",
              ready.noted("atlas edge nil false"));
        check("atlas: vh.draw.image_part draws a glyph, keeps a part inside the picture, and draws nothing for a part of no size or NaN",
              ready.parts == std::vector<std::string>{"7 65 2 24 30 10", "7 2040 0 8 20 20"},
              [&] { std::string t; for (auto& x : ready.parts) t += x + "; "; return t; }());
    }

    // ---- vh.audio (A11): a file from the mod's folder through ViceHook's audioPlay and audioPlayAt, stop, volume
    struct AudioGame : FakeGame {
        std::map<int, float> vol;
        std::map<int, std::wstring> path;
        std::map<int, bool> loop;
        std::map<int, std::string> at;
        std::vector<int> stopped;
        int next = 1;
        int soundPlay(const std::wstring& p, float v, bool l, const Vector3* pos, float range, std::string* why) override {
            if (p.find(L"missing") != std::wstring::npos) return *why = "no such file", 0;
            if (pos) at[next] = std::to_string(int(pos->x)) + " " + std::to_string(int(range));
            return path[next] = p, vol[next] = v, loop[next] = l, next++;
        }
        bool soundStop(int id) override { return stopped.push_back(id), vol.erase(id) > 0; }
        bool soundVolume(int id, float v) override { return vol.count(id) && (vol[id] = v, true); }
        int soundPlaying(int id) override { return vol.count(id) ? 1 : -1; }
    };
    std::wstring auDir = g_root + L"\\audio";
    CreateDirectoryW(auDir.c_str(), nullptr);
    put(L"audio\\a\\main.lua", R"(
A = vh.audio.play("song.mp3", {volume = 0.5, loop = true})
B = vh.audio.play_at("horn.wav", {x = 7, y = 0, z = 0}, 20)
C = vh.audio.play_at("horn.wav", {x = 3, y = 0, z = 0})
local miss, why = vh.audio.play("missing.wav")
vh.notify(string.format("audio %d %d %d %s %s", A, B, C, tostring(miss), why))
vh.notify("audio errors " .. tostring(pcall(vh.audio.play, "..\\x.wav")) .. " " ..
  tostring(pcall(vh.audio.play_at, "horn.wav", {x = 0, y = 0, z = 0}, 0)))
vh.hotkey("F7", function() vh.notify("audio volume " .. tostring(vh.audio.volume(A, 2)) .. " " ..
  tostring(vh.audio.volume(B, 0.25)) .. " " .. tostring(vh.audio.volume(99, 1))) end)
vh.hotkey("F8", function() vh.notify("audio stop " .. tostring(vh.audio.stop(A)) .. " " .. tostring(vh.audio.stop(A))) end)
vh.hotkey("F9", function()
  local n, last = 0, nil
  repeat n = n + 1; last = vh.audio.play("song.mp3") until not last or n > 20
end)
)");
    {
        AudioGame ag;
        lh::Host ah(ag);
        ah.loadAll(auDir);
        check("audio: play and play_at give ids; a file that isn't there gives nil and why", ag.noted("audio 1 2 3 nil no such file"));
        check("audio: the file is the one in the mod's folder, with its volume and loop",
              ag.path[1] == auDir + L"\\a\\song.mp3" && ag.vol[1] == 0.5f && ag.loop[1] && !ag.loop[2] && !ag.at.count(1));
        check("audio: play_at hands ViceHook the place and the range (30 m by default)", ag.at[2] == "7 20" && ag.at[3] == "3 30",
              ag.at[2] + " / " + ag.at[3]);
        check("audio: a path out of the folder and a range of 0 are errors", ag.noted("audio errors false false"));
        ah.hotkey(0x76);  // F7
        check("audio: volume clamps to 1, works on a play_at sound, and is false for another id",
              ag.noted("audio volume true true false") && ag.vol[1] == 1.0f && ag.vol[2] == 0.25f);
        ah.hotkey(0x77);  // F8
        check("audio: stop stops it once", ag.noted("audio stop true false") && ag.stopped == std::vector<int>{1});
        ag.stopped.clear();
        ah.loadAll(auDir);
        check("audio: a mod's sounds stop when it reloads", ag.stopped == std::vector<int>{2, 3});
        ag.stopped.clear();
        ah.hotkey(0x78);  // F9: the mod's 3 sounds and 13 more, then the 17th is an error, which turns the mod off
        check("audio: at most 16 sounds at once per mod", ag.logged("at most 16 sounds at once") && ag.stopped.size() == 16,
              std::to_string(ag.stopped.size()));
    }

    // vh.spawn_ped and vh.spawn_object: the kind, place and heading the game is asked for, and what comes back
    {
        struct SpawnGame : FakeGame {
            std::vector<std::string> asked;
            bool spawn(lh::ModelKind kind, uint64_t model, Vector3 at, float heading, Entity* out) override {
                char b[96];
                snprintf(b, sizeof(b), "%s %llX %g %g %g %g", kind == lh::PED ? "ped" : kind == lh::OBJECT ? "object" : "vehicle",
                         static_cast<unsigned long long>(model), at.x, at.y, at.z, heading);
                asked.push_back(b);
                if (model == 5) return false;
                return out->a = 20 + kind, out->b = 9, true;
            }
        } sg;
        CreateDirectoryW((g_root + L"\\spawns").c_str(), nullptr);
        put(L"spawns\\s\\main.lua", R"(
local at = {x = 1, y = -2, z = 3.5}
local key = 0xABCDEF0123456789  -- all 64 bits: the high one is set
local ped, thing = vh.spawn_ped(key, at, 0.5), vh.spawn_object(key, at)
vh.notify("spawned " .. tostring(ped ~= nil) .. " " .. tostring(thing ~= nil) .. " " .. tostring(ped == thing))
vh.native("ENTITY::GET_ENTITY_MODEL", ped)
vh.native("ENTITY::GET_ENTITY_MODEL", thing)
vh.notify("refused " .. tostring(vh.spawn_ped(5, at, 0)) .. " " .. tostring(vh.spawn_object(5, at)))
vh.notify("errors " .. tostring(pcall(vh.spawn_ped, "ped", at)) .. " " .. tostring(pcall(vh.spawn_ped, key)) .. " " ..
  tostring(pcall(vh.spawn_object, nil, at)) .. " " .. tostring(pcall(vh.spawn_object, key, 7)))
)");
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\spawns");
        const auto last = [&] { return sg.notes.empty() ? sg.logs.empty() ? "" : sg.logs.back() : sg.notes.back(); };
        check("spawn_ped and spawn_object: the kind, the whole key, the place and the heading (0 when left out) reach the game",
              sg.asked == std::vector<std::string>{"ped ABCDEF0123456789 1 -2 3.5 0.5", "object ABCDEF0123456789 1 -2 3.5 0", "ped 5 1 -2 3.5 0", "object 5 1 -2 3.5 0"},
              sg.asked.empty() ? last() : sg.asked[0] + " / " + sg.asked.back());
        std::vector<uint64_t> handles;
        for (const auto& c : sg.calls)
            if (c.second.size() == 2 && c.second[1] == 9) handles.push_back(c.second[0]);
        check("spawn_ped and spawn_object: each gives the entity the game made, which a native takes",
              sg.noted("spawned true true false") && handles == std::vector<uint64_t>{uint64_t{20} + lh::PED, uint64_t{20} + lh::OBJECT}, last());
        check("spawn_ped and spawn_object: nil when the game makes none", sg.noted("refused nil nil"), last());
        check("spawn_ped and spawn_object: a key that isn't a number and a place that isn't a vector are errors",
              sg.noted("errors false false false false") && sg.asked.size() == 4, last());
    }

    // ---- vh.hud (B11): the game's own HUD through ViceHook's hud* exports
    struct HudGame : FakeGame {
        std::vector<std::string> shown;
        std::vector<std::pair<int, int>> cleared;
        int next = 1;
        int hudShow(int kind, const std::string& title, const std::string& text, float s) override {
            return shown.push_back(std::to_string(kind) + "|" + title + "|" + text + "|" + std::to_string(int(s * 10))), kind == 0 ? 1 : next++;
        }
        void hudClear(int kind, int id) override { cleared.push_back({kind, id}); }
        bool hudPromptPressed(int id) override { return id == 3; }
        std::string hudObjectiveText() override { return "the words"; }
    };
    std::wstring hudDir = g_root + L"\\hud";
    CreateDirectoryW(hudDir.c_str(), nullptr);
    put(L"hud\\h\\main.lua", R"(
local ok = vh.hud.objective("Go to the marker", 10)
local h = vh.hud.hint("Body", "Title")
local s = vh.hud.subtitle("A line", 3)
local p = vh.hud.prompt("Open")
vh.hud.clear(h, "hint")
vh.notify(string.format("hud %s %d %d %d %s %s", tostring(ok), h, s, p, tostring(vh.hud.pressed(p)), vh.hud.objective_text()))
vh.notify("hud errors " .. tostring(pcall(vh.hud.tip, "")) .. " " .. tostring(pcall(vh.hud.toast, "a\nb")) .. " " ..
  tostring(pcall(vh.hud.hint, "x", nil, 61)) .. " " .. tostring(pcall(vh.hud.clear, 1, "nope")))
)");
    {
        HudGame hg2;
        lh::Host hh2(hg2);
        hh2.loadAll(hudDir);
        check("hud: objective, hint, subtitle and prompt reach ViceHook with their texts and times",
              hg2.shown.size() == 4 && hg2.shown[0] == "0||Go to the marker|100" && hg2.shown[1] == "7|Title|Body|80" &&
                  hg2.shown[2] == "100||A line|30" && hg2.shown[3] == "200||Open|0",
              hg2.shown.empty() ? "" : hg2.shown[0] + " / " + hg2.shown.back());
        check("hud: ids come back, pressed and the objective's text are read", hg2.noted("hud true 1 2 3 true the words"));
        check("hud: an empty text, a control character, over 60 s and an unknown kind are errors", hg2.noted("hud errors false false false false"));
        hg2.cleared.clear();
        hh2.loadAll(hudDir);
        check("hud: a mod's prompts are deleted when it reloads", !hg2.cleared.empty() && hg2.cleared[0] == std::make_pair(200, 3));
    }

    {   // vh.hud.tip and vh.hud.toast: their kinds, the default times, a time of the mod's, and nil when the game takes none
        struct TipGame : HudGame {
            int hudShow(int kind, const std::string& title, const std::string& text, float s) override {
                const int id = HudGame::hudShow(kind, title, text, s);
                return text == "None" ? 0 : id;
            }
        } tg;
        CreateDirectoryW((g_root + L"\\hudtip").c_str(), nullptr);
        put(L"hudtip\\h\\main.lua", R"(
local a, b = vh.hud.tip("A tip"), vh.hud.toast("A toast")
local c, d = vh.hud.tip("Short tip", 2), vh.hud.toast("Long toast", 60)
vh.notify(string.format("tips %s %s %s %s", a, b, c, d))
vh.notify("none " .. tostring(vh.hud.tip("None")) .. " " .. tostring(vh.hud.toast("None")))
vh.notify("times " .. tostring(pcall(vh.hud.tip, "x", 0)) .. " " .. tostring(pcall(vh.hud.toast, "x", 60.5)))
)");
        lh::Host th(tg);
        th.loadAll(g_root + L"\\hudtip");
        check("hud: tip and toast reach ViceHook with their texts, 7.5 and 5 s when no time is given, and the mod's own times",
              tg.shown == std::vector<std::string>{"4||A tip|75", "11||A toast|50", "4||Short tip|20", "11||Long toast|600", "4||None|75", "11||None|50"},
              tg.shown.empty() ? "" : tg.shown[0] + " / " + tg.shown.back());
        check("hud: tip and toast give their ids, nil when the game takes none, and a time of 0 or over 60 s is an error",
              tg.noted("tips 1 2 3 4") && tg.noted("none nil nil") && tg.noted("times false false"));
    }

    {   // vh.hud.objective_clear: takes the objective away (kind 0), and nothing else of the mod's
        HudGame hc;
        CreateDirectoryW((g_root + L"\\hudclear").c_str(), nullptr);
        put(L"hudclear\\h\\main.lua", R"(
vh.hud.objective("Go to the marker")
vh.hud.hint("Body")
vh.hud.objective_clear()
vh.notify("cleared")
)");
        lh::Host hch(hc);
        hch.loadAll(g_root + L"\\hudclear");
        check("hud: objective_clear takes the objective away and leaves the mod's hint",
              hc.noted("cleared") && hc.shown.size() == 2 && hc.cleared == std::vector<std::pair<int, int>>{{0, 0}});
    }

    // vh.anim.exists: a name or its joaat, and the game's answer to it
    {
        struct DictGame : FakeGame {
            std::vector<uint64_t> asked;
            bool call(uint64_t id, const uint64_t* cells, int n, uint64_t* ret, std::string* why) override {
                if (id != 0xF280EAF2AC80BB34ull) return FakeGame::call(id, cells, n, ret, why);
                asked.push_back(cells[0]);
                return ret[0] = cells[0] == 0x00BC1543, true;  // joaat("dict@a")
            }
        } dg;
        CreateDirectoryW((g_root + L"\\dicts").c_str(), nullptr);
        put(L"dicts\\d\\main.lua", R"(
vh.notify("dict " .. tostring(vh.anim.exists("dict@a")) .. " " .. tostring(vh.anim.exists(vh.joaat("dict@a"))) .. " " ..
  tostring(vh.anim.exists("dict@b")) .. " " .. tostring(pcall(vh.anim.exists)))
)");
        lh::Host dh(dg);
        dh.loadAll(g_root + L"\\dicts");
        constexpr uint64_t a = 0x00BC1543, b = 0x2E1AF000;  // joaat("dict@a"), joaat("dict@b")
        check("anim.exists: true for a dictionary the game has, by name or by joaat, false for another; no name is an error",
              dg.noted("dict true true false false") && dg.asked == std::vector<uint64_t>{a, a, b}, dg.notes.empty() ? "" : dg.notes[0]);
    }

    // vh.anim's blends: nan and infinity ask the game nothing
    {
        FakeGame bg;
        bg.results[0x6471F11FF69D8A77ull] = {5, 6};  // PLAYER_PED_ID
        bg.results[0xFF64BF35D8009017ull] = {1};     // HAS_ANIM_DICT_LOADED
        CreateDirectoryW((g_root + L"\\blends").c_str(), nullptr);
        put(L"blends\\b\\main.lua", R"(
local ped = vh.native("PLAYER::PLAYER_PED_ID")
local refused, why = 0
for _, bad in ipairs({0/0, 1/0, -1/0, 1e300}) do
  for _, name in ipairs({"blend_in", "blend_out"}) do
    local ok, reason = vh.anim.play(ped, "dict@a", "clip", {[name] = bad})
    if ok == false then refused, why = refused + 1, reason end
  end
  if vh.anim.stop(ped, "dict@a", "clip", bad) == false then refused = refused + 1 end
end
vh.notify("refused " .. refused .. " " .. tostring(why))
)");
        put(L"blends\\c\\main.lua", R"(
local ped = vh.native("PLAYER::PLAYER_PED_ID")
vh.notify("good " .. tostring(vh.anim.play(ped, "dict@a", "clip", {blend_in = 0.5, blend_out = 0})) .. " " ..
  tostring(vh.anim.stop(ped, "dict@a", "clip", 2)))
)");
        lh::Host bh(bg);
        bh.loadAll(g_root + L"\\blends");
        auto count = [&](uint64_t id) { return std::count_if(bg.calls.begin(), bg.calls.end(), [id](const auto& c) { return c.first == id; }); };
        // REQUEST_ANIM_DICT, CLEAR_PED_TASKS, PLAY_ENTITY_SCRIPTED_ANIM, STOP_ANIM_TASK: once each, for the good calls
        check("anim: a blend that is nan or infinite is false and why, and the game isn't asked; a good one plays and stops",
              bg.noted("refused 12 blend_in and blend_out need finite numbers") && bg.noted("good true true") && count(0xCDE06B4B579D5D52ull) == 1 &&
                  count(0xE9500D321E10C3EDull) == 1 && count(0xB818030E885E113Aull) == 1 && count(0x2BF15FF56800C95Eull) == 1);
    }

    // vh.hud.choices: up to 4 prompts on A, B, X and Y (hudPromptFor), the one pressed, and clear
    {
        struct ChoiceGame : HudGame {
            std::vector<std::pair<std::string, uint32_t>> prompts;
            int promptFor(const std::string& text, uint32_t action) override {
                prompts.push_back({text, action});
                return 10 + static_cast<int>(prompts.size());
            }
            bool hudPromptPressed(int id) override { return id == 12; }
        };
        CreateDirectoryW((g_root + L"\\choice").c_str(), nullptr);
        put(L"choice\\c\\main.lua", R"(
local id = vh.hud.choices({"Yes", "No", "Later"}, "Take the job?")
vh.notify("chosen " .. tostring(vh.hud.chosen(id)) .. " " .. tostring(vh.hud.chosen(99)))
vh.notify("too many " .. tostring(pcall(vh.hud.choices, {"a", "b", "c", "d", "e"})))
vh.hud.clear(id, "choices")
vh.notify("after clear " .. tostring(vh.hud.chosen(id)))
)");
        ChoiceGame cg2;
        lh::Host ch2(cg2);
        ch2.loadAll(g_root + L"\\choice");
        check("choices: one prompt per choice, on A, B and X, and the title as a hint",
              cg2.prompts.size() == 3 && cg2.prompts[0] == std::make_pair(std::string("Yes"), 0x5181713Du) &&
                  cg2.prompts[1].second == 0x3B24C470u && cg2.prompts[2].second == 0xE3BF959Bu && cg2.shown.size() == 1 &&
                  cg2.shown[0] == "7||Take the job?|600");
        check("choices: chosen gives the place of the one pressed; five is an error", cg2.noted("chosen 2 nil") && cg2.noted("too many false"));
        int gone = 0;
        for (auto& c : cg2.cleared) gone += (c.first == 200 && c.second >= 11 && c.second <= 13) || c.first == 7;
        check("choices: clear takes its prompts and title down", gone == 4 && cg2.noted("after clear nil"));
    }

    // ---- tools/vh.d.lua (editor stubs) names every vh function the host has, and nothing it hasn't
    std::wstring apiList = g_root + L"\\apilist";
    CreateDirectoryW(apiList.c_str(), nullptr);
    put(L"apilist\\list\\main.lua", R"(
local names = {}
for k, v in pairs(vh) do
  if type(v) == "function" then names[#names + 1] = k
  elseif type(v) == "table" and (k == "config" or k == "draw" or k == "json" or k == "store" or k == "ui" or k == "audio" or k == "hud" or k == "anim" or k == "phone" or k == "pause" or k == "alert" or k == "anim_scene" or k == "radio") then
    for k2, v2 in pairs(v) do if type(v2) == "function" then names[#names + 1] = k .. "." .. k2 end end
  end
end
table.sort(names)
vh.notify("api " .. table.concat(names, " "))
)");
    {
        FakeGame lg;
        lh::Host lhst(lg);
        lhst.loadAll(apiList);
        std::string have;
        for (auto& n : lg.notes)
            if (n.rfind("api ", 0) == 0) have = n.substr(4);
        std::string stubs;
        FILE* f = fopen("tools\\vh.d.lua", "rb");
        if (f) {
            char b[65536];
            size_t n;
            while ((n = fread(b, 1, sizeof(b), f)) > 0) stubs.append(b, n);
            fclose(f);
        }
        std::string missing, extra;
        size_t at = 0, count = 0;
        while (at < have.size()) {
            size_t sp = have.find(' ', at);
            std::string name = have.substr(at, sp == std::string::npos ? std::string::npos : sp - at);
            at = sp == std::string::npos ? have.size() : sp + 1;
            count++;
            if (stubs.find("function vh." + name + "(") == std::string::npos) missing += " " + name;
        }
        for (size_t p = stubs.find("\nfunction vh."); p != std::string::npos; p = stubs.find("\nfunction vh.", p + 1)) {
            std::string name = stubs.substr(p + 13, stubs.find('(', p) - p - 13);
            if ((" " + have + " ").find(" " + name + " ") == std::string::npos) extra += " " + name;
        }
        check("tools/vh.d.lua has a stub for each of the host's vh functions, and none it lacks (run from the repo's root)",
              !stubs.empty() && count > 70 && missing.empty() && extra.empty(), "missing:" + missing + " extra:" + extra);
    }

    // ---- time per mod per frame: vh.perf, and a warning once over 5 ms; the memory cap is a setting
    std::wstring perfDir = g_root + L"\\perf";
    CreateDirectoryW(perfDir.c_str(), nullptr);
    put(L"perf\\slow\\main.lua", "vh.on_frame(function() local t = os.clock() while os.clock() - t < 0.007 do end end)\n"
                                 "vh.page('Slow'):action('Perf', function() local a, m = vh.perf() vh.notify(string.format('perf %.1f %.1f', a, m)) end)\n");
    put(L"perf\\quick\\main.lua", "vh.on_frame(function() end)\nvh.page('Quick'):action('Perf', function() local a = vh.perf() vh.notify('quick ' .. (a < 1 and 'fast' or a)) end)\n");
    {
        FakeGame pg;
        lh::Host ph(pg);
        ph.loadAll(perfDir);
        for (int i = 0; i < 60; i++) ph.frame();
        int warned = 0;
        for (auto& n : pg.notes) warned += n.find("Lua mod slow takes") != std::string::npos;
        ph.select(ph.generation(), 0, 0, 0);
        ph.select(ph.generation(), 1, 0, 0);
        std::string perf;
        for (auto& n : pg.notes)
            if (n.rfind("perf ", 0) == 0) perf = n;
        double avg = 0, mx = 0;
        sscanf(perf.c_str(), "perf %lf %lf", &avg, &mx);
        check("perf: a mod over 5 ms a frame is named once, in the log and a notification",
              warned == 1 && pg.logged("Lua mod slow takes"), std::to_string(warned));
        check("perf: vh.perf gives its average and most per frame", avg > 5 && mx >= avg, perf);
        check("perf: a quick mod reads near 0 and is not named", pg.noted("quick fast") && !pg.logged("Lua mod quick takes"));
        ph.setMemoryCap(16u << 20);
        put(L"perf\\quick\\main.lua", "local t = {} for i = 1, 1e6 do t[i] = string.rep('x', 64) .. i end\n");
        ph.loadAll(perfDir);
        check("perf: the memory cap setting turns off a mod over it (16 MB here)",
              !ph.find("quick")->on && ph.find("quick")->error.find("not enough memory") != std::string::npos, ph.find("quick")->error);
    }

    // ---- vh.ui.same_line: two widgets on one row, and a press is for the one under the mouse
    CreateDirectoryW((g_root + L"\\sameline").c_str(), nullptr);
    put(L"sameline\\cfg\\main.lua", R"(
vh.on_frame(function()
  vh.ui.window("T", 0, 0, 0.4, function()
    if vh.ui.button("Left") then vh.notify("hit left") end
    vh.ui.same_line()
    if vh.ui.button("Right") then vh.notify("hit right") end
    vh.ui.same_line()
    if vh.ui.button("Third") then vh.notify("hit third") end
  end)
end)
)");
    {
        FakeGame sg;
        lh::Host sh(sg);
        sg.mouseButtons = 0;
        sh.loadAll(g_root + L"\\sameline");
        sg.mouseX = 0.3f, sg.mouseY = 0.048f, sg.mouseButtons = 1;  // down since before the window opened
        sg.now += 16, sh.frame(), sg.now += 16, sh.frame();
        check("ui: a button held when a window opens is not a click", !sg.noted("hit right"));
        auto click = [&](float x, float y = 0.048f) {  // the first row under the title
            sg.notes.clear();
            sg.mouseX = x, sg.mouseY = y;
            for (int b : {0, 1, 0}) sg.mouseButtons = b, sg.now += 16, sh.frame();
        };
        click(0.3f);
        check("ui: a press on the right half of a same_line row is the right widget's alone", sg.noted("hit right") && !sg.noted("hit left"));
        click(0.1f);
        check("ui: and one on the left half the left one's", sg.noted("hit left") && !sg.noted("hit right"));
        check("ui: a third same_line widget is not on the second one", !sg.noted("hit third"));
        click(0.1f, 0.08f);
        check("ui: it has a row of its own", sg.noted("hit third") && !sg.noted("hit left") && !sg.noted("hit right"));
    }

    // ---- A window drawn again after some frames without it: a button that went down meanwhile is not a click on it
    CreateDirectoryW((g_root + L"\\reopen").c_str(), nullptr);
    put(L"reopen\\win\\main.lua", R"(
local n = 0
vh.on_frame(function()
  n = n + 1
  if n % 10 >= 4 and n % 10 <= 6 then return end
  vh.ui.window("T", 0, 0, 0.4, function() if vh.ui.button("Go") then vh.notify("hit") end end)
end)
)");
    {
        FakeGame sg;
        sg.hasPad = true;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\reopen");
        sg.mouseX = 0.1f, sg.mouseY = 0.048f, sg.mouseButtons = 0;
        auto frames = [&](int n) { for (int i = 0; i < n; i++) sg.now += 16, sh.frame(); };
        auto hits = [&] { return std::count(sg.notes.begin(), sg.notes.end(), std::string("hit")); };
        frames(4), sg.mouseButtons = 1, frames(5);  // shown, away, down while away, shown again and still down
        check("ui: a mouse button held when a window opens again is not a click", hits() == 0, std::to_string(hits()));
        sg.mouseButtons = 0, frames(1), sg.mouseButtons = 1, frames(1), sg.mouseButtons = 0;
        check("ui: let go and pressed again it is one", hits() == 1, std::to_string(hits()));
        frames(3), sg.padState.buttons = 0x1000, frames(5);
        check("ui: nor is a pad's A held since before", hits() == 1, std::to_string(hits()));
        sg.padState.buttons = 0, frames(1), sg.padState.buttons = 0x1000, frames(1);
        check("ui: A let go and pressed again is one", hits() == 2, std::to_string(hits()));
        sg.padState.buttons = 0, frames(5);
        sh.key(VK_RETURN, true, true), frames(1), sh.key(VK_RETURN, false, true);  // the menu's Enter opens it in that frame
        check("ui: the Enter that opens a window is no press in it", hits() == 2, std::to_string(hits()));
        frames(1), sh.key(VK_RETURN, true, false), frames(1), sh.key(VK_RETURN, false, false);
        check("ui: the next Enter is one", hits() == 3, std::to_string(hits()));
    }

    // ---- A press that moves the focus to another window is no press in that one: keys, pad, and a click with a key
    CreateDirectoryW((g_root + L"\\uifocus").c_str(), nullptr);
    put(L"uifocus\\win\\main.lua", R"(
local one = true
vh.on_frame(function()
  if one then
    one = vh.ui.window("One", 0, 0, 0.3, function()
      if vh.ui.button("Go") then vh.notify("one") vh.ui.focus("Two") end
    end)
  end
  if not vh.ui.window("Two", 0.5, 0, 0.3, function() if vh.ui.button("Act") then vh.notify("two") end end) then
    vh.notify("two closed")
  end
end)
)");
    for (const char* by : {"Enter", "A"}) {
        FakeGame sg;
        sg.hasPad = true;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\uifocus");
        auto frames = [&](int n) { for (int i = 0; i < n; i++) sg.now += 16, sh.frame(); };
        auto hits = [&](const char* s) { return std::count(sg.notes.begin(), sg.notes.end(), std::string(s)); };
        const bool pad = *by == 'A';
        auto press = [&](int vk, int button) {
            if (pad) sg.padState.buttons = button;
            else sh.key(vk, true, false);
            frames(1);
            if (pad) sg.padState.buttons = 0;
            else sh.key(vk, false, false);
        };
        auto said = [&] { return std::to_string(hits("one")) + " " + std::to_string(hits("two")) + " " + std::to_string(hits("two closed")); };
        sg.mouseX = 0.9f, sg.mouseY = 0.9f, sg.mouseButtons = 0;
        frames(3), press(VK_RETURN, 0x1000);
        check((std::string("ui: the press that moves the focus is no press in the window that gets it, by ") + by).c_str(), hits("one") == 1 && hits("two") == 0, said());
        frames(1), press(VK_RETURN, 0x1000);
        check((std::string("ui: the next one is, by ") + by).c_str(), hits("one") == 1 && hits("two") == 1, said());
        // A click on One's title takes the keys back. The same press then closes One, and only One
        sg.mouseX = 0.1f, sg.mouseY = 0.01f, sg.mouseButtons = 1;
        press(VK_RETURN, 0x1000);
        check((std::string("ui: a click that takes the focus doesn't bring the key of that frame along, by ") + by).c_str(), hits("one") == 1 && hits("two") == 1, said());
        sg.mouseButtons = 0, frames(2), press(VK_ESCAPE, 0x2000);
        check((std::string("ui: closing a window doesn't close the one that gets the focus, by ") + by).c_str(), hits("two closed") == 0, said());
        frames(2), press(VK_ESCAPE, 0x2000);
        check((std::string("ui: the next one closes it, by ") + by).c_str(), hits("two closed") == 1, said());
    }

    // ---- A slider held when its window went away doesn't follow the mouse when a click opens the window again
    CreateDirectoryW((g_root + L"\\uislide").c_str(), nullptr);
    put(L"uislide\\win\\main.lua", R"(
local n, v = 0, 0
vh.on_frame(function()
  n = n + 1
  if n >= 6 and n <= 9 then return end
  vh.ui.window("T", 0, 0, 0.4, function() v = vh.ui.slider("S", v, 0, 100, 1) end)
  vh.notify("v" .. math.floor(v))
end)
)");
    {
        FakeGame sg;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\uislide");
        auto frames = [&](int n) { for (int i = 0; i < n; i++) sg.now += 16, sh.frame(); };
        auto last = [&] { return sg.notes.empty() ? std::string() : sg.notes.back(); };
        sg.mouseX = 0.2f, sg.mouseY = 0.048f, sg.mouseButtons = 0;
        frames(3), sg.mouseButtons = 1, frames(2);  // frames 4 and 5: held on the slider
        const std::string held = last();
        check("ui: a press on a slider moves it", !held.empty() && held != "v0", held);
        frames(1), sg.mouseButtons = 0, frames(2), sg.mouseX = 0.35f, sg.mouseButtons = 1, frames(4);  // 10: open again
        check("ui: a slider doesn't jump to the mouse when a click opens its window", last() == held, held + " then " + last());
        sg.mouseButtons = 0, frames(1), sg.mouseButtons = 1, frames(1);
        check("ui: the next press moves it", last() != held, last());
    }

    // ---- Two windows over each other: the mouse is only for the one drawn last there
    CreateDirectoryW((g_root + L"\\uiover").c_str(), nullptr);
    put(L"uiover\\win\\main.lua", R"(
local n = 0
vh.on_frame(function()
  n = n + 1
  vh.ui.window("Under", 0, 0, 0.4, function() if vh.ui.button("U") then vh.notify("under") end end)
  if vh.key_down("F5") then return end
  vh.ui.window("Over", 0.2, 0, 0.4, function() if vh.ui.button("O") then vh.notify("over") end end)
end)
)");
    {
        FakeGame sg;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\uiover");
        auto frames = [&](int n) { for (int i = 0; i < n; i++) sg.now += 16, sh.frame(); };
        std::string got;
        auto click = [&](float x) {
            sg.notes.clear();
            sg.mouseX = x, sg.mouseY = 0.048f;
            for (int b : {0, 1, 0}) sg.mouseButtons = b, frames(1);
            got = std::string(sg.noted("under") ? "under " : "") + (sg.noted("over") ? "over" : "");
            return got;
        };
        sg.mouseX = 0.9f, sg.mouseY = 0.9f, sg.mouseButtons = 0;
        frames(3);
        check("ui: a click where two windows overlap is the top one's alone", click(0.3f) == "over", got);
        sg.notes.clear(), sh.key(VK_RETURN, true, false), frames(1), sh.key(VK_RETURN, false, false);
        check("ui: and it gets the keys", sg.noted("over") && !sg.noted("under"));
        check("ui: beside it the window under it takes the click", click(0.1f) == "under ", got);
        sh.key(VK_F5, true, false), frames(1);  // Over is gone
        check("ui: a closed window leaves no dead spot", click(0.3f) == "under ", got);
        sh.key(VK_F5, false, false), frames(2);
        // Both title bars are under the mouse: the drag takes the top one along and leaves the other
        sg.mouseX = 0.3f, sg.mouseY = 0.01f, sg.mouseButtons = 1, frames(1);
        sg.mouseX = 0.7f, frames(1), sg.mouseButtons = 0, frames(1);
        check("ui: a drag on two title bars moves the top window alone", click(0.3f) == "under ", got);
        check("ui: and it takes clicks where it is now", click(0.7f) == "over", got);
    }

    // ---- The same with the top window drawn by a function added later, after the one under it was drawn
    CreateDirectoryW((g_root + L"\\uilater").c_str(), nullptr);
    put(L"uilater\\win\\main.lua", R"(
vh.on_frame(function()
  vh.ui.window("Under", 0, 0, 0.4, function() if vh.ui.button("U") then vh.notify("under") end end)
end)
vh.hotkey("F6", function()
  vh.on_frame(function()
    vh.ui.window("Over", 0.2, 0, 0.4, function() if vh.ui.button("O") then vh.notify("over") end end)
  end)
end)
)");
    {
        FakeGame sg;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\uilater");
        auto frames = [&](int n) { for (int i = 0; i < n; i++) sg.now += 16, sh.frame(); };
        sg.mouseX = 0.3f, sg.mouseY = 0.048f, sg.mouseButtons = 0;
        frames(3);
        check("ui: the hotkey adds the later window", sh.hotkey(VK_F6));
        frames(3);
        sg.mouseButtons = 1, frames(1), sg.mouseButtons = 0, frames(1);
        check("ui: a window from a function added later takes the click over the one under it", sg.noted("over") && !sg.noted("under"),
              std::string(sg.noted("under") ? "under " : "") + (sg.noted("over") ? "over" : ""));
    }

    // ---- A slider held when a key switched its tab away doesn't follow the click that brings the tab back
    CreateDirectoryW((g_root + L"\\uitab").c_str(), nullptr);
    put(L"uitab\\win\\main.lua", R"(
local tab, v = 1, 0
vh.hotkey("F6", function() tab = 2 end)
vh.on_frame(function()
  vh.ui.window("T", 0, 0, 0.4, function()
    if vh.ui.button("First tab") then tab = 1 end
    if tab == 1 then v = vh.ui.slider("S", v, 0, 100, 1) end
  end)
  vh.notify("tab" .. tab .. " v" .. math.floor(v))
end)
)");
    {
        FakeGame sg;
        lh::Host sh(sg);
        sh.loadAll(g_root + L"\\uitab");
        auto frames = [&](int n) { for (int i = 0; i < n; i++) sg.now += 16, sh.frame(); };
        auto last = [&] { return sg.notes.empty() ? std::string() : sg.notes.back(); };
        sg.mouseX = 0.25f, sg.mouseY = 0.08f, sg.mouseButtons = 0;
        frames(3), sg.mouseButtons = 1, frames(2);
        const std::string held = last();
        sh.hotkey(VK_F6), frames(2);
        const std::string away = last();
        sg.mouseButtons = 0, frames(2);
        sg.mouseX = 0.35f, sg.mouseY = 0.048f, sg.mouseButtons = 1, frames(2);
        check("ui: a slider doesn't jump to the click that brings its tab back", held != "tab1 v0" && away.rfind("tab2", 0) == 0 && last() == held,
              held + ", " + away + ", " + last());
    }

    // ---- vh.settings and vh.ui come from menu/vh.lua, built into the host
    std::wstring setDir = g_root + L"\\settings";
    CreateDirectoryW(setDir.c_str(), nullptr);
    put(L"settings\\cfg\\main.lua", R"(
local s = vh.settings({
  {key = "on", label = "On", default = true},
  {key = "level", label = "Level", default = 2, min = 1, max = 3, step = 1},
  {key = "mode", label = "Mode", default = "b", options = {"a", "b"}},
}, function(k, v) vh.notify("changed " .. k .. " " .. tostring(v)) end)
vh.page("Main"):action("Show", function() vh.notify(string.format("values %s %d %s", tostring(s.on), s.level, s.mode)) end)
local ok, why = pcall(vh.settings, {{key = "x", label = "X", default = {}}})
vh.notify("bad " .. tostring(not ok))
vh.notify("ui " .. type(vh.ui.window))
)");
    {
        FakeGame sg;
        lh::Host sh(sg);
        sh.loadAll(setDir);
        lh::Mod* cm = sh.find("cfg");
        const bool page = cm && cm->pages.size() == 2 && cm->pages[0].settings && cm->pages[0].title == "cfg settings" &&
                          cm->pages[0].items.size() == 3 && !cm->pages[1].settings;
        check("settings: vh.settings makes a settings page of three items, a bad default is an error, vh.ui is there",
              page && sg.noted("bad true") && sg.noted("ui function"),
              cm ? std::to_string(cm->pages.size()) + " pages, first " + (cm->pages.empty() ? "" : cm->pages[0].title) + ", " +
                       std::to_string(cm->pages.empty() ? 0 : cm->pages[0].items.size()) + " items; " + cm->error
                 : "no mod");
        *cm->pages[0].items[0].on = false;    // the menu turns the toggle off, then tells the mod
        sh.select(sh.generation(), 0, 0, 0);
        *cm->pages[0].items[2].value = 0;     // the menu moves the choice to "a", then tells the mod
        sh.select(sh.generation(), 0, 0, 2);
        sh.select(sh.generation(), 0, 1, 0);  // Main page: Show
        auto readText = [](const std::wstring& path) {
            std::string t;
            if (FILE* f = _wfopen(path.c_str(), L"rb")) {
                char b[4096];
                size_t n;
                while ((n = fread(b, 1, sizeof(b), f)) > 0) t.append(b, n);
                fclose(f);
            }
            return t;
        };
        check("settings: a change is told, kept in the values and saved in store.json",
              sg.noted("changed on false") && sg.noted("values false 2 a") && readText(setDir + L"\\cfg\\store.json").find("\"mode\":\"a\"") != std::string::npos,
              readText(setDir + L"\\cfg\\store.json"));
    }

    // ---- vh.ui.text_input and ViceMenu's name page: the keys typed there are not the window's. Naming stands in for
    // the menu's side of it (menuFrame): it shows the page a frame after the ask and tells the host each frame.
    {
        const std::wstring askDir = g_root + L"\\asking";
        CreateDirectoryW(askDir.c_str(), nullptr);
        const char* window = R"(
local open, name, on = true, "Jason", false
vh.on_frame(function()
  if not open then return end
  local shown = vh.ui.window(vh.mod.name, 0.3, 0.2, 0.3, function()
    local v = vh.ui.text_input("Name", name)
    if v ~= name then name = v vh.notify("got " .. v) end
    local o = vh.ui.checkbox("On", on)
    if o ~= on then on = o vh.notify("on " .. tostring(o)) end
  end)
  if not shown then open = false vh.notify("closed") end
end)
)";
        put(L"asking\\form\\main.lua", window);
        FakeGame ag;
        ag.hasPad = true;
        lh::Host ah(ag);
        ah.loadAll(askDir);
        bool page = false;
        int asks = 0;
        auto frame = [&] {
            std::string t, s;
            if (page && !ah.askWaiting()) page = false;
            if (ah.takeAsk(&t, &s)) page = true, asks++;
            ah.askShown(page);
            ah.frame();
        };
        auto down = [&](int vk) { ah.key(vk, true, page); };
        auto tap = [&](int vk) { down(vk), frame(), ah.key(vk, false, page), frame(); };
        auto save = [&](const char* text) { down(VK_RETURN), page = false, ah.answer(text), frame(), ah.key(VK_RETURN, false, false), frame(); };
        auto count = [&](const std::string& what) { return std::count(ag.notes.begin(), ag.notes.end(), what); };
        frame();
        tap(VK_RETURN);
        check("text_input: Enter on the row opens the name page", page && asks == 1, std::to_string(asks));
        tap(VK_DOWN), tap(VK_RETURN), tap(VK_UP);
        check("text_input: arrows and Enter on the name page do nothing in the window", asks == 1 && !count("on true"), std::to_string(asks));
        tap(VK_BACK), tap(VK_ESCAPE);
        check("text_input: Backspace and Escape on the name page leave the window open", !count("closed"));
        save("Lucia");
        for (int i = 0; i < 5; i++) frame();
        check("text_input: Enter on Save gives the text once and the page stays closed",
              !page && asks == 1 && count("got Lucia") == 1, std::to_string(asks) + " asks, got " + std::to_string(count("got Lucia")));
        tap(VK_DOWN), tap(VK_RETURN);
        check("text_input: the window hears keys again after it", count("on true") == 1 && asks == 1);
        tap(VK_UP);
        // The pad: A opens it, A saves
        auto button = [&](unsigned b) { ag.padState.buttons = b; };
        button(0x1000), frame(), frame();
        check("text_input: A opens the page, and still held it does nothing more", page && asks == 2, std::to_string(asks));
        button(0), frame(), button(0x1000), page = false, ah.answer("Raul"), frame(), frame(), button(0), frame(), frame();
        check("text_input: A on Save doesn't ask again", !page && asks == 2 && count("got Raul") == 1, std::to_string(asks));
        // Backing out
        tap(VK_RETURN);
        const bool opened = page;
        down(VK_BACK), page = false, ah.askClosed(), frame(), ah.key(VK_BACK, false, false), frame();
        check("text_input: backing out of the page leaves the window open", opened && asks == 3 && !count("closed"));
        tap(VK_DOWN), tap(VK_RETURN);
        check("text_input: and it hears keys after that too", count("on false") == 1);
        tap(VK_UP);
        // The mod reloads while its page is open: no stale function runs, and the new window hears keys
        tap(VK_RETURN);
        const bool openAgain = page;
        check("text_input: a reload with the page open drops the ask", openAgain && ah.askWaiting() && ah.reloadMod(0) && !ah.askWaiting());
        ah.answer("stale");
        frame(), frame();
        tap(VK_DOWN), tap(VK_RETURN);
        check("text_input: the page closes and the reloaded window hears keys", !page && !count("got stale") && count("on true") == 2);
        tap(VK_UP);
        // An ask made while it reloads has its answer too
        put(L"asking\\form\\main.lua", "vh.ask_text('At load', '', function(t) vh.notify('load ' .. t) end)");
        const bool re = ah.reloadMod(0);
        frame();
        const bool atLoad = page;
        save("yes");
        check("ask_text: called while the mod reloads, it is answered", re && atLoad && count("load yes") == 1);
        // Switched off (an error) while its page is open; a second mod's window is not held up by it
        put(L"asking\\form\\main.lua", "vh.ask_text('Bad', '', function() end) local n = 0 vh.on_frame(function() n = n + 1 if n == 3 then error('off') end end)");
        put(L"asking\\second\\main.lua", window);
        ah.loadAll(askDir);
        frame();
        const bool bad = page;
        tap(VK_DOWN), tap(VK_RETURN);
        check("ask_text: a mod switched off with its page open loses the page", bad && !ah.find("form")->on && !page);
        const int before = asks;
        frame();
        tap(VK_RETURN);  // the Down above was the page's, so the first row still has the highlight
        check("ask_text: another mod's window hears keys then", page && asks == before + 1, std::to_string(asks - before));
        // An ask nobody shows (ViceLua drops it) holds nothing up
        put(L"asking\\form\\main.lua", window);
        DeleteFileW((askDir + L"\\second\\main.lua").c_str());
        ah.loadAll(askDir);
        page = false, ah.askClosed(), ah.askShown(false), ah.frame(), ah.askShown(false), ah.frame();
        ah.key(VK_RETURN, true, false), ah.askShown(false), ah.frame(), ah.key(VK_RETURN, false, false);
        std::string t, s;
        const bool asked = ah.takeAsk(&t, &s);
        ah.cancelAsk();
        const auto on = count("on true");
        for (int vk : {VK_DOWN, VK_RETURN}) ah.key(vk, true, false), ah.askShown(false), ah.frame(), ah.key(vk, false, false), ah.askShown(false), ah.frame();
        check("ask_text: an ask that is never shown holds no keys back", asked && count("on true") == on + 1);
        // Two mods saved together: the first asks while it loads and then fails, the second asks for nothing
        put(L"asking\\second\\main.lua", "vh.notify('second 1')");
        ah.loadAll(askDir);
        frame();
        put(L"asking\\form\\main.lua", "vh.ask_text('Late', '', function(t) vh.notify('late ' .. t) end) error('bad')");
        put(L"asking\\second\\main.lua", "vh.notify('second 2')");
        const int had = asks;
        const bool failed = !ah.reloadMod(0), fine = ah.reloadMod(1);
        const bool waits = ah.askWaiting();
        frame();
        ah.answer("x");
        frame();
        check("ask_text: an edit that asks and then fails leaves no page behind",
              failed && fine && count("second 2") == 1 && !waits && !page && asks == had && !count("late x"),
              std::to_string(asks - had) + " asks");
        // Two mods ask: the first keeps its page and gets its answer, the second is refused with the reason and can ask after
        auto asker = [](const char* who, const char* more) {
            const std::string w = who;
            return "local function ask() local ok, why = vh.ask_text('" + w + "', '', function(t) vh.notify('" + w + " got ' .. t) end) vh.notify('" + w +
                   " ' .. tostring(ok) .. ' ' .. tostring(why)) end\nvh.on('" + w + "', ask)\n" + more;
        };
        const char* no = "b false another mod's name page is open";
        put(L"asking\\form\\main.lua", asker("a", "").c_str());
        put(L"asking\\second\\main.lua", asker("b", "").c_str());
        page = false, ah.askClosed(), ah.loadAll(askDir), frame();
        ah.event("a", ""), ah.event("b", ""), frame();  // both in one frame, before the page is there
        check("ask_text: a second mod that asks in the same frame is refused with the reason", count("a true nil") == 1 && count(no) == 1);
        frame();
        const int one = asks;
        ah.event("b", ""), frame(), frame();
        check("ask_text: a second mod's ask leaves the open page alone", page && asks == one && count(no) == 2, std::to_string(asks - one));
        page = false, ah.answer("first"), frame();
        check("ask_text: the first mod gets its answer", count("a got first") == 1 && !count("b got first"));
        ah.event("b", ""), frame(), frame();
        const bool turn = page && count("b true nil") == 1;
        page = false, ah.answer("next"), frame();
        check("ask_text: the second mod can ask after that", turn && count("b got next") == 1);
        // A mod replaces its own ask, as before
        ah.event("a", ""), ah.event("a", ""), frame(), frame();
        page = false, ah.answer("own"), frame();
        check("ask_text: a mod can ask again over its own page", count("a true nil") == 3 && count("a got own") == 1);
        // The second mod asks while it reloads and the first one's page is open
        ah.event("a", ""), frame(), frame();
        put(L"asking\\second\\main.lua", asker("b", "ask()").c_str());
        const bool open = page && ah.reloadMod(1);
        frame();
        page = false, ah.answer("kept"), frame();
        check("ask_text: a mod that asks while it reloads is refused too", open && count(no) == 3 && count("a got kept") == 1);
        // Another window over the page has the keys: the page is still there and still the first mod's
        ah.event("a", ""), frame(), frame();
        ah.askShown(false, true), ah.event("b", ""), ah.frame();
        check("ask_text: a page under another window is still the first mod's", count(no) == 4 && ah.askWaiting());
        // The player closed the menu over the page: nobody sees it, so it doesn't keep the others out
        ah.askShown(false, false), ah.event("b", ""), ah.frame();
        std::string t2, s2;
        check("ask_text: a page that is gone gives way to another mod's", count("b true nil") == 2 && ah.takeAsk(&t2, &s2) && t2 == "b", t2);
        page = false, ah.askClosed();
        // A text row used in the frame where another mod asks: the player reads why no page came for it
        put(L"asking\\second\\main.lua", window);
        ah.loadAll(askDir), frame(), frame();
        ah.event("a", ""), tap(VK_RETURN);
        check("text_input: a refused ask tells the player why", page && count("another mod's name page is open") == 1);
        page = false, ah.askClosed();
    }

    std::wstring stepDir = g_root + L"\\steps";
    CreateDirectoryW(stepDir.c_str(), nullptr);
    put(L"steps\\cfg\\main.lua", R"(
vh.settings({
  {key = "four", label = "Four", default = 10, min = 0, max = 10, step = 4},
  {key = "tenth", label = "Tenth", default = 0.1, min = 0, max = 0.3, step = 0.1},
  {key = "plain", label = "Plain", default = 5, min = 0, max = 10},
  {key = "text", label = "Text", default = 2, min = 0, max = 5, step = "2"},
  {key = "many", label = "Many", default = 49, min = 0, max = 50000, step = 1},
  {key = "even", label = "Even", default = 0, min = 0, max = 169, step = 0.0169},
}, function(k, v) vh.notify(k .. " in range " .. tostring(v <= (k == "tenth" and 0.3 or 10))) end)
for _, step in ipairs({0, -1, "x", "0"}) do
  local ok, why = pcall(vh.settings, {{key = "x", label = "X", default = 1, min = 0, max = 2, step = step}})
  vh.notify("step " .. step .. " " .. tostring(ok) .. " " .. tostring(why))
end
local function odd(what, min, max, step)
  local ok, why = pcall(vh.settings, {{key = what, label = "X", default = 1, min = min, max = max, step = step}})
  vh.notify("odd " .. what .. " " .. tostring(ok) .. " " .. tostring(why))
end
odd("huge", 0, 2, math.huge)
odd("nan", 0, 2, 0 / 0)
odd("tiny", 0, 2, 1e-3)
odd("endless", 0, math.huge, 1)
odd("whole", math.mininteger, math.maxinteger, 1)
odd("small", 0, 2, 1e-4)
odd("fine", 0, 10000, 1)
odd("none", 0, 1e300, 1e-300)
odd("almost", 0, 1e-320, 1)
)");
    {
        FakeGame sg;
        lh::Host sh(sg);
        sh.loadAll(stepDir);
        lh::Mod* cm = sh.find("cfg");
        auto shown = [&](int item) {
            std::string s;
            if (!cm || cm->pages.empty() || cm->pages[0].items.size() != 6) return s;
            for (auto& o : cm->pages[0].items[item].options) s += o + " ";
            return s + "at " + std::to_string(*cm->pages[0].items[item].value);
        };
        check("settings: the steps stop at max, and a value between two steps shows the nearest one", shown(0) == "0 4 8 at 2", shown(0));
        check("settings: steps of a tenth and steps left out still reach max",
              shown(1) == "0.00 0.10 0.20 0.30 at 1" && shown(2) == "0.00 1.00 2.00 3.00 4.00 5.00 6.00 7.00 8.00 9.00 10.00 at 5",
              shown(1) + " / " + shown(2));
        *cm->pages[0].items[1].value = 3;  // the last step of the tenths
        sh.select(sh.generation(), 0, 0, 1);
        check("settings: the last step is not over max", sg.noted("tenth in range true"), sg.notes.back());
        check("settings: a step of 0 or less, or not a number, is an error",
              sg.noted("step 0 false") && sg.noted("step -1 false") && sg.noted("step x false") && sg.noted("the step is a number over 0"),
              cm->error);
        check("settings: an endless step is an error",
              sg.noted("odd huge false") && sg.noted("odd nan false") && sg.noted("odd endless false") && sg.noted("odd whole false") &&
                  sg.noted("odd tiny true") && sg.noted("odd none false") && sg.noted("odd small true") && sg.noted("odd fine true") && sg.noted("odd almost true"),
              cm->error);
        check("settings: over 10000 steps the page shows every fifth one", shown(4).rfind("0 5 10 15 ", 0) == 0 &&
              shown(4).find(" 49995 50000 at 10") != std::string::npos, shown(4).substr(0, 40));
        check("settings: 10000 steps that round to a hair more are all on the page", shown(5).rfind("0.00 0.02 0.03 0.05 ", 0) == 0,
              shown(5).substr(0, 40));
        check("settings: a step can be a string that is a number over 0", shown(3) == "0 2 4 at 1" && sg.noted("step 0 false"), shown(3));
    }

    // ---- what L2 added
    {
        struct L2Game : FakeGame {
            std::map<int, Vector3> sounds;  // id -> place (x 0: a plain one)
            std::vector<std::string> did;
            int soundPlay(const std::wstring&, float, bool, const Vector3* pos, float, std::string*) override {
                const int id = static_cast<int>(sounds.size()) + 1;
                return sounds[id] = pos ? *pos : Vector3{}, id;
            }
            int soundPlaying(int id) override { return sounds.count(id) ? 1 : -1; }
            bool soundMove(int id, Vector3 at) override { return sounds.count(id) && sounds[id].x != 0 && (sounds[id] = at, true); }
            int padKind() override { return 2; }
            int font(const std::string& what, int weight, bool italic) override {
                return did.push_back("font " + what.substr(what.find_last_of('\\') + 1) + " " + std::to_string(weight) + " " +
                                     (italic ? "i" : "-")), what == "No Such Font" ? -1 : 64;
            }
            int pixels(int tex, const uint32_t* px, int w, int h) override {
                char b[96];
                snprintf(b, sizeof(b), "pixels %d %dx%d %08X", tex, w, h, px[0]);
                return did.push_back(b), tex < 0 ? 77 : tex;
            }
            bool screen(int* w, int* h) override { return *w = 1280, *h = 720, true; }
            void mask(const uint8_t* a, int w, int h) override {
                if (!a) return did.push_back("unmask");
                int on = 0;
                for (int i = 0; i < w * h; i++) on += a[i] == 255;
                did.push_back("mask " + std::to_string(w) + " " + std::to_string(on));
            }
            std::vector<Mission> missions() override { return {{0x8584206E, "Gone Fishing", "int_chase", "Story", 1, 2, true}}; }
            std::map<uint32_t, std::string> labels{{0x1234u, "Settings"}};
            std::map<uint32_t, std::string> set;
            bool labelSet(uint32_t id, const std::string& text) override { return set[id] = text, true; }
            void labelClear(uint32_t id) override { set.erase(id); }
            bool labelGet(uint32_t id, std::string* out) override {
                auto it = set.count(id) ? set.find(id) : labels.find(id);
                return it != labels.end() && (*out = it->second, true);
            }
            bool memRead(uint64_t at, void* out, size_t n) override {
                static const char text[] = "hello\0rest";
                if (at < 0x2000 || at >= 0x2000 + sizeof(text)) return false;
                memset(out, 'x', n);
                memcpy(out, text + (at - 0x2000), std::min(n, sizeof(text) - static_cast<size_t>(at - 0x2000)));
                return true;
            }
        };
        CreateDirectoryW((g_root + L"\\l2").c_str(), nullptr);
        put(L"l2\\a\\main.lua", R"(
local n = vh.notify
vh.exports.hello = function() return 1 end
vh.on_unload(function(why) vh.notify("unload first " .. why) end)
vh.on_unload(function(why) vh.notify("unload last " .. why) end)
n("platform " .. vh.platform())
local s = vh.stats()
n(string.format("stats %d %d %s", s.mods, s.running, tostring(s.memory > 0 and s.memory_cap > 0)))
n("joaat " .. tostring(vh.joaat("ABC", true) ~= vh.joaat("ABC")) .. " " .. tostring(vh.joaat("abc", true) == vh.joaat("ABC")))
n("native_id " .. tostring(vh.native_id("PLAYER::PLAYER_PED_ID") ~= nil) .. " " .. tostring(vh.native_id("NO::SUCH")))
n("mem_string " .. tostring(vh.mem_string(0x2000)) .. " " .. tostring(vh.mem_string(0x10)))
local t1 = vh.after(1000, function() end)
vh.every(500, function() end)
n("cancel_all " .. vh.cancel_all() .. " " .. tostring(vh.cancel(t1)))
vh.store.set("b", 1) vh.store.set("a", 2)
local k = vh.store.keys()
vh.store.clear()
n("store " .. table.concat(k, ",") .. " " .. tostring(vh.store.get("a")) .. " " .. #vh.store.keys())
local plain, at = vh.audio.play("x.wav"), vh.audio.play_at("x.wav", {x = 5, y = 0, z = 0})
n("audio " .. tostring(vh.audio.playing(at)) .. " " .. tostring(vh.audio.move(at, {x = 9, y = 1, z = 2})) .. " " ..
  tostring(vh.audio.move(plain, {x = 1, y = 1, z = 1})) .. " " .. tostring(vh.audio.playing(99)))
n("pad " .. tostring(vh.pad() and vh.pad().kind))
n("font " .. tostring(vh.font("Arial Black", 700, true)) .. " " .. tostring(vh.font("No Such Font")) .. " " ..
  tostring(pcall(vh.font, "..\\x.ttf")) .. " " .. tostring(pcall(vh.font, "x", 1000)))
vh.draw.text("hi", 0.1, 0.1, 0.03, 0xFFFFFFFF, 0, 64)
n("font arg " .. tostring(pcall(vh.draw.text, "hi", 0.1, 0.1, 0.03, 0xFFFFFFFF, 0, 10)))
local tex = vh.pixels(string.rep("\255\0\0\255", 4), 2, 2)
n("pixels " .. tostring(tex) .. " " .. tostring(vh.pixels(string.rep("\0", 4), 1, 1, tex)) .. " " ..
  tostring(pcall(vh.pixels, "abc", 2, 2)))
local w, h = vh.screen()
n("screen " .. w .. " " .. h)
vh.draw.clip(0, 0, 0.5, 0.5)
vh.draw.clip()
vh.draw.clip(0/0, 0/0, 0/0, 0/0)  -- not a number: nothing shown, and no crash
vh.draw.clip()
local m = vh.missions()[1]
n(string.format("missions %d %s %s %d %s", #vh.missions(), m.title, m.id, m.order, tostring(m.self_start)))
vh.anim.request("dict@a")
n("anim " .. tostring(vh.anim.loaded("dict@a")) .. " " .. tostring((vh.anim.play(vh.native("PLAYER::PLAYER_PED_ID"), "dict@a", "clip", {loop = true}))) ..
  " " .. tostring(vh.anim.playing(vh.native("PLAYER::PLAYER_PED_ID"), "dict@a", "clip")))
n("imports " .. table.concat(vh.imports().a or {}, ","))
n("label " .. tostring(vh.text_label(0x1234, "Mine")) .. " " .. tostring(vh.text_label_get(0x1234)) .. " " ..
  tostring(vh.text_label("PM_SETTINGS", "Two")) .. " " .. tostring(vh.text_label_get(0x999)) .. " " ..
  tostring(pcall(vh.text_label, 1, string.rep("x", 512))))
vh.text_label_clear(0x1234)
n("label cleared " .. tostring(vh.text_label_get(0x1234)))
)");
        L2Game lg;
        lg.hasPad = true;
        lh::Host lh2(lg);
        lh2.loadAll(g_root + L"\\l2");
        const uint32_t dict = 0;
        (void)dict;
        check("l2: vh.platform, vh.stats, vh.joaat(text, true), vh.native_id",
              lg.noted("platform windows") && lg.noted("stats 1 1 true") && lg.noted("joaat true true") &&
                  lg.noted("native_id true nil"), lg.notes.empty() ? "" : lg.notes.back());
        check("l2: vh.mem_string stops at the 0 byte; nil where it can't read",
              lg.noted("mem_string hello nil"));
        check("l2: vh.cancel_all stops every timer", lg.noted("cancel_all 2 false"));
        check("l2: vh.store.keys (sorted) and vh.store.clear", lg.noted("store a,b nil 0"));
        check("l2: vh.audio.playing, and vh.audio.move moves a sound at a place only",
              lg.noted("audio true true false false") && lg.sounds[2].x == 9);
        check("l2: vh.pad().kind", lg.noted("pad playstation"));
        check("l2: vh.font by family or file, nil when there is none, its number in vh.draw.text",
              lg.noted("font 64 nil false false") && lg.noted("font arg false") && lg.drew("text hi 0.10 0.10 0.03 FFFFFFFF 0 64"));
        check("l2: vh.pixels makes a picture, gives it new pixels, and checks the size",
              lg.noted("pixels 77 77 false") && lg.did.size() > 3);
        bool masked = false;
        for (auto& d : lg.did) masked |= d == "mask 512 65536";  // a quarter of the 512 x 512 grid
        check("l2: vh.screen, and vh.draw.clip masks a box then ends", lg.noted("screen 1280 720") && masked &&
              std::find(lg.did.begin(), lg.did.end(), "unmask") != lg.did.end());
        check("l2: vh.missions", lg.noted("missions 1 Gone Fishing int_chase 2 true"));
        check("l2: vh.imports names each mod's exports", lg.noted("imports hello"));
        check("w2: vh.text_label sets, reads back and clears a label; a text of 512 bytes is an error",
              lg.noted("label true Mine true nil false") && lg.noted("label cleared Settings"));
        lg.results[0xFF64BF35D8009017ull] = {1};  // HAS_ANIM_DICT_LOADED
        lg.results[0x593B6EB7211B62A3ull] = {1};  // IS_ENTITY_PLAYING_ANIM
        check("w2: a mod's labels stay until it closes", lg.set.size() == 1);
        lh2.loadAll(g_root + L"\\l2");  // "reload": on_unload newest first, then the mod again
        check("l2: vh.on_unload runs newest first on a reload", [&] {
            size_t a = lg.notes.size(), b = a;
            for (size_t i = 0; i < lg.notes.size(); i++) {
                if (lg.notes[i] == "unload last reload" && a == lg.notes.size()) a = i;
                if (lg.notes[i] == "unload first reload") b = i;
            }
            return a < b && b < lg.notes.size();
        }());
        bool played = false;
        for (auto& c : lg.calls) played |= c.first == 0xB818030E885E113Aull;  // PLAY_ENTITY_SCRIPTED_ANIM
        check("l2: vh.anim asks for the dictionary, plays the clip once it has loaded, and sees it playing",
              lg.noted("anim false false false") && lg.noted("anim true true true") && played);
    }

    // A reload from an edit: the old version's vh.on_unload runs before the new main.lua; an edit that doesn't compile
    // touches nothing
    {
        FakeGame og;
        CreateDirectoryW((g_root + L"\\order").c_str(), nullptr);
        put(L"order\\b\\main.lua", "vh.on_unload(function(why) vh.notify('b unload ' .. why) end)\nvh.notify('b load 1')\n");
        lh::Host oh(og);
        oh.loadAll(g_root + L"\\order");
        Sleep(20);
        put(L"order\\b\\main.lua", "vh.on_unload(function(why) vh.notify('b unload ' .. why) end)\nvh.notify('b load 2')\n");
        og.now += 600, oh.frame();
        auto at = [&](const char* s) {
            for (size_t i = 0; i < og.notes.size(); i++)
                if (og.notes[i] == s) return static_cast<int>(i);
            return -1;
        };
        check("reload: the old version's vh.on_unload runs before the new main.lua",
              at("b unload reload") >= 0 && at("b load 2") > at("b unload reload"));
        Sleep(20);
        put(L"order\\b\\main.lua", "vh.notify('b load 3'\n");
        const size_t notes = og.notes.size();
        og.now += 600, oh.frame();
        bool unloadedAgain = false;
        for (size_t i = notes; i < og.notes.size(); i++) unloadedAgain |= og.notes[i] == "b unload reload";
        check("reload: an edit that doesn't compile leaves the running version as it was", !unloadedAgain && oh.find("b")->on && at("b load 3") < 0);
    }
    {   // An edit that fails when it runs: the old version runs on after its vh.on_unload, and its missions still start
        FakeGame mg;
        CreateDirectoryW((g_root + L"\\failedreload").c_str(), nullptr);
        put(L"failedreload\\m\\main.lua", R"(
local mission = require("mission")
local n = 0
vh.on_key(function(key, down)
  if not down then return end
  n = n + 1
  local k = n
  mission.start{mission.step("s", function() return false end, {
    start = function() vh.notify("start " .. k) end, stop = function() vh.notify("stop " .. k) end})}
end)
)");
        lh::Host mh(mg);
        mh.loadAll(g_root + L"\\failedreload");
        mh.key('K', true, false), mg.now += 16, mh.frame();
        mh.key('K', false, false), mg.now += 16, mh.frame();
        const bool first = mg.noted("start 1") && !mg.noted("stop 1");
        Sleep(20);
        put(L"failedreload\\m\\main.lua", "vh.notify('new version')\nerror('no good')\n");
        mh.key('K', true, false), mg.now += 600, mh.frame();  // the press comes in the frame of the reload
        mh.key('K', false, false), mg.now += 16, mh.frame();
        const bool again = mg.noted("new version") && mg.noted("stop 1") && mg.noted("start 2");
        mh.key('K', true, false), mg.now += 16, mh.frame();
        check("reload: after an edit that fails when it runs, the old version's missions start and stop again",
              first && again && mg.noted("stop 2") && mg.noted("start 3") && mh.find("m")->on,
              [&] { std::string t = mh.find("m")->error; for (auto& x : mg.notes) t += "; " + x; return t; }());
    }

    // F3: the console's "lua" line, through the event bus: vicehook.lua.run in, vicehook.lua.result out
    {
        FakeGame cg;
        cg.bus = true;
        lh::Host ch(cg);
        CreateDirectoryW((g_root + L"\\f3").c_str(), nullptr);
        put(L"f3\\named\\main.lua", "count = 5\nlocal mine = print\nvh.on_frame(function() same = print == mine end)\n");
        ch.loadAll(g_root + L"\\f3");
        auto run = [&](const char* json) {
            cg.emitted.clear();
            ch.event("vicehook.lua.run", json);
            ch.frame();
            for (auto& e : cg.emitted)
                if (e.rfind("vicehook.lua.result ", 0) == 0) return e.substr(20);
            return std::string("(no answer)");
        };
        std::string r = run(R"x({"id":3,"code":"print('hi', 2) return 1 + 2, vh.version()"})x");
        check("f3: statements run, print and the return values come back", r == R"x({"id":3,"ok":true,"out":["hi\t2","3","0.9.0"]})x", r);
        r = run(R"x({"id":4,"code":"1 + 2"})x");
        check("f3: an expression gives its value", r == R"x({"id":4,"ok":true,"out":["3"]})x", r);
        r = run(R"x({"id":5,"code":"error('nope')"})x");
        check("f3: an error comes back with ok false and the message", r.rfind(R"x({"id":5,"ok":false,"out":[")x", 0) == 0 &&
              r.find("nope") != std::string::npos, r);
        r = run(R"x({"id":6,"code":"while true do end"})x");
        check("f3: an endless loop is stopped and said", r.rfind(R"x({"id":6,"ok":false)x", 0) == 0 && r.find("too long") != std::string::npos, r);
        r = run(R"x({"id":7,"code":"return os.execute ~= nil, io ~= nil"})x");
        check("f3: the code gets a mod's sandbox", r == R"x({"id":7,"ok":true,"out":["false","false"]})x", r);
        r = run(R"x({"id":8,"mod":"named","code":"count = count + 1 print('in', count)"})x");
        check("w11: with a mod named, the line runs in that mod and sees its globals", r == R"x({"id":8,"ok":true,"out":["in\t6"],"mod":"named"})x", r);
        r = run(R"x({"id":9,"mod":"named","code":"return same, count"})x");
        check("w11: the mod keeps its own print and the change after the line, and the answer names the mod", r == R"x({"id":9,"ok":true,"out":["true","6"],"mod":"named"})x", r);
        r = run(R"x({"id":10,"mod":"named","code":"error('nope')"})x");
        check("w11: an error in a named mod comes back and the mod keeps running",
              r.rfind(R"x({"id":10,"ok":false)x", 0) == 0 && r.find("nope") != std::string::npos && r.find(R"x(,"mod":"named"})x") != std::string::npos && ch.find("named")->on, r);
        for (const char* mod : {"", "\"mod\":\"named\","}) {  // read after the line ran, outside its protected call
            r = run((std::string("{\"id\":12,") + mod + R"x("code":"return 1, setmetatable({}, {__tostring = function() error('no text') end}), 3"})x").c_str());
            check("f3: a value whose __tostring fails is said, with ok false, and the other values still come",
                  r.rfind(R"x({"id":12,"ok":false,"out":["1",")x", 0) == 0 && r.find("no text") != std::string::npos &&
                      r.find(R"x(,"3"])x") != std::string::npos && ch.find("named")->on, r);
        }
        // the event bus takes 32 KiB of UTF-8 and nothing else, so what doesn't fit is cut, and the last line says so
        r = run(R"x({"id":13,"code":"return ('a'):rep(4000)"})x");
        check("f3: a value of 4,000 bytes comes back whole, with no word of a cut", r == R"x({"id":13,"ok":true,"out":[")x" + std::string(4000, 'a') + "\"]}", r.substr(0, 60));
        r = run(R"x({"id":14,"code":"return 'x', ('a'):rep(5000), 'y'"})x");
        check("f3: a longer value is cut, the others stay, and the last line says which one",
              r == R"x({"id":14,"ok":true,"out":["x",")x" + std::string(4000, 'a') + R"x(","y","cut: line 2 has 5000 bytes, 4000 came back"]})x", r.substr(0, 60));
        r = run(R"x({"id":15,"code":"return 'a' .. ('\\xC3\\xA9'):rep(3000)"})x");
        check("f3: a cut never leaves half a letter", r.find("\xC3\"") == std::string::npos && r.find("\xC3\xA9\",\"cut: line 1 has 6001 bytes") != std::string::npos, r.substr(0, 60));
        r = run(R"x({"id":16,"code":"return 'a\\xC3b\\xFF', '\\xE2\\x82'"})x");
        check("f3: bytes that are no UTF-8 come back as ?", r == R"x({"id":16,"ok":true,"out":["a?b?","??"]})x", r);
        r = run(R"x({"id":17,"mod":"named","code":"for i = 1, 20 do print(i, ('a'):rep(3900)) end"})x");
        check("f3: an answer over 32 KB still comes, with the lines that fit and a word about the rest",
              r.size() <= 32 * 1024 && r.find("\"1\\taaa") != std::string::npos && r.find("\"8\\taaa") == std::string::npos &&
                  r.find(R"x(,"cut: line 8 and later left out, an answer holds 32 KB"],"mod":"named"})x") != std::string::npos,
              std::to_string(r.size()) + " " + (r.size() > 120 ? r.substr(r.size() - 120) : r));
        r = run(R"x({"id":18,"code":"for i = 1, 200 do print(('\\1'):rep(5000)) end"})x");
        check("f3: the longest answer there can be fits the event bus", r.size() <= 32 * 1024 && r.find("cut: ") != std::string::npos, std::to_string(r.size()));
        r = run(R"x({"id":19,"code":"for i = 1, 300 do print(i) end return 'end'"})x");
        check("f3: printed lines after the 200th are counted in the last line, and what the code returns still comes",
              r.find(R"x("199","200","end","cut: 100 more printed lines left out, 200 is the most"]})x") != std::string::npos && r.find("\"201\"") == std::string::npos,
              r.size() > 120 ? r.substr(r.size() - 120) : r);
        r = run(R"x({"id":20,"code":"for i = 1, 200 do print(i) end"})x");
        check("f3: 200 printed lines come back whole, with no word of a cut", r.find(R"x("199","200"]})x") != std::string::npos, r.size() > 60 ? r.substr(r.size() - 60) : r);
        r = run(R"x({"id":21,"code":"print('a\\0b') return 'c\\0d'"})x");
        check("f3: a value goes on after a zero byte", r == R"x({"id":21,"ok":true,"out":["a\u0000b","c\u0000d"]})x", r);
        r = run(R"x({"id":11,"mod":"nobody","code":"1"})x");
        check("w11: a mod that isn't running is said, with ok false", r == R"x({"id":11,"ok":false,"out":["no Lua mod nobody is running"]})x", r);
    }

    // ViceLua.asi's runner (lua/runner.h): the same host on a mods folder, standing aside while ViceMenu is loaded.
    {
        CreateDirectoryW((g_root + L"\\vl").c_str(), nullptr);
        CreateDirectoryW((g_root + L"\\vl\\scripts").c_str(), nullptr);
        put(L"vl\\scripts\\one\\main.lua", R"(
local cfg = vh.settings({{key = "shown", label = "Shown", default = true}})
vh.on_frame(function() if not said then said = true vh.notify("one frame " .. tostring(cfg.shown)) end end)
vh.hotkey("F7", function() vh.notify("one hotkey") end)
vh.on_key(function(k, down) if k == "A" and down then vh.notify("one key A") end end)
local ok, why = vh.ask_text("Name", "", function(t) vh.notify("asked " .. tostring(t)) end)
vh.notify("ask " .. tostring(ok) .. " " .. tostring(why))
)");
        put(L"vl\\scripts\\two\\main.lua", "vh.notify('two ran')\n");
        put(L"vl\\ViceMenu.ini", "[mods]\noff = two\n[lua]\nmemory_mb = 32\n");
        FakeGame vg;
        vl::Runner r{vg, g_root + L"\\vl\\"};
        r.check(false);
        check("vicelua: runs the mods folder's scripts, minus what ViceMenu.ini switched off",
              r.host && vg.logged("Lua mods: 1 of 2 running") && !vg.noted("two ran") &&
                  r.host->memoryCap() == (32u << 20));
        r.key(0x76, true), r.key(0x76, false), r.key(0x41, true), r.key(0x41, false);
        r.frame();
        r.frame();
        check("vicelua: frames, hotkeys and vh.on_key run with no menu, and a settings page doesn't stop the mod",
              vg.noted("one frame true") && vg.noted("one hotkey") && vg.noted("one key A"));
        check("vicelua: vh.ask_text says there is no menu to ask with", !vg.noted("asked") && vg.noted("ask false there is no menu to ask with"));
        check("load report: a mod switched off on the Mods page is skipped",
              vg.logged("load report, Lua mods: 1 loaded, 0 refused, 1 skipped") && vg.logged("  Skipped  two: it is switched off"));
        const size_t logs = vg.logs.size();
        r.check(true);
        r.check(true);
        check("vicelua: stands aside once ViceMenu is loaded, saying so once", !r.host && vg.logs.size() == logs + 1 &&
              vg.logs.back() == vl::kAside);
        r.key(0x76, true);
        r.frame();
        check("vicelua: nothing runs while it stands aside", r.hot.empty());
        r.check(false);
        check("vicelua: starts again when ViceMenu is gone", r.host && vg.logs.back() == "Lua mods: 1 of 2 running");
    }

    // An edit of a running mod: what a mod sets by name (a label, a stat, an item key) has the same name in both versions
    {
        struct NamedGame : FakeGame {
            std::map<std::string, std::string> set;  // what the game holds now
            static std::string num(double v) { char b[32]; return snprintf(b, sizeof b, "%g", v), b; }
            bool put(const std::string& k, const std::string& v) { return set[k] = v, true; }
            int make(const std::string& k, const std::string& v) { return set.emplace(k, v).second ? 1 : 0; }  // as the game: refuses a key it has
            int take(const std::string& k) { return set.erase(k) ? 1 : 0; }
            bool call(uint64_t id, const uint64_t* c, int n, uint64_t* ret, std::string* why) override {
                if (id != 0xD1F0E9882BD42914ull) return FakeGame::call(id, c, n, ret, why);
                return ret[0] = 1, true;  // DOES_ENTITY_EXIST
            }
            bool phoneAdd(uint32_t id, uint64_t icon) override { return put("phone" + num(id), num(static_cast<double>(icon))); }
            bool phoneRemove(uint32_t id) override { return take("badge" + num(id)), take("phone" + num(id)); }  // the dot goes with the tile
            int phoneBadge(uint32_t id, bool on) override { return on ? put("badge" + num(id), "on") : (take("badge" + num(id)), true); }
            int wheelItemAdd(uint32_t k) override { return put("wheel" + num(k), "on"); }
            int wheelItemRemove(uint32_t k) override { return take("wheel" + num(k)); }
            bool labelSet(uint32_t k, const std::string& t) override { return put("label" + num(k), t); }
            void labelClear(uint32_t k) override { take("label" + num(k)); }
            bool timecycleVarSet(uint32_t k, float v) override { return put("time" + num(k), num(v)); }
            void timecycleVarClear(uint32_t k) override { take("time" + num(k)); }
            int itemInfoAdd(uint32_t k, uint32_t c) override { return make("item" + num(k), num(c)); }
            int itemInfoRemove(uint32_t k) override { return take("item" + num(k)); }
            int awardAdd(uint32_t k, uint32_t i, uint32_t l) override { return make("award" + num(k), num(i) + "/" + num(l)); }
            int awardRemove(uint32_t k) override { return take("award" + num(k)); }
            int itemPriceAdd(uint32_t k, uint32_t l) override { return make("price" + num(k), num(l)); }
            int itemPriceRemove(uint32_t k) override { return take("price" + num(k)); }
            std::vector<uint32_t> shop{50, 1};  // (item, category)
            int shopItems(uint32_t, std::vector<uint32_t>* out) override { return *out = shop, static_cast<int>(shop.size() / 2); }
            bool shopAdd(uint32_t, uint32_t i, uint32_t c) override { return shop.push_back(i), shop.push_back(c), true; }
            bool shopRemove(uint32_t, uint32_t i, uint32_t c) override {
                for (size_t n = 0; n < shop.size(); n += 2)
                    if (shop[n] == i && (!c || shop[n + 1] == c)) return shop.erase(shop.begin() + n, shop.begin() + n + 2), true;
                return false;
            }
            int weaponStatSet(uint32_t w, const char* n, double v) override { return put("stat" + num(w) + n, num(v)); }
            int weaponStatClear(uint32_t w, const char* n) override { return take("stat" + num(w) + n); }
            int cameraViewModeSet(int m) override { return m == -1 ? (take("camera"), 1) : put("camera", num(m)); }
            int boneSet(Entity, int t, float x, float y, float z) override { return put("rot" + num(t), num(x) + num(y) + num(z)); }
            void boneClear(Entity, int t) override { take("rot" + num(t)); }
            int boneTransformSet(Entity, int t, const float o[3], const float s[3]) override {
                return put("move" + num(t), num(o[0]) + num(o[1]) + num(o[2]) + num(s[0]) + num(s[1]) + num(s[2]));
            }
            void boneTransformClear(Entity, int t) override { take("move" + num(t)); }
            int bonesSet(Entity, VhBonePose* b, int n) override {
                for (int i = 0; i < n; i++) {
                    if (b[i].flags & VH_BONE_ROTATION) put("rot" + num(b[i].tag), num(b[i].rot[0]) + num(b[i].rot[1]) + num(b[i].rot[2]));
                    if (b[i].flags & VH_BONE_TRANSFORM)
                        put("move" + num(b[i].tag), num(b[i].pos[0]) + num(b[i].pos[1]) + num(b[i].pos[2]) + num(b[i].scale[0]) + num(b[i].scale[1]) + num(b[i].scale[2]));
                    b[i].result = 1;
                }
                return n;
            }
            int64_t mapSpriteAdd(const std::string& d, const std::string& t) override { return put("sprite900", d + "/" + t), 900; }
            int mapSpriteSwap(uint32_t s, const std::string& d, const std::string& t) override { return put("sprite" + num(s), d + "/" + t); }
            void mapSpriteRestore(uint32_t s) override { take("sprite" + num(s)); }
            int uiPictureSwap(uint64_t k, const std::string& d, const std::string& t) override {
                return put("picture" + num(static_cast<double>(k)), d + "/" + t);
            }
            void uiPictureRestore(uint64_t k) override { take("picture" + num(static_cast<double>(k))); }
            std::string all() const {
                std::string s;
                for (const auto& e : set) s += e.first + "=" + e.second + " ";
                s += "shop";
                for (uint32_t v : shop) s += " " + num(v);
                return s;
            }
        } ng;
        ng.results[0x6471F11FF69D8A77ull] = {5, 6};
        const std::string sets = R"(
local ped = vh.native("PLAYER::PLAYER_PED_ID")
vh.phone_app_add(3, 100 + V)
vh.phone_app_badge(3, true)
vh.wheel_item_add(21)
vh.text_label(31, "text " .. V)
vh.timecycle_var_set(41, V)
vh.item_info_add(51, 500 + V)
vh.award_add(61, 51, 600 + V)
vh.item_price_add(51, 700 + V)
vh.shop_item_add(71, 51, 8)
vh.shop_item_remove(71, 50, 1)
vh.weapon_stat_set(81, "recoil", V)
vh.camera_view_mode_set(V == 1 and 2 or 0)
vh.bone_rotation(ped, 5, V, 0, 0)
vh.bone_transform(ped, 5, V, 0, 0, 1, 1, 1)
vh.bones(ped, {{bone = 6, rot = {V, 0, 0}}, {bone = 7, pos = {V, 0, 0}}})
vh.map_sprite("dict", "new" .. V)
vh.map_sprite_swap(91, "dict", "tex" .. V)
vh.ui_picture_swap(92, "dict", "pic" .. V)
vh.text_label(31, "text " .. V .. " again")
vh.weapon_stat_set(81, "recoil", V + 10)
)";
        CreateDirectoryW((g_root + L"\\named").c_str(), nullptr);
        put(L"named\\w\\main.lua", ("V = 1\n" + sets).c_str());
        lh::Host nh(ng);
        nh.loadAll(g_root + L"\\named");
        const std::string first = ng.all();
        check("named things: a name set twice has the second value", ng.set["label31"] == "text 1 again" && ng.set["stat81recoil"] == "11", first);
        check("named things: the first version sets them all", nh.mods()[0]->on && ng.set.size() == 17 && ng.shop == std::vector<uint32_t>{51, 8},
              nh.mods()[0]->error + " " + first);
        put(L"named\\w\\main.lua", ("V = 2\n" + sets + "error('late mistake')\n").c_str());
        const bool bad = nh.reloadMod(0);
        check("named things: an edit that fails after it set them leaves the running version's in place", !bad && nh.mods()[0]->on && ng.all() == first,
              ng.all());
        check("named things: nothing was refused when they went back", !ng.logged("could not be set again"));
        put(L"named\\w\\main.lua", ("V = 2\n" + sets).c_str());
        const bool good = nh.reloadMod(0);
        std::string want = first;
        const std::pair<const char*, const char*> now[] = {{"text 1", "text 2"}, {"time41=1", "time41=2"}, {"=501", "=502"}, {"/601", "/602"},
            {"=701", "=702"}, {"=101", "=102"}, {"recoil=11", "recoil=12"}, {"camera=2", "camera=0"}, {"rot5=100", "rot5=200"},
            {"move5=100111", "move5=200111"}, {"rot6=100", "rot6=200"}, {"move7=100111", "move7=200111"}, {"new1", "new2"}, {"tex1", "tex2"}, {"pic1", "pic2"}};
        for (const auto& [a, b] : now)
            if (const size_t at = want.find(a); at != std::string::npos) want.replace(at, strlen(a), b);
        check("named things: after a good edit the game has what the new version set", good && want != first && ng.all() == want, ng.all());
        nh.close();
        check("named things: and all of it goes when the mod closes", ng.set.empty() && ng.shop == std::vector<uint32_t>{50, 1}, ng.all());
    }
    // the game takes 40 item changes a run (src/iteminfo.cpp): an edit that adds the same items again uses none
    {
        struct ItemGame : FakeGame {
            std::map<uint32_t, uint32_t> items;
            int changes = 0;
            bool known(uint32_t k) { return k < 100 || items.count(k); }  // the game's own items are below 100
            // every change builds the table again from all added items, and each is copied from what the table has at that moment
            bool builds(uint32_t without = 0) {
                return std::all_of(items.begin(), items.end(), [&](const auto& e) { return e.first == without || known(e.second); });
            }
            int itemInfoAdd(uint32_t k, uint32_t c) override {
                if (changes >= 40 || known(k) || !known(c) || !builds()) return 0;
                return items[k] = c, changes++, 1;
            }
            int itemInfoRemove(uint32_t k) override {
                if (!items.count(k) || (items.size() > 1 && (changes >= 40 || !builds(k)))) return 0;
                items.erase(k);
                if (!items.empty()) changes++;
                return 1;
            }
            int itemInfoHas(uint32_t k) override { return items.count(k) ? 1 : 0; }
            std::map<uint32_t, uint32_t> awards;  // award, item
            int awardAdd(uint32_t k, uint32_t item, uint32_t) override { return !awards.count(k) && known(item) ? (awards[k] = item, 1) : 0; }
            int awardRemove(uint32_t k) override { return awards.erase(k) ? 1 : 0; }
            int awardHas(uint32_t k) override { return awards.count(k) ? 1 : 0; }
            std::map<uint32_t, uint32_t> prices;
            int itemPriceAdd(uint32_t k, uint32_t like) override { return !prices.count(k) && known(k) ? (prices[k] = like, 1) : 0; }
            int itemPriceRemove(uint32_t k) override { return prices.erase(k) ? 1 : 0; }
            int itemPriceHas(uint32_t k) override { return prices.count(k) ? 1 : 0; }
            void catalogAgain() { items.clear(), awards.clear(), prices.clear(); }  // the game loads its own tables again
        } ig;
        const std::wstring dir = g_root + L"\\keptitems";
        CreateDirectoryW(dir.c_str(), nullptr);
        const std::string add = "for i = 1, 5 do vh.item_info_add(100 + i, 5) end\n";
        const auto edit = [](const std::string& text) { put(L"keptitems\\m\\main.lua", text.c_str()); };
        edit(add);
        lh::Host ih(ig);
        ih.loadAll(dir);
        const auto all = ig.items;
        bool good = all.size() == 5 && ig.changes == 5, bad = true;
        for (int i = 0; i < 30; i++) edit(add), good = good && ih.reloadMod(0) && ig.items == all, edit(add + "error('x')\n"), bad = bad && !ih.reloadMod(0) && ig.items == all;
        check("item keys: 30 good and 30 failing saves of the same five use no item change", good && bad && ig.changes == 5 &&
              ih.mods()[0]->itemInfos.size() == 5 && !ig.logged("could not be set again"), std::to_string(ig.changes));
        edit("error('early')\n");
        ih.reloadMod(0);
        check("item keys: an edit that fails before it adds them leaves them in", ig.items == all && ig.changes == 5 && ih.mods()[0]->itemInfos.size() == 5);
        edit("vh.item_info_add(103, 5)\nvh.item_info_remove(103)\nvh.item_info_add(101, 6)\nerror('x')\n");
        ih.reloadMod(0);
        check("item keys: an edit that removed one and changed another before it failed: both are back", ig.items == all &&
              ih.mods()[0]->itemInfos.size() == 5, std::to_string(ig.items.size()));
        edit("vh.item_info_add(101, 5)\nvh.item_info_add(102, 6)\nvh.notify('has ' .. tostring(vh.item_info_has(101)) .. ' ' .. tostring(vh.item_info_has(104)))\n");
        const bool fewer = ih.reloadMod(0);
        check("item keys: one it adds from another item is changed, and one it no longer adds goes", fewer && ig.noted("has true false") &&
              ig.items == std::map<uint32_t, uint32_t>{{101, 5}, {102, 6}}, std::to_string(ig.items.size()));
        // an item copied from another item of the mod: the game refuses every item change while the one it was copied from is gone
        using Items = std::map<uint32_t, uint32_t>;
        const std::string chain = "vh.item_info_add(101, 5)\nvh.item_info_add(102, 101)\nvh.item_info_add(103, 102)\n";
        const auto from = [&](const std::string& text) { ig.changes = 0, edit(chain); const bool ok = ih.reloadMod(0) && ig.items == Items{{101, 5}, {102, 101}, {103, 102}}; edit(text); return ih.reloadMod(0) && ok; };
        const auto last = [&] { std::string t; for (const auto& e : ig.items) t += std::to_string(e.first) + "<" + std::to_string(e.second) + " "; return t + (ig.notes.empty() ? "" : ig.notes.back()); };
        const std::string after = "vh.notify('later ' .. tostring(vh.item_info_add(110, 5)))\n";
        bool ok = from("vh.notify('copy ' .. tostring(vh.item_info_add(102, 101)))\n" + after);
        check("item keys: a copy of an item the edit no longer adds is refused, as on a fresh start", ok && ig.noted("copy false") && ig.items == Items{{110, 5}}, last());
        edit("vh.item_info_add(110, 5)\nvh.item_info_add(111, 6)\n");
        ok = ih.reloadMod(0);
        check("item keys: and the next edit can still add items", ok && ig.items == Items{{110, 5}, {111, 6}}, last());
        ig.notes.clear();
        ok = from("vh.item_info_add(101, 6)\nvh.item_info_add(102, 101)\n" + after);
        check("item keys: an item made from another one takes its copies out first, and they can be made again",
              ok && ig.noted("later true") && ig.items == Items{{101, 6}, {102, 101}, {110, 5}}, last());
        ig.notes.clear();
        ok = from("vh.item_info_add(101, 5)\nvh.notify('gone ' .. tostring(vh.item_info_remove(101)))\n" + after);
        check("item keys: so does one it takes out", ok && ig.noted("gone true") && ig.noted("later true") && ig.items == Items{{110, 5}}, last());
        ig.notes.clear();
        ok = from("vh.item_info_add(101, 5)\nvh.item_info_add(102, 101)\nvh.notify('in use ' .. tostring(vh.item_info_remove(101)))\n" + after);
        check("item keys: one that another item of the mod was copied from stays, and items can still be added",
              ok && ig.noted("in use false") && ig.noted("later true") && ig.items == Items{{101, 5}, {102, 101}, {110, 5}}, last());
        ig.notes.clear();
        ok = from("vh.item_info_add(101, 5)\nvh.item_info_add(102, 101)\nvh.notify('order ' .. tostring(vh.item_info_remove(102)) .. ' ' .. tostring(vh.item_info_remove(101)))\n" + after);
        check("item keys: and it goes once the copy is out", ok && ig.noted("order true true") && ig.items == Items{{110, 5}}, last());
        ig.notes.clear();
        ok = from("vh.notify('award ' .. tostring(vh.award_add(900, 101, 1)))\nvh.item_info_add(102, 5)\nvh.notify('award ' .. tostring(vh.award_add(901, 102, 1)))\n");
        check("item keys: an award for an item the edit doesn't add is refused, as on a fresh start",
              ok && ig.noted("award false") && ig.awards.count(900) == 0, last());
        check("item keys: and one for an item it added works", ig.noted("award true") && ig.awards == Items{{901, 102}} && ig.items == Items{{102, 5}}, last());
        // the game loads its item catalogue again: what the mod added is gone, and the mod's lists must not say it's there
        const std::string three = "vh.item_info_add(101, 5)\nvh.item_info_add(102, 101)\nvh.award_add(900, 102, 1)\nvh.item_price_add(102, 1)\n";
        const auto whole = [&] {
            const auto& m = *ih.mods()[0];
            return ig.items == Items{{101, 5}, {102, 101}} && ig.awards == Items{{900, 102}} && ig.prices == Items{{102, 1}} &&
                   m.itemInfos.size() == 2 && m.awards.size() == 1 && m.prices.size() == 1;
        };
        ig.changes = 0, ig.logs.clear();
        edit(three);
        ok = ih.reloadMod(0) && whole();
        ig.catalogAgain();
        edit(three);
        check("item keys: after the game loaded its catalogue again, an edit adds them anew", ok && ih.reloadMod(0) && whole(), last());
        ig.catalogAgain();
        edit("error('x')\n");
        ih.reloadMod(0);
        check("item keys: and so does an edit that fails", whole() && !ig.logged("could not be set again"), last());
        const std::string later = "vh.on_frame(function()\n  if vh.item_info_has(101) then return end\n" + three + "end)\n";
        edit(three + later);
        ok = ih.reloadMod(0) && whole();
        ig.catalogAgain();
        ih.frame();
        check("item keys: a mod that adds them again itself has each one once", ok && whole(), last());
        edit(three + "vh.on_frame(function()\n  if vh.item_info_has(101) then return end\n  vh.notify('lost ' .. tostring(vh.item_info_remove(101)) .. ' ' .. "
             "tostring(vh.award_remove(900)) .. ' ' .. tostring(vh.item_price_remove(102)))\n  vh.item_info_add(101, 5)\nend)\n");
        ok = ih.reloadMod(0) && whole();
        ig.catalogAgain();
        ih.frame();
        check("item keys: taking out a lost one gives false, and it can be made again", ok && ig.noted("lost false false false") && ig.items == Items{{101, 5}} &&
              ih.mods()[0]->itemInfos.size() == 1 && ih.mods()[0]->awards.empty() && ih.mods()[0]->prices.empty(), last());
        edit("vh.item_info_add(101, 5)\nvh.item_info_add(102, 6)\n");
        ih.reloadMod(0);
        ig.changes = 39;
        edit("vh.item_info_add(101, 7)\nerror('x')\n");
        ih.reloadMod(0);
        check("item keys: when the 40 changes are used the log says to restart the game", ig.items == std::map<uint32_t, uint32_t>{{102, 6}} &&
              ih.mods()[0]->itemInfos.size() == 1 && ig.logged("could not be set again") && ig.logged("restart the game"));
        check("item keys: and that line names awards and prices too", ig.logged("vh.award_add") && ig.logged("vh.item_price_add"));
        ih.close();
        check("item keys: closing takes out the last one also when the changes are used", ig.items.empty(), last());
    }
    // two mods set the same names: the last to set one has it, and an edit or stop of the other leaves it alone
    {
        struct TwoGame : FakeGame {
            std::map<std::string, std::string> set;
            bool labelSet(uint32_t k, const std::string& t) override { return set["label" + std::to_string(k)] = t, true; }
            void labelClear(uint32_t k) override { set.erase("label" + std::to_string(k)); }
            int weaponStatSet(uint32_t, const char* n, double v) override { return set[n] = std::to_string(static_cast<int>(v)), 1; }
            int weaponStatClear(uint32_t, const char* n) override { return set.erase(n), 1; }
            int cameraViewModeSet(int m) override { return m == -1 ? set.erase("camera") : (set["camera"] = std::to_string(m), 0), 1; }
            bool phoneAdd(uint32_t id, uint64_t icon) override { return set["phone" + std::to_string(id)] = std::to_string(icon), true; }
            bool phoneRemove(uint32_t id) override { return set.erase("badge" + std::to_string(id)), set.erase("phone" + std::to_string(id)) == 1; }
            int phoneBadge(uint32_t id, bool on) override { return on ? (set["badge" + std::to_string(id)] = "on", 1) : (set.erase("badge" + std::to_string(id)), 1); }
            int wheelItemAdd(uint32_t k) override { return set["wheel" + std::to_string(k)] = "on", 1; }
            int wheelItemHas(uint32_t k) override { return static_cast<int>(set.count("wheel" + std::to_string(k))); }
            int cameraViewMode() override { return set.count("camera") ? atoi(set["camera"].c_str()) : 0; }
            bool cameraViewModeKnown() override { return true; }
            bool timecycleVarSet(uint32_t k, float v) override { return set["cycle" + std::to_string(k)] = std::to_string(static_cast<int>(v)), true; }
            void timecycleVarClear(uint32_t k) override { set.erase("cycle" + std::to_string(k)); }
            int wheelItemRemove(uint32_t k) override { return set.erase("wheel" + std::to_string(k)) == 1; }
            int boneSet(Entity, int, float x, float, float) override { return set["rot"] = std::to_string(static_cast<int>(x)), 1; }
            void boneClear(Entity, int) override { set.erase("rot"); }
            int boneTransformSet(Entity, int, const float o[3], const float*) override { return set["move"] = std::to_string(static_cast<int>(o[0])), 1; }
            void boneTransformClear(Entity, int) override { set.erase("move"); }
        } tg;
        tg.results[0x6471F11FF69D8A77ull] = {5, 6};
        tg.results[0xD1F0E9882BD42914ull] = {1};  // DOES_ENTITY_EXIST
        const std::wstring dir = g_root + L"\\twomods";
        CreateDirectoryW(dir.c_str(), nullptr);
        const std::string names = R"(
local ped = vh.native("PLAYER::PLAYER_PED_ID")
vh.text_label(31, "from " .. V)
vh.weapon_stat_set(81, "recoil", V)
vh.camera_view_mode_set(V == 1 and 2 or 0)
vh.bone_rotation(ped, 5, V, 0, 0)
)";
        put(L"twomods\\a\\main.lua", ("V = 1\n" + names + "vh.text_label(32, 'only a')\nvh.bone_transform(ped, 5, 7, 0, 0, 1, 1, 1)\n").c_str());
        put(L"twomods\\b\\main.lua", ("V = 2\n" + names).c_str());
        lh::Host th(tg);
        th.loadAll(dir);
        const auto want = tg.set; const auto all = [&] { std::string t; for (const auto& e : tg.set) t += e.first + "=" + e.second + " "; return t; };
        check("two mods: the last to load has the names both set", want.size() == 6 && want.at("label31") == "from 2" && want.at("move") == "7");
        put(L"twomods\\a\\main.lua", "error('early')\n");
        th.reloadMod(0);
        check("two mods: a failed edit of the first leaves the second's values", tg.set == want, all());
        put(L"twomods\\a\\main.lua", ("V = 3\n" + names + "error('late')\n").c_str());
        th.reloadMod(0);
        check("two mods: also when it set them before it failed", tg.set == want, all());
        put(L"twomods\\a\\main.lua", "vh.on_frame(function() vh.text_label(31, 'a again') end)\n");
        th.reloadMod(0);
        check("two mods: an edit that sets fewer names takes out only its own", tg.set.size() == 4 && tg.set["label31"] == "from 2" && !tg.set.count("label32"), all());
        tg.now += 16, th.frame();
        put(L"twomods\\b\\main.lua", "-- nothing\n");
        th.reloadMod(1);
        check("two mods: a name set again on a frame is the setter's, and stays when the other stops setting it",
              tg.set == std::map<std::string, std::string>{{"label31", "a again"}}, all());
        // both have the same label, phone tile, wheel item and camera view, b set them last, and a takes its own down when it stops
        const std::string shared = "vh.text_label(31, V)\nvh.phone_app_add(9, V)\nvh.wheel_item_add(7)\nvh.camera_view_mode_set(2)\n";
        const std::string down = "local function down()\n  vh.text_label_clear(31)\n  vh.notify('down ' .. tostring(vh.phone_app_remove(9)) .. ' ' .. "
                                 "tostring(vh.wheel_item_remove(7)) .. ' ' .. tostring(vh.camera_view_mode_set(-1)))\nend\n";
        put(L"twomods\\a\\main.lua", ("V = 1\n" + shared + down + "vh.on_unload(down)\n").c_str());
        put(L"twomods\\b\\main.lua", ("V = 2\n" + shared).c_str());
        const bool both = th.reloadMod(0) && th.reloadMod(1);
        const std::map<std::string, std::string> bs{{"label31", "2"}, {"phone9", "2"}, {"wheel7", "on"}, {"camera", "2"}};
        check("two mods: the second to load has the four names", both && tg.set == bs, all());
        put(L"twomods\\a\\main.lua", "-- nothing\n");
        th.reloadMod(0);
        for (const char* name : {"label31", "phone9", "wheel7", "camera"})
            check(("two mods: a's on_unload leaves b's " + std::string(name)).c_str(), tg.set.count(name) == 1, all());
        check("two mods: and it is told they are not its own", tg.noted("down false false false"), tg.notes.empty() ? "" : tg.notes.back());
        // a's edit sets names over b's, takes them down again itself and then fails
        const std::string cycle = "vh.timecycle_var_set(4, V)\n";
        put(L"twomods\\b\\main.lua", ("V = 2\n" + shared + cycle).c_str());
        th.reloadMod(1);
        const auto bs5 = tg.set;
        put(L"twomods\\a\\main.lua", ("V = 3\n" + shared + cycle + down + "down()\nvh.timecycle_var_clear(4)\nerror('late')\n").c_str());
        const bool failed = !th.reloadMod(0);
        check("two mods: a failed edit that set the names and cleared them again leaves b's values", failed && bs5.size() == 5 && tg.set == bs5, all());
        put(L"twomods\\b\\main.lua", ("V = 2\n" + shared).c_str());
        th.reloadMod(1), tg.notes.clear();
        put(L"twomods\\a\\main.lua", ("V = 3\n" + shared + down + "vh.on_frame(down)\n").c_str());
        th.reloadMod(0), tg.now += 16, th.frame();
        check("two mods: it takes down what it set last itself", tg.set.empty() && tg.noted("down true true true"), all());
        // the dot on a tile both add: only the last to add the tile changes it, and it starts with none
        put(L"twomods\\a\\main.lua", "vh.phone_app_add(9, 1)\nvh.phone_app_badge(9, true)\n");
        th.reloadMod(0);
        const bool aDot = tg.set.count("badge9") == 1;
        put(L"twomods\\b\\main.lua", "vh.phone_app_add(9, 2)\nvh.phone_app_badge(9, true)\nerror('late')\n");
        th.reloadMod(1);
        check("two mods: a load that took a tile and failed gives it back with its dot", aDot && tg.set["phone9"] == "1" && tg.set.count("badge9"), all());
        put(L"twomods\\b\\main.lua", "vh.phone_app_add(9, 2)\n"), tg.notes.clear();
        th.reloadMod(1);
        check("two mods: a tile taken over has no dot", tg.set["phone9"] == "2" && !tg.set.count("badge9"), all());
        put(L"twomods\\a\\main.lua", "vh.notify('not mine ' .. tostring(vh.phone_app_badge(9, true)) .. ' ' .. tostring(pcall(vh.phone_app_badge, 9)))\n");
        th.reloadMod(0);
        check("two mods: the dot of another mod's tile is not a mod's to change, and on or off must be said", !tg.set.count("badge9") && tg.noted("not mine false false"), all());
    }

    // A mod at its memory cap: the host's own strings, tables and threads in its state fail too, and that turns the mod off.
    // Outside a protected call it would end the game.
    {
        struct Case { const char* what; const char* code; void (*act)(lh::Host&, FakeGame&); };
        static const auto step = [](lh::Host& ch, FakeGame& cg) { cg.now += 100, ch.frame(); };
        const Case cases[] = {
            {"timer", "vh.after(50, function() end)", [](lh::Host& ch, FakeGame& cg) { step(ch, cg); }},
            {"vh.wait", "vh.after(0, function() vh.wait(50) local t = {} end)", [](lh::Host& ch, FakeGame& cg) { step(ch, cg); }},
            {"key", "vh.on_key(function() end)", [](lh::Host& ch, FakeGame& cg) { ch.key(VK_F7, true, false), step(ch, cg); }},
            {"text", "vh.ask_text('Name', '', function() end)", [](lh::Host& ch, FakeGame&) { ch.answer("a text the mod has never seen"); }}};
        int n = 0;
        for (auto& c : cases) {
            const std::wstring dir = g_root + L"\\full" + std::to_wstring(n++);
            CreateDirectoryW(dir.c_str(), nullptr);
            put(dir.substr(g_root.size() + 1) + L"\\full\\main.lua", std::string("held = string.rep('x', 3 << 20)\n") + c.code + "\n");
            FakeGame cg;
            lh::Host ch(cg);
            ch.loadAll(dir);
            cg.now += 16, ch.frame(), cg.now += 16, ch.frame();
            const bool on = ch.mods().size() == 1 && ch.mods()[0]->on;
            ch.setMemoryCap(2u << 20);
            c.act(ch, cg);
            check((std::string("full: a mod with no memory left is turned off, for a ") + c.what).c_str(),
                  on && !ch.mods()[0]->on && ch.mods()[0]->error.find("not enough memory") != std::string::npos,
                  std::to_string(on) + " " + (ch.mods().empty() ? "" : ch.mods()[0]->error));
        }
        CreateDirectoryW((g_root + L"\\fullx").c_str(), nullptr);
        put(L"fullx\\full\\main.lua", "held = string.rep('x', 3 << 20)\nvh.on_unload(function(why) vh.notify('gone ' .. why) end)\n");
        FakeGame cg;
        cg.bus = true;
        lh::Host ch(cg);
        ch.loadAll(g_root + L"\\fullx");
        auto line = [&](const char* code) {
            const size_t from = cg.emitted.size();
            ch.event("vicehook.lua.run", std::string("{\"id\":1,\"mod\":\"full\",\"code\":\"") + code + "\"}");
            cg.now += 16, ch.frame();
            for (size_t i = from; i < cg.emitted.size(); i++)
                if (cg.emitted[i].rfind("vicehook.lua.result ", 0) == 0) return cg.emitted[i].substr(20);
            return std::string("no answer");
        };
        line("p = print");
        const std::string late = line("p('late') return 1");
        check("console: a print a mod keeps from a line does nothing after it",
              late.find("late") == std::string::npos && late.find("\"ok\":true") != std::string::npos, late);
        ch.setMemoryCap(2u << 20);
        const std::string full = line("return {1, 2, 3}");
        check("full: a console line in a mod with no memory left answers with the error, and the mod stays on",
              full.find("\"ok\":false") != std::string::npos && full.find("not enough memory") != std::string::npos && ch.mods()[0]->on, full);
        ch.close("a reason the mod has never seen");
        bool said = false;
        for (auto& l : cg.logs) said |= l.find("not enough memory") != std::string::npos;
        check("full: closing it is safe too, and the log says why vh.on_unload didn't run", said && ch.mods().empty());
    }

    {   // A spawn waits for the game over many frames: that is no Lua time
        CreateDirectoryW((g_root + L"\\slow").c_str(), nullptr);
        put(L"slow\\spawner\\main.lua", "vh.after(0, function() vh.spawn_vehicle(0xABCDEF0123, {x = 1, y = 2, z = 3}, 0) end)\n");
        FakeGame cg;
        cg.spawnMs = 400;
        lh::Host ch(cg);
        ch.loadAll(g_root + L"\\slow");
        cg.now += 16, ch.frame(), cg.now += 16, ch.frame();
        const lh::Mod* m = ch.mods().empty() ? nullptr : ch.mods()[0].get();
        check("slow: a mod that spawns something isn't named as slow", m && cg.spawned.size() == 1 && !m->slowSaid && m->maxMs < 100,
              m ? std::to_string(cg.spawned.size()) + " spawned, " + std::to_string(m->maxMs) + " ms at most" : "not loaded");
    }

    // ---- another project's ViceHook.dll: what is missing names that file, and nothing says to update ours
    {
        struct OtherGame : FakeGame {
            std::string otherHook() override { return "C:\\Games\\other\\ViceHook.dll"; }
            int blockPad(const std::string&, uint32_t) override { return -2; }  // that file has no holdGamePad
        } og;
        CreateDirectoryW((g_root + L"\\other").c_str(), nullptr);
        put(L"other\\asks\\main.lua", R"(
local function say(name, v, why) vh.notify(name .. " " .. tostring(v) .. " " .. tostring(why)) end
say("pad", vh.block_pad("a"))
say("again", vh.block_pad("a"))
say("alert", vh.alert.open("Title", "Text"))
say("dictionary", vh.picture_dictionary("nothere"))
say("money", vh.money("wallet"))
say("add", vh.money_add("wallet", 5))
)");
        put(L"other\\newer\\manifest.ini", "name = Newer\nmin_vicehook = 9.0.0\n");
        put(L"other\\newer\\main.lua", "vh.notify('newer ran')\n");
        put(L"other\\api\\manifest.ini", "name = Api\nmin_api = 9999\n");
        put(L"other\\api\\main.lua", "vh.notify('api ran')\n");
        lh::Host oh(og);
        oh.loadAll(g_root + L"\\other");
        const std::string lacks = " nil another ViceHook is running (C:\\Games\\other\\ViceHook.dll), and it doesn't have this";
        for (const char* name : {"pad", "again", "alert", "dictionary", "money", "add"})
            check((std::string("other ViceHook: a missing function names the file (") + name + ")").c_str(), og.noted(name + lacks),
                  og.notes.empty() ? "" : og.notes[0]);
        const lh::Mod* newer = find(oh, "newer");
        check("other ViceHook: a mod that needs a newer ViceHook isn't run, and the reason names the file",
              newer && !newer->on && newer->needsUpdate && newer->otherHook &&
                  newer->error == "needs ViceHook 9.0.0 or newer, and another ViceHook is running (C:\\Games\\other\\ViceHook.dll)",
              newer ? newer->error : "not listed");
        bool line = false, advice = false;
        for (const std::string& l : og.logs)
            if (l.find("Refused  newer: ") != std::string::npos) line = true, advice = l.find("install.bat") != std::string::npos;
        check("other ViceHook: its line of the load report doesn't say to update ours", line && !advice);
        const lh::Mod* api = find(oh, "api");
        check("other ViceHook: a newer Lua API is ViceMenu's, so that reason stays", api && api->needsUpdate && !api->otherHook, api ? api->error : "");
    }
    {
        wchar_t exe[MAX_PATH];
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring hook = exe;
        hook = hook.substr(0, hook.rfind(L'\\')) + L"\\ViceHook.dll";
        const HMODULE built = LoadLibraryExW(hook.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE);  // not run, only read
        check("whose ViceHook: the built one is ours, whatever version it gives", built && ourHook(built, 0) && ourHook(built, 0x7F0000));
        if (built) FreeLibrary(built);
        check("whose ViceHook: a file that names someone else isn't", !ourHook(GetModuleHandleW(L"kernel32.dll"), 0) &&
                                                                          !ourHook(GetModuleHandleW(L"kernel32.dll"), 0x002200));
        // This program has no version info
        check("whose ViceHook: without version info it's ours before 0.10.0 only",
              ourHook(GetModuleHandleW(nullptr), 0x000901) && !ourHook(GetModuleHandleW(nullptr), 0x000A00));
    }

    // Tidy up the temp folder.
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
