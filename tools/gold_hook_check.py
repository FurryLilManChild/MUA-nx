"""mua-nx gold: check each of Renut's hooks (the base disc's addresses) against its Gold function.

For every active BANJO_RENUT_HOOK* line in app/src/renut_engine/gpu/d3d/hooks: the base function's pair in
out/gmap2/func_map.json and a field score: the base function's device displacements of 0x2A00 and up (the private part,
where XDK 2.0.4929 moved fields), each mapped to Gold by tools/gold_device_remap.py's zones, against the Gold function's
own (shared / larger count). A hook whose pair is not 'same' or 'shape', or whose fields disagree, also gets the best
field match among all Gold functions in the Direct3D ranges, which is how a moved function is found.
Writes a TSV: base, gold pair, status, field score, best other match, its score, the hook name.
usage: python -I tools/gold_hook_check.py <base generated> <gold generated> <func_map.json> > out/gmap2/hook_check.tsv
"""
import glob
import json
import os
import re
import sys
from collections import Counter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# gold_device_remap.py runs its main() when imported: take only its tables and gold() (everything before PAIR).
ns = {}
exec(open(os.path.join(ROOT, "tools", "gold_device_remap.py"), encoding="utf-8").read().split("PAIR =")[0], ns)
gold_of = ns["gold"]
argv = sys.argv

FUNC = re.compile(r"^DEFINE_REX_FUNC\(sub_([0-9A-F]+)\)")
MEM = re.compile(r"^\t// [a-z]+ [rf]\d+,(\d+)\((r\d+)\)")
HOOK = re.compile(r"^\s*BANJO_RENUT_(?:HOOK|HOOK_SHARED|HOOK_RAW|HOOK_RAW_SHARED)\(sub_([0-9A-F]{8}),\s*([A-Za-z_0-9<>:]+)")
D3D_GOLD = [(0x82460000, 0x824D0000), (0x82660000, 0x82680000)]


LIS = re.compile(r"^\t// lis (r\d+),")


def fields(d):
    """Per function: its displacements of 0x2A00-0x5FFF off a register that is neither r1 nor loaded by a `lis` in the
    function (`lis r11,0x8200; lfs f0,11996(r11)` is the global 0x82002EDC, not a device field)."""
    out = {}
    for p in sorted(glob.glob(os.path.join(d, "*.cpp"))):
        cur = None
        for line in open(p, encoding="utf-8", errors="replace"):
            m = FUNC.match(line)
            if m:
                cur = out.setdefault(m[1], Counter())
                lis = set()
                continue
            if cur is None:
                continue
            m = LIS.match(line)
            if m:
                lis.add(m[1])
                continue
            m = MEM.match(line)
            if m and m[2] != "r1" and m[2] not in lis:
                v = int(m[1])
                if 0x2A00 <= v < 0x6000:
                    cur[v] += 1
    return out


def score(a, b):
    if not a and not b:
        return None
    shared = sum((a & b).values())
    return shared / max(sum(a.values()), sum(b.values()))


def mapped(c):
    out = Counter()
    for v, n in c.items():
        g, _ = gold_of(v)
        out[g if g is not None else -v] += n
    return out


base_dir, gold_dir, map_path = argv[1:4]
fmap = json.load(open(map_path))
fmap = fmap.get("functions", fmap)
bf, gf = fields(base_dir), fields(gold_dir)
gold_d3d = {f: c for f, c in gf.items() if any(lo <= int(f, 16) < hi for lo, hi in D3D_GOLD) and c}

hooks = []
for p in sorted(glob.glob(os.path.join(ROOT, "app", "src", "renut_engine", "gpu", "d3d", "hooks", "*.cpp"))):
    for line in open(p, encoding="utf-8"):
        m = HOOK.match(line)
        if m:
            hooks.append((m[1], m[2]))

print("base\tgold\tstatus\tfields\tbest\tbest_fields\thook")
for b, name in hooks:
    pair = fmap.get(b)
    g, status = (pair[0], pair[1]) if pair else ("-", "unpaired")
    mb = mapped(bf.get(b, Counter()))
    s = score(mb, gf.get(g, Counter())) if g != "-" else None
    best, bs = "-", None
    if status not in ("same", "shape") or (s is not None and s < 0.9):
        if mb:
            ranked = sorted(((score(mb, c), f) for f, c in gold_d3d.items()), reverse=True)
            if ranked and ranked[0][0]:
                bs, best = ranked[0]
    fmt = lambda x: "-" if x is None else "%.2f" % x
    print("%s\t%s\t%s\t%s\t%s\t%s\t%s" % (b, g, status, fmt(s), best, fmt(bs), name))
