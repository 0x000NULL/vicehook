// VISE's Luau scripts on ViceHook (row L3, docs/luau.md): every scripts\*.luau runs in a Luau VM of its own, with a
// `vise` table that does what VISE's documents say each function does, through ViceHook (the same lh::Game the Lua
// host uses). Our own code; only Luau itself (Roblox, MIT) comes from outside. Script thread only.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "../menu/luahost.h"  // lh::Game
#include "luauatlas.h"

struct lua_State;

namespace lu {

struct Script {
    std::string name;   // the file's stem: what the log names, and its .data\<name>.json (a package's id)
    std::wstring path;
    // A VISE package (packages\<id>\vise.mod.json): its folder, for require("@/x") and "@/..." files, and the
    // vise.mod table. Empty for a plain scripts\*.luau.
    std::wstring pkg;
    std::string modName, modVersion, modEntry;
    uint64_t stamp = 0;  // size and time of the file: a change reloads it
    lua_State* L = nullptr;
    bool on = false;
    std::string error;
    struct Tick { int fn; lua_State* co = nullptr; int coRef = -1; uint64_t due = 0; };
    std::deque<Tick> ticks;          // vise.on_tick: each a coroutine; vise.wait parks it until DUE. One that runs can add one.
    std::vector<int> unloadFns;      // vise.on_unload
    struct Timer { int id; uint64_t due, every; int fn; };
    std::vector<Timer> timers;
    int nextId = 1;
    struct Sub { int id; std::string name; int fn; };
    std::vector<Sub> subs;           // vise.events.on
    struct UiFn { int fn; bool menu; };  // MENU: only while a menu is open
    std::vector<UiFn> uiFns;         // vise.ui.on_hud and on_menu: called each frame
    std::vector<std::string> exports;  // names it provides through vise.exports
    std::vector<int> sounds;
    std::set<std::string> missing;   // functions it called that ViceHook doesn't have yet: each is logged once
    std::vector<uint32_t> labels;    // vise.gameui.text_set and text_key: given back when the script closes
    std::vector<int> prompts;        // vise.gameui.prompt: hidden when the script closes
    // vise.gameui.group, and a notice with answers: a prompt per choice on A, B, X and Y. ID is the group's own id, or
    // the notice's id for answers (NOTICE then holds the notice's kind for cancel).
    struct Choice { int id; std::vector<int> prompts; bool notice; };
    std::vector<Choice> choices;
    std::vector<int> alerts;         // vise.gameui.page: closed when the script closes
    std::map<int, std::pair<int, int>> canvases;  // vise.ui.canvas_create: each texture and the size it was made with
    std::set<uint64_t> stations;     // vise.gameui.radio.station_add: taken out when the script closes
    std::set<uint64_t> textures;     // vise.gameui.texture_set: texture dictionaries it holds, let go with the last holder
    std::set<uint64_t> pictures;     // vise.gameui.picture_load and picture_rgba: released when the script closes
    std::set<uint64_t> binds;        // vise.gameui.picture_bind: the game's pictures it answers, given back then too
    std::vector<int> pauseRows, settingsTabs;  // vise.gameui.pause and settings: taken out when the script closes
    struct SettingsRow { int id, tab, fn; bool value; };  // FN 0: none
    std::vector<SettingsRow> settingsRows;
    struct MenuItem { std::string id, label; bool toggle, value; };
    struct Menu { std::string id, title; int page; std::vector<MenuItem> items; };  // PAGE: its id in ViceHook's menu registry
    std::vector<Menu> menus;         // vise.menu.sync's, as the menu has them now: taken out when the script closes
    std::string menuClick;           // the last click on them, for vise.menu.poll_cmd
    std::string clickMenu, clickItem;  // which item it was, until the script has read it
    std::string menuWhy;             // the last reason a sync was refused, logged once
    std::vector<std::pair<uint32_t, uint32_t>> shop;  // vise.shop: the item and category of each it put in
    struct Bone { Entity ped; int tag; uint64_t until; };  // vise.anim.pose; UNTIL 0: it stays
    std::vector<Bone> bones;
    int uid = 0;                     // its number in this run, for the rows the game tells us were picked
    int store = -1;                  // vise.storage: its table in the registry, read from .data\<name>.json on first use
    bool storeBlocked = false;       // that file is there but could not be read at the last try: log it once
    bool down[256] = {}, pressed[256] = {};  // vise.input, per script: what changed since its last tick
    size_t mem = 0;
    int64_t budget = 0;
    uint64_t tickMs = 0;             // time in its handlers, for vise.perf
    class Host* host = nullptr;
};

// vise.ui's state, one for the host: the window being built, and the mouse as one frame sees it. Pixels.
struct Ui {
    int w = 0, h = 0;     // the game's window, the last size it gave
    bool sized = false;   // asked for in this frame
    bool beside = false;  // in an on_menu function: a window with no place of its own goes to the right, beside ViceMenu
    struct Layout {       // the window being built; a window inside another gives the outer one's back
        double x = 0, y = 0, width = 0;
        int row = 0;             // rows begun
        double end = 0;          // where the last widget drawn ends
        bool same = false;       // same_line: the next widget goes after END if it fits
        bool open = false;
        size_t box = 0;          // its place in BOXES
        int sliders = 0;         // drawn so far
    } at;
    struct Rect {
        double x0, y0, x1, y1;
        bool has(double x, double y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    };
    std::vector<Rect> clips;                       // push_clip_rect's, each cut to the one before
    uint32_t colors[6] = {};                       // push_color's targets (0: the default)
    std::vector<std::pair<int, uint32_t>> pushed;  // what each push replaced

