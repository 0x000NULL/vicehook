#!/usr/bin/env python3
"""Makes src/platetexts.inc: the car parts that bring a plate text of their own. vehiclePlateSet takes them off.

    python tools/gen_platetexts.py CONVERTED > src/platetexts.inc

CONVERTED is the folder `vicerpf convert -r` wrote for packs.rpf/packs/base/data/vehicles/vehicle_metadata.rpf. A part is
an item of type _0x0CAEF606, and its slot says what it is: a622a940 a fixed text, 0de015ea a fleet number. The text is a
component of type _0x7E0936DE; a part of these slots without one (the empty fleet number) is left out.
"""
import os
import sys
import xml.etree.ElementTree as ET

SLOTS = {0xA622A940: "fixed texts", 0x0DE015EA: "fleet numbers"}


def main(converted):
    found = {s: set() for s in SLOTS}
    components, texts = {}, set()
    for root, _, files in os.walk(converted):
        for f in files:
            if not f.endswith(".zmt.xml"):
                continue
            for it in ET.parse(os.path.join(root, f)).getroot().iter("Item"):
                name = (it.findtext("name") or "").strip()
                if it.get("type") == "_0x7E0936DE" and name.startswith("0x"):
                    texts.add(int(name, 16))
                if it.get("type") != "_0x0CAEF606":
                    continue
                slot = (it.findtext("slot") or "").strip()
                if slot.startswith("0x") and name.startswith("0x") and int(slot, 16) in found:
                    found[int(slot, 16)].add(int(name, 16))
                    components.setdefault(int(name, 16), set()).update(int(c.text, 16) for c in it.findall("_0x61E1E572/Item") if c.text)
    found = {s: {n for n in found[s] if components[n] & texts} for s in found}
    if not all(found.values()):
        sys.exit("no parts of slot " + ", ".join("%08X" % s for s in found if not found[s]) + " under " + converted)
    ids = sorted(set().union(*found.values()))
    print("// The game's car parts that bring a plate text of their own, sorted: %s." %
          " and ".join("%d %s (slot %08X)" % (len(found[s]), SLOTS[s], s) for s in SLOTS))
    print("// Made by tools/gen_platetexts.py from the game's own files, build 1.0.2.1. Made again for a new build.")
    print("constexpr uint32_t kPlateTexts[] = {")
    for i in range(0, len(ids), 9):
        print("  " + " ".join("0x%08Xu," % n for n in ids[i:i + 9]))
    print("};")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
