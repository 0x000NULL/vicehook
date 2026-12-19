// A mod's pictures where the game shows its own (docs/PLUGINS.md "Pictures of a mod's own"): a map sprite of the mod's,
// a game sprite answered with a mod's picture, and a picture of the game's UI store answered with one. The mod's
// pictures are textures of a texture dictionary it streams as a loose file through vicerpf's mod loader
// (loose\<mod>\stream\<name>.ztd in the mods folder); ViceHook asks the game to load it and keeps it loaded until the plugins reload.
//
// Every game picture the UI shows is made in one of two lookups, both hooked:
// - P_TXD_IMAGE (build 1.0.2.1 game+0x1A2FED0): image*(provider, use, dictionary name64, texture joaat, rect*), by the
//   texture dictionary store. Map sprites are this (dictionary "blips", the texture the sprite's joaat), as are the
//   `~BLIP_...~` text icons and the layouts' pictures. A sprite answered with a mod's picture is looked up in the mod's
//   dictionary instead.
// - P_UI_STORE_IMAGE (game+0x4037A10): image*(self, args (+0x10 use), name64 key, rect*), by the loose UI store
//   (ttdb_ui.ttpf: phone icons, vehicle pictures). A key answered with a mod's picture goes to the first lookup with the
//   mod's dictionary and texture, with the same image provider (self+0x18) and use.
// The UI keeps an image it has made: a picture already on screen changes when its screen is made again.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "ttpf.h"

#include <MinHook.h>
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <shared_mutex>
#include <string>

namespace {

constexpr uint64_t kRequestTxd = 0x4B9BA7B224E42F80ull, kTxdLoaded = 0xEAF6001B418DA6E2ull, kTxdExists = 0x883D2D2F45FE9C4Dull,
                   kTxdRelease = 0x089D534D7DCD0C82ull;

struct Target { uint64_t dictionary; uint32_t texture; };
std::shared_mutex g_lock;
std::map<uint32_t, Target> g_sprites;   // a sprite's joaat -> the mod's texture (added and answered sprites alike)
std::map<uint64_t, Target> g_pictures;  // a UI store key -> the mod's texture
std::set<uint64_t> g_requested;         // dictionaries asked for: held until the plugins reload (script thread)
bool g_hooked = false;
ULONGLONG g_hookTried = 0;

using TxdImageFn = void*(__fastcall*)(void* provider, uint32_t use, uint64_t dictionary, uint32_t texture, const void* rect);
using StoreImageFn = void*(__fastcall*)(void* self, const uint8_t* args, uint64_t key, const void* rect);
TxdImageFn g_txdImage = nullptr;
StoreImageFn g_storeImage = nullptr;

void* __fastcall hkTxdImage(void* provider, uint32_t use, uint64_t dictionary, uint32_t texture, const void* rect) {
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        if (auto it = g_sprites.find(texture); it != g_sprites.end()) dictionary = it->second.dictionary, texture = it->second.texture;
    }
    return g_txdImage(provider, use, dictionary, texture, rect);
}

void* __fastcall hkStoreImage(void* self, const uint8_t* args, uint64_t key, const void* rect) {
    Target t{};
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        auto it = g_pictures.find(key);
        if (it == g_pictures.end()) return g_storeImage(self, args, key, rect);
        t = it->second;
    }
    void* provider = *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(self) + 0x18);
    return g_txdImage(provider, *reinterpret_cast<const uint32_t*>(args + 0x10), t.dictionary, t.texture, rect);
}

bool ensureHooks() {
    if (g_hooked) return true;
    if (!patternNeed({P_TXD_IMAGE, P_UI_STORE_IMAGE}).empty() || stoodDown()) return false;
    const ULONGLONG now = GetTickCount64();
    if (g_hookTried && now - g_hookTried < 5000) return false;  // MinHook may not run yet: tried again later
    g_hookTried = now;
    void* a = pattern(P_TXD_IMAGE).at;
    void* b = pattern(P_UI_STORE_IMAGE).at;
    MH_STATUS s = MH_CreateHook(a, reinterpret_cast<void*>(&hkTxdImage), reinterpret_cast<void**>(&g_txdImage));
    if (s == MH_OK) s = MH_CreateHook(b, reinterpret_cast<void*>(&hkStoreImage), reinterpret_cast<void**>(&g_storeImage));
    if (s == MH_OK) s = MH_EnableHook(a);
    if (s == MH_OK) s = MH_EnableHook(b);
    if (s != MH_OK) {
        MH_RemoveHook(a);
        MH_RemoveHook(b);
        vhLog("pictures: hooking the picture lookups failed (%s)", MH_StatusToString(s));
        return false;
    }
    g_hooked = true;
    vhLog("pictures: ready");
    return true;
}

