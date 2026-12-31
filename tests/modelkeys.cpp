// A plugin that gives models' 64-bit keys to the natives in natives.h that take one, and 32-bit hashes the way plugins
// did before there was a second function for the key. tests/modelkeys.py runs it in the simulator and reads each cell.
// In the game it only asks about models and loads one: "modelkeys C++: ..." in ViceHook.log. tests/modelkeys-rust is the same in Rust.
#include <cstdio>
#include <cstdlib>

#include "../sdk/inc/main.h"
#include "../sdk/inc/natives.h"

static const uint64_t kBanshee = 0x4892BE1F9E76DE37ull;

#ifndef NO_KEYS  // defined to build the calls below this block against an older natives.h
static void askGame() {
    char line[200];
    const Hash half = static_cast<Hash>(kBanshee);
    snprintf(line, sizeof(line), "modelkeys C++: IS_MODEL_VALID: key %d, wrong key %d, half %d", STREAMING::IS_MODEL_VALID(kBanshee),
             STREAMING::IS_MODEL_VALID(kBanshee + 1), STREAMING::IS_MODEL_VALID(half));
    logLine(line);
    snprintf(line, sizeof(line), "modelkeys C++: IS_MODEL_A_VEHICLE %d, IS_MODEL_A_PED %d", STREAMING::IS_MODEL_A_VEHICLE(kBanshee),
             STREAMING::IS_MODEL_A_PED(kBanshee));
    logLine(line);
    // A model that isn't loaded, still isn't a second later, and is there after the request: a light cone or a barrel
    const uint64_t models[] = {0x8F8AD1211E7CA63Bull, 0xA547D832EDF2E103ull};
    uint64_t key = 0;
    for (uint64_t k : models)
        if (!key && !STREAMING::HAS_MODEL_LOADED(k)) key = k;
    if (!key) {
        logLine("modelkeys C++: REQUEST_MODEL: every model was loaded already");
        return;
    }
    scriptWait(1000);
    const BOOL early = STREAMING::HAS_MODEL_LOADED(key);
    STREAMING::REQUEST_MODEL(key, FALSE);
    int ms = 0;
    for (; ms < 10000 && !STREAMING::HAS_MODEL_LOADED(key); ms += 100) scriptWait(100);
    snprintf(line, sizeof(line), "modelkeys C++: REQUEST_MODEL: key %016llX, loaded before %d, after %d in %d ms, half %d", key, early,
             STREAMING::HAS_MODEL_LOADED(key), ms, STREAMING::HAS_MODEL_LOADED(static_cast<Hash>(key)));
    logLine(line);
    STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(key);
}

static void keys() {
    enum Key : uint64_t { kLamp = 0x8F8AD1211E7CA63Bull };
    const Vector3 at{};
    logLine("keys");
    STREAMING::IS_MODEL_VALID(kLamp);                 // an enum of 64 bits, and a key with its top bit set
    STREAMING::IS_MODEL_VALID(0x4892BE1F9E76DE37);    // a literal is a long long
    STREAMING::IS_MODEL_VALID(static_cast<int64_t>(kLamp));
    PED::IS_PED_MODEL(PLAYER::PLAYER_PED_ID(), kBanshee);
    ENTITY::CREATE_MODEL_SWAP(at, 5.0f, kBanshee, kLamp, TRUE);
    ENTITY::CREATE_MODEL_SWAP(at, 5.0f, kBanshee, 7, TRUE);  // one key and one hash
    ENTITY::REMOVE_MODEL_SWAP(at, 5.0f, Hash{7}, kLamp, FALSE);
    logLine("hashes in 64 bits");
    STREAMING::IS_MODEL_VALID(uint64_t{0x9E76DE37});
    STREAMING::IS_MODEL_VALID(static_cast<int64_t>(static_cast<int>(0x9E76DE37)));  // made negative on the way
}
#endif

static void hashes() {
    enum Plain { kPlain = 5 };
    struct Name {
        operator Hash() const { return 0x9E76DE37; }
    };
    const Vector3 at{};
    const DWORD dword = 0x9E76DE37;
    int negative = static_cast<int>(0x9E76DE37);
    BOOL (*valid)(Hash) = STREAMING::IS_MODEL_VALID;
    logLine("hashes");
    STREAMING::IS_MODEL_VALID(Hash{0x9E76DE37});
    STREAMING::IS_MODEL_VALID(dword);
    STREAMING::IS_MODEL_VALID(negative);
    STREAMING::IS_MODEL_VALID(0x9E76DE37);
    STREAMING::IS_MODEL_VALID(5);
    STREAMING::IS_MODEL_VALID(kPlain);
    STREAMING::IS_MODEL_VALID(Name{});
    STREAMING::IS_MODEL_VALID({dword});
    STREAMING::IS_MODEL_VALID(ENTITY::GET_ENTITY_MODEL(PLAYER::PLAYER_PED_ID()));
    valid(dword);
    PED::IS_PED_MODEL(PLAYER::PLAYER_PED_ID(), dword);
    ENTITY::CREATE_MODEL_SWAP(at, 5.0f, dword, negative, TRUE);
    logLine("end");
}

static void script() {
    while (!ENTITY::DOES_ENTITY_EXIST(PLAYER::PLAYER_PED_ID())) scriptWait(1000);
#ifndef NO_KEYS
    askGame();
#endif
    if (!getenv("MODELKEYS_ALL")) return;  // set by modelkeys.py: these change the world
#ifndef NO_KEYS
    keys();
#endif
    hashes();
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) scriptRegister(module, script);
    if (reason == DLL_PROCESS_DETACH) scriptUnregister(module);
    return TRUE;
}
