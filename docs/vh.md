# vh: make, test, package and deploy a mod

`vh` is a command that makes a new mod, tests it, packs it and puts it in your game's mods folder. This page goes through it in that order, and says what each step needs on your PC.

`vh` comes in the ViceHook release zip (`vh.bat`, which runs `vh.ps1`). Unzip the release, open a terminal in that folder and type `.\vh.bat`. It prints its commands. In a clone of the repository, run `pwsh tools/vh.ps1` instead. In the steps below, `vh` stands for either one. ViceHook 0.21.0 and later have it.

1. Make a mod. Pick the kind: `lua`, `cpp`, `rust`, `js` or `cs`.

       vh new lua "My Mod"

   That makes `my-mod\` here, from the Lua template, with its id and name set. `-Dir FOLDER` makes it somewhere else.
   It prints `made ...\my-mod (lua)`, and it never writes over a folder that is already there. For `js` and `cs` you
   get a folder with one script in it.
2. Test it. Run this in the mod's folder, or give the folder.

       vh test my-mod

   What that does depends on the kind:

   | Kind | What `vh test` does | What it needs |
   |---|---|---|
   | `lua` | Runs the mod's own tests against the stand-in game | Lua 5.4 on PATH, or `-Lua path\to\lua.exe` |
   | `cpp` | Builds it with CMake | Visual Studio 2022 with C++, and CMake |
   | `rust` | Builds it with cargo | Rust, Git, and a connection the first time |
   | `js` | Checks the syntax | Node |
   | `cs` | Nothing. The script is compiled when the game starts | |

   The last line is `tests passed (lua)`, with the kind in the brackets. For C++ and Rust that only means it built.
   A C++ mod can also run in [the stand-in game for plugins](PLUGINS.md), which the build puts in `build\vhsim`.
3. Package it.

       vh package my-mod

   That makes `my-mod\dist\<id>-<version>.zip`, a package with `vicemod.json` that `install.bat -Mod` takes. A Lua
   mod's id and version come from its `mod\manifest.ini`. A C++ or Rust mod uses its folder's name and 1.0.0, and it
   has to be built first, so run `vh test` before this. A `.js` or `.cs` script isn't packaged.
4. Deploy it to the game you test with.

       vh deploy my-mod -Mods "C:\path\to\mods"

   It packages the mod first, then puts the plugin beside `ViceHook.dll` and a Lua mod in `scripts\<id>\`. A `.js`
   script goes in `js\` and a `.cs` one in `dotnet\scripts\`. You can give it a package zip instead of a mod's folder.
   It writes only to the folder you give, and that folder must have `ViceHook.dll`. To install into every game on the
   PC, use `install.bat -Mod <zip>` instead.

   If the game is running, save the Lua, JavaScript or C# file again or press Insert to load it.
5. Check your games: `vh doctor` runs `install.bat -Doctor`, which says what's wrong in each mods folder it finds.
   `-Mods FOLDER` adds a folder it doesn't find by itself.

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

`vh` needs Windows PowerShell 5.1 or PowerShell 7. `deploy` refuses a package with `data\` files: those need
`install.bat -Mod`, which has vicerpf rebuild the game's archives.

## When it stops

| It says | What to do |
|---|---|
| `... is already there` | Pick another name, or delete that folder yourself |
| `build\Release has 0 .asi files, not one: run vh test first` | Build the C++ mod with `vh test` |
| `no target\release\....dll: run vh test first` | Build the Rust mod with `vh test` |
| `... has no ViceHook.dll: is it a mods folder?` | Give the folder that has `ViceHook.dll` in it |
| `a js script isn't packaged: vh deploy copies it into the mods folder` | Use `vh deploy`, or share the file itself |
