// tickcall.cpp: the tick from the lock call inside PLAYER_PED_ID; the function's first bytes stay the game's.
#pragma once
#include <cstddef>
#include <cstdint>

struct NativeContext;
constexpr size_t kTickCallLen = 0x59;  // PLAYER_PED_ID, in the shape tickCallStart takes
// HANDLER: PLAYER_PED_ID in memory. FILE: the same function in the game's file (null: not readable). BASE, SIZE: the
// image. TICK runs on every call of the handler, before the lock. OWN gets a copy of the handler that no hook is on, for
// plugins' own calls. ON false: everything is made but the call stays as it is (tick_drill). Null: done, else the reason
// it can't be used, with nothing changed.
const char* tickCallStart(uint8_t* handler, const uint8_t* file, const uint8_t* base, size_t size,
                          void (*tick)(NativeContext*), bool on, void (**own)(NativeContext*));
// Takes it out again. 0: it wasn't in. 1: the call is as we found it. 2: another mod changed the call after us, so its
// change stays and ours only passes through. 3: the start isn't done yet; no more ticks come, and the start takes the call
// back out itself. Never waits, takes no lock and logs nothing.
int tickCallUndo();
