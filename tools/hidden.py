"""Makes hidden.h:  python3 -I tools/hidden.py <save-garage>/engine hidden.h
Save Garage's tables are read as text (ast.literal_eval): nothing of it is run."""
import ast, os, re, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import vehicles
E = os.path.join(sys.argv[1], '')
def tables(path):
    out = {}
    for n in ast.parse(open(path, encoding='utf-8').read()).body:
        if isinstance(n, ast.Assign) and isinstance(n.targets[0], ast.Name):
            try: out[n.targets[0].id] = ast.literal_eval(n.value)
            except (ValueError, TypeError): pass
    return out
def joaat(s):
    h = 0
    for b in s.lower().encode(): h = (h + b) & 0xffffffff; h = (h + (h << 10)) & 0xffffffff; h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff; h ^= h >> 11; return (h + (h << 15)) & 0xffffffff
g = tables(E + 'garagevariants.py'); st = tables(E + 'standoutdata.py')['RECIPES']
TRACKERS = {0xbcd8a25f, 0x3a402c7e, 0x499debec, 0x6cfddd3e, 0x41c9fac3}
cats = vehicles.load(); idx = {}; cat = {}; n = 0
for c, (name, vs) in enumerate(cats):
    for m, _, _ in vs: idx[m] = n; cat[m] = c; n += 1
J2 = {joaat(m): m for m in idx}
pol = tables(E + 'garagepolicevariants.py')['VARIANTS']
items = []
for k, r in {**g['STANDOUTS'], **st, **g['CALLED']}.items(): items.append((cat[J2[k[0]]], r['name'], J2[k[0]], k[1], r['parts'], 0))
for d in (g['MISSION'], g['LOOKS']):
    for k, r in d.items(): items.append((100, r['name'], J2[k[0]], k[1], r['parts'], 0))
for v in pol: items.append((101, v['label'], v['model_name'], v['key'], v['parts'], 0))
seen = {}; out = []
for c, name, m, key, parts, _ in items:
    name = name.replace('\u2019', "'")
    name = re.sub(r' \((mission version)?[^()]*config(uration)? (\d+)\)', r' \3', name); name = re.sub(r' \(mission version( [0-9a-f]{8})?\)', '', name)
    seen[(c, name)] = seen.get((c, name), 0) + 1
    if seen[(c, name)] > 1: name += ' (%d)' % seen[(c, name)]
    parts = [p for p in dict.fromkeys(parts) if p not in TRACKERS]
    assert len(parts) <= 256 and len(name.encode()) < 44 and '"' not in name, name
    out.append((c, name, m, key, parts))
out.sort(key=lambda x: (x[0], x[1].lower().lstrip("'")))
groups = []; first = 0
for c in dict.fromkeys(x[0] for x in out):
    k = sum(x[0] == c for x in out); groups.append(({100: 'Mission versions', 101: 'Police and emergency'}.get(c) or cats[c][0], first, k)); first += k
tok = []; rows = []
for c, name, m, key, parts in out: rows.append('    {"%s", %d, 0x%08x, %d, %d},  // %s' % (name, idx[m], key, len(tok), len(parts), m)); tok += parts
L = ['// Vehicles the game has but does not let drive around: its Standouts (one-off versions of a model), mission versions and',
     '// police cars, each a base model and the parts on it. Trackers are left out.',
     '// From Save Garage by NotHGM (https://github.com/NotHGM/save-garage), GPL-3.0 with the terms in its NOTICE, which names',
     '// the people who collected them: DKSus17, someasshole, XenoKing and others. Changed: only names, models and part lists,',
     '// written as C. `vehicle` is an index into vehicles.h: make this file again after a change to vehicles.txt.', '#pragma once', '#include <stdint.h>',
     'struct hidden { const char *name; int vehicle; uint32_t key; int first, count; };', 'struct hidden_group { const char *name; int first, count; };',
     'static const struct hidden_group HIDDEN_GROUPS[] = {'] + ['    {"%s", %d, %d},' % x for x in groups] + ['};', '#define NHIDDEN_GROUPS %d' % len(groups), 'static const struct hidden HIDDEN[] = {'] + rows + ['};', '#define NHIDDEN %d' % len(out),
     'static const uint32_t HIDDEN_PARTS[] = {'] + ['    ' + ''.join('0x%08x,' % x for x in tok[i:i + 12]) for i in range(0, len(tok), 12)] + ['};', '#define HIDDEN_FOR %d   // vehicles.h had this many' % n]
open(sys.argv[2], 'w').write('\n'.join(L) + '\n'); print(len(out), 'hidden,', len(tok), 'parts'); print(groups); print([x[1] for x in out if x[0] >= 100])
