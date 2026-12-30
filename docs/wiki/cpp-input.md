# Keys, pad and mouse in a C++ plugin

How a plugin reads the keyboard, a pad and the mouse, keeps input from the game, and gets along with other mods that want the same keys.

Press K with this plugin and a box opens. It shows your keys, your left stick and your mouse, and the game doesn't get any of it. K closes it again.

```cpp
#include <stdio.h>

#include <atomic>

#include "natives.h"

static HMODULE g_module;
static std::atomic<bool> g_toggle{false};
static std::atomic<unsigned> g_last{0};

// Every key press and release comes here. Note it and return: no natives, no waiting.
static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (isUp || wasDown) return;  // only presses, not releases
    if (key == 'K') g_toggle = true;
    else g_last = key;
}

static void scriptMain() {
    const int keys[] = {'K'};
    inputClaim(g_module, nullptr, keys, 1, "Open the input box");
    int owner = 0;
    for (;;) {
        if (g_toggle.exchange(false)) {
            if (owner) inputOwnerPop(owner), owner = 0;
            else owner = inputOwnerPush(g_module, "Input box", VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV | VH_BLOCK_MOUSE);
        }
        if (owner) {
            VhPad pad = {};
            VhMouse mouse = {};
            mouse.size = sizeof(mouse);
            getPadState(&pad);
            getMouseState(&mouse);
            char line[160];
            snprintf(line, sizeof(line), "Key %u   Stick %d, %d   Mouse %.2f, %.2f %s", g_last.load(), pad.thumbLX, pad.thumbLY,
                     mouse.x, mouse.y, mouse.buttons & 1 ? "click" : "");
            drawRect(0.25f, 0.40f, 0.50f, 0.10f, 0x101418E0);
            drawText(line, 0.50f, 0.435f, 0.024f, 0xFFFFFFFF, 1);
        }
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
```

## Keyboard

| Export | |
|---|---|
| `keyboardHandlerRegister(handler)` | Calls `handler` for each key press and release, on the script thread. Any thread, `DllMain` included. |
| `keyboardHandlerUnregister(handler)` | Stops that. Call it when your DLL unloads. Any thread. |
| `keyIsDown(vk)` | TRUE while that key is held. Takes a key code from 1 to 254, also a mouse button (`VK_LBUTTON`) or a pad button (`VK_GAMEPAD_A`). Any thread. Since 0.32.0. |
| `keyToText(vk, out, cap)` | The text a key types with the Shift, Ctrl and Alt held right now, in the player's keyboard layout. For a text box of your own. 0 for a key that types nothing. Any thread. Since 0.10.0. Since 0.31.0 it uses the layout of the game's window, before that the one of the thread that calls it. |

- The handler gets keys only while the game is in front, and none while ViceHook's console is open.
- You get one call when a key goes down and one when it comes up. A held key doesn't repeat. `isUp` and `wasDown` are both TRUE for the release.
- When the console opens, a key that's held gets its release. One that's still held when the console closes gets no new press. Since 0.32.0.
- If your handler crashes, ViceHook stops calling it and names your plugin in `ViceHook.log`.
- Pad buttons come to the same handler, as `VK_GAMEPAD_A` and the rest from `winuser.h`: A, B, X, Y, the shoulders, the triggers, the d-pad, the two stick buttons, Menu and View. Those also come while another program is in front, as long as the game is in plain view.
- `GetAsyncKeyState` works too, but it also sees keys meant for another window. While a key is kept from the game, it says that key is up, also to your plugin.

### Is a key held

`keyIsDown` says if a key is held now, so you don't need a handler for that. Since 0.32.0. This shows a line while Shift and W are both held:

```cpp part
if (keyIsDown(VK_SHIFT) && keyIsDown('W')) drawText("Sprinting", 0.02f, 0.95f, 0.025f, 0xFFFFFFFF, 0);
```

- It still reads a key or pad button that you keep from the game with `blockGameKey` or `holdGamePad`.
- It's FALSE while another program is in front, while ViceHook's console is open, and while another plugin has the input with `inputOwnerPush` above yours. It works while ViceMenu is open. A pad button also counts while the game is in plain view behind another program.
- It is as the last frame read it. When no frame ran for half a second, as in the pause menu, it's FALSE.
- A key that's still held when the console closes reads TRUE again at once.

