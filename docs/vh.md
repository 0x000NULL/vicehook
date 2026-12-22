# vh: make, test, package and deploy a mod

`vh` is a command-line tool in the ViceHook release zip (`vh.bat`, which runs `vh.ps1`). It makes a new mod from
ViceHook's templates, runs its tests, packs it the way `install.bat -Mod` installs it, and puts it in a mods folder.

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
2. Test it. Run this in the mod's folder, or give the folder.

       .\vh.bat test my-mod

   A Lua mod runs its own tests against the stand-in game. It uses the `lua.exe` beside `vh.bat`. Since 0.31.0 that file
   is in the zip. Older releases need Lua 5.4 on PATH. `-Lua path\to\lua.exe` names another one. A C++ mod builds with
   CMake and a Rust one with cargo. A `.js` script gets a syntax check with Node. C# scripts are compiled when the
   game starts, so there's nothing to check offline.
3. Package it.

       .\vh.bat package my-mod

   That makes `my-mod\dist\<id>-<version>.zip`, a package with `vicemod.json` that `install.bat -Mod` takes. A Lua
   mod's id and version come from its `mod\manifest.ini`. The version is part of the zip's name, so use letters,
   digits, dots and dashes, like `1.2.0`. A C++ or Rust mod uses its folder's name and 1.0.0. A `.js`
   or `.cs` script isn't packaged.
4. Deploy it to the game you test with.

       .\vh.bat deploy my-mod

   It looks in the same places as `install.bat` and uses the mods folder that has `ViceHook.dll`. Since 0.31.0. If more
   than one has it, `vh` lists them and writes nothing. Pick one with `-Mods "C:\path\to\mods"`, which also skips the
   search. Older releases always need `-Mods`.

   It packages the mod first, then puts the plugin beside `ViceHook.dll` and a Lua mod in `scripts\<id>\`. A `.js`
   script goes in `js\` and a `.cs` one in `dotnet\scripts\`. It writes to one mods folder only. To
   install into every game on the PC, use `install.bat -Mod <zip>` instead.
5. Check your games: `.\vh.bat doctor` runs `install.bat -Doctor`, which says what's wrong in each mods folder it finds.

When something is wrong, `vh` says what to do next in a line or two and ends with exit code 1. `.\vh.bat help`
lists the commands and options.

## Testing a mod on GitHub

A mod's own repository can run `vh test` on every push with ViceHook's action. It works on Linux and Windows, and on
Linux it installs Lua 5.4 for a Lua mod.

    jobs:
      test:
        runs-on: ubuntu-24.04
        steps:
          - uses: actions/checkout@v4
          - uses: 0x000NULL/vicehook/.github/actions/test-mod@v0.21.0
            with:
              path: .

`path` is the mod's folder in your repository, and `lua` can name a Lua 5.4 to use.

## Limits

`vh` needs Windows PowerShell 5.1 or PowerShell 7. A Lua mod needs nothing else. A C++ mod needs Visual
Studio 2022 and CMake, and a Rust one needs Rust and Git. `deploy` refuses a package with `data\` files: those
need `install.bat -Mod`, which has vicerpf rebuild the game's archives.

Keep your mod in a folder on a drive letter, like `C:\my mods`. `vh test` doesn't work from a `\\server` path.
