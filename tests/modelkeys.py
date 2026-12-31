"""Tests that a C++ plugin and a Rust plugin give a native a model's 64-bit key whole, and 32-bit hashes as before.

  python tests/modelkeys.py build/Release build/vhsim build/check/cargo

Runs tests/modelkeys.cpp (built as modelkeys.asi) and tests/modelkeys-rust (built here into the third folder) in the
plugin simulator, which writes down every cell a native gets. No game.
"""
import os
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
KEY, LAMP, LIGHT, HASH = 0x4892BE1F9E76DE37, 0x8F8AD1211E7CA63B, 0xA89682D298317E30, 0x9E76DE37
VALID, PED, SWAP, UNSWAP = "STREAMING::IS_MODEL_VALID", "PED::IS_PED_MODEL", "ENTITY::CREATE_MODEL_SWAP", "ENTITY::REMOVE_MODEL_SWAP"
FIVE = 0x40A00000  # 5.0f


def asked(k):  # with K the model the plugin asks for, which the simulator never loads
    return [(VALID, KEY), (VALID, KEY + 1), (VALID, HASH), ("STREAMING::HAS_MODEL_LOADED", k), ("STREAMING::REQUEST_MODEL", k, 0),
            ("STREAMING::HAS_MODEL_LOADED", k & 0xFFFFFFFF), ("STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED", k)]


# What the simulator has to write between "log: keys", "log: hashes in 64 bits", "log: hashes" and "log: end"
CPP = {
    "keys": [(VALID, LAMP), (VALID, KEY), (VALID, LAMP), (PED, 7, 0, KEY), (SWAP, 0, 0, FIVE, KEY, LAMP, 1), (SWAP, 0, 0, FIVE, KEY, 7, 1),
             (UNSWAP, 0, 0, FIVE, 7, LAMP, 0)],
    "hashes in 64 bits": [(VALID, HASH), (VALID, HASH)],
    "hashes": [(VALID, HASH)] * 4 + [(VALID, 5)] * 2 + [(VALID, HASH)] * 2 + [(VALID, 3), (VALID, HASH), (PED, 7, 0, HASH),
              (SWAP, 0, 0, FIVE, HASH, HASH, 1)],
}
RUST = {
    "keys": [(VALID, LAMP), (VALID, KEY), (PED, 7, 0, KEY), (SWAP, 0, 0, FIVE, KEY, LAMP, 1)],
    "hashes": [(VALID, HASH)] * 3 + [(VALID, 5), (VALID, HASH), (PED, 7, 0, HASH), (SWAP, 0, 0, FIVE, HASH, 5, 1)],
}


def line(call):
    cells = [c - 2**64 if c >= 2**63 else c for c in call[1:]]  # as the simulator prints them
    return "native %s(%s)" % (call[0], ", ".join(map(str, cells)))


def run(sim, plugin):
    p = subprocess.run([os.path.join(sim, "vhsim.exe"), str(plugin), "--ticks", "900", "--result", "PLAYER_PED_ID=7", "--result", "DOES_ENTITY_EXIST=1",
                        "--result", "HAS_MODEL_LOADED=0", "--result", "GET_ENTITY_MODEL=3"], capture_output=True, text=True, encoding="utf-8",
                       errors="replace", timeout=60, env=dict(os.environ, MODELKEYS_ALL="1"))
    if p.returncode:
        raise SystemExit("modelkeys: vhsim gave %d: %s" % (p.returncode, (p.stdout + p.stderr)[-600:]))
    return [s.strip() for s in p.stdout.splitlines()]


def check(what, lines, model, want):
    names = ("native " + VALID, "native " + PED, "native " + SWAP, "native " + UNSWAP)
    marks = ["log: " + m for m in [*want, "end"]]
    missing = [m for m in marks if m not in lines]
    if missing:
        print("FAIL %s: no line %s in\n%s" % (what, missing, "\n".join(lines[-30:])))
        return 1
    bad = 0
    before = lines[:lines.index(marks[0])]
    for call in asked(model):
        if line(call) not in before:
            print("FAIL %s: no %s" % (what, line(call)))
            bad += 1
    for m, after, calls in zip(marks, marks[1:], want.values()):
        got = [s for s in lines[lines.index(m):lines.index(after)] if s.startswith(names)]
        if got != [line(c) for c in calls]:
            print("FAIL %s, %s: got\n  %s\nwant\n  %s" % (what, m[5:], "\n  ".join(got), "\n  ".join(line(c) for c in calls)))
            bad += 1
    if not bad:
        print("pass %s: %d calls" % (what, len(asked(model)) + sum(map(len, want.values()))))
    return bad


def main():
    release, sim, cargo = sys.argv[1:4]
    bad = check("C++", run(sim, pathlib.Path(release, "modelkeys.asi")), LAMP, CPP)
    subprocess.run(["cargo", "build", "--offline", "--quiet", "--manifest-path", str(HERE / "modelkeys-rust" / "Cargo.toml"),
                    "--target-dir", cargo], check=True)
    bad += check("Rust", run(sim, pathlib.Path(cargo, "debug", "modelkeys.dll")), LIGHT, RUST)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
