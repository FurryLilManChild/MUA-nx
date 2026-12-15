#!/usr/bin/env python3
"""mua-nx gold (2026-12-08): the Direct3D reachability sweep (tools/mua_d3d_sweep.py's rule) on Gold's code, and the
same sweep on the base's code with the same method, so the functions Gold reaches that the base never did stand out.

For each tree: the call graph from the generated code (`bl` and tail `b` to a function start), the hooked set (active
BANJO_RENUT_HOOK* / REX_HOOK* lines in app/src, read for Gold; for the base, the `// gold: base X` notes of those lines
plus the base's unhooked state hooks are not counted), the Direct3D ranges (the base's from mua_d3d_sweep.py, Gold's
the span of their paired functions). Prints every D3D function called from outside the ranges that is not hooked, and
whether its unhooked subtree reaches KickOff / BeginRingBig / the draw-internal (ring writes Renut never sees).

  python -I tools/gold_d3d_sweep.py <base generated> <gold generated> <func_map.json> > out/gmap2/d3d_sweep.txt
"""
import collections
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BASE_RANGES = [(0x8246B000, 0x8248C000), (0x82659000, 0x8265B4E0)]
BASE_RING = {'82472E98': 'KickOff', '82473098': 'BeginRingBig', '82472A68': 'draw-internal'}
FUNC = re.compile(r'^DEFINE_REX_FUNC\(sub_([0-9A-F]{8})\)')
BR = re.compile(r'^\t// (?:bl|b) 0x([0-9a-f]{8})$')
ACTIVE = re.compile(r'^\s*(?:BANJO_RENUT_(?:HOOK|HOOK_SHARED|HOOK_RAW|HOOK_RAW_SHARED)|REX_HOOK_RAW|REX_HOOK)'
                    r'\(sub_([0-9A-F]{8})')
NOTE = re.compile(r"// gold: base sub_([0-9A-F]{8})")


def graph(d):
    starts, edges = set(), collections.defaultdict(set)
    for p in sorted(glob.glob(os.path.join(d, '*.cpp'))):
        cur = None
        for line in open(p, encoding='utf-8', errors='replace'):
            m = FUNC.match(line)
            if m:
                cur = m[1]
                starts.add(cur)
                continue
            m = BR.match(line.rstrip('\r\n'))
            if m and cur:
                edges[cur].add(m[1].upper())
    callees = {k: {c for c in v if c in starts and c != k} for k, v in edges.items()}
    callers = collections.defaultdict(set)
    for k, v in callees.items():
        for c in v:
            callers[c].add(k)
    return callees, callers


def built_sources():
    """app/src files that are compiled: everything under renut_engine/gpu (globbed) plus the CMakeLists source names."""
    cm = open(os.path.join(ROOT, 'app', 'CMakeLists.txt'), encoding='utf-8').read()
    named = set(re.findall(r'src/[\w/]+\.cpp', cm))
    out = []
    for root, _, fs in os.walk(os.path.join(ROOT, 'app', 'src')):
        for f in fs:
            if not f.endswith('.cpp'):
                continue
            rel = os.path.relpath(os.path.join(root, f), os.path.join(ROOT, 'app')).replace(os.sep, '/')
            if rel.startswith('src/renut_engine/gpu/') or rel in named:
                out.append(os.path.join(ROOT, 'app', rel))
    return out


def hooked_sets():
    gold, base = set(), set()
    for p in built_sources():
        skip = 0
        for line in open(p, encoding='utf-8', errors='replace'):
            s = line.strip()
            if s.startswith('#if 0') or s.startswith('#if KATAMARI_BANJO_ADDRESS_HOOKS'):
                skip += 1
            elif skip and s.startswith('#if'):
                skip += 1
            elif skip and s.startswith('#endif'):
                skip -= 1
            if skip:
                continue
            m = ACTIVE.match(line)
            if m:
                gold.add(m[1])
                n = NOTE.search(line)
                base.add(n[1] if n else None)
    base.discard(None)
    return gold, base


def sweep(name, callees, callers, ranges, hooked, ring):
    inr = lambda a: any(lo <= int(a, 16) < hi for lo, hi in ranges)
    nodes = set(callees) | set(callers)
    entries = sorted(a for a in nodes if inr(a) and a not in hooked and any(not inr(c) for c in callers[a]))
    rows, n_ring = {}, 0
    for e in entries:
        seen, stack, hits = {e}, [e], set()
        while stack:
            f = stack.pop()
            for c in callees.get(f, ()):
                if c in ring:
                    hits.add(ring[c])
                if c in seen or c in hooked or not inr(c):
                    continue
                seen.add(c)
                stack.append(c)
        if e in ring:
            hits.add(ring[e] + ' (itself)')
        out = sorted(c for c in callers[e] if not inr(c))
        n_ring += bool(hits)
        rows[e] = (bool(hits), len(seen), out, sorted(hits))
    print(f'# {name}: {len(entries)} unhooked D3D functions called from outside, {n_ring} reach ring writes; '
          f'hooked set {len(hooked)}')
    return rows


def main():
    bdir, gdir, mpath = sys.argv[1:4]
    fm = json.load(open(mpath))
    fm = fm.get('functions', fm)
    to_gold = {k: v[0] for k, v in fm.items()}
    to_base = {v[0]: k for k, v in fm.items()}
    gold_in = [int(to_gold[b], 16) for b in to_gold
               if any(lo <= int(b, 16) < hi for lo, hi in BASE_RANGES)]
    # Gold's ranges: the span of the paired functions of each base range (checked by hand against the listing).
    granges = []
    for lo, hi in BASE_RANGES:
        g = sorted(int(to_gold[b], 16) for b in to_gold if lo <= int(b, 16) < hi)
        g = g[len(g) // 100:len(g) - len(g) // 100 or None]  # drop the outer 1 %: doubtful pairs far away
        granges.append((g[0], g[-1] + 4))
    gring = {to_gold[k]: v for k, v in BASE_RING.items() if k in to_gold}
    ghook, bhook = hooked_sets()
    bce, bcr = graph(bdir)
    gce, gcr = graph(gdir)
    print('# Gold ranges', ' '.join('%08X-%08X' % r for r in granges), 'ring', gring, '; paired in ranges',
          len(gold_in))
    brows = sweep('base', bce, bcr, BASE_RANGES, bhook, BASE_RING)
    grows = sweep('gold', gce, gcr, granges, ghook, gring)
    seen_base = set(brows)
    for e, (ring, n, out, hits) in sorted(grows.items()):
        b = to_base.get(e)
        tag = 'as base' if b in seen_base else ('NEW (base %s hooked or not an entry)' % b if b else 'NEW (unpaired)')
        print(f"{e} {'RING' if ring else 'quiet'} subtree {n} outside callers {len(out)} ({' '.join(out[:4])}) "
              f"{' '.join(hits)} | {tag}")
    gone = sorted(b for b in brows if to_gold.get(b) not in grows)
    print('# base entries that are not Gold entries:', len(gone), ' '.join(gone[:40]))


if __name__ == '__main__':
    main()
