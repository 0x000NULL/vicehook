// The plugin simulator's stand-in ViceHook.dll: a plugin loads against it as it would against ViceHook, with no game.
// Its scripts run on fibers, a tick at a time, as in ViceHook; each native it calls is written to a transcript by name
// with its arguments, and gets the result a test set for it (sim_result) or zeros. Menu pages, keys, notifications and
// log lines go in the transcript too. Every other export does nothing and gives 0 (stubs.inc). vhsim.exe (run.cpp)
// drives it through the sim_* functions below. Build it as ViceHook.dll, in its own folder beside vhsim.exe.
#define VICEHOOK_BUILDING
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "../inc/main.h"

namespace {

struct SimName { uint64_t id; const char* name; };
#include "names.inc"

// A plugin may call from any of its threads, as with ViceHook: the transcript and the menu pages are only touched with this
// held. No callback runs and no fiber is switched under it.
std::recursive_mutex g_lock;
using Locked = std::lock_guard<std::recursive_mutex>;
std::deque<std::string> g_lines;  // the transcript. A deque, as sim_line's text has to stay where it is while lines are added
void note(const std::string& s) {
    Locked lock(g_lock);
    g_lines.push_back(s);
}

const char* nameOf(uint64_t id) {
    static std::unordered_map<uint64_t, const char*> names;
    if (names.empty())
        for (const SimName& n : kNativeNames) names[n.id] = n.name;
    auto it = names.find(id);
    return it == names.end() ? nullptr : it->second;
}

struct Script { HMODULE module; void (*main)(); LPVOID fiber = nullptr; ULONGLONG wakeAt = 0; bool done = false; };
std::vector<Script*> g_scripts;
Script* g_current = nullptr;
LPVOID g_runner = nullptr;
ULONGLONG g_now = 0;  // the simulated clock: each tick is 33 ms

void WINAPI fiberMain(void* p) {
    Script* s = static_cast<Script*>(p);
    s->main();
    s->done = true;
    for (;;) SwitchToFiber(g_runner);
}

uint64_t g_native = 0;
std::vector<uint64_t> g_args;
std::map<uint64_t, std::vector<uint64_t>> g_results;
alignas(16) uint64_t g_ret[8];

struct Item { std::string label, options; VhMenuItem item; };
struct Page { HMODULE module; std::string title; std::vector<Item> items; bool gone = false; };
std::deque<Page> g_pages;  // a page's number is its place here plus 1, so one that is removed stays, marked gone
uint32_t g_menuVersion = 1;
Page* pageOf(int page) {
    return page < 1 || page > static_cast<int>(g_pages.size()) || g_pages[page - 1].gone ? nullptr : &g_pages[page - 1];
}
Item* itemOf(int page, int item) {
    Page* p = pageOf(page);
    return !p || item < 0 || item >= static_cast<int>(p->items.size()) ? nullptr : &p->items[item];
}
std::vector<KeyboardHandler> g_keys;
std::vector<void (*)()> g_unloads;

}  // namespace

void simCalled(const char* name) { note(std::string("called ") + name); }

// ---- what ViceHook does, as far as a test needs

VH_API void scriptRegister(HMODULE module, void (*main)()) { g_scripts.push_back(new Script{module, main}); }
VH_API void scriptRegisterAdditionalThread(HMODULE module, void (*main)()) { scriptRegister(module, main); }
VH_API void scriptUnregister(HMODULE module) {
    for (Script* s : g_scripts)
        if (s->module == module) s->done = true;
}
VH_API void scriptWait(DWORD ms) {
    if (!g_current || GetCurrentFiber() != g_current->fiber) return;
    g_current->wakeAt = g_now + ms;
    SwitchToFiber(g_runner);
}

VH_API void nativeInit(uint64_t id) { g_native = id, g_args.clear(); }
VH_API void nativePush64(uint64_t v) { g_args.push_back(v); }
VH_API uint64_t* nativeCall() {
    const char* name = nameOf(g_native);
    char id[24];
    snprintf(id, sizeof(id), "0x%016llX", static_cast<unsigned long long>(g_native));
    std::string line = std::string("native ") + (name ? name : id) + "(";
    for (size_t i = 0; i < g_args.size(); i++) line += (i ? ", " : "") + std::to_string(static_cast<long long>(g_args[i]));
    note(line + ")");
    memset(g_ret, 0, sizeof(g_ret));
    auto it = g_results.find(g_native);
    if (it != g_results.end())
        for (size_t i = 0; i < it->second.size() && i < 8; i++) g_ret[i] = it->second[i];
    return g_ret;
}