    // The windows drawn, the topmost last. A press goes by the last frame's, because this frame's aren't known yet
    // when its first widget is drawn.
    struct Box {
        uint64_t id;             // the same from frame to frame
        std::string script, title;
        int nth;                 // the script's windows so far in the frame
        double x, y;
        Rect r;                  // what of it shows
        bool live = false;       // has a widget the mouse works on
        bool matched = false;    // a window of this frame took its id
    };
    std::vector<Box> boxes, last;
    uint64_t nextId = 1;

    double mx = 0, my = 0;
    bool down = true;            // no press before the button was seen up
    uint64_t press = 0;          // the window a press of this frame is for, until a widget takes it
    bool held = false;           // the button is down since a press on a window with widgets
    uint64_t slide = 0;          // the window whose slider follows the mouse until the button goes up
    int slider = 0;              // which one in it
};

class Host {
public:
    // A VISE:: native of VISE's own (VISE::_SHOW_HINT ...): its arguments as cells, its first result cell out.
    // Returns false when ViceHook has no such thing (the script gets an error it can pcall).
    using Builtin = std::function<bool(const uint64_t* cells, int n, uint64_t* ret, std::string* why)>;

    explicit Host(lh::Game& game) : game_(game) { builtinDefaults(); }
    ~Host();
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    // Loads every *.luau in DIR (modules for require in DIR\lib), then each VISE package's entry from the packages
    // folder beside DIR (packages\<id>\vise.mod.json, by load_order then id). Returns how many run.
    int loadAll(const std::wstring& dir);
    void addBuiltin(const std::string& name, Builtin fn) { builtins_[name] = std::move(fn); }
    void takeMenuClicks();                              // gives the scripts the clicks on their vise.menu pages
    void frame();                                       // reloads edited files, events, timers, ticks, ui
    void key(int vk, bool down);                        // a key going down or up, from the keyboard handler
    void event(const std::string& name, const std::string& json);  // from the bus
    void close(const char* reason = nullptr);           // reason for vise.on_unload: "reload", "removed", "shutdown"

