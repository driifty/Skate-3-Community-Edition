"""Write the scripted input corpus for the animation/input Rust differential.

Stick positions are derived from the owned stock PAT coordinates (game data),
so the output belongs in ignored research/private/. Both the Rust harness
(main.rs) and the C++ test (--rust-parity) read the same file.

Usage: python make_scenarios.py JOYSTICK_DIR THRESHOLD_BITS NEW_OUTPUT
THRESHOLD_BITS is inputlistener/default StickMagnitudeMinToCountHeld from the
harness `probe` (stock: 3e4ccccd).

Format: header `SK3INPUTSCEN 1`; per scenario
`S name difficulty actor physical caps204 air s502 s104 auto auto_right dt
threshold reverse_wipeout_x mirrored analog_mode a0..a7 ticks` (hex fields)
then `t buttons(hex) lt rt lx ly rx ry` (decimal) per tick.
"""
import math, random, struct, sys
from pathlib import Path

joystick, threshold, output = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
if output.exists():
    raise SystemExit('Refusing existing output')
FILES = [(1, 'skater.pat'), (1, 'skater90.pat'), (1, 'skaterN90.pat'), (1, 'skater_air.pat'),
         (1, 'skater_fingerflip.pat'), (0, 'skaterls.pat'), (0, 'skaterstep.pat')]
DT = '3c888889'  # 1/60 as binary32: an explicit test input, not a recovered rate

def parse_pat(path):
    patterns = []
    for line in path.read_text().splitlines():
        w = line.split('//')[0].split()
        if not w:
            continue
        if w[0] == 'pattern':
            patterns.append((w[1], []))
        elif w[0] == 'coord':
            patterns[-1][1].append((float(w[1]), float(w[2])))
    return patterns

PATS = {name: parse_pat(joystick / name) for _, name in FILES}

def clamp16(v):
    return max(-32768, min(32767, int(round(v))))

def stick(x, y):
    """Raw i16 pair whose 8296D5F8 radial conditioning lands near (x, y)."""
    m = math.hypot(x, y)
    if m < 1e-9:
        return (0, 0)
    length = 0.25 + 0.75 * min(m, 1.0)
    return (clamp16(x / m * length * 32768), clamp16(y / m * length * 32768))

def gesture(point):
    # The manager negates mapped Y: controller y = -pattern y.
    return stick(point[0], -point[1])

A, B, X, Y = 0x1000, 0x2000, 0x4000, 0x8000
LB, RB, LS, RS = 0x100, 0x200, 0x40, 0x80
DU, DD, DL, DR = 0x1, 0x2, 0x4, 0x8

def tick(buttons=0, lt=0, rt=0, left=(0, 0), right=(0, 0)):
    return (buttons, lt, rt, left[0], left[1], right[0], right[1])

def trace(points, use_left, dwell, hold, buttons=0, lt=0, rt=0, gap=3):
    ticks = [tick(buttons, lt, rt) for _ in range(gap)]
    for i, p in enumerate(points):
        s = gesture(p)
        for _ in range(dwell + (hold if i == len(points) - 1 else 0)):
            ticks.append(tick(buttons, lt, rt, s if use_left else (0, 0), (0, 0) if use_left else s))
    ticks += [tick(buttons, lt, rt) for _ in range(gap)]
    return ticks

def find(file, name, nth=0):
    return [p for n, p in PATS[file] if n == name][nth]

scenarios = []
def add(name, ticks, difficulty=0, actor=0, physical=100, caps=0, air=0, s502=0, s104=0, auto=0, auto_right=0,
        reverse=0, mirrored=0, analog=0, words=(0,) * 8):
    scenarios.append((name, [difficulty, actor, physical, caps, air, s502, s104, auto, auto_right], reverse, mirrored,
                      analog, list(words), ticks))

def fbits(v):
    return struct.unpack('<I', struct.pack('<f', v))[0]

# A. Every authored pattern of every stock file, traced at dwell 1 and 2,
#    with a held end (HoldPattern) and neutral gaps; state carries across.
for stick_index, file in FILES:
    for dwell in (1, 2):
        ticks = []
        for name, points in PATS[file]:
            ticks += trace(points, stick_index == 0, dwell, 5)
        add(f'pat_{file}_d{dwell}', ticks)
# Left-stick body flips need an air grab and no push to be permitted.
ticks = []
for name, points in PATS['skaterls.pat']:
    ticks += trace(points, True, 1, 3, rt=255)
    ticks += trace(points, True, 1, 3, rt=255, buttons=A)
add('bodyflips_air_grab', ticks)
add('bodyflips_bit3', ticks, actor=1 << 3)

# B. Named tricks with stance/modifier context.
def named(names, file='skater.pat', **kw):
    t = []
    for n in names:
        t += trace(find(file, n), False, 1, 8, **kw)
    return t
