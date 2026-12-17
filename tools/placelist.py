#!/usr/bin/env python3
"""Writes menu/placelist.h: ViceMenu's places, the map's own regions (state, counties, districts, cities and towns,
neighbourhoods, sub-neighbourhoods and bodies of water), from the game's files.

    python tools/placelist.py SHAPES TEXT [NOWORLD]

SHAPES is a folder holding the converted region files, as
`vicerpf convert <game>/levels.rpf/levels/americas/gameshapes/americascommon.rpf -o SHAPES` writes them
(americascommon/map_regions_<NN>_<kind>/all.zmt.xml). TEXT is a folder of the game's text tables as JSON, as
`vicerpf convert <game>/data.rpf/data/lang/american_final.rpf -o TEXT` (and american_story000.rpf) writes them.

Each region has a name hash and an outline. The hash is joaat("region_" + its name in lowercase, without spaces):
region_littlecuba is Little Cuba. A region whose name is a whole text label of the game gets that label as its name.
The rest have no name the files give, so they are listed by the region they lie in ("Little Cuba, area 3"). A place's
point is inside its outline (the centre when that is inside, else the middle of the widest span through it); the
menu finds the ground there. NOWORLD is a ViceHook.log from ViceMenu's "noworld" self-test, which visits every land
place in the game: the places it logs ("noworld: <hash> <name>": no ground and no water there) are left out. The header
is committed, so building ViceHook needs none of these.
"""
import glob
import itertools
import json
import os
import re
import sys
import xml.etree.ElementTree as ET

KINDS = {"10_states": "State", "20_counties": "County", "30_districts": "District", "40_city_town_rural": "City or town",
         "50_neighborhoods": "Neighbourhood", "90_subneighborhoods": "Sub-neighbourhood", "97_water": "Water"}


def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF
        h = (h + (h << 10)) & 0xFFFFFFFF
        h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF
    h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF


assert joaat("region_littlecuba") == 0x0FCAD4B5


def inside(pt, poly):
    x, y = pt
    c = False
    for (x1, y1), (x2, y2) in zip(poly, poly[1:] + poly[:1]):
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            c = not c
    return c


def spans_at(poly, y):
    xs = sorted((x2 - x1) * (y - y1) / (y2 - y1) + x1
                for (x1, y1), (x2, y2) in zip(poly, poly[1:] + poly[:1]) if (y1 > y) != (y2 > y))
    return [(xs[i], xs[i + 1]) for i in range(0, len(xs) - 1, 2)]


def point_in(poly, water=()):
    """A point inside POLY and, for a land region, outside every body of water: the centre when it is, else the
    middle of the widest span of lines across the region from its middle outwards."""
    cx = sum(p[0] for p in poly) / len(poly)
    cy = sum(p[1] for p in poly) / len(poly)
    ok = lambda pt: inside(pt, poly) and not any(inside(pt, w) for w in water)
    if ok((cx, cy)):
        return cx, cy
    lo, hi = min(p[1] for p in poly), max(p[1] for p in poly)
    for f in (0.5, 0.4, 0.6, 0.3, 0.7, 0.2, 0.8, 0.1, 0.9):
        y = lo + (hi - lo) * f
        for a, b in sorted(spans_at(poly, y), key=lambda s: s[0] - s[1]):
            for g in (0.5, 0.25, 0.75):
                pt = (a + (b - a) * g, y)
                if ok(pt):
                    return pt
    s = spans_at(poly, cy)
    return ((s[0][0] + s[0][1]) / 2, cy) if s else (poly[0][0], poly[0][1])


def nicer(a, b):
    """The better of two texts for one name: starts with a letter, then has capitals (Port VC over port vc)."""
    def score(s):
        return (s[:1].isalpha(), any(c.isupper() for c in s), -len(s))
    return score(a) > score(b)


