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
//
// A picture made at run time (uiPictureLoad, uiPicturePixels) needs no dictionary: its texture is made from the pixels with
// the game's own P_TEXTURE_CREATE when the UI first asks for it, on the thread that asks, and P_UI_IMAGE_WRAP puts the UI's
// image around it. The image holds a reference of its own. P_TEXTURE_FREE is for the last reference only: at the end of the
// frame the game stops on an int3 when another one is left. So a texture we let go waits until its images are gone.
// The UI asks for the image of a store key only when P_UI_PICTURE_READY says the key is loaded and P_UI_PICTURE_SIZE gives it a
// size. The store knows neither for a name of ours, so both are hooked too and answer for our keys (g_known).
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"
#include "gate.h"
#include "ttpf.h"

#include <MinHook.h>
#include <windows.h>
#include <wincodec.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <map>
#include <mutex>
#include <new>
#include <set>
#include <shared_mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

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
std::map<uint64_t, uint64_t> g_bound;   // a UI store key -> the key of a picture in g_made (uiPictureBind)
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

// A picture made at run time. PX is RGBA8 with straight alpha, and empty once the texture is made.
struct Made { uint16_t w, h; std::vector<uint8_t> px; void* texture; bool failed; };
std::mutex g_madeLock;  // never taken with g_lock held, nor g_lock with it
std::map<uint64_t, Made> g_made;  // the name's name64 -> the picture
std::atomic<bool> g_anyMade{false};
std::vector<void*> g_going;  // textures let go, their last reference still ours (guarded by g_madeLock)
int g_madeLines = 0;         // log lines on textures so far, 64 at most: a script may make a new picture often (guarded by g_madeLock)
using TextureCreateFn = void*(__fastcall*)(uint64_t name, const void* desc, uint8_t, uint32_t, const void* data, uint32_t, uint8_t, const void* zero16,
                                           uint64_t, uint64_t);
using ImageWrapFn = void*(__fastcall*)(void* provider, void* texture, uint32_t, uint32_t use, uint32_t slot, uint64_t key, const void* rect);
using TextureFreeFn = void(__fastcall*)(void* texture);

// What the UI asks about a picture of ours before it draws it, apart from g_made: a caller of these two can hold a lock of the
// game's, so they only read this and never wait for a texture being made.
enum KnownAsk { kAskReady, kAskSize, kAskImage, kAsks };
struct Known {
    uint16_t w = 0, h = 0;
    std::atomic<uint32_t> by[kAsks] = {};  // the thread that asked first, for the log
    bool told[kAsks] = {};                 // script thread
};
std::shared_mutex g_knownLock;  // always the last one taken: nothing is locked or called with it held
std::map<uint64_t, Known> g_known;
std::atomic<bool> g_knownNews{false};  // a first ask the log doesn't have yet

void knownPut(uint64_t key, int w, int h) {
    std::unique_lock<std::shared_mutex> lock(g_knownLock);
    Known& k = g_known[key];
    k.w = static_cast<uint16_t>(w), k.h = static_cast<uint16_t>(h);
}
void knownDrop(uint64_t key) {
    std::unique_lock<std::shared_mutex> lock(g_knownLock);
    g_known.erase(key);
}
bool known(uint64_t key, KnownAsk ask, float* size = nullptr) {
    if (!g_anyMade.load(std::memory_order_acquire)) return false;
    std::shared_lock<std::shared_mutex> lock(g_knownLock);
    const auto it = g_known.find(key);
    if (it == g_known.end()) return false;
    uint32_t none = 0;
    if (!it->second.by[ask].load(std::memory_order_relaxed) && it->second.by[ask].compare_exchange_strong(none, GetCurrentThreadId()))
        g_knownNews.store(true, std::memory_order_release);
    if (size) size[0] = it->second.w, size[1] = it->second.h;
    return true;
}
void knownLog() {  // script thread, each frame: who asked for a picture first
    if (!g_knownNews.exchange(false, std::memory_order_acquire)) return;
    static constexpr const char* kWhat[kAsks] = {"asked if it is loaded", "asked for its size", "got its image"};
    struct Line { uint64_t key; int ask; uint32_t by; };
    std::vector<Line> lines;
    {
        std::shared_lock<std::shared_mutex> lock(g_knownLock);
        for (auto& [key, k] : g_known)
            for (int i = 0; i < kAsks; i++)
                if (const uint32_t by = k.by[i].load(std::memory_order_relaxed); by && !k.told[i]) k.told[i] = true, lines.push_back({key, i, by});
    }
    for (const Line& l : lines) {
        {
            std::lock_guard<std::mutex> lock(g_madeLock);
            if (g_madeLines >= 64) return;
            g_madeLines++;
        }
        vhLog("pictures: the UI %s, %016llX (thread %u)", kWhat[l.ask], static_cast<unsigned long long>(l.key), l.by);
    }
}

