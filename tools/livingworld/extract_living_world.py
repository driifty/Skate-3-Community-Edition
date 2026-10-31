#!/usr/bin/env python3
"""Build private/livingworld/<District>.json: the district's living-world population data, resolved to names. Read-only.

Inputs (all from the user's own game data; nothing invented):
  * content/worldDIST_<District>.big   cSim_*.xsf streams -> WorldPainter region layers (livingworld_npc_census,
    livingworld_vehicle_census, livingworld_security_guard_areas, livingworld_dmo_safety). Leaf boxes of each tile's quadtree
    are merged into rectangles per key (world x/z metres, same space as the map, y up; see research/LIVING_WORLD.md).
  * big/db.big skaterschema/skatercollections (the Attribulator vault) -> census entries, groups, categories, entities, models,
    AI characters. Names (class + collection) come from the vault's own skatercollections_summaryreport.txt.
  * content/livingworld.big -> checks that a model's recipe exists.
The path-like data (road network, AI skater paths, pedestrian waypoints) have their own tools and files
(rain_data.py, aipath_data.py, waypoint_data.py); this file embeds their summaries when the outputs exist.

Usage:
  python -B tools/livingworld/extract_living_world.py --setup-source "<old recomp>" --game-root "<...>/game/data" \
      --district University --out private/livingworld/University.json
"""
import argparse
import json
import re
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import arena_streams as A  # noqa: E402

NO_KEY = 0xFFFF
CHILD_SIGNS = ((-1, -1), (-1, 1), (1, -1), (1, 1))   # child index -> (sign x, sign z); TU3 WorldPainter::DoQuadTreeLookup 82C0F0B0, old reader audio_formats.region_key
CENSUS_LAYERS = ('livingworld_npc_census', 'livingworld_vehicle_census', 'livingworld_security_guard_areas', 'livingworld_dmo_safety')
# TU3 LayerMan layer index (GetPointCensusInfo 826B8A28 passes 2 for pedestrians, 3 for vehicles) = position in REGION_LAYERS
LAYER_INDEX = {'test_layer0': 0, 'test_layer1': 1, 'livingworld_npc_census': 2, 'livingworld_vehicle_census': 3}


# ---------------------------------------------------------------------------------------------------------------------
# vault
# ---------------------------------------------------------------------------------------------------------------------
class Vault:
    """db.big skaterschema/skatercollections converted with the old project's vlt.convert, names from the vault's summary report."""

    def __init__(self, setup_source, game_root):
        A.setup_imports(setup_source)
        from tools.asset_pipeline import vlt
        from tools.owned_game.big import BigArchive
        self.hash64 = vlt.hash64
        big = BigArchive(Path(game_root) / 'big' / 'db.big')
        names = set(open(Path(setup_source) / 'tools/asset_pipeline/names.txt', encoding='utf-8').read().split())
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            for e in big.entries:
                n = Path(e.path).name
                if e.path.startswith('data/db/skater') and n.split('.')[-1] in ('vlt', 'bin', 'txt'):
                    (tmp / n).write_bytes(big.read(e))
            for line in (tmp / 'skatercollections_summaryreport.txt').read_text(encoding='utf-8', errors='replace').splitlines():
                m = re.match(r'^/([A-Za-z0-9_]+)\.class/(.+)\.xml$', line.strip())
                if m:
                    names.add(m.group(1))
                    names.add(m.group(2))
            doc = vlt.convert(tmp / 'skaterschema', tmp / 'skatercollections', names)
        self.rows = doc['collections']
        self.idx = {(r['class'], r['key']): r for r in self.rows}
        self.class_by_hash = {f'{self.hash64(r["class"]):016X}': r['class'] for r in self.rows}
        self.key_by_hash = {}
        for r in self.rows:
            self.key_by_hash[(r['class'], f'{self.hash64(r["key"]):016X}')] = r['key']
        self.unresolved_rows = sum(1 for r in self.rows if r['class'].startswith('Hash_') or r['key'].startswith('Hash_'))

    def h(self, name):
        return f'{self.hash64(name):016X}'

    def key_name(self, class_name, key_hash):
        return self.key_by_hash.get((class_name, key_hash))

    def parent_chain(self, class_name, key):
        out = []
        while key and (class_name, key) in self.idx and (class_name, key) not in out:
            out.append((class_name, key))
            key = self.idx[(class_name, key)]['parent']
        return out

    def field(self, class_name, key, fname):
        """First definition of a field walking up the collection's parent chain, or None."""
        for c, k in self.parent_chain(class_name, key):
            v = self.idx[(c, k)]['fields'].get(fname)
            if v is not None:
                return v
        return None

    def refspec(self, hex24):
        cls, key = hex24[:16], hex24[16:32]
        cname = self.class_by_hash.get(cls)
        return {'class': cname or cls, 'key_hash': key, 'key': self.key_name(cname, key) if cname else None}

    def ref_array(self, v):
        return [self.refspec(i) for i in v['array']['items']]

    def group_entries(self, v):
        """tLWGroupEntry array: RefSpec(24) + f32 probability + pad(4) per 32-byte element (RECOVERED from the stored bytes; the
        probabilities of each group sum to 1.0)."""
        out = []
        for it in v['array']['items']:
            rs = self.refspec(it[:48])
            rs['probability'] = round(struct.unpack('>f', bytes.fromhex(it[48:56]))[0], 6)
            out.append(rs)
        return out


