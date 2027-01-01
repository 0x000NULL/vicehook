// Engine functions and globals ViceHook calls or reads that are not natives, found by byte pattern once the game
// image is found, so no address of one build is written into the code. A pattern must match exactly once in the
// image's executable sections: one that doesn't leaves its result empty, the log says why, and the features that
// need it turn themselves off. Every pattern below was taken from build 1.0.2.1 (Xbox Series, PE timestamp
// 1794606036); tests/selftest.cpp checks each against that exe: one match, at the address the code used before.
// "?" stands for a byte that differs between builds: a call target or a rip-relative displacement.
#define VICEHOOK_BUILDING
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "core.h"
#include "../sdk/inc/main.h"

namespace {

// The newobj helper's young/old range check (1.0.2.1: newobj +0x40): mov rax, [young space]; mov [rsi], rbx;
// lea rcx, [rax + 0x1FFFFF]; cmp/setbe/cmp/setae/and; cmp cl, 1; jne; sub rsi, [old space]. Both heap globals
// come from this one match.
constexpr char kGcCheck[] =
    "48 8B 05 ? ? ? ? 48 89 1E 48 8D 88 FF FF 1F 00 48 39 D8 0F 96 C0 48 39 D9 0F 93 C1 20 C1 80 F9 01 75 ? 48 2B 35 ? ? ? ?";

// Where the game applies a modifier's rows to this frame's time-cycle values: both the variables' table and the manager
// come from this one match (tc_vars, tc_manager).
constexpr char kTcApply[] =
    "56 85 C9 0F 8E ? ? ? ? C5 FA 10 05 ? ? ? ? 48 8B 05 ? ? ? ? 89 C9 45 31 C0 4C 8D 0D ? ? ? ? 4C 8D 15 ? ? ? ? C5 F0 57 C9 "
    "48 C1 E1 02 48 8D 0C 49 C5 FA 5C C2 EB 26 C5 E2 59 DA C5 DA 59 E0 C5 DA 5F DB 0F 1F 80 00 00 00 00 C4 81 7A 11 9C 99 80 24 00 00";

// The weather code that reads the forced weather's and the timed change's type (B38): both globals come from this one
// match (weather_forced at +9, weather_over at +37), so it is searched once.
constexpr char kWeatherTypes[] =
    "31 C0 89 01 89 02 48 63 05 ? ? ? ? 48 85 C0 78 11 4C 8B 05 ? ? ? ? 48 6B C0 38 41 8B 04 00 89 01 8B 05 ? ? ? ?";

// The code that works out the weather schedule's time: the day offset and the time offset both come from this one match
// (weather_dayoff at +11, weather_timeoff at +39), so it is searched once.
constexpr char kWeatherSchedule[] =
    "56 48 83 EC 40 C5 FC 10 01 8B 15 ? ? ? ? 48 8D 74 24 20 48 89 F1 C5 FC 11 06 C5 F8 77 E8 ? ? ? ? C5 FA 10 05 ? ? ? ?";
// The code that gives the active season's and part's name hashes: both indexes come from this one match (weather_season
// at +2, weather_season_part at +16).
constexpr char kWeatherSeason[] =
    "8B 05 ? ? ? ? 48 8B 15 ? ? ? ? 44 8B 05 ? ? ? ? 48 8D 04 40 48 8B 44 C2 08 4B 8D 14 80";

// The code that walks from a ped's entity to its body control store: the component-type index of the ped's object component
// (comp_type_a, at +3) and of the store's table (comp_type_b, at +62), read in one match.
constexpr char kCompWalk[] =
    "0F B6 05 ? ? ? ? 01 C0 48 8D 04 40 8A 4C 07 18 80 F9 1E 0F 84 ? ? ? ? 0F B6 C1 48 8B 94 C7 A0 00 00 00 48 85 D2 74 09 48 8B 06 48 89 F1 FF 50 60 48 89 F9 E8 ? ? ? ? 0F B6 0D ? ? ? ? 0F B6 8C 08 C0 00 00 00 48 81 F9 FF 00 00 00";

// The time update's code that keeps two of the game's three pause bytes: SET_GAME_PAUSED's (paused_script, at +31, one byte of
// the instruction after it) and the black or loading screen's (paused_screen, at +8). Read in one match. The two bytes at +2
// and +22 are its requests, not its answer.
constexpr char kPauseBytes[] =
    "8A 05 ? ? ? ? 38 05 ? ? ? ? 74 06 88 05 ? ? ? ? 80 3D ? ? ? ? 01 75 0E C6 05 ? ? ? ? 01 C6 05 ? ? ? ? 00";

// The start of the function the pause menu's Save and Load go through (pause_save, below), up to the look at Save's job:
// the first cmp, at +8, is Load's. The je at +6 (kind 0, a save) goes to the second, at +0x31.
constexpr char kPauseSave[] =
    "48 83 EC 28 85 C9 74 29 83 3D ? ? ? ? 01 74 3E ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? ? "
    "83 3D ? ? ? ? 01";

// The function that takes a car out of the game's car list (B73): the list itself (veh_catalog, at +24) and the base its items'
// offsets count from (veh_items, at +47) both come from this one match.
constexpr char kVehUnregister[] =
    "56 57 53 48 83 EC 30 48 8B 51 08 B9 05 00 00 00 E8 ? ? ? ? 48 8B 0D ? ? ? ? 80 79 20 01 75 06 80 79 21 01 75 29 48 8B 49 18 "
    "48 8B 15 ? ? ? ?";

// The function that puts a car in (B73). It reads the pool of car models (veh_pool) 0x86 bytes in, past these bytes:
// addonCarsStart looks at that instruction before it trusts the address.
constexpr char kVehRegister[] =
    "41 56 56 57 53 48 81 EC 68 03 00 00 48 89 CE B9 50 00 00 00 E8 ? ? ? ? 48 89 C3 48 85 C0 74 0B 48 89 D9 48 89 F2 E8";

struct Pattern {
    const char* name;
    const char* bytes;
    int disp;          // -1: the match is the result (a function); else the result is where the rip-relative disp32 at
                       // match + disp points (a global)
    const char* uses;  // the features that turn off without it
    int tail = 0;      // bytes of the same instruction after its disp32 (an immediate): the target is counted from the
                       // end of the instruction
};
// Indexed by EnginePattern (core.h).
constexpr Pattern kPatterns[P_COUNT] = {
    // pin: the engine's strong-handle helper void(holder, object), keeps a task object alive (docs/SPAWNING.md 2);
    // build 1.0.2.1 game+0x381A110. Starts push r15/r14/r12/rsi/rdi/rbx; sub rsp, 0x38; mov rdi, rdx; mov eax, [rip].
    {"pin", "41 57 41 56 41 54 56 57 53 48 83 EC 38 48 89 D7 8B 05 ? ? ? ?", -1, "spawning, console pin"},
    // unpin: releases that handle, void(holder); build 1.0.2.1 game+0x205D410. Pushes; sub rsp, 0x28;
    // cmp dword [rcx], 0; mov rsi, rcx.
    {"unpin", "41 57 41 56 41 54 56 57 53 48 83 EC 28 83 39 00 48 89 CE", -1, "spawning, console unpin"},
    // script_call: runs a script VM function, (thread, &{u32 offset, u64 program}, argc, args, ret, retc); build
    // 1.0.2.1 game+0x3DE1F10. Pushes; sub rsp, 0x30; mov rax, [rcx+8]; mov rsi, rcx; mov rcx, gs:[0x58] (9 bytes,
    // wildcards: VIctory rewrites it in memory as a call to its TLS thunk and a nop, seen in game 2026-12-11);
    // mov rbx, r9; mov ebp, r8d; mov r14, rdx; mov r15d, [rax+0x348].
    {"script_call", "41 57 41 56 41 54 56 57 55 53 48 83 EC 30 48 8B 41 08 48 89 CE ? ? ? ? ? ? ? ? ? 4C 89 CB 44 89 C5 49 89 D6 44 8B B8 48 03 00 00", -1,
     "flow commands, story cash"},
    // newobj: the VM's object allocator, void(uint64_t* out, type record), which VM case 151 calls; build 1.0.2.1
    // game+0x7CD470. push rsi/rdi/rbx; sub rsp, 0x30; lea rbx, [rsp+0x28]; mov rsi, rcx; mov rdi, rdx; mov rcx, rdx;
    // lea r8, [rsp+0x20].
    {"newobj", "56 57 53 48 83 EC 30 48 8D 5C 24 28 48 89 CE 48 89 D7 48 89 D1 4C 8D 44 24 20", -1, "flow jump"},
    // young_space: the global pointing at the GC's 2 MB young space; build 1.0.2.1 game+0xABCE178 (kGcCheck +3).
    {"young_space", kGcCheck, 3, "flow commands, story cash"},
    // old_space: the global pointing at its 16 MB old space; build 1.0.2.1 game+0xABCE1E8 (kGcCheck +39).
    {"old_space", kGcCheck, 39, "flow commands, story cash"},
    // autosave_job: the global pointing at the free-roam autosave's job, read by the check the game makes before it
    // queues one (build 1.0.2.1 game+0x28BB4E0): cmp byte [blocked], 0; je; xor eax, eax; ret; mov rcx, [job]; mov al, 1;
    // cmp dword [rcx+8], 1 (1: queued or running); je; ret. The global is build 1.0.2.1 game+0x78B2680.
    {"autosave_job", "80 3D ? ? ? ? 00 74 03 31 C0 C3 48 8B 0D ? ? ? ? B0 01 83 79 08 01 74 EE C3", 15,
     "the save guard's check for an autosave being taken (Change model waits for it)"},
    // outfit_request: loads an outfit collection's look, bool(collection, owner, onLoaded, onFailed); build 1.0.2.1
    // game+0x27993D0. Pushes; sub rsp, 0x98; mov esi, ecx; lea rcx, [lock]; mov r14, r9; mov rdi, r8; mov ebx, edx;
    // call; mov ecx, esi; call (the record); test rax, rax; je; cmp byte [rax+0x7B], 1. Seen in VISE (MIT).
    {"outfit_request", "41 56 56 57 53 48 81 EC 98 00 00 00 89 CE 48 8D 0D ? ? ? ? 4D 89 CE 4C 89 C7 89 D3 E8 ? ? ? ? 89 F1 E8 ? ? ? ? 48 85 C0 74 ? 80 78 7B 01", -1,
     "outfitApply, spawnPedOutfit"},
    // pay_credit: the inventory's pay-in, (query, u32* transaction, item, i64 amount, reason, const u8* flags); its
    // first bytes send a positive amount on to the real function and else write "no transaction" and return: test r9,
    // r9; jg; mov eax, [no_transaction]; mov [rdx], eax; ret. Build 1.0.2.1 game+0x11FC930. Seen in VISE (MIT).
    {"pay_credit", "4D 85 C9 0F 8F ? ? ? ? 8B 05 ? ? ? ? 89 02 C3", -1, "moneyAdd"},
    // no_transaction: the id a transaction keeps when none was made, from the same bytes; build 1.0.2.1 game+0xAB3CD80.
    {"no_transaction", "4D 85 C9 0F 8F ? ? ? ? 8B 05 ? ? ? ? 89 02 C3", 11, "moneyAdd"},
    // local_inventory: the player's own inventory, CInventory*(); mov rax, [player]; test; je; mov ecx, [rax+0x9C];
    // jmp (by its id); xor eax, eax; ret; then the next function's first bytes, as one other function starts the same
    // way. Build 1.0.2.1 game+0x2EDE700.
    {"local_inventory", "48 8B 05 ? ? ? ? 48 85 C0 74 0B 8B 88 9C 00 00 00 E9 ? ? ? ? 31 C0 C3 CC CC CC CC CC CC 41 57 41 56 56 57 53 48 83 EC 20 0F B6 42 30", -1,
     "moneyAdd"},
    // pay_out: the inventory's pay-out, (transactions, u32* transaction, item, i64 amount, reason, const u8* flags), where
    // transactions+8 is pay_credit's query; it takes only five reasons (0x518E5C1C is the one the game passes when it
    // uses up an item). Pushes; sub rsp, 0x50; test r9, r9; je; mov ebp, [rsp+0xA0]; mov esi, r8d; mov rdi, rcx;
    // cmp ebp, imm. Build 1.0.2.1 game+0x11FC840.
    {"pay_out", "41 56 56 57 55 53 48 83 EC 50 4D 85 C9 0F 84 ? ? ? ? 8B AC 24 A0 00 00 00 44 89 C6 48 89 CF 81 FD", -1, "moneyAdd (taking)"},
    // ped_pool: the global pointing at the ped pool's header, read by what _GET_NUM_FREE_SLOTS_IN_PED_POOL counts:
    // sub rsp, 0x28; call (its capacity); mov rcx, [pool]; sub eax, [rcx+0x10] (used); ... Build 1.0.2.1
    // game+0xABB6918. The pools' layout was seen in VISE (MIT; docs/architecture/gta6-scarlett-ecs-reference.md).
    {"ped_pool", "48 83 EC 28 E8 ? ? ? ? 48 8B 0D ? ? ? ? 2B 41 10 89 C1 C1 F9 1F", 12, "worldGetAll, worldGetNear"},
    // vehicle_pool: a slot lookup in the vehicle pool: mov rcx, [pool]; mov rdi, r8; mov eax, edx; and eax, 0x1FFFF;
    // mov r8, [rcx+0x28] (the slots). Build 1.0.2.1 game+0xABBE8C8.
    {"vehicle_pool", "48 8B 0D ? ? ? ? 4C 89 C7 89 D0 25 FF FF 01 00 4C 8B 41 28 45 8B", 3, "worldGetAll, worldGetNear"},
    // object_pool: the same lookup in the object pool: mov rax, [pool]; mov rcx, [rsp+0x20]; and ecx, 0x1FFFF;
    // mov rdx, [rax+0x28]. Build 1.0.2.1 game+0xABBE2E8.
    {"object_pool", "48 8B 05 ? ? ? ? 48 8B 4C 24 20 81 E1 FF FF 01 00 48 8B 50 28 8B", 3, "worldGetAll, worldGetNear"},
    // entity_handle: the script handle of an entity, void(entity, out16, mode). Mode 0 only looks it
    // up; mode 2 makes one for an entity that has none, and mode 1 can, so a walk of a whole pool uses mode 0.
    // Pushes; sub rsp, 0x38; vxorps; mov rsi, rdx; mov rdi, rcx; ...; cmp r8d, 2; je; cmp r8d, 1. Build 1.0.2.1
    // game+0x2A6520. Seen in VISE (MIT).
    {"entity_handle", "41 56 56 57 53 48 83 EC 38 C5 F8 57 C0 48 89 D6 48 89 CF C5 F8 29 44 24 20 41 83 F8 02 74 20 41 83 F8 01 75 1E", -1,
     "worldGetAll, worldGetNear"},
    // pickup_resolve: what DOES_PICKUP_EXIST asks, CPickup*(const handle16*): calls the registry's owner (+0x08), looks
    // the handle up in its list (+0x28), and takes an entry whose type (vtable +0x08) is 6. worldGetAll walks that list
    // with the same calls. Build 1.0.2.1 game+0x5897A00.
    {"pickup_resolve", "56 48 83 EC 30 48 89 CE E8 ? ? ? ? 48 85 C0 74 ? E8 ? ? ? ? C5 F8 10 06 48 8D 54 24 20 C5 F8 29 02 48 8B 48 20 E8 ? ? ? ? 48 85 C0 74 ? 48 89 C6 48 8B 00 48 89 F1 FF 50 08 66 83 F8 06", -1,
     "worldGetAll (pickups)"},
    // item_definition: an inventory bucket's definition by its pathset hash, const void*(u32): push rsi; mov rax,
    // [definitions]; test; je; movzx edx, word [rax+0xB8]; test; je; mov r8, [rax+0xB0]. Build 1.0.2.1 game+0x3338D40.
    {"item_definition", "56 48 8B 05 ? ? ? ? 48 85 C0 74 ? 0F B7 90 B8 00 00 00 48 85 D2 74 ? 4C 8B 80 B0 00 00 00", -1,
     "moneyAdd (stash and bank)"},
    // objective_set: in UILOG_SET_CACHED_OBJECTIVE's handler, where it writes its own hash and jumps on: mov rax, [rsi];
    // mov rcx, 0xBB8C275AF34A2E1E; mov [rax], rcx; jmp (the body, whose calls lead to the objective's manager, set_text
    // and print, and the UI lock). Build 1.0.2.1 game+0x44CD584. The chain was seen in VISE (MIT).
    {"objective_set", "48 8B 06 48 B9 1E 2E 4A F3 5A 27 8C BB 48 89 08 E9 ? ? ? ?", -1, "hudObjective"},
    // objective_clear: _CLEAR_CACHED_OBJECTIVE's handler, whose call at +0x1A leads to clear. Build 1.0.2.1
    // game+0x44BC7A0.
    {"objective_clear", "56 48 83 EC 20 83 79 10 00 78 ? 48 8D 35 ? ? ? ? 48 89 F1 E8 ? ? ? ? E8 ? ? ? ? 48 89 F1 48 83 C4 20 5E E9 ? ? ? ? 48 8B 01 48 B9 E8 2B 0F 20 07 BE 84 D8 48 89 08 EB", -1,
     "hudObjective"},
    // hint_builder: the game's builder of a hint message (HUD message type 7): pushes; sub rsp, 0x28; lea rax, [rcx+8];
    // lea rsi, [rsp+0x20]; mov [rsi], rax; mov rdi, [rcx]; call (the message manager); mov ecx, 0xF8 (its size); its calls
    // lead to the manager, allocate, the record's constructor (and so its vtables and set_string) and post. Build
    // 1.0.2.1 game+0x44F2520. Seen in VISE (MIT; core/src/hud_hint.cpp).
    {"hint_builder", "41 56 56 57 53 48 83 EC 28 48 8D 41 08 48 8D 74 24 20 48 89 06 48 8B 39 E8 ? ? ? ? B9 F8 00 00 00 48 89 C3", -1,
     "hudHint"},
    // subtitle_add: the subtitle renderer's add, u32(data, ms, const char* utf8) -> handle: pushes; sub rsp, 0x20; mov
    // r14, r8; mov ebp, edx; mov rsi, rcx; mov eax, -2; mov edi, 1; lock xadd [rsi+0xB8], edi (the handle counter).
    // Build 1.0.2.1 game+0x27F76F0. Seen in VISE (MIT; core/src/subtitle.cpp).
    {"subtitle_add", "41 56 56 57 55 53 48 83 EC 20 4D 89 C6 89 D5 48 89 CE B8 FE FF FF FF BF 01 00 00 00 F0 0F C1 BE B8 00 00 00", -1, "hudSubtitle"},
    // subtitle_remove: void(data, u32* handle): mov r8d, [rdx]; test; je; then the command ring's tail and head. Build
    // 1.0.2.1 game+0x27F7D40.
    {"subtitle_remove", "44 8B 02 45 85 C0 0F 84 ? ? ? ? 8B 81 C8 00 00 00 44 8B 89 C4 00 00 00", -1, "hudSubtitle"},
    // subtitle_data: the global pointing at the subtitle renderer's data, read by a thunk that passes it on: mov rcx,
    // [data]; jmp; then the next function's first bytes. Build 1.0.2.1 game+0xAB83DC8.
    {"subtitle_data", "48 8B 0D ? ? ? ? E9 ? ? ? ? CC CC CC CC 56 57 48 83 EC 38 4C", 3, "hudSubtitle"},
    // tip_ctor and toast_ctor: the constructors of HUD messages of type 4 (a tip) and 11 (a toast), 0x68 bytes each:
    // push rsi; sub rsp, 0x20; mov edx, TYPE; mov rsi, rcx; call (the base); its two vtables; +0x58 and +0x60 (its text)
    // zeroed. Build 1.0.2.1 game+0x237EA50 and game+0x5A7A130. Seen in VISE (MIT; core/src/game_ui.cpp).
    {"tip_ctor", "56 48 83 EC 20 BA 04 00 00 00 48 89 CE E8 ? ? ? ? 48 8D 05 ? ? ? ? 48 8D 0D ? ? ? ? 48 89 06 48 89 4E 10 C7 46 58 00 00 00 00 48 C7 46 60 00 00 00 00 48 89 F0", -1, "hudNotice"},
    {"toast_ctor", "56 48 83 EC 20 BA 0B 00 00 00 48 89 CE E8 ? ? ? ? 48 8D 05 ? ? ? ? 48 8D 0D ? ? ? ? 48 89 06 48 89 4E 10 C7 46 58 00 00 00 00 48 C7 46 60 00 00 00 00 48 89 F0", -1, "hudNotice"},
    // card_ctor: the constructor of a HUD message of type 12 (the phone's card in the corner), 0xC8 bytes: as the two above
    // with its picture part built at +0x58 and +0x90 (the title's label) zeroed. Build 1.0.2.1 game+0x237F0E0.
    {"card_ctor", "56 48 83 EC 20 BA 0C 00 00 00 48 89 CE E8 ? ? ? ? 48 8D 05 ? ? ? ? 48 8D 0D ? ? ? ? 48 89 06 48 89 4E 10 48 8D 4E 58 E8 ? ? ? ? 31 C0 C5 F8 57 C0 89 86 90 00 00 00", -1, "hudTextCard"},
    // prompt_lookup: a prompt of the prompt manager by its handle, void*(int32): push rsi; sub rsp, 0x20; call; test rax,
    // rax; je; ... mov edx, 0x658AF017; ... call [r8+8]. Build 1.0.2.1 game+0x29E8D30. Seen in VISE (MIT).
    {"prompt_lookup", "56 48 83 EC 20 E8 ? ? ? ? 48 85 C0 74 1B 4C 8B 00 48 89 C1 BA 17 F0 8A 65 48 89 C6 41 FF 50 08", -1, "hudPrompt"},
    // prompt_set_text: a prompt's label as literal text, void(prompt, u32 label, const char* text): test rcx, rcx; je;
    // test r8, r8; jne; jmp; mov rdx, r8; jmp. Build 1.0.2.1 game+0x508D30.
    {"prompt_set_text", "48 85 C9 74 12 4D 85 C0 75 05 E9 ? ? ? ? 4C 89 C2 E9 ? ? ? ? C3", -1, "hudPrompt"},
    // blip_pool: the global pointing at the map markers' pool, read by a slot lookup: mov r14, [pool]; mov rdx,
    // [r14+0x28] (the slots' flags); mov ecx, ebx; mov rdi, [r14] (the entries); and ecx, 0xFFFFFF. Build 1.0.2.1
    // game+0x7BC6828. The pool's layout was seen in VISE (MIT; core/src/game_ui.cpp).
    {"blip_pool", "4C 8B 35 ? ? ? ? 49 8B 56 28 89 D9 49 8B 3E 81 E1 FF FF FF 00 8B", 3, "mapMarkerInfo, mapMarkerScale"},
    // text_lookup: the game's text label lookup, entry*(table*, u32 label, u8 exact, table* found); build 1.0.2.1
    // game+0x37580D0. Its callers (text_of_label below) ask the entry for its text through vtable slot 1, (entry, 0,
    // record), and read the text pointer at record+0x18; textlabel.cpp's entries answer the same way.
    {"text_lookup", "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 78 C5 F9 7F 74 24 60 4C 89", -1, "textLabelSet"},
    // text_of_label: a label's text, const char*(table*, u32 label, u8), under the text lock: push r15/r14/rsi/rdi/rbx;
    // sub rsp, 0x20; lea r14, [lock]; mov rdi, rcx; mov ebx, r8d; mov esi, edx; mov rcx, r14; call (lock); then the
    // lookup and the entry's text. Build 1.0.2.1 game+0xB85CF0.
    {"text_of_label", "41 57 41 56 56 57 53 48 83 EC 20 4C 8D 35 ? ? ? ? 48 89 CF 44 89 C3 89 D6 4C 89 F1 E8 ? ? ? ? 48 89 F9 89 F2 45 31 C0 45 31 FF E8", -1, "textLabelGet"},
    // inventory_for_each: calls a closure for each entry of an inventory bucket, void(inventory, definition, closure),
    // as the game's own quantity-in-a-bucket sum (1.0.2.1 game+0xB1EF00) uses it: pushes; sub rsp, 0xF8; mov eax,
    // [global]; mov r14, rcx; mov rbx, r8; mov rsi, rdx; ... Build 1.0.2.1 game+0x2EB7360.
    {"inventory_for_each", "41 56 56 57 53 48 81 EC F8 00 00 00 8B 05 ? ? ? ? 49 89 CE 4C 89 C3 48 89 D6 4C 8D 44 24 2C 48 8D 4C 24 30 45 31 C9 4C 89 F2 41 89 00 E8", -1,
     "moneyGet (the stash and the bank as the game totals them)"},
    // item_lookup: an entry's item of one name and variant, item*(list, u16 count, name, variant), as that sum's
    // closure calls it: push rsi; push rdi; test dx, dx; je; movzx edx, dx; shl edx, 3; cmp r9d, 0xA1212100. Build
    // 1.0.2.1 game+0x2EB6CA0.
    {"item_lookup", "56 57 66 85 D2 74 6D 0F B7 D2 C1 E2 03 41 81 F9 00 21 21 A1 75 2D 4C 8D 0D ? ? ? ? 45 31 D2", -1,
     "moneyGet (the stash and the bank as the game totals them)"},
    // inventory_ready: whether an inventory can be read, int(id, storage), which the same sum asks first with the
    // inventory's +0x0C and +0x10: mov rax, rdx; test rdx, rdx; je; mov edx, ecx; mov rcx, rax; jmp; xor eax, eax;
    // ret. Build 1.0.2.1 game+0x129270.
    {"inventory_ready", "48 89 D0 48 85 D2 74 0A 89 CA 48 89 C1 E9 ? ? ? ? 31 C0 C3", -1, "moneyGet (the stash and the bank as the game totals them)"},
    // tc_vars: the global pointing at the time-cycle variables' table (24-byte rows: place, joaat name, default, ..., blend
    // kind at +0x14), read where the game applies a modifier's rows to this frame's values (build 1.0.2.1 game+0x52A9C70:
    // test ecx, ecx; jle; vmovss; mov rax, [table]; ...; lea r9, [manager]; ...; vmovss [r9 + r11*4 + 0x2480]: the
    // frame's values sit at manager + 0x2480, which the pattern holds). The global is build 1.0.2.1 game+0xAB7ED20.
    {"tc_vars", kTcApply, 20, "timecycleVarGet, timecycleVarSet"},
    // tc_manager: the time-cycle manager, from the same match; build 1.0.2.1 game+0xAB468C0.
    {"tc_manager", kTcApply, 32, "timecycleVarGet, timecycleVarSet"},
    // tc_push: lists a modifier for this frame, void(modifier, float strength, int priority or -1 for the modifier's
    // own); the game empties the list once it has applied it (build 1.0.2.1 game+0x52A9890): push rsi/rdi; sub rsp,
    // 0x38; vmovaps; vxorps; vucomiss; ja; mov eax, [rcx+0x48]; test al, 0x40 (off); jne; cmp r8d, -1; jne;
    // mov r8d, [rcx+0x50].
    {"tc_push", "56 57 48 83 EC 38 C5 F8 29 74 24 20 C5 F8 57 C0 C5 F8 2E C1 77 61 8B 41 48 A8 40 75 5A 41 83 F8 FF 75 04 44 8B 41 50", -1,
     "timecycleVarSet"},
    // new_array: the VM's array helper, array*(u32 length, u32 room, element type record), as the interpreter's case
    // 379 (a new array of a type) calls it: push rsi; sub rsp, 0x20; test edx, edx; mov esi, ecx; cmove edx, ecx;
    // mov rcx, r8; call (allocate); mov [rax+8], esi. Build 1.0.2.1 game+0xAEB590.
    {"new_array", "56 48 83 EC 20 85 D2 89 CE 0F 44 D1 4C 89 C1 E8 ? ? ? ? 89 70 08 48 83 C4 20 5E C3", -1, "itemAwardGrant"},
    // shop_catalog: the global pointing at the item database's loaded shop catalogue, read where the game answers
    // whether a shop offers an item (_0xD790C2F4B1F419C5's body, build 1.0.2.1 game+0x3E9B220: pushes; sub rsp, 0x20;
    // mov r14, [catalogue]; test; je; ...; movzx edx, word [r14+0x28]; mov esi, ecx; mov rcx, [r14+0x20]: the shops'
    // records and their count, which the pattern holds). The global is build 1.0.2.1 game+0xABB8E50.
    {"shop_catalog", "41 56 56 57 55 53 48 83 EC 20 4C 8B 35 ? ? ? ? 4D 85 F6 0F 84 ? ? ? ? 44 89 C5 41 89 D0 41 0F B7 56 28 89 CE 49 8B 4E 20", 13,
     "shopItemAdd, shopItemRemove, shopItems"},
    // entity_ref: an entity from its 16-byte script reference, entity*(const Entity*), as the bone natives resolve
    // their ped (GET_PED_BONE_INDEX's handler): push rsi; sub rsp, 0x20; call; test rax, rax; je; mov rsi, rax; mov rax,
    // [rax]; mov edx, 0x94821659 (the class it must be); call [rax+8]. Build 1.0.2.1 game+0x526E340.
    {"entity_ref", "56 48 83 EC 20 E8 ? ? ? ? 48 85 C0 74 1E 48 89 C6 48 8B 00 BA 59 16 82 94 48 89 F1 FF 50 08 84 C0 74 09 48 89 F0", -1,
     "pedBoneRotationSet"},
    // skeleton: an entity's skeleton, skeleton*(entity*), the default of the entity's vtable slot 0xA8: push rsi; sub
    // rsp, 0x20; mov rsi, rcx; call (the near helper +0x43); test; je; mov rcx, [rax+0x170]; mov rdx, [rax+0x1A0];
    // call; ...; mov rcx, [rsi+0xF0]. A copy of it elsewhere calls the helper from afar, so the near call is kept in the
    // pattern. Build 1.0.2.1 game+0x4E258A0.
    {"skeleton", "56 48 83 EC 20 48 89 CE E8 43 00 00 00 48 85 C0 74 1E 48 8B 88 70 01 00 00 48 8B 90 A0 01 00 00 E8 ? ? ? ? 48 85 C0 74 06 48 83 C4 20 5E C3 48 8B 8E F0 00 00 00", -1,
     "pedBoneRotationSet"},
    // pose_pass: builds a skeleton's pose from the animation's output once a frame, void(skeleton, output, places):
    // pushes; sub rsp, 0x128; six vmovaps; mov eax, [rcx+0x14] (the parts); ...; mov eax, [rcx+0x1D8]. Build 1.0.2.1
    // game+0x4DA5740.
    {"pose_pass", "41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC 28 01 00 00 C5 78 29 9C 24 10 01 00 00 C5 78 29 94 24 00 01 00 00 C5 78 29 8C 24 F0 00 00 00 C5 78 29 84 24 E0 00 00 00 C5 F8 29 BC 24 D0 00 00 00 C5 F8 29 B4 24 C0 00 00 00 8B 41 14 4C 89 44 24 68 48 89 94 24 80 00 00 00 48 89 44 24 60 48 85 C0 0F 84 ? ? ? ? 8B 81 D8 01 00 00", -1,
     "pedBoneRotationSet"},
    // pose_local: one bone's local pose from the output, void(out, output, places, bone record): movzx eax, word
    // [r8+2]; vpcmpeqd; and eax, 0x7FFF; vmovdqa xmm0, [rdx+rax*4]; ... (a missing value takes the record's default).
    // Build 1.0.2.1 game+0x4DA5A80.
    {"pose_local", "41 0F B7 40 02 C5 E1 76 DB 25 FF 7F 00 00 C5 F9 6F 04 82 41 0F B7 00 25 FF 7F 00 00 C5 F9 6F 0C 82 41 0F B7 40 04 C5 F9 76 E3 25 FF 7F 00 00", -1,
     "pedBoneRotationSet"},
    // txd_image: a UI picture from the texture dictionary store, image*(provider, use, dictionary name64, texture joaat,
    // rect*): pushes; sub rsp, 0x60; vmovaps; mov r11d, [bucket count]; mov esi, edx; mov rax, r8; xor edx, edx;
    // mov r10, [buckets]; div r11; ... cmp r10d, -1. Build 1.0.2.1 game+0x1A2FED0.
    {"txd_image", "41 56 56 57 55 53 48 83 EC 60 C5 F8 29 74 24 50 44 8B 1D ? ? ? ? 89 D6 4C 89 C0 31 D2 4C 8B 15 ? ? ? ? 49 F7 F3 45 8B 14 92 31 C0 41 83 FA FF", -1,
     "mapSpriteAdd, mapSpriteSwap, uiPictureSwap"},
    // ui_store_image: a UI picture from the loose UI store (ttdb_ui.ttpf), image*(self, args, name64 key, rect*):
    // pushes; sub rsp, 0x58; mov rdi, rcx; mov rcx, r8; mov r14, r9; mov rsi, r8; mov rbx, rdx; call (the key's entry);
    // test; je; movzx eax, word [rax+6]; mov rcx, [table]; shl eax, 4. Build 1.0.2.1 game+0x4037A10.
    {"ui_store_image", "41 56 56 57 53 48 83 EC 58 48 89 CF 4C 89 C1 4D 89 CE 4C 89 C6 48 89 D3 E8 ? ? ? ? 48 85 C0 74 60 0F B7 40 06 48 8B 0D ? ? ? ? C1 E0 04", -1,
     "uiPictureSwap"},
    // sprite_record: a map sprite's record by its joaat, record*(u32), a binary search of the blip data's sorted sprite
    // list (blip_data.zmt's first list: a record holds the texture dictionary's name64 and the texture's joaat). Found
    // through the call in its caller that keeps the record for a marker's icon (build 1.0.2.1 game+0x13017A0: push rsi/
    // rdi/rbx; sub rsp, 0x30; vbroadcastss; mov rsi, rcx; vmovlps [rcx+0x28]; mov [rcx+0x40], edx; mov ecx, edx; call).
    // The function is build 1.0.2.1 game+0x1CC3750 (vh-reach's research).
    {"sprite_record", "56 57 53 48 83 EC 30 C4 E2 79 18 05 ? ? ? ? 48 89 CE C5 F8 13 41 28 89 51 40 89 D1 E8 ? ? ? ? 48 89 46 20 48 85", 30,
     "mapSpriteAdd"},
    // plate_setup: the plate setup of a vehicle, uint8(this, a, context): the context's +0x848 is the entity; it gets the
    // entity's render object from the call at +0x8D (the typed-id lookup, by the id at entity+0x9C) and makes the plate
    // text at object+0x508 only when that is still zero (docs/research/plates.md). Build 1.0.2.1 game+0x1293F30: pushes
    // r15/r14/r12/rsi/rdi/rbp/rbx; sub rsp, 0xA0; vmovaps xmm7 and xmm6 out; xor eax, eax; test rdx, rdx; je; mov rsi, r8;
    // test r8, r8; je; cmp qword [rsi+0x848], 0; je; mov r8, rsi; mov rbx, rcx; call (the lookup's caller, +0x8D).
    {"plate_setup", "41 57 41 56 41 54 56 57 55 53 48 81 EC A0 00 00 00 C5 F8 29 BC 24 90 00 00 00 C5 F8 29 B4 24 80 00 00 00 31 C0 48 85 D2 0F 84 ? ? ? ? 4C 89 C6 4D 85 C0 0F 84 ? ? ? ? 48 83 BE 48 08 00 00 00 0F 84 ? ? ? ? 49 89 F0 48 89 CB E8 ? ? ? ? 84 C0 0F 84 ? ? ? ? 31", -1,
     "vehiclePlateGet, vehiclePlateSet"},
    // radio_manager: GET_NUM_UNLOCKED_RADIO_STATIONS's handler, mov rax, [rip] (the radio manager's slot); mov eax,
    // [rax+0x964]; ret. Build 1.0.2.1 game+0x4C08390, the slot game+0xAB5CDF8 (B13, work/b13-radio.md).
    {"radio_manager", "48 8B 05 ? ? ? ? 8B 80 64 09 00 00 C3", 3, "radioStationAdd"},
    // radio_build: where the game makes each station: mov ecx, 0x660; call (its allocator); mov r12, rax; test; je;
    // mov rcx, r12; mov rdx, r15; call (the station's constructor, object and record); movsxd rax, [rdi+0x840].
    // Build 1.0.2.1 in game+0x1984310.
    {"radio_build", "B9 60 06 00 00 E8 ? ? ? ? 49 89 C4 48 85 C0 74 ? 4C 89 E1 4C 89 FA E8 ? ? ? ? 48 63 87 40 08 00 00", -1,
     "radioStationAdd"},
    // radio_emitter: the player's radio from the manager, radio*(manager): push rsi; sub rsp, 0x20; mov rsi, rcx; mov
    // ecx, [rcx+0xFA0]; mov rdx, [rsi+0xFA8]; call. Build 1.0.2.1 game+0x4FD4560.
    {"radio_emitter", "56 48 83 EC 20 48 89 CE 8B 89 A0 0F 00 00 48 8B 96 A8 0F 00 00 E8", -1, "radioStationTune, radioStationNow"},
    // The weather state (B38, game fields "weather.*"). Each global comes from code that uses it, in build 1.0.2.1.
    // weather_snow: the snow level override, a float the game starts at -0.01 (none) and reads every frame in
    // game+0x1F6D020: sub rsp, 0x28; vmovss xmm0, [snow]; vxorps; vucomiss; jae; mov ecx, [..]; mov rax, [..]. The
    // global is game+0xAB46408.
    {"weather_snow", "48 83 EC 28 C5 FA 10 05 ? ? ? ? C5 F0 57 C9 C5 F8 2E C1 73 5E 8B 0D ? ? ? ? 48 8B 05 ? ? ? ?", 8,
     "game fields weather.snow_level"},
    // weather_forced: the forced (persistent) weather's type, an int, -1 none. game+0x3EAF180 gives the hash of the
    // forced type and of the timed change's type: xor eax, eax; mov [rcx], eax; mov [rdx], eax; movsxd rax, [forced];
    // test; js; mov r8, [types]; imul rax, 0x38; mov eax, [r8+rax]; mov [rcx], eax; mov eax, [over]; ... The global is
    // game+0xAB461CC.
    {"weather_forced", kWeatherTypes, 9, "game fields weather.forced_type"},
    // weather_over: the type of a timed change in progress, an int, -1 none; the same code, the second read.
    // The global is game+0xAB461B0.
    {"weather_over", kWeatherTypes, 37, "game fields weather.change_type"},
    // weather_frozen: _SET_WEATHER_TYPE_FROZEN's byte, tested at the top of the weather update (game+0x2370F50): push
    // rsi; sub rsp, 0x50; cmp dword [..], 0; jne; cmp byte [frozen], 0; jne. The global is game+0xAB461D0.
    {"weather_frozen", "56 48 83 EC 50 83 3D ? ? ? ? 00 0F 85 ? ? ? ? 80 3D ? ? ? ? 00 0F 85 ? ? ? ?", 20,
     "game fields weather.frozen", 1},
    // weather_override: SET_OVERRIDE_WEATHER's type, an int, -1 none, as CLEAR_OVERRIDE_WEATHER's code has it
    // (game+0x2372030): cmp dword [override], 0; js; mov dword [..], -1; mov ecx, [..]; test; js; mov edx, 1. The
    // global is game+0xAB46418.
    {"weather_override", "83 3D ? ? ? ? 00 78 5E C7 05 ? ? ? ? FF FF FF FF 8B 0D ? ? ? ? 85 C9 78 0A BA 01 00 00 00", 2,
     "game fields weather.override_type", 1},
    // weather_stay: whether a timed change becomes the forced weather when it ends, a byte. The code that starts a timed
    // change (game+0x2370EB0) stores the type, the length and this flag: cmp ecx, -1; je; cmp [..], ecx; jbe; vmulss;
    // mov dword [..], 0; mov [over], ecx; vmovss x2; mov byte [..], 0; mov [stay], r8b. The global is game+0xAB461C5.
    {"weather_stay", "83 F9 FF 74 08 39 0D ? ? ? ? 76 36 C5 F2 59 05 ? ? ? ? C7 05 ? ? ? ? 00 00 00 00 89 0D ? ? ? ? C5 FA 11 05 ? ? ? ? C5 FA 11 05 ? ? ? ? C6 05 ? ? ? ? 00 44 88 05 ? ? ? ?", 63,
     "game fields weather.stay_after_change"},
    // weather_releasing: a byte the game's unnamed weather call 0xB271E5BC174BBA1F (a timed change with a second number)
    // sets to 1 after it starts the change, and any timed change start clears; the code where a timed change ends reads it.
    // Found at the setter (game+0x2372260): mov byte [releasing], 1; vmovss [..], xmm0; ret; vxorps; vcmpss. The global
    // is game+0xAB461C6.
    {"weather_releasing", "C6 05 ? ? ? ? 01 C5 FA 11 05 ? ? ? ? C3 C5 F8 57 C0 C5 FA C2 05 ? ? ? ? 00 C5 F9 7E C0", 2,
     "game fields weather.releasing", 1},
    // weather_hold: the time until which the weather slot is held, an int (game seconds since 1970, 0 none). The code that
    // forces a weather now (game+0x2371E60) puts 0 in it: push rsi; push rdi; sub rsp, 0x28; cmp [..], ecx; jbe; mov esi,
    // edx; mov edi, ecx; call; mov edx, esi; mov ecx, edi; mov dword [hold], 0. The global is game+0xAB461C8.
    {"weather_hold", "56 57 48 83 EC 28 39 0D ? ? ? ? 76 4F 89 D6 89 CF E8 ? ? ? ? 89 F2 89 F9 C7 05 ? ? ? ? 00 00 00 00", 29,
     "game fields weather.hold_until", 4},
    // weather_scripted: the first type of a scripted weather change, an int, -1 none. The code that ends one (game+0x2370940)
    // puts -1 in it: mov qword [scripted], -1; mov dword [..], 0; mov qword [..], 0. The global is game+0xAB461E8.
    {"weather_scripted", "48 C7 05 ? ? ? ? FF FF FF FF C7 05 ? ? ? ? 00 00 00 00 48 C7 05 ? ? ? ? 00 00 00 00", 3,
     "game fields weather.scripted_type", 4},
    // weather_dayoff: the weather schedule's day offset, an int, read where the game works out the schedule's time
    // (game+0x23710A0): push rsi; sub rsp, 0x40; vmovups ymm0, [rcx]; mov edx, [dayoff]; lea rsi; mov rcx, rsi; vmovups;
    // vzeroupper; call; vmovss xmm0, [timeoff]. The global is game+0xAB46140.
    {"weather_dayoff", kWeatherSchedule, 11, "game fields weather.day_offset"},
    // weather_timeoff: the weather schedule's time-of-day offset, a float (a fraction of a day), the second read of the same
    // code (vmovss xmm0, [timeoff]). The global is game+0xAB46144.
    {"weather_timeoff", kWeatherSchedule, 39, "game fields weather.time_offset"},
    // weather_season_count: how many seasons the weather has, a word (4 in 1.0.2.1). Found in the code that sets a season
    // (game+0x2370890): push rsi; movzx r9d, word [count]; test r9, r9; je; mov r10, [sets]; xor eax, eax; lea r8; cmp.
    // The global is game+0xAB46540.
    {"weather_season_count", "56 44 0F B7 0D ? ? ? ? 4D 85 C9 74 40 4C 8B 15 ? ? ? ? 31 C0 4C 8D 04 40 43 39 0C C2", 5,
     "game fields weather.season_count"},
    // weather_season: the active season's index (0 winter to 3 autumn), an int, read by the code that gives its name hash
    // (game+0x2370910: mov eax, [season]; mov rdx, [sets]; mov r8d, [part]; lea; mov rax, [rdx + rax*8 + 8]...). The global
    // is game+0xAB46548.
    {"weather_season", kWeatherSeason, 2, "game fields weather.season"},
    // weather_season_part: the active part of the season (0 early, 1 late), the second read of the same code. The global is
    // game+0xAB4654C.
    {"weather_season_part", kWeatherSeason, 16, "game fields weather.season_part"},
    // relationship: the global pointing at the relationship object (Jason and Lucia's value, 0 to 100, and the range the story
    // allows). Found in the code that sets the value (game+0x2851BD0), which reads +0x190 and +0x191 (blocked), +0x18C (low) and
    // +0x188 (high) and writes +0x17C (the value): push r14/rsi/rdi/rbx; sub rsp, 0xD8; mov eax, ecx; mov rcx, [object]; test; je;
    // cmp byte [rcx+0x190], 0; jne; cmp byte [rcx+0x191], 0; jne; mov r8d, [rcx+0x18C]; ... mov [rcx+0x17C], edi. The global
    // is game+0xA94B7A8.
    {"relationship", "41 56 56 57 53 48 81 EC D8 00 00 00 89 C8 48 8B 0D ? ? ? ? 48 85 C9 0F 84 ? ? ? ? 80 B9 90 01 00 00 00 0F 85 ? ? ? ? 80 B9 91 01 00 00 00 75 ? 44 8B 81 8C 01 00 00 85 D2 BE A5 B1 01 C4 BF 64 00 00 00 0F 45 F2 8B 91 88 01 00 00 44 39 C0 44 0F 4F C0 41 39 D0 44 0F 4D C2 41 83 F8 64 41 0F 4C F8 89 B9 7C 01 00 00", 17,
     "game fields relationship.*"},
    // metaped: the ped's appearance component (0x7, what it wears) from its entity id (a u32, the ped object's +0x9C), uint64_t(uint32_t): mov eax, ecx; and eax,
    // 0x3E0000; cmp eax, 0x60000; jne; and ecx, 0x1FFFF; imul ecx, [..]; mov rax, [..]; add ecx, 7; movzx eax, word [rax+rcx*2]; cmp rax,
    // 0xFFFF; je; mov rcx, [..]; imul rax, [rcx+0x78]; add rax, [rcx+0x70]; ret; xor eax, eax; ret. The same code stands for
    // other kinds of id with another constant, so the int3 padding and the next function's first byte are in the bytes too.
    // Build 1.0.2.1 game+0xFE83B0.
    {"metaped", "89 C8 25 00 00 3E 00 3D 00 00 06 00 75 34 81 E1 FF FF 01 00 0F AF 0D ? ? ? ? 48 8B 05 ? ? ? ? 83 C1 07 0F B7 04 48 48 3D FF FF 00 00 74 11 48 8B 0D ? ? ? ? 48 0F AF 41 78 48 03 41 70 C3 31 C0 C3 CC CC CC CC CC CC CC CC CC CC CC 56", -1,
     "pedWorn, pedWornRemove, pedWornRemoveCategories"},
    // metaped_remove: takes the pieces of some categories off a live ped, void(ped object, {u32* categories, u32 count, u32 pad}*,
    // null, u8 flags 0x1D): push r14, rsi, rdi, rbp, rbx; sub rsp, 0x30; test rcx, rcx; je; cmp qword [rdx+8], 0; mov rdi, rdx; je;
    // mov ebp, [rcx+0x9C]. Build 1.0.2.1 game+0x27AB720.
    {"metaped_remove", "41 56 56 57 55 53 48 83 EC 30 48 85 C9 74 48 83 7A 08 00 48 89 D7 74 3F 8B A9 9C 00 00 00", -1,
     "pedWornRemoveCategories"},
    // metaped_remove_item: takes one piece off by its item, void(u32 entity id, u32 item, u32 0): push rsi, rdi, rbp, rbx; sub rsp,
    // 0x28; mov ebx, r8d; mov esi, edx; mov ebp, ecx; call; test rax, rax; je; mov ecx, ebp; mov rdi, rax. Build 1.0.2.1 game+0x19E50C0.
    {"metaped_remove_item", "56 57 55 53 48 83 EC 28 44 89 C3 89 D6 89 CD E8 ? ? ? ? 48 85 C0 74 23 89 E9 48 89 C7", -1,
     "pedWornRemove"},
    // carry_long: the code that sets how many long guns the player's weapon inventory holds (what the game's own set-limit native
    // calls). It keeps the most (mov eax, [rcx+0x24C]) and stores the limit (mov [rsi+0x234], ecx); the fields read both offsets out
    // of these bytes: push r15/r14/r12/rsi/rdi/rbp/rbx; sub rsp, 0x50; vmovaps [rsp+0x40], xmm6; mov eax, [rcx+0x24C]; mov rsi, rcx;
    // mov r8b, 1; mov r9d, -1; cmp edx, eax; cmovl eax, edx; xor ecx, ecx; test edx, edx; mov edx, 3; cmovns ecx, eax;
    // mov [rsi+0x234], ecx. Build 1.0.2.1 game+0x1AAC8D0.
    {"carry_long", "41 57 41 56 41 54 56 57 55 53 48 83 EC 50 C5 F8 29 74 24 40 8B 81 4C 02 00 00 48 89 CE 41 B0 01 41 B9 FF FF FF FF 39 C2 0F 4C C2 31 C9 85 D2 BA 03 00 00 00 0F 49 C8 89 8E 34 02 00 00", -1,
     "game fields inventory.weapon_carry_limit.long"},
    // carry_short: the same for handguns, most at +0x250, limit at +0x238, the kind number 2. Build 1.0.2.1 game+0x1AACA00.
    {"carry_short", "41 57 41 56 41 54 56 57 55 53 48 83 EC 50 C5 F8 29 74 24 40 8B 81 50 02 00 00 48 89 CE 41 B0 01 41 B9 FF FF FF FF 39 C2 0F 4C C2 31 C9 85 D2 BA 02 00 00 00 0F 49 C8 89 8E 38 02 00 00", -1,
     "game fields inventory.weapon_carry_limit.short"},
    // carry_room: the part of the game's room check that takes the third kind's number off the free count (the one weapon of a
    // limited kind): mov rcx, [rsi+8]; mov edx, 1; xor r8d, r8d; mov r9d, -1; call; mov edi, eax; sub edi, [rsi+0x244]. Not the start
    // of a function. Build 1.0.2.1 game+0x1614CBB (the room check is game+0x1614B50).
    {"carry_room", "48 8B 4E 08 BA 01 00 00 00 45 31 C0 41 B9 FF FF FF FF E8 ? ? ? ? 89 C7 2B BE 44 02 00 00", -1,
     "game fields inventory.weapon_carry_limit.third"},
    // ecs_entity: the game's entity from an entity id (the ped object's +0x9C), uint64_t(uint32_t): sub rsp, 0x28; call; test rax, rax;
    // je; mov rax, [rax+0x30]; add rsp, 0x28; ret; xor eax, eax; jmp; then int3 padding and the next function's first bytes (the
    // same few bytes stand for other kinds of id). Build 1.0.2.1 game+0x4D9FA40.
    {"ecs_entity", "48 83 EC 28 E8 ? ? ? ? 48 85 C0 74 09 48 8B 40 30 48 83 C4 28 C3 31 C0 EB F7 CC CC CC CC CC B8 11 05 00 00", -1,
     "pedBody, pedBodySet"},
    // param_set: the game's set of one value in a parameter store, void(store, uint32_t id, float value): push r15, r14, r13, r12, rsi,
    // rdi, rbp, rbx; sub rsp, 0x58; vmovaps [rsp+0x40], xmm7; vmovaps [rsp+0x30], xmm6; cmp byte [rcx+0xE8], 1. Build 1.0.2.1 game+0x4F95310.
    {"param_set", "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 58 C5 F8 29 7C 24 40 C5 F8 29 74 24 30 80 B9 E8 00 00 00 01", -1,
     "pedBodySet"},
    // comp_by_type: the component of an object of one type, uint64_t(object): the game keeps six candidate slots at +0x18 + type * 6
    // (0x1E for none) and the component's pointer at +0xA0 + slot * 8; this one gives the type's component's +0x18. Build 1.0.2.1
    // game+0x4DB7870.
    {"comp_by_type", "0F B6 05 ? ? ? ? BA 00 00 00 FF 01 C0 48 8D 44 40 01 41 89 D0 81 C2 00 00 00 01 41 C1 F8 18 4D 63 C0 49 01 C0 46 0F B6 44 01 18 49 83 F8 1E 74 E1 4A 8B 84 C1 A0 00 00 00 48 8B 40 18 C3", -1,
     "pedBody, pedBodySet"},
    // comp_type_a and comp_type_b: the two component-type indexes (bytes) the store walk reads, in the code that touches a ped's
    // store (build 1.0.2.1 game+0xB49682: entity from id, the component of type a, comp_by_type, then the index of type b into the
    // component's +0xC0 table and its pointer at +0x10 + index * 8). The globals are game+0xABC3B18 and game+0xA95DF30.
    {"comp_type_a", kCompWalk, 3, "pedBody, pedBodySet"},
    {"comp_type_b", kCompWalk, 62, "pedBody, pedBodySet"},
    // veh_trans and veh_drive: the game's getters of a vehicle's transmission component and drive component from the vehicle's entity
    // id (the object's +0x9C), uint64_t(uint32_t). Each is the same pool lookup (mov eax, ecx; and eax, 0x3E0000; cmp eax, 0x40000;
    // and ecx, 0x1FFFF; imul; add ecx, N; movzx eax, word [..]; cmp rax, 0xFFFF; imul rax, [rcx+A]; add rax, [rcx+B]; ret) with its own
    // N and A and B, so each is told apart by those constants. Build 1.0.2.1 game+0x5056860 (transmission: N 0x10, A 0x108, B 0x100)
    // and game+0x50572A0 (drive: N 0x12, A 0x128, B 0x120).
    {"veh_trans", "89 C8 25 00 00 3E 00 3D 00 00 04 00 75 3A 81 E1 FF FF 01 00 0F AF 0D ? ? ? ? 48 8B 05 ? ? ? ? 83 C1 10 0F B7 04 48 48 3D FF FF 00 00 74 17 48 8B 0D ? ? ? ? 48 0F AF 81 08 01 00 00 48 03 81 00 01 00 00 C3 31 C0 C3 CC CC CC", -1,
     "game fields vehicle.gearbox.*"},
    {"veh_drive", "89 C8 25 00 00 3E 00 3D 00 00 04 00 75 3A 81 E1 FF FF 01 00 0F AF 0D ? ? ? ? 48 8B 05 ? ? ? ? 83 C1 12 0F B7 04 48 48 3D FF FF 00 00 74 17 48 8B 0D ? ? ? ? 48 0F AF 81 28 01 00 00 48 03 81 20 01 00 00 C3 31 C0 C3 CC CC CC", -1,
     "game fields vehicle.engine.*"},
    // Pause rows (src/pause.cpp), each read in the 1.0.2.1 exe: ui_parse_array (game+0x4062610) acts on a layout node of
    // type 9, an array (its +0x1D); ui_rbf_reader (+0x16B3200) makes the reader of an RBF0 file, void*(reader, stream,
    // options), once the file's first four bytes are read from the stream, which it keeps at +8; ui_attach
    // (+0x57E5AB0) attaches a widget once (its flag at +0x17E); ui_send (+0x591110) calls the widget's own handler
    // (vtable +0x80), then hands the message to its parent (+0x78); ui_route (+0x22BEE30) hands an input event to two
    // handler lists in turn; ui_is_panel (+0x593240) is a type test that returns the object or null. The alert page:
    // alert_manager (+0x53D54B0) returns the global manager; alert_push (+0x23598B0) makes a page's handle from its
    // label and a hash of its text and adds it; alert_remove (+0x2358900) and alert_button (+0x2358620) lock the
    // manager (+0x208) and find the page by handle in its table of 0x58-byte entries (+0x18, count +0x14).
    {"ui_parse_array", "55 41 57 41 56 41 55 41 54 56 57 53 48 81 EC A8 00 00 00 48 8D AC 24 80 00 00 00 31 C0 48 89 CE 48", -1, "pause rows"},
    {"ui_rbf_reader", "48 89 C8 4C 8D 0D ? ? ? ? 4C 89 08 48 89 50 08 48 8D 15 ? ? ? ? 48 89 50 10 C4 C1 78 10 40 08 C5 F8 11 40 18 C5 F8 57 C0 C5 FC 11 40 48 "
                      "C5 FC 11 40 28 C5 FC 11 40 58 C7 40 78 00 04 00 00 48 C7 80 80 00 00 00 00 00 00 00 C6 80 88 00 00 00 00 41 F6 40 12 20 75 07 "
                      "C7 40 78 00 40 00 00 48 8D 0D ? ? ? ? 48 89 08 31 C9 89 88 90 00 00 00 48 C7 80 98", -1, "pause rows"},
    {"ui_attach", "41 57 41 56 56 57 53 48 83 EC 50 80 B9 7E", -1, "pause rows"},
    {"ui_send", "56 57 48 83 EC 28 48 8B 01 48 89 D6 48 89 CF FF 90 80", -1, "pause rows"},
    {"ui_route", "56 57 53 48 83 EC 30 48 89 CF 48 89 D6 8B 49 1C", -1, "pause rows"},
    {"ui_is_panel", "41 56 56 57 53 48 83 EC 28 48 89 D6 E8 ? ? ? ? 48 85 C0 74 09 83 B8 6C 01 00 00 00 75 0A", 13, "pause rows"},
    {"alert_manager", "E8 ? ? ? ? 8B 4B 34 89 FA 49 89 F0 4D 89 F1 C6 44 24 20 00 89 4C 24 28 48 89 C1 E8 ? ? ? ?", 1, "pause rows and alert pages"},
    {"alert_push", "E8 ? ? ? ? 8B 4B 34 89 FA 49 89 F0 4D 89 F1 C6 44 24 20 00 89 4C 24 28 48 89 C1 E8 ? ? ? ?", 29, "pause rows and alert pages"},
    {"alert_remove", "41 57 41 56 56 57 53 48 83 EC 20 48 8D B1 08", -1, "pause rows and alert pages"},
    {"alert_button", "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 38 48 8D 99 08", -1, "pause rows and alert pages"},
    // The vtables pause rows compare with, each in .rdata from the one place that loads it: the pause list's row widget,
    // the focus gained and lost messages (siblings: they share their third entry), the A press event, and the two text
    // widgets (siblings too: they share their second entry)
    {"vt_ui_row", "56 57 53 48 83 EC 30 48 8D 05 ? ? ? ? 48 8D 15 ? ? ? ? 4C 8D 05 ? ? ? ? 48 89 01 48 89 51 08 48 8D 15 ? ? ? ? 4C 89 41 10 4C 8D 05 ? ? ? ? 48 89 51 18 48 8D 15 ? ? ? ? 4C 89 41 20 48 89 51 28 8B B1 6C 01 00 00", 10, "pause rows"},
    {"vt_focus_in", "48 8D 05 ? ? ? ? 48 89 06 EB 13 E8", 3, "pause rows"},
    {"vt_focus_out", "48 8D 05 ? ? ? ? 48 89 F1 48 89 FA 48 89 07 88", 3, "pause rows"},
    {"vt_accept", "48 8D 0D ? ? ? ? 48 89 08 48 83 C4 28 C3 CC CC CC CC CC CC CC CC CC 41 56 56 57 53 48 83 EC 28 4C", 3, "pause rows"},
    {"vt_text1", "48 8D 05 ? ? ? ? 48 8D 8E 70 01 00 00 31", 3, "pause rows"},
    {"vt_text2", "48 8D 05 ? ? ? ? 48 B9 00 00 00 00 01 00 00 00 C5 F8 57 C0 48 89 06 48 8D", 3, "pause rows"},
    // ui_read_resource (game+0x9DF920 on 1.0.2.1): the UI resource reader. rcx the loader, rdx the out slot, r8 the file's buffer
    // (it tests the header dword against 0x4E495350), r9d its size, two more on the stack; the buffer goes on to game+0x9E00C0, which
    // parses it, and that reaches ui_parse_array. So the buffer's size says which file is being parsed.
    {"ui_read_resource", "41 56 56 57 53 48 81 EC 38 01 00 00 41 81 38 50 53 49 4E", -1, "pause rows"},
    // item_key: the game's item key builder, void(u8 key[12], u32 item, u32 gender, u32 pack): push rsi, rdi, rbp, rbx; sub rsp, 0x28;
    // mov eax, r8d; mov ebp, r8d; mov [rcx], edx; mov [rcx+4], r9d; mov word [rcx+9], 0x300; mov rsi, rcx; mov byte [rcx+0xB], 0xFF. It writes
    // the item, the pack (0 for the item's default), (gender << 4) + 1, 0, 3 and 0xFF, and zeroes the key for an item with no version
    // for that gender. Build 1.0.2.1 game+0x1A67930.
    {"item_key", "56 57 55 53 48 83 EC 28 44 89 C0 44 89 C5 89 11 44 89 49 04 66 C7 41 09 00 03 48 89 CE C6 41 0B FF", -1, "pedWornKeys"},
    // cam_switch: the game's on-foot view-mode switch, void(camera component): push rsi, rdi, rbx; sub rsp, 0x20; mov rsi, rcx; mov ecx, [rcx+0xA4]
    // (the one-shot override); mov ebx, [rsi+0xA8] (the requested mode); mov edx, ebx; call; mov rcx, rsi. Its compare of [rsi+0x98] (the current
    // mode) with 2 is further in. Build 1.0.2.1 game+0xAA00F0.
    {"cam_switch", "56 57 53 48 83 EC 20 48 89 CE 8B 89 A4 00 00 00 8B 9E A8 00 00 00 89 DA E8 ? ? ? ? 48 89 F1", -1, "cameraViewMode"},
    // cam_site: the code around the one call of the switch in the camera component's per-frame update: cmp byte [rip+..], 0; jne; call; test al, al;
    // jne; cmp byte [rip+..], 0; jne; mov rcx, rsi; call rel32 (the switch). The call's E8 is at offset 30 of the match. Build 1.0.2.1 game+0x4224439
    // (the call at game+0x4224457, in the update at game+0x42240E0).
    {"cam_site", "80 3D ? ? ? ? 00 75 55 E8 ? ? ? ? 84 C0 75 4C 80 3D ? ? ? ? 00 75 43 48 89 F1 E8 ? ? ? ?", -1, "cameraViewMode"},
    // asset_resident: whether the game has a metaped piece's asset loaded, bool(const u8 key[12]): push rsi, rdi; sub rsp, 0x28; mov rsi, rcx;
    // lea rdi, [rsp+0x20]; mov rcx, rdi; mov rdx, rsi; call; mov dl, [rsi+0xA]. Build 1.0.2.1 game+0x19E4DD0.
    {"asset_resident", "56 57 48 83 EC 28 48 89 CE 48 8D 7C 24 20 48 89 F9 48 89 F2 E8 ? ? ? ? 8A 56 0A", -1, "pedWornEquip"},
    // asset_request: asks the game to load a piece's asset, void*(u8 out[12], const u8 key[12], u32 0, const float pos[4] (16-byte aligned),
    // Delegate*, Delegate*) with both delegates empty (the game's own equip does the same): push rsi, rdi; sub rsp, 0x78; mov rax, r9; mov r9,
    // [rsp+0xB8]; mov rdi, rcx; mov rcx, [rsp+0xB0]; mov rsi, rdx; lea rdx, [rsp+0x50]; vmovups xmm0, [r9]. It gives back the key in OUT when it
    // took the request. Build 1.0.2.1 game+0x7A0E80.
    {"asset_request", "56 57 48 83 EC 78 4C 89 C8 4C 8B 8C 24 B8 00 00 00 48 89 CF 48 8B 8C 24 B0 00 00 00 48 89 D6 48 8D 54 24 50 C4 C1 7C 10 01", -1, "pedWornEquip"},
    // item_def_by_hash: the game's item definition from a weapon's hash, uint8_t*(uint32_t): push r15, r14, r12, rsi, rdi, rbx; sub rsp, 0x28; test ecx, ecx;
    // je; mov rdx, [rip+..]; test rdx, rdx. Build 1.0.2.1 game+0x81790.
    {"item_def_by_hash", "41 57 41 56 41 54 56 57 53 48 83 EC 28 85 C9 0F 84 ? ? ? ? 48 8B 15 ? ? ? ? 48 85 D2", -1, "weaponStatGet, weaponStatSet"},
    // wstat_spread, wstat_rmax, wstat_rerr, wstat_rrec: the game's getters of a weapon's AccuracySpread, RecoilAccuracyMax, RecoilErrorTime and
    // RecoilRecoveryRate. Each loads the weapon object's +0x28 (the item definition), that's +0x28, then +0x68 (the stats block), and a float in it; each
    // passes its field's name hash (0xC580A49F, 0x648541A7, 0xFE789124, 0xF2E05687, as GTA V's joaat of the names), which tells them apart. The matches
    // start at the first load: game+0xC91A15, game+0xB1D72C, game+0xC918BC, game+0xC9182C (the getters are game+0xC919F0, game+0xB1D720, game+0xC918B0,
    // game+0xC91820). The stats numbers' offsets (+0x24, +0x50, +0x54, +0x58) are read out of these bytes.
    {"wstat_spread", "48 8B 46 28 48 8D 7C 24 48 BA 9F A4 80 C5 48 89 F9 48 8B 40 28 48 8B 40 68 C5 FA 10 70 24", -1, "weaponStatGet, weaponStatSet"},
    {"wstat_rmax", "48 8B 41 28 48 8D 7C 24 48 48 89 CE BA A7 41 85 64 48 89 F9 48 8B 40 28 48 8B 40 68 C5 FA 10 70 50", -1, "weaponStatGet, weaponStatSet"},
    {"wstat_rerr", "48 8B 41 28 48 8D 7C 24 48 48 89 CE BA 24 91 78 FE 48 89 F9 48 8B 40 28 48 8B 40 68 C5 FA 10 70 54", -1, "weaponStatGet, weaponStatSet"},
    {"wstat_rrec", "48 8B 41 28 48 8D 7C 24 48 48 89 CE BA 87 56 E0 F2 48 89 F9 48 8B 40 28 48 8B 40 68 C5 FA 10 70 58", -1, "weaponStatGet, weaponStatSet"},
    // ammo_pool: the global of the pool the game allocates weapon objects from (B38), found in the pool's allocator: push r15, r14, r12, rsi, rdi, rbp, rbx;
    // sub rsp, 0x40; cmp qword [rcx], 0; je; mov r14, rcx; mov rcx, [rip+pool] (the global is this disp); mov bpl, [rsp+0xA8]; mov r15, [rsp+0xA0]; mov edi, r8d; mov ebx, edx;
    // xor esi, esi; movabs r8, 0xFFFFFFFF00000000; mov rax, [rcx+0x20]; cmp eax, 0x1FFFE. The pool's storage is at +0, its element size at +8 and its capacity at +0xC.
    // Build 1.0.2.1: the allocator is game+0x1016B00, the global game+0xABBE940 (0x11D0 bytes a slot, 450 slots).
    {"ammo_pool", "41 57 41 56 41 54 56 57 55 53 48 83 EC 40 48 83 39 00 0F 84 ? ? ? ? 49 89 CE 48 8B 0D ? ? ? ? 40 8A AC 24 A8 00 00 00 4C 8B BC 24 A0 00 00 00 44 89 C7 89 D3 31 F6 49 B8 00 00 00 00 FF FF FF FF 48 8B 41 20 3D FE FF", 30, "pedAmmo, pedAmmoSet"},
    // ammo_vt: the vtable of the class the weapon object has at +0x350 in a pool slot: the constructor of that part (push rsi, rdi; sub rsp, 0x28; mov rsi, rcx; call
    // the base; lea rax, [rip+vtable] (the result); lea rcx, [rsi+0x150]; vxorps xmm0, xmm0, xmm0; mov [rsi], rax; ...). Build 1.0.2.1: the constructor is game+0x1018110,
    // the vtable game+0x65FB960.
    {"ammo_vt", "56 57 48 83 EC 28 48 89 CE E8 ? ? ? ? 48 8D 05 ? ? ? ? 48 8D 8E 50 01 00 00 C5 F8 57 C0 48 89 06 C5 F8 29 86 30 01 00 00 C7 86 40 01 00 00 01 00 00 00 E8 ? ? ? ?", 17, "pedAmmo, pedAmmoSet"},
    // mover: the ped's locomotion object from its entity id (B38, ped.locomotion.* fields): mov eax, ecx; and eax, 0x3E0000; cmp eax, 0x60000 (a ped's id); jne; and ecx, 0x1FFFF;
    // imul ecx, [rip+..]; mov rax, [rip+..]; add ecx, 0x2C; movzx eax, word [rax+rcx*2]; cmp rax, 0xFFFF; je; mov rcx, [rip+..]; imul rax, [rcx+0x2C8]; add rax, [rcx+0x2C0]; ret;
    // xor eax, eax; ret. Build 1.0.2.1 game+0x4D9F7C0. It gives the ped's motion component (0x2C).
    {"mover", "89 C8 25 00 00 3E 00 3D 00 00 06 00 75 3A 81 E1 FF FF 01 00 0F AF 0D ? ? ? ? 48 8B 05 ? ? ? ? 83 C1 2C 0F B7 04 48 48 3D FF FF 00 00 74 17 48 8B 0D ? ? ? ? 48 0F AF 81 C8 02 00 00 48 03 81 C0 02 00 00 C3 31 C0 C3", -1, "ped.locomotion.* game fields"},
    // veh_control: a vehicle's control component (its driver inputs) from its entity id (B38, vehiclePedal), the same shape of typed getter as veh_trans and veh_drive: a type check
    // of 0x40000, the table lookups, add ecx, 0xC and the component at the table's base + index * stride + 0xC0 (stride at +0xC8). Build 1.0.2.1 game+0x4EC2D10.
    {"veh_control", "89 C8 25 00 00 3E 00 3D 00 00 04 00 75 3A 81 E1 FF FF 01 00 0F AF 0D ? ? ? ? 48 8B 05 ? ? ? ? 83 C1 0C 0F B7 04 48 48 3D FF FF 00 00 74 17 48 8B 0D ? ? ? ? 48 0F AF 81 C8 00 00 00 48 03 81 C0 00 00 00 C3 31 C0 C3 CC CC CC CC", -1, "vehiclePedal"},
    // pedal_write: writes one driver input into a control component, int64(u8* component, u64 action, const float pair[2], int 1, int milliseconds): sub rsp, 0x38; mov eax, [rsp+0x60];
    // mov r10, [r8]; lea r8, [rsp+0x30]; mov [rsp+0x20], r9d; mov r9d, eax; mov [r8], r10; call the writer; nop; add rsp, 0x38; ret. Build 1.0.2.1 game+0x5299A50.
    {"pedal_write", "48 83 EC 38 8B 44 24 60 4D 8B 10 4C 8D 44 24 30 44 89 4C 24 20 41 89 C1 4D 89 10 E8 ? ? ? ? 90 48 83 C4 38 C3", -1, "vehiclePedal"},
    // item_info_lookup: the item info lookup, u8*(manager, u32 item hash) -> the record + 8 or null (B54): push rsi, rdi; sub rsp, 0x28; mov esi, edx; mov rdi, rcx; call; test al, al; je;
    // mov ecx, esi; call; ... movzx ecx, word [rdi + 0x60]; ... mov rdx, [rdi + 0x58]. A binary search over records of 0x68 bytes keyed by the u32 at their start. Build 1.0.2.1 game+0xB1ED80.
    {"item_info_lookup", "56 57 48 83 EC 28 89 D6 48 89 CF E8 ? ? ? ? 84 C0 74 13 89 F1 E8 ? ? ? ? 48 85 FF 0F 94 C1 08 C1 74 07 EB 51 48 85 FF 74 4C 0F B7 4F 60 48 85 C9 74 43 48 8B 57 58", -1, "itemInfoAdd, itemInfoRemove, itemInfoHas"},
    // item_info_mgr: the global the item factory reads the item info manager from (B54), found at its call of the lookup: mov edx, [rsi + 0x38]; mov rcx, [rip + global]; call; test rax, rax; je.
    // Build 1.0.2.1 game+0xABB75A0.
    {"item_info_mgr", "8B 56 38 48 8B 0D ? ? ? ? E8 ? ? ? ? 48 85 C0 0F 84 65 01 00 00 8B 50 08 44 8B 40 10", 6, "itemInfoAdd, itemInfoRemove, itemInfoHas, shopItemAdd, shopItemRemove"},
    // heat_comp: the getter of the component that holds the player's police heat records (B38): u8*(u32 entity id): mov eax, 0x511; lea rdx, [table]; bextr eax, ecx, eax; imul r8, rax, 0x238; ... its +0x58 is the outer
    // map of the heat records. Build 1.0.2.1 game+0xC7FF90. The component is the relationship one
    // (0x35) and the heat map is one part of it: write single records only, never the whole component.
    {"heat_comp", "B8 11 05 00 00 48 8D 15 ? ? ? ? C4 E2 78 F7 C1 4C 69 C0 38 02 00 00 41 8B 44 10 14 85 C0 74 2E 4C 01 C2 44 0F B6 42 6D 41 81 F8 FF 00 00 00", -1, "the police heat fields"},
    // heat_clear: the game's own clear of one heat record (B38): void(owner object, owner object, u32 key, u8* record): saves the tier at +0xD0, writes 0 there and sends the status event. Build 1.0.2.1 game+0x2AED210.
    {"heat_clear", "48 83 EC 38 41 8B 81 D0 00 00 00 41 C7 81 D0 00 00 00 00 00 00 00 C6 44 24 28 00 89 44 24 20 E8 ? ? ? ? 90 48 83 C4 38 C3", -1, "the police heat fields"},
    // award_lookup: the awards lookup, u8*(manager, u32 award hash) -> the record + 8 or null (B54): a binary search over records of 0x70 bytes keyed by the u32 at their start, from the pointer at
    // manager + 0x18 and the u16 count at manager + 0x20. Build 1.0.2.1 game+0x312600.
    {"award_lookup", "48 85 C9 74 4C 44 0F B7 41 20 4D 85 C0 74 42 48 8B 49 18 4D 89 C2 4D 89 C1 48 89 C8 49 D1 E9 4D 6B D9 70 42 39 14 18 73 0B 49 F7 D1 4A 8D 44 18 70", -1, "awardAdd, awardRemove, awardHas"},
    // award_mgr: the global the awards manager is read from (B54), at a function that looks an award up: mov rsi, rdx; mov edx, ecx; mov rcx, [rip + global]; call; mov rdi, rax; test rax, rax; je.
    // Build 1.0.2.1 game+0xABB81F8.
    {"award_mgr", "41 56 56 57 53 48 83 EC 28 48 89 D6 89 CA 48 8B 0D ? ? ? ? E8 ? ? ? ? 48 89 C7 48 85 C0 74 51 0F B7 57 60 48 89 F1 E8", 17, "awardAdd, awardRemove, awardHas"},
    // cost_lookup and cost_mgr: the acquire-cost lookup (B54): u8*(u32 item key, int variant) -> the variant's record or null: push rsi, rdi, rbx; test edx, edx; js; mov rax, [rip + global]; movzx r9d, word [rax + 0x38];
    // test; je; mov r10, [rax + 0x30]; a binary search over records of 0x28 bytes keyed by the u32 at their start. Build 1.0.2.1 game+0x1907320; the global it loads is game+0xABB9AA8.
    {"cost_lookup", "56 57 53 85 D2 0F 88 ? ? ? ? 48 8B 05 ? ? ? ? 44 0F B7 48 38 4D 85 C9 74 ? 4C 8B 50 30 4D 89 CB 4D 89 D0 4C 89 DE 48 D1 EE", -1, "itemPriceAdd, itemPriceRemove, itemPriceHas"},
    {"cost_mgr", "56 57 53 85 D2 0F 88 ? ? ? ? 48 8B 05 ? ? ? ? 44 0F B7 48 38 4D 85 C9 74 ? 4C 8B 50 30 4D 89 CB 4D 89 D0 4C 89 DE 48 D1 EE", 14, "itemPriceAdd, itemPriceRemove, itemPriceHas"},
    // catalog_ready: whether the game's item catalogue is loaded (B54): bool(root): push rsi; sub rsp, 0x20; cmp qword [rcx + 0xC80], 0; je; mov rsi, rcx; add rcx, 0x60; call; ...; cmp qword [rsi + 0x18D8], 0; je. It asks
    // for all four tables and for a state of 3. The +0xC80 is the item table's pointer, so the root is item_info_mgr less 0xC80. Build 1.0.2.1 game+0x52D3CD0.
    {"catalog_ready", "56 48 83 EC 20 48 83 B9 80 0C 00 00 00 74 77 48 89 CE 48 83 C1 60 E8 ? ? ? ? 89 C1 31 C0 84 C9 74 5D 48 83 BE D8 18 00 00 00 74 53", -1, "itemInfoAdd, awardAdd, itemPriceAdd, shopItems, shopItemAdd, shopItemRemove"},
    // item_capacity, award_capacity, cost_capacity: where each table's clear frees its arrays (B54), looked for so the capacity's offset is known to be right, never called: movzx edx, word [rsi + capacity]; test edx, edx;
    // jne to the free of that array. Build 1.0.2.1 game+0x57B458D (items, +0x62), game+0x57A93DA (awards, +0x22), game+0x57B1B6C (prices, +0x3A).
    {"item_capacity", "0F B7 56 7A 85 D2 0F 85 ? ? ? ? 0F B7 56 62 85 D2 0F 85 ? ? ? ? 66 83 7E 3A 00", -1, "itemInfoAdd"},
    {"award_capacity", "0F B7 56 3A 85 D2 75 16 0F B7 56 22 85 D2 75 19 85 FF 75 ? 48 89 F0 48 83 C4 28 5F 5E C3 48 8B 4E 30 E8 ? ? ? ? EB DF 48 8B 4E 18 E8", -1, "awardAdd"},
    {"cost_capacity", "0F B7 56 6A 85 D2 75 ? 0F B7 56 52 85 D2 75 ? 0F B7 56 3A 85 D2 75 ? 0F B7 56 22", -1, "itemPriceAdd"},
    // shop_capacity: the function that frees the shops' item lists when the catalogue clears (W4), void(records, u32 count), looked for so the capacity's offset in a record is known to be right (shopCapacityKnown), never
    // called. A twin of it differs only in its call targets, so it is found through the shop manager's clear: movzx edx, word [rsi + 0x2A]; test; jne; ...; mov rcx, [rsi + 0x20]; call it. Build 1.0.2.1 game+0x14A5010,
    // called at game+0x57A933F.
    {"shop_capacity", "0F B7 56 2A 85 D2 75 26 0F B7 56 1A 48 8B 4E 10 E8 ? ? ? ? 85 FF 75 20 48 89 F0 48 83 C4 28 5F 5E C3 48 8B 4E 30 E8 ? ? ? ? EB D2 48 8B 4E 20 E8", 51, "shopItemAdd, shopItemRemove"},
    // The Settings screen's tabs (settingsSectionAdd, src/pause.cpp). The screen's object keeps its tabs as a collection (+0xED8,
    // the pointers at +0xEF8); the tabs are made each time the screen opens, by one function that calls AddCategory eight times.
    // settings_tabs: that function, void(screen): push rsi, rdi; sub rsp, 0x58; mov rsi, rcx; add rcx, 0xED8; call (clear); call;
    // lea rdx, [rsp + 0x54]; lea r9, [rsi + 0xE00]; lea rcx, [rsi + 0x1B6C]. Build 1.0.2.1 game+0x23A5590.
    {"settings_tabs", "56 57 48 83 EC 58 48 89 CE 48 81 C1 D8 0E 00 00 E8 ? ? ? ? E8 ? ? ? ? 48 8D 54 24 54 4C 8D 8E 00 0E 00 00 48 8D 8E 6C 1B 00 00", -1,
     "settingsSectionAdd, settingsSectionRemove"},
    // settings_add_tab: AddCategory, void(screen, const u32* key, u32 token, u32 label, u32 layoutStyle): it makes a 0x48-byte tab (key +0x30,
    // token +0x34, label +0x38 (the text the tab shows), layout style +0x3C, current +0x40) and adds it to the collection. push r15, r14, r12, rsi, rdi, rbp, rbx;
    // sub rsp, 0x40; mov rax, [rcx + 0xED8]; mov r12d, [rsp + 0xA0]; lea rdi, [rcx + 0xED8]. Build 1.0.2.1 game+0x23A5790.
    {"settings_add_tab", "41 57 41 56 41 54 56 57 55 53 48 83 EC 40 48 8B 81 D8 0E 00 00 44 8B A4 24 A0 00 00 00 48 8D B9 D8 0E 00 00 49 89 CF 44 89 CE 44 89 C3 49 89 D6", -1,
     "settingsSectionAdd, settingsSectionRemove"},
    // veh_store: a vehicle's record store component from its entity id (W21, vehicleHandlingSet's chassis fields), the same shape of typed getter as veh_control:
    // add ecx, 0x17 and the component at the table's base + index * stride + 0x170 (stride at +0x178). The same code is at two places, so the match runs on into
    // the int3 padding and the next function's first bytes (push rsi, rdi, rbx), which only the first has. Build 1.0.2.1 game+0x1943A10.
    {"veh_store", "89 C8 25 00 00 3E 00 3D 00 00 04 00 75 3A 81 E1 FF FF 01 00 0F AF 0D ? ? ? ? 48 8B 05 ? ? ? ? 83 C1 17 0F B7 04 48 48 3D FF FF 00 00 74 17 48 8B 0D ? ? ? ? 48 0F AF 81 78 01 00 00 48 03 81 70 01 00 00 C3 31 C0 C3 CC CC CC CC CC 56 57 53", -1,
     "vehicleHandlingSet's chassis fields"},
    // chassis_desc: the global that holds the chassis record's parser descriptor (W21), loaded by the game's own clone of a car's chassis record: mov rax, [rip + global];
    // mov r15d, ecx; mov rbx, r8; mov r8, r9; mov r14, rdx; mov ecx, [rax + 0x68] (the kind); call. Build 1.0.2.1: the code at game+0xFAD9BC, the global game+0x6DC9BC0.
    {"chassis_desc", "48 8B 05 ? ? ? ? 41 89 CF 4C 89 C3 4D 89 C8 49 89 D6 8B 48 68 E8", 3, "vehicleHandlingSet's chassis fields"},
    // settingsRowAdd. The Settings object's item source (+0x1008) holds the shown tab's rows in groups: an array of 0x20-byte groups
    // at +0x220 (count +0x21C, capacity +0x218), each {capacity, row count, row pointers, key, index, kind 1}.
    // settings_rows_build: void(itemSource, const u32* tabKey): frees the groups and makes the tab's rows; called on each tab change.
    // push r15, r14, r13, r12, rsi, rdi, rbp, rbx; sub rsp, 0x1B8; mov r12d, [rcx + 0x21C]; mov rbx, rdx; mov rsi, rcx. Build 1.0.2.1 game+0x239D470.
    {"settings_rows_build", "41 57 41 56 41 55 41 54 56 57 55 53 48 81 EC B8 01 00 00 44 8B A1 1C 02 00 00 48 89 D3 48 89 CE 4D 85 E4", -1, "settingsRowAdd"},
    // settings_group: void* group(itemSource, const u32 keyAndIndex[2]): the group with that key, made at the end when there is none.
    // Build 1.0.2.1 game+0x239E120.
    {"settings_group", "56 57 53 48 83 EC 20 48 85 D2 74 0B 48 89 D0 8B 12 44 8B 40 04 EB 05 31 D2 45 31 C0 4C 8B 89 20 02 00 00 44 8B 91 1C 02 00 00", -1, "settingsRowAdd"},
    // settings_row_add: void(group, u32 label, u32 value, u32 flag): a row from the game's pool (0x90 bytes, label at +0x1C), added to
    // the group. The controls tab makes its eight rows with it. Build 1.0.2.1 game+0x239E1F0.
    {"settings_row_add", "41 56 56 57 55 53 48 83 EC 20 48 89 CE 48 8B 0D ? ? ? ? 49 BB 00 00 00 00 FF FF FF FF 48 8B 41 20 3D FE FF 01 00", -1, "settingsRowAdd"},
    // settings_group_shown: u32(group): asks each row of the group whether it shows (vtable +0x40), sets the group's shown byte
    // (+0x18) and returns the count; the controls tab calls it after adding its rows by hand. Build 1.0.2.1 game+0x239C710.
    {"settings_group_shown", "41 57 41 56 56 57 53 48 83 EC 20 8B 59 04 48 89 CE 48 85 DB 74 27 4C 8B 76 08 48 C1 E3 03 45 31 FF 31 FF 4B 8B 0C 3E 48 8B 01 FF 50 40", -1,
     "settingsRowAdd"},
    // settings_rows_count and settings_rows_notify: the two calls at the end of settings_rows_build that give the list its length,
    // void(itemSource, u32 lastLine) and void(itemSource + 0x228, u32 rows, u32 0): cmp edi, 2; mov rcx, rsi; adc edi, -1;
    // mov edx, edi; call; add rsi, 0x228; mov edx, ebx; xor r8d, r8d; mov rcx, rsi; call. Build 1.0.2.1 game+0x230F020, +0x5A0ECA0.
    {"settings_rows_count", "83 FF 02 48 89 F1 83 D7 FF 89 FA E8 ? ? ? ? 48 81 C6 28 02 00 00 89 DA 45 31 C0 48 89 F1 E8 ? ? ? ?", 12,
     "settingsRowAdd"},
    {"settings_rows_notify", "83 FF 02 48 89 F1 83 D7 FF 89 FA E8 ? ? ? ? 48 81 C6 28 02 00 00 89 DA 45 31 C0 48 89 F1 E8 ? ? ? ?", 32,
     "settingsRowAdd"},
    // settings_select: void(screen), what the Settings screen does for A (its event switch calls it for event C1008322): it looks
    // up the focused row and opens a controller page when the row's kind (+0x48) is 1. push rsi, rdi; sub rsp, 0x28; mov rsi, rcx;
    // lea rdi, [rsp+0x24]; add rcx, 0x1008; lea r9, [rsp+0x20]; mov edx, [rsi+0x1B70]; mov r8, rdi; call; cmp dword [rdi], 1.
    // Build 1.0.2.1 game+0x23ACCD0. settings_row_at is that call: void(itemSource, u32 index, u32* kind, u32* value), game+0x23ACD20.
    {"settings_select", "56 57 48 83 EC 28 48 89 CE 48 8D 7C 24 24 48 81 C1 08 10 00 00 4C 8D 4C 24 20 8B 96 70 1B 00 00 49 89 F8 E8 ? ? ? ? 83 3F 01", -1,
     "settingsRowAdd (picks)"},
    {"settings_row_at", "56 57 48 83 EC 28 48 89 CE 48 8D 7C 24 24 48 81 C1 08 10 00 00 4C 8D 4C 24 20 8B 96 70 1B 00 00 49 89 F8 E8 ? ? ? ? 83 3F 01", 36,
     "settingsRowAdd (picks)"},
    // scene_methods: the global that holds the builtin method table (W8, animScene*): a script object's vtable entry for a builtin
    // method is 0xFF << 32 | index, and table[index] is a 0x30-byte record with the code at +0x20. Found in the code that stores
    // a builtin's code pointer at start-up: mov edi, [rip]; test rdi, rdi; je; mov rcx, [rip + global]; xor eax, eax; mov edx, edi;
    // mov r8, [rcx + rax*8]. Build 1.0.2.1: the code at game+0x165D4DA, the global game+0x98C4848.
    {"scene_methods", "8B 3D ? ? ? ? 48 85 FF 74 ? 48 8B 0D ? ? ? ? 31 C0 89 FA 4C 8B 04 C1", 14, "animSceneMake and the other animScene calls"},
    // ui_app_open: is one of the game's own screens open, bool(u32 name hash) (B83, gameState); build 1.0.2.1 game+0x5B7D380. False
    // with no list of screens yet, and for a name that isn't in it. The whole pattern is needed: a shorter one also matches a
    // twin at game+0x1883D80. It searches the list with no lock: the game's thread only.
    {"ui_app_open", "56 48 83 EC 20 89 CE E8 ? ? ? ? 48 85 C0 74 15 0F B7 50 28 48 8B 48 20 41 89 F0 48 83 C4 20 5E E9 ? ? ? ? 31 C0 48 83 C4 20 5E C3 CC CC E9", -1,
     "gameState's map and pause menu"},
    // The game's three pause bytes, any of them not 0 while the game is paused. Build 1.0.2.1: the code at game+0x22265C3, the bytes
    // at game+0xABBE2E0 and +0xABBE2E1; the code at game+0x2226990 (or [rip], cl; ret; int3s; not cl; and [rip], cl; ret), the byte
    // at game+0x7446278, one bit for each kind of request, the pause menu's among them.
    {"paused_script", kPauseBytes, 31, "gameState's paused", 1},
    {"paused_screen", kPauseBytes, 8, "gameState's paused"},
    {"pause_request", "08 0D ? ? ? ? C3 CC CC CC CC CC CC CC CC CC F6 D1 20 0D ? ? ? ? C3", 2, "gameState's paused"},
    // loading_screen: the dword that is not 0 while a loading screen is up, what GET_IS_LOADING_SCREEN_ACTIVE looks at; found in the
    // code that sets it, build 1.0.2.1 game+0x22572D0, the dword game+0x7453ED0.
    {"loading_screen", "56 48 83 EC 20 8B 05 ? ? ? ? 39 C8 75 06 48 83 C4 20 5E C3 89 CE 89 C1 89 F2 E8 ? ? ? ? 89 35 ? ? ? ? EB E7", 7,
     "gameState's loading on a thread of your own"},
    // pause_save: bool(u32 kind), what the save app calls when the player picks Save (kind 0) or Load (kind 1) in the pause menu. For a
    // save it answers 0 when a job is already running or the queue is full, else it queues the job that captures the game:
    // sub rsp, 0x28; test ecx, ecx; je save; cmp dword [rip + load's state], 1; je; ...; save: cmp dword [rip + save's state], 1.
    // Build 1.0.2.1 game+0x28BBCF0, called from game+0x2351A26 only.
    // pause_save_job: the save job's state, an int, 1 while it is queued or running. Build 1.0.2.1 game+0x78CB770 (Load's is 0x78CB6E0).
    {"pause_save", kPauseSave, -1, "holdPauseSave"},
    {"pause_save_job", kPauseSave, 0x33, "holdPauseSave (the job's state in the log)", 1},
    // veh_catalog, veh_items: the globals that hold the pointer to the list of every car the game knows and the base of its
    // items (B73, src/addoncars.cpp says how they are laid out). Build 1.0.2.1: the function at game+0x32E4E20, the globals
    // game+0xA922F30 and game+0xAB83EC0.
    {"veh_catalog", kVehUnregister, 24, "add-on cars in catalogGet"},
    {"veh_items", kVehUnregister, 47, "add-on cars in catalogGet"},
    // veh_unregister, veh_register, veh_pool: the two functions, hooked in src/addoncars.cpp, and the global that holds the
    // pointer to the pool. Build 1.0.2.1: game+0x32E4E20, game+0x32E4A80 and game+0xA4B9C40.
    {"veh_unregister", kVehUnregister, -1, "leaving out the add-on cars the game has no place for"},
    {"veh_register", kVehRegister, -1, "leaving out the add-on cars the game has no place for"},
    {"veh_pool", kVehRegister, 0x89, "leaving out the add-on cars the game has no place for"},
    // ped_model_pool: the global that holds the pointer to the pool of every ped model the game knows (B73, src/addonpeds.cpp
    // says how it is laid out), written where the game makes it. Build 1.0.2.1: the code at game+0x5ABBCF4, the global
    // game+0xA9E90E0.
    {"ped_model_pool", "41 B8 A0 02 00 00 48 C7 47 20 00 00 00 00 E8 ? ? ? ? 48 8B 4C 24 20 48 89 3D ? ? ? ?", 27, "add-on peds in catalogGet, and leaving out a pack the game has no room for"},
    // ped_register: the function that takes the peds of a ped list, hooked in src/addonpeds.cpp. Build 1.0.2.1: game+0x1831070.
    // Pushes; sub rsp, 0x48; vmovaps [rsp+0x30], xmm6; cmp word [rcx+8], 0; je; mov rax, gs:[0x58] (9 bytes, wildcards: a layer can
    // rewrite it in memory, see script_call); mov rsi, rcx; xor r13d, r13d.
    {"ped_register",
     "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 48 C5 F8 29 74 24 30 66 83 79 08 00 0F 84 ? ? ? ? ? ? ? ? ? ? ? ? ? 48 89 CE 45 31 ED", -1,
     "add-on peds in catalogGet, and leaving out a pack the game has no room for"},
    // gravity_set: the physics' function that takes the gravity as a vector, called in src/gravity.cpp. Build 1.0.2.1: game+0x59B2640. The whole
    // function (197 bytes), as ViceHook calls it: every address in it is a wildcard. gravity_strength is the float it stores the strength in.
    {"gravity_set",
     "C5 F8 28 01 C5 E8 57 D2 C4 E2 79 18 25 ? ? ? ? C5 F8 59 C8 C4 E3 71 0C CA 08 C5 F3 7C C9 C5 F3 7C C9 C5 F8 52 D1 C5 "
     "E8 59 DA C5 E0 59 D9 C4 E2 61 AA E4 C5 FA 10 1D ? ? ? ? C4 E2 69 98 E2 C5 E2 C2 D9 02 C5 DA 59 D1 C5 D8 59 C0 C5 E0 "
     "54 D2 C4 E2 79 18 1D ? ? ? ? C5 FA 11 15 ? ? ? ? C5 E0 C2 C9 01 C5 F0 54 C0 C5 F8 29 05 ? ? ? ? E9 07 00 00 "
     "00 CC CC CC CC CC CC CC 48 83 EC 28 C5 FA 10 05 ? ? ? ? E8 0F 00 00 00 E8 ? ? ? ? 90 48 83 C4 28 E9 ? ? ? ? "
     "C5 FA 59 0D ? ? ? ? C5 E8 57 D2 C5 FA C2 C2 00 C4 E2 79 18 15 ? ? ? ? C4 E3 71 4A C2 00 E9 ? ? ? ?", -1,
     "gravitySet, and Gravity in ViceMenu"},
    // gravity_reset: calls it with the game's own 9.8. Build 1.0.2.1: game+0x59B2620, the whole function.
    {"gravity_reset",
     "48 83 EC 38 C5 F8 28 05 ? ? ? ? 48 8D 4C 24 20 C5 F8 29 01 E8 06 00 00 00 90 48 83 C4 38 C3", -1,
     "gravitySet, and Gravity in ViceMenu"},
    {"gravity_strength",
     "C5 F8 28 01 C5 E8 57 D2 C4 E2 79 18 25 ? ? ? ? C5 F8 59 C8 C4 E3 71 0C CA 08 C5 F3 7C C9 C5 F3 7C C9 C5 F8 52 D1 C5 "
     "E8 59 DA C5 E0 59 D9 C4 E2 61 AA E4 C5 FA 10 1D ? ? ? ? C4 E2 69 98 E2 C5 E2 C2 D9 02 C5 DA 59 D1 C5 D8 59 C0 C5 E0 "
     "54 D2 C4 E2 79 18 1D ? ? ? ? C5 FA 11 15 ? ? ? ? C5 E0 C2 C9 01 C5 F0 54 C0 C5 F8 29 05 ? ? ? ? E9 07 00 00 "
     "00 CC CC CC CC CC CC CC 48 83 EC 28 C5 FA 10 05 ? ? ? ? E8 0F 00 00 00 E8 ? ? ? ? 90 48 83 C4 28 E9 ? ? ? ? "
     "C5 FA 59 0D ? ? ? ? C5 E8 57 D2 C5 FA C2 C2 00 C4 E2 79 18 15 ? ? ? ? C4 E3 71 4A C2 00 E9 ? ? ? ?", 0x5F,
     "gravitySet, and Gravity in ViceMenu"},
    // gravity_cars: what gravity_set ends in, it gives each car in the physics pool its share. Build 1.0.2.1: game+0x1CA5040, the whole
    // function. gravity_car_pool is the pointer to that pool, which it reads first.
    {"gravity_cars",
     "56 57 48 83 EC 38 C5 F8 29 74 24 20 48 8B 35 ? ? ? ? C5 FA 11 05 ? ? ? ? 8B 46 0C 85 C0 74 31 31 FF 4C 8B 46 28 "
     "89 FA 48 8B 0E 81 E2 FF FF 01 00 45 8B 04 90 C4 62 38 F2 46 30 41 0F 95 C0 48 85 C9 41 0F 94 C1 45 08 C1 74 13 FF C7 39 "
     "C7 72 D1 C5 F8 28 74 24 20 48 83 C4 38 5F 5E C3 C5 FA 59 0D ? ? ? ? 0F AF 56 08 C5 F8 28 F0 48 01 D1 E8 ? ? ? ? "
     "8B 46 0C C5 F8 28 C6 EB CC", -1,
     "gravitySet, and Gravity in ViceMenu"},
    {"gravity_car_pool",
     "56 57 48 83 EC 38 C5 F8 29 74 24 20 48 8B 35 ? ? ? ? C5 FA 11 05 ? ? ? ? 8B 46 0C 85 C0 74 31 31 FF 4C 8B 46 28 "
     "89 FA 48 8B 0E 81 E2 FF FF 01 00 45 8B 04 90 C4 62 38 F2 46 30 41 0F 95 C0 48 85 C9 41 0F 94 C1 45 08 C1 74 13 FF C7 39 "
     "C7 72 D1 C5 F8 28 74 24 20 48 83 C4 38 5F 5E C3 C5 FA 59 0D ? ? ? ? 0F AF 56 08 C5 F8 28 F0 48 01 D1 E8 ? ? ? ? "
     "8B 46 0C C5 F8 28 C6 EB CC", 0xF,
     "gravitySet, and Gravity in ViceMenu"},
    // gravity_car: the share of one car, by the kind of its model. Build 1.0.2.1: game+0x11D9480, its first 82 bytes.
    {"gravity_car",
     "56 57 48 83 EC 48 C5 F8 29 7C 24 30 C5 F8 29 74 24 20 48 8B 41 08 C5 FA 10 3D ? ? ? ? 48 89 CE C5 F9 6F F1 48 83 E0 "
     "F0 0F B6 88 FA 00 00 00 83 F9 07 0F 84 FF 00 00 00 83 F9 02 0F 84 15 01 00 00 8B 88 9C 00 00 00 E8 ? ? ? ? 8B 48 30 "
     "85 C9", -1,
     "gravitySet, and Gravity in ViceMenu"},
    // route_manager: the global pointing at the route manager: mov rcx, [manager]; jmp; int3s; then the function after it, which reads the
    // manager's byte of slots in use (cmp byte [rsi+0x0C], 0). Build 1.0.2.1 game+0x7BC7E88, read at game+0x65FAC0.
    {"route_manager",
     "48 8B 0D ? ? ? ? E9 04 00 00 00 CC CC CC CC 56 48 83 EC 20 48 89 CE 48 8B 89 D8 01 00 00 48 85 C9 74 10 48 8B 01 FF 50 60 84 C0 74 06 "
     "80 7E 0C 00",
     3, "mapRoute*"},
    // speech_native: the body of the native 0x56C92433B5671DD7 (N50, pedSpeech): push rsi; sub rsp, 0x20; xor esi, esi; test rcx, rcx; je; mov ecx, [rcx+0x9C] (the entity id);
    // call the speech entity's getter; test; je; mov rcx, rax; mov dl, 1; call the speech sound's getter; test; je; mov rax, [rax+0x1C8] (the wave); test; je; mov eax, [rax+0xA3C].
    // src/speech.cpp reads both calls from it. Build 1.0.2.1 game+0x4C07E40.
    {"speech_native", "56 48 83 EC 20 31 F6 48 85 C9 74 46 8B 89 9C 00 00 00 E8 ? ? ? ? 48 85 C0 74 36 48 89 C1 B2 01 E8 ? ? ? ? 48 85 C0 74 27 48 8B 80 C8 01 00 00 48 85 C0 74 0B 8B 80 3C 0A 00 00", -1, "pedSpeech"},
    // speech_times: bool(sound, int* length, int* position), in ms: pushes; sub rsp, 0x30; mov rdi, rdx; mov rbx, rcx; lea rdx, [rip+lock]; lea rcx, [rsp+0x28]; mov rsi, r8; call (the
    // lock); mov eax, -1; mov [rdi], eax; mov [rsi], eax; mov rcx, [rbx+0x1C8]; test; je; mov rax, [rcx]; mov rdx, rdi; mov r8, rsi; call [rax+0x60]. Build 1.0.2.1 game+0x36A3B0.
    {"speech_times", "56 57 53 48 83 EC 30 48 89 D7 48 89 CB 48 8D 15 ? ? ? ? 48 8D 4C 24 28 4C 89 C6 E8 ? ? ? ? B8 FF FF FF FF 89 07 89 06 48 8B 8B C8 01 00 00 48 85 C9 74 22 48 8B 01 48 89 FA 49 89 F0 FF 50 60", -1, "pedSpeech"},
};

// No pattern has the bytes of a load from gs (65 48 8B or 65 4C 8B): a layer can rewrite those loads in memory, so the pattern would
// match the file and not the running game. Wildcards go there, all 9 of them.
constexpr bool noGsLoad() {
    for (const Pattern& p : kPatterns) {
        const std::string_view s = p.bytes;
        if (s.find("65 48 8B") != s.npos || s.find("65 4C 8B") != s.npos) return false;
    }
    return true;
}
static_assert(noGsLoad(), "a pattern has a fixed gs load: make its 9 bytes wildcards");

PatternResult g_found[P_COUNT];

bool readableRange(const uint8_t* p, size_t n) {
    MEMORY_BASIC_INFORMATION mi;
    for (const uint8_t* q = p; q < p + n; q = static_cast<const uint8_t*>(mi.BaseAddress) + mi.RegionSize)
        if (!regionQuery(q, &mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            return false;
    return true;
}

// Every match of BYTES in the executable sections of the image at BASE, at most 16.
std::vector<uint8_t*> matches(uint8_t* base, const char* bytes) {
    std::vector<int> pat;  // a byte, or -1 for "?"
    for (const char* s = bytes; *s;) {
        if (*s == ' ') { s++; continue; }
        if (*s == '?') { pat.push_back(-1); s++; continue; }
        pat.push_back(static_cast<int>(strtoul(std::string(s, 2).c_str(), nullptr, 16)));
        s += 2;
    }
    // The longest run of fixed bytes is searched for; the rest is compared around it.
    size_t best = 0, bestLen = 0;
    for (size_t i = 0; i < pat.size();) {
        size_t j = i;
        while (j < pat.size() && pat[j] >= 0) j++;
        if (j - i > bestLen) best = i, bestLen = j - i;
        i = j == i ? i + 1 : j;
    }
    std::vector<uint8_t> anchor;
    for (size_t i = best; i < best + bestLen; i++) anchor.push_back(static_cast<uint8_t>(pat[i]));
    std::boyer_moore_horspool_searcher<std::vector<uint8_t>::iterator> find(anchor.begin(), anchor.end());

    std::vector<uint8_t*> out;
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        uint8_t *lo = base + sec->VirtualAddress, *hi = lo + sec->Misc.VirtualSize;
        if (!readableRange(lo, hi - lo)) {
            vhLog("patterns: section %.8s is not readable, not searched", reinterpret_cast<const char*>(sec->Name));
            continue;
        }
        for (uint8_t* p = lo; (p = std::search(p, hi, find)) != hi; p++) {
            uint8_t* m = p - best;
            if (m < lo || m + pat.size() > hi) continue;
            size_t k = 0;
            while (k < pat.size() && (pat[k] < 0 || m[k] == pat[k])) k++;
            if (k == pat.size()) out.push_back(m);
            if (out.size() == 16) return out;
        }
    }
    return out;
}

// A function that isn't found because another mod hooked it first: the rest of BYTES fits in one place, where a 5-byte jump (E9)
// stands over the first five.
bool jumpThere(uint8_t* base, const char* bytes) {
    const char* rest = bytes;
    for (int i = 0; i < 5; i++) {
        rest = strchr(rest, ' ');
        if (!rest++) return false;
    }
    const std::vector<uint8_t*> m = matches(base, (std::string("? ? ? ? ? ") + rest).c_str());
    return m.size() == 1 && *m[0] == 0xE9;
}
// Is AT in an executable section of the image at BASE?
bool inCode(uint8_t* base, const uint8_t* at) {
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++)
        if ((sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) && at >= base + sec->VirtualAddress &&
            at < base + sec->VirtualAddress + sec->Misc.VirtualSize)
            return true;
    return false;
}
const char* notFound(uint8_t* base, const Pattern& p) {
    const bool vise = viseHere();
    if (p.disp < 0 && jumpThere(base, p.bytes))
        return vise ? "not found (a jump is there now, VISE is here and may have put it there)"
                    : "not found (a jump is there now, another mod may have put it there)";
    return vise ? "not found (VISE is here and may have changed it)" : "not found";
}

}  // namespace

