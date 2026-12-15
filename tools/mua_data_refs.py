#!/usr/bin/env python3
"""mua-nx (2026-12-04): this game's address of a data constant TFU-nx-ult's Renut sources name (kFormatTable,
kDeviceCapsVa, ...): every paired function (out/tfu_mua_pairs.txt) that forms the TFU address (lis rX, hi then a
D-form or addi on rX) is aligned with its pair (difflib over opcode tokens) and the address the aligned instruction
forms here is a vote. Addresses within --near bytes of the target vote too, shifted by their offset.

  python -I tools/mua_data_refs.py TFU_ADDR [TFU_ADDR ...] [--near 64]
"""
import bisect, collections, difflib, pickle, struct, sys
B = 0x82000000
args = sys.argv[1:]
near = 64
if '--near' in args:
    k = args.index('--near'); near = int(args[k + 1]); del args[k:k + 2]
want = [int(a, 16) for a in args]
def load(img, pkl):
    return open(img, 'rb').read(), sorted(int(a, 16) for a in pickle.load(open(pkl, 'rb'))['callees'])
def body(I, s, a, cap=3000):
    i = bisect.bisect_right(s, a); end = s[i] if i < len(s) else a + 4 * cap
    toks, refs, hi = [], {}, {}
    for k in range(min((end - a) // 4, cap)):
        w = struct.unpack_from('>I', I, a - B + 4 * k)[0]; op = w >> 26
        rt, ra, imm = (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
        simm = imm - 0x10000 if imm & 0x8000 else imm
        if op == 15 and ra == 0:
            hi[rt] = (imm << 16) & 0xFFFFFFFF
        elif (op == 14 or 32 <= op <= 55 or op in (58, 62)) and ra in hi and ra != 0:
            d = simm & ~3 if op in (58, 62) else simm
            refs[k] = (hi[ra] + d) & 0xFFFFFFFF
            if op == 14 and rt != ra: hi.pop(rt, None)
        xo = (w >> 1) & 0x3FF if op in (19, 31, 63, 59, 4) else 0
        toks.append((op, xo))
    return toks, refs
TI, TS = load('C:/TFU-nx-ult/out/renut_image.bin', 'out/cg_tfu.pkl')
MI, MS = load('out/renut_image.bin', 'out/cg.pkl')
votes = {t: collections.Counter() for t in want}
who = {t: set() for t in want}
for line in open('out/tfu_mua_pairs.txt'):
    p = line.split()
    if len(p) < 2: continue
    a, b = int(p[0][4:], 16), int(p[1][4:], 16)
    xt, xr = body(TI, TS, a)
    hits = {k: v for k, v in xr.items() for t in want if abs(v - t) <= near}
    if not hits: continue
    yt, yr = body(MI, MS, b)
    sm = difflib.SequenceMatcher(None, xt, yt, autojunk=False)
    amap = {}
    for blk in sm.get_matching_blocks():
        for k in range(blk.size): amap[blk.a + k] = blk.b + k
    for k, v in hits.items():
        if k in amap and amap[k] in yr:
            for t in want:
                if abs(v - t) <= near:
                    votes[t][(yr[amap[k]] - (v - t)) & 0xFFFFFFFF] += 1
                    who[t].add(p[2] if len(p) > 2 else p[1])
for t in want:
    print(f'TFU 0x{t:08X} -> ' + (', '.join(f'0x{v:08X} x{n}' for v, n in votes[t].most_common(4)) or 'no votes'),
          '|', ' '.join(sorted(who[t]))[:120])
