"""Recover private new-profile character admission inputs from owned TU3 data.

The native unlock-reset routine seeds legacy character names. Only valid S3
marquees whose recipe names match those seeds belong to the initial roster.
No proprietary data or instruction transcription is embedded in this tool.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--image', type=Path, default=Path('private/menu/tu3-mapped.bin'))
    p.add_argument('--collections', type=Path, default=Path('private/mission-data/collections.jsonl'))
    p.add_argument('--out', type=Path, default=Path('private/menu/freeplay-roster.txt'))
    a = p.parse_args()
    if 'private' not in a.out.resolve().parts:
        raise ValueError('Owned roster inputs must stay private')
    image = a.image.read_bytes(); base = 0x82000000
    def u32(va):
        return struct.unpack_from('>I', image, va-base)[0]
    def text(va):
        return image[va-base:].split(b'\0', 1)[0].decode('ascii')
    # Validate the actual reset wrapper/seed routine, not stale partial type names.
    branch = u32(0x82503AD8)
    offset = branch & 0x03fffffc
    if offset & 0x02000000:
        offset -= 0x04000000
    if branch >> 26 != 18 or 0x82503AD8+offset != 0x825046B0:
        raise ValueError('Unexpected native unlock reset branch')
    if u32(0x825046C4) != 0x3BAB2210:
        raise ValueError('Unexpected native string-table anchor')
    name = None; category = None; seeds = []
    for va in range(0x825046B0, 0x82504FFC, 4):
        word = u32(va)
        if word >> 26 == 14:
            dst, src, imm = (word >> 21) & 31, (word >> 16) & 31, word & 65535
            imm = imm-65536 if imm & 32768 else imm
            if dst == 10 and src == 29:
                name = text(0x82242210+imm)
            if dst == 4 and src == 0:
                category = imm
        if word >> 26 == 18 and word & 1:
            off = word & 0x03fffffc
            if off & 0x02000000:
                off -= 0x04000000
            if va+off == 0x82503C30:
                if name is None or category is None:
                    if category != 1:
                        continue
                    raise ValueError(f'Incomplete native character unlock call at {va:08X}')
                seeds.append(dict(name=name, category=category, call=f'{va:08X}'))
                name = None
    initial = {s['name'] for s in seeds if s['category'] == 1}
    rows = [json.loads(line) for line in a.collections.open(encoding='utf-8')]
    records = {r['key']: r for r in rows if r['class'] == 'characters_marquee'}
    def inherited(row):
        fields = {}; seen = set()
        while row:
            if row['key'] in seen:
                raise ValueError('Cyclic marquee inheritance')
            seen.add(row['key'])
            for key, field in row['fields'].items():
                fields.setdefault(key, field.get('value'))
            row = records.get(row['parent_key'])
        return fields
    roster = []
    for row in records.values():
        if row['parent_name'] not in ('pro_skaters', 'ip'):
            continue
        fields = inherited(row)
        recipe = fields.get('recipe', '')
        if not recipe or not fields.get('Hash_95E4332C22316FF9', False):
            continue
        roster.append(dict(recipe=recipe, label=fields['Hash_174B301910A902C9'],
            group='pro' if row['parent_name']=='pro_skaters' else 'other',
            initial=recipe in initial, regular=bool(fields.get('Hash_A43E91B7F8380244', False)),
            collection=row['key']))
    a.out.parent.mkdir(parents=True, exist_ok=True)
    a.out.write_text(''.join('|'.join([r['group'], r['recipe'], r['label'], str(int(r['initial'])), str(int(r['regular'])), r['collection']])+'\n'
                            for r in sorted(roster, key=lambda r:r['recipe'])), encoding='utf-8')
    a.out.with_suffix('.json').write_text(json.dumps(dict(schema=1,
        image_sha256=hashlib.sha256(image).hexdigest(),
        reset_range=['825046B0','82504FFC'],
        reset_sha256=hashlib.sha256(image[0x5046B0:0x504FFC]).hexdigest(),
        collections_sha256=hashlib.sha256(a.collections.read_bytes()).hexdigest(),
        literal_unlocks=seeds, roster=roster,
        scope='RECOVERED new-profile seed admission; later save/reward unlock producers pending'), indent=2))
    print('Native initial character seeds:', ', '.join(sorted(initial)))
    print('Valid S3 starter recipes:', ', '.join(sorted(r['recipe'] for r in roster if r['initial'])))


if __name__ == '__main__':
    main()
