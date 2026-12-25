#!/usr/bin/env python3
"""vehicles.txt -> vehicles.h. The game names a model by the low 64 bits of MurmurHash3 x64_128 (seed 0) of its
lower-case name, so a new line in vehicles.txt only needs the model's name. layout.py reads the categories from here."""
import os, sys

M = (1 << 64) - 1
SIZES = ('', 'big', 'trailer')
HERE = os.path.dirname(os.path.abspath(__file__))


def model_hash(name):
    d = name.lower().encode()
    rotl = lambda x, r: ((x << r) | (x >> (64 - r))) & M
    c1, c2 = 0x87c37b91114253d5, 0x4cf5ad432745937f
    h1 = h2 = 0
    mix1 = lambda k: rotl(k * c1 & M, 31) * c2 & M
    mix2 = lambda k: rotl(k * c2 & M, 33) * c1 & M
    whole = len(d) // 16 * 16
    for i in range(0, whole, 16):
        h1 = ((rotl(h1 ^ mix1(int.from_bytes(d[i:i + 8], 'little')), 27) + h2) * 5 + 0x52dce729) & M
        h2 = ((rotl(h2 ^ mix2(int.from_bytes(d[i + 8:i + 16], 'little')), 31) + h1) * 5 + 0x38495ab5) & M
    h1 ^= mix1(int.from_bytes(d[whole:whole + 8], 'little')) ^ len(d)
    h2 ^= mix2(int.from_bytes(d[whole + 8:], 'little')) ^ len(d)
    def fmix(k):
        k = (k ^ k >> 33) * 0xff51afd7ed558ccd & M
        k = (k ^ k >> 33) * 0xc4ceb9fe1a85ec53 & M
        return k ^ k >> 33
    h1 = (h1 + h2) & M; h2 = (h2 + h1) & M
    return (fmix(h1) + fmix(h2)) & M


def load(path=os.path.join(HERE, 'vehicles.txt')):
    """[(category, [(model, name, big)])]"""
    cats, seen = [], set()
    for n, line in enumerate(open(path, encoding='utf-8'), 1):
        line = line.strip()
        if not line or line[0] == '#': continue
        if line[0] == '[': cats.append((line.strip('[]'), [])); continue
        f = [x.strip() for x in line.split('|')] + ['', '']
        if not cats or not f[0] or not f[1] or f[2] not in SIZES: sys.exit('vehicles.txt:%d: model | name | size' % n)
        if f[0] in seen: sys.exit('vehicles.txt:%d: %s is in here twice' % (n, f[0]))
        seen.add(f[0]); cats[-1][1].append((f[0], f[1], SIZES.index(f[2])))
    return cats


def main(out):
    cats = load(); first = 0; heads = []; rows = []
    for name, vs in cats:
        heads.append('    {"%s", %d, %d},' % (name, first, len(vs))); first += len(vs)
        rows += ['    {"%s", "%s", 0x%016XULL, %d},' % (m, n, model_hash(m), b) for m, n, b in vs]
    text = ('// Generated from vehicles.txt by vehicles.py. Do not edit.\n#pragma once\n#include <stdint.h>\n'
            'struct vehicle { const char *model, *name; uint64_t hash; int big; };   // big: 1 needs room, 2 a trailer (no driver)\n'
            'struct category { const char *name; int first, count; };\n'
            'static const struct category CATS[] = {\n%s\n};\n#define NCATS %d\n'
            'static const struct vehicle VEHICLES[] = {\n%s\n};\n#define NVEHICLES %d\n'
            % ('\n'.join(heads), len(cats), '\n'.join(rows), first))
    open(out, 'w').write(text)
    print('%s: %d vehicles in %d categories' % (os.path.basename(out), first, len(cats)))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'vehicles.h'))
