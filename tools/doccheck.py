"""Checks the docs against the code.

    python tools/doccheck.py            fail when something the code defines has no doc entry, and (when this checkout has the
                                        release tags) when a "Newer than X" at the start of a lua-api.md row is not the release
                                        before the first one that has the function
    python tools/doccheck.py selftest   check that the check fails for a missing entry and a wrong version

What it looks for:
  - each Lua function bound in menu/luahost.cpp and menu/vh.lua, by name, in docs/lua-api.md
  - each event the code raises by name (src, menu), in the Events part of docs/lua-api.md
  - each ViceHook.ini key read with GetPrivateProfile*W, and each ViceMenu.ini key (menu.cpp savedFields, ini.get and ini.set),
    by key name, in any doc
  - each console command in src/console.cpp, by name, in docs/CONSOLE.md
  - each table in the .md files: rows cut off from their header by a blank line show as plain text, not as a table
A thing that is meant to stay out of the docs goes in tools/doccheck-allow.txt: `kind name  why`, kind lua, event, ini or command.
"""
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
LUA_TABLES = {"vh": "vh.", "draw": "vh.draw.", "json": "vh.json.", "store": "vh.store.", "audio": "vh.audio.", "hud": "vh.hud.",
              "anim": "vh.anim.", "phone": "vh.phone.", "pause": "vh.pause.", "alert": "vh.alert."}


def read(root, rel):
    p = root / rel
    return p.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n") if p.exists() else ""


def sources(root, *patterns):
    for pat in patterns:
        for p in sorted(root.glob(pat)):
            yield p.read_text(encoding="utf-8", errors="replace")


def lua_names(root):
    out = set()
    src = read(root, "menu/luahost.cpp")
    for m in re.finditer(r"static const luaL_Reg (\w+)\[\]\s*=\s*\{(.*?)\{nullptr, nullptr\}\}", src, re.S):
        if m.group(1) in LUA_TABLES:
            out |= {LUA_TABLES[m.group(1)] + n for n in re.findall(r'\{"([A-Za-z_0-9]+)",', m.group(2))}
    lua = read(root, "menu/vh.lua")
    out |= {"vh." + n for n in re.findall(r"\bfunction vh\.([a-z_.]+)\(", lua)}
    out |= {"vh." + n for n in re.findall(r"\bvh\.([a-z_.]+)\s*=\s*function", lua)}
    return out


def buffer_methods(root):
    m = re.search(r"static const luaL_Reg buffer\[\]\s*=\s*\{(.*?)\{nullptr, nullptr\}\}", read(root, "menu/luahost.cpp"), re.S)
    return set(re.findall(r'\{"([a-z_0-9]+)",', m.group(1))) if m else set()


def events(root):
    out = set()
    for t in sources(root, "src/*.cpp", "menu/*.cpp", "menu/pages/*.cpp"):
        out |= set(re.findall(r'\b(?:emit|eventEmit)\("([a-z_0-9]+)"', t))
        for m in re.finditer(r'\b(?:emit|eventEmit)\([^;"]*"([a-z_0-9]+)"\s*:\s*"([a-z_0-9]+)"', t):
            out |= {m.group(1), m.group(2)}
    return {e for e in out if "." not in e and ":" not in e}


def ini_keys(root):
    out = set()
    for t in sources(root, "src/*.cpp", "menu/*.cpp", "menu/*.h", "menu/pages/*.cpp"):
        out |= {k for _, k in re.findall(r'GetPrivateProfile(?:Int|String)W\(L"([A-Za-z_0-9]+)", ?L"([A-Za-z_0-9]+)"', t)}
        out |= {k for _, k in re.findall(r'ini\.(?:get|set)\("([a-z_]+)", ?"([A-Za-z_0-9]+)"', t)}
    m = re.search(r"std::vector<Saved> savedFields\(\)\s*\{(.*?)\n\}", read(root, "menu/menu.cpp"), re.S)
    if m:
        out |= set(re.findall(r'\{"([A-Za-z_0-9]+)",', m.group(1)))
    return out


