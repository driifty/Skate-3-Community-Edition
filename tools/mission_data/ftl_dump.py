"""Dump every follow-the-leader challenge's retail data from the private/mission-data export (read-only)."""
import json, glob, os, sys, math
root = 'private/mission-data'
ms = json.load(open(f'{root}/missions.json', encoding='utf8'))
ms = [m for m in (ms if isinstance(ms, list) else ms.get('missions', [])) if isinstance(m, dict)]
locs = json.load(open(f'{root}/locators.json', encoding='utf8'))
loc_list = locs if isinstance(locs, list) else locs.get('locators', locs.get('records', []))
def find_loc(name):
    for l in loc_list if isinstance(loc_list, list) else []:
        if isinstance(l, dict) and l.get('name') == name: return l.get('position') or (l.get('matrix') or [[0]*4]*4)[3][:3]
    return None
ml = {}
p = 'work/mission-hud-audit-20261103/spatial-check/mission-locators.json'
if os.path.exists(p):
    d = json.load(open(p, encoding='utf8'))
    for r in (d if isinstance(d, list) else d.get('locators', [])):
        ml[r.get('locator') or r.get('name')] = r
def val(fields, k):
    v = fields.get(k, {}).get('value') if isinstance(fields.get(k), dict) else None
    return v
NAMES = {'Hash_A972EAEFC6C106B6': 'SignupCameraEnabled', 'Hash_B4F74CB7A94FC13B': 'SignupCameraLocation', 'Hash_D94A3802549310F3': 'SignupCameraDirection',
         'Hash_9BAF23F097645AB2': 'SignupCameraFOV', 'Hash_ED61FAD882B39551': 'ChallengeIndex', 'Hash_8022BA64CB8E431D': 'SignupExtent(GenerateLocationActivityBBox)'}
out = []
for m in ms:
    if m.get('template') != 'follow_the_leaders': continue
    f = glob.glob(f'{root}/missions/{m["id"]}-*.json')
    if not f: continue
    d = json.load(open(f[0], encoding='utf8'))
    lf = d['local_data'][0]['fields'] if d.get('local_data') else {}
    gf = d['global_data']['fields']
    rec = {'id': m['id'], 'title': m.get('title'), 'description': m.get('description'), 'world': m.get('world'),
           'signup_locator': m.get('locator'), 'signup_pos': [round(x, 2) for x in m['location_matches'][0]['position']] if m.get('location_matches') else None,
           'stategraphs': [s['name'] for s in m.get('stategraphs', [])], 'objective_count': m.get('objective_count')}
    for k in ['HostCharacter', 'FTLEndVolume', 'FTLMaxFollowDistance', 'StartLocation', 'CountdownDelay', 'OutOfBoundsTime', 'ChallengeBoundary',
              'ResetAILinesOnBail', 'ResetAILinesOnPlayerUseSessionMarker', 'ResetObjectivesOnPlayerUseSessionMarker', 'AllowPlayerBail', 'AllowObjectiveFailure',
              'SpawnOffboard', 'UseStaticCameras', 'TimeToWaitBeforeReplay', 'CentralMessageHALIDChallengeComplete', 'CentralMessageHALIDChallengeFailed',
              'VisualIndicators', 'IntroNIS', 'IntroPresentationEvents', 'OutroPresentationEvents', 'PointRequirement']:
        v = val(lf, k)
        if v is not None: rec['local.' + k] = v if not isinstance(v, (dict, list)) else json.dumps(v)[:160]
    for k in ['Location', 'MapStartLocation', 'Competitors', 'ChallengeType', 'Hash_A972EAEFC6C106B6', 'Hash_B4F74CB7A94FC13B', 'Hash_D94A3802549310F3',
              'Hash_9BAF23F097645AB2', 'Hash_ED61FAD882B39551', 'Hash_8022BA64CB8E431D', 'Hash_555C505A36C3353A', 'IgnorePrereqForGlobalStart', 'SignUpIndicator', 'MapCategoryTags']:
        v = val(gf, k)
        if v is not None: rec['global.' + NAMES.get(k, k)] = v if not isinstance(v, (dict, list)) else json.dumps(v)[:200]
    rec['triggers'] = [(t.get('name'), t.get('aabb')) for t in d.get('triggers', [])][:6]
    rec['objectives'] = [(o['name'], o['class']) for o in d['objectives']]
    out.append(rec)
json.dump(out, open(sys.argv[1], 'w', encoding='utf8'), indent=1)
for r in out:
    print('==', r['id'], r['title'], '|', r['description'])
    for k, v in r.items():
        if k not in ('id', 'title', 'description'): print('   ', k, '=', str(v)[:230])
