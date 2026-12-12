"""Builds the native database page for the site: one static HTML file, searchable by name and hash,
from data/natives-<build>.json (the GTA VI NativeDB). CMake runs it again whenever that file changes.

    python tools/nativedb_page.py [OUT]      (default build/natives.html)
"""
import html
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "data" / "natives-1794606036.json"

PAGE = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>GTA VI native database ({count} natives) - ViceHook</title>
<meta name="description" content="Search the {count} script natives of GTA VI {version} by name or hash: namespace, parameters, return type and how far each name is checked.">
<style>
:root {{ color-scheme: light dark; --fg: #1b1b1b; --bg: #fff; --dim: #666; --line: #ddd; --hi: #f3f3f3; }}
@media (prefers-color-scheme: dark) {{ :root {{ --fg: #e6e6e6; --bg: #141414; --dim: #9a9a9a; --line: #333; --hi: #1f1f1f; }} }}
body {{ margin: 0 auto; max-width: 72rem; padding: 1rem; font: 15px/1.45 system-ui, sans-serif; color: var(--fg); background: var(--bg); }}
h1 {{ font-size: 1.4rem; margin: .2rem 0; }}
p {{ margin: .4rem 0; }}
.dim {{ color: var(--dim); }}
input {{ width: 100%; box-sizing: border-box; font: inherit; padding: .5rem .6rem; margin: .6rem 0; border: 1px solid var(--line); border-radius: 4px; background: var(--bg); color: var(--fg); }}
table {{ width: 100%; border-collapse: collapse; font: 13px/1.4 ui-monospace, Consolas, monospace; }}
th, td {{ text-align: left; padding: .25rem .5rem; border-bottom: 1px solid var(--line); vertical-align: top; }}
tbody tr:hover {{ background: var(--hi); }}
td.n {{ word-break: break-all; }}
</style>
</head>
<body>
<h1>GTA VI native database</h1>
<p><strong id="count">{count_text} natives</strong> in GTA VI {version} ({exe}), {named_text} with a name.
How sure each name is: <em>verified</em> means checked in game; <em>corroborated</em>, <em>inferred</em> and <em>guide</em> are not.</p>
<p class="dim">From the GTA VI NativeDB of <a href="https://github.com/modpapi/scripthook-vi">ScriptHook VI</a>
(CC BY 4.0). ViceHook calls these through <code>natives.h</code> and Lua mods through <code>vh.native</code>.</p>
<label for="q" class="dim">Search by name (<code>SET_ENTITY_HEALTH</code>, <code>ENTITY::SET_ENTITY</code>) or hash (<code>0x742054EA53D89812</code>, or part of one)</label>
<input id="q" type="search" autocomplete="off" spellcheck="false" autofocus placeholder="Name or hash">
<p id="status" class="dim"></p>
<table>
<thead><tr><th>Name</th><th>Hash</th><th>Parameters</th><th>Returns</th><th>Name checked</th></tr></thead>
<tbody id="rows"></tbody>
</table>
<script>
// [namespace, name, hash, params, returns, confidence]
const N = {data};
const LIMIT = 300;
const q = document.getElementById("q"), rows = document.getElementById("rows"), status = document.getElementById("status");
function match(n, s) {{
  if (!s) return true;
  const h = s.replace(/^0x/, "");
  return (n[0] + "::" + n[1]).toUpperCase().includes(s) || (h && /^[0-9A-F]+$/.test(h) && n[2].includes(h));
}}
function show() {{
  const s = q.value.trim().toUpperCase().replace(/^0X/, "0x");
  const hits = N.filter(n => match(n, s));
  const f = document.createDocumentFragment();
  for (const n of hits.slice(0, LIMIT)) {{
    const tr = document.createElement("tr");
    for (const t of [n[0] + "::" + n[1], "0x" + n[2], n[3] || "none", n[4] || "void", n[5]]) {{
      const td = document.createElement("td"); td.textContent = t; tr.appendChild(td);
    }}
    tr.firstChild.className = "n";
    f.appendChild(tr);
  }}
  rows.replaceChildren(f);
  status.textContent = hits.length.toLocaleString("en") + " of " + N.length.toLocaleString("en") + " match"
    + (hits.length > LIMIT ? "; the first " + LIMIT + " are shown" : "");
  history.replaceState(null, "", s ? "#" + encodeURIComponent(q.value.trim()) : location.pathname);
}}
q.value = decodeURIComponent(location.hash.slice(1));
q.addEventListener("input", show);
show();
</script>
</body>
</html>
"""


def build(db):
    natives = db["natives"]
    data = [[v["namespace"], name, v["id"][2:].upper(), ", ".join(v["params"]), v["ret"] or "", v["confidence"]]
            for name, v in sorted(natives.items(), key=lambda kv: (kv[1]["namespace"], kv[0]))]
    count = len(data)
    named = sum(1 for d in data if not d[1].startswith("_0x"))
    b = db["build"]
    page = PAGE.format(
        count=count, count_text=f"{count:,}", named_text=f"{named:,}",
        version=html.escape(b["version"]), exe=html.escape(b["exe"]),
        # "<" escaped so no name can end the <script> block
        data=json.dumps(data, separators=(",", ":")).replace("<", "\\u003c"))
    return page, count


def main():
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build" / "natives.html"
    page, count = build(json.loads(SRC.read_text(encoding="utf-8")))
    assert f"{count:,} natives" in page and page.count('["') == count, "every native is on the page"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(page, encoding="utf-8", newline="\n")
    print(f"{out}: {count:,} natives")


if __name__ == "__main__":
    main()