# ---------------------------------------------------------------------------------------------------------------------
# region layers
# ---------------------------------------------------------------------------------------------------------------------
def tile_leaves(tile):
    """[(x0, z0, x1, z1, key_index or None)] leaves of one tile quadtree (nodes: four child indices + value, 0xFFFF children = leaf)."""
    cx, cz, hx, hz = tile['box']
    nodes = tile['nodes']
    out = []

    def rec(i, cx, cz, hx, hz):
        n = nodes[i]
        if n[0] == NO_KEY:
            out.append((cx - hx, cz - hz, cx + hx, cz + hz, None if n[4] == NO_KEY else n[4]))
            return
        for c, (sx, sz) in enumerate(CHILD_SIGNS):
            rec(n[c], cx + sx * hx / 2, cz + sz * hz / 2, hx / 2, hz / 2)
    rec(0, cx, cz, hx, hz)
    return out


def merge_rects(cells, step):
    """Merge a set of (ix, iz) grid cells into rectangles: row runs, then merge equal runs of consecutive rows."""
    rows = {}
    for ix, iz in cells:
        rows.setdefault(iz, []).append(ix)
    runs = {}
    for iz, xs in rows.items():
        xs.sort()
        start = prev = xs[0]
        for x in xs[1:]:
            if x != prev + 1:
                runs.setdefault((start, prev), []).append(iz)
                start = x
            prev = x
        runs.setdefault((start, prev), []).append(iz)
    rects = []
    for (x0, x1), zs in runs.items():
        zs.sort()
        s = p = zs[0]
        for z in zs[1:]:
            if z != p + 1:
                rects.append((x0, s, x1, p))
                s = z
            p = z
        rects.append((x0, s, x1, p))
    return sorted(rects, key=lambda r: (r[1], r[0]))


def layer_rects(tiles, base_step=2.0):
    """{key_hex: [[x0, z0, x1, z1], ...]} merged leaf rectangles (world metres) over all tiles of a layer."""
    cells = {}
    for t in tiles:
        for x0, z0, x1, z1, ki in tile_leaves(t):
            if ki is None:
                continue
            key = t['keys'][ki]
            nx, nz = int(round((x1 - x0) / base_step)), int(round((z1 - z0) / base_step))
            ix0, iz0 = int(round(x0 / base_step)), int(round(z0 / base_step))
            s = cells.setdefault(key, set())
            for dx in range(nx):
                for dz in range(nz):
                    s.add((ix0 + dx, iz0 + dz))
    out = {}
    for key, s in cells.items():
        out[key] = [[x0 * base_step, z0 * base_step, (x1 + 1) * base_step, (z1 + 1) * base_step] for x0, z0, x1, z1 in merge_rects(s, base_step)]
        out[key] = [[round(v, 3) for v in r] for r in out[key]]
    return out


