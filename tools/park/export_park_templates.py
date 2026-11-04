#!/usr/bin/env python3
"""Export the skate.Park worlds' authored layouts (the world field 79B248E8469DC5DA `.park` files) as deck-viewer layouts.

Read-only on the game data. Sources: big/miscload.big `data/skatepark/*.park` (12 base files) and the DLC package bigs'
`data/skatepark/*.park` (San Van Party: ZenPlaza_*, Skate.Create: backlot_*, Downtown_Nightpark_*). The format is the TU3 park
data block (research/PARK_TEMPLATES.md; reader sub_82512C00 via sub_82514318, terrain sub_82868318, objects sub_82884600), the
same block a saved skate.Park carries, in every version 2..12 the reader accepts.

Pieces name recipe model ids (`<mod id>`); the converted object is the recipe's LOD 0 `arenaid` (the model file,
private/parks/objects/<arena>.skate made by tools/park/convert_park_objects.py). Recipes: parkassets.big
data/content/recipe/{static,dynamic}/*.xml plus the DLC packages' cumulative ones.

Output (private/parks/templates/):
  <park stem>.layout          block A terrain pieces, one per line: `<arena> x y z yaw qx qy qz qw r g b`. The first five columns
                              are the deck viewer's user-park format (tools/deck_viewer/main.cpp `private/parks/<map>.layout`; yaw in
                              radians about +Y, as assets::merge_skate_object rotates). The quaternion is the piece's full rotation as
                              stored (yaw alone is exact only when qx = qz = 0; it is then 2 atan2(qy, qw)); r g b is the paint tint.
  <park stem>.objects.layout  block B dynamic objects (DMOs): `<arena> x y z yaw qx qy qz qw`.
  <park stem>.json            every decoded field (start matrix, unlock tags, world unlock, DLC codes, teleporters, ...).
  templates.tsv               per file: source, version, template id, counts, missing objects, the worlds that load it.
Run with the old project's venv: "skate 3 recomp/target/package-venv/Scripts/python.exe" -B tools/park/export_park_templates.py
"""
import argparse, json, math, re, struct, sys
from collections import Counter, defaultdict
from pathlib import Path

def fnv1_32(text):
    h = 0x811C9DC5
    for c in text.encode('latin1'):
        h = (h * 0x01000193) & 0xFFFFFFFF
        h ^= c
    return h


class Stream:
    """Big-endian reader that, like Sk8::ByteStream, refuses to read past the end."""

    def __init__(self, data):
        self.data, self.at = data, 0

    def take(self, n):
        if self.at + n > len(self.data):
            raise ValueError(f'park: read of {n} bytes at {self.at} past the end ({len(self.data)})')
        out = self.data[self.at:self.at + n]
        self.at += n
        return out

    def u8(self): return self.take(1)[0]
    def u32(self): return struct.unpack('>I', self.take(4))[0]
    def u64(self): return struct.unpack('>Q', self.take(8))[0]
    def f32(self, n): return list(struct.unpack('>%df' % n, self.take(4 * n)))


def parse_park(data):
    """The park data block as TU3 sub_82512C00 reads it (version-gated fields), then the sub-blocks as their readers do."""
    s = Stream(data)
    park = dict(version=s.u32())
    v = park['version']
    sizes = [s.u32() for _ in range(4)]  # allocated sizes of blocks A..D (64 n + 8, 48 n + 8, 8 n + 4, 8 n + 4 when written)
    park['block_sizes'] = sizes
    park['template_id'] = s.u64()
    blocks = [s.take(n) for n in sizes]
    if v >= 2:
        park['start_matrix'] = s.f32(16)  # -> sub_8286DC78: the park start location (rows x, y, z, position; w lanes unused)
    if v >= 5:
        park['unlock_hashes'] = [s.u32() for _ in range(s.u32())]
        park['world_unlock'] = s.u32() if v >= 7 else None  # v < 7: 0; v < 10: replaced from the world collection's Unlock
        park['dlc_codes'] = [s.take(s.u32()).decode('latin1') for _ in range(s.u32())]
    if v >= 6:
        park['graphic_source'] = s.u32()  # +160, selects the branch of sub_82515708 (user-generated texture URL etc.)
        park['graphic_name'] = s.take(256).split(b'\0', 1)[0].decode('latin1')
    if v >= 9:
        if v >= 12:
            park['graphic_id'] = s.u64()
        else:
            s.u32()  # v 9..11: a u32 read and dropped; the reader sets the field to -1
            park['graphic_id'] = None
    if v >= 11:
        park['graphic_state'] = s.u32()
    if v >= 8:
        park['teleporters'] = parse_teleporters(s.take(s.u32()))
    park['unread_tail_bytes'] = len(data) - s.at  # v2 / v3 files carry trailing matrices the reader never reads
    # block A, terrain (sub_82868318): tag <= 2; 12 B position, 16 B quaternion, u64 model id, tag >= 2: 12 B tint (else white)
    a = Stream(blocks[0])
    tag = a.u32() if len(blocks[0]) >= 4 else 0
    count = a.u32() if len(blocks[0]) >= 8 else 0
    terrain = []
    if tag <= 2:
        for _ in range(count):
            position, rotation, asset = a.f32(3), a.f32(4), a.u64()
            tint = a.f32(3) if tag >= 2 else [1.0, 1.0, 1.0]
            terrain.append(dict(position=position, rotation=rotation, asset=asset, tint=tint))
    park['terrain_tag'], park['terrain'] = tag, terrain
    # block B, dynamic objects (sub_82884600): tag == 1; 12 B position, 16 B quaternion, u64 model id, u32 flag
    b = Stream(blocks[1])
    tag = b.u32() if len(blocks[1]) >= 4 else 0
    count = b.u32() if len(blocks[1]) >= 8 else 0
    objects = []
    if tag == 1:
        for _ in range(count):
            position, rotation, asset, flag = b.f32(3), b.f32(4), b.u64(), b.u32()
            objects.append(dict(position=position, rotation=rotation, asset=asset, flag=flag))
    park['object_tag'], park['objects'] = tag, objects
    for key, block in (('terrain_models', blocks[2]), ('object_models', blocks[3])):  # blocks C, D: u32 n, n x u64
        c = Stream(block)
        park[key] = [c.u64() for _ in range(c.u32())] if len(block) >= 4 else []
    return park


