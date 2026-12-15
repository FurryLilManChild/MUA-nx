#!/usr/bin/env python3
"""mua-nx (2026-12-04): Marvel: Ultimate Alliance's shader containers for Renut's translator.

The game's shaders were compiled by "Microsoft (R) Xbox 360 Shader Compiler 2.0.3424.0" into version 0x10 containers
(magic 0x102A10xx, low bit 1 = vertex shader) stored at any byte offset inside the Alchemy packages (.fb, .igb) of
z/assetsfb.wad, a zip with no central directory (walked here by its local headers), plus two in default.xex. Each
container found is checked as XenosRecomp's container_10.h IsContainer10 does (sizes in range, the constant,
definition and info offsets inside the virtual part, the definition table inside it) and written whole, unconverted,
as <out>/{vs,ps}_<xxh3_64 of the container>.bin: the name Renut's renderer looks shaders up by (the XXH3 of what the
game hands D3DDevice_Create*Shader; container_10.h converts after hashing). Duplicates across packages are written
once. A list of where each was found goes to <out>/where.txt (names and offsets only).

Game data: the output stays in out/ (gitignored) and is never committed or shared.

Needs Python 3.11 with xxhash on this PC (Python 3.13 has no xxhash here).
  python -I tools/mua_shader_dump.py --wad C:/MUA-nx/game/z/assetsfb.wad --image out/renut_image.bin \
      --out out/renut_shader_dump
"""
import argparse
import collections
import os
import re
import struct
import sys
import zlib

import xxhash

# mua-nx gold (2026-12-08): also version 0x11 (0x102A11xx). Gold's default.xex (XDK 2.0.4929) holds its two library
# shaders in that form (the base's 2.0.3424 ones were 0x10); the header fields read below are at the same offsets in
# both, and 0x11 is the translator's own format (container_10.h converts only 0x10).
MAGIC = re.compile(rb'\x10\x2a[\x10\x11]', re.S)


def rd(d, o):
    return struct.unpack_from('>I', d, o)[0]


def is_container10(d, o):
    """container_10.h IsContainer10, on data d at offset o. Returns the container's total size, or 0."""
    if o + 0x24 > len(d) or (rd(d, o) & 0xFFFFFE00) != 0x102A1000:
        return 0
    virt, phys = rd(d, o + 4), rd(d, o + 8)
    consts, defs, info = rd(d, o + 16), rd(d, o + 20), rd(d, o + 24)
    if not (0x24 <= virt < 0x10000 and 0 < phys < 0x100000 and o + virt + phys <= len(d) and consts < virt
            and defs < virt and info >= 0x24 and info + 0x18 <= virt):
        return 0
    if defs and not (o + defs + 0x1C <= len(d) and defs + 0x20 + rd(d, o + defs + 0x18) <= virt):
        return 0
    return virt + phys


def scan(data, where, out, seen, counts, log):
    for m in MAGIC.finditer(data):
        o = m.start()
        n = is_container10(data, o)
        if not n:
            counts['rejected'] += 1
            continue
        blob = data[o:o + n]
        kind = 'vs' if rd(blob, 0) & 1 else 'ps'
        h = xxhash.xxh3_64_hexdigest(blob)
        counts['found_' + kind] += 1
        log.append(f'{kind}_{h} {where} +0x{o:X} {n}')
        if h in seen:
            continue
        seen.add(h)
        counts['unique_' + kind] += 1
        open(os.path.join(out, f'{kind}_{h}.bin'), 'wb').write(blob)


def main():
    ap = argparse.ArgumentParser()
    # mua-nx gold (2026-12-08): --wad more than once. The Gold Edition's muadlc_titleupdate.zip holds its own shaders/
    # folder (13 vertex, 560 pixel, all version 0x11, recompiled: none is a converted base shader) that replaces
    # assetsfb's, and muadlc_content.zip two more; the game hands D3D those. Each archive's entries are logged under
    # its own name.
    ap.add_argument('--wad', required=True, action='append')
    ap.add_argument('--image', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    seen = set(n.split('_', 1)[1][:-4] for n in os.listdir(a.out) if re.fullmatch(r'(vs|ps)_[0-9a-f]{16}\.bin', n))
    counts, log = collections.Counter(), []
    scan(open(a.image, 'rb').read(), 'default.xex', a.out, seen, counts, log)
    entries = 0
    for wad in a.wad:
        entries += scan_wad(wad, a.out, seen, counts, log, len(a.wad) > 1)
    open(os.path.join(a.out, 'where.txt'), 'w', encoding='utf-8').write('\n'.join(log) + '\n')
    print(f'{entries} wad entries; containers found: {counts["found_vs"]} vertex, {counts["found_ps"]} pixel; '
          f'unique: {counts["unique_vs"]} vertex, {counts["unique_ps"]} pixel; magic matches rejected by the header '
          f'checks: {counts["rejected"]}; {len(seen)} in {a.out}')


def scan_wad(wad, out, seen, counts, log, prefix):
    f = open(wad, 'rb')
    tag = os.path.basename(wad) + ':' if prefix else ''
    size = f.seek(0, 2)
    pos = entries = 0
    while pos + 30 <= size:
        f.seek(pos)
        h = f.read(30)
        if h[:4] != b'PK\x03\x04':
            break
        _, _, _, method, _, _, _, csize, _, nlen, xlen = struct.unpack('<4sHHHHHIIIHH', h)
        name = f.read(nlen).decode('latin-1')
        f.read(xlen)
        data = f.read(csize)
        pos += 30 + nlen + xlen + csize
        entries += 1
        if not name.lower().endswith(('.fb', '.igb')):
            continue
        if method == 8:
            try:
                data = zlib.decompress(data, -15)
            except zlib.error as e:
                print(f'inflate error in {name}: {e}', file=sys.stderr)
                continue
        elif method != 0:
            print(f'{name}: method {method} not read', file=sys.stderr)
            continue
        scan(data, tag + name, out, seen, counts, log)
    return entries


if __name__ == '__main__':
    sys.exit(main())
