"""Refresh relocated native inputs with owned raw textures and recipe RGB floats.

Uses the existing verified material-parameter export; does not bake recipe tint
into RGBA8 before the original shader's diffuse-square operation.
"""
import argparse
import hashlib
import json
from pathlib import Path
import sys


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--setup-source',type=Path,required=True)
    ap.add_argument('--game-root',type=Path,required=True)
    ap.add_argument('--inputs',type=Path,required=True)
    ap.add_argument('--out',type=Path,required=True)
    a=ap.parse_args();sys.dont_write_bytecode=True
    sys.path[:0]=[str(Path(__file__).resolve().parents[1]),str(a.setup_source),str(a.setup_source/'tools')]
    from export_character_inputs import recipe_colour_rows
    from tools.owned_game.big import BigArchive
    import extract_default_skater as extractor
    parser=extractor.import_rx2_parser(a.setup_source/'tools/vendor/utt')
    manifest=json.loads((a.setup_source/'tools/default_skater_retail_manifest.json').read_text())
    misc=BigArchive(a.game_root/'data/big/miscload.big')
    recipe=next(e for e in misc.entries if e.path.endswith('/SavedRecipeFallbackMale.bin'))
    raw_recipe=misc.read(recipe)
    if hashlib.sha256(raw_recipe).hexdigest().lower()!=manifest['preset']['recipe_sha256'].lower():raise ValueError('Fallback recipe hash differs')
    colours=recipe_colour_rows(raw_recipe,manifest['preset']['payload_offset'])
    archive=BigArchive(a.game_root/'data/content/createacharacter.big')
    entries={e.path.lower():e for e in archive.entries}
    data=json.loads(a.inputs.read_text());root=a.out.parent/'raw-textures';root.mkdir(parents=True,exist_ok=True)
    for material in data['materials']:
        comp=next(c for c in manifest['components'] if c['slot']==material['slot'])
        matches=[c for c in colours if c['model_id']==comp['asset_id'] and c['material_id']==comp['material_id']]
        if len(matches)>1:raise ValueError('Ambiguous recipe colour')
        material['instance_modulate_colors']=[matches[0]['base_rgb']+[1.],matches[0]['highlight_rgb']+[1.]] if matches else [[1.]*4,[1.]*4]
        material['recipe_color_record']=matches[0] if matches else None
        for role,record in material['decoded_textures_rgba'].items():
            tid=record['texture_id'].removeprefix('0x').lower()
            entry=entries['data/content/createacharacter/texture/0x'+tid+'.rx2']
            raw=root/(tid+'.rx2');png=root/(tid+'.png')
            if not png.exists():raw.write_bytes(archive.read(entry));extractor.decode_texture(parser,raw,png)
            record['decoded_png']=str(png.resolve());record['sha256']=hashlib.sha256(png.read_bytes()).hexdigest()
    data['recipe_color_records']=colours
    data['refresh_provenance']={'archive':str(archive.path),'recipe_sha256':hashlib.sha256(raw_recipe).hexdigest(),'texture_policy':'original RGBA; linear recipe modulation is separate'}
    a.out.write_text(json.dumps(data,indent=2));print('Refreshed',len(data['materials']),'owned material inputs:',a.out)


if __name__=='__main__':main()
