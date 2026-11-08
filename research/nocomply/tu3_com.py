"""TU3 boneless events: physical COM velocity (finite difference of pcom) at launch and its apex rise, vs the
entry speed (deck speed on the last 103 tick before 602) and the PrepareJump-time ground speed."""
import sys, csv, math
path, rows = sys.argv[1], [int(r) for r in sys.argv[2:]]
with open(path, newline='') as fh:
    data = list(csv.reader(fh, delimiter='\t'))
h = data[0]; ix = {n: i for i, n in enumerate(h)}
def f(r, n): return float(data[r][ix[n]])
def ph(r): return data[r][ix['phys']]
dt = 1.0 / 60.0
for r0 in rows:
    r = r0 - 1
    s = r
    while ph(s) == '602': s -= 1           # last tick before 602
    a = s
    while ph(a - 1) in ('100', '103') and ph(a) in ('100', '103') and ph(a-1) != '103' or ph(a - 1) == '103': a -= 1
    e = r
    while ph(e) == '602': e += 1            # first air tick
    land = e
    while ph(land) in ('200', '201'): land += 1
    entry = math.hypot(f(s, 'vx'), f(s, 'vz'))
    first103 = a
    ground = math.hypot(f(first103, 'vx'), f(first103, 'vz'))
    def comv(k): return [(f(k + 1, c) - f(k, c)) / dt for c in ('pcom_x', 'pcom_y', 'pcom_z')]
    v = comv(e)
    apex = max(f(k, 'pcom_y') for k in range(e, land))
    print(f"row {r0}: 103 from tick {f(first103,'tick'):.0f} (deck speed {ground:.2f}), last pre-602 deck speed {entry:.2f} | 602 {e-s-1} ticks | "
          f"air {land-e} ticks | COM launch v ({v[0]:.2f},{v[1]:.2f},{v[2]:.2f}) horiz {math.hypot(v[0],v[2]):.2f} | COM apex rise {apex-f(e,'pcom_y'):.3f} m "
          f"| COM drop to landing {f(land,'pcom_y')-f(e,'pcom_y'):.3f} m")
    print('    vy per tick after launch:', ' '.join(f"{comv(k)[1]:.2f}" for k in range(e - 2, min(e + 14, land))))
