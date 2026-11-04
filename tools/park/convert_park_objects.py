#!/usr/bin/env python3
"""Convert the skate.Park editor's objects (game content/parkassets.big) into render-only .skate maps, one per model.

Read-only on the game data. Uses the old recomp project's model / material / texture readers and map writer, as
tools/cas/pack_createskater.py does. Each model's meshes keep their authored coordinates (the object's local space); the
deck viewer places them with a transform at load. Render-only maps use the visible triangles as collision (HOST: the park
objects' own collision is not converted yet). Grind rails: the model's tSplineData (RX2 section 0x00EB0004, the native cubic
segments TU3 GrindData::Add 82C1EEF0 reads, decoded by the old project's retail_grind_splines.py) in the object's local space.
Output: private/parks/objects/<asset>.skate and index.txt (`<asset> <category folder> <min x y z> <max x y z>`).

DLC park objects: --archive PACKAGE.big (repeatable) converts the models a DLC package big carries in the same layout
(data/content/{static,dynamic}/model/<static|dynamic>/<category>/<arena id>.rx2: Maloof NYC 3, San Van Party 19, After Dark 5,
Skate.Create 112, Danny Way 4); each model's textures are looked up in its own package first, then in parkassets.big.
index.txt and failed.txt are merged: lines of assets not converted in this run are kept, so the base and DLC runs (and --only)
add to one catalogue.

Vertex frames and decal UVs (2026-11-03): each mesh's own NORMAL / TANGENT / BINORMAL streams and its decal UV pair are exported,
as the park programs' vertex shaders read them (park_frame below; side-session notes park-tint.md). Without them the writer
used face-averaged normals, no tangent frame and the base UV for the decal.

Run with the old project's venv (numpy): "skate 3 recomp/target/package-venv/Scripts/python.exe".
"""
import argparse, hashlib, json, sys, tempfile, traceback
from pathlib import Path


def park_frame(np, raw, mesh):
    """The vertex frame the park vertex shaders build, or None: (unit normals, tangents, handedness), float32.

    RECOVERED (environmentpark*_defaultVS / dynamicobject_defaultVS, translated listings): the decal layout's VS takes N from the
    NORMAL stream (usage 3) and T from TANGENT (usage 6) and builds B = N x T; the diffuse / alphatest / dynamic object VS take
    T = TANGENT (usage 6), B = BINORMAL (usage 7) and build N = T x B. Which fetch reads which stream is INFERRED from the data:
    the decoded NORMAL agrees with the face normals (mean dot 0.993 over 373 decal meshes) and TANGENT x BINORMAL points out of
    the faces (mean -0.991 for BINORMAL x TANGENT over 197 diffuse meshes). All three streams are Xenos vertex format 16, decoded
    as the old project's retail_lightmap_uv.decode_retail_world_frame decodes it (x, y 11 bits / 1023, z 10 bits / 511, signed).
    With B = N x T (both layouts, T orthogonal to N) the writer's frame (B = cross(N, T) x handedness) takes handedness +1."""
    streams = {}
    for a in mesh.attributes:
        d = bytes(a.descriptor)
        if d[9] in (3, 6, 7) and (int.from_bytes(d[4:8], 'big') & 0x3F) == 16:
            w = np.ndarray(shape=(mesh.vertex_count,), dtype='>u4', buffer=raw, offset=mesh.source_offsets['vertex_buffer'] + int(a.offset),
                           strides=(mesh.vertex_stride,)).astype(np.uint32)
            def part(shift, bits):
                v = ((w >> np.uint32(shift)) & np.uint32((1 << bits) - 1)).astype(np.int32)
                v[v >= 1 << (bits - 1)] -= 1 << bits
                return v.astype(np.float32)
            streams[d[9]] = np.stack([part(0, 11) / np.float32(1023), part(11, 11) / np.float32(1023), part(22, 10) / np.float32(511)], axis=1)
    if 6 not in streams or (3 not in streams and 7 not in streams):
        return None
    tangent = streams[6]
    normal = streams[3] if 3 in streams else np.cross(tangent, streams[7])
    length = np.linalg.norm(normal, axis=1)
    if not (length > 1e-6).all():
        return None
    return ((normal / length[:, None]).astype(np.float32), tangent.astype(np.float32), np.ones(mesh.vertex_count, dtype=np.float32))


