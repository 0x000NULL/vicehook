// Rows of a plugin's own in the game's pause menu (pauseRowAdd; docs/PLUGINS.md). A row is a copy of the pause list's
// Settings row, put into the list's layout before the game reads it, given the plugin's label once the list is built,
// and when the player picks it the game's own alert page opens with the row's label and text, and the plugin's
// callback runs. Every function and vtable is found by pattern; patterns.cpp says what each one does, as read in the
// 1.0.2.1 exe.
//
// Four game functions are hooked, only once a plugin adds a row: the layout array parser (puts the copies in), the
// widget tree attach (relabels them), a widget's message send (which row has the focus) and the input router (A on our
// row). The labels go through textlabel.cpp's labels. The alert page's button handler closes our page.
//
// The same game alert page is open to plugins on its own (alertOpen): a heading, a body and up to four buttons (pad A, B, X and Y), a
// press kept as a slot for alertPoll. That needs only the alert functions and the button hook, so it does not wait for
// the pause rows' patterns.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "phonelayout.h"

#include <algorithm>
#include <MinHook.h>

#include <intrin.h>  // _ReturnAddress: the plugin that opens a page

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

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
    bool pass;  // pauseRowPass: the press goes on to the game, no page of ours
};
Row g_rows[kRows];
std::recursive_mutex g_lock;
int g_nextId = 1;
std::atomic<int> g_active{0};  // rows in use
bool g_probe;  // ViceHook.ini [debug] pause_probe=1: hooked from the start, and what the parser and attach see is logged
std::atomic<int> g_parses, g_attaches;
std::atomic<int> g_rowGains;  // focus gained by a widget of the pause list's rows: the pause menu opens on the page it was last left on (the map), where Down moves no row

using ParseFn = void (*)(void*, void*, void*);
using AttachFn = void (*)(void*, void*, uint8_t);
using SendFn = void (*)(void*, void*);
using RouteFn = int (*)(void*, void*);
using ButtonFn = void (*)(void*, void*);
ParseFn g_parse;
// The UI resource reader's hook: the file being parsed is known by its size while the call runs
uint64_t (*g_read)(void*, void*, const uint8_t*, int, uint64_t, uint64_t);
thread_local int g_fileSize = 0;  // 0 outside a read
thread_local uint32_t g_fileHead = 0;
thread_local int g_fileHolds = 0;  // bit 0: the buffer holds the Settings row's name, bit 1: its text key (plain text in the file)
int g_reads = 0;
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
bool g_layoutHasRows;  // a row went into the pause layout: every list the game builds from it needs its row relabelled, not only the first
int g_focused = -1;
bool g_listNew;  // the last list found was not the one before it
void* g_listNode;  // the pause list's panel when it was last found (a pointer to compare, never followed outside the probe)
uint64_t g_page;  // our alert page's handle, 0 when none
// pauseMenuClose from a row's function: only noted here, and sent by hkRoute after the function has returned. Set for the
// length of that function and on its thread only, so a note can never close a later menu.
thread_local bool t_inRowFn = false, t_closeAsked = false;
std::atomic<bool> g_closeSent{false};  // a close went out from another thread: the focus we know of may be of a menu that is gone
ULONGLONG g_pageClosedAt;  // when the page last closed (tick): the A that closed it can reach the list's router too, and must not open the page again