def lookup(tiles, x, z):
    """Key hex of a layer at world (x, z) or None (RECOVERED traversal of DoQuadTreeLookup)."""
    for t in tiles:
        cx, cz, hx, hz = t['box']
        if abs(x - cx) <= hx and abs(z - cz) <= hz:
            nodes = t['nodes']
            i = 0
            while nodes[i][0] != NO_KEY:
                hx, hz = hx / 2, hz / 2
                for c, (sx, sz) in enumerate(CHILD_SIGNS):
                    ccx, ccz = cx + sx * hx, cz + sz * hz
                    if abs(x - ccx) <= hx and abs(z - ccz) <= hz:
                        i, cx, cz = nodes[i][c], ccx, ccz
                        break
                else:
                    return None
            ki = nodes[i][4]
            return None if ki == NO_KEY else t['keys'][ki]
    return None


def read_regions(setup_source, big_path):
    """{layer_name: [{box, nodes, keys}]} - same data as extract_regions.py."""
    A.setup_imports(setup_source)
    from tools.asset_pipeline.audio_formats import region_layers
    assets = A.load_sim_assets(setup_source, big_path)
    layers = {}
    for aid, (cell, arena) in sorted(assets.items()):
        for layer in region_layers(arena):
            layers.setdefault(layer['layer'], []).append({'box': layer['box'], 'nodes': layer['nodes'], 'keys': [f'{k:016X}' for k in layer['keys']]})
    return layers, assets


# ---------------------------------------------------------------------------------------------------------------------
# census chain
# ---------------------------------------------------------------------------------------------------------------------
F_TEXT_LABEL = 'Hash_BD8F02BA1986215A'      # livingworld_entities display label ("Skater Male"): INFERRED meaning from the values
F_TEXT_RECIPE = 'Hash_62F7C585686F3371'     # livingworld_models recipe name ("male_skater_1"): INFERRED meaning, validated against livingworld.big
F_BOOL_FLAGS = ('Hash_664E1C9ED575BE14', 'Hash_A577823970F47F4A')


def text_of(v):
    return v['data'] if v and v['type'] == 'EA::Reflection::Text' else None


def resolve_entity(V, name, recipes_lw, recipes_vehicle):
    ent = {'name': name, 'parent_chain': [k for _, k in V.parent_chain('livingworld_entities', name)]}
    lab = V.field('livingworld_entities', name, F_TEXT_LABEL)
    ent['label'] = text_of(lab)
    mv = V.field('livingworld_entities', name, 'Model')
    if mv:
        ref = V.refspec(mv['data'])
        ent['model'] = ref['key']
        if ref['key'] and ('livingworld_models', ref['key']) in V.idx:
            rv = V.field('livingworld_models', ref['key'], F_TEXT_RECIPE)
            recipe = text_of(rv)
            ent['recipe'] = recipe
            if recipe:
                ent['recipe_in_livingworld_big'] = 'ped:' + recipe if recipe in recipes_lw else ('vehicle:' + recipe if recipe in recipes_vehicle else None)
            sv = V.field('livingworld_models', ref['key'], 'Hash_3EB8E0CD15F0891C')
            if sv:
                ent['audio_character_id'] = int(sv['data'], 16)
            ent.update(model_presentation(V, ref['key']))
    return ent


def model_presentation(V, model):
    """The livingworld_models fields the presentation reads (RECOVERED, research/LIVING_WORLD.md "Colours and fade"), each the
    first definition up the parent chain:
      colours_red / colours_blue: Num_Colors1 / Num_Colors2 (827B32C0 / 827B3330) Vector4 arrays, keys ...73857EDB / ...ED18CC8D;
        Pedestrian::InitModels 82E34EB8 / Vehicle::InitModels 82C3CB30 pick rand % count of each, the shaders' i_colorize_red /
        i_colorize_blue (livingworld_stamp / vehicle _defaultPS);
      opacity_low / opacity_high: tLWOpacityDistance {FullyOpaqueDistance, FullyTransparentDistance, Speed}, keys ...7B46C7C6 /
        ...56BA4733 (cLivingWorldPresEntity::Update 827C1188);
      model_category: eLivingWorldModelCategory ...B637850C (Model_Type 8254ED98; 0 = pedestrians);
      skater_collision_main / skater_collision_arm: tLWCollisionCapsuleParams {radius, length, mass}, keys ...64F84774 /
        ...45CB5EAF (LWPedestrianModel::Create 82E26430 mpMainBodyCollisonParams / mpArmCollisionParams; the skater
        collision capsules of cLWPedestrianCollision 82E268C8, half-length = length / 2 at 82E26640)."""
    def v4(field):
        v = V.field('livingworld_models', model, field)
        return [[round(x, 6) for x in struct.unpack('>4f', bytes.fromhex(i))] for i in v['array']['items']] if v and 'array' in v else None

    def floats(field):
        v = V.field('livingworld_models', model, field)
        return [round(x, 6) for x in struct.unpack('>3f', bytes.fromhex(v['data'][:24]))] if v else None
    out = {'colours_red': v4('Hash_DF76D7D773857EDB'), 'colours_blue': v4('Hash_12026E2EED18CC8D'),
           'opacity_low': floats('Hash_73B6874C7B46C7C6'), 'opacity_high': floats('Hash_9FCFDBEA56BA4733')}
    cv = V.field('livingworld_models', model, 'Hash_F6897CC7B637850C')
    out['model_category'] = int(cv['data'], 16) if cv else None
    out['skater_collision_main'] = floats('Hash_B470A93464F84774')
    out['skater_collision_arm'] = floats('Hash_E8DEC58645CB5EAF')
    return out


