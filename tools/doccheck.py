"""Checks the docs against the code.

    python tools/doccheck.py                fail when something the code defines has no doc entry, and (when this checkout has
                                            the release tags) when a "Since X" at the start of a Lua row is not the first release
                                            that has the function ("Since next" while no release has it)
    python tools/doccheck.py selftest       check that the check fails for a missing entry and a wrong version
    python tools/doccheck.py since-next V   turn every "Since next" into "Since V" (run it when you cut release V, then commit)
    python tools/doccheck.py release V      the full check for a release V: no "Since next" left, and the functions no tag has
                                            yet say "Since V" (tools/release.ps1 runs it)

The Lua docs are docs/lua-api.md and the wiki's docs/wiki/lua-*.md. What it looks for:
  - each Lua function bound in menu/luahost.cpp and menu/vh.lua, by name, in the Lua docs
  - each event the code raises by name (src, menu), in an Events part of the Lua docs
  - each ViceHook.ini key read with GetPrivateProfile*W, and each ViceMenu.ini key (menu.cpp savedFields, ini.get and ini.set),
    by key name, in any doc
  - each console command in src/console.cpp, by name, in docs/CONSOLE.md or the wiki's console pages
  - each option of installer/install.ps1 (its param block), as `-Name`, in docs/wiki
  - each `vh` command (the switch in tools/vh.ps1), in docs/vh.md
  - each MCP tool (TOOLS in tools/mcp.py), in docs/wiki/mcp.md
  - each function of the Luau host that does something (the luaL_Reg tables in lua/luauhost.cpp), as `vise.lib.name`, in
    docs/luau.md
  - each ViceMenu row that does something (action, toggle, choice, link, stepper) with a fixed label, by that label in bold, in code or
    as the first cell of a table row, in the wiki's ViceMenu pages
  - each of the lists above that comes from one file: when the file is there and nothing is found in it, the reader is out of date
  - each table in the .md files: rows cut off from their header by a blank line show as plain text, not as a table
  - no "Newer than X.Y.Z" in a file that carries version notes: the phrase is "Since X", and "Since next" while the release
    has no number yet. A dry run on a temp copy turns "Since next" into a made-up release and checks the result, so the
    step release.ps1 runs does not first show up during a real release.
  - while the version in src/core.cpp has no tag yet, the commit that set it is a release being cut: no "Since next" may be in
    it, and its functions say "Since V". A "Since next" on a line added after that commit is new work, and passes. So main
    can take new work between the release commit and its tag. The tag goes on the release commit (release.ps1 -Commit), or
    since-next V is run again first: `release V` still fails on any "Since next".
  - each release tag before the version in src/core.cpp: installer/install.ps1 has the SHA-256 of its ViceHook.dll and
    ViceMenu.asi. A branch made from a tag lacks that release's, and its release build would stop after its own tag is out.
A thing that is meant to stay out of the docs goes in tools/doccheck-allow.txt: `kind name  why`, kind lua, event, ini, command,
option, vh, mcp, menu or luau. A menu label with spaces is written with _ in place of each space.
"""
import functools
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
LUA_TABLES = {"vh": "vh.", "draw": "vh.draw.", "json": "vh.json.", "store": "vh.store.", "audio": "vh.audio.", "hud": "vh.hud.",
              "anim": "vh.anim.", "animScene": "vh.anim_scene.", "phone": "vh.phone.", "pause": "vh.pause.", "alert": "vh.alert."}


@functools.lru_cache(maxsize=None)
def read_at(root, rel, ref):
    """A file's text as the tag or commit REF has it (not HEAD: the selftest moves it)."""
    return git(root, "show", "%s:%s" % (ref, rel))


def read(root, rel, ref=None):
    if ref:
        return read_at(root, rel, ref)
    p = root / rel
    return p.read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n") if p.exists() else ""


def sources(root, *patterns):
    for pat in patterns:
        for p in sorted(root.glob(pat)):
            yield p.read_text(encoding="utf-8", errors="replace")


def lua_docs(root):
    """The files that carry the Lua rows and their "Since X"."""
    root = pathlib.Path(root)
    return ["docs/lua-api.md"] + [p.relative_to(root).as_posix() for p in sorted(root.glob("docs/wiki/lua-*.md"))]


