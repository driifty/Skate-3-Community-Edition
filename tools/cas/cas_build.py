#!/usr/bin/env python3
"""Build the player's skater from a Create-A-Skater profile: the old project's CAC worker assembles character.glb from the
selected parts (customisation_worker.build), then tools/glb_to_skater.py makes the viewer's skinned .s3skater.

Usage (old project's venv): python -B tools/cas/cas_build.py private/cas/profile.json private/cas/custom.s3skater
Prints BUILT <path> or ERROR <message>; exit code 0 on success. The deck viewer runs it when Create-A-Skater closes with changes.
"""
import argparse, json, subprocess, sys
from pathlib import Path


def load_profile(path):
    """profile.json as the worker writes it, or the deck viewer's flat profile.txt (see tools/cas/cas_setup.py)."""
    if path.suffix != '.txt':
        return json.loads(path.read_text())
    profile = {'selections': {}, 'morphs': {}, 'truck': 0.7, 'wheel': 0.7, 'posture': 0}
    for line in path.read_text(encoding='utf-8').splitlines():
        f = line.split('	')
        if f[0] == 'select' and len(f) >= 4:
            profile['selections'][f[1]] = {'asset_id': f[2], 'material_id': f[3]}
        elif f[0] == 'scalar' and len(f) >= 3:
            if f[1].startswith('morphs.'):
                profile['morphs'][f[1][7:]] = float(f[2])
            else:
                profile[f[1]] = float(f[2])
        elif f[0] == 'posture' and len(f) >= 2:
            profile['posture'] = int(f[1])
        elif f[0] in ('skin', 'beard') and len(f) >= 2:
            profile[f[0]] = f[1]
        elif f[0] == 'corrected':
            profile['corrected'] = True
        elif f[0] == 'male' and len(f) >= 2:  # Create-A-Skater record gender (assets/create_skater.cpp profile_text)
            profile['male'] = f[1] != '0'
        elif f[0] == 'colour' and len(f) >= 3:  # COLOURIZED_SLOT -> cac_colour name (the record; tints below apply it)
            profile.setdefault('colours', {})[f[1]] = f[2]
        elif f[0] == 'tint' and len(f) >= 4:  # slot, cac_colour base RGB, highlight RGB (CASAssembler::CorrectColours)
            profile.setdefault('tints', {})[f[1]] = ([float(x) for x in f[2].split(',')], [float(x) for x in f[3].split(',')])
        elif f[0] == 'stamp' and len(f) >= 8:  # stamped part slot, stamp (Misc) material id, {Rotate, Scale, TranslateX, TranslateY}, zone slot
            profile.setdefault('stamps', {})[f[1]] = (f[2], [float(x) for x in f[3:7]], int(f[7]))
    return profile


def decoded_texture(repo, setup_source, game_root, texture):
    """A createacharacter.big texture decoded the way the old worker does (private/customisation/source + decoded)."""
    dest = repo / 'private/customisation/decoded' / (texture['id'] + '.png')
    if dest.is_file():
        return dest
    from tools.extract_default_skater import import_rx2_parser, decode_texture
    source = repo / 'private/customisation/source' / texture['path']
    if not source.is_file():
        from tools.owned_game.big import BigArchive
        archive = BigArchive(game_root / 'data/content/createacharacter.big')
        entry = next(e for e in archive.entries if e.path.lower() == texture['path'].lower())
        source.parent.mkdir(parents=True, exist_ok=True)
        source.write_bytes(archive.read(entry))
    dest.parent.mkdir(parents=True, exist_ok=True)
    decode_texture(import_rx2_parser(setup_source / 'tools/vendor/utt'), source, dest)
    return dest


def custom_graphic(placement):
    """A zone's i_customGraphic as the 2 x 3 map from the part's second UV (x, y) to the stamp sheet: rows (a, b, c), (d, e, f)
    with U = a x + b y + c, V = d x + e y + f. TU3 binds the stamp material's 'decal' texture (CharacterEntity::
    CreateCopyFromComponents 0x82C25AE0) and the cacstamp vertex programs map the second UV set into it with i_customGraphic,
    which SkaterPresEntity (0x82784B88) builds per zone with 0x82C2E3A8 (run concretely, research/private/tu3/vmx_run.py):
    U = s (c u - n v) + .5, V = 2 s (n u + c v) + .5, u = x + tx - .5, v = y + ty - .5 (c, n = cos, sin of Rotate; s = Scale).
    The bank keeps the map the skater was built with (words 20..25); the set redraws a zone live from the record (map.frag)."""
    import math
    rot, scale, tx, ty = placement
    c, n = math.cos(rot), math.sin(rot)
    u0, v0 = tx - .5, ty - .5
    return [scale * c, -scale * n, scale * (c * u0 - n * v0) + .5,
            2 * scale * n, 2 * scale * c, 2 * scale * (n * u0 + c * v0) + .5]


