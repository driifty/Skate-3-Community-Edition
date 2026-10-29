#!/usr/bin/env python3
"""Convert the pro skaters of marquee.big to skinned S3SKTR bundles for the Free Play skater picker.

Read-only on the game data. Uses the old recomp project's pipeline (--setup-source) for recipe -> character.glb
(native_roster.prepare) and this repo's tools/glb_to_skater.py --skinned-character for the viewer bundle.
Output: private/npcs/pros/<recipe>.s3skater. Reads recipe names from private/menu/skater-roster.txt.
"""
import argparse, json, subprocess, sys
from pathlib import Path

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[1])
    ap.add_argument('--only', default='')
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source))
    from tools.asset_pipeline import native_roster as nr
    keys = [l.split('|')[0] for l in (a.repo / 'private/menu/skater-roster.txt').read_text(encoding='utf-8').splitlines() if l]
    if a.only:
        keys = [k for k in keys if k in a.only.split(',')]
    nr.roster = lambda rows: [{'key': k, 'recipe': k, 'name': k.replace('_', ' ').title(), 'category': 'Pro', 'animation_style': 'Aggressive'} for k in keys]
    out = a.repo / 'private/npcs/pros'
    lib = out / 'library'
    lib.mkdir(parents=True, exist_ok=True)
    report = nr.prepare(a.game_root, a.repo, lib, a.repo / 'private/npcs/skater-collections.json', out / 'work', only=set(keys), report_path=out / 'report.json')
    for row in report:
        if row['status'] != 'ready':
            print('SKIP', row['key'], row.get('error'))
            continue
        glb = lib / 'entries' / row['id'] / 'character.glb'
        target = out / f"{row['key']}.s3skater"
        subprocess.run([sys.executable, '-B', str(a.repo / 'tools/glb_to_skater.py'), str(glb), str(target), '--skinned-character', '--native-frames',
                        '--rx2-model-root', str(out / 'work' / row['key'] / 'models'), '--rx2-parser-dir', str(a.setup_source / 'tools/vendor/skate3_anim')], check=True)

if __name__ == '__main__':
    main()
