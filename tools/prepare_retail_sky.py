#!/usr/bin/env python3
"""Pack an existing owned native-skies export into a private sky mesh bundle.

Usage: python -B tools/prepare_retail_sky.py University.json private/retail-sky/University.s3skater
Geometry, index order and texels come from that export. V/row flips match the
existing converted world layout; the native fetch bridge restores original UVs.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct


def pack(source, output):
    if 'private' not in {p.lower() for p in output.resolve().parts}:
        raise ValueError('Game-derived sky bundles must stay in private/')
    if output.exists():
        raise ValueError('Refusing to overwrite existing sky bundle')
    data = json.loads(source.read_text())
    positions, uvs, indices = data['positions'], data['uvs'], data['indices']
    if not positions or len(positions) != len(uvs) or len(indices) % 3:
        raise ValueError('Invalid sky geometry counts')
    if any(len(p) != 3 or not all(math.isfinite(v) for v in p) for p in positions):
        raise ValueError('Invalid sky position')
    if any(len(uv) != 2 or not all(math.isfinite(v) for v in uv) for uv in uvs):
        raise ValueError('Invalid sky UV')
    if any(type(i) is not int or not 0 <= i < len(positions) for i in indices):
        raise ValueError('Sky index outside geometry')
    textures = []
    for suffix, width, height in [('', data['width'], data['height']),
                                 ('.sun', data['sun_width'], data['sun_height'])]:
        path = source.with_name(source.stem + suffix + '.rgba')
        rgba = path.read_bytes()
        if width <= 0 or height <= 0 or len(rgba) != width * height * 4:
            raise ValueError('Invalid sky texture dimensions')
        flipped = b''.join(rgba[y*width*4:(y+1)*width*4] for y in reversed(range(height)))
        textures.append((source.stem + suffix, width, height, flipped))
    def string(value):
        raw = value.encode('utf8')
        return struct.pack('<H', len(raw)) + raw
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open('xb') as out:
        out.write(b'S3SKTR01' + struct.pack('<4I', len(positions), len(indices), 1, 2))
        for p, uv in zip(positions, uvs):
            out.write(struct.pack('<10fI2f4b', *p, 0, 0, 0, uv[0], 1-uv[1], 0, 0, 1, 0, 0, 0, 0, 0, 0))
        out.write(struct.pack('<' + 'I'*len(indices), *indices))
        out.write(string('RetailSky') + struct.pack('<IIf', 1, 0, .5))
        for name, width, height, rgba in textures:
            out.write(string(name) + struct.pack('<III', width, height, len(rgba)) + rgba)
    print(f'SKY {len(positions)} vertices, {len(indices)//3} triangles; SHA256 {hashlib.sha256(output.read_bytes()).hexdigest()}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    pack(args.source, args.output)
