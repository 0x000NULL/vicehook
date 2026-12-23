#!/usr/bin/env python3
"""Checks a job file for the second PC before it is queued: the setup faults that cost whole runs.

    python tools/jobcheck.py JOB.json [--home \\\\SECOND-PC\\GTA6] [--repo DIR]
    python tools/jobcheck.py selftest

Prints one line per finding, "ERROR: ..." (the run would test nothing, or the wrong thing) or "WARN: ..." (it may
still run), then "jobcheck: OK", "jobcheck: OK with N warnings" or "jobcheck: N errors". Exits 1 when there is an
error. --home is the second PC's GTA6 share, where the job's E:\\GTA6\\... paths are looked up; --repo is the local clone
the job's commit is checked in (this script's own clone by default, or a sibling vicerpf clone for a vicerpf job).

What it checks, each from a run lost on 2026-12-18:
- the fields the second PC reads: from, repo (vicehook or vicerpf), commit, run, layers, boots
- the job's name is new: no results\\NAME\\ and no NAME.done, .failed or .cancelled on the second PC. A started job's file is
  never removed or renamed (w12-b11022f was removed while it ran); to stop one, drop NAME.cancel beside it
- the commit is in the clone and pushed, as the second PC builds it from GitHub
- each part word (live.ps1 -Part, rt.ps1 and the C2 kit's -Word) is a part of the plugin at that commit, so a typo or
  a part another branch has doesn't run some other part or none
- the commit has the run script's tools: live.py with --specs (from 4ab0eea), or live.ps1 runs the share's copy
  instead (w5-6aad6c1 stopped with "unrecognized arguments: --specs" before that fallback)
- live.ps1: a run whose -HookIni differs from its start's boots again before the part; a run with none keeps the
  start's lines only with live.ps1 from 2026-12-18 17:00 on (w13b-5ed6eb1 lost its [vicerpf] lines that way)
- a part that needs vicerpf (atlas) gets ViceHook.ini [vicerpf] exe= and game=, and those paths are on the second PC
  (w13-5ed6eb1 had none: "vicerpf.exe not found")
- every E:\\GTA6\\... path the job names is on the second PC (its own build output aside), and no path is on this PC (H:).
  A Test-Path on layers\\live\\state.json is fine without the file: it is there only while a game is up, and a job asks for
  it after its stop. So is a --state with it for a script, when live.ps1 start comes earlier in the same command
- a -Loose folder holds one folder per mod: loose\\<mod>\\stream\\..., never loose\\stream\\... (w12-3ff6abb: the loader
  skipped loose\\stream\\vh_w12.ztd, so "pictureDictionaryLoad(vh_w12) -1")
- vicerpf's `mod loader` gets --from a loader file: without it, it downloads from GitHub, and the second PC holds a
  download for an OK (rel083-943d66f, 2026-12-20)
- a row has had fewer than 6 runs since 2026-12-21, 8 PM: over half of that week's 651 were past a row's sixth. The row is
  the start of the job's name (b54sw2-cd89e1a is b54). To go past 6, more_runs in the job says who allowed it and why
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

HOME = os.environ.get("JOBCHECK_HOME", "")  # the second PC's GTA6 share, e.g. \\SECOND-PC\GTA6
FIELDS = ("from", "repo", "commit", "run", "layers", "boots")
TAKES_ARG = {"others", "settle"}  # parts whose next word is theirs: a key to press, seconds to wait
SPECS_COMMIT = "4ab0eea"  # live.py: --specs, pictures checked before the verdict
NEEDS_VICERPF = {"atlas": "gameAtlas copies the game's font files out with vicerpf"}
LOOSE_KINDS = ("common", "platform", "audio", "g", "stream")  # what goes inside loose\<mod>\ (vicerpf mod pack --loose)
GAME_PATH = re.compile(r"[A-Za-z]:\\GTA6(?=[\\'\"|\s]|$)(?:\\[^'\"|\s]+)*")  # GTA6 itself, not GTA6-PS5
RUN_LIMIT, LIMIT_FROM = 6, 1797912000  # runs a row gets, counted from 2026-12-21 20:00 Pacific
STATE_ASKED = re.compile(r"Test-Path\s+(?:-(?:Literal)?Path\s+)?(['\"]?)E:\\GTA6\\layers\\live\\state\.json\1(?=[\s;,|)}]|$)", re.I)
STATE_GIVEN = re.compile(r"--state[\s=]\s*(['\"]?)E:\\GTA6\\layers\\live\\state\.json\1(?=[\s;,|)}]|$)", re.I)
LIVE_START = re.compile(r"live\.ps1'?\s+start\b", re.I)
ROW = re.compile(r"[a-z]\d+", re.I)
PLUGIN_FILE = {"ViceHookTest": "tests/vhtest.cpp", "ViceMenu": "menu/menu.cpp"}


def made(st):
    """When a folder was made: its other time moves whenever a file in it does. Windows has it as st_ctime before Python 3.12."""
    return getattr(st, "st_birthtime", st.st_ctime)


def without_live_state(line):
    """The line without the uses of live's state.json that are fine while no game is up."""
    line = STATE_ASKED.sub("", line)
    start = LIVE_START.search(line)
    return line[:start.end()] + STATE_GIVEN.sub("", line[start.end():]) if start else line


