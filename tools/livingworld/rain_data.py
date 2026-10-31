#!/usr/bin/env python3
"""Decode the RAIN road network (`pegasus::tRAINData`, arena record type 0x00EB0013) of a district. Read-only.

RAIN is the living-world road/lane network. TU3 names: Sk8::LivingWorld::RAINMan (826B1010..), RAIN::SuperRoad / Road /
Segment / Intersection / Pin / Passage / PedRainNode (82E1xxxx), data types pegasus::tRAINData / tRAINSuperRoad / tRAINRoad /
tRAINIntersection. Vehicles drive it (Vehicle::UpdateOnFollowLaneTargetTransform 82C3EEE8, ...OnLaneChange..., ...OnIntersection...)
and pedestrians navigate it too (RoadNetworkTargetIterator, Intersection::PopulatePedData, Road::PopulatePedData).

Record layout (all big-endian; "rel" pointers are byte offsets, relative to the container named, exactly as the Unfix/Fixup
functions 829627B0 / 82962890 / 82962958 / 82962A40 / 82962B20 / 82962C18 rewrite them; RECOVERED):

  tRAINData (record start = 0)
    +0x00 vec4 aabb_min (w=1)   +0x10 vec4 aabb_max (w=1)            world metres, covers every road point of the record
    +0x20 u32 intersection_count   +0x24 u32 road_count   +0x28 u32 superroad_count
    +0x2C u32 intersections_at (rel to record)  +0x30 u32 roads_at  +0x34 u32 superroads_at
    +0x38 8 bytes 0xDE padding.   Arrays: intersections 608 B, roads 160 B, superroads 64 B each (strides from the Unfix loops).
    The nested arrays (Hermite curves, arc-length tables) follow the arrays in the record, 16-byte aligned.
  tRAINSuperRoad (64 B)   (a whole street: a chain of Roads; SuperRoad ctor 82E14158 memcpy()s these 64 bytes to this+8)
    +0x00 u64 id   +0x08 u64 link_a   +0x10 u32 n_a   +0x14 pad   +0x18 u64 link_b   +0x20 u32 n_b   +0x24 f32 length_m
    +0x28 f32 lane_width_a (m)  +0x2C f32 lane_width_b (m)  +0x30 f32 speed_limit_mps  +0x34 u32 lanes_a  +0x38 u32 lanes_b  +0x3C pad
  tRAINRoad (160 B)   (a run of Hermite segments of one SuperRoad; Road ctor 82E13560 reads curve array at +0x7C, count at +0x78)
    +0x00 u64 id
    +0x08 pin A (56 B)   +0x40 pin B (56 B)      tRAINPin: +0 u64 neighbour_id (0 = none) +8 u32 +12 u32 +16 u32 count +20.. zero, +0x24 five u32 rel ptr slots
    +0x78 u32 segment_count  +0x7C rel ptr to segments (224 B each)
    +0x80 f32 speed_limit_mps  +0x84 u32 lanes  +0x88 f32 lane_width_m  +0x8C f32 length_m  +0x90 f32 start_distance_m (along the SuperRoad)
    +0x94 u32 start_segment_index (along the SuperRoad; RAIN::SortRoadsByStartSegmentIndex)  +0x98 u64 superroad_id
  tRAINSegment (224 B)   cubic Hermite curve + road edge points
    +0x00 vec4 p0  +0x10 vec4 p1  +0x20 vec4 t0  +0x30 vec4 t1   (w = 0; tangents are unit-direction * segment length)
    +0x40 f32 length_m  +0x44 u32 table_count (16)  +0x48 rel ptr (to the segment) -> f32[16] cumulative arc length at uniform parameter steps
    +0x50 4 x vec4 edge points (xyz; w holds stale bits): [left(p0), right(p0), left(p1), right(p1)] (INFERRED order from geometry)
    +0x90 4 x vec4 edge tangents (xyz)   +0xD0 f32 end_distance_m (cumulative length from the road start to this segment's end)
  tRAINIntersection (608 B)   (Intersection ctor 82E10FD0: 4 pins at +0x80, 4 pins at +0x160, passages at +0x250)
    +0x00 4 x vec4 + 4 x vec4  corner points (w stale)      +0x80 4 x tRAINPin      +0x160 4 x tRAINPin
    +0x240 f32 speed_limit_mps (8.333 = 30 km/h in University) +0x244 u32 0   +0x248 u64 intersection_id (the key of RAINMan's intersection
    hash map: AddRAINData 826B1F18 `ld r30,584(r11)`; SuperRoad link_a/link_b and Road pin neighbour ids refer to it)
    +0x250 rel ptr (to the intersection) to passages  +0x254 u32 passage_count
  tRAINPassage (112 B)    cubic Hermite curve through the intersection (Passage dtor 82E12780; Intersection::CheckIfPassage)
    +0x00 p0 +0x10 p1 +0x20 t0 +0x30 t1 (vec4)  +0x40 f32 length_m  +0x44 u32 16  +0x48 rel ptr (to the passage) -> f32[16] arc table
    +0x50 f32 value (INFERRED width) +0x54 u32 +0x58 u32 +0x5C u32 (INFERRED pin indices 0..3)  +0x60 16 bytes pad

Everything not named above is kept raw. `issues` lists any layout check that failed (should be empty).
"""
import argparse
import json
import math
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import arena_streams as A  # noqa: E402

