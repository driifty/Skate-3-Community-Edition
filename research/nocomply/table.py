"""Before / after table for the verification runs: entry speed (Processed704), launch velocity, up tilt, COM apex
rise and air ticks (POS physical COM, same metric as tu3_com.py)."""
import re, math, sys, glob, os
runs = sys.argv[1]
def parse(path):
    pos, launch = {}, None
    for line in open(path, encoding='utf-8', errors='replace'):
        if line.startswith('POS tick'):
            m = re.match(r'POS tick (\d+) .* state (\d+) .*physical COM ([-\d.e]+),([-\d.e]+),([-\d.e]+)', line)
            if m: pos[int(m.group(1))] = (int(m.group(2)), float(m.group(4)))
        elif 'Boneless FootJump launch velocity' in line:
            m = re.search(r'launch velocity ([-\d.e]+),([-\d.e]+),([-\d.e]+) \| prepared704 [^ ]+ \(\|h\| ([-\d.e]+)\).* up544 ([-\d.e]+),([-\d.e]+),([-\d.e]+)', line)
            if m: launch = [float(g) for g in m.groups()]
    if not launch: return None
    ticks = sorted(pos)
    try:
        e = next(t for t in ticks if pos[t][0] in (200, 201) and t - 1 in pos and pos[t - 1][0] == 602)
        land = next(t for t in ticks if t > e and pos[t][0] not in (200, 201))
        apex = max(pos[t][1] for t in range(e, land)) - pos[e][1]
        air, lands = land - e, pos[land][0]
    except StopIteration:
        apex, air, lands = float('nan'), -1, -1
    vx, vy, vz, h, ux, uy, uz = launch
    return h, vy, math.hypot(vx, vz), math.degrees(math.acos(max(-1, min(1, uy)))), apex, air, lands
print(f"{'script':12} {'speed':>6} | {'before vy':>9} {'tilt':>5} {'apex':>6} {'air':>4} | {'after vy':>8} {'tilt':>5} {'apex':>6} {'air':>4} {'lands':>5}")
for name in ['pnc_slow21', 'pnc_med21', 'pnc_fast21', 'pnc_mid21', 'pnc_edge21', 'nc_fast']:
    b = parse(os.path.join(runs, f'v_{name}_before.log')); a = parse(os.path.join(runs, f'v_{name}_after.log'))
    if not a or not b: print(name, 'missing'); continue
    print(f"{name:12} {a[0]:6.2f} | {b[1]:9.3f} {b[3]:5.2f} {b[4]:6.3f} {b[5]:4d} | {a[1]:8.3f} {a[3]:5.2f} {a[4]:6.3f} {a[5]:4d} {a[6]:5d}")
