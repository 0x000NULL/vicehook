// Offline check of the native scan against a game dump: maps the exe as an
// image (no code runs) and binds natives by id as ViceHook does in game.
//   selftest.exe <path>\game_scarlett_master.exe
#include "../src/core.cpp"

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { fprintf(stderr, "usage: selftest <game exe>\n"); return 2; }
    g_base = reinterpret_cast<uint8_t*>(LoadLibraryExW(argv[1], nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE)) - 2;
    if (reinterpret_cast<uintptr_t>(g_base) < 0x1000) { fprintf(stderr, "cannot map %ls\n", argv[1]); return 2; }
    size_t n = scanNatives();
    auto rva = [](uint64_t id) {
        auto it = g_natives.find(id);
        return it == g_natives.end() ? 0ull : static_cast<unsigned long long>(static_cast<uint8_t*>(it->second) - g_base);
    };
    printf("build %u, natives %zu, PLAYER_PED_ID +0x%llX, GET_FRAME_COUNT +0x%llX\n",
           ntOf(g_base)->FileHeader.TimeDateStamp, n, rva(kPlayerPedId), rva(kGetFrameCount));
    bool ok = n == 6820 && rva(kPlayerPedId) == 0x4504480 && rva(kGetFrameCount) == 0x3E85700 &&
              rva(0xF9F5FD94F97BC258ull) == 0x3C13760;  // SET_ENTITY_COORDS
    printf(ok ? "PASS\n" : "FAIL\n");
    return ok ? 0 : 1;
}
