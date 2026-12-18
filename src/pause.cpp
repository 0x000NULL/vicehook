// Rows of a plugin's own in the game's pause menu (pauseRowAdd; docs/PLUGINS.md). A row is a copy of the pause list's
// Settings row, put into the list's layout before the game reads it, given the plugin's label once the list is built,
// and when the player picks it the game's own alert page opens with the row's label and text, and the plugin's
// callback runs. Every function and vtable is found by pattern; patterns.cpp says what each one does, as read in the
// 1.0.2.1 exe.
//
// Four game functions are hooked, only once a plugin adds a row: the layout array parser (puts the copies in), the
// widget tree attach (relabels them), a widget's message send (which row has the focus) and the input router (A on our
// row). The labels go through textlabel.cpp's labels. The alert page's button handler closes our page.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <MinHook.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace {
constexpr int kRows = 4;
constexpr uint32_t kTextBase = 0x56485030;           // "VHP0": row N's label is kTextBase + N + 1
constexpr uint32_t kBackText = kTextBase + 0x10;      // "Back", on our alert page's button
constexpr uint32_t kSettingsLabel = 0x2226FB22;       // the text label of the pause list's Settings row
// Layout source nodes: first child, next sibling, and the flag of a plain value array (its bytes are no children)
constexpr size_t kFirstChild = 0x48, kNextSibling = 0x30, kFlags = 0x1A;
constexpr uint8_t kValueArray = 0x20;
// Widgets: a container's child count and array; a text widget's label hash and the text it resolved
constexpr size_t kChildCount = 0x16C, kChildren = 0x170, kLabel = 0x198, kResolved = 0x190;


struct Row {
    int id;  // 0: free
    HMODULE module;
    VhPauseRowFn fn;
    void* ctx;
    char label[128];
    char body[512];
    void* widget;  // the row in the pause list as last built
    int opened;
};
Row g_rows[kRows];
std::recursive_mutex g_lock;
int g_nextId = 1;
std::atomic<int> g_active{0};  // rows in use
bool g_probe;  // ViceHook.ini [debug] pause_probe=1: hooked from the start, and what the parser and attach see is logged
std::atomic<int> g_parses, g_attaches;

using ParseFn = void (*)(void*, void*, void*);
using AttachFn = void (*)(void*, void*, uint8_t);
using SendFn = void (*)(void*, void*);
using RouteFn = int (*)(void*, void*);
using ButtonFn = void (*)(void*, void*);
ParseFn g_parse;
AttachFn g_attach;
SendFn g_send;
RouteFn g_route;
ButtonFn g_button;
void* (*g_copy)(void*);
void (*g_insertAfter)(void*, void*);
void* (*g_isPanel)(void*);
void* (*g_alertManager)();
uint64_t (*g_alertPush)(void*, uint32_t, const char*, const void*, uint8_t, uint32_t);
void (*g_alertRemove)(void*, uint64_t);
void *g_vtRow, *g_vtFocusIn, *g_vtFocusOut, *g_vtAccept, *g_vtText1, *g_vtText2;

std::mutex g_hookLock;
bool g_hooked, g_off;  // g_off: a fault or a list that wasn't the pause list; off until the game restarts
ULONGLONG g_hookTried;
void* g_sources[8];  // layout elements given rows since the last attach (the parser reads each one twice)
int g_sourceN, g_inserted;
int g_focused = -1;
uint64_t g_page;  // our alert page's handle, 0 when none

void turnOff(const char* why) {
    if (!g_off) vhLog("pause rows: %s; off until the game restarts", why);
    g_off = true;
}

template <class T>
T at(void* p, size_t off) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + off);
}
bool isArray(void* el) { return (at<uint8_t>(el, kFlags) & kValueArray) != 0; }
void* firstChild(void* el) { return isArray(el) ? nullptr : at<void*>(el, kFirstChild); }

