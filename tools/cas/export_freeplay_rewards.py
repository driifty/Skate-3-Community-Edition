"""Index character rewards and separately identified NPC spawn references; never infer unlock timing."""
import argparse
import hashlib
import json
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--collections', type=Path, default=Path('private/mission-data/collections.jsonl'))
    parser.add_argument('--out', type=Path, default=Path('private/menu/freeplay-character-rewards.json'))
    args = parser.parse_args()
    if 'private' not in args.out.resolve().parts:
        raise ValueError('Owned reward data must stay private')
    records = [json.loads(line) for line in args.collections.open(encoding='utf-8')]
    rewards = {r['key']: r for r in records if r['class'] == 'progression_rewards'}

    def inherited(row):
        fields, seen = {}, set()
        while row:
            if row['key'] in seen:
                raise ValueError('Cyclic reward inheritance')
            seen.add(row['key'])
            for name, field in row['fields'].items():
                fields.setdefault(name, field.get('value'))
            row = rewards.get(row['parent_key'])
        return fields

    characters = {}
    for key, row in rewards.items():
        fields = inherited(row)
        category = fields.get('Hash_3DBC2F9C0083DF86', {}).get('u32_words', [])
        if category != [1]:
            continue
        characters[key] = dict(name=row['name'], recipe=fields.get('Hash_8915E3FCB76529BA'),
                               label=fields.get('HALID'), challenge_spawn_references=[])
    # Native consumers 825543E0 / 82553DD0 pass these records to the challenge
    # character spawn manager. Their first word is a livingworld_entities class
    # reference, NOT progression_rewards. Collection keys collide across classes.
    entities = {r['key']: r for r in records if r['class'] == 'livingworld_entities'}
    for row in records:
        if row['class'] != 'challenge_global_data':
            continue
        entries = row['fields'].get('Hash_555C505A36C3353A', {}).get('value', [])
        if not isinstance(entries, list):
            continue
        for index, entry in enumerate(entries):
            words = entry.get('u64_words', []) if isinstance(entry, dict) else []
            if len(words) >= 2 and words[0] == '60D703C77CAB1631' and words[1] in characters and words[1] in entities:
                characters[words[1]]['challenge_spawn_references'].append(dict(entity=entities[words[1]]['name'], challenge=row['name'],
                    collection=row['key'], index=index, packed_record=entry))
    output = dict(status='RECOVERED reward records and NPC spawn references; spawn presence is NOT an unlock condition',
                  source_sha256=hashlib.sha256(args.collections.read_bytes()).hexdigest(),
                  category_field='3DBC2F9C0083DF86', recipe_field='8915E3FCB76529BA',
                  npc_spawn_array_field='555C505A36C3353A', characters=characters)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(output, indent=2), encoding='utf-8')
    linked = sum(bool(r['challenge_spawn_references']) for r in characters.values())
    print(f'Indexed {len(characters)} category-1 reward records; {linked} have NPC spawn references; no challenge unlock rules inferred')


if __name__ == '__main__':
    main()
