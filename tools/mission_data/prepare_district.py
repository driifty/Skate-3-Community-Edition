#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Pack a district's original mission predicates/volumes for the C++ mission lab."""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import struct


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--catalog',type=Path,default=Path('private/mission-data'))
    p.add_argument('--district',default='DIST_University')
    p.add_argument('--out',type=Path,default=Path('private/missions/University.s3mission'))
    a=p.parse_args();repo=Path(__file__).resolve().parents[2]
    assert a.out.resolve().is_relative_to(repo/'private')
    def read(path):return json.loads(path.read_text(encoding='utf-8'))
    selected=[r for r in read(a.catalog/'missions.json') if r['world_stream']==a.district]
    out=bytearray(b'S3MIS003');provenance=[];stats=collections.Counter();warnings=[]
    def u32(n):out.extend(struct.pack('<I',n))
    def text(s):
        b=(s or '').encode('utf-8');u32(len(b));out.extend(b)
    def floats(values):out.extend(struct.pack('<'+'f'*len(values),*values))
    text(a.district);u32(len(selected))
    for row in selected:
        path=a.catalog/row['detail'];raw=path.read_bytes();d=json.loads(raw)
        provenance.append({'id':row['id'],'detail':row['detail'],'sha256':hashlib.sha256(raw).hexdigest()})
        for field in ['id','title','description','template','world_stream']:text(row[field])
        signup=(d.get('global_data') or {}).get('fields',{}).get('Hash_8022BA64CB8E431D',{}).get('value')
        # 82D54110..44 fetches this field and passes f1 to GenerateLocationActivityBBox.
        # 82BD2884..94 uses40 only when supplied extent is not positive.
        if not isinstance(signup,(int,float)):raise ValueError('Missing authored signup extent: '+row['id'])
        floats([signup if signup>0 else 40.0])
        spot=row['template']=='own_the_spots';u32(spot)
        if spot:
            local=d['local_data'][0]['fields'];own=local['PointRequirement']['value'];kill=local['KilledItScore']['value']
            if not all(isinstance(v,(int,float)) and v>=0 for v in (own,kill)):raise ValueError('Invalid authored spot requirements')
            floats([own,kill]);stats['offline_spots']+=1

        locations=[v for v in row['location_matches'] if v['district']==a.district]
        u32(len(locations)==1)
        if len(locations)==1:floats([v for column in locations[0]['matrix'] for v in column]);stats['start_locators']+=1
        elif locations:warnings.append({'id':row['id'],'issue':'Ambiguous start locator; no position selected.'})
        volumes=d['triggers'];u32(len(volumes));stats['triggers']+=len(volumes)
        for volume in volumes:
            out.extend(struct.pack('<Q',int(volume['id'],16)));text(volume['name'])
            shape=volume.get('shape',{});supported=shape.get('kind')=='box' and volume.get('shape_matches_aabb') is True and shape.get('fatness',0)==0
            u32(supported)
            reason='' if supported else 'Shape missing, rounded/unsupported, or authored-AABB consistency warning; query disabled.'
            text(reason)
            if supported:
                floats(shape['center']+[v for axis in shape['axes'] for v in axis]+shape['half_extents']);stats['point_query_boxes']+=1
            else:
                stats['unsupported_volumes']+=1
                warnings.append({'id':row['id'],'volume_id':volume['id'],'volume':volume['name'],'issue':reason})
        objectives=[v for v in d['objectives'] if v['class']=='challenge_objective'];u32(len(objectives));stats['objectives']+=len(objectives)
        bykey={v['id'].split('/')[-1]:i for i,v in enumerate(objectives)}
        for objective in objectives:
            text(objective['id']);text(objective['name'])
            field=objective['fields'].get('Hash_E13D9C326E4D98D5',{})
            value=field.get('value',{});source=value.get('source','') if isinstance(value,dict) else ''
            label=value.get('localized_strings_at_offsets',{}).get('12','') if isinstance(value,dict) else ''
            if source:
                paths=[a.catalog/name for name in field.get('logic',[]) if name.startswith('logic/source/')]
                assert paths and any(path.read_bytes()==source.encode('utf-8') for path in paths),(row['id'],objective['id'],'source bytes differ')
                stats['verified_source_payloads']+=1
            text(label);text(source);text(field.get('source',''))
            stats['original_source_predicates']+=bool(source)
        # Retain initial Owned group membership without claiming native group scheduling.
        fields=(d.get('global_data') or {}).get('fields',{})
        owned=fields.get('ObjectivesOwned',{}).get('value',[])
        groups={v['id'].split('/')[-1]:v for v in d['objectives'] if v['class']=='challenge_objectives_group'}
        indices=[]
        for ref in owned:
            group=groups.get(ref['key'])
            if not group:
                warnings.append({'id':row['id'],'issue':'Owned group unresolved','key':ref['key']});continue
            for ref2 in group['fields'].get('Objectives',{}).get('value',[]):
                if ref2['key'] in bykey:indices.append(bykey[ref2['key']])
                else:warnings.append({'id':row['id'],'issue':'Owned objective unresolved','key':ref2['key']})
        u32(len(indices))
        for i in indices:u32(i)
    a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_bytes(out)
    report={'format':'S3MIS003','district':a.district,'missions':len(selected),'counts':dict(stats),'warnings':warnings,'sha256':hashlib.sha256(out).hexdigest(),'source_details':provenance,'scope':'Original completion-source predicates and authored point-query boxes. No stategraph/progression admission, save writes or replacement mission logic. Text slot12 is retained as a display hint, not a verified native field role.'}
    a.out.with_suffix('.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='source_details'},indent=2))


if __name__=='__main__':main()