    std::vector<std::unique_ptr<Script>>& scripts() { return scripts_; }
    Script* find(const std::string& name);
    lh::Game& game() { return game_; }
    const std::wstring& dir() const { return dir_; }
    Builtin* builtin(const std::string& name) { auto it = builtins_.find(name); return it == builtins_.end() ? nullptr : &it->second; }
    std::map<std::string, std::string>& kept() { return kept_; }  // vise.hot.keep, by script, as JSON
    std::map<std::string, std::pair<Script*, int>>& exportsByName() { return exports_; }
    int& exportDepth() { return exportDepth_; }  // the calls to exports that are running inside each other

    // The VISE packages beside DIR, checked as VISE checks them; a package that fails is logged and left out.
    std::vector<std::unique_ptr<Script>> packages(const std::wstring& dir);

    // For the bindings (luauhost.cpp).
    bool run(Script& s, lua_State* L, int nargs);  // calls the function under its args; turns the script off on error
    void fail(Script& s, const std::string& why);
    void dropGameThings(Script& s);  // sounds, labels, prompts, choices, pages and canvases go back to the game
    Ui& ui();                        // with the game window's size read once a frame
    int canvas(int w, int h);        // an empty texture, one given back if there is one; -1 if it can't be made
    GameAtlas& atlas() { return atlas_; }
    struct Weapon { uint32_t hash, group, ammo; };
    std::vector<Weapon>& weapons() { return weapons_; }  // vise.weapon's list, once the game has given it
    int weight(int w);               // vise.ui.draw_text_px's font: 0 regular, 1 semibold, 2 bold
    // KEY is S's from here on: the last script that asks for it has it, and no other gives it back
    void own(Script& s, std::set<uint64_t> Script::*set, uint64_t key);
    // vise.gameui.phone.overlay_set: who has the phone's screen, until the phone closes or that script does
    struct Overlay { Script* by = nullptr; double token = 0; std::string label; };
    Overlay& overlay();
    void dropCanvas(int id);         // one pixel from here on, and free for the next canvas
    static constexpr size_t kMemCap = 16u << 20;    // per script VM
    static constexpr int64_t kBudget = 50000000;    // VM interrupts per call, about instructions

private:
    GameAtlas atlas_;
    std::vector<Weapon> weapons_;
    int uids_ = 0;
    Overlay overlay_;
    int weights_[3] = {-1, -1, -1};  // weight()'s fonts, made when first asked for
    void builtinDefaults();  // the VISE:: natives ViceHook has, through the Game
    bool load(Script& s);
    void unload(Script& s, const char* reason);
    bool reload(size_t i);
    void resumeTick(Script& s, Script::Tick& t, double dt);
    void uiFrame(int menu);  // reads the mouse for the frame and picks the window a press is for. MENU: inputOwnerTop's
    void uiDone();   // after a script's call: what it left pushed doesn't reach the next one

    lh::Game& game_;
    std::wstring dir_;
    std::vector<std::unique_ptr<Script>> scripts_;
    std::map<std::string, Builtin> builtins_;
    std::map<std::string, std::string> kept_;
    std::map<std::string, std::pair<Script*, int>> exports_;  // name -> owner and its function ref
    std::vector<std::pair<std::string, std::string>> events_;
    int exportDepth_ = 0;
    bool down_[256] = {};
    Ui ui_;
    std::vector<int> freeCanvases_;  // ViceHook can't free a texture, so they are used again
    uint64_t lastFrame_ = 0, watchedAt_ = 0;
    uint64_t menuSession_ = 0, menuSeq_ = 0;  // vise.menu.poll_cmd's: when this host first had a click, and how many it had
    std::string labelOut_;  // VISE::_GET_TEXT_LABEL's text, until the next call
    std::set<uint32_t> held_;  // VISE::_SET_TIMECYCLE_VAR_OVERRIDE's variables: kept across one script's reload, as in VISE
};

}  // namespace lu
