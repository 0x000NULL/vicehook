#!/usr/bin/env python3
"""Sums up in-game self-test runs: strict, accepted (with the reason), failed, and flaky across runs.

    python tools/runsummary.py RUN [RUN ...]

Each RUN is a results folder holding the run's ViceHook.log and, when it took pictures, shotcheck.txt (what
tools/shotcheck.py printed). A check that passed in one run and failed in another is flaky and is listed apart, not
counted as a pass. Exits with the number of checks that failed in every run plus the flaky ones.

A run that could not test something says "selftest SETUP: WHAT (WHY)", or "selftest INFO: WHAT SETUP (WHY)". WHAT is a
check's name, or the part of its name before a ":". Passed in the other runs, such a check is listed as not tested and
doesn't count against the runs. Never tested in any run, it failed.

    python tools/runsummary.py selftest
"""
import os
import re
import sys

LINE = re.compile(r"selftest (PASS|FAIL) \[(strict|accepted: [^\]]*)\]: (.*)$")
OLD = re.compile(r"selftest (PASS|FAIL): (.*)$")  # before the strict/accepted tag: counted as strict
SETUP = re.compile(r"selftest (?:SETUP:? *(.*)|INFO: ([^(]*\bSETUP \(.*))$")  # the lines SETUPS in tools/live.py takes


def name_of(rest):
    """A check line is WHAT (DETAIL), and either can hold brackets: the detail is the last balanced group."""
    rest = rest.rstrip()
    if not rest.endswith(")"):
        return rest
    depth = 0
    for i in range(len(rest) - 1, -1, -1):
        depth += {")": 1, "(": -1}.get(rest[i], 0)
        if depth == 0:
            return rest[:i].rstrip() if i > 0 else rest
    return rest
SHOT = re.compile(r"shot (PASS|FAIL) (\S+): (?:\[(accepted: [^\]]*)\] )?(.*)$")


def read_run(folder):
    """{check: (passed, rule)} for one run, its "done" line and the names it could not test (SETUP). A check run more
    than once keeps its worst result."""
    out, setups = {}, set()
    path = os.path.join(folder, "ViceHook.log")
    text = open(path, encoding="utf-8", errors="replace").read() if os.path.exists(path) else ""
    for line in text.splitlines():
        m = SETUP.search(line)
        if m:
            setups.add(name_of(m.group(1)) if m.group(2) is None else name_of(m.group(2)).removesuffix("SETUP").rstrip())
            continue
        m = LINE.search(line)
        if m:
            ok, rule, what = m.group(1) == "PASS", m.group(2), name_of(m.group(3))
        else:
            m = OLD.search(line)
            if not m:
                continue
            ok, rule, what = m.group(1) == "PASS", "strict", name_of(m.group(2))
        if what not in out or not ok:
            out[what] = (ok and out.get(what, (True,))[0], rule)
    path = os.path.join(folder, "shotcheck.txt")
    for line in open(path, encoding="utf-8").read().splitlines() if os.path.exists(path) else []:
        m = SHOT.match(line.strip())
        if m:
            what = f"picture {m.group(2)}: {m.group(4).split(' (')[0]}"
            ok = m.group(1) == "PASS"
            if what not in out or not ok:
                out[what] = (ok, m.group(3) or "strict")
    done = [l for l in text.splitlines() if "selftest: done" in l]
    return out, done[-1].split("] ", 1)[-1] if done else "no 'selftest: done' line", setups


def covers(setup, check):
    return check == setup or check.startswith(setup + ":")


def summary(runs):
    """The lines of the summary and the number that count against it."""
    results = [read_run(r) for r in runs]
    names = sorted({n for r, _, _ in results for n in r})
    strict, accepted, failed, flaky, untested = [], [], [], [], []
    for s in sorted({s for _, _, setups in results for s in setups}):
        k = sum(s in setups for _, _, setups in results)
        if k == len(results) or not any(covers(s, n) for n in names):
            failed.append(f"{s}: not tested in {k} of {len(results)} runs")
    for n in names:
        seen = [r[n] for r, _, _ in results if n in r]
        oks = {ok for ok, _ in seen}
        missing = [setups for r, _, setups in results if n not in r]
        if missing and all(any(covers(s, n) for s in setups) for setups in missing):
            if oks == {True}:
                untested.append(f"{n}: not tested in {len(missing)} of {len(results)} runs")
            else:
                flaky.append(f"{n}: " + ", ".join("pass" if ok else "FAIL" for ok, _ in seen))
        elif missing:
            flaky.append(f"{n}: ran in {len(seen)} of {len(results)} runs")
        elif oks == {True, False}:
            flaky.append(f"{n}: " + ", ".join("pass" if ok else "FAIL" for ok, _ in seen))
        elif oks == {False}:
            failed.append(n)
        elif any(rule != "strict" for _, rule in seen):
            accepted.append(f"{n} [{next(rule for _, rule in seen if rule != 'strict')}]")
        else:
            strict.append(n)
    lines = [f"runs: {len(runs)}"] + [f"  {os.path.basename(os.path.normpath(r))}: {d}" for r, (_, d, _) in zip(runs, results)]
    lines.append(f"strict: {len(strict)} passed in every run")
    lines.append(f"accepted: {len(accepted)} passed in every run under a looser rule")
    lines += [f"  {a}" for a in accepted]
    lines.append(f"failed: {len(failed)} in every run")
    lines += [f"  {f}" for f in failed]
    lines.append(f"flaky: {len(flaky)} (not the same in every run)")
    lines += [f"  {f}" for f in flaky]
    lines.append(f"not tested: {len(untested)} in some runs (SETUP), passed in the others")
    lines += [f"  {u}" for u in untested]
    return lines, len(failed) + len(flaky)


