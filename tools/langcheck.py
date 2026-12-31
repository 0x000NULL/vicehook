"""Checks that every language file in lang/ has an entry for every English text ViceMenu translates, no stale ones, the
same format specifiers in the same order, and its header lines.

  python tools/langcheck.py            exit 1 and list what is missing, stale or wrong, file by file (runs selftest first)
  python tools/langcheck.py --missing  print only the missing texts, file: text, one per line
  python tools/langcheck.py --list     print every English text, one per line (to translate)
  python tools/langcheck.py selftest   check that the check itself takes and refuses the right lines

The texts are the string literals menu/menu.cpp (and the page files it includes, menu/pages/*.cpp) passes to tr, trf, notify, notifyf and the item builders (action,
toggle, choice, link, info, buildKeyPage), the option-name arrays it passes to names(), the Looks slot titles, and
the accent and layout names in menu/theme.h, and the page titles and item labels of the Lua mods built into ViceMenu
(menu/mods/*/main.lua).

The titles of the spawn list (menu/spawnlist.h) and of the clip groups (menu/cliplist.h) are translated too, but a file
may leave them out: the menu shows the English title then. The check counts those, --missing lists them.
"""
import glob
import os
import re
import sys

src = open('menu/menu.cpp', encoding='utf-8').read()
for f in sorted(glob.glob('menu/pages/*.cpp')):  # the page files menu.cpp includes
    src += open(f, encoding='utf-8').read()
want = set()
lit = r'"((?:[^"\\]|\\.)*)"'
for fn in ('tr', 'trf', 'notify', 'notifyf', 'action', 'toggle', 'choice', 'link', 'info', 'stepper'):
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
perf = re.search(r'kPerf\[\] = \{(.*?)\};', open('menu/perflist.h', encoding='utf-8').read()).group(1)
want |= set(re.findall(r'\{%s, 0x' % lit, perf))
wl = open('menu/weaponlist.h', encoding='utf-8').read()
want |= set(re.findall(r'\{%s, kW\d+' % lit, re.search(r'kWeapons\[\] = \{(.*?)\};', wl).group(1)))
for m in re.finditer(r'kLoadoutPresets\[\] = \{(.*?)\};', src, re.S):  # Weapons > Loadouts' preset names
    want |= set(re.findall(r'\{%s, \{' % lit, m.group(1)))
want |= set(re.findall(r'\{%s, lh::' % lit, re.search(r'g_addonPages\[\] = \{(.*?)\n\};', src, re.S).group(1)))
sl = open('menu/scenariolist.h', encoding='utf-8').read()  # Animations' category titles
want |= set(re.findall(r'\{%s, kScen_' % lit, sl))
# The Lua mods built into ViceMenu (menu/mods/): their page titles and item labels go through tr too
for f in sorted(glob.glob('menu/mods/*/main.lua')):
    lua = open(f, encoding='utf-8').read()
    want |= set(re.findall(r'(?:vh\.page|:action|:toggle|:choice)\(%s' % lit, lua))
st = open('menu/settings.h', encoding='utf-8').read()  # the Keys page's names of the menu keys
want |= set(re.findall(lit, re.search(r'kKeyTitle\[K_COUNT\] = \{(.*?)\};', st, re.S).group(1)))
want |= set(re.findall(lit, re.search(r'kWhen\[3\] = \{(.*?)\};', st, re.S).group(1)))
theme = open('menu/theme.h', encoding='utf-8').read()  # Misc's accent presets and layouts, by name
want |= set(re.findall(r'\{%s, 0x' % lit, re.search(r'kPresets\[\] = \{(.*?)\};', theme, re.S).group(1)))
want |= set(re.findall(r'\{%s, \d' % lit, re.search(r'kLayouts\[\] = \{(.*?)\};', theme, re.S).group(1)))
helpH = open('menu/help.h', encoding='utf-8').read()  # the help line's texts, by row (the rows' names are elsewhere)
want |= {h for _, h in re.findall(r'\{%s,\s*%s\}' % (lit, lit), re.search(r'kHelp\[\] = \{(.*?)\n\};', helpH, re.S).group(1))}
# Titles a file may leave out: the spawn list's shelves and groups, and the clip groups
spawn = open('menu/spawnlist.h', encoding='utf-8').read()
clips = open('menu/cliplist.h', encoding='utf-8').read()
titles = set(re.findall(r'\{%s, kM\d+, \d+\}' % lit, spawn)) | set(re.findall(r'\{%s, kG\d+, \d+\}' % lit, spawn))
titles |= set(re.findall(r'\{%s, ' % lit, re.search(r'kClipGroups\[\] = \{(.*?)\n\};', clips, re.S).group(1)))