def console_docs(root):
    root = pathlib.Path(root)
    return ["docs/CONSOLE.md"] + [p.relative_to(root).as_posix() for p in sorted(root.glob("docs/wiki/*.md"))
                                  if p.name.startswith("console") or p.name in ("call-tracer.md", "control-pipe.md")]


def joined(root, files):
    return "\n".join(read(root, f) for f in files)


def parts(root, files, start):
    """What each file has from START to its next ## heading, joined."""
    out = []
    for f in files:
        text = read(root, f)
        at = text.find(start)
        if at >= 0:
            end = text.find("\n## ", at + len(start))
            out.append(text[at:end if end >= 0 else None])
    return "\n".join(out)


def lua_names(root, ref=None):
    out = set()
    src = read(root, "menu/luahost.cpp", ref)
    for m in re.finditer(r"static const luaL_Reg (\w+)\[\]\s*=\s*\{(.*?)\{nullptr, nullptr\}\}", src, re.S):
        if m.group(1) in LUA_TABLES:
            out |= {LUA_TABLES[m.group(1)] + n for n in re.findall(r'\{"([A-Za-z_0-9]+)",', m.group(2))}
    lua = read(root, "menu/vh.lua", ref)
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


def options(root):
    m = re.search(r"(?ms)^param\s*\((.*?)^\)", read(root, "installer/install.ps1"))
    return set(re.findall(r"(?m)^\s*(?:\[[^\n]*?\]\s*)*\$(\w+)", re.sub(r"#.*", "", m.group(1)))) if m else set()


def vh_commands(root):
    m = re.search(r"(?ms)^( *)switch \(\$command\) \{(.*?)^\1\}", read(root, "tools/vh.ps1"))
    return set(re.findall(r"(?m)^%s    '(\w+)' \{" % m.group(1), m.group(2))) if m else set()


def mcp_tools(root):
    return set(re.findall(r'(?m)^    \{"name": "(\w+)"', read(root, "tools/mcp.py")))


def menu_rows(root):
    """The labels written out in the code. A label put together while the menu runs isn't one of them."""
    out = set()
    for t in sources(root, "menu/*.cpp", "menu/*.h", "menu/pages/*.cpp"):
        out |= set(re.findall(r'\b(?:action|toggle|choice|link|stepper)\(\s*"((?:[^"\\]|\\.)+)"', t))
    return {n.replace('\\"', '"') for n in out}


def marked(text):
    """What TEXT has in bold, in code or as the first cell of a table row, one per line."""
    out = []
    for line in text.split("\n"):
        out += re.findall(r"^\|\s*(.*?)\s*\|", line) + re.findall(r"`([^`]+)`", line) + re.findall(r"\*\*(.+?)\*\*", line)
    return "\n".join(out)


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


def luau_functions(root):
    """vise.* functions of the Luau host that do something, as lib.name (the ones bound to notYet... or return... don't)."""
    src = read(root, "lua/luauhost.cpp")
    lib = {var: name + "." for name, var in re.findall(r'lib\(L, "(\w+)", (\w+)\)', src)}
    lib.update(top="", gu="gameui.", phone="gameui.phone.", pose="anim.pose.", pause="gameui.pause.", sets="gameui.settings.",
               radio="gameui.radio.", graph="anim.graph.")
    found = set()
    for var, body in re.findall(r"static const luaL_Reg (\w+)\[\] = \{(.*?)\{nullptr, nullptr\}\};", src, re.S):
        found |= {lib.get(var, var + ".") + n for n, f in re.findall(r'\{"(\w+)", (\w+)\}', body) if not re.match(r"notYet|return[A-Z]", f)}
    return found


