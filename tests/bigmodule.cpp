// bigmodule.dll: a module of 64 MB or more with 1,100 functions that open like the game's native handlers
// (bighandlers.asm), and no name or PDB name ViceHook knows. For unnamedtest.
#include <windows.h>

extern "C" void handlers();
static char g_big[64 << 20];

extern "C" __declspec(dllexport) void* bigmoduleParts(int part) { return part ? reinterpret_cast<void*>(&handlers) : g_big; }
