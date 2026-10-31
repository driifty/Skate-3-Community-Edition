#!/usr/bin/env python3
"""Decode the NavPower navmesh tiles (Sim arena record type 0x00EB0027) of a district. Read-only on the game data.

Written for the 2026-10-31 pathing research (research/LIVING_WORLD.md "Pedestrian navmesh"); the census pedestrians path-find on
this mesh in TU3 (NoRoadWander, NavRig A*). Output: <District>.navmesh.json, which tools/livingworld/pack_population.py packs into
<District>.s3navmesh for the deck viewer. Uses tools/livingworld/arena_streams.py. Usage:
  python -B tools/livingworld/navmesh_data.py --setup-source "../skate 3 recomp" --game-root "../skate 3 data/game/data"
      --out private/livingworld/University.navmesh.json

Container (all big-endian; RECOVERED from Simulation::RegArena 8285AC70 case 0x26 + sub_8292E0C0 and by validating on all 105 tiles):
  record 0x00EB0027 (Sim registry asset type 0x26; handler sub_82C9B250; Unfix sub_82965498):
    +0x00 u32 (0x30, unused here)  +0x04 u32 tile_count  +0x08 u32 ptr to u32[tile_count] tile offsets (rel. to the record)
  tile (NavPower tile file; loader sub_8293B620 checks the header and the checksum):
    +0x00 u32 0xFFFFFFFF (endianness marker: 0 = needs byte swap)  +0x04 u32 version 2  +0x08 u32 payload bytes (0 = empty tile stub)
    +0x0C u32 checksum (sum of all payload dwords)  +0x10 u32 flags (bit0 = fixed up)  +0x14 u32 0
    payload at +0x18 = chunks {u32 id, u32 size, u32 0}+data.  Chunk 0x00010000 = navmesh (handler 829274A0 -> sub_82937450):
      {u32 0xFFFFFFFF, u32 format version 23, u32 graph_count}, then per graph an entry of `entry_bytes`:
  graph entry (sub_82938158 constructs a tile object from it):
    +0x00 u32 23  +0x04 u32 graph/layer index  +0x08 u32 polygon_block_bytes  +0x0C u32 entry_bytes
    +0x10 f32[4] 0.12 0.35 0.2 1.6 (constant in all tiles; INFERRED agent / link parameters)
    +0x20 f32[6] tile AABB (min xyz, max xyz) in world metres
    +0x38 .. +0x137 zeros and a 128-byte block that is identical in every tile (a mesh signature; unused)
    +0x138 polygon block (polygon_block_bytes), then a bounding-volume tree (root = the AABB again; nodes with 0x8000xxxx leaf offsets)
  polygon (variable size 52 + 24*n):
    +0x00 u32 pad  +0x04..+0x0F zeros  +0x10 f32[3] centroid  +0x1C f32 bounding radius  +0x20 f32 FLT_MAX (A* scratch cost)  +0x24 u32 0 (A* scratch)
    +0x28 u32 flags: bits 0-6 vertex count n, bits 7-22 = 0xFFFF, bits 23-27 graph layer
    +0x2C u32: bits 8-11 class A, bits 12-15 class B (polygon class = max(A, B); sub_82926640), bits 16-25 tile index (runtime), bit 26 = unknown flag
    +0x30 u32: high byte = small integer 2..n-1 (UNRESOLVED), +0x34 = the first vertex entry
  vertex entry (24 B) at polygon +0x34 + 24*i: u32 link, f32 x, f32 y, f32 z, u32 edge flags (0xFFFF0000, bit 13 = 0x2000 on some boundary edges), u32 0.
    The edge of vertex i runs to vertex (i+1) % n. link = offset of the neighbouring polygon from the graph entry start (= polygon_block_offset + 0x138),
    0 = no neighbour across this edge (wall / unlinked tile border).
"""
import argparse
import collections
import json
import math
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'livingworld'))
import arena_streams as A  # noqa: E402

REC_TYPE = 0x00EB0027


def u32(b, o):
    return struct.unpack_from('>I', b, o)[0]


def f32(b, o):
    return struct.unpack_from('>f', b, o)[0]


