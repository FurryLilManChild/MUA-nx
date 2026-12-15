#!/usr/bin/env python3
"""mua-nx gold (2026-12-08): the base port's shaders paired with the Gold title update's replacements, for
tools/remap_pipeline_list.py. From the two dumps' where.txt (tools/mua_shader_dump.py): same file, same kind, same
position by offset, plus the executable's two library shaders. Checked by the constant names of each pair (616 of
619 the same; the 3 others differ only in a binary run the name search picked up).

  python -I tools/gold_shader_pairs.py <base where.txt> <gold where.txt> out/shader_pairs_base_gold.txt
"""
import collections
import re
import sys

base_where, gold_where, out = sys.argv[1:4]


def load(p, prefix=None):
    per = collections.defaultdict(list)  # (file, kind) -> [(offset, hash)]
    for line in open(p, encoding='utf-8'):
        parts = line.split()
        if len(parts) < 3:
            continue
        name, where, off = parts[0], parts[1], int(parts[2][3:], 16)
        if prefix is not None:
            if not where.startswith(prefix):
                continue
            where = where[len(prefix):]
        elif ':' in where:
            continue
        kind, h = name.split('_', 1)
        per[(where.lower(), kind)].append((off, h))
    return {k: [h for _, h in sorted(set(v))] for k, v in per.items()}


base = load(base_where)
tu = load(gold_where, 'muadlc_titleupdate.zip:')
# the executable's own library shaders (default.xex, one vs and one ps in both): Gold's are recompiled (version
# 0x11) at other offsets; paired by kind and position like the files (same constant names in both pairs)
gold_xex = {k: v for k, v in load(gold_where).items() if k[0] == 'default.xex'}
tu.update(gold_xex)
files_same = files_diff = 0
pairs = {}
diff = []
for k, gl in tu.items():
    bl = base.get(k)
    if bl is None:
        diff.append((k, 'not in base', len(gl)))
        continue
    if len(bl) != len(gl):
        files_diff += 1
        diff.append((k, len(bl), len(gl)))
        continue
    files_same += 1
    for b, g in zip(bl, gl):
        if b in pairs and pairs[b] != g:
            diff.append((k, 'base hash paired twice', b))
        pairs[b] = g
print('title-update (file, kind) groups', len(tu), 'same count', files_same, 'different', files_diff)
for d in diff[:20]:
    print('  ', d)
# the base's shaders/ folder groups the update does not replace
untouched = [k for k in base if k[0].startswith('shaders/') and k not in tu]
print('base shaders/ groups not in the update', len(untouched), untouched[:5])
print('pairs', len(pairs), 'distinct gold', len(set(pairs.values())))
with open(out, 'w') as f:
    for b, g in sorted(pairs.items()):
        f.write(f'{b} {g}\n')
