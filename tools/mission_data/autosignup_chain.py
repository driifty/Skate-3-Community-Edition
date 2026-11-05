"""Every SetAutoSignUp in the retail Lua (private/mission-data export): which handler, the progression action / stategraph
that owns it, the missions it activates, the auto sign-up target and the state it continues to."""
import json, re, glob, os
root = 'private/mission-data'
index = open(f'{root}/logic-index.json', encoding='utf8').read()
missions = json.load(open(f'{root}/missions.json', encoding='utf8'))
missions = [m for m in (missions if isinstance(missions, list) else missions.get('missions', [])) if isinstance(m, dict)]
title = {m['id']: m.get('title') for m in missions}
rows = []
for f in sorted(glob.glob(f'{root}/logic/bytecode/*.txt')):
    t = open(f, encoding='utf8').read()
    if 'SetAutoSignUp' not in t:
        continue
    h = os.path.basename(f)[:64]
    i = index.find(h)
    owner = re.findall(r'"(data/db/[a-z_]+/[^"]+)"', index[max(0, i - 800):i]) if i >= 0 else []
    # walk instructions: track LOADK strings, the global/method being called
    calls, last_k, current = [], [], None
    for line in t.splitlines():
        m = re.search(r"; '([^']*)'$", line)
        if 'GETGLOBAL' in line and m:
            current = m.group(1); last_k = []
        elif 'LOADK' in line and m:
            last_k.append(m.group(1))
        elif ' CALL ' in line and current:
            calls.append((current, list(last_k))); current = None; last_k = []
    autos = [k[0] for g, k in calls if g == 'SignUp' and k]
    activ = [k[0] for g, k in calls if g == 'ChallengeStatus' and k]
    nexts = [k[0] for g, k in calls if g == 'ChangeState' and k]
    rows.append((owner[-1] if owner else '?', h[:8], activ, autos, nexts))
print('| Owner (stategraph / handler record) | Lua | Activates | Auto sign-up | Next state |')
print('|---|---|---|---|---|')
for owner, h, activ, autos, nexts in rows:
    fmt = lambda ids: ', '.join(f'{x} ({title.get(x, "?")})' for x in ids) or '-'
    print(f'| {owner.split("/", 3)[-1][:70]} | {h} | {fmt(activ)} | {fmt(autos)} | {", ".join(nexts) or "-"} |')
