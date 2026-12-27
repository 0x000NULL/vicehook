# Contributing to ViceHook

Fixes, features, translations and docs are all welcome. You don't need the game to build ViceHook or to run its
checks. I run your change in the game myself.

Looking for something small? Try the
[good first issues](https://github.com/0x000NULL/vicehook/issues?q=is%3Aissue+is%3Aopen+label%3A%22good+first+issue%22).

## 1. Get the tools

You need Windows and these:

- Visual Studio 2022 with "Desktop development with C++"
- CMake 3.21 or newer
- Python 3
- PowerShell 7
- Node.js and Rust, for the checks that use them

## 2. Get the code

Fork the repository on GitHub, then:

```
git clone https://github.com/YOUR-NAME/vicehook
cd vicehook
git switch -c my-change
```

## 3. Change it and run the check

```
pwsh tools/check.ps1
```

This builds ViceHook and runs every test that needs no game. You get one line per test. When one fails, its log is in
`build\check`. While you work, `pwsh tools/check.ps1 -Quick` runs only what your change could break.

A translation or a docs change needs only Python:

```
python tools/langcheck.py
python tools/wiki.py check
```

[Change ViceHook](docs/wiki/change-vicehook.md) says where things are and which rules the code follows. Read the part
about what you're changing.

## 4. Open the pull request

Push your branch and open a pull request against `main`. Say what it changes, why, and what you tried. If you
couldn't try it in the game, say that. It's fine.

- One topic per pull request.
- For something big, open an issue or ask in the [Discord server](https://discord.gg/JMUHz5CDF3) first. Someone may
  already be on it.
- Leave `CHANGELOG.md` alone. I write the line for your change.
- Pull requests made with an AI coding agent are fine. Say so in the text.
- On your first pull request, GitHub's checks wait until I start them.

## What I do

I review it, rebase it, write the changelog line and test it in the game. You stay the author of your commits. If
something has to change, I'll say what, or fix it myself if it's small.

## Bugs and questions

Use the bug report form, and attach the whole `ViceHook.log`. Questions go in the
[Discord server](https://discord.gg/JMUHz5CDF3).

Your code goes in under the repository's [MIT licence](LICENSE).