REC_TYPE = 0x00EB0013


def u32(b, o):
    return struct.unpack_from('>I', b, o)[0]


def f32(b, o):
    return struct.unpack_from('>f', b, o)[0]


def u64h(b, o):
    return f'{struct.unpack_from(">Q", b, o)[0]:016X}'


def vec3(b, o):
    return [round(x, 4) for x in struct.unpack_from('>3f', b, o)]


def parse_pin(b, base):
    return {
        'neighbour_id': u64h(b, base),
        'w8': u32(b, base + 8), 'w12': u32(b, base + 12), 'count': u32(b, base + 16),
        'ptr_slots_rel': [u32(b, base + 0x24 + 4 * i) for i in range(5)],
    }


def arc_table(b, base, issues, what):
    n, ptr = u32(b, base + 0x44), u32(b, base + 0x48)
    at = base + ptr
    if n != 16 or not (0 <= at and at + 64 <= len(b)):
        issues.append(f'{what}: arc table n={n} ptr={ptr}')
        return []
    return [round(x, 4) for x in struct.unpack_from('>16f', b, at)]


def parse_curve(b, base):
    p0, p1, t0, t1 = (vec3(b, base + 16 * i) for i in range(4))
    return {'p0': p0, 'p1': p1, 't0': t0, 't1': t1, 'length': round(f32(b, base + 0x40), 4)}


def hermite(c, s):
    s2, s3 = s * s, s * s * s
    h00, h10, h01, h11 = 2 * s3 - 3 * s2 + 1, s3 - 2 * s2 + s, -2 * s3 + 3 * s2, s3 - s2
    return [h00 * c['p0'][i] + h10 * c['t0'][i] + h01 * c['p1'][i] + h11 * c['t1'][i] for i in range(3)]


def parse_record(b):
    issues = []
    out = {'size': len(b)}
    out['aabb_min'] = [round(x, 4) for x in struct.unpack_from('>3f', b, 0)]
    out['aabb_max'] = [round(x, 4) for x in struct.unpack_from('>3f', b, 16)]
    ni, nr, ns, pi, pr, ps = struct.unpack_from('>6I', b, 0x20)
    out['counts'] = {'intersections': ni, 'roads': nr, 'superroads': ns}
    out['array_offsets'] = {'intersections': pi, 'roads': pr, 'superroads': ps}
    supers = []
    for i in range(ns):
        o = ps + 64 * i
        supers.append({
            'id': u64h(b, o), 'link_a': u64h(b, o + 8), 'n_a': u32(b, o + 16), 'link_b': u64h(b, o + 24), 'n_b': u32(b, o + 32),
            'length': round(f32(b, o + 36), 3), 'lane_width_a': round(f32(b, o + 40), 3), 'lane_width_b': round(f32(b, o + 44), 3),
            'speed_limit_mps': round(f32(b, o + 48), 4), 'lanes_a': u32(b, o + 52), 'lanes_b': u32(b, o + 56)})
    roads = []
    for i in range(nr):
        o = pr + 160 * i
        nseg, segptr = u32(b, o + 0x78), u32(b, o + 0x7C)
        road = {'id': u64h(b, o), 'pin_a': parse_pin(b, o + 8), 'pin_b': parse_pin(b, o + 64),
                'speed_limit_mps': round(f32(b, o + 0x80), 4), 'lanes': u32(b, o + 0x84), 'lane_width': round(f32(b, o + 0x88), 3),
                'length': round(f32(b, o + 0x8C), 3), 'start_distance': round(f32(b, o + 0x90), 3),
                'start_segment_index': u32(b, o + 0x94), 'superroad_id': u64h(b, o + 0x98), 'segments': []}
        total = 0.0
        for k in range(nseg):
            so = o + segptr + 224 * k
            seg = parse_curve(b, so)
            seg['edges'] = [vec3(b, so + 0x50 + 16 * j) for j in range(4)]
            seg['edge_tangents'] = [vec3(b, so + 0x90 + 16 * j) for j in range(4)]
            tab = arc_table(b, so, issues, f'road {i} seg {k}')
            if tab and abs(tab[-1] - seg['length']) > 0.01:
                issues.append(f'road {i} seg {k}: arc table end {tab[-1]} != length {seg["length"]}')
            total_next = total + seg['length']
            seg['end_distance'] = round(f32(b, so + 0xD0), 4)
            if abs(seg['end_distance'] - total_next) > 0.01:
                issues.append(f'road {i} seg {k}: end distance {seg["end_distance"]} != cumulative {total_next:.4f}')
            seg['arc_table'] = tab
            total += seg['length']
            road['segments'].append(seg)
        if nseg and abs(total - road['length']) > 0.05:
            issues.append(f'road {i}: segment length sum {total:.3f} != road length {road["length"]}')
        roads.append(road)
    inters = []
    for i in range(ni):
        o = pi + 608 * i
        npass, passptr = u32(b, o + 0x254), u32(b, o + 0x250)
        isec = {'id': u64h(b, o + 0x248), 'speed_limit_mps': round(f32(b, o + 0x240), 4), 'corners_a': [vec3(b, o + 16 * j) for j in range(4)], 'corners_b': [vec3(b, o + 64 + 16 * j) for j in range(4)],
                'corner_w_a': u32(b, o + 12), 'corner_w_b': u32(b, o + 76),
                'pins_in': [parse_pin(b, o + 0x80 + 56 * j) for j in range(4)],
                'pins_out': [parse_pin(b, o + 0x160 + 56 * j) for j in range(4)], 'passages': []}
        for k in range(npass):
            po = o + passptr + 112 * k
            ps_ = parse_curve(b, po)
            ps_['arc_table'] = arc_table(b, po, issues, f'intersection {i} passage {k}')
            ps_['value'] = round(f32(b, po + 0x50), 4)
            ps_['words'] = [u32(b, po + 0x54), u32(b, po + 0x58), u32(b, po + 0x5C)]
            isec['passages'].append(ps_)
        inters.append(isec)
    out['superroads'], out['roads'], out['intersections'] = supers, roads, inters
    # AABB check: every segment point inside the record AABB (small tolerance)
    lo, hi = out['aabb_min'], out['aabb_max']
    for r in roads:
        for s in r['segments']:
            for p in (s['p0'], s['p1']):
                if any(p[a] < lo[a] - 0.5 or p[a] > hi[a] + 0.5 for a in range(3)):
                    issues.append(f'segment point {p} outside AABB')
                    break
    out['issues'] = issues
    return out


