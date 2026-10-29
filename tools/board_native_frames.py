#!/usr/bin/env python3
"""Attach the original RX2 tangent/binormal streams to an S3SKTR03 board bundle.

The retail board materials (character.shift / character.default_skateboard /
character.default_cloth) run character vertex programs; cacstamp_shift_defaultVS
fetches TANGENT and BINORMAL and publishes T, B and cross(T,B) as the normal
(its NORMAL element is not fetched). S3SKTR03 keeps only a normal, so the
renderer had to rebuild T/B from UVs (int8, with a handedness sign). This tool
writes S3SKTR07: the unchanged S3SKTR03 payload whose vertices use the S3SKTR05
frame layout (normal slot = authored T, decal_uv = B.xy, the final four bytes =
float B.z, full precision). No game bytes ship with this tool.

Every corner is matched to its RX2 source before the frame is attached: the
same component/mesh/triangle order as tools/retail_board_export.py, and the
float32 position (minus the Skateboard_Root bind translation), normal and UV
must be bit-identical, otherwise the tool refuses. Output and provenance stay
in ignored private storage; the output must be a new file.

  python -B tools/board_native_frames.py private/retail-board/board.s3skater NEW.s3skater
    --rx2-model-root <installed assets>/private/stock/data/content/createacharacter/model/cas_db
    --rx2-parser-dir "../skate 3 recomp/tools/vendor/skate3_anim"
"""
import argparse
import hashlib
import json
import pathlib
import struct
import sys

VERTEX = struct.Struct('<10fI2f4b')   # S3SKTR03 wire vertex (56 bytes)
FRAMED = struct.Struct('<10fI3f')     # S3SKTR05/06 frame layout, same 56 bytes


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('input', type=pathlib.Path, help='existing S3SKTR03 board bundle')
    parser.add_argument('output', type=pathlib.Path, help='new S3SKTR07 bundle (refuses an existing file)')
    parser.add_argument('--rx2-model-root', type=pathlib.Path, required=True, help='owned cas_db folder, one <Slot>/*.rx2 per board part')
    parser.add_argument('--rx2-parser-dir', type=pathlib.Path, required=True, help='read-only directory containing rx2_skeleton.py')
    args = parser.parse_args()
    if args.output.exists():
        raise SystemExit('Refusing existing output')
    sys.path.insert(0, str(args.rx2_parser_dir.resolve()))
    import rx2_skeleton

    data = args.input.read_bytes()
    magic, vertex_count, index_count, material_count, texture_count = struct.unpack_from('<8sIIII', data, 0)
    if magic != b'S3SKTR03':
        raise SystemExit('Input must be an S3SKTR03 board bundle')
    vertices_at = 24
    tail_at = vertices_at + vertex_count * VERTEX.size
    vertices = [list(VERTEX.unpack_from(data, vertices_at + i * VERTEX.size)) for i in range(vertex_count)]
    at = tail_at + index_count * 4
    materials = []
    for _ in range(material_count):
        length = struct.unpack_from('<H', data, at)[0]
        materials.append(data[at + 2:at + 2 + length].decode())
        at += 2 + length + 12
    if not materials or not all(m.startswith('Retail_Skate') for m in materials):
        raise SystemExit('Input is not a retail board bundle')

    report = {'schema': 1, 'input': str(args.input), 'input_sha256': hashlib.sha256(data).hexdigest(), 'sources': {},
              'layout': 'S3SKTR07 = S3SKTR03 payload; vertex normal slot = RX2 TANGENT, decal_uv/last float = RX2 BINORMAL',
              'binding': 'RECOVERED streams; N = cross(T,B) as published by the original character VS'}
    root = None
    cursor = 0
    for material_index, name in enumerate(materials, start=1):
        slot = name.removeprefix('Retail_')
        sources = sorted((args.rx2_model_root / slot).glob('*.rx2'))
        if len(sources) != 1:
            raise SystemExit(f'{slot}: expected one explicit RX2 source, got {len(sources)}')
        report['sources'][slot] = {'file': sources[0].name, 'sha256': hashlib.sha256(sources[0].read_bytes()).hexdigest().upper()}
        model = rx2_skeleton.parse_rx2(str(sources[0]))
        if slot == 'SkateBoard':
            root = next(b['bind_pos'] for b in model['bones'] if b['name'].lower() == 'skateboard_root')
            report['board_root_bind_translation'] = list(root)
        if root is None:
            raise SystemExit('Deck root must be resolved first (SkateBoard material first)')
        for mesh_index, mesh in enumerate(model['meshes']):
            tangents, binormals = mesh.get('tangents'), mesh.get('binormals')
            positions, indices = mesh['positions'], mesh['indices']
            if not tangents or not binormals or len(tangents) != len(positions) or len(binormals) != len(positions):
                raise SystemExit(f'{slot} mesh {mesh_index}: missing authored tangent/binormal streams')
            for offset in range(0, len(indices) - len(indices) % 3, 3):
                for i in indices[offset:offset + 3]:
                    if cursor >= vertex_count:
                        raise SystemExit('Bundle has fewer corners than the RX2 sources')
                    v = vertices[cursor]
                    expected = VERTEX.pack(*[positions[i][a] - root[a] for a in range(3)], *mesh['normals'][i], *mesh['uvs'][i],
                                           v[8], v[9], material_index, v[11], v[12], *v[13:17])
                    if expected != VERTEX.pack(*v):
                        raise SystemExit(f'{slot} mesh {mesh_index} corner {cursor}: position/normal/UV/material mismatch; refusing')
                    v[3:6] = tangents[i]
                    v[11:14] = binormals[i]
                    cursor += 1
    if cursor != vertex_count:
        raise SystemExit('Bundle has more corners than the RX2 sources')
    framed = b''.join(FRAMED.pack(*v[0:10], v[10], *v[11:14]) for v in vertices)
    for v in vertices:
        if not all(map(lambda x: x == x and abs(x) != float('inf'), v[3:6] + v[11:14])):
            raise SystemExit('Non-finite authored frame')
    out = b'S3SKTR07' + data[8:vertices_at] + framed + data[tail_at:]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    temporary = args.output.with_suffix(args.output.suffix + '.tmp')
    temporary.write_bytes(out)
    temporary.replace(args.output)
    report['output_sha256'] = hashlib.sha256(out).hexdigest()
    report['corners'] = vertex_count
    args.output.with_suffix('.provenance.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'BOARD_NATIVE_FRAMES_OK corners={vertex_count} materials={len(materials)} sha256={report["output_sha256"]}')


if __name__ == '__main__':
    main()
