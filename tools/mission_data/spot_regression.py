#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Validate University Own the Spot data and original entry predicates; not scoring parity."""
import argparse,json,re,subprocess
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--lab',type=Path,required=True);a=p.parse_args()
repo=Path(__file__).resolve().parents[2];catalog=repo/'private/mission-data';out=repo/'private/missions/own-spots';out.mkdir(parents=True,exist_ok=True);bundle=repo/'private/missions/University.s3mission'
def run(*args):return subprocess.run([str(a.lab.resolve()),str(bundle),*map(str,args)],capture_output=True,text=True,encoding='utf-8',check=True).stdout
metadata={r['id']:r for r in map(json.loads,run('--mission','@spots').splitlines())}
rows=[r for r in json.loads((catalog/'missions.json').read_text(encoding='utf-8')) if r['template']=='own_the_spots' and r['id']!='ots_ind_01']
assert len(rows)==16 and set(metadata)=={r['id'] for r in rows}
evidence=[]
for r in rows:
 d=json.loads((catalog/r['detail']).read_text(encoding='utf-8'));local=d['local_data'][0]['fields'];assert metadata[r['id']]['own']==local['PointRequirement']['value'] and metadata[r['id']]['kill']==local['KilledItScore']['value']
 objectives=[v for v in d['objectives'] if v['class']=='challenge_objective'];assert len(objectives)==1
 source=objectives[0]['fields']['Hash_E13D9C326E4D98D5']['value']['source'];guid=int(re.search(r'EnteredVolume\("(\d+)"',source)[1]);volume=next(v for v in d['triggers'] if int(v['id'],16)==guid);center=volume['shape']['center'];outside=[v+10000 for v in center]
 trace=out/(r['id']+'.tsv');positions=[outside,center,center,outside,center];trace.write_text('\n'.join(' '.join(map(str,[i,*position,0,0,0,0,0,'-','-'])) for i,position in enumerate(positions))+'\n')
 result=run('--mission',r['id'],'--trace',trace);(out/(r['id']+'.jsonl')).write_text(result)
 values=[json.loads(line)['predicates'][0] for line in result.splitlines()]
 if volume.get('shape_matches_aabb') is not True:
  assert all(v['value'] is None and 'authored trigger query disabled' in v['error'] for v in values)
 else:
  assert [v['value'] for v in values]==[False,True,False,False,True] and not any(v['error'] for v in values)
 evidence.append({'id':r['id'],'title':r['title'],'own':metadata[r['id']]['own'],'kill':metadata[r['id']]['kill'],'volume':volume['name'],'checks':7,'query_blocked':volume.get('shape_matches_aabb') is not True})
(out/'summary.json').write_text(json.dumps({'spots':evidence,'boundary':'Original source entry predicates and exact authored score requirements verified; entering does not award score or career ownership. Live scoring, native stategraph execution and career save absent.'},indent=2)+'\n')
blocked=sum(r['query_blocked'] for r in evidence)
print(f'PASS: {len(evidence)} city career spots, {(len(evidence)-blocked)*5} entry-edge assertions, {blocked*5} expected geometry-block assertions, {len(evidence)*2} authored score-field checks; no completion inferred')
