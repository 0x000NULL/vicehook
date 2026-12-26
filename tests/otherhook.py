"""Tests what ViceMenu tells a Lua mod and the player when the running ViceHook.dll is another project's.

  python tests/otherhook.py build/Release build/vhsim

Runs the built ViceMenu.asi in the plugin simulator (sdk/sim), with no game. The simulator's stand-in ViceHook.dll
names no publisher, so to ViceMenu it is another project's. holdGamePad is taken out of it (vhsim's --without).
"""
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile

F9, DOWN, ENTER = "0x78", "0x28", "0x0D"
MODS = {
    "asks": ("", "local ok, why = vh.block_pad('a')\nvh.log('pad ' .. tostring(ok) .. ' ' .. tostring(why))\n"),
    "newer": ("name = Newer\nmin_vicehook = 200.0.0\n", "vh.log('newer ran')\n"),
}


def run(release, sim, downs):
    """The transcript with the row DOWNS below the top one opened on the Mods page."""
    with tempfile.TemporaryDirectory() as d:
        shutil.copy(os.path.join(release, "ViceMenu.asi"), d)
        with open(os.path.join(d, "ViceMenu.ini"), "w", encoding="utf-8") as f:
            f.write("[hotkeys]\nF9 = Mods (page)\n")
        for name, (manifest, script) in MODS.items():
            os.makedirs(os.path.join(d, "scripts", name))
            for file, text in (("manifest.ini", manifest), ("main.lua", script)):
                with open(os.path.join(d, "scripts", name, file), "w", encoding="utf-8") as f:
                    f.write(text)
        cmd = [os.path.join(sim, "vhsim.exe"), os.path.join(d, "ViceMenu.asi"), "--without", "holdGamePad", "--ticks", "10"]
        for key in [F9] + [DOWN] * downs + [ENTER]:
            cmd += ["--key", key]
        p = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=60)
        if p.returncode:
            raise SystemExit("otherhook: vhsim gave %d: %s" % (p.returncode, (p.stdout + p.stderr)[-400:]))
        return p.stdout


def main(release, sim):
    # Whether "Save backups" is above the mods depends on the PC, so the page is found by its title
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        outs = list(pool.map(lambda n: run(release, sim, n), (4, 5)))
    pages = [" ".join(re.findall(r"text: (.+)", o[o.rindex("key "):])) for o in outs]  # wrapped lines joined
    page = next((p for p in pages if p.startswith("VICEMENU Newer 1 / ")), "")
    out = outs[0]
    # The user's folder in the path is hidden, as in the zip for a bug report
    hook = os.path.join(os.path.abspath(sim), "ViceHook.dll")
    home = os.environ.get("USERPROFILE", "")
    if home and hook.lower().startswith(home.lower() + os.sep):
        hook = "%USERPROFILE%" + hook[len(home):]
    another = r"another ViceHook is running \(" + re.escape(hook) + r"\)"
    checks = [
        ("a missing function's reason names the file", re.search("pad nil " + another + ", and it doesn't have this", out, re.I)),
        ("a mod that needs a newer ViceHook doesn't run", "newer ran" not in out),
        ("its line of the load report names the file and has no advice",
         re.search(r"Refused  newer: it needs ViceHook 200\.0\.0 or newer, and " + another + r"\.\s*\n", out, re.I)),
        ("its page says so too", re.search(r"needs ViceHook 200\.0\.0", page)),
        ("its page doesn't say to update ours", "install.bat" not in page),
    ]
    failed = 0
    for what, ok in checks:
        failed += not ok
        print("%s %s" % ("pass" if ok else "FAIL", what))
    if failed:
        print("\n".join([l for l in out.splitlines() if "Lua" in l or "Refused" in l] + ["its page: " + (page or "not found")]))
    print("otherhook: %d passed, %d failed" % (len(checks) - failed, failed))
    return failed > 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    sys.exit(main(*sys.argv[1:]))
