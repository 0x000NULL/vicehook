"""The changelog, one small file per change, so two branches never edit the same lines of CHANGELOG.md.

    python tools/changes.py check       fail when a file in changes/ is not a changelog entry
    python tools/changes.py build V     cut release V: move them under its heading in CHANGELOG.md and delete them
    python tools/changes.py selftest    check that check and build do what this says

A change adds changes/<name>.md, such as changes/B41-reminders.md, with the text as CHANGELOG.md gets it: "- " and a bold first
sentence, and each line after it two spaces in. More than one entry in a file is fine.

build turns "## Unreleased" into "## V (today)", or adds that heading when there is neither. What is under it already stays on top;
the files follow in the order of their names. "Since next" becomes "Since V". It stops when V has a tag, since that has shipped.
"""
import datetime
import pathlib
import re
import subprocess
import sys
import tempfile

from doccheck import NEXT

ROOT = pathlib.Path(__file__).resolve().parent.parent


def entries(root):
    return sorted((root / "changes").glob("*"), key=lambda p: (p.name.lower(), p.name))


def check(root):
    """The list of problems, each a line of text."""
    problems = []
    for p in entries(root):
        if not re.fullmatch(r"[\w.-]+\.md", p.name):
            problems.append("changes/%s: the name is letters, digits, - and _, and ends in .md" % p.name)
            continue
        try:
            lines = p.read_text(encoding="utf-8").rstrip().split("\n")
        except UnicodeDecodeError:
            problems.append("changes/%s is not UTF-8" % p.name)
            continue
        if not lines[0].startswith("- "):
            problems.append('changes/%s:1: an entry starts with "- "' % p.name)
        problems += ['changes/%s:%d: a line starts with "- " or two spaces' % (p.name, n) for n, line in enumerate(lines[1:], 2)
                     if line.strip() and not line.startswith(("- ", "  "))]
    return problems


def build(root, version, date, tags):
    """Moves the files into CHANGELOG.md. How many; exits when it can't."""
    problems = check(root)
    if "v" + version in tags:
        problems.append("v%s has a tag: its entries have shipped" % version)
    log = root / "CHANGELOG.md"
    raw = log.read_bytes().decode("utf-8")
    intro, *parts = re.split(r"^(?=## )", raw.replace("\r\n", "\n"), flags=re.M)
    files = entries(root)
    heading = "## %s (%s)\n" % (version, date)
    at = next((i for i, s in enumerate(parts) if s.startswith("## %s (" % version)), None)
    if at is None:
        at = 0
        if parts and parts[0].startswith("## Unreleased\n"):
            parts[0] = parts[0].replace("## Unreleased\n", heading, 1)
        elif files:
            parts.insert(0, heading)
        else:
            problems.append("nothing in changes/ and no ## Unreleased")
    if problems:
        sys.exit("\n".join("changes: " + p for p in problems))
    text = "\n\n".join([parts[at].rstrip()] + [p.read_text(encoding="utf-8").rstrip() for p in files])
    parts[at] = NEXT.sub(lambda m: m.group(1) + "ince " + version, text) + ("\n\n" if at < len(parts) - 1 else "\n")
    text = intro + "".join(parts)
    log.write_bytes((text.replace("\n", "\r\n") if "\r\n" in raw else text).encode("utf-8"))
    for p in files:
        p.unlink()
    return len(files)


def selftest():
    def fails(*args):
        try:
            build(*args)
        except SystemExit as e:
            return str(e)
        return ""

    with tempfile.TemporaryDirectory() as d:
        root = pathlib.Path(d)
        log, changes = root / "CHANGELOG.md", root / "changes"
        old = "## 1.1.0 (2027-01-01)\n\n- **Old.** Since next stays, it shipped.\n"
        log.write_bytes(("# Changelog\n\n## Unreleased\n\n- **By hand.** Since next.\n\n" + old).replace("\n", "\r\n").encode())
        assert check(root) == [], "no changes/ folder is fine"
        changes.mkdir()
        (changes / "b2-two.md").write_bytes(b"- **Two.** Text\r\n  goes on. Since next.\r\n\r\n- **Three.**\r\n")
        (changes / "B1-one.md").write_bytes("- **One.** Caf\u00e9.\n\n  More.\n\n".encode())
        assert check(root) == [], check(root)
        before = log.read_bytes()
        assert "has a tag" in fails(root, "1.2.0", "2027-02-01", ["v1.2.0"])
        for name, text, want in (("x.md", b"# Title\n", "x.md:1"), ("x.md", b"- a\n## 1.0.0 (x)\n", "x.md:2"), ("x.md", b"", "x.md:1"),
                                 ("x.md", b"- a\n<<<<<<< HEAD\n", "x.md:2"), ("x.md", b"\xff\xfe-\0", "not UTF-8"), ("x.txt", b"- a\n", "ends in .md")):
            (changes / name).write_bytes(text)
            assert want in "\n".join(check(root)) and want in fails(root, "1.2.0", "2027-02-01", []), (text, check(root))
            (changes / name).unlink()
        assert log.read_bytes() == before and len(entries(root)) == 2, "a build that stops changes nothing"
        assert build(root, "1.2.0", "2027-02-01", ["v1.1.0"]) == 2 and entries(root) == []
        first = "## 1.2.0 (2027-02-01)\n\n- **By hand.** Since 1.2.0.\n\n- **One.** Caf\u00e9.\n\n  More.\n\n- **Two.** Text\n  goes on. Since 1.2.0.\n\n- **Three.**\n\n"
        assert log.read_bytes().decode() == ("# Changelog\n\n" + first + old).replace("\n", "\r\n"), log.read_bytes().decode()
        # the heading is there: a late entry goes to its end, and what is above and below stays
        (changes / "late.md").write_bytes(b"- **Late.**\n")
        assert build(root, "1.2.0", "2027-02-02", []) == 1
        assert log.read_bytes().decode() == ("# Changelog\n\n" + first + "- **Late.**\n\n" + old).replace("\n", "\r\n")
        # neither heading: it is added on top
        assert "nothing in changes/" in fails(root, "1.3.0", "2027-03-01", [])
        (changes / "new.md").write_bytes(b"- **New.**\n")
        build(root, "1.3.0", "2027-03-01", [])
        assert log.read_bytes().startswith(b"# Changelog\r\n\r\n## 1.3.0 (2027-03-01)\r\n\r\n- **New.**\r\n\r\n## 1.2.0 (2027-02-01)\r\n")
    print("changes selftest: ok")


def main(argv):
    if argv == ["selftest"]:
        return selftest()
    if argv == ["check"]:
        problems = check(ROOT)
        for p in problems:
            print("changes: " + p)
        print("changes: " + ("FAIL, %d problem(s)" % len(problems) if problems else "PASS, %d files" % len(entries(ROOT))))
        return 1 if problems else 0
    if len(argv) == 2 and argv[0] == "build" and re.fullmatch(r"\d+\.\d+\.\d+", argv[1]):
        tags = subprocess.run(["git", "-C", str(ROOT), "tag", "-l", "v" + argv[1]], capture_output=True, text=True, check=True).stdout.split()
        print("changes: %d files moved under %s in CHANGELOG.md" % (build(ROOT, argv[1], datetime.date.today().isoformat(), tags), argv[1]))
        return 0
    sys.exit("usage: changes.py [check | build X.Y.Z | selftest]")


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
