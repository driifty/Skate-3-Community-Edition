#!/usr/bin/env python3
"""Export the sky of the DLC worlds whose render location is defined nowhere (SanitariumDLC, DownTownSkateParkNightDLC,
BackLotParkDLC) for tools/prepare_retail_sky.py.

The map-file project's prepare_batch_skies.py stops on those worlds (UNRESOLVED_ENVIRONMENT) because their render_locations
keys (sanitarium, downtownpark_night, backlotpark) exist in no database, base or DLC. TU3 falls back to `default` for a missing
collection (sub_82794FD8 / sub_827950A8, RECOVERED, research/WORLDS.md), so this applies the same fallback and otherwise runs
the same recomp asset pipeline (read only). The sky model / textures come from the world record (fields C7A0A84F018E87BA /
2A0BF629355AFB15): After Dark DIST_skyboxnightdlc (player1p pack), Downtown Night DIST_skyboxnightcreate (creator pack),
Back Lot the default day DIST_skybox.

Usage (package-venv python, it needs the recomp pipeline's dependencies):
  python tools/prepare_dlc_skies.py OUT_DIR WORK_DIR
  python -B tools/prepare_retail_sky.py OUT_DIR/SanitariumDLC.json private/retail-sky/SanitariumDLC.s3skater
  (likewise DownTownSkateParkNightDLC, BackLotParkDLC)
"""
import json,sys
from pathlib import Path
ROOT=Path(r"M:\Skate 3 Modding and saves\Native build\skate 3 map file")
NATIVE=ROOT.parent
REPO=NATIVE/'skate 3 recomp'
sys.path.insert(0,str(REPO)); sys.path.insert(0,str(REPO/'tools/vendor/utt'))
sys.path.insert(0,str(REPO/'tools/vendor/university/tools/vanilla_map_extraction/tools'))
from tools.owned_game.big import BigArchive
from tools.asset_pipeline.vlt import convert, hash64
from tools.asset_pipeline.environment import Collections, NAMES, key_hash, field, world_environment, sky_parameters
from tools.asset_pipeline.sky import _material, _texture
import mdl_parser, rx2_parser
from prepare_hawaiian_dream import _bind_material_groups_by_guid,_group_material_parameters,_material_metadata
DLC=NATIVE.parent/'xbox modding/Skate_3_DLC_(Xenia)/0000000000000000/454108E6/00000002'
OUT=Path(sys.argv[1]); WORK=Path(sys.argv[2]); OUT.mkdir(parents=True,exist_ok=True); WORK.mkdir(parents=True,exist_ok=True)
def extract_database(archive,target):
    entries=[e for e in archive.entries if e.path.startswith('data/db/') and e.path.count('/')==2 and e.path.endswith(('.bin','.vlt'))]
    archive.extract_entries([e for e in entries if not (target/e.path).is_file()],target); return target/'data/db'
game=NATIVE/'skate 3 data/game'
base_db=extract_database(BigArchive(game/'data/big/db.big'),WORK/'base')
names=(REPO/'tools/asset_pipeline/names.txt').read_text().splitlines()+list(NAMES)+['WorldStream']
base=convert(base_db/'skaterschema',base_db/'skatercollections',names)
base_models=BigArchive(game/'data/big/miscload.big')
DEFAULT=hash64('default'); RL=hash64('render_locations')
class C2(Collections):
    def resolve(self,cls,key):
        c=key_hash(cls) if isinstance(cls,str) else cls; k=key_hash(key) if isinstance(key,str) else key
        if c==RL and (c,k) not in self.rows:
            print('   render_locations',hex(k),'not defined -> default (TU3 sub_827950A8 / sub_82794FD8 fallback)')
            k=DEFAULT
        return super().resolve(c,k)
for pk,fn in [("B6B9066330A7A2E23BA51669D0AF30842776D2AF45","player1p_00000000.big"),("E33EB431DFAEDEFFB8CAA1543FB78EC6F9FC853E45","creator_00000000.big")]:
    path=DLC/pk/fn; archive=BigArchive(path)
    streams={Path(e.path).name[:-9] for e in archive.entries if '/world/stream/' in e.path and e.path.lower().endswith('_pres.xst')}
    target=extract_database(archive,WORK/path.stem)
    data={'collections':list(base['collections'])}
    for f in target.glob('*.vlt'):
        try: data['collections'].extend(convert(base_db/'skaterschema',f.with_suffix(''),names)['collections'])
        except Exception as e: print('DB ERR',f,e)
    cols=C2(data)
    resources={e.path.casefold():(base_models,e) for e in base_models.entries}
    resources.update({e.path.casefold():(archive,e) for e in archive.entries})
    for (cls,_),row in cols.rows.items():
        if cls!=key_hash('world'): continue
        fields,_=cols.resolve('world',row['key']); stream=field(fields,'WorldStream')
        if stream not in streams: continue
        print(stream,row['key'])
        env=world_environment(cols,row['key'])
        def resource(n):
            s,e=resources[('data/content/'+n+'.rx2').casefold()]; return s.read(e)
        raw=resource(env['sky_model']); model=mdl_parser.parse_rx2(raw); table=rx2_parser.RX2File(raw); table.parse()
        ch=_material(raw,table); tex=rx2_parser.parse_rx2(resource(env['sky_textures']))
        diffuse=_texture(tex,ch['diffuse']); sun=_texture(tex,ch['specular'])
        shader=next(p.value for p in model.materials if p.kind=='AttribulatorMaterialName' and p.value.startswith('sky.'))
        env.update(sky_parameters(cols,shader))
        groups,b=_bind_material_groups_by_guid(raw,_group_material_parameters(model.materials),len(model.meshes),allow_import_order_fallback=True)
        idx=[i for i in range(len(model.meshes)) if _material_metadata(groups,i)['shader_name'].startswith('sky.')]
        assert len(idx)==1
        mesh=model.meshes[idx[0]]
        name=stream.removeprefix('DIST_').removeprefix('Dist_')
        (OUT/f'{name}.rgba').write_bytes(diffuse.rgba); (OUT/f'{name}.sun.rgba').write_bytes(sun.rgba)
        d=dict(sky_geometry_binding='mesh_descriptor_material_handle',sky_mesh_indices=idx,width=diffuse.width,height=diffuse.height,sun_width=sun.width,sun_height=sun.height,positions=mesh.vertices.tolist(),uvs=mesh.uvs.tolist(),indices=mesh.faces.reshape(-1).tolist(),environment=env,source_archive=str(path),source_sha256=row['sha256'])
        (OUT/f'{name}.json').write_text(json.dumps(d),encoding='utf-8')
        print('  OK',name,env['sky_model'],env['location_chain'],diffuse.width,diffuse.height,sun.width,sun.height)