def check(root):
    """The list of problems, each a line of text."""
    root = pathlib.Path(root)
    allow = allowed(root)
    lua = lua_docs(root)
    api = joined(root, lua)
    docs = joined(root, [p.relative_to(root).as_posix() for p in sorted([*root.glob("docs/*.md"), *root.glob("docs/wiki/*.md")])] + ["README.md"])
    problems = []
    quoted = set(re.findall(r"\bvh(?:\.[a-z_0-9]+)+", api))
    for n in sorted(lua_names(root)):
        if n not in quoted and ("lua", n) not in allow:
            problems.append("Lua function %s is bound in the code and in no docs/wiki/lua-*.md page" % n)
    section = parts(root, lua, "`vh.buffer(")
    for n in sorted(buffer_methods(root)):
        if not re.search(r"\b%s\b" % n, section) and ("lua", "buffer." + n) not in allow:
            problems.append("Lua buffer method %s is bound in the code and not in the vh.buffer part of the Lua docs" % n)
    ev = parts(root, lua, "## Events")
    for n in sorted(events(root)):
        if "`%s`" % n not in ev and ("event", n) not in allow:
            problems.append("event %s is raised in the code and is not in the Events part of the Lua docs (docs/wiki/lua-timers-and-events.md)" % n)
    for n in sorted(ini_keys(root)):
        if not re.search(r"`(?:\[\w+\] )?%s`|\b%s\s*=" % (re.escape(n), re.escape(n)), docs) and ("ini", n) not in allow:
            problems.append("ini key %s is read in the code and named in no doc" % n)
    console = joined(root, console_docs(root))
    for n in sorted(commands(root)):
        if not re.search(r"\b%s\b" % n, console, re.I) and ("command", n.lower()) not in allow and ("command", n) not in allow:
            problems.append("console command %s is in src/console.cpp and not in docs/wiki/console.md" % n.lower())
    pages = [p.relative_to(root).as_posix() for p in sorted(root.glob("docs/wiki/*.md"))]
    wiki = joined(root, pages)
    menu = marked(joined(root, [p for p in pages if re.match(r"docs/wiki/(menu-|vicemenu|files-and-logs)", p)]))
    for rel, reader in (("src/console.cpp", commands), ("installer/install.ps1", options), ("tools/vh.ps1", vh_commands),
                        ("tools/mcp.py", mcp_tools), ("menu/menu.cpp", menu_rows), ("lua/luauhost.cpp", luau_functions)):
        if read(root, rel) and not reader(root):
            problems.append("%s: doccheck's %s() finds nothing in it, so nothing of it is checked" % (rel, reader.__name__))
    for kind, names, text, pattern, say in (
            ("option", options(root), wiki, r"(?<![\w-])-%s(?!\w)", "installer option -%s is in installer/install.ps1 and in no docs/wiki page"),
            ("vh", vh_commands(root), read(root, "docs/vh.md"), r"\bvh(?:\.bat|\.ps1)? %s\b", "vh command %s is in tools/vh.ps1 and not in docs/vh.md"),
            ("mcp", mcp_tools(root), read(root, "docs/wiki/mcp.md"), r"`%s`", "MCP tool %s is in tools/mcp.py and not in docs/wiki/mcp.md"),
            ("menu", menu_rows(root), menu, r"(?<!\w)%s(?!\w)", "menu row \"%s\" is in the ViceMenu code and not marked as a name in the wiki's ViceMenu pages"),
            ("luau", luau_functions(root), read(root, "docs/luau.md"), r"\bvise\.%s\b", "Luau function vise.%s is in lua/luauhost.cpp and not in docs/luau.md")):
        for n in sorted(names):
            if not re.search(pattern % re.escape(n), text) and (kind, n.replace(" ", "_")) not in allow:
                problems.append(say % n)
    for where in split_tables(root):
        problems.append("%s: table rows with no header row above them (a blank line inside the table?)" % where)
    return problems + left_behind(root)


def git(root, *args):
    return subprocess.run(["git", "-C", str(root)] + list(args), capture_output=True, text=True, encoding="utf-8", errors="replace").stdout


# Tags on main that were never released: their changes came out with the next version, so a note names that one
NOT_RELEASED = {
    "v0.14.1": "tagged, never released: its release build stopped on an old version in template/NOTICE.md; its changes came out with 0.14.2",
    "v0.28.0": "tagged, never released: a test was out of date; its changes came out with 0.28.1",
    "v0.29.0": "tagged, never released: the shipped ViceLua.asi wasn't signed; its changes come out with 0.29.2",
    "v0.29.1": "tagged, never released: ViceMenu's self-test failed in its release pass; its changes come out with 0.29.2",
    "v0.33.1": "tagged, never released: the installer didn't know 0.33.0's files; its changes come out with 0.33.2",
}


def release_tags(root):
    # tags HEAD contains: a tag only a fork has (v0.3.4, v0.3.5) is not a release, nor one in NOT_RELEASED
    return [t for t in git(root, "tag", "--merged", "HEAD", "--sort=version:refname").split()
            if re.match(r"^v\d+\.\d+\.\d+$", t) and t not in NOT_RELEASED]


