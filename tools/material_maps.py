#!/usr/bin/env python3
"""Pack owned skater/board shading data into a private S3MATX01 sidecar.
Usage: python material_maps.py NEW_OUT NORMALS_DIR NATIVE_SPECULAR_DIR CHARACTER_LIGHTING.json SKY.json

Entries are keyed by bundle material name ("Retail_<Slot>"), raw RGBA8:
  kind 1  <Slot>_normal.png            tangent-space normal map (xy used)
  kind 2  <Slot>_specular.png          native character specular mask (r used)
  kind 3  68x1 parameter strip, one little-endian float per texel:
          0..35  the material's nine native character parameter rows
          36     1.0 for the hair family, else 0.0
          37..40 authored sun direction xyz + retail scene exposure 2.5
          41..67 default SH, nine RGB terms
Character rows/SH come from the existing character-lighting export and the sun
from the map's native sky export (both owned-asset derived, not hand tuned)."""
import json, struct, sys
from pathlib import Path
from PIL import Image
out, normals, speculars, lighting_path, sky_path = map(Path, sys.argv[1:6])
if out.exists(): raise SystemExit('Refusing existing output')
lighting = json.loads(lighting_path.read_text())
sun = json.loads(sky_path.read_text())['environment']['sun_direction']
entries = []
for path in sorted(normals.glob('*_normal.png')):
    entries.append(('Retail_' + path.stem[:-len('_normal')], 1, Image.open(path).convert('RGBA')))
for path in sorted(speculars.glob('*_specular.png')):
    entries.append(('Retail_' + path.stem[:-len('_specular')], 2, Image.open(path).convert('RGBA')))
hair = {'character.hair', 'character.hair_ropa', 'character.default_hair', 'character.default_hair_ropa'}
for name, material in sorted(lighting['materials'].items()):
    rows = [x for row in material['params'][:9] for x in row]
    if len(rows) != 36: raise SystemExit('Expected nine parameter rows for ' + name)
    floats = rows + [1.0 if material['shader'] in hair else 0.0] + list(sun) + [2.5]
    floats += [x for term in lighting['default_sh'] for x in term]
    raw = b''.join(struct.pack('<f', x) for x in floats)
    entries.append((name, 3, Image.frombytes('RGBA', (len(floats), 1), raw)))
with out.open('wb') as f:
    f.write(b'S3MATX01' + struct.pack('<I', len(entries)))
    for name, kind, image in entries:
        raw = name.encode('utf-8'); rgba = image.tobytes()
        f.write(struct.pack('<H', len(raw)) + raw + struct.pack('<IIII', kind, image.width, image.height, len(rgba)) + rgba)
print('MATERIAL_MAPS', len(entries), 'entries; sun', sun)
