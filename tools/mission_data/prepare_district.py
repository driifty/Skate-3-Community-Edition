#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Pack a district's original mission predicates/volumes for the C++ mission lab."""
import argparse
import re
import collections
import functools
import hashlib
import json
from pathlib import Path
import struct
import sys
sys.dont_write_bytecode = True
from lua_literals import calls


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--catalog',type=Path,default=Path('private/mission-data'))
    p.add_argument('--district',default='DIST_University')
    p.add_argument('--out',type=Path,default=Path('private/missions/University.s3mission'))
    # The Challenge Map lists every world's challenges: none of the original map_filter predicates tests the world (they test
    # ChallengeType / MapCategoryTags / DebugOnly), and a row in another world travels there. --all-worlds packs the challenges of
    # every world stream; the default keeps the single-district selection.
    p.add_argument('--all-worlds',action='store_true')
    a=p.parse_args();repo=Path(__file__).resolve().parents[2]
    assert a.out.resolve().is_relative_to(repo/'private')
    def read(path):return json.loads(path.read_text(encoding='utf-8'))
    missions_rows=read(a.catalog/'missions.json')
    for row in missions_rows:row['_root']=a.catalog
    if a.all_worlds:
        # The DLC packs' challenges (tools/dlc/export_dlc_missions.py: <catalog>/dlc/<package>/missions.json + details, Lua, local-data
        # string pools and trigger volumes in the base schema, paths relative to the package folder). Rows whose world stream ships in no
        # archive (the 22 Danny Way's Greatest Hits challenges of dist_dannywaydlc) are left out, as validation.json lists them.
        for bank in sorted((a.catalog/'dlc').glob('*/missions.json')):
            unreachable={i['id'] for i in read(bank.parent/'validation.json').get('issues',[]) if 'no base or DLC archive' in i.get('issue','')} if (bank.parent/'validation.json').is_file() else set()
            for row in read(bank):
                if row['id'] in unreachable:continue
                row['_root']=bank.parent;missions_rows.append(row)
    selected=[r for r in missions_rows if r['world_stream']==a.district or (a.all_worlds and r['world_stream']) or (r['template']=='own_the_spots' and r['id']!='ots_ind_01') or r['template']=='tutorial']
    # ==== worlds ==== the base db.big collections plus each DLC package's own db (tools/mission_data/export_dlc.py writes
    # <catalog>/dlc/<package>/). Fields are matched by id: the two exports name different subsets of them.
    collections_rows=[json.loads(line) for line in (a.catalog/'collections.jsonl').read_text(encoding='utf-8').splitlines()]
    locators=read(a.catalog/'locators.json');language=read(a.catalog/'localization-english.json')
    for row in collections_rows:row['package']=''
    dlc_root=a.catalog/'dlc'
    for bank in sorted(dlc_root.glob('*/collections.jsonl')):
        for line in bank.read_text(encoding='utf-8').splitlines():
            row=json.loads(line);row['package']=bank.parent.name;collections_rows.append(row)
        for key,value in read(bank.parent/'localization-english.json').items():language.setdefault(key,value)
        locators+=read(bank.parent/'locators.json')
    def localized(value,strict=True):
        if not value.startswith('ID_'):return value
        h=0xffffffff
        for c in value.encode('utf-8'):h=(h*33+c)&0xffffffff
        result=language.get(f'{h:08X}')
        if result is None and strict:raise ValueError('Unresolved map location text: '+value)
        return value if result is None else result
    def fid(row,key,default=None):
        for f in row['fields'].values():
            if f.get('field_id')==key:return f.get('value')
        return default
    WORLD_STREAM,RENDER_LOCATION,START_LOCATOR,IS_SKATE_PARK,ALLOW_IN_PARKS_TAB,WORLD_TITLE,PARK_FILE='2A655E8A29C1F642','7E23D10785C43717','3735C5C12E8E7AE1','0C54AD24155E3220','887AB7600B7FA9A0','095E1D9778F0C6F4','79B248E8469DC5DA'
    # A DLC world can be copied into several of its package's vaults (the Danny Way teleport local data): keep the first.
    world_rows={}
    for row in collections_rows:
        if row['class']=='world':world_rows.setdefault(row['key'],row)
    def world_field(row,key):
        seen=set()
        while row and row['key'] not in seen:
            seen.add(row['key']);value=fid(row,key)
            if value is not None:return value
            row=world_rows.get(row.get('parent_key'))
        return None
    def locator_matrix(stream,name):
        found=[v for v in locators if v['district'].lower()==stream.lower() and v['locator'].lower()==name.lower()]
        return found[0]['matrix'] if found else None
    worlds={}
    for row in world_rows.values():
        stream=world_field(row,WORLD_STREAM) or '';render=world_field(row,RENDER_LOCATION);start=world_field(row,START_LOCATOR) or ''
        title=world_field(row,WORLD_TITLE) or ''
        worlds[row['name'].lower()]={'world':row['name'],'package':row['package'],'stream':stream,'render_location':render.get('name','') if isinstance(render,dict) else '',
            'start_locator':start,'start':locator_matrix(stream,start) if stream and start else None,'skate_park':world_field(row,IS_SKATE_PARK) is True,
            'parks_tab':world_field(row,ALLOW_IN_PARKS_TAB) is True,'title':localized(title,strict=False) if title else '','park':world_field(row,PARK_FILE) or ''}  # some world titles (ID_WORLD_MALOOFMONEYCUP) have no English string
    # A world's start is the park start locator (world field 3735C5C12E8E7AE1, read for skate.Parks). A DLC world that is not a park has
    # none in use (Art Gallery's z_ArtGallery is a 0,0,0 dummy): its start is its own fe_locations row, the Challenge Map's entry to it.
    for w in worlds.values():
        if w['skate_park'] or not w['package']:continue
        w['start_locator'],w['start']='',None
        for row in collections_rows:
            target=fid(row,'7565CD2A80E93A5E') if row['class']=='fe_locations' else None
            if not isinstance(target,dict) or target.get('name','').lower()!=w['world'].lower():continue
            name=(fid(row,'61422BD0D7AC4BF6') or {}).get('locator','')
            if name and (matrix:=locator_matrix(w['stream'],name)):w['start_locator'],w['start']=name,matrix;break
    # private/missions/worlds.tsv: the deck viewer's world table (viewer/examples/world_directory.hpp).
    with (a.out.parent/'worlds.tsv').open('w',encoding='utf-8',newline='\n') as f:
        f.write('# world\tpackage\tstream\trender_location\tstart_locator\tskate_park\tparks_tab\ttitle\tstart matrix (16, row major) or -\tpark file\n')
        for w in sorted(worlds.values(),key=lambda w:(w['package'],w['world'])):
            m=' '.join(repr(float(v)) for r in w['start'] for v in r) if w['start'] else '-'
            f.write('\t'.join([w['world'],w['package'] or '-',w['stream'] or '-',w['render_location'] or '-',w['start_locator'] or '-',str(int(w['skate_park'])),str(int(w['parks_tab'])),w['title'] or '-',m,w['park'] or '-'])+'\n')
    @functools.lru_cache(maxsize=None)
    def triggers_index():return read(a.catalog/'triggers.json')+[v for bank in sorted((a.catalog/'dlc').glob('*/triggers.json')) for v in read(bank)]
    out=bytearray(b'S3MIS009');provenance=[];stats=collections.Counter();warnings=[]
    def u32(n):out.extend(struct.pack('<I',n))
    def text(s):
        b=(s or '').encode('utf-8');u32(len(b));out.extend(b)
    def floats(values):out.extend(struct.pack('<'+'f'*len(values),*values))
    text(a.district);u32(len(selected))
    for row in selected:
        root=row['_root'];path=root/row['detail'];raw=path.read_bytes();d=json.loads(raw)
        provenance.append({'id':row['id'],'detail':path.relative_to(a.catalog).as_posix(),'sha256':hashlib.sha256(raw).hexdigest()})
        for field in ['id','title','description','template','world_stream']:text(row[field])
        global_fields=d['global_data']['fields'];kind=global_fields.get('ChallengeType',{}).get('value',{}).get('u32_words',[0xffffffff])[0];u32(kind)
        tags=global_fields.get('MapCategoryTags',{}).get('value',[]);u32(len(tags))
        for tag in tags:text(tag)

        signup=(d.get('global_data') or {}).get('fields',{}).get('Hash_8022BA64CB8E431D',{}).get('value')
        # 82D54110..44 fetches this field and passes f1 to GenerateLocationActivityBBox.
        # 82BD2884..94 uses40 only when supplied extent is not positive.
        if not isinstance(signup,(int,float)):raise ValueError('Missing authored signup extent: '+row['id'])
        floats([signup if signup>0 else 40.0])
        # Own the Spot = ChallengeType 9 (every base own_the_spots row has it; DLC spots inherit their own banks' templates, e.g.
        # dlc_mmcn_own_the_spots, so the template name misses them).
        spot=kind==9;u32(spot)
        if spot:
            local=d['local_data'][0]['fields'];own=local['PointRequirement']['value'];kill=local['KilledItScore']['value']
            if not all(isinstance(v,(int,float)) and v>=0 for v in (own,kill)):raise ValueError('Invalid authored spot requirements')
            floats([own,kill]);stats['offline_spots']+=1

        # v9: a `teleports` challenge's exit. challenge_local_data TeleportExitLocation item (32 bytes): world RefSpec (class, key,
        # extra) then the exit locator name as an offset into the challenge's own local-data string pool (challenge_local_data/<id>.bin);
        # TeleporterTrigger (16 bytes): pool offset of "<stream>|<volume>|0x<id>", 0, then the trigger volume's instance id.
        teleport=None;volumes=list(d['triggers'])
        local_fields=(d.get('local_data') or [{'fields':{}}])[0]['fields']
        exits=local_fields.get('TeleportExitLocation',{}).get('value') or []
        if exits:
            if len(exits)!=1:raise ValueError('Teleport with several exits: '+row['id'])
            heap=(root/'raw/db/data/db/challenge_local_data'/(row['id']+'.bin')).read_bytes()
            def pooled(pointer):return heap[pointer:heap.index(0,pointer)].decode('utf-8')
            _,key,_,pointer,_=struct.unpack('>QQQII',bytes.fromhex(exits[0]['raw_hex']))
            target=world_rows.get(f'{key:016X}');locator=pooled(pointer)
            if not target:raise ValueError('Teleport exit world unknown: '+row['id'])
            stream=worlds[target['name'].lower()]['stream'];matrix=locator_matrix(stream,locator) if stream else None
            if not matrix:raise ValueError('Teleport exit locator missing: '+row['id']+' '+locator)
            trigger=bytes.fromhex(local_fields['TeleporterTrigger']['value']['raw_hex']);volume_id=trigger[8:16].hex()
            if not any(v['id']==volume_id for v in volumes):
                # five entry volumes live in the world's own stream, not the mission stream; the export indexed them in triggers.json
                found=[v for v in triggers_index() if v['id']==volume_id]
                if len(found)!=1:raise ValueError('Teleport volume missing: '+row['id']+' '+volume_id)
                volumes.append(found[0])
            teleport={'world':target['name'],'stream':stream,'locator':locator,'matrix':matrix,'volume':volume_id};stats['teleports']+=1
        locations=[v for v in row['location_matches'] if v['district']==row['world_stream']]
        u32(len(locations)==1)
        if len(locations)==1:floats([v for column in locations[0]['matrix'] for v in column]);stats['start_locators']+=1
        elif locations:warnings.append({'id':row['id'],'issue':'Ambiguous start locator; no position selected.'})
        u32(len(volumes));stats['triggers']+=len(volumes)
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
                paths=[root/name for name in field.get('logic',[]) if name.startswith('logic/source/')]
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
        u32(teleport is not None)
        if teleport:
            text(teleport['world']);text(teleport['stream']);text(teleport['locator']);floats([v for r in teleport['matrix'] for v in r])
            out.extend(struct.pack('<Q',int(teleport['volume'],16)))
    # Map teleports are fe_locations, separate from mission definitions.
    map_locations=[]
    for row in collections_rows:
        if row['class']!='fe_locations' or row['package']:continue
        fields=row['fields']
        if fields.get('World',{}).get('value',{}).get('name','').lower()!=a.district.lower():continue
        name=fields['location']['value']['locator']
        matches=[v for v in locators if v['district']==a.district and v['locator'].lower()==name.lower()]
        if len(matches)!=1:raise ValueError('Map destination missing/ambiguous: '+row['name'])
        map_locations.append({'id':'fe:'+row['name'],'title':localized(fields['Hash_174B301910A902C9']['value']),'description':localized(fields['Description']['value']),'locator':name,'matrix':matches[0]['matrix'],'source':row['id'],'locator_source':matches[0]['source']})
    u32(len(map_locations))
    for location in map_locations:
        for field in ['id','title','description','locator']:text(location[field])
        floats([v for column in location['matrix'] for v in column])
    stats['map_locations']=len(map_locations)
    records=read(a.catalog/'map-listings.json');byname={r['name']:r for r in records if r['class']=='map_filter'}
    filter_order=['ots','training','gettingstarted','pro','film','photo','deathrace','1up','followtheleader','otl','street','vert','hallofmeat','skate','promotional']
    filters=[];u32(len(filter_order))
    for name in filter_order:
        record=byname[name];fields=record['fields'];label=fields['HalID'].get('localized') or localized(fields['HalID']['value']);helper_field=fields.get('Hash_5FBB2C3F59FC6F1A',{})
        helper=helper_field.get('localized') or localized(helper_field.get('value','').strip());source=fields['Filter']['value']['source']
        for value in [name,label,helper,source]:text(value)
        filters.append({'id':name,'label':label,'helper':helper,'source':source,'record':record['id']})

    progression=read(a.catalog/'progression.json')
    for record in progression:record['_root']=a.catalog
    if a.all_worlds:  # each DLC pack's own progression banks (tools/dlc/export_dlc_missions.py), Lua paths relative to the package folder
        for bank in sorted((a.catalog/'dlc').glob('*/progression.json')):
            for record in read(bank):record['_root']=bank.parent;progression.append(record)
    handlers={}
    for record in progression:
        if record['class']!='progression_handler':continue
        for field in record['fields'].values():
            for logic in field.get('logic',[]):
                parsed=record['_root']/Path(logic).with_suffix('.json')
                if parsed.exists():handlers[record['name']]={'source':logic,'calls':calls(read(parsed)['prototype']),'dlc':record['_root']!=a.catalog}
    methods={'ChallengeStatus.ActivateChallenge','ChallengeStatus.DeactivateChallenge','Actions.ActivateAction'}
    def operations(handler):
        return [{'method':c['call'],'target':c['args'][0]} for c in handler['calls'] if c['call'] in methods and c['args'] and isinstance(c['args'][0],str)]
    start=handlers['progression_stategraph/starting_stategraph/initial/stateenter']
    assert not any(c['has_control_flow'] for c in start['calls'])
    career_start=operations(start)
    # A DLC pack's starting graph (mmcn_starting_stategraph, dlc_sanitarium_starting_stategraph ...): its challenges' activations join the
    # career start when its handler is a plain list of the supported calls. INFERRED: the game enters each mounted pack's starting graph
    # (the mount / progression hook is not traced in TU3).
    for name in sorted(handlers):
        if handlers[name]['dlc'] and name.endswith('_starting_stategraph/initial/stateenter'): # the base groups' own *_starting graphs run later
            if any(c['has_control_flow'] for c in handlers[name]['calls']):warnings.append({'issue':'DLC starting graph has control flow; not packed','handler':name});continue
            career_start+=operations(handlers[name]);stats['dlc_starting_graphs']+=1
    mission_keys={r['key']:r['id'] for r in reversed(missions_rows) if r.get('key')}
    completion_actions=[]
    for record in progression:
        if record['class']!='progression_action':continue
        fields=record['fields'];triggers=fields.get('Hash_40417FF1EFEFD7DB',{}).get('value',[])
        if len(triggers)!=1:continue
        raw=bytes.fromhex(triggers[0]['raw_hex'])
        # 82C1CA48 kind2: challenge status !=2 (not yet completed).
        if len(raw)!=24 or raw[:8]!=bytes.fromhex('0000000200000000') or raw[16:]!=bytes(8):continue
        mission=mission_keys.get(raw[8:16].hex().upper())
        graph=fields.get('StateGraph',{}).get('value',{}).get('name')
        handler=handlers.get('progression_stategraph/'+str(graph)+'/initial/stateenter')
        if not mission or not handler or any(c['has_control_flow'] for c in handler['calls']):continue
        # Only terminal initial handlers with the supported callback surface.
        allowed=methods|{'ChangeState','SignUp.SetAutoSignUp'}
        if any(c['call'] not in allowed for c in handler['calls']):continue
        changes=[c['args'] for c in handler['calls'] if c['call']=='ChangeState']
        if changes!=[['complete']]:continue
        completion_actions.append({'id':record['name'],'mission':mission,'source':handler['source'],'operations':operations(handler)})
    def emit_operations(ops):
        u32(len(ops))
        for op in ops:text(op['method']);text(op['target'])
    category=next(r for r in records if r['class']=='map_category' and r['name']==a.district.lower())
    category_field=category['fields']['Hash_465698DD3CC73CA2'];category_title=category_field.get('localized') or localized(category_field['value'])
    text(category_title)
    # v8: the Locations tab districts in the retail listing order (progression_locations_* map_listings, order field 982BD1EAE2334504),
    # base and DLC (each package adds its own listing, e.g. progression_locations_dlc_maloofmoneycup order 7).
    # Each district is a map_filter: label HalID, helper 5FBB2C3F59FC6F1A, members = fe_locations whose World is the world named in its
    # Lua filter (IsLocationInWorld), the locator found in that world's stream. The skate.Park group's filter runs over world records:
    # IsSkatePark == true and AllowInSkateParksTab == true (its Lua source); each row is packed as park:<world> at the world's start locator.
    LISTING,ORDER,FILTER,HALID,HELPER,FE_WORLD,FE_LOCATION,FE_TITLE,FE_DESCRIPTION='E0762EA3F90C9EEB','982BD1EAE2334504','5604268225257009','6766EFD84D74F4F0','5FBB2C3F59FC6F1A','7565CD2A80E93A5E','61422BD0D7AC4BF6','174B301910A902C9','6B0BD2BAE508B742'
    listing_filters={}
    for row in collections_rows:
        if row['class']=='map_filter':listing_filters.setdefault(row['key'],row)
    ordered=sorted((r for r in collections_rows if r['class']=='map_listing' and 'ression_locations_' in r['name']),key=lambda r:fid(r,ORDER))
    districts=[]
    for listing in ordered:
        target=fid(listing,LISTING);flt=listing_filters.get(target['key']) if isinstance(target,dict) else None
        source=(fid(flt,FILTER) or {}).get('source','') if flt else ''
        world=re.search(r'IsLocationInWorld\(\s*item,\s*"([a-z_]+)"',source)
        label=localized(fid(flt,HALID) or '') if flt else '';helper=localized((fid(flt,HELPER) or '').strip()) if flt else ''
        if flt and not world and 'item.IsSkatePark == true' in source and 'item.AllowInSkateParksTab == true' in source:
            parks=[]
            for w in sorted(worlds.values(),key=lambda w:(w['package'],w['world'])):
                if not (w['skate_park'] and w['parks_tab']):continue
                if not w['start']:warnings.append({'issue':'Park start locator missing','world':w['world'],'locator':w['start_locator']});continue
                parks.append({'id':'park:'+w['world'],'title':w['title'],'description':'','locator':w['start_locator'],'matrix':w['start'],'district':w['stream']})
            districts.append({'world':'','title':label,'helper':helper,'locations':parks})
            continue
        if not flt or not world:warnings.append({'issue':'Locations listing not packed (not an fe_locations filter)','listing':listing['name'],'filter':target['name'] if isinstance(target,dict) else ''});continue
        world=world.group(1);stream=worlds.get(world,{}).get('stream') or world;members=[]
        for row in collections_rows:
            if row['class']!='fe_locations':continue
            w=fid(row,FE_WORLD)
            if not isinstance(w,dict) or w.get('name','').lower()!=world:continue
            name=(fid(row,FE_LOCATION) or {}).get('locator','')
            matches=[v for v in locators if v['district'].lower()==stream.lower() and v['locator'].lower()==name.lower()]
            if len(matches)!=1:warnings.append({'issue':'Map destination missing/ambiguous','id':row['name'],'world':world});continue
            members.append({'id':'fe:'+row['name'],'title':localized(fid(row,FE_TITLE) or ''),'description':localized(fid(row,FE_DESCRIPTION) or ''),'locator':name,'matrix':matches[0]['matrix'],'district':matches[0]['district']})
        districts.append({'world':members[0]['district'] if members else stream,'title':label,'helper':helper,'locations':members})
    u32(len(districts))
    for district in districts:
        text(district['world']);text(district['title']);text(district['helper']);u32(len(district['locations']))
        for location in district['locations']:
            for field in ['id','title','description','locator']:text(location[field])
            floats([v for column in location['matrix'] for v in column])
    stats['map_districts']=len(districts)
    emit_operations(career_start);u32(len(completion_actions))
    for action in completion_actions:
        for key in ['id','mission','source']:text(action[key])
        emit_operations(action['operations'])
    a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_bytes(out)
    report={'format':'S3MIS009','district':a.district,'missions':len(selected),'counts':dict(stats),'warnings':warnings,'sha256':hashlib.sha256(out).hexdigest(),'source_details':provenance,'map_locations':map_locations,'map_districts':[{'world':d['world'],'title':d['title'],'locations':[l['id'] for l in d['locations']]} for d in districts],'map_filters':filters,'career_start':career_start,'career_start_source':start['source'],'completion_actions':completion_actions,'scope':'Original predicates and supported startup/single-completion progression actions. Full native scheduler/profile/save and other Observatory triggers remain unported. Text slot12 is retained as a display hint, not a verified native field role.'}
    a.out.with_suffix('.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='source_details'},indent=2))


if __name__=='__main__':main()