def commands(root):
    t = read(root, "src/console.cpp")
    return set(re.findall(r'cmd == "([A-Z0-9_]+)"', t)) | set(re.findall(r'upper\(t\[0\]\) == "([A-Z0-9_]+)"', t))


def allowed(root):
    out = set()
    for line in read(root, "tools/doccheck-allow.txt").split("\n"):
        w = line.split()
        if len(w) >= 3 and not line.startswith("#"):
            out.add((w[0], w[1]))
    return out


SEPARATOR = re.compile(r"^\|?\s*:?-{3,}:?\s*(\|\s*:?-{3,}:?\s*)*\|?\s*$")


def split_tables(root):
    """`file:line` of each run of table rows that has no header and separator row above it (a blank line cut it off)."""
    out = []
    for p in sorted(root.glob("**/*.md")):
        rel = p.relative_to(root).as_posix()
        if rel.split("/")[0] in ("build", "dist", "node_modules", "vendor", "third_party"):
            continue
        lines = read(root, rel).split("\n")
        fenced, i = False, 0
        while i < len(lines):
            if lines[i].lstrip().startswith("```"):
                fenced = not fenced
            if not fenced and lines[i].startswith("|"):
                j = i
                while j < len(lines) and lines[j].startswith("|"):
                    j += 1
                if j - i < 2 or not SEPARATOR.match(lines[i + 1]):
                    out.append("%s:%d" % (rel, i + 1))
                i = j
                continue
            i += 1
    return out


def check(root):
    """The list of problems, each a line of text."""
    root = pathlib.Path(root)
    allow = allowed(root)
    api = read(root, "docs/lua-api.md")
    docs = "\n".join(read(root, p.relative_to(root).as_posix()) for p in sorted(root.glob("docs/*.md"))) + "\n" + read(root, "README.md")
    problems = []
    quoted = set(re.findall(r"\bvh(?:\.[a-z_0-9]+)+", api))
    for n in sorted(lua_names(root)):
        if n not in quoted and ("lua", n) not in allow:
            problems.append("Lua function %s is bound in the code and not in docs/lua-api.md" % n)
    section = api[api.find("`vh.buffer("):]
    section = section[:section.find("\n## ")] if "\n## " in section else section
    for n in sorted(buffer_methods(root)):
        if not re.search(r"\b%s\b" % n, section) and ("lua", "buffer." + n) not in allow:
            problems.append("Lua buffer method %s is bound in the code and not in the vh.buffer part of docs/lua-api.md" % n)
    ev = api[api.find("## Events"):]
    ev = ev[:ev.find("\n## ", 10)] if "\n## " in ev[10:] else ev
    for n in sorted(events(root)):
        if "`%s`" % n not in ev and ("event", n) not in allow:
            problems.append("event %s is raised in the code and is not in the Events part of docs/lua-api.md" % n)
    for n in sorted(ini_keys(root)):
        if not re.search(r"`%s`|\b%s\s*=" % (re.escape(n), re.escape(n)), docs) and ("ini", n) not in allow:
            problems.append("ini key %s is read in the code and named in no doc" % n)
    console = read(root, "docs/CONSOLE.md")
    for n in sorted(commands(root)):
        if not re.search(r"\b%s\b" % n, console, re.I) and ("command", n.lower()) not in allow and ("command", n) not in allow:
            problems.append("console command %s is in src/console.cpp and not in docs/CONSOLE.md" % n.lower())
    for where in split_tables(root):
        problems.append("%s: table rows with no header row above them (a blank line inside the table?)" % where)
    return problems


def git(root, *args):
    return subprocess.run(["git", "-C", str(root)] + list(args), capture_output=True, text=True, encoding="utf-8", errors="replace").stdout


def release_tags(root):
    return [t for t in git(root, "tag", "--merged", "HEAD", "--sort=version:refname").split() if re.match(r"^v\d+\.\d+\.\d+$", t)]  # a tag only a fork has (v0.3.4, v0.3.5) is not a release


