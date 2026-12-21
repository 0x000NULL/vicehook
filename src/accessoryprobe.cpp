// DIAGNOSTIC (branch b55-probe, not for main): hooks the game's two "take a worn piece off" functions with a pass-through that
// only logs who called (B55 plan step 1). Nothing is blocked.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <MinHook.h>
#include <windows.h>
#include <cstring>

namespace {
using CatFn = void(__fastcall*)(uint64_t obj, const uint32_t* slice, void* third, uint8_t flags);  // ViceHook's own call passes nullptr and 0x1D
using ItemFn = void(__fastcall*)(uint32_t ecs, uint32_t item, uint32_t zero);
CatFn g_cat;
ItemFn g_item;
uint8_t *g_catAt, *g_itemAt;
volatile LONG g_lines;
uint64_t g_base;
volatile uint32_t g_playerEcs;

void frames(char* out, size_t cap) {
    void* f[6] = {};
    const USHORT n = RtlCaptureStackBackTrace(2, 6, f, nullptr);
    out[0] = 0;
    for (USHORT i = 0; i < n; i++) {
        const uint64_t a = reinterpret_cast<uint64_t>(f[i]);
        char t[40];
        if (a >= g_base && a < g_base + 0x10000000) snprintf(t, sizeof(t), "game+%llX ", a - g_base);
        else snprintf(t, sizeof(t), "other+%llX ", a);
        strncat(out, t, cap - strlen(out) - 1);
    }
}

uint32_t ecsOf(Ped ped) {
    __try {
        const uint64_t obj = reinterpret_cast<uint64_t (*)(const Entity*)>(pattern(P_ENTITY_REF).at)(&ped);
        return obj ? *reinterpret_cast<const uint32_t*>(obj + 0x9C) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void __fastcall hkItem(uint32_t ecs, uint32_t item, uint32_t zero) {
    if (InterlockedIncrement(&g_lines) < 400) {
        char c[300];
        frames(c, sizeof(c));
        vhLog("accessory-probe: remove-item ecs %08X (%s) item %08X third %u thread %lu from %s", ecs, ecs == g_playerEcs ? "the player" : "other", item, zero, GetCurrentThreadId(), c);
    }
    g_item(ecs, item, zero);
}

void __fastcall hkCat(uint64_t obj, const uint32_t* slice, void* third, uint8_t flags) {
    if (InterlockedIncrement(&g_lines) < 400) {
        char c[300], cats[120] = "?";
        uint32_t ecs = 0, count = 0;
        __try {
            ecs = *reinterpret_cast<const uint32_t*>(obj + 0x9C);
            count = slice[2 * 0 + 2];  // slice = {u32* categories (8 bytes), u32 count, u32 pad}
            const uint32_t* cs = *reinterpret_cast<const uint32_t* const*>(slice);
            cats[0] = 0;
            for (uint32_t i = 0; i < count && i < 8; i++) snprintf(cats + strlen(cats), sizeof(cats) - strlen(cats), "%08X ", cs[i]);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        frames(c, sizeof(c));
        vhLog("accessory-probe: remove-categories ecs %08X (%s) count %u cats %s thread %lu flags %02X from %s", ecs, ecs == g_playerEcs ? "the player" : "other", count, cats, GetCurrentThreadId(), flags, c);
    }
    g_cat(obj, slice, third, flags);
}
}  // namespace

// on 1: hook both (once) and remember the player's entity id; on 0: unhook. Returns the number of hooks live, -1 when a pattern is missing.
VH_API int accessoryProbe(int on, Ped player, uint32_t* ecsOut) {
    g_base = reinterpret_cast<uint64_t>(gameBase());  // the game image (under larp the process is larp.exe)
    if (!patternNeed({P_ENTITY_REF, P_METAPED_REMOVE, P_METAPED_REMOVE_ITEM}).empty()) return -1;
    if (on) {
        g_playerEcs = ecsOf(player);
        if (ecsOut) *ecsOut = g_playerEcs;
        if (!g_catAt) {
            g_catAt = const_cast<uint8_t*>(pattern(P_METAPED_REMOVE).at), g_itemAt = const_cast<uint8_t*>(pattern(P_METAPED_REMOVE_ITEM).at);
            if (MH_CreateHook(g_catAt, (void*)&hkCat, reinterpret_cast<void**>(&g_cat)) != MH_OK) return g_catAt = nullptr, -1;
            if (MH_CreateHook(g_itemAt, (void*)&hkItem, reinterpret_cast<void**>(&g_item)) != MH_OK) return MH_RemoveHook(g_catAt), g_catAt = nullptr, -1;
        }
        MH_EnableHook(g_catAt), MH_EnableHook(g_itemAt);
        return 2;
    }
    if (g_catAt) MH_DisableHook(g_catAt), MH_DisableHook(g_itemAt);
    return 0;
}

// ---- second probe (B55, not for main): what the player could wear, and the keys to put it on
namespace {
uint8_t* inventoryNow() {
    __try {
        return reinterpret_cast<uint8_t* (*)()>(pattern(P_LOCAL_INVENTORY).at)();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
int wardrobeItems(uint32_t* out, int cap) {
    __try {
        uint8_t* inv = inventoryNow();
        if (!inv) return -1;
        const uint8_t* container = *reinterpret_cast<uint8_t* const*>(inv + 0x90);
        const uint8_t* children = *reinterpret_cast<uint8_t* const*>(container + 8);
        const uint32_t count = *reinterpret_cast<const uint16_t*>(container + 0x10);
        int n = 0;
        for (uint32_t i = 0; i < count && n < cap; i++) {
            const uint8_t* child = *reinterpret_cast<uint8_t* const*>(children + i * 8ull);
            const uint8_t* info = *reinterpret_cast<uint8_t* const*>(child + 0x38);
            if (info) out[n++] = *reinterpret_cast<const uint32_t*>(info - 8);
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool makeKey(Ped ped, uint32_t item, uint8_t key[12]) {
    __try {
        const uint64_t obj = reinterpret_cast<uint64_t (*)(const Entity*)>(pattern(P_ENTITY_REF).at)(&ped);
        if (!obj) return false;
        const uint64_t model = *reinterpret_cast<const uint64_t*>(obj + 0x20);
        if (model < 0x10000) return false;
        const uint32_t g = *reinterpret_cast<const uint32_t*>(model + 0x264);
        alignas(16) uint8_t k[16] = {};
        reinterpret_cast<void (*)(uint8_t*, uint32_t, uint32_t, uint32_t)>(pattern(P_ITEM_KEY).at)(k, item, g != 0 && g != 0xF6A70676u ? 1u : 0u, 0u);
        k[10] = 0x0F;
        if (*reinterpret_cast<const uint32_t*>(k) != item || k[11] != 0xFF) return false;
        memcpy(key, k, 12);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

// The items in the player's wardrobe (the entry hashes), up to CAP: how many, -1 when it can't be read.
VH_API int accessoryWardrobe(uint32_t* items, int cap) {
    if (!patternNeed({P_LOCAL_INVENTORY}).empty()) return -1;
    return wardrobeItems(items, cap);
}
// The key that puts ITEM on PED (as the game's own key builder makes it for that body): TRUE when there is one.
VH_API BOOL accessoryKeyFor(Ped ped, uint32_t item, uint8_t* key12) {
    if (!patternNeed({P_ENTITY_REF, P_ITEM_KEY}).empty()) return FALSE;
    return makeKey(ped, item, key12);
}
