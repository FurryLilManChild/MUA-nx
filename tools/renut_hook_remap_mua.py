#!/usr/bin/env python3
"""mua-nx (2026-12-04): moves Renut's hook table (app/src/renut_engine/gpu/d3d/hooks/*.cpp, at the base's Katamari
addresses, XDK 2.0.5632) to Marvel: Ultimate Alliance's functions (XDK 2.0.3424), from the hand map
tools/renut_hook_map_mua.txt only (`sub_<Katamari> <this game's address or -> <evidence>`; it covers every base hook,
the state setters and getters included). Made from tools/renut_hook_remap_katamari.py; no signature or state-table
source, since no table older than 2.0.5632 exists.

A hook line the map leaves at `-`, or does not name, becomes `BANJO_RENUT_UNHOOKED_...` (compiled, registered nowhere).
Lines already at this game's address carry `mua-nx: this game's address` and are left alone (the hooks the base never
had at Katamari, such as BeginIndexedVertices and DrawTessellatedVertices). Two hooks on one address: the second is
left unhooked and reported. Run post_codegen in full and tools/hook_bypass_check.py after it.

  python -I tools/renut_hook_remap_mua.py [--dry-run]
"""
import argparse
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOOKS = os.path.join(ROOT, 'app', 'src', 'renut_engine', 'gpu', 'd3d', 'hooks')
MAP = os.path.join(ROOT, 'tools', 'renut_hook_map_mua.txt')
LINE = re.compile(r'^(\s*)BANJO_RENUT_(HOOK|HOOK_SHARED|HOOK_RAW|HOOK_RAW_SHARED)\((sub_[0-9A-F]{8})([,)])(.*)$')
OURS = "mua-nx: this game's address"


def load():
    hand = {}
    for line in open(MAP, encoding='utf-8'):
        if not line.strip() or line.startswith('#'):
            continue
        base, game, why = line.split(None, 2)
        hand[base] = (None if game == '-' else f'sub_{game[-8:].upper()}', why.strip())
    return hand


def short(why, n=110):
    why = why.replace('\n', ' ')
    return why if len(why) <= n else why[:n - 3] + '...'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    hand = load()
    used, report, seen = {}, [], set()
    counts = {'hooked': 0, 'unhooked': 0, 'ours': 0}
    for name in sorted(os.listdir(HOOKS)):
        if not name.endswith('.cpp'):
            continue
        path = os.path.join(HOOKS, name)
        text = open(path, encoding='utf-8', newline='').read()
        nl = '\r\n' if '\r\n' in text else '\n'
        lines = text.split(nl)
        changed = False
        for k, line in enumerate(lines):
            m = LINE.match(line)
            if not m:
                continue
            indent, kind, base, sep, rest = m.groups()
            if OURS in line:
                counts['ours'] += 1
                used[base] = 'mua-nx'
                report.append(f'{name:14s} {base} (this game\'s address, left as is)')
                continue
            seen.add(base)
            target, why = hand.get(base, (None, 'not in the map'))
            if target and target in used:
                why = f'{target} already taken by {used[target]}'
                target = None
            kind = {'HOOK_SHARED': 'HOOK', 'HOOK_RAW_SHARED': 'HOOK_RAW'}.get(kind, kind)
            if target:
                used[target] = base
                counts['hooked'] += 1
                new = f'{indent}BANJO_RENUT_{kind}({target}{sep}{rest}  // mua-nx: Katamari {base}, {short(why)}'
            else:
                counts['unhooked'] += 1
                new = f'{indent}BANJO_RENUT_UNHOOKED_{kind}({base}{sep}{rest}  // mua-nx: not hooked ({short(why)})'
            report.append(f'{name:14s} {base} -> {target or "-":12s} {short(why, 80)}')
            if new != line:
                lines[k] = new
                changed = True
        if changed and not a.dry_run:
            open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
    missing = sorted(set(hand) - seen)
    os.makedirs(os.path.join(ROOT, 'out'), exist_ok=True)
    out = os.path.join(ROOT, 'out', 'remap_report_mua.txt')
    open(out, 'w', encoding='utf-8').write('\n'.join(report) + '\n')
    print(counts, 'map lines with no hook line:', len(missing), missing[:8], 'report:', out)


if __name__ == '__main__':
    main()