uint32_t joaatOf(const std::string& s) {
    uint32_t h = 0;
    for (unsigned char c : s) h += static_cast<unsigned char>(std::tolower(c)), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11, h += h << 15;
    return h;
}

uint64_t call1(uint64_t native, uint64_t a, bool two = false) {
    nativeInit(native);
    nativePush64(a);
    if (two) nativePush64(0);
    return *nativeCall();
}

// The dictionary loaded (1), still loading (0), or not one the game has (-1). Script thread.
int load(const char* name) {
    if (!name || !*name) return -1;
    const uint64_t key = ttpf::name64(name);
    if (!(call1(kTxdExists, key) & 0xFF)) return -1;
    if (!g_requested.count(key)) g_requested.insert(key);
    call1(kRequestTxd, key, true);
    return (call1(kTxdLoaded, key) & 0xFF) ? 1 : 0;
}

// The mod's texture, its dictionary loaded and the hooks in; false (with the reason in the log) otherwise.
bool target(const char* what, const char* dictionary, const char* texture, Target* t) {
    if (!onScriptThread()) return false;
    if (std::string off = patternNeed({P_TXD_IMAGE, P_UI_STORE_IMAGE}); !off.empty()) return vhLog("%s: %s", what, off.c_str()), false;
    if (!texture || !*texture) return false;
    const int state = load(dictionary);
    if (state < 0) return vhLog("%s: no texture dictionary %s in the game (is its loose .ztd in the mods folder?)", what, dictionary ? dictionary : "(none)"), false;
    if (state == 0) return vhLog("%s: %s is still loading: pictureDictionaryLoad it first", what, dictionary), false;
    if (!ensureHooks()) return false;
    *t = {ttpf::name64(dictionary), joaatOf(texture)};
    return true;
}

}  // namespace

void picturesDrop() {  // script thread, a reload: every answer gone and the dictionaries let go
    {
        std::unique_lock<std::shared_mutex> lock(g_lock);
        g_sprites.clear();
        g_pictures.clear();
    }
    for (uint64_t key : g_requested) call1(kTxdRelease, key);
    g_requested.clear();
}

VH_API int pictureDictionaryLoad(const char* dictionary) {
    if (!onScriptThread()) return -1;
    return load(dictionary);
}

VH_API uint32_t mapSpriteAdd(const char* dictionary, const char* texture) {
    Target t;
    if (!target("mapSpriteAdd", dictionary, texture, &t)) return 0;
    // its own name, so it meets no game sprite: "vh:<dictionary>/<texture>"
    const uint32_t sprite = joaatOf(std::string("vh:") + dictionary + "/" + texture);
    std::unique_lock<std::shared_mutex> lock(g_lock);
    g_sprites[sprite] = t;
    return sprite;
}

VH_API BOOL mapSpriteSwap(uint32_t sprite, const char* dictionary, const char* texture) {
    Target t;
    if (!sprite || !target("mapSpriteSwap", dictionary, texture, &t)) return FALSE;
    std::unique_lock<std::shared_mutex> lock(g_lock);
    g_sprites[sprite] = t;
    return TRUE;
}

VH_API void mapSpriteRestore(uint32_t sprite) {
    std::unique_lock<std::shared_mutex> lock(g_lock);
    if (!sprite) return g_sprites.clear();
    g_sprites.erase(sprite);
}

VH_API BOOL uiPictureSwap(uint64_t key, const char* dictionary, const char* texture) {
    Target t;
    if (!key || !target("uiPictureSwap", dictionary, texture, &t)) return FALSE;
    std::unique_lock<std::shared_mutex> lock(g_lock);
    g_pictures[key] = t;
    return TRUE;
}

VH_API void uiPictureRestore(uint64_t key) {
    std::unique_lock<std::shared_mutex> lock(g_lock);
    if (!key) return g_pictures.clear();
    g_pictures.erase(key);
}
