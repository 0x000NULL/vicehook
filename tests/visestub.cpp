// A VISE plugin for visetest: built against VISE's own header (sdk/compat/vise/vise.h), it calls every function of the
// host table once and writes down what came back. visetest reads that with vise_stub_report. CMake builds it twice more,
// with VISE_HEADER a copy of the header that has another minor version: one ViceHook is newer than, one it is older than.
#include <windows.h>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

#ifndef VISE_HEADER
#define VISE_HEADER "../sdk/compat/vise/vise.h"
#endif
#include VISE_HEADER

namespace {
const vise_host_api_v1* H;
std::string R;  // "what=result" lines
int g_ticks, g_huds, g_pings, g_script;
uint64_t g_target, g_log;
vise_handle_t g_tick, g_hud, g_key, g_sub, g_hook;
int (*g_original)(int);

vise_str_view_t sv(const char* s) { return {s, strlen(s)}; }
void note(const char* what, long long v) {
    char b[160];
    snprintf(b, sizeof(b), "%s=%lld\n", what, v);
    R += b;
}
void noteStatus(const char* what, vise_status_t s) { R += std::string(what) + "=" + vise_status_name(s) + "\n"; }

int g_menuAction, g_menuToggle = -1;
void VISE_CALL onMenuAction(void*) { g_menuAction++; }
void VISE_CALL onMenuToggle(void*, int32_t on) { g_menuToggle = on; }
// vise-menu.asi's extension table, as VISE's sdk/examples/custom_menu_plugin.cpp lays it out (ABI 1.1)
struct MenuExt {
    uint32_t size;
    uint16_t major, minor;
    vise_status_t(VISE_CALL* registerSubmenu)(const char*, const char*, const char*, uint64_t*);
    vise_status_t(VISE_CALL* unregisterSubmenu)(uint64_t);
    vise_status_t(VISE_CALL* registerAction)(const char*, const char*, const char*, void(VISE_CALL*)(void*), void*, uint64_t*);
    vise_status_t(VISE_CALL* registerToggle)(const char*, const char*, const char*, int32_t, void(VISE_CALL*)(void*, int32_t), void*, uint64_t*);
    vise_status_t(VISE_CALL* unregisterItem)(uint64_t);
    vise_status_t(VISE_CALL* setToggleState)(uint64_t, int32_t);
    int32_t(VISE_CALL* isMenuOpen)();
};
// A DLL of the plugin's own, loaded by the plugin from its folder, that looks for vise-menu.asi itself
void coreFindsMenu() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&coreFindsMenu), &self);
    wchar_t path[MAX_PATH];
    const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    std::wstring dir(path, n);
    dir = dir.substr(0, dir.find_last_of(L"\\/"));
    HMODULE core = LoadLibraryW((dir + L"\\visestubcore.dll").c_str());
    auto finds = core ? reinterpret_cast<int (*)()>(GetProcAddress(core, "stub_core_finds_menu")) : nullptr;
    note("core_loaded", core != nullptr);
    note("core_menu_ext", finds && finds());
    auto walks = core ? reinterpret_cast<int (*)()>(GetProcAddress(core, "stub_core_walk_finds_menu")) : nullptr;
    note("core_walk_menu_ext", walks && walks());
}
void menuExt() {  // found the way a VISE plugin finds it
    coreFindsMenu();
    HMODULE m = GetModuleHandleA("vise-menu.asi");
    auto get = m ? reinterpret_cast<const MenuExt*(VISE_CALL*)()>(GetProcAddress(m, "vise_menu_get_ext_v1")) : nullptr;
    const MenuExt* x = get ? get() : nullptr;
    note("menu_ext", x != nullptr);
    if (!x) return;
    note("menu_ext_version", x->major * 10 + x->minor);
    uint64_t page = 0, action = 0, toggle = 0;
    noteStatus("menu_submenu", x->registerSubmenu("stub", "Stub page", nullptr, &page));
    noteStatus("menu_action", x->registerAction("stub", "Do it", nullptr, onMenuAction, nullptr, &action));
    noteStatus("menu_toggle", x->registerToggle("stub", "Switch", nullptr, 1, onMenuToggle, nullptr, &toggle));
    noteStatus("menu_set_toggle", x->setToggleState(toggle, 0));
    noteStatus("menu_action_no_label", x->registerAction("stub", "", nullptr, onMenuAction, nullptr, &action));
    noteStatus("menu_unregister", x->unregisterItem(action));
}
int detour(int x) { return g_original(x) * 2; }

