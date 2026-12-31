#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
# What the sm00Z firmware's menus offer, as JSON: every setting of Settings and Tools > Roaming with its values, the
# codeplug's codes for them (key 0x8101) and the functions each kind of key takes. Read from the source as the compiler
# sees it with the scanner's switches, so it can't differ from the firmware. The editor's tools/check_radio_settings.mjs
# compares its pages with it. Arguments go to make: tools/picker.py args gives those of a set of features. Needs the C-SKY compiler on the PATH or in ~/toolchains/csky-elf
import json, os, re, shlex, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
env = dict(os.environ, PATH=os.path.expanduser('~/toolchains/csky-elf/bin') + ':' + os.environ['PATH'])


def die(text):
    sys.exit('menu-settings.py: ' + text)


def command(name):
    out = subprocess.run(['make', 'BOARD=dm32', 'VARIANT=scanner', *sys.argv[1:], '-n', '-B'], cwd=ROOT, env=env, capture_output=True, text=True).stdout
    line = next((l for l in out.splitlines() if name in l and ' -c' in l), None) or die('no compile line of ' + name)
    a = shlex.split(line)
    i = a.index('-o')
    del a[i:i + 2]
    return [x for x in a if x not in ('-c', '-MMD', '-MP', '-fcallgraph-info=su', '-g3')]


def text_of(path, args):
    r = subprocess.run([x.replace('core/ui/ui_menus.c', path) for x in args] + ['-E', '-P'], cwd=ROOT, env=env, capture_output=True, text=True)
    return r.stdout if r.returncode == 0 else die(r.stderr[:500])


args = command('core/ui/ui_menus.c')
menus = text_of('core/ui/ui_menus.c', args)
store = text_of('core/ui/ui_svc_storage.c', args)

# English of each key
english = {}
for base, _, files in os.walk(os.path.join(ROOT, 'core/ui')):
    for f in files:
        if f.endswith('.c'):
            for k, v in re.findall(r'\bTR[NX]?\(\s*([A-Z0-9_]+),\s*((?:TEXT_ALT_\w+\s*|"(?:[^"\\]|\\.)*"\s*)+)\)', open(os.path.join(base, f), encoding='utf-8').read()):
                english[k] = ''.join(re.findall(r'"((?:[^"\\]|\\.)*)"', v.split('TEXT_ALT_NEXT')[0]))	# (the whole name, not its shorter choices)

# Enums, from the preprocessed text: name -> value
enums = {}
for body in re.findall(r'\benum\s*(?:\w+\s*)?\{([^{}]*)\}', menus):
    n = 0
    for item in body.split(','):
        m = re.match(r'\s*(\w+)\s*(?:=\s*(.+?))?\s*$', item, re.S)
        if not m:
            continue
        if m.group(2):
            try:
                n = eval(re.sub(r'(?<=[0-9A-Fa-f])[uUlL]+\b', '', m.group(2)), {}, dict(enums))
            except Exception:
                continue
        enums.setdefault(m.group(1), n)
        n += 1


def value(x):
    return eval(re.sub(r'\b(0x[0-9A-Fa-f]+|\d+)[uU]\b', r'\1', x), {}, dict(enums))


def array(name):
    m = re.search(r'\b%s\[\w*\] = \{(.*?)\};' % re.escape(name), menus, re.S) or die('no array ' + name)
    return [x.strip() for x in re.findall(r'(?:"(?:[^"\\]|\\.)*"|[^,"])+', m.group(1)) if x.strip()]


def label(x):
    m = re.search(r'TR_([A-Z0-9_]+)', x)
    # (English alone: the text itself)
    return english.get(m.group(1), m.group(1)) if m else ''.join(re.findall(r'"((?:[^"\\]|\\.)*)"', x)) or x


def choices(values, names):
    v, n = [value(x) for x in array(values)], [label(x) for x in array(names)]
    return [[a, b] for a, b in zip(v, n)] if len(v) == len(n) else die('%s and %s differ' % (values, names))