def run_lines(job):
    return job["run"] if isinstance(job.get("run"), list) else [job.get("run", "")]


def arg(line, name):
    """The value of -NAME in a PowerShell line, quoted or not."""
    m = re.search(r"-%s\s+(?:'([^']*)'|\"([^\"]*)\"|(\S+))" % name, line, re.I)
    return next((g for g in m.groups() if g is not None), "") if m else None


def git(repo, *args):
    p = subprocess.run(["git", "-C", repo] + list(args), capture_output=True, text=True)
    return p.returncode, p.stdout


# Offline jobs (kind "offline"): one command with no game, run by layers\offline.ps1 in runner\offline\<job>, at
# BelowNormal, under a time cap and a RAM figure. Only our own tools from the second PC's folders: no downloads, no game.
OFFLINE_RUN = re.compile(r"^&\s*'E:\\GTA6\\layers\\offline\.ps1'\s", re.I)
OFFLINE_HOMES = ("E:\\GTA6\\src\\", "E:\\GTA6\\research-scratch\\", "E:\\GTA6\\layers\\")
OFFLINE_PROGRAMS = re.compile(r"^(?:python|py|powershell(?:\.exe)?\s+(?:-\w+\s+)*-File|cargo\s+\S+.*--offline)\b", re.I)
DOWNLOADS = re.compile(r"\b(?:curl|wget|Invoke-WebRequest|Invoke-RestMethod|iwr|irm|Start-BitsTransfer|gh|"
                       r"git\s+(?:clone|fetch|pull|submodule)|pip3?\s+install|npm\s+(?:install|ci)|cargo\s+install)\b", re.I)
STARTS_GAME = re.compile(r"\b(?:rt\.ps1|live\.ps1|larp\.exe|vodka\.exe|victory|darner|game_scarlett\w*)\b", re.I)