void VISE_CALL onLogLine(void*, uint64_t, vise_log_level_t, vise_str_view_t m) {
    if (std::string(m.data, m.len).find("stub says hello") != std::string::npos) R += "log_seen=1\n";
}

void VISE_CALL tick(void*, double) {
    g_ticks++;
    if (g_ticks == 1) {
        vise_native_ctx_v1 c{};
        c.size = sizeof(c);
        c.arg_count = 2, c.args[0] = 2, c.args[1] = 3;
        vise_status_t st = H->invoke_native(H->ctx, 0x1234, &c);
        noteStatus("invoke_native", st);
        note("invoke_native_result", st == VISE_OK ? static_cast<long long>(c.returns[0]) : -1);
        note("invoke_native_count", c.return_count);
        noteStatus("invoke_native_missing", H->invoke_native(H->ctx, 0x9999, &c));
        vise_target_image_info_v1 t{};
        t.size = sizeof(t);
        noteStatus("target_image", H->target_image(H->ctx, &t));
        note("target_image_has_base", t.base_address != 0 && t.image_size != 0);
        if (g_target) {
            vise_hook_desc_v1 d{};
            d.size = sizeof(d), d.target_rva = g_target, d.detour = reinterpret_cast<void*>(&detour);
            d.original = reinterpret_cast<void**>(&g_original);
            noteStatus("register_hook", H->register_hook(H->ctx, &d, &g_hook));
            vise_hook_desc_v1 bad = d;
            const uint8_t wrong[4] = {0xDE, 0xAD, 0xBE, 0xEF};
            bad.expected = wrong, bad.expected_len = 4;
            vise_handle_t h2{};
            noteStatus("register_hook_wrong_bytes", H->register_hook(H->ctx, &bad, &h2));
        }
        uint64_t last = 0;
        noteStatus("read_log", H->read_log(H->ctx, 0, onLogLine, nullptr, &last));
        note("read_log_last_moved", last > 0);
        g_log = last;
    }
    if (g_ticks == 3) {
        noteStatus("unregister_tick", H->unregister_tick(H->ctx, g_tick));
        noteStatus("unregister_hud", H->unregister_hud(H->ctx, g_hud));
        noteStatus("unregister_key", H->unregister_key(H->ctx, g_key));
        noteStatus("unsubscribe_event", H->unsubscribe_event(H->ctx, g_sub));
        noteStatus("unregister_tick_again", H->unregister_tick(H->ctx, g_tick));
        if (g_hook.id) noteStatus("unregister_hook", H->unregister_hook(H->ctx, g_hook));
    }
}

