"""Build private articulated marquee boards from original seven-bone RX2s.

Preserves original geometry, texture and tangent frames. Reuses the already
recovered global physics_skeleton settings from an existing original board.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--setup-source', type=Path, required=True)
    ap.add_argument('--inputs', type=Path, required=True)
    ap.add_argument('--settings-board', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    a = ap.parse_args()
    if 'private' not in a.out.resolve().parts:
        raise ValueError('Owned board export must stay private')
    sys.path.insert(0, str(a.setup_source / 'tools/vendor/skate3_anim'))
    import rx2_skeleton
    from PIL import Image
    data = json.loads(a.inputs.read_text())
    board = [m for m in data['materials'] if m['slot'].startswith('Skate')]
    bindings = dict(right_wheelfront=0, left_wheelfront=1, right_wheelback=2,
                    left_wheelback=3, truck_front=4, truck_back=5, skateboard_root=6)
    vertices, owners, matrices, textures, sources, skins = [], [], [None]*7, [], [], []
    root = None
    for material in sorted(board, key=lambda m: m['slot'] != 'SkateBoard'):
        path = Path(material['source']['rx2'])
        if hashlib.sha256(path.read_bytes()).hexdigest() != material['source']['rx2_sha256']:
            raise ValueError('RX2 changed')
        model = rx2_skeleton.parse_rx2(str(path))
        if root is None:
            root = next(b['bind_pos'] for b in model['bones'] if b['name'].lower() == 'skateboard_root')
        bones = {b['index']: b['name'].lower() for b in model['bones']}
        for bone in model['bones']:
            if bone['name'].lower() not in bindings:
                continue
            matrix = [list(column) for column in bone['bind_matrix']]
            for axis in range(3):
                matrix[3][axis] -= root[axis]
            matrices[bindings[bone['name'].lower()]] = [v for column in matrix for v in column]
        texture = material['decoded_textures_rgba']['diffuse']
        png = Path(texture['decoded_png'])
        if hashlib.sha256(png.read_bytes()).hexdigest() != texture['sha256']:
            raise ValueError('Texture changed')
        textures.append((material['slot'], Image.open(png).convert('RGBA')))
        for mesh in model['meshes']:
            for i in mesh['indices']:
                active = [(b,w) for b,w in zip(mesh['skin_bones'][i], mesh['skin_weights'][i]) if w != 0]
                if not active or abs(sum(w for b,w in active)-1.) > 1e-5:
                    raise ValueError('Invalid original board skin')
                owners.append(bindings[bones[max(active,key=lambda x:x[1])[0]]])
                skins.append(([bindings[bones[b]] for b in mesh['skin_bones'][i]], mesh['skin_weights'][i]))
                p = [mesh['positions'][i][j]-root[j] for j in range(3)]
                vertices.append((*p,*mesh['tangents'][i],*mesh['uvs'][i],0.,0.,len(textures),*mesh['binormals'][i]))
        sources.append(material['source'])
    if set(owners) != set(range(7)) or any(m is None for m in matrices):
        raise ValueError('Incomplete original board')
    settings = a.settings_board.read_bytes()
    if settings[:8] not in (b'S3SKTR03', b'S3SKTR10'):
        raise ValueError('Expected validated articulated settings board')
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with a.out.open('wb') as f:
        n = len(vertices)
        f.write(struct.pack('<8sIIII', b'S3SKTR09', n, n, len(textures), len(textures)))
        for v in vertices:
            f.write(struct.pack('<10fI3f', *v))
        f.write(struct.pack('<'+'I'*n, *range(n)))
        for index, (slot, image) in enumerate(textures, 1):
            name = ('Retail_'+slot).encode()
            f.write(struct.pack('<H', len(name))+name+struct.pack('<IIf', index, 0, .5))
        for slot, image in textures:
            name = slot.encode(); pixels = image.tobytes()
            f.write(struct.pack('<H',len(name))+name+struct.pack('<III',*image.size,len(pixels))+pixels)
        f.write(bytes(owners))
        for matrix in matrices:
            f.write(struct.pack('<16f',*matrix))
        f.write(settings[-16:])
        f.write(struct.pack('<I',7))
        for i in range(7):
            name=next(k for k,v in bindings.items() if v==i).encode()
            f.write(struct.pack('<H',len(name))+name+struct.pack('<i',-1))
        for joints, weights in skins:
            f.write(struct.pack('<4B4f',*joints,*weights))
    a.out.with_suffix('.json').write_text(json.dumps(dict(recipe=data['pro_recipe'], sources=sources,
        vertices=len(vertices), body_vertices=[owners.count(i) for i in range(7)],
        settings_source=str(a.settings_board), settings_sha256=hashlib.sha256(settings).hexdigest(),
        output_sha256=hashlib.sha256(a.out.read_bytes()).hexdigest()), indent=2))
    print(a.out, len(vertices), 'original vertices; seven bodies with original blend weights')


if __name__ == '__main__':
    main()
