// A small ViceHook mod for reloadtest's checks of VISE's plugins folder: it imports one function of ViceHook.dll and says
// where it thinks it is. viseplug_vise.asi is the same with VISE's own entry point, so it is VISE's to load;
// viseplug_shvi.asi has ScriptHook VI's.
#include "../sdk/inc/main.h"

static HMODULE g_self;

extern "C" __declspec(dllexport) DWORD pluginPathW(wchar_t* buf, DWORD n) { return GetModuleFileNameW(g_self, buf, n); }
extern "C" __declspec(dllexport) uint32_t hookVersionSeen() { return getHookVersion(); }
#ifdef VISEPLUG_VISE
extern "C" __declspec(dllexport) int vise_plugin_init(void*) { return 0; }
#endif
#ifdef VISEPLUG_SHVI
extern "C" __declspec(dllexport) int shvi_plugin_load(const void*) { return 0; }
#endif

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) g_self = module;
    return TRUE;
}
