# Rust, C and Zig plugins

This page shows how to write a ViceHook plugin in Rust, C or Zig, from an empty folder to an `.asi` in your mods
folder. ViceHook's SDK is one plain C header, `main.h`, so any language that reads C can make a plugin. Rust has a crate
for it, and there are worked examples in C and Zig. All three came with ViceHook 0.20.0.

The crate and the C and Zig examples are in the [ViceHook source](https://github.com/0x000NULL/vicehook),
not in the release zip. The zip has the Rust template, in `templates\rust`.

If you haven't picked a language yet, read [Pick a language](wiki/pick-a-language.md) first. What `main.h` can do is
described in the C++ pages, starting with [scripts and natives](wiki/cpp-scripts-and-natives.md).

## Rust

`sdk/rust/vicehook` is the `vicehook` crate. It has two layers:

- `vicehook::sys`: every export of ViceHook.dll, as `main.h` declares it. It's made from `sdk/abi/exports.txt` by
  `tools/rustsys.py`, so no layout is copied by hand. Each one is `unsafe`.
- The rest: `vicehook::plugin!` for the entry point, `vicehook::natives` (every native, typed, made from `natives.h`),
  `wait`, `log`, `notify`, `draw_text`, `spawn_vehicle`, `model_key`, `key_down` and `key_pressed`. The `unsafe`
  `invoke(id, args)` calls a native by its id.

A model's key has 64 bits. Since 0.40.0, each native that reads all of them is there a second time with `_64` at the end of its
name, and that one takes a `u64`: `STREAMING::IS_MODEL_VALID_64(vicehook::model_key("banshee"))`. The one without `_64` takes
32 bits, as before, and doesn't find a model.

ViceHook.dll is linked by name (`raw-dylib`), so you don't need `ViceHook.lib`.

You need Windows, [Rust](https://rustup.rs) 1.82 or newer (the usual `x86_64-pc-windows-msvc` toolchain, which needs
Visual Studio's C++ build tools), and Git. The first build downloads the crate from GitHub.

The shortest way is [`vh`](vh.md), from the unzipped release:

```bat
.\vh.bat new rust "My Plugin"
.\vh.bat test my-plugin
.\vh.bat deploy my-plugin -Mods "C:\path\to\mods"
```

Or by hand:

1. Click "Use this template" on [vicehook-rust-template](https://github.com/0x000NULL/vicehook-rust-template), or
   copy `templates\rust` from the release zip. Its `Cargo.toml` gets the `vicehook` crate from this repository. To rename the plugin, change
   `name` in `Cargo.toml` and both file names in `build.ps1`.
2. Run `.\build.ps1`. It runs `cargo build --release` and names the DLL `target\release\my-plugin.asi`.
3. Put the `.asi` in the mods folder beside `ViceHook.dll` and start the game. The template's F7 puts a Banshee in
   front of you.

The crate follows ViceHook's main branch unless you name a release. To stay on one, write the line in `Cargo.toml` like
this:

```toml
vicehook = { git = "https://github.com/0x000NULL/vicehook", tag = "v0.29.2" }
```

This is a whole `src\lib.rs`:

```rust
use vicehook::natives::{ENTITY, PLAYER};

vicehook::plugin!(main);

fn main() {
    loop {
        if vicehook::key_pressed(0x76) {  // F7
            let me = PLAYER::PLAYER_PED_ID();
            let at = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(me, vicehook::Vector3::new(0.0, 5.0, 0.0));
            vicehook::spawn_vehicle("banshee", at, ENTITY::GET_ENTITY_HEADING(me));
        }
        vicehook::wait(0);
    }
}
```

`main` runs on the game's script fiber, so natives work there. It must not return: loop with `vicehook::wait`. A panic
in it is caught and logged as `Rust plugin: its script panicked and stopped`, and that script stops. `plugin!` does that
through `vicehook::run_script`. You don't call that one yourself.

`vicehook::log` writes to `ViceHook.log`. If F7 does nothing, look there first: it names every plugin it loads, and
says why when one doesn't load.

## C

`examples/c/spawn-car.c` is the same plugin in C11 with only `main.h`. `natives.h` is C++, so the C example calls
natives by id with `nativeInit`, `nativePush64` and `nativeCall`. The [natives page](wiki/natives.md) says where to find
a native's id.

The release zip's `SDK` folder has the header and `ViceHook.lib`, so one command builds it. Get
[`spawn-car.c`](https://github.com/0x000NULL/vicehook/blob/main/examples/c/spawn-car.c), put it beside the `SDK` folder, open "x64 Native Tools Command Prompt for VS 2022" there and run:

```bat
cl /std:c11 /LD /MT /I SDK\inc spawn-car.c SDK\lib\ViceHook.lib /Fe:spawn-car-c.asi
```

In a clone of the repository, CMake builds it too ([BUILDING.md](BUILDING.md) has the setup):

```bat
cmake --build build --config Release --target spawn-car-c
```

That makes `build\Release\spawn-car-c.asi`. Put the `.asi` in the mods folder and press F7 in the game.

## Zig

`examples/zig/spawn-car.zig` is the same plugin in Zig 0.17.1. Zig 0.17 has no `@cImport`, so `zig translate-c` turns
`main.h` into `main.zig` first. Build ViceHook once so `build\Release` has `ViceHook.lib`, then run these from the
repository's folder. The second command is one line:

```bat
zig translate-c -target x86_64-windows-gnu -lc sdk/inc/main.h > examples/zig/main.zig
zig build-lib -dynamic -O ReleaseSafe -target x86_64-windows-gnu -lc -L build/Release -lViceHook examples/zig/spawn-car.zig --name spawn-car-zig
```

Run them in Command Prompt: Windows PowerShell's `>` writes UTF-16, and Zig reads UTF-8. Then rename
`spawn-car-zig.dll` to `spawn-car-zig.asi` and put it in the mods folder.

One thing to know: in C, `main.h`'s `void (*main)()` has no prototype, so Zig sees `scriptRegister`'s function as
variadic. The example casts it with `@ptrCast`.
