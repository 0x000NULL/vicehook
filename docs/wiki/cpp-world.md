# Peds, weapons, money and the world in C++

ViceHook adds functions for the things natives in GTA VI don't do well: spawning, giving weapons and items, clothes, bones, ammo and money. This page has all of them, and the camera and screen look too.

This plugin makes a friend. Press J and a ped dressed like you appears in front of you with a pistol, and you get $500.

```cpp
#include <atomic>

#include "natives.h"

static std::atomic<bool> g_go{false};

static void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key == 'J' && !wasDown && !isUp) g_go = true;
}

static void makeFriend() {
    const uint64_t kLucia = 0x6B13B6B43F959856ull;  // player_story000_00
    const uint32_t kPistol = 0x63701876;            // WEAPONSPEC_PISTOL_SERVICE_DEFAULT
    const Ped me = PLAYER::PLAYER_PED_ID();
    const Vector3 place = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me, Vector3{0.0f, 2.0f, 0.0f});

    const uint32_t outfit = outfitSave(me);
    Ped ped{};
    // FALSE with a ped means only the outfit failed, so look at the ped
    if (outfit) spawnPedOutfit(kLucia, place, 0.0f, outfit, &ped);
    else spawnPed(kLucia, place, 0.0f, &ped);
    if (outfit) outfitRelease(outfit);
    if (!ped.valid()) {
        showNotification("No ped: see ViceHook.log");
        return;
    }
    entityOwnerSet(ped, "make-a-friend");
    giveWeapon(ped, kPistol);
    moneyAdd(VH_MONEY_WALLET, 500);
    // let the ped go, so the game can remove it when you're away
    ENTITY::SET_PED_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ped));
    showNotification("A friend, and $500");
}

static void scriptMain() {
    for (;;) {
        if (g_go.exchange(false)) makeFriend();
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

In the tables, "Script only" means call it from your script. "Own script" is stricter: the function waits, so it only works in `scriptMain` or another function you gave to `scriptRegister`. A key handler or a menu callback can't call it.

Many of them take a joaat, the 32-bit hash of a name. The name is made lowercase first, so the case of its letters doesn't count. You can work one out in your code:

```cpp part
auto joaat = [](const char* name) {
    uint32_t hash = 0;
    for (; *name; name++) {
        const char c = *name >= 'A' && *name <= 'Z' ? static_cast<char>(*name + 32) : *name;
        hash += static_cast<uint8_t>(c);
        hash += hash << 10;
        hash ^= hash >> 6;
    }
    hash += hash << 3;
    hash ^= hash >> 11;
    return hash + (hash << 15);
};
const uint32_t pistol = joaat("WEAPONSPEC_PISTOL_SERVICE_DEFAULT");  // 0x63701876
```

## Spawn things

GTA VI has no plain `CREATE_PED`. Its own natives for it run over several frames and need types only the game's scripts have, so use these.

| Export | |
|---|---|
| `spawnObject(modelKey, pos, &object)` | Makes an object and waits for it, a few frames. FALSE with the reason in `ViceHook.log`. Own script. Since 0.3.0. |
| `spawnVehicle(modelKey, pos, heading, &vehicle)` | Makes a vehicle, the same way. Own script. Since 0.3.0. |
| `spawnPed(modelKey, pos, heading, &ped)` | Makes a ped and shows it (the game makes it hidden). Own script. Since 0.3.0. |
| `spawnPedOutfit(modelKey, pos, heading, outfit, &ped)` | `spawnPed`, then puts an outfit from `outfitSave` on it. If only the outfit fails it's FALSE, but `ped` is set. Own script. Since 0.14.0. |
| `scriptSpawnCount(kind, &count, &limit)` | How many peds, vehicles or objects the plugins own together, and the limit. The player's ped isn't counted. A limit of 0 means none was seen. Own script. Since 0.22.0. |
| `scriptSpawnCounts(out, cap)` | The same for every script that owns something, the game's too. Returns how many scripts, or -1 off a script. Own script. Since 0.22.0. |

**Model keys are 64-bit.** They are not the 32-bit hashes from GTA V. A key is the low 64 bits of MurmurHash3 x64_128, seed 0, of the lowercase model name. `menu/spawnlist.h` in the repo has names with their keys. In the game, `GET_ENTITY_MODEL` in the [console](console.md#call-a-native) shows the key of anything you have a handle for.

**The game stops a script at 120 peds or 98 vehicles**, measured on build 1.0.2.1. It counts what a script owns, however empty the world is. To the game all plugins are one script, so they share that count. `spawnPed` and `spawnVehicle` refuse at that count at once, with a line in the log. No limit was seen for objects at 200. To make room, delete some, or let them go with `SET_PED_AS_NO_LONGER_NEEDED` and `SET_VEHICLE_AS_NO_LONGER_NEEDED`. The game may then remove them when you're away.

How this was worked out is in the [spawning notes](../SPAWNING.md).

## Find what is in the world

| Export | |
|---|---|
| `worldGetAll(kind, out, cap)` | The peds, vehicles or objects that have a script handle now, or the pickups. Returns how many it found, which can be more than `cap`. With `cap` 0 it only counts. -1 when this game build isn't supported. Script only. Since 0.14.0. |
| `worldGetNear(kind, &pos, radius, out, cap)` | The peds, vehicles or objects within `radius` metres of `pos`, nearest first. Returns how many there are, which can be more than `cap`. 0 is none, -1 a bad argument or a game build without it. Script only. Since 0.32.0. |
| `poolCapacity(kind, &used, &max)` | How full the game's own list of peds, vehicles or objects is. FALSE for pickups. Any thread. Since 0.21.0. |

The kinds are `VH_WORLD_PEDS`, `VH_WORLD_VEHICLES`, `VH_WORLD_OBJECTS` and `VH_WORLD_PICKUPS`. Pickups are only the ones scripts made with `CREATE_PICKUP`.

**A list of traffic or map objects has gaps.** `worldGetAll` leaves out anything the game hasn't given a script handle. What a mod spawns has one, so your own things are in the list. Traffic often has none. In the worst vehicle count we logged, 117 of 209 had one. In the one object count we logged, 9 of 4,495 did. `poolCapacity` counts them all, with or without a handle.

```cpp part
static Entity cars[1024];
int count = worldGetAll(VH_WORLD_VEHICLES, cars, 1024);
if (count > 1024) count = 1024;
for (int i = 0; i < count; i++) {
    if (ENTITY::GET_ENTITY_SPEED(cars[i]) > 40.0f) showNotification("Somebody is in a hurry");
}
```

For the things near a point, use `worldGetNear`. With `cap` 1 it gives the nearest one:

```cpp part
const Vector3 me = ENTITY::GET_ENTITY_COORDS(PLAYER::PLAYER_PED_ID(), TRUE);
Entity close[16];
int found = worldGetNear(VH_WORLD_VEHICLES, &me, 30.0f, close, 16);
if (found > 0) drawText("A car is close", 0.02f, 0.95f, 0.025f, 0xFFFFFFFF, 0);
```

- The distance is in 3D, and the player is in the ped list.
- It has the same gaps as `worldGetAll`, so it can miss some traffic.
- The game can have up to 27,500 objects. Call it for objects at most once a frame, and keep the list.
- Don't use the native `GET_CLOSEST_VEHICLE` for this. It faults and finds nothing when a car near the point has no seats
  loaded, and traffic can have such cars.

### What is between two points

| Export | |
|---|---|
| `raycast(from, to, flags, ignore, options, hit)` | Casts a ray and answers at once: 1 for a hit, 0 for nothing in the way, -1 when the ray could not run. The log says why. Script only. Since 0.32.0. |
| `worldToScreen(at, x, y)` | Where a point of the world is on the screen, from 0 to 1, as the [drawing functions](cpp-drawing.md) take it. FALSE, and -1 in both, when the point is off the screen or behind the camera. Script only. Since 0.32.0. |

- `hit` is a `VhRayHit` with `pos`, `normal` and `entity`. `entity` is the vehicle, ped or object the ray hit. It's 0 for the ground, a building or anything else of the map. All of it is zeros unless the answer is 1.
- `flags` is `VH_RAY_ALL` for everything. We haven't measured what each single bit picks in this game.
- `ignore` is an entity the ray goes through, usually the player's ped. Use `Entity{}` for none.
- `options` is `VH_RAY_GLASS_STOPS` or `VH_RAY_THROUGH_GLASS`.
- A far ray can miss a building you see. The world's collision is only loaded near the player.
- The game has 10 ray results, and its own scripts share them. When all are in use you get -1.
- `getHookFeature("raycast")` is 0 when the game doesn't have the natives.
- A point behind a wall still has a place on the screen. Use `raycast` to know if it can be seen.

### Say which entities are yours

A tag tells other mods and cleanup tools who made an entity. It protects nothing. Any mod can still delete it.

| Export | |
|---|---|
| `entityOwnerSet(entity, owner)` | Tags an entity with a name of up to 64 bytes. A null or empty name takes the tag off. FALSE for no such entity, or when 4,096 are tagged already. Script only. Since 0.21.0. |
| `entityOwnerGet(entity, out, cap)` | Copies the tag and returns its whole length, or 0 for none. Script only. Since 0.21.0. |
| `entitiesOwnedBy(owner, out, cap)` | The entities with that tag, and how many. A null owner gives every tagged one. Script only. Since 0.21.0. |

Since 0.31.0, a tag stays as long as the entity exists. In game, two tags set from Lua were still there after 7 seconds, and a deleted entity's tag was gone. Lua and C++ use the same list. Tags set from C++, and tags after your plugin unloads, are not tested yet. Up to 0.30.0, ViceHook lost every tag about a second after you set it, so keep your own list there. If the tag is still there after a [hot reload](hot-reload.md), `entitiesOwnedBy` finds what you made before it.

## Weapons and items

| Export | |
|---|---|
| `giveWeapon(ped, weaponKey)` | Gives a ped one weapon and waits for it. The key is the joaat of its `WEAPONSPEC_*` name. FALSE when the ped hasn't got it afterwards. Own script. Since 0.6.0. |
| `giveItem(ped, itemKey, count)` | Gives 1 to 65,535 of an inventory item, by the joaat of its name. TRUE only when the ped got it. It only takes what the game's weapon table has. Give clothes with an award. Own script. Since 0.14.0. |
| `itemCount(ped, itemKey)` | How many of an item a ped has, or -1 when it can't tell. A clothing piece you own counts 1 or more. Script only. Since 0.19.0. |
| `takeItem(ped, itemKey, count)` | Takes 1 to 65,535 of an item out of the player's inventory and waits for it. TRUE when the game says it's done. With fewer than `count` it's FALSE and nothing is taken. It's also FALSE when the game isn't done after about 2 seconds, and then the items can still go a moment later. Read `itemCount` before you take again. A new take is FALSE until that one has ended. It doesn't take cash (use `moneyAdd`) or a weapon that isn't thrown. Tried in the game with ammo, one other item, and thrown weapons the player had one of. Own script. Since 0.40.0. |
| `wardrobeItems(ped, out, cap)` | The key of every item in the player's wardrobe, and how many. Only for the player's ped: -1 for any other. Script only. Since 0.29.2. |
| `itemAwardGrant(award)` | Grants one of the game's awards by the joaat of its name. Everything in the award goes to the player and stays in the save. Returns a transaction id, or 0 when the game refuses it. Script only. Since 0.19.0. |
| `wheelItemAdd(key)` | Puts an item of your mod in the weapon wheel and keeps it there. When the game takes it away, ViceHook gives it again after 3 seconds. Own script. Since 0.29.2. |
| `wheelItemRemove(key)` | Takes it out of the wheel. TRUE once it's gone. From a key handler or a menu callback it's FALSE, and the item goes a moment later. A plugin reload takes out every one. Script only. Since 0.29.2. |
| `wheelItemHas(key)` | Whether the wheel has it now. Script only. Since 0.29.2. |

For a thrown weapon, the count you give `giveItem` is its rounds. 5 gives the weapon with 5 rounds, and `itemCount` of the weapon says 1. To read the rounds, take the key from `GET_PED_AMMO_TYPE_FROM_WEAPON(ped, weapon)` and pass it to `itemCount`. In 0.40.0, giving more to a player who has the weapon already can answer FALSE even when the rounds arrived, so read the rounds before and after. We read this in the game's files and have not seen it in the game yet.

An item the player had before `wheelItemAdd` stays theirs. Neither function takes it away. How the wheel works is in the [weapon wheel notes](../research/weapon-wheel.md).

### Ammo

| Export | |
|---|---|
| `pedAmmo(ped, out, cap)` | Fills `VhAmmo` for each weapon: its hash, the magazine size, the rounds in the magazine and the total. Returns how many weapons, or -1 when it can't tell. Script only. Since 0.29.2. |
| `pedAmmoSet(ped, weapon, rounds, total)` | Sets the rounds in the magazine and the total. The total is up to 100,000 and includes the magazine. The rounds can't be more than the magazine holds. TRUE when both read back. FALSE when the ped has no object of that weapon. Script only. Since 0.29.2. |

These only see a weapon that has an object in the world: in the hand or on the body. A weapon the ped carries but doesn't show isn't listed. The game's HUD shows `rounds / (total - rounds)`.

### What a ped is saying

| Export | |
|---|---|
| `pedSpeech(ped, &out)` | Fills a `VhPedSpeech` with the line a ped is saying. 1 while it talks, 0 when it is silent, -1 when it can't tell. It only reads. Script only. Since 0.39.0. |

| Field | What it is |
|---|---|
| `line` | The joaat of the line's context, what `PLAY_PED_AMBIENT_SPEECH_NATIVE` takes. `GENERIC_HI` is one. |
| `recording` | The hash of the one recording of that line. It is the same each time the same recording plays. |
| `voice` | The hash of the voice. Two voices can have a recording with the same hash, so keep both. |
| `play` | A number for this one play. Another number means that a new line has started, also when it is the same recording again. |
| `position` | How much of the line was heard, in ms. It is 0 for a moment before the voice starts. |
| `length` | How long the line is, in ms. |

The game has no text for a line, only these hashes.

### Aim numbers

| Export | |
|---|---|
| `weaponStatGet(weapon, stat, &value)` | Reads one aim number of a weapon type. Script only. Since 0.29.2. |
| `weaponStatSet(weapon, stat, value)` | Sets it, from 0 to 100. It counts from the next shot. Script only. Since 0.29.2. |
| `weaponStatClear(weapon, stat)` | Gives the game's value back. Weapon 0 is every weapon, and a null stat is every stat. Script only. Since 0.29.2. |

| Stat | What it is |
|---|---|
| `accuracy_spread` | How far the bullets scatter. |
| `recoil_accuracy_max` | How wide the aim circle can get. |
| `recoil_error_time` | How the circle recovers. |
| `recoil_recovery_rate` | How the circle recovers. |

A change is for the weapon type. Everyone who holds that weapon gets it, not only the player. A plugin reload gives the game's values back.

## Money

| Export | |
|---|---|
| `moneyGet(which)` | How much is in one place, or -1 when it can't be read. Script only. Since 0.14.0. |
| `moneyAdd(which, amount)` | Pays money in, as the game does it. FALSE with the reason in the log. Script only, and own script for the checking account. Since 0.14.0. TRUE means that the game took it. The balance changes a moment later. |

| Place | Pay in | Take out |
|---|---|---|
| `VH_MONEY_WALLET`, the current character's cash | Up to $999,999,999 at once. The wallet holds $20,000 at most: a pay-in over that stops there and still returns TRUE. | Yes, with a negative amount. FALSE when there isn't enough. |
| `VH_MONEY_STASH`, Jason's stash | Yes | No |
| `VH_MONEY_CHECKING`, BuckMe checking | Up to $16,777,216 at once, since 0.19.0. The save needs the account, which the game opens in chapter 1. | Since 0.38.0, with a negative amount. It always leaves $1. |
| `VH_MONEY_SAVINGS`, Family Savings | No | No |

Taking money out of checking is refused during a mission, while another of ViceHook's bank transactions is on its way, and when the game keeps the money in more than one cash stack. Checking has up to four ($15,000, $85,000, $400,000 and $1,500,000), so expect that with more than $15,000 in it. The $1 stays because the game drops an empty account and then takes no deposit.

In some frames the game's story can't be read, and `moneyAdd` is FALSE then too. Try again the next frame. After a TRUE, read `moneyGet` until the balance changes, and don't send a take-out again. `ViceHook.log` says how each one ended.

This works on build 1.0.2.1. Taking money out of checking was tested with larp, on a copied save with one cash stack. Not tested with VODKA. `addStoryCash` is the older way: see [the story](cpp-scripts-and-natives.md#the-story).

## Clothes

### Whole outfits

| Export | |
|---|---|
| `outfitSave(ped)` | Keeps a copy of what a ped wears and returns its id, or 0. Script only. Since 0.14.0. |
| `outfitApply(ped, outfit)` | Puts a saved outfit on any ped. It waits for the game to load it, up to 5 seconds. Own script. Since 0.14.0. |
| `outfitLoad(outfit)` | Starts loading a saved outfit and doesn't wait, for a script that puts it on with the game's own natives. It also gives FALSE for one that's already loaded. Ask for the outfit's appearance after this call, because it's empty before. Script only. Since 0.40.0. Tested with larp, with one outfit. |
| `outfitRelease(outfit)` | Lets the copy go. Do this when you're done with it. Script only. Since 0.14.0. |
| `pedsDressed(out, cap)` | The peds the game dressed itself in the last frame, or -1 when it can't tell. The first call starts it, so that one gives 0. Script only. Since 0.23.0. |

After the first `pedsDressed` call, ViceHook also raises the `ped_dressed` [event](cpp-events-and-storage.md#events) in each frame that has some. Use it to put your outfit back on a ped the game dressed again. A ped `outfitApply` dressed isn't counted for 3 seconds after.

### One piece at a time

A piece has an item (the joaat of its id) and a category (the slot it's worn in, like hair or trousers).

| Export | |
|---|---|
| `pedWorn(ped, out, cap)` | Lists the pieces a ped wears and returns how many, or -1 when it can't tell. Script only. Since 0.28.1. |
| `pedWornRemove(ped, item)` | Takes one piece off. TRUE when it's gone within a second. FALSE when the ped doesn't wear it. Own script. Since 0.28.1. |
| `pedWornRemoveCategories(ped, categories, count)` | Takes off every piece in up to 64 categories, in the same way. Own script. Since 0.28.1. |
| `pedWornKeys(ped, out, cap)` | `pedWorn` with the 12-byte key of each piece. `hasKey` is 0 for a piece with no version for this body. Script only. Since 0.29.2. |
| `pedWornEquip(ped, key)` | Puts a piece on by that key. It waits up to 6 seconds for the piece to load, then up to 1 for it to show. TRUE at once when the ped wears it already. FALSE when it has no version for this body. Own script. Since 0.29.2. |

A key belongs to the kind of body it came from. Read it from a ped with the same body.

### Clothes and items of your own

These make an item the game doesn't have, from one it does. They are all since 0.29.2 and script only.

| Export | |
|---|---|
| `itemInfoAdd(newKey, cloneKey)` | Adds an item as a copy of another item's record. It only makes the item known. It has no picture, price or place in the wardrobe yet. |
| `itemInfoRemove(key)` | Takes out an item you added. |
| `itemInfoHas(key)` | Whether the game finds an item by that key. |
| `awardAdd(newKey, item, like)` | Adds an award that gives `item`. FALSE when the game has `newKey` already, or doesn't know `item` or `like`. `like` is a piece of the same kind that one of the game's awards gives. The new item goes in the same place in the wardrobe. |
| `awardRemove(key)` | Takes out an award you added. |
| `awardHas(key)` | Whether the game finds an award by that key. |
| `itemPriceAdd(item, like)` | Gives an item the same price as `like`. FALSE when it has a price already. |
| `itemPriceRemove(item)` | Takes out a price you added. |
| `itemPriceHas(item)` | Whether the game finds a price for an item. |
| `shopItemAdd(shop, item, category)` | Puts an item in a shop's list, under a category key. `shop` is the shop's joaat key: the gun counter is `0x15812A9B`. Since 0.19.0. FALSE while the game still loads its items, or when there's no room for a new list. We haven't seen an added item in a shop's menu yet. |
| `shopItemRemove(shop, item, category)` | Takes an item out of a shop's list. Category 0 is any. Since 0.19.0. |
| `shopItems(shop, out, cap)` | Copies a shop's list as pairs of item and category. `cap` counts pairs. Returns how many, or -1 for no such shop. Since 0.19.0. It's -1 too while the game still loads its items. |

`giveItem` does not work for an item you made. Give it with an award:

```cpp part
const uint32_t kStockJacket = 0x12345678;    // put the key of a piece the game has here
const uint32_t kJacket = 0x5A1B0001;         // the joaat of your item's name
const uint32_t kJacketAward = 0x5A1B0002;    // the joaat of your award's name
const Ped me = PLAYER::PLAYER_PED_ID();
if (itemInfoAdd(kJacket, kStockJacket) && awardAdd(kJacketAward, kJacket, kStockJacket) && itemCount(me, kJacket) == 0)
    itemAwardGrant(kJacketAward);
