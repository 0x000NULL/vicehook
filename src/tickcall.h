// tickcall.cpp: the tick from the lock call inside PLAYER_PED_ID, or inside IS_THREAD_EXIT_REQUESTED; the function's first
// bytes stay the game's.
#pragma once
#include <cstddef>
#include <cstdint>

struct NativeContext;
enum TickNative { kTickPed, kTickExit };
// PLAYER_PED_ID and IS_THREAD_EXIT_REQUESTED, in the shape tickCallStart takes
constexpr size_t kTickCallLen = 0x59, kExitCallLen = 0x4D;
// HANDLER: the native in memory. FILE: the same function in the game's file (null: not readable). BASE, SIZE: the
// image. TICK runs on every call of the handler, before the lock. OWN gets a copy of the handler that no hook is on, for
// calls that must not tick. ON false: everything is made but the call stays as it is (tick_drill). Null: done, else the reason
// it can't be used, with nothing changed.
const char* tickCallStart(uint8_t* handler, const uint8_t* file, const uint8_t* base, size_t size,
                          void (*tick)(NativeContext*), bool on, void (**own)(NativeContext*), TickNative native = kTickPed);
// Takes it out again. 0: it wasn't in. 1: the call is as we found it. 2: another mod changed the call after us, so its
// change stays and ours only passes through. 3: the start isn't done yet; no more ticks come, and the start takes the call
// back out itself. Never waits, takes no lock and logs nothing.
int tickCallUndo(TickNative native = kTickPed);
// HAVE: the SIZE bytes read at TARGET. Where they are a call changed here, the bytes before that go in, so a plugin that knows
// the game's bytes isn't told that something changed them.
void tickCallGameBytes(const void* target, uint8_t* have, size_t size);
