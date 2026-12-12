# Changing the player model

Status (2026-12-12): **ViceMenu 0.9.0 has Player → Change model, built on `CHANGE_PLAYER_PED`**
(`_0x0AB768C90340657C`). `SET_PLAYER_MODEL`, the native first picked for it, does nothing in this build. It was run
in game on 2026-12-12 under VIctory and larp (see "In game"). Addresses are RVAs in the Xbox Series build 1.0.2.1
(`game_scarlett_master.exe`, PE timestamp `1794606036`), image-relative.

## What the player sees

- **Player → Change model** lists the Peds shelf's groups, the same groups as Spawn → Peds. Picking a model makes the
  player that model. **Back to my own character** goes back. It can take a hotkey; the models can't, and they have no
  favourites (the Spawn items have those).
- The page's first line says "Save first: missions expect your own character".
- On foot only. In a vehicle both items say "Get out of the vehicle first".
- The player's own character is **parked** where they changed: hidden, not solid, frozen, unhurt. Changing again deletes
  the previous model's ped, so only the own character and the current model exist.

## Why not SET_PLAYER_MODEL

`data/natives-1794606036.json` has one native named for this:

| Native | Hash | Handler | Cells | Confidence |
|---|---|---|---|---|
| `PLAYER::SET_PLAYER_MODEL` | `0x895CEAF912BFC7FF` | `0x44FCDC0` | 3: int, uint, bool | corroborated (named from the code layout; not behaviour-checked) |

`sdk/inc/natives.h` declares it as `SET_PLAYER_MODEL(int, Hash, BOOL)`. No other native names a player or ped model
change (searched: `*PLAYER_MODEL*`, `*PED_MODEL*`, `CHANGE_PLAYER*`, `*SWAP*`, `CLONE_PED*`). `CHANGE_PLAYER_PED`
(below) is unnamed there, only `_0x0AB768C90340657C`, so that search missed it.

The handler takes the script lock, calls `0x451BDA0` and unlocks:

```
044FCDDE  mov rax, [rsi]          ; the argument cells
044FCDE1  cmp dword [rax+10h], 0  ; cell 2 != 0 -> r8b (the bool)
044FCDE5  mov rdx, [rax+8]        ; cell 1: all 64 bits -> the model
044FCDE9  mov cl, [rax]           ; cell 0: one byte -> the player
044FCDEF  call 451BDA0
```

- Cell 1 is read as a full 64-bit value. Model keys in GTA VI are 64-bit (`docs/SPAWNING.md` §2.3), so the header's
  32-bit `Hash` type is wrong here, as it is for `GET_ENTITY_MODEL`.
- `0x451BDA0` does not change anything itself. It **queues a request**: it pushes a 24-byte record `{u8 player, u32
  0x1FFFF, u64 model, u8 flag}` into a 16-slot ring at `0x6D31698`. The write index is at `0x6D31818` and the count at
  `0x6D31820`. When the count is over 15 the request is dropped without a word.
- A second push, `0x451D160`, writes the same ring with the second field taken from a ped's pool handle. Nothing calls
  it: there is no rel32 call or jump to it and no pointer to it.

**Nothing reads the ring.** A scan of every rip-relative operand in `.text` (with 0, 1 or 4 immediate bytes after it)
finds only those two functions touching `0x6D31698`–`0x6D31827`. No absolute 8-byte pointer into it is anywhere in the
file. The globals just below it (`0x6D31610` … `0x6D31678`) are separate small objects, not a base the ring is reached
from.

**No script uses it.** Across all 745 script programs (1,309,395 native call sites) `SET_PLAYER_MODEL` is called once,
inside the wrapper `f_29129` of library program `0x48391b87`, and nothing calls that wrapper.

So `SET_PLAYER_MODEL` does nothing in 1.0.2.1: it queues a request no code reads.

## CHANGE_PLAYER_PED

The game changes who the player is by moving the player into another ped, as its own lead switch does.