def offline_findings(job, lines):
    """What's wrong with an offline job: its fields, and each run line's wrapper and command."""
    out = []
    for f in ("from", "repo", "run", "timeout_minutes", "ram_gb"):
        if f not in job:
            out.append("ERROR: an offline job needs %s (from, repo, run, timeout_minutes, ram_gb)" % f)
    if job.get("repo") not in ("vicehook", "vicerpf", "re-map"):
        out.append("ERROR: repo is %r: vicehook, vicerpf or re-map" % job.get("repo"))
    t, r = job.get("timeout_minutes"), job.get("ram_gb")
    if t is not None and not (isinstance(t, int) and 1 <= t <= 720):
        out.append("ERROR: timeout_minutes is %r: a whole number of minutes, 1 to 720" % t)
    if r is not None and not (isinstance(r, int) and 1 <= r <= 48):
        out.append("ERROR: ram_gb is %r: a whole number of GB, 1 to 48 (a game job beside it needs its own 45)" % r)
    for ln in lines:
        if not OFFLINE_RUN.search(ln):
            out.append("ERROR: an offline run line is & 'E:\\GTA6\\layers\\offline.ps1' -Job ... -Command '...', not %r" % ln[:80])
            continue
        cmd = arg(ln, "Command") or ""
        if not cmd:
            out.append("ERROR: no -Command in %r" % ln[:80])
            continue
        if DOWNLOADS.search(cmd) or (re.search(r"\bcargo\b", cmd, re.I) and "--offline" not in cmd):
            out.append("ERROR: %r downloads (or may): an offline job uses only what's on the second PC" % cmd[:80])
        if STARTS_GAME.search(cmd):
            out.append("ERROR: %r starts a game: that's a game job, not an offline one" % cmd[:80])
        program = cmd.split()[0].strip("'\"&") if cmd.split() else ""
        own = program.lower().startswith(tuple(h.lower() for h in OFFLINE_HOMES))
        if not own and not OFFLINE_PROGRAMS.search(cmd):
            out.append("ERROR: %r: an offline command runs python, powershell -File, cargo --offline or a program under "
                       "E:\\GTA6\\src, research-scratch or layers" % cmd[:80])
        for script in re.findall(r"-File\s+'?([^'\s]+)", cmd, re.I):
            if not script.lower().startswith(tuple(h.lower() for h in OFFLINE_HOMES)):
                out.append("ERROR: %s isn't under E:\\GTA6\\src, research-scratch or layers" % script)
    return out


