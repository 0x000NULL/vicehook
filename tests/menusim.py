"""ViceMenu's nearest NPC options, run in vhsim, the plugin simulator, with no game (sdk/sim/README.md).

  python tests/menusim.py VHSIM VICEMENU
      VHSIM is vhsim.exe and VICEMENU is ViceMenu.asi, both from the build.

Each option gets a hotkey in a ViceMenu.ini of its own, in a temporary folder. The hotkey is pressed, and the script reads
what ViceMenu asked the game for. The simulator has no peds, so this checks the question, not the answer.
It exits with 0 when all is well, 1 with a FAIL line when not and 2 without the two paths.
"""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

OPTIONS = ("Play as the nearest NPC", "Wear the nearest NPC's look", "Attack the nearest ped", "Recruit the nearest NPC")
CALL = re.compile(r"native PED::GET_CLOSEST_PED\((.*)\)")
# x and y, z, the radius as bits (30 m), two flags, the pointer, four flags. The first call has the last flag, for people on
# any task, such as running away. It finds no one here, so the second one is for people on their default task.
WANT = [["0", "0", "1106247680", "1", "1", None, "0", "0", "0", last] for last in "10"]


def ask(vhsim, menu, option):
    """The arguments of each GET_CLOSEST_PED call that the option makes, and the whole output."""
    with tempfile.TemporaryDirectory() as tmp:
        asi = pathlib.Path(tmp) / "ViceMenu.asi"
        shutil.copy(menu, asi)
        asi.with_suffix(".ini").write_bytes(("[hotkeys]\r\nF9=%s\r\n" % option).encode())
        run = subprocess.run([vhsim, str(asi), "--result", "PLAYER_PED_ID=7,9", "--ticks", "5",
                              "--key", "F9", "--ticks", "3"], capture_output=True, text=True, errors="replace", timeout=120)
        return [c.split(", ") for c in CALL.findall(run.stdout)], run.stdout + run.stderr


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    vhsim, menu = (str(pathlib.Path(a).resolve()) for a in sys.argv[1:])
    failed = 0
    for option in OPTIONS:
        calls, out = ask(vhsim, menu, option)
        good = [[None if w is None else g for w, g in zip(WANT[0], c)] for c in calls] == WANT
        print("%s: %s: asked %s" % ("PASS" if good else "FAIL", option, calls or "nothing"))
        if not calls:
            print(out[-2000:])
        failed += not good
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
