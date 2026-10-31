"""Restore source finger skin weights without changing the current default appearance.

Rebuilds geometry from the owned fallback recipe. Only when positions, UVs and
triangle order agree with the existing bundle, transplant the new joint table
and weights; retain the existing vertex/material/texture bytes verbatim.
"""
import argparse
import json
from pathlib import Path
import struct
import subprocess
import sys


def bundle(data):
    magic, vertices, indices, materials, textures = struct.unpack_from('<8s4I', data)
    if magic not in (b'S3SKTR04', b'S3SKTR05'):
        raise ValueError('Expected skinned character bundle')
    end_vertices = 24 + vertices * 56
    end_indices = end_vertices + indices * 4
    at = end_indices
    for _ in range(materials):
        length = struct.unpack_from('<H', data, at)[0]; at += 2 + length + 12
    for _ in range(textures):
        length = struct.unpack_from('<H', data, at)[0]; at += 2 + length
        _, _, size = struct.unpack_from('<III', data, at); at += 12 + size
    return vertices, data[24:end_vertices], data[end_vertices:end_indices], at


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--setup-source', type=Path, required=True)
    ap.add_argument('--game-root', type=Path, required=True)
    ap.add_argument('--existing', type=Path, default=Path('private/skater-skinned.s3skater'))
    ap.add_argument('--out', type=Path, default=Path('private/skater-fingers.s3skater'))
    a = ap.parse_args()
    sys.dont_write_bytecode = True
    repo = Path(__file__).resolve().parents[2]
    work = repo/'private/cas/default-fingers'; work.mkdir(parents=True, exist_ok=True)
    sys.path[:0] = [str(a.setup_source), str(a.setup_source/'tools/vendor/skate3_anim')]
    import abin_importer as ab
    from tools.owned_game.big import BigArchive
    from tools.asset_pipeline import character_glb as cg
    from tools.asset_pipeline.character_glb import AnimSource
    from abin_decode import configure
    configure(ab)
    manifest = json.loads((a.setup_source/'tools/default_skater_retail_manifest.json').read_text())
    archive = BigArchive(a.game_root/'data/content/createacharacter.big')
    models = work/'models'
    sources = []
    for c in manifest['components']:
        matches = [e for e in archive.entries if e.path.lower().endswith('/0x'+c['model_id'].lower()+'.rx2')]
        if len(matches) != 1: raise ValueError('Missing/ambiguous source model '+c['slot'])
        dest = models/c['slot']/Path(matches[0].path).name
        dest.parent.mkdir(parents=True, exist_ok=True); dest.write_bytes(archive.read(matches[0]))
        sources.append(matches[0].path)
    cac_data = (repo/'private/stock/data/anim/cac_viewer_male.abin').read_bytes()
    cac = ab.AbinFile(cac_data); bind = {}
    for part in next(p for p in cac.poses if p.header.name.startswith('CAC_')).parts:
        ab._place_part_sqts(bind, ab._raw_extract_frame(cac_data, part, 0), part, cac.hierarchy)
    onboard = AnimSource(repo/'private/stock/data/anim/OnBoard.abin')
    class Extended: pass
    ext = Extended()
    ext.parents = list(onboard.parents[:32])+list(cac.hierarchy.parents[32:66])+list(onboard.parents[32:36])
    ext.ref_pose = {i:onboard.ref_pose[i] for i in range(32)}
    ext.ref_pose.update({i:bind[i] for i in range(32,66)})
    ext.ref_pose.update({66+i:onboard.ref_pose[32+i] for i in range(4)})
    source = Path(cg.__file__).read_text()
    old = "{32:'RIGHTTOEBASE_REPARENTED',33:'LEFTTOEBASE_REPARENTED',34:'LEFTHAND_REPARENTED',35:'RIGHTHAND_REPARENTED'}"
    new = "{66:'RIGHTTOEBASE_REPARENTED',67:'LEFTTOEBASE_REPARENTED',68:'LEFTHAND_REPARENTED',69:'RIGHTHAND_REPARENTED'}"
    if old not in source: raise ValueError('Reference converter layout changed')
    ns = dict(vars(cg)); exec(compile(source.replace(old,new),cg.__file__,'exec'),ns)
    glb = work/'character.glb'
    ns['convert'](models,repo/'private',manifest,source=ext,output=glb,geometry_only=True)
    raw = work/'geometry.s3skater'
    subprocess.run([sys.executable,'-B',str(repo/'tools/glb_to_skater.py'),str(glb),str(raw),'--skinned-character',
                    '--native-frames','--rx2-model-root',str(models),
                    '--rx2-parser-dir',str(a.setup_source/'tools/vendor/skate3_anim')],check=True)
    before = a.existing.read_bytes(); after = raw.read_bytes()
    nv, vb, ib, offset = bundle(before); nn, vn, indices, other_offset = bundle(after)
    if nv != nn or ib != indices: raise ValueError('Topology differs; refusing skin transplant')
    worst = 0.
    for i in range(nv):
        # Position, normal and UV0; retain the original native tangent/UV1 bytes.
        old_v = struct.unpack_from('<8f',vb,i*56); new_v = struct.unpack_from('<8f',vn,i*56)
        worst = max(worst,max(abs(x-y) for x,y in zip(old_v,new_v)))
    if worst > 0.00002: raise ValueError(f'Geometry differs ({worst}); refusing skin transplant')
    a.out.parent.mkdir(parents=True,exist_ok=True)
    a.out.write_bytes(before[:offset]+after[other_offset:])
    a.out.with_suffix('.json').write_text(json.dumps(dict(source_archive=str(archive.path),models=sources,
        existing=str(a.existing),output=str(a.out),vertices=nv,geometry_max_error=worst,
        appearance_prefix_preserved=True,joints=struct.unpack_from('<I',after,other_offset)[0]),indent=2))
    print('RESTORED finger weights:',a.out,'geometry error',worst)


if __name__ == '__main__': main()