def resolve_census(V, key_name, recipes_lw, recipes_vehicle):
    """livingworld_census/<key> -> group -> categories -> entities."""
    rec = V.idx.get(('livingworld_census', key_name))
    if not rec:
        return {'error': 'no livingworld_census record', 'key': key_name}
    out = {'key': key_name, 'parent': rec['parent']}
    cv = V.field('livingworld_census', key_name, 'Hash_98F6489E23ED2661')
    if cv is None:
        return dict(out, error='no tLWCensusEntry')
    raw = cv['data']
    out['census_entry_hex'] = raw
    group_ref = V.refspec(raw[:48])
    out['group'] = group_ref
    out['count'] = struct.unpack('>I', bytes.fromhex(raw[48:56]))[0]
    extras = {f: v['data'] for f, v in rec['fields'].items() if f != 'Hash_98F6489E23ED2661'}
    if extras:
        out['other_fields_raw'] = extras
    g = V.field('livingworld_categorygroups', group_ref['key'], 'Hash_D5E1267E2D715124') if group_ref['key'] else None
    out['categories'] = []
    if g:
        for cat in V.group_entries(g):
            cd = {'category': cat['key'], 'category_key_hash': cat['key_hash'], 'probability': cat['probability'], 'entities': []}
            if cat['key'] and ('livingworld_entitycategories', cat['key']) in V.idx:
                ev = V.field('livingworld_entitycategories', cat['key'], 'Hash_D5E1267E2D715124')
                for e in (V.ref_array(ev) if ev else []):
                    if e['key']:
                        cd['entities'].append(resolve_entity(V, e['key'], recipes_lw, recipes_vehicle))
                    else:
                        cd['entities'].append({'unresolved_key_hash': e['key_hash']})
            out['categories'].append(cd)
    return out


def recipe_names(setup_source, game_root):
    A.setup_imports(setup_source)
    from tools.owned_game.big import BigArchive
    big = BigArchive(Path(game_root) / 'content' / 'livingworld.big')
    ped, veh = set(), set()
    for e in big.entries:
        m = re.match(r'data/content/recipe/(livingworld|vehicle)/([^/]+)\.recipe$', e.path)
        if m:
            (ped if m.group(1) == 'livingworld' else veh).add(m.group(2))
    return ped, veh