def selftest():
    import tempfile
    with tempfile.TemporaryDirectory() as d:
        a, b = os.path.join(d, "a"), os.path.join(d, "b")
        os.makedirs(a), os.makedirs(b)
        common = ("[t] selftest PASS [strict]: one (x)\n"
                  "[t] selftest PASS [accepted: no pad here]: two (y)\n"
                  "[t] selftest FAIL [strict]: three (z)\n"
                  "[t] selftest PASS: old style (w)\n"
                  "[t] selftest FAIL [strict]: row 1 (Player) opens (now Player / God (mode)) (x (y))\n")
        open(os.path.join(a, "ViceHook.log"), "w").write(common + "[t] selftest PASS [strict]: four (v)\n"
                                                          "[t] selftest: done: 4 PASS (1 accepted), 1 FAIL\n")
        open(os.path.join(b, "ViceHook.log"), "w").write(common + "[t] selftest FAIL [strict]: four (v)\n")
        open(os.path.join(a, "shotcheck.txt"), "w").write("shot PASS keys-main: the menu box (40.0% drawn)\n")
        for run in (a, b):
            open(os.path.join(run, "shotcheck.txt"), "a").write("shot PASS car: [accepted: a scene] middle (spread 40)\n")
        lines, bad = summary([a, b])

        def case(first, second, shots=""):
            """The lines and the count for two runs with these log lines; the pictures are the second run's."""
            runs = [tempfile.mkdtemp(dir=d) for _ in range(2)]
            for run, log in zip(runs, (first, second)):
                with open(os.path.join(run, "ViceHook.log"), "w") as f:
                    f.write("".join(f"[t] selftest {line}\n" for line in log))
            with open(os.path.join(runs[1], "shotcheck.txt"), "w") as f:
                f.write(shots)
            out, count = summary(runs)
            return "\n".join(out[3:]), count
        shot = "shot PASS car: a scene (spread 40)\n"
        once = case(["INFO: garage SETUP (no ground (yet))", "SETUP: picture car (50 m away)"], ["PASS [strict]: garage: saved (x)"], shot)
        never = case(["INFO: garage SETUP (no ground)"], ["INFO: garage SETUP (no ground)"])
        apart = case(["INFO: garage SETUP (no ground)"], ["SETUP: garage: saved (too near)"])
        broke = case(["INFO: garage SETUP (no ground)"], ["FAIL [strict]: garage: saved (x)"])
        lost = case(["INFO: garage SETUP (no ground)", "INFO: the pair (after SETUP (once))"], [], shot)
    text = "\n".join(lines)
    checks = (("  row 1 (Player) opens" in text, "a name with brackets keeps them; the detail is the last group"),
              (bad == 4, "failed in every run and flaky count against it (three, row 1, four, the picture in one run only)"),
              ("strict: 2 passed" in text, "strict passes counted, an old untagged line as strict"),
              ("two [accepted: no pad here]" in text and "picture car: middle [accepted: a scene]" in text,
               "an accepted check keeps its reason, a picture's too"),
              ("four: pass, FAIL" in text and "picture keys-main: the menu box: ran in 1 of 2" in text,
               "a check that differs between runs is flaky, so is one that ran in only one"),
              ("no 'selftest: done' line" in text, "a run that never finished says so"),
              (once[1] == 0 and "not tested: 2 " in once[0] and "  garage: saved: not tested in 1 of 2 runs" in once[0]
               and "  picture car: a scene: not tested in 1 of 2 runs" in once[0], "SETUP in one run, PASS in the other: not tested"),
              (never[1] == 1 and "failed: 1 in every run\n  garage: not tested in 2 of 2 runs" in never[0], "SETUP in every run: failed"),
              (apart[1] == 2 and "garage: saved: not tested in 1 of 2" in apart[0], "SETUP in every run under two names: failed"),
              (broke[1] == 1 and "  garage: saved: FAIL" in broke[0] and "not tested: 0" in broke[0], "a FAIL stays one beside a SETUP"),
              (lost[1] == 2 and "picture car: a scene: ran in 1 of 2 runs" in lost[0] and "the pair" not in lost[0],
               "a missing picture with no SETUP line still counts"))
    for ok, what in checks:
        print(("pass " if ok else "FAIL ") + what)
    return 0 if all(ok for ok, _ in checks) else 1


if __name__ == "__main__":
    if sys.argv[1:] == ["selftest"]:
        sys.exit(selftest())
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    lines, bad = summary(sys.argv[1:])
    print("\n".join(lines))
    sys.exit(min(bad, 100))