def main(shapes, text, noworld=None):
    labels = {}  # joaat("region_" + words) -> the label's text
    for f in glob.glob(os.path.join(text, "**", "*.json"), recursive=True):
        for v in json.load(open(f, encoding="utf-8")).values():
            if not isinstance(v, str):
                continue
            words = [w.replace("'", "") for w in re.findall(r"[a-z0-9']+", v.lower())]
            if 0 < len(words) <= 5 and len(v) < 40:
                for seps in itertools.product(("", "_"), repeat=len(words) - 1):  # vicedale_county: both kinds
                    key = words[0] + "".join(s + w for s, w in zip(seps, words[1:]))
                    h = joaat("region_" + key)
                    if h not in labels or nicer(v.strip(), labels[h]):
                        labels[h] = v.strip()
    regions, skipped = [], []  # (kind index, hash, outline); regions with no outline
    for kind_i, (key, _) in enumerate(KINDS.items()):
        hits = glob.glob(os.path.join(shapes, "**", f"map_regions_{key}", "all.zmt.xml"), recursive=True)
        if not hits:
            sys.exit(f"map_regions_{key}/all.zmt.xml not found under {shapes}")
        for it in ET.parse(hits[0]).getroot().iter("Item"):
            if it.get("type") != "_0xB55501C9":
                continue
            outline = next((e for e in it.iter() if e.tag == "_0x6120CADE"), None)
            if outline is None or len(outline) < 3:  # a region with no outline of its own: nowhere to go
                skipped.append(it.findtext("_0xACEC22BE"))
                continue
            poly = [tuple(map(float, p.text.split(",")))[:2] for p in outline]
            regions.append((kind_i, int(it.findtext("_0xACEC22BE"), 16), poly))
    places = []
    water = [poly for kind_i, _, poly in regions if kind_i == 6]
    for kind_i, h, poly in regions:
        x, y = point_in(poly, water if kind_i != 6 else ())
        places.append({"kind": kind_i, "hash": h, "x": x, "y": y, "poly": poly, "name": labels.get(h)})
    # the region a place lies in: the smallest named region of a bigger kind (not water) holding its point
    for p in places:
        p["in"] = None
        for q in sorted(places, key=lambda q: -q["kind"]):
            if q["kind"] < p["kind"] and q["kind"] != 6 and q["name"] and inside((p["x"], p["y"]), q["poly"]):
                p["in"] = q["name"]
                break
    unnamed = {}
    for p in places:
        if not p["name"]:
            base = p["in"] or "Leonida"
            unnamed[base] = unnamed.get(base, 0) + 1
            p["name"] = f"{base}, {KINDS_SHORT[p['kind']]} {unnamed[base]}"
    if noworld:
        empty = {int(m.group(1), 16) for m in re.finditer(r"noworld: ([0-9A-F]{8}) ", open(noworld, encoding="utf-8", errors="replace").read())}
        assert empty, f"no noworld lines in {noworld}"
        before = len(places)
        places = [p for p in places if p["kind"] == 6 or p["hash"] not in empty]
        print(f"left out {before - len(places)} places with no ground and no water in the game")
    out = ["// Generated by tools/placelist.py: do not edit. The map's own regions (build 1.0.2.1 map shapes).",
           "#pragma once", "#include <cstdint>", "",
           "struct MapPlace { const char* name; const char* in; uint8_t kind; bool named; uint32_t hash; float x, y; };", "",
           "inline const char* const kPlaceKinds[] = {" + ", ".join(f'"{k}"' for k in KINDS.values()) + "};",
           "inline const MapPlace kPlaces[] = {"]
    for p in sorted(places, key=lambda p: (p["kind"], p["name"].lower())):
        assert '"' not in p["name"]
        named = p["hash"] in labels
        inn = f'"{p["in"]}"' if p["in"] else "nullptr"
        out.append(f'    {{"{p["name"]}", {inn}, {p["kind"]}, {"true" if named else "false"}, 0x{p["hash"]:08X}u, '
                   f'{p["x"]:.1f}f, {p["y"]:.1f}f}},')
    out.append("};")
    open("menu/placelist.h", "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
    named = sum(p["hash"] in labels for p in places)
    print(f"regions with no outline: {len(skipped)}")
    print(f"places {len(places)}, named in the game's text {named}, the rest by the region they lie in")


KINDS_SHORT = ["state", "county", "district", "town", "neighbourhood", "area", "water"]

if __name__ == "__main__":
    main(*sys.argv[1:4])
