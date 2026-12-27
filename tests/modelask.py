"""Tests the question ViceMenu asks before a model change, under a ViceHook.dll that can't refuse the pause menu's Save.

  python tests/modelask.py build/Release build/vhsim

Runs the built ViceMenu.asi in the plugin simulator (sdk/sim), with no game: as it is, and with holdPauseSave taken out of
the stand-in ViceHook.dll (vhsim's --without). "called spawnPed" in the transcript is a change that went ahead: the
stand-in spawns nothing, so the change ends there.
"""
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile

F4, F9, UP, DOWN, ENTER, BACK = "0x73", "0x78", "0x26", "0x28", "0x0D", "0x08"
END = "0x87"  # F24, bound to nothing: what is drawn after it is the screen at the end
FIRST_PED = [F9] + [DOWN] * 7 + [ENTER, ENTER]  # Change model, its first group of peds, the first ped there
ASKS, LIST = "Change model?", "Ambient women"
# Asks for the change in frames 5 and 15, and writes down what it got
MOD = """local n = 0
vh.on_frame(function()
  n = n + 1
  if n == 5 or n == 15 then vh.log("asker " .. n .. " " .. tostring(vh.change_model(vh.peds()[1].key))) end
end)
"""


def run(release, sim, steps, refuses, mod, said_yes=False):
    """The transcript of a run. STEPS: a string is a key, a number that many ticks."""
    with tempfile.TemporaryDirectory() as d:
        shutil.copy(os.path.join(release, "ViceMenu.asi"), d)
        with open(os.path.join(d, "ViceMenu.ini"), "w", encoding="utf-8") as f:
            f.write("[hotkeys]\nF9 = Change model (page)\n")
        if mod:
            os.makedirs(os.path.join(d, "scripts", "asker"))
            with open(os.path.join(d, "scripts", "asker", "main.lua"), "w", encoding="utf-8") as f:
                f.write(MOD)
        cmd = [os.path.join(sim, "vhsim.exe"), os.path.join(d, "ViceMenu.asi"), "--result", "PLAYER_PED_ID=7"]
        cmd += [] if refuses else ["--without", "holdPauseSave"]
        for s in steps + [END]:
            cmd += ["--ticks", str(s)] if isinstance(s, int) else ["--key", s]
        p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=60,
                           env=dict(os.environ, **({"VICEMENU_MODEL_RISK": "1"} if said_yes else {})))
        if p.returncode:
            raise SystemExit("modelask: vhsim gave %d: %s" % (p.returncode, (p.stdout + p.stderr)[-400:]))
        return p.stdout


def seen(out):
    """(title of the page on the screen at the end or "", changes that went ahead, what the mod got)"""
    titles = re.findall(r"text: VICEMENU\s+text: (.+)", out[out.rindex("key 135"):])
    return titles[-1].strip() if titles else "", out.count("called spawnPed"), re.findall(r"asker \d+ (\w+)", out)


CASES = [  # what, steps, ViceHook refuses that Save, with the mod, what is seen, a Yes given before Insert
    ("a ViceHook that refuses the Save: no question, the change goes ahead", FIRST_PED, True, False, (LIST, 1, [])),
    ("without it: the question, and no change yet", FIRST_PED, False, False, (ASKS, 0, [])),
    ("it opens on No: Enter changes nothing and goes back to the list", FIRST_PED + [ENTER], False, False, (LIST, 0, [])),
    ("Back is a No", FIRST_PED + [BACK], False, False, (LIST, 0, [])),
    ("a No counts once: the next change asks again", FIRST_PED + [ENTER, ENTER], False, False, (ASKS, 0, [])),
    ("Yes makes the change", FIRST_PED + [DOWN, ENTER], False, False, (LIST, 1, [])),
    ("a Yes counts for the run: the next change doesn't ask", FIRST_PED + [DOWN, ENTER, ENTER], False, False, (LIST, 2, [])),
    ("a Yes given before the plugins were loaded again still counts", FIRST_PED, False, False, (LIST, 1, []), True),
    ("F4 is a No: opened again, the menu shows the list", FIRST_PED + [F4, F4], False, False, (LIST, 0, [])),
    ("a Lua mod, a ViceHook that refuses the Save: no question", [30], True, True, ("", 2, ["false", "false"])),
    ("a Lua mod: false both times, and the question is up", [30], False, True, (ASKS, 0, ["false", "false"])),
    ("a Lua mod that asks twice while the question is up: a No still closes the menu", [30, ENTER], False, True,
     ("", 0, ["false", "false"])),
    ("a Lua mod asks once: after a No its next try gets false with no question", [6, ENTER, 30], False, True,
     ("", 0, ["false", "false"])),
    ("a Lua mod: a Yes makes its change and closes the menu, and its next one goes ahead", [6, DOWN, ENTER, 30], False, True,
     ("", 2, ["false", "false"])),
]

if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        outs = list(pool.map(lambda c: run(sys.argv[1], sys.argv[2], *c[1:4], *c[5:]), CASES))
    failed = 0
    for (what, _, _, _, want, *_), out in zip(CASES, outs):
        got = seen(out)
        failed += got != want
        print("%s %s%s" % ("pass" if got == want else "FAIL", what, "" if got == want else ": %s, not %s" % (got, want)))
    print("modelask: %d passed, %d failed" % (len(CASES) - failed, failed))
    sys.exit(failed > 0)
