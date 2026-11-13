#!/usr/bin/env python3
"""Statistics of recorded AI skater lines (S3AIPTH1/2 packed by tools/livingworld/pack_aipaths.py).

Read-only. Reports node spacing, speed, heading-change rate, airborne/off-board/switch fractions and event counts, which bound
the locomotion regimes (push, coast, turn, trick) a follow-mission leader must animate. Run with python -I.
  aipath_line_stats.py private/livingworld/University.aipaths
"""
import math, struct, sys, collections

def load(path):
    d = open(path, 'rb').read()
    tag = d[:8]
    assert tag in (b'S3AIPTH1', b'S3AIPTH2'), tag
    v2 = tag == b'S3AIPTH2'
    off = 8
    count, = struct.unpack_from('<I', d, off); off += 4
    paths = []
    for _ in range(count):
        n, = struct.unpack_from('<I', d, off); off += 4
        off += 24
        nodes = []
        for _ in range(n):
            f = struct.unpack_from('<14f', d, off); off += 56
            frames, event, flags, trick, width = struct.unpack_from('<HBBhH', d, off); off += 8
            cls = var = 0
            if v2:
                cls, var = struct.unpack_from('<BB', d, off); off += 2
            nodes.append((f[0:3], f[3:6], frames, event, flags, trick, cls))
        paths.append(nodes)
    return paths

def pct(xs, p):
    xs = sorted(xs)
    return xs[min(len(xs) - 1, int(p * len(xs)))] if xs else float('nan')

def main():
    paths = load(sys.argv[1])
    speeds, spacing, turn_rates, events, flags = [], [], [], collections.Counter(), collections.Counter()
    nodes_total = 0
    for nodes in paths:
        prev_h = None
        for pos, vel, frames, event, fl, trick, cls in nodes:
            nodes_total += 1
            sp = 60.0 * math.hypot(vel[0], vel[2])
            speeds.append(sp)
            spacing.append(frames)
            events[event] += 1
            for bit in (1, 4, 8):
                if fl & bit:
                    flags[bit] += 1
            if sp > 1.0:
                h = math.atan2(vel[0], vel[2])
                if prev_h is not None and frames > 0:
                    dh = (h - prev_h + math.pi) % (2 * math.pi) - math.pi
                    turn_rates.append(abs(math.degrees(dh)) * 60.0 / frames)
                prev_h = h
            else:
                prev_h = None
    print('paths', len(paths), 'nodes', nodes_total)
    print('node frames since previous: p50 %d p90 %d max %d' % (pct(spacing, .5), pct(spacing, .9), max(spacing)))
    print('speed m/s: p10 %.2f p50 %.2f p90 %.2f max %.2f; <1 m/s %.1f%%' % (pct(speeds, .1), pct(speeds, .5), pct(speeds, .9), max(speeds), 100.0 * sum(s < 1 for s in speeds) / len(speeds)))
    print('heading change deg/s (speed>1): p50 %.1f p90 %.1f p99 %.1f max %.1f' % (pct(turn_rates, .5), pct(turn_rates, .9), pct(turn_rates, .99), max(turn_rates)))
    print('events', dict(events), 'flag fractions switch %.1f%% air %.1f%% offboard %.1f%%' % tuple(100.0 * flags[b] / nodes_total for b in (1, 4, 8)))

if __name__ == '__main__':
    main()
