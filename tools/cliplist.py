#!/usr/bin/env python3
"""Lists the animation clips in the game's clip dictionaries, for Animations > Clips.

    python tools/cliplist.py scan FOLDER OUT.tsv
    python tools/cliplist.py selftest

FOLDER holds the clip dictionaries (*.zcd) as `vicerpf extract -r -p "*.zcd" <game>/anim.rpf -o FOLDER` writes them;
a dictionary's name is its file's name. Each clip in it is named in the file as "pack:/<clip>.clip". OUT.tsv gets one
line per clip: dictionary, clip. Level-of-detail copies (@lod) and animal dictionaries (@creatures@) are left out: the
clips are for people. 1.0.2.1: 263,241 clips in 46,481 dictionaries.
"""
import os
import re
import sys

PACK = re.compile(rb'pack:/([^\x00/]{1,80})\.clip\x00')


def clips_in(data):
    """The clip names of one dictionary's bytes, sorted, each once."""
    return sorted({m.group(1).decode('utf-8', 'replace') for m in PACK.finditer(data)})


def wanted(dict_name):
    return not dict_name.endswith('@lod') and '@creatures@' not in dict_name


def scan(folder, out_path):
    rows = dicts = 0
    with open(out_path, 'w', encoding='utf-8', newline='\n') as out:
        for root, _, files in os.walk(folder):
            for f in sorted(files):
                if not f.endswith('.zcd') or not wanted(f[:-4]):
                    continue
                with open(os.path.join(root, f), 'rb') as fh:
                    names = clips_in(fh.read())
                dicts += bool(names)
                for n in names:
                    out.write(f'{f[:-4]}\t{n}\n')
                    rows += 1
    print(f'{rows} clips in {dicts} dictionaries')


def selftest():
    # a made-up dictionary: two clips, one named twice, and a path that isn't a clip
    blob = b'\0' * 8 + b'pack:/idle_a.clip\0' + b'xx' + b'pack:/base.clip\0' + b'pack:/base.clip\0' + b'pack:/x.anim\0'
    assert clips_in(blob) == ['base', 'idle_a'], clips_in(blob)
    assert wanted('ambient@scenarios@kneel@inspect@ground@male_a@average@base')
    assert not wanted('ambient@scenarios@kneel@inspect@ground@male_a@average@base@lod')
    assert not wanted('gameplay@creatures@land@reptile@alligator@melee@attack@land')
    print('cliplist selftest PASS')


if __name__ == '__main__':
    if sys.argv[1:2] == ['selftest']:
        selftest()
    elif sys.argv[1:2] == ['scan'] and len(sys.argv) == 4:
        scan(sys.argv[2], sys.argv[3])
    else:
        sys.exit(__doc__)
