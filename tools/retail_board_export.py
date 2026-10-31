#!/usr/bin/env python3
"""Export owned Xbox CAS board assets using the unchanged reference decoders.

No game bytes ship with this tool. Outputs one S3SKTR03 rigid-skinned bundle
with retail bone bind frames and physics_skeleton settings. The board-only
viewer adapts native pose equations; this is not the full animation worker.
"""
import argparse
import hashlib
import importlib
import json
import struct
import sys
import subprocess
import re
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference-root', type=Path, required=True)
    parser.add_argument('--game-data', type=Path, required=True, help='owned Xbox data folder')
    parser.add_argument('--output', type=Path, required=True, help='ignored private output directory')
    parser.add_argument('--attrib-dump', type=Path, required=True, help='built skate3_physics_attrib_dump executable')
    args = parser.parse_args()
    reference = args.reference_root.resolve()
    sys.path[:0] = [str(reference), str(reference / 'tools'), str(reference / 'tools/vendor/skate3_anim')]
    from owned_game.big import BigArchive
    import rx2_skeleton
    from tools.asset_pipeline.vlt import hash64
    from PIL import Image
    extractor = importlib.import_module('extract_default_skater')
    manifest = json.loads((reference / 'tools/default_skater_retail_manifest.json').read_text())
    archive = BigArchive(args.game_data / 'content/createacharacter.big')
    misc = BigArchive(args.game_data / 'big/miscload.big')
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    report = {'schema': 1, 'source': str(archive.path), 'models': {}, 'textures': {},
              'binding': 'INFERRED rigid rest-relative, not native skeleton output', 'parts': []}
    def extract(archive, suffix, expected, destination):
        matches = [e for e in archive.entries if e.path.lower().endswith(suffix.lower())]
        if len(matches) != 1:
            raise ValueError(f'Expected one archive entry: {suffix}, found {len(matches)}')
        data = archive.read(matches[0])
        digest = hashlib.sha256(data).hexdigest().upper()
        if digest != expected:
            raise ValueError(f'Hash mismatch for {suffix}: {digest}')
        destination.write_bytes(data)
        return digest
    recipe = output / 'SavedRecipeFallbackMale.bin'
    extract(misc, 'data/cacrecipes/SavedRecipeFallbackMale.bin', manifest['preset']['recipe_sha256'], recipe)
    parsed = extractor.parse_fallback_recipe(recipe, manifest['preset']['payload_offset'])
    extractor.assert_recipe(parsed, manifest)
    texture_decoder = extractor.import_rx2_parser(reference / 'tools/vendor/utt')
    # Physical order is front -X/+X, rear -X/+X, front/rear trucks, deck.
    # Map by authored side/axle, rather than assuming Left means physical index 0.
    bindings = {'right_wheelfront': 0, 'left_wheelfront': 1,
                'right_wheelback': 2, 'left_wheelback': 3,
                'truck_front': 4, 'truck_back': 5, 'skateboard_root': 6}
    triangles = []
    owners = []
    cross_body_triangles = 0
    root_position = None
    materials, textures = [], []
    bind_matrices = [None] * 7
    for component in manifest['components']:
        slot = component['slot']
        if not slot.startswith('Skate'):
            continue
        mid = component['model_id']
        path = output / f'{slot}.rx2'
        report['models'][slot] = extract(archive, f'/{slot}/0x{mid}.rx2', manifest['model_sha256'][mid], path)
        model = rx2_skeleton.parse_rx2(str(path))
        if slot == 'SkateBoard':
            root_position = next(b['bind_pos'] for b in model['bones'] if b['name'].lower() == 'skateboard_root')
            report['board_root_bind_translation'] = root_position
        if root_position is None:
            raise ValueError('Deck root must be resolved first')
        for bone in model['bones']:
            owner = bindings.get(bone['name'].lower())
            if owner is None:
                continue
            matrix = [list(column) for column in bone['bind_matrix']]
            for axis in range(3):
                matrix[3][axis] -= root_position[axis]
            bind_matrices[owner] = [v for column in matrix for v in column]
        tid = component['textures']['diffuse']
        texture_path = output / f'{tid}.rx2'
        report['textures'][tid] = extract(archive, f'/0x{tid}.rx2', manifest['texture_sha256'][tid], texture_path)
        png = output / f'{slot}.png'
        extractor.decode_texture(texture_decoder, texture_path, png)
        image = Image.open(png).convert('RGBA')
        textures.append((slot, image))
        materials.append((f'Retail_{slot}', len(textures), 0, .5))
        bones = {b['index']: b['name'].lower() for b in model['bones']}
        for mesh in model['meshes']:
            vertex_parts = []
            for bones_used, weights in zip(mesh['skin_bones'], mesh['skin_weights']):
                active = [(bone, weight) for bone, weight in zip(bones_used, weights) if weight != 0]
                if len(active) != 1 or active[0][1] != 1:
                    raise ValueError('Non-rigid skin requires native skinning; refusing to approximate')
                vertex_parts.append(bindings[bones[active[0][0]]])
            for offset in range(0, len(mesh['indices']), 3):
                triangle = mesh['indices'][offset:offset + 3]
                if len(triangle) != 3:
                    raise ValueError('Incomplete triangle')
                if len({vertex_parts[i] for i in triangle}) != 1:
                    cross_body_triangles += 1
                vertices = []
                for i in triangle:
                    position = [mesh['positions'][i][a] - root_position[a] for a in range(3)]
                    # the second UV set (the deck's decal chart: CAS stamps, i_customGraphic) in the vertex's secondary-UV slot
                    secondary = mesh['uvs2'][i] if 'uvs2' in mesh else (0.0, 0.0)
                    vertices.append((position, mesh['normals'][i], mesh['uvs'][i], secondary, len(materials)))
                    owners.append(vertex_parts[i])
                triangles.append(vertices)
    if set(owners) != set(range(7)):
        raise ValueError('Missing rigid board body')
    path = output / 'board.s3skater'
    temporary = output / 'board.s3skater.tmp'
    with temporary.open('wb') as stream:
        count = len(triangles) * 3
        stream.write(struct.pack('<8sIIII', b'S3SKTR03', count, count, len(materials), len(textures)))
        for triangle in triangles:
            for p, n, uv, secondary, material in triangle:
                stream.write(struct.pack('<10fI2f4b', *p, *n, *uv, *secondary, material, 0, 0, 0, 0, 0, 0))
        stream.write(struct.pack(f'<{count}I', *range(count)))
        for name, albedo, alpha, cutoff in materials:
            encoded = name.encode()
            stream.write(struct.pack('<H', len(encoded)) + encoded + struct.pack('<IIf', albedo, alpha, cutoff))
        for name, image in textures:
            encoded = name.encode()
            pixels = image.tobytes()
            stream.write(struct.pack('<H', len(encoded)) + encoded + struct.pack('<III', *image.size, len(pixels)) + pixels)
        stream.write(bytes(owners))
        for matrix in bind_matrices:
            if matrix is None:
                raise ValueError('Missing retail bone bind matrix')
            stream.write(struct.pack('<16f', *matrix))
        dump = subprocess.check_output([str(args.attrib_dump.resolve()), str(args.game_data / 'big/db.big'), 'physics_skeleton'], text=True)
        settings = {}
        for name in ['TruckTiltScalar', 'TruckTiltMaxAngle', 'TruckTiltWobbleScalar', 'TruckDisplacementMax']:
            match = re.search(r'Hash_%016X[^\n]*u32=([0-9a-fA-F]{8})' % hash64(name), dump)
            if not match:
                raise ValueError(f'Missing owned physics_skeleton/default.{name}')
            word = int(match[1], 16)
            stream.write(struct.pack('<I', word))
            settings[name] = {'word': '%08x' % word, 'float': struct.unpack('<f', struct.pack('<I', word))[0]}
        report['pose_settings'] = settings
        report['binding'] = 'Recovered bone bind matrices and native board-pose equations; host float presentation arithmetic'
    temporary.replace(path)
    report['parts'] = [{'body': i, 'vertices': owners.count(i)} for i in range(7)]
    report['triangles'] = len(triangles)
    report['cross_body_triangles'] = cross_body_triangles
    report['bundle_sha256'] = hashlib.sha256(path.read_bytes()).hexdigest()
    report['bone_bindings'] = bindings
    (output / 'provenance.json').write_text(json.dumps(report, indent=2) + '\n')
    print(f'RETAIL_BOARD_OK parts=7 triangles={len(triangles)} cross_body={cross_body_triangles} root={root_position}')


if __name__ == '__main__':
    main()