VH_API void keyboardHandlerRegister(KeyboardHandler handler) { g_keys.push_back(handler); }
VH_API void keyboardHandlerUnregister(KeyboardHandler handler) {
    for (auto& k : g_keys)
        if (k == handler) k = nullptr;
}
int g_heldKey = 0;  // the key sim_key holds
VH_API BOOL keyIsDown(int vk) { return vk > 0 && vk < 255 && vk == g_heldKey; }
VH_API void unloadHandlerRegister(HMODULE, void (*handler)()) { g_unloads.push_back(handler); }
VH_API void showNotification(const char* utf8) { note(std::string("toast: ") + (utf8 ? utf8 : "")); }
VH_API void logLine(const char* utf8) { note(std::string("log: ") + (utf8 ? utf8 : "")); }
VH_API void drawText(const char* utf8, float, float, float, uint32_t, int) { note(std::string("text: ") + (utf8 ? utf8 : "")); }
VH_API void drawRect(float, float, float, float, uint32_t) {}
VH_API uint32_t getHookVersion() { return 0x7F0000; }  // newer than any release: a plugin's version checks pass

// The menu pages, numbered as ViceHook does: pages from 1, items from 0. A menu loaded beside the plugin can show them.
VH_API int menuPageAdd(HMODULE module, const char* title) {
    if (!title || !*title) return 0;
    Locked lock(g_lock);
    g_pages.push_back(Page{module, title, {}});
    g_menuVersion++;
    note("menu: page " + std::to_string(g_pages.size()) + " \"" + title + "\"");
    return static_cast<int>(g_pages.size());
}
VH_API int menuItemAdd(int page, const VhMenuItem* item) {
    Locked lock(g_lock);
    Page* p = pageOf(page);
    if (!p || !item || !item->label) return -1;
    p->items.push_back(Item{item->label, item->options ? item->options : "", *item});
    p->items.back().item.label = p->items.back().item.options = nullptr;
    g_menuVersion++;
    note("menu: item \"" + p->title + "/" + item->label + "\"");
    return static_cast<int>(p->items.size()) - 1;
}
VH_API BOOL menuItemSet(int page, int item, int value) {
    Locked lock(g_lock);
    Item* it = itemOf(page, item);
    if (!it) return FALSE;
    if (it->item.value != value) it->item.value = value, g_menuVersion++;
    return TRUE;
}
VH_API BOOL menuPageClear(int page) {
    Locked lock(g_lock);
    Page* p = pageOf(page);
    if (!p) return FALSE;
    p->items.clear();
    g_menuVersion++;
    note("menu: page " + std::to_string(page) + " cleared");
    return TRUE;
}
VH_API BOOL menuPageRemove(int page) {
    Locked lock(g_lock);
    Page* p = pageOf(page);
    if (!p) return FALSE;
    p->gone = true;
    g_menuVersion++;
    note("menu: page " + std::to_string(page) + " removed");
    return TRUE;
}
VH_API uint32_t menuRegistryVersion() {
    Locked lock(g_lock);
    return g_menuVersion;
}
VH_API int menuPageList(int* ids, int cap) {
    Locked lock(g_lock);
    int n = 0;
    for (size_t i = 0; i < g_pages.size(); i++) {
        if (g_pages[i].gone) continue;
        if (ids && n < cap) ids[n] = static_cast<int>(i) + 1;
        n++;
    }
    return n;
}
VH_API int menuPageInfo(int page, char* title, int cap) {
    Locked lock(g_lock);
    const Page* p = pageOf(page);
    if (!p) return -1;
    if (title && cap > 0) snprintf(title, cap, "%s", p->title.c_str());
    return static_cast<int>(p->items.size());
}
VH_API int menuItemInfo(int page, int item, VhMenuItem* out, char* label, int labelCap, char* options, int optionsCap) {
    Locked lock(g_lock);
    const Item* it = itemOf(page, item);
    if (!it || !out) return -1;
    *out = it->item;
    out->callback = nullptr, out->ctx = nullptr;
    if (label && labelCap > 0) snprintf(label, labelCap, "%s", it->label.c_str());
    if (options && optionsCap > 0) snprintf(options, optionsCap, "%s", it->options.c_str());
    return it->item.kind;
}
VH_API BOOL menuItemUse(int page, int item, int value) {
    std::unique_lock<std::recursive_mutex> lock(g_lock);
    Item* it = itemOf(page, item);
    if (!it || it->item.kind == VH_ITEM_INFO || it->item.kind == VH_ITEM_LINK) return FALSE;
    note("menu: used \"" + pageOf(page)->title + "/" + it->label + "\"");
    if (it->item.kind == VH_ITEM_ACTION) value = 0;
    else if (it->item.value != value) it->item.value = value, g_menuVersion++;
    const VhMenuItem used = it->item;  // the callback can change the page
    lock.unlock();
    if (used.callback) used.callback(page, item, value, used.ctx);
    return TRUE;
}

