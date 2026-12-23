"""Builds the API reference for the site: one page for each export of ViceHook.dll and each Lua `vh` function, and an index of all of them.

The exports come from sdk/abi/exports.txt (name and first release) and sdk/inc/main.h (the declaration and the comment above it). The Lua
functions come from tools/vh.d.lua (the signature). What each one does, and an example, come from the wiki's pages in docs/wiki/: the
table row or the heading that starts with the function. Natives keep their own page, natives.html, where natives.html#NAME links to one.

    python tools/apidocs.py [OUT]      write OUT/api.html and OUT/api/ (default build/site); for the site, OUT is its vicehook folder
    python tools/apidocs.py check      build into a temp folder and fail when an export or a vh function has no page or no description
    python tools/apidocs.py selftest   the parser's own checks

tools/wiki.py makes the wiki these pages link to.
"""
import html
import pathlib
import re
import shutil
import sys
import tempfile

import sitepage
from sitepage import HOME, REPO, inline, markdown, table_cells

ROOT = pathlib.Path(__file__).resolve().parent.parent
BASE = HOME + "api/"


# ---- The exports: sdk/abi/exports.txt and sdk/inc/main.h --------------------------------------------------------

def read_exports(text):
    """[(name, since, declaration)] from exports.txt."""
    out = []
    for line in text.splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        name, since, decl = re.split(r"\s{2,}", line.strip(), maxsplit=2)
        out.append((name, since, decl))
    return out


DECL = re.compile(r"^VH_API\s+(?:VH_DEPRECATED\([^)]*\)\s+)?[^;(]*?\b(\w+)\s*\(")


def read_header(text):
    """For each export declared in main.h: its line, its section, the comment block above its group, the
    types and constants between that comment and it, and the other exports of the group.

    A group is a comment block and the run of lines after it up to the next comment block or blank line. Every
    VH_API line in the run shares the block."""
    lines = text.splitlines()
    info, section = {}, ""
    comment, extra, group = [], [], []

    def close():
        for name in group:
            info[name]["group"] = list(group)

    for n, line in enumerate(lines, 1):
        s = line.strip()
        m = re.match(r"//\s*----\s*(.*?)\s*-*$", s)
        if m:
            close()
            section, comment, extra, group = m.group(1), [], [], []
            continue
        if s.startswith("//"):
            if group or extra and not comment:
                close()
                comment, extra, group = [], [], []
            elif extra:  # a comment after a typedef still belongs to the same group
                extra.append(line)
                continue
            comment.append(s[2:].strip())
            continue
        if not s:
            close()
            comment, extra, group = [], [], []
            continue
        m = DECL.match(s)
        if m:
            name = m.group(1)
            info[name] = {"line": n, "group": [], "section": section, "comment": " ".join(c for c in comment if c),
                          "extra": "\n".join(extra), "decl": s}
            group.append(name)
            continue
        if not s.startswith("#pragma") and not s.startswith("#include"):
            extra.append(line)
    close()
    return info


# ---- The Lua functions: tools/vh.d.lua -------------------------------------------------------------------------------

def read_stubs(text):
    """[(name, params, annotations)] for each `function vh....` in vh.d.lua, in file order."""
    out, notes = [], []
    for line in text.splitlines():
        if line.startswith("---@param") or line.startswith("---@return"):
            notes.append(line[3:])
            continue
        m = re.match(r"function (vh(?:\.\w+)+)\((.*)\)\s*end", line)
        if m:
            out.append((m.group(1), m.group(2), list(notes)))
        if not line.startswith("---"):
            notes = []
    return out


def stub_type(text):
    """The type a @param or @return line starts with: up to the first space that isn't inside brackets, nor after a : , or |."""
    depth = 0
    for n, ch in enumerate(text):
        depth += (ch in "({[<") - (ch in ")}]>")
        if ch == " " and not depth and text[n - 1] not in ":,|":
            return text[:n]
    return text


