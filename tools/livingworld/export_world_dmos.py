"""World DMOs for the viewer: every open-world district's placed retail props (benches, bins, newspaper boxes, vending
machines, ...) = the `tDMOData` records (0x00EB001D) of the district's cSim cells in the user's
data/content/worldDIST_<District>.big (decoded with tools/livingworld/waypoint_data.py; research/WORLD_DMOS.md).

Writes private/livingworld/world-dmos.tsv, one row per placed instance, the same 15 leading columns as
private/missions/mission-dmos.tsv (tools/mission_data/export_mission_dmos.py) plus the entry's two ids:
    district  instance  model_id  x y z  r00 r01 r02 r10 r11 r12 r20 r21 r22  guid  id_a  cell
(rows = the instance's local axes x, y, z in world space; model_id = the retail model / arena id; guid = tDMOData +0x68,
id_a = +0x60 = the streamed locator id: GetStreamedLocator 82C50888 compares +0x60, research/WORLD_DMOS.md sec. 4).
The viewer spawns a district's rows when that district's map loads. Nothing here is shipped: the output stays under private/.
Needs the old recomp project's python tools (--setup-source), like every arena_streams.py caller.
"""
import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

from arena_streams import cell_xz, iter_records, load_sim_assets  # noqa: E402
from waypoint_data import TYPE_DMO, dmo_base_name, parse_dmo_record  # noqa: E402


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--setup-source', required=True, type=Path, help='old recomp project root (BigArchive / stream reader)')
    ap.add_argument('--game-root', required=True, type=Path, help="game 'data' directory (contains content/)")
    ap.add_argument('--district', action='append', help='district name (worldDIST_<name>.big); default: every worldDIST_*.big')
    ap.add_argument('--out', type=Path, default=Path('private/livingworld/world-dmos.tsv'))
    a = ap.parse_args()
    repo = HERE.parents[1]
    assert a.out.resolve().is_relative_to(repo / 'private'), 'output must stay under private/'
    content = a.game_root / 'content'
    districts = a.district or sorted(p.stem[len('worldDIST_'):] for p in content.glob('worldDIST_*.big'))
    rows, summary = [], []
    for district in districts:
        big = content / ('worldDIST_%s.big' % district)
        try:
            assets = load_sim_assets(a.setup_source, big)
        except StopIteration:
            summary.append((district, 0, 0, 'no Sim stream'))
            continue
        n, kinds, seen = 0, {}, set()
        for _aid, cell, rec in iter_records(assets, TYPE_DMO):
            parsed = parse_dmo_record(rec, cell_xz(cell))
            for w in parsed['warnings']:
                print('  %s %s: %s' % (district, cell, w))
            for e in parsed['entries']:
                if e['guid'] in seen:  # one instance per guid (first copy wins, like load_sim_assets)
                    continue
                seen.add(e['guid'])
                inst = (e['name_parts'] or {}).get('instance') or e['name'] or '?'
                rows.append([district, inst, e['model_id'].lower().replace('0x', '')]
                            + ['%.5f' % v for v in e['position']]
                            + ['%.6f' % v for r in e['axes'] for v in r]
                            + [e['guid'].lower().replace('0x', ''), e['id_a'].lower().replace('0x', ''), cell])
                kinds[dmo_base_name(inst)] = kinds.get(dmo_base_name(inst), 0) + 1
                n += 1
        summary.append((district, n, len(kinds), ''))
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with a.out.open('w', encoding='utf-8', newline='\n') as f:
        f.write('# district\tinstance\tmodel_id\tx\ty\tz\tr00\tr01\tr02\tr10\tr11\tr12\tr20\tr21\tr22\tguid\tid_a\tcell'
                '  (tDMOData of content/worldDIST_<district>.big; tools/livingworld/export_world_dmos.py)\n')
        for r in rows:
            f.write('\t'.join(r) + '\n')
    for district, n, k, note in summary:
        print('  %-22s %4d instances, %3d kinds %s' % (district, n, k, note))
    print('world DMOs: %d instances in %d districts -> %s' % (len(rows), sum(1 for s in summary if s[1]), a.out))


if __name__ == '__main__':
    main()
