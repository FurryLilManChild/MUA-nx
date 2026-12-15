#!/usr/bin/env python3
"""mua-nx gold (2026-12-15): the web installer's shader records (renut_nx_ultimate_installer's make_release.py
--records): where each of the game's shader containers sits in the player's own files, so the page can read them
there and the NRO carries none.

The containers are the ones tools/mua_shader_dump.py wrote to out/renut_shader_dump (version 0x10 and 0x11, at any byte
offset in the Alchemy packages of z/assetsfb.zip and muadlc_titleupdate.zip, zips walked by their local headers). One
record per zip entry that holds any: the entry's data offset in the archive, its stored and decoded sizes, its coding
(deflate_raw for method 8, raw for method 0: lib/sources.js CODECS), and each container's offset, length and SHA-256
in the decoded bytes. The two in default.xex are found by make_release.py itself.

Output: names, offsets, sizes and hashes only (no game bytes). Needs Python 3.11 with xxhash.
  python -I tools/mua_shader_records.py --game C:/MUA-nx/game_gold --dump out/renut_shader_dump \
      --out out/mua_shader_records.json
"""
import argparse
import hashlib
import json
import os
import re
import struct
import sys
import zlib

import xxhash

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mua_shader_dump import MAGIC, is_container10, rd  # noqa: E402

ARCHIVES = ['z/assetsfb.zip', 'muadlc_titleupdate.zip']


def records_of(game, rel, wanted, found):
    path = os.path.join(game, *rel.split('/'))
    f = open(path, 'rb')
    size = f.seek(0, 2)
    pos = 0
    out = []
    while pos + 30 <= size:
        f.seek(pos)
        h = f.read(30)
        if h[:4] != b'PK\x03\x04':
            break
        _, _, flags, method, _, _, _, csize, usize, nlen, xlen = struct.unpack('<4sHHHHHIIIHH', h)
        name = f.read(nlen).decode('latin-1')
        f.read(xlen)
        start = pos + 30 + nlen + xlen
        pos = start + csize
        if not name.lower().endswith(('.fb', '.igb')) or method not in (0, 8):
            continue
        f.seek(start)
        data = f.read(csize)
        if method == 8:
            data = zlib.decompress(data, -15)
        conts = []
        for m in MAGIC.finditer(data):
            o = m.start()
            n = is_container10(data, o)
            if not n:
                continue
            blob = data[o:o + n]
            kind = 'vs' if rd(blob, 0) & 1 else 'ps'
            key = f'{kind}_{xxhash.xxh3_64_hexdigest(blob)}'
            if wanted.get(key) != blob:
                continue
            found.add(key)
            conts.append({'at': o, 'length': n, 'sha256': hashlib.sha256(blob).hexdigest()})
        if conts:
            out.append({'file': rel, 'entry': name, 'offset': start, 'stored': csize, 'size': len(data),
                        'codec': 'deflate_raw' if method == 8 else 'raw', 'containers': conts})
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game', required=True)
    ap.add_argument('--dump', required=True)
    ap.add_argument('--out', required=True)
    a = ap.parse_args()
    wanted = {}
    for n in os.listdir(a.dump):
        if re.fullmatch(r'(vs|ps)_[0-9a-f]{16}\.bin', n):
            wanted[n[:-4]] = open(os.path.join(a.dump, n), 'rb').read()
    found = set()
    records = []
    for rel in ARCHIVES:
        r = records_of(a.game, rel, wanted, found)
        print(f'{rel}: {len(r)} entries, {sum(len(x["containers"]) for x in r)} containers')
        records += r
    json.dump(records, open(a.out, 'w', encoding='utf-8'), indent=0)
    left = sorted(set(wanted) - found)
    print(f'{len(found)} of the dump\'s {len(wanted)} shaders in the records; not in them: {len(left)} '
          f'({", ".join(left[:4])}{"..." if len(left) > 4 else ""}: make_release.py looks for these in default.xex)')


if __name__ == '__main__':
    sys.exit(main())
