#!/usr/bin/env python3
"""Convert the skate.Park editor's objects (game content/parkassets.big) into render-only .skate maps, one per model.

Read-only on the game data. Uses the old recomp project's model / material / texture readers and map writer, as
tools/cas/pack_createskater.py does. Each model's meshes keep their authored coordinates (the object's local space); the
deck viewer places them with a transform at load. Render-only maps use the visible triangles as collision (HOST: the park
objects' own collision is not converted yet). Grind rails: the model's tSplineData (RX2 section 0x00EB0004, the native cubic
segments TU3 GrindData::Add 82C1EEF0 reads, decoded by the old project's retail_grind_splines.py) in the object's local space.
Output: private/parks/objects/<asset>.skate and index.txt (`<asset> <category folder> <min x y z> <max x y z>`).

Run with the old project's venv (numpy): "skate 3 recomp/target/package-venv/Scripts/python.exe".
"""
import argparse, hashlib, json, sys, tempfile, traceback
from pathlib import Path


def main():
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', type=Path, default=repo.parent / 'skate 3 recomp/target/release-packages/20261024-200354-6868/setup-source')
    ap.add_argument('--game-root', type=Path, default=repo.parent / 'skate 3 data/game')
    ap.add_argument('--out', type=Path, default=repo / 'private/parks/objects')
    ap.add_argument('--only', default='', help='convert only assets whose path contains this text')
    a = ap.parse_args()
    S = a.setup_source
    sys.path.insert(0, str(S))
    sys.path.insert(0, str(S / 'tools/vendor/utt'))
    sys.path.insert(0, str(S / 'tools/vendor/university/tools/vanilla_map_extraction/tools'))
    import numpy as np
    import mdl_parser, rx2_parser
    import prepare_hawaiian_dream as prep
    from retail_texture_decode import B5G6R5_FORMAT_ID, decode_b5g6r5
    from tools.owned_game.big import BigArchive
    from tools.asset_pipeline.map_writer import write
    from tools.asset_pipeline.backdrop import texture_groups
    from retail_grind_splines import decode_grind_splines

    archive = BigArchive(str(a.game_root / 'data/content/parkassets.big'))
    entries = {e.path: e for e in archive.entries}
    textures_by_id = {Path(p).stem.lower(): p for p in entries if '/texture/' in p and p.endswith('.rx2')}
    models = sorted(p for p in entries if '/model/' in p and p.endswith('.rx2') and a.only in p)
    a.out.mkdir(parents=True, exist_ok=True)
    index, failed, rail_count = [], [], 0
    for path in models:
        asset = Path(path).stem.lower()
        category = Path(path).parent.name
        try:
            raw = archive.read(entries[path])
            model = mdl_parser.parse_rx2(raw)
            groups, bindings = prep._bind_material_groups_by_guid(raw, prep._group_material_parameters(model.materials), len(model.meshes), allow_import_order_fallback=True)
            table = rx2_parser.RX2File(raw)
            table.parse()
            selected = [(i, prep._material_metadata(groups, i)) for i in range(len(model.meshes))]
            roles = set(r for _, m in selected for r in m.get('retail_texture_ids', {}))
            channel_groups = texture_groups(raw, table, roles)
            with tempfile.TemporaryDirectory(prefix='skate-park-') as temporary:
                root = Path(temporary)
                arrays, meshes, exported = {}, [], {}
                low, high = np.full(3, np.inf), np.full(3, -np.inf)
                for i, material in selected:
                    mesh, binding = model.meshes[i], bindings[i]
                    ids = {}
                    for role in material.get('retail_texture_ids', {}):
                        guid = channel_groups[binding['group_index']].get(role)
                        if guid is None:
                            continue
                        key = f'0x{guid:016x}'
                        ids[role] = key
                        if key in exported or key not in textures_by_id:
                            continue
                        tex = rx2_parser.parse_rx2(archive.read(entries[textures_by_id[key]]))
                        texture = tex.textures[0]
                        rgba = texture.rgba
                        if texture.fmt_id == B5G6R5_FORMAT_ID:
                            rgba = decode_b5g6r5(tex.data[texture.data_offset:texture.data_offset + texture.buffer_size], texture.width, texture.height)
                        (root / (key + '.rgba')).write_bytes(rgba)
                        exported[key] = dict(width=texture.width, height=texture.height, rgba=key + '.rgba')
                    entry = dict(material, index=i, name=groups[i]['Name'][0], retail_texture_ids=ids,
                                 retail_material_guid=f"0x{binding['material_guid']:016X}", retail_material_handle=f"0x{binding['material_handle']:08X}",
                                 retail_material_group_index=binding['group_index'], source_offsets=mesh.source_offsets)
                    entry['texture_id'] = ids.get('diffuse', ids.get('transparent'))
                    meshes.append(entry)
                    arrays[f'vertices_{i}'] = mesh.vertices
                    arrays[f'faces_{i}'] = mesh.faces
                    arrays[f'uvs_{i}'] = mesh.uvs
                    arrays[f'normals_{i}'] = mesh.normals
                    low = np.minimum(low, mesh.vertices.min(axis=0))
                    high = np.maximum(high, mesh.vertices.max(axis=0))
                np.savez(root / 'model.npz', **arrays)
                rails = [dict(rail, asset_id=asset, stream_file=path) for rail in decode_grind_splines(raw)]
                rail_count += len(rails)
                manifest = dict(map_name=asset, district_name='skatepark_' + category,
                                models=[dict(asset_id='0x' + hashlib.sha256(raw).hexdigest()[:16], npz='model.npz', meshes=meshes)],
                                textures=exported, normal_texture_policy=dict(excluded_texture_ids=[]), grind_splines=rails,
                                grind_coordinate_policy=dict(mode='object_local'))
                (root / 'manifest.json').write_text(json.dumps(manifest))
                write(root / 'manifest.json', a.out / (asset + '.skate'), None, render_only=True)
            index.append(' '.join([asset, category] + [f'{v:.4f}' for v in (*low, *high)]))
        except Exception as exc:  # report and keep going: one odd model must not stop the catalogue
            failed.append(f'{asset} {category} {type(exc).__name__}: {exc}')
            if a.only:
                traceback.print_exc()
    (a.out / 'index.txt').write_text('\n'.join(index) + '\n', encoding='utf-8')
    (a.out / 'failed.txt').write_text('\n'.join(failed) + '\n', encoding='utf-8')
    print('converted', len(index), 'failed', len(failed), 'of', len(models), 'grind rails', rail_count)


if __name__ == '__main__':
    main()
