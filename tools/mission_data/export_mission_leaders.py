"""Follow-the-leader leaders for the viewer: each follow_the_leaders challenge's global spawn records (challenge_global_data,
private/mission-data/character-spawns.json from the user's db.big) -> private/missions/mission-leaders.tsv:
    challenge  index  entity  on_start_type  location
Index 0 (on_start_type 0, at the challenge locator) is the rider the player follows (doc 33 sec. 9). Nothing here is shipped.
"""
import argparse
import json
from pathlib import Path


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--spawns', type=Path, default=Path('private/mission-data/character-spawns.json'))
    ap.add_argument('--missions', type=Path, default=Path('private/mission-data/missions.json'))
    ap.add_argument('--out', type=Path, default=Path('private/missions/mission-leaders.tsv'))
    a = ap.parse_args()
    repo = Path(__file__).resolve().parents[2]
    assert a.out.resolve().is_relative_to(repo / 'private'), 'output must stay under private/'
    missions = json.loads(a.missions.read_text(encoding='utf-8'))
    rows = missions if isinstance(missions, list) else missions.get('missions', [])
    follow = {r['id'] for r in rows if r.get('template') == 'follow_the_leaders'}
    spawns = json.loads(a.spawns.read_text(encoding='utf-8'))['records']
    out = sorted((s['challenge'], s['index'], s['entity'], s.get('on_start_type', ''), s.get('location', '')) for s in spawns if s['challenge'] in follow)
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with a.out.open('w', encoding='utf-8', newline='\n') as f:
        f.write('# challenge\tindex\tentity\ton_start_type\tlocation  (challenge global spawn records, %s)\n' % a.spawns.name)
        for r in out:
            f.write('\t'.join(str(v) for v in r) + '\n')
    print('mission leaders: %d records for %d follow challenges -> %s' % (len(out), len({r[0] for r in out}), a.out))


if __name__ == '__main__':
    main()
