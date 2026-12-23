// A mod's pictures where the game shows its own (docs/PLUGINS.md "Pictures of a mod's own"): a map sprite of the mod's,
// a game sprite answered with a mod's picture, and a picture of the game's UI store answered with one. The mod's
// pictures are textures of a texture dictionary it streams as a loose file through vicerpf's mod loader
// (loose\<mod>\stream\<name>.ztd in the mods folder); ViceHook asks the game to load it and keeps it loaded until the plugins reload.
//
// Every game picture the UI shows is made in one of two lookups, both hooked:
// - P_TXD_IMAGE (build 1.0.2.1 game+0x1A2FED0): image*(provider, use, dictionary name64, texture joaat, rect*), by the
//   texture dictionary store. Map sprites are this (the dictionary "blips" and the texture their record names, which
//   for 433 of the game's 1,565 isn't the sprite's own joaat), as are the `~BLIP_...~` text icons and the layouts'
//   pictures. A sprite answered with a mod's picture is looked up in the mod's dictionary instead.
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
#include <utility>

namespace {

constexpr uint64_t kRequestTxd = 0x4B9BA7B224E42F80ull, kTxdLoaded = 0xEAF6001B418DA6E2ull, kTxdExists = 0x883D2D2F45FE9C4Dull,
                   kTxdRelease = 0x089D534D7DCD0C82ull;

struct Target { uint64_t dictionary; uint32_t texture; };
std::shared_mutex g_lock;
std::map<uint32_t, Target> g_sprites;   // a sprite of mapSpriteAdd -> the mod's texture
// An answered sprite: the picture its record names, the mod's for it, and which swap came last. Sprites share pictures
// (343 of them are used by more than one sprite), so the last swap of a picture shows, and the one before it is back
// when that one is restored.
struct Swap { Target from, to; uint64_t order; };
std::map<uint32_t, Swap> g_swaps;
std::map<std::pair<uint64_t, uint32_t>, Target> g_answers;  // dictionary and texture -> the mod's, made from g_swaps
uint64_t g_swapOrder = 0;
std::map<uint64_t, Target> g_pictures;  // a UI store key -> the mod's texture
std::set<uint64_t> g_requested;         // dictionaries asked for: held until the plugins reload (script thread)
bool g_hooked = false;
ULONGLONG g_hookTried = 0;

// A sprite of the mod's own needs a record, as the map draws a marker's icon from its sprite's record (P_SPRITE_RECORD,
// game+0x1CC3750: the dictionary's name64 and the texture's joaat, a size and a background): the lookup has none
// for a sprite the game doesn't know. mapSpriteAdd makes one, a copy of blip_location_bank's with its dictionary and
// texture swapped for the mod's, and the lookup answers the new sprite with it. Records are kept for good: the map may
// hold one after a reload, which only takes them out of the lookup.
constexpr uint32_t kBankSprite = 0x8A7166BC;              // joaat("blip_location_bank"), its texture's too
// The record also names another sprite at +0x5C, joaat("blip_location_bank_tail"), which the pause map draws in its place
// (vicehook #86: with the bank's tail kept, the pause map showed the bank icon in the marker's colour; the record read
// in game 2026-12-20, b43dbg-58b374b: +0x54 blip_gang_bg, the background, +0x5C the tail). The copy gets 0
// there, as 1,262 of the game's 1,609 sprites have: the pause map then draws the sprite itself. Before, it got the mod's
// texture's joaat, and a texture named after one of the game's sprites made the pause map draw that one.
constexpr uint32_t kBankTail = 0x22C21F9A;
constexpr uint64_t kBlipsDictionary = 0x6D1CC0F2D54799BBull; // name64("blips")
constexpr size_t kRecordSize = 0x70;
std::map<uint32_t, void*> g_records;  // a sprite of mapSpriteAdd -> its record (guarded by g_lock)
using SpriteRecordFn = void*(__fastcall*)(uint32_t sprite);
SpriteRecordFn g_spriteRecord = nullptr;

void* __fastcall hkSpriteRecord(uint32_t sprite) {
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        if (auto it = g_records.find(sprite); it != g_records.end()) return it->second;
    }
    return g_spriteRecord(sprite);
}