def parse_teleporters(block):
    """Block E (step 5 of the world load 828A21A0; sub_8286D410 per record): u32 n (4), then per teleporter 2 x (matrix, u8 flag);
    a matrix is `anonymous namespace'::Read 828E1AF0: 4 rows of 12 bytes (x, y, z axes, position). 98 bytes per teleporter;
    the writer 825121E8 allocates 524 bytes, so 128 trailing bytes are unused heap."""
    if len(block) < 4:
        return []
    s = Stream(block)
    out = []
    for _ in range(s.u32()):
        if s.at + 98 > len(block):
            break
        start, start_flag = s.f32(12), s.u8()
        end, end_flag = s.f32(12), s.u8()
        out.append(dict(start=start, start_flag=start_flag, end=end, end_flag=end_flag))
    return out


def rotation_rows(q):
    """sub_82868318's quaternion -> Matrix44Affine rows (RECOVERED from its VMX128 code); row 0 = the piece's local +X in world."""
    x, y, z, w = q
    return [[1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y)],
            [2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x)],
            [2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)]]


def yaw_of(q):
    """The rotation about +Y that merge_skate_object applies (x' = c x + s z, z' = -s x + c z), from the local +X axis heading."""
    r = rotation_rows(q)[0]
    return math.atan2(-r[2], r[0])


def g(v):
    return f'{v:.9g}'


def load_recipes(archives):
    """mod id -> dict(name, arena, unlock, colorizable, dlc) from every static / dynamic park recipe XML (later packs repeat base rows)."""
    recipes = {}
    for archive, entries in archives:
        for path in sorted(entries):
            if not re.match(r'data/content/recipe/(static|dynamic)/[^/]+\.xml$', path):
                continue
            text = archive.read(entries[path]).decode('latin1')
            for mod in re.finditer(r'<mod id="(0x[0-9a-fA-F]+)" n="([^"]+)">(.*?)</mod>', text, re.S):
                body = mod.group(3)
                arena = re.search(r'<lod idx="0" id="[^"]+" arenaid="(0x[0-9a-fA-F]+)"', body)
                cap = lambda name: (re.search(r'<cap\.%s value="([^"]*)"' % name, body) or [None, ''])[1]
                recipes.setdefault(int(mod.group(1), 16), dict(name=mod.group(2), arena=arena.group(1).lower() if arena else None,
                                                             unlock=cap('Unlock'), colorizable=cap('IsColorizable'), dlc=cap('DlcID'),
                                                             recipe=path.rsplit('/', 1)[1]))
    return recipes


