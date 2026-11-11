"""Challenge sign-up characters for the viewer: the retail Sk8::Challenge::tGlobalSpawnCharacterInfo records (the pros / hosts who
stand at a challenge's locator; private/mission-data/character-spawns.json from the user's db.big) joined to their living-world
animation set and model category (private/mission-data/collections.jsonl, skatercollections).

Writes private/missions/signup-characters.tsv, one row per record that has a locator matrix:
    challenge  index  entity  on_start_type  anim_set  model_category  district  locator  m00..m33 (16, row-major, translation in row 3)  model (livingworld_models name)
on_start_type: 0 Remove, 1 Keep, 2 AlternateLocation (cChallengeCharacterManager, research/CHALLENGE_SIGNUP_CHARACTERS.md).
Nothing here is shipped.
"""
import argparse
import json
from pathlib import Path

CATEGORY_FIELD = 'Hash_F6897CC7B637850C'  # Sk8::LivingWorld::eLivingWorldModelCategory (livingworld_models)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--spawns', type=Path, default=Path('private/mission-data/character-spawns.json'))
    ap.add_argument('--collections', type=Path, default=Path('private/mission-data/collections.jsonl'))
    ap.add_argument('--out', type=Path, default=Path('private/missions/signup-characters.tsv'))
    a = ap.parse_args()
    repo = Path(__file__).resolve().parents[2]
    assert a.out.resolve().is_relative_to(repo / 'private'), 'output must stay under private/'
    by_key = {}
    for line in a.collections.read_text(encoding='utf-8').splitlines():
        r = json.loads(line)
        by_key.setdefault(r['key'], []).append(r)

    def category_of(key, depth=0):  # own value, else the parent chain's (INFERRED: keys are shared across classes)
        for r in by_key.get(key, []):
            f = r['fields'].get(CATEGORY_FIELD)
            if isinstance(f, dict) and isinstance(f.get('value'), dict):
                return f['value'].get('u32_words', [0])[0]
        for r in by_key.get(key, []):
            parent = r.get('parent_key')
            if parent and parent != '0000000000000000' and depth < 10:
                c = category_of(parent, depth + 1)
                if c is not None:
                    return c
        return None
    rows, skipped = [], []
    for r in json.loads(a.spawns.read_text(encoding='utf-8'))['records']:
        if not r.get('locator_candidates'):
            skipped.append('%s/%d %s (no unique locator)' % (r['challenge'], r['index'], r['entity']))
            continue
        m = r['locator_candidates'][0]['matrix']
        fields = r['entity_fields']
        anim = fields.get('AnimationInfo', {}).get('name', '') if isinstance(fields.get('AnimationInfo'), dict) else ''
        model_key = fields.get('Model', {}).get('key', '') if isinstance(fields.get('Model'), dict) else ''
        rows.append([r['challenge'], str(r['index']), r['entity'], str(r.get('on_start_type', '')), anim or '-', str(category_of(model_key) or 0),
                     r.get('district') or '-', r.get('location') or '-'] + ['%.6f' % v for row in m for v in row]
                    + [(fields.get('Model', {}).get('name') if isinstance(fields.get('Model'), dict) else '') or '-'])
    a.out.parent.mkdir(parents=True, exist_ok=True)
    with a.out.open('w', encoding='utf-8', newline='\n') as f:
        f.write('# challenge\tindex\tentity\ton_start_type\tanim_set\tmodel_category\tdistrict\tlocator\tm00..m33  (%s)\n' % a.spawns.name)
        for r in rows:
            f.write('\t'.join(r) + '\n')
    # The running challenge's local-data Bool 16E7E79B28332502: IsAllowedToSpawnWithCurrentChallengeState 82556A68 lets the OTHER
    # challenges' characters stand only while it is false (RECOVERED: false for the 18 Own the Spot records, true for 475).
    import glob as _glob
    keep = []
    for f in sorted(_glob.glob(str(a.spawns.parent / 'missions' / '*.json'))):
        d = json.loads(Path(f).read_text(encoding='utf-8'))
        for ld in d.get('local_data') or []:
            v = (ld.get('fields') or {}).get('Hash_16E7E79B28332502')
            if isinstance(v, dict) and v.get('value') is False:
                keep.append((d.get('mission') or {}).get('id') or Path(f).stem.rsplit('-', 1)[0])
    keep_out = a.out.with_name('signup-characters-keep-others.txt')
    header = '# challenges during which the other challenges\' sign-up characters stay (local data 16E7E79B28332502 = false)'
    keep_out.write_text('\n'.join([header] + sorted(set(keep))) + '\n', encoding='utf-8')
    print('sign-up characters: %d rows -> %s; %d records skipped (no locator); %d keep-others challenges -> %s' % (len(rows), a.out, len(skipped), len(set(keep)), keep_out))
    for s in skipped:
        print('  skipped', s)


if __name__ == '__main__':
    main()
