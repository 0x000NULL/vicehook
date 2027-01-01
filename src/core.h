#pragma once
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

void vhLog(const char* fmt, ...);
// The last 512 log lines (each cut to 2048 bytes), numbered from 1: those after AFTER go into OUT. Returns the last number.
uint64_t logHistory(uint64_t after, std::vector<std::pair<uint64_t, std::string>>* out);
// visehost.cpp: VISE plugins (an .asi exporting vise_plugin_init). viseLoad is false for any other module.
bool viseLoad(HMODULE module, const char* name);
void viseUnload(HMODULE module);    // before the module goes: its vise_plugin_shutdown, then its callbacks
void viseFreed(HMODULE module);   // after FreeLibrary: its slot can be used again
const void* viseHostOf(HMODULE module);  // tests: the vise_host_api_v1 that module got
bool viseIsPlugin(HMODULE module);        // module is a loaded VISE plugin (any thread, takes no lock)
// shvihost.cpp: ScriptHook VI plugins (an .asi exporting shvi_plugin_load). shviLoad is false for any other module.
bool shviLoad(HMODULE module, const char* name);
void shviUnload(HMODULE module);    // before the module goes: its shvi_plugin_unload, then its callbacks
bool scriptKill(void (*main)());    // the script running MAIN ends at its next wait
bool eventEmitFrom(const char* name, const char* json, HMODULE skip);  // eventEmit, not delivered to SKIP's subscriptions
bool inputBlocked(uint32_t what);   // a VH_BLOCK_* is held now (ViceMenu open holds the keyboard)
bool overlayClientSize(float* w, float* h);  // the game window's client area in pixels; false before it is found
void overlaySizeForTest(float w, float h);  // tests: overlayClientSize answers this (0: the real window)