basic = ['Ollie', 'Kickflip', 'Heelflip', 'PopShuvit', 'FSPopShuvit', 'VarialKickflip', 'VarialHeelflip', 'Hardflip',
         'InwardHeelflip', '360Flip', 'Laserflip', '360PopShuvit', 'Nollie', 'N_Kickflip', 'N_Heelflip', 'N_360Flip']
add('named_regular', named(basic))
add('named_mirrored_fakie', named(basic), mirrored=1)
add('dark_catch_rb', named(['Kickflip', 'Heelflip', 'Nollie', 'PopShuvit', 'N_FSPopShuvit'], buttons=RB))
add('dark_catch_b_mirrored', named(['Kickflip', 'Heelflip', 'VarialKickflip', 'N_PopShuvit'], buttons=B), mirrored=1)
add('late_flips_air', named(['L_F_Kickflip', 'L_B_Heelflip', 'L_FS_Shuvit', 'L_BS_Shuvit'], file='skater_air.pat', lt=255))
add('late_flips_gated', named(['L_F_Kickflip', 'L_B_Heelflip'], file='skater_air.pat', lt=255), actor=1 << 4, physical=200)
add('late_flip_state_201', named(['Kickflip'], lt=128), actor=1 << 4, physical=201)
add('fingerflip_gate', named(['Fingerflip', 'FS_Varial', 'BS_Varial'], file='skater_fingerflip.pat'), actor=1 << 5)
add('fingerflip_open', named(['Fingerflip', 'FS_Varial', 'BS_Varial'], file='skater_fingerflip.pat'))
add('restricted_bit12', named(['Kickflip', '360Flip', 'Nollie', 'Hardflip']), actor=1 << 12)
add('rotated_90', named(['90_Kickflip', '90_Ollie', '90_N_Heelflip', '90_360Flip'], file='skater90.pat'))
add('rotated_n90_mirrored', named(['N90_Kickflip', 'N90_Nollie', 'N90_N_360Flip'], file='skaterN90.pat'), mirrored=1)
slow = []
for n in ['Kickflip', '360Flip', 'Hardflip']:
    for dwell in (2, 3, 4):
        slow += trace(find('skater.pat', n), False, dwell, 2)
add('slow_difficulty_0', slow)
add('slow_difficulty_2', slow, difficulty=2)

# Grabs, manual, crouch, pushes, D-pad, bumpers, bail, off-board, steering.
ramp = [tick(lt=v) for v in range(0, 256, 15)] + [tick(rt=v) for v in range(0, 256, 15)] + \
       [tick(lt=255, rt=255) for _ in range(4)] + [tick(lt=255, rt=255, right=stick(0.5, -0.5)) for _ in range(4)] + [tick()] * 3
add('grabs_and_tweaks', ramp)
manual = []
for y in (-0.2, -0.5, -0.8, -0.95, -1.0, 0.3, 0.7, 0.95):
    manual += [tick(right=stick(0.0, y)) for _ in range(4)]
manual += [tick(right=stick(0.9, 0.0)) for _ in range(3)] + [tick()] * 2
add('manual_and_brake', manual)
crouch = [tick(left=stick(math.sin(a) * 0.95, -math.cos(a) * 0.95)) for a in [i * 0.15 for i in range(-8, 9)]]
crouch += [tick(lt=100, rt=200), tick(lt=255), tick(rt=40, left=stick(0, -1)), tick()]
add('crouch', crouch)
push = []
for b in (A, X, A | X, 0, A, A, A, 0, X, X, 0):
    push.append(tick(buttons=b))
push += [tick(left=stick(0.0, 1.0)) for _ in range(5)] + [tick(left=stick(0.1, 0.95), buttons=X) for _ in range(3)]
add('push_brake', push + [tick(buttons=B)] * 3 + [tick()] * 2)
add('push_auto_left', push, auto=1)
add('push_auto_right_dual_gate', push, auto=1, auto_right=1, actor=1 << 6)
add('push_inhibited', push, actor=(1 << 11) | (1 << 7))
dpad = []
for b in (DU, DU, 0, DD, DL, DR, DU | DD, 0, LB, LB | DU, DU, RB | DL, DL, 0, LB | RB, LB | RB, RB, 0):
    dpad.append(tick(buttons=b))
add('dpad_and_bumpers', dpad)
add('bumper_arbitration_502', dpad, s502=1)
add('bumper_arbitration_104', dpad + [tick(buttons=RB), tick(buttons=LB | RB)], s104=1)
bail = [tick(buttons=LS | RS, lt=255, rt=255), tick(buttons=LS | RS, lt=255, rt=255), tick(),
        tick(lt=255, rt=255), tick(buttons=LS | RS, lt=255, rt=255), tick(), tick(buttons=A), tick(buttons=X), tick(rt=255)]
