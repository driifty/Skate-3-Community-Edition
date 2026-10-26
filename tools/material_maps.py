#!/usr/bin/env python3
"""Pack owned per-part normal/roughness maps into a private S3MATX01 sidecar.
Usage: python material_maps.py MATERIALS_DIR NEW_OUT
Files named <Slot>_normal.png / <Slot>_roughness.png become entries for the
bundle material "Retail_<Slot>" (kind 1 normal, 2 roughness), raw RGBA8."""
import struct, sys
from pathlib import Path
from PIL import Image
src, out = Path(sys.argv[1]), Path(sys.argv[2])
if out.exists(): raise SystemExit('Refusing existing output')
entries = []
for path in sorted(src.glob('*.png')):
    stem = path.stem
    for suffix, kind in (('_normal', 1), ('_roughness', 2)):
        if stem.endswith(suffix):
            image = Image.open(path).convert('RGBA')
            entries.append(('Retail_' + stem[:-len(suffix)], kind, image))
with out.open('wb') as f:
    f.write(b'S3MATX01' + struct.pack('<I', len(entries)))
    for name, kind, image in entries:
        raw = name.encode('utf-8'); rgba = image.tobytes()
        f.write(struct.pack('<H', len(raw)) + raw + struct.pack('<IIII', kind, image.width, image.height, len(rgba)) + rgba)
print('MATERIAL_MAPS', len(entries), 'entries:', ', '.join(f'{n}:{k}' for n, k, _ in entries))