def typed(name, text, optional=False):
    """`name: type` in words: a type that ends in ? or |nil, or an OPTIONAL one, is "or nil"."""
    bare = text
    if not re.search(r"\)\s*:[^)]*$", text):  # the ? after a function's result belongs to the result
        bare = text.removesuffix("?").removesuffix("|nil")
    return "`%s%s`%s" % (name and name + ": ", bare, " or nil" if optional or bare != text else "")


def takes(item):
    """[(Markdown, note)] for each argument in the declaration. One the stubs have no type for is only named."""
    stubs = {}
    for note in item.notes:
        if note.startswith("@param "):
            _, name, rest = note.split(None, 2)
            kind = stub_type(rest)
            stubs[name.rstrip("?")] = typed(name.rstrip("?"), kind, name.endswith("?")), rest[len(kind):].strip()
    return [stubs.get(name, ("`%s`" % name, "")) for name in re.findall(r"[^\s,]+", item.decl.partition("(")[2].rpartition(")")[0])]


def gives(item):
    """[(Markdown, name or note)] for each value in the @return lines."""
    out = []
    for note in item.notes:
        depth, parts = 0, [""]
        for ch in note[8:] if note.startswith("@return ") else "":
            depth += (ch in "({[<") - (ch in ")}]>")
            if ch == "," and not depth:
                parts.append("")
            else:
                parts[-1] += ch
        for part in filter(None, map(str.strip, parts)):
            kind = stub_type(part)
            out.append((typed("", kind), part[len(kind):].strip()))
    return out


# ---- What the wiki says of each one ----------------------------------------------------------------------------------

class Item:
    """An export or a vh function. PAGE is the wiki page that describes it (None when no page does), ANCHOR its place there."""
    def __init__(self, name, file, decl, since, notes=(), info=None):
        self.name, self.file, self.decl, self.since, self.notes, self.info = name, file, decl, since, list(notes), info or {}
        self.page, self.anchor, self.text, self.section, self.example = None, "", "", "", None


class Api:
    def __init__(self, exports, lua, problems):
        self.exports, self.lua, self.problems = exports, lua, problems
        self.files = {i.file for i in exports + lua} | {"cookbook.html"}


NAME = r"(vh(?:\.\w+)+|[A-Za-z_]\w*)\("


def describe(page, items, problems, header=""):
    """Gives each function PAGE describes, in a table row or a heading, its text and its place."""
    section, anchor, since, taking = "", "", "", []
    slugs = sitepage.Slugs()

    def take(name, where, text, first):
        item = items.get(name)
        if not item:
            if name.startswith("vh.") or page.path.startswith("docs/wiki/cpp-") and header and not re.search(r"\b%s\b" % name, header):
                problems.append("%s describes %s, which isn't in the %s" % (page.path, name, "type stubs" if name.startswith("vh.") else "SDK header"))
            return None
        if item.page:
            problems.append("%s and %s both describe %s: keep one" % (item.page.path, page.path, name))
            return None
        item.page, item.anchor, item.text, item.section = page, where, text, section
        m = re.match(r"\s*Since (\d+\.\d+\.\d+|next)", first)
        if not item.since and (m or since):
            item.since = m.group(1) if m else since
        return item

    fence = None
    for line in page.text.split("\n"):
        m = sitepage.FENCE.match(line)
        if fence or m:
            fence = (None if line.strip() == fence else fence) if fence else m.group(2)
            for item in taking:
                item.text += line + "\n"
            continue
        m = re.match(r"(#{1,6})\s+(.*?)\s*#*$", line)
        if m:
            section, anchor, taking = re.sub(r"`", "", m.group(2)), slugs(m.group(2)), []
            if len(m.group(1)) <= 2:
                since = ""
            hit = re.match("`" + NAME, m.group(2))
            if hit:
                item = take(hit.group(1), anchor, "", "")
                taking = [item] if item else []
            continue
        m = re.match(r"Since (\d+\.\d+\.\d+|next)", line)
        if m:
            since = since or m.group(1)
            for item in taking:
                item.since = item.since or since
        if line.startswith("| `"):
            cells = table_cells(line)
            for name in re.findall("`" + NAME, cells[0]) if len(cells) > 1 else ():
                take(name, name, cells[1], cells[1])
        for item in taking:
            item.text += line + "\n"