def plain(texts):  # as the files have them: C's \" is a quote and its \\ is one backslash
    return {re.sub(r'\\(["\\])', r'\1', w) for w in texts if re.search('[A-Za-z]', w)}


want = plain(want)
titles = plain(titles) - want

if '--list' in sys.argv:  # every English text, one a line, for translating
    print('\n'.join(sorted(want | titles)))
    sys.exit(0)

# Each language is a file in lang/: "# key: value" header lines (language, code, machine-made), then the English text,
# a tab and the translation on each line.
spec = r'%[-+ 0#]*\d*(?:\.\d+)?(?:ll|l|z|h)?[diouxXfFeEgGsc%]'


def check(path, text):
    """What is wrong in a language file, one line each, then the texts it doesn't have: (wrong, missing, titles)."""
    head, pairs, junk = {}, [], 0
    for line in text.split('\n'):
        if line.startswith('#'):
            if ':' in line:
                k, v = line[1:].split(':', 1)
                head[k.strip()] = v.strip()
        elif line.strip():
            if line.count('\t') != 1:
                junk += 1
                continue
            pairs.append(tuple(line.split('\t')))
    have = {e for e, _ in pairs}
    missing = sorted(want - have)
    wrong = ['missing: ' + w for w in missing]
    wrong += ['stale: ' + w for w in sorted(have - want - titles)]
    wrong += ['format specifiers differ: ' + e for e, z in pairs if re.findall(spec, e) != re.findall(spec, z)]
    wrong += ['empty: ' + e for e, z in pairs if not z.strip()]
    wrong += ['no "# %s:" line' % k for k in ('language', 'code', 'machine-made') if k not in head]
    if os.path.basename(path)[:-4] != head.get('code'):
        wrong.append('its "# code:" is %s, not its file name' % head.get('code'))
    if junk:
        wrong.append('%d lines without exactly one tab' % junk)
    return wrong, missing, sorted(titles - have)


def selftest():
    head = '# language: Test\n# code: xx\n# machine-made: no\n'
    full = head + ''.join('%s\t%s\n' % (w, w) for w in sorted(want))

    def wrong(text):
        return check('lang/xx.txt', text)[0]

    groups = {'Club', 'Dances', 'Faces', 'Gestures', 'Scenario loops'}
    assert {'Ambulance', 'Gangs', 'Fastfood', 'Commercial'} | groups <= want | titles, 'the spawn list or clip titles are not found'
    title = min(titles)
    for group in sorted(groups | {title}):  # none, one or all of the titles is fine, and what is left out is counted
        with_it = full if group in want else full + '%s\tXX\n' % group
        assert wrong(with_it) == [], wrong(with_it)
        assert group not in check('lang/xx.txt', with_it)[2]
    assert check('lang/xx.txt', full) == ([], [], sorted(titles))
    assert check('lang/xx.txt', full + ''.join('%s\tXX\n' % t for t in titles)) == ([], [], [])
    fmt = next(w for w in sorted(want) if re.findall(spec, w))
    for text, says in ((full + 'No such text\tXX\n', 'stale: No such text'), (full + title + 'x\tXX\n', 'stale: ' + title + 'x'),
                       (full + title + '\t%s\n', 'format specifiers differ: ' + title), (full + title + '\t \n', 'empty: ' + title),
                       (full.replace('%s\t%s\n' % (fmt, fmt), fmt + '\tXX\n'), 'format specifiers differ: ' + fmt),
                       (full.replace('\nPlayer\tPlayer\n', '\n'), 'missing: Player'), (full + title + '\n', '1 lines without exactly one tab'),
                       (full.replace('# code: xx', '# code: yy'), 'its "# code:" is yy, not its file name'),
                       (full.replace('# machine-made: no\n', ''), 'no "# machine-made:" line')):
        assert wrong(text) == [says], (says, wrong(text))
    print('langcheck selftest: ok')


if '--missing' not in sys.argv:
    selftest()
if 'selftest' in sys.argv:
    sys.exit(0)
failed = False
files = sorted(glob.glob('lang/*.txt'))
if not files:
    print('no language files in lang/')
    sys.exit(1)
for path in files:
    wrong, missing, left = check(path, open(path, encoding='utf-8').read())
    if '--missing' in sys.argv:
        for w in missing + left:
            print('%s: %s' % (path, w))
        continue
    for w in wrong:
        print('%s: %s' % (path, w))
    failed |= bool(wrong)
    print('%s: %d texts, %d wrong, %d of %d spawn list and clip titles not translated yet' % (path, len(want), len(wrong), len(left), len(titles)))
sys.exit(1 if failed else 0)