add('bail_chord', bail, caps=0x1c0)
add('bail_gated', bail, caps=0x40, actor=1 << 6)
wipe = [tick(left=stick(math.cos(i * 0.4), math.sin(i * 0.4)), right=stick(-math.sin(i * 0.3), math.cos(i * 0.3)))
        for i in range(24)]
add('wipeout_controls', wipe, caps=0x1c0)
add('wipeout_controls_pc_reversed', wipe, caps=0x1c0, reverse=1)
offboard = [tick(buttons=Y), tick(buttons=Y), tick(buttons=Y), tick(), tick(buttons=Y)] + \
           [tick(buttons=A, left=stick(0.3, 0.9)) for _ in range(4)] + [tick(buttons=A | B)] * 2 + \
           [tick(buttons=X), tick(buttons=X), tick(lt=255), tick(lt=255, rt=255), tick(), tick(buttons=RS),
            tick(buttons=LB | Y), tick(right=stick(-0.6, 0.4))]
fw = [fbits(v) for v in (0.0, 0.0, 1.0, 0.0, 0.0, 0.0, -1.0, 0.0)]
add('offboard_discrete', offboard)
add('offboard_air_reckoning', offboard, air=1)
add('offboard_toggle_gated', offboard, actor=1 << 10)
add('offboard_analog_forward', offboard + crouch, analog=1, words=fw)
add('offboard_analog_wall', offboard + crouch, analog=2, words=fw)
circle = [tick(left=stick(math.cos(i * 0.13) * r, math.sin(i * 0.13) * r)) for r in (1.0, 0.6) for i in range(49)]
add('steering_circle', circle)
add('steering_gated', circle, actor=0x1 | 0x2 | (1 << 8))
slide = [tick(left=stick(x, -0.85)) for x in (0.2, 0.5, 0.7, 0.9, 0.7, 0.0, -0.3, -0.6, -0.9, -0.6, 0.0)]
add('powerslide', slide)
add('powerslide_gated', slide, actor=1 << 8)

# C. Seeded random walks over sticks, triggers, buttons and context.
rng = random.Random(0x5EED)
all_points = [(stick_index, p) for stick_index, f in FILES for _, pts in PATS[f] for p in pts]
for k in range(40):
    ticks, left, right, buttons, lt, rt = [], (0, 0), (0, 0), 0, 0, 0
    for _ in range(150):
        mode = rng.randrange(10)
        if mode < 4:
            s, p = rng.choice(all_points)
            if s == 0:
                left = gesture(p)
            else:
                right = gesture(p)
        elif mode == 4:
            left, right = (0, 0), (0, 0)
        elif mode == 5:
            left = (rng.randrange(-32768, 32768), rng.randrange(-32768, 32768))
        elif mode == 6:
            right = (rng.randrange(-32768, 32768), rng.randrange(-32768, 32768))
        elif mode == 7:
            buttons ^= 1 << rng.choice([0, 1, 2, 3, 6, 7, 8, 9, 12, 13, 14, 15])
        else:
            lt, rt = rng.choice([0, 0, 255, rng.randrange(256)]), rng.choice([0, 0, 255, rng.randrange(256)])
        ticks.append(tick(buttons, lt, rt, left, right))
    actor = rng.choice([0, 0, 0, 1 << 4, 1 << 5, 1 << 12, 1 << 6, rng.getrandbits(13)])
    analog = rng.randrange(3)
    words = [fbits(rng.uniform(-1, 1)) for _ in range(8)]
    add(f'random_{k}', ticks, difficulty=rng.randrange(3), actor=actor, physical=rng.choice([0, 100, 200, 201, 500]),
        caps=rng.choice([0, 0x40, 0x80, 0x100, 0x1c0]), air=rng.randrange(2), s502=rng.randrange(2),
        s104=rng.randrange(2), auto=rng.randrange(2), auto_right=rng.randrange(2), reverse=rng.randrange(2),
        mirrored=rng.randrange(2), analog=analog, words=words)

lines = ['SK3INPUTSCEN 1']
for name, ctx, reverse, mirrored, analog, words, ticks in scenarios:
    head = ['S', name] + [f'{v:x}' for v in ctx] + [DT, threshold, f'{reverse:x}', f'{mirrored:x}', f'{analog:x}']
    head += [f'{w:08x}' for w in words] + [f'{len(ticks):x}']
    lines.append(' '.join(head))
    lines += ['t %x %d %d %d %d %d %d' % t for t in ticks]
output.parent.mkdir(parents=True, exist_ok=True)
with open(output, 'x', newline='\n') as f:
    f.write('\n'.join(lines) + '\n')
print(f'{len(scenarios)} scenarios, {sum(len(s[6]) for s in scenarios)} ticks -> {output}')