def examples(pages, items, lang):
    """The shortest code block of the wiki that calls each function."""
    found = {}
    for page in pages:
        for m in re.finditer(r"^```%s( part)?\n(.*?)^```" % lang, page.text, re.S | re.M):
            code = m.group(2).rstrip()
            if code.count("\n") > 45:
                continue
            for name in set(re.findall(r"(?<![\w.])" + NAME, code)):
                if name in items and (name not in found or len(code) < len(found[name][1])):
                    found[name] = (page, code)
    for name, hit in found.items():
        items[name].example = hit


def read(root=ROOT, pages=None):
    """Everything the pages say, from the repo's files. PAGES are the wiki's, when they are read already."""
    text = lambda path: (root / path).read_text(encoding="utf-8")
    problems, header, exports = [], read_header(text("sdk/inc/main.h")), []
    for name, since, decl in read_exports(text("sdk/abi/exports.txt")):
        if name not in header:
            problems.append("export %s is in exports.txt but not declared in main.h" % name)
        exports.append(Item(name, "c/" + name + ".html", decl, since, info=header.get(name)))
    lua = [Item(name, "lua/" + name + ".html", "%s(%s)" % (name, params), "", notes) for name, params, notes in read_stubs(text("tools/vh.d.lua"))]
    pages = [p for p in pages or sitepage.wiki_pages(root, []) if p.path]
    items = {i.name: i for i in exports + lua}
    everything = "\n".join(f.read_text(encoding="utf-8", errors="replace") for f in sorted((root / "sdk").rglob("*.h*")))
    for page in pages:
        if page.path.startswith("docs/wiki/"):  # a porting guide's tables name functions too, but don't describe them
            describe(page, items, problems, everything)
    examples(pages, {i.name: i for i in lua}, "lua")
    examples(pages, {i.name: i for i in exports}, "cpp")
    return Api(exports, lua, problems)


# ---- Pages --------------------------------------------------------------------------------------------------------

def wiki_link(source):
    """Links in the text of the wiki page SOURCE, seen from a page in api/c/ or api/lua/."""
    outs = {}

    def resolve(target):
        path, _, anchor = target.partition("#")
        tail = "#" + anchor if anchor else ""
        if path.startswith(HOME):
            return "../../" + path[len(HOME):] + tail
        if re.match(r"[a-z]+:", path):
            return target
        if not path:
            return "../../wiki/" + source.href + tail
        full = sitepage.join(source.path.rpartition("/")[0], path)
        if not outs:
            outs.update({p.path: p.href for p in sitepage.wiki_pages(ROOT, []) if p.path})
        return "../../wiki/" + outs[full] + tail if full in outs else REPO + "/blob/main/" + full + tail
    return resolve