def parse_tile(rec, t, issues, what):
    hdr = struct.unpack_from('>6I', rec, t)
    if hdr[0] != 0xFFFFFFFF or hdr[1] != 2:
        issues.append(f'{what}: tile header {hdr}')
        return None
    if hdr[2] == 0:
        return {'empty': True}
    # checksum = sum of payload dwords (sub_8293B620)
    payload = rec[t + 24:t + 24 + hdr[2]]
    s = sum(struct.unpack('>%dI' % (len(payload) // 4), payload[:len(payload) // 4 * 4])) & 0xFFFFFFFF
    if s != hdr[3]:
        issues.append(f'{what}: checksum {s:08X} != {hdr[3]:08X}')
    cid, csize, cflag = struct.unpack_from('>3I', rec, t + 24)
    if cid != 0x10000 or cflag != 0 or csize + 12 != hdr[2]:
        issues.append(f'{what}: chunk {cid:X} {csize} {cflag}')
    q = t + 24 + 12
    marker, ver, ngraph = struct.unpack_from('>3I', rec, q)
    if marker != 0xFFFFFFFF or ver != 23:
        issues.append(f'{what}: navmesh chunk marker/version {marker:X} {ver}')
    e = q + 12
    graphs = []
    for k in range(ngraph):
        graphs.append(parse_graph(rec, e, issues, f'{what} graph {k}'))
        e += u32(rec, e + 12)
    return {'empty': False, 'graphs': graphs}


def parse_graph(rec, e, issues, what):
    ver, layer, pbytes, size = struct.unpack_from('>4I', rec, e)
    g = {'version': ver, 'layer': layer, 'poly_bytes': pbytes, 'entry_bytes': size,
         'params': [round(x, 4) for x in struct.unpack_from('>4f', rec, e + 16)],
         'aabb': [round(x, 3) for x in struct.unpack_from('>6f', rec, e + 32)]}
    base = e + 312
    polys, off, by_off = [], 0, {}
    while off < pbytes:
        p = base + off
        w40 = u32(rec, p + 40)
        n = w40 & 0x7F
        verts, links, wflags = [], [], []
        for i in range(n):
            vo = p + 52 + 24 * i
            link = u32(rec, vo)
            x, y, z = struct.unpack_from('>3f', rec, vo + 4)
            fl = u32(rec, vo + 16)
            verts.append((x, y, z))
            links.append(link)
            wflags.append(fl)
        w44, w48 = u32(rec, p + 44), u32(rec, p + 48)
        by_off[off] = len(polys)
        polys.append({'off': off, 'n': n, 'w40': w40, 'w44': w44, 'w48': w48, 'verts': verts, 'links': links, 'eflags': wflags,
                      'center': struct.unpack_from('>3f', rec, p + 16), 'radius': f32(rec, p + 28)})
        off += 52 + 24 * n
    if off != pbytes:
        issues.append(f'{what}: polygon block ends at {off} != {pbytes}')
    for pl in polys:
        nb = []
        for l in pl['links']:
            if l == 0:
                nb.append(-1)
            elif (l - 312) in by_off:
                nb.append(by_off[l - 312])
            else:
                nb.append(-2)
                issues.append(f'{what}: link {l:X} does not hit a polygon start')
        pl['nb'] = nb
    # reciprocity
    for i, pl in enumerate(polys):
        for k, j in enumerate(pl['nb']):
            if j >= 0 and not any(polys[j]['nb'][m] == i for m in range(polys[j]['n'])):
                issues.append(f'{what}: poly {i} edge {k} link not reciprocal')
    g['polys'] = polys
    return g


def poly_class(p):
    a, b = (p['w44'] >> 8) & 0xF, (p['w44'] >> 12) & 0xF
    return max(a, b)


def area_xz(vs):
    a = 0.0
    for i in range(len(vs)):
        x1, _, z1 = vs[i]
        x2, _, z2 = vs[(i + 1) % len(vs)]
        a += x1 * z2 - x2 * z1
    return abs(a) / 2


def build(setup_source, game_root, district):
    big = Path(game_root) / 'content' / f'worldDIST_{district}.big'
    assets = A.load_sim_assets(setup_source, big)
    issues, tiles, empty_cells = [], [], []
    for asset_id, cell, rec in A.iter_records(assets, REC_TYPE):
        cxz = A.cell_xz(cell)
        cnt, ptrs = u32(rec, 4), u32(rec, 8)
        for i in range(cnt):
            t = parse_tile(rec, u32(rec, ptrs + 4 * i), issues, f'{cell}#{i}')
            if t is None:
                continue
            if t['empty']:
                empty_cells.append(list(cxz) if cxz else None)
                continue
            for g in t['graphs']:
                tiles.append({'cell': list(cxz) if cxz else None, 'asset_id': f'{asset_id:016X}', 'record_bytes': len(rec), 'graph': g})
    tiles.sort(key=lambda t: (t['cell'][0], t['cell'][1]))
    return tiles, sorted(empty_cells), issues


def stitch(tiles):
    """DERIVED cross-tile links: unlinked edges parallel to and within 0.5 m of a cell border that overlap (>0.05 m along the border,
    < 1.5 m height difference) an unlinked edge on the facing side of the neighbour tile. NavPower links tiles at runtime; the stored
    data holds no cross-tile link (every stored link stays inside its tile, all 18,147 polygons lie inside their own 100 m cell,
    clipped about 0.1-0.17 m in from the cell border)."""
    byc = {tuple(t['cell']): i for i, t in enumerate(tiles)}
    edges = collections.defaultdict(list)
    sides = [('E', 0, 1), ('W', 0, -1), ('N', 2, 1), ('S', 2, -1)]
    nb_of = {'E': (100, 0), 'W': (-100, 0), 'N': (0, 100), 'S': (0, -100)}
    opp = {'E': 'W', 'W': 'E', 'N': 'S', 'S': 'N'}
    for ti, t in enumerate(tiles):
        cx, cz = t['cell']
        for pi, p in enumerate(t['graph']['polys']):
            n = p['n']
            for i in range(n):
                if p['nb'][i] != -1:
                    continue
                a, b = p['verts'][i], p['verts'][(i + 1) % n]
                for s, ax, sg in sides:
                    bound = (cx if ax == 0 else cz) + sg * 50
                    if abs(a[ax] - bound) < 0.5 and abs(b[ax] - bound) < 0.5 and abs(a[ax] - b[ax]) < 0.05:
                        lax = 2 if ax == 0 else 0
                        lo, hi = sorted((a[lax], b[lax]))
                        edges[(ti, s)].append((lo, hi, (a[1] + b[1]) / 2, pi, i, a, b, lax))
    links = set()
    portals = {}
    unmatched = 0
    for (ti, s), lst in edges.items():
        cx, cz = tiles[ti]['cell']
        nbt = byc.get((cx + nb_of[s][0], cz + nb_of[s][1]))
        if nbt is None:
            unmatched += len(lst)
            continue
        other = edges.get((nbt, opp[s]), [])
        for (lo, hi, y, pi, ei, a, b, lax) in lst:
            hit = False
            for (lo2, hi2, y2, pj, ej, a2, b2, _) in other:
                if min(hi, hi2) - max(lo, lo2) > 0.05 and abs(y - y2) < 1.5:
                    links.add((min((ti, pi), (nbt, pj)), max((ti, pi), (nbt, pj))))
                    # The portal: the overlap of the two border edges, on the midline between them (heights interpolated).
                    key = (min((ti, pi, ei), (nbt, pj, ej)), max((ti, pi, ei), (nbt, pj, ej)))
                    if key not in portals:
                        ends = []
                        for along in (max(lo, lo2), min(hi, hi2)):
                            pt = []
                            for e0, e1 in ((a, b), (a2, b2)):
                                u = (along - e0[lax]) / (e1[lax] - e0[lax]) if e1[lax] != e0[lax] else 0.0
                                pt.append([e0[k] + (e1[k] - e0[k]) * u for k in range(3)])
                            ends.append([round((pt[0][k] + pt[1][k]) / 2, 3) for k in range(3)])
                        portals[key] = ends
                    hit = True
            if not hit:
                unmatched += 1
    return sorted(links), unmatched, [[*k[0], *k[1], *v[0], *v[1]] for k, v in sorted(portals.items())]


def components(tiles, cross):
    parent = {}

    def find(x):
        while parent.setdefault(x, x) != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for ti, t in enumerate(tiles):
        for pi, p in enumerate(t['graph']['polys']):
            parent.setdefault((ti, pi), (ti, pi))
            for j in p['nb']:
                if j >= 0:
                    parent[find((ti, pi))] = find((ti, j))
    for a, b in cross:
        parent[find(a)] = find(b)
    c = collections.Counter(find(k) for k in list(parent))
    return sorted(c.values(), reverse=True)


def coverage(tiles, game_root_json_dir):
    """Fractions of the census regions and of the RAIN centre line lying on the navmesh (1 m raster of the polygons)."""
    import numpy as np
    from PIL import Image, ImageDraw
    X0, X1, Z0, Z1, S = -620, 560, -960, 520, 2.0
    W, H = int((X1 - X0) * S), int((Z1 - Z0) * S)
    img = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(img)
    code = {1: 1, 10: 2, 15: 3}
    for c in (15, 10, 1):
        for t in tiles:
            for p in t['graph']['polys']:
                if poly_class(p) == c:
                    d.polygon([((v[0] - X0) * S, (Z1 - v[2]) * S) for v in p['verts']], fill=code[c])
    M = np.array(img)
    cell = 1.0 / (S * S)
    out = {'raster_m2': {'class1': round(float((M == 1).sum() * cell)), 'class10': round(float((M == 2).sum() * cell)), 'class15': round(float((M == 3).sum() * cell))}, 'census': {}}
    lw = Path(game_root_json_dir)
    j = json.loads((lw / 'University.json').read_text())
    for lname in ('livingworld_npc_census', 'livingworld_vehicle_census'):
        for k in j['layers'][lname]['keys']:
            mask = Image.new('L', (W, H), 0)
            dm = ImageDraw.Draw(mask)
            for r in k['rects']:
                dm.rectangle([(r[0] - X0) * S, (Z1 - r[3]) * S, (r[2] - X0) * S - 1, (Z1 - r[1]) * S - 1], fill=1)
            mk = np.array(mask) > 0
            out['census'][f'{lname}:{k["name"]}'] = {
                'area_m2': round(float(mk.sum() * cell)),
                'class1_m2': round(float(((M == 1) & mk).sum() * cell)), 'class10_m2': round(float(((M == 2) & mk).sum() * cell)),
                'class15_m2': round(float(((M == 3) & mk).sum() * cell)), 'no_navmesh_m2': round(float(((M == 0) & mk).sum() * cell))}
    rain = json.loads((lw / 'University.rain.json').read_text())
    cc = collections.Counter()
    for rec in rain['records']:
        for r in rec['roads']:
            for s in r['segments']:
                for k in range(9):
                    u = k / 8
                    s2, s3 = u * u, u ** 3
                    h00, h10, h01, h11 = 2 * s3 - 3 * s2 + 1, s3 - 2 * s2 + u, -2 * s3 + 3 * s2, s3 - s2
                    x, z = [h00 * s['p0'][i] + h10 * s['t0'][i] + h01 * s['p1'][i] + h11 * s['t1'][i] for i in (0, 2)]
                    px, pz = int((x - X0) * S), int((Z1 - z) * S)
                    cc[int(M[pz, px])] += 1
    out['rain_centreline_samples_by_navmesh_code'] = {{0: 'none', 1: 'class1', 2: 'class10', 3: 'class15'}[k]: v for k, v in cc.items()}
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--setup-source', required=True, help='the old recomp project (its read-only parsers)')
    ap.add_argument('--game-root', required=True, help='the game data folder (the one with content/ and big/)')
    ap.add_argument('--district', default='University')
    ap.add_argument('--out', required=True)
    ap.add_argument('--lw-dir', default=str(REPO / 'private' / 'livingworld'))
    a = ap.parse_args()
    tiles, empty_cells, issues = build(a.setup_source, a.game_root, a.district)
    cross, border_unmatched, portals = stitch(tiles)
    comp_intra = components(tiles, [])
    comp_all = components(tiles, cross)
    cls_cnt, cls_area, vflag = collections.Counter(), collections.Counter(), collections.Counter()
    nverts = nedges = linked = 0
    for t in tiles:
        for p in t['graph']['polys']:
            c = poly_class(p)
            cls_cnt[c] += 1
            cls_area[c] += area_xz(p['verts'])
            nverts += p['n']
            for k in range(p['n']):
                nedges += 1
                if p['nb'][k] >= 0:
                    linked += 1
                vflag[hex(p['eflags'][k])] += 1
    aabb_min = [min(t['graph']['aabb'][i] for t in tiles) for i in range(3)]
    aabb_max = [max(t['graph']['aabb'][3 + i] for t in tiles) for i in range(3)]
    cov = coverage(tiles, a.lw_dir)
    summary = {
        'source_records': 'Sim arena record 0x00EB0027 (NavPower tile set), one per 100 m cell: %d records, %d with a tile, %d empty stubs' % (len(tiles) + len(empty_cells), len(tiles), len(empty_cells)),
        'tiles': len(tiles), 'polygons': sum(cls_cnt.values()), 'vertex_entries': nverts, 'edges': nedges,
        'edges_linked_inside_tile': linked, 'edges_unlinked': nedges - linked,
        'polygons_by_class': {str(k): v for k, v in sorted(cls_cnt.items())},
        'area_m2_by_class': {str(k): round(v) for k, v in sorted(cls_area.items())},
        'total_area_m2': round(sum(cls_area.values())),
        'aabb_min': [round(x, 2) for x in aabb_min], 'aabb_max': [round(x, 2) for x in aabb_max],
        'cell_x_range': [min(t['cell'][0] for t in tiles), max(t['cell'][0] for t in tiles)],
        'cell_z_range': [min(t['cell'][1] for t in tiles), max(t['cell'][1] for t in tiles)],
        'edge_flag_values': dict(vflag),
        'cross_tile_links_derived': len(cross), 'border_edges_without_counterpart': border_unmatched,
        'connected_components_inside_tiles_only': len(comp_intra),
        'connected_components_after_derived_stitching': len(comp_all), 'largest_component_polygons': comp_all[0], 'largest_components': comp_all[:10],
        'layout_issues': len(issues), 'coverage': cov,
    }
    out = {
        'format': 'NavPower navmesh tiles (arena record 0x00EB0027, navmesh format version 23); layout in the navmesh_extract.py docstring and research/lw-pathing-research.md',
        'district': a.district,
        'coordinates': 'world metres (same space as University.rain.json and the viewer); x/z ground plane, y up; no transform is applied to the vertices at load (identity)',
        'class_legend': {
            '1': 'walkable: sidewalks, plazas, open ground (target pick accepts class <= 1.0)',
            '10': 'road bed (100% of the 5,445 sampled RAIN centre-line points lie on class-10 polygons)',
            '15': 'steep ground (median slope 14 deg vs 3.5 deg for class 1; INFERRED), not accepted as a wander target'},
        'polygon_fields': {'cls': 'max(class A bits 8-11, class B bits 12-15)', 'ab': '[class A, class B]', 'f26': 'unknown flag, bit 26 of the class word', 'k': 'high byte of the dword at polygon +0x30 (2..n-1, UNRESOLVED)',
                           'v': 'flat [x,y,z,...] vertices, edge i = v[i] -> v[(i+1)%n]', 'nb': 'neighbour polygon index (same tile) across edge i, -1 = none', 'w': 'edge flag bit 13 (0x2000) per edge'},
        'summary': summary, 'issues': issues[:50],
        'derived_cross_tile_links': [[list(a_), list(b_)] for a_, b_ in cross],
        # [tile a, poly a, edge a, tile b, poly b, edge b, portal end 0 xyz, portal end 1 xyz]: the overlapping stretch of the two
        # border edges (DERIVED like the links above; NavPower's runtime tile linking, sub_82932258, is not decoded).
        'derived_cross_tile_portals': portals,
        'empty_cells': empty_cells,
        'tiles': [],
    }
    for t in tiles:
        g = t['graph']
        polys = []
        for p in g['polys']:
            polys.append({'cls': poly_class(p), 'ab': [(p['w44'] >> 8) & 0xF, (p['w44'] >> 12) & 0xF], 'f26': (p['w44'] >> 26) & 1, 'k': p['w48'] >> 24,
                          'v': [round(c, 3) for v in p['verts'] for c in v], 'nb': p['nb'], 'w': [1 if f & 0x2000 else 0 for f in p['eflags']]})
        out['tiles'].append({'cell': t['cell'], 'asset_id': t['asset_id'], 'layer': g['layer'], 'params': g['params'], 'aabb': g['aabb'], 'poly_count': len(polys), 'polys': polys})
    Path(a.out).parent.mkdir(parents=True, exist_ok=True)
    Path(a.out).write_text(json.dumps(out, separators=(',', ':')))
    print(json.dumps(summary, indent=1))


if __name__ == '__main__':
    main()
