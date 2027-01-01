# Tested in the game

What we ran in GTA VI itself, on Xbox build 1.0.2.1 and in story mode. If something isn't on this page, don't count on it having been seen in the game.

Most of it runs under larp, because that's the launcher our tests start by themselves. The dates are when we ran it, in December 2026 and January 2027.

## Every release

Since 0.15.0, the finished files go through this under larp for each release. It's before the release, except for 0.29.2, most of 0.27.1 and about half of 0.40.1, which we ran right after. Most setups start the game twice:

1. ViceHook with only its own test plugin.
2. The same, with Kerosene as the menu.
3. ViceMenu with its whole self-test. It goes through the menu's pages and switches, and asks the game each time if the change is really there. It takes pictures of the menu too, and those get compared.

Later releases have more setups. VODKA 0.8.1 is in from 0.28.1 on, a set of plugin functions from 0.29.2 on, and the pause map from 0.33.0 on. VODKA gets one start first that we don't count, because [the first one can freeze](#what-failed).

| Version | Date | Starts | Result |
|---|---|---|---|
| 0.40.2 | Jan 2 | 13 | On our second PC. No failed check. 10 starts were on larp: two each of the three setups above, of the set of plugin functions, and of a mod's own row in the pause menu. One more on larp was only for the pause map. Two were on VODKA, and there the checks ran behind the loading picture again |
| 0.40.1 | Jan 1 | 12 | On our second PC. No failed check. 10 starts were on larp: two each of the three setups above, of the set of plugin functions, and of a mod's own row in the pause menu. The plugin functions, the pause menu row and two starts on VODKA ran after the release, with the same files. On VODKA the checks ran behind the loading picture again. One more start on larp was only for the pause map and passed too. Four more starts before the release aren't counted. We closed one on larp early, before any check ran. One on larp was our own build of the same code with two test plugins, built the way VISE plugins are, and it passed. Two were on CNF 2.0, the first one with our own build too, and both ended before the story, so we don't know how it plays there |
| 0.40.0 | Jan 1 | 12 | On our second PC. No failed check. 10 starts were on larp: two each of the three setups above, of the set of plugin functions, and of a mod's own row in the pause menu. After the release we started the same files twice on VODKA. There the checks ran behind the loading picture again. One more start on larp was only for the pause map and passed too |
| 0.39.0 | Dec 31 | 14 | On our second PC. No failed check, 12 starts on larp and 2 on VODKA. One more start on larp was only for the pause map and passed too. Two more starts on larp ended early, before any check ran, because the game [lost the graphics device](#what-failed). We ran both again, and they passed. On VODKA the checks ran behind the loading picture again |
| 0.38.1 | Dec 30 | 15 | On our second PC. The same as 0.38.0 below: all 15 reached the end without a crash, and only the pause map's picture check was marked as failed, by its wrong rule. On VODKA the checks ran behind the loading picture again |
| 0.38.0 | Dec 29 | 15 | On our second PC. All 15 reached the end without a crash. The only thing marked as failed was the pause map's picture check, because its rule was wrong. The panel it looks for is in both pictures. On VODKA the checks ran while the loading picture was still up |
| 0.37.0 | Dec 28 | 15 | No failed check |
| 0.36.0 | Dec 27 | 15 | 14 with no failed check. In one, the waypoint teleport left the player 4.4 m above the ground. The other three starts with ViceMenu passed |
| 0.35.0 | Dec 26 | 15 | 14 with no failed check. In one, going to a saved position left the player about 2 m above it. The other three starts with ViceMenu passed |
| 0.34.0 | Dec 25 | 15 | 14 with no failed check. In one, the waypoint teleport left the player 4.4 m above the ground. The other three starts with ViceMenu passed |
| 0.33.2 | Dec 25 | 15 | No failed check |
| 0.33.0 | Dec 24 | 13 | No failed check |
| 0.32.0 | Dec 24 | 12 | One check failed each time ViceMenu ran: 2 of its 158 help texts weren't found. They belong to buttons that only show while a save restore is waiting. Nothing else failed. On Dec 22, an earlier build of it [lost the graphics device](#what-failed) in this test |
| 0.31.0 | Dec 22 | 10 | In one of the two starts with ViceMenu, 14 checks on the garage and car parts failed. They passed in the other one |
| 0.30.0 | Dec 22 | 10 | The same as 0.31.0 |
| 0.29.2 | Dec 21 | 9 | No failed check in the 8 starts on larp. The one on VODKA 0.8.1 froze before the first picture, and then the game crashed, so it has no finished test there |
| 0.28.1 | Dec 20 | 8 | No failed check. Three more starts of VODKA froze before the first picture. [That happens without ViceHook too](#what-failed) |
| 0.27.1 | Dec 19 and 20 | 10 | No failed check in the 6 starts on larp. On VODKA 0.8.1, two starts on Dec 19 crashed before the test was done. 0.23.0 did that too that night. Two more the next morning passed |
| 0.22.0 to 0.27.0 | Dec 19 | 6 each | No failed check. Larp only |
| 0.21.1 | Dec 19 | 8 | One check on saved places failed in one start. Two more starts passed. Larp only |
| 0.21.0 | Dec 19 | 6 | No failed check. Larp only |
| 0.20.0 | Dec 18 and 19 | 8 | No failed check, on larp, VODKA and VIctory-NVIDIA |
| 0.19.0 | Dec 18 | 6 | No failed check. Larp only |
| 0.18.0 | Dec 18 | 6 | No failed check. Larp only |
| 0.17.0 | Dec 18 | 6 | The waypoint teleport check failed in one start with ViceMenu. It passed in the other. Larp only |
| 0.16.0 | Dec 18 | 6 | No failed check. Larp only |
| 0.15.0 | Dec 18 | 7 | One check on saved places failed in one start. It passed in the other one and when we ran it again. Larp only |

0.28.0, 0.29.0, 0.29.1 and 0.33.1 never came out.

The older ones had a smaller test:

| Version | Date | Launcher | Result |
|---|---|---|---|
| 0.14.0, 0.14.2 | Dec 17 | larp, VIctory-NVIDIA | No failed check, two starts on each. One more start of 0.14.2 on larp hung |
| 0.13.0 | Dec 16 | larp, VIctory-NVIDIA | The ped list and Change model were tried and worked. The full test ran the next day on a newer build, two starts on each, no failed check |
| 0.12.0 | Dec 16 | larp, VIctory-NVIDIA | No failed check |
| 0.11.0 | Dec 16 | larp, VIctory-NVIDIA | No failed check |
| 0.10.1 | | | We found no record of a full test |
| 0.10.0 | Dec 15 | larp, VIctory-NVIDIA | No failed check. This was the code just before the version number changed |
| 0.9.1 | Dec 13 | larp, VIctory-NVIDIA | No failed check. Neither of the two runs on VODKA finished |
| 0.9.0 | Dec 12 | larp, VIctory-NVIDIA | Only the problems we already knew |
| 0.8.0, came out in 0.9.0 | Dec 11 | larp, VIctory-NVIDIA | Passed on VIctory-NVIDIA. On larp the cash cheat failed, because that save already had the most cash the game allows |
| 0.7.0, came out in 0.9.0 | Dec 11 | larp, VIctory-NVIDIA | Passed |
| 0.6.1 | Dec 11 | larp, VIctory-NVIDIA | The weapon groups and three rims were tried and worked. No full test |
| 0.6.0 | Dec 10 and 11 | larp, VIctory-NVIDIA, VODKA | Passed |

## Launchers

[Launchers](launchers.md) has the setup for each one.

| Launcher | What we ran | Date |
|---|---|---|
| larp (LarpCity) | Every release since 0.15.0, and nearly everything below | |
| VODKA 0.8.1 | Two counted starts for each release from 0.30.0 to 0.40.2, and for 0.28.1. Without a menu. For 0.27.1, 0.29.2 and 0.38.0 to 0.40.2, see [the first table](#every-release) | Dec 19 to Jan 2 |
| VODKA, an older build | 0.20.0 with ViceMenu's whole self-test, passed | Dec 19 |
| VIctory-NVIDIA | 0.20.0 with ViceMenu's whole self-test, passed. Nothing newer than Dec 19 | Dec 19 |
| Coroq 1.5.1 | The code of 0.33.2, with Coroq's engine started directly. ViceMenu opened, a Lua mod ran, and both came back after a reload. We didn't test Coroq's own launcher or its Mods tab | Dec 25 |
| Kelvaroq 0.3.1-test.46 | A development build of 0.16.0. ViceHook started, found the game and loaded a plugin | Dec 18 |
| GIMZZY's larp build | 0.20.0 started and found the game. Then the build ran out of memory, which it also does here without ViceHook. We haven't seen it play | Dec 19 |

Plain VIctory, Larp's own build, CNF-Larp, LARPSLOP, ReVIctory and Vesper have had no run here. Nerr, darner and foxhound have none we can count. If you use one of them, [tell us how it went](report-a-bug.md#tell-us-it-works). On CNF 2.0 we only know that 0.40.1 finds the game. Both of our starts there ended before the story.

EngineHook had no run here either. It was tested by the author of the change, not by us, with EngineHook 3.5.1 and a development build after 0.40.0. [EngineHook](launchers.md#enginehook) says what was tried.

## Each feature

These ran one at a time, most of them once and in a build from before the release that has them. Where it says larp, it's larp only.

### Drawing

| What | Seen in the game | Launcher | Date |
|---|---|---|---|
| [Drawing in the game's own picture](vicehook-ini.md#overlay) (`in_frame=1`) | The overlay is part of the game's frame | larp | Dec 18 |
| The same with DLSS frame generation, 2x | The overlay was in every picture we took and didn't flicker | VIctory-NVIDIA | Dec 19 |
| [Text, shapes, layers and blur](cpp-drawing.md) | Drawn, and compared with pictures | larp | Dec 19 |
| The game's own fonts, at any size | Drawn | larp | Dec 18 to 20 |
| The game's own pictures and button icons | Drawn | larp | Dec 18 to 20 |
| Markers on the map | Added and shown | larp | Dec 18 |
| Taking a picture of the screen from a mod | A picture came back | larp | Dec 18 |
| [Gradients, clips and canvases from a VISE plugin](cpp-compatibility.md#vise-plugins) | Drawn, and compared with pictures, two times in one start. The plugin was our own test plugin | larp | Dec 26 |
| [ViceMenu](vicemenu.md) in windows that aren't 16:9 | It kept its shape at 21:9, 32:9 and 4:3. The game kept a 1280x720 picture and stretched it over the window | larp | Dec 26 |

### Phone and radio

| What | Seen in the game | Launcher | Date |
|---|---|---|---|
| [Your own apps on the phone](cpp-phone-and-hud.md) | 14 tiles added, and a 15th was refused like it should be | larp | Dec 20 |
| Text messages and contacts | 16 threads with 229 messages read, in the order the phone shows them | larp | Dec 20 and 21 |
| Reminders on the home screen | Passed | larp | Dec 21 |
| Your own radio station | It plays while the car radio is on, and stops when you turn it off. After tuning back to it, it played only a moment and then the game went back to its own station | larp | Dec 20 |
| Adding your own radio station and tuning to it | The picture didn't stop for longer than it does with the game's own station. This test can't see a stop under about 0.16 seconds | larp | Dec 30 |
| [Sound from a mod](lua-animation-and-sound.md) | A sound file played through the sound device, and its volume went down with distance | larp, VIctory-NVIDIA | Dec 17 |

### Cars

| What | Seen in the game | Launcher | Date |
|---|---|---|---|
| [License plates](cpp-vehicles.md) | A new car got our text. Changing a plate the game has already drawn is newer and not seen in the game yet | larp | Dec 19 |
| Parts | A siren was added to a car's list of parts and taken off again. Parts that don't fit are named | larp | Dec 19 |
| Handling of one car | Weight, top speed, grip, gears and shifting changed on one car. A second car of the same model kept its own | larp | Dec 18 to 20 |
| A short press on the gas or brake | The game takes both | larp | Dec 20 |
| [Cars that mods add](menu-spawn.md#cars-that-mods-add) | With 0.35.0, two add-on cars drove. The other seven add-on vehicles in that test were added but not driven | larp | Dec 25 |

### World

| What | Seen in the game | Launcher | Date |
|---|---|---|---|
| [Gravity](menu-world.md#world) in ViceMenu | On Low, Very low and Moon, a car and a barrel fell at about 61%, 30% and 16% of their normal speed-up. A new car and one the player had sat in did the same on Very low. People fell slower too. Normal put it back. One run, one car model | larp | Dec 27 |
| A save load after failed spawns | With the fix from 0.38.1, five bad spawns were turned down or let go. A save loaded after that, and the game ran on for about a minute | larp | Dec 30 |

### Player, weapons and items

| What | Seen in the game | Launcher | Date |
|---|---|---|---|
| Money | Put into the stash and taken out. Checking and savings had $0 in our save, so those two weren't really tried | larp | Dec 18 |
| Giving weapons and items | They arrive. When one can't, the mod is told so | larp | Dec 18 and 20 |
| An item of your own in the weapon wheel | A bat was added, came back after the game took it out, and was gone after a reload. The first try failed, and this is after the fix | larp | Dec 20 |
| Clothing that stays with the save | A locked piece was unlocked, and was still there after a save and a load | larp | Dec 18 |
| Items a mod makes itself | They can be put in the wardrobe. They don't survive a save and a load, so the mod has to give them again each time you start | larp | Dec 20 and 21 |
| Turning one bone | The left forearm turned 80 degrees on top of the animation | larp | Dec 18 |
| [Anim scenes](cpp-world.md) | The player walked to a squat rack and did the game's own squat scene, from a C++ plugin and from Lua | larp | Dec 21 |
| [Peds that mods add](menu-spawn.md#peds-that-mods-add) | With 0.35.0, an add-on ped spawned | larp | Dec 25 |
| [Change model](menu-player.md#change-model) puts you on the ground | A person, a dog, an alligator and your own body, one time each on flat ground. We measured the height right after and 2 seconds later | larp | Dec 26 |
| [Waypoint teleport](menu-teleport.md) at a big hedge | ViceMenu put the player beside the hedge, 4 of 4 times. At an open spot it didn't move the player, also 4 of 4. One hedge, one run | larp | Dec 27 |
| [Taking items out of the inventory](cpp-world.md#weapons-and-items) | With `takeItem` and `vh.take_item`, ammo, one other item and thrown weapons the player had one of. Asked for more than the player has, it took nothing | larp | Jan 1 |
| Wanted level | It goes up with the game's own natives, but every number we asked for gave 5 stars. At the place where larp starts, nothing happened | larp | Dec 21 |

### Game files, without changing the archives

These use [`vicerpf_mods.dll`](cpp-game-files.md).

| What | Seen in the game | Launcher | Date |
|---|---|---|---|
| A changed picture | A map filter icon changed in the pause menu | larp | Dec 18 |
| A changed prop, and a new one | A sign three times as big, and a second sign under a new name | larp | Dec 18 |
| A new prop made from a plain cube | It stands there and is solid. It uses the sign's collision | larp | Dec 18 |
| A changed animation | A walk with one arm turned was played. An animation file under a new name was found but never played | larp | Dec 18 |
| A changed map file | A billboard's frame stood 30 m higher. Its picture stayed where it was, because that's a separate object | larp | Dec 18 |
| Shop lists | The game says the shop has the new item and no longer has the removed one. We didn't open the shop | larp | Dec 18 |

### Languages and tools

| What | Seen in the game | Launcher | Date |
|---|---|---|---|
| [C#](../csharp.md), [JavaScript](../javascript.md), [Rust](../rust.md), C and Zig | A mod in each one loaded and ran | larp | Dec 18 |
| [Lua](lua-basics.md) without ViceMenu | Mods load and run | larp | Dec 18 |
| [The VS Code extension](vscode.md) | Its own code made a new Lua mod, ran Lua in the game and showed the log. We ran that code by itself, not inside VS Code yet | larp | Dec 18 |
| [The MCP server](mcp.md) | A client used it on the running game | larp | Dec 18 |
| Skipping the start screen and hiding the cursor | Both work | larp, VODKA 0.8.1 | Dec 20 |
| [Putting a save copy back](files-and-logs.md#copies-of-your-saves) | The copy came back at the next start. One run, on copied saves | larp | Dec 22 |
| [Pause menu rows](cpp-menu-pages.md#add-a-row-to-the-pause-menu) from two mods | A pad got to both rows, and A opened each mod's own page. One row was from a plugin and one from a Lua mod | larp | Dec 27 |
| [A plugin that leaves its thread running](hot-reload.md#a-thread-you-left-running) | Our own test plugin was turned off twice on the Mods page and reloaded once while on. Each time ViceHook ended its thread and named the plugin in the log and on screen, and the game ran on. Its thread only sleeps and counts. A build on the way to 0.40.2, one start | larp | Jan 1 |
| The page of a [pause menu row](cpp-menu-pages.md#add-a-row-to-the-pause-menu), and the page from `alertOpen` | With the fix from 0.40.0 you can read both. Before, the text was white on white. One language, one screen size | larp | Dec 31 |
| Mods in every frame | We made the game skip frames the way it does in the city. Mods missed none of them with the fix from 0.40.0, and missed them with it turned off. We haven't seen the skipped frames in the city by ourselves | larp | Dec 31 |
| [ViceLuau's newer functions](../luau.md) | An alert page, a pause menu row, a tab in Settings and a bone pose came from a script and went away with it. It listed an item in the gun shop and read the phone's tiles and messages. Its row in Settings was pressed once | larp | Dec 26 |
| A model's whole 64-bit key in a native | The game knows a real model by its key, from Lua, JavaScript, C++ and Rust | larp | Dec 31 |
| Starting when another mod has patched the same natives | 10 of 10 starts. ViceHook made the patches itself for the test | larp | Dec 19 |
| A game version ViceHook doesn't know | It keeps the parts off that need the right version. We made it believe that, there's no other version to try | larp, VIctory-NVIDIA | Dec 16 |

## What failed

- **Waypoint teleport:** up to 0.36.0 you could end up about 1 to 4 m above the ground. We saw it at one place on the map, in 1 of 4 test runs of 0.34.0 and in 1 of 4 of 0.36.0. The waypoint there is inside a big hedge. Since 0.37.0, ViceMenu puts you beside it. We haven't tried other places.
- **Saved positions:** when you go to one in ViceMenu while you sit in a vehicle, you can end up about 2 m above it. We saw it in 1 of 4 test runs of 0.35.0 and don't know the cause yet.
- **The game can lose the graphics device and close.** It has happened without ViceHook too. We haven't found the cause, and we don't know yet if ViceHook makes it more likely. We saw it with the map or another pause menu page open, during the menu's self-test and while playing. If it happens to you, please send us `ViceHook.log`, your graphics card and your driver version.
- **A crash at startup in 0.25.0 to 0.27.0,** under larp on Wine and on some VODKA setups. Our test had no VODKA in it then. It's fixed in 0.27.1.
- **A black screen at the start:** in one start of 0.29.2 it took about 34 seconds. It's usually 3 to 7.
- **VODKA 0.8.1 can freeze when you start it right after another larp game.** On Dec 20 that was 6 of 8 starts, and one of those had no ViceHook at all. After another VODKA start, or 10 minutes of nothing, it was 0 of 9. On Dec 21 one froze after another VODKA start too, so waiting doesn't always help. Close it and start it again.
- **Teleport places:** in a test with 50 of the 1144 places on Dec 16, 49 found the ground on larp and 47 on VIctory-NVIDIA.

[Limits](limits.md#known-problems) has the known problems with what you can do about them.

## Not tried in the game yet

- Most of the 37 other names for natives that Luau scripts can use since 0.40.0. We tried two of them, and one outfit.
- The French menu texts that changed in 0.40.0.
- The installer on larp-more-better 0.9. We tested it without the game.
- Add-on cars or peds with 0.35.0 on VODKA, or more than one add-on ped with it.
- The add-on car and ped lists in ViceMenu, the message when there are too many, and the names a mod gives them. We checked those outside the game, with made-up lists.
- FSR frame generation, and any frame generation on larp.
- The installer on the launchers added in 0.31.0. We used made-up folders.
- Putting a save copy back on any launcher but larp.
- A save restore that waits while Vodka Continued runs. We tested it without the game. ViceHook itself hasn't run on Vodka Continued here.
- The save copies on Coroq that 0.35.0 makes by itself. We used made-up folders.
- The VS Code extension inside VS Code itself. We ran its code on its own.
- Turning safe mode on with F8. The setting for it was tested.
- Finding the mod behind a problem with `culprit`, and the messages about a plugin that crashed or a mod that didn't load.
- The pause menu's Save being refused while you're another model.
- ViceMenu's question before a model change when Save can't be refused, and the message that another project's `ViceHook.dll` is running. We checked both outside the game.
- Three or more mods with a pause menu row each. Two such mods on VODKA or VIctory.
- Buying the item a script lists in the gun shop, and reading a real phone call from a script.
- The game's fonts and icons loading again after a game update.
- ViceMenu on an ultrawide screen, or with an ultrawide picture.
- Change model on a slope, in water or inside a building, with the fix from 0.36.0.
- The waypoint teleport next to other things than that one hedge, or with no room beside it.
- The Gravity choice on a launcher other than larp, and `gravityReset` in a mod.
- The menu in the game's own picture (`in_frame=1`) with HDR, 10-bit or 16-bit, after the last fixes in 0.39.0. We don't have an HDR screen. The contributor who made it played with HDR10 on before those fixes.
- A mod's map marker on an object, and a route on a marker that a mod took off its person or car.
- The line of a mod's route on the map while you're on foot.
- Which menu gets the keys when a mod opens its menu under another mod's menu. We tested it without the game.
- Shots with a Luau window in the middle of the screen, with larp's keyboard and mouse. We tested it without the game.
- The save copies with `larp-znver5.exe` and `larp-alderlake.exe`. We tested them without the game.
- darner loading a mod, from `%LOCALAPPDATA%\darner\mods` or from `DARNER_HOME\mods`.
- Phone calls that ring or come in.
- Playing on a Mac, with WinMac or Florida Driving Sim.
- Most natives. The names on the [natives page](natives.md) come mostly from the game's code, and a name isn't a test. Of the 43 we fixed in 0.34.0, we tried 7, and they work. Of the 755 new names in 0.35.0, we called 71. 65 did what the name says. Four didn't give the answer we expected, and two gave an answer that proves nothing, so those six still say "not checked in game".

If you tried one of these, [tell us how it went](report-a-bug.md#tell-us-it-works).

The [compatibility page](../COMPAT.md) has the single runs with their builds.
