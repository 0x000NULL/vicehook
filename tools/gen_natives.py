"""Generates sdk/inc/natives.h, src/native_old_names.inc and src/native_table.inc (the in-game console's and tracer's
name table) from data/natives-<build>.json.

The table is the GTA VI NativeDB from ScriptHook VI (github.com/modpapi/scripthook-vi),
CC BY 4.0. Each wrapper keeps the entry's confidence so plugin authors can see which
names are checked against the game and which are not.

The names ViceHook gave natives itself (data/native-names.json, docs/NATIVE-NAMES.md) are applied over the NativeDB's.

The natives in data/native-keys.json take a 64-bit key where the table says a 32-bit hash. Each gets a second function,
which takes the whole key. The first one stays as it was, so a plugin that builds today still builds.

A name natives.h had (sdk/abi/natives.txt) that the table no longer has stays, as an alias of the same id under
its new name. Then run python tools/abi.py write, which lists the new names.

    python tools/gen_natives.py
    python tools/gen_natives.py selftest    a renamed native keeps its old name
"""
import json
import os
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import nativenames  # noqa: E402
SRC = pathlib.Path(os.environ.get("VICEHOOK_NATIVES") or ROOT / "data" / "natives-1794606036.json")  # newbuild.ps1 sets it
OUT = ROOT / "sdk" / "inc" / "natives.h"
TABLE = ROOT / "src" / "native_table.inc"
OLD_NAMES = ROOT / "src" / "native_old_names.inc"
KEYS = ROOT / "data" / "native-keys.json"
LISTED = ROOT / "sdk" / "abi" / "natives.txt"
# One letter per parameter: int, hash, float, bool, any, entity, vector3.
CODES = {"int": "i", "uint": "h", "float": "f", "bool": "b", "any": "a", "entity": "e", "vector3": "v"}

TYPES = {"int": "int", "uint": "Hash", "float": "float", "bool": "BOOL", "any": "Any",
         "entity": "Entity", "vector3": "Vector3", None: "void"}
CELLS = {"entity": 2, "vector3": 2}


def ret_type(r):
    if r is None:
        return "void"
    if r.startswith("cells"):  # several raw cells: the first one; use nativeCall() for the rest
        return "Any"
    return TYPES[r]


def aliases(natives, listed):
    """(namespace, old name, the entry it now has) for each listed NAMESPACE::NAME the table lost."""
    now = {f'{v["namespace"]}::{n}' for n, v in natives.items()}
    by_id = {int(v["id"], 16): (n, v) for n, v in natives.items()}
    out = []
    for full, nid in sorted(listed.items()):
        if full in now:
            continue
        if int(nid, 16) not in by_id:
            sys.exit(f"{full} ({nid}) is in sdk/abi/natives.txt but its id is gone from {SRC.name}: a name is never removed")
        ns, old = full.split("::")
        out.append((ns, old, by_id[int(nid, 16)]))
    return out


def read_listed():
    if not LISTED.exists():
        return {}
    rows = (l.split() for l in LISTED.read_text(encoding="utf-8").splitlines() if l.strip() and not l.startswith("#"))
    return {r[0]: r[1] for r in rows}


def read_keys(rows, natives):
    """{id: the numbers of its arguments that take a 64-bit key}"""
    by_id = {int(v["id"], 16): v for v in natives.values()}
    keys = {}
    for r in rows:
        nid = int(r["id"], 16)
        params = by_id[nid]["params"] if nid in by_id else []
        if not r["params"] or any(p >= len(params) or params[p] != "uint" for p in r["params"]):
            sys.exit(f'{r["name"]} ({r["id"]}) in {KEYS.name} doesn\'t fit {SRC.name}: read the native again')
        keys[nid] = r["params"]
    return keys


def wrappers(name, v, keys):
    """The native's C++ function, and the one that takes a whole key when it has such an argument."""
    r = ret_type(v["ret"])
    ret = "" if r == "void" else "return "
    params = [f"{TYPES[p]} p{i}" for i, p in enumerate(v["params"])]
    args = "".join(f", p{i}" for i in range(len(params)))
    lines = [f"\tstatic inline {r} {name}({', '.join(params)}) {{ {ret}vh::invoke<{r}>({v['id']}ull{args}); }}"]
    if keys:
        params = [f"K{i} p{i}" if i in keys else p for i, p in enumerate(params)]
        args = "".join(f", vh::keyCell(p{i})" if i in keys else f", p{i}" for i in range(len(params)))
        head = ", ".join([f"typename K{i}" for i in keys] + [f"vh::Keys<{', '.join(f'K{i}' for i in keys)}> = 0"])
        lines.append(f"\ttemplate <{head}> inline {r} {name}({', '.join(params)}) {{ {ret}vh::invoke<{r}>({v['id']}ull{args}); }}")
    return lines


