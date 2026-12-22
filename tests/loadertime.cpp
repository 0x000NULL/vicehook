// A test plugin for one run (row B73): when does the game load its car files, and which menu actions load them again?
// It hooks the vehicle loader (tests/loadertime.h), writes a line for each call and changes nothing in the game.
// The run writes a word into loadertime-go.txt beside this file. The plugin only reads it:
//   1, 2, 3   wait for the world, spawn a stock car, check it, delete it, and write "loadertime: control N ..."
//   out       take the hook out when that is safe
// The game's own saves are held the whole time and dropped, so the run writes no save.
// Built with the repo (CMakeLists.txt) into build/extra-loadertime, never shipped.
#include "loadertime.h"

#include <string>

#include "../sdk/inc/natives.h"

namespace {

using namespace loadertime;

constexpr uint64_t kCar = 0x4892BE1F9E76DE37ull;  // banshee
HMODULE g_module;
std::atomic<bool> g_setup;  // the hook didn't go in
std::wstring g_goFile;

template <typename... A> void say(const char* format, A... args) {
    char line[300];
    snprintf(line, sizeof(line), format, args...);
    logLine(line);
}

// On a thread of its own, which starts when the loader lock is free: the pattern search takes too long for DllMain.
DWORD WINAPI hookThread(void*) {
    char why[160] = "", t[16];
    void* at = locate(why);
    if (!at || !install(g_module, at, why)) {
        g_setup = true;
        say("selftest SETUP: loadertime: %s, no hook installed", why);
        return 0;
    }
    clockText(g_hookAt, t);
    say("loadertime: hook in at %s, the vehicle loader is %p (game+0x%llx)", t, at,
        static_cast<unsigned long long>(static_cast<uint8_t*>(at) - static_cast<uint8_t*>(getGameBase())));
    return 0;
}

Ped me() { return PLAYER::PLAYER_PED_ID(); }

// What the world is waiting for, or null when it is there.
const char* notReady() {
    if (DLC::GET_IS_LOADING_SCREEN_ACTIVE()) return "loading screen";
    if (!me().valid()) return "no player";
    if (CAM::IS_SCREEN_FADED_OUT()) return "faded out";
    return nullptr;
}

// One tick: saves held and dropped, the loader's calls written, loads counted. A load is the loading screen or no
// player; a fade alone counts from 5 s, as a cutscene has short ones. A gap in the script's ticks is only logged.
int g_loads;
bool g_ready;
ULONGLONG g_readySince;
void tick() {
    static ULONGLONG s_last, s_since;
    static bool s_real;
    static uint32_t s_held;
    const uint32_t held = holdGameSaves(900000);
    if (held && held != 0xFFFFFFFF) {
        dropHeldSaves(held);
        if (held & ~s_held) say("loadertime: dropped a save the game asked for (bits %u)", held);
        s_held |= held;
    } else if (held == 0xFFFFFFFF && !(s_held & 0x80000000)) {
        s_held |= 0x80000000;
        logLine("selftest SETUP: loadertime: the game's saves can't be held");
    }
    writeCalls();
    const ULONGLONG now = GetTickCount64();
    if (s_last && now - s_last > 2000) say("loadertime: no script tick for %llu ms", now - s_last);
    s_last = now;
    const char* why = notReady();
    if (why) {
        if (g_ready || !s_since) {
            s_since = now, s_real = false, g_ready = false;
            say("loadertime: not in the world: %s", why);
        }
        if (strcmp(why, "faded out") || now - s_since > 5000) s_real = true;
    } else if (!g_ready) {
        g_ready = true, g_readySince = now;
        if (s_real || !s_since) g_loads++;
        say("loadertime: in the world after %llu ms, %s, loads seen %d, calls %u", s_since ? now - s_since : 0,
            s_real || !s_since ? "a load" : "only a fade", g_loads, g_count.load());
    }
    scriptWait(0);
}

void control(int step) {
    say("loadertime: control %d asked, loads seen %d, calls %u", step, g_loads, g_count.load());
    const ULONGLONG start = GetTickCount64();
    while (!g_ready || GetTickCount64() - g_readySince < 5000) {
        if (GetTickCount64() - start > 240000) {
            say("loadertime: control %d SETUP: the world wasn't there in 240 s", step);
            return;
        }
        tick();
    }
    for (int i = 1; i <= 3; i++) {
        Vehicle car{};
        const Vector3 at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me(), Vector3{0, 9, 0, 0});
        if (spawnVehicle(kCar, at, 0, &car) && car.valid()) {
            for (const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < 1000;) tick();
            const bool there = ENTITY::DOES_ENTITY_EXIST(car);
            const uint64_t model = there ? vh::invoke<uint64_t>(0x6DEF2C9A2589560Cull, static_cast<Entity>(car)) : 0;
            if (there) ENTITY::DELETE_ENTITY(reinterpret_cast<Any>(&car));
            if (model == kCar) {
                say("loadertime: control %d PASS: a stock car spawned at try %d and was deleted, loads seen %d, calls %u", step, i,
                    g_loads, g_count.load());
                return;
            }
        }
        say("loadertime: control %d: no stock car at try %d", step, i);
        for (const ULONGLONG t = GetTickCount64(); GetTickCount64() - t < 5000;) tick();
    }
    say("loadertime: control %d FAIL: no stock car in 3 tries, loads seen %d, calls %u", step, g_loads, g_count.load());
}

void out() {
    char why[160] = "";
    writeCalls();
    if (removeHook(why)) say("loadertime: hook out, calls %u", g_count.load());
    else say("loadertime: hook left in until the game ends: %s, calls %u", why, g_count.load());
}

std::string goWord() {
    char b[16] = "";
    if (FILE* f = _wfsopen(g_goFile.c_str(), L"rb", _SH_DENYNO)) {
        const size_t n = fread(b, 1, sizeof(b) - 1, f);
        b[n] = 0;
        fclose(f);
    }
    std::string s = b;
    while (!s.empty() && isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

void scriptMain() {
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(g_module, path, MAX_PATH);
    g_goFile = path;
    g_goFile = g_goFile.substr(0, g_goFile.find_last_of(L"\\/") + 1) + L"loadertime-go.txt";
    say("loadertime: first script tick, thread %lu, calls %u", GetCurrentThreadId(), g_count.load());
    std::string last = goWord();  // a word from before this start doesn't count
    for (ULONGLONG next = 0;;) {
        tick();
        if (GetTickCount64() < next) continue;
        next = GetTickCount64() + 500;
        const std::string word = goWord();
        if (word.empty() || word == last) continue;
        last = word;
        if (word == "1" || word == "2" || word == "3") control(word[0] - '0');
        else if (word == "out") out();
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        // Stays loaded until the game ends, so a call can never come back into code that is gone
        HMODULE pinned;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                           reinterpret_cast<LPCWSTR>(&hookThread), &pinned);
        scriptRegister(module, scriptMain);
        if (HANDLE t = CreateThread(nullptr, 0, hookThread, nullptr, 0, nullptr)) CloseHandle(t);
    } else if (reason == DLL_PROCESS_DETACH) {
        scriptUnregister(module);
    }
    return TRUE;
}
