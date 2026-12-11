"""Checks that every menu/lang_*.h has an entry for every English text ViceMenu translates, and no stale ones.

  python tools/langcheck.py                 exit 1 and list what is missing or stale, for each language
  python tools/langcheck.py --missing zh    print only the texts lang_zh.h lacks, one per line (to translate)

The texts are the string literals menu/menu.cpp passes to tr, trf, notify, notifyf and the item builders (action,
toggle, choice, link, info, buildKeyPage), the option-name arrays it passes to names(), and the Looks slot titles.
"""
import glob
import os
import re
import sys

src = open('menu/menu.cpp', encoding='utf-8').read()
want = set()
lit = r'"((?:[^"\\]|\\.)*)"'
for fn in ('tr', 'trf', 'notify', 'notifyf', 'action', 'toggle', 'choice', 'link', 'info'):
    want |= set(re.findall(r'\b%s\(%s' % (fn, lit), src))
for m in re.finditer(r'buildKeyPage\(\w+, %s, \w+, %s\)' % (lit, lit), src):
    want |= {m.group(1), m.group(2)}
for m in re.finditer(r'\b(?:notifyf|info)\(\w+ \? %s : %s' % (lit, lit), src):
    want |= {m.group(1), m.group(2)}
for arr in re.findall(r'names\((\w+),', src):
    body = re.search(r'%s\[\] = \{(.*?)\};' % arr, src, re.S).group(1)
    want |= set(re.findall(lit, body))
looks = re.search(r'kLooks\[\] = \{(.*?)\};', open('menu/spawnlist.h', encoding='utf-8').read()).group(1)
want |= set(re.findall(r'\{%s, 0x' % lit, looks))
wl = open('menu/weaponlist.h', encoding='utf-8').read()
want |= set(re.findall(r'\{%s, kW\d+' % lit, re.search(r'kWeapons\[\] = \{(.*?)\};', wl).group(1)))
want = {w.replace('\\"', '"') for w in want if re.search('[A-Za-z]', w)}

spec = r'%[-+ 0#]*\d*(?:\.\d+)?(?:ll|l|z|h)?[diouxXfFeEgGsc%]'


def check(path):
    """The missing, stale and format-mismatched English texts of one lang_*.h."""
    table = open(path, encoding='utf-8').read()
    pairs = [(e.replace('\\"', '"'), t) for e, t in re.findall(r'\{%s,\s*%s\}' % (lit, lit), table)]
    have = {e for e, _ in pairs}
    bad_spec = [e for e, t in pairs if re.findall(spec, e) != re.findall(spec, t)]
    return sorted(want - have), sorted(have - want), bad_spec


tables = sorted(glob.glob('menu/lang_*.h'))
code = lambda path: os.path.basename(path)[len('lang_'):-len('.h')]

if '--missing' in sys.argv:
    at = sys.argv.index('--missing')
    which = sys.argv[at + 1] if at + 1 < len(sys.argv) else None
    for path in tables:
        if which in (None, code(path)):
            print('\n'.join(check(path)[0]))
    sys.exit(0)

failed = False
for path in tables:
    missing, stale, bad_spec = check(path)
    for w in missing:
        print('%s missing: %s' % (code(path), w))
    for w in stale:
        print('%s stale: %s' % (code(path), w))
    for w in bad_spec:
        print('%s format specifiers differ: %s' % (code(path), w))
    print('%s: %d texts, %d missing, %d stale' % (code(path), len(want), len(missing), len(stale)))
    failed |= bool(missing or stale or bad_spec)
sys.exit(1 if failed or not tables else 0)
