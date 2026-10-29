#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Exercise original University objective source with explicit synthetic telemetry."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--lab',type=Path,required=True)
    p.add_argument('--bundle',type=Path,default=Path('private/missions/University.s3mission'))
    p.add_argument('--catalog',type=Path,default=Path('private/mission-data'))
    p.add_argument('--out',type=Path,default=Path('private/missions/regression'))
    a=p.parse_args();repo=Path(__file__).resolve().parents[2];assert a.out.resolve().is_relative_to(repo/'private');a.out.mkdir(parents=True,exist_ok=True)
    mission=next(r for r in json.loads((a.catalog/'missions.json').read_text(encoding='utf-8')) if r['id']=='film_univ_05')
    detail=json.loads((a.catalog/mission['detail']).read_text(encoding='utf-8'))
    positions={v['name']:v['shape']['center'] for v in detail['triggers']}
    start=positions['film_univ_05_spotvolume_obj1_d'];finish=positions['film_univ_05_spotvolume_obj1_b'];grind=positions['film_univ_05_spotvolume_02']
    def frame(position,seq=0,end=0,wipe=0,current='-',recent='-',off=0,marker=0):return [*position,seq,end,off,wipe,marker,current,recent]
    cases={
      'authored_positive':([frame(start,seq=1,recent='multi_trick'),frame(finish,end=1),frame(grind,current='edge_tricks')],[(0,0,False),(1,0,True),(2,1,True)]),
      'no_sequence':([frame(start,recent='multi_trick'),frame(finish,end=1)],[(0,0,False),(1,0,False)]),
      'wipeout_resets_vars':([frame(start,seq=1,recent='multi_trick'),frame([0,0,0],wipe=1),frame(finish,end=1)],[(2,0,False)]),
      'offboard_resets_vars':([frame(start,seq=1,recent='multi_trick'),frame([0,0,0],off=1),frame(finish,end=1)],[(2,0,False)]),
      'session_marker_resets_vars':([frame(start,seq=1,recent='multi_trick'),frame([0,0,0],marker=1),frame(finish,end=1)],[(2,0,False)]),
      'no_phantom_grind':([frame(grind),frame(grind,current='edge_tricks'),frame([0,0,0]),frame(grind,current='edge_tricks')],[(0,1,False),(1,1,False),(3,1,True)]),
      'missing_telemetry':([frame(start,seq=1,end='?',recent='multi_trick')],[(0,0,None)])
    }
    evidence=[]
    for name,(frames,expected) in cases.items():
        trace=a.out/(name+'.tsv');trace.write_text('# tick x y z in_sequence completed offboard wipeout session_marker groups groups_this_frame\n'+'\n'.join(' '.join(map(str,[i,*row])) for i,row in enumerate(frames))+'\n',encoding='utf-8')
        result=subprocess.run([str(a.lab.resolve()),str(a.bundle.resolve()),'--mission',mission['id'],'--trace',str(trace.resolve())],capture_output=True,text=True,encoding='utf-8',check=True)
        (a.out/(name+'.jsonl')).write_text(result.stdout,encoding='utf-8');results=[json.loads(line) for line in result.stdout.splitlines()]
        for tick,index,value in expected:
            assert results[tick]['predicates'][index]['value']==value,(name,tick,index,results[tick])
            if value is None:assert results[tick]['predicates'][index]['error']
            else:assert not results[tick]['predicates'][index]['error']
        evidence.append({'case':name,'checks':len(expected),'pass':True,'trace':trace.name})
    corrupt=a.out/'truncated.s3mission';corrupt.write_bytes(a.bundle.read_bytes()[:-1])
    result=subprocess.run([str(a.lab.resolve()),str(corrupt.resolve())],capture_output=True,text=True)
    assert result.returncode!=0 and 'Truncated' in result.stderr
    report={'mission':mission['id'],'detail_sha256':hashlib.sha256((a.catalog/mission['detail']).read_bytes()).hexdigest(),'cases':evidence,'truncated_bundle_rejected':True,'evidence':'Original Lua source executed on host Lua5.1.5 using synthetic semantic telemetry and authored trigger centers. This validates predicates/vars/query wiring, not live native event publication, overlap or mission scheduling.'}
    (a.out/'summary.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(f"PASS: {len(evidence)} original-source scenarios, {sum(r['checks'] for r in evidence)} checks; truncated bundle rejected")


if __name__=='__main__':main()
