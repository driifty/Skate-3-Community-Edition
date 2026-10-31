"""Export original marquee recipe textures and RX2/VLT shader parameters.

Private outputs only. Uses the existing read-only reference DB resolver; never
uses the default player's slot textures for another character. XML material
types are authoring labels, not runtime shader collection names.
"""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import re
import struct
import sys
import xml.etree.ElementTree as ET


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--setup-source', type=Path, required=True)
    ap.add_argument('--game-root', type=Path, required=True)
    ap.add_argument('--work', type=Path, required=True)
    ap.add_argument('--collections', type=Path, required=True)
    ap.add_argument('--template', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--only', required=True)
    a = ap.parse_args()
    if 'private' not in a.out.resolve().parts:
        raise ValueError('Game-derived material inputs must stay private')
    sys.path.insert(0, str(a.setup_source))
    sys.path.insert(0, str(a.setup_source / 'tools'))
    import extract_default_skater as extractor
    parser = extractor.import_rx2_parser(a.setup_source / 'tools/vendor/utt')
    from tools.asset_pipeline.environment import Collections, key_hash
    from tools.asset_pipeline.marquee_assets import Resources
    from tools.owned_game.big import BigArchive
    resources = Resources(BigArchive(a.game_root / 'data/content/marquee.big'))
    collections = Collections(json.loads(a.collections.read_text()))
    template = json.loads(a.template.read_text())
    a.out.mkdir(parents=True, exist_ok=True)
    for recipe in a.only.split(','):
        if not re.fullmatch(r'[a-z0-9_]+', recipe):
            raise ValueError('Unsafe recipe key')
        xml = a.work / 'source/data/content/recipe/marquee' / (recipe + '.xml')
        root = ET.parse(xml).getroot()
        mats = {m.attrib['id']: m for m in root.findall('mat')}
        data = copy.deepcopy(template)
        data['materials'] = []
        for comp in root.findall('comp'):
            slot = comp.attrib['n']
            lods = comp.findall("mod/lod[@idx='0']")
            if len(lods) != 1:
                raise ValueError(f'{recipe}/{slot}: ambiguous LOD0')
            lod = lods[0]
            rx2 = a.work / recipe / 'models' / slot / (lod.attrib['arenaid'] + '.rx2')
            shaders = set(re.findall(rb'character\.[A-Za-z0-9_]+', rx2.read_bytes()))
            if len(shaders) != 1:
                raise ValueError(f'{recipe}/{slot}: ambiguous runtime shader {shaders}')
            shader = shaders.pop().decode()
            family, variant = shader.split('.')
            fields, chain = collections.resolve('material_' + family, variant)
            material = mats[lod.find('matinst/matvar').attrib['id']]
            textures = {}
            for sp in material.findall('sp'):
                role = sp.attrib['chn']
                if role not in ('diffuse', 'normal', 'specular', 'alpha', 'decal', 'decal2'):
                    continue
                tid = sp.attrib['id'].removeprefix('0x')
                png = a.work / 'decoded' / (tid + '.png')
                if not png.is_file():
                    raw = a.work / 'source/data/content/marquee/texture' / ('0x' + tid + '.rx2')
                    if not raw.is_file():
                        raw.parent.mkdir(parents=True, exist_ok=True)
                        raw.write_bytes(resources.read('data/content/marquee/texture/0x' + tid + '.rx2'))
                    extractor.decode_texture(parser, raw, png)
                textures[role] = dict(texture_id=tid, decoded_png=str(png.resolve()), sha256=digest(png))
            data['materials'].append(dict(slot=slot, rx2_shader=shader,
                effect=fields[key_hash('effect')]['data'],
                m_params=[list(struct.unpack('>4f', bytes.fromhex(raw)))
                          for raw in fields[key_hash('m_params')]['array']['items']],
                resolved_inheritance_chain=chain, instance_modulate_colors=[[1.] * 4, [1.] * 4],
                decoded_textures_rgba=textures,
                source=dict(rx2=str(rx2), rx2_sha256=digest(rx2), recipe_material=material.attrib,
                            modulation_policy='PROVISIONAL white; no binary recipe colour record recovered')))
        data['pro_recipe'] = dict(key=recipe, xml=str(xml), sha256=digest(xml),
                                  collections_sha256=digest(a.collections))
        target = a.out / (recipe + '.inputs.json')
        target.write_text(json.dumps(data, indent=2) + '\n')
        print(recipe, len(data['materials']), sorted({m['effect'] for m in data['materials']}))


if __name__ == '__main__':
    main()
