// Built-in features as modules: what ViceHook and a feature's code give each other. Internal: not in the SDK, and it may
// change with any version. A module is a feature that can be swapped while the game runs (src/modules.cpp): the copy
// built into ViceHook.dll, or a file of the same name in ViceHookModules beside it (ViceHookModules/plates.asi).
//
// A file is taken only when its version is ViceHook's and it was built from this same header: CMake makes
// VH_MODULE_HASH from the text of this file (build/generated/vh_modhash.h), so any edit here refuses the files built before it.
//
// A module starts no threads and keeps nothing a script owns: whatever it holds is gone at the next swap.
#pragma once
#include <windows.h>

#include <cstdint>

struct ModuleInfo;

// What ViceHook gives a module at start. Good until the module's stop returns.
struct ModuleHost {
    uint32_t size;
    void (*log)(const char* fmt, ...);
    // An engine pattern's address by its name in src/patterns.cpp, or null when this game doesn't have it
    uint8_t* (*pattern)(const char* name);
    BOOL (*memRead)(const void* address, void* out, size_t size);
    BOOL (*stoodDown)();  // an anti-cheat module was seen: hook nothing
    // Hooks TARGET for the module SELF; ORIGINAL gets the way to the game's own code. INSIDE is a counter the detour
    // raises on the way in and lowers on the way out: unhook waits up to a second for the threads in there. ORIGINAL stays
    // good after that, so a thread that comes out later ends well.
    BOOL (*hook)(const ModuleInfo* self, void* target, void* detour, void** original, volatile LONG* inside);
    BOOL (*unhook)(const ModuleInfo* self, void* target);
    uint64_t (*vehiclePointer)(uint64_t a, uint64_t b);  // the engine's object of a vehicle handle, or 0
    void (*asScript)(void (*fn)(void*), void* arg);      // on the tick thread, as ViceHook's own script
};

// What a module gives ViceHook. SIZE, VERSION and HASH never move, so a file of any age can be read and refused.
struct ModuleInfo {
    uint32_t size;
    uint32_t version;  // the ViceHook it was built for: 0x001D02 is 0.29.2
    char hash[65];     // VH_MODULE_HASH
    const char* name;  // "plates"
    const char* build;  // which build this is, for people
    BOOL (*start)(const ModuleHost* host);  // FALSE: it can't run here
    void (*stop)();                         // puts the game back as it was
    const void* table;                      // the feature's functions, below
};

// The one function a module file exports, "ViceModule"
using ModuleEntry = const ModuleInfo* (*)();

// plates: vehiclePlateGet and vehiclePlateSet, the vehicle's handle as its two halves
struct PlateTable {
    BOOL (*get)(uint64_t a, uint64_t b, char* out, int cap);
    // DRAW FALSE: the caller takes off a part with a text of its own, and the game draws the plate again for that by itself
    BOOL (*set)(uint64_t a, uint64_t b, const char* text, BOOL draw);
};
