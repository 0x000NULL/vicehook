// The line a ped is saying (pedSpeech, docs/PLUGINS.md): read only, through the calls the game's own ambient speech native makes.
//
// The native 0x56C92433B5671DD7 gives only the hash of a line's context. Its code (P_SPEECH_NATIVE, build 1.0.2.1 game+0x4C07E40) goes from the ped's
// entity id (+0x9C) to its speech entity and from there to the speech sound, and both calls are read from it. The second takes a flag: 1 also gives a
// line that is still being prepared, so this passes 0. The sound has the wave object at +0x1C8, and one more function gives how long the line is and how
// much of it was heard, in ms (P_SPEECH_TIMES, game+0x36A3B0: true while it plays). In the wave: the play handle at +0x1C8, whose low half is the number
// the game compares sounds by, the voice's hash at +0xA30, the recording's hash at +0xA38 and the context's hash without its last step at +0xA3C.
//
// The game's functions take their own locks, so nothing here holds one. The sound can end between two reads: the wave and its handle are read before and
// after, and the answer is thrown away when they changed. Our own reads go through memRead, so a wave that is freed under them only means the line has
// changed. A fault in one of the game's calls turns pedSpeech off until the game is started again, as the game's lock may be left taken.
#define VICEHOOK_BUILDING
#include "../sdk/inc/main.h"
#include "core.h"

#include <windows.h>
#include <cstring>

namespace {
constexpr uint32_t kIdOff = 0x9C, kWaveOff = 0x1C8, kHandleOff = 0x1C8, kVoiceOff = 0xA30, kRecordingOff = 0xA38, kLineOff = 0xA3C;
constexpr uint32_t kTypeMask = 0x3E0000, kPedType = 0x60000;  // the kind of entity in its id, as the game's own ped getters check it
constexpr uint32_t kCallEntity = 18, kCallSound = 33;         // the two calls in the native's code

bool g_off = false;  // one of the game's calls faulted

template <class T>
bool get(const uint8_t* p, uint32_t off, T* v) {
    return memRead(p + off, v, sizeof(*v)) != FALSE;
}
// Where the call at P goes, when it is a call to code that starts with HEAD.
template <size_t N>
void* callTo(const uint8_t* p, const uint8_t (&head)[N]) {
    __try {
        if (*p != 0xE8) return nullptr;
        int32_t rel;
        memcpy(&rel, p + 1, sizeof(rel));
        const uint8_t* to = p + 5 + rel;
        return memcmp(to, head, N) ? nullptr : const_cast<uint8_t*>(to);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
int once(const uint8_t* ped, const SpeechCalls& c, VhPedSpeech* out) {  // 2: the line changed meanwhile
    __try {
        uint32_t id = 0, line = 0, recording = 0, voice = 0;
        if (!get(ped, kIdOff, &id) || (id & kTypeMask) != kPedType) return -1;
        void* speech = c.entity(id);
        const uint8_t* sound = speech ? c.sound(speech, 0) : nullptr;
        if (!sound) return 0;
        const uint8_t *wave = nullptr, *waveNow = nullptr;
        uint64_t handle = 0, handleNow = 0;
        if (!get(sound, kWaveOff, &wave)) return 2;
        if (!wave) return 0;
        if (!get(wave, kHandleOff, &handle)) return 2;
        int length = 0, position = -1;
        if (!c.times(sound, &length, &position) || position < 0 || length <= 0) return 0;
        if (!get(wave, kLineOff, &line) || !get(wave, kRecordingOff, &recording) || !get(wave, kVoiceOff, &voice)) return 2;
        if (!get(sound, kWaveOff, &waveNow) || waveNow != wave || !get(wave, kHandleOff, &handleNow) || handleNow != handle) return 2;
        line *= 9, line ^= line >> 11, line *= 0x8001;
        *out = {line, recording, voice, static_cast<uint32_t>(handle), position, length};
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -2;
    }
}
uint8_t* objectOf(Ped ped) {
    __try {
        return reinterpret_cast<uint8_t* (*)(const Entity*)>(pattern(P_ENTITY_REF).at)(&ped);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
}  // namespace

bool speechCalls(SpeechCalls* c) {
    static const uint8_t kEntityHead[] = {0x48, 0x83, 0xEC, 0x28, 0xE8};
    static const uint8_t kSoundHead[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28};
    const uint8_t* native = pattern(P_SPEECH_NATIVE).at;
    if (!native || !pattern(P_SPEECH_TIMES).at) return false;
    c->entity = reinterpret_cast<decltype(c->entity)>(callTo(native + kCallEntity, kEntityHead));
    c->sound = reinterpret_cast<decltype(c->sound)>(callTo(native + kCallSound, kSoundHead));
    c->times = reinterpret_cast<decltype(c->times)>(pattern(P_SPEECH_TIMES).at);
    return c->entity && c->sound;
}
bool speechOff() { return g_off; }
int speechRead(const uint8_t* ped, const SpeechCalls& c, VhPedSpeech* out) {
    int r = 2;
    for (int i = 0; i < 3 && r == 2; i++) r = once(ped, c, out);
    return r == 2 ? 0 : r;
}

VH_API int pedSpeech(Ped ped, VhPedSpeech* out) {
    static int said = 0;
    auto no = [](const char* why) { return said++ < 3 ? vhLog("pedSpeech: %s", why) : void(), -1; };
    if (out) *out = {};
    if (!out || g_off) return -1;
    if (!onScriptThread()) return no("refused off the script thread");
    if (std::string need = patternNeed({P_ENTITY_REF, P_SPEECH_NATIVE, P_SPEECH_TIMES}); !need.empty()) return no(need.c_str());
    SpeechCalls c{};
    if (!speechCalls(&c)) return no("the game's speech code isn't as ViceHook knows it");
    const uint8_t* obj = objectOf(ped);
    if (!obj) return -1;
    const int r = speechRead(obj, c, out);
    if (r != -2) return r;
    g_off = true;
    vhLog("pedSpeech: one of the game's calls faulted. It is off until the game is started again");
    return -1;
}
