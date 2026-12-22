"""Keeps the save safe around the test parts "pausesave" and "pausesave2" (tests/vhtest.cpp, docs/BUILDING.md).

The parts pick Save in the pause menu, so they may only run on a copy of a save, in a test home of its own.

  python tests/pausesave.py prepare --source SAVE --results DIR [--like DIR1]
      before the game starts: writes the SHA-256 of every file of SAVE to DIR/source.json and copies SAVE to DIR/save.
      Start the game from that copy. SAVE is the folder that holds larp-data. --like: SAVE must also be as it was for DIR1.
  python tests/pausesave.py check --source SAVE --results DIR --home HOME --mods MODS --log LOG --state STATE
      once the game is up: SAVE must still be the same, and the save folder that ViceHook.log names must be inside HOME.
      STATE is the run script's file about the game that is up. It must name DIR/save and a start after prepare.
      Then it writes MODS/vh-pausesave.txt, which the parts ask for before they press anything.
  python tests/pausesave.py after --source SAVE --results DIR --mods MODS
      after the game has closed: SAVE must still be the same. Moves the saves the part kept to DIR/slots.
  python tests/pausesave.py passed --source SAVE --results DIR --state STATE --live LIVE --part PART --want N
      last, and only once the game has closed (STATE is gone): reads the part's lines from the folder live-*-PART in LIVE that
      was written since check. Only exactly N PASS and 0 FAIL, with no SETUP line and SAVE still the same, writes
      DIR/passed.txt. A second boot starts only with that file.
  python tests/pausesave.py selftest

It exits with 0 when all is well, 1 with a FAIL line when SAVE changed or the part failed, and 2 with a SETUP line when the
run must not go on.
It never writes to SAVE, never starts or stops the game and presses nothing.
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import sys
import tempfile
import time

WORD = "vh-pausesave.txt"  # beside the plugin
KEPT = "vh-pausesave"      # the folder the part copies its saves to, beside the plugin
CHECKED = "checked.txt"    # in the results folder, once check was happy
PASSED = "passed.txt"      # in the results folder, only after a pass
DONE = re.compile(r"selftest: done\b.*?: (\d+) PASS \((\d+) accepted\), (\d+) FAIL")
FAILED = re.compile(r"(?:selftest|live) FAIL\b")
# ViceHook.log's line about the save folder: "... from FOLDER to COPY", "... from FOLDER" or "...; the saves are at FOLDER"
FOLDER = re.compile(r"save backup: .*?(?:, from|the saves are at) (.+?[\\/]saves)(?: to .+)?\s*$")


class Setup(Exception):
    pass


class Failed(Exception):
    pass


class Changed(Failed):
    pass


def hashes(folder):
    """{path below FOLDER: SHA-256} of every file in it."""
    out = {}

    def stop(e):
        raise Setup("can't read %s: %s" % (folder, e))

    for root, _, names in os.walk(folder, onerror=stop):
        for n in names:
            p = os.path.join(root, n)
            h = hashlib.sha256()
            with open(p, "rb") as f:
                for b in iter(lambda: f.read(1 << 20), b""):
                    h.update(b)
            out[os.path.relpath(p, folder).replace("\\", "/")] = h.hexdigest()
    return out


def real(path):
    return os.path.normcase(os.path.realpath(path))


def inside(path, folder):
    """PATH is below FOLDER, links and junctions followed."""
    p, f = real(path), real(folder)
    try:
        return p != f and os.path.commonpath([p, f]) == f
    except ValueError:  # another drive
        return False


def apart(source, **folders):
    """No folder of FOLDERS is SAVE, inside it or around it. Each command asks this before it writes, moves or removes a file."""
    for what, folder in folders.items():
        if real(folder) == real(source) or inside(folder, source) or inside(source, folder):
            raise Setup("the %s folder and the source save overlap: %s and %s" % (what, folder, source))


def same_source(source, results):
    try:
        with open(os.path.join(results, "source.json"), encoding="utf-8") as f:
            was = json.load(f)
    except (OSError, ValueError) as e:
        raise Setup("no hashes from prepare: %s" % e)
    now = hashes(source)
    if now != was:
        names = sorted(k for k in set(now) | set(was) if now.get(k) != was.get(k))
        raise Changed("the source save changed: %s" % ", ".join(names[:8]))
    return len(now)


def prepare(source, results, like=None):
    copy = os.path.join(results, "save")
    apart(source, results=results)
    if not os.path.isdir(os.path.join(source, "larp-data")):
        raise Setup("%s holds no larp-data" % source)
    if os.path.exists(copy):
        raise Setup("%s is there already: use a new results folder" % copy)
    if like:
        same_source(source, like)
    was = hashes(source)
    if not any("/SARC" in "/" + k for k in was):
        raise Setup("%s holds no story save" % source)
    os.makedirs(results, exist_ok=True)
    shutil.copytree(source, copy)
    if hashes(copy) != was:
        raise Setup("the copy is not the same as the source")
    with open(os.path.join(results, "source.json"), "w", encoding="utf-8") as f:
        json.dump(was, f, indent=1, sort_keys=True)
    print("pausesave: %d files copied to %s" % (len(was), copy))


def saves_in(log):
    """The save folder that the last such line of ViceHook.log names, or None."""
    found = None
    with open(log, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = FOLDER.search(line)
            if m:
                found = m.group(1)
    return found


def our_game(state, results):
    """The game that is up was started from this run's copy, after it was made. Another run's game must not be used."""
    try:
        with open(state, encoding="utf-8-sig", errors="replace") as f:
            s = json.load(f)
        backup, started = s["backup"], datetime.datetime.fromisoformat(s["started"]).timestamp()
    except (OSError, ValueError, KeyError, TypeError) as e:
        raise Setup("no game of this run is up: %s" % e)
    if real(backup) != real(os.path.join(results, "save")):
        raise Setup("the game that is up was started from %s, not from this run's copy" % backup)
    if started < int(os.path.getmtime(os.path.join(results, "source.json"))):  # its time has whole seconds
        raise Setup("the game that is up was started at %s, before this run's copy was made" % s["started"])


def check(source, results, home, mods, log, state, wait=60.0):
    word, checked = os.path.join(mods, WORD), os.path.join(results, CHECKED)
    apart(source, mods=mods, results=results)
    for old in (word, checked):
        if os.path.exists(old):
            os.remove(old)  # an older run's: without the word file the part stops
    apart(source, home=home)
    if not os.path.isdir(mods):
        raise Setup("no mods folder %s" % mods)
    files = same_source(source, results)
    our_game(state, results)
    end = time.time() + wait
    while True:  # the backup runs on a thread of its own
        saves = saves_in(log) if os.path.exists(log) else None
        if saves or time.time() >= end:
            break
        time.sleep(1)
    if not saves:
        raise Setup("ViceHook.log names no save folder: [saves] backup must be on")
    if not os.path.isdir(saves):
        raise Setup("the save folder %s is not there" % saves)
    if not inside(saves, home):
        raise Setup("the game's save folder %s is not inside the test home %s" % (saves, home))
    if os.path.isdir(os.path.join(mods, KEPT)):
        shutil.rmtree(os.path.join(mods, KEPT))
    with open(word, "w", encoding="utf-8") as f:
        f.write("home=%s\nsaves=%s\n" % (os.path.abspath(home), saves))
    with open(checked, "w", encoding="utf-8") as f:
        f.write("%s\n" % saves)
    print("pausesave: the source's %d files are the same, the game saves to %s" % (files, saves))


def after(source, results, mods):
    word, kept, slots = os.path.join(mods, WORD), os.path.join(mods, KEPT), os.path.join(results, "slots")
    apart(source, results=results)
    try:
        apart(source, mods=mods)
        if os.path.exists(word):
            os.remove(word)
        if os.path.isdir(kept):  # before the hashes: a FAIL must not lose them
            shutil.copytree(kept, slots, dirs_exist_ok=True)
            shutil.rmtree(kept)
            for name in sorted(hashes(slots)):
                print("pausesave: kept slots/%s" % name)
    finally:  # and trouble with them must not hide a changed source
        print("pausesave: the source's %d files are the same" % same_source(source, results))


def passed(source, results, state, live, part, want):
    ok, checked = os.path.join(results, PASSED), os.path.join(results, CHECKED)
    apart(source, results=results)
    if os.path.exists(ok):
        os.remove(ok)
    same_source(source, results)
    if os.path.exists(state):
        raise Setup("the game has not closed: %s is still there" % state)
    if not os.path.exists(checked):
        raise Setup("the part was not run: check did not pass")
    since = os.path.getmtime(checked)
    runs = []
    for n in sorted(os.listdir(live)):
        lines = os.path.join(live, n, "lines.txt")
        if re.fullmatch(r"live-\d+-\d+-" + re.escape(part), n) and os.path.exists(lines) and os.path.getmtime(lines) >= since:
            runs.append(n)
    if len(runs) != 1:
        raise Setup("%d results of the part %s since check, not 1" % (len(runs), part))
    with open(os.path.join(live, runs[0], "lines.txt"), encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()
    try:
        with open(os.path.join(live, runs[0], "result.json"), encoding="utf-8") as f:
            res = json.load(f)
        verdict, ended = res["verdict"], res["ended"]
    except (OSError, ValueError, KeyError, TypeError) as e:
        raise Setup("%s has no result to read: %s" % (runs[0], e))
    # FAIL comes before SETUP: a run that has both has failed
    failed = [x for x in lines if FAILED.search(x)]
    if failed:
        raise Failed("%s: %s" % (part, failed[0]))
    # a picture has no region to compare, so its FAIL only says that it never came
    setup = [x for x in lines if "SETUP" in x or "shot FAIL" in x]
    if setup:
        raise Setup("%s: %s" % (part, setup[0]))
    done = [m.groups() for m in map(DONE.search, lines) if m]
    if not done:
        raise Failed("%s has no done line" % part)
    got = tuple(map(int, done[-1]))
    if got == (0, 0, 0):
        raise Setup("%s checked nothing" % part)
    if len(done) != 1 or got != (want, 0, 0):
        raise Failed("%s: %d PASS (%d accepted), %d FAIL in %d done lines, not %d PASS (0 accepted), 0 FAIL in 1"
                     % ((part,) + got + (len(done), want)))
    if verdict != "PASS" or ended:
        raise Failed("%s: the run script says %s%s" % (part, verdict, ", and the game ended" if ended else ""))
    with open(ok, "w", encoding="utf-8") as f:
        f.write("%s: %d PASS, 0 FAIL, from %s\n" % (part, want, runs[0]))
    print("pausesave: %s passed, %d PASS, 0 FAIL, no SETUP line, from %s" % (part, want, runs[0]))


def run(fn, *a, **k):
    try:
        fn(*a, **k)
        return 0
    except Failed as e:
        print("FAIL pausesave: %s" % e)
        return 1
    except (Setup, OSError, shutil.Error) as e:
        print("SETUP pausesave: %s" % e)
        return 2


def selftest():
    bad = []

    def want(what, got, expected):
        print("%s %s" % ("PASS" if got == expected else "FAIL", what))
        if got != expected:
            bad.append(what)

    def put(path, text):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)

    with tempfile.TemporaryDirectory() as t:
        j = lambda *p: os.path.join(t, *p)
        slot = os.path.join("larp-data", "7952987A", "saves", "1", "SARC0015~a", "v1", "0")
        source, home, mods, log = j("source"), j("home"), j("mods"), j("mods", "ViceHook.log")
        put(j("source", slot), "a save")
        put(j("empty", "larp-data", "x"), "no story save")
        os.makedirs(mods)
        want("prepare copies the save", run(prepare, source, j("r1")), 0)
        want("the copy is the same", hashes(j("r1", "save")) == hashes(source), True)
        want("prepare refuses a results folder that has a copy", run(prepare, source, j("r1")), 2)
        want("prepare refuses a folder with no larp-data", run(prepare, home, j("r2")), 2)
        want("prepare refuses a save with no story save", run(prepare, j("empty"), j("r2")), 2)
        want("prepare refuses results inside the source", run(prepare, source, j("source", "r")), 2)
        want("nothing was written to the source", list(hashes(source)), [slot.replace("\\", "/")])

        def overlap(fn, *a):
            try:
                fn(*a)
            except Setup as e:
                return "overlap" in str(e)
            return False

        for how, f in (("inside", j("source", "larp-data")), ("around", t), ("the same as", source)):
            for what, a in (("prepare refuses results", (prepare, source, f)),
                            ("check refuses a home", (check, source, j("r1"), f, mods, log, j("none"), 0)),
                            ("check refuses a mods folder", (check, source, j("r1"), home, f, log, j("none"), 0)),
                            ("check refuses results", (check, source, f, home, mods, log, j("none"), 0)),
                            ("after refuses a mods folder", (after, source, j("r1"), f)),
                            ("after refuses results", (after, source, f, mods)),
                            ("passed refuses results", (passed, source, f, j("none"), j("live"), "pausesave", 9))):
                want("%s %s the source" % (what, how), overlap(*a), True)
        want("the source is still the same then", hashes(source) == hashes(j("r1", "save")), True)

        shutil.copytree(j("r1", "save", "larp-data"), j("home", "data"))
        saves = j("home", "data", "7952987A", "saves")
        state = j("live", "state.json")

        def up(copy, ago=0):  # the run script's file: a game started from COPY
            put(state, json.dumps({"backup": copy, "started": time.strftime("%Y-%m-%dT%H:%M:%S", time.localtime(time.time() - ago))}))

        go = lambda: run(check, source, j("r1"), home, mods, log, state, wait=0)
        want("check stops with no game up", go(), 2)
        up(j("r1", "save"))
        want("check stops with no log", go(), 2)
        put(log, "[1] save backup: off, backup=0 in ViceHook.ini\n")
        want("check stops when the log names no folder", go(), 2)
        for line in ("complete: 1 save in 3 ms, from %s to " + j("backups", "a to b"),
                     "complete, nothing new since x: 1 save in 3 ms, from %s", "no copy made, disk full; the saves are at %s"):
            put(log, "[1] save backup: " + line % saves + "\n[2] another line\n")
            want("check reads the folder from: " + line.split(",")[0].split(":")[0], go(), 0)
        up(j("other", "save"))
        want("check stops on a game started from another save", go(), 2)
        want("and the part's file is gone then", os.path.exists(j("mods", WORD)), False)
        up(j("r1", "save"), ago=60)
        want("check stops on a game started before the copy was made", go(), 2)
        put(state, "{")
        want("check stops on a state file it can't read", go(), 2)
        up(j("r1", "save"))
        want("check goes on with this run's game", go(), 0)
        with open(j("mods", WORD), encoding="utf-8") as f:
            want("the part's file names the home and the saves", f.read(), "home=%s\nsaves=%s\n" % (os.path.abspath(home), saves))
        put(log, "[1] save backup: complete: 1 save in 3 ms, from %s to x\n" % j("source", "larp-data", "7952987A", "saves"))
        want("check stops when the game saves outside the home", go(), 2)
        want("and the part's file is gone", os.path.exists(j("mods", WORD)), False)
        shutil.copytree(j("home", "data"), j("home2", "data"))
        put(log, "[1] save backup: complete: 1 save in 3 ms, from %s to x\n" % j("home2", "data", "7952987A", "saves"))
        want("a folder whose name only starts like the home's is outside", go(), 2)
        put(log, "[1] save backup: complete: 1 save in 3 ms, from %s to x\n" % saves)
        want("check stops when the source is inside the home", run(check, home, j("r1"), home, mods, log, state, wait=0), 2)

        put(j("mods", KEPT, "own", "SARC0001~b", "v1", "0"), "kept")
        want("check clears what an older run kept", (go(), os.path.exists(j("mods", KEPT))), (0, False))
        put(j("mods", KEPT, "own", "SARC0001~b", "v1", "0"), "kept")
        want("after passes on the same source", run(after, source, j("r1"), mods), 0)
        want("after moves the kept saves", (list(hashes(j("r1", "slots"))), os.path.exists(j("mods", KEPT)), os.path.exists(j("mods", WORD))),
             (["own/SARC0001~b/v1/0"], False, False))
        put(j("source", slot), "A save")
        want("check fails on a changed source", go(), 1)
        want("after fails on a changed source", run(after, source, j("r1"), mods), 1)
        put(j("source", slot), "a save")
        put(j("mods", KEPT, "own", "SARC0001~b", "v1", "0"), "kept")
        shutil.copytree(j("r1"), j("r3"), ignore=shutil.ignore_patterns("slots"))
        put(j("r3", "slots"), "a file in the way")
        want("after stops when the kept saves can't be moved", run(after, source, j("r3"), mods), 2)
        want("and leaves them where they are", os.path.isfile(j("mods", KEPT, "own", "SARC0001~b", "v1", "0")), True)
        put(j("source", "larp-data", "new"), "x")
        want("after fails on a changed source also then", run(after, source, j("r3"), mods), 1)
        want("after fails on a new file in the source", run(after, source, j("r1"), mods), 1)
        want("check stops with no hashes", run(check, source, j("r9"), home, mods, log, state, wait=0), 2)

        res = j("p1")
        run(prepare, source, res)
        want("prepare takes a source that is like the first boot's", run(prepare, source, j("p2"), res), 0)
        os.remove(state)

        def part(name, *lines, verdict="PASS", ended=False, age=1):
            d = j("live", name)
            put(os.path.join(d, "lines.txt"), "".join("[1] %s\n" % x for x in lines))
            put(os.path.join(d, "result.json"), json.dumps({"verdict": verdict, "ended": ended}))
            os.utime(os.path.join(d, "lines.txt"), (made + age, made + age))

        def gate():
            got = run(passed, source, res, state, j("live"), "pausesave", 9)
            return got, os.path.exists(os.path.join(res, PASSED))

        made = time.time()
        one, nine = "live-20261222-120000-pausesave", "selftest: done (part): 9 PASS (0 accepted), 0 FAIL"
        part(one, nine)
        want("passed stops when check did not pass", gate(), (2, False))
        shutil.rmtree(j("live", one))
        put(os.path.join(res, CHECKED), "x")
        os.utime(os.path.join(res, CHECKED), (made, made))
        want("passed stops with no result", gate(), (2, False))
        part("live-20261222-110000-pausesave", nine, age=-5)
        part("live-20261222-130000-pausesave2", nine)
        want("passed takes no older run and no other part", gate(), (2, False))
        part(one, "selftest PASS [strict]: x", nine)
        want("passed wants the exact count", gate(), (0, True))
        for what, lines, k, code in (
                ("a SETUP line", ("selftest SETUP: pausesave: x", nine), {}, 2),
                ("a FAIL line after the done line", (nine, "selftest FAIL [strict]: homeguard"), {}, 1),
                ("a FAIL line beside a SETUP line", ("selftest SETUP: pausesave: x", "selftest FAIL [strict]: y", nine), {}, 1),
                ("a picture that never came", ("shot FAIL pausesave-01: the picture was asked for and never came", nine), {"verdict": "FAIL"}, 2),
                ("8 PASS", ("selftest: done (part): 8 PASS (0 accepted), 0 FAIL",), {}, 1),
                ("10 PASS", ("selftest: done (part): 10 PASS (0 accepted), 0 FAIL",), {}, 1),
                ("an accepted check", ("selftest: done (part): 9 PASS (1 accepted), 0 FAIL",), {}, 1),
                ("0 PASS and 0 FAIL", ("selftest: done (part): 0 PASS (0 accepted), 0 FAIL",), {}, 2),
                ("two done lines", (nine, nine), {}, 1),
                ("no done line", ("selftest PASS [strict]: x",), {"verdict": "NO DONE LINE"}, 1),
                ("a game that ended", (nine,), {"ended": True}, 1),
                ("another verdict", (nine,), {"verdict": "GAME ENDED"}, 1)):
            part(one, *lines, **k)
            want("passed refuses " + what, gate(), (code, False))
        part(one, nine)
        part("live-20261222-140000-pausesave", nine)
        want("passed refuses two runs of the part", gate(), (2, False))
        shutil.rmtree(j("live", "live-20261222-140000-pausesave"))
        up(j("p1", "save"))
        want("passed stops while the game is still up", gate(), (2, False))
        os.remove(state)
        want("passed again with one", gate(), (0, True))
        put(j("source", "larp-data", "new"), "y")
        want("passed fails on a changed source, and its old file is gone", gate(), (1, False))
        want("prepare fails on a source that changed since the first boot", run(prepare, source, j("p3"), res), 1)
        want("and copies nothing", os.path.exists(j("p3")), False)
    print("pausesave selftest: %s" % ("%d failed" % len(bad) if bad else "all passed"))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name, needs in (("prepare", ()), ("check", ("home", "mods", "log", "state")), ("after", ("mods",)),
                        ("passed", ("state", "live", "part", "want"))):
        p = sub.add_parser(name)
        for a in ("source", "results") + needs:
            p.add_argument("--" + a, required=True, type=int if a == "want" else str)
        if name == "prepare":
            p.add_argument("--like")
    sub.add_parser("selftest")
    a = ap.parse_args()
    if a.cmd == "selftest":
        return selftest()
    if a.cmd == "prepare":
        return run(prepare, a.source, a.results, a.like)
    if a.cmd == "check":
        return run(check, a.source, a.results, a.home, a.mods, a.log, a.state)
    if a.cmd == "passed":
        return run(passed, a.source, a.results, a.state, a.live, a.part, a.want)
    return run(after, a.source, a.results, a.mods)


if __name__ == "__main__":
    sys.exit(main())