def build_district(setup_source, game_root, district):
    big = Path(game_root) / 'content' / f'worldDIST_{district}.big'
    assets = A.load_sim_assets(setup_source, big)
    records = []
    for asset_id, cell, rec in A.iter_records(assets, REC_TYPE):
        r = parse_record(rec)
        r.update({'asset_id': f'{asset_id:016X}', 'cell': cell, 'cell_xz': A.cell_xz(cell)})
        records.append(r)
    # topology / cross-reference summary
    road_ids = {r_['id'] for rec in records for r_ in rec['roads']}
    isec_ids = {i['id'] for rec in records for i in rec['intersections']}
    super_ids = {s['id'] for rec in records for s in rec['superroads']}
    isec_n = sum(len(rec['intersections']) for rec in records)
    nbr = [p[k]['neighbour_id'] for rec in records for r_ in rec['roads'] for p in [r_] for k in ('pin_a', 'pin_b')]
    nbr_nonzero = [n for n in nbr if n != '0' * 16]
    summary = {
        'records': len(records), 'roads': sum(len(r['roads']) for r in records), 'superroads': sum(len(r['superroads']) for r in records),
        'intersections': isec_n, 'segments': sum(len(r_['segments']) for r in records for r_ in r['roads']),
        'passages': sum(len(i['passages']) for r in records for i in r['intersections']),
        'road_length_m': round(sum(r_['length'] for r in records for r_ in r['roads']), 1),
        'unique_road_ids': len(road_ids), 'unique_superroad_ids': len(super_ids),
        'road_pin_neighbours': len(nbr_nonzero), 'road_pin_neighbours_that_are_roads': sum(1 for n in nbr_nonzero if n in road_ids),
        'road_pin_neighbours_that_are_intersections': sum(1 for n in nbr_nonzero if n in isec_ids),
        'road_pin_neighbours_unresolved': sorted({n for n in nbr_nonzero if n not in road_ids and n not in isec_ids}),
        'unique_intersection_ids': len(isec_ids),
        'layout_issues': sum(len(r['issues']) for r in records),
        'speed_limits_mps': sorted({r_['speed_limit_mps'] for r in records for r_ in r['roads']}),
        'lane_widths_m': sorted({round(r_['lane_width'], 1) for r in records for r_ in r['roads']}),
    }
    return {'format': 'tRAINData (0x00EB0013); see tools/livingworld/rain_data.py docstring and research/LIVING_WORLD.md',
            'district': district, 'summary': summary, 'records': records}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--setup-source', required=True, type=Path)
    ap.add_argument('--game-root', required=True, type=Path)
    ap.add_argument('--district', default='University')
    ap.add_argument('--out', required=True, type=Path)
    a = ap.parse_args()
    d = build_district(a.setup_source, a.game_root, a.district)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(json.dumps(d, indent=None, separators=(',', ':')))
    print(json.dumps(d['summary'], indent=1))


if __name__ == '__main__':
    main()
