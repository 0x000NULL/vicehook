# vh: make, test, package and deploy a mod

`vh` is a command that makes a new mod, tests it, packs it and puts it in your game's mods folder. This page goes through it in that order, and says what each step needs on your PC.

`vh` comes in the ViceHook release zip (`vh.bat`, which runs `vh.ps1`). Unzip the release, open a terminal in that folder and type `.\vh.bat`. It prints its commands. In a clone of the repository, run `pwsh tools/vh.ps1` instead. In the steps below, `vh` stands for either one. ViceHook 0.21.0 and later have it.

## Your first Lua mod

You need the unzipped ViceHook release and nothing else. Since 0.31.0 the zip has `lua.exe`, and `vh deploy` finds your
mods folder.

1. Open a terminal in the unzipped folder. If ViceMenu isn't in your game yet, install it. Pick ViceMenu, because your
   mod's page only shows there and the installer picks Kerosene by default. If your mods folder has `Kerosene.asi`,
   rename it to `Kerosene.asi.off` first. `.\install.bat -Toggle Kerosene.asi` does that in each mods folder.

       .\install.bat -Menu ViceMenu

2. Make the mod.

       .\vh.bat new lua "My First Mod"

3. Run its tests. The last line says `tests passed (lua)`.

       .\vh.bat test my-first-mod

4. Put it in the game. The last line names the folder it went to.

       .\vh.bat deploy my-first-mod

5. Start the game, or use ViceMenu > Lua mods > Reload Lua mods if it's running. The mod is under ViceMenu > Lua mods.
6. Change `my-first-mod\mod\main.lua` and go back to step 3. [lua-api.md](lua-api.md) has every function.

## The commands

Type `.\vh.bat` in the unzipped folder, or the full path of `vh.bat` from anywhere else. Don't leave out `.bat`:
PowerShell then picks `vh.ps1`, and Windows blocks scripts by default.

1. Make a mod. Pick the kind: `lua`, `cpp`, `rust`, `js` or `cs`.

       .\vh.bat new lua "My Mod"

   That makes `my-mod\` here, from the Lua template, with its id and name set. `-Dir FOLDER` makes it somewhere else.
   It prints `made ...\my-mod (lua)`, and it never writes over a folder that is already there. For `js` and `cs` you
   get a folder with one script in it.
2. Test it. Run this in the mod's folder, or give the folder.

       .\vh.bat test my-mod

   What that does depends on the kind:

   | Kind | What `vh test` does | What it needs |
   |---|---|---|
   | `lua` | Runs the mod's own tests against the stand-in game | Nothing. It uses the `lua.exe` beside `vh.bat`, in the zip since 0.31.0 |
   | `cpp` | Builds it with CMake | Visual Studio 2022 with C++, and CMake |
   | `rust` | Builds it with cargo | Rust, Git, and a connection the first time |
   | `js` | Checks the syntax | Node |
   | `cs` | Nothing. The script is compiled when the game starts | |

   Older releases need Lua 5.4 on PATH. `-Lua path\to\lua.exe` names another one.

   The last line is `tests passed (lua)`, with the kind in the brackets. For C++ and Rust that only means it built.
   A C++ mod can also run in [the stand-in game for plugins](PLUGINS.md), which the build puts in `build\vhsim`.
3. Package it.

       .\vh.bat package my-mod

   That makes `my-mod\dist\<id>-<version>.zip`, a package with `vicemod.json` that `install.bat -Mod` takes. A Lua
   mod's id and version come from its `mod\manifest.ini`. The version is part of the zip's name, so use letters,
   digits, dots and dashes, like `1.2.0`. A C++ or Rust mod uses its folder's name and 1.0.0, and it has to be built
   first, so run `vh test` before this. A `.js` or `.cs` script isn't packaged.
4. Deploy it to the game you test with.

       .\vh.bat deploy my-mod

   It looks in the same places as `install.bat` and uses the mods folder that has `ViceHook.dll`. Since 0.31.0. If more
   than one has it, `vh` lists them and writes nothing. Pick one with `-Mods "C:\path\to\mods"`, which also skips the
   search. Older releases always need `-Mods`.

   It packages the mod first, then puts the plugin beside `ViceHook.dll` and a Lua mod in `scripts\<id>\`. A `.js`
   script goes in `js\` and a `.cs` one in `dotnet\scripts\`. You can give it a package zip instead of a mod's folder.
   It writes to one mods folder only. To install into every game on the PC, use `install.bat -Mod <zip>` instead.

   If the game is running, save the Lua, JavaScript or C# file again or press Insert to load it.
5. Check your games: `.\vh.bat doctor` runs `install.bat -Doctor`, which says what's wrong in each mods folder it finds.
   `-Mods FOLDER` adds a folder it doesn't find by itself.

When something is wrong, `vh` says what to do next in a line or two and ends with exit code 1. `.\vh.bat help`
lists the commands and options.

## Testing a mod on GitHub

A mod's own repository can run `vh test` on every push with ViceHook's action. It works on Linux and Windows, and on
Linux it installs Lua 5.4 for a Lua mod. Put this in `.github/workflows/test.yml`:

    on: push
    jobs:
      test:
        runs-on: ubuntu-24.04
        steps:
          - uses: actions/checkout@v4
          - uses: 0x000NULL/vicehook/.github/actions/test-mod@v0.29.2
            with:
              path: .

`path` is the mod's folder in your repository, and `lua` can name a Lua 5.4 to use. A C++ mod needs
`runs-on: windows-2022`.

## Limits

`vh` needs Windows PowerShell 5.1 or PowerShell 7. A Lua mod needs nothing else. A C++ mod needs Visual
Studio 2022 and CMake, and a Rust one needs Rust and Git. `deploy` refuses a package with `data\` files: those
need `install.bat -Mod`, which has vicerpf rebuild the game's archives.

Keep your mod in a folder on a drive letter, like `C:\my mods`. `vh test` doesn't work from a `\\server` path.
