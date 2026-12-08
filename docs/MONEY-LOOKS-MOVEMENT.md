# Money, vehicle looks, run speed and jumping: research notes

Status (2026-12-07): **notes only, no code.** README lists these as "Not possible yet": money and
vehicle colours. Fast run and super jump do work in ViceHook. These are findings from
[VI Menu](https://github.com/Geckomacabre/VIMenu), which runs on the [larp](https://github.com/larpcity/larp)
emulator. They're offered here in case they save you some digging.

**Nothing here was tried under VIctory or ViceHook.** "In game" below always means larp. The rest
comes from the decompiled scripts and from reading the handlers. The game build looks the same as yours:
our handler addresses for `VI_CREATE_PED_ASYNC` (`0x4BC8CF0`) and `VI_CREATE_OBJECT_ASYNC`
(`0x4C129C0`) match [SPAWNING.md](SPAWNING.md). So the RVAs below should hold for `1794606036`, but
please check them yourself.

## 1. Money

Story money is not a native value. It is an **inventory item**, `currency_cash`
(joaat `0x7C407083`). It sits in cash containers: pocket `0x7B78A969` and bank `0x33D93B8C`.
`SET_PED_MONEY` / `GET_PED_MONEY` deal with the cash a ped drops, not the player's balance.

### Reading the balance: works (in game, larp)

```
inv  = _INVENTORY_GET_INVENTORY_ID_FROM_PED(player_ped)                         // returned 0xC0000003
cash = _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, 0x7C407083, 1)      // int64; read $9, as the HUD showed
```

Both are plain natives (no task), and a plugin can call them directly. Our model was
`0x104917EF7263458D.ysc.cs` around line 12460, which reads a literal item key the same way.

### Giving cash: not solved

- **`VI_GIVE_ITEM_TO_PED_ASYNC` (`0xF6B90B9A3B4F8493`) doesn't work for cash.** We sent `0x7C407083` with
  quantity 250000. The scripts' 48-byte give request has the item key at `+0x10`, the quantity at `+0x18`,
  the ammo at `+0x1C` (-1) and the reason at `+0x24` (`0xE4DF46D5`, "default"); see `shared.ysc.cs`
  func_078366. It was called from a script context (larp's give wrapper, the same path VI Menu uses for
  weapons). The task completed, but the balance read back unchanged ($9 → $9). It failed the same way
  for 5000 and 50000. Either cash doesn't go through this give, or the request needs fields we haven't
  found.
- **The story cheat (`playercash`, +$250,000)** adds the money with a script transaction on the live cheat
  object: `0xCB466D0841607AEC.ysc.cs` func_040FF1, around line 138553. We found no native for that step.
  Triggering the cheat from the plugin didn't change the balance in our test, and we didn't establish
  why.

If ViceHook finds the call that the shops, ATMs or mission payouts use to add cash, that would answer it.

## 2. Vehicle colours and looks

This build has no colour, livery, mod, extra, tint, plate or tyre-smoke setter in the vehicle natives.
Every look is a **recipe**:

| Native | Use | Script example |
|---|---|---|
| `0xF8D9720AB9633C40(vehicle, recipe_hash)` | add a recipe | `0xA59181FFDB0364A6.ysc.cs:72000` |
| `0xBAF45734DD937C4E(vehicle, recipe_hash)` | remove a recipe | `0x6F5A59B0B9E4FBBE.ysc.cs:33140` |
| `0x2A3EF9B7C56C783A(vehicle, recipe_hash)` → bool | "is it available" (?) | `shared.ysc.cs:2262475` |
| `0x49332DB0E89E355E` → bool | recipe bit set (?) | `shared.ysc.cs:5225620` |

- **Don't gate the add on `0x2A3EF9B7C56C783A`.** The scripts call the add directly: back to back, with no
  availability check, no wait and no apply step afterwards. There are 109 add sites in 26 scripts. In
  game, `0x2A3EF9B7C56C783A` answered false, so a menu that asked first never added anything.
- **Whether a direct add from a plugin shows on the car is not confirmed yet.** That is our next in-game
  test.
- **Neon:** `0x2D3301DFFC5A2B99(vehicle, bool)` is named `SUPPRESS_NEONS_ON_VEHICLE` in some lists (an
  inferred name). The scripts mostly call it next to the alarm natives
  (`0x6823303D69F9EE39.ysc.cs:241131`, `0x03A7BC8409368B54.ysc.cs:137917`), so it may not be about neons at
  all. Low confidence. The neon colour itself looks like a recipe in a "Neon" group.

## 3. Run speed (`SET_PED_MOVE_RATE_OVERRIDE`)

This is from reading the handler, not from a measurement. The path behind `SET_PED_MOVE_RATE_OVERRIDE`
(`0x4BE35C0`) seems to accept a rate only within **[0, 1.15]** (the float at `0x616264C`) and to drop any
other value. The game's one script call passes `0x3F933333` = 1.15.

Our earlier rate of 1.49 never applied under larp, so VI Menu now uses a sprint velocity push instead. README says
x1.25-x3 was tried in game under ViceHook. If those rates really change the speed there, either our
reading is wrong or the emulators differ. Either answer would be good to know.

## 4. Jumping (`IS_PED_JUMPING`)

Under larp, `IS_PED_JUMPING` **never read true** in our 2026-12-07 test, even while the player jumped. ViceHook's super jump uses it and works under VIctory. This may
be an emulator difference (worth knowing if ViceHook ever runs elsewhere). VI Menu falls back to
watching the jump button plus `IS_ENTITY_IN_AIR`. It then pushes `SET_ENTITY_VELOCITY` every tick for
about 300 ms, because one or two kicks were overwritten by the jump's own movement.