A plugin that calls it like this doesn't load on an older ViceHook. To run on those too, ask for it by name:

```cpp part
const auto isDown = reinterpret_cast<BOOL (*)(int)>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "keyIsDown"));
if (isDown && isDown('W')) drawText("W is held", 0.02f, 0.95f, 0.025f, 0xFFFFFFFF, 0);
```

## Pad

| Export | |
|---|---|
| `getPadState(out)` | Fills a `VhPad`: buttons, triggers and sticks. FALSE without a pad, and from any other thread. From a script or a key handler. Since 0.6.0. |
| `getPadKind()` | The kind of pad used last, for button prompts: `VH_PAD_XBOX`, `VH_PAD_PLAYSTATION`, `VH_PAD_OTHER`, or 0 before one was seen. From a script or a key handler. Since 0.12.0. |

`VhPad` has the layout of Windows' `XINPUT_GAMEPAD`. Use the `XINPUT_GAMEPAD_*` bits from `xinput.h` for the buttons. Sticks go from -32768 to 32767, with up and right positive. Triggers go from 0 to 255.

Several pads are read as one. ViceHook also reads a DualSense, DualSense Edge or DualShock 4 itself. Then cross is A and circle is B. A launcher can read such a pad straight from Windows too, as some larp builds do. ViceHook can't keep those presses from the game.

## Mouse

| Export | |
|---|---|
| `getMouseState(out)` | Fills a `VhMouse`: where the pointer is, the buttons and the wheel. FALSE while the game isn't in front. Any thread. Since 0.12.0. |

Set `size` to `sizeof(VhMouse)` first. `x` and `y` go from 0 to 1 across the game's picture, the same as the drawing functions use. `inside` is TRUE while the pointer is over the game's window. `buttons` has bit 0 for left, 1 for right and 2 for middle. `wheel` only counts up and down, 120 a notch, so compare it with the last value you saw.

## Keep input from the game

| Export | |
|---|---|
| `blockGameInput(what)` | Keeps kinds of input from the game for this frame. Any thread. Since 0.2.0. |
| `blockGameKey(vk)` | Keeps one key from the game for this frame. Any thread. Since 0.9.0. |
| `holdGamePad(module, owner, mask)` | Keeps the pad buttons, triggers and sticks in `mask` from the game for this frame. The rest still reaches it. `owner` is the name the log shows, null for your file's name. FALSE when nothing is kept. Any thread. Since 0.31.0. |

They last one frame, so call them every frame you need them. When your plugin stops, the game gets its input back by itself. Your key handler, `getPadState` and `getMouseState` still see everything.

| For `what` | |
|---|---|
| `VH_BLOCK_KEYBOARD` | Every key. |
| `VH_BLOCK_PAD_NAV` | The d-pad, A and B. For other buttons use `holdGamePad`, since 0.31.0. Older versions can't keep them from the game. |
| `VH_BLOCK_MOUSE` | Clicks and the wheel. If the game got the press, it also gets the release. Since 0.12.0. |
| `VH_BLOCK_MOUSE_POINTER` | The same, plus mouse moves while a launcher ties the mouse to the camera. Then draw a pointer of your own at `getMouseState`'s place. Since 0.15.0. |

For `holdGamePad`, `mask` takes the `XINPUT_GAMEPAD_` buttons of `xinput.h`, and these from `main.h`: `VH_PADMASK_LT`, `VH_PADMASK_RT`, `VH_PADMASK_LEFT_STICK` and `VH_PADMASK_RIGHT_STICK`. What to know about it:

- Read the pad with `getPadState`. Your own call to `XInputGetState` gets the cut pad, as the game does.
- What several plugins keep adds up. When you stop calling, only yours goes back.
- A button that is still down when you stop reaches the game with its next press. A stick reaches it at once.
- START can't be kept. If it's in the mask with others, the others are kept and the log says so.
- An unknown bit refuses the whole call.
- For LB and RS together, keep RS while LB is down, and LB while RS is down. LB alone then still works in the game.
- It works on pads the launcher reads through XInput or SDL 3. A pad it reads another way still reaches the game.
- The player can turn it off with [`pad FREE`](console.md#pad-and-key) or [`pad_holds=0`](vicehook-ini.md#input). The call gives the same answer then.

## Share keys with other mods

Two mods often want the same key. Say which ones you use:

| Export | |
|---|---|
| `inputClaim(module, owner, keys, count, label)` | Says your plugin uses these keys: 1 to 3 key codes held together. `owner` can be null for your file's name. Returns an id, or 0 for bad keys. Any thread. Since 0.20.0. |
| `inputRelease(id)` | Takes that back. Any thread. Since 0.20.0. |
| `inputConflicts(id, out, cap)` | How many others use exactly the same keys, with who in `out`. -1 for an unknown id. Any thread. Since 0.20.0. |
| `inputClaimsText(out, cap)` | All claims as text, then the keys of ViceHook and of the launchers. Any thread. Since 0.20.0. |

A claim takes a key from nobody. It's a list, so the player can see who wants what: ViceMenu shows it under **Keys in use**. `ViceHook.log` also says so when two claims are the same. Let the player change your key, and [pick one that's free](first-plugin.md#keys-that-are-taken).

## Menus and windows

When you open a window, become the owner of the input. Then a second menu that's open doesn't react to the same key.

| Export | |
|---|---|
| `inputOwnerPush(module, name, block)` | Puts you on top. `block` is what to keep from the game meanwhile, the `VH_BLOCK_` values. Returns an id, or 0 without a name or with 64 owners already. Any thread. Since 0.21.0. |
| `inputOwnerPop(id)` | Takes you off, wherever you are in the pile. Do this when the window closes. Any thread. Since 0.21.0. |
| `inputOwnerIsTop(id)` | TRUE while you're on top. Ask it when your plugin has two windows. Any thread. Since 0.21.0. |
| `inputOwnerTop(name, cap)` | The id and name of who is on top, 0 when the game has the input. Any thread. Since 0.21.0. |

- A plugin that is in the pile but not on top gets no key presses. It reads no buttons, sticks, clicks or wheel either.
- A plugin that never pushed an owner isn't touched, so its hotkeys keep working.
- ViceHook does the blocking for you every frame. You don't need `blockGameInput` as well.
- Your owners and claims go away when your plugin is unloaded.

## ViceHook's own keys

| Export | |
|---|---|
| `gameInView()` | TRUE while the game is in front, or in plain view behind another program. Any thread. Since 0.9.1. |
| `getHookKey(which)` | The key for `VH_KEY_CONSOLE` or `VH_KEY_RELOAD`. 0 for none, -1 for an unknown `which`. Any thread. Since 0.9.1. |
| `setHookKey(which, vk)` | Changes it and saves it in `ViceHook.ini`. `vk` 0 takes the key away. FALSE for a mouse or pad button, or the other one's key. From a script or a key handler. Since 0.9.1. |
| `getHookKeyName(which, out, cap)` | What the player's keyboard prints on the key, like `` ` ``, `Insert` or `none`. Returns the length it needs. Any thread. Since 0.38.0. |
| `getHookKeyDefault(which)` | The key it has when the player picked none. 0 for none, which is the reload key while VISE runs. -1 for an unknown `which`. Any thread. Since 0.38.0. |
| `resetHookKeys()` | Both keys back to their defaults, and their lines out of `ViceHook.ini`. FALSE off the script thread. Since 0.38.0. |
| `passHookKeys(ms)` | For the next `ms` milliseconds, at most 1000, presses of the two keys go to every handler and do nothing else. 0 ends it. Any thread. Since 0.38.0. |

Presses of those two keys never reach your handler, except after `passHookKeys`. Call that each frame while your menu waits for a new key. Then you can tell the player that a key is taken, and the console doesn't open over your menu. Since 0.39.0, the reload key does reach your handler while Shift, Ctrl or Alt is held.

## Next

- [You don't need to write this yourself](already-built-in.md)
- [Menu pages](cpp-menu-pages.md): an item in ViceMenu needs no key.
- [Draw on the screen](cpp-drawing.md)
- [Settings files](cpp-events-and-storage.md#settings) for keeping the player's key.