// core.cpp
struct NativeInfo {
    uint64_t id;
    const char* name;
    const char* params;  // one letter per parameter: i int, h hash, f float, b bool, a any, e entity, v vector3
    const char* ret;     // "" none, a parameter letter, or "cN" for N raw cells
    const char* confidence;
};
struct NativeContext {
    uint64_t* args;
    uint64_t* ret;
    int32_t argc;
    int32_t retc;
};
using Handler = void (*)(NativeContext*);
const NativeInfo* nativeInfo(uint64_t id);
const NativeInfo* nativeByName(const std::string& upper);
const NativeInfo* nativeTable(size_t* count);
void* nativeHandler(uint64_t id);  // the bound handler (hooks may sit in front of it), or null
bool scriptCanWait();               // a script fiber runs on the tick thread (not an unload handler)
bool finiteFor(const char* what, std::initializer_list<double> v);  // no NaN and no infinity in V; else false, and WHAT's log line once
HMODULE scriptCaller(void* ret);    // script thread: the module RET is in; the running script's when that is ViceHook or none (a tail call)
bool scriptCanCall();               // natives run here: the tick thread with a script current (fiber, unload handler, asScript)
bool onScriptThread();              // the tick thread: a script fiber, a keyboard handler, ViceHook's own tick work
HMODULE callbackModule();           // the plugin whose row function, ViceHookOnLoad or VISE or ScriptHook VI init, or on the tick thread whose script or handler, runs now; null for none, or inside a native
bool nativeHooked(uint64_t id);    // PLAYER_PED_ID, where ViceHook's own tick comes in
bool tickTarget(const void* p);    // P is in PLAYER_PED_ID in the game's code, where the tick comes in
uint8_t* gameBase();
const std::wstring& vhDir();       // folder of ViceHook.dll
// The full path of a file a plugin names without a folder of its own: in ViceHook's folder, or in VISE's plugins folder
// when it is only there (a mod loaded from that folder keeps its pictures and fonts beside it).
std::wstring modFile(const std::wstring& relative);
// rpfmods.cpp: vicerpf.exe run with ARGS and waited for (its output in OUTPUT, the game's folder in GAME, empty when not
// found). The exit code, or -1 when there is no vicerpf.exe or it didn't start.
int vicerpfRunNow(const std::vector<std::wstring>& args, std::string* output, std::wstring* game);
// catalog.cpp: does a part suit a model (1, 0, -1 can't tell), and a wheel step's value by field hash
int catalogPartFits(uint64_t model, uint32_t part);
bool catalogPartValue(uint32_t part, uint32_t field, float* out);
void requestReload();              // plugins reload at the end of this tick
// Runs FN(ARG) on the tick thread as MODULE's script (null: ViceHook's own), so it may call natives but not wait.
void asScriptOf(HMODULE module, void (*fn)(void*), void* arg);
// events.cpp: GAME: also raise the built-in game events (a frame with the player in the world).
void eventsTick(bool game);
void eventsDrop(HMODULE module);   // a plugin's subscriptions, when it is unloaded
bool eventsWantMission();          // someone subscribes to mission_started or mission_ended by name (not "*")
// present.cpp: the game's frame. The overlay's setting ([overlay] in_frame), whether its picture goes into the frame
// now (frames seen), its picture (null: nothing drawn), and a plugin's present callbacks when it is unloaded.
void frameInFrameSetting(bool on);
void frameHdrNits(int nits);  // [overlay] hdr_nits: the overlay's white on an HDR back buffer of a screen in HDR
void frameHdrScreen(int hdr);  // for presenttest: 1 or 0 says the screen is in HDR or not, -1 asks the screen again
bool frameInFrameNow();
void winmacStart();  // present.cpp: WinMac's Metal-mode overlay calls, when the game's executable has them
void fdsStart();     // present.cpp: Florida Driving Sim's calls for a mod's overlay, when it is what runs the game
void framePicture(const uint32_t* px, int bw, int bh, RECT box, int cw, int ch);
// overlay.cpp: this frame's drawBlur rectangles (0..1 of the window; strength a fraction of its height), which
// present.cpp blurs in the game's frame under the overlay's picture
struct OverlayBlur { float x, y, w, h, strength; };
void overlayBlurRects(std::vector<OverlayBlur>* out);
void overlayLayerStop();  // ends a layerBegin left open on this thread (a script that waited, a Lua mod that failed)
void phonePictureSet(const uint32_t* px, int w, int h);  // present.cpp: the picture of the phone's layer (512 x 1024 premultiplied BGRA), px null: none
std::string phoneScreenStatus();                          // present.cpp: the console's `phone`
bool phoneScreenLayer(int layer, HMODULE owner);          // overlay.cpp: which recorded layer is the phone's screen, 0 none, and whose it is
int phoneScreenLayerNow(HMODULE* owner = nullptr);        // overlay.cpp: the recorded layer that is the phone's screen, 0 none, and whose it is
void phoneScreenDrop(HMODULE module);                     // overlay.cpp: a plugin's layer off the phone's screen, when it is unloaded
int phoneScreenState();  // present.cpp: the phone open (1), closed (0), or its screen not seen yet, so can't tell (-1). Starts nothing.
// gamestate.cpp: is the player free. One reading of the game, each 1, 0 or -1 for can't tell; its VH_STATE_* bits; and
// the tick's part, a reading a frame once someone asked.
struct GameRead {
    int loading = -1, fadedOut = -1, fading = -1, map = -1, pauseMenu = -1, paused = -1, switching = -1, cutscene = -1, dead = -1,
        shopMenu = -1, phone = -1, menu = -1;
    int player = -1;  // the player has a ped
};
uint32_t gameStateBits(const GameRead& r, uint32_t* known);
void gameStateSet(const GameRead& r);  // the reading callers get from now on, for 250 ms
bool gameStateWanted();
void gameStateTick();  // as a script
bool frameShot();  // the next frame presented, the overlay in it, goes to ViceFrame.png (hooks Present if not yet)
void frameDrop(HMODULE module);
void pauseDrop(HMODULE module);   // pause.cpp: a plugin's pause rows go with it
// Runs the function of a pause or settings row of MODULE, on the thread that the pick came on; a fault in it is caught
void pauseRowCall(void (*fn)(int id, void* ctx), int id, void* ctx, HMODULE module);
extern thread_local HMODULE t_rowModule;  // the plugin whose row function, ViceHookOnLoad or VISE or ScriptHook VI init runs on this thread now; null inside a native
bool pauseRowsWork();   // pause.cpp: every place in the game that pause rows need was found, and nothing turned them off since
bool alertPagesWork();  // the same for alertOpen
void pauseStart();      // after patternsResolve and MH_Initialize: rows that were added before then get their hooks
void pauseHooksForTest(bool started = true);  // selftest: as if no hook was tried yet; STARTED false: as before pauseStart, so no hook is tried and a row waits
// pause.cpp: the UI file reader's hook on FILE, with the test's own functions as the game's. GAME gets the hook on the RBF reader as its loader.
void pauseReadForTest(uint64_t (*game)(void*, void*, const uint8_t*, int, uint64_t, uint64_t), void* (*reader)(void*, void*, void*), const uint8_t* file, int size);
int pauseRowOfForTest(void* widget, void* rowVt);  // pause.cpp: the slot a focus message to WIDGET counts for, -1 for none
// selftest: the walk of a built pause list, over a made-up one. Our rows found in it, -1 when it isn't a pause list
int pauseListForTest(void* root, void* rowVt, void* textVt, void* (*isPanel)(void*));
void pauseProbeStart();           // pause.cpp: ViceHook.ini [debug] pause_probe=1
void phoneScrollStart();          // pause.cpp: the phone's home screen scrolls, unless ViceHook.ini [phone] scroll=0
void padProbeStart();             // input.cpp: ViceHook.ini [debug] pad_probe=1
std::string settingsTabLine();  // pause.cpp: the console's SETTINGSTAB: the Settings screen's tabs of plugins on one line
void settingsSelectForTest(void* screen, void (*select)(void*), void (*rowAt)(void*, uint32_t, uint32_t*, uint32_t*));  // selftest: A on the Settings screen, with SELECT and ROWAT as the game's
std::string pauseRowLine(int id);  // pause.cpp: the console's PAUSEROW: a row's state on one line
std::string pauseRowsLine();       // and PAUSEROW ROWS: the list the focus went to last, label/name/ID/ID of each row
std::string pauseFocusForTest(void* left, void* widget, void* list, void* rowVt, void* textVt, void* (*isPanel)(void*));  // selftest: that line for a made-up list, the focus going from LEFT (or no row) to WIDGET
void menuDrop(HMODULE module);     // menuapi.cpp: a plugin's menu pages, when it is unloaded
void hooksDrop(HMODULE module);    // hooks.cpp: a plugin's hooks, when it is unloaded
bool hooksHad(HMODULE module);  // it had a hook since it was loaded; asked once, as it goes
bool hookBytesSame(const void* target, const void* expected, size_t size);  // hooks.cpp: at most 64. A call ViceHook's tick changed counts as the game's
void hookBytesDiffer(HMODULE module, void* target);  // hooks.cpp: logs why MODULE can't hook TARGET, whose bytes are not the expected ones
// A switch of ViceHook.ini that turns one thing off: SECTION KEY=0. With USUAL false it is a test drill, and KEY=1 turns it on. It is read
// at the first use, and again at the first use after each plugin reload. SAID goes to the log each time it is read as not the usual.
class IniSwitch {
public:
    IniSwitch(const wchar_t* section, const wchar_t* key, const char* said, bool usual = true) : section_(section), key_(key), said_(said), usual_(usual) {}
    bool off() { return changed(); }  // any thread
    bool on() { return changed(); }   // a drill's
private:
    bool changed();
    const wchar_t *section_, *key_;
    const char* said_;
    const bool usual_;
    std::atomic<unsigned> read_{0};  // which reading CHANGED_ is of
    std::atomic<bool> changed_{false};
};
void iniSwitchesReload();          // the switches are read again at their next use
// textlabel.cpp: text labels at run time. OWNER null is ViceHook itself (its labels stay through a reload). OWN: one of ViceHook's own
// texts, also when it goes with a plugin (a radio station's name): these may use the slots kept for them.
bool textLabelSetFor(HMODULE owner, uint32_t hash, const char* text, bool own);
bool textLabelsOff();                 // ViceHook.ini [text] labels=0
void textLabelsStart();               // at the start: the hook on the game's text lookup, unless labels=0
void textLabelsReload();              // after iniSwitchesReload
bool phoneTilesOff();                 // flow.cpp: ViceHook.ini [phone] tiles=0
void textLabelClearFor(uint32_t hash);
void textLabelsDrop(HMODULE module);  // a plugin's labels, when it is unloaded
void texturesDrop(HMODULE module);    // a plugin's texture swaps, when it is unloaded
std::string texturesText();           // the storage hook and each swap, for the console
struct TextureChunk { uint64_t offset; uint32_t stored, size; std::string file; };
std::vector<TextureChunk> textureChunksParse(const std::string& json);  // vicerpf's chunks.json (texture encode)
void texturesStart();                 // at the start: the storage factory's OpenFile hooked
bool onEngineHook();                  // the program is enginehook.exe
int textureSwapAddFor(HMODULE owner, const char* store, uint64_t offset, uint32_t storedSize, uint32_t size, const void* bytes);
void textureFileForTest(const void* object, const char* path);  // selftest: a file object's path, as OpenFile gave it
const void* textureSwapForTest(const void* request, void* copy);  // selftest: the request as the hook hands it on
uint32_t textLabelAsked(uint32_t hash);  // how many times the game looked up a label set here (0 for one that isn't)
// modules.cpp: built-in features that can be swapped while the game runs. An export goes through moduleEnter, which gives
// the module's table (src/module.h), or null while none serves; a moduleLeave follows each one that gave a table.
enum ModuleId { MODULE_PLATES, MODULE_COUNT };
const void* moduleEnter(ModuleId id);
void moduleLeave(ModuleId id);
bool moduleOpen(ModuleId id);
void modulesStart(const std::wstring& copies);  // before the plugins; COPIES: the folder for copies of the files, or empty
bool moduleSwapAsk(const std::string& name);    // at the end of this tick; false: no such module
void modulesTick();
std::vector<std::string> modulesText();         // the console's `module`, and the bug report
bool stoodDown();                  // an anti-cheat module was seen: ViceHook does nothing more
void pluginFault(HMODULE module, const char* what);  // a plugin's code faulted: the third time it is switched off
void pluginFaultLater(HMODULE module);  // the same from any thread: counted at the start of the next tick
void pluginFaultsDrain();            // counts them (the tick)
void pluginTime(HMODULE module, double ms);  // time spent in a plugin's code this tick
std::string pluginTimesText();       // the console's perf: each plugin's time per frame
HKL keyboardLayout();     // the layout of the game's window, as last seen with it in front
bool consoleKeyTypes();   // the console's own key would type now, not close it
std::string hookKeyText(int which);  // ViceHook's VH_KEY_* key by name: "`", "Insert", "0", "none"
extern thread_local bool t_ours;   // set while ViceHook or a plugin is the caller: the tracer skips those calls
int cellsOf(const char* type);     // cells a parameter or return type takes
// The game builds ViceHook knows (core.cpp kBuilds).
// A native whose id changed in a build: FROM is its id in 1.0.2.1 (natives.h, plugins), TO its id in that build.
struct NativeRemap { uint64_t from, to; };
struct BuildInfo {
    uint32_t timestamp;
    const char* name;
    bool story;
    const NativeRemap* remap = nullptr;  // filled when a second build exists: the matcher waits for one
    size_t remaps = 0;
};
// Binds each FROM to TO's handler, for a FROM this build has no handler of its own. Returns how many it bound.
size_t applyNativeRemap(const NativeRemap* remap, size_t count);
const BuildInfo* knownBuild();     // this game's row, or nullptr for a build ViceHook does not know
// flow.cpp: the game's own grant of an award into an inventory, as the scripts make it (_0xD164F9540BA81328 with a
// request object); ATTRS are the award's attributes (0x5A4BCFC9 the amount, for a cash award), none for one that gives
// items. Script fiber only. Its transaction id, or 0 and WHY.
struct GrantAttr { uint32_t attribute; float value; };
uint32_t grantAward(uint32_t inventory, uint32_t award, const GrantAttr* attrs, int n, std::string& why);
// flow.cpp: AMOUNT out of the one stack of ITEM that has HAS and the id GUID, by the game's own remove. Script fiber only.
// Its transaction id, or 0 and WHY. The game carries it out on a later tick.
uint32_t removeFromStack(uint32_t inventory, uint32_t item, const uint64_t guid[2], int64_t has, int64_t amount, std::string& why);
bool storyLayoutKnown();           // flow, cash and tasktypes know this build's script programs