settings = []
for group, body in re.findall(r'static const set_item_t s_(\w+)\[\] = \{(.*?)\n\};', menus, re.S):
    for m in re.finditer(r'\{\s*\((\(tr_id_t\)\w+|(?:"(?:[^"\\]|\\.)*"\s*)+)\),\s*(?:\(\(void \*\)0\)|(?:"[^"]*"\s*)+),\s*ST_(\w+),\s*([^,]+),[^{]*\{(.*?)\}\s*\}\s*(?:,|$)', body, re.S):
        key, kind, sid, rest = m.group(1), m.group(2), m.group(3).strip(), m.group(4)
        s = {'group': group, 'id': sid, 'label': label(key), 'type': kind.lower()}
        if kind == 'LIST':
            v, n = re.search(r'\.values = (\w+), \.names = (\w+)', rest).groups()
            s['options'] = choices(v, n)
        elif kind == 'NUMBER':
            s['range'] = [value(x) for x in re.sub(r'[{}]', '', rest).split(',')[:3]]
        elif kind == 'TOGGLE':
            s['options'] = [[1, 'On'], [0, 'Off']]
        settings.append(s)
for sid, v, n in re.findall(r'\{ (UI_SET_\w+), (rm_\w+), (rm_\w+), \d+ \}', menus):
    settings.append({'group': 'roaming', 'id': sid, 'label': sid, 'type': 'list', 'options': choices(v, n)})
if len(settings) < (15 if sys.argv[1:] else 40):
    die('only %d settings found: the menu tables changed shape' % len(settings))

codes = {}
for table, wide in (('cp_settings', False), ('cp_wide', True)):
    body = re.search(r'\b%s\[\] = \{(.*?)\n\};' % table, store, re.S) or die('no ' + table)
    for c, i in re.findall(r'\{ (\d+), (\w+) \}', body.group(1)):
        codes[c] = {'id': {'0xFFu': 'APRS_REGION', '0xFEu': 'APRS_MUTE', '0xFDu': 'APRS_FREQ'}.get(i, i), 'wide': wide}

# The keys' functions: asked of keyassign.c itself
with tempfile.TemporaryDirectory() as d:
    src, exe = os.path.join(d, 'k.c'), os.path.join(d, 'k')
    open(src, 'w').write('#include <stdio.h>\n#include "input/keyassign.h"\nint main(void) { for (int f = 0; f < KEYFN_COUNT; f++)'
                         ' printf("%d %d %d %d %d\\n", f, keyassign_allowed(f, 0), keyassign_allowed(f, 1), keyassign_home_allowed(f, 0),'
                         ' keyassign_home_allowed(f, 1)); }\n')
    defs = [x for x in args if x.startswith('-DCONFIG_')]
    r = subprocess.run(['cc', *defs, '-Icore', '-Ihal', '-Icore/input', '-o', exe, src, 'core/input/keyassign.c'], cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        die(r.stderr[:800])
    allowed = {int(l.split()[0]): [x == '1' for x in l.split()[1:]] for l in subprocess.run([exe], capture_output=True, text=True).stdout.splitlines()}
press, hold = dict(choices('v_keyfn_press', 'n_keyfn_press')), dict(choices('v_keyfn_hold', 'n_keyfn_hold'))
keys = [{'fn': f, 'label': press.get(f) or hold.get(f), 'press': a[0] and f in press, 'hold': a[1] and f in hold,
         'homePress': a[2] and f in press, 'homeHold': a[3] and f in hold} for f, a in allowed.items() if f in press or f in hold]
langs = ['en'] + [l.lower() for l in re.findall(r'-DCONFIG_LANG_([A-Z]{2})=1', ' '.join(args))]
json.dump({'settings': settings, 'codes': codes, 'keys': keys, 'languages': langs}, sys.stdout, indent=1, ensure_ascii=False)
