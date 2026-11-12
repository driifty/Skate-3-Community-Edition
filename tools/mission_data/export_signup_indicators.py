"""Challenge sign-up indicators (the emblem floating over a mission entrance) for the viewer.

Each challenge's global data `SignUpIndicator` names a ribbon_indicator (signup, follow, pro, spotfilm, hallofmeat, ...). The ribbon_indicator
(class 3297556BECB605E2) gives, through its inheritance chain: the ribbon_spline (field 8D090C8B5931547A; the spline's field
1AFE1B981FB92727 = the indicator spline GUID in visual_indicators_sk82.rx2), the Offset, field E69545 (INFERRED: billboard) and the
visualindicators style (field 66FC5F54E2D8B317; PointNegGraphData4 51573D0DA2F211E1 words 4..7 = the fade / visible distances).
Inputs: private/mission-data/missions/*.json (global data) and collections.jsonl (skatercollections), from the user's db.big.
Writes private/missions/signup-indicators.tsv:
    challenge  indicator  spline  spline_guid  offset_x offset_y offset_z  billboard  style  g0 g1 g2 g3  district  locator  m00..m33
    indicator_key  style_key
Nothing here is shipped.
"""
import argparse
import glob
import json
import os
from pathlib import Path

IND_SPLINE, IND_BILLBOARD, IND_STYLE, SPLINE_GUID, STYLE_GRAPH = ('Hash_8D090C8B5931547A', 'Hash_6C09761AE6E69545',
                                                                 'Hash_66FC5F54E2D8B317', 'Hash_1AFE1B981FB92727', 'Hash_51573D0DA2F211E1')


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--root', type=Path, default=Path('private/mission-data'))
    ap.add_argument('--out', type=Path, default=Path('private/missions/signup-indicators.tsv'))
    a = ap.parse_args()
    repo = Path(__file__).resolve().parents[2]
    assert a.out.resolve().is_relative_to(repo / 'private'), 'output must stay under private/'
    by_key = {}
    for line in (a.root / 'collections.jsonl').read_text(encoding='utf-8').splitlines():
        r = json.loads(line)
        by_key.setdefault(r['key'], []).append(r)

    def find(key, has):
        for r in by_key.get(key, []):
            if any(k.endswith(has[-6:]) for k in r['fields']):
                return r
        return None

    def resolve(key, field, family):  # own value, else the parent chain's (records of the same family)
        seen = 0
        while key and seen < 16:
            r = find(key, family)
            if not r:
                return None
            for k, v in r['fields'].items():
                if k == field or (field.startswith('Hash_') and k.endswith(field[-6:])) or k == field.replace('Hash_', ''):
                    return v.get('value') if isinstance(v, dict) else v
            key = r.get('parent_key')
            seen += 1
        return None

    rows, problems = [], []
    for f in sorted(glob.glob(str(a.root / 'missions' / '*.json'))):
        d = json.loads(Path(f).read_text(encoding='utf-8'))
        m = d.get('mission') or {}
        mid = m.get('id') or os.path.basename(f).rsplit('-', 1)[0]
        g = (d.get('global_data') or {}).get('fields', {})
        ref = (g.get('SignUpIndicator') or {}).get('value')
        if not isinstance(ref, dict) or not ref.get('key'):
            continue
        spline_ref = resolve(ref['key'], IND_SPLINE, IND_SPLINE)
        offset = resolve(ref['key'], 'Offset', IND_SPLINE) or [0.0, 0.0, 0.0]
        billboard = resolve(ref['key'], IND_BILLBOARD, IND_SPLINE)
        style_ref = resolve(ref['key'], IND_STYLE, IND_SPLINE)
        guid = None
        if isinstance(spline_ref, dict):
            guid = resolve(spline_ref.get('key'), SPLINE_GUID, SPLINE_GUID)
        graph = [0.0, 0.0, 0.0, 0.0]
        if isinstance(style_ref, dict):
            raw = resolve(style_ref.get('key'), STYLE_GRAPH, STYLE_GRAPH)
            hexs = raw.get('raw_hex') if isinstance(raw, dict) else None
            if hexs and len(hexs) >= 64:
                import struct
                b = bytes.fromhex(hexs)
                graph = [struct.unpack_from('>f', b, 4 * (4 + i))[0] for i in range(4)]
        loc = (m.get('location_matches') or [{}])
        loc = loc[0] if loc else {}
        matrix = loc.get('matrix')
        if guid is None or not matrix:
            problems.append('%s: %s (guid %s, locator %s)' % (mid, ref.get('name'), guid, bool(matrix)))
            continue
        rows.append([mid, ref.get('name', '-'), spline_ref.get('name', '-') if isinstance(spline_ref, dict) else '-', '%016X' % int(guid)]
                    + ['%.4f' % v for v in offset] + ['1' if billboard else '0', style_ref.get('name', '-') if isinstance(style_ref, dict) else '-']
                    + ['%.4f' % v for v in graph] + [m.get('world_stream') or '-', loc.get('locator') or '-']
                    + ['%.6f' % v for row in matrix for v in row] + [ref['key'], style_ref.get('key', '-') if isinstance(style_ref, dict) else '-'])
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with a.out.open('w', encoding='utf-8', newline='\n') as out:
        out.write('# challenge\tindicator\tspline\tspline_guid\toffset_x\toffset_y\toffset_z\tbillboard\tstyle\tg0\tg1\tg2\tg3\tdistrict\tlocator\tm00..m33\n')
        for r in rows:
            out.write('\t'.join(r) + '\n')
    print('sign-up indicators: %d rows -> %s; %d skipped' % (len(rows), a.out, len(problems)))
    for p in problems[:20]:
        print('  skipped', p)


if __name__ == '__main__':
    main()
