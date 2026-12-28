"""Tests ViceMenu's Plugins page while plugins add pages and take them out.

  python tests/pluginpages.py build/Release build/vhsim

Runs tests/pluginpages.cpp in the plugin simulator (sdk/sim), with no game. That plugin loads the built ViceMenu.asi
beside it. "menu: used" in the transcript is an item ViceMenu used for the player.
"""
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile

F9, UP, DOWN, ENTER, BACK = "0x78", "0x26", "0x28", "0x0D", "0x08"
MORE, SWAP = "0x7C", "0x7D"  # F13 and F14, which the plugin listens for
END = "0x87"  # F24, bound to nothing: what is drawn after it is the screen at the end
MANY = 1000  # enough that ViceMenu's list of pages has to grow and move, and under ViceHook's limit of 1,024
GONE = "This page is gone (the plugin was reloaded)"


def run(release, sim, first, more, keys):
    """The transcript of a run."""
    with tempfile.TemporaryDirectory() as d:
        shutil.copy(os.path.join(release, "ViceMenu.asi"), d)
        with open(os.path.join(d, "ViceMenu.ini"), "w", encoding="utf-8") as f:
            f.write("[hotkeys]\nF9 = Plugins (page)\n")
        cmd = [os.path.join(sim, "vhsim.exe"), os.path.join(release, "pluginpages.asi"), "--ticks", "10"]
        for k in keys + [END]:
            cmd += ["--key", k]
        env = dict(os.environ, PAGES_MENU=os.path.join(d, "ViceMenu.asi"), PAGES_FIRST=str(first), PAGES_MORE=str(more))
        p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=60, env=env)
        if p.returncode:
            raise SystemExit("pluginpages: vhsim gave %d: %s" % (p.returncode, (p.stdout + p.stderr)[-400:]))
        return p.stdout


def seen(out):
    """(title of the page on the screen at the end, its first row, the items used)"""
    texts = re.findall(r"text: (.+)", out[out.rindex("key 135"):])
    at = texts.index("VICEMENU") if "VICEMENU" in texts else len(texts)
    title, _, row = (texts[at + 1:] + ["", "", ""])[:3]  # between them: "1 / 400"
    return title, row, re.findall(r'menu: used "(.+)"', out)


CASES = [  # what, pages before ViceMenu, pages F13 adds, keys, what is seen
    ("%d pages there when ViceMenu starts: all listed" % MANY, MANY, 0, [F9], ("Plugins", "Page 1 round 0", [])),
    ("and the last one opens and works", MANY, 0, [F9, UP, ENTER, ENTER],
     ("Page %d round 0" % MANY, "Go", ["Page %d round 0/Go" % MANY])),
    ("%d pages added later: all listed" % MANY, 0, MANY, [F9, MORE], ("Plugins", "Page 1 round 0", [])),
    ("added while the player is in one: they stay in it", 1, MANY, [F9, ENTER, MORE, ENTER],
     ("Page 1 round 0", "Go", ["Page 1 round 0/Go"])),
    ("the first of two swapped while it's open: gone, and Enter uses nothing", 2, 0, [F9, ENTER, SWAP, ENTER],
     ("Plugins", GONE, [])),
    ("the second of two swapped while it's open: gone, and Enter uses nothing", 2, 0, [F9, DOWN, ENTER, SWAP, ENTER],
     ("Plugins", GONE, [])),
    ("swapped again and again: still gone", 2, 0, [F9, ENTER] + [SWAP] * 5 + [ENTER], ("Plugins", GONE, [])),
    ("Back from it shows the new pages, and each opens its own", 2, 0, [F9, ENTER, SWAP, SWAP, BACK, ENTER, ENTER],
     ("Page 1 round 2", "Go", ["Page 1 round 2/Go"])),
    ("the second one too", 2, 0, [F9, ENTER, SWAP, SWAP, BACK, DOWN, ENTER, ENTER],
     ("Page 2 round 2", "Go", ["Page 2 round 2/Go"])),
]

if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        outs = list(pool.map(lambda c: run(sys.argv[1], sys.argv[2], *c[1:4]), CASES))
    failed = 0
    for (what, _, _, _, want), out in zip(CASES, outs):
        got = seen(out)
        failed += got != want
        print("%s %s%s" % ("pass" if got == want else "FAIL", what, "" if got == want else ": %s, not %s" % (got, want)))
    print("pluginpages: %d passed, %d failed" % (len(CASES) - failed, failed))
    sys.exit(failed > 0)