using TxdImageFn = void*(__fastcall*)(void* provider, uint32_t use, uint64_t dictionary, uint32_t texture, const void* rect);
using StoreImageFn = void*(__fastcall*)(void* self, const uint8_t* args, uint64_t key, const void* rect);
TxdImageFn g_txdImage = nullptr;
StoreImageFn g_storeImage = nullptr;

void* __fastcall hkTxdImage(void* provider, uint32_t use, uint64_t dictionary, uint32_t texture, const void* rect) {
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        if (auto swap = g_answers.find({dictionary, texture}); swap != g_answers.end()) dictionary = swap->second.dictionary, texture = swap->second.texture;
        else if (auto it = g_sprites.find(texture); it != g_sprites.end()) dictionary = it->second.dictionary, texture = it->second.texture;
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
    if (!patternNeed({P_TXD_IMAGE, P_UI_STORE_IMAGE, P_SPRITE_RECORD}).empty() || stoodDown()) return false;
    const ULONGLONG now = GetTickCount64();
    if (g_hookTried && now - g_hookTried < 5000) return false;  // MinHook may not run yet: tried again later
    g_hookTried = now;
    void* a = pattern(P_TXD_IMAGE).at;
    void* b = pattern(P_UI_STORE_IMAGE).at;
    void* c = pattern(P_SPRITE_RECORD).at;
    MH_STATUS s = MH_CreateHook(a, reinterpret_cast<void*>(&hkTxdImage), reinterpret_cast<void**>(&g_txdImage));
    if (s == MH_OK) s = MH_CreateHook(b, reinterpret_cast<void*>(&hkStoreImage), reinterpret_cast<void**>(&g_storeImage));
    if (s == MH_OK) s = MH_CreateHook(c, reinterpret_cast<void*>(&hkSpriteRecord), reinterpret_cast<void**>(&g_spriteRecord));
    if (s == MH_OK) s = MH_EnableHook(a);
    if (s == MH_OK) s = MH_EnableHook(b);
    if (s == MH_OK) s = MH_EnableHook(c);
    if (s != MH_OK) {
        MH_RemoveHook(a);
        MH_RemoveHook(b);
        MH_RemoveHook(c);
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
    if (std::string off = patternNeed({P_TXD_IMAGE, P_UI_STORE_IMAGE, P_SPRITE_RECORD}); !off.empty()) return vhLog("%s: %s", what, off.c_str()), false;
    if (!texture || !*texture) return false;
    const int state = load(dictionary);
    if (state < 0) return vhLog("%s: no texture dictionary %s in the game (is its loose .ztd in the mods folder?)", what, dictionary ? dictionary : "(none)"), false;
    if (state == 0) return vhLog("%s: %s is still loading: pictureDictionaryLoad it first", what, dictionary), false;
    if (!ensureHooks()) return false;
    *t = {ttpf::name64(dictionary), joaatOf(texture)};
    return true;
}

// The picture a sprite's record names: its dictionary and texture, 0 and 0 for a sprite the game doesn't have. Where the
// two are in a record is read from blip_location_bank's. False when that one isn't laid out as expected. Script thread,
// the hooks in.
bool spritePicture(uint32_t sprite, Target* out) {
    *out = {};
    const auto* bank = static_cast<const uint8_t*>(g_spriteRecord(kBankSprite));
    if (!bank) return false;
    size_t dict = 0, tex = 0;
    int dicts = 0, texs = 0;
    for (size_t at = 8; at + 8 <= kRecordSize; at += 8)
        if (*reinterpret_cast<const uint64_t*>(bank + at) == kBlipsDictionary) dict = at, dicts++;
    for (size_t at = 8; at + 4 <= kRecordSize; at += 4)
        if (*reinterpret_cast<const uint32_t*>(bank + at) == kBankSprite) tex = at, texs++;
    if (dicts != 1 || texs != 1) return false;
    const uint8_t* record = nullptr;
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        if (auto it = g_records.find(sprite); it != g_records.end()) record = static_cast<const uint8_t*>(it->second);
    }
    if (!record) {
        record = static_cast<const uint8_t*>(g_spriteRecord(sprite));
        // null for a sprite the game doesn't have (the code of build 1.0.2.1). The compare is for a build that gives those a
        // default record: this name would get it too
        if (!record || record == g_spriteRecord(joaatOf("vh:no such sprite"))) return true;
    }
    *out = {*reinterpret_cast<const uint64_t*>(record + dict), *reinterpret_cast<const uint32_t*>(record + tex)};
    return true;
}

