#!/usr/bin/env python3
"""Convert every living-world pedestrian (content/livingworld.big) to a skinned viewer bundle.

Read-only on the game data. For each recipe data/content/recipe/livingworld/<name>.xml (type LivingWorld, zprop_* props are
skipped) the LOD0 and LOD2 models data/content/livingworld/model/<name>/<slot>/<arenaid>.rx2 are parsed with the old
project's rx2_skeleton parser and written, together with the recipe's textures, as S3SKTR06 (the retail RX2 skin the pros use:
RX2 bone palette with inverse binds, four weights per vertex, authored tangent/binormal streams):

  <out>/peds/<name>.s3skater        LOD0
  <out>/peds/<name>.lod2.s3skater   LOD2 (unless --no-lod2)
  <out>/peds/<name>.s3matx          optional S3MATX01 sidecar: kind 1 tangent-space normal map per material (LOD0 names; also
                                    valid for the LOD2 bundle because material names match)
  <out>/peds/manifest.json          per model: materials (recipe material type, texture ids/sizes/formats), counts, bounds, joints

Material names are '<slot>:<recipe material type>' (e.g. 'Rostral:pedestrian_high_stamp', 'Hair:marquee_hair'); the albedo is
the recipe's diffuse texture, with the recipe's alpha texture (R channel) merged into alpha for marquee_hair (alpha mode 1 MASK,
cutoff 0.5, the same rule as tools/convert_pros.py). Joint parents and animation indices: the RX2 stores only bone names and inverse binds. Each RX2 bone is matched (bind position,
within 12 mm, unique) to a bone of data/anim/PedestrianSkeletonPres.abin's PEDESTRIAN_RIG_TPOSE pose (50 bones, same model space),
which gives its animation bone index and, through that file's hierarchy, its parent (nearest ancestor that is also a joint of the
bundle). The abin carries no names, but all 39 RX2 bones match unique positions (the unmatched abin bones 25/26 and 42..49 are
finger/twist helpers no pedestrian mesh skins to). If the abin cannot be read, rx2_skeleton's canonical parents plus fixed links
for Eyelids/HeadEnd/Eyebrow/Mouth/LeftHandThumb/RightHandThumb are used.

  python -B tools/livingworld/convert_peds.py --setup-source "<recomp root>" --game-root "<...>/skate 3 data/game"
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import lw_common as lw  # noqa: E402
from PIL import Image  # noqa: E402

PED_PARENT_FIXUPS = {'eyelids': 'head', 'headend': 'head', 'eyebrow': 'head', 'mouth': 'head',
                     'lefthandthumb': 'lefthand', 'righthandthumb': 'righthand'}


def category(name: str) -> str:
    if name.startswith('z_pipeline'):
        return 'pipeline_test'
    m = re.match(r'(male|female)_([a-z]+)', name)
    if m:
        return m.group(2)
    return 'special'


def file_parents(bones, fixups) -> dict:
    by_name = {b['name'].lower(): b['index'] for b in bones}
    out = {}
    for b in bones:
        p = b['parent']
        if not b.get('parent_known', True) or p < 0:
            fixed = fixups.get(b['name'].lower())
            if fixed is not None and fixed in by_name:
                p = by_name[fixed]
        out[b['index']] = p
    return out


class PedRig:
    """PedestrianSkeletonPres.abin bind pose, used to give every RX2 bone its animation index and hierarchy parent."""

    MATCH_TOLERANCE = 0.012  # metres

    def __init__(self, env, misc):
        import numpy as np
        from tools.asset_pipeline.retail_character import quat_matrix
        data = misc.read('data/anim/PedestrianSkeletonPres.abin')
        abin = env.abin.AbinFile(data)
        self.parents = list(abin.hierarchy.parents)
        pose = next(p for p in abin.poses if p.header.name == 'PEDESTRIAN_RIG_TPOSE')
        frame = env.abin.decode_pose_frame(data, pose, abin.hierarchy)
        world = {}
        for i, p in enumerate(self.parents):
            sqt = frame[i]
            local = quat_matrix(sqt.quat, sqt.scale)
            local[3, :3] = sqt.trans
            world[i] = local @ world[p] if p >= 0 else local
        self.pos = np.asarray([world[i][3, :3] for i in range(len(self.parents))])
        self.np = np

    def match(self, bones) -> dict:
        """file bone index -> abin bone index (unique nearest bind position within tolerance)."""
        np = self.np
        out, taken = {}, {}
        for b in bones:
            d = np.linalg.norm(self.pos - np.asarray(b['bind_pos']), axis=1)
            k = int(d.argmin())
            if d[k] > self.MATCH_TOLERANCE:
                continue
            if k in taken:
                raise ValueError('bones %s and %s both match abin bone %d' % (taken[k], b['name'], k))
            taken[k] = b['name']
            out[b['index']] = k
        return out

    def parents_for(self, bones, match) -> dict:
        present = {k: i for i, k in match.items()}  # abin idx -> file idx
        out = {}
        for b in bones:
            k = match.get(b['index'])
            p = -1
            while k is not None:
                k = self.parents[k]
                if k in present:
                    p = present[k]
                    break
                if k < 0:
                    break
            out[b['index']] = p
        return out


def build_model(env, archive, recipe, name, lod, tex_cache, rig=None, abin_by_name=None, fixups=PED_PARENT_FIXUPS):
    """One LOD of one recipe -> (ModelBuilder, info dict, normal-map entries)."""
    builder = lw.ModelBuilder()
    info = {'components': [], 'skipped': []}
    normals = []
    loaded = []
    for comp in recipe['components']:
        rec = comp['lods'].get(lod)
        if rec is None:
            info['skipped'].append('%s has no LOD%d' % (comp['slot'], lod))
            continue
        path = 'data/content/livingworld/model/%s/%s/%s.rx2' % (name, comp['slot'], rec['arenaid'])
        parsed = lw.parse_model(env, archive.read(path))
        meshes = [m for m in parsed['meshes'] if m.get('positions') and m.get('indices')]
        if not meshes:
            raise ValueError('%s: no renderable mesh' % path)
        loaded.append((comp, rec, path, parsed, meshes))
    loaded.sort(key=lambda x: (-len(x[3]['bones']), x[0]['slot']))  # the biggest skeleton (the body) defines the joint order
    for comp, rec, path, parsed, meshes in loaded:
        if rig is not None:
            match = rig.match(parsed['bones'])
            parents = rig.parents_for(parsed['bones'], match)
            if abin_by_name is not None:
                for b in parsed['bones']:
                    if b['index'] in match:
                        abin_by_name[b['name'].upper()] = match[b['index']]
            unmatched = [b['name'] for b in parsed['bones'] if b['index'] not in match]
            if unmatched:
                builder.warnings.append('%s: bones without an abin bind-pose match: %s' % (path, ','.join(unmatched)))
        else:
            parents = file_parents(parsed['bones'], fixups)
        mapping = builder.add_bones(parsed['bones'], parents)
        if len(set(rec['matvars'])) != 1:
            raise ValueError('%s: LOD material variants differ %s' % (path, rec['matvars']))
        mat = recipe['materials'][rec['matvars'][0]]
        tex = mat['textures']
        entries = {}
        for chn, tid in tex.items():
            if tid not in tex_cache:
                tex_cache[tid] = lw.decode_texture(env, archive.read('data/content/livingworld/texture/%s.rx2' % tid))
            entries[chn] = tex_cache[tid]
        diffuse = lw.to_image(entries['diffuse'])
        alpha_mode = 0
        alpha_resized_from = None
        if 'alpha' in entries:
            a = lw.to_image(entries['alpha']).convert('RGB').getchannel('R')
            if a.size != diffuse.size:  # e.g. hair: 128x128 diffuse with a 64x64 alpha texture; the bundle has one image per material
                alpha_resized_from = a.size
                a = a.resize(diffuse.size, Image.BILINEAR)
            diffuse.putalpha(a)
            alpha_mode = 1
        slot = comp['slot']
        tex_id = builder.texture((tex['diffuse'], tex.get('alpha')), '%s_%s_diffuse' % (slot, tex['diffuse'][2:]), diffuse)
        material_name = '%s:%s' % (slot, mat['type'])
        material_id = builder.material(material_name, tex_id, alpha_mode, 0.5)
        if 'normal' in entries:
            normals.append((material_name, 1, lw.normal_map_rgba(entries['normal'])))
        for i, mesh in enumerate(meshes):
            dev = lw.check_bounds(mesh)
            if dev > 0.01:
                builder.warnings.append('%s mesh %d positions deviate %.4f m from the authored box' % (path, i, dev))
            builder.add_mesh(mesh, parsed['bones'], mapping, material_id, '%s#%d' % (path, i))
        info['components'].append({
            'slot': slot, 'model_name': comp['mod'], 'arenaid': rec['arenaid'], 'rx2': path,
            'bones_in_file': len(parsed['bones']), 'used_bones': meshes[0].get('used_bone_count'),
            'material': {'name': material_name, 'recipe_material_type': mat['type'], 'recipe_material_id': mat['id'], 'alpha_mode': alpha_mode, 'alpha_resized_from': alpha_resized_from,
                         'textures': {chn: {'id': tid, 'width': entries[chn]['width'], 'height': entries[chn]['height'], 'format': entries[chn]['format']}
                                      for chn, tid in tex.items()}},
            'vertices': sum(len(m['positions']) for m in meshes), 'triangles': sum(len(m['indices']) // 3 for m in meshes),
        })
    return builder, info, normals


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--setup-source', required=True, type=Path, help='old recomp project root (read-only parsers)')
    ap.add_argument('--game-root', required=True, type=Path, help='folder containing data/ (…/skate 3 data/game) or the data folder itself')
    ap.add_argument('--repo', type=Path, default=Path(__file__).resolve().parents[2])
    ap.add_argument('--out', type=Path, default=None, help='default <repo>/private/livingworld/peds')
    ap.add_argument('--only', default='', help='comma-separated recipe names')
    ap.add_argument('--no-lod2', action='store_true')
    ap.add_argument('--no-matx', action='store_true')
    a = ap.parse_args()
    out = a.out or a.repo / 'private' / 'livingworld' / 'peds'
    env = lw.Env(a.setup_source, a.game_root)
    archive = env.big('content/livingworld.big')
    names = sorted(p.rsplit('/', 1)[1][:-4] for p in archive.paths('data/content/recipe/livingworld/', '.xml'))
    names = [n for n in names if not n.startswith('zprop_')]
    if a.only:
        wanted = set(a.only.split(','))
        names = [n for n in names if n in wanted]
    try:
        rig = PedRig(env, env.big('big/miscload.big'))
    except Exception as e:  # noqa: BLE001
        print('WARNING: PedestrianSkeletonPres.abin unavailable (%s); using the canonical/fixup parents' % e)
        rig = None
    abin_by_name = {}
    tex_cache, manifest, failed = {}, [], []
    for name in names:
        try:
            recipe = lw.parse_recipe(archive.read('data/content/recipe/livingworld/%s.xml' % name))
            entry = {'name': name, 'recipe_type': recipe['type'], 'category': category(name), 'lods': {}}
            lods = [0] if a.no_lod2 else [0, 2]
            for lod in lods:
                try:
                    builder, info, normals = build_model(env, archive, recipe, name, lod, tex_cache, rig, abin_by_name)
                except ValueError as e:
                    if lod == 0:
                        raise
                    # e.g. z_pipeline_lw_ped LOD2: the 'pedestrian_low' mesh is position + UV + skin only (no normals/tangent frame),
                    # which the native-frame bundle cannot represent without inventing one.
                    entry.setdefault('lods_not_written', {})[str(lod)] = str(e)
                    print('  %s LOD%d not written: %s' % (name, lod, e), flush=True)
                    continue
                fname = '%s.s3skater' % name if lod == 0 else '%s.lod2.s3skater' % name
                stats = builder.write(out / fname)
                stats.update(info)
                stats['file'] = fname
                stats['joint_names'] = [j['name'] for j in builder.joints]
                stats['joints_used_by_skin'] = len({j for js, ws in builder.skin for j, w in zip(js, ws) if w > 0})
                stats['joint_parents'] = builder.resolve_parents()
                if lod == 0:
                    stats['joint_table'] = lw.joint_table(builder)
                    for row in stats['joint_table']:
                        row['abin_index'] = abin_by_name.get(row['name'].upper())
                    if normals and not a.no_matx:
                        lw.write_matx(out / ('%s.s3matx' % name), normals)
                        stats['normal_sidecar'] = '%s.s3matx' % name
                entry['lods'][str(lod)] = stats
            manifest.append(entry)
            l0 = entry['lods']['0']
            print('%-26s LOD0 v=%5d t=%5d joints=%3d (skinned %2d) mats=%d tex=%d %s%s' % (
                name, l0['vertices'], l0['triangles'], l0['joints'], l0['joints_used_by_skin'], l0['materials'], l0['textures'],
                ('LOD2 v=%d t=%d' % (entry['lods']['2']['vertices'], entry['lods']['2']['triangles'])) if '2' in entry['lods'] else '',
                ('  WARN ' + '; '.join(l0['warnings'])) if l0['warnings'] else ''), flush=True)
        except Exception as e:  # keep going so one bad recipe does not hide the rest
            failed.append({'name': name, 'error': '%s: %s' % (type(e).__name__, e)})
            print('FAIL', name, type(e).__name__, e, flush=True)
    rig_info = None
    if rig is not None:
        used = set(abin_by_name.values())
        rig_info = {'abin': 'big/miscload.big data/anim/PedestrianSkeletonPres.abin (pose PEDESTRIAN_RIG_TPOSE)', 'bones': len(rig.parents), 'parents': rig.parents,
                    'bones_not_in_any_mesh_skeleton': sorted(set(range(len(rig.parents))) - used),
                    'joint_name_to_abin_index': {k: abin_by_name[k] for k in sorted(abin_by_name, key=abin_by_name.get)}}
    (out / 'manifest.json').write_text(json.dumps({'source': 'content/livingworld.big', 'count': len(manifest), 'failed': failed, 'pedestrian_rig': rig_info, 'models': manifest}, indent=1))
    print('converted %d pedestrian recipe(s), %d failed -> %s' % (len(manifest), len(failed), out))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
