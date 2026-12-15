#!/usr/bin/env python3
"""mua-nx (2026-12-04): the Direct3D reachability sweep (switch-port rule: before the first Renut boot, every D3D
function the game reaches through unhooked code is hooked or explained). From out/cg.pkl (the call graph of the
generated tree), the hooked set (tools/renut_hook_map_mua.txt plus the lines marked "mua-nx: this game's address"),
and the D3D ranges below: every D3D function called from outside the ranges that is not hooked (an entry), and what
its unhooked subtree reaches: KickOff 82472E98 / BeginRing* (ring writes Renut would never see) or nothing.

  python -I tools/mua_d3d_sweep.py > out/d3d_sweep.txt
"""
import collections, pickle, re
RANGES = [(0x8246B000, 0x8248C000), (0x82659000, 0x8265B4E0)]
RING = {'82472E98': 'KickOff', '82473098': 'BeginRingBig', '82472A68': 'draw-internal 82472A68'}
def inr(a):
    x = int(a, 16); return any(lo <= x < hi for lo, hi in RANGES)
cg = pickle.load(open('out/cg.pkl', 'rb'))['callees']
C = collections.defaultdict(set)
for k, v in cg.items():
    for c in v: C[k[-8:]].add(c[-8:])
callers = collections.defaultdict(set)
for k, v in list(C.items()):
    for c in v: callers[c].add(k)
hooked = {}
for l in open('tools/renut_hook_map_mua.txt', encoding='utf-8'):
    p = l.split()
    if len(p) > 2 and p[0].startswith('sub_') and p[1] != '-': hooked[p[1]] = p[2].rstrip(':')
for f in ('state.cpp', 'draw.cpp'):
    for l in open('app/src/renut_engine/gpu/d3d/hooks/' + f, encoding='utf-8'):
        if "mua-nx: this game's address" in l:
            m = re.search(r'HOOK(?:_RAW)?\((sub_([0-9A-F]{8}))', l)
            if m: hooked[m.group(2)] = 'mua-nx ' + f
entries = sorted(a for a in set(C) | set(callers) if inr(a) and a not in hooked and any(not inr(c) for c in callers[a]))
n_ring = 0
for e in entries:
    seen, stack, hits = {e}, [e], set()
    while stack:
        f = stack.pop()
        for c in C[f]:
            if c in RING: hits.add(RING[c])
            if c in seen or c in hooked or not inr(c): continue
            seen.add(c); stack.append(c)
    if e in RING: hits.add(RING[e] + ' (itself)')
    out = sorted(c for c in callers[e] if not inr(c))
    n_ring += bool(hits)
    print(f"{e} {'RING' if hits else 'quiet'} subtree {len(seen)} outside callers {len(out)} ({' '.join(out[:4])}) {' '.join(sorted(hits))}")
print(f'# {len(entries)} unhooked D3D functions called from outside, {n_ring} reach ring writes; hooked set {len(hooked)}')
