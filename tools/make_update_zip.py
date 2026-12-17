#!/usr/bin/env python3
"""mua-nx (2026-12-16, Mark: "EITHER use the installer if it's completely a fresh install, OR, include a zip with a
toml and nro if somebody is simply updating"): the update zip of a release. It holds switch/mua-nx/mua-nx.nro and
switch/mua-nx/mua.toml (the player settings file the NRO writes when it is missing: app/mua_switch.toml). No game data
and no shader file: an installed folder keeps its own.

  python tools/make_update_zip.py --nro out/release/mua-nx.nro --version 0.9.0 [--out out/release]
"""
import argparse
import hashlib
import os
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--nro', required=True)
    ap.add_argument('--version', required=True)
    ap.add_argument('--toml', default=os.path.join(ROOT, 'app', 'mua_switch.toml'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'out', 'release'))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    path = os.path.join(a.out, f'mua-nx-{a.version}-update.zip')
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.write(a.nro, 'switch/mua-nx/mua-nx.nro')
        z.write(a.toml, 'switch/mua-nx/mua.toml')
    with zipfile.ZipFile(path) as z:
        bad = z.testzip()
        if bad:
            raise SystemExit(f'make_update_zip: CRC error in {bad}')
        names = z.namelist()
    digest = hashlib.sha256(open(path, 'rb').read()).hexdigest()
    print(f'{path}: {os.path.getsize(path):,} bytes, SHA-256 {digest}; entries: {", ".join(names)}')


if __name__ == '__main__':
    main()
