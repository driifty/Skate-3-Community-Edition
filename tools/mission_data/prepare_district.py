#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Pack a district's original mission predicates/volumes for the C++ mission lab."""
import argparse
import re
import collections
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
    a=p.parse_args();repo=Path(__file__).resolve().parents[2]
    assert a.out.resolve().is_relative_to(repo/'private')
    def read(path):return json.loads(path.read_text(encoding='utf-8'))
    selected=[r for r in read(a.catalog/'missions.json') if r['world_stream']==a.district or (r['world_stream'] and r['template']=='own_the_spots' and r['id']!='ots_ind_01') or (r['world_stream'] and r['template']=='tutorial')]
    locator_file=a.catalog/'mission-locators.json'
    mission_locators=read(locator_file) if locator_file.is_file() else []
    spline_file=a.catalog/'mission-splines.json'
    mission_splines={(v['group'].casefold(),int(v['guid'],16)):v for v in (read(spline_file) if spline_file.is_file() else [])}
    ribbon_fields={}
    with (a.catalog/'collections.jsonl').open(encoding='utf-8') as entries:
        for line in entries:
            entry=json.loads(line)
            if entry['class'] in ('ribbon_indicator','ribbon_spline'):
                ribbon_fields[(entry['class'],entry['key'])]=entry['fields']
    out=bytearray(b'S3MIS016');provenance=[];stats=collections.Counter();warnings=[]
    def u32(n):out.extend(struct.pack('<I',n))
    def text(s):
        b=(s or '').encode('utf-8');u32(len(b));out.extend(b)
    def floats(values):out.extend(struct.pack('<'+'f'*len(values),*values))
    text(a.district);u32(len(selected))
    for row in selected:
        path=a.catalog/row['detail'];raw=path.read_bytes();d=json.loads(raw)
        provenance.append({'id':row['id'],'detail':row['detail'],'sha256':hashlib.sha256(raw).hexdigest()})
        for field in ['id','title','description','template','world_stream']:text(row[field])
        local_data=next((v.get('fields',{}) for v in d.get('local_data',[]) if v.get('class')=='challenge_local_data'),{})
        follow_distance=local_data.get('FTLMaxFollowDistance',{}).get('value',-1.0)
        if not isinstance(follow_distance,(int,float)) or follow_distance<=0:follow_distance=-1.0
        floats([follow_distance])
        # Preserve authored challenge timing and FTL lifecycle data; absent fields use -1/false/empty,
        # so the runtime cannot silently substitute guessed retail values.
        for key in ['CountdownDelay','TeamIntroductionDelay','OutOfBoundsTime','TimeToWaitBeforeReplay']:
            value=local_data.get(key,{}).get('value',-1.0)
            if not isinstance(value,(int,float)) or value<0:value=-1.0
            floats([value])
        def local_bool(key):return int(local_data.get(key,{}).get('value') is True)
        for key in ['SpawnOffboard','ResetAILinesOnBail','ResetAILinesOnPlayerUseSessionMarker','ResetObjectivesOnPlayerUseSessionMarker']:
            u32(local_bool(key))
        for key in ['CentralMessageHALIDChallengeComplete','CentralMessageHALIDChallengeFailed','CentralMessageHALIDReturnToChallengeArea','CentralMessageHALIDTeamIndication',
                    'AudioPlayerRestartChallenge','AudioPlayerFailedChallenge','AudioPlayerQuitChallenge','AudioPlayerSucceedChallenge','AudioPlayerWonChallenge']:
            value=local_data.get(key,{}).get('value','')
            if not isinstance(value,str):value=''
            text(value)
        start=local_data.get('StartLocation',{}).get('value')
        name=start.get('locator') if isinstance(start,dict) else None
        start_records=[loc for loc in mission_locators if loc['group'].casefold()==row['id'].casefold() and loc['locator']==name]
        start_variants={}
        for loc in start_records:
            slots=tuple(tuple(value for column in matrix for value in column) for matrix in loc.get('spawn_matrices',[]))
            base=tuple(value for column in loc['matrix'] for value in column)
            start_variants[(base,slots)]=loc
        leader_start=None
        u32(len(start_variants)==1)
        if len(start_variants)==1:
            loc=next(iter(start_variants.values()))
            slots=loc.get('spawn_matrices',[])
            # FTL: slot 0 is the player and the locator itself (slot 1) is the leader. Photo / film challenges: slot 0 is
            # the camera AI (objectives_shared SpawnAIAtLocation(FilmAIID, StartLocation)), placed behind the skater and
            # looking the way the skater rides. The player stands on the locator with slot 0's heading (INFERRED from the
            # slot layout; user playtest 2026-11-03: base heading and slot position were each wrong).
            if slots and follow_distance>0:player_matrix=slots[0]
            elif slots:player_matrix=[list(slots[0][0]),list(slots[0][1]),list(slots[0][2]),list(loc['matrix'][3])]
            else:player_matrix=loc['matrix']
            floats([v for column in player_matrix for v in column]);stats['mission_local_starts']+=1
            if follow_distance>0 and len(slots)>1:
                leader_start=[v for column in slots[1] for v in column]
                stats['ftl_leader_starts']+=1
        elif follow_distance>0 and name:
            warnings.append({'id':row['id'],'issue':'Missing or ambiguous mission-local start','locator':name})
        endpoints=set()
        if follow_distance>0:
            for objective in d['objectives']:
                for indicator in objective['fields'].get('VisualIndicators',{}).get('value',[]):
                    raw=bytes.fromhex(indicator.get('raw_hex',''))
                    if len(raw)!=80 or int.from_bytes(raw[:4],'big')!=0 or raw[32:40].hex()!='3297556becb605e2':
                        continue
                    locator=indicator.get('locator')
                    if not locator:
                        continue
                    fields=ribbon_fields.get(('ribbon_indicator',raw[40:48].hex().upper()),{})
                    ref=fields.get('Hash_8D090C8B5931547A',{}).get('value',{})
                    spline=ribbon_fields.get(('ribbon_spline',ref.get('key')),{})
                    guid=spline.get('Hash_1AFE1B981FB92727',{}).get('value')
                    if not isinstance(guid,int) or not 0<guid<2**64:
                        continue
                    for loc in mission_locators:
                        if loc['group'].casefold()==row['id'].casefold() and loc['locator']==locator:
                            endpoints.add((guid,tuple(v for column in loc['matrix'] for v in column)))
        u32(len(endpoints)==1)
        if len(endpoints)==1:
            guid,matrix=next(iter(endpoints))
            out.extend(struct.pack('<Q',guid));floats(matrix);stats['mission_endpoints']+=1
        elif len(endpoints)>1:
            warnings.append({'id':row['id'],'issue':'Ambiguous endpoint indicator'})
        # S3MIS013 signup camera (attrib-hash names: SignupCameraEnabled / Location / Direction / FOV).
        gf=d['global_data']['fields']
        enabled=gf.get('Hash_A972EAEFC6C106B6',{}).get('value') is True
        cam_loc=gf.get('Hash_B4F74CB7A94FC13B',{}).get('value');cam_dir=gf.get('Hash_D94A3802549310F3',{}).get('value');cam_fov=gf.get('Hash_9BAF23F097645AB2',{}).get('value')
        has_camera=enabled and isinstance(cam_loc,list) and len(cam_loc)==3 and isinstance(cam_dir,list) and len(cam_dir)==3 and isinstance(cam_fov,(int,float)) and 0<cam_fov<180
        u32(has_camera)
        if has_camera:floats(list(cam_loc)+list(cam_dir)+[cam_fov]);stats['signup_cameras']+=1
        # Preserve the retail local-data FTLEndVolume reference. The final 8 bytes of its RW reference
        # are the authored trigger GUID used by the trigger export above.
        end_volume=local_data.get('FTLEndVolume',{}).get('value',{})
        raw_hex=end_volume.get('raw_hex','') if isinstance(end_volume,dict) else ''
        end_id=int.from_bytes(bytes.fromhex(raw_hex)[-8:],'big') if len(raw_hex)>=32 else 0
        matching_end=[v for v in d['triggers'] if int(v['id'],16)==end_id] if end_id else []
        has_end_volume=follow_distance>0 and len(matching_end)==1
        if follow_distance>0 and not has_end_volume:
            warnings.append({'id':row['id'],'issue':'FTLEndVolume reference did not resolve to exactly one exported trigger','raw_hex':raw_hex})
        u32(has_end_volume)
        if has_end_volume:out.extend(struct.pack('<Q',end_id));stats['ftl_end_volumes']+=1
        u32(leader_start is not None)
        if leader_start is not None:floats(leader_start)
        # S3MIS016: every objective's spline VisualIndicators (ribbon_indicator -> ribbon_spline GUID, the same retail
        # type as the FTL endpoint), e.g. the glowing grind spline in film_univ_05. Objective index, GUID, locator matrix.
        spline_indicators=[]
        # Index into the written objective list (challenge_objective records only; groups are not objectives).
        for index,objective in enumerate(v for v in d['objectives'] if v['class']=='challenge_objective'):
            for indicator in objective['fields'].get('VisualIndicators',{}).get('value',[]):
                raw=bytes.fromhex(indicator.get('raw_hex',''))
                if len(raw)==80 and int.from_bytes(raw[:4],'big')==1:
                    # Kind 1 (RECOVERED record location): an EB0021 spline in the challenge's own missions.big arena
                    # (GUID at bytes 16..24), world space; e.g. film_univ_05's second ledge 2C701707002600AB.
                    guid=int.from_bytes(raw[16:24],'big')
                    spline=mission_splines.get((row['id'].casefold(),guid))
                    if spline and spline['segments']:spline_indicators.append((index,1,guid,[1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1],spline['segments']))
                    elif guid:warnings.append({'id':row['id'],'issue':'Kind-1 indicator spline not in mission-splines.json','guid':f'{guid:016X}'})
                    continue
                if len(raw)!=80 or int.from_bytes(raw[:4],'big')!=0 or raw[32:40].hex()!='3297556becb605e2':continue
                locator=indicator.get('locator')
                if not locator:continue
                fields=ribbon_fields.get(('ribbon_indicator',raw[40:48].hex().upper()),{})
                ref=fields.get('Hash_8D090C8B5931547A',{}).get('value',{})
                spline=ribbon_fields.get(('ribbon_spline',ref.get('key')),{})
                guid=spline.get('Hash_1AFE1B981FB92727',{}).get('value')
                if not isinstance(guid,int) or not 0<guid<2**64:continue
                for loc in mission_locators:
                    if loc['group'].casefold()==row['id'].casefold() and loc['locator']==locator:
                        spline_indicators.append((index,0,guid,[v for column in loc['matrix'] for v in column],[]));break
        u32(len(spline_indicators))
        for index,source,guid,matrix,segments in spline_indicators:
            u32(index);u32(source);out.extend(struct.pack('<Q',guid));floats(matrix)
            u32(len(segments))
            for segment in segments:floats([v for coefficient in segment for v in coefficient])
            stats['spline_indicators' if source==0 else 'arena_spline_indicators']+=1
        global_fields=d['global_data']['fields'];kind=global_fields.get('ChallengeType',{}).get('value',{}).get('u32_words',[0xffffffff])[0];u32(kind)
        tags=global_fields.get('MapCategoryTags',{}).get('value',[]);u32(len(tags))
        for tag in tags:text(tag)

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

        locations=[v for v in row['location_matches'] if v['district']==row['world_stream']]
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
    # Map teleports are fe_locations, separate from mission definitions.
    collections_rows=[json.loads(line) for line in (a.catalog/'collections.jsonl').read_text(encoding='utf-8').splitlines()]
    locators=read(a.catalog/'locators.json');language=read(a.catalog/'localization-english.json');map_locations=[]
    def localized(value):
        if not value.startswith('ID_'):return value
        h=0xffffffff
        for c in value.encode('utf-8'):h=(h*33+c)&0xffffffff
        result=language.get(f'{h:08X}')
        if result is None:raise ValueError('Unresolved map location text: '+value)
        return result
    for row in collections_rows:
        if row['class']!='fe_locations':continue
        fields=row['fields']
        if fields.get('World',{}).get('value',{}).get('name','').lower()!=a.district.lower():continue
        name=fields['location']['value']['locator']
        matches=[v for v in locators if v['district']==a.district and v['locator'].lower()==name.lower()]
        if len(matches)!=1:raise ValueError('Map destination missing/ambiguous: '+row['name'])
        description=fields.get('Description',{}).get('value','')
        map_locations.append({'id':'fe:'+row['name'],'title':localized(fields['Hash_174B301910A902C9']['value']),'description':localized(description),'locator':name,'matrix':matches[0]['matrix'],'source':row['id'],'locator_source':matches[0]['source']})
    u32(len(map_locations))
    for location in map_locations:
        for field in ['id','title','description','locator']:text(location[field])
        floats([v for column in location['matrix'] for v in column])
    stats['map_locations']=len(map_locations)
    records=read(a.catalog/'map-listings.json');byname={r['name']:r for r in records if r['class']=='map_filter'}
    filter_order=['ots','training','gettingstarted','pro','film','photo','deathrace','1up','followtheleader','otl','street','vert','hallofmeat','skate','promotional']
    filters=[];u32(len(filter_order))
    for name in filter_order:
        record=byname[name];fields=record['fields']
        label_field=fields.get('HalID') or fields.get('Hash_6766EFD84D74F4F0',{})
        if not label_field or 'value' not in label_field:raise ValueError('Map filter has no retail label: '+name)
        label=label_field.get('localized') or localized(label_field['value']);helper_field=fields.get('Hash_5FBB2C3F59FC6F1A',{})
        helper=helper_field.get('localized') or localized(helper_field.get('value','').strip())
        filter_field=fields.get('Filter') or fields.get('Hash_5604268225257009',{})
        source=filter_field.get('value',{}).get('source','')
        if not source:raise ValueError('Map filter has no retail predicate: '+name)
        for value in [name,label,helper,source]:text(value)
        filters.append({'id':name,'label':label,'helper':helper,'source':source,'record':record['id']})

    progression=read(a.catalog/'progression.json')
    handlers={}
    for record in progression:
        if record['class']!='progression_handler':continue
        for field in record['fields'].values():
            for logic in field.get('logic',[]):
                parsed=a.catalog/Path(logic).with_suffix('.json')
                if parsed.exists():handlers[record['name']]={'source':logic,'calls':calls(read(parsed)['prototype'])}
    # SignUp.SetAutoSignUp(id): the completion script opens that challenge's sign-up next (RECOVERED from e.g. ftl_univ_02_complete).
    methods={'ChallengeStatus.ActivateChallenge','ChallengeStatus.DeactivateChallenge','Actions.ActivateAction','SignUp.SetAutoSignUp'}
    def operations(handler):
        return [{'method':c['call'],'target':c['args'][0]} for c in handler['calls'] if c['call'] in methods and c['args'] and isinstance(c['args'][0],str)]
    start=handlers['progression_stategraph/starting_stategraph/initial/stateenter']
    assert not any(c['has_control_flow'] for c in start['calls'])
    career_start=operations(start)
    mission_keys={r['key']:r['id'] for r in read(a.catalog/'missions.json')}
    completion_actions=[]
    for record in progression:
        if record['class']!='progression_action':continue
        fields=record['fields'];triggers=fields.get('Hash_40417FF1EFEFD7DB',{}).get('value',[])
        if len(triggers)!=1:continue
        raw=bytes.fromhex(triggers[0]['raw_hex'])
        # 82C1CA48 kind2: challenge status !=2 (not yet completed).
        if len(raw)!=24 or raw[:8]!=bytes.fromhex('0000000200000000') or raw[16:]!=bytes(8):continue
        mission=mission_keys.get(raw[8:16].hex().upper())
        graph_ref=fields.get('StateGraph') or fields.get('Hash_7867A00C3A6F893C',{})
        graph=graph_ref.get('value',{}).get('name')
        handler=handlers.get('progression_stategraph/'+str(graph)+'/initial/stateenter')
        if not mission or not handler or any(c['has_control_flow'] for c in handler['calls']):continue
        # Only terminal initial handlers with the supported callback surface.
        allowed=methods|{'ChangeState','SignUp.SetAutoSignUp'}
        if any(c['call'] not in allowed for c in handler['calls']):continue
        changes=[c['args'] for c in handler['calls'] if c['call']=='ChangeState']
        # The initial state's operations run before its single ChangeState; a next state other than 'complete' (e.g.
        # film_univ_05's trigger_baton_pass NIS) is presentation the port does not run yet - recorded as a warning.
        if len(changes)!=1 or len(changes[0])!=1 or not isinstance(changes[0][0],str):continue
        if changes[0][0]!='complete':warnings.append({'id':record['name'],'issue':'Completion action continues to state '+changes[0][0]+' (not ported); its initial operations are applied'})
        completion_actions.append({'id':record['name'],'mission':mission,'source':handler['source'],'operations':operations(handler)})
    def emit_operations(ops):
        u32(len(ops))
        for op in ops:text(op['method']);text(op['target'])
    category=next(r for r in records if r['class']=='map_category' and r['name']==a.district.lower())
    category_field=category['fields']['Hash_465698DD3CC73CA2'];category_title=category_field.get('localized') or localized(category_field['value'])
    text(category_title)
    # v8: the Locations tab districts in the retail listing order (progression_locations_* map_listings, order field Hash_982BD1EAE2334504).
    # Each district is a map_filter: label HalID, helper Hash_5FBB2C3F59FC6F1A, members = fe_locations whose World is the world named in its Lua filter.
    # The skate.Park group is a different filter class (world records gated by Unlock) and is not packed yet.
    filters_by_key={r['id'].split('/')[-1]:r for r in records if r['class']=='map_filter'}
    ordered=sorted((r for r in records if r['class']=='map_listing' and 'ression_locations_' in r['name']),key=lambda r:r['fields']['Hash_982BD1EAE2334504']['value'])
    districts=[]
    for listing in ordered:
        listing_fields=listing['fields'];listing_ref=listing_fields.get('Listing') or listing_fields.get('Hash_E0762EA3F90C9EEB',{})
        target=listing_ref.get('value',{});flt=next((r for r in records if r['class']=='map_filter' and r['name']==target.get('name')),None)
        if flt:
            predicate=flt['fields'].get('Filter') or flt['fields'].get('Hash_5604268225257009',{})
            predicate_source=predicate.get('value',{}).get('source','')
        else:predicate_source=''
        world=re.search(r'IsLocationInWorld\(\s*item,\s*"([a-z_]+)"',predicate_source) if flt else None
        if flt and not world and flt['name']=='skatepark':
            # skate.Park group: filter class `world` (IsSkatePark and AllowInSkateParksTab; this listing has no Unlock check).
            # INFERRED: the two flags are not name-resolved in the export; the worlds with Hash_FC96AC5110FA08F6 set are exactly the 8
            # park variants (Stadium, PCU Training, Downtown and Team HQ, each Empty/Full), which matches the retail tab count of 8.
            parks=[]
            for row in collections_rows:
                if row['class']!='world' or row['fields'].get('Hash_FC96AC5110FA08F6',{}).get('value') is not True:continue
                title=row['fields'].get('Hash_095E1D9778F0C6F4',{}).get('value','')
                parks.append({'id':'park:'+row['name'],'title':localized(title),'description':'','locator':'','matrix':[[1,0,0,0],[0,1,0,0],[0,0,1,0],[0,0,0,1]],'district':''})
            label=flt['fields'].get('HalID') or flt['fields'].get('Hash_6766EFD84D74F4F0',{});helper=flt['fields'].get('Hash_5FBB2C3F59FC6F1A',{})
            if 'value' not in label:warnings.append({'issue':'skate.Park listing has no retail title'});continue
            districts.append({'world':'','title':label.get('localized') or localized(label['value']),'helper':helper.get('localized') or localized(helper.get('value','')),'locations':parks})
            continue
        if not flt or not world:warnings.append({'issue':'Locations listing not packed (not an fe_locations filter)','listing':listing['name'],'filter':target['name']});continue
        world=world.group(1);members=[]
        for row in collections_rows:
            if row['class']!='fe_locations':continue
            fields=row['fields']
            if fields.get('World',{}).get('value',{}).get('name','').lower()!=world:continue
            name=fields['location']['value']['locator']
            matches=[v for v in locators if v['district'].lower()==world and v['locator'].lower()==name.lower()]
            if len(matches)!=1:warnings.append({'issue':'Map destination missing/ambiguous','id':row['name'],'world':world});continue
            description=fields.get('Description',{}).get('value','')
            members.append({'id':'fe:'+row['name'],'title':localized(fields['Hash_174B301910A902C9']['value']),'description':localized(description),'locator':name,'matrix':matches[0]['matrix'],'district':matches[0]['district']})
        fields=flt['fields'];label=fields.get('HalID') or fields.get('Hash_6766EFD84D74F4F0',{});helper=fields.get('Hash_5FBB2C3F59FC6F1A',{})
        if 'value' not in label:warnings.append({'issue':'Locations district has no retail title','world':world,'filter':flt['name']});continue
        districts.append({'world':members[0]['district'] if members else world,'title':label.get('localized') or localized(label['value']),'helper':helper.get('localized') or localized(helper.get('value','')),'locations':members})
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
    report={'format':'S3MIS016','district':a.district,'missions':len(selected),'counts':dict(stats),'warnings':warnings,'sha256':hashlib.sha256(out).hexdigest(),'source_details':provenance,'map_locations':map_locations,'map_filters':filters,'career_start':career_start,'career_start_source':start['source'],'completion_actions':completion_actions,'scope':'Original predicates and supported startup/single-completion progression actions. FTL player and leader start slots are separate matrices from the retail locator record. Full native scheduler/profile/save and other Observatory triggers remain unported. Text slot12 is retained as a display hint, not a verified native field role.'}
    a.out.with_suffix('.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps({k:v for k,v in report.items() if k!='source_details'},indent=2))


if __name__=='__main__':main()