void answersMake() {  // g_lock held
    std::map<std::pair<uint64_t, uint32_t>, uint64_t> last;
    g_answers.clear();
    for (const auto& [sprite, s] : g_swaps) {
        uint64_t& order = last[{s.from.dictionary, s.from.texture}];
        if (s.order > order) order = s.order, g_answers[{s.from.dictionary, s.from.texture}] = s.to;
    }
}

}  // namespace

// blip_location_bank's record copied for a sprite of the mod's: its "blips" name64 and its own joaat (after the vtable)
// swapped for the mod's dictionary and texture, and no other sprite for the pause map (0 for the tail). TRUE only when the
// first two are there once each.
bool spriteRecordRewrite(uint8_t* record, size_t size, uint64_t dictionary, uint32_t texture, int* dict, int* tex) {
    *dict = *tex = 0;
    for (size_t at = 8; at + 8 <= size; at += 8)
        if (*reinterpret_cast<uint64_t*>(record + at) == kBlipsDictionary) *reinterpret_cast<uint64_t*>(record + at) = dictionary, ++*dict;
    int tails = 0;
    for (size_t at = 8; at + 4 <= size; at += 4) {
        uint32_t& v = *reinterpret_cast<uint32_t*>(record + at);
        if (v == kBankSprite) v = texture, ++*tex;
        else if (v == kBankTail) v = 0, ++tails;
    }
    return *dict == 1 && *tex == 1 && tails <= 1;
}

void picturesDrop() {  // script thread, a reload: every answer gone and the dictionaries let go
    {
        std::unique_lock<std::shared_mutex> lock(g_lock);
        g_sprites.clear();
        g_swaps.clear();
        g_answers.clear();
        g_pictures.clear();
        g_records.clear();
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
    // its record: blip_location_bank's, with the mod's dictionary and texture where that one has "blips" and its own
    const auto* bank = static_cast<const uint8_t*>(g_spriteRecord(kBankSprite));
    if (!bank) return vhLog("mapSpriteAdd: the game has no record for blip_location_bank to copy"), 0;
    auto* record = static_cast<uint8_t*>(_aligned_malloc(kRecordSize, 16));
    memcpy(record, bank, kRecordSize);
    int dict = 0, tex = 0;
    if (!spriteRecordRewrite(record, kRecordSize, t.dictionary, t.texture, &dict, &tex)) {
        _aligned_free(record);
        return vhLog("mapSpriteAdd: blip_location_bank's record isn't laid out as expected (dictionary %d, texture %d)", dict, tex), 0;
    }
    std::unique_lock<std::shared_mutex> lock(g_lock);
    if (auto it = g_records.find(sprite); it != g_records.end()) _aligned_free(record), record = static_cast<uint8_t*>(it->second);
    g_records[sprite] = record;  // not freed when the plugins reload: the map may hold it still
    g_sprites[sprite] = t;
    if (g_swaps.erase(sprite)) answersMake();  // added again: its own picture, not an older swap's
    return sprite;
}

VH_API BOOL mapSpriteSwap(uint32_t sprite, const char* dictionary, const char* texture) {
    Target t;
    if (!sprite || !target("mapSpriteSwap", dictionary, texture, &t)) return FALSE;
    Target from;
    if (!spritePicture(sprite, &from)) return vhLog("mapSpriteSwap: blip_location_bank's record isn't laid out as expected"), FALSE;
    if (!from.dictionary || !from.texture)
        return vhLog("mapSpriteSwap: the game has no map sprite 0x%08X, or one without a picture of its own", sprite), FALSE;
    std::unique_lock<std::shared_mutex> lock(g_lock);
    g_swaps[sprite] = {from, t, ++g_swapOrder};
    answersMake();
    return TRUE;
}

VH_API void mapSpriteRestore(uint32_t sprite) {
    std::unique_lock<std::shared_mutex> lock(g_lock);
    if (!sprite) return g_sprites.clear(), g_swaps.clear(), g_answers.clear();
    g_sprites.erase(sprite);
    if (g_swaps.erase(sprite)) answersMake();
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
