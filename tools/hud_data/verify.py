#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Verify a completed local HUD export against its preserved source manifest."""
import argparse
import hashlib
import json
from pathlib import Path
import sqlite3


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('export', type=Path)
    args = parser.parse_args()
    root = args.export.resolve()
    read = lambda name: json.loads((root / name).read_text(encoding='utf-8'))
    summary = read('summary.json')
    assert not summary['errors'], summary['errors']
    sources = read('source-files.json')
    for item in sources:
        raw = (root / 'raw' / item['path']).read_bytes()
        assert len(raw) == item['bytes'], item['path']
        assert hashlib.sha256(raw).hexdigest() == item['sha256'], item['path']
    textures = read('texture-index.json')
    assert len(textures) == summary['decoded_pngs']
    for texture in textures:
        assert (root / texture['png']).is_file(), texture
    proofs = read('texture-validation.json')
    assert len(proofs) == len(textures) and all(p['match'] for p in proofs)
    checks = read('native-validation.json')
    assert all(not p['differences'] for p in checks)
    tricks = read('tricks.json')
    joined = [t for t in tricks if t['enum_id'] is not None]
    assert all(t['enum_id'] == t['vlt_id'] for t in joined)
    with sqlite3.connect(root / 'hud-data.sqlite') as db:
        assert db.execute('PRAGMA integrity_check').fetchone()[0] == 'ok'
        for table, count in [('movies', summary['movies_including_imports']), ('tricks', len(tricks)), ('hud_states', summary['hud_states']), ('textures', len(textures)), ('callbacks',summary['literal_call_sites'])]:
            assert db.execute('SELECT COUNT(*) FROM ' + table).fetchone()[0] == count, table
    print(f'PASS: {len(sources)} source hashes, {len(textures)} texture records, {len(checks)} native checks, {len(joined)} XEX/VLT joins; SQLite integrity/counts OK')


if __name__ == '__main__':
    main()
