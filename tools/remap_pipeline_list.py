#!/usr/bin/env python3
"""mua-nx gold (2026-12-08): a pipeline list (render/pipeline.cpp's RNPL file, as tools/deko3d_variant_cache.py reads
it) recorded on the base disc's port, its shaders moved to the Gold Edition's.

Gold's muadlc_titleupdate.zip replaces the game's shader library: 573 recompiled shaders (version 0x11) in place of the
base's 617 (several base shaders compile to one Gold shader). A list's records name their shaders by hash, so the
base's console lists find none of the replaced ones. The pairs file (`<base hash> <gold hash>` per line) pairs each
base shader with the Gold one at the same position of the same file and kind (the title update's 25 shader files hold
the same counts as the base's; 614 of the 617 pairs declare the same constant names, the 3 others differ only in a
binary run the name search picked up). Each record's vertex and pixel shader hashes (the key's first two u64s) are
moved through the pairs; a hash with no pair (a shader the update does not replace) is kept. Everything else of the
record (the state words, the constants) is kept as it was recorded: the pipeline state comes from the game's draws,
which the title update does not change. Records whose new key repeats an earlier one are written once.

  python -I tools/remap_pipeline_list.py --pairs out/shader_pairs_base_gold.txt --out <gold list> <base list> ...

--text: the inputs are predicted pipelines (tools/deko3d_variant_predict.py's text, `vs <HASH> ps <HASH> ...` per
line) instead; the two hashes are moved the same way, the rest of the line kept, repeated lines written once.
"""
import argparse
import struct
import sys


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--pairs', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--text', action='store_true', help='the inputs are predicted-pipeline text files')
    ap.add_argument('lists', nargs='+')
    a = ap.parse_args()
    pairs = {}
    for line in open(a.pairs):
        b, g = line.split()
        pairs[int(b, 16)] = int(g, 16)
    if a.text:
        return remap_text(a, pairs)
    header = None
    seen, out = set(), []
    counts = {'records': 0, 'moved': 0, 'kept': 0, 'repeats': 0}
    for path in a.lists:
        data = open(path, 'rb').read()
        magic, version, key_size, streams = struct.unpack_from('<4sIII', data, 0)
        if magic != b'RNPL':
            sys.exit(f'{path}: not a pipeline list')
        if header is None:
            header = data[:16]
        elif header[:12] != data[:12]:
            sys.exit(f'{path}: version or key size {version}/{key_size} differs from the first list\'s')
        at = 16
        while at + 4 <= len(data):
            (size,) = struct.unpack_from('<I', data, at)
            if at + 4 + size > len(data) or size < key_size:
                break
            rec = bytearray(data[at + 4:at + 4 + size])
            at += 4 + size
            counts['records'] += 1
            vs, ps = struct.unpack_from('<QQ', rec, 0)
            nvs, nps = pairs.get(vs, vs), pairs.get(ps, ps)
            if (nvs, nps) != (vs, ps):
                counts['moved'] += 1
            else:
                counts['kept'] += 1
            struct.pack_into('<QQ', rec, 0, nvs, nps)
            key = bytes(rec)
            if key in seen:
                counts['repeats'] += 1
                continue
            seen.add(key)
            out.append(struct.pack('<I', len(rec)) + key)
    with open(a.out, 'wb') as f:
        f.write(header)
        f.writelines(out)
    print(counts, 'written', len(out), '->', a.out)


def remap_text(a, pairs):
    seen, out = set(), []
    counts = {'lines': 0, 'moved': 0, 'kept': 0, 'repeats': 0}
    for path in a.lists:
        for line in open(path, encoding='utf-8'):
            parts = line.split()
            if len(parts) < 4 or parts[0] != 'vs' or parts[2] != 'ps':
                sys.exit(f'{path}: not a predicted-pipeline line: {line[:80]!r}')
            counts['lines'] += 1
            vs, ps = int(parts[1], 16), int(parts[3], 16)
            nvs, nps = pairs.get(vs, vs), pairs.get(ps, ps)
            counts['moved' if (nvs, nps) != (vs, ps) else 'kept'] += 1
            new = ' '.join(['vs', f'{nvs:016X}', 'ps', f'{nps:016X}'] + parts[4:])
            if new in seen:
                counts['repeats'] += 1
                continue
            seen.add(new)
            out.append(new + '\n')
    with open(a.out, 'w', encoding='utf-8', newline='\n') as f:
        f.writelines(out)
    print(counts, 'written', len(out), '->', a.out)


if __name__ == '__main__':
    main()