def item_page(item, lua, by_name):
    where = '<a href="../../wiki/%s#%s">%s</a>' % (item.page.href, item.anchor, html.escape(item.page.title)) if item.page else ""
    since = "" if not item.since else "Since the next release" if item.since == "next" else "Since ViceHook " + item.since
    body = ["<p class=\"dim\"><a href=\"../../api.html\">API reference</a> / %s</p>" % ("Lua" if lua else "C++"),
            "<h1><code>%s</code></h1>" % html.escape(item.name),
            "<p class=\"dim\">%s</p>" % ". ".join(x for x in (since, "In the wiki: " + where if where else "") if x),
            "<pre><code>%s</code></pre>" % sitepage.highlight(item.decl, "lua" if lua else "cpp")]
    if item.page:
        body.append(markdown(item.text, shift=1, resolve=wiki_link(item.page)))
    if item.notes:
        rows = ["- %s %s%s" % (what, kind, " (%s)" % note if note else "") for what, part in (("Takes", takes(item)), ("Gives back", gives(item))) for kind, note in part]
        body.append("<h2>What it takes and gives back</h2>" + markdown("\n".join(rows)))
    if item.example and item.example[1] not in item.text:
        page, code = item.example
        body.append('<h2>Example</h2><pre><code>%s</code></pre><p class="dim">From <a href="../../wiki/%s">%s</a>.</p>' % (
            sitepage.highlight(code, "lua" if lua else "cpp"), page.href, html.escape(page.title)))
    if not lua:
        info = item.info
        if info.get("comment"):
            body.append("<h2>From main.h</h2><p>%s</p>" % re.sub(r"`([^`]+)`", r"<code>\1</code>", html.escape(info["comment"], quote=False)))
        if info.get("extra", "").strip():
            body.append("<h2>Types and constants</h2><pre><code>%s</code></pre>" % sitepage.highlight(info["extra"].strip("\n"), "cpp"))
        others = [g for g in info.get("group", []) if g != item.name and g in by_name]
        if others:
            body.append("<p>Goes with %s.</p>" % ", ".join('<a href="%s.html"><code>%s</code></a>' % (g, g) for g in others))
        body.append('<p><a href="%s/blob/main/sdk/inc/main.h#L%d">main.h, line %d</a>. <a href="%s/blob/main/STABILITY.md">What stays the same between releases</a>.</p>'
                    % (REPO, info.get("line", 1), info.get("line", 1), REPO))
    if item.name == "vh.native":
        body.append('<p>Every native, with a link to each: <a href="../../natives.html">the native list</a>.</p>')
    desc = sitepage.first_sentence(re.sub(r"^Since \S+?\. ", "", item.text.strip()) or item.info.get("comment", "") or item.name)
    return sitepage.frame(item.name + (" - ViceHook Lua API" if lua else " - ViceHook plugin API"), "%s: %s" % (item.name, desc),
                          BASE + item.file, "../../", '<main id="main" class="one">%s</main>' % "\n".join(body), here="API")


def build(site, root=ROOT):
    """Writes SITE/api.html (the index) and the pages under SITE/api/. SITE is the site's vicehook folder, or any folder to build into:
    only SITE/api.html and SITE/api/ are replaced."""
    api, out, written = read(root), site / "api", []
    if out.exists():
        shutil.rmtree(out)
    (out / "c").mkdir(parents=True)
    (out / "lua").mkdir(parents=True)
    by_name = {i.name: i for i in api.exports + api.lua}
    for items, lua in ((api.exports, False), (api.lua, True)):
        for item in items:
            if not item.page and not item.info.get("comment"):
                api.problems.append("no wiki page describes %s" % item.name)
            (out / item.file).write_text(item_page(item, lua, by_name), encoding="utf-8", newline="\n")
            written.append("api/" + item.file)
    (out / "cookbook.html").write_text(sitepage.moved("../wiki/cookbook.html", "The Lua cookbook"), encoding="utf-8", newline="\n")
    written.append("api/cookbook.html")

    def index(items, group):
        groups = {}
        for i in items:
            groups.setdefault(group(i), []).append(i)
        return "".join("<h3>%s</h3><ul class=\"cols\">%s</ul>" % (title, "".join(
            '<li><a href="api/%s"><code>%s</code></a>%s</li>' % (i.file, i.name, ' <span class="dim">%s</span>' % i.since if i.since else "") for i in part))
            for title, part in groups.items())

    def lua_group(item):
        return '<a href="wiki/%s">%s</a>' % (item.page.href, html.escape(item.page.title)) if item.page else "Other"

    body = ["<h1>ViceHook API reference</h1>",
            "<p>Every function ViceHook.dll gives C and C++ plugins, and every <code>vh</code> function a Lua mod can call, each on its own page with its "
            "first release. There are %d exports and %d Lua functions. To learn them in order, start with the <a href=\"wiki/first-lua-mod.html\">first Lua mod</a> or the "
            "<a href=\"wiki/first-plugin.html\">first C++ plugin</a>.</p>" % (len(api.exports), len(api.lua)),
            "<p>Also here: the <a href=\"wiki/cookbook.html\">Lua cookbook</a>, the <a href=\"natives.html\">native list</a> (<code>natives.html#NAME</code> opens one "
            "native) and <a href=\"%s/blob/main/STABILITY.md\">what stays the same between releases</a>.</p>" % REPO,
            "<p><a href=\"#lua\">Lua functions</a> or <a href=\"#c\">C++ exports</a></p>",
            "<h2 id=\"lua\">Lua functions</h2>", index(api.lua, lua_group),
            "<h2 id=\"c\">C++ exports</h2>", index(api.exports, lambda i: html.escape(i.info.get("section", "Other")))]
    (site / "api.html").write_text(sitepage.frame(
        "ViceHook API reference: every GTA VI plugin export and Lua function", "Every ViceHook plugin export and Lua vh function for GTA VI mods, one page each.",
        HOME + "api.html", "./", '<main id="main" class="one">%s</main>' % "\n".join(body), here="API"), encoding="utf-8", newline="\n")
    return api, written + ["api.html"]