| Native | Hash | Handler | Params | NativeDB |
|---|---|---|---|---|
| `CHANGE_PLAYER_PED` | `0x0AB768C90340657C` | `0x44FCEA0` | int, entity, bool, bool, bool; returns bool | unnamed (`_UNNAMED::_0x0AB768C90340657C`) |

- `0x44FCEA0` calls `0x451BC50`. That finds the player's info from the index byte and the ped from its 16-byte handle,
  then a manager from `0x5506990`, and calls `0x284A940`.
- `0x284A940` swaps the global player ped (read from a global) for the given ped and returns success. Its last flag
  decides whether the old ped gets extra handling.
- Scripts call it 9 times in 5 programs. Function `f_f56` of program `0x96db713f` is a lead switch: it reads the current
  lead's character hash, picks the other lead's ped with `VI_GET_SCRIPT_ENTITY_BY_NAME`, calls
  `CHANGE_PLAYER_PED(GET_PLAYER_INDEX(), ped, FALSE, TRUE, FALSE)`, then uses `PLAYER_PED_ID()` at once.

## How ViceMenu uses it

`menu/menu.cpp`, `changeModel`, `backToOwn`, `switchTo`, `park`:

1. **Change:** park the current ped, spawn a ped of the model where the player stands (`spawnPed`), and switch to it
   with the game's own arguments, `(GET_PLAYER_INDEX(), ped, FALSE, TRUE, FALSE)`. `switchTo` waits up to 10 frames for
   `PLAYER_PED_ID()` to be that ped.
2. The first change keeps the own character, parked. A later change deletes the last model's ped.
3. **Back:** move the own character to the player and turn them the same way, park the model's ped, unpark the own
   character, switch to it, and delete the model's ped.

If the game refuses the model, the player is unparked and told ("ViceHook.log says why"). If the switch fails, the new
ped is deleted, the player is unparked, and ViceHook.log gets "CHANGE_PLAYER_PED returned … and the player ped did not
change". If the own character no longer exists, Back says "Your own character is gone: load a save".

ViceMenu's self-test has two checks for it: it gets the player out of a vehicle, changes to
`a_f_m_aa_corporate_formal_mixed_high_00`, then goes back and checks the model's ped is gone.

## In game

Run on 2026-12-12 (ViceHook 0.9.0) under VIctory and larp, screen locked, on test saves. Logs and pictures:
`H:\GTA6\save-backups\tests-20261212\vh090-final`.

- The switch is immediate: `PLAYER_PED_ID()` is the new ped as soon as `CHANGE_PLAYER_PED` returns. Under VIctory the
  own character was `player_story000_00` (`0x6B13B6B43F959856`), under larp the other lead (`0xFBF1DAE41545B75D`):
  both went to `a_f_m_aa_corporate_formal_mixed_high_00` (`0x05FE32FB3876D61D`) and back, the own character parked
  meanwhile and the model's ped deleted after.
- Dying as the model: "Wasted", a fade, then a respawn by the water still as the model. The player ped is the same
  handle, dead for about 8 s and alive again by 10 s. The parked own character stays where it was. Back to my own
  character then works as usual.
- Not tried: a mission start, a cutscene, or a save while changed. The page still says to save first.

## The ped list

The spawn list's peds come from vicerpf's name list (`tools/spawnlist.py`, `PED_GROUPS`). They include the two leads,
`player_story000_00` (`0x6B13B6B43F959856`) and `player_story000_01` (`0xFBF1DAE41545B75D`)
(`menu/spawnlist.h:15303-15304`, group "Leads"), and 1,030 other peds in six groups (ambient, service, gangs, story
characters).

## How it was found

Offline, from the exe and the decompiled script programs, with throwaway tools in the research scratch folder (not in
this repo). The first version of this page (2026-12-11) picked `SET_PLAYER_MODEL` and left open what reads its queue;
the scans above answered that.

## Open questions

1. What `CHANGE_PLAYER_PED`'s first two bools mean.
2. What happens on a mission start, a cutscene, or a save while changed, and whether such a save still loads. The page
   warns to save first. (Death is answered under "In game".)
3. Whether the parked character survives the player going far away from it.