#include "stubs.inc"

// ---- for vhsim.exe

extern "C" __declspec(dllexport) void sim_tick() {
    if (!g_runner) g_runner = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(nullptr);
    for (size_t i = 0; i < g_scripts.size(); i++) {
        Script* s = g_scripts[i];
        if (s->done || g_now < s->wakeAt) continue;
        if (!s->fiber) s->fiber = CreateFiber(1 << 20, fiberMain, s);
        g_current = s;
        SwitchToFiber(s->fiber);
        g_current = nullptr;
    }
    g_now += 33;
}

// Sets what native ID gives back: up to 8 cells
extern "C" __declspec(dllexport) void sim_result(uint64_t id, const uint64_t* cells, int n) {
    g_results[id].assign(cells, cells + n);
}
extern "C" __declspec(dllexport) uint64_t sim_native_id(const char* name) {
    for (const SimName& n : kNativeNames)
        if (!_stricmp(n.name, name) || (strstr(n.name, "::") && !_stricmp(strstr(n.name, "::") + 2, name))) return n.id;
    return 0;
}

// Uses the item "PAGE/ITEM" as the player would: its callback runs, as a script would run it. FALSE: no such item.
extern "C" __declspec(dllexport) BOOL sim_select(const char* path) {
    const char* slash = strrchr(path, '/');
    if (!slash) return FALSE;
    const std::string page(path, slash), label(slash + 1);
    std::unique_lock<std::recursive_mutex> lock(g_lock);
    for (size_t p = 0; p < g_pages.size(); p++)
        for (size_t i = 0; i < g_pages[p].items.size(); i++) {
            Item& it = g_pages[p].items[i];
            if (g_pages[p].gone || g_pages[p].title != page || it.label != label) continue;
            note("select \"" + page + "/" + label + "\"");
            if (it.item.kind == VH_ITEM_TOGGLE) it.item.value = !it.item.value, g_menuVersion++;
            const VhMenuItem used = it.item;  // the callback can change the page
            lock.unlock();
            if (used.callback) used.callback(static_cast<int>(p + 1), static_cast<int>(i), used.value, used.ctx);
            return TRUE;
        }
    return FALSE;
}

// A key press: down, a tick, up, as ViceHook passes one to the keyboard handlers. keyIsDown says held for that tick.
extern "C" __declspec(dllexport) void sim_key(int vk) {
    note("key " + std::to_string(vk));
    g_heldKey = vk;
    for (auto k : g_keys)
        if (k) k(static_cast<DWORD>(vk), 1, 0, FALSE, FALSE, FALSE, FALSE);
    sim_tick();
    g_heldKey = 0;
    for (auto k : g_keys)
        if (k) k(static_cast<DWORD>(vk), 1, 0, FALSE, FALSE, TRUE, TRUE);
}

extern "C" __declspec(dllexport) int sim_lines() {
    Locked lock(g_lock);
    return static_cast<int>(g_lines.size());
}
extern "C" __declspec(dllexport) const char* sim_line(int i) {
    Locked lock(g_lock);
    return i >= 0 && i < static_cast<int>(g_lines.size()) ? g_lines[i].c_str() : nullptr;
}
extern "C" __declspec(dllexport) void sim_unload() {
    for (auto u : g_unloads) u();
    g_unloads.clear();
}
