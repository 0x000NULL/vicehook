# Testing

What checks ViceHook before a release, and which setups nothing checks yet.

## Every push (CI, no game)

CI builds everything and runs the tests in `.github/workflows/build.yml`. [CONTRIBUTING.md](../CONTRIBUTING.md) lists
how to run them yourself. The ones about loading:

- `earlyhost`: ViceHook.dll loaded before the game exists, the way VODKA and larp load it. ViceHook scans the
  layer's own exe, finds it isn't the game and waits; then it gets a made-up game image. It must keep running, log,
  and write no `ViceHook-crash.txt`. CI also runs it on 0.26.0's ViceHook.dll, which crashed there (#87), and that
  run must fail.
- `earlyhost beside VISE`: the same with VISE's core loaded first, built from VISE's source.
- `loadertest`: the optional loader (`xinput1_4.dll` and the other proxy names) under a host that imports it.
- `installtest`: the installer on made-up folder trees, on Windows, Linux and macOS.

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
leaves behind. A release goes out only when every run is clean.
The pass record names the parts that ran and the parts left out. Only a version before 0.29 may leave parts out, since
it lacks the functions they test.

VODKA can't draw on a Remote Desktop session. With no frame, the game's own hang watchdog ends it after 30 s: an
access violation writing address 0 at the game image's +0x2215C35. That looks like a crash but says nothing about
ViceHook. So on Remote Desktop the VODKA setup is not run. A release can still go out then,
but only when the other four setups are clean, and the installer commit's message says VODKA wasn't run and why.
A setup that ran and failed always holds the release back.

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