// ---- the layout: the pause list's source has 7 children: 6 rows (each with children), Settings the 6th, and a
// panel last. The copies of Settings go in after it.
int g_probes[10];  // layouts the parser read, by child count (9: 9 or more): said in the log at an attach
// Whether the Settings row's label hash is in a node of this subtree: in a node's own bytes, or in the 64 bytes a
// pointer in its first 0x60 bytes points at (a value array's data). Shape alone matched 166 layouts at boot, so the
// copies went into menus that aren't the pause list.
int g_labelled;  // layouts of the pause list's shape that also hold the Settings label
// The layout keeps the row's text key as text (<Text>PM_INDX_SET</Text>, whose joaat is kSettingsLabel): only two
// layouts hold it, pause_menu_main and the options_root_index prefab (vh-reach's reading of data.rpf)
constexpr char kSettingsKey[] = "PM_INDX_SET";
// The row's Name (<Name>PREFAB_List_Item_Settings</Name>), held as text or as its joaat (as written or lower case)
constexpr char kSettingsName[] = "PREFAB_List_Item_Settings";
constexpr uint32_t joaat(const char* t, bool lower) {
    uint32_t h = 0;
    for (; *t; t++) {
        h += static_cast<uint8_t>(lower && *t >= 'A' && *t <= 'Z' ? *t + 32 : *t);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
constexpr uint32_t kNameHash = joaat(kSettingsName, false), kNameHashLower = joaat(kSettingsName, true);
bool holds(const uint8_t* p, size_t n) {
    for (size_t o = 0; o + 4 <= n; o += 4) {
        const uint32_t v = *reinterpret_cast<const uint32_t*>(p + o);
        if (v == kSettingsLabel || v == kNameHash || v == kNameHashLower) return true;
    }
    for (size_t o = 0; o + sizeof(kSettingsKey) <= n; o++)
        if (!memcmp(p + o, kSettingsKey, sizeof(kSettingsKey))) return true;  // with its NUL: not a longer key
    for (size_t o = 0; o + sizeof(kSettingsName) - 1 <= n; o++)
        if (!memcmp(p + o, kSettingsName, sizeof(kSettingsName) - 1)) return true;
    return false;
}
bool hasSettingsLabel(void* node, int depth, int* budget) {
    for (void* c = node; c && --*budget > 0; c = at<void*>(c, kNextSibling)) {
        auto b = static_cast<const uint8_t*>(c);
        if (holds(b, 0x60)) return true;
        for (size_t o = 0; o < 0x60; o += 8) {
            const uintptr_t q = *reinterpret_cast<const uintptr_t*>(b + o);
            if (q > 0x10000 && q < 0x7FFFFFFFFFFF && !IsBadReadPtr(reinterpret_cast<void*>(q), 64) &&
                holds(reinterpret_cast<const uint8_t*>(q), 64))
                return true;
        }
        if (depth > 0 && firstChild(c) && hasSettingsLabel(firstChild(c), depth - 1, budget)) return true;
        if (depth == 4) break;  // the row itself, not its siblings
    }
    return false;
}
bool probeAndInsert(void* element, int wanted) {
    __try {
        void* kids[10];
        int n = 0;
        for (void* c = firstChild(element); c && n < 10; c = at<void*>(c, kNextSibling)) kids[n++] = c;
        g_probes[n > 9 ? 9 : n]++;
        // 7 children: the game's own list. 8 under larp, whose boot patch puts its LARP settings row after Settings
        // (larp-hle settings/pause/resources.rs). Settings is the 6th either way.
        if ((n != 7 && n != 8) || !wanted) return false;
        for (int i = 0; i < 6; i++)
            if (!firstChild(kids[i])) return false;
        int budget = 200;
        if (!hasSettingsLabel(kids[5], 4, &budget)) return false;
        g_labelled++;
        void* prev = kids[5];
        for (int i = 0; i < wanted; i++) {
            void* copy = g_copy(kids[5]);
            if (!copy) return false;
            g_insertAfter(copy, prev);
            prev = copy;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        turnOff("reading a layout faulted");
        return false;
    }
}
void hkParse(void* parser, void* element, void* dest) {
    const int wanted = g_active.load();
    g_parses++;
    if ((wanted || g_probe) && !g_off && element) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        bool seen = false;
        for (int i = 0; i < g_sourceN; i++) seen |= g_sources[i] == element;
        if (!seen && probeAndInsert(element, wanted)) {
            g_sources[g_sourceN++ % 8] = element;
            if (g_sourceN > 8) g_sourceN = 8;
            g_inserted++;
        }
    }
    g_parse(parser, element, dest);
}

// ---- the widgets: find the pause list (6 rows or more, the 6th holding the Settings label) and relabel ours
bool hasLabel(void* node, uint32_t label, int depth, uint32_t relabel) {
    if (depth > 8 || !node) return false;
    void* vt = at<void*>(node, 0);
    bool found = false;
    if ((vt == g_vtText1 || vt == g_vtText2) && at<uint32_t>(node, kLabel) == label) {
        if (relabel) {
            *reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(node) + kLabel) = relabel;
            *reinterpret_cast<void**>(static_cast<uint8_t*>(node) + kResolved) = nullptr;
        }
        found = true;
    }
    if (g_isPanel(node)) {
        const uint32_t n = at<uint32_t>(node, kChildCount);
        void** kids = at<void**>(node, kChildren);
        for (uint32_t i = 0; i < n && i < 512 && kids; i++) found |= hasLabel(kids[i], label, depth + 1, relabel);
    }
    return found;
}
bool findList(void* node, int depth, int* budget) {
    if (!node || depth > 32 || --*budget < 0 || !g_isPanel(node)) return false;
    const uint32_t n = at<uint32_t>(node, kChildCount);
    void** kids = at<void**>(node, kChildren);
    if (!kids || n > 512) return false;
    void* rows[16];
    int r = 0;
    for (uint32_t i = 0; i < n && r < 16; i++)
        if (kids[i] && at<void*>(kids[i], 0) == g_vtRow) rows[r++] = kids[i];
    if (r >= 6 && hasLabel(rows[5], kSettingsLabel, 0, 0)) {
        for (auto& row : g_rows) row.widget = nullptr;
        int k = 0;
        for (int i = 6; i < r; i++) {
            while (k < kRows && !g_rows[k].id) k++;
            if (k >= kRows) break;
            if (hasLabel(rows[i], kSettingsLabel, 0, kTextBase + k + 1)) g_rows[k].widget = rows[i];
            k++;
        }
        return true;
    }
    for (uint32_t i = 0; i < n; i++)
        if (findList(kids[i], depth + 1, budget)) return true;
    return false;
}
bool relabelGuarded(void* root) {
    __try {
        int budget = 4096;
        return findList(root, 0, &budget);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("pause rows: the widget walk faulted; this list is left as it is");
        return false;
    }
}
// Walked only while rows went into a layout and the list they made hasn't been found yet
void hkAttach(void* node, void* root, uint8_t first) {
    static ULONGLONG saidAt;
    g_attaches++;
    if ((g_active.load() || g_probe) && GetTickCount64() - saidAt > 2000) {
        saidAt = GetTickCount64();
        vhLog("pause rows: %d layout arrays parsed, %d attaches; layouts with 6/7/8 children %d/%d/%d; with the Settings label %d; rows went into %d",
              g_parses.load(), g_attaches.load(), g_probes[6], g_probes[7], g_probes[8], g_labelled, g_inserted);
    }
    if (g_inserted && !g_off && root) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        if (relabelGuarded(root)) {
            int found = 0;
            for (auto& r : g_rows) found += r.id && r.widget;
            vhLog("pause rows: the pause list has %d of our %d rows", found, g_active.load());
            g_sourceN = 0, g_inserted = 0, g_focused = -1;
        }
    }
    g_attach(node, root, first);
}

