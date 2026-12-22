// The plates module with one thing wrong with it, for the swap checks (tests/moduletest.cpp, part modplates): the real
// code of src/platemod.cpp, and a ViceModule that gives a changed copy of what it says about itself.
//   VARIANT_VERSION  made for another ViceHook
//   VARIANT_TABLE    the right version, built from another src/module.h
//   VARIANT_FAULTS   its start hooks the plate setup and then faults
#define ViceModule PlainModule
#include "../src/platemod.cpp"
#undef ViceModule

namespace {
ModuleInfo g_changed;

#ifdef VARIANT_FAULTS
BOOL faultingStart(const ModuleHost* host) {
    g_host = host;
    if (uint8_t* f = host->pattern("plate_setup")) host->hook(&g_changed, f, reinterpret_cast<void*>(&hkSetup), reinterpret_cast<void**>(&g_setup), &g_inSetup);
    int* volatile nowhere = nullptr;
    *nowhere = 1;
    return TRUE;
}
#endif
}  // namespace

extern "C" __declspec(dllexport) const ModuleInfo* ViceModule() {
    g_changed = kInfo;
#ifdef VARIANT_VERSION
    g_changed.version ^= 1;
#endif
#ifdef VARIANT_TABLE
    g_changed.hash[0] = g_changed.hash[0] == '0' ? '1' : '0';
#endif
#ifdef VARIANT_FAULTS
    g_changed.start = faultingStart;
#endif
    return &g_changed;
}
