# C# scripts

This page shows how to run and write C# scripts for GTA VI with ViceHook. `ViceHook.NET.asi` runs them on .NET 8. You
write a `.cs` file, drop it in a folder, and it runs. There's nothing to build: the plugin compiles each file when the
game starts, and again whenever you save it. It came with ViceHook 0.19.0.

## Set it up

1. Install the .NET 8 runtime (x64) from microsoft.com/net, if you don't have it. `dotnet --list-runtimes` shows
   what you have: look for a `Microsoft.NETCore.App 8.x` line. A newer one should work too, but we haven't tried it. With no
   .NET at all the log says `ViceHook.NET: no .NET found: install the .NET 8 runtime (x64) from microsoft.com/net`.
   With only an older one it says `ViceHook.NET: .NET did not start`.
2. Get `ViceHook-dotnet-<version>-x64.zip` from the [releases page](https://github.com/0x000NULL/vicehook/releases). It's
   a separate download, and `install.bat` doesn't install it. Unzip it into the mods folder, beside `ViceHook.dll`.
   That gives you `ViceHook.NET.asi` and a `dotnet\` folder.
3. Put your scripts in `mods\dotnet\scripts\`. Folders inside it aren't read. To try one, copy `examples\SpawnCar.cs` there.
4. Start the game. `ViceHook.log` names each file as it compiles and starts:
   `ViceHook.NET: SpawnCar.cs: started SpawnCar`. Press F7 for a Banshee.

## A script

Every class that derives from `Script` is made once, and its `Tick` runs every frame:

```csharp
using ViceHook;

public class SpawnCar : Script
{
    public override void Tick()
    {
        if (!Game.IsKeyPressed(0x76)) return;  // F7
        var me = Game.Player;
        var car = World.CreateVehicle(new Model("banshee"), me.GetOffsetPosition(new Vector3(0, 5, 0)), me.Heading);
        Notification.Show(car == null ? "No car: see ViceHook.log" : "Here's a Banshee");
    }
}
```

- Each file is compiled on its own, so one file can't use a class from another. A file with an error isn't started, and
  the others keep running. The log gives the file and line of the first 10 errors:

  ```text
  ViceHook.NET: Broken.cs(4,45): error CS1002: ; expected
  ViceHook.NET: Broken.cs: not started (1 error)
  ```
- A script that throws in `Tick` is stopped. The log says
  `ViceHook.NET: SpawnCar.cs: SpawnCar.Tick failed, so it is stopped:` and has the exception with its file and line.
- Save a file while the game runs and it's compiled and started again within a second. `Stopped()` runs on the old
  one first.
- A `Tick` that takes over 5 s stops all the C# scripts until the plugins reload (Insert), so the game doesn't hang.

## What a script can use

| Call | What it does |
|---|---|
| `Function.Call(Hash.NAME, args...)`, `Function.Call<T>(Hash.NAME, args...)` | Any native ViceHook knows, by name. Arguments: `int`, `uint`, `long`, `ulong`, `float`, `double` (sent as a float), `bool`, `Entity`, `Vector3`, `string`, `Model`, `Hash`. Results: `bool`, `int`, `uint`, `long`, `ulong`, `float`, `Vector3`, `Entity`, `Ped`, `Vehicle` |
| `Game.Player` | The player's `Ped` |
| `Game.IsKeyDown(vk)`, `Game.IsKeyPressed(vk)` | A key held, or pressed this frame (a virtual-key code) |
| `World.CreateVehicle(model, at, heading)` | A new vehicle, or null. It takes a few frames |
| `new Model("banshee")` | A model by name, as the game keys it. `new Model(0x4892BE1F9E76DE37)` by key. `Key` gives you that key |
| `entity.Position`, `Heading`, `Exists`, `GetOffsetPosition(offset)`, `IsInvincible` | Any entity. `Exists` asks the game. `IsValid` only says the handle isn't empty |
| `entity.A`, `entity.B` | The two halves of the 16 bytes the game knows an entity by. Both are 0 when it's empty. You only need them to compare or to log |
| `vector.ToString()`, `model.ToString()` | Text for a log line: `X Y Z` with one decimal, and the model's key as `0x` and 16 hex digits |
| `ped.CurrentVehicle` | The vehicle a ped is in or getting into, or null |
| `Log.Write(text)`, `Notification.Show(text)` | A line in `ViceHook.log`, a message on screen |

`Hash` has every native in `natives.h`, by name without the namespace: `Hash.GET_ENTITY_COORDS`. Asking for any other
result type throws, for example `a native can't return a String`.

C# doesn't check a native's arguments for you. Give it the number and the types that the
[natives page](wiki/natives.md) shows. An `int` where the native wants a float goes in as the wrong bits, so write `5f`
and not `5`.

### Autocomplete in your editor

The plugin doesn't need a project file, but an editor does. Save this as `mods\dotnet\scripts\scripts.csproj` and open
that folder in Visual Studio or VS Code. It needs the .NET SDK, version 8 or newer.

```xml
<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <TargetFramework>net8.0</TargetFramework>
  </PropertyGroup>
  <ItemGroup>
    <Reference Include="ViceHook.NET">
      <HintPath>..\ViceHook.NET.dll</HintPath>
    </Reference>
  </ItemGroup>
</Project>
```

`dotnet build` in that folder also finds your errors without starting the game. The project builds all the files
together, so two files with the same class name are an error there and not in the game.

## Limits

- Natives and `World` calls work only inside `Tick` (and a script's constructor). From another thread, or in
  `Stopped()` when the plugins reload, a native throws and `World.CreateVehicle` gives null. So don't count on them in
  `Stopped()`.
- .NET can't be unloaded from a running game. A reload of the plugins stops and restarts the scripts, but .NET
  stays loaded.
- There's no `Wait` inside `Tick`. Keep your own timer or a frame count.
- A C# script is a normal .NET program. It can do whatever a program on your PC can do, so only run scripts you trust.