using PictureReadyFn = bool(__fastcall*)(const uint8_t* ref);
using PictureSizeFn = void(__fastcall*)(float* out, uint64_t key);
PictureReadyFn g_pictureReady = nullptr;
PictureSizeFn g_pictureSize = nullptr;

bool __fastcall hkPictureReady(const uint8_t* ref) {
    return known(*reinterpret_cast<const uint64_t*>(ref + 8), kAskReady) || g_pictureReady(ref);
}
void __fastcall hkPictureSize(float* out, uint64_t key) {
    if (!known(key, kAskSize, out)) g_pictureSize(out, key);
}

struct TextureDesc { uint16_t w, h, slices; uint8_t dimension, format, tile, samples, mips, flags[3]; };
struct TextureData { const void* pixels; uint64_t size, rest[3]; };
static_assert(sizeof(TextureDesc) == 14 && sizeof(TextureData) == 0x28);

void* textureMake(const Made& m) {
    const TextureDesc desc{m.w, m.h, 1, 1, 28 /* DXGI_FORMAT_R8G8B8A8_UNORM */, 0xFF, 0, 1, {}};
    const TextureData data{m.px.data(), m.px.size(), {}};
    alignas(16) const uint8_t none[16] = {};
    return reinterpret_cast<TextureCreateFn>(pattern(P_TEXTURE_CREATE).at)(0, &desc, 0, 2, &data, 8, 0, none, 0, 0);
}
uint16_t textureRefs(const void* texture) { return *reinterpret_cast<const volatile uint16_t*>(static_cast<const uint8_t*>(texture) + 0x46); }
void textureGo(void* texture) {  // g_madeLock held, and the texture out of g_made, so no new image can take it
    if (texture) g_going.push_back(texture);
}

// The UI's image of the picture KEY; null when there is none, or the game made no texture of it. The lock is held until the
// image has its own reference, so uiPictureRelease can't free the texture before. No name64 goes to the game: it would ask
// its own store for that key.
void* madeImage(uint64_t key, void* provider, uint32_t use, const void* rect) {
    if (!g_anyMade.load(std::memory_order_acquire)) return nullptr;
    std::lock_guard<std::mutex> lock(g_madeLock);
    auto it = g_made.find(key);
    if (it == g_made.end() || it->second.failed) return nullptr;
    Made& m = it->second;
    if (!m.texture) {
        m.texture = textureMake(m);
        m.failed = !m.texture;
        std::vector<uint8_t>().swap(m.px);
        if (m.failed) knownDrop(key);  // not loaded any more: the UI would ask for it in vain
        if (m.failed) return vhLog("pictures: the game made no texture for %016llX (%d x %d)", static_cast<unsigned long long>(key), m.w, m.h), nullptr;
        if (g_madeLines < 64) g_madeLines++, vhLog("pictures: made a texture for %016llX (%d x %d)", static_cast<unsigned long long>(key), m.w, m.h);
    }
    known(key, kAskImage);
    alignas(16) uint8_t box[16];
    memcpy(box, rect, sizeof(box));
    return reinterpret_cast<ImageWrapFn>(pattern(P_UI_IMAGE_WRAP).at)(provider, m.texture, 0, use, 0x3FFFFF /* no store slot */, 0, box);
}

void* __fastcall hkTxdImage(void* provider, uint32_t use, uint64_t dictionary, uint32_t texture, const void* rect) {
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        if (auto swap = g_answers.find({dictionary, texture}); swap != g_answers.end()) dictionary = swap->second.dictionary, texture = swap->second.texture;
        else if (auto it = g_sprites.find(texture); it != g_sprites.end()) dictionary = it->second.dictionary, texture = it->second.texture;
    }
    // a mod may use a picture's name as a texture dictionary: it has that one picture, whatever the texture
    if (void* image = madeImage(dictionary, provider, use, rect)) return image;
    return g_txdImage(provider, use, dictionary, texture, rect);
}

void* __fastcall hkStoreImage(void* self, const uint8_t* args, uint64_t key, const void* rect) {
    Target t{};
    uint64_t made = key;
    {
        std::shared_lock<std::shared_mutex> lock(g_lock);
        if (auto it = g_pictures.find(key); it != g_pictures.end()) t = it->second;
        else if (auto bound = g_bound.find(key); bound != g_bound.end()) made = bound->second;
    }
    void* provider = *reinterpret_cast<void* const*>(static_cast<const uint8_t*>(self) + 0x18);
    const uint32_t use = *reinterpret_cast<const uint32_t*>(args + 0x10);
    if (t.dictionary) return g_txdImage(provider, use, t.dictionary, t.texture, rect);
    if (void* image = madeImage(made, provider, use, rect)) return image;
    return g_storeImage(self, args, key, rect);
}

