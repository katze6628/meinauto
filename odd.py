#!/usr/bin/env python3
"""odd.txt -> odd.h: every vehicle's model hash and, for a one-off version, its complete parts list. Stops at the first
line it can't back up with tools/vehicles.txt or tools/hidden.h (both from the game's own data, see README)."""
import os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import vehicles
FAR = {'': 0, 'far': 1, 'seatless': 2}


def load():
    models = {m for _, vs in vehicles.load(os.path.join(HERE, 'tools/vehicles.txt')) for m, _, _ in vs}
    src = open(os.path.join(HERE, 'tools/hidden.h'), encoding='utf-8').read()
    words = [int(x, 16) for x in re.findall(r'0x([0-9a-f]{8})', src.split('HIDDEN_PARTS[] = {')[1])]
    one_off = {n: (m, words[int(f):int(f) + int(c)], int(c)) for n, f, c, m in re.findall(r'\{"([^"]*)", \d+, 0x[0-9a-f]+, (\d+), (\d+)\},  // (\w+)', src)}
    groups, seen = [], set()
    for n, line in enumerate(open(os.path.join(HERE, 'odd.txt'), encoding='utf-8'), 1):
        bad = lambda why: sys.exit('odd.txt:%d: %s' % (n, why))
        line = line.strip()
        if not line or line[0] == '#': continue
        if line[0] == '[': groups.append((line.strip('[]'), [])); continue
        f = [x.strip() for x in line.split('|')] + ['', '']
        name, what, model, far = f[:4]
        if not groups or not what or far not in FAR: bad('name | what it is | model | far')
        if len(what) > 40 or len(name) > 28 or '"' in line: bad('too long, or a quote')
        if name in seen: bad('twice')
        seen.add(name); parts = []
        if model and model[0] != '=':
            if model not in models: bad('no model ' + model)
        else:
            key = model[1:] or name
            if key not in one_off: bad('no one-off version ' + key)
            model, parts, count = one_off[key]
            if len(parts) != count or not 20 <= count <= 256: bad('parts list')
        groups[-1][1].append((name, what, model, FAR[far], parts))
    return groups


def main():
    groups = load(); parts, rows, heads = [], [], []
    for name, items in groups:
        heads.append('    {"%s", %d, %d},' % (name, len(rows), len(items)))
        for n, what, model, far, p in items:
            rows.append('    {"%s", "%s", "%s", 0x%016XULL, %d, %d, %d},' % (n, what, model, vehicles.model_hash(model), far, len(parts), len(p))); parts += p
    out = ['// Generated from odd.txt by odd.py. Do not edit. The parts lists are from Save Garage by NotHGM (GPL-3.0, see README).', '#pragma once', '#include <stdint.h>',
           'struct odd { const char *name, *what, *model; uint64_t hash; int big, first, parts; };    // big: 1 further away, 2 also without a driver',
           'struct odd_group { const char *name; int first, count; };', 'static const struct odd_group GROUPS[] = {', *heads, '};', '#define NGROUPS_ODD %d' % len(heads),
           'static const struct odd ODD[] = {', *rows, '};', '#define NODD %d' % len(rows), 'static const uint32_t ODD_PARTS[] = {',
           *('    ' + ''.join('0x%08x,' % x for x in parts[i:i + 12]) for i in range(0, len(parts), 12)), '};']
    open(os.path.join(HERE, 'odd.h'), 'w').write('\n'.join(out) + '\n')
    print('odd.h: %d vehicles in %d groups, %d of them one-off versions' % (len(rows), len(heads), sum(bool(i[4]) for g in groups for i in g[1])))


if __name__ == '__main__': main()
