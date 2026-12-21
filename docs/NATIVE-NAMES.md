# How a native gets its name

GTA VI has about 6,800 natives. The game does not tell us their names, only a number for each. The names in ViceHook's table come from the ScriptHook VI NativeDB. A name there that nobody has checked is marked `guide`. This page is about the names ViceHook added or checked itself.

## What counts as evidence

A name needs two kinds, and one of them has to be code, scripts or a game run. A `VI_` name can rest on a game run alone, because it says what the native did when we ran it.

- **Layout.** The game keeps its natives sorted by name. A native's place tells us what its name sorts like, and a name that does not sort there is wrong.
- **Code.** What the native's own code does: what it reads, what it writes, what it calls.
- **Scripts.** How the game's scripts call it, and which natives they call next to it.
- **Game.** What happened when we ran it in the game.

Layout alone is never enough.

## Confidence

- `verified-descriptive`: we ran it in the game and checked what it does. The name is ours, and it starts with `VI_`.
- `inferred-high`: the evidence agrees and part of it is a game run.
- `inferred-medium`: the evidence agrees but nothing was run in the game.

A name that turns out wrong gets changed. The old `_0x` name keeps working, and so does any name a plugin used before.

## Where the names come from

Some are names GTA V already used for a native that does the same thing here. Some come from Kerosene's research notes, and the table says so. The rest are ours. We do not copy anyone's code, and the table has no addresses.

## The list

Every name added this way is in `data/native-names.json`, with its confidence and its evidence. The natives page on the project site shows them.

## Adding a name

1. Run it in the game, or read its code and its scripts.
2. Add an entry to `data/native-names.json` with two kinds of evidence.
3. Run `python tools/nativenames.py check`. It fails on a name with one kind of evidence, on a confidence that does not fit the evidence, and on an address in the text.
4. Open a pull request.
