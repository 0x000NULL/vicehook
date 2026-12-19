// W14 research only, never for main: a row of our own in the map's filter tree (vh-reach's w12-w13-research.md, build
// 1.0.2.1). The tree's table is the pointer at game+0x98F80B8: nodes by key in map A (+0x20 mask count, +0x28 groups of
// 0x210, slot 0x20: key +0, node +0x10; a node's children: count +0x1C, entries of 0x28 from +0x20, key first) or map B
// (+0x30, +0x38; count +0xC, entries from +0x10); records by key read through f_2b14cf0; a row's members through
// f_2b15ab0. rowDbg(1, parent, key, label) gives the parent node a longer child list with KEY after its first child,
// answers f_2b14cf0 for KEY with a copy of that child's record with LABEL, and f_2b15ab0 with that child's members.
// rowDbg(2, parent) lists a node's children with their labels; rowDbg(0) puts it all back.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <MinHook.h>
#include <intrin.h>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

namespace {
uintptr_t g_base;
using KeyFn = void*(__fastcall*)(uint32_t);
KeyFn g_record, g_members;
using CheckFn = bool(__fastcall*)(uint32_t);
CheckFn g_live;  // f_2f68cb0: the world-blip group of a key is on and has something live
bool g_hooked;
volatile long g_asked[5], g_parentAsked;  // calls for our key: record, members, live, D2C1, ABB2; and the children builder for any key
uint32_t g_key, g_sibling, g_label;
uint8_t g_rec[0x100];
uint8_t* g_node;  // the patched node, its list's count and pointer as they were
int g_list;       // 0x1C (map A) or 0x0C (map B): the count's offset; the pointer is 4 after it
uint32_t g_oldCount;
uint8_t* g_oldEntries;
uint8_t* g_newEntries;

bool readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mi{};
    if (!p || !VirtualQuery(p, &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    return (const char*)p + n <= (const char*)mi.BaseAddress + mi.RegionSize;
}
const uint8_t* table() {
    const auto* at = reinterpret_cast<const uint8_t* const*>(g_base + 0x98F80B8);
    return readable(at, 8) && readable(*at, 0x50) ? *at : nullptr;
}
// SwissTable lookup as f_2b19b80 does it: the key is its own hash (h2 = key & 0x7F, group = (key >> 7) & mask)
uint8_t* node(uint32_t key, int maskAt, int* list) {
    const uint8_t* t = table();
    if (!t) return nullptr;
    const uint32_t n = *reinterpret_cast<const uint32_t*>(t + maskAt);
    const uint8_t* groups = *reinterpret_cast<const uint8_t* const*>(t + maskAt + 8);
    if (!n || !groups) return nullptr;
    for (uint32_t g = (key >> 7) & (n - 1), tries = 0; tries < n; g = (g + 1) & (n - 1), tries++) {
        const uint8_t* grp = groups + static_cast<size_t>(g) * 0x210;
        if (!readable(grp, 0x210)) return nullptr;
        bool empty = false;
        for (int k = 0; k < 16; k++) {
            if (grp[k] == (key & 0x7F) && *reinterpret_cast<const uint32_t*>(grp + 0x10 + k * 0x20) == key) {
                *list = maskAt == 0x20 ? 0x1C : 0x0C;
                return *reinterpret_cast<uint8_t* const*>(grp + 0x10 + k * 0x20 + 0x10);
            }
            if (grp[k] & 0x80) empty = true;
        }
        if (empty) return nullptr;  // an empty slot in the group: the key isn't further on
    }
    return nullptr;
}
uint8_t* nodeOf(uint32_t key, int* list) {
    uint8_t* n = node(key, 0x20, list);
    return n ? n : node(key, 0x30, list);
}
void* __fastcall hkRecord(uint32_t key) {
    if (g_key && key == g_key) return _InterlockedIncrement(&g_asked[0]), static_cast<void*>(g_rec);
    return g_record(key);
}
void* __fastcall hkMembers(uint32_t key) {
    if (g_key && key == g_key) _InterlockedIncrement(&g_asked[1]);
    return g_members(g_key && key == g_key ? g_sibling : key);
}
bool __fastcall hkLive(uint32_t key) {
    if (g_key && key == g_key) _InterlockedIncrement(&g_asked[2]);
    return g_live(g_key && key == g_key ? g_sibling : key);
}
// the two natives the index script checks each row with (_0xD2C1EBD7A96107A6 at +0x3CD2080, _0xABB2FEE2751F2952 at
// +0x3CD3F80): asked for our key, they answer as for LIKE
using HandlerFn = void (*)(NativeContext*);
HandlerFn g_check1, g_check2;
void asLike(HandlerFn orig, NativeContext* c) {
    if (g_key && c && c->args && static_cast<uint32_t>(c->args[0]) == g_key) {
        const uint64_t was = c->args[0];
        c->args[0] = g_sibling;
        orig(c);
        c->args[0] = was;
        return;
    }
    orig(c);
}
void hkCheck1(NativeContext* c) {
    if (g_key && c && c->args && static_cast<uint32_t>(c->args[0]) == g_key) _InterlockedIncrement(&g_asked[3]);
    asLike(g_check1, c);
}
void hkCheck2(NativeContext* c) {
    if (g_key && c && c->args && static_cast<uint32_t>(c->args[0]) == g_key) _InterlockedIncrement(&g_asked[4]);
    asLike(g_check2, c);
}

void restore() {
    if (g_node) {
        *reinterpret_cast<uint32_t*>(g_node + g_list) = g_oldCount;
        *reinterpret_cast<uint8_t**>(g_node + g_list + 4) = g_oldEntries;
        g_node = nullptr;  // our array is kept: a reader may still hold it
    }
    g_key = 0;
}
}  // namespace

VH_API int rowDbg(int op, uint32_t parent, uint32_t key, uint32_t label, uint32_t like, char* out, int cap);

// [rowdbg] early=1 in ViceHook.ini: our row goes into the ROBBERIES node (C0755247) after Randy's Wish List as soon as
// that node exists, before the index script first lists it (it builds a node's rows once and keeps them).
void rowDbgEarlyStart() {
    const int early = GetPrivateProfileIntW(L"rowdbg", L"early", 0, (vhDir() + L"\\ViceHook.ini").c_str());
    if (!early) return;
    std::thread([early] {
        const ULONGLONG t0 = GetTickCount64();
        for (int i = 0; i < 30000; i++, Sleep(10)) {  // 5 minutes at most
            g_base = reinterpret_cast<uintptr_t>(getGameBase());
            int list = 0;
            if (!g_base || !nodeOf(0xC0755247, &list)) continue;
            char r[600];
            // early=2: the node comes from a loose worldblips.rpf with our key in it already: only the answers for our key
            rowDbg(early == 2 ? 3 : 1, 0xC0755247, 0x56484B31, 0x56484B32, 0xFC713CE7, r, sizeof(r));
            vhLog("rowdbg early, %llu ms after ViceHook's tick started: %s", GetTickCount64() - t0, r);
            return;
        }
        vhLog("rowdbg early: the node never showed up in 5 minutes");
    }).detach();
}

VH_API int rowDbg(int op, uint32_t parent, uint32_t key, uint32_t label, uint32_t like, char* out, int cap) {
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    std::string s;
    char b[200];
    if (!g_hooked) {
        void* rec = reinterpret_cast<void*>(g_base + 0x2B14CF0);
        void* mem = reinterpret_cast<void*>(g_base + 0x2B15AB0);
        MH_STATUS a = MH_CreateHook(rec, reinterpret_cast<void*>(&hkRecord), reinterpret_cast<void**>(&g_record));
        MH_STATUS c = MH_CreateHook(mem, reinterpret_cast<void*>(&hkMembers), reinterpret_cast<void**>(&g_members));
        if (a == MH_OK) a = MH_EnableHook(rec);
        if (c == MH_OK) c = MH_EnableHook(mem);
        void* live = reinterpret_cast<void*>(g_base + 0x2F68CB0);
        MH_STATUS e = MH_CreateHook(live, reinterpret_cast<void*>(&hkLive), reinterpret_cast<void**>(&g_live));
        if (e == MH_OK) e = MH_EnableHook(live);
        void* h1 = reinterpret_cast<void*>(g_base + 0x3CD2080);
        void* h2 = reinterpret_cast<void*>(g_base + 0x3CD3F80);
        MH_STATUS f = MH_CreateHook(h1, reinterpret_cast<void*>(&hkCheck1), reinterpret_cast<void**>(&g_check1));
        if (f == MH_OK) f = MH_EnableHook(h1);
        MH_STATUS g = MH_CreateHook(h2, reinterpret_cast<void*>(&hkCheck2), reinterpret_cast<void**>(&g_check2));
        if (g == MH_OK) g = MH_EnableHook(h2);
        g_hooked = a == MH_OK && c == MH_OK && e == MH_OK && f == MH_OK && g == MH_OK;
        snprintf(b, sizeof(b), "hooks: record %s, members %s, live %s, D2C1 %s, ABB2 %s; ", MH_StatusToString(a), MH_StatusToString(c),
                 MH_StatusToString(e), MH_StatusToString(f), MH_StatusToString(g));
        s += b;
    }
    if (op == 2 || op == 1 || op == 3) {
        int list = 0;
        uint8_t* n = nodeOf(parent, &list);
        if (!n || !readable(n, 0x40)) {
            snprintf(b, sizeof(b), "%08X: no node", parent);
            s += b;
        } else {
            const uint32_t count = *reinterpret_cast<uint32_t*>(n + list);
            uint8_t* entries = *reinterpret_cast<uint8_t**>(n + list + 4);
            snprintf(b, sizeof(b), "%08X: map %c, %u children:", parent, list == 0x1C ? 'A' : 'B', count);
            s += b;
            for (uint32_t i = 0; i < count && i < 40 && readable(entries + i * 0x28, 0x28); i++) {
                const uint32_t k = *reinterpret_cast<uint32_t*>(entries + i * 0x28);
                const uint8_t* r = static_cast<const uint8_t*>(g_record ? g_record(k) : nullptr);
                char t[96] = "";
                if (r && readable(r, 8)) textLabelGet(*reinterpret_cast<const uint32_t*>(r + 4), t, sizeof(t));
                snprintf(b, sizeof(b), " %08X [%s]", k, t);
                s += b;
            }
            uint32_t at = 0;  // ours goes after LIKE (the first child when LIKE isn't one) and copies it
            for (uint32_t i = 0; i < count && readable(entries + i * 0x28, 4); i++)
                if (*reinterpret_cast<uint32_t*>(entries + i * 0x28) == like) at = i;
            if (op == 3 && g_hooked) {  // the answers for KEY as for LIKE, the node as it is
                const uint8_t* r = static_cast<const uint8_t*>(g_record(like));
                if (r && readable(r, sizeof(g_rec))) {
                    memcpy(g_rec, r, sizeof(g_rec));
                    memcpy(g_rec + 4, &label, 4);
                    g_sibling = like, g_key = key;
                    snprintf(b, sizeof(b), "; ours %08X answered as %08X, label %08X (the node as it is)", key, like, label);
                } else snprintf(b, sizeof(b), "; %08X has no record to copy", like);
                s += b;
            }
            if (op == 1 && count && !g_node && g_hooked) {
                const uint32_t first = *reinterpret_cast<uint32_t*>(entries + at * 0x28);
                const uint8_t* r = static_cast<const uint8_t*>(g_record(first));
                if (!r || !readable(r, sizeof(g_rec))) {
                    s += "; the first child has no record to copy";
                } else {
                    memcpy(g_rec, r, sizeof(g_rec));
                    memcpy(g_rec + 4, &label, 4);
                    g_sibling = first, g_key = key;
                    g_newEntries = static_cast<uint8_t*>(VirtualAlloc(nullptr, (count + 1) * 0x28, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
                    memcpy(g_newEntries, entries, (at + 1) * 0x28);                // up to LIKE
                    memcpy(g_newEntries + (at + 1) * 0x28, entries + at * 0x28, 0x28);  // ours, a copy of it with our key
                    memcpy(g_newEntries + (at + 1) * 0x28, &key, 4);
                    memcpy(g_newEntries + (at + 2) * 0x28, entries + (at + 1) * 0x28, static_cast<size_t>(count - 1 - at) * 0x28);  // the rest
                    g_node = n, g_list = list, g_oldCount = count, g_oldEntries = entries;
                    *reinterpret_cast<uint8_t**>(n + list + 4) = g_newEntries;
                    *reinterpret_cast<uint32_t*>(n + list) = count + 1;
                    snprintf(b, sizeof(b), "; ours %08X added after %08X with label %08X", key, first, label);
                    s += b;
                }
            }
        }
    } else if (op == 0) {
        snprintf(b, sizeof(b), "asked for ours: record %ld, members %ld, live %ld, D2C1 %ld, ABB2 %ld; ", g_asked[0], g_asked[1], g_asked[2], g_asked[3], g_asked[4]);
        s += b;
        restore();
        s += "put back";
    }
    if (out && cap > 0) snprintf(out, cap, "%s", s.c_str());
    return static_cast<int>(s.size());
}