def main():
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', type=Path, default=repo.parent / 'skate 3 recomp/target/release-packages/20261024-200354-6868/setup-source')
    ap.add_argument('--game-root', type=Path, default=repo.parent / 'skate 3 data/game')
    ap.add_argument('--dlc-root', type=Path, default=repo.parent.parent / 'xbox modding/Skate_3_DLC_(Xenia)/0000000000000000/454108E6/00000002',
                    help='folder of the Xenia-extracted DLC packages (<hash>/*.big); missing = base game only')
    ap.add_argument('--objects', type=Path, default=repo / 'private/parks/objects')
    ap.add_argument('--worlds', type=Path, default=repo / 'private/missions/worlds.tsv', help='prepare_district.py world table (optional)')
    ap.add_argument('--out', type=Path, default=repo / 'private/parks/templates')
    a = ap.parse_args()
    sys.path.insert(0, str(a.setup_source))
    from tools.owned_game.big import BigArchive

    archives = []
    for path in [a.game_root / 'data/content/parkassets.big', a.game_root / 'data/big/miscload.big'] + sorted(a.dlc_root.glob('*/*.big')):
        archive = BigArchive(str(path))
        archives.append((archive, {e.path: e for e in archive.entries}))
    recipes = load_recipes(archives)
    unlock_names = {fnv1_32(r['unlock']): r['unlock'] for r in recipes.values() if r['unlock']}
    converted = set()
    if (a.objects / 'index.txt').exists():
        converted = {l.split()[0] for l in (a.objects / 'index.txt').read_text(encoding='utf-8').splitlines() if l.strip()}
    worlds = defaultdict(list)  # park file stem (lower) -> [(world, stream, title)]
    if a.worlds.exists():
        for line in a.worlds.read_text(encoding='utf-8').splitlines():
            f = line.split('\t')
            if line.startswith('#') or len(f) < 10 or f[9] in ('-', ''):
                continue
            worlds[Path(f[9].replace('\\', '/')).stem.lower()].append((f[0], f[2], f[7]))
    a.out.mkdir(parents=True, exist_ok=True)
    rows = ['\t'.join(['# park file', 'archive', 'version', 'template id', 'terrain', 'objects', 'models', 'not converted (pieces)',
                       'tilted > 1 deg', 'worlds (world=map stream)'])]
    missing_all = Counter()
    for archive, entries in archives:
        for path in sorted(p for p in entries if p.lower().startswith('data/skatepark/') and p.lower().endswith('.park')):
            stem = Path(path).stem
            park = parse_park(archive.read(entries[path]))
            missing, non_yaw, unmapped = Counter(), 0, Counter()
            for kind, items in (('terrain', park['terrain']), ('objects', park['objects'])):
                out = [f'# {stem}.park {kind} (block {"A" if kind == "terrain" else "B"}), version {park["version"]}, template 0x{park["template_id"]:016X};'
                       f' columns: arena x y z yaw(rad) qx qy qz qw' + (' r g b' if kind == 'terrain' else '')]
                for item in items:
                    # TU3 skips records whose id's low word is assman::kInvalidAssetID's (sub_82868318 / sub_82884600); that constant
                    # is set at run time (0 in the image), so here a record without a recipe model is written as a comment instead.
                    recipe = recipes.get(item['asset'])
                    if not recipe or not recipe['arena']:
                        unmapped[f'0x{item["asset"]:016x}'] += 1
                        out.append(f'# unmapped model id 0x{item["asset"]:016x}')
                        continue
                    q = item['rotation']
                    if rotation_rows(q)[1][1] < math.cos(math.radians(1.0)):
                        non_yaw += 1  # local up more than 1 degree off world up: the yaw column alone misplaces it
                    cols = [recipe['arena'], *map(g, item['position']), g(yaw_of(q)), *map(g, q)]
                    if kind == 'terrain':
                        cols += list(map(g, item['tint']))
                    out.append(' '.join(cols))
                    item['arena'], item['name'] = recipe['arena'], recipe['name']
                    if recipe['arena'] not in converted:
                        missing[(recipe['arena'], recipe['name'])] += 1
                suffix = '.layout' if kind == 'terrain' else '.objects.layout'
                (a.out / (stem + suffix)).write_text('\n'.join(out) + '\n', encoding='utf-8')
            missing_all.update({(stem,) + k: v for k, v in missing.items()})
            meta = {k: v for k, v in park.items() if k not in ('terrain', 'objects')}
            meta.update(source=f'{Path(str(archive.path)).name}:{path}', template_id=f'0x{park["template_id"]:016X}',
                        unlock_tags=[unlock_names.get(h, f'#{h}') for h in park.get('unlock_hashes', [])],
                        world_unlock=None if park.get('world_unlock') is None else f'0x{park["world_unlock"]:08X}',
                        terrain_models=[f'0x{m:016x}' for m in park['terrain_models']], object_models=[f'0x{m:016x}' for m in park['object_models']],
                        terrain=[dict(i, asset=f'0x{i["asset"]:016x}') for i in park['terrain']],
                        objects=[dict(i, asset=f'0x{i["asset"]:016x}') for i in park['objects']],
                        not_converted={f'{k[0]} {k[1]}': v for k, v in missing.items()}, unmapped=dict(unmapped),
                        worlds=[w[0] for w in worlds.get(stem.lower(), [])])
            (a.out / (stem + '.json')).write_text(json.dumps(meta, indent=1), encoding='utf-8')
            users = ' '.join(f'{w}={s}' for w, s, _ in worlds.get(stem.lower(), []))
            rows.append('\t'.join([stem + '.park', Path(str(archive.path)).name, str(park['version']), f'0x{park["template_id"]:016X}',
                                   str(len(park['terrain'])), str(len(park['objects'])), str(len(set(park['terrain_models']) | set(park['object_models']))),
                                   f'{len(missing)} ({sum(missing.values())})', str(non_yaw), users]))
            print(f'{stem:28s} v{park["version"]:<2d} terrain {len(park["terrain"]):3d} objects {len(park["objects"]):2d} tilted {non_yaw:3d}'
                  f' not converted {sum(missing.values())} unmapped {sum(unmapped.values())}')
    (a.out / 'templates.tsv').write_text('\n'.join(rows) + '\n', encoding='utf-8')
    for (stem, arena, name), n in sorted(missing_all.items()):
        print('  not converted:', stem, arena, name, n)


if __name__ == '__main__':
    main()