bool ensureHooks() {
    if (g_hooked) return true;
    if (!patternNeed({P_TXD_IMAGE, P_UI_STORE_IMAGE, P_SPRITE_RECORD}).empty() || stoodDown()) return false;
    const ULONGLONG now = GetTickCount64();
    if (g_hookTried && now - g_hookTried < 5000) return false;  // MinHook may not run yet: tried again later
    g_hookTried = now;
    const OwnHook all[3] = {
        {pattern(P_TXD_IMAGE).at, reinterpret_cast<void*>(&hkTxdImage), reinterpret_cast<void**>(&g_txdImage)},
        {pattern(P_UI_STORE_IMAGE).at, reinterpret_cast<void*>(&hkStoreImage), reinterpret_cast<void**>(&g_storeImage)},
        {pattern(P_SPRITE_RECORD).at, reinterpret_cast<void*>(&hkSpriteRecord), reinterpret_cast<void**>(&g_spriteRecord)},
    };
    if (const MH_STATUS s = hookAll(all, 3); s != MH_OK) {
        vhLog("pictures: hooking the picture lookups failed (%s)", MH_StatusToString(s));
        return false;
    }
    g_hooked = true;
    vhLog("pictures: ready");
    return true;
}

// The two questions the UI asks before it draws a picture, for the pictures made at run time only.
bool ensureKnownHooks() {
    static bool hooked = false;
    static ULONGLONG tried = 0;
    if (hooked) return true;
    const ULONGLONG now = GetTickCount64();
    if (tried && now - tried < 5000) return false;  // as ensureHooks
    tried = now;
    const OwnHook both[2] = {
        {pattern(P_UI_PICTURE_READY).at, reinterpret_cast<void*>(&hkPictureReady), reinterpret_cast<void**>(&g_pictureReady)},
        {pattern(P_UI_PICTURE_SIZE).at, reinterpret_cast<void*>(&hkPictureSize), reinterpret_cast<void**>(&g_pictureSize)},
    };
    if (const MH_STATUS s = hookAll(both, 2); s != MH_OK) {
        vhLog("pictures: hooking the UI's questions about a picture failed (%s)", MH_StatusToString(s));
        return false;
    }
    return hooked = true;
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

// ---- pictures made at run time ----

constexpr int kSideMax = 4096;

std::wstring wide(const char* utf8) {
    std::wstring w(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, utf8, -1, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w.data(), static_cast<int>(w.size()));
    if (!w.empty()) w.pop_back();
    return w;
}

bool madeReady(const char* what, const char* name) {
    if (!onScriptThread()) return false;
    if (!name || !*name) return vhLog("%s: a picture needs a name", what), false;
    if (std::string off = patternNeed({P_TXD_IMAGE, P_UI_STORE_IMAGE, P_SPRITE_RECORD, P_TEXTURE_CREATE, P_UI_IMAGE_WRAP, P_TEXTURE_FREE,
                                       P_UI_PICTURE_READY, P_UI_PICTURE_SIZE});
        !off.empty())
        return vhLog("%s: %s", what, off.c_str()), false;
    return ensureHooks() && ensureKnownHooks();
}

uint64_t madePut(const char* name, int w, int h, std::vector<uint8_t>&& px) {
    const uint64_t key = ttpf::name64(name);
    std::lock_guard<std::mutex> lock(g_madeLock);
    Made& m = g_made[key];
    textureGo(m.texture);
    m = {static_cast<uint16_t>(w), static_cast<uint16_t>(h), std::move(px), nullptr, false};
    knownPut(key, w, h);  // after the picture is there: from here on the UI may ask for it
    g_anyMade.store(true, std::memory_order_release);
    return key;
}

// The first frame of a picture file as RGBA8 with straight alpha. On a thread of its own, as COM may be set up another way
// on the game's.
bool decodeRgba(const std::wstring& path, int* w, int* h, std::vector<uint8_t>* px, const char** why) {
    IWICImagingFactory* wic = nullptr;
    IWICBitmapDecoder* dec = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* conv = nullptr;
    UINT cw = 0, ch = 0;
    bool ok = false;
    *why = "not a picture Windows can read";
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
        *why = "Windows' picture decoder didn't start";
    } else if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec))) {
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) *why = "no such file";
    } else if (SUCCEEDED(dec->GetFrame(0, &frame)) && SUCCEEDED(frame->GetSize(&cw, &ch))) {
        if (!cw || !ch || cw > kSideMax || ch > kSideMax) {
            *why = "a side is over 4096 pixels";
        } else if (SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
                   SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut))) {
            try {
                px->resize(static_cast<size_t>(cw) * ch * 4);
                ok = SUCCEEDED(conv->CopyPixels(nullptr, cw * 4, static_cast<UINT>(px->size()), px->data()));
            } catch (const std::bad_alloc&) {
                *why = "not enough memory";
            }
            *w = static_cast<int>(cw), *h = static_cast<int>(ch);
        }
    }
    if (conv) conv->Release();
    if (frame) frame->Release();
    if (dec) dec->Release();
    if (wic) wic->Release();
    return ok;
}

