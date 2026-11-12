#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Index original mission type/filter and progression evidence without inventing career state."""
import argparse,collections,hashlib,json
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--catalog',type=Path,default=Path('private/mission-data'));p.add_argument('--out',type=Path,default=Path('private/missions/research'));a=p.parse_args();repo=Path(__file__).resolve().parents[2];out=a.out.resolve();assert out.is_relative_to(repo/'private');out.mkdir(parents=True,exist_ok=True)
def read(name):return json.loads((a.catalog/name).read_text(encoding='utf-8'))
def write(name,value):(out/name).write_text(json.dumps(value,indent=2,ensure_ascii=False)+'\n',encoding='utf-8')
missions=read('missions.json');progression=read('progression.json');filters=[r for r in read('map-listings.json') if r['class']=='map_filter'];groups={r['name']:r for r in progression if r['class']=='progression_group'}
def refs(value,cls):
 if isinstance(value,list):return [v for x in value for v in refs(x,cls)]
 if isinstance(value,dict):
  if value.get('class')==cls and value.get('name'):return [value['name']]
  return [v for x in value.values() for v in refs(x,cls)]
 return []
def members(name,seen=()):
 if name in seen or name not in groups:return []
 fields=groups[name]['fields'];direct=refs(fields,'challenges')
 for child in refs(fields,'progression_group'):direct+=members(child,(*seen,name))
 return sorted(set(direct))
mission_info={};type_index=collections.defaultdict(list)
for row in missions:
 d=json.loads((a.catalog/row['detail']).read_text(encoding='utf-8'));fields=d['global_data']['fields'] if d.get('global_data') else {};type_value=fields.get('ChallengeType',{}).get('value',{}).get('u32_words',[None])[0]
 info={'id':row['id'],'title':row['title'],'district':row['world_stream'],'family':row['template'],'type_value':type_value,'tags':fields.get('MapCategoryTags',{}).get('value',[]),'stategraphs':row['stategraphs'],'groups':[name for name in groups if row['id'] in members(name)],'activations':[],'availability':'Not evaluated: requires runtime action/counter/profile state.'}
 mission_info[row['id']]=info;type_index[str(type_value)].append(row['id'])
# Symbolic literal-call index, not a decompiler or execution of branch conditions.
import sys
sys.dont_write_bytecode = True
from lua_literals import calls

handlers=[]
for record in progression:
 if record['class']!='progression_handler':continue
 for field in record['fields'].values():
  for file in field.get('logic',[]):
   parsed=a.catalog/Path(file).with_suffix('.json')
   if not parsed.exists():continue
   item={'id':record['id'],'name':record['name'],'logic':file,'sha256':hashlib.sha256((a.catalog/file).read_bytes()).hexdigest(),'calls':calls(json.loads(parsed.read_text())['prototype'])};handlers.append(item)
   for call in item['calls']:
    if call['call'] not in ('ChallengeStatus.ActivateChallenge','ChallengeStatus.ActivateChallengeGroup','ChallengeStatus.DeactivateChallenge') or not call['args'] or not isinstance(call['args'][0],str):continue
    name=call['args'][0];targets=members(name) if call['call'].endswith('Group') else [name]
    for target in targets:
     if target in mission_info:mission_info[target]['activations'].append({'handler':item['name'],'logic':file,**call})
action_callers=collections.defaultdict(list)
for handler in handlers:
 for call in handler['calls']:
  if call['call']=='Actions.ActivateAction' and call['args'] and isinstance(call['args'][0],str):
   action_callers[call['args'][0]].append({'handler':handler['name'],'logic':handler['logic'],'pc':call['pc'],'prototype':call.get('prototype'),'has_control_flow':call['has_control_flow']})
actions=[];bykey=collections.defaultdict(list)
for row in progression:
 if row['class']=='progression_group':bykey[row['id'].split('/')[-1]].append({'class':row['class'],'name':row['name']})
for row in missions:bykey[row['key']].append({'class':'challenges','name':row['id']})
for row in progression:
 if row['class']!='progression_action':continue
 fields=row['fields'];graph=fields.get('StateGraph',{}).get('value',{}).get('name');triggers=[]
 for trigger in fields.get('Hash_40417FF1EFEFD7DB',{}).get('value',[]):
  raw=bytes.fromhex(trigger['raw_hex']);key=raw[8:16].hex().upper();triggers.append({'raw':trigger['raw_hex'],'kind':int.from_bytes(raw[:4],'big'),'target_key':key,'target_candidates':bykey.get(key,[]),'argument_words':[int.from_bytes(raw[i:i+4],'big') for i in range(16,len(raw),4)],'semantics':'Raw typed Observatory trigger; comparison/state enum meanings not assumed.'})
 actions.append({'name':row['name'],'stategraph':graph,'triggers':triggers,'literal_activation_callers':action_callers.get(row['name'],[])})
write('mission-types.json',{'types':dict(type_index),'missions':list(mission_info.values())});write('map-filters.json',filters);write('progression-handlers.json',handlers);write('progression-actions.json',actions);write('progression-groups.json',[{'name':name,'members':members(name),'record':r['id']} for name,r in groups.items()]);write('availability.json',list(mission_info.values()))
lines=['# Original mission activation index','','Static evidence only. Calls in branched prototypes are candidates, not executed paths. A listed call does not prove its state is reachable or prerequisites pass. Boolean arguments have not been assigned semantics. Missing calls do not mean always unlocked. No save state is evaluated.','']
for row in mission_info.values():
 lines+=['## '+row['id']+' — '+row['title'],'','District: '+str(row['district'])+'; type: '+str(row['type_value'])+'; tags: '+', '.join(row['tags']),'Groups: '+', '.join(row['groups']),'']
 lines+=['- '+call['handler']+' | '+call['call']+' '+json.dumps(call['args'])+' | PC '+str(call['pc'])+' | control flow: '+str(call['has_control_flow']) for call in row['activations']] or ['No literal activation found in the decoded handlers.']
 lines+=['']
(out/'AVAILABILITY.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
summary={'missions':len(missions),'map_filters':len(filters),'progression_records':len(progression),'groups':len(groups),'decoded_handlers':len(handlers),'literal_calls':sum(len(h['calls']) for h in handlers),'activation_links':sum(len(m['activations']) for m in mission_info.values()),'actions':len(actions),'actions_with_literal_activation_callers':sum(bool(action_callers.get(row['name'])) for row in progression if row['class']=='progression_action'),'literal_action_activation_calls':sum(len(action_callers.get(row['name'],[])) for row in progression if row['class']=='progression_action'),'scope':'Original database and bytecode evidence only. Activation reachability, action counters, profile mode and save state must be executed before claiming current unlock availability.'};write('summary.json',summary);print(json.dumps(summary))
