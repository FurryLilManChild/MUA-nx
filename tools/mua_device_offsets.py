#!/usr/bin/env python3
"""mua-nx (2026-12-04): proposes this game's Direct3D device field offsets (XDK 2.0.3424) for Renut's native::off
constants. The base's values are Katamari's (XDK 2.0.5632); TFU-nx-ult's d3d_native.h holds the same names at XDK
2.0.6534, and tools/d3d_field_votes.py over the TFU -> this game pairs (out/tfu_mua_pairs.txt) gives each voted TFU
offset its value here. A constant takes its own vote when it has one, else the delta shared by the nearest voted
offsets below and above it (a zone), else it is left UNSURE.

  python -I tools/mua_device_offsets.py BASE_HEADER TFU_HEADER VOTES > out/device_offsets_mua.txt
"""
import bisect, re, sys

def consts(path):
    out = {}
    for line in open(path, encoding='utf-8'):
        m = re.match(r'\s*constexpr u32 (\w+) = (0x[0-9A-Fa-f]+);', line)
        if m:
            out[m.group(1)] = int(m.group(2), 16)
    return out

base, tfu = consts(sys.argv[1]), consts(sys.argv[2])
votes = {}
for line in open(sys.argv[3]):
    p = line.split()
    if len(p) >= 7 and p[2] == '->':
        a, b = int(p[0]), int(p[3])
        if a < 0x5000 and b < 0x5000:  # the device is 0x5000 bytes here; larger offsets are other structures
            votes[a] = (b, p[6])
keys = sorted(votes)
print('# name  base(Katamari)  TFU  proposed-here  evidence')
for name, t in tfu.items():
    b = base.get(name)
    bs = f'0x{b:04X}' if b is not None else '-'
    if t < 0x2000:
        print(f'{name:24s} {bs:7s} 0x{t:04X}  0x{t:04X}  below the private part (0x2000): taken as unchanged. CHECK')
        continue
    if t in votes:
        v, n = votes[t]
        print(f'{name:24s} {bs:7s} 0x{t:04X}  0x{v:04X}  own vote {n} (delta {v - t:+d})')
        continue
    i = bisect.bisect_left(keys, t)
    lo = keys[i - 1] if i else None
    hi = keys[i] if i < len(keys) else None
    dl = votes[lo][0] - lo if lo is not None else None
    dh = votes[hi][0] - hi if hi is not None else None
    if dl is not None and dl == dh:
        print(f'{name:24s} {bs:7s} 0x{t:04X}  0x{t + dl:04X}  zone {dl:+d} (voted 0x{lo:04X} and 0x{hi:04X})')
    else:
        near = ', '.join(f'0x{k:04X} {votes[k][0] - k:+d}' for k in (lo, hi) if k is not None)
        print(f'{name:24s} {bs:7s} 0x{t:04X}  ?       UNSURE: neighbours {near}')