#if VISE_ABI_MINOR >= 10
// The draw calls of ABI 1.10, the wrong ways to call them too. The list this makes: >v(RII()) and (R with its clip left open
void newDraws(const vise_draw_api_v1* d) {
    note("draw_size_110", d->size >= offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(void*));
    d->draw_rect_gradient(d->ctx, 200, 10, 100, 20, 1, 0, 0, 1, 0, 0, 1, 1, VISE_GRADIENT_HORIZONTAL);
    d->draw_rect_gradient(d->ctx, 200, 40, 100, 20, 1, 0, 0, 1, 0, 0, 1, 1, VISE_GRADIENT_VERTICAL);
    const uint32_t id = d->create_canvas(d->ctx, 2, 2);
    note("canvas", id != 0);
    note("canvas_bad_size", d->create_canvas(d->ctx, 0, 2) + d->create_canvas(d->ctx, 2, 5000) + d->create_canvas(d->ctx, 0xFFFFFFFF, 0xFFFFFFFF));
    uint8_t px[2 * 12];
    memset(px, 200, sizeof(px));
    note("canvas_update", d->update_canvas(d->ctx, id, px, 16, 0));
    note("canvas_update_stride", d->update_canvas(d->ctx, id, px, 12 + 8, 12));  // no gap after the last row
    // Refused before a pixel is read: this address isn't readable
    auto* bad = reinterpret_cast<const uint8_t*>(16);
    note("canvas_update_bad", d->update_canvas(d->ctx, id, bad, 15, 0) + d->update_canvas(d->ctx, id, bad, 19, 12) +
                                  d->update_canvas(d->ctx, id, bad, 1000, 7) + d->update_canvas(d->ctx, id, nullptr, 16, 0) +
                                  d->update_canvas(d->ctx, id + 1000, bad, 16, 0) + d->update_canvas(d->ctx, id, bad, 1000, 0xFFFFFFFF));
    d->push_clip_rect(d->ctx, 0, 0, 400, 400);
    d->draw_rect(d->ctx, 10, 60, 100, 20, 1, 1, 1, 1, 0);
    note("canvas_draw", d->draw_canvas(d->ctx, id, 10, 90, 32, 32, 1, 1, 1, 1));
    note("canvas_draw_tint", d->draw_canvas(d->ctx, id, 50, 90, 32, 32, 1, 0, 0, 0.5f));
    note("canvas_draw_bad", d->draw_canvas(d->ctx, id + 1000, 10, 90, 32, 32, 1, 1, 1, 1) + d->draw_canvas(d->ctx, id, 10, 90, 0, 32, 1, 1, 1, 1));
    d->push_clip_rect(d->ctx, 100, 0, 400, 400);
    d->pop_clip_rect(d->ctx);
    d->pop_clip_rect(d->ctx);
    d->pop_clip_rect(d->ctx);  // one too many
    d->destroy_canvas(d->ctx, id);
    d->destroy_canvas(d->ctx, id);
    note("canvas_after_destroy", d->draw_canvas(d->ctx, id, 10, 90, 32, 32, 1, 1, 1, 1) + d->update_canvas(d->ctx, id, px, 16, 0));
    d->push_clip_rect(d->ctx, 0, 0, 200, 200);
    noteStatus("script_wait_in_hud", H->script_wait(H->ctx, 0));  // with that clip open
    d->draw_rect(d->ctx, 10, 130, 100, 20, 1, 1, 1, 1, 0);
}
#endif

void VISE_CALL hud(void*, const vise_draw_api_v1* d) {
    if (g_huds++) return;
    note("hud_viewport", static_cast<long long>(d->viewport_width * 10000 + d->viewport_height));
    d->draw_rect(d->ctx, 10, 10, 100, 20, 1, 0, 0, 1, 4);
    d->draw_rect_outline(d->ctx, 10, 10, 100, 20, 0, 1, 0, 1, 4, 2);
    d->draw_line(d->ctx, 0, 0, 50, 50, 0, 0, 1, 1, 1);
    d->draw_text(d->ctx, 20, 20, sv("VISE stub"), 1.0f, 1, 1, 1, 1, VISE_TEXT_ALIGN_LEFT);
    d->draw_text_px(d->ctx, 20, 40, sv("VISE stub"), 18.0f, VISE_TEXT_WEIGHT_BOLD, 1, 1, 1, 1, VISE_TEXT_ALIGN_CENTER);
    float w = -1, h = -1;
    d->measure_text_px(d->ctx, sv("VISE stub"), 18.0f, VISE_TEXT_WEIGHT_REGULAR, &w, &h);
    note("measure_text_px_height", static_cast<long long>(h));
    d->measure_text(d->ctx, sv("x"), 0.0f, &w, &h);
    note("measure_text_zero", static_cast<long long>(w * 100 + h));
#if VISE_ABI_MINOR >= 10
    newDraws(d);
#endif
}