EXEMPT = ("CHANGELOG.md", "docs/release-notes/", "docs/compat/", "src/updates.cpp", "tests/oldsdk/", "tools/doccheck.py", "tools/changes.py")
TEXT = (".md", ".h", ".cpp", ".lua", ".txt", ".ps1", ".py", ".json", ".cs", ".rs", ".ts", ".c", ".zig")
NEWER = re.compile(r"[Nn]ewer than (\d+\.\d+\.\d+)")
NEXT = re.compile(r"(?<![`\"'])\b([Ss])ince next\b(?![`\"'])")  # `Since next` in backticks or quotes is the docs describing it


def note_files(root):
    """Tracked text files that carry version notes: all but the history (CHANGELOG, release notes, evidence)."""
    out = git(root, "ls-files").split("\n")
    if not any(out):  # not a git checkout
        out = [p.relative_to(root).as_posix() for p in sorted(pathlib.Path(root).glob("**/*")) if p.is_file()]
    return [f for f in out if f.endswith(TEXT) and not f.startswith(EXEMPT[1:5] + ("build/",)) and f not in EXEMPT]


def left_behind(root):
    """Each "Newer than X.Y.Z" still in a file that carries version notes."""
    out = []
    for rel in note_files(root):
        for n, line in enumerate(read(root, rel).split("\n"), 1):
            for m in NEWER.finditer(line):
                out.append('%s:%d: "%s": the version note is "Since X" now, with X the release after %s ("Since next" while there is none)' % (rel, n, m.group(0), m.group(1)))
    return out


def since_next(root, version, files=None):
    """Rewrite "Since next" as "Since VERSION" (and "since next" as "since VERSION"). The files it changed."""
    changed = []
    for rel in files if files is not None else note_files(root):
        p = pathlib.Path(root) / rel
        raw = p.read_bytes().decode("utf-8", errors="surrogateescape")
        new = NEXT.sub(lambda m: m.group(1) + "ince " + version, raw)
        if new != raw:
            p.write_bytes(new.encode("utf-8", errors="surrogateescape"))
            changed.append(rel)
    return changed


VERSION = re.compile(r"^constexpr uint32_t kHookVersion = 0x([0-9A-Fa-f]{2})([0-9A-Fa-f]{2})([0-9A-Fa-f]{2});", re.M)


def pending_release(root):
    """(version, commit) while the version in src/core.cpp has no release tag: that release is being cut, and the commit is the
    one that set the version (None while that isn't committed yet). (None, None) otherwise."""
    m = VERSION.search(read(root, "src/core.cpp"))
    v = ".".join(str(int(x, 16)) for x in m.groups()) if m else None
    if not v or "v" + v in NOT_RELEASED or "v" + v in release_tags(root):
        return None, None
    if m.group(0) not in git(root, "show", "HEAD:src/core.cpp"):
        return v, None
    return v, git(root, "log", "-1", "--format=%H", "-S" + m.group(0), "HEAD", "--", "src/core.cpp").strip() or None


def unknown_releases(root):
    """Each release before the version in src/core.cpp whose two files installer/install.ps1 doesn't know. -Finish adds them to
    main after the tag, so a branch made from that tag lacks them, and its own release build would stop."""
    m = VERSION.search(read(root, "src/core.cpp"))
    if not m:
        return []
    now, table = tuple(int(x, 16) for x in m.groups()), read(root, "installer/install.ps1")
    return ["installer/install.ps1 doesn't know %s %s: take main's lines for it, or add them with tools/add-official.ps1 "
            "(a tag that was never released goes in tools/doccheck.py's NOT_RELEASED)" % (f, t[1:])
            for t in release_tags(root) if tuple(map(int, t[1:].split("."))) < now
            for f in ("ViceHook.dll", "ViceMenu.asi") if not re.search(r"'[0-9a-f]{64}' = '%s'" % re.escape(f + " " + t[1:]), table)]


def release_next(root, commit=None):
    """The files with a "Since next" the release would ship. With COMMIT, only the lines that commit has too: a later one is new work."""
    out = []
    for f in note_files(root):
        lines = {l for l in read(root, f).split("\n") if NEXT.search(l)}
        if lines and (not commit or lines & set(read(root, f, commit).split("\n"))):
            out.append(f)
    return out


