// Plugin whose menu pages come and go, for tests/pluginpages.py. It runs in the plugin simulator (sdk/sim) and loads
// ViceMenu itself, once its first pages are there. The environment says how:
//   PAGES_MENU   the ViceMenu.asi to load
//   PAGES_FIRST  how many pages are there before it
//   PAGES_MORE   how many F13 adds
// F14 takes every page out and puts the same number back under new titles, all in one go.
#include <windows.h>

#include <cstdlib>
#include <string>
#include <vector>

#include "../sdk/inc/main.h"

namespace {
HMODULE g_self;
DWORD g_key;
std::vector<int> g_pages;
int g_round;

std::string env(const char* name) {
    char v[MAX_PATH] = "";
    GetEnvironmentVariableA(name, v, sizeof(v));
    return v;
}

void add(int n) {
    for (int i = 0; i < n; i++) {
        const std::string title = "Page " + std::to_string(g_pages.size() + 1) + " round " + std::to_string(g_round);
        const int page = menuPageAdd(g_self, title.c_str());
        VhMenuItem item{sizeof(VhMenuItem), VH_ITEM_ACTION, "Go"};
        menuItemAdd(page, &item);
        g_pages.push_back(page);
    }
}

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL up) {
    if (!up) g_key = key;
}

void script() {
    add(atoi(env("PAGES_FIRST").c_str()));
    if (!LoadLibraryA(env("PAGES_MENU").c_str())) logLine("ViceMenu didn't load");
    for (;;) {
        if (g_key == VK_F13) add(atoi(env("PAGES_MORE").c_str()));
        if (g_key == VK_F14) {
            const int n = static_cast<int>(g_pages.size());
            for (int page : g_pages) menuPageRemove(page);
            g_pages.clear();
            g_round++;
            add(n);
        }
        g_key = 0;
        scriptWait(0);
    }
}
}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        scriptRegister(module, script);
        keyboardHandlerRegister(onKey);
    }
    return TRUE;
}
