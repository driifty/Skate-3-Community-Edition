#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read-only export of the Skate 3 DLC packages' own databases, English text and locators.

Each DLC package (title 454108E6, content type 00000002) holds one EB BIG (e.g. play_00000000.big) with its own
data/db vaults (worlds, fe_locations, map listings, challenge banks), data/fe/languages and the locators of its worlds
(data/content/global_locators/<group>/<stream>/*.rx2 and *.loc, data/content/world/stream/<stream>/<stream>_Sim.loc).
The vaults are collections only; they decode with the base game's skaterschema, so this reuses export.py's Catalog
(the existing reference BIG/VLT readers, read-only) on the base data and then on each package's vaults.

Usage (from the repository root):
  python -B tools/mission_data/export_dlc.py --data "OWNED/game/data" --dlc "XENIA/content/0000000000000000/454108E6/00000002" \
      --reference-root "RUST_REFERENCE" --out private/mission-data/dlc

Writes <out>/<package>/{collections.jsonl, schema.json, vaults.json, localization-english.json, locators.json, package.json}.
Packages without a database (unlock-only packs) get only package.json. All outputs are game-derived and stay in private/.
"""
import argparse
import importlib.util
import json
from pathlib import Path
import re
import sys
import tempfile
sys.dont_write_bytecode = True

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location('mission_export', HERE / 'export.py')
export = importlib.util.module_from_spec(spec)
spec.loader.exec_module(export)


def loc_records(text):
    """<Location><Name>N</Name>...<Transform>16 comma separated floats</Transform> (the stream / global .loc XML tables)."""
    for m in re.finditer(r'<Location>\s*<Name>(.*?)</Name>.*?<Transform>(.*?)</Transform>', text, re.S):
        v = [float(x) for x in m.group(2).split(',')]
        if len(v) != 16:
            raise ValueError('Locator transform is not 4x4: ' + m.group(1))
        yield m.group(1), [v[k:k + 4] for k in range(0, 16, 4)]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--data', type=Path, required=True, help='Owned base data folder containing big/db.big')
    p.add_argument('--dlc', type=Path, required=True, help='Folder of extracted DLC packages (one sub-folder per package with its .big)')
    p.add_argument('--reference-root', type=Path, required=True, help='Read-only Rust reference containing tools/owned_game and tools/asset_pipeline')
    p.add_argument('--out', type=Path, default=Path('private/mission-data/dlc'))
    a = p.parse_args()
    repo = HERE.parents[1]
    out = a.out.resolve()
    if not out.is_relative_to(repo / 'private'):
        raise ValueError('Game-derived exports must stay under the checkout private/ directory')
    with tempfile.TemporaryDirectory() as scratch:
        c = export.Catalog(a.data.resolve(), Path(scratch), a.reference_root.resolve(), None)
        schema = [c.dbroot / ('skaterschema' + ext) for ext in ('.vlt', '.bin')]
        BigArchive = c.big_module.BigArchive
        summary = []
        for big in sorted(a.dlc.resolve().glob('*/*.big')):
            package = big.parent.name
            dest = out / package
            dest.mkdir(parents=True, exist_ok=True)
            archive = BigArchive(big)
            info = {'package': package, 'archive': big.name, 'size': big.stat().st_size, 'sha256': export.sha(big.read_bytes()),
                    'worlds': sorted({e.path.split('/')[4] for e in archive.entries if e.path.startswith('data/content/world/stream/') and e.path.count('/') >= 5})}
            db = [e for e in archive.entries if e.path.startswith('data/db/')]
            if any(e.path.endswith('.vlt') for e in db):
                raw = dest / 'raw/db'
                for e in db:
                    target = raw / e.path
                    target.parent.mkdir(parents=True, exist_ok=True)
                    target.write_bytes(archive.read(e))
                for f in schema:  # the package's vaults hold collections only; their classes are the base game's
                    (raw / 'data/db' / f.name).write_bytes(f.read_bytes())
                names = set()
                for report in (raw / 'data/db').rglob('*summaryreport.txt'):
                    for cls, key in re.findall(r'/([^/\r\n]+)\.class/([^\r\n]+)\.xml', report.read_text(encoding='utf-8', errors='replace')):
                        names.update((cls, key))
                for binary in (raw / 'data/db').rglob('*.bin'):
                    names.update(export.ascii_strings(binary.read_bytes()))
                for s in sorted(names):
                    if s and s.isascii():
                        c.lookup.setdefault(c.hash(s), s)
                c.rows, c.vaults, c.errors, c._heaps = [], [], [], {}
                c.raw_root, c.dbroot, c.output = raw, raw / 'data/db', dest
                c.parse_vaults()
                c.finalize()
                info.update(collections=len(c.rows), vaults=len(c.vaults), errors=c.errors)
            # English strings: the package's own LANGUAGE_English_* chunks with its histogram.
            english = [e for e in archive.entries if '/languages/english/' in e.path.lower()]
            histogram = next((archive.read(e) for e in english if 'histogram' in e.path.lower()), None)
            strings = {}
            if histogram:
                for e in english:
                    data = archive.read(e)
                    if 'histogram' not in e.path.lower() and data[:4] == b'\0\x90\x03\0':
                        strings.update({f'{k:08X}': v for k, v in export.read_localization(data, histogram).items()})
            export.dump(dest / 'localization-english.json', strings)
            # Locators, keyed by the stream (world) folder they belong to.
            locators = []
            for e in archive.entries:
                parts = e.path.split('/')
                if e.path.startswith('data/content/global_locators/') and len(parts) >= 6:
                    district = parts[4]
                elif e.path.startswith('data/content/world/stream/') and e.path.endswith('.loc') and len(parts) >= 6:
                    district = parts[4]
                else:
                    continue
                data = archive.read(e)
                if e.path.endswith('.loc'):
                    for name, matrix in loc_records(data.decode('utf-8', errors='replace')):
                        locators.append({'locator': name, 'matrix': matrix, 'position': matrix[3][:3], 'district': district, 'source': e.path})
                elif e.path.endswith('.rx2') and data[:7] == b'\x89RW4xb2':
                    for record in export.location_records(data):
                        locators.append({**record, 'district': district, 'source': e.path})
            # The same locator is usually in the global .rx2, its .loc twin and the stream's _Sim.loc with one transform: keep one copy
            # (the .rx2 one, as the base export reads global_locators .rx2). Differing transforms are all kept (ambiguous for readers).
            locators.sort(key=lambda v: not v['source'].endswith('.rx2'))
            unique, seen = [], set()
            for v in locators:
                key = (v['district'].lower(), v['locator'].lower(), tuple(round(x, 4) for row in v['matrix'] for x in row))
                if key not in seen:
                    seen.add(key)
                    unique.append(v)
            locators = unique
            export.dump(dest / 'locators.json', locators)
            info.update(strings=len(strings), locators=len(locators))
            export.dump(dest / 'package.json', info)
            summary.append(info)
            print(json.dumps({k: v for k, v in info.items() if k != 'errors'}), flush=True)
        export.dump(out / 'summary.json', summary)
    return 1 if any(s.get('errors') for s in summary) else 0


if __name__ == '__main__':
    raise SystemExit(main())
