# Changing the player model: research notes

Status (2026-12-11): **a native is identified but not confirmed.** It has not been called in game yet, so ViceMenu 0.8.0
has no "Change model" page. This page records what was read offline and what is still unknown. Addresses are RVAs in the
Xbox Series build 1.0.2.1 (`game_scarlett_master.exe`, PE timestamp `1794606036`).

## The native

`data/natives-1794606036.json` (ViceHook's native table, from NATIVES) has one native for this:

| Native | Hash | Handler | Cells | Confidence |
|---|---|---|---|---|
| `PLAYER::SET_PLAYER_MODEL` | `0x895CEAF912BFC7FF` | `0x44FCDC0` | 3: int, uint, bool | corroborated (named from the code layout; not behaviour-checked) |

`sdk/inc/natives.h:4932` declares it as `SET_PLAYER_MODEL(int, Hash, BOOL)`. No other native names a player or ped model
change (searched: `*PLAYER_MODEL*`, `*PED_MODEL*`, `CHANGE_PLAYER*`, `*SWAP*`, `CLONE_PED*`).

## What the handler does (read for this page)

```
044FCDDE  mov rax, [rsi]          ; the argument cells
044FCDE1  cmp dword [rax+10h], 0  ; cell 2 != 0 -> r8b (the bool)
044FCDE5  mov rdx, [rax+8]        ; cell 1: all 64 bits -> the model
044FCDE9  mov cl, [rax]           ; cell 0: one byte -> the player
044FCDEF  call 451BDA0
```

- **Cell 1 is read as a full 64-bit value.** Model keys in GTA VI are 64-bit (`docs/SPAWNING.md` §2.3), so the natives
  header's 32-bit `Hash` type is wrong here, as it is for `GET_ENTITY_MODEL`. A caller must pass the whole key, as the
  spawn list holds it (for example `player_story000_00` = `0x6B13B6B43F959856`).
- **Cell 0 is one byte**: a player index. `GET_PLAYER_INDEX` (`0x26A8372BB81C7A4F`) is the likely source. `PLAYER_ID`
  is not in the table.
- `0x451BDA0` does not change anything itself. It **queues a request**: it writes `{u8 player, u32 0x1FFFF, u64 model,
  u8 flag}` (24 bytes) into a 16-slot ring at `0x6D31698`. The write index is at `0x6D31818` and the count at
  `0x6D31820`. If the ring is full (count > 15), the request is dropped without a word.
- A second writer, `0x451D160`, queues the same record with a ped's pool handle in place of `0x1FFFF`. No direct call to
  it was found, so it is probably reached through a table.

## The ped list

The spawn list's peds come from vicerpf's name list (`tools/spawnlist.py`, `PED_GROUPS`). They include the two leads,
`player_story000_00` and `player_story000_01` (`menu/spawnlist.h:15303-15304`, group "Leads"), and 1,030 other peds
(ambient, service, gangs, story characters). A "Change model" page would offer these with `SET_PLAYER_MODEL(index, key,
flag)`.

## What is still unknown

1. **What reads the queue.** No instruction references the ring except the two writers (searched `0x6D31400..0x6D31830`
   for rip-relative references). The reader may use a base pointer from elsewhere. So it is not known when the request is
   carried out, whether the model must be loaded first (`REQUEST_MODEL` / `HAS_MODEL_LOADED` take a 32-bit `Hash` in the
   header and are not checked either), or what happens to a model that is not a ped.
2. **The flag (cell 2).** It is stored but its meaning is not read. In GTA V the third argument is "reset outfit".
3. **The player index.** Whether `GET_PLAYER_INDEX()` gives the index this native wants, and whether the other lead (the
   secondary player ped) has an index of its own.
4. **Side effects.** Whether a changed model survives a cutscene, a mission start, a character switch or a save, and
   whether a save made in another model still loads. This is the main risk to a story save.
5. **Whether it works at all** from a plugin script, as the spawn natives did not until their task types were found.

## How to confirm it

On a copy of a save, in ViceHook's console (`` ` ``):

1. `GET_PLAYER_INDEX`: note the index (0 expected).
2. `SET_PLAYER_MODEL 0 0x6B13B6B43F959856 true` (`player_story000_00`, the model the player already has: nothing should
   change and nothing should break). Then `GET_ENTITY_MODEL me`.
3. `SET_PLAYER_MODEL 0 0xFBF1DAE41545B75D true` (the other lead), then `GET_ENTITY_MODEL me` again a second later. If it
   shows `0xFBF1DAE41545B75D`, the native is confirmed for leads.
4. Then one ambient ped's key from the Spawn → Peds list, and a cutscene and a save/load after it.

If step 3 works, the "Change model" page is the Peds shelf with `SET_PLAYER_MODEL` in place of `spawnPed`, and an item
to go back to the lead's own model.
