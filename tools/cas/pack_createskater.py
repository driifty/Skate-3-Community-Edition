#!/usr/bin/env python3
"""Pack the retail character-creator set (DIST_CreateSakter, sic) into a render-only .skate map.

Read-only on the game data. Uses the old recomp project's pipeline (--setup-source): the same model/texture path as
tools/asset_pipeline/backdrop.py, but every mesh of the model is kept (no shader filter). Output: private/cas/CreateSkater.skate.
"""
import argparse, hashlib, json, sys, tempfile
from pathlib import Path

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--out', required=True, type=Path)
    a = ap.parse_args()
    a.out.parent.mkdir(parents=True, exist_ok=True)
    S = a.setup_source
    sys.path.insert(0, str(S))
    vendor = S / 'tools/vendor'
    sys.path.insert(0, str(vendor / 'utt'))
    sys.path.insert(0, str(vendor / 'university/tools/vanilla_map_extraction/tools'))
    import numpy as np
    import mdl_parser, rx2_parser
    import prepare_hawaiian_dream as prep
    from retail_lightmap_uv import decode_lightmap_uvs, decode_decal_uvs
    from retail_texture_decode import B5G6R5_FORMAT_ID, decode_b5g6r5
    from tools.owned_game.big import BigArchive
    from tools.asset_pipeline.map_writer import write
    from tools.asset_pipeline.backdrop import texture_groups, _texture

    archive = BigArchive(a.game_root / 'data/big/miscload.big')
    entries = {e.path: e for e in archive.entries}
    model_name, texture_name = 'world/models/DIST_CreateSakter', 'world/models/DIST_CreateSakter_Textures'
    raw = archive.read(entries['data/content/' + model_name + '.rx2'])
    model = mdl_parser.parse_rx2(raw)
    groups, bindings = prep._bind_material_groups_by_guid(raw, prep._group_material_parameters(model.materials), len(model.meshes), allow_import_order_fallback=False)
    selected = [(i, prep._material_metadata(groups, i)) for i in range(len(model.meshes))]
    textures = rx2_parser.parse_rx2(archive.read(entries['data/content/' + texture_name + '.rx2']))
    table = rx2_parser.RX2File(raw)
    table.parse()
    channel_groups = texture_groups(raw, table, prep.RETAIL_TEXTURE_CHANNELS)
    with tempfile.TemporaryDirectory(prefix='skate-cas-') as temporary:
        root = Path(temporary)
        arrays, meshes, exported = {}, [], {}
        for i, material in selected:
            mesh, binding = model.meshes[i], bindings[i]
            print('MESH', i, material.get('shader_name'), mesh.vertex_count, 'verts', material.get('retail_texture_ids'))
            meshes.append(dict(material, index=i, name=groups[i]['Name'][0], retail_material_guid=f"0x{binding['material_guid']:016X}",
                               retail_material_handle=f"0x{binding['material_handle']:08X}", retail_material_group_index=binding['group_index'], source_offsets=mesh.source_offsets))
            # HOST: the set sits at (x -3.5, y 200, z -7) in the retail model; render-only maps spawn at the origin, so move the set there, and turn it
            # 90 degrees about Y ((x, y, z) -> (z, y, -x)) so its tall wall is at -z, behind a skater who spawns facing +z towards the camera.
            def place(v):
                v = v - np.array([-3.5, 200.0, -7.0], dtype=v.dtype)
                return np.stack([v[:, 2], v[:, 1], -v[:, 0]], axis=1).astype(v.dtype)
            def turn(n):
                return np.stack([n[:, 2], n[:, 1], -n[:, 0]], axis=1).astype(n.dtype)
            arrays[f'vertices_{i}'] = place(mesh.vertices); arrays[f'faces_{i}'] = mesh.faces; arrays[f'uvs_{i}'] = mesh.uvs; arrays[f'normals_{i}'] = turn(mesh.normals)
            lm = decode_lightmap_uvs(raw, vertex_buffer_offset=mesh.source_offsets['vertex_buffer'], vertex_count=mesh.vertex_count, vertex_stride=mesh.vertex_stride, attributes=mesh.attributes)
            if lm is not None:
                arrays[f'lightmap_uvs_{i}'] = lm.values
            decal = decode_decal_uvs(raw, vertex_buffer_offset=mesh.source_offsets['vertex_buffer'], vertex_count=mesh.vertex_count, vertex_stride=mesh.vertex_stride, attributes=mesh.attributes)
            if decal is not None:
                arrays[f'decal_uvs_{i}'] = decal.values
                print('DECAL_UV', i, 'range', decal.values.min(axis=0), decal.values.max(axis=0))
            for role, name in material['retail_texture_ids'].items():
                if name in exported:
                    continue
                texture = _texture(textures, channel_groups[binding['group_index']][role])
                rgba = texture.rgba
                if texture.fmt_id == B5G6R5_FORMAT_ID:
                    rgba = decode_b5g6r5(textures.data[texture.data_offset:texture.data_offset + texture.buffer_size], texture.width, texture.height)
                (root / (name + '.rgba')).write_bytes(rgba)
                exported[name] = dict(width=texture.width, height=texture.height, rgba=name + '.rgba')
        np.savez(root / 'model.npz', **arrays)
        manifest = dict(map_name='CreateSkater', district_name='DIST_CreateSakter', models=[dict(asset_id='0x' + hashlib.sha256(raw).hexdigest()[:16], npz='model.npz', meshes=meshes)],
                        textures=exported, normal_texture_policy=dict(excluded_texture_ids=[]), grind_splines=[], source_model=model_name, source_textures=texture_name, source_sha256=hashlib.sha256(raw).hexdigest())
        (root / 'manifest.json').write_text(json.dumps(manifest))
        a.out.with_suffix('.source.json').write_text(json.dumps(dict(manifest, mesh_uvs={str(i):dict(decal=arrays.get(f'decal_uvs_{i}',[]).tolist() if f'decal_uvs_{i}' in arrays else None) for i,_ in selected}),indent=2))
        a.out.parent.mkdir(parents=True, exist_ok=True)
        write(root / 'manifest.json', a.out, None, render_only=True)
    print('WROTE', a.out, a.out.stat().st_size)

if __name__ == '__main__':
    main()