// Timings: with ViceHook.ini [debug] perf_log=1, or a plugin's setPerfLog(TRUE), the game thread's share (keys and
// pads, plugins, the end of the frame) is timed and logged every 10 s.
extern std::atomic<bool> g_perfLog;
double perfMs();  // a steady clock in milliseconds (QueryPerformanceCounter)
struct PerfStat {
    double sum = 0, max = 0;
    long n = 0;
    void add(double ms) {
        sum += ms;
        if (ms > max) max = ms;
        n++;
    }
    double avg() const { return n ? sum / n : 0; }
};
// VirtualQuery, counted for the perf log. It can wait on a lock of the whole process, so none should be asked every frame.
// ViceHook's own code calls it through here, on any thread. perf_log's line takes the count and starts it again.
inline std::atomic<uint32_t> g_regionQueries{0};
inline SIZE_T regionQuery(const void* p, MEMORY_BASIC_INFORMATION* mi) {
    g_regionQueries.fetch_add(1, std::memory_order_relaxed);
    return VirtualQuery(p, mi, sizeof(*mi));
}
bool memReadable(const void* p, size_t n);  // memRead's own check: N bytes at P can be read, and no guard page is touched
// The same check for many single pages at once. WANTED has a byte for each of N pages from the address FIRST on (a page's
// start): 1 to ask about it, and it is 0 after when the page can't be read. QUICK false: VirtualQuery only, for tests.
void memPagesCheck(uintptr_t first, uint8_t* wanted, size_t n, bool quick = true);
bool memCopyGuarded(void* to, const void* from, size_t n);  // false when it faulted. Check the pages first: it would clear a guard page

// core.cpp: scriptWait(0) inside a call that waits for the game: what the script drew last stays on the screen
void scriptWaitHeld();
// overlay.cpp
void overlayStart();
void overlaySnapshot();    // the next overlay frame drawn is saved as ViceOverlay.png
void overlayPreloadStop(); // ends preloadTextures' worker and waits for it (a plugin reload); a preload starts it again
void overlayBeginFrame();  // script thread, before scripts run
// A script's part of the draw list. Before it runs: where its items start. After: HELD means it stands in a wait inside one of
// ViceHook's own calls (scriptWaitHeld), so its frame isn't whole, and its last whole frame goes back in the list.
struct ScriptDraws {
    size_t from = 0, to = 0;  // its items in the last list built
    std::shared_ptr<void> early;  // what it drew in this frame before the wait (overlay.cpp's items)
};
size_t overlayScriptStart();
void overlayScriptDone(ScriptDraws& d, size_t from, bool held);
size_t overlayPublishedForTest();
std::string overlayBuildingForTest();  // the frame's list so far, a letter an item: R rectangle, T text, I image, L line, > and v gradient (to the right, down), ( and ) clip, ? any other
void overlayToasts();      // script thread: adds the notifications still showing to this frame
void overlayEndFrame();    // script thread, after: publishes the frame's draw list
void overlayNotifyHeld(const char* utf8);  // any thread: one line below the notifications for 8 s, also while the pause menu holds the scripts; null or empty takes it away
std::wstring overlayHeldLineForTest();     // that line, empty when there is none
std::string overlayViewText();  // the console's view line: in front, in plain view or held, and by what
bool overlayGameInView();  // ours in front, or the game in plain view with another program in front (pads count then)

