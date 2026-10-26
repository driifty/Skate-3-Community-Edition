"""Convert the stock physics-skeletons.json (PHYS_TPOSE bone records copied from
the animation bank by the Skate 3 Rust tooling) into a plain text table for
skate3_skater_profile. Words are copied unchanged (raw big-endian float bits).
Usage: python phys_tpose_from_json.py PHYSICS_SKELETONS_JSON NEW_OUT"""
import json, sys
from pathlib import Path
src, out = Path(sys.argv[1]), Path(sys.argv[2])
if out.exists(): raise SystemExit('Refusing existing output')
data = json.loads(src.read_text())
skeleton = next(s for s in data['skeletons'] if s['name'] == 'PHYS_TPOSE')
if len(skeleton['bones']) != 24: raise SystemExit('PHYS_TPOSE must have 24 bones')
lines = ['S3BONES1 %s %d' % (data['source_sha256'], skeleton['source_offset'])]
for b in skeleton['bones']:
    if len(b['words']) != 28 or not b['name'].replace('_', '').isalnum(): raise SystemExit('Bad bone record ' + b['name'])
    lines.append('BONE %s %d %s' % (b['name'], b['source_offset'], ' '.join('%08x' % w for w in b['words'])))
out.write_text('\n'.join(lines) + '\n')
print('Wrote %d PHYS_TPOSE bones' % len(skeleton['bones']))
