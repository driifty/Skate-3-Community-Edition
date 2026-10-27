"""Write the shared camera scenario (settings and shots from the retail profile + scripted subject ticks).
Usage: python export_scenario.py private/camera.s3cam private/camera-scenario.txt"""
import math, struct, sys
profile, out = sys.argv[1:3]
cols = {}
for line in open(profile):
    p = line.split()
    if p[0] in ('C', 'S3CAM01') or len(p) < 3: continue
    key = f'{p[1]}/{p[2]}'
    c = cols.setdefault(key, {})
    if p[0] == 'F': c[p[4]] = p[5:]
    elif p[0] == 'R': c[p[4]] = ['REF', p[6] if len(p) > 6 else '']
def h(x): return struct.pack('>f', x).hex()  # big-endian words are written as 8 hex digits
f = open(out, 'w')
f.write('S3CAMSCN01\n')
for key, c in sorted(cols.items()):
    cls = key.split('/')[0]
    if cls == 'camera_shots':
        parts = []
        for k, v in c.items():
            if v and v[0] == 'REF': parts.append(f'{k}=REF:{v[1]}')
            else: parts.append(f'{k}={",".join(v)}')
        f.write('SHOT ' + key.split('/')[1] + ' ' + ' '.join(parts) + '\n')
    else:
        for k, v in c.items():
            if v and v[0] != 'REF': f.write(f'SET {key}/{k} {",".join(v)}\n')

def tick(pos, psi, vel, **k):
    s, c = math.sin(psi), math.cos(psi)
    z = (s, 0, c); x = (c, 0, -s); y = (0, 1, 0)
    t = []
    t += pos; t += x; t += y; t += z
    t += list(vel); t += [0, 0, 0]; t += y; t += k.get('ground_normal', (0, 1, 0))
    com = (pos[0], pos[1] + .95, pos[2]); t += com; t += com
    t += com; t += (pos[0], pos[1] + 1.6, pos[2]); t += pos; t += pos
    t += pos  # board
    t += [1.0 if k.get('air') else 0.0]
    t += k.get('launch', (0, 0, 0)); t += (0, 1, 0); t += k.get('landing', (0, 0, 0)); t += (0, 1, 0); t += k.get('apex', (0, 0, 0)); t += (s, 0, c)
    t += [k.get('tt', 0.0), k.get('td', 0.0), k.get('ta', 0.0)]
    t += [0.0 if k.get('air') else 1.0, 0.0, k.get('push', 0.0), 1.0, 0.0, k.get('reset', 0.0), 0.0]
    st = k.get('steer', 0.0); t += [st, st, st, 0.0]
    t += [0.0, k.get('prep', 0.0), 0.0]
    assert len(t) == 81, len(t)
    return t

def scenario(name, ticks):
    f.write(f'SCN {name} {len(ticks)}\n')
    for t in ticks:
        f.write('T ' + ' '.join(f'{v:.9g}' for v in t) + '\n')

dt = 1 / 60
# A: straight ride
z = 0.0; ticks = []
for i in range(420):
    z += 5 * dt; ticks.append(tick([0, 0, z], 0, (0, 0, 5), reset=1.0 if i == 0 else 0.0))
scenario('straight', ticks)
# B: steering circle (heading changes)
psi = 0.0; pos = [0, 0, 0]; ticks = []
for i in range(480):
    steer = 0.0 if i < 60 else 0.6
    psi += (0.0 if i < 60 else 0.55) * dt
    sp = 4.5; vel = (math.sin(psi) * sp, 0, math.cos(psi) * sp)
    pos = [pos[0] + vel[0] * dt, 0, pos[2] + vel[2] * dt]
    ticks.append(tick(pos, psi, vel, steer=steer, reset=1.0 if i == 0 else 0.0))
scenario('turn', ticks)
# C/D: ollies (apex, duration)
for name, apex, dur in (('ollie_low', .6, .5), ('ollie_high', 1.6, 1.1)):
    z = 0.0; ticks = []; air_start = 150
    for i in range(420):
        z += 5 * dt
        tt = (i - air_start) * dt; air = 0 <= tt < dur
        v0 = 4 * apex / dur; g = 8 * apex / (dur * dur)
        hgt = max(0.0, v0 * tt - .5 * g * tt * tt) if air else 0.0
        kw = dict(reset=1.0 if i == 0 else 0.0, prep=1.0 if air_start - 20 <= i < air_start else 0.0)
        if air: kw.update(air=True, tt=tt, td=dur, ta=dur / 2, launch=(0, 0, air_start * 5 * dt), landing=(0, 0, (air_start * 5 * dt) + 5 * dur), apex=(0, apex, air_start * 5 * dt + 2.5 * dur))
        vy = (v0 - g * tt) if air else 0.0
        ticks.append(tick([0, hgt, z], 0, (0, vy, 5), **kw))
    scenario(name, ticks)
# E: stop and start
z = 0.0; ticks = []; sp = 5.0
for i in range(480):
    sp = 5.0 if i < 100 else max(0.0, 5.0 - (i - 100) * 0.12) if i < 160 else (0.0 if i < 300 else min(4.0, (i - 300) * .08))
    z += sp * dt; ticks.append(tick([0, 0, z], 0, (0, 0, sp), push=1.0 if i > 300 else 0.0, reset=1.0 if i == 0 else 0.0))
scenario('stop_go', ticks)
# F: ride off a 4 m ledge at z = 40 (the drop predictor tilts the camera up before the edge)
z = 0.0; ticks = []; air_start = 480; dur = 0.9
for i in range(720):
    z += 5 * dt
    tt = (i - air_start) * dt; air = 0 <= tt < dur
    y = 0.0 if i < air_start else (-0.5 * 9.8 * tt * tt if air else -0.5 * 9.8 * dur * dur)
    kw = dict(reset=1.0 if i == 0 else 0.0)
    if air: kw.update(air=True, tt=tt, td=dur, ta=0.0, launch=(0, 0, 40.0), landing=(0, -4.0, 40.0 + 5 * dur), apex=(0, 0, 40.0))
    ticks.append(tick([0, y, z], 0, (0, 0 if not air else -9.8 * tt, 5), **kw))
scenario('ledge', ticks)
# G: ride toward a half wall at z = -43 that only the camera side (x <= -0.4) sees: the camera predicts the hit, the rider does not
z = 0.0; ticks = []
for i in range(660):
    sp = 5.0 if i < 500 else 2.0
    z -= sp * dt; ticks.append(tick([0, 0, z], math.pi, (0, 0, -sp), reset=1.0 if i == 0 else 0.0))
scenario('pillar', ticks)
f.close()
print('wrote', out)