# Fallback only (a shared-bank part part_profiles could not rebuild): the native banks' i_modulateColor registers per pixel
# program (base, then highlight where the program reads one). INFERRED: located in private/character-native.s3matx as the rows
# tools/generate_character_shader.py wrote from instance_modulate_colors.
MODULATE_REGISTERS = {'cac_hair_defaultPS': (16, 17), 'cac_hair_ropa_defaultPS': (16, 17), 'cac_cloth_defaultPS': (23,),
                      'cac_face_defaultPS': (23,), 'cacstamp_skin_defaultPS': (23,), 'cacstamp_shift_defaultPS': (23,)}
BANK_HEADER = 32  # tools/generate_character_shader.py HEADER (words before the 256 float4 registers)


def program_id(name):
    import hashlib
    return int.from_bytes(hashlib.sha256(name.encode()).digest()[:4], 'little')


def tint_bank(pixels, tint):
    """A kind-4 native bank (one RGBA8 row of u32 words) with its modulate rows set to the tint (white without one)."""
    import struct
    words = list(struct.unpack('<%dI' % (len(pixels) // 4), pixels))
    registers = next((r for name, r in MODULATE_REGISTERS.items() if program_id(name) == words[7]), ())
    rows = [tint[0], tint[1]] if tint else [[1.0, 1.0, 1.0], [1.0, 1.0, 1.0]]
    for register, rgb in zip(registers, rows):
        at = BANK_HEADER + register * 4
        if words[at] == 0x7fc00000:  # unbound: the program does not read it
            continue
        words[at:at + 4] = struct.unpack('<4I', struct.pack('<4f', *rgb, 1.0))
    return struct.pack('<%dI' % len(words), *words)


def tinted_glb(glb, tints, output):
    """character.glb with each Retail_<slot> material's base colour factor set to its tint (white without one): the viewer's
    approximate shading bakes the factor into the base texture (tools/glb_to_skater.py)."""
    import struct
    data = glb.read_bytes()
    size = struct.unpack_from('<I', data, 12)[0]
    doc = json.loads(data[20:20 + size])
    for m in doc.get('materials', []):
        slot = m.get('name', '').removeprefix('Retail_')
        m.setdefault('pbrMetallicRoughness', {})['baseColorFactor'] = [*(tints[slot][0] if slot in tints else [1.0, 1.0, 1.0]), 1.0]
    text = json.dumps(doc, separators=(',', ':')).encode()
    text += b' ' * (-len(text) % 4)
    rest = data[20 + size:]
    output.write_bytes(data[:8] + struct.pack('<I', 12 + 8 + len(text) + len(rest)) + struct.pack('<I', len(text)) + b'JSON' + text + rest)


def fixed_material_loops(customisation_worker):
    """A CAC part names one material, but two models carry a second material loop with a single choice (the female head's
    'lambert1', one outer torso); the old catalog check wants an id per loop, so pass that one. The parsed model still has
    one renderable mesh, built with the part's material (HOST: the extra loop is not drawn separately)."""
    original = customisation_worker.selected_paths

    def selected_paths(catalog, selections):
        for selection in selections:
            for component in catalog['components']:
                for model in component['models']:
                    if component['slot'] != selection['slot'] or model['id'] != selection['asset_id']:
                        continue
                    lod = next((l for l in model['lods'] if l['index'] == selection['lod']), None)
                    if lod and len(lod['material_instances']) > len(selection['material_ids']):
                        extra = lod['material_instances'][len(selection['material_ids']):]
                        if all(len(choices) == 1 for choices in extra):
                            selection['material_ids'] = selection['material_ids'] + [choices[0]['id'] for choices in extra]
        return original(catalog, selections)
    customisation_worker.selected_paths = selected_paths


def undriven_morphs():
    """TU3 drives only the morph targets cac_morph_params names (global_fat / global_thin / local_*); the female heads also carry
    global_ethnicity_* targets that no code names (the image has no such string), so they stay at weight 0 instead of failing
    the old converter's recipe mapping."""
    from tools.asset_pipeline import character_glb
    original = character_glb.morph_weight

    def morph_weight(name, recipe):
        try:
            return original(name, recipe)
        except RuntimeError:
            return 0.0
    character_glb.morph_weight = morph_weight


def gendered(customisation_worker, male):
    """The worker only admits male / unisex parts. For a female record admit female parts instead: its Gender flag reads
    female parts as unisex and male parts as female, so the same dependency choices pick the female arms, legs and hair."""
    if male:
        return
    original = customisation_worker.flag

    def flag(item, key):
        value = original(item, key)
        if key == 'Gender':
            return {'female': 'unisex', 'male': 'female'}.get(value, value)
        return value
    customisation_worker.flag = flag


def default_slots(setup_source, selections):
    """The slots wearing the default skater's own part (the ones the shared banks hold)."""
    manifest = json.loads((setup_source / 'tools/default_skater_retail_manifest.json').read_text())
    return {c['slot'] for c in manifest['components']
            if (selections.get(c['slot']) or {}).get('asset_id') == c['asset_id'] and (selections.get(c['slot']) or {}).get('material_id') == c['material_id']}


def part_profiles(repo, models, selections, tints, stamps=None, decal=None):
    """Native profiles (S3MATX entries) for every selected part, built the way the default skater's are
    (tools/export_character_inputs.py + tools/generate_character_shader.py make_bank): the part's RX2 names its shader
    (character.<variant>), VLT material_character <variant> gives the effect and m_params, the effect's translated program
    (private/character-native-programs.json, generate_character_shader.py --programs-meta) the bank layout, and the part's
    decoded textures the inputs; i_modulateColor1 / 2 take the part's tint. For the default skater's parts this reproduces
    private/character-native.s3matx bit for bit. Returns (entries, built slots, notes); a part that cannot be built falls
    back to the shared bank (its default part) or the approximate shading."""
    import re
    import struct
    from PIL import Image
    meta_path = repo / 'private/character-native-programs.json'
    if not meta_path.exists():
        return [], set(), ['no private/character-native-programs.json: custom parts use the approximate shading']
    sys.path.insert(0, str(repo / 'tools'))
    from generate_character_shader import make_bank
    from tools.asset_pipeline.environment import Collections, key_hash
    programs = json.loads(meta_path.read_text())['programs']
    data = json.loads((repo / 'private/character-native-inputs.json').read_text())
    collections = Collections(json.loads((repo / 'private/npcs/skater-collections.json').read_text()))
    catalog = json.loads((repo / 'private/customisation/catalog.json').read_text())
    entries, built, notes = [], set(), []
    for slot, selection in selections.items():
        try:
            rx2 = next((models / slot).glob('*.rx2'))
            shader = re.search(rb'character\.([a-z_0-9]+)', rx2.read_bytes())
            fields, _ = collections.resolve('material_character', shader[1].decode())
            effect = fields[key_hash('effect')]['data']
            meta = programs[effect + '_defaultPS']
            textures = {t['channel']: repo / 'private/customisation/decoded' / (t['id'] + '.png')
                        for t in catalog['materials'][selection['material_id']]['textures']}
            tint = tints.get(slot) if tints else None
            material = {'slot': slot, 'decoded_textures_rgba': {role: str(path) for role, path in textures.items()},
                        'm_params': [list(struct.unpack('>4f', bytes.fromhex(raw))) for raw in fields[key_hash('m_params')]['array']['items']],
                        'instance_modulate_colors': [[*tint[0], 1.0], [*tint[1], 1.0]] if tint else [[1.0] * 4, [1.0] * 4]}
            bank = make_bank(material, data, meta, program_id(effect + '_defaultPS'))
        except Exception as exc:  # missing program / texture / VLT row: approximate shading for this part
            notes.append(f'{slot}: {type(exc).__name__} {exc}')
            continue
        name = 'Retail_' + slot
        stamped = None
        if stamps and slot in stamps and decal and bank[10] & (1 << 4):  # the program samples i_decal (ROLES i_decal = 4)
            try:
                material_id, placement, zone = stamps[slot]
                stamped = decal(material_id)
                bank[12] = zone + 1  # map.frag: this part's i_decal coordinate is its zone's i_customGraphic x the second UV
                bank[20:26] = struct.unpack('<6I', struct.pack('<6f', *custom_graphic(placement)))
            except Exception as exc:
                notes.append(f'{slot}: stamp {type(exc).__name__} {exc}')
        entries.append((name, 4, Image.frombytes('RGBA', (len(bank), 1), struct.pack('<%dI' % len(bank), *bank))))
        for role, kind in (('diffuse', 5), ('normal', 6), ('specular', 7), ('alpha', 8)):
            if role in textures:
                entries.append((name, kind, Image.open(textures[role]).convert('RGBA')))
        entries.append((name, 9, stamped or Image.new('RGBA', (1, 1), (0, 0, 0, 0))))  # i_decal: the stamp sheet, else none
        entries.append((name, 10, Image.new('RGBA', (1, 1), (0, 0, 0, 0))))  # i_decal2: no producer recovered (as the default banks)
        built.add(slot)
        notes.append(f'{slot}: native {effect}' + (' + stamp' if stamped else ''))
    packed = []
    for name, kind, image in entries:
        raw, pixels = name.encode(), image.tobytes()
        packed.append(struct.pack('<H', len(raw)) + raw + struct.pack('<IIII', kind, image.width, image.height, len(pixels)) + pixels)
    return packed, built, notes


def filtered_banks(repo, setup_source, selections, output, tints=None, extra=(), built=frozenset()):
    """The viewer's material banks (private/character-native.s3matx: native shader profiles + decoded textures,
    private/skater-materials.s3matx: normal / specular maps) are keyed by slot ("Retail_<slot>") and hold the DEFAULT
    skater's parts. Next to the build write copies that keep only the slots wearing that same part, so a different part is
    never drawn with the default part's textures (it falls back to the approximate shading); the kept native profiles take
    the record's colours."""
    import struct
    same = default_slots(setup_source, selections)
    for source, suffix in (('character-native.s3matx', '.native.s3matx'), ('skater-materials.s3matx', '.materials.s3matx')):
        path = repo / 'private' / source
        if not path.exists():
            continue
        data = path.read_bytes()
        if data[:8] != b'S3MATX01':
            continue
        count, at, kept = struct.unpack_from('<I', data, 8)[0], 12, []
        for _ in range(count):
            n = struct.unpack_from('<H', data, at)[0]
            name = data[at + 2:at + 2 + n].decode('utf-8')
            kind, size = struct.unpack_from('<I', data, at + 2 + n)[0], struct.unpack_from('<I', data, at + 2 + n + 12)[0]
            end = at + 2 + n + 16 + size
            slot = name[len('Retail_'):] if name.startswith('Retail_') else None
            if slot is None or slot in same and not (suffix == '.native.s3matx' and slot in built):
                entry = data[at:end]
                if kind == 4 and slot is not None and tints is not None:
                    head = at + 2 + n + 16
                    entry = data[at:head] + tint_bank(data[head:end], tints.get(slot))
                kept.append(entry)
            at = end
        if suffix == '.native.s3matx':
            kept += extra
        (output.parent / (output.stem + suffix)).write_bytes(b'S3MATX01' + struct.pack('<I', len(kept)) + b''.join(kept))


def main():
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser()
    ap.add_argument('profile', type=Path)
    ap.add_argument('output', type=Path)
    ap.add_argument('--setup-source', type=Path, default=repo.parent / 'skate 3 recomp/target/release-packages/20261024-200354-6868/setup-source')
    ap.add_argument('--game-root', type=Path, default=repo.parent / 'skate 3 data/game')
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source))
    from tools.asset_pipeline import customisation_worker
    profile = load_profile(a.profile)
    gendered(customisation_worker, profile.pop('male', True))
    fixed_material_loops(customisation_worker)
    undriven_morphs()
    profile.pop('colours', None)
    tints = profile.pop('tints', None)
    stamps = profile.pop('stamps', None)
    if profile.pop('corrected', False):  # the deck viewer already applied TU3's CASAssembler::Correct: build exactly these parts
        import copy
        customisation_worker.resolve = lambda catalog, requested: copy.deepcopy(requested)
    try:
        result = customisation_worker.build({'assets': str(repo), 'game_root': str(a.game_root)}, profile)
    except Exception as exc:
        print('ERROR', exc)
        return 1
    glb = repo / result['scene']
    source = glb
    if tints is not None:  # the worker's cached build keeps the default skater's tints; colour a copy beside the output
        source = a.output.with_suffix('.glb')
        tinted_glb(glb, tints, source)
    subprocess.run([sys.executable, '-B', str(repo / 'tools/glb_to_skater.py'), str(source), str(a.output), '--skinned-character', '--native-frames',
                    '--rx2-model-root', str(glb.parent / 'models'), '--rx2-parser-dir', str(a.setup_source / 'tools/vendor/skate3_anim')], check=True)
    if source != glb:
        source.unlink()
    selections = result['profile']['selections']
    catalog = json.loads((repo / 'private/customisation/catalog.json').read_text())

    def decal(material):
        from PIL import Image
        texture = next(t for t in catalog['materials'][material]['textures'] if t['channel'] == 'decal')
        return Image.open(decoded_texture(repo, a.setup_source, a.game_root, texture)).convert('RGBA')
    extra, built, notes = part_profiles(repo, glb.parent / 'models', selections, tints, stamps, decal)
    for note in notes:
        print('NATIVE', note)
    filtered_banks(repo, a.setup_source, selections, a.output, tints, extra, built)
    print('BUILT', a.output)
    return 0


if __name__ == '__main__':
    sys.exit(main())