# ---------------------------------------------------------------------------------------------------------------------
# AI skaters
# ---------------------------------------------------------------------------------------------------------------------
def ai_skaters(V):
    out = {'ambient_group': None, 'ambient': []}
    grp = V.idx.get(('ai_character_groups', 'ambient_skaters'))
    if grp:
        arr = V.field('ai_character_groups', 'ambient_skaters', 'Hash_36F94F678BDA08A3')
        out['ambient_group'] = {'class': 'ai_character_groups', 'key': 'ambient_skaters', 'members': [r['key'] for r in V.ref_array(arr)] if arr else []}
    for n in range(1, 10):
        k = f'ambient_skater_0{n}'
        if ('ai_characters', k) not in V.idx:
            continue
        item = {'ai_character': k}
        pr = V.field('ai_characters', k, 'Hash_1540C7101EAEF5A6')
        item['profile'] = V.refspec(pr['data'])['key'] if pr else None
        mr = V.field('ai_characters', k, 'Hash_4B60FF565334CCD6')
        mk = V.refspec(mr['data'])['key'] if mr else None
        item['characters_marquee'] = mk
        if mk and ('characters_marquee', mk) in V.idx:
            item['recipe'] = text_of(V.field('characters_marquee', mk, 'Hash_6C9F05D8DBE7A492'))
        if item['profile'] and ('ai_skater_profiles', item['profile']) in V.idx:
            ev = V.field('ai_skater_profiles', item['profile'], 'Hash_A390BE5FC0DDA71C')
            item['profile_slot_EAISkater'] = int(ev['data'], 16) if ev else None
        item['name_text_id'] = text_of(V.field('ai_characters', k, 'Hash_B95F05E301B01FFB'))
        out['ambient'].append(item)
    out['profile_collections'] = sum(1 for r in V.rows if r['class'] == 'ai_skater_profiles')
    out['ai_characters'] = sum(1 for r in V.rows if r['class'] == 'ai_characters')
    out['ai_character_groups'] = [r['key'] for r in V.rows if r['class'] == 'ai_character_groups']
    return out