// input.cpp
void inputStart();         // after MH_Initialize
bool keyDownRaw(int vk);   // never blocked
WORD padButtonsRaw();      // XINPUT_GAMEPAD_* of every pad (XInput and the layer's SDL 3), never blocked
uint8_t padTriggersRaw();  // bit 0 left, bit 1 right trigger pressed
void inputEndFrame();
// holdGamePad's holds (B77): who keeps what in one line, every hold ignored or not (pad FREE, pad KEEP, [input] pad_holds=0),
// and the mask the hooks take out now
std::string padHoldsText();
void padHoldsFree(bool on);
uint32_t padHoldForTest();
bool inputSdlButtonForTest(void* pad, int button, bool(__cdecl* original)(void*, int));        // tests: the SDL button detour over ORIGINAL
int16_t inputSdlAxisForTest(void* pad, int axis, int16_t(__cdecl* original)(void*, int));      // tests: the SDL axis detour over ORIGINAL
void cursorStart();       // input.cpp: ViceHook.ini [ui] hide_cursor=1 (B56)
void introSkipStart();    // input.cpp: ViceHook.ini [ui] skip_intro=1 (B56)
int introSkipRunForTest(bool (*started)(), DWORD every, ULONGLONG limit);
bool scriptsStarted();    // core.cpp: the game's scripts have run (it's in the world)
void cursorTick();        // input.cpp, script thread: the cursor hidden or shown
bool cursorHiddenNow();
bool cursorPutInFrontForTest(HWND h);
void cursorHideForTest(bool on);
void cursorStandDown();   // input.cpp: the game window's own procedure back
std::string cursorCommand(const std::vector<std::string>& t);  // input.cpp: the console's cursor line
LRESULT mouseHookForTest(WPARAM msg, MSLLHOOKSTRUCT* m, bool (*over)(POINT), bool (*held)(POINT*) = nullptr);  // selftest: the mouse hook's rules
bool pointerStep(bool active, LONG w, LONG h, float* x, float* y);  // getMouseState's own pointer (selftest)
PerfStat inputPerfTake();  // the pad polling timed since the last call (perf_log)
void inputKeySourceForTest(SHORT(WINAPI* fn)(int));  // tests only: stands in for the original GetAsyncKeyState
SHORT inputKeyForTest(int vk, const void* caller, bool (*pluginCode)(const void*));  // tests only: GetAsyncKeyState as code at CALLER reads it (PLUGINCODE: is it a VISE plugin's)
// B57 ([padkeys] in ViceHook.ini): a pad combo that reads as a keyboard key to VISE plugins that poll GetAsyncKeyState
void inputPadKeyAdd(int vk, WORD buttons, uint8_t triggers);  // BUTTONS: XINPUT_GAMEPAD_* bits held together; TRIGGERS: bit 0 LT, bit 1 RT
void inputPadKeysClear();
void inputPadKeysUpdate(WORD pad, uint8_t triggers);          // the pad as the keyboard poll read it
// XINPUT_GAMEPAD_* BUTTONS held for MS on pad slot 0 (also where no pad is), for the game, SDL readers and plugins
void padPress(WORD buttons, DWORD ms, const int16_t* axes = nullptr);  // axes: LX, LY, RX, RY, up and right positive
constexpr WORD kPadLT = 0x0400, kPadRT = 0x0800;  // padPress only: the triggers, on two bits XInput leaves unused
WORD padPressedNow();               // the buttons padPress holds down now
void padPressSay();                 // once a press is over: logs how often the layer read the pad meanwhile
void padConnect();                  // slot 0 reads as a connected pad from now on (padPress does it too)
// A key held down for MS for plugins (ViceMenu) as if typed in the game, focus or not: for test scripts (the
// console's and the pipe's "key"). The game itself doesn't get it.
void keyPress(int vk, DWORD ms);
bool keyPressedNow(int vk);
bool keyPressedPoll(int vk);        // the key poll's view: also down once more if no poll saw the press yet
bool gameHasFocus();                // a window of the game is in front. Any thread
void inputFocusForTest(int focus);  // tests only: 1 in front, 0 not, -1 ask Windows again
void inputPadHeldUpdate(uint32_t held);  // the pad keys held as the keyboard poll read them, for keyIsDown: bit n is VK_GAMEPAD_A + n
DWORD inputPadHookForTest(DWORD slot, void* xinputState, void* originalGetState);  // tests: hkPad over ORIGINAL
void copyUtf8(char* out, int cap, const char* s);  // S into OUT (CAP bytes with the 0), cut at a whole UTF-8 character
struct _XINPUT_STATE;
using PadSourceForTest = DWORD(WINAPI*)(DWORD, _XINPUT_STATE*);
PadSourceForTest inputPadSourceForTest(PadSourceForTest fn);  // tests only: stands in for XInputGetState, returns the old one
void inputPadPollForTest(ULONGLONG now);                       // tests only: one frame of pad polling at time now
void saveGiveUpForTest(DWORD ms);  // tests only: how long a refused held save is retried (trace.cpp)
bool pauseSaveHookForTest(void* fn, const int* job);  // tests only: FN stands in for the game's pause-menu save, JOB for its job's state

int nativeLastFault();             // the exception code of the last nativeCall, 0 when it returned
bool nativeAnswered();             // the last nativeCall ran and returned: not missing, refused, cut off or faulted
uint64_t* nativeCallUncounted(); // nativeCall for the console: no fault cutoff, its faults don't count

// console.cpp
void consoleStart();
bool consoleOpen();
void consoleToggle();
void consoleKey(int vk);   // a key went down while the console is open
std::string consoleKeysHelp();  // the header's line of keys
std::string consoleInput();  // the line being typed; empty while the console is closed
void consolePrint(const std::string& line);
// Runs LINE as if typed into the console (script thread): the lines it printed, each with true for an error.
std::vector<std::pair<std::string, bool>> consoleRunCaptured(const std::string& line);
std::string consoleLuaPayload(const std::string& line, int id, std::string* mod, std::string* err);
std::vector<std::string> consoleMenuLines();
// A "pad" or "key" line run at once on the calling thread (any): false for any other line. TEXT the answer, OK false
// for an error. The pipe uses it so those two answer while scripts are held (the pause menu).
bool consolePress(const std::string& line, std::string* text, bool* ok);
// pipe.cpp: the control pipe ([pipe] on = 1 in ViceHook.ini). pipeRun runs the lines that wait (the console's script).
std::wstring pipeNameSetting(const std::wstring& ini);  // the pipe's full path, from INI's [pipe] name (ViceHook when there is none or it's no name)
void pipeStart(const std::wstring& name);
void pipeRun();
// Cells as the types say (a parameter letter string, or a return type); raw hex when the cells don't fit.
std::string formatCells(const char* types, const uint64_t* cells, int count);
std::vector<std::string> consoleTokens(const std::string& line);
uint64_t consoleScratch(unsigned i);  // the console's &0 to &7, zeroed: 64 bytes on a 16-byte boundary
// Argument cells for a native's parameter letters from args[first..]. Words that need the game
// (me, veh, here, $1, &0) go through lookup, which fills up to two cells or returns false.
bool consoleArgs(const char* params, const std::vector<std::string>& args, size_t first,
                 const std::function<bool(const std::string& word, char type, uint64_t out[2])>& lookup,
                 std::vector<uint64_t>& cells, std::string& error);

