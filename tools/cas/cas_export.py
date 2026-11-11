#!/usr/bin/env python3
"""Export the Create-A-Skater data the deck viewer's FrontEndState_CaC port reads (private, game-derived; read-only on the game).

  private/menu/cas/parts.txt    one row per CAC part = (model, material variant) of the authored part database
                                content/createacharacter.big data/content/recipe/createacharacter/cas_db_*.xml, in the
                                file's order (comp -> mod -> lod 0 matvar). Columns: slot model_id material_id cost, the
                                TU3 byte flags, the 44 TU3 string fields, the five float4 stamp fields (see FIELDS below)
                                and the thumbnail (fe\\cas\\... path TU3 builds in GetThumbnailPath 0x82604958, or '-').
  private/menu/cas/attrib.txt   the cac_* / sponsor collections the state reads (coll class key name parent field=value ..., tabs)
  private/menu/cas/thumbs/...   the fe/cas thumbnail RX2 files from big/fedynamic.big (same relative paths); the deck viewer no
                                longer reads these (it reads big/fedynamic.big at run time, research/CAS_SKATER_PHOTO.md 6)
  private/menu/cas/gestures/... the cac_<gender>_<gesture>.abin clips from big/miscload.big

TU3 part layout (RECOVERED, CACPart::SetUp 0x82DDE1B8): u64 model, u64 material, u32 cost, five float4 (StampBorderConstraint,
StampUVConstraintQ1..Q4), ten u8 (ComponentType then the nine Is* flags, case-insensitive alphabetical) and 44 u16 string ids
(case-insensitive alphabetical). The XML carries the same named fields; the binary part file itself is not shipped separately.
Run: python -B tools/cas/cas_export.py [--game-root "../skate 3 data/game"] [--rust-root "../skate 3 recomp"]
"""
import argparse
import json
import re
import sys
from pathlib import Path

SLOTS = ['Arm', 'Leg', 'Hair', 'Rostral', 'Torso', 'Feet', 'Accessory', 'Equipment', 'Skeleton', 'Organ', 'Misc', 'SkateBoard',
         'SkateTruck', 'SkateWheel', 'Beard', 'Pants', 'Underwear', 'Sock', 'Hat', 'Belt', 'Glasses', 'WristItem', 'InnerTorso',
         'OuterTorso', 'Piercings', 'Jewellery']  # Sk8::CAC::CACPartDB::mPartSlotNames 0x82FCA0A0
FLAGS = ['IsColourizable', 'IsDefault', 'IsDefaultWearStyle', 'IsLayeredType', 'IsLogoable', 'IsNecklaceRemoved', 'IsSkinned',
         'IsTattooViewingChoice', 'IsUsedInGame']
STRINGS = ['AlternateMaterialName', 'ArmModelRequired', 'ArmModelType', 'CostCategory', 'CostumeID', 'DeckColour', 'DescriptionID',
           'DlcID', 'EyebrowColour', 'EyebrowStyle', 'EyeColour', 'FacialHairColour', 'FacialHairStyle', 'Gender',
           'HairlineShadowColour', 'HairlineShadowStyle', 'HairModelType', 'HairStyle', 'HatOrientation', 'HatType', 'InnerCutType',
           'InnerCutTypeRequired', 'LegModelRequired', 'LegModelType', 'Location', 'ManufacturerID', 'MaterialVariantName',
           'ModelName', 'OuterTorsoMaterial', 'OuterTorsoModel', 'RequiresHairlineShadowStyle', 'RequiresHairModelType',
           'RequiresRemovalOfComponents', 'RequiresSockStyle', 'SkinNormal', 'SkinTone', 'SockStyle', 'SponsorUnlock',
           'StyleSubcategory', 'SupportsWristItem', 'TattooCategory', 'TopType', 'Unlock', 'WearStyle']
FLOAT4 = ['StampBorderConstraint', 'StampUVConstraintQ1', 'StampUVConstraintQ2', 'StampUVConstraintQ3', 'StampUVConstraintQ4']
CLASSES = {'cac_asset_attribute', 'cac_body', 'cac_camera', 'cac_colour', 'cac_colour_zone', 'cac_details', 'cac_fe_morph_settings',
           'cac_hidden_unlocks', 'cac_morph_params', 'cac_posture', 'cac_presets', 'cac_stamp_zone', 'cac_tattoo_categories',
           'cac_tattoo_category_order', 'cac_unlock_sponsors', 'cas_piercing_zone', 'sponsor', 'camera_shots'}


def ud(block):
    return {m.group(1): m.group(2) for m in re.finditer(r'<cas\.(\w+) value="([^"]*)"', block)}


def cell(v):
    v = v.replace('\t', ' ').replace('\n', ' ')
    return v if v else '-'


def value(v):
    """One attrib field value as text: numbers, vectors (comma joined), refs as class:key:name, arrays as | joined."""
    if isinstance(v, bool):
        return '1' if v else '0'
    if isinstance(v, (int, float)):
        return repr(v)
    if isinstance(v, str):
        return v
    if isinstance(v, list):
        return ','.join(value(x) for x in v) if all(isinstance(x, (int, float)) for x in v) else '|'.join(value(x) for x in v)
    if isinstance(v, dict):
        if 'class' in v and 'key' in v:
            return f"{v['class']}:{v['key']}:{v.get('name', '')}"
        if 'u32_words' in v:
            return ','.join(str(w) for w in v['u32_words'])
        if 'raw_hex' in v:
            return v['raw_hex']
    return json.dumps(v, separators=(',', ':'))