void VISE_CALL key(void*, uint32_t vk, int32_t down, uint32_t) {
    char b[64];
    snprintf(b, sizeof(b), "key=%u/%d\n", vk, down);
    R += b;
}

void VISE_CALL onPing(void*, vise_str_view_t name, vise_str_view_t json) {
    g_pings++;
    R += "event=" + std::string(name.data, name.len) + " " + std::string(json.data ? json.data : "", json.len) + "\n";
}

void VISE_CALL script(void*) {
    g_script = 1;
    noteStatus("script_wait", H->script_wait(H->ctx, 0));
    g_script = 2;
    vise_native_ctx_v1 c{};
    c.size = sizeof(c);
    c.arg_count = 2, c.args[0] = 40, c.args[1] = 2;
    vise_status_t st = H->invoke_native(H->ctx, 0x1234, &c);
    note("script_native", st == VISE_OK ? static_cast<long long>(c.returns[0]) : -1);
    noteStatus("script_wait_too_long", H->script_wait(H->ctx, 70000));
    g_script = 3;
}
// VISE_STUB_LAST asks for a submenu made in vise_plugin_init's last statement: nothing comes after it, so the compiler
// makes the call a jump, and the host sees its own address as the caller's.
const MenuExt* g_last;
uint64_t g_lastPage;

