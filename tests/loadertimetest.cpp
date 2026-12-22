// Offline check of the hook in tests/loadertime.h, no game: ViceHook's own hooks on a stand-in function that starts with
// the vehicle loader's bytes, and the pattern in a game exe, which is only read.
//   loadertimetest.exe [game_scarlett_master.exe]
#include "../src/core.cpp"

#include <thread>

#include "loadertime.h"

namespace {
int g_failed;
void expect(bool ok, const char* what) {
    printf("%s %s\n", ok ? "pass" : "FAIL", what);
    if (!ok) g_failed++;
}

// The loader's first 30 bytes, then: mov eax, 0x1234567; the epilogue. It calls loader->vtable[2](loader), as the game's does.
#pragma section(".fake", read, execute)
__declspec(allocate(".fake")) extern const unsigned char kFake[] = {
    0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x01, 0x48, 0x89, 0xCE, 0xFF, 0x50, 0x10, 0x48,
    0x8B, 0x05, 0,    0,    0,    0,    0x41, 0xB8, 0x0A, 0xE0, 0xCF, 0x21, 0xB8, 0x67, 0x45, 0x23, 0x01, 0x48,
    0x83, 0xC4, 0x28, 0x5B, 0x5D, 0x5F, 0x5E, 0xC3};

struct FakeRoot {
    uint8_t pad[0x80];
    uint32_t list;
    uint32_t files;
};
struct FakeLoader {
    void** vtable;
    uint8_t pad[0x30];
    FakeRoot** root;
};
static_assert(offsetof(FakeRoot, files) == 0x84 && offsetof(FakeLoader, root) == 0x38);

FakeLoader* g_loaderSeen;
HANDLE g_inside, g_go;
bool g_block;
void load(FakeLoader* l) {
    g_loaderSeen = l;
    if (g_block) SetEvent(g_inside), WaitForSingleObject(g_go, 10000);
    if (l->root && *l->root) (*l->root)->files = 327;  // filled by the original, so the count has to be read after it
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    using namespace loadertime;
    char why[160] = "";
    if (argc > 1) {
        HMODULE m = LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        expect(m != nullptr, "the game exe maps");
        if (!m) return 1;
        g_base = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(m) & ~uintptr_t{3});
        auto at = static_cast<uint8_t*>(locate(why));
        printf("     game+0x%llx %s\n", at ? static_cast<unsigned long long>(at - g_base) : 0ull, why);
        expect(at && at - g_base == 0x5814350, "one match with the known bytes, at game+0x5814350");
    }

    MH_Initialize();
    g_base = nullptr;
    expect(!locate(why) && strstr(why, "0 matches"), "no game image: a reason and no address");
    g_base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    void* at = locate(why);
    expect(at == kFake, "the stand-in is found in this exe");
    if (!at) return printf("%s\n", why), 1;

    static void* vtable[3] = {nullptr, nullptr, reinterpret_cast<void*>(&load)};
    static FakeRoot root{}, *rootPtr = &root, *noRoot = nullptr;
    static FakeLoader loader{vtable, {}, &rootPtr}, noHolder{vtable, {}, nullptr}, nullRoot{vtable, {}, &noRoot};
    void* (*volatile call)(void*) = reinterpret_cast<void* (*)(void*)>(at);
    void* const plain = call(&loader);
    expect(plain == reinterpret_cast<void*>(0x1234567) && !g_count, "without the hook: its own result, nothing counted");

    const HMODULE self = GetModuleHandleW(nullptr);
    expect(!removeHook(why), "out before in: refused");
    expect(install(self, at, why) && g_hook > 0, "the hook goes in");
    expect(!removeHook(why) && g_hook > 0, "no call yet: the thread isn't known, so the hook stays in");
    root.files = 0, root.list = 0xABCD, g_loaderSeen = nullptr;
    const FakeLoader before = loader;
    expect(call(&loader) == plain, "with the hook: the same result");
    expect(g_loaderSeen == &loader && !memcmp(&before, &loader, sizeof(loader)) && root.list == 0xABCD, "the same argument, nothing written");
    expect(g_count == 1 && g_calls[0].done && g_calls[0].files == 327, "one call, 327 files read after the original");
    expect(g_calls[0].thread == GetCurrentThreadId() && !g_inFlight, "its thread, and no call left inside");
    call(&noHolder);
    call(&nullRoot);
    expect(g_count == 3 && g_calls[1].files == -1 && g_calls[2].files == -1, "a missing list: files -1, no crash");

    // removeHook() must not cut off a call that is still inside the original: a second thread makes one
    g_inside = CreateEventW(nullptr, FALSE, FALSE, nullptr), g_go = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g_block = true;
    std::thread other([&] { call(&loader); });
    WaitForSingleObject(g_inside, 10000);
    expect(!removeHook(why) && strstr(why, "inside the original") && g_hook > 0, "a call inside the original: the hook stays in");
    SetEvent(g_go);
    other.join();
    g_block = false;
    expect(!removeHook(why) && strstr(why, "came from thread") && g_hook > 0, "a call from another thread: the hook stays in");
    writeCalls();

    // Only this thread's calls again
    g_calls[3].thread = GetCurrentThreadId();
    expect(removeHook(why) && !g_hook && !memcmp(at, kBytes, sizeof(kBytes)), "all calls from this thread: out, the first bytes are back");
    expect(call(&loader) == plain && g_count == 4, "after that: its own result, nothing counted");

    expect(install(self, at, why), "in again");
    for (int i = 0; i < 400; i++) call(&loader);
    expect(g_count == 404 && g_calls[kMaxCalls - 1].done, "more calls than the array holds: all counted, none written past it");
    expect(!removeHook(why) && g_hook > 0, "then the hook stays in");
    hookRemove(g_hook);

    printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed ? 1 : 0;
}
