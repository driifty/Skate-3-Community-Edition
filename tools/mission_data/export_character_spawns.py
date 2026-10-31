#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Recover native challenge NPC spawn records and original locator transforms.

Original records and spatial data remain private. No unlock rules or NPC behavior
are inferred from presence in a challenge's spawn list.
"""
import argparse
import hashlib
import importlib
import json
from pathlib import Path
import struct
import sys
sys.dont_write_bytecode = True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--catalog', type=Path, default=Path('private/mission-data'))
    parser.add_argument('--reference', type=Path, required=True)
    parser.add_argument('--out', type=Path, default=Path('private/mission-data/character-spawns.json'))
    args = parser.parse_args()
    if 'private' not in args.out.resolve().parts:
        raise ValueError('Owned spawn evidence must remain private')
    sys.path.insert(0, str(args.reference.resolve()))
    vlt = importlib.import_module('tools.asset_pipeline.vlt')
    rows = [json.loads(line) for line in (args.catalog/'collections.jsonl').open(encoding='utf-8')]
    entities = {r['key']: r for r in rows if r['class']=='livingworld_entities'}
    challenges = {r['key']: r for r in rows if r['class']=='challenge_global_data'}
    missions = {r['id']: r for r in json.loads((args.catalog/'missions.json').read_text(encoding='utf-8'))}
    locators = json.loads((args.catalog/'locators.json').read_text(encoding='utf-8'))
    heaps, output, unresolved = {}, [], []

    def fields(row, table):
        result, seen = {}, set()
        while row:
            if row['key'] in seen:
                raise ValueError('Cyclic collection inheritance')
            seen.add(row['key'])
            for name, field in row['fields'].items():
                result.setdefault(name, field)
            row = table.get(row['parent_key'])
        return result

    for row in challenges.values():
        field = fields(row, challenges).get('Hash_555C505A36C3353A')
        if not field:
            continue
        if field['type'] != 'Sk8::Challenge::tGlobalSpawnCharacterInfo':
            raise ValueError('Unexpected native NPC spawn structure')
        entries = field.get('value', [])
        if not isinstance(entries, list):
            raise ValueError('Expected an NPC spawn array')
        if row['vault'] not in heaps:
            _, heaps[row['vault']], _ = vlt.vault(args.catalog/'raw/db'/row['vault'])
        heap = heaps[row['vault']]

        def text(pointer):
            if pointer==0:
                return ''
            if pointer>=len(heap):
                raise ValueError('NPC locator pointer exceeds relocated heap')
            end = heap.find(b'\0', pointer)
            if end<0:
                raise ValueError('Unterminated NPC locator')
            return bytes(heap[pointer:end]).decode('utf-8')

        for index, entry in enumerate(entries):
            raw = bytes.fromhex(entry['raw_hex'])
            if len(raw)!=40:
                raise ValueError('Expected 40-byte native global character spawn record')
            class_key, entity_key = struct.unpack_from('>QQ', raw)
            if class_key!=0x60D703C77CAB1631:
                raise ValueError('Spawn record does not reference livingworld_entities')
            entity = entities.get(f'{entity_key:016X}')
            location, on_start, alternate = struct.unpack_from('>III', raw, 24)
            name, alternate_name = text(location), text(alternate)
            district = missions.get(row['name'], {}).get('world_stream', '')
            candidates = [r for r in locators if r['locator']==name and (not district or r['district']==district)]
            item = dict(challenge=row['name'], collection=row['key'], vault=row['vault'], index=index,
                        entity_key=f'{entity_key:016X}', entity=entity['name'] if entity else None,
                        entity_fields={k:v.get('value') for k,v in fields(entity, entities).items()} if entity else {},
                        location=name, on_start_type=on_start, alternate_location=alternate_name,
                        district=district, locator_candidates=candidates, raw_record=entry['raw_hex'])
            output.append(item)
            if not entity or len(candidates)!=1:
                unresolved.append(dict(challenge=row['name'], index=index, entity_found=bool(entity), locator_count=len(candidates)))
    report = dict(status='RECOVERED native character spawn data; not reward/unlock conditions',
                  source_sha256=hashlib.sha256((args.catalog/'collections.jsonl').read_bytes()).hexdigest(),
                  native_consumers=['825543E0','82553DD0'], field='555C505A36C3353A',
                  records=output, unresolved=unresolved)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=2), encoding='utf-8')
    print(f'NPC spawn records={len(output)}, unresolved entity/unique locator={len(unresolved)}')
    for item in output:
        if item['challenge']=='ftl_univ_02':
            print(f"PCU Tour: {item['entity']} at {item['location']}, locator matches={len(item['locator_candidates'])}")


if __name__=='__main__':
    main()