def first_releases(root):
    """({Lua function: first release}, [release versions]) from the luahost.cpp and vh.lua of each release tag; None without the tags."""
    tags = release_tags(root)
    if len(tags) < 5:
        return None
    first = {}
    for t in tags:
        for n in lua_names(root, t):
            first.setdefault(n, t[1:])
    return first, [t[1:] for t in tags]


def row_problems(api, first, bound, pending=None, later=False):
    """(problems, rows checked) for the "Since X" at the start of a Lua row. A function no release has yet is "Since next"
    (or "Since PENDING" when that release is being cut). LATER: FIRST has the release being cut too, so a function in none came
    after its commit and says either."""
    problems, rows = [], 0
    for line in api.split("\n"):
        cells = line.split("|")
        if not line.startswith("|") or len(cells) < 4:
            continue
        m = re.match(r"\s*Since (\d+\.\d+\.\d+|next)\b", cells[2])
        if not m:
            continue
        for q in re.findall(r"`(vh(?:\.[a-z_0-9]+)+)", cells[1]):
            want = [first[q]] if q in first else [] if q not in bound else ["next", pending] if later else [pending or "next"]
            if not want:
                continue
            rows += 1
            if m.group(1) not in want:
                problems.append("%s says Since %s in the Lua docs, but %s (so Since %s)" % (
                    q, m.group(1), "%s is the first release that has it" % want[0] if q in first else "no release has it yet", " or ".join(want)))
    return problems, rows


def versions(root, pending=None, api=None, commit=None):
    """(problems, rows checked, release tags) for the "Since X" at the start of a Lua row; None when this checkout has no
    release tags. COMMIT is the one that set the version PENDING: what it has comes out with PENDING."""
    got = first_releases(root)
    if got is None:
        return None
    first, rel = got
    if commit:
        for n in lua_names(root, commit):
            first.setdefault(n, pending)
    problems, rows = row_problems(api if api is not None else joined(root, lua_docs(root)), first, lua_names(root), pending, bool(commit))
    return problems, rows, len(rel)


def dry_run(root):
    """Problems when "Since next" becomes a made-up release on a temp copy of the files that carry it."""
    files = sorted({f for f in note_files(root) if NEXT.search(read(root, f))} | {f for f in lua_docs(root) if read(root, f)})
    with tempfile.TemporaryDirectory() as d:
        tmp = pathlib.Path(d)
        for f in files:
            (tmp / f).parent.mkdir(parents=True, exist_ok=True)
            (tmp / f).write_bytes((pathlib.Path(root) / f).read_bytes())
        since_next(tmp, "9.9.9", files)
        left = [f for f in files if NEXT.search(read(tmp, f))]
        problems = ["dry run: %s still says Since next after since-next" % f for f in left]
        v = versions(root, pending="9.9.9", api=joined(tmp, lua_docs(tmp)))
        if v:
            problems += ["dry run: " + p for p in v[0]]
    return problems


def full(root, release=None):
    """(problems, versions() or None) of the whole check: for the release RELEASE, or for this checkout as it is."""
    problems, commit = check(root) + unknown_releases(root), None
    if not release:
        release, commit = pending_release(root)
    v = versions(root, pending=release, commit=commit)
    if v:
        problems += v[0]
        if release:
            problems += ["%s still says Since next: run python tools/doccheck.py since-next %s and commit it" % (f, release) for f in release_next(root, commit)]
        else:
            problems += dry_run(root)
    return problems, v