def selftest():
    natives = {"NEW_NAME": {"namespace": "PLAYER", "id": "0x1"}, "KEPT": {"namespace": "PED", "id": "0x2"}}
    got = aliases(natives, {"PLAYER::_0x0000000000000001": "0x0000000000000001", "PED::KEPT": "0x0000000000000002"})
    ok = [(ns, old, n) for ns, old, (n, _) in got] == [("PLAYER", "_0x0000000000000001", "NEW_NAME")]
    print(("pass" if ok else "FAIL") + " a renamed native keeps its old name as an alias of the new one")
    # a name from data/native-names.json is a rename too: the old _0x name stays as an alias
    base = {"_0x0000000000000009": {"namespace": "VEHICLE", "id": "0x0000000000000009", "confidence": "unnamed"}}
    given, n = nativenames.apply(base, {"build": {"pe_timestamp": 7}, "names": [{"id": "0x0000000000000009", "name": "SET_X", "confidence": "inferred-medium"}]}, 7)
    kept = aliases(given, {"VEHICLE::_0x0000000000000009": "0x0000000000000009"})
    ok2 = n == 1 and given["SET_X"]["confidence"] == "inferred-medium" and [(ns, old, new) for ns, old, (new, _) in kept] == [("VEHICLE", "_0x0000000000000009", "SET_X")]
    print(("pass" if ok2 else "FAIL") + " a name of ours replaces _0x<id> and the old name stays as an alias")
    v = {"id": "0x3", "params": ["entity", "uint", "uint"], "ret": "bool"}
    ok3 = wrappers("IS_IT", v, []) == ["\tstatic inline BOOL IS_IT(Entity p0, Hash p1, Hash p2) { return vh::invoke<BOOL>(0x3ull, p0, p1, p2); }"]
    ok3 = ok3 and wrappers("IS_IT", v, [2])[1:] == [
        "\ttemplate <typename K2, vh::Keys<K2> = 0> inline BOOL IS_IT(Entity p0, Hash p1, K2 p2) { return vh::invoke<BOOL>(0x3ull, p0, p1, vh::keyCell(p2)); }"]
    print(("pass" if ok3 else "FAIL") + " a native with a 64-bit key keeps its Hash function and gets one for the whole key")
    row = {"id": "0x3", "name": "PED::IS_IT", "params": [2]}
    ok4 = read_keys([row], {"IS_IT": v}) == {3: [2]}
    for bad in (dict(row, id="0x4"), dict(row, params=[0]), dict(row, params=[3])):
        try:
            read_keys([bad], {"IS_IT": v})
            ok4 = False
        except SystemExit:
            pass
    print(("pass" if ok4 else "FAIL") + " a key argument that isn't in the table stops the run")
    return 0 if ok and ok2 and ok3 and ok4 else 1


def main():
    if sys.argv[1:] == ["selftest"]:
        return selftest()
    db = json.loads(SRC.read_text(encoding="utf-8"))
    natives, ours = nativenames.apply(db["natives"], nativenames.load(), db["build"]["pe_timestamp"])
    print(f"{ours} names from data/native-names.json")
    natives = {name: dict(v, confidence=nativenames.shown(v)) for name, v in natives.items()}
    keys = read_keys(json.loads(KEYS.read_text(encoding="utf-8"))["natives"], natives)
    by_ns = {}
    lost = aliases(natives, read_listed())
    for name, v in natives.items():
        cells = sum(CELLS.get(p, 1) for p in v["params"])
        assert cells == v["args"], (name, cells, v["args"])  # the table's own invariant
        by_ns.setdefault(v["namespace"], []).append((name, v))
    for ns, old, (new, v) in lost:
        by_ns.setdefault(ns, []).append((old, dict(v, confidence=f'old name, now {v["namespace"]}::{new}')))

    out = [
        "// Generated by tools/gen_natives.py. Do not edit.",
        "//",
        "// GTA VI NativeDB from ScriptHook VI (https://github.com/modpapi/scripthook-vi),",
        "// licensed under CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/).",
        "// Changed: turned into C++ wrappers for ViceHook; ids are the handlers' own 64-bit ids.",
        "//",
        "// confidence per native: verified-* = checked in game; corroborated / inferred-* = name",
        "// from code layout; guide = third-party name, unchecked; unnamed = _0x<id>.",
        "//",
        "// A native that takes a model's key is here twice: with Hash, and as a template for the whole 64-bit key.",
        f"// Build: {db['build']['exe']} {db['build']['version']} (PE timestamp {db['build']['pe_timestamp']}).",
        "#pragma once",
        '#include "nativecaller.h"',
        "",
    ]
    for ns in sorted(by_ns):
        out.append(f"namespace {ns} {{")
        for name, v in sorted(by_ns[ns]):
            out.append(f"\t// {v['confidence']}")
            out += wrappers(name, v, keys.get(int(v["id"], 16)))
        out.append("}")
        out.append("")
    OUT.write_text("\n".join(out), encoding="utf-8", newline="\n")
    print(f"{OUT}: {len(natives)} natives in {len(by_ns)} namespaces")

    # {id, name, params, ret, confidence}; ret is a param letter, "" for none, or "cN" for N raw cells.
    rows = ["// Generated by tools/gen_natives.py from the GTA VI NativeDB (CC BY 4.0, see NOTICE.md). Do not edit."]
    for name, v in sorted(natives.items()):
        r = v["ret"]
        ret = "" if r is None else ("c" + r[5:]) if r.startswith("cells") else CODES[r]
        params = "".join(CODES[p] for p in v["params"])
        rows.append(f'{{{v["id"]}ull, "{name}", "{params}", "{ret}", "{v["confidence"]}"}},')
    TABLE.write_text("\n".join(rows) + "\n", encoding="utf-8", newline="\n")
    print(f"{TABLE}: {len(natives)} rows")

    # {id, old name}: the names a native had before. The _0x names aren't listed, core.cpp makes them from the id.
    rows = ["// Generated by tools/gen_natives.py from sdk/abi/natives.txt. Do not edit."]
    rows += [f'{{{v["id"]}ull, "{old}"}},' for ns, old, (new, v) in lost if not old.startswith("_0x")]
    OLD_NAMES.write_text("\n".join(rows) + "\n", encoding="utf-8", newline="\n")
    print(f"{OLD_NAMES}: {len(rows) - 1} old names")


if __name__ == "__main__":
    sys.exit(main())