// ---- focus and A: the focus messages say which row has it; A on ours opens its page and runs the plugin's callback
void* vtableGuarded(void* p) {
    __try {
        return at<void*>(p, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
void hkSend(void* widget, void* message) {
    if (g_active.load() && message) {
        void* vt = vtableGuarded(message);
        if (vt && (vt == g_vtFocusIn || vt == g_vtFocusOut)) {
            std::lock_guard<std::recursive_mutex> lock(g_lock);
            for (int i = 0; i < kRows; i++)
                if (g_rows[i].id && g_rows[i].widget == widget) {
                    if (vt == g_vtFocusIn) g_focused = i;
                    else if (g_focused == i) g_focused = -1;
                }
        }
    }
    g_send(widget, message);
}
void callGuarded(VhPauseRowFn fn, int id, void* ctx, HMODULE module) {
    __try {
        fn(id, ctx);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("pause rows: the callback of row %d faulted", id);
        pluginFaultLater(module);
    }
}
uint64_t pushGuarded(void* mgr, uint32_t heading, const char* body) {
    struct Buttons {
        uint32_t labels[5];
        uint8_t hold, pad[3];
    } buttons{{kBackText, 0, 0, 0, 0}, 0, {}};
    static_assert(sizeof(Buttons) == 0x18, "the game's alert button record");
    __try {
        return g_alertPush(mgr, heading, body, &buttons, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        turnOff("opening the alert page faulted");
        return 0;
    }
}
int hkRoute(void* router, void* event) {
    if (g_active.load() && event && g_focused >= 0 && !g_off) {
        if (vtableGuarded(event) == g_vtAccept) {
            VhPauseRowFn fn = nullptr;
            void* ctx = nullptr;
            HMODULE module = nullptr;
            int id = 0;
            {
                std::lock_guard<std::recursive_mutex> lock(g_lock);
                Row& r = g_rows[g_focused];
                if (r.id) {
                    id = r.id, fn = r.fn, ctx = r.ctx, module = r.module;
                    r.opened++;
                    void* mgr = g_alertManager();
                    if (mgr && !g_page) g_page = pushGuarded(mgr, kTextBase + g_focused + 1, r.body);
                }
            }
            if (id) {
                if (fn) callGuarded(fn, id, ctx, module);
                return 1;  // the copied Settings row's own action never runs
            }
        }
    }
    return g_route(router, event);
}
uint64_t handleGuarded(void* payload) {
    __try {
        return at<uint64_t>(payload, 8);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
void hkButton(void* manager, void* payload) {
    const uint64_t handle = payload ? handleGuarded(payload) : 0;
    if (handle && handle == g_page) {
        g_page = 0;
        g_alertRemove(manager, handle);
        return;
    }
    g_button(manager, payload);
}


struct Target {
    EnginePattern p;
    void* detour;
    void** orig;
};
const Target kTargets[] = {
    {P_UI_PARSE_ARRAY, reinterpret_cast<void*>(&hkParse), reinterpret_cast<void**>(&g_parse)},
    {P_UI_ATTACH, reinterpret_cast<void*>(&hkAttach), reinterpret_cast<void**>(&g_attach)},
    {P_UI_SEND, reinterpret_cast<void*>(&hkSend), reinterpret_cast<void**>(&g_send)},
    {P_UI_ROUTE, reinterpret_cast<void*>(&hkRoute), reinterpret_cast<void**>(&g_route)},
    {P_ALERT_BUTTON, reinterpret_cast<void*>(&hkButton), reinterpret_cast<void**>(&g_button)},
};

bool installHooks() {
    const std::string need = patternNeed({P_UI_PARSE_ARRAY, P_UI_COPY_ELEMENT, P_UI_INSERT_AFTER, P_UI_ATTACH, P_UI_SEND,
                                          P_UI_ROUTE, P_UI_IS_PANEL, P_TEXT_LOOKUP, P_ALERT_MANAGER, P_ALERT_PUSH,
                                          P_ALERT_REMOVE, P_ALERT_BUTTON, P_VT_UI_ROW, P_VT_FOCUS_IN, P_VT_FOCUS_OUT,
                                          P_VT_ACCEPT, P_VT_TEXT1, P_VT_TEXT2});
    if (!need.empty()) return turnOff(need.c_str()), false;
    textLabelSetFor(nullptr, kBackText, "Back");  // our alert page's button
    g_copy = reinterpret_cast<void* (*)(void*)>(pattern(P_UI_COPY_ELEMENT).at);
    g_insertAfter = reinterpret_cast<void (*)(void*, void*)>(pattern(P_UI_INSERT_AFTER).at);
    g_isPanel = reinterpret_cast<void* (*)(void*)>(pattern(P_UI_IS_PANEL).at);
    g_alertManager = reinterpret_cast<void* (*)()>(pattern(P_ALERT_MANAGER).at);
    g_alertPush = reinterpret_cast<uint64_t (*)(void*, uint32_t, const char*, const void*, uint8_t, uint32_t)>(pattern(P_ALERT_PUSH).at);
    g_alertRemove = reinterpret_cast<void (*)(void*, uint64_t)>(pattern(P_ALERT_REMOVE).at);
    g_vtRow = pattern(P_VT_UI_ROW).at, g_vtFocusIn = pattern(P_VT_FOCUS_IN).at, g_vtFocusOut = pattern(P_VT_FOCUS_OUT).at;
    g_vtAccept = pattern(P_VT_ACCEPT).at, g_vtText1 = pattern(P_VT_TEXT1).at, g_vtText2 = pattern(P_VT_TEXT2).at;
    int made = 0;
    for (const Target& t : kTargets) {
        const MH_STATUS s = MH_CreateHook(pattern(t.p).at, t.detour, t.orig);
        if (s != MH_OK) {
            vhLog("pause rows: hooking %s failed (%s)", pattern(t.p).name, MH_StatusToString(s));
            break;
        }
        made++;
    }
    bool ok = made == static_cast<int>(sizeof(kTargets) / sizeof(kTargets[0]));
    for (int i = 0; ok && i < made; i++) ok = MH_EnableHook(pattern(kTargets[i].p).at) == MH_OK;
    if (!ok) {
        for (int i = 0; i < made; i++) MH_DisableHook(pattern(kTargets[i].p).at), MH_RemoveHook(pattern(kTargets[i].p).at);
        return false;  // tried again later: MinHook may not run yet
    }
    vhLog("pause rows: ready (%d hooks)", made);
    return true;
}
bool ensureHooks() {
    if (g_hooked) return true;
    std::lock_guard<std::mutex> lock(g_hookLock);
    if (g_hooked || g_off) return g_hooked;
    const ULONGLONG now = GetTickCount64();
    if (g_hookTried && now - g_hookTried < 5000) return false;
    g_hookTried = now;
    g_hooked = installHooks();
    return g_hooked;
}
bool textOk(const char* t, size_t max) {
    if (!t || strlen(t) >= max) return false;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(t); *p; p++)
        if (*p < 0x20 || *p == 0x7F) return false;
    return true;
}
}  // namespace

std::string pauseRowLine(int id) {
    VhPauseRowInfo in{};
    if (!pauseRowInfo(id, &in)) return "pauserow " + std::to_string(id) + ": no such row";
    char b[160];
    snprintf(b, sizeof(b), "pauserow %d: ready %d list %d focus %d opened %d page %d", id, in.ready, in.inList, in.focused,
             in.opened, in.pageOpen);
    return b;
}

void pauseProbeStart() {
    g_probe = true;
    vhLog("pause rows: [debug] pause_probe=1: hooked from the start, the parser and attach logged");
    ensureHooks();
}

void pauseDrop(HMODULE module) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (auto& r : g_rows)
        if (r.id && r.module == module)
            textLabelClearFor(kTextBase + static_cast<uint32_t>(&r - g_rows) + 1), r.id = 0, r.fn = nullptr, r.widget = nullptr, g_active--;
}

VH_API int pauseRowAdd(const char* label, const char* text, VhPauseRowFn fn, void* ctx) {
    if (!textOk(label, sizeof(Row::label)) || !*label) return vhLog("pauseRowAdd: a label is 1 to 127 bytes, no control characters"), 0;
    if (text && !textOk(text, sizeof(Row::body))) return vhLog("pauseRowAdd: the text is up to 511 bytes, no control characters"), 0;
    HMODULE m = nullptr;
    if (fn)
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(fn), &m);
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (g_off) return vhLog("pauseRowAdd: pause rows are off (ViceHook.log says why)"), 0;
    for (auto& r : g_rows) {
        if (r.id) continue;
        r = Row{};
        r.id = g_nextId++, r.module = m, r.fn = fn, r.ctx = ctx;
        snprintf(r.label, sizeof(r.label), "%s", label);
        snprintf(r.body, sizeof(r.body), "%s", text ? text : "");
        textLabelSetFor(nullptr, kTextBase + static_cast<uint32_t>(&r - g_rows) + 1, r.label);  // the row's label (textlabel.cpp)
        g_active++;
        ensureHooks();
        return r.id;
    }
    return vhLog("pauseRowAdd: the pause menu takes %d rows of plugins, all in use", kRows), 0;
}
VH_API BOOL pauseRowRemove(int id) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (auto& r : g_rows)
        if (id && r.id == id)
            return textLabelClearFor(kTextBase + static_cast<uint32_t>(&r - g_rows) + 1), r.id = 0, r.fn = nullptr, r.widget = nullptr, g_active--, TRUE;
    return FALSE;
}
VH_API BOOL pauseRowInfo(int id, VhPauseRowInfo* out) {
    if (!out) return FALSE;
    ensureHooks();
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (int i = 0; i < kRows; i++) {
        const Row& r = g_rows[i];
        if (!id || r.id != id) continue;
        out->ready = g_hooked && !g_off;
        out->inList = r.widget != nullptr;
        out->focused = g_focused == i;
        out->opened = r.opened;
        out->pageOpen = g_page != 0;
        return TRUE;
    }
    return FALSE;
}
