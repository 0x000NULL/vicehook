// A ScriptHook VI plugin for shvitest: built against the MIT header for that interface (sdk/compat/shvi/shvi.h), it
// calls every function of the table and writes down what came back. shvitest reads that with shvi_stub_report.
#include <windows.h>

#include <cstdio>
#include <string>

#include "../sdk/compat/shvi/shvi.h"

namespace {
const shvi_api* A;
std::string R;
int g_ticks, g_script;
uint64_t g_target;
int (*g_original)(int);

void note(const char* what, long long v) {
    char b[160];
    snprintf(b, sizeof(b), "%s=%lld\n", what, v);
    R += b;
}
int detour(int x) { return g_original(x) * 2; }

void tick(void*) {
    if (++g_ticks != 1) return;
    A->native_init(0x1234);
    A->native_push64(2), A->native_push64(3);
    note("native_call", static_cast<long long>(A->native_call()[0]));
    A->native_init(shvi_engine_hash("PLAYER_PED_ID"));  // by name: bound to the id in ViceHook's table
    note("native_by_name_exists", A->native_exists(shvi_engine_hash("PLAYER_PED_ID")));
    note("native_exists_made_up", A->native_exists(0x1234));
    note("native_exists_missing", A->native_exists(0x9999));
    size_t size = 0;
    note("game_image", A->game_image(&size) != nullptr && size > 0);
    uint32_t matches = 99;
    note("game_find_bad_pattern", A->game_find("ZZ", &matches) == nullptr && matches == 0);
    uint64_t args[3] = {40, 2, 0}, ret = 0;
    note("game_call", A->game_call(reinterpret_cast<void*>(+[](uint64_t a, uint64_t b) { return a + b; }), 0, args, 2, &ret));
    note("game_call_result", static_cast<long long>(ret));
    note("game_call_script_heap", A->game_call(reinterpret_cast<void*>(&detour), SHVI_CALL_SCRIPT_HEAP, args, 1, &ret));
    note("game_call_too_many", A->game_call(reinterpret_cast<void*>(&detour), 0, args, 13, &ret));
    if (g_target) {
        note("game_hook", A->game_hook(SHVI_THIS_MODULE, reinterpret_cast<void*>(g_target), reinterpret_cast<void*>(&detour),
                                       reinterpret_cast<void**>(&g_original)));
    }
    shvi_entity_ref ref{};
    note("ped_create_in_tick", A->ped_create(1, 0, 0, 0, 0, 1000, &ref));
    note("input_block", A->input_block(SHVI_INPUT_BLOCK_KEYBOARD));
    note("input_block_bad", A->input_block(0x80));
    note("notify", A->notify("ScriptHook VI stub", 3000));
}

void script(void*) {
    g_script = 1;
    A->script_wait(0);
    g_script = 2;
}

void key(uint32_t vk, int down, void*) {
    char b[64];
    snprintf(b, sizeof(b), "key=%u/%d\n", vk, down);
    R += b;
}
// The start of vise-menu.asi's table (tests/visestub.cpp has it whole). SHVI_STUB_LAST asks for a submenu made in
// shvi_plugin_load's last statement: nothing comes after it, so the compiler makes the call a jump, and the host sees its
// own address as the caller's.
struct MenuExt {
    uint32_t size;
    uint16_t major, minor;
    int (*registerSubmenu)(const char*, const char*, const char*, uint64_t*);  // 0 is OK, as here
};
const MenuExt* g_last;
uint64_t g_lastPage;

int start(const shvi_api* api) {
    if (!shvi_api_compatible(api)) return SHVI_E_ABI_MISMATCH;
    A = api;
    note("abi", api->abi_major * 100 + api->abi_minor);
    api->log("stub says hello");
    note("game_build", api->game_build());
    note("game_name", api->game_name() && *api->game_name());
    note("is_blocked", api->is_blocked());
    note("script_register", api->script_register(SHVI_THIS_MODULE, script, nullptr));
    note("tick_register", api->tick_register(SHVI_THIS_MODULE, tick, nullptr));
    note("keyboard_register", api->keyboard_register(key, nullptr));
    note("global_ptr", api->global_ptr(0) == nullptr);
    note("world_get_all", api->world_get_all(SHVI_ENTITY_PED, nullptr, 0));
    note("entity_ptr", api->entity_ptr(nullptr) == nullptr);
    note("static_ptr", api->static_ptr(1, 2, 3) == nullptr);
    note("present_register", api->present_register(nullptr, nullptr));
    note("present_unregister", api->present_unregister(nullptr, nullptr));
    note("script_function_call", api->script_function_call(1, 2, nullptr, 0, nullptr, 0));
    uint64_t pin = 0;
    note("script_object_pin", api->script_object_pin(1, &pin));
    note("script_object_unpin", api->script_object_unpin(1));
    note("hud_subtitle_show", api->hud_subtitle_show("x", 1000));
    note("hud_subtitle_clear", api->hud_subtitle_clear());
    note("hud_help_show", api->hud_help_show("x", 1000, &pin));
    note("hud_help_clear", api->hud_help_clear(1));
    note("script_context_enter", api->script_context_enter(1));
    note("script_context_leave", api->script_context_leave());
    note("script_native_task", api->script_native_task(1, 2, nullptr, 0, &pin));
    int32_t done = 0;
    note("script_task_is_completed", api->script_task_is_completed(1, &done));
    note("script_owner_tick", api->script_owner_tick());
    uint32_t id = 0;
    note("texture_load_missing", api->texture_load(SHVI_THIS_MODULE, "no-such-picture.png", &id));
    note("draw_image", api->draw_image(0, 0.1f, 0.1f, 0.2f, 0.2f, 0xFFFFFFFF));
    note("game_unhook_unknown", api->game_unhook(reinterpret_cast<void*>(&detour)));
    auto get = reinterpret_cast<const MenuExt* (*)()>(GetProcAddress(GetModuleHandleW(nullptr), "vise_menu_get_ext_v1"));
    if (get && GetEnvironmentVariableA("SHVI_STUB_LAST", nullptr, 0)) g_last = get();
    return SHVI_OK;
}
}  // namespace

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* api) {
    const int r = start(api);
    if (r != SHVI_OK || !g_last) return r;
    return g_last->registerSubmenu("last", "Last page", nullptr, &g_lastPage);
}
extern "C" SHVI_PLUGIN_EXPORT void shvi_plugin_unload(void) {
    A->native_init(0x1234);
    A->native_push64(20), A->native_push64(3);
    const uint64_t* r = A->native_call();
    SetEnvironmentVariableA("SHVI_STUB_UNLOAD", r && r[0] == 23 ? "native" : "1");
}
extern "C" __declspec(dllexport) const char* shvi_stub_report(int* ticks, int* script) {
    *ticks = g_ticks, *script = g_script;
    return R.c_str();
}
extern "C" __declspec(dllexport) void shvi_stub_target(uint64_t addr) { g_target = addr; }
