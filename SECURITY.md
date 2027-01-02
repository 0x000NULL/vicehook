# Report a security problem

Please don't open a public issue for a security problem. Others could use it before there's a fix.

## Where to report it

1. Open [a private report](https://github.com/0x000NULL/vicehook/security/advisories/new). You need a free GitHub account.
   You can also get there from the **Security** tab of this repository, with **Report a vulnerability**.
2. Fill in the title and the description, and send it. It isn't public.

## What to put in it

- Your ViceHook version. It's in the first line of `ViceHook.log`.
- What somebody could do with the problem, and what they need for it. For example, a mod that the player has to install.
- The steps to see it, one by one, and a small example if you have one.
- Your launcher and your Windows version, if they matter.
- Whether it's already public somewhere, with the link.

Please try [the newest release](https://github.com/0x000NULL/vicehook/releases/latest) first. Fixes only go into new
releases. Leave out game files.

## What belongs here

- A Lua mod that gets at files outside its own folder or starts a program.
- A file that runs code when ViceHook or ViceMenu only reads it.
- Anything else that lets somebody do something on a player's PC that they shouldn't be able to do.

An `.asi` or `.dll` mod is a program, and it can do anything a program on your PC can do. That alone isn't a security
problem in ViceHook. Only install mods you trust.

A crash, or a mod that doesn't work, is a normal [issue](https://github.com/0x000NULL/vicehook/issues/new/choose).
[Report a bug](docs/wiki/report-a-bug.md) says what to send. Not sure which one it is? Use the private report.
