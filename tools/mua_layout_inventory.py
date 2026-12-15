#!/usr/bin/env python3
"""mua-nx (2026-12-04): every device offset literal in Renut's Direct3D sources, with the base's (Katamari, XDK 2.0.5632)
value, TFU-nx-ult's value on the same line (its port moved the same files to XDK 2.0.6534; read only) and a proposal for
this game (XDK 2.0.3424) from the TFU -> here votes (out/align_votes_all.txt, tools/mua_align_votes.py over the pairs)
and the layout rules read by hand (docs/mua-device-layout.md). Writes out/layout_inventory.txt:
  file:line  katamari  tfu  proposal  basis  | source line
basis: vote (that TFU offset's own votes), zone (the votes either side agree on the delta), rule (the public part's
hand-read layout), ? (no basis: read by hand).

  python -I tools/mua_layout_inventory.py
"""
import bisect, difflib, os, re
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TFU = 'C:/TFU-nx-ult'
FILES = ['app/src/renut_engine/gpu/d3d/d3d.h', 'app/src/renut_engine/gpu/d3d/d3d_native.h',
         'app/src/renut_engine/gpu/d3d/d3d_native_state.cpp', 'app/src/renut_engine/gpu/d3d/hooks/device.cpp',
         'app/src/renut_engine/gpu/d3d/hooks/draw.cpp', 'app/src/renut_engine/gpu/d3d/hooks/state.cpp',
         'app/src/renut_engine/gpu/d3d/hooks/resource.cpp', 'app/src/renut_engine/gpu/d3d/hooks/shader.cpp']
ACCESS = re.compile(r'\b(?:d|dev|device|nd)\.(?:W|B|H|Q|F|SetW|SetB|SetH|SetQ|SetF|Dirty)\((0x[0-9A-Fa-f]+)')
CONST = re.compile(r'constexpr u32 (k\w*|[A-Z]\w*) = (0x[0-9A-Fa-f]+|\d{3,5});')
votes = {}
for l in open(os.path.join(ROOT, 'out', 'align_votes_all.txt')):
    p = l.split()
    best = max((tuple(x.split(':')) for x in p[1:]), key=lambda t: int(t[1]))
    votes[int(p[0], 16)] = int(best[0], 16)
keys = sorted(votes)

def public_rule(t):
    # hand-read (InitializeApiState 82473C60, the KickOff checks): no predicated mask at +0x28 here; header -8; the
    # four call tables (97 render entries here); m_Constants and the packets -0x80.
    if t < 0x28: return t
    if t < 0x30: return None
    if t < 0x40: return t - 8
    if 0x40 <= t < 0x1D4: return 0x38 + (t - 0x40)
    if 0x1D4 <= t < 0x224: return 0x1BC + (t - 0x1D4)
    if 0x224 <= t < 0x3B8: return 0x20C + (t - 0x224)
    if 0x3B8 <= t < 0x408: return 0x390 + (t - 0x3B8)
    if 0x480 <= t < 0x2AA8: return t - 0x80
    return None

# Read by hand (docs/mua-device-layout.md, "By hand"): TFU offset -> here.
HAND = {0x2E2C: 0x2D10,  # vertex declaration (SetVertexDeclaration)
        0x3100: 0x2FF0,  # Textures (SetTexture's index)
        0x3184: 0x3070,  # ScissorRect (SetScissorRect)
        0x3194: 0x3080, 0x3198: 0x3084,  # pixel / vertex shader (SetPixelShader, SetVertexShader)
        0x31CC: 0x30B8, 0x31D0: 0x30BC, 0x32C0: 0x31AC,  # TileCount, TileRects, TileOrigins (BeginTiling)
        0x3484: 0x3314,  # VerticesRingEnd (BeginVertices / EndVertices)
        0x34CC: 0x3354, 0x34D4: 0x335C, 0x34D8: 0x3360,  # command buffer block (SetPixelShader, -0x178)
        0x3528: 0x33B0, 0x352C: 0x33B4}  # Swap's fields (-0x178)
# Renut's own fields this XDK's device has no place for (or none found): moved past the game's 0x5000-byte device into
# the tail of our larger block (kDeviceAllocSize 0x6000), where no game code reads. TFU offset -> here. CHECK at boot
# whether the game reads any of them itself (the swap count above all).
PRIVATE = {0x40B0: 0x5000,  # SwapCount (this XDK's Swap 8248A2B8 keeps none that TFU's 0x40B0 matches)
           0x2AB0: 0x5004,  # SwapFenceTag
           0x0028: 0x5008,  # PredicatedPending2 (no second predicated mask at this XDK: InitializeApiState)
           0x5700: 0x500C, 0x5704: 0x5010,  # Swap's pending word and its flag (no match in this game's Swap)
           0x4144: 0x5014,  # GammaUpdateFlags (SetGammaRamp is hooked: only Renut reads it)
           0x4158: 0x5018,  # SideBuffer pointer
           0x54C4: 0x5020,  # TitleMinusOne: 41 words set to -1, to 0x50C4
           0x359C: 0x5100,  # ScalerParameters, 14 words
           0x5430: 0x5140,  # refresh rate word
           0x3338: 0x5180,  # tile index array (BeginTiling), up to 16 words
           0x3A9C: 0x5200}  # GammaRamp, 3 x 256 words, to 0x5E00