def selftest_window():
    """A made-up repository from a release commit to its tag: what fails and what passes on the way."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        root = pathlib.Path(d)

        def known(*versions):
            return "param(\n  [switch]$DryRun\n)\n$official = @{\n" + "".join("    '%s' = '%s %s'\n" % ("0a" * 32, f, v) for v in versions for f in ("ViceHook.dll", "ViceMenu.asi")) + "}\n"

        def commit(version, functions, rows, header, table=known("0.1.0", "0.2.0", "0.3.0", "0.4.0", "1.0.0")):
            for rel, text in {
                "installer/install.ps1": table,
                "docs/wiki/install.md": "`-DryRun`\n",
                "src/core.cpp": "constexpr uint32_t kHookVersion = 0x%02X%02X%02X;  // a comment\n" % version,
                "menu/luahost.cpp": "static const luaL_Reg vh[] = {" + "".join('{"%s", f}, ' % f for f in functions) + "{nullptr, nullptr}};\n",
                "docs/lua-api.md": "| f | d |\n|---|---|\n" + "".join("| `vh.%s()` | Since %s. x |\n" % r for r in rows) + "\n`vh.buffer(`\n",
                "sdk/inc/main.h": header,
            }.items():
                (root / rel).parent.mkdir(parents=True, exist_ok=True)
                (root / rel).write_text(text, encoding="utf-8")
            git(root, "add", "-A")
            git(root, "commit", "-q", "-m", "x")

        def fails():
            return "\n".join(full(root)[0])

        git(root, "init", "-q")
        for setting in ("user.name=x", "user.email=x@example.com", "commit.gpgsign=false", "tag.gpgsign=false"):
            git(root, "config", *setting.split("="))
        commit((1, 0, 0), ["old"], [("old", "0.1.0")], "")
        for t in ("v0.1.0", "v0.2.0", "v0.3.0", "v0.4.0", "v1.0.0"):
            git(root, "tag", t)
        assert len(release_tags(root)) == 5 and pending_release(root) == (None, None) and fails() == "", fails()
        # the release commit itself: "Since next" fails, in a row and anywhere else, before it is committed and after
        two = [("old", "0.1.0"), ("two", "1.1.0")]
        (root / "src/core.cpp").write_text("constexpr uint32_t kHookVersion = 0x010100;\n", encoding="utf-8")
        (root / "sdk/inc/main.h").write_text("// Since next.\n", encoding="utf-8")
        assert pending_release(root) == ("1.1.0", None) and "main.h still says Since next" in fails(), fails()
        commit((1, 1, 0), ["old", "two"], [two[0], ("two", "next")], "// Since next.\n")
        got = fails()
        assert "vh.two says Since next" in got and "main.h still says Since next" in got and "lua-api.md still says Since next" in got, got
        # what it left behind still fails after new work on top
        commit((1, 1, 0), ["old", "two", "new"], two + [("new", "next")], "// Since next.\n// More. Since next.\n")
        got = fails()
        assert "main.h still says Since next" in got and "lua-api.md" not in got, got
        # a clean release commit, then new work before the tag: passes, but a function of the release can't say next
        git(root, "reset", "-q", "--hard", "v1.0.0")
        commit((1, 1, 0), ["old", "two"], two, "// Since 1.1.0.\n")
        cut = git(root, "rev-parse", "HEAD").strip()
        assert pending_release(root) == ("1.1.0", cut) and fails() == "", fails()
        commit((1, 1, 0), ["old", "two", "new"], two + [("new", "next")], "// Since 1.1.0.\n// Since next.\n")
        assert pending_release(root) == ("1.1.0", cut) and fails() == "", fails()
        got = "\n".join(full(root, "1.1.0")[0])
        assert "vh.new says Since next" in got and "main.h still says Since next" in got, "the new work passed as the release: " + got
        commit((1, 1, 0), ["old", "two", "new"], [two[0], ("two", "next"), ("new", "next")], "")
        assert "vh.two says Since next" in fails() and "vh.new" not in fails(), fails()
        # the release cut again with the new work in it
        commit((1, 1, 0), ["old", "two", "new"], two + [("new", "1.1.0")], "")
        assert fails() == "" and full(root, "1.1.0")[0] == [], fails()
        # the installer has to know every release before this version, and not the version itself: -Finish adds that later
        old = known("0.1.0", "0.2.0", "0.3.0", "0.4.0")
        commit((1, 0, 0), ["old"], two[:1], "", old)
        assert fails() == "", fails()
        commit((1, 0, 1), ["old"], two[:1], "", old)
        got = full(root)[0]
        assert len(got) == 2 and "know ViceHook.dll 1.0.0:" in got[0] and "know ViceMenu.asi 1.0.0:" in got[1], got
        assert full(root, "1.0.1")[0] == got, "the release's own check misses it"
        commit((1, 0, 1), ["old"], two[:1], "", old + known("1.0.0").replace("ViceMenu.asi 1.0.0", "ViceMenu.asi 1.0.00"))
        assert len(full(root)[0]) == 1 and "ViceMenu.asi 1.0.0:" in fails(), fails()
        # a version tagged but never released is not one it has to know, nor one that waits for a tag
        git(root, "tag", "v0.29.0")
        commit((1, 0, 1), ["old"], two[:1], "")
        assert fails() == "", fails()
        commit((0, 29, 0), ["old"], two[:1], "")
        assert pending_release(root) == (None, None), pending_release(root)


def selftest():
    assert not set(NOT_RELEASED) & set(release_tags(ROOT)), "a tag in NOT_RELEASED counted as a release"
    # its docstring and selftest have the phrase as plain text: since-next must not rewrite them
    assert "tools/changes.py" not in note_files(ROOT), "tools/changes.py counted as a file with version notes"
    selftest_window()
    with tempfile.TemporaryDirectory() as d:
        root = pathlib.Path(d)
        for rel, text in {
            "menu/luahost.cpp": 'static const luaL_Reg vh[] = {{"hello", f}, {"bye", g}, {nullptr, nullptr}};\n'
                                'static const luaL_Reg buffer[] = {{"i32", a}, {nullptr, nullptr}};\n'
                                'x.emit("ev_one"); y.emit(on ? "ev_two" : "ev_three");',
            "menu/vh.lua": "function vh.ui.thing(a) end",
            "src/core.cpp": 'GetPrivateProfileIntW(L"debug", L"some_key", 0, p);',
            "src/console.cpp": 'if (cmd == "SPIN") {}',
            "installer/install.ps1": "param(\n  [string[]]$Zips,\n  [switch]$DryRun, # $Not\n  [string]$Url = 'x'\n)\n$After = 1\n",
            "tools/vh.ps1": "try {\n    switch ($command) {\n        'new' { a }\n        'zap' {\n            b\n        }\n    }\n}\n",
            "tools/mcp.py": 'TOOLS = [\n    {"name": "lua",\n     "x": {"name": "inner"}},\n    {"name": "warp",\n',
            "menu/pages/one.cpp": 'p = {toggle("Never wanted", &a), action( "Fix \\"it\\"", [] {}), info("A row"), transaction("no")};',
            "lua/luauhost.cpp": 'static const luaL_Reg top[] = {{"log", a}, {nullptr, nullptr}};\nstatic const luaL_Reg tm[] = {{"stop", b}, {"after", c}, '
                                '{"later", notYetNil}, {nullptr, nullptr}};\nlib(L, "timer", tm);',
            "docs/luau.md": "`vise.log(text)`, `vise.timer.after(ms)`, `vise.audio.stop(id)`\n",
            "docs/vh.md": "`vh.bat new`, `.\\vh.bat help`\n",
            "docs/wiki/mcp.md": "`lua`\n",
            "docs/wiki/install.md": "`-DryRun`, `-ZipsAll`, **Fix \"it\"**\n",
            "docs/wiki/menu-one.md": "**Never wanted** and Fix \"it\" and **more**\n",
            "docs/lua-api.md": "| f | d |\n|---|---|\n| `vh.hello()` | x |\n| `vh.ui.thing()` | x |\n`vh.buffer(` buf:i32\n## Events\n| e | d |\n|---|---|\n| `ev_one` | x |\n| `ev_two` | x |\n",
            "docs/CONSOLE.md": "nothing here",
            "README.md": "",
        }.items():
            p = root / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")
        got = "\n".join(check(root))
        for must in ("vh.bye", "ev_three", "some_key", "spin", "option -Zips", "option -Url", "vh command zap", "MCP tool warp", "vise.timer.stop", 'row "Fix "it""'):
            assert must in got, (must, got)
        assert len(got.split("\n")) == 10, got  # nothing else: not $Not, $After, inner, the info row or transaction()
        assert "vh.hello" not in got and "ev_one" not in got and "vh.ui.thing" not in got and "i32" not in got, got
        more = 'option Zips why\noption Url why\nvh zap why\nmcp warp why\nluau timer.stop why\nmenu Fix_"it" why\n'
        (root / "tools/doccheck-allow.txt").write_text("lua vh.bye why\nevent ev_three why\nini some_key why\ncommand spin why\n" + more, encoding="utf-8")
        assert check(root) == [], check(root)
        # a file a reader finds nothing in any more
        old = (root / "tools/mcp.py").read_text(encoding="utf-8")
        (root / "tools/mcp.py").write_text(old.replace('"name"', "'name'"), encoding="utf-8")
        assert ["mcp_tools() finds nothing" in p for p in check(root)] == [True], check(root)
        (root / "tools/mcp.py").write_text(old, encoding="utf-8")
        # the wiki counts too: a function, an event and a command that only a wiki page has
        (root / "tools/doccheck-allow.txt").write_text("ini some_key why\n" + more, encoding="utf-8")
        (root / "docs/wiki/lua-more.md").write_text("`vh.bye()` says bye.\n\n## Events\n`ev_three`\n\n## Next\n", encoding="utf-8")
        assert [p for p in check(root) if "spin" not in p] == [] and len(check(root)) == 1, check(root)
        (root / "docs/wiki/console.md").write_text("`spin` spins.\n", encoding="utf-8")
        assert check(root) == [], check(root)
        (root / "docs/wiki/lua-more.md").write_text("`vh.bye()` says bye.\n\n## Events\n\n## Next\n`ev_three`\n", encoding="utf-8")
        assert "ev_three" in "\n".join(check(root)), "an event outside the Events part counted"
        (root / "docs/wiki/lua-more.md").write_text("`vh.bye()` says bye.\n\n## Events\n`ev_three`\n", encoding="utf-8")
        (root / "docs/split.md").write_text("| a | b |\n|---|---|\n| 1 | 2 |\n\n| 3 | 4 |\n", encoding="utf-8")
        assert "docs/split.md:5" in "\n".join(check(root)), check(root)
        (root / "docs/split.md").unlink()
        # the phrase: "Newer than" is caught, "Since next" is rewritten (keeping CRLF and the case), the docs may describe it in backticks
        (root / "docs/old.md").write_bytes(b"A row. Newer than 0.20.0. Also newer than 0.7.0.\r\n")
        got = "\n".join(check(root))
        assert "docs/old.md:1" in got and got.count("docs/old.md") == 2, got
        (root / "docs/old.md").unlink()
        (root / "docs/new.md").write_bytes(b"One. Since next. Two (since next).\r\nThe `Since next` in backticks stays, so does \"since next\".\r\n")
        assert since_next(root, "0.29.0") == ["docs/new.md"]
        assert (root / "docs/new.md").read_bytes() == b"One. Since 0.29.0. Two (since 0.29.0).\r\nThe `Since next` in backticks stays, so does \"since next\".\r\n"
        assert since_next(root, "0.29.0") == []
        (root / "docs/new.md").unlink()
    # the rows: a function in a release says that release, one in none says next (or the release being cut)
    api = "| f | d |\n|---|---|\n| `vh.old()` | Since 0.12.0. x |\n| `vh.fresh()` | Since next. x |\n| `vh.wrong()` | Since 0.13.0. x |\n| `vh.late()` | Since next. x |\n| `vh.plain()` | x |\n"
    first, bound = {"vh.old": "0.12.0", "vh.wrong": "0.14.0", "vh.late": "0.15.0"}, {"vh.old", "vh.fresh", "vh.wrong", "vh.late", "vh.plain"}
    got, rows = row_problems(api, first, bound)
    assert rows == 4 and len(got) == 2 and "vh.wrong says Since 0.13.0" in got[0] and "vh.late says Since next" in got[1], got
    got, rows = row_problems(api.replace("`vh.fresh()` | Since next", "`vh.fresh()` | Since 0.29.0").replace("`vh.late()` | Since next", "`vh.late()` | Since 0.15.0"), first, bound, "0.29.0")
    assert len(got) == 1 and "vh.wrong" in got[0], got
    print("doccheck selftest: ok")


if __name__ == "__main__":
    args = sys.argv[1:]
    if args[:1] == ["selftest"]:
        selftest()
        sys.exit(0)
    if args[:1] == ["since-next"] and len(args) == 2 and re.match(r"^\d+\.\d+\.\d+$", args[1]):
        for f in since_next(ROOT, args[1]):
            print("doccheck: Since next is Since %s in %s" % (args[1], f))
        sys.exit(0)
    release = args[1] if args[:1] == ["release"] and len(args) == 2 and re.match(r"^\d+\.\d+\.\d+$", args[1]) else None
    if args and not release:
        sys.exit("usage: doccheck.py [selftest | since-next X.Y.Z | release X.Y.Z]")
    problems, v = full(ROOT, release)
    if v is None:
        print("doccheck: versions skipped (this checkout has no release tags)")
    else:
        print("doccheck: versions checked: %d Since lines of the Lua docs against %d release tags" % (v[1], v[2]))
    for p in problems:
        print("doccheck:", p)
    print("doccheck:", "FAIL, %d problem(s)" % len(problems) if problems else "PASS")
    sys.exit(1 if problems else 0)