def versions(root):
    """(problems, rows checked, release tags) for the "Newer than X" at the start of a lua-api.md row; None when this checkout has no release tags."""
    tags = release_tags(root)
    if len(tags) < 5:
        return None
    rel = [t[1:] for t in tags]
    prev = {b: a for a, b in zip(rel, rel[1:])}
    first = {}
    for t in tags:
        src = git(root, "show", t + ":menu/luahost.cpp")
        names = set()
        for m in re.finditer(r"static const luaL_Reg (\w+)\[\]\s*=\s*\{(.*?)\{nullptr, nullptr\}\}", src, re.S):
            if m.group(1) in LUA_TABLES:
                names |= {LUA_TABLES[m.group(1)] + n for n in re.findall(r'\{"([A-Za-z_0-9]+)",', m.group(2))}
        lua = git(root, "show", t + ":menu/vh.lua")
        names |= {"vh." + n for n in re.findall(r"\bfunction vh\.([a-z_.]+)\(", lua)}
        for n in names:
            first.setdefault(n, t[1:])
    problems, rows = [], 0
    for line in read(root, "docs/lua-api.md").split("\n"):
        cells = line.split("|")
        if not line.startswith("|") or len(cells) < 4:
            continue
        m = re.match(r"\s*Newer than (\d+\.\d+\.\d+)", cells[2])
        if not m:
            continue
        for q in re.findall(r"`(vh(?:\.[a-z_0-9]+)+)", cells[1]):
            f = first.get(q)
            rows += f is not None
            if f is not None and prev.get(f) != m.group(1):
                problems.append("%s says Newer than %s in docs/lua-api.md, but %s is the first release that has it (so Newer than %s)" % (q, m.group(1), f, prev.get(f)))
    return problems, rows, len(tags)


def selftest():
    with tempfile.TemporaryDirectory() as d:
        root = pathlib.Path(d)
        for rel, text in {
            "menu/luahost.cpp": 'static const luaL_Reg vh[] = {{"hello", f}, {"bye", g}, {nullptr, nullptr}};\n'
                                'static const luaL_Reg buffer[] = {{"i32", a}, {nullptr, nullptr}};\n'
                                'x.emit("ev_one"); y.emit(on ? "ev_two" : "ev_three");',
            "menu/vh.lua": "function vh.ui.thing(a) end",
            "src/core.cpp": 'GetPrivateProfileIntW(L"debug", L"some_key", 0, p);',
            "src/console.cpp": 'if (cmd == "SPIN") {}',
            "docs/lua-api.md": "| f | d |\n|---|---|\n| `vh.hello()` | x |\n| `vh.ui.thing()` | x |\n`vh.buffer(` buf:i32\n## Events\n| e | d |\n|---|---|\n| `ev_one` | x |\n| `ev_two` | x |\n",
            "docs/CONSOLE.md": "nothing here",
            "README.md": "",
        }.items():
            p = root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        got = "\n".join(check(root))
        for must in ("vh.bye", "ev_three", "some_key", "spin"):
            assert must in got, (must, got)
        assert "vh.hello" not in got and "ev_one" not in got and "vh.ui.thing" not in got and "i32" not in got, got
        (root / "tools").mkdir(exist_ok=True)
        (root / "tools/doccheck-allow.txt").write_text("lua vh.bye why\nevent ev_three why\nini some_key why\ncommand spin why\n", encoding="utf-8")
        assert check(root) == [], check(root)
        (root / "docs/split.md").write_text("| a | b |\n|---|---|\n| 1 | 2 |\n\n| 3 | 4 |\n", encoding="utf-8")
        assert "docs/split.md:5" in "\n".join(check(root)), check(root)
    print("doccheck selftest: ok")


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "selftest":
        selftest()
        sys.exit(0)
    problems = check(ROOT)
    v = versions(ROOT)
    if v is None:
        print("doccheck: versions skipped (this checkout has no release tags)")
    else:
        problems += v[0]
        print("doccheck: versions checked: %d Newer than lines of docs/lua-api.md against %d release tags" % (v[1], v[2]))
    for p in problems:
        print("doccheck:", p)
    print("doccheck:", "FAIL, %d problem(s)" % len(problems) if problems else "PASS")
    sys.exit(1 if problems else 0)
