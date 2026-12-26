# Worst Day in Vice City

A normal day, then everything goes wrong. It runs the six other mods one after the other with a camera and a title for
each, in about two minutes. Made for recording a video.

The order: Packed City, A Year in Vice City, Six Stars, Neon Night, Explosion Lab, Bad Hurricane.

## Install

You need ViceHook 0.32.0 or newer.

1. Copy the contents of `mod` to `scripts\worst-day` beside `ViceMenu.asi`.
2. Pick ViceMenu > Lua mods > Reload Lua mods.
3. Put in the other six mods too, then stand in an open street, look along it and press Page Up. Page Up again ends it.
4. Wait about 50 seconds. The people of Packed City are made first, where you can't see them. Then the day begins.

It has no file edit of its own. For the full show, make the ones of the other mods. The one of Packed City is left out here
because it needs about 76 GB of free space.

If you already put in the file edits of Bad Hurricane, Six Stars and Explosion Lab one by one, skip this. The result is the
same. If you only have one or two of them in, uninstall those first.

You need vicerpf 0.12.0 or newer. Close the game, then run:

```powershell
.\make-files.ps1 -Game "D:\Games\GTA VI" -Mods bad-hurricane,six-stars,explosion-lab -Out worst-day-files
vicerpf mod install "D:\Games\GTA VI" worst-day-files
```

The first time, also run `vicerpf mod loader`. The game needs it to open changed files. These commands are for VIctory.
With larp or darner, add `--layer larp` or `--layer darner` to every `vicerpf mod` command.

If PowerShell says vicerpf isn't recognized, run `$env:PATH += ";$env:LOCALAPPDATA\ViceHook\vicerpf"` and try again. It lasts until you
close the window.

If Windows refuses to run the script, put `powershell -ExecutionPolicy Bypass -File` in front of `.\make-files.ps1`. That only
counts for this one run.

## Uninstall

Delete `scripts\worst-day`. If you put in the file edits, close the game and run
`vicerpf mod uninstall "D:\Games\GTA VI" bad-hurricane-six-stars-explosion-lab`.

## What to change

- `ACTS` has the length, the title and the camera of each part. Take a line out to leave a part out.
- `END_TITLE` and `END_LINE` are the last card.
- Turn off "Move the camera" in the menu to play it yourself.

## Limits

- Tried in the game with ViceHook 0.32.0. It played from start to end twice, with the other six mods in.
- The game ran with the file edits as loose files. `vicerpf mod install` made the same files in a test folder, and
  `vicerpf mod uninstall` took them out again. We haven't started the game with them installed that way.
- Nothing can hurt you while it runs. You can turn that off in the menu. God mode from another mod is off after it.
- A mod that is not there is left out.
- The camera stays behind you and comes closer when a wall is in the way. A narrow place gives a tight picture, so pick
  an open one.
- It clears your wanted level at the end. Use a save you can go back to.
