#!/usr/bin/env python3
"""Convert the nine A.I. skater actors (marquee.big recipes ai_skater_01..09) to skinned S3SKTR06 bundles.

The A.I. skaters are ordinary marquee character recipes (same slots/skeleton as the pros: Arm, Torso, Pants, Feet, Hair/Rostral,
Organ, ...), so they go through exactly the pro pipeline: the old project's native_roster.prepare (recipe -> character.glb) and
tools/glb_to_skater.py --skinned-character --native-frames, here via tools/cas/convert_fingers.py (the variant main.cpp prefers
for pros: the 69-joint rig with the finger bones driven by the CAS_STAND tracks). Their SkateBoard slot is NOT part of the
character bundle (glb_to_skater drops Retail_Skate* parts); the board of an A.I. skater is the usual board assembly.

  <out>/<recipe>.s3skater      (default <repo>/private/livingworld/aiskaters; work/ and library/ caches below it, all untracked)
  <out>/manifest.json          counts, materials, texture sizes, bounds, joint count per skater

  python -B tools/livingworld/convert_aiskaters.py --setup-source "<recomp root>" --game-root "<...>/skate 3 data/game"
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import validate_bundles as vb  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path, help='the folder that contains data/')
    ap.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument('--out', type=Path, default=None)
    ap.add_argument('--only', default='')
    ap.add_argument('--skip-convert', action='store_true', help='only rebuild manifest.json from existing bundles')
    a = ap.parse_args()
    out = a.out or a.repo / 'private' / 'livingworld' / 'aiskaters'
    roster = json.loads((a.repo / 'private' / 'menu' / 'skater-roster.json').read_text(encoding='utf-8'))
    keys = [s['recipe'] for s in roster['ai_skaters']]
    if a.only:
        keys = [k for k in keys if k in a.only.split(',')]
    if not a.skip_convert:
        cmd = [sys.executable, '-B', str(a.repo / 'tools' / 'cas' / 'convert_fingers.py'), '--setup-source', str(a.setup_source),
               '--game-root', str(a.game_root), '--repo', str(a.repo), '--only', ','.join(keys), '--out', str(out), '--derive-missing-frames']
        print(' '.join(cmd), flush=True)
        subprocess.run(cmd)  # a failed skater is reported below (manifest 'failed')
    manifest, failed = [], []
    for k in keys:
        f = out / ('%s.s3skater' % k)
        try:
            b = vb.load(f)
            s = vb.summarize(b)
            s.update({'recipe': k, 'joint_names_sample': b['skin']['names'][:8]})
            manifest.append(s)
        except Exception as e:  # noqa: BLE001
            failed.append({'recipe': k, 'error': str(e)})
    (out / 'manifest.json').write_text(json.dumps({'source': 'content/marquee.big recipe/marquee/ai_skater_NN.xml', 'count': len(manifest), 'failed': failed, 'skaters': manifest}, indent=1))
    for s in manifest:
        print('%-14s %s v=%d t=%d joints=%d mats=%d tex=%d %s' % (s['recipe'], s['magic'], s['vertices'], s['triangles'], s['joints'], len(s['materials']), len(s['textures']), s['textures'][:3]))
    print('%d ai skater bundle(s), %d failed' % (len(manifest), len(failed)))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
