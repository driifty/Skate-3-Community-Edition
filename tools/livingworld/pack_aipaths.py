#!/usr/bin/env python3
"""Pack a district's AI skater paths (record type 0x00EB0014, decoded by the living world data extractor into
private/livingworld/<District>.aipaths.json) into the compact binary the deck viewer loads
(tools/deck_viewer/living_world.hpp, AiPaths::load).

Read-only on the JSON. Output (little-endian):
  magic "S3AIPTH2", u32 path_count, then per path:
    u32 node_count, f32 aabb_min[3], f32 aabb_max[3], then per node (66 bytes):
      f32 x, y, z            world metres
      f32 dx, dy, dz         velocity, metres per frame (60 fps)
      f32 bq[4], sq[4]       board / skater orientation quaternion (x, y, z, w; local +Z forward, +Y up)
      u16 frames             frames since the previous node
      u8  event              0 none, 1 trick, 2 event, 4 ext_event
      u8  flags              bit0 mirrored board, bit2 airborne, bit3 off-board (the JSON's node flags)
      i16 trick_type         the node's ext trick_type (scorable table index), -1 none
      u16 width              corridor half-width (width_a) in 1/50 m
      u8  trick_class        the scorable's trick class (TU3 scorable table 0x820862A8 entry +16, from the JSON "tricks"
                             table): 1 ollie / nollie, 2 flip / shuvit, 4 grab, 5 grind, 6 handplant, 8 manual,
                             9 powerslide, 11 revert, ...; 0 none
      u8  trick_variant      bit7: nollie (the scorable name is "nollie" or starts "n_"); low bits, grabs only: 0 backside,
                             1 frontside, 2 mute, 3 nose, 4 tail, 5 stale, 6 seatbelt, 127 ground grab ("gnd_")
(S3AIPTH1 files, without the last two bytes, still load.)
"""
import argparse
import json
import struct
from pathlib import Path


GRAB_KINDS = (('gnd_', 127), ('seatbelt', 6), ('stale', 5), ('tail', 4), ('nose', 3), ('mute', 2), ('fs', 1), ('bs', 0))


def trick_bytes(tricks, trick):
    entry = tricks.get(str(trick))
    if entry is None:
        return 0, 0
    name, cls = entry['name'], int(entry['class'])
    variant = 0x80 if name == 'nollie' or name.startswith('n_') else 0
    if cls == 4:
        variant |= next((kind for prefix, kind in GRAB_KINDS if name.startswith(prefix) or prefix in name), 0)
    return cls & 0xFF, variant


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--district', default='University')
    ap.add_argument('--root', type=Path, default=Path('private/livingworld'))
    a = ap.parse_args()
    src = a.root / f'{a.district}.aipaths.json'
    dst = a.root / f'{a.district}.s3aipath'
    d = json.loads(src.read_text())
    fields = d['node_fields']
    col = {name: i for i, name in enumerate(fields)}
    ext_col = {name: i for i, name in enumerate(d['ext_fields'])}
    paths = [p for record in d['records'] for p in record['paths']]
    tricks = d['summary'].get('tricks', {})
    out = bytearray(b'S3AIPTH2' + struct.pack('<I', len(paths)))
    nodes_total = 0
    for p in paths:
        nodes = p['nodes']
        ext = p.get('ext', [])
        out += struct.pack('<I6f', len(nodes), *p['aabb_min'], *p['aabb_max'])
        for n in nodes:
            e = int(n[col['ext']])
            trick = int(ext[e][ext_col['trick_type']]) if 0 <= e < len(ext) else -1
            out += struct.pack('<14fHBBhHBB',
                               *(float(n[col[k]]) for k in ('x', 'y', 'z', 'dx', 'dy', 'dz', 'bqx', 'bqy', 'bqz', 'bqw', 'sqx', 'sqy', 'sqz', 'sqw')),
                               min(int(n[col['frames']]), 65535), int(n[col['event']]) & 0xFF, int(n[col['flags']]) & 0xFF,
                               max(-32768, min(32767, trick)), min(int(n[col['width_a']]), 65535), *trick_bytes(tricks, trick))
        nodes_total += len(nodes)
    dst.write_bytes(bytes(out))
    print(f'AIPATHS {dst} paths={len(paths)} nodes={nodes_total} bytes={len(out)}')


if __name__ == '__main__':
    main()