void madeDrop() {
    std::lock_guard<std::mutex> lock(g_madeLock);
    {
        std::unique_lock<std::shared_mutex> all(g_knownLock);
        g_known.clear();
    }
    for (auto& [key, m] : g_made) textureGo(m.texture);
    g_made.clear();
    g_anyMade.store(false, std::memory_order_release);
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

void picturesTick() {  // script thread, each frame: the textures no image holds any more go back to the game
    knownLog();
    constexpr size_t kPerFrame = 256;  // the game's list for the end of the frame has 4,096 places, and a full one stops the game
    std::vector<void*> free;
    {
        std::lock_guard<std::mutex> lock(g_madeLock);
        if (g_going.empty()) return;
        std::vector<void*> stay;
        for (void* t : g_going) (free.size() < kPerFrame && textureRefs(t) == 1 ? free : stay).push_back(t);
        g_going.swap(stay);
        if (!free.empty() && g_madeLines < 64) g_madeLines++, vhLog("pictures: %zu let go, %zu still in use", free.size(), g_going.size());
    }
    for (void* t : free) reinterpret_cast<TextureFreeFn>(pattern(P_TEXTURE_FREE).at)(t);
}

void picturesDrop() {  // script thread, a reload: every answer gone and the dictionaries let go
    {
        std::unique_lock<std::shared_mutex> lock(g_lock);
        g_sprites.clear();
        g_swaps.clear();
        g_answers.clear();
        g_pictures.clear();
        g_bound.clear();
        g_records.clear();
    }
    madeDrop();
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
    g_bound.erase(key);
    return TRUE;
}

VH_API void uiPictureRestore(uint64_t key) {
    std::unique_lock<std::shared_mutex> lock(g_lock);
    if (!key) return g_pictures.clear(), g_bound.clear();
    g_pictures.erase(key);
    g_bound.erase(key);
}

VH_API uint64_t uiPictureLoad(const char* path, const char* name) {
    if (!path || !*path || !madeReady("uiPictureLoad", name)) return 0;
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    const char* why = "";
    bool ok = false;
    const std::wstring file = wide(path);
    try {
        std::thread([&] {
            const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
            ok = decodeRgba(file, &w, &h, &px, &why);
            if (com) CoUninitialize();
        }).join();
    } catch (const std::system_error&) {
        why = "Windows gave no thread to read it on";
    }
    if (!ok) return vhLog("uiPictureLoad: %s: %s", path, why), 0;
    return madePut(name, w, h, std::move(px));
}

VH_API uint64_t uiPicturePixels(const char* name, int w, int h, const void* rgba) {
    if (!madeReady("uiPicturePixels", name)) return 0;
    if (!rgba || w < 1 || h < 1 || w > kSideMax || h > kSideMax)
        return vhLog("uiPicturePixels: %s: %s", name, rgba ? "a side is 1 to 4096 pixels" : "no pixels"), 0;
    const auto* p = static_cast<const uint8_t*>(rgba);
    std::vector<uint8_t> px;
    try {
        px.assign(p, p + static_cast<size_t>(w) * h * 4);
    } catch (const std::bad_alloc&) {
        return vhLog("uiPicturePixels: %s: not enough memory", name), 0;
    }
    return madePut(name, w, h, std::move(px));
}

VH_API BOOL uiPictureRelease(uint64_t key) {
    {
        std::lock_guard<std::mutex> lock(g_madeLock);
        auto it = g_made.find(key);
        if (it == g_made.end()) return FALSE;
        knownDrop(key);
        textureGo(it->second.texture);
        g_made.erase(it);
        g_anyMade.store(!g_made.empty(), std::memory_order_release);
    }
    std::unique_lock<std::shared_mutex> lock(g_lock);
    for (auto it = g_bound.begin(); it != g_bound.end();) it = it->second == key ? g_bound.erase(it) : std::next(it);
    return TRUE;
}

VH_API BOOL uiPictureBind(uint64_t key, uint64_t picture) {
    if (!key) return FALSE;
    if (picture) {
        std::lock_guard<std::mutex> lock(g_madeLock);
        if (!g_made.count(picture)) return FALSE;
    }
    std::unique_lock<std::shared_mutex> lock(g_lock);
    if (!picture) return g_bound.erase(key) != 0;
    g_bound[key] = picture;
    g_pictures.erase(key);
    return TRUE;
}