// patterns.cpp: engine functions and globals that are not natives, found by byte pattern (none by fixed address)
enum EnginePattern { P_PIN, P_UNPIN, P_SCRIPT_CALL, P_NEWOBJ, P_YOUNG_SPACE, P_OLD_SPACE, P_AUTOSAVE_JOB, P_OUTFIT_REQUEST, P_PAY_CREDIT, P_NO_TRANSACTION,
                     P_LOCAL_INVENTORY, P_PAY_OUT, P_PED_POOL,
                     P_VEHICLE_POOL, P_OBJECT_POOL, P_ENTITY_HANDLE, P_PICKUP_RESOLVE, P_ITEM_DEFINITION,
                     P_OBJECTIVE_SET, P_OBJECTIVE_CLEAR, P_HINT_BUILDER, P_SUBTITLE_ADD, P_SUBTITLE_REMOVE,
                     P_SUBTITLE_DATA, P_TIP_CTOR, P_TOAST_CTOR, P_CARD_CTOR, P_PROMPT_LOOKUP,
                     P_PROMPT_SET_TEXT, P_BLIP_POOL, P_TEXT_LOOKUP, P_TEXT_OF_LABEL, P_INVENTORY_FOR_EACH, P_ITEM_LOOKUP, P_INVENTORY_READY,
                     P_TC_VARS, P_TC_MANAGER, P_TC_PUSH, P_NEW_ARRAY, P_SHOP_CATALOG,
                     P_ENTITY_REF, P_SKELETON, P_POSE_PASS, P_POSE_LOCAL,
                     P_TXD_IMAGE, P_UI_STORE_IMAGE, P_SPRITE_RECORD, P_PLATE_SETUP,
                     P_RADIO_MANAGER, P_RADIO_BUILD, P_RADIO_EMITTER,
                     P_WEATHER_SNOW, P_WEATHER_FORCED, P_WEATHER_OVER, P_WEATHER_FROZEN, P_WEATHER_OVERRIDE,
                     P_WEATHER_STAY, P_WEATHER_RELEASING, P_WEATHER_HOLD, P_WEATHER_SCRIPTED, P_WEATHER_DAYOFF,
                     P_WEATHER_TIMEOFF, P_WEATHER_SEASON_COUNT, P_WEATHER_SEASON, P_WEATHER_SEASON_PART,
                     P_RELATIONSHIP,
                     P_METAPED, P_METAPED_REMOVE, P_METAPED_REMOVE_ITEM,
                     P_CARRY_LONG, P_CARRY_SHORT, P_CARRY_ROOM,
                     P_ECS_ENTITY, P_PARAM_SET, P_COMP_BY_TYPE, P_COMP_TYPE_A, P_COMP_TYPE_B,
                     P_VEH_TRANS, P_VEH_DRIVE,
                     P_UI_PARSE_ARRAY, P_UI_RBF_READER, P_UI_ATTACH, P_UI_SEND, P_UI_ROUTE, P_UI_IS_PANEL,
                     P_ALERT_MANAGER, P_ALERT_PUSH, P_ALERT_REMOVE, P_ALERT_BUTTON, P_VT_UI_ROW, P_VT_FOCUS_IN, P_VT_FOCUS_OUT,
                     P_VT_ACCEPT, P_VT_TEXT1, P_VT_TEXT2, P_UI_READ_RESOURCE, P_ITEM_KEY, P_CAM_SWITCH, P_CAM_SITE, P_ASSET_RESIDENT, P_ASSET_REQUEST,
                     P_ITEM_DEF_BY_HASH, P_WSTAT_SPREAD, P_WSTAT_RMAX, P_WSTAT_RERR, P_WSTAT_RREC,
                     P_AMMO_POOL, P_AMMO_VT, P_MOVER, P_VEH_CONTROL, P_PEDAL_WRITE, P_ITEM_INFO_LOOKUP, P_ITEM_INFO_MGR, P_HEAT_COMP, P_HEAT_CLEAR, P_AWARD_LOOKUP, P_AWARD_MGR, P_COST_LOOKUP, P_COST_MGR,
                     P_CATALOG_READY, P_ITEM_CAPACITY, P_AWARD_CAPACITY, P_COST_CAPACITY, P_SHOP_CAPACITY,
                     P_SETTINGS_TABS, P_SETTINGS_ADD_TAB, P_VEH_STORE, P_CHASSIS_DESC, P_SETTINGS_ROWS_BUILD, P_SETTINGS_GROUP, P_SETTINGS_ROW_ADD,
                     P_SETTINGS_GROUP_SHOWN, P_SETTINGS_ROWS_COUNT, P_SETTINGS_ROWS_NOTIFY, P_SETTINGS_SELECT, P_SETTINGS_ROW_AT, P_SCENE_METHODS,
                     P_UI_APP_OPEN, P_PAUSED_SCRIPT, P_PAUSED_SCREEN, P_PAUSE_REQUEST, P_LOADING_SCREEN, P_PAUSE_SAVE, P_PAUSE_SAVE_JOB,
                     P_VEH_CATALOG, P_VEH_ITEMS, P_VEH_UNREGISTER, P_VEH_REGISTER, P_VEH_POOL,
                     P_PED_MODEL_POOL, P_PED_REGISTER, P_GRAVITY_SET, P_GRAVITY_RESET, P_GRAVITY_STRENGTH, P_GRAVITY_CARS,
                     P_GRAVITY_CAR_POOL, P_GRAVITY_CAR, P_ROUTE_MANAGER, P_SPEECH_NATIVE, P_SPEECH_TIMES, P_COUNT };
