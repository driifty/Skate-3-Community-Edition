#!/usr/bin/env python3
"""Write the frustum-cull island sidecar of a converted district map (research/RENDER_CULL_LOD.md).

TU3 draws the static world as WorldPresEntityOptimesh entities and culls each Optimesh island on its own (DoFrustumCulling
82816A40; visible islands are one DrawIndexed each, FillMtlSrtKeyListWithCulledKeys 82792300). The islands live in the retail
world stream: every type-4 (model) asset of DIST_<X>_Pres.xst / cPres_*.xsf is an RW4 arena with one tRModelData (TOC type
0x00EB0001: +0x32 u16 meshes, +0x36 u16 islands, +0x38 rel island AABBs (32 B), +0x3C rel island area float4s) and one
tROptiMeshData per mesh (0x00EB0023: +0x38 islands, +0x44 rel draw params {primType, baseVertex, startIndex, indexCount}).
The converter that made the .skate wrote one material per retail mesh (provenance asset_id / mesh_index) with the mesh's whole
index buffer in order, so each island is one run of the .skate's triangles (side-session note render-cull-islands.md: exact for
University, DownTown, StartPark, MaloofMoneyCup).

Output private/maps/<map name>.s3islands (S3ISLE01, little-endian): magic, u32 version 4, u32 district triangles, u32 district
vertices, u32 island count, then per island u32 first triangle, u32 triangle count, u32 model (retail model asset in stream
order), u32 flags (bit 0: TU3 runs the area test on the island's lane group, see model_islands), 3 f32 AABB min, 3 f32 AABB max,
4 f32 area (the retail values unchanged); then u32 quad count and per anti-frustum quad u32 tree (the asset holding it, stream
order) and 4 x 3 f32 vertices (curtain_quads). Read by renderer/src/visual_map.cpp load_island_sidecar.

Usage (package-venv python: numpy and the recomp tree's stream / RX2 readers, imported read only):
  python -B tools/prepare_world_islands.py MAP.skate "skate 3 data/game/data/content/worldDIST_University.big" [--out FILE]
"""
import argparse
import json
import struct
import sys
import tempfile
import zlib
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
RECOMP = HERE.parents[1] / 'skate 3 recomp'
if not RECOMP.is_dir():
    RECOMP = Path(r"M:\Skate 3 Modding and saves\Native build\skate 3 recomp")
sys.path.insert(0, str(RECOMP))
sys.path.insert(0, str(RECOMP / 'tools' / 'vendor' / 'university' / 'tools' / 'vanilla_map_extraction' / 'tools'))
sys.path.insert(0, str(RECOMP / 'tools' / 'vendor' / 'utt'))
from tools.owned_game.big import BigArchive  # noqa: E402
from skate3_streams import load_district_stream, ASSET_TYPE_MODEL  # noqa: E402
from mdl_parser import parse_rx2  # noqa: E402


class Reader:
    def __init__(self, data):
        self.b, self.o = data, 0

    def u(self):
        v = struct.unpack_from('<I', self.b, self.o)[0]
        self.o += 4
        return v

    def take(self, n):
        v = self.b[self.o:self.o + n]
        self.o += n
        return v

    def string(self):
        return bytes(self.take(self.u())).decode()

    def stored(self, expected):
        method, n = self.u(), self.u()
        raw = bytes(self.take(n))
        out = raw if method == 0 else zlib.decompress(raw) if method == 1 else None
        if out is None or len(out) != expected:
            raise ValueError('unsupported or corrupt stored block')
        return out


VERTEX = np.dtype([('p', '<f4', (3,)), ('n', '<f4', (3,)), ('uv', '<f4', (2,)), ('lm', '<f4', (2,)), ('mat', '<u4'),
                   ('decal', '<f4', (2,)), ('frame', 'i1', (4,))])


def read_skate(path):
    """The parts of a SKATE12..14 map this needs: name, material provenance, vertices, indices (skate_map.hpp layout)."""
    r = Reader(Path(path).read_bytes())
    magic = bytes(r.take(8))
    if magic[:5] != b'SKATE' or not 12 <= int(magic[5:7]) <= 14:
        raise ValueError(f'{path}: not a SKATE12..14 map')
    if r.u() != 0x12345678:
        raise ValueError(f'{path}: bad byte-order mark')
    name = r.string()
    r.take(16)          # spawn, heading
    r.take(45 * 4)      # environment
    counts = [r.u() for _ in range(9)]
    materials, textures, vertices, indices = counts[:4]
    prov = {}
    for m in range(materials):
        r.string()
        r.take(80)
        if r.u():
            r.take(16)
            r.string()
            r.take(8)
            for _ in range(r.u()):
                r.string()
                r.take(16)
            for _ in range(r.u()):
                r.string()
                for _ in range(r.u()):
                    r.string()
            p = json.loads(r.string())
            prov[(int(p['asset_id'], 16), int(p['mesh_index']))] = m + 1
    for _ in range(textures):
        r.string()
        r.take(12)
        r.u()
        r.take(r.u())
    v = np.frombuffer(r.stored(vertices * 56), dtype=VERTEX)
    i = np.frombuffer(r.stored(indices * 4), dtype='<u4')
    return name, prov, v, i


