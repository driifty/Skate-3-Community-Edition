#!/usr/bin/env python3
"""Convert every living-world vehicle (content/livingworld.big, recipes recipe/vehicle/*.xml) to a skinned S3SKTR06 bundle.

Read-only on the game data. Each recipe lists components (Accessory = body + wheels, Equipment = windows, Misc = wheels of
reda_car) whose LOD0 model is data/content/vehicle/model/<name>/<slot>/<arenaid>.rx2 and a material per component
(vehicle_chassis / vehicle_glass: diffuse + environment cube + normal textures from data/content/vehicle/texture/<id>.rx2).
The RX2 skeleton is the 8-bone vehicle rig (Vehicle_Root, LeftFront_wheel, RightFront_wheel, LeftRear_wheel_1/2,
RightRear_wheel_1/2, Chassis) that data/anim/VehiclesDB.abin describes (root + 7 children). Every vertex is skinned (up to four
joints) to Chassis and the wheel joints, so one joint (Chassis) moves the whole body and a wheel joint rotates/steers a wheel.
All bind rotations are identity: a joint's bind position is the wheel centre in vehicle space (metres, +Z front, +X left,
+Y up).

Positions are four big-endian float16 (rx2_skeleton only knows the character SHORT4 format); they match the authored boxes.

  <out>/vehicles/<name>.s3skater        LOD0 (all components)
  <out>/vehicles/<name>.lod2.s3skater   only where the recipe has LOD2 (z_pipeline_lw_vih)
  <out>/vehicles/<name>.s3matx          optional S3MATX01: kind 1 normal map per material
  <out>/vehicles/manifest.json          per vehicle: joints (name, parent, bind position), wheel radius/width/track/wheelbase measured
                                        from the converted geometry, bounds, materials and texture ids/sizes

Materials: '<recipe material type>' (vehicle_chassis, vehicle_glass). Chassis is alpha mode 0 (the DXT5 diffuse alpha is kept in
the pixels); glass is alpha mode 2 (blend, INFERRED from the 'vehicle_glass' type - the glass diffuse is a flat 95/255 grey
with opaque alpha, so the renderer has to supply the opacity). The 256x256 environment cube texture cannot be decoded by the
old project's texture parser (cube, format 0x36) and is only listed in the manifest.

  python -B tools/livingworld/convert_vehicles.py --setup-source "<recomp root>" --game-root "<...>/skate 3 data/game"
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lw_common as lw  # noqa: E402

VEHICLE_BONES = ['Vehicle_Root', 'LeftFront_wheel', 'RightFront_wheel', 'LeftRear_wheel_1', 'RightRear_wheel_1',
                 'LeftRear_wheel_2', 'RightRear_wheel_2', 'Chassis']
WHEEL_BONES = VEHICLE_BONES[1:7]


def read_vehicles_db(env, misc) -> dict:
    data = misc.read('data/anim/VehiclesDB.abin')
    a = env.abin.AbinFile(data)
    return {'bones': a.hierarchy.num_bones, 'parents': list(a.hierarchy.parents), 'poses': [p.header.name for p in a.poses]}


def file_parents(bones, parents_from_db):
    """Vehicle rig: every bone below Vehicle_Root (VehiclesDB.abin hierarchy [-1,0,0,0,0,0,0,0]; bone order matches the RX2)."""
    names = [b['name'] for b in bones]
    if names == VEHICLE_BONES and len(parents_from_db) == 8:
        return {i: parents_from_db[i] for i in range(8)}
    root = next((b['index'] for b in bones if b['name'] == 'Vehicle_Root'), -1)
    return {b['index']: (-1 if b['index'] == root else root) for b in bones}


def map_foreign_bones(builder, bones, mapping_warn):
    """Bones of a component whose skeleton is not the vehicle rig (sedan_4door_02's windows: 'lod_high' + '<name>_windows_h').

    A bone whose inverse bind equals the Chassis one (identity) is the same rigid body: map it onto Chassis."""
    chassis = builder.joint_index['CHASSIS']
    mapping = {}
    for b in bones:
        key = b['name'].upper()
        if key in builder.joint_index:
            mapping[b['index']] = builder.joint_index[key]
            continue
        dev = max(abs(x - y) for x, y in zip(builder.joints[chassis]['ibp'], lw.mat_flat(b['ibp_matrix'])))
        if dev < 1e-4:
            mapping[b['index']] = chassis
            mapping_warn.append('bone %s (identity bind) folded onto Chassis' % b['name'])
        else:
            raise ValueError('bone %s has a bind that matches no vehicle joint (dev %.4f)' % (b['name'], dev))
    return mapping


def measure(builder) -> dict:
    """Wheel radius/width and axle geometry from the converted vertices (skin weight >= 0.5 on a wheel joint)."""
    pos = np.asarray([v[:3] for v in builder.vertices])
    j = np.asarray([s[0] for s in builder.skin])
    w = np.asarray([s[1] for s in builder.skin])
    out = {'wheels': {}}
    centres = {}
    for name in WHEEL_BONES:
        k = builder.joint_index.get(name.upper())
        if k is None:
            continue
        m = np.asarray(builder.joints[k]['ibp']).reshape(4, 4)
        c = np.linalg.inv(m)[3, :3]
        centres[name] = c
        weight = (w * (j == k)).sum(1)
        sel = weight >= 0.5
        if not sel.any():
            out['wheels'][name] = {'centre': [round(float(x), 4) for x in c], 'vertices': 0}
            continue
        rel = pos[sel] - c
        radius = float(np.sqrt(rel[:, 1] ** 2 + rel[:, 2] ** 2).max())
        out['wheels'][name] = {'centre': [round(float(x), 4) for x in c], 'vertices': int(sel.sum()), 'radius_m': round(radius, 4),
                               'x_min': round(float(pos[sel][:, 0].min()), 4), 'x_max': round(float(pos[sel][:, 0].max()), 4)}
    used = {n for n, v in out['wheels'].items() if v.get('vertices')}
    if {'LeftFront_wheel', 'RightFront_wheel'} <= used:
        out['front_track_m'] = round(abs(centres['LeftFront_wheel'][0] - centres['RightFront_wheel'][0]), 4)
    if {'LeftRear_wheel_1', 'RightRear_wheel_1'} <= used:
        out['rear_track_m'] = round(abs(centres['LeftRear_wheel_1'][0] - centres['RightRear_wheel_1'][0]), 4)
    if {'LeftFront_wheel', 'LeftRear_wheel_1'} <= used:
        out['wheelbase_m'] = round(float(centres['LeftFront_wheel'][2] - centres['LeftRear_wheel_1'][2]), 4)
    if 'LeftRear_wheel_1' in used and 'RightRear_wheel_1' not in used:
        # muscle_car_01: both rear tyres are skinned to LeftRear_wheel_1 (authored); a spin about X through that joint turns both
        ext = out['wheels']['LeftRear_wheel_1']
        out['rear_tyres_share_left_joint'] = bool(ext['x_min'] < -0.3)
    out['wheel_joints_with_geometry'] = sorted(used)
    return out


def build_vehicle(env, archive, recipe, name, lod, tex_cache, db):
    builder = lw.ModelBuilder()
    info = {'components': [], 'notes': [], 'environment_textures': {}}
    normals = []
    material_ids = {}
    loaded = []
    for comp in recipe['components']:
        rec = comp['lods'].get(lod)
        if rec is None:
            info['notes'].append('%s has no LOD%d' % (comp['slot'], lod))
            continue
        path = 'data/content/vehicle/model/%s/%s/%s.rx2' % (name, comp['slot'], rec['arenaid'])
        parsed = lw.parse_model(env, archive.read(path))
        meshes = [m for m in parsed['meshes'] if m.get('positions') and m.get('indices')]
        if not meshes:
            raise ValueError('%s: no renderable mesh' % path)
        loaded.append((comp, rec, path, parsed, meshes))
    loaded.sort(key=lambda x: (x[0]['slot'] != 'Accessory', x[0]['slot']))  # body first: it carries the full 8-bone rig
    for comp, rec, path, parsed, meshes in loaded:
        bones = parsed['bones']
        if [b['name'] for b in bones] == VEHICLE_BONES:
            mapping = builder.add_bones(bones, file_parents(bones, db['parents']))
        else:
            mapping = map_foreign_bones(builder, bones, info['notes'])
        mat = recipe['materials'][rec['matvars'][0]]
        if mat['id'] not in material_ids:
            tex = mat['textures']
            entries, tex_info = {}, {}
            for chn, tid in tex.items():
                tpath = 'data/content/vehicle/texture/%s.rx2' % tid
                try:
                    if tid not in tex_cache:
                        tex_cache[tid] = lw.decode_texture(env, archive.read(tpath))
                    entries[chn] = tex_cache[tid]
                    tex_info[chn] = {'id': tid, 'width': entries[chn]['width'], 'height': entries[chn]['height'], 'format': entries[chn]['format']}
                except Exception as e:  # noqa: BLE001 - the environment cube is refused by the parser
                    tex_info[chn] = {'id': tid, 'decoded': False, 'reason': '%s: %s' % (type(e).__name__, str(e)[:90])}
            diffuse = lw.to_image(entries['diffuse'])
            glass = mat['type'] == 'vehicle_glass'
            tid_ = builder.texture(tex['diffuse'], '%s_%s_diffuse' % (mat['type'], tex['diffuse'][2:]), diffuse)
            mname = mat['type']
            if mname in [m[0] for m in builder.materials]:
                mname = '%s_%d' % (mname, sum(1 for m in builder.materials if m[0].startswith(mname)) + 1)
            material_ids[mat['id']] = (builder.material(mname, tid_, 2 if glass else 0, 0.5), mname, mat, tex_info)
            if 'normal' in entries:
                normals.append((mname, 1, lw.normal_map_rgba(entries['normal'])))
        material_id, mname, mat, tex_info = material_ids[mat['id']]
        for i, mesh in enumerate(meshes):
            dev = lw.check_bounds(mesh)
            if dev > 0.02:
                builder.warnings.append('%s mesh %d positions deviate %.4f m from the authored box' % (path, i, dev))
            builder.add_mesh(mesh, bones, mapping, material_id, '%s#%d' % (path, i))
        info['components'].append({
            'slot': comp['slot'], 'model_name': comp['mod'], 'arenaid': rec['arenaid'], 'rx2': path, 'bones_in_file': len(bones),
            'bone_names': [b['name'] for b in bones], 'used_bone_names': sorted({bones[int(j)]['name'] for m in meshes for q, ws in zip(m['skin_bones'], m['skin_weights']) for j, w in zip(q, ws) if w > 0}),
            'material': {'name': mname, 'recipe_material_type': mat['type'], 'recipe_material_id': mat['id'], 'textures': tex_info},
            'vertices': sum(len(m['positions']) for m in meshes), 'triangles': sum(len(m['indices']) // 3 for m in meshes),
            'authored_bbox_min': [round(float(x), 4) for x in meshes[0]['bbox_min'][:3]], 'authored_bbox_max': [round(float(x), 4) for x in meshes[0]['bbox_max'][:3]],
        })
    return builder, info, normals


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument('--out', type=Path, default=None, help='default <repo>/private/livingworld/vehicles')
    ap.add_argument('--only', default='')
    ap.add_argument('--no-matx', action='store_true')
    a = ap.parse_args()
    out = a.out or a.repo / 'private' / 'livingworld' / 'vehicles'
    env = lw.Env(a.setup_source, a.game_root)
    archive = env.big('content/livingworld.big')
    db = read_vehicles_db(env, env.big('big/miscload.big'))
    if db['bones'] != 8 or db['parents'] != [-1, 0, 0, 0, 0, 0, 0, 0]:
        print('WARNING: VehiclesDB.abin hierarchy is not the expected root + 7 children:', db['parents'])
    names = sorted(p.rsplit('/', 1)[1][:-4] for p in archive.paths('data/content/recipe/vehicle/', '.xml'))
    if a.only:
        names = [n for n in names if n in set(a.only.split(','))]
    tex_cache, manifest, failed = {}, [], []
    for name in names:
        try:
            recipe = lw.parse_recipe(archive.read('data/content/recipe/vehicle/%s.xml' % name))
            lods = sorted({l for c in recipe['components'] for l in c['lods']})
            entry = {'name': name, 'recipe_type': recipe['type'], 'vehiclesdb_pose': name.upper() in db['poses'], 'lods': {}}
            for lod in lods:
                if lod not in (0, 2):
                    continue
                builder, info, normals = build_vehicle(env, archive, recipe, name, lod, tex_cache, db)
                fname = '%s.s3skater' % name if lod == 0 else '%s.lod2.s3skater' % name
                stats = builder.write(out / fname)
                stats.update(info)
                stats['file'] = fname
                stats['joint_names'] = [j['name'] for j in builder.joints]
                stats['joint_table'] = lw.joint_table(builder)
                stats['geometry'] = measure(builder)
                if lod == 0 and normals and not a.no_matx:
                    lw.write_matx(out / ('%s.s3matx' % name), normals)
                    stats['normal_sidecar'] = '%s.s3matx' % name
                entry['lods'][str(lod)] = stats
            manifest.append(entry)
            l0 = entry['lods']['0']
            g = l0['geometry']
            radii = [v['radius_m'] for v in g['wheels'].values() if v.get('radius_m')]
            print('%-20s v=%5d t=%5d joints=%d mats=%d tex=%d bounds y %.2f..%.2f z %.2f..%.2f wheelR~%s wheelbase=%s%s' % (
                name, l0['vertices'], l0['triangles'], l0['joints'], l0['materials'], l0['textures'], l0['bounds_min'][1], l0['bounds_max'][1],
                l0['bounds_min'][2], l0['bounds_max'][2], '%.2f' % (sum(radii) / len(radii)) if radii else '-', g.get('wheelbase_m', '-'),
                ('  WARN ' + '; '.join(l0['warnings'])) if l0['warnings'] else ''), flush=True)
        except Exception as e:  # noqa: BLE001
            failed.append({'name': name, 'error': '%s: %s' % (type(e).__name__, e)})
            print('FAIL', name, type(e).__name__, e, flush=True)
    (out / 'manifest.json').write_text(json.dumps({'source': 'content/livingworld.big (+ big/miscload.big data/anim/VehiclesDB.abin)', 'vehiclesdb': db,
                                                   'rig_bones': VEHICLE_BONES, 'count': len(manifest), 'failed': failed, 'vehicles': manifest}, indent=1))
    print('converted %d vehicle recipe(s), %d failed -> %s' % (len(manifest), len(failed), out))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