struct PatternResult {
    const char* name;
    uint8_t* at;  // the function or global; null unless the pattern matched exactly once
    int matches;  // in the image's executable sections (at most 16 counted)
};
// speech.cpp: the game's calls pedSpeech makes. speechRead: 1 the ped (its object) talks, 0 it doesn't, -1 not a ped, -2 a call faulted.
struct SpeechCalls {
    void* (*entity)(uint32_t id);
    const uint8_t* (*sound)(void* speech, int preparing);
    bool (*times)(const uint8_t* sound, int* length, int* position);
};
struct VhPedSpeech;
bool speechCalls(SpeechCalls* c);  // false when the game's code isn't as in 1.0.2.1
bool speechOff();                  // one of the calls faulted, so pedSpeech is off until the next start
int speechRead(const uint8_t* ped, const SpeechCalls& c, VhPedSpeech* out);
bool supportBundleMake(std::string* path, std::string* why);  // bundle.cpp: the support zip, written next to ViceHook.dll
void timecycleTick();       // spawn.cpp: the set time-cycle variables, listed for the game each frame
void timecycleVarsDrop();  // on reload
void shopItemsDrop();      // spawn.cpp: the shops' item lists back as the game had them, on reload
bool shopCapacityKnown();  // spawn.cpp: the game reads the capacity of a shop's list where ViceHook writes it
void wheelItemsDrop();     // spawn.cpp, script thread: takes wheelItemAdd's items out of the wheel, on reload
void wheelItemsMain();     // spawn.cpp: ViceHook's own script that gives them again when the game takes them
bool wheelChosen(uint32_t& last, uint32_t hand, bool registered, ULONGLONG sinceGive);  // spawn.cpp: wheel_item_chosen
bool wheelRegiveDue(ULONGLONG& missSince, bool present, ULONGLONG now);  // spawn.cpp: the re-give waits for a lasting miss
void wheelItemForTest(uint32_t key);  // selftest: KEY as one wheelItemAdd gave
size_t wheelTakesForTest();          // selftest: how many wait for ViceHook's script to take them
int checkingStacks();       // spawn.cpp, script thread: how many cash stacks BuckMe checking has (0: not open yet), -1 when unreadable
std::string bankTakeWhy(uint32_t stacks, int64_t has, int64_t amount);  // spawn.cpp: why AMOUNT can't be taken out of checking, "" when it can
enum BankStep { BANK_WAIT, BANK_SLOW, BANK_DONE, BANK_FAILED, BANK_UNSEEN, BANK_OVER };
// spawn.cpp: how a bank transaction stands, by the game's STATE for it, checking BEFORE it and NOW, and its age in ms.
// KNOWN: the game had a state for it in an earlier frame
BankStep bankStep(uint32_t state, bool known, int64_t before, int64_t amount, int64_t now, ULONGLONG age);
// spawn.cpp, takeItem: which of N stacks COUNT comes out of (the smallest that has enough), -1 when no single one has it;
// and how a take stands, as bankStep. LOOKS: how many frames looked at it, so one long frame alone doesn't end the wait
int takeStackFrom(const int64_t* amounts, int n, int64_t count);
BankStep takeStep(uint32_t state, bool known, int64_t before, int64_t count, int64_t now, ULONGLONG age, int looks);
void takeTick();           // spawn.cpp, script thread: how the take on its way stands, each frame until it has ended
uint32_t takeStart(uint32_t inventory, uint32_t id, uint64_t pedA, uint64_t pedB, uint32_t item, int64_t before, int64_t count);  // spawn.cpp: watched by takeTick from now on; its number
int takeAnswer(uint32_t number);  // spawn.cpp: 0 not known yet, 1 done, -1 not done (or not in time)
std::string takeBusy();    // spawn.cpp: why no take can start now, "" when one can
void bankTick();           // spawn.cpp, script thread: logs how each bank transaction ended
bool platePartHasText(uint32_t part);  // plate.cpp: a part that brings a plate text of its own, a fixed text or a fleet number
uint64_t vehiclePointer(uint64_t ha, uint64_t hb);  // spawn.cpp, script thread: the engine object of a vehicle by its handle (the pool walked), 0 when not found
void bonePosesTick();      // pose.cpp, script thread: each turned bone's ped found again
void camViewTick();        // camview.cpp, script thread: the camera component caught or checked, the view request written
void camViewDrop();        // camview.cpp: the view request given back, on reload
bool heatFieldsAvailable(const char** why);  // heatfields.cpp: the police heat fields' game functions are there
bool heatFieldGet(int which, double* v);     // heatfields.cpp: 0 tier, 1 appearance, 2 clothing, 3 vehicle
bool heatFieldSet(int which, double v);
void heatFieldsDrop();     // heatfields.cpp: what the heat fields kept goes back, on reload
void itemInfoDrop();       // iteminfo.cpp: the item table back as the game had it, on reload
void costDrop();           // costs.cpp: the acquire-cost table back as the game had it, on reload
bool gravityWorks();       // gravity.cpp: the game's gravity functions were found and are the ones it knows
void gravityTick();        // a strength that waited for a car's model goes in
void gravityDrop(HMODULE module);  // the game's own gravity back when the plugin that changed it goes
void awardDrop();          // awards.cpp: the awards table back as the game had it, on reload
bool itemInfoSwapAllowed(unsigned swaps);  // iteminfo.cpp: whether another table swap is allowed after SWAPS of them this session (40 in all)
// iteminfo.cpp: one of the item catalogue's tables (items, awards, prices) with a bigger copy of ours swapped in. The offsets are the table object's fields: the array's pointer, its u16 count and its u16
// capacity. The saved values are the game's own and only mean something while OURS is in.
struct TableSwap {
    const char* name;
    uint32_t ptrAt, countAt, capAt;
    uint8_t* origBase = nullptr;
    uint16_t origCount = 0, origCap = 0;
    uint8_t* ours = nullptr;
    uint16_t oursCount = 0;    // the count written with OURS: another one means that something else changed the table
    uint8_t* clean = nullptr;  // the game's rows with spare ones after them (cleanReady), never freed. It is OURS after the last removal
    uint16_t cleanCount = 0;
    bool told = false;         // swapSizes has said its line
};
struct TableRow {
    uint32_t key;                // the u32 the row starts with, which the table is sorted by
    std::vector<uint8_t> bytes;  // the whole row
};
using CatalogReadyFn = bool (*)(uint8_t* root);
bool catalogReadyAt(CatalogReadyFn fn, uint8_t* root);
std::string swapBegin(TableSwap& s, uint8_t* mgr);
std::string swapBeginAt(TableSwap& s, uint8_t* mgr, CatalogReadyFn ready, uint8_t* root);
bool swapLost(TableSwap& s, uint8_t* mgr);
bool swapPublish(TableSwap& s, uint8_t* mgr, uint8_t* arr, uint16_t count, bool grows);
void swapForget(TableSwap& s);
uint8_t* tableMerge(const uint8_t* src, uint32_t count, uint32_t record, std::vector<TableRow> extra, uint32_t spare, uint16_t* outCount);
uint8_t* swapManager(const void* holder);
std::string swapPut(TableSwap& s, const void* holder, uint8_t* mgr, uint8_t* arr, uint16_t count, bool grows, uint32_t record);
std::string swapPutAt(TableSwap& s, const void* holder, uint8_t* mgr, uint8_t* arr, uint16_t count, bool grows, uint32_t record, CatalogReadyFn ready, uint8_t* root);
std::string swapOut(TableSwap& s, const void* holder, uint8_t* mgr, uint32_t record);
std::string swapBack(TableSwap& s, const void* holder, uint8_t* mgr, uint32_t record);
std::string swapSizes(TableSwap& s);
extern void (*g_swapWait)();  // the wait of a first add and of swapBack, about 2 ms; the self-test puts its own in
void weaponStatsDrop();    // weaponstats.cpp: every weapon stat ViceHook changed given back, on reload
std::string camViewCrashNote(const void* faultAt);  // camview.cpp: the redirect's state for the crash report
bool camViewPatchRelForTest(uint8_t* call, int32_t was, int32_t now);  // camview.cpp: the byte rules, for the self-test
void pedDressTick();       // peddress.cpp, script thread: the peds the game dressed last frame, and ped_dressed
void pedDressOwn(uint64_t pedA, uint64_t pedB);  // peddress.cpp: around ViceHook's own outfitApply of a ped (its handle), so it isn't counted
void updatesTick();           // updates.cpp, each frame: the update check, when the player said yes
void bonePosesDrop();      // pose.cpp: every turned bone back to its animation, on reload
void bonePosesDropFor(HMODULE module);  // pose.cpp: the bones a plugin set, when it is switched off
void handlingDrop();       // handling.cpp, script thread: every vehicle back on its model's handling, on reload
void handlingTick();       // handling.cpp, script thread: set masses written again each frame
// selftest: stands in for the game's lookup, component and DOES_ENTITY_EXIST (a null lookup undoes it)
uint8_t* handlingChassisForTest(uint8_t* store, uint8_t* obj, uint8_t* desc);  // selftest: chassisIn
void handlingFakeForTest(uint8_t* lookup, uint8_t* has, uint8_t* comp, uint32_t objId, uint32_t data, bool (*alive)(uint64_t, uint64_t));
float handlingMassForTest(uint8_t* arch, float mass);  // selftest: the mass the setter hook hands the game for ARCH
void handlingStandDown();  // handling.cpp: the game's mass setter back as it was (anti-cheat stand-down)
const char* handlingPatchForTest(uint8_t* f, uint8_t* stub);  // selftest: the setter patch on test bytes (null: done)
void handlingUnpatchForTest();
void radioTick();          // radio.cpp, script thread: the files of the station of ours the player hears
void radioDrop(HMODULE module);  // radio.cpp: a plugin's stations and tune, when it is unloaded
bool handlingDecode(uint8_t* h, uint32_t* objId, uint32_t* data, uint8_t** lookup, uint8_t** has, uint8_t** comp, const char** why);
bool wheelsDecode(uint8_t* h, uint8_t** wheelComp, uint8_t** wheelOf, const char** why);  // handling.cpp: the tyre-burst native's wheel functions
void handlingWheelsFakeForTest(uint8_t* wheelComp, uint8_t* wheelOf);
struct Entity;
struct Vector3;
int handlingWheels(const Entity& vehicle, uint8_t* out[8]);  // handling.cpp, script thread, read only: the car's wheel objects
// The pointers are good for this frame only, since a deleted car's wheels may be freed with it. Look them up again each frame.
uint8_t* vehicleStoreOf(Entity vehicle);    // gamefields.cpp, script thread: a vehicle's own handling record store (W21), or null
uint8_t* vehicleControlOf(Entity vehicle);  // gamefields.cpp, script thread: a vehicle's control component (its driver inputs), or null
// plate.cpp: what vehiclePlateSet does, with getVehicleParts and removeVehiclePart as arguments for the offline test
BOOL plateSetWith(Entity vehicle, const char* text, int (*list)(Entity, uint32_t*, int), BOOL (*remove)(Entity, uint32_t));
void picturesDrop();       // picture.cpp, script thread: the mod's pictures out of the game's lookups, on reload
bool spriteRecordRewrite(uint8_t* record, size_t size, uint64_t dictionary, uint32_t texture, int* dict, int* tex);  // picture.cpp
void patternsResolve(uint8_t* base);  // searches the image at BASE; logs each result
const uint8_t* unlistedGameFile();    // core.cpp, start thread: the game's file mapped as an image, when the running image is in no module list; else null
const PatternResult& pattern(EnginePattern p);
uint8_t* patternNamed(const char* name);  // the same by name, for modules: null when not found
bool viseHere();  // core.cpp: VISE, another script hook, is loaded in this process
// "" when every pattern in NEED resolved, else a line saying which did not (the feature is off).
std::string patternNeed(std::initializer_list<EnginePattern> need);
std::string keyName(int vk);              // core.cpp: "F7", "Insert", "`"
void inputClaimsDrop(HMODULE module);
std::string inputOwnerName(HMODULE module, const char* owner);  // OWNER, or the module's file name without one
// keyclaims.cpp, the input owners (B30): the top owner's VH_BLOCK_* (0 with none), whether MODULE has an owner in the
// stack but not the top one (its key presses and input reads are held back), and a plugin's owners on reload
std::wstring vicerpfExe();  // rpfmods.cpp: where vicerpf.exe is, as the vicerpf mods find it ("" for nowhere)
// core.cpp: what a plugin's manifest (B33, <name>.manifest.ini beside FILE in DIR) asks for that isn't here, as
// "needs ..." text; "" for none or no manifest. HOOK is this ViceHook's version (0xMMmmpp), SELF its module.
std::string pluginNeeds(const std::wstring& dir, const std::wstring& file, uint32_t hook, HMODULE self);
void entityOwnersTick();  // entityowners.cpp: once a second, the tags of entities that are gone go (B32)
uint32_t inputOwnersBlock();
bool inputOwnerWithheld(HMODULE module);
void inputOwnersDrop(HMODULE module);
HMODULE pluginOf(const void* code);  // modfiles.cpp: the plugin CODE is in, the running one when that is ViceHook (a tail call); null for none
void modFilesReread();  // modfiles.cpp: on a reload, plugins' .ini files are read again and what waits is written
void modFilesFlush();   // for a crash: what waits, when no lock is held
// The module CODE (an address in it) belongs to, or null
inline HMODULE moduleOf(const void* code) {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, static_cast<LPCWSTR>(code), &m);
    return m;
}     // keyclaims.cpp: a plugin's key claims, on reload
// The module that called an export, by the call's return address RET. A plugin function that ends in the call may jump to it, and
// then RET is in ViceHook, which called that function: the plugin it is running counts. ViceHook's own calls stay its own.
inline HMODULE callerModule(const void* ret) {
    const HMODULE m = moduleOf(ret);
    if (m != moduleOf(reinterpret_cast<const void*>(&callbackModule))) return m;
    const HMODULE plugin = callbackModule();
    return plugin ? plugin : m;
}
// gamefields.cpp: for selftest, one field decoded against the running image (no cache)
bool gameFieldDecode(const char* name, uint32_t* offset, uint8_t** getter, uint8_t** lookup, const char** why);

