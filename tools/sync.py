"""Writes every file that is a copy of another file here or is made from one, and says which ones changed.

    python tools/sync.py            write them
    python tools/sync.py check      change nothing: list the stale files and exit 1 when there is one
    python tools/sync.py selftest   a made-up export in a temp copy: sync writes its files, and check is clean after

Change the source, run this, and commit all of it. The sources are sdk/inc/main.h (the exports), data/ (the natives),
tools/vh-api.d.lua (the Lua stubs), and the left side of COPIES. It runs the generators and the copies on a temp copy of
the repository, so a step that fails changes nothing here, and a file that is already right is not touched.

In a merge, fix the sources by hand, take either side of every other file listed here, and run this again.

template/SDK/lib/ViceHook.lib needs a build: it is copied from build/Release when it lacks an export and that build has
them all. `check` only names it, since tools/release.ps1 stops while it lacks one.

Not here, as they need more than this repository: the lists made from the game's files (menu/*list.h and so on),
loader/gen (Windows' own DLLs) and examples/js/spawn-car.js (tsc).
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

import abi

ROOT = pathlib.Path(__file__).resolve().parent.parent
# In this order: each reads what the ones before it write
GENERATORS = ["gen_natives.py", "abi.py write", "luanatives.py", "jsnatives.py", "csnatives.py", "rustsys.py",
              "vscodenatives.py", "simgen.py"]
# After the generators. A folder means each file in it
COPIES = [
    ("sdk/inc", "template/SDK/inc"),
    ("sdk/sim", "template/SDK/sim"),
    ("data/LICENSE-nativedb", "template/SDK/LICENSE-nativedb"),
    ("menu/vh.lua", "template-lua/tools/vh.lua"),
    ("lua/lib", "template-lua/tools/lib"),
    ("template-lua/tools", "examples/garage/tools"),
    ("template-lua/mod", "vscode/templates/lua"),
    ("examples/js/spawn-car.js", "vscode/templates/js/spawn-car.js"),
    ("LICENSE", "template/LICENSE"),
    ("LICENSE", "template-lua/LICENSE"),
    ("LICENSE", "template-rust/LICENSE"),
]
LIB, BUILT = "template/SDK/lib/ViceHook.lib", "build/Release/ViceHook.lib"


def git(*args):
    return subprocess.run(["git", "-C", str(ROOT), *args], capture_output=True, check=True, encoding="utf-8").stdout


def copy_tree(src, dst):
    """The repository's files as they are in SRC (tracked, or new and not ignored), into DST."""
    for rel in set(git("ls-files", "-z", "-co", "--exclude-standard").split("\0")) - {""}:
        if (src / rel).is_file():
            (dst / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(src / rel, dst / rel)


def refuse(root):
    """Why the generators must not run on ROOT, or None."""
    for rel in ("sdk/inc/main.h", "sdk/abi/exports.txt", "sdk/abi/natives.txt"):
        if re.search(r"^(<{7}|>{7}) ", (root / rel).read_text(encoding="utf-8"), re.M):
            return rel + " has merge conflict marks: merge main.h by hand, and take either side of the lists in sdk/abi"
    # abi.py write makes the list again from main.h, so an export lost by mistake would leave it without a word
    decls = abi.declarations((root / "sdk/inc/main.h").read_text(encoding="utf-8"))
    lost = [n for n, since, decl in abi.read_list(root / "sdk/abi/exports.txt") if since != "next" and decls.get(n) != decl]
    if lost:
        return "a released export is gone from sdk/inc/main.h or its declaration changed (STABILITY.md): " + ", ".join(lost)


def lib_exports(path):
    return set(re.findall(rb"__imp_(\w+)\0", path.read_bytes())) if path.exists() else set()


def stale(root):
    """({path: its new bytes} for each file that isn't what its source makes it, the exports the template's .lib lacks)"""
    why = refuse(root)
    if why:
        sys.exit("sync: " + why)
    with tempfile.TemporaryDirectory() as d:
        tmp = pathlib.Path(d)
        copy_tree(root, tmp)
        env = dict(os.environ, GIT_DIR=git("rev-parse", "--absolute-git-dir").strip(), PYTHONDONTWRITEBYTECODE="1")  # abi.py reads the tags
        for g in GENERATORS:
            name, *args = g.split()
            r = subprocess.run([sys.executable, str(tmp / "tools" / name), *args], cwd=tmp, env=env, capture_output=True, text=True)
            if r.returncode:
                sys.exit("sync: tools/%s failed, nothing written:\n%s" % (g, r.stdout + r.stderr))
        for src, dst in COPIES:
            if (tmp / src).is_dir():
                shutil.copytree(tmp / src, tmp / dst, dirs_exist_ok=True)
            else:
                shutil.copyfile(tmp / src, tmp / dst)
        out = {}
        for p in sorted(p for p in tmp.rglob("*") if p.is_file()):
            rel, new = p.relative_to(tmp).as_posix(), p.read_bytes()
            old = (root / rel).read_bytes() if (root / rel).exists() else None
            if old is None or new.replace(b"\r\n", b"\n") != old.replace(b"\r\n", b"\n"):  # git keeps the line ends
                out[rel] = new
        want = {n.encode() for n, _, _ in abi.read_list(tmp / "sdk/abi/exports.txt")}
    lacks = want - lib_exports(root / LIB)
    if lacks and want <= lib_exports(root / BUILT):
        out[LIB] = (root / BUILT).read_bytes()
    return out, sorted(n.decode() for n in lacks)


def write(root, files):
    for rel, new in files.items():
        (root / rel).parent.mkdir(parents=True, exist_ok=True)
        (root / rel).write_bytes(new)


def selftest():
    with tempfile.TemporaryDirectory() as d:
        root = pathlib.Path(d)
        copy_tree(ROOT, root)
        write(root, stale(root)[0])
        header = root / "sdk/inc/main.h"
        text = header.read_text(encoding="utf-8")
        header.write_text(text + "\nVH_API int syncSelftest(int a);\n", encoding="utf-8")
        got, lacks = stale(root)
        assert set(got) == {"template/SDK/inc/main.h", "sdk/abi/exports.txt", "sdk/conformance/exports.inc", "sdk/sim/stubs.inc",
                            "template/SDK/sim/stubs.inc", "sdk/rust/vicehook/src/sys.rs"}, sorted(got)
        assert b"syncSelftest  next  int syncSelftest(int a)" in got["sdk/abi/exports.txt"] and "syncSelftest" in lacks, lacks
        assert "syncSelftest" not in (root / "sdk/abi/exports.txt").read_text(encoding="utf-8"), "stale() wrote a file"
        write(root, got)
        # a build that has every export: its .lib is taken, and then nothing is left
        (root / BUILT).parent.mkdir(parents=True)
        (root / BUILT).write_bytes((root / LIB).read_bytes() + b"".join(b"__imp_%s\0" % n.encode() for n in lacks))
        got, _ = stale(root)
        assert set(got) == {LIB}, sorted(got)
        write(root, got)
        assert stale(root) == ({}, []), "not clean after a write"
        name, _, decl = next(r for r in abi.read_list(root / "sdk/abi/exports.txt") if r[1] != "next")
        header.write_text(text.replace("VH_API " + decl, "// gone", 1), encoding="utf-8")
        assert name in (refuse(root) or ""), "a released export lost from main.h must stop it"
        header.write_text("<<<<<<< HEAD\n" + text, encoding="utf-8")
        assert "conflict" in (refuse(root) or ""), "conflict marks must stop it"
    print("sync selftest: ok")


def main(argv):
    if argv == ["selftest"]:
        return selftest()
    if argv not in ([], ["check"]):
        sys.exit("usage: sync.py [check | selftest]")
    files, lacks = stale(ROOT)
    if argv:
        files.pop(LIB, None)
    else:
        write(ROOT, files)
    for rel in files:
        print("sync: %s %s" % ("stale:" if argv else "wrote", rel))
    if lacks and LIB not in files:
        print("sync: note: %s lacks %s: build ViceHook, then run python tools/sync.py. A release needs it, a branch doesn't" % (LIB, ", ".join(lacks)))
    if argv and files:
        sys.exit("sync: FAIL, %d stale: run python tools/sync.py and commit what it writes" % len(files))
    print("sync: PASS" if argv else "sync: %d files written" % len(files))


if __name__ == "__main__":
    main(sys.argv[1:])
