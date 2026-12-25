"""The names ViceHook gave natives that had none: data/native-names.json, applied over data/natives-<build>.json.

    python tools/nativenames.py check      fail when an entry breaks the rules in docs/NATIVE-NAMES.md
    python tools/nativenames.py selftest   check that the check fails when it should

The rules, for each entry:
  - the id is a native the NativeDB has no name for (its name is _0x<id>), and the name is new
  - when the NativeDB's own name is wrong, `was` holds that name and `name` the right one. With both the same, the
    NativeDB's name stays and the entry only adds the evidence
  - the evidence has two kinds out of layout, code, scripts and game, and one of them is code, scripts or game;
    a `VI_` name can rest on a game run alone
  - the confidence fits the evidence: verified-descriptive needs a game run and a `VI_` name, inferred-descriptive
    is a `VI_` name with no game run, inferred-high needs a game run and no `VI_`, inferred-medium has no game run
  - no address in the text (0x followed by 5 or more hex digits), and every file it points to is in the repo
gen_natives.py and nativedb_page.py use apply(), load() and shown(), so the generated files and the natives page see the same names.
"""
import json
import pathlib
import re
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
FILE = ROOT / "data" / "native-names.json"
KINDS = ("layout", "code", "scripts", "game")
CONFIDENCE = ("verified-descriptive", "inferred-descriptive", "inferred-high", "inferred-medium")
ADDRESS = re.compile(r"0x[0-9A-Fa-f]{5,}")
NAME = re.compile(r"^[A-Z][A-Z0-9_]*$|^_[A-Z][A-Z0-9_]*$")


def load(path=FILE):
    return json.loads(pathlib.Path(path).read_text(encoding="utf-8"))


def apply(natives, overlay, pe_timestamp=None):
    """natives with each overlay entry renamed and given its confidence. An overlay made for another build is not applied."""
    if pe_timestamp is not None and overlay["build"]["pe_timestamp"] != pe_timestamp:
        return natives, 0
    by_id = {v["id"].upper().replace("0X", "0x"): k for k, v in natives.items()}
    out = dict(natives)
    done = 0
    for e in overlay["names"]:
        old = by_id.get(e["id"].upper().replace("0X", "0x"))
        if old is None or not (old.startswith("_0x") or old == e.get("was")):
            continue  # not in this build's table, or it has a name already
        v = out.pop(old)
        out[e["name"]] = dict(v, confidence=e["confidence"], game=any(i["kind"] == "game" for i in e.get("evidence", [])))
        done += 1
    return out, done


def shown(native):
    """A native's confidence word as people see it. A name with no game run says so. In the NativeDB only verified-* had one."""
    word = native["confidence"]
    checked = word.startswith("verified") or word == "unnamed" or native.get("game")
    return word if checked else word + ", not checked in game"


def evidence_line(entry):
    """What the natives page shows beside the confidence: the evidence, in the words of the data file."""
    parts = ["%s: %s" % (e["kind"].capitalize(), e["text"]) for e in entry["evidence"]]
    about = [entry["about"]] if "about" in entry else []  # one plain line on what the native does
    old = ["The old name %s still works." % entry["was"]] if entry.get("was", entry["name"]) != entry["name"] else []
    return " ".join(about + parts + entry.get("notes", []) + old)