def toc(d):
    n = struct.unpack_from('>i', d, 0x20)[0]
    t = struct.unpack_from('>i', d, 0x30)[0]
    return [struct.unpack_from('>5i', d, t + k * 24) + (struct.unpack_from('>I', d, t + k * 24 + 20)[0],) for k in range(n)]


def model_islands(d):
    """tRModelData's island boxes / areas and each tROptiMeshData's island draw params, keyed by the mesh-info record offset."""
    recs = toc(d)
    model = [r for r in recs if r[5] == 0x00EB0001]
    if len(model) != 1:
        return None  # not a single-model arena: its meshes (if converted) get HOST blocks at run time
    o = model[0][0]
    _, meshes, _, islands = struct.unpack_from('>4H', d, o + 0x30)
    table = o + struct.unpack_from('>I', d, o + 0x24)[0]
    boxes = o + struct.unpack_from('>I', d, o + 0x38)[0]
    areas = o + struct.unpack_from('>I', d, o + 0x3C)[0]
    box = np.array(struct.unpack_from('>%df' % (8 * islands), d, boxes), dtype=np.float32).reshape(islands, 8)
    area = np.array(struct.unpack_from('>%df' % (4 * islands), d, areas), dtype=np.float32).reshape(islands, 4)
    # DoFrustumCulling 82817034..44 skips the area test for a group of 4 islands (the model's island list in steps of 4, the job count
    # rounded up to 4 by the WorldPresEntityOptimesh ctor 82791CF8) whose area.w are all 0. Retail area.w is 0 everywhere, so only a
    # model's last, padded group can be tested: its lanes past the island count read the bytes after the area array (the arena's CPU
    # part is loaded as stored). tested[i]: island i's group runs the area test.
    padded = (islands + 3) & ~3
    w = [struct.unpack_from('>f', d, areas + 16 * k + 12)[0] if areas + 16 * k + 16 <= len(d) else 0.0 for k in range(padded)]
    tested = [any(w[g * 4 + j] != 0.0 for j in range(4)) for g in range(padded // 4)]
    tested = np.array([tested[k // 4] for k in range(islands)], dtype=bool)
    out, first = {}, 0
    for k in range(meshes):
        ref = struct.unpack_from('>I', d, table + 8 * k)[0]
        rec = recs[ref]
        if rec[5] != 0x00EB0023:
            raise ValueError('mesh table entry is not a tROptiMeshData')
        q = rec[0]
        n = struct.unpack_from('>I', d, q + 0x38)[0]
        dp = q + struct.unpack_from('>I', d, q + 0x44)[0]
        params = [struct.unpack_from('>4I', d, dp + 16 * j) for j in range(n)]
        ib = recs[struct.unpack_from('>I', d, q + 0x30)[0]]
        ib_data = recs[struct.unpack_from('>I', d, q + 0x30)[0] - 1]
        info = recs[struct.unpack_from('>I', d, q + 0x28)[0]][0]
        out[info] = {'first': first, 'params': params, 'ib': ib, 'ib_data': ib_data}
        first += n
    if first != islands:
        raise ValueError('mesh island counts do not add up to the model count')
    return box, area, tested, out


def curtain_quads(assets):
    """The anti-frustum quads ("viz curtains") of the stream: every RW4 arena's TOC records of type 0x00EB0025 (registered by
    cProcessArenaAsset::ProcessAntiFrustumData 82C9B690, AntiFrustumManager::AddAntiFustums 827FD2B8 builds one KD tree per asset):
    tAntiFrustumData = AABB (32 B), u32 count at +0x20, rel offset at +0x24 (0x30), then count quads of 4 vec4 world-space vertices
    (w 0). Returns (tree, 12 floats) in stream asset order; tree = the asset's index among the assets holding quads."""
    out, trees = [], 0
    for asset in assets:
        d = asset.data
        if d[:4] != b'\x89RW4':
            continue
        found = False
        for r in toc(d):
            if r[5] != 0x00EB0025:
                continue
            o = r[0]
            count = struct.unpack_from('>I', d, o + 0x20)[0]
            base = o + struct.unpack_from('>I', d, o + 0x24)[0]
            for k in range(count):
                v = struct.unpack_from('>16f', d, base + 64 * k)
                out.append((trees, (v[0], v[1], v[2], v[4], v[5], v[6], v[8], v[9], v[10], v[12], v[13], v[14])))
                found = True
        trees += found
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('skate', type=Path)
    ap.add_argument('big', type=Path, help='worldDIST_<X>.big (or a folder holding DIST_<X>_Pres.xst + cPres_*.xsf)')
    ap.add_argument('--district', help='DIST_<X> (default: from the .big name)')
    ap.add_argument('--out', type=Path)
    a = ap.parse_args()

    name, prov, V, idx = read_skate(a.skate)
    triangles = len(idx) // 3
    tri_material = V['mat'][idx[0::3]]
    change = np.flatnonzero(np.diff(tri_material)) + 1
    starts = np.concatenate(([0], change))
    ends = np.concatenate((change, [triangles]))
    runs = {}
    for s, e in zip(starts, ends):
        if int(tri_material[s]) in runs:
            raise SystemExit('a material owns several triangle runs: not a converter-order map')
        runs[int(tri_material[s])] = (int(s), int(e))

    district = a.district or (a.big.stem[len('world'):] if a.big.stem.lower().startswith('world') else a.big.stem)
    with tempfile.TemporaryDirectory(prefix='s3islands-') as tmp:
        stream = a.big
        if a.big.is_file():
            # data/content/world/stream/<district>/<district>_Pres.xst + cPres_*.xsf (a DLC archive holds several districts, with
            # their own spellings: Dist_Zen, DLC_DW_MegaCompund; pass --district for those).
            archive = BigArchive(a.big)
            for e in archive.entries:
                parts = e.path.replace('\\', '/').split('/')
                if len(parts) < 2 or parts[-2].lower() != district.lower():
                    continue
                low = parts[-1].lower()
                if low == f'{district.lower()}_pres.xst' or (low.startswith('cpres_') and low.endswith('.xsf')):
                    (Path(tmp) / parts[-1]).write_bytes(archive.read(e))
                    district = parts[-2]
            stream = Path(tmp)
        everything = load_district_stream(stream, 'Pres', district)
        assets = [x for x in everything if x.record.asset_type == ASSET_TYPE_MODEL]
        curtains = curtain_quads(everything)

    records, covered, skipped = [], np.zeros(triangles, dtype=bool), 0
    for model_index, asset in enumerate(assets):
        d = asset.data
        header = struct.unpack_from('>i', d, 0x44)[0]
        islands = model_islands(d)
        if islands is None:
            skipped += 1
            continue
        box, area, tested, by_info = islands
        parsed = parse_rx2(d, source_path=None, strict=False)
        for mesh_index, mesh in enumerate(parsed.meshes):
            m = by_info[mesh.source_offsets['mesh_info']]
            material = prov.get((asset.record.asset_id, mesh_index))
            run = runs.get(material) if material else None
            if run is None:
                continue
            # The converter's triangle list: the index count at the IB info block + 32, capped by the buffer, triangles with an index
            # past the vertex count dropped (mdl_parser parser.py 632-679).
            count = min(struct.unpack_from('>i', d, m['ib'][0] + 32)[0], m['ib_data'][2] // 2)
            count -= count % 3
            raw = np.frombuffer(d, dtype='>u2', count=count, offset=m['ib_data'][0] + header).astype(np.uint32).reshape(-1, 3)
            kept = np.concatenate(([0], np.cumsum((raw < len(mesh.vertices)).all(axis=1))))
            if int(kept[-1]) != run[1] - run[0]:
                raise SystemExit(f'mesh {asset.record.asset_id:#x}/{mesh_index}: triangle count differs from the .skate')
            for j, (_, _, start, n) in enumerate(m['params']):
                g = m['first'] + j
                s0 = int(kept[min(start // 3, len(raw))])
                s1 = int(kept[min((start + n) // 3, len(raw))])
                if s1 <= s0:
                    continue
                first = run[0] + s0
                covered[first:first + s1 - s0] = True
                records.append((first, s1 - s0, model_index, 1 if tested[g] else 0, *box[g, 0:3], *box[g, 4:7], *area[g]))

    records.sort(key=lambda r: r[0])
    out = a.out or HERE.parent / 'private' / 'maps' / f'{name}.s3islands'
    out.parent.mkdir(parents=True, exist_ok=True)
    with open(out, 'wb') as f:
        f.write(b'S3ISLE01')
        f.write(struct.pack('<4I', 4, triangles, len(V), len(records)))
        for r in records:
            f.write(struct.pack('<4I10f', *r))
        f.write(struct.pack('<I', len(curtains)))
        for tree, quad in curtains:
            f.write(struct.pack('<I12f', tree, *quad))
    print(f'{out}: {name} {len(records)} islands ({sum(r[3] for r in records)} area-tested) over {int(covered.sum())} of {triangles} triangles '
          f'({len(assets) - skipped} retail models' + (f', {skipped} model assets without one tRModelData skipped)' if skipped else ')')
          + f'; {len(curtains)} anti-frustum quads in {len({t for t, _ in curtains})} assets')
    if int(covered.sum()) != triangles:
        print(f'WARNING: {triangles - int(covered.sum())} triangles have no island (HOST blocks at run time)')


if __name__ == '__main__':
    main()
