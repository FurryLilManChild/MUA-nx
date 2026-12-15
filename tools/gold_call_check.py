"""mua-nx gold: call-graph evidence for a base -> Gold function pair.

For each `base gold` pair given: the base function's callees and callers (bl targets in the generated code), mapped to
Gold through out/gmap2/func_map.json, against the Gold function's own. Prints shared / total for both directions and
the unmatched names, so a pair the function map left doubtful (or a function without device fields) is decided by its
place in the call graph. A pair given as `base ?` searches every Gold function for the best combined agreement.
usage: python -I tools/gold_call_check.py <base generated> <gold generated> <func_map.json> BASE:GOLD [BASE:? ...]
"""
import glob
import json
import os
import re
import sys
from collections import defaultdict

FUNC = re.compile(r"^DEFINE_REX_FUNC\(sub_([0-9A-F]+)\)")
BL = re.compile(r"^\t// bl 0x([0-9a-f]+)")


def graph(d):
    callees, callers = defaultdict(set), defaultdict(set)
    for p in sorted(glob.glob(os.path.join(d, "*.cpp"))):
        cur = None
        for line in open(p, encoding="utf-8", errors="replace"):
            m = FUNC.match(line)
            if m:
                cur = m[1]
                continue
            m = BL.match(line)
            if m and cur:
                t = m[1].upper()
                callees[cur].add(t)
                callers[t].add(cur)
    return callees, callers


def agree(a, b):
    if not a and not b:
        return 1.0, 0
    return len(a & b) / max(len(a), len(b)), max(len(a), len(b))


bdir, gdir, mpath = sys.argv[1:4]
fmap = json.load(open(mpath))
fmap = fmap.get("functions", fmap)
to_gold = {k: v[0] for k, v in fmap.items()}
bce, bcr = graph(bdir)
gce, gcr = graph(gdir)


def mapped(s):
    return {to_gold.get(x, "?" + x) for x in s}


for arg in sys.argv[4:]:
    b, g = arg.split(":")
    mce, mcr = mapped(bce[b]), mapped(bcr[b])
    cands = [g] if g != "?" else list(gce.keys() | gcr.keys())
    best = []
    for c in cands:
        s1, n1 = agree(mce, gce[c])
        s2, n2 = agree(mcr, gcr[c])
        best.append(((s1 * n1 + s2 * n2) / max(1, n1 + n2), s1, s2, c))
    best.sort(reverse=True)
    for tot, s1, s2, c in best[:1 if g != "?" else 3]:
        print("%s -> %s  callees %.2f (%d/%d)  callers %.2f (%d/%d)  combined %.2f" % (
            b, c, s1, len(mce & gce[c]), max(len(mce), len(gce[c])), s2, len(mcr & gcr[c]),
            max(len(mcr), len(gcr[c])), tot))