void patternsResolve(uint8_t* base) {
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    uint8_t* end = base + nt->OptionalHeader.SizeOfImage;
    const char* lastBytes = nullptr;  // patterns that share their bytes (kGcCheck, kWeatherTypes) sit side by side and are
    std::vector<uint8_t*> live, filed;  // searched once: in memory, and in the game's file when memory has no match
    uint8_t* file = nullptr;
    for (int i = 0; i < P_COUNT; i++) {
        const Pattern& p = kPatterns[i];
        PatternResult& r = g_found[i];
        r = PatternResult{p.name, nullptr, 0};
        if (p.bytes != lastBytes) {
            live = matches(base, p.bytes), lastBytes = p.bytes, filed.clear();
            if (live.empty() && (file = const_cast<uint8_t*>(unlistedGameFile()))) filed = matches(file, p.bytes);
        }
        // A launcher that maps the game itself may have changed the code that names a global. The global is where the game's
        // file says. A function is never taken from there, neither the match itself nor one that a call in it names: the
        // launcher may have its own in that place.
        const bool fromFile = p.disp >= 0 && live.empty() && !filed.empty();
        const std::vector<uint8_t*>& m = fromFile ? filed : live;
        bool function = false;
        r.matches = static_cast<int>(m.size());
        if (m.size() == 1) {
            uint8_t* at = m[0];
            if (p.disp >= 0) {
                int32_t d;
                memcpy(&d, at + p.disp, 4);
                at = at + p.disp + 4 + p.tail + d;
            }
            if (fromFile) at = base + (at - file), function = inCode(base, at);
            if (function) r.matches = 0;  // as without the file
            else if (at >= base && at < end) r.at = at;
        }
        if (r.at)
            vhLog("pattern %s: game+0x%llX%s", p.name, static_cast<unsigned long long>(r.at - base),
                  fromFile ? " (from the game's file: the code that names it is changed in memory)" : "");
        else
            vhLog("pattern %s: %s; off: %s", p.name,
                  r.matches == 1 ? "its target is outside the game image"
                  : r.matches   ? (std::to_string(r.matches) + (r.matches == 16 ? "+" : "") + " matches, not one").c_str()
                                : notFound(base, p),
                  p.uses);
    }
}

