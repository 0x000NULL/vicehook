# Roadmap

This is where ViceHook is going, in rough order. There are no dates. A release ships when its parts pass the
offline tests and the in-game self-test under VIctory and larp. The [CHANGELOG](CHANGELOG.md) says what each
release has, and [STABILITY.md](STABILITY.md) says what stays the same for plugin and Lua mod authors.

## Now

- Loads plugins and `.asi` files into the game, binds the game's natives by id and calls them.
- Lua mods, an SDK for C and C++ plugins, events, hooks, memory reads and writes, and fault isolation, so one bad
  plugin doesn't take the game down.
- Mods in Rust, C#, JavaScript and TypeScript, and Luau scripts written for VISE.
- VISE plugins, ScriptHook VI plugins and gta6-mod-sdk mods run on it.
- ViceMenu, with the keyboard, the mouse and the pad. It also turns mods on and off and checks for updates.
- Add-on cars and people from your mods, listed in ViceMenu and for plugins and Lua.
- The native console, the call tracer and hot reload.
- Sound, map markers, phone apps, a pause menu row and the game's HUD, from plugins and Lua. Radio stations of your
  own, from plugins and Lua.
- A setting that draws the menu and mod overlays inside the game's frame, so a recording picks them up.
- `vh`, a command that makes, tests and packages a mod, and a VS Code extension.
- Copies of your saves that you can put back, a start with every mod off, and a search for the mod behind a problem.

## Next

ViceHook in launchers it doesn't know yet:

- It finds your saves, the controller and a way to draw the menu by trying, not by the launcher's name.
- When one of those doesn't work, only that part turns off and the game goes on.
- A short list in the log says what works and what doesn't.
- Tests with stand-in launchers that act in odd ways, on every change.
- A short real try for each new launcher before we call it supported.

Some limits stay. A launcher that loads no mods needs the ViceHook loader, and one that blocks the loader won't work. A
new game build can still break things in every launcher.

## 1.0

- The promise in STABILITY.md starts: nothing in the SDK or `vh.*` is removed or changed for all of 1.x.

## After 1.0

- More ViceMenu: a wardrobe, camera tools, more for people and missions, and a sandbox.
- More of what's out there runs on ViceHook, next to the other loaders and menus people already use.

## Later

- Native Linux.
- Model import.
- Whatever the game's next updates need. A new build can move what ViceHook depends on, and
  [docs/NEW-BUILD.md](docs/NEW-BUILD.md) says what happens then.

## Not planned

- Online play. ViceHook is for offline story mode only.
- Shipping any game code or data. ViceHook needs your own copy of the game.

## Asking for something

Open an [issue](https://github.com/0x000NULL/vicehook/issues) or ask on the
[Discord server](https://discord.gg/JMUHz5CDF3). The order above changes when people need something sooner.