def check(job_path, home=HOME, repo=None, git=git):
    """The findings for one job file: a list of "ERROR: ..." and "WARN: ..." lines."""
    out = []
    err = lambda s: out.append("ERROR: " + s)  # noqa: E731
    warn = lambda s: out.append("WARN: " + s)  # noqa: E731
    try:
        job = json.load(open(job_path, encoding="utf-8-sig"))
    except (OSError, ValueError) as e:
        return ["ERROR: not a job file (%s)" % e]
    name = os.path.splitext(os.path.basename(job_path))[0]
    if job.get("kind") == "offline":
        out += offline_findings(job, run_lines(job))
        if home and os.path.isdir(os.path.join(home, "runner")):
            jobs, results = os.path.join(home, "runner", "jobs"), os.path.join(home, "runner", "results")
            if os.path.isdir(os.path.join(results, name)) or any(
                    os.path.exists(os.path.join(jobs, name + m)) for m in (".done", ".failed", ".cancelled")):
                err("the name %s is taken: use a new name" % name)
        return out
    missing = [f for f in FIELDS if f not in job]
    if missing:
        err("missing " + ", ".join(missing) + " (the second PC reads from, repo, commit, run, layers, boots)")
    kind = job.get("repo")
    if kind not in ("vicehook", "vicerpf"):
        err("repo is %r: vicehook or vicerpf" % kind)
    lines = run_lines(job)
    text = "\n".join(lines + [str(f) for f in job.get("files", [])])

    # the name, on the second PC
    reachable = bool(home) and os.path.isdir(os.path.join(home, "runner"))
    if not reachable:
        warn("the second PC's share %s: its paths and the job's name aren't checked" %
             ("%s isn't reachable" % home if home else "isn't given (--home or JOBCHECK_HOME)"))
    if reachable:
        jobs, results = os.path.join(home, "runner", "jobs"), os.path.join(home, "runner", "results")
        used = [m for m in (".done", ".failed", ".cancelled") if os.path.exists(os.path.join(jobs, name + m))]
        if os.path.isdir(os.path.join(results, name)) or used:
            err("the name %s is taken (%s): a started job's file is never removed or renamed. To stop one, drop "
                "%s.cancel beside it; to run again, use a new name" % (name, ", ".join(used) or "results\\" + name, name))
        row = ROW.match(name)
        if row and os.path.isdir(results) and not str(job.get("more_runs") or "").strip():
            had = {e.name for e in os.scandir(results) if e.is_dir() and made(e.stat()) >= LIMIT_FROM}
            had |= {f[:-5] for f in os.listdir(jobs) if f.endswith(".json")}  # queued or running
            had = [ROW.match(h) for h in had - {name}]
            n = sum(bool(m) and m[0].lower() == row[0].lower() for m in had)
            if n >= RUN_LIMIT:
                err("%s has had %d runs, queued ones too, and a row gets %d: ship what works or park it. If it gets more, more_runs in the job "
                    "says who allowed it and why" % (row[0].upper(), n, RUN_LIMIT))

    # the commit, and what it holds
    commit, src = str(job.get("commit", "")), None
    if repo is None:
        here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        repo = here if kind != "vicerpf" else os.path.join(os.path.dirname(here), "vicerpf")
    if commit and git(repo, "rev-parse", "--verify", "--quiet", commit + "^{commit}")[0] == 0:
        src = commit
        if not git(repo, "branch", "-r", "--contains", commit)[1].strip():
            err("commit %s isn't on GitHub (no remote branch has it): the second PC fetches it from there" % commit)
    elif commit:
        warn("commit %s isn't in %s (git fetch?): its parts and tools aren't checked" % (commit, repo))

    live = [ln for ln in lines if re.search(r"live\.ps1'?\s+run\b", ln, re.I)]
    if src and kind == "vicehook":
        for ln in lines:
            words = arg(ln, "Part") if re.search(r"live\.ps1", ln, re.I) else arg(ln, "Word")
            if not words:
                continue
            plugin = arg(ln, "Plugin") or ("ViceHookTest" if re.search(r"live\.ps1|run\.ps1|-NoMenu", ln, re.I) else "ViceMenu")
            code = git(repo, "show", "%s:%s" % (src, PLUGIN_FILE.get(plugin, PLUGIN_FILE["ViceHookTest"])))[1]
            ws = re.split(r"[,\s]+", words.strip())
            for i, w in enumerate(ws):
                if i and ws[i - 1] in TAKES_ARG:
                    continue  # "others KEY", "settle N": the word after is the part's own, not a part
                if w and w not in ("default", "hold") and '"%s"' % w not in code and not (w in TAKES_ARG and '"%s ' % w in code):
                    err("part %r isn't in %s's %s at %s: the plugin would run another part or none"
                        % (w, plugin, PLUGIN_FILE.get(plugin, "?"), src))
        if live and git(repo, "merge-base", "--is-ancestor", SPECS_COMMIT, src)[0] != 0:
            warn("%s is older than %s, so its tools\\live.py has no --specs: live.ps1 runs the share's layers\\live.py "
                 "instead (from 2026-12-18 20:00 on); an older live.ps1 stops before the part" % (src, SPECS_COMMIT))

    # live.ps1's ViceHook.ini lines, start against run
    starts = [arg(ln, "HookIni") for ln in lines if re.search(r"live\.ps1'?\s+start\b", ln, re.I)]
    have = starts[-1] if starts else None
    for ln in live:
        want = arg(ln, "HookIni")
        if want is not None and want != (have or ""):
            warn("a run's -HookIni (%s) differs from its start's (%s): the game boots again first" % (want, have or "none"))
        elif want is None and have:
            warn("the run has no -HookIni after a start with one: live.ps1 keeps the start's lines from 2026-12-18 "
                 "17:00 on; an older one boots again without them (w13b-5ed6eb1)")
    for ln in lines:
        words = (arg(ln, "Part") or arg(ln, "Word") or "").split(",")
        for w in words:
            if w.strip() in NEEDS_VICERPF:
                ini = " ".join(x for x in [arg(l2, "HookIni") or "" for l2 in lines] if x)
                if not re.search(r"\[vicerpf\].*\bexe=", ini, re.I) or not re.search(r"\bgame=", ini, re.I):
                    err("part %s needs ViceHook.ini [vicerpf] exe= and game= (-HookIni '[vicerpf]|exe=...|game=...'): %s"
                        % (w.strip(), NEEDS_VICERPF[w.strip()]))

    # paths
    for p in sorted(set(GAME_PATH.findall("\n".join(map(without_live_state, text.split("\n")))))):
        if p[0].upper() != "E":
            err("%s is a path on this PC: the second PC's files are under E:\\GTA6" % p)
            continue
        rel = p[len("E:\\GTA6"):].lstrip("\\")
        if rel.lower().startswith(("src\\%s\\build" % kind, "src\\%s\\target" % kind, "layers\\results",
                                   "runner\\results\\" + name.lower())):
            continue  # the job's own build output and results, made by the job
        if reachable and not os.path.exists(os.path.join(home, rel)):
            err("%s isn't on the second PC" % p)

    # -Loose: one folder per mod
    for ln in lines:
        loose = arg(ln, "Loose")
        if not loose or not reachable:
            continue
        where = os.path.join(home, loose[len("E:\\GTA6"):].lstrip("\\")) if loose.upper().startswith("E:\\GTA6") else loose
        if os.path.isdir(where):
            for e in sorted(os.listdir(where)):
                if e.lower() in LOOSE_KINDS or os.path.isfile(os.path.join(where, e)):
                    err("-Loose %s has %s at its top: it goes to mods\\loose\\, and the loader reads "
                        "mods\\loose\\<mod>\\%s, so put it in a folder named for the mod" % (loose, e, e))

    # vicerpf mod loader: a download needs an OK on the second PC, so the loader comes from a file
    for ln in lines:
        if re.search(r"\bmod\s+loader\b", ln, re.I) and not re.search(r"--from\b", ln):
            err("'mod loader' without --from downloads the loader from GitHub, which the second PC holds for an OK: "
                "give it --from <a loader file on the second PC> (rel083-943d66f)")
    return out