def main():
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser()
    ap.add_argument('--game-root', type=Path, default=repo.parent / 'skate 3 data/game')
    ap.add_argument('--rust-root', type=Path, default=repo.parent / 'skate 3 recomp')
    ap.add_argument('--collections', type=Path, default=repo / 'private/mission-data/collections.jsonl')
    a = ap.parse_args()
    sys.path.insert(0, str(a.rust_root))
    from tools.owned_game.big import BigArchive
    out = repo / 'private/menu/cas'
    (out / 'thumbs').mkdir(parents=True, exist_ok=True)
    (out / 'gestures').mkdir(parents=True, exist_ok=True)

    fe = BigArchive(a.game_root / 'data/big/fedynamic.big')
    thumbs = set()
    for e in fe.entries:
        p = e.path.replace('\\', '/')
        if p.lower().startswith('data/fe/cas/') and p.lower().endswith('.rx2'):
            rel = p[len('data/fe/cas/'):].lower()
            dest = out / 'thumbs' / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            if not dest.exists():
                dest.write_bytes(fe.read(e))
            thumbs.add(rel[:-4])
    misc = BigArchive(a.game_root / 'data/big/miscload.big')
    gestures = 0
    for e in misc.entries:
        p = e.path.replace('\\', '/')
        if p.lower().startswith('data/anim/gesture/cac_'):
            dest = out / 'gestures' / p.split('/')[-1].lower()
            if not dest.exists():
                dest.write_bytes(misc.read(e))
            gestures += 1

    cac = BigArchive(a.game_root / 'data/content/createacharacter.big')
    entry = next(e for e in cac.entries if re.search(r'recipe/createacharacter/cas_db_.*\.xml$', e.path.replace('\\', '/').lower()))
    xml = cac.read(entry).decode('utf-8')
    materials = {m.group(1).lower(): ud(m.group(2)) for m in re.finditer(r'<mat id="0x([0-9a-fA-F]+)"[^>]*>(.*?)</mat>', xml, re.S)}
    rows, missing_thumbs = [], 0
    for comp in re.finditer(r'<comp n="(\w+)">(.*?)</comp>', xml, re.S):
        slot = comp.group(1)
        if slot not in SLOTS:
            raise SystemExit('unknown slot ' + slot)
        for mod in re.finditer(r'<mod id="0x([0-9a-fA-F]+)" n="([^"]+)">(.*?)</mod>', comp.group(2), re.S):
            model_flags = ud(mod.group(3).split('<lod', 1)[0])
            lod0 = re.search(r'<lod idx="0".*?</lod>', mod.group(3), re.S)
            if not lod0:
                continue
            for var in re.finditer(r'<matvar id="0x([0-9a-fA-F]+)" n="([^"]+)"', lod0.group(0)):
                mat_flags = materials.get(var.group(1).lower(), {})
                f = {**model_flags, **{k: v for k, v in mat_flags.items() if v}}
                f.setdefault('ModelName', mod.group(2))
                f['ModelName'] = f.get('ModelName') or mod.group(2)
                f['MaterialVariantName'] = var.group(2)
                gender = f.get('Gender', '')
                # GetThumbnailPath: feet use the skater's gender (resolved at runtime: '*'); gendered parts their own
                prefix = '*/' if slot == 'Feet' else (gender + '/' if gender in ('male', 'female') else '')
                thumb = (prefix + slot + '/' + mod.group(2) + '_' + var.group(2)).lower()
                probe = thumb.replace('*/', (gender if gender in ('male', 'female') else 'male') + '/')
                if probe not in thumbs:
                    missing_thumbs += 1
                cols = [slot, mod.group(1).lower(), var.group(1).lower(), f.get('Cost', '') or '-']
                cols += [cell(f.get(k, '')) for k in FLAGS] + [cell(f.get(k, '')) for k in STRINGS] + [cell(f.get(k, '')) for k in FLOAT4]
                cols.append(thumb)
                rows.append('\t'.join(cols))
    header = '\t'.join(['#slot', 'model', 'material', 'Cost'] + FLAGS + STRINGS + FLOAT4 + ['thumbnail'])
    (out / 'parts.txt').write_text(header + '\n' + '\n'.join(rows) + '\n', encoding='utf-8')

    lines = []
    with a.collections.open(encoding='utf-8') as fh:
        for line in fh:
            r = json.loads(line)
            if r['class'] not in CLASSES:
                continue
            fields = [f'{k}={value(v.get("value"))}'.replace('\t', ' ') for k, v in r['fields'].items()]
            lines.append('\t'.join(['coll', r['class'], r['key'], r['name'] or '-', r.get('parent_name') or '-'] + fields))
    (out / 'attrib.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8')
    print('parts', len(rows), 'thumbnails', len(thumbs), 'missing thumbnails', missing_thumbs, 'gestures', gestures, 'collections', len(lines))


if __name__ == '__main__':
    main()
