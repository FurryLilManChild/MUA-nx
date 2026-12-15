#!/usr/bin/env python3
"""mua-nx gold (2026-12-08): moves Renut's hook table (app/src/renut_engine/gpu/d3d/hooks/*.cpp) from the base disc's
addresses (XDK 2.0.3424) to the Gold Edition's (2.0.4929), from tools/renut_hook_map_gold.txt (`sub_<base> sub_<Gold>
evidence`, one line per active hook; made from the state tables, the function map with tools/gold_hook_check.py's field
scores and tools/gold_call_check.py's call-graph scores, and by hand).

The render-state and sampler-state hooks the base left unhooked because XDK 2.0.3424 had no function for them (the
getters of states 70-75; states 97-99, HiZWriteEnable, LastPixel and LineWidth) are hooked at the record of the Gold
state table with their number (InitializeApiState 8248C420: render states 828C2D68, 100 records; samplers 828C3218):
word 1 the setter, word 0 the getter. Two hooks on one address: the second is left unhooked and reported.
Run post_codegen in full and tools/hook_bypass_check.py after it.

  python -I tools/renut_hook_remap_gold.py [--dry-run]
"""
import argparse
import os
import re
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOOKS = os.path.join(ROOT, 'app', 'src', 'renut_engine', 'gpu', 'd3d', 'hooks')
MAP = os.path.join(ROOT, 'tools', 'renut_hook_map_gold.txt')
IMAGE = os.path.join(ROOT, 'out', 'renut_image.bin')  # the generator's image of Gold's default.xex (not committed)
LINE = re.compile(r'^(\s*)BANJO_RENUT_(UNHOOKED_)?(HOOK|HOOK_SHARED|HOOK_RAW|HOOK_RAW_SHARED)\((sub_[0-9A-F]{8})([,)])(.*)$')
STATE = re.compile(r'^\s*(Set|Get)(Render|Sampler)StateHook<(\d+)>')
TABLES = {'Render': (0x828C2D68, 100), 'Sampler': (0x828C3218, 20)}


def load():
    hand = {}
    for line in open(MAP, encoding='utf-8'):
        if not line.strip() or line.startswith('#'):
            continue
        base, gold, why = line.split(None, 2)
        hand[base] = (None if gold == '-' else gold, why.strip())
    return hand


def state_tables():
    img = open(IMAGE, 'rb').read()
    out = {}
    for kind, (va, n) in TABLES.items():
        off = va - 0x82000000
        out[kind] = [struct.unpack('>III', img[off + 12 * i:off + 12 * i + 12]) for i in range(n)]
    return out


def short(why, n=110):
    why = why.replace('\n', ' ')
    return why if len(why) <= n else why[:n - 3] + '...'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--dry-run', action='store_true')
    a = ap.parse_args()
    hand = load()
    tables = state_tables()
    used, report, seen = {}, [], set()
    counts = {'moved': 0, 'state hooks added': 0, 'unhooked': 0, 'left unhooked': 0}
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
            indent, unhooked, kind, base, sep, rest = m.groups()
            if unhooked:
                s = STATE.match(rest)
                if not s:
                    counts['left unhooked'] += 1
                    continue
                sg, which, n = s[1], s[2], int(s[3])
                records = tables[which]
                if n >= len(records):
                    counts['left unhooked'] += 1
                    report.append(f'{name:14s} {base} {sg}{which}<{n}>: no Gold record, left unhooked')
                    continue
                target = 'sub_%08X' % records[n][1 if sg == 'Set' else 0]
                why = f'{which.lower()} state {n} {sg.lower()}ter, Gold state table record {n} (none at XDK 2.0.3424)'
                if target in used:
                    report.append(f'{name:14s} {base} {sg}{which}<{n}>: {target} already taken by {used[target]}')
                    counts['left unhooked'] += 1
                    continue
                used[target] = base
                counts['state hooks added'] += 1
                lines[k] = f'{indent}BANJO_RENUT_{kind}({target}{sep}{rest}  // gold: {short(why)}'
                report.append(f'{name:14s} {base} -> {target} {why}')
                changed = True
                continue
            seen.add(base)
            target, why = hand.get(base, (None, 'not in the Gold map'))
            if target and target in used:
                why = f'{target} already taken by {used[target]}'
                target = None
            if target:
                used[target] = base
                counts['moved'] += 1
                new = f'{indent}BANJO_RENUT_{kind}({target}{sep}{rest}  // gold: base {base}, {short(why)}'
            else:
                counts['unhooked'] += 1
                plain = {'HOOK_SHARED': 'HOOK', 'HOOK_RAW_SHARED': 'HOOK_RAW'}.get(kind, kind)
                new = f'{indent}BANJO_RENUT_UNHOOKED_{plain}({base}{sep}{rest}  // gold: not hooked ({short(why)})'
            report.append(f'{name:14s} {base} -> {target or "-":12s} {short(why, 80)}')
            if new != line:
                lines[k] = new
                changed = True
        if changed and not a.dry_run:
            open(path, 'w', encoding='utf-8', newline='').write(nl.join(lines))
    missing = sorted(set(hand) - seen)
    out = os.path.join(ROOT, 'out', 'remap_report_gold.txt')
    open(out, 'w', encoding='utf-8').write('\n'.join(report) + '\n')
    print(counts, 'map lines with no hook line:', len(missing), missing[:8], 'report:', out)


if __name__ == '__main__':
    main()