# ---- selftest: today's job files, each against a the second PC share and a clone made here
def selftest():
    fails = []

    def expect(what, ok, detail=""):
        print("%s: %s%s" % ("PASS" if ok else "FAIL", what, " (%s)" % detail if detail else ""))
        if not ok:
            fails.append(what)

    # a stand-in clone: commit "new" holds parts sprite, atlas, lua, luau and live.py --specs; "old" lacks them
    code = {"new": 'kParts = {{"sprite", a}, {"atlas", b}, {"lua", c}, {"luau", d}, {"pipe", e}}; word.find("settle ");',
            "old": 'kParts = {{"sprite", a}, {"lua", c}, {"pipe", e}};'}
    pushed = {"new", "old"}

    def fake_git(repo, *a):
        if a[0] == "rev-parse":
            c = a[-1].split("^")[0]
            return (0, c) if c in code or c == "local" else (1, "")
        if a[0] == "branch":
            return 0, "origin/x" if a[-1] in pushed else ""
        if a[0] == "show":
            c, f = a[1].split(":")
            return 0, code.get(c, "") if f == "tests/vhtest.cpp" else ""
        if a[0] == "merge-base":
            return (0 if a[-1] == "new" else 1), ""
        return 1, ""
    code["local"] = code["new"]

    with tempfile.TemporaryDirectory() as tmp:
        home = os.path.join(tmp, "GTA6")
        for d in (r"runner\jobs", r"runner\results\w12-b11022f", r"layers", r"layers\loader", r"src\vicehook", r"src\vicerpf\target\release",
                  r"GTA6.Xbox.v1.0.2.1", r"research-scratch\c2-stream\loader", r"research-scratch\w12\loose\stream",
                  r"research-scratch\w12ok\loose\w12\stream"):
            os.makedirs(os.path.join(home, d))
        for f in (r"layers\live.ps1", r"layers\rt.ps1", r"src\vicerpf\target\release\vicerpf.exe", r"research-scratch\c2-stream\run.ps1",
                  r"research-scratch\c2-stream\loader\vicerpf_mods-5478185.dll",
                  r"research-scratch\w12\loose\stream\vh_w12.ztd", r"research-scratch\w12ok\loose\w12\stream\vh_w12.ztd",
                  r"layers\loader\vicerpf_mods-0.2.2.dll"):
            open(os.path.join(home, f), "w").close()
        open(os.path.join(home, r"runner\jobs\w12-b11022f.failed"), "w").close()

        def job(name, commit, run, **more):
            p = os.path.join(tmp, name + ".json")
            json.dump(dict({"from": "tester", "repo": "vicehook", "commit": commit, "run": run, "layers": "larp",
                            "boots": 1}, **more), open(p, "w"))
            return check(p, home, "repo", fake_git)

        def has(found, text):
            return any(text in f for f in found)
        live = r"& 'E:\GTA6\layers\live.ps1' "
        start = live + r"start -Bin 'E:\GTA6\src\vicehook\build\Release' -Repo 'E:\GTA6\src\vicehook' -Session pc2-runner"
        ini = r" -HookIni '[vicerpf]|exe=E:\GTA6\src\vicerpf\target\release\vicerpf.exe|game=E:\GTA6\GTA6.Xbox.v1.0.2.1'"
        c2 = (r"& 'E:\GTA6\research-scratch\c2-stream\run.ps1' -Layer larp -Vicerpf "
              r"'E:\GTA6\src\vicerpf\target\release\vicerpf.exe' -PadMs 500 -Loader "
              r"'E:\GTA6\research-scratch\c2-stream\loader\vicerpf_mods-5478185.dll' -Vh 'E:\GTA6\src\vicehook\build\Release' "
              r"-Name w12a -Loose '%s' -Word sprite")

        f = job("good-new", "new", [start + ini, live + "wait", live + "run -Part atlas -Session pc2-runner" + ini])
        expect("a good job has no findings", f == [], "; ".join(f))
        f = job("w13-5ed6eb1", "new", [start, live + "wait", live + "run -Part atlas -Session pc2-runner"])
        expect("w13-5ed6eb1: a part that needs vicerpf with no [vicerpf] lines", has(f, "ERROR: part atlas needs"), "; ".join(f))
        f = job("w13b-5ed6eb1", "new", [start + ini, live + "wait", live + "run -Part atlas -Minutes 10 -Session pc2-runner"])
        expect("w13b-5ed6eb1: -HookIni on start but not on run", has(f, "WARN: the run has no -HookIni"), "; ".join(f))
        f = job("w5-6aad6c1", "old", [start, live + "wait", live + "run -Part sprite -Session pc2-runner"])
        expect("w5-6aad6c1: a branch without live.py --specs", has(f, "older than 4ab0eea"), "; ".join(f))
        f = job("noluau", "old", [r"& 'E:\GTA6\layers\rt.ps1' -Layer larp -NoMenu -Word luau -Minutes 30"])
        expect("a part word the build doesn't have", has(f, "ERROR: part 'luau' isn't in ViceHookTest"), "; ".join(f))
        f = job("others-f5", "old", [r"& 'E:\GTA6\layers\rt.ps1' -Layer larp -NoMenu -Word 'others F5' -Minutes 30"])
        expect("others KEY: the key after others isn't read as a part", not has(f, "part 'F5'"), "; ".join(f))
        f = job("settle-1", "new", [r"& 'E:\GTA6\layers\rt.ps1' -Layer larp -NoMenu -Word 'sprite settle 1' -Minutes 30"])
        g = job("settle-old", "old", [r"& 'E:\GTA6\layers\rt.ps1' -Layer larp -NoMenu -Word 'sprite settle 1' -Minutes 30"])
        expect("settle N: found as \"settle \" with a space, and an error on a build without it",
               not has(f, "part 'settle'") and has(g, "part 'settle'"), "; ".join(f + g))
        f = job("w12-3ff6abb", "new", [c2 % r"E:\GTA6\research-scratch\w12\loose"])
        expect("w12-3ff6abb: a loose file not under a mod folder", has(f, "has stream at its top"), "; ".join(f))
        f = job("w12-7686a99", "new", [c2 % r"E:\GTA6\research-scratch\w12ok\loose"])
        expect("w12-7686a99: loose\\w12\\stream is right", f == [], "; ".join(f))
        f = job("w12-b11022f", "new", [c2 % r"E:\GTA6\research-scratch\w12ok\loose"])
        expect("w12-b11022f: a name already used (its file was removed mid-run)", has(f, "ERROR: the name w12-b11022f is taken"), "; ".join(f))
        for i in range(5):  # one of them still has its job file, which is one run and not two
            os.mkdir(os.path.join(home, r"runner\results\b99s%d-0000000" % i))
        open(os.path.join(home, r"runner\jobs\b99s0-0000000.json"), "w").close()
        f = job("b99x-1111111", "new", [start])
        expect("a row's sixth run is fine", not has(f, "has had"), "; ".join(f))
        open(os.path.join(home, r"runner\jobs\b99s6-0000000.json"), "w").close()  # queued, no results yet
        f = job("b99x-1111111", "new", [start])
        g = job("b99y-1111111", "new", [start], more_runs="the owner: one more after the timer fix")
        expect("a row's seventh run is refused, unless the job says who allowed it",
               has(f, "ERROR: B99 has had 6 runs") and not has(g, "has had"), "; ".join(f + g))
        f = job("b9-1111111", "new", [start])
        expect("another row's runs don't count", not has(f, "has had"), "; ".join(f))
        f = job("paths", "new", [start + r" -Extra 'E:\GTA6\research-scratch\nothere'", r"copy 'H:\GTA6\layers\x'"])
        g = job("own", "new", [start + r" -Out 'E:\GTA6\runner\results\own' -Ps5 'G:\GTA6-PS5\extracted (2)'"])
        expect("the job's own results folder and a GTA6-PS5 folder aren't faults (v30-9b238e7)", g == [], "; ".join(g))
        expect("a path that isn't on the second PC, and one on this PC", has(f, "nothere isn't on the second PC") and has(f, "a path on this PC"), "; ".join(f))
        state = r"E:\GTA6\layers\live\state.json"
        f = job("askstate", "new", [start, "if (Test-Path '%s') { 'the game is still up' }" % state])
        expect("a Test-Path on live's state.json is fine while no game is up", f == [], "; ".join(f))
        f = job("readstate", "new", [start, "if (Test-Path '%s') { 'up' }; Get-Content '%s'" % (state, state)])
        g = job("askother", "new", [start, r"if (Test-Path 'E:\GTA6\layers\live\state.json.old') { 1 }; if (Test-Path 'E:\GTA6\layers\nothere') { 1 }",
                                     r"Test-Path E:\GTA6\layers\live\state.json-old"])
        expect("reading it is still an error, and so is a Test-Path on another missing file",
               has(f, "state.json isn't on") and has(g, "state.json.old isn't on") and has(g, "state.json-old isn't on") and has(g, "nothere isn't on"), "; ".join(f + g))
        judge = "python 'E:\\GTA6\\layers\\live.ps1' first --state '%s' --out x"
        f = job("givestate", "new", [start + "; " + judge % state])
        expect("live's state.json as a script's --state is fine after a start in the same command", f == [], "; ".join(f))
        f = job("givefirst", "new", [judge % state + "; " + start])
        g = job("giveother", "new", [start, judge % state])
        h = job("givewrong", "new", [start + "; " + judge % (state + ".old") + "; python x --log '%s'" % state])
        expect("before the start, in another command, another file or another option: still an error",
               has(f, "state.json isn't on") and has(g, "state.json isn't on") and has(h, "state.json.old isn't on")
               and has(h, "state.json isn't on"), "; ".join(f + g + h))
        vr = r"& 'E:\GTA6\src\vicerpf\target\release\vicerpf.exe' mod loader --mods 'E:\GTA6\layers'"
        f = job("rel083-943d66f", "new", [vr + " --yes"])
        expect("rel083-943d66f: mod loader without --from downloads", has(f, "ERROR: 'mod loader' without --from"), "; ".join(f))
        f = job("loaderfrom", "new", [vr + r" --from 'E:\GTA6\layers\loader\vicerpf_mods-0.2.2.dll'"])
        expect("mod loader --from a file on the second PC is fine", f == [], "; ".join(f))
        f = job("local", "notpushed", [start])
        expect("a commit the clone doesn't have is a warning", has(f, "WARN: commit notpushed isn't in"), "; ".join(f))
        pushed.discard("new")
        f = job("unpushed", "new", [start])
        expect("a commit that isn't on GitHub", has(f, "isn't on GitHub"), "; ".join(f))
        def offline(name, command, **more):
            p = os.path.join(tmp, name + ".json")
            json.dump(dict({"kind": "offline", "from": "tester", "repo": "re-map", "timeout_minutes": 300, "ram_gb": 40,
                            "run": [r"& 'E:\GTA6\layers\offline.ps1' -Job %s -Minutes 300 -RamGb 40 -Command '%s'" % (name, command)]},
                            **more), open(p, "w"))
            return check(p, home, "repo", fake_git)
        ghidra = r"powershell -File E:\GTA6\research-scratch\re-map\tools\ghidra\build.ps1 -Mode analyze"
        f = offline("ghidra", ghidra)
        expect("an offline Ghidra run of our own script is fine", f == [], "; ".join(f))
        f = offline("java", r"E:\GTA6\research-scratch\re-map\jdk\bin\java.exe -jar x.jar")
        expect("a program under research-scratch (Temurin's java.exe) is fine", f == [], "; ".join(f))
        f = offline("cargo", r"cargo test --manifest-path E:\GTA6\src\vicerpf\Cargo.toml --offline")
        g = offline("cargo2", r"cargo test --manifest-path E:\GTA6\src\vicerpf\Cargo.toml")
        expect("cargo --offline is fine, cargo without it may download", f == [] and has(g, "downloads"), "; ".join(g))
        f = offline("dl", r"powershell -File E:\GTA6\layers\x.ps1; curl https://example.com")
        expect("a download is refused", has(f, "downloads"), "; ".join(f))
        f = offline("game", r"powershell -File E:\GTA6\layers\rt.ps1 -Layer larp")
        expect("starting a game is refused", has(f, "starts a game"), "; ".join(f))
        f = offline("elsewhere", r"C:\Tools\x.exe")
        g = offline("elsewhere2", r"powershell -File C:\Users\x\y.ps1")
        expect("a program or script outside our folders is refused", has(f, "an offline command runs") and has(g, "isn't under"), "; ".join(f + g))
        f = offline("big", ghidra, ram_gb=64, timeout_minutes=2000)
        expect("ram_gb over 48 and a cap over 720 minutes are refused", has(f, "ram_gb is 64") and has(f, "timeout_minutes is 2000"), "; ".join(f))
        p = os.path.join(tmp, "bare.json")
        json.dump({"kind": "offline", "from": "x", "repo": "re-map", "run": [r"python E:\GTA6\layers\x.py"]}, open(p, "w"))
        f = check(p, home, "repo", fake_git)
        expect("an offline line without the wrapper, and missing fields", has(f, "offline.ps1' -Job") and has(f, "needs timeout_minutes"), "; ".join(f))
        p = os.path.join(tmp, "short.json")
        json.dump({"from": "x", "repo": "vicehook"}, open(p, "w"))
        expect("missing fields", has(check(p, home, "repo", fake_git), "missing commit, run, layers, boots"))
    print("jobcheck selftest: %s" % ("PASS" if not fails else "FAIL: " + ", ".join(fails)))
    return 1 if fails else 0


def main():
    if sys.argv[1:] == ["selftest"]:
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("job")
    ap.add_argument("--home", default=HOME)
    ap.add_argument("--repo")
    a = ap.parse_args()
    found = check(a.job, a.home, a.repo)
    for f in found:
        print(f)
    errors = sum(f.startswith("ERROR") for f in found)
    warns = len(found) - errors
    print("jobcheck: " + ("%d error%s" % (errors, "" if errors == 1 else "s") if errors else
                          "OK" + (" with %d warning%s" % (warns, "" if warns == 1 else "s") if warns else "")))
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