# ---- Commands -------------------------------------------------------------------------------------------------------

def check():
    with tempfile.TemporaryDirectory() as tmp:
        api, written = build(pathlib.Path(tmp))
    for p in api.problems:
        print("apidocs: " + p)
    print("apidocs: %d exports, %d vh functions, %d pages, %d problems" % (len(api.exports), len(api.lua), len(written), len(api.problems)))
    print("apidocs check: " + ("FAIL" if api.problems else "PASS"))
    return 1 if api.problems else 0


def selftest():
    fails = []

    def expect(what, got, want):
        if got != want:
            fails.append("%s: got %r, want %r" % (what, got, want))

    h = read_header("""// ---- Scripts ----------
// Runs a script.
// Any thread.
VH_API void a(int x);
VH_API void b();

// On its own.
typedef struct S { int n; } S;
// More about S.
VH_API void c(S* s);
VH_API VH_DEPRECATED("use c") int d(void);
// ---- Misc ------
VH_API int e();
""")
    expect("a comment", h["a"]["comment"], "Runs a script. Any thread.")
    expect("b shares a's comment", h["b"]["comment"], "Runs a script. Any thread.")
    expect("a's group", h["a"]["group"], ["a", "b"])
    expect("c comment", h["c"]["comment"], "On its own.")
    expect("c extra holds the typedef", "typedef struct S" in h["c"]["extra"], True)
    expect("deprecated d is read", h["d"]["section"], "Scripts")
    expect("e section", h["e"]["section"], "Misc")
    expect("e no comment", h["e"]["comment"], "")
    expect("exports", read_exports("# x\nfoo  0.1.0  void foo(int a)\nbar  next  int bar()\n"),
           [("foo", "0.1.0", "void foo(int a)"), ("bar", "next", "int bar()")])
    stubs = read_stubs("---@param x number\n---@return integer\nfunction vh.f(x) end\nfunction vh.ui.g() end\n")
    expect("stubs", [s[0] for s in stubs], ["vh.f", "vh.ui.g"])
    expect("stub notes", stubs[0][2], ["@param x number", "@return integer"])
    expect("stub notes reset", stubs[1][2], [])
    f = Item("vh.f", "", "vh.f(model, at, on, more, cb)", "", ["@param at vh.Vector? the player's place", "@param on? fun(a: integer, b: any)", "@param cb? fun(): boolean", "@return vh.Entity? car, string? why", "@return a|b|nil", "@return fun(a: x): boolean?", "@return boolean?, {x: number, y: number}[]"])
    expect("takes", takes(f), [("`model`", ""), ("`at: vh.Vector` or nil", "the player's place"), ("`on: fun(a: integer, b: any)` or nil", ""), ("`more`", ""), ("`cb: fun(): boolean` or nil", "")])
    expect("gives", gives(f), [("`vh.Entity` or nil", "car"), ("`string` or nil", "why"), ("`a|b` or nil", ""), ("`fun(a: x): boolean?`", ""),
                              ("`boolean` or nil", ""), ("`{x: number, y: number}[]`", "")])
    # The wiki's words, and the Markdown reader the pages share.
    page = sitepage.Page("docs/wiki/lua-x.md", "g", "X", "lua-x", "X", "# X\n\nText.\n\n## Drawing\n\nSince 0.12.0. Text.\n\n| Function | What |\n|---|---|\n"
                         "| `vh.f(x) -> n` | Does f. Uses `a|b`. |\n| `vh.k()` | Since 0.14.0. K. |\n\n### `vh.g(y)`\n\nG text.\n\n```lua part\nvh.g(1)\n# no heading\n```\n\n## Next\n\nMore.\n")
    items = {n: Item(n, n, n, "") for n in ("vh.f", "vh.g", "vh.h", "vh.k")}
    problems = []
    describe(page, items, problems)
    expect("a row's text", items["vh.f"].text, "Does f. Uses `a|b`.")
    expect("a row takes its section's release", items["vh.f"].since, "0.12.0")
    expect("a row's own release wins", items["vh.k"].since, "0.14.0")
    expect("a heading's text", items["vh.g"].text.strip(), "G text.\n\n```lua part\nvh.g(1)\n# no heading\n```")
    expect("places", (items["vh.f"].anchor, items["vh.g"].anchor), ("vh.f", "vhgy"))
    expect("nobody describes h", items["vh.h"].page, None)
    examples([page], items, "lua")
    expect("an example", items["vh.g"].example[1], "vh.g(1)\n# no heading")
    describe(page, items, problems)
    expect("twice is a problem", len(problems), 3)
    expect("cells keep a bar in code", table_cells("| `a|b` | c |"), ["`a|b`", "c"])
    expect("a bar with a backslash", table_cells(r"| `a\|b` | c |"), ["`a|b`", "c"])
    expect("inline", inline("`x<y` and [t `c`](lua-api.md) **b** *i* 2*3*4 https://a.b/c."),
           '<code>x&lt;y</code> and <a href="%s/blob/main/docs/lua-api.md">t <code>c</code></a> <strong>b</strong> <em>i</em> 2*3*4 <a href="https://a.b/c">https://a.b/c</a>.' % REPO)
    expect("GitHub's anchors", [sitepage.slug(t) for t in ("C# & `vh.x()` mods", "Won't start: why?", "A  b_c-d")], ["c--vhx-mods", "wont-start-why", "a--b_c-d"])
    expect("markdown", markdown("# T\n\nA `b`.\n\n```lua\nx = 1 < 2\n```\n\n- one\n  more\n  - in\n- two\n\n1. a\n\n   ```bat\n   run\n   ```\n2. b\n\n> q\n<!-- no\n -->\n# T\n"),
           '<h1 id="t">T</h1>\n<p>A <code>b</code>.</p>\n<pre><code class="language-lua">x = <span class="n">1</span> &lt; <span class="n">2</span></code></pre>\n'
           '<ul><li>one more\n<ul><li>in</li></ul></li><li>two</li></ul>\n<ol><li><p>a</p>\n<pre><code class="language-bat">run</code></pre></li><li>b</li></ol>\n'
           '<blockquote><p>q</p></blockquote>\n<h1 id="t-1">T</h1>')
    for f in fails:
        print("apidocs selftest FAIL: " + f)
    print("apidocs selftest: " + ("FAIL" if fails else "PASS"))
    return 1 if fails else 0


def main(argv):
    if argv[:1] == ["selftest"]:
        return selftest()
    if argv[:1] == ["check"]:
        return check()
    out = pathlib.Path(argv[0]) if argv else ROOT / "build" / "site"
    api, written = build(out)
    for p in api.problems:
        print("apidocs: " + p)
    print("apidocs: wrote %d pages to %s" % (len(written), out))
    return 1 if api.problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
