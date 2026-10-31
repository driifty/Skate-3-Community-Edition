#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Decode actual Observatory challenge reward blocks from owned relocated VLTs."""
import argparse
import hashlib
import importlib
import json
from pathlib import Path
import struct
import sys
sys.dont_write_bytecode=True


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--catalog',type=Path,default=Path('private/mission-data'))
    parser.add_argument('--reference',type=Path,required=True)
    parser.add_argument('--out',type=Path,default=Path('private/mission-data/challenge-rewards.json'))
    args=parser.parse_args()
    if 'private' not in args.out.resolve().parts:
        raise ValueError('Owned reward data must remain private')
    sys.path.insert(0,str(args.reference.resolve()))
    vlt=importlib.import_module('tools.asset_pipeline.vlt')
    rows=[json.loads(line) for line in (args.catalog/'collections.jsonl').open(encoding='utf-8')]
    rewards={r['key']:r for r in rows if r['class']=='progression_rewards'}
    globals_={r['key']:r for r in rows if r['class']=='challenge_global_data'}
    heaps,output={},[]

    def inherit(row,table):
        fields,seen={},set()
        while row:
            if row['key'] in seen:raise ValueError('Cyclic reward inheritance')
            seen.add(row['key'])
            for key,field in row['fields'].items():fields.setdefault(key,(row,field))
            row=table.get(row['parent_key'])
        return fields

    for row in globals_.values():
        for key,(owner,field) in inherit(row,globals_).items():
            if field['type']!='Observatory::tObservatoryProgressionReward':continue
            raw=bytes.fromhex(field['raw'])
            if len(raw)!=16:raise ValueError('Unexpected native reward block size')
            scalar0,scalar1,pointer,count=struct.unpack('>4I',raw)
            if owner['vault'] not in heaps:
                _,heaps[owner['vault']],_=vlt.vault(args.catalog/'raw/db'/owner['vault'])
            heap=heaps[owner['vault']]
            if count>4096 or pointer+count*24>len(heap):raise ValueError('Reward list exceeds relocated heap')
            references=[]
            for i in range(count):
                class_id,target,extra=struct.unpack_from('>QQQ',heap,pointer+i*24)
                if class_id==0 and target==0:
                    references.append(dict(index=i,null=True,extra=f'{extra:016X}'))
                    continue
                if class_id!=0x9A821DB88551C7C1:raise ValueError(f'Reward reference has wrong class: {row["name"]} {key} {owner["vault"]} pointer={pointer:X} index={i} class={class_id:016X}')
                reward=rewards.get(f'{target:016X}')
                if reward is None:
                    references.append(dict(index=i,key=f'{target:016X}',unresolved=True,extra=f'{extra:016X}'))
                    continue
                f={k:v.get('value') for k,(_,v) in inherit(reward,rewards).items()}
                category=f.get('Hash_3DBC2F9C0083DF86',{}).get('u32_words',[])
                references.append(dict(key=reward['key'],name=reward['name'],category=category[0] if len(category)==1 else None,
                    unlock_name=f.get('Hash_8915E3FCB76529BA'),label=f.get('HALID'),extra=f'{extra:016X}'))
            output.append(dict(challenge=row['name'],collection=row['key'],field=key,source_vault=owner['vault'],
                inherited_from=owner['name'],scalar0=scalar0,scalar1=scalar1,rewards=references,raw=field['raw']))
    report=dict(status='RECOVERED reward blocks/references; stage naming and runtime delivery admission pending',
                source_sha256=hashlib.sha256((args.catalog/'collections.jsonl').read_bytes()).hexdigest(),
                native_delivery='827CDDD8',native_accessors=['825A3018','825A2FC0'],records=output)
    args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps(report,indent=2),encoding='utf-8')
    character=[(r['challenge'],r['field'],x['unlock_name']) for r in output for x in r['rewards'] if x.get('category')==1]
    # Live delivery 827CDDD8 applies this block only when prior status is2
    # (absent from both completion lists). Character references all use this block.
    gates=sorted({(mission,name) for mission,field,name in character if field=='Hash_047ED7FFBB024AB8'})
    (args.out.parent/'character-unlocks.tsv').write_text(''.join(f'{mission}|{name}\n' for mission,name in gates),encoding='utf-8')
    print(f'Decoded reward blocks={len(output)}, character reward references={len(character)}')
    for record in character[:12]:print(*record)


if __name__=='__main__':main()
