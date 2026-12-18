// A VISE plugin's own second DLL, which the plugin loads itself (as Modmee's modmee.asi loads modmee_core.dll) and
// which looks for vise-menu.asi: visetest checks the host's lookup reaches it too.
#include <windows.h>

extern "C" __declspec(dllexport) int stub_core_finds_menu() {
    HMODULE m = GetModuleHandleA("vise-menu.asi");
    return m && GetProcAddress(m, "vise_menu_get_ext_v1") ? 1 : 0;
}
