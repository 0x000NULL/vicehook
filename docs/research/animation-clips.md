# Play an animation clip from C++

To play one clip on the player, request its dictionary, wait for it to load and pass a pointer to a settings
block to `TASK::PLAY_ENTITY_SCRIPTED_ANIM` (`0xB818030E885E113A`). The dictionary and clip each have a 32-bit
joaat hash. A loaded dictionary can still be missing the clip you want.

For Lua, use [`vh.anim.play`](../lua-api.md#animations). It builds the block for you.

## Try a stock clip

Replace the contents of [plugin.cpp](../../template/src/plugin.cpp) with the code below and
[build the plugin](../../template/README.md#build). Put `MyPlugin.asi` next to `ViceHook.dll` in the mods folder.
In story mode, get out of any vehicle and press **F7** in free roam. The plugin clears the player's
current tasks and plays `from_back_01` once. The key handler only sets a flag so that the waits run on the script fiber.

```cpp
#include "natives.h"
#include <cstddef>

struct alignas(16) ClipParams {
    uint64_t header;
    Hash dict, clip;
    float field10, field14, rate, field1C, field20, weight;
    int32_t duration;
    uint8_t unused[0x38 - 0x2C];
    uint64_t flags[3];
    float field50;
    uint8_t tail[0x90 - 0x54];
};
static_assert(sizeof(ClipParams) == 0x90 && offsetof(ClipParams, duration) == 0x28);

static void playOnce() {
    ClipParams p{};
    p.dict = 0x6F871F9A;  // gameplay@ai_getup@player@enter@to_skydive
    p.clip = 0x1364361A;  // from_back_01
    p.field14 = p.rate = 1.0f;
    p.field20 = p.weight = 0.125f;
    p.flags[1] = 1;
    p.flags[2] = 0x8000;
    p.field50 = -1.0f;
    p.duration = -1;

    const int dict = static_cast<int>(p.dict);
    STREAMING::REQUEST_ANIM_DICT(dict);
    for (int i = 0; i < 30 && !STREAMING::HAS_ANIM_DICT_LOADED(dict); ++i) WAIT(100);
    if (STREAMING::HAS_ANIM_DICT_LOADED(dict)) {
        const Ped ped = PLAYER::PLAYER_PED_ID();
        if (ped.valid() && PED::IS_PED_ON_FOOT(ped)) {
            TASK::CLEAR_PED_TASKS(ped, TRUE, FALSE);
            TASK::PLAY_ENTITY_SCRIPTED_ANIM(ped, reinterpret_cast<Any>(&p));
            for (int i = 0; i < 30; ++i) {
                WAIT(0);
                if (PLAYER::PLAYER_PED_ID() != ped) break;
                if (ENTITY::IS_ENTITY_PLAYING_ANIM(ped, dict, static_cast<int>(p.clip), 3)) break;
            }
        }
    }
    STREAMING::REMOVE_ANIM_DICT(dict);
}

static bool requested;
static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL held, BOOL up) {
    if (key == VK_F7 && !held && !up) requested = true;
}

static void scriptMain() {
    for (;;) {
        if (requested) {
            requested = false;
            playOnce();
        }
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        keyboardHandlerRegister(onKey);
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
```

The plugin waits in 100 ms steps for the dictionary to load. After at most 30 waits it either gives up or
gets the current player and checks that they're on foot. After calling the native, it keeps the dictionary
until the game reports playback, the player changes or 30 frames pass.

To check the call without the game, run this from the template folder after a Release build with Visual Studio
([vhsim](../../template/SDK/sim/README.md)).

```bat
build\vhsim\vhsim.exe build\Release\MyPlugin.asi --result PLAYER_PED_ID=7,9 --result IS_PED_ON_FOOT=1 ^
  --result HAS_ANIM_DICT_LOADED=1 --result IS_ENTITY_PLAYING_ANIM=1 --key F7 --ticks 2 ^
  --expect "native TASK::PLAY_ENTITY_SCRIPTED_ANIM(7, 9," --expect "native STREAMING::REMOVE_ANIM_DICT(1871126426)"
```

`7,9` supplies the two cells of the player reference. The simulator checks that the plugin asked the
game to play the clip. `PLAY_ENTITY_SCRIPTED_ANIM` returns `void`, so the example checks
`IS_ENTITY_PLAYING_ANIM` on subsequent frames to find out when playback starts.

## What played on Xbox Series 1.0.2.1

The example uses the settings from [ViceMenu's `playClip`](../../menu/pages/animations.cpp) with looping off.
A test plugin called `playOnce()` on VODKA 0.8.1 with ViceHook 0.3.2. `IS_ENTITY_PLAYING_ANIM` was false at
first, true for 66 samples and then false again. `GET_ENTITY_ANIM_CURRENT_TIME` advanced from 0.013 to
0.967 during playback.

NicolaiVdS also reported a [smaller set of values](https://github.com/0x000NULL/vicerpf/issues/3#issuecomment-7766009912)
that played the same clip on the player. In the VODKA test the dictionary loaded with those values but the
game never reported playback. Several fields differ, so that comparison can't tell us which one mattered.

Both columns start with a zeroed `0x90`-byte block. Count offsets from the pointer passed to the native,
including the eight-byte header. The names of the float fields are tentative.

| Offset | Type | Example above | Minimal set reported in ViceRPF #3 |
|---|---|---|---|
| `+0x08` | `uint32_t` | `0x6F871F9A` (dictionary) | `0x6F871F9A` |
| `+0x0C` | `uint32_t` | `0x1364361A` (clip) | `0x1364361A` |
| `+0x10` | `float` | `0.0` | `4.0` |
| `+0x14` | `float` | `1.0` | `4.0` |
| `+0x18` | `float` | `1.0` | `1.0` |
| `+0x20` | `float` | `0.125` | `0.0` |
| `+0x24` | `float` | `0.125` | `1.0` |
| `+0x28` | `int32_t` | `-1` (clip length) | `-1` |
| `+0x40` | `uint64_t` | `1` | `0` |
| `+0x48` | `uint64_t` | `0x8000` | `0` |
| `+0x50` | `float` | `-1.0` | `0.0` |

NicolaiVdS varied `+0x28` in game. With `0` the clip never started. With `3000` it was playing after one second
and had stopped by five seconds, consistent with a duration in milliseconds. The
[constructor analysis](https://github.com/0x000NULL/vicerpf/issues/3#issuecomment-7717700270) suggested
a duration or mode at `+0x1C` and found no read at `+0x28` there. The example leaves `+0x1C` zero. Its role
and where the game reads `+0x28` are still open.

In the [replacement test](https://github.com/0x000NULL/vicerpf/issues/3#issuecomment-7767004722), an unchanged
clip from an edited dictionary played on both the player and a spawned ped with the same loading calls.
No extra registration was needed. A missing clip left the ped in the bind pose and
`IS_ENTITY_PLAYING_ANIM` returned false. If that happens, check the exact clip name in the loaded dictionary
and, for a replacement, that the dictionary hash still matches the slot it replaced.
