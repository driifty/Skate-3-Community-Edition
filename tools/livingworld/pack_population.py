#!/usr/bin/env python3
"""Pack a district's living-world census and RAIN road network (private/livingworld/<District>.json and
<District>.rain.json, written by extract_living_world.py / rain_data.py) into the plain-text files the deck viewer
reads (tools/deck_viewer/living_world.hpp: Census::load, Roads::load). Read-only on the JSON.

<District>.s3census (whitespace separated):
  S3CENSUS3
  key <npc|vehicle> <name> <count> <rect_count> <category_count>
  rect <min_x> <min_z> <max_x> <max_z>                        (rect_count lines; the region's merged painted leaves)
  category <probability> <entity_count> <recipe> ...          (category_count lines; entities without a recipe dropped)
  model <recipe> <category> <opaque transparent speed>x2 <red_count> <r g b>... <blue_count> <r g b>...
                                                              (once per recipe after the keys: the livingworld_models
                                                              presentation fields, low-speed then high-speed opacity
                                                              distance, colour lists; S3CENSUS1 files have none)
  collision <recipe> <main radius length mass> <arm radius length mass>
                                                              (after its model line, for the models with skater collision
                                                              capsules: tLWCollisionCapsuleParams; S3CENSUS3 only)
<District>.s3rain:
  S3RAIN2 <road_count>
  road <id> <pin_a_neighbour> <pin_b_neighbour> <speed_limit_mps> <lanes> <lane_width> <segment_count>
  seg <p0 xyz> <p1 xyz> <t0 xyz> <t1 xyz> <length> <arc0..arc15>   (cubic Hermite segments in road order)
  passage <intersection_id> <in_road_id> <out_road_id> <max_speed_mps> <p0 xyz> <p1 xyz> <t0 xyz> <t1 xyz> <length> <arc0..arc15>
                                      (after the roads: each intersection passage curve, in road = the road on in-pin
                                      words[0] (m_iOriginPinIndex), out road = the road on out-pin words[2] (m_iDestPinIndex);
                                      max speed = the passage's m_fMaxPassageSpeed (`value`); p0 is the in road's end, p1 the
                                      out road's start; S3RAIN1 files have none)
<District>.s3navmesh (when <District>.navmesh.json exists, tools/livingworld/navmesh_data.py; little-endian binary):
  'S3NAVM01', u32 polygon_count, u32 vertex_count, u32 link_count
  polygon_count x {u32 first_vertex, u32 vertex_count | class << 8}       (class 1 walkable, 10 road bed, 15 steep)
  vertex_count x {f32 x, y, z}                                            (each polygon's vertices; edge i = v[i] -> v[(i+1) % n])
  link_count x {u32 polygon_a, u32 polygon_b, f32 portal_0 xyz, f32 portal_1 xyz}
                                      (one per neighbouring pair: the stored in-tile links with their shared edge, and the derived
                                      cross-tile links with the overlap of the two border edges)
"""
import struct
import argparse
import json
from pathlib import Path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--district', default='University')
    ap.add_argument('--root', type=Path, default=Path('private/livingworld'))
    a = ap.parse_args()
    world = json.loads((a.root / f'{a.district}.json').read_text())
    lines = ['S3CENSUS3']
    models = {}
    for layer, kind in (('livingworld_npc_census', 'npc'), ('livingworld_vehicle_census', 'vehicle')):
        for key in world['layers'][layer]['keys']:
            census = world['census'].get(f'{layer}:{key["name"]}')
            if not census:
                continue
            categories = []
            for c in census['categories']:
                recipes = [e['recipe'] for e in c['entities'] if e.get('recipe')]
                for e in c['entities']:
                    if e.get('recipe') and e.get('colours_red') is not None:
                        models.setdefault(e['recipe'], e)
                if recipes:
                    categories.append(f'category {c["probability"]} {len(recipes)} ' + ' '.join(recipes))
            lines.append(f'key {kind} {key["name"]} {census["count"]} {len(key["rects"])} {len(categories)}')
            lines += [f'rect {r[0]} {r[1]} {r[2]} {r[3]}' for r in key['rects']]
            lines += categories

    def colours(values):
        return f'{len(values)} ' + ' '.join(f'{c[0]!r} {c[1]!r} {c[2]!r}' for c in values)
    for recipe, e in models.items():
        lines.append(f'model {recipe} {e["model_category"] or 0} ' + ' '.join(repr(float(v)) for v in e['opacity_low'] + e['opacity_high'])
                     + f' {colours(e["colours_red"] or [])} {colours(e["colours_blue"] or [])}')
        if e.get('skater_collision_main') and e.get('skater_collision_arm'):
            lines.append(f'collision {recipe} ' + ' '.join(repr(float(v)) for v in e['skater_collision_main'] + e['skater_collision_arm']))
    (a.root / f'{a.district}.s3census').write_text('\n'.join(lines) + '\n')

    rain = json.loads((a.root / f'{a.district}.rain.json').read_text())
    roads = {}
    for record in rain['records']:
        for r in record['roads']:
            roads.setdefault(r['id'], r)
    out = [f'S3RAIN2 {len(roads)}']
    segments = 0
    for r in roads.values():
        segs = r['segments']
        out.append(f'road {r["id"]} {r["pin_a"]["neighbour_id"]} {r["pin_b"]["neighbour_id"]} {r["speed_limit_mps"]} {r["lanes"]} {r["lane_width"]} {len(segs)}')
        for s in segs:
            nums = s['p0'] + s['p1'] + s['t0'] + s['t1'] + [s['length']] + s['arc_table']
            out.append('seg ' + ' '.join(repr(float(v)) for v in nums))
        segments += len(segs)
    intersections = {}
    for record in rain['records']:
        for x in record['intersections']:
            intersections.setdefault(x['id'], x)
    passages = 0
    for x in intersections.values():
        for p in x['passages']:
            # RECOVERED shape (tRAINPassage, rain_data.py): words[0] indexes the in pins, words[2] the out pins.
            src, dst = x['pins_in'][p['words'][0]]['neighbour_id'], x['pins_out'][p['words'][2]]['neighbour_id']
            if src not in roads or dst not in roads:
                continue
            nums = [p['value']] + p['p0'] + p['p1'] + p['t0'] + p['t1'] + [p['length']] + p['arc_table']
            out.append(f'passage {x["id"]} {src} {dst} ' + ' '.join(repr(float(v)) for v in nums))
            passages += 1
    (a.root / f'{a.district}.s3rain').write_text('\n'.join(out) + '\n')

    nav_json = a.root / f'{a.district}.navmesh.json'
    if nav_json.exists():
        nav = json.loads(nav_json.read_text())
        base, polys, verts, links = [], [], [], []
        for t in nav['tiles']:
            base.append(len(polys))
            for p in t['polys']:
                n = len(p['v']) // 3
                polys.append((len(verts), n | p['cls'] << 8))
                verts += [p['v'][3 * i:3 * i + 3] for i in range(n)]
        for ti, t in enumerate(nav['tiles']):
            for pi, p in enumerate(t['polys']):
                n = len(p['v']) // 3
                for e, j in enumerate(p['nb']):
                    if j > pi:  # each stored (reciprocal) in-tile link once, with the shared edge as the portal
                        f = (e + 1) % n
                        links.append((base[ti] + pi, base[ti] + j, p['v'][3 * e:3 * e + 3] + p['v'][3 * f:3 * f + 3]))
        for ti, pi, _, tj, pj, _, *portal in nav['derived_cross_tile_portals']:
            links.append((base[ti] + pi, base[tj] + pj, portal))
        blob = bytearray(b'S3NAVM01' + struct.pack('<3I', len(polys), len(verts), len(links)))
        for first, packed in polys:
            blob += struct.pack('<2I', first, packed)
        for v in verts:
            blob += struct.pack('<3f', *v)
        for pa, pb, portal in links:
            blob += struct.pack('<2I6f', pa, pb, *portal)
        (a.root / f'{a.district}.s3navmesh').write_bytes(bytes(blob))
        print(f'NAVMESH {a.district}: {len(polys)} polygons, {len(verts)} vertices, {len(links)} links, {len(blob) / 1e6:.1f} MB')
    print(f'POPULATION {a.district}: census keys {sum(1 for l in lines if l.startswith("key "))}, models {len(models)}, roads {len(roads)}, '
          f'segments {segments}, passages {passages}')


if __name__ == '__main__':
    main()
