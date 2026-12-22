# Move a mod to ViceHook from another loader

Use this page if you have a mod, or the source of one, that was made for another GTA VI loader. It says which mods run on ViceHook as they are, which have to be ported, and which guide to read.

## Try it first

Some mods don't need a port. ViceHook runs these unchanged:

| The mod was made for | How to tell | Put it in | Needs | Since |
|---|---|---|---|---|
| ScriptHook VI | an `.asi` that exports `shvi_plugin_load` | `mods\` | nothing more | 0.13.0 |
| VISE, a plugin | an `.asi` that exports `vise_plugin_init` | `mods\` | nothing more | 0.13.0 |
| VISE, a Luau script | a `.luau` file | `mods\scripts\` | `ViceLuau.asi` | 0.17.0 |
| VISE, a package | a folder with `vise.mod.json` | `mods\packages\<id>\` | `ViceLuau.asi` for its Luau part | 0.28.1 |
| gta6-mod-sdk | a `.dll` that exports `victory_mod_query` | `mods\gta6-mod-sdk\` | `ViceModSdk.asi` | 0.19.0 |

`mods\` is the folder that has `ViceHook.dll` in it. `ViceLuau.asi` and `ViceModSdk.asi` come in the release zip's `bin` folder.

To see what a file exports, open a Visual Studio command prompt and run this:

```bat
dumpbin /exports MyMod.asi
```

Then start the game and read `ViceHook.log`. It names each plugin as it loads, or says why one didn't.

These don't load on ViceHook. They have to be ported:

| The mod was made for | Port it to | Guide |
|---|---|---|
| Menyoo DX12, a plugin | C++, or Rust | [From Menyoo](../porting/from-menyoo.md) |
| Menyoo DX12, a `.ms` macro | Lua | [From Menyoo](../porting/from-menyoo.md#menyoos-ms-scripts) |
| gta6master, a Lua script | Lua | [From gta6master](../porting/from-gta6master.md) |
| VIper | Lua, or C++ when it uses memory or hooks | [From VIper](../porting/from-viper.md) |

## What a mod that runs as it is doesn't get

A mod for another loader only sees that loader's functions. Some of them aren't there on ViceHook, and they answer "not supported" instead of crashing.

| Made for | Not there |
|---|---|
| ScriptHook VI | the global and static variables of the game's scripts, `world_get_all`, present callbacks, calls into the game's own scripts, tasks, the subtitle and help box |
| VISE, a plugin | `register_ui`, the pause menu entries, `invoke_interface` |
| VISE, a Luau script | VISE's own menu, custom animations, radio stations, map styles, the shop and the wardrobe |
| gta6-mod-sdk | the weapon list, vehicles, jam guns and the hide-identity wanted mode |

A mod that checks the answer keeps working without that part. One that doesn't may do nothing or stop. The guides have the full lists.

## Should you port it?

Leave it as it is when it works and you're happy with it.

Port it when you want something the other loader's functions don't give you here:

- your own pages in ViceMenu
- the HUD's objective and hint lines
- spawning, map markers, outfits and phone apps
- tests that run without the game
- one download that works for everybody who has ViceHook

## Pick the guide

| From | Guide | Worked port |
|---|---|---|
| ScriptHook VI | [Moving from ScriptHook VI](../porting/from-scripthook-vi.md) | a C plugin to C++ |
| VISE | [Moving from VISE](../porting/from-vise.md) | a C plugin to C++, and a Luau script to Lua |
| gta6-mod-sdk | [Running gta6-mod-sdk mods](../porting/from-gta6-mod-sdk.md) | none needed |
| Menyoo DX12 | [Moving from a Menyoo DX12 plugin](../porting/from-menyoo.md) | a menu plugin to C++ |
| gta6master | [Moving a gta6master Lua script](../porting/from-gta6master.md) | its quick actions window to Lua |
| VIper | [Moving a VIper mod](../porting/from-viper.md) | none, a table of what maps to what |

Two more moves have no guide of their own:

- **A Script Hook V plugin from GTA V.** ViceHook's `main.h` has the same function names (`scriptRegister`, `WAIT`, `keyboardHandlerRegister`), so the frame of the plugin moves over. The natives don't: GTA VI has its own list, and handles and vectors are 16 bytes. Start with [your first plugin](first-plugin.md) and look each native up in the [native list](https://projects.ethanaldrich.net/vicehook/natives.html).
- **A GTA V .NET script.** Start with [C# scripts](../csharp.md).

## Build the worked ports

The worked ports are in [examples/ports](../../examples/ports/): the old mod in `before`, the same mod on ViceHook in `after`. You need Visual Studio 2022 with C++, and CMake.

```bat
git clone https://github.com/0x000NULL/vicehook
cd vicehook\examples\ports
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

`build\Release` then has four plugins:

| File | What it is |
|---|---|
| `vise-hop.asi` | the VISE plugin, unchanged |
| `shvi-hop.asi` | the ScriptHook VI plugin, unchanged |
| `hop.asi` | the same mod on ViceHook |
| `menu-demo.asi` | the Menyoo example's shape on ViceHook |

Copy one of the hops to the mods folder, start the game and press Page Up. The player goes up 3 m. Use one hop at a time, or one key press moves the player once for each.

The Lua ports have a test that runs without the game, with any Lua 5.4:

```bat
lua test.lua
```

It ends with `PASS: 10 checks`.

## Do the port

1. Write down what the mod does for the player: its keys, its menu items, what it draws. Port that, not the code line by line.
2. Pick the language. Lua is enough when the mod calls natives, draws and has a menu. Use C++ or Rust when it hooks functions or writes memory. [Pick a language](pick-a-language.md) has the whole table.
3. Make an empty mod with [`vh new`](../vh.md).
4. Move one item over, then test it. For Lua, [test it without the game](test-a-mod.md) first.
5. Look up each native by its name. A name from another loader's list can be different here, and `find` in the [console](console.md#find-and-info) searches ViceHook's.
6. [Test it in the game](test-in-the-game.md), then [package it](package-and-share.md).

Check the old mod's licence before you copy any of its code. If it's GPL and yours isn't, write the port from what the mod does.

Don't install the old version and the port together. Both would answer the same key.