const PatternResult& pattern(EnginePattern p) { return g_found[p]; }

uint8_t* patternNamed(const char* name) {
    for (int i = 0; i < P_COUNT; i++)
        if (!strcmp(kPatterns[i].name, name)) return g_found[i].at;
    return nullptr;
}

std::string patternNeed(std::initializer_list<EnginePattern> need) {
    std::string missing;
    bool none = false;  // one has no match at all: another mod's hook in its first bytes looks like that
    for (EnginePattern p : need)
        if (!g_found[p].at) missing += std::string(missing.empty() ? "" : ", ") + kPatterns[p].name, none |= !g_found[p].matches;
    return missing.empty() ? "" : "off: engine pattern " + missing + " not found in this game (see ViceHook.log)" +
                                      (none && viseHere() ? ". VISE is here and may have changed it" : "");
}

// "29 of 29 engine patterns resolved", or "27 of 29 engine patterns resolved; not found: young_space, old_space".
VH_API void* patternFind(const char* pattern, int* count) {
    if (count) *count = 0;
    uint8_t* base = gameBase();
    if (!pattern || !base) return nullptr;
    // Bytes as two hex digits, "?" or "??" for any byte, spaces between: checked here, as matches() trusts its input
    std::string norm;
    size_t fixed = 0;
    for (const char* s = pattern; *s;) {
        if (*s == ' ') { s++; continue; }
        if (*s == '?') { norm += "? "; s += s[1] == '?' ? 2 : 1; continue; }
        if (!isxdigit(static_cast<unsigned char>(s[0])) || !isxdigit(static_cast<unsigned char>(s[1]))) return nullptr;
        norm += std::string(s, 2) + " ";
        s += 2;
        fixed++;
    }
    if (fixed < 4 || norm.size() > 3 * 256) return nullptr;  // at least 4 fixed bytes, at most 256 in all
    std::vector<uint8_t*> m = matches(base, norm.c_str());
    if (count) *count = static_cast<int>(m.size());
    return m.empty() ? nullptr : m.front();
}

VH_API int getPatterns(char* out, int cap) {
    int n = 0;
    std::string missing;
    for (int i = 0; i < P_COUNT; i++)
        if (g_found[i].at) n++;
        else missing += std::string(missing.empty() ? "" : ", ") + kPatterns[i].name;
    std::string s = std::to_string(n) + " of " + std::to_string(P_COUNT) + " engine patterns resolved";
    if (!missing.empty()) s += "; not found: " + missing;
    if (out && cap > 0) {
        size_t k = std::min<size_t>(s.size(), static_cast<size_t>(cap - 1));
        memcpy(out, s.data(), k);
        out[k] = 0;
    }
    return static_cast<int>(s.size());
}
