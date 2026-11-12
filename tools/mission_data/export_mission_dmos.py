"""Mission DMOs for the viewer: the placed retail props of each mission group (tDMOData in the user's
data/content/missions.big, already decoded into private/mission-data/mission-dmo-audit.json by the mission-data export).

Writes private/missions/mission-dmos.tsv, one row per placed instance:
    group  instance  model_id  x y z  r00 r01 r02 r10 r11 r12 r20 r21 r22
(rows = the instance's local axes x, y, z in world space, as decoded; model_id = the retail model / arena id).
The viewer spawns a group's rows while the challenge of the same id is active (research/MISSION_DMOS.md).
Nothing here is shipped: the input and output stay under private/.
"""
import argparse
import json
from pathlib import Path


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--audit', type=Path, default=Path('private/mission-data/mission-dmo-audit.json'))
    ap.add_argument('--out', type=Path, default=Path('private/missions/mission-dmos.tsv'))
    a = ap.parse_args()
    repo = Path(__file__).resolve().parents[2]
    assert a.out.resolve().is_relative_to(repo / 'private'), 'output must stay under private/'
    audit = json.loads(a.audit.read_text(encoding='utf-8'))
    rows = []
    for inst in audit['instances']:
        name = inst.get('name_parts', {}).get('instance') or inst.get('name', '').split(':')[0]
        axes = inst['axes']
        rows.append([inst['mission_group'], name, inst['model_id'].lower().replace('0x', '')]
                    + ['%.5f' % v for v in inst['position']]
                    + ['%.6f' % v for row in axes for v in row])
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with a.out.open('w', encoding='utf-8', newline='\n') as f:
        f.write('# group\tinstance\tmodel_id\tx\ty\tz\tr00\tr01\tr02\tr10\tr11\tr12\tr20\tr21\tr22  (from %s, %s)\n'
                % (audit.get('source_archive', '?'), audit.get('source_sha256', '?')[:16]))
        for r in rows:
            f.write('\t'.join(r) + '\n')
    groups = sorted({r[0] for r in rows})
    print('mission DMOs: %d instances in %d groups -> %s' % (len(rows), len(groups), a.out))


if __name__ == '__main__':
    main()
