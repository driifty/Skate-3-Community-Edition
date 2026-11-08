"""Our run, same metrics as tu3_com.py: physical COM vy (finite difference) on the first air tick after 602, COM apex
rise above that tick, air ticks, and the COM drop at landing. Reads the POS lines (--pos-trace 1)."""
import re, sys
pos = {}
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    if not line.startswith('POS tick'): continue
    m = re.match(r'POS tick (\d+) .* state (\d+) .*physical COM ([-\d.e]+),([-\d.e]+),([-\d.e]+)', line)
    if m: pos[int(m.group(1))] = (int(m.group(2)), float(m.group(3)), float(m.group(4)), float(m.group(5)))
ticks = sorted(pos)
e = next(t for t in ticks if pos[t][0] in (200, 201) and t - 1 in pos and pos[t - 1][0] == 602)
land = next(t for t in ticks if t > e and pos[t][0] not in (200, 201))
vy = [(pos[t + 1][2] - pos[t][2]) * 60 for t in range(e - 2, min(e + 14, land))]
apex = max(pos[t][2] for t in range(e, land))
print(f"first air tick {e}: COM vy per tick {' '.join(f'{v:.2f}' for v in vy)} | air {land - e} ticks | "
      f"COM apex rise {apex - pos[e][2]:.3f} m | COM drop to landing {pos[land][2] - pos[e][2]:.3f} m (lands in {pos[land][0]})")