// spawn.cpp: the game's TLS slot, found rather than assumed (it differs between VIctory runs and darner)
uint64_t vhScriptProgram();  // the calling script program, or 0
uint8_t* vhGameBlock();      // the game's TLS block for this thread, or null (always null where no script context is)
uint8_t* vhThreadBlock();    // the same block, also while it has no script context (a native that faulted can leave none)
int gameSlotForTest(int slot);  // selftest: sets the slot found before (-1: none), forgets the last search and gives the old slot
uint64_t vhStrongTarget(uint32_t handle);  // where a strong handle (pin) points now, or 0
void spawnSweepTick();  // once a frame: lets go of spawns that gave up while their task ran, once the game has ended it
BOOL spawnFinishForTest(uint64_t task, Entity* out);  // selftest: the wait for a create native's task
size_t spawnHeldForTest();                            // and how many tasks the sweep has
bool spawnKnowsModelForTest(uint64_t modelKey);       // and the check before the create native
uint64_t vhTypeRecord(uint32_t token);     // the calling program's 136-byte script type record for a type token, or 0
uint64_t vhTypeRecordByHash(uint64_t typeHash, uint32_t* token);  // the same by the type's 64-bit hash (also where the engine's own lookup looks)
void animScenesDrop(HMODULE module);       // animscene.cpp: a plugin's scenes, when it is unloaded (script thread)

