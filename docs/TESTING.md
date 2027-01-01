# Testing

What checks ViceHook before a release, and which setups nothing checks yet.

## Every push (CI, no game)

CI builds everything and runs the tests in `.github/workflows/build.yml`. [BUILDING.md](BUILDING.md#offline-tests)
has how to run them yourself. The ones about loading:

- `earlyhost`: ViceHook.dll loaded before the game exists, the way VODKA and larp load it. ViceHook scans the
  layer's own exe, finds it isn't the game and waits; then it gets a made-up game image. It must keep running, log,
  and write no `ViceHook-crash.txt`. CI also runs it on 0.26.0's ViceHook.dll, which crashed there (#87), and that
  run must fail.
- `earlyhost beside VISE`: the same with VISE's core loaded first, built from VISE's source.
- `loadertest`: the optional loader (`xinput1_4.dll` and the other proxy names) under a host that imports it.
- `installtest`: the installer on made-up folder trees, on Windows, Linux and macOS.

## Before you push: one command

```
pwsh tools/check.ps1
```

It builds Release, then runs every check that needs no game and no network, many at a time. You get one line per
check, then the failing lines. Each check's log is in `build\check`. It needs PowerShell 7, and Node and Rust for the
checks that use them.

- `-Only luatest,abi` runs these only. `-NoBuild` uses the build you have.
- `-Quick` runs only what the files you changed since `origin/main` could break. The list that says which is
  `$breaks` in the script. A file it doesn't know runs everything.
- When every check passed and nothing is uncommitted, it writes a stamp for that tree, in `vh-checked` in the
  repository's `.git` folder. All worktrees share it. The next run on the same tree says so and stops. `-Force` runs
  it again. With `-Only`, `-Quick` or `-NoBuild` there is no stamp, and none when a check skipped a part (the
  clipboard check does on a locked desktop).

These stay in CI only, because they download something or need Linux: `earlyhost` on 0.26.0 and beside VISE, the
Rust template, the Zig and TypeScript examples, the installer on Linux and macOS, and the test-mod action.

A new check in `build.yml` goes in the list in `tools/check.ps1` too.

`doccheck` has one rule about timing. The commit that sets a new version in `src/core.cpp` can't have a `Since next`
in it, and neither can the tag. Work merged after that commit and before the tag can say `Since next`. So tag the
release commit itself (`tools/release.ps1 X.Y.Z -Publish -Commit <SHA>`). To release a later commit, run
`python tools/doccheck.py since-next X.Y.Z` and commit it first.

## Every release (in game)

Before a release is published, its own files run in the game, two fresh boots per setup:

| Setup | Layer |
|---|---|
| ViceHook's self-test, no ViceMenu | larp |
| The same with Kerosene beside it | larp |
| ViceMenu's full self-test | larp |
| 23 named parts of ViceHook's self-test, in a row (items, shop, awards, clothing, ammo, camera, weapon wheel, plugin reload) | larp |
| ViceHook's self-test, no ViceMenu | VODKA 0.8.1 |

A run fails on any FAIL line, on a result that differs between the two boots, and on any `ViceHook-crash.txt` it
leaves behind. A release goes out only when every run is clean, or when every failed check is a named
[known issue](#known-issues-in-a-release). A crash file always holds it back.

A `SETUP` line means a check could not be tested, for example because the test car was gone. It is not a pass and not a
FAIL. A named part that ended in SETUP counts as failed, so run it again. In the other setups the pass record lists the
line. If the same check could not be tested in both runs, it counts as failed there too.

The pass record names the parts that ran and the parts left out. Only a version before 0.29 may leave parts out, since
it lacks the functions they test.

VODKA can't draw on a Remote Desktop session. With no frame, the game's own hang watchdog ends it after 30 s: an
access violation writing address 0 at the game image's +0x2215C35. That looks like a crash but says nothing about
ViceHook. So on Remote Desktop the VODKA setup is not run. A release can still go out then,
but only when the other four setups are clean or have only named known issues, and the installer commit's message says
VODKA wasn't run and why. `-PassWaived` never covers a setup that ran and failed. Only `-KnownIssues` can, check by check.

## Which setup is checked by what

"untested" means no check covers it today. Those are the setups most likely to break without anyone noticing.

| Setup | larp | VODKA 0.8.1 | VIctory-NVIDIA |
|---|---|---|---|
| Loaded before the game | CI `earlyhost` | CI `earlyhost` | untested (loads ViceHook after the game) |
| ViceHook alone, no menu | release pass | release pass | untested (last full run: 0.20.0, [COMPAT.md](COMPAT.md)) |
| With ViceMenu | release pass | untested | untested (last full run: 0.20.0) |
| With Kerosene | release pass | untested | untested |
| VISE beside it, no game | CI `earlyhost beside VISE` | CI `earlyhost beside VISE` | CI `earlyhost beside VISE` |
| VISE beside it, in game | untested (the installer skips a layer with VISE) | untested | untested |
| On Wine or Proton (Linux) | untested in game; CI `installtest` covers the installer only | untested | untested |

The other layers in [COMPAT.md](COMPAT.md) (GIMZZY's build, Nerr, darner, foxhound) have no check of their own.
Reports from players on them are welcome.

## Crash reports

A crash a player reports gets a check that fails on the build with the crash and passes on the fix, before the fix
ships. It's a CI test when it can run without the game, else a self-test part in the release pass. The release
note's line for the fix names the check.

## Known issues in a release

The release pass boots the game twice in each of its six setups: ViceHook alone, with Kerosene, with ViceMenu, a list
of ViceHookTest parts, the pause menu part, and VODKA. A release with failed checks can still go out, if each one is a
known issue:

1. Put the exact name of every failed check under a `## Known issues` heading in the draft's text on GitHub. A name
   anywhere else in the text doesn't count. A failed part is `part <name>`.
2. Run `pwsh tools/release.ps1 <version> -Finish -Pass <file> -KnownIssues "<check>|<check>"` with the same names,
   all in one string with a `|` between them.

A check that failed in one of the two runs counts the same as one that failed in both. The pass record has the names, on
its `failed check (1 of 2 runs): <name>` lines.

These always stop the release, named or not:

- a crash, or a crash file
- a run that did not reach its end, a setup with fewer than two runs, or a setup that is missing (`-PassWaived` lets only VODKA
  be left out)
- a changed real save folder
- a DLL, an `.asi`, `install.ps1` or `vh.ps1` that is not signed (`vicerpf_mods.dll` is not checked here, the installer has its SHA-256)
- a failed part that is not in `$olderParts` in `tools/release.ps1`. Those are `shop`, `shopkeep`, `shopreload`,
  `worn`, `body`, `massreload`, `pipe` and `helpers`. Every other part tests a headline feature, and a new part counts
  as one until it is added there.

The script knows headline features only in the parts setup. For a failed check in another setup, you decide if it breaks
a headline feature or a save before you name it.
