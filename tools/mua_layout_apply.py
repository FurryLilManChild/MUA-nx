#!/usr/bin/env python3
"""mua-nx (2026-12-04): applies out/layout_inventory.txt (tools/mua_layout_inventory.py) to Renut's Direct3D sources:
each device offset literal on each listed line becomes this game's value, written in the literal's own form (hex or
decimal), and the line gets `// mua-nx: <old>-><new> (<basis>)`. Lines with no proposal ('?') are listed and left
alone. Run once, on the base's values (a line already carrying `mua-nx: 0x` is skipped).

  python -I tools/mua_layout_apply.py [--dry-run]
"""
import argparse
import collections
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOKEN = re.compile(r'\b0x[0-9A-Fa-f]+\b|\b\d{3,5}\b')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    rows = collections.defaultdict(dict)  # (file, line) -> {katamari value: (new, basis)}
    skipped = []
    for l in open(os.path.join(ROOT, 'out', 'layout_inventory.txt'), encoding='utf-8'):
        if not l.strip():
            continue
        loc, kat, _tfu, new, basis = l.split()[:5]
        f, n = loc.rsplit(':', 1)
        if new == '----':
            skipped.append(l.rstrip())
            continue
        rows[(f, int(n))][int(kat, 16)] = (int(new, 16), basis)
    changed = collections.Counter()
    files = sorted(set(f for f, _ in rows))
    for f in files:
        path = os.path.join(ROOT, f)
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        lines = text.split(nl)
        for (ff, n), vals in rows.items():
            if ff != f:
                continue
            line = lines[n - 1]
            if 'mua-nx: 0x' in line:
                continue
            cut = line.find('//')
            code, comment = (line, '') if cut < 0 else (line[:cut], line[cut:])
            notes = []

            def sub(m):
                tok = m.group(0)
                v = int(tok, 0)
                if v not in vals:
                    return tok
                new, basis = vals[v]
                if tok.startswith('0x'):
                    out = f'0x{new:X}' if tok[2:].isupper() or tok[2:].isdigit() else f'0x{new:x}'
                else:
                    out = str(new)
                note = f'{tok}->{out} ({basis})'
                if note not in notes:
                    notes.append(note)
                return out
            code2 = TOKEN.sub(sub, code)
            if code2 == code:
                continue
            tag = '// mua-nx: ' + ', '.join(notes)
            lines[n - 1] = code2.rstrip() + '  ' + tag + ('  ' + comment if comment else '')
            changed[f] += 1
        if changed[f] and not a.dry_run:
            open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
    for f in files:
        print(f'{changed[f]:4d} lines  {f}')
    print('left alone (no proposal):')
    for s in skipped:
        print('  ' + s[:150])


if __name__ == '__main__':
    main()