def merge_lines(path, fresh):
    """Keep the lines of `path` whose first word (the asset) is not in `fresh`, then add `fresh`."""
    kept = {}
    if path.exists():
        for line in path.read_text(encoding='utf-8').splitlines():
            if line.strip():
                kept[line.split()[0]] = line
    for line in fresh:
        kept[line.split()[0]] = line
    path.write_text(''.join(line + '\n' for line in kept.values()), encoding='utf-8')
    return len(kept)


def main():
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', type=Path, default=repo.parent / 'skate 3 recomp/target/release-packages/20261024-200354-6868/setup-source')
    ap.add_argument('--game-root', type=Path, default=repo.parent / 'skate 3 data/game')
    ap.add_argument('--out', type=Path, default=repo / 'private/parks/objects')
    ap.add_argument('--only', default='', help='convert only assets whose path contains this text')
    ap.add_argument('--archive', type=Path, action='append', default=[],
                    help='a DLC package big (e.g. the Xenia-extracted creator_00000000.big) whose park models to convert instead of parkassets.big; repeatable')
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
    from retail_lightmap_uv import decode_decal_uvs

    base = BigArchive(str(a.game_root / 'data/content/parkassets.big'))
    base_entries = {e.path: e for e in base.entries}
    base_textures = {Path(p).stem.lower(): (base, base_entries[p]) for p in base_entries if '/texture/' in p and p.endswith('.rx2')}
    jobs = []  # (archive, model entry, texture id -> (archive, entry))
    for package in a.archive or [None]:
        archive = base if package is None else BigArchive(str(package))
        entries = base_entries if package is None else {e.path: e for e in archive.entries}
        textures = dict(base_textures)
        if package is not None:  # a package's own textures win over parkassets.big
            textures.update({Path(p).stem.lower(): (archive, entries[p]) for p in entries
                             if p.endswith('.rx2') and '/texture/' in p and p.startswith(('data/content/static/', 'data/content/dynamic/'))})
        for p in sorted(entries):
            if '/model/' in p and p.endswith('.rx2') and a.only in p and (package is None or p.startswith(('data/content/static/model/', 'data/content/dynamic/model/'))):
                jobs.append((archive, entries[p], textures))
    a.out.mkdir(parents=True, exist_ok=True)
    index, failed, rail_count, missing_textures = [], [], 0, 0
    for archive, model_entry, textures_by_id in jobs:
        path = model_entry.path
        asset = Path(path).stem.lower()
        category = Path(path).parent.name
        try:
            raw = archive.read(model_entry)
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
                        if key in exported:
                            continue
                        if key not in textures_by_id:
                            missing_textures += 1
                            continue
                        texture_archive, texture_entry = textures_by_id[key]
                        tex = rx2_parser.parse_rx2(texture_archive.read(texture_entry))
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
                    frame = park_frame(np, raw, mesh)
                    if frame is not None:
                        arrays[f'retail_normals_{i}'], arrays[f'retail_tangents_{i}'], arrays[f'retail_tangent_handedness_{i}'] = frame
                    decal = decode_decal_uvs(raw, vertex_buffer_offset=mesh.source_offsets['vertex_buffer'], vertex_count=mesh.vertex_count,
                                             vertex_stride=mesh.vertex_stride, attributes=mesh.attributes)
                    if decal is not None:  # a 4-component TEXCOORD: zw is the decal pair (the decal VS's o5 = texcoord.zw)
                        arrays[f'decal_uvs_{i}'] = decal.values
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
    converted = {line.split()[0] for line in index}
    total = merge_lines(a.out / 'index.txt', index)
    # a model that converts now leaves failed.txt; one that fails now is reported there
    previous = a.out / 'failed.txt'
    if previous.exists():
        previous.write_text(''.join(l + '\n' for l in previous.read_text(encoding='utf-8').splitlines() if l.strip() and l.split()[0] not in converted), encoding='utf-8')
    merge_lines(previous, failed)
    print('converted', len(index), 'failed', len(failed), 'of', len(jobs), 'grind rails', rail_count, 'textures not found', missing_textures,
          '| index.txt now', total, 'objects')


if __name__ == '__main__':
    main()