# ---------------------------------------------------------------------------------------------------------------------
def maybe_json(path):
    try:
        return json.loads(Path(path).read_text())
    except Exception:
        return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--district', default='University')
    ap.add_argument('--out', required=True, type=Path)
    ap.add_argument('--probe', action='append', default=[], help='name=x,z world point to look up in every layer (repeatable)')
    a = ap.parse_args()
    d = a.district

    V = Vault(a.setup_source, a.game_root)
    recipes_lw, recipes_vehicle = recipe_names(a.setup_source, a.game_root)
    layers, assets = read_regions(a.setup_source, a.game_root / 'content' / f'worldDIST_{d}.big')

    probes = {'observatory_locator': (-553.0, -831.1), 'viewer_spawn': (294.6, -432.6)}
    for p in a.probe:
        n, xz = p.split('=')
        probes[n] = tuple(float(v) for v in xz.split(','))

    out = {
        'format': 'living-world data v1; see research/LIVING_WORLD.md "Data"',
        'district': d,
        'coordinates': ('Region boxes are world x/z metres in the map/viewer space (y up, no flip, no offset): a point is inside a tile when '
                        '|x-cx|<=64 and |z-cz|<=64. Verified against known points in coordinate_checks.'),
        'recovered_via': {
            'regions': 'cSim_*.xsf WorldPainter layers (tWorldPainterLayerData 0x00EB000F / QuadTree 0x00EB0010 / KeyTable 0x00EB0011)',
            'chain': 'db.big skatercollections: livingworld_census -> livingworld_categorygroups -> livingworld_entitycategories -> livingworld_entities -> livingworld_models',
        },
        'layers': {}, 'census': {}, 'coordinate_checks': {}, 'other_layers': {}, 'unresolved': [],
    }

    # --- census layers
    census_keys = {}
    for lname in CENSUS_LAYERS:
        tiles = layers.get(lname)
        if tiles is None:
            out['layers'][lname] = {'present': False, 'note': f'no {lname} record in any {d} cSim stream (checked all {len(assets)} Sim arenas)'}
            continue
        rects = layer_rects(tiles)
        keys_total = sorted({k for t in tiles for k in t['keys']})
        info = {
            'present': True, 'layer_index': LAYER_INDEX.get(lname), 'tile_size_m': 128,
            'tiles': len(tiles), 'tiles_with_keys': sum(1 for t in tiles if t['keys']),
            'tile_boxes': [t['box'][:2] for t in tiles] if not keys_total else None,
            'min_leaf_size_m': 2.0,
            'keys': [],
        }
        for kh in keys_total:
            cls = {'livingworld_npc_census': 'livingworld_census', 'livingworld_vehicle_census': 'livingworld_census'}.get(lname)
            kname = V.key_name(cls, kh) if cls else None
            rs = rects.get(kh, [])
            area = sum((r[2] - r[0]) * (r[3] - r[1]) for r in rs)
            kinfo = {'key_hash': kh, 'name': kname, 'rects': rs, 'rect_count': len(rs), 'area_m2': round(area, 1),
                     'bbox': [min(r[0] for r in rs), min(r[1] for r in rs), max(r[2] for r in rs), max(r[3] for r in rs)] if rs else None}
            info['keys'].append(kinfo)
            if cls and kname:
                census_keys.setdefault(kname, lname)
            elif cls:
                out['unresolved'].append({'layer': lname, 'key_hash': kh})
        if not keys_total:
            info['note'] = 'every leaf is empty (no key): the layer is defined but unpainted in this district'
        out['layers'][lname] = info

    for kname, lname in census_keys.items():
        out['census'][f'{lname}:{kname}'] = resolve_census(V, kname, recipes_lw, recipes_vehicle)
    # district-level census records that no University region references (kept for completeness)
    for kname in ('university', 'univ'):
        if kname not in census_keys and ('livingworld_census', kname) in V.idx:
            c = resolve_census(V, kname, recipes_lw, recipes_vehicle)
            c['referenced_by_region_layer'] = False
            out['census'][f'(unreferenced):{kname}'] = c

    # --- other layers (catalogue only)
    for lname, tiles in layers.items():
        if lname not in CENSUS_LAYERS:
            out['other_layers'][lname] = {'tiles': len(tiles), 'distinct_keys': len({k for t in tiles for k in t['keys']})}

    # --- coordinate checks
    for pname, (x, z) in probes.items():
        row = {}
        for lname in ('livingworld_npc_census', 'livingworld_vehicle_census', 'livingworld_security_guard_areas', 'district_locations', 'audio_emitters'):
            if lname in layers:
                kh = lookup(layers[lname], x, z)
                row[lname] = None if kh is None else {'key_hash': kh, 'name': (V.key_name('livingworld_census', kh) if 'census' in lname else None)}
        out['coordinate_checks'][pname] = {'x': x, 'z': z, 'layers': row}

    # --- census scale / circles (raw)
    ranges = {}
    for k in ('pedestrians', 'vehicles', 'props', 'dynamicobjects'):
        r = V.idx.get(('livingworld_census_ranges', k))
        if r:
            ranges[k] = {f: v['data'] for f, v in r['fields'].items()}
    out['census_ranges_raw'] = ranges
    out['census_scale'] = ('RECOVERED (GetPointCensusInfo 826B8A28): effective cap = int(count * scale), scale = CensusMan float +136 (pedestrian layer) '
                           'or +140 (vehicle layer), both initialised to one constant in the CensusMan constructor (826B6EC0/EC4); outside any painted '
                           'region the key is "default" and count 0 (no census). The source of the scalar (Free Play pedestrian/traffic setting?) is not traced.')

    # --- AI skaters
    out['ai_skaters'] = ai_skaters(V)

    # --- path-like data (summaries of the sibling files)
    base = a.out.parent / d
    rain, aip, wp = (maybe_json(str(base) + s) for s in ('.rain.json', '.aipaths.json', '.waypoints.json'))
    out['paths'] = {
        'rain_roads': {'file': f'{d}.rain.json', **(rain['summary'] if rain else {'note': 'not generated'})},
        'ai_skater_paths': {'file': f'{d}.aipaths.json', **({'unique_paths': aip['summary']['unique_paths'], 'unique_nodes': aip['summary']['unique_nodes'],
                                                              'minutes': aip['summary']['unique_minutes']} if aip else {'note': 'not generated'})},
        'pedestrian_waypoints': {'file': f'{d}.waypoints.json', **({k: wp['summary'][k] for k in ('waypoint_records', 'waypoint_groups', 'waypoints')} if wp else {'note': 'not generated'})},
    }
    out['vault'] = {'rows': len(V.rows), 'rows_with_unresolved_class_or_key': V.unresolved_rows}

    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(json.dumps(out, indent=1))
    for lname, info in out['layers'].items():
        print(lname, 'present' if info.get('present') else 'ABSENT', info.get('tiles', ''), [(k['name'] or k['key_hash'], k['rect_count']) for k in info.get('keys', [])])
    for k, c in out['census'].items():
        ents = sum(len(cat['entities']) for cat in c.get('categories', []))
        print(k, 'count', c.get('count'), 'entities', ents)
    print('unresolved', out['unresolved'])


if __name__ == '__main__':
    main()