// vehparts.cpp: what the add-a-part native's code says (addresses in the game; offsets in its part component)
struct VehPartsCode {
    uint8_t *lock, *lockFn, *unlockFn;  // the natives' lock and its two functions
    uint8_t* lookup;                    // entity -> object
    uint32_t objId;                     // offset of the object's component id
    uint8_t* comp;                      // component id -> part component
    uint8_t *catalogue, *recordBase;    // globals: the part catalogue, the base its record offsets add to
    uint8_t* apply;                     // puts one catalogue record on
    uint8_t* remove;                    // takes a part off by id (the remove-a-part native's)
    uint32_t count, list, pendingAdd, pendingRemove;
};
bool vehPartsDecode(uint8_t* addPartHandler, uint8_t* removePartHandler, VehPartsCode* out, const char** why);
// The natives' lock is recursive: its first 8 bytes hold the owner's game thread id in the top half, and a count says
// how often the owner took it. A native that faults after taking it would leave it held, and the game's next native
// would wait for it for ever. nativeLockHeld is how often this thread holds it now (0: not), nativeLockReleaseTo
// gives it back down to HELD and returns how many times it did. Off (0) when the lock's code is not the shape known.
uint32_t nativeLockHeld();
int nativeLockReleaseTo(uint32_t held);
// What the two above read, from the lock function's code (mov edi, [rax + owner]; inc dword [rsi + count]).
bool nativeLockOffsets(const uint8_t* lockFn, uint32_t* ownerOff, uint32_t* countOff);
// The release itself, for tests: LOCK as described, ME this thread's game id, UNLOCK the game's release function.
int nativeLockReleaseWith(uint8_t* lock, uint32_t countOff, uint32_t me, uint32_t held, void (*unlock)(uint8_t*));

// trace.cpp: each returns a line for the console
std::string traceNatives(const std::string& pattern);  // a NAME, a NAME_PREFIX*, or 0x<id>
std::string traceCountStart(int seconds);
std::string traceFindStart(const std::vector<std::string>& values);  // log calls passing or returning a value
std::string traceStop();
std::string traceStatus();
void watchersDrop();       // script thread, a reload: forgets every plugin's nativeWatch watcher
void mapMarkersDrop();     // script thread, a reload: removes every marker of mapMarkerAdd and mapMarkerAddForEntity
void mapMarkersTick();     // script thread: moves the markers of mapMarkerAddForEntity the game doesn't move, and forgets those whose entity is gone
int mapMarkerBlip(int id);  // spawn.cpp, script thread: the game's number now for a marker of ours, any other id as it is
bool entityAt(Entity e, Vector3* out);  // spawn.cpp, script thread: where the entity is; false when it is gone
// route.cpp: the mapRoute* exports
bool mapRoutesKnown();     // this game build has what they need
void mapRoutesTick();      // script thread: the route follows its entity or marker, and is let go when the game took its slot
void mapRoutesDrop();      // script thread, a reload: takes the route off
void mapRoutesDropFor(HMODULE module);  // any thread, a plugin's script was stopped: the next frame takes its route off
extern uint32_t g_routeMoveMs;  // at most this often a moving target gets its route again. The tests shorten it
void traceTick();          // script thread: ends a count when its time is up
// audio.cpp: sound for plugins and Lua mods
void audioTick();          // script thread: audioPlayAt's volumes, from where the game camera is now
void audioDropAll();       // a reload: stops every sound
bool audioReady();         // XAudio2 and Media Foundation started (getHookFeature)
float audioGain(float d, float range);  // audioPlayAt: how loud, of its own volume, D metres from the spot

// flow.cpp: the console's "flow" command (story flow runner and controller: status, nodes, post a node event,
// stop/start, the game's flow jump)
std::vector<std::pair<std::string, bool>> flowCommand(const std::vector<std::string>& t);
std::string flowReaderSelfTest();  // selftest: the guarded reader's region cache ("" when it holds)
std::string callStateSelfTest();  // selftest: phoneCall's watch on made-up calls; "" or what is wrong
std::string phoneObjectsSelfTest();  // selftest: the phone's id sets on made-up memory; "" or what is wrong
std::string storyCash();   // script fiber: runs the "playercash" story cheat; "" or why not
void textCardTick();       // script thread, asScript: the cards of hudTextCard, and the page one puts on the phone
void textCardPhoneItem();  // script thread: the player chose an item of the phone, so a card's page comes off it
void textCardLayerGone(int layer);  // any thread: a recorded layer was freed, so no card may put it on the phone
void textCardOwnerOff(HMODULE owner, bool gone);  // any thread: OWNER takes its layer off the phone, or is unloaded (GONE)
void textCardsDrop();      // script thread, asScript, a reload: takes every card down and its page off the phone
std::string textCardSelfTest();     // selftest: when the phone counts as opened and closed ("" when it holds)
void phoneAppsDrop();      // script thread, a reload: forgets every plugin's phoneAppAdd tile
int phoneListCount(uint64_t list, uint32_t* lastId);  // selftest: the app list's shape check
std::string phoneBadgeSelfTest();  // selftest: a badge on the open phone's tile ("" when it holds)
void flowTick();           // script thread: reports a flow jump's outcome when the controller is no longer busy