def problems(overlay, natives, root=ROOT):
    out = []
    seen_ids, seen_names = set(), set()
    by_id = {v["id"].upper().replace("0X", "0x"): (k, v) for k, v in natives.items()}
    taken = set(natives)
    for e in overlay["names"]:
        n = e.get("name", "?")
        where = "%s (%s)" % (n, e.get("id", "?"))
        if not NAME.match(n):
            out.append("%s: the name is capital letters, digits and _" % where)
        ident = e.get("id", "").upper().replace("0X", "0x")
        if ident not in by_id:
            out.append("%s: no native has that id in the NativeDB" % where)
        elif "was" in e:
            if e["was"].startswith("_0x") or e["was"] != by_id[ident][0]:
                out.append("%s: was is the NativeDB's own name for it, and that is %s" % (where, by_id[ident][0]))
        elif not by_id[ident][0].startswith("_0x"):
            out.append("%s: the NativeDB names it already (%s)" % (where, by_id[ident][0]))
        if ident in seen_ids:
            out.append("%s: the id is in the file twice" % where)
        if n in seen_names or (n in taken and n != e.get("was")):
            out.append("%s: the name is taken" % where)
        seen_ids.add(ident)
        seen_names.add(n)
        c = e.get("confidence")
        kinds = {i["kind"] for i in e.get("evidence", [])}
        if c not in CONFIDENCE:
            out.append("%s: the confidence is one of %s" % (where, ", ".join(CONFIDENCE)))
        if not kinds <= set(KINDS):
            out.append("%s: the evidence kinds are %s" % (where, ", ".join(KINDS)))
        vi = n.startswith("VI_")
        if (c in ("verified-descriptive", "inferred-descriptive")) != vi:
            out.append("%s: a VI_ name is verified-descriptive or inferred-descriptive, and a name with one of those starts with VI_" % where)
        if c == "verified-descriptive":
            if "game" not in kinds:
                out.append("%s: verified-descriptive needs a game run" % where)
        else:
            if len(kinds) < 2 or not kinds & {"code", "scripts", "game"}:
                out.append("%s: a name needs two kinds of evidence, one of them code, scripts or a game run" % where)
            if c == "inferred-high" and "game" not in kinds:
                out.append("%s: inferred-high needs a game run" % where)
            if c in ("inferred-medium", "inferred-descriptive") and "game" in kinds:
                out.append("%s: %s is for a name nothing ran in the game" % (where, c))
        texts = [i["text"] for i in e.get("evidence", [])] + list(e.get("notes", [])) + [e.get("about", "")]
        for t in texts:
            if ADDRESS.search(t):
                out.append("%s: an address in the text: %s" % (where, ADDRESS.search(t).group(0)))
        for s in e.get("sources", []):
            if not (pathlib.Path(root) / s).exists():
                out.append("%s: %s is not in the repo" % (where, s))
        for i in e.get("evidence", []):
            if not i.get("text"):
                out.append("%s: an evidence item with no text" % where)
    return out


def check():
    pe = None
    src = ROOT / "data" / "natives-1794606036.json"
    db = json.loads(src.read_text(encoding="utf-8"))
    overlay = load()
    pe = db["build"]["pe_timestamp"]
    if overlay["build"]["pe_timestamp"] != pe:
        return ["data/native-names.json is for build %s, the NativeDB is for %s" % (overlay["build"]["pe_timestamp"], pe)]
    return problems(overlay, db["natives"])