vise_status_t start(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!vise_host_compatible(host)) return VISE_ERR_ABI_MISMATCH;
    H = host;
    info->abi_major = VISE_ABI_MAJOR, info->abi_minor = VISE_ABI_MINOR;
    info->name = sv("VISE stub"), info->version = sv("1.0"), info->author = sv("ViceHook tests");
    host->log(host->ctx, VISE_LOG_INFO, sv("stub says hello"));
    for (const char* c : {"script_tick", "events", "keyboard", "fibers", "overlay", "overlay_draw", "natives",
                          "target_image", "pause_menu", "hooks", "log_read", "no_such_capability"}) {
        int32_t on = -1;
        vise_status_t st = host->query_capability(host->ctx, sv(c), &on);
        note((std::string("cap_") + c).c_str(), st == VISE_OK ? on : -1);
    }
    noteStatus("register_tick", host->register_tick(host->ctx, tick, nullptr, &g_tick));
    noteStatus("register_hud", host->register_hud(host->ctx, hud, nullptr, &g_hud));
    noteStatus("register_key", host->register_key(host->ctx, key, nullptr, &g_key));
    noteStatus("subscribe_event", host->subscribe_event(host->ctx, sv("stub.ping"), onPing, nullptr, &g_sub));
    vise_handle_t s{};
    noteStatus("register_script", host->register_script(host->ctx, script, nullptr, &s));
    vise_handle_t u{};
    noteStatus("register_ui", host->register_ui(host->ctx, sv("tab"), nullptr, nullptr, &u));
    noteStatus("unregister_ui", host->unregister_ui(host->ctx, u));
    vise_pause_entry_desc_v1 pe{};
    pe.size = sizeof(pe), pe.label = sv("Stub");
    noteStatus("register_pause_entry", host->register_pause_entry(host->ctx, &pe, &u));
    noteStatus("unregister_pause_entry", host->unregister_pause_entry(host->ctx, u));
    noteStatus("set_pause_page_active", host->set_pause_page_active(host->ctx, u, 1));
    noteStatus("return_to_pause_entry", host->return_to_pause_entry(host->ctx, u));
    vise_native_ctx_v1 c{};
    c.size = sizeof(c);
    noteStatus("invoke_interface", host->invoke_interface(host->ctx, 1, 0, &c));
    noteStatus("invoke_native_at_init", host->invoke_native(host->ctx, 0x1234, &c));
    uint64_t hash = 0;
    noteStatus("resolve_native_name", host->resolve_native_name(host->ctx, sv("PLAYER::PLAYER_PED_ID"), &hash));
    note("resolve_native_name_is_player_ped_id", hash == 0x6471F11FF69D8A77ull);
    noteStatus("resolve_native_name_missing", host->resolve_native_name(host->ctx, sv("NO_SUCH_NATIVE"), &hash));
    int32_t open = -1;
    noteStatus("is_menu_open", host->is_menu_open(host->ctx, &open));
    note("is_menu_open_value", open);
    menuExt();
    noteStatus("emit_event", host->emit_event(host->ctx, sv("stub.ping"), sv("{\"n\":1}"), 0));
    noteStatus("emit_event_exclude_self", host->emit_event(host->ctx, sv("stub.ping"), sv("{\"n\":2}"), VISE_EVENT_EMIT_EXCLUDE_SELF));
    noteStatus("emit_event_star", host->emit_event(host->ctx, sv("*"), sv(""), 0));
    noteStatus("script_wait_at_init", host->script_wait(host->ctx, 0));
    HMODULE m = GetModuleHandleA("vise-menu.asi");
    auto get = m ? reinterpret_cast<const MenuExt*(VISE_CALL*)()>(GetProcAddress(m, "vise_menu_get_ext_v1")) : nullptr;
    if (get && GetEnvironmentVariableA("VISE_STUB_LAST", nullptr, 0)) g_last = get();
    return VISE_OK;
}
}  // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    const vise_status_t st = start(host, info);
    if (st != VISE_OK || !g_last) return st;
    return g_last->registerSubmenu("last", "Last page", nullptr, &g_lastPage);
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    vise_native_ctx_v1 c{};
    c.size = sizeof(c);
    c.arg_count = 2, c.args[0] = 20, c.args[1] = 3;
    const bool called = host->invoke_native(host->ctx, 0x1234, &c) == VISE_OK && c.returns[0] == 23;
    SetEnvironmentVariableA("VISE_STUB_SHUTDOWN", called ? "native" : "1");
    // Another thread has to get through a host function meanwhile, as a detour inside a native may call one. If it is
    // still stuck after 2 seconds, visetest fails, and it can crash too: the thread's code goes with this DLL.
    HANDLE t = CreateThread(nullptr, 0, [](void* h) -> DWORD {
        auto* api = static_cast<const vise_host_api_v1*>(h);
        return api->unregister_hook(api->ctx, vise_handle_t{}), 0;
    }, const_cast<vise_host_api_v1*>(host), 0, nullptr);
    SetEnvironmentVariableA("VISE_STUB_SHUTDOWN_THREAD", t && WaitForSingleObject(t, 2000) == WAIT_OBJECT_0 ? "ran" : "stuck");
    if (t) CloseHandle(t);
}

extern "C" __declspec(dllexport) const char* vise_stub_report(int* ticks, int* huds, int* pings, int* script) {
    *ticks = g_ticks, *huds = g_huds, *pings = g_pings, *script = g_script;
    return R.c_str();
}
extern "C" __declspec(dllexport) int vise_stub_menu(int* toggle) { return *toggle = g_menuToggle, g_menuAction; }
extern "C" __declspec(dllexport) void vise_stub_target(uint64_t rva) { g_target = rva; }

// ScriptHook VI's entry too, as Modmee has both: the host must start the plugin once, on VISE's table only.
int g_shviCalls;
extern "C" __declspec(dllexport) int shvi_plugin_load(const void*) { return ++g_shviCalls, 0; }
extern "C" __declspec(dllexport) void shvi_plugin_unload() { SetEnvironmentVariableA("VISE_STUB_SHVI_UNLOAD", "1"); }
extern "C" __declspec(dllexport) int vise_stub_shvi_calls() { return g_shviCalls; }
