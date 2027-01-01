# JavaScript and TypeScript scripts

This page shows how to run and write JavaScript and TypeScript scripts for GTA VI with ViceHook. `ViceJS.asi` runs them
on QuickJS, since ViceHook 0.19.0. You drop a `.js` file in `mods\js\` and it runs. Save it while the
game runs and it starts again within a second. Write TypeScript if you like: `SDK\js\vh.d.ts` types every native, and
`tsc` turns it into the `.js` file.

## Set it up

1. `ViceJS.asi` comes in the release zip's `bin` folder, and the installer puts it beside `ViceHook.dll`.
2. Make a folder `mods\js\` and put your scripts in it. To try one, copy `templates\js\spawn-car.js` from the
   release zip. ViceJS reads only the `.js` files directly in that folder, not in folders inside it.
3. Start the game. `ViceHook.log` names each file as it starts: `ViceJS: spawn-car.js: started`. Press F7 for a
   Banshee.

## A script

```js
const F7 = 0x76;

vh.onTick(() => {
  if (!vh.keyPressed(F7)) return;
  const me = vh.native("PLAYER::PLAYER_PED_ID");
  const at = vh.native("ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", me, { x: 0, y: 5, z: 0 });
  const car = vh.spawnVehicle("banshee", at, vh.native("ENTITY::GET_ENTITY_HEADING", me));
  vh.notify(car ? "Here's a Banshee" : "No car: see ViceHook.log");
});
```

- Each file runs in a context of its own, so two scripts can use the same names.
- A file with a syntax error isn't started. The log gives the file and line:
  `ViceJS: bad.js: not started: SyntaxError: unexpected token in expression: ';' at bad.js:3:9`.
- A tick that throws is stopped, and the log has the error with its file and line. The script's other ticks go on.
- Delete a file and its script stops: `ViceJS: spawn-car.js: stopped (the file is gone)`.

[`vh`](vh.md) makes a script, checks its syntax with Node and copies it to the game:

```bat
.\vh.bat new js "My Script"
.\vh.bat test my-script
.\vh.bat deploy my-script -Mods "C:\path\to\mods"
```

## `vh`

| Call | What it does |
|---|---|
| `vh.native(name, ...args)` | Any native in `natives.h`, by `NAMESPACE::NAME`, with its types: a number, a boolean, an entity `{a, b}` or a vector `{x, y, z}`. A `Hash` argument takes a number or a name (hashed as the game does) |
| `vh.onTick(fn)` | Runs `fn` every frame |
| `vh.keyDown(vk)`, `vh.keyPressed(vk)` | A key held, or pressed this frame (a virtual-key code) |
| `vh.spawnVehicle(model, at, heading)` | A new vehicle by name (`"banshee"`) or key, or null. The key has to be a BigInt, as `vh.modelKey` gives it. It takes a few frames |
| `vh.modelKey(name)` | The game's 64-bit key of a model name, as a BigInt |
| `vh.log(text)`, `vh.notify(text)` | A line in `ViceHook.log`, a message on screen |

An entity is `{a, b}`, its two 64-bit halves as BigInts. Keep it and pass it back as it is.

`vh.native` checks the call. A name it doesn't know throws, and so does the wrong number of arguments:

```text
ViceJS: argc.js: a tick failed, so it is stopped: TypeError: CLOCK::SET_CLOCK_TIME takes 4 arguments, not 3
```

A native that takes a hash takes a number or a name. Since 0.40.0, it also takes a model's 64-bit key as a BigInt, as
`vh.modelKey` gives it. Don't give a model by its name there: a name becomes a 32-bit hash, and that is not a model.

A native that takes a raw 64-bit value takes a number or a BigInt, and one that returns it gives a BigInt. The
[natives page](wiki/natives.md) says how to look a native up.

## TypeScript

`SDK\js\vh.d.ts` (in the release zip) has `vh` and every native in `natives.h`, with their argument and result types.
You need Node, and TypeScript from `npm install -g typescript`.

1. Make a folder for your script outside the mods folder. Put `my-script.ts` and a copy of `vh.d.ts` in it.
2. Save this beside them as `tsconfig.json`:

   ```json
   {
     "compilerOptions": { "target": "ES2020", "strict": true, "noEmitOnError": true, "outDir": "." },
     "files": ["my-script.ts", "vh.d.ts"]
   }
   ```
3. Run `tsc -p .` in that folder. It makes `my-script.js`.
4. Copy `my-script.js` to `mods\js\`.

`examples/js` has the example above as a `.ts` file with its `tsconfig.json`. When a native's name is wrong or it gets the
wrong arguments, `tsc` says so before the game ever runs it:

```text
bad.ts(2,4): error TS2554: Expected 3 arguments, but got 2.
```

## Limits

- Scripts can't read or write files, open connections or start programs: QuickJS has no calls for those, and ViceJS
  adds none.
- No `import` between files yet: each file is a script on its own.
- There's no `setTimeout`, `console` or `require`. Count frames in a tick, and use `vh.log`.
- You can't pass text to a native. Only a `Hash` argument takes a string.
- Nothing stops a script that never gives the frame back. A loop without an end hangs the game.
- All the scripts together can use 256 MB of memory.
- `vh.native` and `vh.spawnVehicle` work in a tick (and at the top of the file, as it starts).