def selftest():
    natives = {"_0x0000000000000001": {"id": "0x0000000000000001"}, "_0x0000000000000002": {"id": "0x0000000000000002"},
               "KNOWN": {"id": "0x0000000000000003"}}
    good = {"id": "0x0000000000000001", "name": "DO_A_THING", "confidence": "inferred-medium",
            "evidence": [{"kind": "layout", "text": "fits."}, {"kind": "code", "text": "reads a flag."}]}
    vi = {"id": "0x0000000000000002", "name": "VI_DO_THAT", "confidence": "verified-descriptive",
          "evidence": [{"kind": "game", "text": "it did that."}]}
    ov = {"build": {"pe_timestamp": 1}, "names": [good, vi]}
    assert problems(ov, natives) == [], problems(ov, natives)
    new, n = apply(natives, ov, 1)
    assert n == 2 and "DO_A_THING" in new and "_0x0000000000000001" not in new and new["VI_DO_THAT"]["confidence"] == "verified-descriptive"
    assert apply(natives, ov, 2) == (natives, 0)

    def bad(change, want):
        e = json.loads(json.dumps(good))
        e.update(change)
        got = "\n".join(problems({"build": {"pe_timestamp": 1}, "names": [e]}, natives))
        assert want in got, (change, want, got)

    bad({"evidence": [{"kind": "layout", "text": "fits."}]}, "two kinds")
    bad({"evidence": [{"kind": "layout", "text": "fits."}, {"kind": "game", "text": "ran."}]}, "inferred-medium is for a name nothing ran")
    bad({"confidence": "inferred-high"}, "inferred-high needs a game run")
    bad({"confidence": "verified-descriptive"}, "starts with VI_")
    bad({"name": "VI_X"}, "a VI_ name is verified-descriptive")
    bad({"confidence": "inferred-descriptive"}, "starts with VI_")
    assert [shown({"confidence": c}) for c in ("guide", "inferred-high", "verified-high", "unnamed")] == [
        "guide, not checked in game", "inferred-high, not checked in game", "verified-high", "unnamed"]
    assert shown(new["DO_A_THING"]) == "inferred-medium, not checked in game" and shown(new["VI_DO_THAT"]) == "verified-descriptive"
    assert shown({"confidence": "inferred-high", "game": True}) == "inferred-high"
    code_only = dict(good, name="VI_X", confidence="inferred-descriptive")
    assert problems({"build": {"pe_timestamp": 1}, "names": [code_only]}, natives) == []
    bad(dict(code_only, evidence=[{"kind": "code", "text": "reads a flag."}]), "two kinds")
    bad(dict(code_only, evidence=[{"kind": "code", "text": "reads a flag."}, {"kind": "game", "text": "ran."}]), "inferred-descriptive is for a name nothing ran")
    bad({"id": "0x0000000000000003"}, "names it already")
    bad({"id": "0x00000000000000FF"}, "no native has that id")
    bad({"name": "KNOWN"}, "the name is taken")
    bad({"evidence": [{"kind": "layout", "text": "fits."}, {"kind": "code", "text": "sits at 0x4A8C060."}]}, "an address")
    bad({"sources": ["docs/nowhere.md"]}, "not in the repo")
    bad({"evidence": [{"kind": "luck", "text": "fits."}, {"kind": "code", "text": "x."}]}, "evidence kinds are")
    e = json.loads(json.dumps(vi))
    e["evidence"] = [{"kind": "layout", "text": "fits."}]
    assert "needs a game run" in "\n".join(problems({"build": {"pe_timestamp": 1}, "names": [e]}, natives))
    assert evidence_line(vi).startswith("Game: it did that.")
    assert evidence_line(dict(vi, about="Does that.")) == "Does that. " + evidence_line(vi)
    bad({"about": "Sits at 0x4A8C060."}, "an address")
    fixed = dict(good, id="0x0000000000000003", was="KNOWN")
    one = {"build": {"pe_timestamp": 1}, "names": [fixed]}
    assert problems(one, natives) == [], problems(one, natives)
    new, n = apply(natives, one, 1)
    assert n == 1 and "KNOWN" not in new and new["DO_A_THING"]["id"] == "0x0000000000000003"
    assert evidence_line(fixed).endswith("The old name KNOWN still works.")
    kept = dict(fixed, name="KNOWN")  # the name stays, the entry adds the evidence
    one = {"build": {"pe_timestamp": 1}, "names": [kept]}
    assert problems(one, natives) == [] and "KNOWN" in apply(natives, one, 1)[0] and "old name" not in evidence_line(kept)
    bad({"was": "KNOWN"}, "was is the NativeDB's own name")
    bad({"was": "_0x0000000000000001"}, "was is the NativeDB's own name")
    bad({"id": "0x0000000000000003", "was": "OTHER"}, "was is the NativeDB's own name")
    bad({"name": "KNOWN", "was": "KNOWN"}, "was is the NativeDB's own name")
    print("nativenames selftest: ok")


if __name__ == "__main__":
    if sys.argv[1:] == ["selftest"]:
        selftest()
        sys.exit(0)
    if sys.argv[1:] == ["check"]:
        found = check()
        for p in found:
            print("nativenames:", p)
        print("nativenames:", "FAIL, %d problem(s)" % len(found) if found else "PASS, %d names" % len(load()["names"]))
        sys.exit(1 if found else 0)
    sys.exit("usage: nativenames.py [check | selftest]")