```

- A made item does not survive a save and a load. The game drops an item it doesn't know. Make it and grant it again each time your plugin starts.
- Each change to one of these tables makes a new copy that stays in memory until the game closes. It's about 2.8 MB for the item table. A session allows 40 for each table, so add your items once, not every frame.
- Since 0.31.0, `itemInfoAdd`, `awardAdd` and `itemPriceAdd` give FALSE while the game still loads its items, and `ViceHook.log` says so. Try again a second later.
- If the game loads its items again later, what you added is gone. The `Has` calls tell you. Add it again.
- A made item stays when the item it was copied from is taken out.
- Something else may change how many records the item table has. ViceHook then leaves the table alone until a plugin reload: the call gives FALSE and the log says why.
- The first item, award or price you add waits about 2 ms. After the last one is taken out, the next add doesn't wait again, unless the game loaded its items again.
- Shop lists have the same limits: when the game loads its items again, your changes are gone, and `shopItems` shows that. Each new list stays in memory until the game closes, and a session has room for 4,096 over all shops. After that `shopItemAdd` gives FALSE when it needs a new one. Taking out still works, and the same item in and out again uses the same lists.
- A plugin reload puts the game's own tables and shop lists back.

This adds a gun of another shop to the gun counter's list. The game accepts the call, but we haven't seen the gun on the counter:

```cpp part
shopItemAdd(0x15812A9B, 0xF591E1D5, 0x11A918CA);
```

## Bodies and bones

| Export | |
|---|---|
| `pedBody(ped, out, cap)` | Lists the values that shape a ped's body, like fat and muscle, each with an id. Returns how many, or -1 when it can't tell. Script only. Since 0.28.1. |
| `pedBodySet(ped, id, value)` | Sets one, from -10 to 10. TRUE when it reads back. FALSE when the ped has no value with that id. The game puts back a value its animation drives. Script only. Since 0.28.1. |
| `pedBoneRotationSet(ped, boneTag, x, y, z)` | Turns a bone on top of the animation, in degrees about its own axes: X, then Y, then Z. Script only. Since 0.20.0. |
| `pedBoneRotationClear(ped, boneTag)` | Takes the turn off. Bone 0 is all of that ped's. Script only. Since 0.20.0. |
| `pedBoneTransformSet(ped, boneTag, tx, ty, tz, sx, sy, sz)` | Moves a bone by up to 1 m each way and scales it 0.1 to 4 times. Script only. Since 0.28.1. |
| `pedBoneTransformClear(ped, boneTag)` | Takes the move and scale off. It leaves the turn. Script only. Since 0.28.1. |
| `pedBonesSet(ped, bones, n, stride)` | Many bones of one ped in one call, which all change in the same frame. Returns how many were done, or -1 when nothing could be changed. Script only. Since 0.32.0. |

A bone stays changed every frame until you clear it or the plugins reload. The bones under it follow, so a turned elbow carries the hand. Up to 512 bones can be changed at once since 0.32.0, and 64 before. A ped that is gone gives its places back.

Bone 0 in the two clears is all of that ped's changes, also those of other plugins. For the root bone alone, use `pedBonesSet` with `VH_BONE_CLEAR`.

A bone tag is what `GET_PED_BONE_INDEX` takes: the ElfHash of the uppercase name, modulo `0xFE8F`, plus `0x170`. Some to start with:

| Bone | Tag |
|---|---|
| `SKEL_HEAD` | 21030 (`0x5226`) |
| `SKEL_R_FOREARM` | `0xD3AB` |
| `SKEL_PELVIS` | `0xDB88` |
| `SKEL_SPINE_ROOT` | `0x2D31` |

To lift a whole ped, set the same move on `SKEL_PELVIS` and `SKEL_SPINE_ROOT`. The pelvis carries the legs and the spine root the upper body. `SKEL_ROOT` (`0xF936`) is refused. The ped's own coordinates and collision don't move.

This makes your head twice as big:

```cpp part
pedBoneTransformSet(PLAYER::PLAYER_PED_ID(), 21030, 0.0f, 0.0f, 0.0f, 2.0f, 2.0f, 2.0f);
```

To pose a whole body, fill a list of `VhBonePose` and call `pedBonesSet` once. The ped is looked up once for all of them:

```cpp part
VhBonePose pose[2] = {};
pose[0].tag = 21030;  // the head
pose[0].flags = VH_BONE_ROTATION;
pose[0].rot[0] = 20.0f;
pose[1].tag = 0xD3AB;  // the right forearm
pose[1].flags = VH_BONE_ROTATION;
pose[1].rot[2] = 45.0f;
pedBonesSet(PLAYER::PLAYER_PED_ID(), pose, 2, sizeof(VhBonePose));
```

- `flags` says what an entry does: `VH_BONE_ROTATION` takes `rot`, `VH_BONE_TRANSFORM` takes `pos` and `scale`, and `VH_BONE_CLEAR` gives the bone back.
- Each entry gets a `result`: 1 done, 0 refused. A refused one doesn't stop the others. A clear always counts as done.
- A bone can be refused even when `GET_PED_BONE_INDEX` has an index for it, so look at `result`. Since 0.33.0, `ViceHook.log` names a bone it can't find, once for each reason, for the first 16 until the plugins reload.
- Since 0.33.0, every part of a ped's skeleton is looked at. 0.32.0 and older look at the first 8 parts only, and there one call in a game test did 18 of 20 bones.
- The room a clear gives back is there from the next call, not for a later entry of the same one.
- At most 1,024 entries in a call. With more it returns 0 and changes nothing.
- It gives -1 outside a script, and on a game build where ViceHook can't bend bones. `getHookFeature("pedBonesSet")` is 0 there.
- When your plugin is turned off after faults, its bones go back.

To use another model for the player, see [Change the player's model](script-vm.md#change-the-players-model).

To play one of the game's animation clips on the player, see [Play an animation clip from C++](../research/animation-clips.md).

## Anim scenes

Since 0.30.0. An anim scene is one of the game's `.zas` files. It's a set of states with animations, and peds play their part in it. A gym machine is one.

| Export | |
|---|---|
| `animSceneMake(scene, origin)` | Makes a scene by the joaat of its name, like `scripted@activities@gym@squat`. `origin` is x, y, z and heading, or null for the file's own place. Returns an id, or 0 with the reason in the log. |
| `animSceneBind(id, entry, entity)` | Puts an entity in the scene before it starts. `entry` is the joaat of the part it plays. We haven't seen a ped play a scene this way, so use `animSceneEnter` for a ped. |
| `animSceneStart(id)` | Starts the scene. |
| `animSceneEnter(id, ped, entry)` | Has a ped walk into a scene that is playing. `entry` is the joaat of the part it plays, mostly `ped`. Wait until `animSceneState` has bit 2 first. |
| `animSceneState(id, &state)` | Bit 0 is loaded, bit 1 started, bit 2 playing. -1 for no such scene. `state` gets the hash of the current state and can be null. |
| `animSceneSet(id, var, kind, value)` | Sets one of the scene's variables, by hash. |
| `animSceneGet(id, var, kind, &value)` | Reads one. |
| `animSceneList(out, cap)` | The ids of all scenes that are held, and how many. |
| `animSceneRelease(id)` | Lets the scene go. |

They are all script only. The kinds are `VH_SCENE_BOOL`, `VH_SCENE_INT`, `VH_SCENE_FLOAT` and `VH_SCENE_HASH`. Up to 16 scenes can be held by all plugins together. Yours go when your plugin unloads.

## Camera and screen look

| Export | |
|---|---|
| `cameraViewMode()` | The on-foot view: 0 third person, 2 first person. -1 when it can't tell yet, so ask again a few frames later. -2 when this build isn't supported or another mod changed the camera. Script only. Since 0.29.2. |
| `cameraViewModeSet(mode)` | Holds view 0 or 2 until you give it back with -1 or the plugins reload. Script only. Since 0.29.2. |
| `timecycleSet(modifier, strength)` | Puts one of the game's screen looks on, by the joaat of its name, like `EquipmentNightVision`. Strength 1 is full. FALSE for no such look. Script only. Since 0.14.0. |
| `timecycleClear()` | Takes it off. A plugin reload doesn't, so call this when yours unloads. Script only. Since 0.14.0. |
| `timecycleVarGet(var, &value)` | Reads one number of the look, by the joaat of its name, like `postfx_exposure`. Script only. Since 0.18.0. |
| `timecycleVarSet(var, value)` | Holds that number every frame, over the weather. A plugin reload ends it. Script only. Since 0.18.0. |
| `timecycleVarClear(var)` | Gives it back. 0 gives them all back. Script only. Since 0.18.0. |

## Gravity

| Export | |
|---|---|
| `gravitySet(module, strength)` | Sets how hard the world pulls things down, from 1.6 to 9.8 m/s2. The game's own is 9.8. TRUE when it's in, or goes in within the next frames. Script only. Since 0.37.0. |
| `gravityReset(module)` | Puts 9.8 back. Only the plugin that set it last can do that. Script only. Since 0.37.0. |
| `gravityGet()` | The strength now, whoever set it. 0 when ViceHook can't tell. Since 0.37.0. |

`SET_GRAVITY_LEVEL` does nothing on build 1.0.2.1.

## Next

- [You don't need to write this yourself](already-built-in.md)
- [Vehicles in C++](cpp-vehicles.md)
- [Map markers, the HUD and the phone](cpp-phone-and-hud.md)
- [Catalogues of weapons, clothes and models](cpp-game-files.md)