# Read by hand from this game's device init 82474360 against TFU's CreateDevice (the votes' -0x58C and -0x620 bands):
# the two critical sections (addi r3,r31,13524 / 13552 before each initialisation call) and QueryPerformanceFrequency
# with its reciprocal (stfs at 20016 / 20020).
HAND.update({0x3A60: 0x34D4, 0x3A7C: 0x34F0, 0x5450: 0x4E30})
# The no-hardware device's -1 words (the -0x620 band) and the Swap's present block (this game's Swap 8248A2B8 passes
# r31+13264 = 0x33D0 where TFU's passes 0x3548: the -0x178 band). CHECK.
HAND.update({0x5434: 0x4E14, 0x5438: 0x4E18, 0x3548: 0x33D0})
PRIVATE[0x4148] = 0x501C  # the word InitializePresentationParameters clears next to the gamma flags
# Zones read by hand where the votes are sparse but both sides agree: (TFU lo, TFU hi, delta).
ZONES = [(0x2E38, 0x3170, -0x110), (0x3374, 0x33C0, -0x118), (0x34C0, 0x3540, -0x178)]


def propose(t):
    if t in HAND: return HAND[t], 'hand'
    if t in PRIVATE: return PRIVATE[t], 'priv'
    for lo, hi, dl in ZONES:
        if lo <= t < hi and t not in votes: return t + dl, 'zone'
    # The public part by the hand-read rule (votes there mix in other structures' fields at the same displacements).
    r = public_rule(t)
    if r is not None: return r, 'rule'
    if t < 0x2AA8: return None, '?'
    if t in votes: return votes[t], 'vote'
    i = bisect.bisect_left(keys, t)
    if 0 < i < len(keys):
        lo, hi = keys[i - 1], keys[i]
        if votes[lo] - lo == votes[hi] - hi and hi - lo <= 0x80:
            return t + votes[lo] - lo, 'zone'
    return None, '?'

out = []
for f in FILES:
    ours = open(os.path.join(ROOT, f), encoding='utf-8').read().split('\n')
    tp = os.path.join(TFU, f)
    theirs = open(tp, encoding='utf-8').read().split('\n') if os.path.exists(tp) else []
    strip = lambda s: re.sub(r'//.*', '', s).strip()
    sm = difflib.SequenceMatcher(None, [re.sub(r'0x[0-9A-Fa-f]+|\d+', '#', strip(x)) for x in ours],
                                 [re.sub(r'0x[0-9A-Fa-f]+|\d+', '#', strip(x)) for x in theirs], autojunk=False)
    amap = {}
    for b in sm.get_matching_blocks():
        for k in range(b.size): amap[b.a + k] = b.b + k
    for n, line in enumerate(ours):
        code = re.sub(r'//.*', '', line)
        found = [(m.group(1), m.start(1)) for m in ACCESS.finditer(code)]
        cm = CONST.search(code)
        if cm and re.search(r'Offset|off::|^\s*constexpr u32 [A-Z]', code + (' off::' if 'd3d_native.h' in f else '')):
            found.append((cm.group(2), cm.start(2)))
        # Any line the base's own remap tagged (`katamari-nx: <N&B>-><Katamari>`): its Katamari values are offsets too.
        for km in re.finditer(r'(?:0x[0-9A-Fa-f]+|\d{4,5})->(0x[0-9A-Fa-f]+|\d{4,5})', line[line.find('katamari-nx:'):] if 'katamari-nx:' in line else ''):
            v = km.group(1)
            for tm in re.finditer(r'0x[0-9A-Fa-f]+|\b\d{3,5}\b', code):
                if int(tm.group(0), 0) == int(v, 0) and (tm.group(0), tm.start()) not in found:
                    found.append((tm.group(0), tm.start()))
        if not found: continue
        tline = theirs[amap[n]] if n in amap else ''
        tvals = [m.group(0) for m in re.finditer(r'0x[0-9A-Fa-f]+|\b\d{3,5}\b', re.sub(r'//.*', '', tline))]
        ovals = [m.group(0) for m in re.finditer(r'0x[0-9A-Fa-f]+|\b\d{3,5}\b', code)]
        for val, pos in found:
            k = int(val, 0)
            if not (0x20 <= k < 0x6000): continue
            t = k
            if tvals and len(tvals) == len(ovals) and val in ovals:
                t = int(tvals[ovals.index(val)], 0)
            m, basis = propose(t)
            out.append(f'{f}:{n + 1}  {k:04X}  {t:04X}  {("%04X" % m) if m is not None else "----"}  {basis:5s} | {line.strip()[:110]}')
open(os.path.join(ROOT, 'out', 'layout_inventory.txt'), 'w', encoding='utf-8').write('\n'.join(out) + '\n')
import collections
c = collections.Counter(l.split()[4] for l in out)
print(len(out), 'literals;', dict(c))