// ---- alert pages of plugins (alertOpen)
constexpr int kPages = 8, kButtons = 5, kMaxButtons = 4;  // kButtons: the game's record holds 5 labels; no pad button was found for the fifth (A, B, X, Y are the four)
constexpr uint32_t kAlertBase = 0x56484130;  // "VHA0": page N's heading label is kAlertBase + N * 8, its button labels follow (+1 to +5)
struct Page {
    int id;  // 0: free
    HMODULE module;
    uint64_t handle;  // the game's handle of the page as last pushed
    bool up;          // the game still holds it (a press closes it)
    int pressed;      // slot of the last press, 1 to 4, 0 none
    int count;        // buttons
    std::string heading, body, button[kButtons];
};
Page g_pages[kPages];
int g_nextPage = 1;
bool g_alertHooked;
ULONGLONG g_alertTried;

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
        // The parsed nodes don't carry the row's name, so the file says it: the layout is in a read of an RBF0 buffer that holds the row's name and its
        // text key (the pause menu's own file; read once, at the first pause open of a session; probe on 2026-12-19).
        if (g_fileHolds != 3) return false;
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
// Research (B12 try 1): does the parser object know which file it parses? pause_menu/screens/root/pause_menu_main has hash64
// 5e9d2ab23d800c3a and joaat ec2120be (vicerpf info). For the first 40 layouts of 7 or 8 children, the parser's first 0x200 bytes and
// 0x80 bytes behind each pointer in its first 0x100 are searched for either value, and the answer is logged with the offsets.
int g_parserDumps = 0;
// The game's code is in larp's image, not the exe: the module that holds ui_parse_array
void* gameImageBase() {
    void* base = nullptr;
    RtlPcToFileHeader(pattern(P_UI_PARSE_ARRAY).at, &base);
    return base;
}
struct FnSeen { uint64_t begin; int seen, outer, inner; };
FnSeen g_fn[96];
int g_fnN = 0;
void scanFor(const uint8_t* p, size_t len, const char* where, char* hits, size_t cap) {
    constexpr uint64_t k64 = 0x5E9D2AB23D800C3Aull;
    constexpr uint32_t k32 = 0xEC2120BE;
    for (size_t o = 0; o + 4 <= len; o += 4) {
        const size_t n = strlen(hits);
        if (n + 48 >= cap) return;
        if (*reinterpret_cast<const uint32_t*>(p + o) == k32) snprintf(hits + n, cap - n, " %s+%zX=joaat", where, o);
        if (o + 8 <= len && *reinterpret_cast<const uint64_t*>(p + o) == k64) snprintf(hits + strlen(hits), cap - strlen(hits), " %s+%zX=hash64", where, o);
    }
}
// 0: not a layout of 7 or 8 children (or enough dumps), 1: searched, -1: unreadable, -2: faulted. No C++ objects here: it has a __try.
int probeParserRaw(void* parser, void* element, int* children, char* hits, size_t cap, char* words, size_t wcap) {
    __try {
        int n = 0;
        for (void* c = firstChild(element); c && n < 12; c = at<void*>(c, kNextSibling)) n++;
        *children = n;
        if ((n != 7 && n != 8) || !parser) return 0;
        if (g_parserDumps >= 40) return 2;  // counted by file size only
        g_parserDumps++;
        const uint8_t* pp = static_cast<const uint8_t*>(parser);
        if (IsBadReadPtr(pp, 0x200)) return -1;
        scanFor(pp, 0x200, "p", hits, cap);
        for (size_t o = 0; o < 0x100; o += 8) {
            const uintptr_t q = *reinterpret_cast<const uintptr_t*>(pp + o);
            if (q > 0x10000 && q < 0x7FFFFFFFFFFF && !IsBadReadPtr(reinterpret_cast<void*>(q), 0x80)) {
                char where[24];
                snprintf(where, sizeof(where), "p[%zX]->", o);
                scanFor(reinterpret_cast<const uint8_t*>(q), 0x80, where, hits, cap);
            }
        }
        void* frames[62];
        const USHORT nf = CaptureStackBackTrace(1, 62, frames, nullptr);  // who called ui_parse_array, outwards
        const uintptr_t base = reinterpret_cast<uintptr_t>(gameImageBase());
        for (USHORT i = 0; i < nf; i++) {
            DWORD64 image = 0;
            const auto rf = RtlLookupFunctionEntry(reinterpret_cast<DWORD64>(frames[i]), &image, nullptr);
            if (!rf || image != base) continue;  // the game image's own functions only
            const DWORD64 begin = image + rf->BeginAddress;
            int k = 0;
            for (; k < g_fnN; k++) if (g_fn[k].begin == begin) break;
            if (k == g_fnN && g_fnN < 96) g_fn[g_fnN++] = {begin, 0, 0, 0};
            if (k < g_fnN) g_fn[k].seen++, g_fn[k].outer = g_fn[k].outer > i ? g_fn[k].outer : i, g_fn[k].inner = g_fn[k].seen == 1 ? i : (g_fn[k].inner < i ? g_fn[k].inner : i);
        }
        if (g_parserDumps <= 0)
            for (int i = 0; i < 16; i++) {
                const size_t w = strlen(words);
                snprintf(words + w, wcap - w, " %016llX", static_cast<unsigned long long>(*reinterpret_cast<const uint64_t*>(pp + 8 * i)));
            }
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}
void probeParser(void* parser, void* element) {
    char hits[1500] = "", words[600] = "";
    int n = 0;
    const int r = probeParserRaw(parser, element, &n, hits, sizeof(hits), words, sizeof(words));
    if (!r) return;
    if (r == 2 || r == 1) {  // 7 or 8 children: which file's read is it in? A line the first time for each size, and for pause_menu_main's every time
        static int sizes[32], counts[32], sizeN = 0;
        int k = 0;
        for (; k < sizeN; k++) if (sizes[k] == g_fileSize) break;
        if (k == sizeN && sizeN < 32) sizes[sizeN] = g_fileSize, counts[sizeN++] = 0;
        if (k < 32) counts[k]++;
        if ((k == sizeN - 1 && counts[k] == 1) || g_fileSize == 106766)
            vhLog("pause probe: a layout of %d children (%p) in a read of %d bytes (head %08X, holds %d), the %d%s of that size", n, element, g_fileSize, g_fileHead, g_fileHolds, k < 32 ? counts[k] : 0, k < 32 ? (counts[k] == 1 ? "st" : "th") : "");
        if (g_fileHolds) vhLog("pause probe: THIS layout of %d children (%p) is in a read that holds the Settings row (holds %d)", n, element, g_fileHolds);
        if (r == 2) return;
    }
    if (r == -1) return vhLog("pause probe: parser %p (element %p, %d children) unreadable", parser, element, n);
    if (r == -2) return vhLog("pause probe: reading the parser faulted");
    vhLog("pause probe: parse %d parser %p element %p, %d children, in a read of %d bytes: %s", g_parserDumps, parser, element, n, g_fileSize, hits[0] ? hits : " neither value found");
    if (words[0]) vhLog("pause probe: parser words:%s", words);
    if (g_parserDumps == 40) {  // every function the 40 stacks passed through, with how many stacks and how far out; the first bytes for patterns
        const uintptr_t base = reinterpret_cast<uintptr_t>(gameImageBase());
        for (int k = 0; k < g_fnN; k++) {
            char b[200];
            const uint8_t* p = reinterpret_cast<const uint8_t*>(g_fn[k].begin);
            snprintf(b, sizeof(b), "pause probe: fn game+%llX in %d of 40 stacks, depth %d to %d: %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X",
                     static_cast<unsigned long long>(g_fn[k].begin - base), g_fn[k].seen, g_fn[k].inner, g_fn[k].outer, p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11], p[12], p[13], p[14], p[15], p[16], p[17], p[18], p[19]);
            vhLog("%s", b);
        }
    }
}
std::atomic<bool> g_phoneScroll{false};  // edit the phone's home screen
// Every UI resource read: while it runs the size of the file is known, and in probe mode the first 120 are logged with their first bytes.
uint64_t hkRead(void* loader, void* out, const uint8_t* buf, int size, uint64_t a5, uint64_t a6) {
    const int was = g_fileSize, wasHolds = g_fileHolds;
    const uint32_t wasHead = g_fileHead;
    g_fileHolds = 0;
    g_fileSize = size;
    g_fileHead = 0;
    if (buf && size >= 16 && !IsBadReadPtr(buf, 16)) g_fileHead = *reinterpret_cast<const uint32_t*>(buf);
    if ((g_hooked || g_probe) && buf && size >= 32 && size < (64 << 20) && !IsBadReadPtr(buf, static_cast<size_t>(size)) && *reinterpret_cast<const uint32_t*>(buf) == 0x30464252) {  // an RBF0 file keeps its names as text
        const char* b = reinterpret_cast<const char*>(buf);
        const char* end = b + size;
        if (std::search(b, end, kSettingsName, kSettingsName + sizeof(kSettingsName) - 1) != end) g_fileHolds |= 1;
        if (std::search(b, end, kSettingsKey, kSettingsKey + sizeof(kSettingsKey) - 1) != end) g_fileHolds |= 2;
        if (g_fileHolds && g_probe) vhLog("pause probe: a read of %d bytes (head %02X%02X%02X%02X) holds %s%s", size, buf[0], buf[1], buf[2], buf[3],
                                          g_fileHolds & 1 ? "the Settings row's name " : "", g_fileHolds & 2 ? "its text key" : "");
    }
    if (g_probe && g_reads < 120 && buf && size >= 16 && !IsBadReadPtr(buf, 16)) {
        g_reads++;
        vhLog("pause probe: read %d size %d head %02X %02X %02X %02X %02X %02X %02X %02X%s", g_reads, size, buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7],
              size == 106766 ? "  <- pause_menu_main's size" : "");
    }
    // The phone's home screen: the game gets an edited copy that scrolls. It parses the bytes within the call and keeps none.
    std::vector<uint8_t> edited;
    if (g_phoneScroll && buf && size > 0 && size < (1 << 20) && !IsBadReadPtr(buf, static_cast<size_t>(size)) && phonelayout::maybeHome(buf, static_cast<size_t>(size))) {
        const char* why = phonelayout::makeScroll(buf, static_cast<size_t>(size), edited);
        if (why) edited.clear(), vhLog("phone: the home screen's layout is left as it is (%s)%s", why, why == phonelayout::kScrollsAlready ? "" : ", so it does not scroll");
        else vhLog("phone: the home screen scrolls (its layout edited as the game read it, %d bytes to %d)", size, static_cast<int>(edited.size()));
    }
    const uint64_t r = edited.empty() ? g_read(loader, out, buf, size, a5, a6) : g_read(loader, out, edited.data(), static_cast<int>(edited.size()), a5, a6);
    g_fileSize = was, g_fileHead = wasHead, g_fileHolds = wasHolds;
    return r;
}
void hkParse(void* parser, void* element, void* dest) {
    const int wanted = g_active.load();
    g_parses++;
    if (g_probe && element) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        probeParser(parser, element);
    }
    if ((wanted || g_probe) && !g_off && element) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        bool seen = false;
        for (int i = 0; i < g_sourceN; i++) seen |= g_sources[i] == element;
        if (!seen && probeAndInsert(element, wanted)) {
            g_sources[g_sourceN++ % 8] = element;
            if (g_sourceN > 8) g_sourceN = 8;
            g_inserted++;
            g_layoutHasRows = true;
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
        g_listNew = node != g_listNode;
        g_listNode = node;
        for (auto& row : g_rows) row.widget = nullptr;
        int k = 0;
        for (int i = 6; i < r; i++) {
            while (k < kRows && !g_rows[k].id) k++;
            if (k >= kRows) break;
            // a row of a list built just now still has the Settings label (it is relabelled), one of a list seen before has ours
            if (hasLabel(rows[i], kSettingsLabel, 0, kTextBase + k + 1) || hasLabel(rows[i], kTextBase + k + 1, 0, 0)) g_rows[k].widget = rows[i];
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
// Research (B12 try 7, pause_probe only): what a focus message's row carries. The first text label in a subtree, 0 for none.
uint32_t firstLabel(void* node, int* budget, int depth) {
    if (!node || depth > 8 || --*budget < 0) return 0;
    void* vt = at<void*>(node, 0);
    if (vt == g_vtText1 || vt == g_vtText2) return at<uint32_t>(node, kLabel);
    if (!g_isPanel(node)) return 0;
    const uint32_t n = at<uint32_t>(node, kChildCount);
    void** kids = at<void**>(node, kChildren);
    for (uint32_t i = 0; i < n && i < 16 && kids; i++)
        if (const uint32_t l = firstLabel(kids[i], budget, depth + 1)) return l;
    return 0;
}
void dumpListGuarded(const char* when) {
    __try {
        void* list = g_listNode;
        if (!list) {
            vhLog("pause probe: %s: no list recorded", when);
            return;
        }
        const uint32_t n = at<uint32_t>(list, kChildCount);
        void** kids = at<void**>(list, kChildren);
        vhLog("pause probe: %s: list %p has %u children", when, list, n);
        for (uint32_t i = 0; i < n && i < 16 && kids; i++) {
            int budget = 256;
            void* k = kids[i];
            vhLog("pause probe:   child %u: %p vt %p%s label %08X", i, k, k ? at<void*>(k, 0) : nullptr, k && at<void*>(k, 0) == g_vtRow ? " (row)" : "",
                  k ? firstLabel(k, &budget, 0) : 0u);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("pause probe: %s: reading the list faulted", when);
    }
}
// Walked only while rows went into a layout and the list they made hasn't been found yet
void hkAttach(void* node, void* root, uint8_t first) {
    static ULONGLONG saidAt;
    g_attaches++;
    if ((g_active.load() || g_probe) && GetTickCount64() - saidAt > 2000) {
        saidAt = GetTickCount64();
        vhLog("pause rows: %d layout arrays parsed, %d attaches; layouts with 6/7/8 children %d/%d/%d; with the Settings label %d; layouts given a row and not yet found as a list %d",
              g_parses.load(), g_attaches.load(), g_probes[6], g_probes[7], g_probes[8], g_labelled, g_inserted);
    }
    if ((g_inserted || g_layoutHasRows) && !g_off && root) {
        // The game builds the pause list again from its layout a few seconds after it opens (seen as a second batch of attaches), and the
        // copy of our row in the new list has the Settings label again: each list built gets the walk, not only the first.
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        if (relabelGuarded(root)) {
            int found = 0;
            for (auto& r : g_rows) found += r.id && r.widget;
            static int said;
            if (g_listNew && said++ < 12) vhLog("pause rows: the pause list has %d of our %d rows", found, g_active.load());
            g_sourceN = 0, g_inserted = 0;
            if (g_listNew) g_focused = -1;  // a new list: the focus starts again
            if (g_probe && g_listNew) dumpListGuarded("found");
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
void rowProbe(void* widget, bool in) {
    static int logged;
    if (logged >= 100) return;
    bool row = false;
    __try {
        row = widget && at<void*>(widget, 0) == g_vtRow;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (!row) return;
    logged++;
    __try {
        int budget = 256;
        const uint32_t label = firstLabel(widget, &budget, 0);
        void* parent = at<void*>(widget, 0x78);
        int idx = -1;
        uint32_t pn = 0;
        if (parent) {
            pn = at<uint32_t>(parent, kChildCount);
            void** kids = at<void**>(parent, kChildren);
            for (uint32_t i = 0; i < pn && i < 64 && kids; i++)
                if (kids[i] == widget) {
                    idx = static_cast<int>(i);
                    break;
                }
        }
        vhLog("pause probe: focus %s a row %p: label %08X (ours %08X, Settings %08X); parent %p with %u children, the row is child %d; list %p", in ? "in to" : "out of", widget, label,
              static_cast<uint32_t>(kTextBase + 1), static_cast<uint32_t>(kSettingsLabel), parent, pn, idx, g_listNode);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("pause probe: reading a focused row faulted");
    }
    if (in && (logged == 1 || logged % 8 == 0)) dumpListGuarded("at a focus");
}
// Research (B12 try 5): what reaches our row. Every message sent to a row's widget, and the first focus messages with the widget's parent chain.
void sendProbe(void* widget, void* message, void* vt) {
    static int focusMsgs = 0, kinds = 0;
    static void* seen[16];
    if (vt == g_vtFocusIn || vt == g_vtFocusOut) rowProbe(widget, vt == g_vtFocusIn);
    bool ours = false;
    for (int i = 0; i < kRows; i++) ours |= g_rows[i].id && g_rows[i].widget == widget;
    if (ours && kinds < 16) {  // each kind of message our row widget gets, once
        bool known = false;
        for (int k = 0; k < kinds; k++) known |= seen[k] == vt;
        if (!known) {
            seen[kinds++] = vt;
            vhLog("pause probe: a new kind of message vt %p%s reaches OUR row widget %p", vt, vt == g_vtFocusIn ? " (focus in)" : vt == g_vtFocusOut ? " (focus out)" : vt == g_vtAccept ? " (accept)" : "", widget);
        }
    }
    if ((vt == g_vtFocusIn || vt == g_vtFocusOut) && focusMsgs < 60) {
        focusMsgs++;
        void* chain[6] = {widget};
        __try {
            for (int i = 1; i < 6; i++) chain[i] = chain[i - 1] ? at<void*>(chain[i - 1], 0x78) : nullptr;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        bool inRow = false;
        for (int i = 0; i < 6; i++)
            for (int r = 0; r < kRows; r++) inRow |= chain[i] && g_rows[r].id && g_rows[r].widget == chain[i];
        if (focusMsgs == 1 && g_rows[0].widget) {  // once: how our recorded row widget relates to what the focus goes to
            void* mine = g_rows[0].widget;
            __try {
                void* mp = at<void*>(mine, 0x78);
                void* mp2 = mp ? at<void*>(mp, 0x78) : nullptr;
                void* kidsP = at<void*>(mine, kChildren);
                vhLog("pause probe: our row widget %p: vt %p, parent %p (vt %p), grandparent %p, %u children, children array %p; the focused widget %p: vt %p; a parent %p: vt %p, children %u",
                      mine, at<void*>(mine, 0), mp, mp ? at<void*>(mp, 0) : nullptr, mp2, at<uint32_t>(mine, kChildCount), kidsP, widget, at<void*>(widget, 0), chain[1],
                      chain[1] ? at<void*>(chain[1], 0) : nullptr, chain[1] ? at<uint32_t>(chain[1], kChildCount) : 0u);
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                vhLog("pause probe: reading our row widget faulted");
            }
        }
        vhLog("pause probe: %s to widget %p (parents %p %p %p %p %p), in OUR row: %d (our row widget %p)", vt == g_vtFocusIn ? "focus in" : "focus out", widget, chain[1], chain[2], chain[3], chain[4],
              chain[5], inRow, g_rows[0].widget);
    }
}
// Whether a row widget (a focus message's target) holds a text widget with LABEL: false for anything else, and for a pointer that can't be read.
// hasLabel with a budget: a focus message comes at every step of the menu and must never walk far
bool holdsLabel(void* node, uint32_t label, int* budget, int depth) {
    if (!node || depth > 8 || --*budget < 0) return false;  // as deep as hasLabel found the text
    void* vt = at<void*>(node, 0);
    if ((vt == g_vtText1 || vt == g_vtText2) && at<uint32_t>(node, kLabel) == label) return true;
    if (!g_isPanel(node)) return false;
    const uint32_t n = at<uint32_t>(node, kChildCount);
    void** kids = at<void**>(node, kChildren);
    for (uint32_t i = 0; i < n && i < 16 && kids; i++)
        if (holdsLabel(kids[i], label, budget, depth + 1)) return true;
    return false;
}
bool rowCarries(void* widget, uint32_t label) {
    __try {
        int budget = 256;
        return widget && at<void*>(widget, 0) == g_vtRow && holdsLabel(widget, label, &budget, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void hkSend(void* widget, void* message) {
    if (g_probe && message) {
        void* vtp = vtableGuarded(message);
        if (vtp) sendProbe(widget, message, vtp);
    }
    if (g_active.load() && message) {
        void* vt = vtableGuarded(message);
        if (vt && (vt == g_vtFocusIn || vt == g_vtFocusOut)) {
            if (vt == g_vtFocusIn && vtableGuarded(widget) == g_vtRow) g_rowGains++;
            // The pause list is built again from its layout as the menu is used, so the row widget recorded when the list was found isn't the one
            // that gets the focus (probe 2026-12-19: 14 different widgets in 5 s, none the recorded one). A row is ours when its own text is the label
            // we gave it, so that is looked at when the focus message comes.
            int which = -1;
            for (int i = 0; i < kRows && which < 0; i++)
                if (g_rows[i].id && rowCarries(widget, kTextBase + static_cast<uint32_t>(i) + 1)) which = i;  // read-only, outside the lock
            if (which >= 0) {
                std::lock_guard<std::recursive_mutex> lock(g_lock);
                if (vt == g_vtFocusIn) g_focused = which, g_closeSent = false;
                else if (g_focused == which) g_focused = -1;
            } else if (vt == g_vtFocusIn && vtableGuarded(widget) == g_vtRow) {
                // Another row of the list has the focus now (after our page closes the game puts it back on Settings, with no focus-out for
                // our row): an A must open that row, not ours.
                std::lock_guard<std::recursive_mutex> lock(g_lock);
                g_focused = -1;
            }
        }
    }
    g_send(widget, message);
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
constexpr uint32_t kAppPause = 0x01C46AD2;  // "pause_menu"
void closeDropFocus() {  // the game's UI thread: after a close from another thread, once the menu has gone, no row has the focus
    if (g_closeSent.load() && gamePausedNow() == 0) g_closeSent = false, g_focused = -1;
}
// An A while the menu goes after a close from another thread: the row still has its focus, but there is no menu to pick in.
// A close that the game did not take leaves the menu open, and then a pick works as always.
bool pickTooLate() { return g_closeSent.load() && gameScreenOpen(kAppPause) == 0; }
bool closeSend();
void closePageOff();
// Runs a row's function. True: it asked for the menu to close, and did not fault
bool rowFnAsksClose(VhPauseRowFn fn, int id, void* ctx, HMODULE module) {
    t_inRowFn = true, t_closeAsked = false;
    const bool ran = pauseRowCall(fn, id, ctx, module);
    const bool asked = ran && t_closeAsked;
    t_inRowFn = false, t_closeAsked = false;
    return asked;
}
bool rowClose() {  // the pick asked for the close: g_lock is not held here, as the game may close the menu inside the call
    g_focused = -1;
    closePageOff();
    return closeSend();
}
int hkRoute(void* router, void* event) {
    closeDropFocus();
    if (g_probe && g_page && event) {  // research (B12): what the router sees while our page is up
        static int seen;
        if (seen++ < 40)
            vhLog("pause probe: router event vt %p while our page %llX is up (accept vt %p)", vtableGuarded(event), static_cast<unsigned long long>(g_page), g_vtAccept);
    }
    if (g_active.load() && event && g_focused >= 0 && !g_off) {
        if (vtableGuarded(event) == g_vtAccept) {
            VhPauseRowFn fn = nullptr;
            void* ctx = nullptr;
            HMODULE module = nullptr;
            int id = 0;
            bool mine = false;
            const bool late = pickTooLate();
            {
                std::lock_guard<std::recursive_mutex> lock(g_lock);
                Row& r = g_rows[g_focused];
                if (r.id) {
                    mine = true;
                    void* mgr = g_alertManager();
                    if (g_page) {
                        // Our page is up and the A still comes to the list: the page is not taking input (seen on a slower PC, where its
                        // Back never fired), so this A is its Back. The row is not picked again and its function does not run again.
                        if (g_probe) vhLog("pause probe: an accept reached the router with our page %llX up: closing it", static_cast<unsigned long long>(g_page));
                        if (mgr) g_alertRemove(mgr, g_page);
                        g_page = 0;
                        g_pageClosedAt = GetTickCount64();
                    } else if (GetTickCount64() - g_pageClosedAt < 500) {
                        // The A that closed the page (its Back) comes to the list as well, after the page has gone: it opened the page again.
                        // Taken as that A: nothing opens and the row's function does not run.
                        if (g_probe) vhLog("pause probe: an accept reached the router just after the page closed: ignored");
                    } else if (late) {
                        if (g_probe) vhLog("pause probe: an accept reached the router while the menu closes: ignored");
                    } else {
                        id = r.id, fn = r.fn, ctx = r.ctx, module = r.module;
                        r.opened++;
                        if (g_probe) vhLog("pause probe: row %d picked", id);
                    }
                }
            }
            if (id) {
                // The function runs first, so that it can call pauseRowPass for this press; then the page opens, or the press goes on
                if (fn && rowFnAsksClose(fn, id, ctx, module)) return rowClose(), 1;  // no page, and the press goes no further
                bool pass = false;
                {
                    std::lock_guard<std::recursive_mutex> lock(g_lock);
                    for (int i = 0; i < kRows; i++) {
                        Row& r = g_rows[i];
                        if (r.id != id) continue;  // gone (the function removed it): no page
                        pass = r.pass;
                        void* mgr = g_alertManager();
                        if (!pass && !g_page && mgr) g_page = pushGuarded(mgr, kTextBase + i + 1, r.body);
                        if (g_probe) vhLog("pause probe: row %d %s, our page %llX", id, pass ? "passed on to the game" : "page opened", static_cast<unsigned long long>(g_page));
                    }
                }
                if (pass) return g_route(router, event);  // the copied Settings row's own action runs: the game's Settings
            }
            if (mine) return 1;  // the copied Settings row's own action does not run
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
void removeRaw(void* mgr, uint64_t handle);
// What the payload of a press holds after the handle (a dword at +0x10): a number of the game's own for the button, the same on every press of it.
// Read in the 2026-12-20 probes, the same on pages of other handles and labels: pad A 0xBECD815A, B 0x946F81F8, X 0x2C7A6CD3, Y 0x8980CFAB. LB, RB, LT, RT and
// the d-pad's Up gave no press on a page of four; the fifth button of the record has no pad button found, so a page takes four.
constexpr uint32_t kPressDword[kButtons] = {0xBECD815A, 0x946F81F8, 0x2C7A6CD3, 0x8980CFAB, 0};
int buttonGuarded(void* payload) {  // the dword after the handle in the button's payload
    __try {
        return static_cast<int>(at<uint32_t>(payload, 0x10));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool pageHeld(void* manager, uint64_t handle) {  // the game's page table (entries of 0x58 bytes, count at +0x14, table at +0x18)
    __try {
        const uint32_t n = at<uint32_t>(manager, 0x14);
        const uint8_t* e = at<const uint8_t*>(manager, 0x18);
        for (uint32_t i = 0; e && i < n && i < 256; i++, e += 0x58)
            if (*reinterpret_cast<const uint64_t*>(e) == handle) return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return false;
}
void entryDump(void* manager, uint64_t handle, char* out, size_t cap) {  // research (B12): the page's 0x58-byte record as hex, and the payload's 0x18 bytes
    out[0] = 0;
    __try {
        const uint32_t n = at<uint32_t>(manager, 0x14);
        const uint8_t* e = at<const uint8_t*>(manager, 0x18);
        for (uint32_t i = 0; e && i < n && i < 256; i++, e += 0x58) {
            if (*reinterpret_cast<const uint64_t*>(e) != handle) continue;
            size_t w = 0;
            for (int k = 0; k < 0x58 && w + 3 < cap; k++) w += snprintf(out + w, cap - w, "%02X%s", e[k], (k & 7) == 7 ? " " : "");
            return;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
void payloadDump(void* payload, char* out, size_t cap) {
    out[0] = 0;
    __try {
        const uint8_t* p = static_cast<const uint8_t*>(payload);
        size_t w = 0;
        for (int k = 0; k < 0x18 && w + 3 < cap; k++) w += snprintf(out + w, cap - w, "%02X%s", p[k], (k & 7) == 7 ? " " : "");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
void hkButton(void* manager, void* payload) {
    const uint64_t handle = payload ? handleGuarded(payload) : 0;
    const int button = handle ? buttonGuarded(payload) : -1;
    if (g_probe && handle) {
        char entry[256], load[96];
        entryDump(manager, handle, entry, sizeof(entry)), payloadDump(payload, load, sizeof(load));
        vhLog("pause probe: alert button: handle %llX (ours %llX) button dword %d; payload %s; entry %s", static_cast<unsigned long long>(handle),
              static_cast<unsigned long long>(g_page), button, load, entry);
    }
    if (handle && handle == g_page) {
        g_page = 0;
        g_pageClosedAt = GetTickCount64();
        g_alertRemove(manager, handle);
        return;
    }
    int slot = -1;
    bool pressed = false;
    if (handle) {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        for (int i = 0; i < kPages; i++) {
            Page& p = g_pages[i];
            if (!p.id || p.handle != handle) continue;
            slot = i;
            for (int k = 0; k < p.count; k++)
                if (kPressDword[k] && static_cast<uint32_t>(button) == kPressDword[k]) p.pressed = k + 1, pressed = true;
            break;
        }
    }
    g_button(manager, payload);  // a press always goes on to the game
    if (slot >= 0) {
        // The game keeps a page after a press (its record's flag byte is 0 for a page pushed this way), so a press of a button of the page closes it here
        bool held = pageHeld(manager, handle);
        if (pressed && held) removeRaw(manager, handle), held = false;
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        if (g_pages[slot].handle == handle) g_pages[slot].up = held;
    }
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
};

// The alert page's own functions and its button hook: all that alertOpen needs, and what the rows' page rests on (g_hookLock held)
bool installAlertHooks() {
    if (g_alertHooked) return true;
    const std::string need = patternNeed({P_ALERT_MANAGER, P_ALERT_PUSH, P_ALERT_REMOVE, P_ALERT_BUTTON});
    if (!need.empty()) return vhLog("alert pages: %s", need.c_str()), false;
    void* const target = pattern(P_ALERT_BUTTON).at;
    const MH_STATUS s = MH_CreateHook(target, reinterpret_cast<void*>(&hkButton), reinterpret_cast<void**>(&g_button));
    if (s != MH_OK) return vhLog("alert pages: hooking the button handler failed (%s)", MH_StatusToString(s)), false;  // tried again later
    if (MH_EnableHook(target) != MH_OK) return MH_RemoveHook(target), false;
    g_alertManager = reinterpret_cast<void* (*)()>(pattern(P_ALERT_MANAGER).at);
    g_alertPush = reinterpret_cast<uint64_t (*)(void*, uint32_t, const char*, const void*, uint8_t, uint32_t)>(pattern(P_ALERT_PUSH).at);
    g_alertRemove = reinterpret_cast<void (*)(void*, uint64_t)>(pattern(P_ALERT_REMOVE).at);
    textLabelSetFor(nullptr, kBackText, "Back", true);  // the pause row's page button, and the button of a page given none
    g_alertHooked = true;
    vhLog("alert pages: ready");
    return true;
}
bool ensureAlertHooks() {
    // "Back" again: it was refused, or taken off, while [text] labels=0 (the same text a second time changes nothing)
    if (g_alertHooked) return textLabelSetFor(nullptr, kBackText, "Back", true), true;
    std::lock_guard<std::mutex> lock(g_hookLock);
    if (g_alertHooked) return true;
    const ULONGLONG now = GetTickCount64();
    if (g_alertTried && now - g_alertTried < 5000) return false;
    g_alertTried = now;
    return installAlertHooks();
}

// The UI file reader's hook, for the phone's home screen from the start and for the pause rows (g_hookLock held)
bool installReadHook() {
    static bool on = false;
    if (on) return true;
    void* const target = pattern(P_UI_READ_RESOURCE).at;
    const MH_STATUS s = MH_CreateHook(target, reinterpret_cast<void*>(&hkRead), reinterpret_cast<void**>(&g_read));
    if (s != MH_OK) return vhLog("ui files: hooking the reader failed (%s)", MH_StatusToString(s)), false;  // tried again later
    if (MH_EnableHook(target) != MH_OK) return MH_RemoveHook(target), false;
    return on = true;
}

bool installHooks() {
    const std::string need = patternNeed({P_UI_PARSE_ARRAY, P_UI_COPY_ELEMENT, P_UI_INSERT_AFTER, P_UI_ATTACH, P_UI_SEND,
                                          P_UI_ROUTE, P_UI_IS_PANEL, P_TEXT_LOOKUP, P_ALERT_MANAGER, P_ALERT_PUSH,
                                          P_ALERT_REMOVE, P_ALERT_BUTTON, P_VT_UI_ROW, P_VT_FOCUS_IN, P_VT_FOCUS_OUT,
                                          P_VT_ACCEPT, P_VT_TEXT1, P_VT_TEXT2, P_UI_READ_RESOURCE});
    if (!need.empty()) return turnOff(need.c_str()), false;
    if (!installAlertHooks() || !installReadHook()) return false;
    g_copy = reinterpret_cast<void* (*)(void*)>(pattern(P_UI_COPY_ELEMENT).at);
    g_insertAfter = reinterpret_cast<void (*)(void*, void*)>(pattern(P_UI_INSERT_AFTER).at);
    g_isPanel = reinterpret_cast<void* (*)(void*)>(pattern(P_UI_IS_PANEL).at);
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
// The plugin a row, tab or page belongs to: the one CODE is in, its function or the place that called. A call that is a
// function's last statement may be a jump, and then CODE is in ViceHook, which called that function: the plugin it is
// running counts. ViceHook's own stay its own.
HMODULE ownerOf(const void* code) {
    const HMODULE m = moduleOf(code);
    if (m != moduleOf(&g_off)) return m;
    const HMODULE plugin = callbackModule();
    return plugin ? plugin : m;
}
bool textOk(const char* t, size_t max) {
    if (!t || strlen(t) >= max) return false;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(t); *p; p++)
        if (*p < 0x20 || *p == 0x7F) return false;
    return true;
}
bool bodyOk(const char* t, size_t max) {  // a page's body may break lines
    if (!t || !*t || strlen(t) >= max) return false;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(t); *p; p++)
        if ((*p < 0x20 && *p != '\n') || *p == 0x7F) return false;
    return true;
}
bool splitButtons(const char* s, std::string* out, int* n) {  // one label per line, 1 to 4, 1 to 63 bytes each
    *n = 0;
    std::string rest = s;
    if (!rest.empty() && rest.back() == '\n') rest.pop_back();
    size_t from = 0;
    for (;;) {
        const size_t nl = rest.find('\n', from);
        std::string line = rest.substr(from, nl == std::string::npos ? nl : nl - from);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (*n == kMaxButtons || line.empty() || !textOk(line.c_str(), 64)) return false;
        out[(*n)++] = line;
        if (nl == std::string::npos) return true;
        from = nl + 1;
    }
}
uint64_t pushRaw(void* mgr, uint32_t heading, const char* body, const uint32_t* labels) {
    struct Buttons {
        uint32_t labels[5];
        uint8_t hold, pad[3];
    } b;
    memcpy(b.labels, labels, sizeof(b.labels)), b.hold = 0, memset(b.pad, 0, sizeof(b.pad));
    static_assert(sizeof(Buttons) == 0x18, "the game's alert button record");
    __try {
        return g_alertPush(mgr, heading, body, &b, 0, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("alert pages: the game faulted opening a page");
        return 0;
    }
}
void removeRaw(void* mgr, uint64_t handle) {  // a handle the game does not hold changes nothing
    __try {
        g_alertRemove(mgr, handle);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("alert pages: the game faulted closing a page");
    }
}
uint64_t pushPage(int i) {  // g_lock held: the page's labels, then the page; its handle, 0 if the game would not take it
    const Page& p = g_pages[i];
    const uint32_t base = kAlertBase + static_cast<uint32_t>(i) * 8;
    uint32_t labels[kButtons] = {};
    textLabelSetFor(nullptr, base, p.heading.c_str(), true);
    for (int k = 0; k < kButtons; k++) {
        if (k < p.count)
            textLabelSetFor(nullptr, base + 1 + k, p.button[k].c_str(), true), labels[k] = base + 1 + k;
        else
            textLabelClearFor(base + 1 + k);
    }
    void* mgr = g_alertManager();
    return mgr ? pushRaw(mgr, base, p.body.c_str(), labels) : 0;
}
void freePage(int i) {  // g_lock held
    Page& p = g_pages[i];
    if (g_alertHooked && p.handle) {
        void* mgr = g_alertManager();
        if (mgr) removeRaw(mgr, p.handle);
    }
    const uint32_t base = kAlertBase + static_cast<uint32_t>(i) * 8;
    for (int k = 0; k <= kButtons; k++) textLabelClearFor(base + k);
    p = Page{};
}
int findPage(int id) {  // g_lock held
    if (id)
        for (int i = 0; i < kPages; i++)
            if (g_pages[i].id == id) return i;
    return -1;
}

// ---- tabs of plugins in the Settings screen (settingsSectionAdd). The screen's object keeps its tabs in a collection that one
// function fills each time the screen opens, with eight calls of AddCategory (the stock tabs). Ours are added after that function
// returns, each with a label of ours (kSectionText + slot, set with textLabelSetFor: the fourth argument is the text the tab shows) and
// the Gameplay tab's third argument, whose job is not known. A tab shows the
// next time the screen opens. Offsets (build 1.0.2.1): the collection at +0xED8 (count: its vtable +0x78), the current tab's index at +0x1B6C.
constexpr int kSections = 4;
constexpr uint32_t kSectionText = 0x56485330;  // "VHS0": section N's label; its key is kSectionKey + N
constexpr uint32_t kSectionKey = 0x56485340;
constexpr uint32_t kTabToken = 0x1723E64B;  // the third argument the Gameplay tab is made with (the fourth, 0x614B2D9F, is its text: try 1 showed it)
constexpr uint32_t kTabStyle = 0xE4DF46D5;  // the layout style six of the eight stock tabs are made with
constexpr size_t kTabCollection = 0xED8, kTabCurrent = 0x1B6C;
struct Section {
    int id;  // 0: free
    HMODULE module;
};
Section g_sections[kSections];
int g_nextSection = 1;
using TabsFn = void (*)(void*);
using AddTabFn = void (*)(void*, const uint32_t*, uint32_t, uint32_t, uint32_t);
TabsFn g_tabs;
AddTabFn g_addTab;
bool g_tabHooked;
ULONGLONG g_tabTried;
std::atomic<int> g_tabsBuilt, g_tabsAdded, g_tabsNow;  // screens built, tabs of ours added, tabs in the collection after the last build
std::atomic<void*> g_screen;                            // the screen object of the last build (read only, never followed after it closes)

bool addTabGuarded(void* screen, uint32_t key, uint32_t label) {
    __try {
        g_addTab(screen, &key, kTabToken, label, kTabStyle);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
int tabCountGuarded(void* screen) {
    __try {
        void* const coll = static_cast<uint8_t*>(screen) + kTabCollection;
        auto count = reinterpret_cast<uint32_t (*)(void*)>((*static_cast<void***>(coll))[0x78 / 8]);
        return static_cast<int>(count(coll));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
int tabCurrentGuarded(void* screen) {
    __try {
        return *reinterpret_cast<volatile int*>(static_cast<uint8_t*>(screen) + kTabCurrent);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}
void hkTabs(void* screen) {
    g_tabs(screen);
    g_screen = screen;
    g_tabsBuilt++;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (int i = 0; i < kSections; i++) {
        if (!g_sections[i].id) continue;
        if (addTabGuarded(screen, kSectionKey + i, kSectionText + i)) g_tabsAdded++;
        else vhLog("settings tabs: adding the tab of section %d faulted", g_sections[i].id);
    }
    g_tabsNow = tabCountGuarded(screen);
}
// B12 rows: a plugin's rows on its tab (settingsRowAdd). The game makes a tab's rows each time the tab is shown. For a tab of ours
// with rows, after the game's builder returns, the rows go into one group (keyed and headed with the tab's label), then the list is
// given its length again the way the builder's end does it for the controls tab (it set the length before it returned). The rows are
// the controls tab's kind (game+0x239E1F0) made plain: +0x24 (the side panel; the controls tab's rows show the controller picture)
// 0, and +0x48 (the kind; 1 opens a controller page on A) ours, with the row's slot in +0x4C, so A on it comes to hkSelect.
using RowsBuildFn = void (*)(void*, const uint32_t*);
using GroupFn = void* (*)(void*, const uint32_t*);
using RowAddFn = void (*)(void*, uint32_t, uint32_t, uint32_t);
using GroupShownFn = uint32_t (*)(void*);
using RowsCountFn = void (*)(void*, uint32_t);
using RowsNotifyFn = void (*)(void*, uint32_t, uint32_t);
using SelectFn = void (*)(void*);
using RowAtFn = void (*)(void*, uint32_t, uint32_t*, uint32_t*);
constexpr uint32_t kRowKind = 0x56485230;  // "VHR0": the kind of our rows; the game's own are small numbers
constexpr int kSetRows = 16;
constexpr uint32_t kRowText = 0x56485430;  // "VHT0": row slot N's label
struct SetRow {
    int id;       // 0: free
    int section;  // the slot of its tab in g_sections
    HMODULE module;
    VhSettingsRowFn fn;
    void* ctx;
};
SetRow g_setRows[kSetRows];
int g_nextSetRow = 1;
bool g_rowsReady;
RowsBuildFn g_rowsBuild;
GroupFn g_group;
RowAddFn g_rowAdd;
GroupShownFn g_groupShown;
RowsCountFn g_rowsCount;
RowsNotifyFn g_rowsNotify;
SelectFn g_select;
RowAtFn g_rowAt;
std::atomic<int> g_rowPicks, g_lastPick{-1};
std::atomic<int> g_rowBuilds, g_rowsMade, g_rowsPlain;
void rowsDrop(int section, HMODULE module) {  // g_lock held: the rows of a tab slot (-1: any) or of a plugin (null: any)
    for (int r = 0; r < kSetRows; r++)
        if (g_setRows[r].id && (section < 0 || g_setRows[r].section == section) && (!module || g_setRows[r].module == module))
            textLabelClearFor(kRowText + r), g_setRows[r] = SetRow{};
}
// Adds the rows of slots SLOTS[0..N) to the tab's group (heading: the tab's label). The rows the game says show, or -1 on a fault or a
// row that isn't laid out as known (it then keeps the controls tab's kind).
int rowsAddGuarded(void* source, uint32_t heading, const int* slots, int n) {
    __try {
        const uint32_t key[2] = {heading, 0};
        void* const group = g_group(source, key);
        if (!group) return -1;
        auto* const g = static_cast<uint8_t*>(group);
        for (int k = 0; k < n; k++) {
            const uint32_t label = kRowText + slots[k];
            g_rowAdd(group, label, 0, 0);
            const uint32_t c = *reinterpret_cast<uint32_t*>(g + 4);  // the new row is the group's last (+4 count, +8 row pointers)
            uint8_t** const rows = *reinterpret_cast<uint8_t***>(g + 8);
            if (!c || !rows || *reinterpret_cast<uint32_t*>(rows[c - 1] + 0x1C) != label) return -1;
            *reinterpret_cast<uint32_t*>(rows[c - 1] + 0x24) = 0;
            *reinterpret_cast<uint32_t*>(rows[c - 1] + 0x48) = kRowKind;
            *reinterpret_cast<uint32_t*>(rows[c - 1] + 0x4C) = static_cast<uint32_t>(slots[k]);
            g_rowsPlain++;
        }
        const uint32_t shown = g_groupShown(group);
        // As the builder's end does it for the controls tab: lines = shown + 2 (the group's own lines), passed as lines - 1.
        g_rowsCount(source, shown + 1);
        g_rowsNotify(static_cast<uint8_t*>(source) + 0x228, shown, 0);
        return static_cast<int>(shown);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
void hkRowsBuild(void* source, const uint32_t* tab) {
    g_rowsBuild(source, tab);
    g_rowBuilds++;
    const uint32_t k = tab ? *tab : 0;
    if (k < kSectionKey || k >= kSectionKey + kSections) return;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    const int i = static_cast<int>(k - kSectionKey);
    if (!g_sections[i].id) return;
    int slots[kSetRows], n = 0;
    for (int r = 0; r < kSetRows; r++)
        if (g_setRows[r].id && g_setRows[r].section == i) slots[n++] = r;
    if (!n) return;
    const int shown = rowsAddGuarded(source, kSectionText + i, slots, n);
    if (shown > 0) g_rowsMade += shown;
    else if (shown < 0) vhLog("settings rows: adding the rows of section %d faulted", g_sections[i].id);
    else vhLog("settings rows: the rows of section %d do not show", g_sections[i].id);
}
// The slot of our row that has the focus, or -1 (another row, or a fault).
int64_t pickedGuarded(void* screen) {
    __try {
        uint32_t kind = 0, value = ~0u;
        g_rowAt(static_cast<uint8_t*>(screen) + 0x1008, *reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(screen) + 0x1B70), &kind, &value);
        return kind == kRowKind ? value : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
void hkSelect(void* screen) {
    const int64_t v = g_rowAt ? pickedGuarded(screen) : -1;
    if (v < 0) return g_select(screen);
    g_rowPicks++, g_lastPick = static_cast<int>(v);  // A on our row never goes on to the game (it would open a controller page)
    SetRow r{};
    {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        if (v < kSetRows) r = g_setRows[v];
    }
    if (r.id && r.fn) pauseRowCall(r.fn, r.id, r.ctx, r.module);
}
void selectHook() {
    const std::string need = patternNeed({P_SETTINGS_SELECT, P_SETTINGS_ROW_AT});
    if (!need.empty()) return vhLog("settings rows: picks off: %s", need.c_str()), void();
    g_rowAt = reinterpret_cast<RowAtFn>(pattern(P_SETTINGS_ROW_AT).at);
    void* const target = pattern(P_SETTINGS_SELECT).at;
    if (MH_CreateHook(target, reinterpret_cast<void*>(&hkSelect), reinterpret_cast<void**>(&g_select)) != MH_OK)
        return vhLog("settings rows: picks off: hooking A failed"), void();
    if (MH_EnableHook(target) != MH_OK) return MH_RemoveHook(target), vhLog("settings rows: picks off: hooking A failed"), void();
}
void rowsHook() {
    const std::string need = patternNeed({P_SETTINGS_ROWS_BUILD, P_SETTINGS_GROUP, P_SETTINGS_ROW_ADD,
                                              P_SETTINGS_GROUP_SHOWN, P_SETTINGS_ROWS_COUNT, P_SETTINGS_ROWS_NOTIFY});
    if (!need.empty()) return vhLog("settings rows: %s", need.c_str()), void();
    g_group = reinterpret_cast<GroupFn>(pattern(P_SETTINGS_GROUP).at);
    g_rowAdd = reinterpret_cast<RowAddFn>(pattern(P_SETTINGS_ROW_ADD).at);
    g_groupShown = reinterpret_cast<GroupShownFn>(pattern(P_SETTINGS_GROUP_SHOWN).at);
    g_rowsCount = reinterpret_cast<RowsCountFn>(pattern(P_SETTINGS_ROWS_COUNT).at);
    g_rowsNotify = reinterpret_cast<RowsNotifyFn>(pattern(P_SETTINGS_ROWS_NOTIFY).at);
    void* const target = pattern(P_SETTINGS_ROWS_BUILD).at;
    if (MH_CreateHook(target, reinterpret_cast<void*>(&hkRowsBuild), reinterpret_cast<void**>(&g_rowsBuild)) != MH_OK)
        return vhLog("settings rows: hooking the row builder failed"), void();
    if (MH_EnableHook(target) != MH_OK) return MH_RemoveHook(target), vhLog("settings rows: hooking the row builder failed"), void();
    selectHook();
    g_rowsReady = true;
    vhLog("settings rows: ready (picks %s)", g_select ? "on" : "off");
}
bool installTabHooks() {  // g_hookLock held
    if (g_tabHooked) return true;
    const std::string need = patternNeed({P_SETTINGS_TABS, P_SETTINGS_ADD_TAB});
    if (!need.empty()) return vhLog("settings tabs: %s", need.c_str()), false;
    void* const target = pattern(P_SETTINGS_TABS).at;
    const MH_STATUS s = MH_CreateHook(target, reinterpret_cast<void*>(&hkTabs), reinterpret_cast<void**>(&g_tabs));
    if (s != MH_OK) return vhLog("settings tabs: hooking the tab function failed (%s)", MH_StatusToString(s)), false;  // tried again later
    if (MH_EnableHook(target) != MH_OK) return MH_RemoveHook(target), false;
    g_addTab = reinterpret_cast<AddTabFn>(pattern(P_SETTINGS_ADD_TAB).at);
    rowsHook();
    g_tabHooked = true;
    vhLog("settings tabs: ready");
    return true;
}
bool ensureTabHooks() {
    if (g_tabHooked) return true;
    std::lock_guard<std::mutex> lock(g_hookLock);
    if (g_tabHooked) return true;
    const ULONGLONG now = GetTickCount64();
    if (g_tabTried && now - g_tabTried < 5000) return false;
    g_tabTried = now;
    return installTabHooks();
}
void sectionsDrop(HMODULE module) {  // g_lock held
    for (int i = 0; i < kSections; i++)
        if (g_sections[i].id && g_sections[i].module == module) rowsDrop(i, nullptr), textLabelClearFor(kSectionText + i), g_sections[i] = Section{};
    rowsDrop(-1, module);
}
}  // namespace

bool pauseRowCall(void (*fn)(int id, void* ctx), int id, void* ctx, HMODULE module) {  // no C++ objects here (__try)
    const HMODULE was = t_rowModule;
    bool ran = false;
    t_rowModule = module;
    __try {
        fn(id, ctx);
        ran = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vhLog("pause rows: the callback of row %d faulted", id);
        pluginFaultLater(module);
    }
    t_rowModule = was;
    return ran;
}

namespace {
// Screens that open on top of the pause menu and have a Back of their own. Closed from under them, the pause menu would leave
// them, or the game's request to be paused, behind.
constexpr struct { uint32_t app; const char* what; } kAppsOnTop[] = {
    {0xB16658E1, "Save Game or Load Game is open"}, {0x8646B488, "the map is open"}, {0x72417E17, "Settings is open"},
    {0xD18A333E, "Help is open"},                   {0x40F57733, "Progress is open"},
};
std::atomic<bool> g_closeOff{false};  // the game's close faulted once: not called again

bool closeSend() {  // no C++ objects here (__try)
    __try {
        reinterpret_cast<void (*)(uint32_t, uint8_t)>(pattern(P_UI_CLOSE_APP).at)(kAppPause, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_closeOff = true;
        vhLog("pauseMenuClose: the game faulted closing the pause menu: off until the game starts again");
        return false;
    }
}
void closePageOff() {  // the page of a pause row goes before the menu does; pages of alertOpen belong to their plugins and stay
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    void* const mgr = g_page && g_alertManager ? g_alertManager() : nullptr;
    if (mgr) removeRaw(mgr, g_page), g_page = 0, g_pageClosedAt = GetTickCount64();
}
int closeRefuse(const char* why) {  // the same reason again within 5 seconds is not logged: a plugin may ask every frame
    static std::mutex lock;
    static std::string last;
    static ULONGLONG at = 0;
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> hold(lock);
    if (last != why || now - at >= 5000) vhLog("pauseMenuClose: refused: %s", why), last = why, at = now;
    return -1;
}
bool jobRuns(EnginePattern p) { return *reinterpret_cast<const volatile int*>(pattern(p).at) == 1; }
// 1: the menu may be closed now, else pauseMenuClose's answer. The game searches its list of screens with no lock. The list
// changes when the game reads its data files, so it is searched only while something pauses the game and nothing loads: the
// plain fields, good on any thread, are asked first. The read is guarded.
int closeCheck() {
    if (g_closeOff.load()) return closeRefuse("the game faulted closing the pause menu before");
    const std::string need = patternNeed({P_UI_CLOSE_APP, P_UI_APP_OPEN, P_PAUSE_SAVE_JOB, P_PAUSE_LOAD_JOB, P_LOADING_SCREEN,
                                          P_PAUSED_SCRIPT, P_PAUSED_SCREEN, P_PAUSE_REQUEST});
    if (!need.empty()) return closeRefuse(need.c_str());
    if (gameLoadingNow() != 0) return closeRefuse("the game is loading");
    if (gamePausedNow() == 0) return 0;
    if (jobRuns(P_PAUSE_SAVE_JOB)) return closeRefuse("a save is running");
    if (jobRuns(P_PAUSE_LOAD_JOB)) return closeRefuse("a load is running");
    const int open = gameScreenOpen(kAppPause);
    if (open < 0) return closeRefuse("the game did not say whether the pause menu is open");
    if (!open) return 0;
    for (const auto& a : kAppsOnTop)
        if (gameScreenOpen(a.app) != 0) return closeRefuse(a.what);  // no answer refuses too
    return 1;
}
}  // namespace

VH_API int pauseMenuClose(void) {
    const int may = closeCheck();
    if (may != 1) return may;
    if (t_inRowFn) return t_closeAsked = true, 1;  // sent when the row's function has returned
    closePageOff();
    g_closeSent = true;
    if (closeSend()) return 1;
    g_closeSent = false;
    return -1;
}
bool pauseRowPickForTest(VhPauseRowFn fn, void* ctx, int* focused) {
    g_focused = 0;
    const bool sent = !pickTooLate() && rowFnAsksClose(fn, 1, ctx, nullptr) && rowClose();
    *focused = g_focused;
    g_focused = -1;
    return sent;
}

std::string pauseRowLine(int id) {
    VhPauseRowInfo in{};
    if (!pauseRowInfo(id, &in)) return "pauserow " + std::to_string(id) + ": no such row";
    char b[192];
    snprintf(b, sizeof(b), "pauserow %d: ready %d list %d focus %d opened %d page %d rowgains %d", id, in.ready, in.inList, in.focused,
             in.opened, in.pageOpen, g_rowGains.load());
    return b;
}

// From the start, as the game reads the phone's home screen once, on its way into the world.
void phoneScrollStart() {
    if (!patternNeed({P_UI_READ_RESOURCE}).empty()) return vhLog("phone: this game build's UI file reader is not known, so the home screen does not scroll");
    std::lock_guard<std::mutex> lock(g_hookLock);
    g_phoneScroll = true;  // before the hook: the first read may be the one
    installReadHook();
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
    for (int i = 0; i < kPages; i++)
        if (g_pages[i].id && g_pages[i].module == module) freePage(i);
    sectionsDrop(module);
}

std::string settingsTabLine() {
    int sections = 0;
    {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        for (const Section& s : g_sections) sections += s.id != 0;
    }
    void* const screen = g_screen;
    char b[200];
    snprintf(b, sizeof(b), "settingstab: ready %d sections %d built %d added %d tabs %d current %d rowbuilds %d rowsmade %d rowsplain %d rowpicks %d lastpick %d", g_tabHooked ? 1 : 0, sections,
             g_tabsBuilt.load(), g_tabsAdded.load(), g_tabsNow.load(), screen ? tabCurrentGuarded(screen) : -3, g_rowBuilds.load(), g_rowsMade.load(),
             g_rowsPlain.load(), g_rowPicks.load(), g_lastPick.load());
    return b;
}

VH_API int settingsSectionAdd(const char* label) {
    if (!textOk(label, 64) || !*label) return vhLog("settingsSectionAdd: a label is 1 to 63 bytes, no control characters"), 0;
    const HMODULE m = ownerOf(_ReturnAddress());
    if (!ensureTabHooks()) return vhLog("settingsSectionAdd: Settings tabs are not ready (see above in ViceHook.log)"), 0;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (int i = 0; i < kSections; i++) {
        if (g_sections[i].id) continue;
        g_sections[i] = Section{g_nextSection++, m};
        textLabelSetFor(nullptr, kSectionText + i, label, true);
        return g_sections[i].id;
    }
    return vhLog("settingsSectionAdd: the Settings screen takes %d tabs of plugins, all in use", kSections), 0;
}
VH_API BOOL settingsSectionRemove(int id) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (int i = 0; i < kSections; i++)
        if (id && g_sections[i].id == id) return rowsDrop(i, nullptr), textLabelClearFor(kSectionText + i), g_sections[i] = Section{}, TRUE;
    return FALSE;
}
VH_API int settingsRowAdd(int section, const char* label, VhSettingsRowFn fn, void* ctx) {
    if (!textOk(label, 64) || !*label) return vhLog("settingsRowAdd: a label is 1 to 63 bytes, no control characters"), 0;
    const HMODULE m = ownerOf(fn ? reinterpret_cast<const void*>(fn) : _ReturnAddress());
    if (!ensureTabHooks()) return vhLog("settingsRowAdd: Settings tabs are not ready (see above in ViceHook.log)"), 0;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (!g_rowsReady) return vhLog("settingsRowAdd: Settings rows are not ready on this game build (see above in ViceHook.log)"), 0;
    int s = -1;
    for (int i = 0; i < kSections; i++)
        if (section && g_sections[i].id == section) s = i;
    if (s < 0) return vhLog("settingsRowAdd: there is no tab with id %d", section), 0;
    for (int r = 0; r < kSetRows; r++) {
        if (g_setRows[r].id) continue;
        g_setRows[r] = SetRow{g_nextSetRow++, s, m, fn, ctx};
        textLabelSetFor(nullptr, kRowText + r, label, true);
        return g_setRows[r].id;
    }
    return vhLog("settingsRowAdd: the Settings screen takes %d rows of plugins, all in use", kSetRows), 0;
}
VH_API BOOL settingsRowRemove(int id) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (int r = 0; r < kSetRows; r++)
        if (id && g_setRows[r].id == id) return textLabelClearFor(kRowText + r), g_setRows[r] = SetRow{}, TRUE;
    return FALSE;
}

VH_API int pauseRowAdd(const char* label, const char* text, VhPauseRowFn fn, void* ctx) {
    if (!textOk(label, sizeof(Row::label)) || !*label) return vhLog("pauseRowAdd: a label is 1 to 127 bytes, no control characters"), 0;
    if (text && !textOk(text, sizeof(Row::body))) return vhLog("pauseRowAdd: the text is up to 511 bytes, no control characters"), 0;
    const HMODULE m = ownerOf(fn ? reinterpret_cast<const void*>(fn) : _ReturnAddress());
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    if (g_off) return vhLog("pauseRowAdd: pause rows are off (ViceHook.log says why)"), 0;
    for (auto& r : g_rows) {
        if (r.id) continue;
        r = Row{};
        r.id = g_nextId++, r.module = m, r.fn = fn, r.ctx = ctx;
        snprintf(r.label, sizeof(r.label), "%s", label);
        snprintf(r.body, sizeof(r.body), "%s", text ? text : "");
        textLabelSetFor(nullptr, kTextBase + static_cast<uint32_t>(&r - g_rows) + 1, r.label, true);  // the row's label (textlabel.cpp)
        textLabelSetFor(nullptr, kBackText, "Back", true);  // its page's button, again: [text] labels=0 may have taken it off since the hooks went in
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
VH_API BOOL pauseRowPass(int id, BOOL pass) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (auto& r : g_rows)
        if (id && r.id == id) return r.pass = pass != FALSE, TRUE;
    return FALSE;
}
VH_API BOOL pauseRowInfo(int id, VhPauseRowInfo* out) {
    if (!out || !id) return FALSE;
    {
        std::lock_guard<std::recursive_mutex> lock(g_lock);
        bool known = false;
        for (const Row& r : g_rows) known |= r.id == id;
        if (!known) return FALSE;  // an id that isn't a row must not put the hooks in
    }
    ensureHooks();
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    for (int i = 0; i < kRows; i++) {
        const Row& r = g_rows[i];
        if (!id || r.id != id) continue;
        out->ready = g_hooked && !g_off;
        out->inList = r.widget != nullptr;
        out->focused = g_focused == i && !(g_closeSent.load() && gamePausedNow() == 0);
        out->opened = r.opened;
        out->pageOpen = g_page != 0;
        return TRUE;
    }
    return FALSE;
}

// ---- alert pages of plugins. alertOpen(heading, body, buttons): the game's alert page with the plugin's own text, buttons
// one per line. Each page has its own labels (kAlertBase + slot * 8), so two pages never share a handle. A press goes on to
// the game, which closes the page, and the slot is kept for alertPoll: nothing here calls into the plugin.
VH_API int alertOpen(const char* heading, const char* body, const char* buttons) {
    if (!textOk(heading, 128) || !*heading) return vhLog("alertOpen: the heading is 1 to 127 bytes, no control characters"), 0;
    if (!bodyOk(body, 4096)) return vhLog("alertOpen: the text is 1 to 4095 bytes, no control characters but line breaks"), 0;
    std::string b[kButtons];
    int n = 0;
    if (buttons && *buttons) {
        if (!splitButtons(buttons, b, &n)) return vhLog("alertOpen: the buttons are 1 to 4 lines of 1 to 63 bytes, no control characters"), 0;
    } else {
        b[0] = "Back", n = 1;  // none given: a page the player can close
    }
    const HMODULE m = ownerOf(_ReturnAddress());
    if (!ensureAlertHooks()) return vhLog("alertOpen: alert pages are not ready (see above in ViceHook.log)"), 0;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    int slot = -1;
    for (int i = 0; i < kPages && slot < 0; i++)
        if (!g_pages[i].id) slot = i;
    if (slot < 0)  // all in use: the oldest page that a press closed and alertPoll read is no use any more
        for (int i = 0; i < kPages; i++)
            if (!g_pages[i].up && !g_pages[i].pressed && (slot < 0 || g_pages[i].id < g_pages[slot].id)) slot = i;
    if (slot >= 0) {
        const int i = slot;
        if (g_pages[i].id) freePage(i);
        Page& p = g_pages[i];
        p = Page{};
        p.id = g_nextPage++, p.module = m, p.heading = heading, p.body = body, p.count = n;
        for (int k = 0; k < n; k++) p.button[k] = b[k];
        const uint64_t h = pushPage(i);
        if (!h) return freePage(i), vhLog("alertOpen: the game would not take the page"), 0;
        p.handle = h, p.up = true;
        return p.id;
    }
    return vhLog("alertOpen: %d pages are in use, close one first", kPages), 0;
}
// A null heading or buttons keeps what the page has. Shows the page again if a press closed it.
VH_API BOOL alertUpdate(int id, const char* heading, const char* body, const char* buttons) {
    if (heading && (!textOk(heading, 128) || !*heading)) return vhLog("alertUpdate: the heading is 1 to 127 bytes, no control characters"), FALSE;
    if (!bodyOk(body, 4096)) return vhLog("alertUpdate: the text is 1 to 4095 bytes, no control characters but line breaks"), FALSE;
    std::string b[kButtons];
    int n = 0;
    if (buttons && !splitButtons(buttons, b, &n)) return vhLog("alertUpdate: the buttons are 1 to 4 lines of 1 to 63 bytes, no control characters"), FALSE;
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    const int i = findPage(id);
    if (i < 0 || !ensureAlertHooks()) return FALSE;
    Page& p = g_pages[i];
    if (p.handle) {
        void* mgr = g_alertManager();
        if (mgr) removeRaw(mgr, p.handle);
    }
    if (heading) p.heading = heading;
    p.body = body;
    if (buttons) {
        p.count = n;
        for (int k = 0; k < kButtons; k++) p.button[k] = k < n ? b[k] : std::string();
    }
    const uint64_t h = pushPage(i);
    p.handle = h, p.up = h != 0;
    if (!h) vhLog("alertUpdate: the game would not take the page");
    return h != 0;
}
// The slot of the last press (1 to 4, the buttons in order), 0 for none, -1 when there is no such page. A press is taken once.
VH_API int alertPoll(int id) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    const int i = findPage(id);
    if (i < 0) return -1;
    const int s = g_pages[i].pressed;
    g_pages[i].pressed = 0;
    return s;
}
// -1 when there is no such page; else bit 0: the game still holds the page, bit 1: a press is waiting for alertPoll.
VH_API int alertState(int id) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    const int i = findPage(id);
    return i < 0 ? -1 : (g_pages[i].up ? 1 : 0) | (g_pages[i].pressed ? 2 : 0);
}
VH_API BOOL alertClose(int id) {
    std::lock_guard<std::recursive_mutex> lock(g_lock);
    const int i = findPage(id);
    if (i < 0) return FALSE;
    freePage(i);
    return TRUE;
}
