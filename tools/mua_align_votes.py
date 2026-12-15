"""mua-nx (2026-12-04): aligned device-offset votes, TFU -> this game, over out/tfu_mua_pairs.txt: tokens (opcode, rt, ra) aligned with
difflib; each aligned D-form access with ra not r1 and displacement >= 0x2000 (below 0x5000 here) is a vote.
  python -I tools/mua_align_votes.py OFFSET... (hex TFU offsets; prints the votes within 0x20 of each)
"""
import bisect, collections, difflib, pickle, struct, sys
B = 0x82000000
def load(img, pkl):
    I = open(img, 'rb').read()
    s = sorted(int(a, 16) for a in pickle.load(open(pkl, 'rb'))['callees'])
    return I, s
def body(I, s, a, cap=3000):
    i = bisect.bisect_right(s, a); end = s[i] if i < len(s) else a + 4 * cap
    out = []
    for k in range(min((end - a) // 4, cap)):
        w = struct.unpack_from('>I', I, a - B + 4 * k)[0]
        op = w >> 26
        if 32 <= op <= 55 or op in (58, 62):
            rt, ra = (w >> 21) & 31, (w >> 16) & 31
            d = w & 0xFFFF
            if op in (58, 62): d &= 0xFFFC
            if d & 0x8000: d -= 0x10000
            out.append(((op, rt, ra), d))
        else:
            xo = (w >> 1) & 0x3FF if op in (19, 31, 63, 59, 4) else 0
            out.append(((op, xo), None))
    return out
TI, TS = load('C:/TFU-nx-ult/out/renut_image.bin', 'out/cg_tfu.pkl')
MI, MS = load('out/renut_image.bin', 'out/cg.pkl')
votes = collections.defaultdict(collections.Counter)
where = collections.defaultdict(set)
for line in open('out/tfu_mua_pairs.txt'):
    p = line.split()
    if len(p) < 2: continue
    a, b = int(p[0][4:], 16), int(p[1][4:], 16)
    x, y = body(TI, TS, a), body(MI, MS, b)
    sm = difflib.SequenceMatcher(None, [t for t, _ in x], [t for t, _ in y], autojunk=False)
    for blk in sm.get_matching_blocks():
        for k in range(blk.size):
            (tk, dx), (_, dy) = x[blk.a + k], y[blk.b + k]
            if dx is None or len(tk) != 3 or tk[2] == 1: continue
            if 0x2000 <= dx < 0x6000 and 0 <= dy < 0x5000:
                votes[dx][dy] += 1; where[dx].add(p[2] if len(p) > 2 else p[0])
want = [int(w, 16) for w in sys.argv[1:]]
for t in want:
    near = sorted(k for k in votes if abs(k - t) <= 0x20)
    for k in near:
        print(f'TFU 0x{k:04X} ->', ', '.join(f'0x{v:04X} x{n}' for v, n in votes[k].most_common(3)), '|', ' '.join(sorted(where[k]))[:110], '<-' if k == t else '')
    print('-')
