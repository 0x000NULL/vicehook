# Call tracer: see which natives the game uses

The call tracer logs the calls the game's own scripts make to its functions (natives). Use it to find out which native does a thing, and what arguments the game gives it.

You run it from [the console](console.md#open-it). The console only shows a short answer. The calls go to `ViceTrace.log`, next to `ViceHook.dll`. You can read that file while the game runs. Calls from ViceHook and from plugins are left out.

| Command | What it does | Since |
|---|---|---|
| `trace count [SECONDS]` | Counts the calls to every native | 0.2.0 |
| `trace NAME`, `trace PREFIX*`, `trace 0xID` | Logs the calls to those natives | 0.2.0 |
| `trace find VALUE...` | Logs every call that has one of those values in it | 0.4.0 |
| `trace` | Says what runs now | 0.2.0 |
| `untrace` | Stops it | 0.2.0 |

## Find the native for something you see

Say you want to know which natives the game uses when a door opens.

1. Stand at the door and type `trace count 10`. Close the console.
2. Do nothing for 10 seconds. A notice tells you when the count is done.
3. Type `trace count 10` again and open the door this time.
4. Open `ViceTrace.log` and compare the two lists. The natives that are only in the second one are the ones to look at.
5. Type `trace NAME` with one of those names, open the door again, then type `untrace`.
6. The log now has each call with its arguments.

Then try the native yourself with [a console call](console.md#call-a-native).

## trace count

It counts for 10 seconds unless you give a number, from 1 to 300. The console says `counting calls to N natives for 10 s`. The list in the log starts with the native that was called most:

```text
[15:31:24.666] count over 15.1 s: 81351 calls by game scripts to 263 natives (ours left out)
[15:31:24.666]        13345       881.4/s  _0x5E0BCBEB228DF00B
[15:31:24.666]        10289       679.6/s  _0xAE4D2A87E110B846
```

A name that starts with `_0x` is a native nobody has a name for yet. You can trace it by its id: `trace 0x5E0BCBEB228DF00B`.

A new count stops a trace that is running. To stop a count early, type `untrace`. It prints what it has so far.

## trace

Give it one or more names, a start of a name with `*`, or an id:

```text
> trace VI_CREATE_* VI_GIVE_ITEM_TO_PED_ASYNC
tracing 4 natives (+4) into ViceTrace.log
tracing 5 natives (+1) into ViceTrace.log
> untrace
stopped tracing 5 natives; totals are in ViceTrace.log
```

In the log:

```text
[08:19:25.149] trace on: VI_CREATE_*
[08:28:46.434] thread 6  VI_CREATE_PED_ASYNC(0xFBF1DAE41545B75D, (-3251.50, -6554.24, 4.60), 0, true, false, true, 0, 0x89945FA43D00FBCE, -15793149, true, entity 0:fab8216a0, 36845) -> 0xD30C40A08  task type 0x50C400F33D4A0D55
[07:02:46.524] trace off: TASK_COWER called 0 times, 0 distinct calls logged
```

- `thread 6` is the script thread that made the call.
- After `->` is the result.
- `*arg1 = ...` at the end is what a pointer argument points to after the call, the first 4 values. That's how you see what a native filled in. Since 0.10.0.
- `task type` comes after natives whose name has `_ASYNC` in it.

The same call with the same arguments is logged once. For a pointer argument the 4 values count and the address doesn't.

Limits:

- 40 different calls per native. The last one ends with `[no more distinct calls logged for this native]`. Type `untrace` and trace again for more.
- 1,000 natives at once. The console says how many it skipped.
- It can't trace while a count runs: `a count is running; untrace first`.

## trace find

Use it when you know a value and not the native. The value can be a model hash, a text label's hash or an item id:

```text
trace find 0xD39F75A7
```

It answers `watching N natives for 1 values into ViceTrace.log`. The log then has every call with that value and where it was:

```text
[20:29:17.789] find arg0  thread 7  _0x9F423A432B425A7F(1900224111) -> 0x00000000
[20:29:38.984] find *arg0=D39F75A7  thread 7  _ITEMDATABASE_IS_KEY_VALID(0x0000000D315C9C28, 0) -> true
```

| It says | The value was |
|---|---|
| `arg0` | The first argument |
| `*arg0=...` | In memory, where the first argument points |
| `ret` | The result |

- Values are decimal, or hex with `0x`. You can give more than one.
- `trace find @ids.txt` reads the values from a file next to `ViceHook.dll`, with spaces or line breaks between them.
- It only compares 32 bits: the low half of a 64 bit value.
- It logs 6,000 lines at most, and each list of arguments once per native.
- It stops a trace that is running. `untrace` ends it with `find off: N calls logged`.

A small number like 1 or 5 matches almost every native, so search for a hash or an id.

## What it can't see

- Calls the game makes inside its own code, not from a script.
- Natives your game version doesn't have. The answer counts them as skipped.
- The first call before you type `trace`. Some things only happen while a save loads.

To trace from the start, put the `trace` line in [a file ViceHook runs](console.md#run-lines-from-a-file).

A C++ plugin can watch one native itself with [nativeWatch](cpp-scripts-and-natives.md#watch-the-games-own-calls).
