#!/usr/bin/env python3
"""Recorded board / skater orientation versus travel direction on retail challenge lines (read-only research aid).

For ground nodes (flags 0x04 and 0x08 clear) moving faster than 2 m/s it reports, split by the switch flag 0x01, the horizontal angle between
the +Z axis of the recorded BOARD quaternion and the velocity, the same for the recorded SKATER quaternion, and between board and skater. It
tests what flag 0x01 means for the body/board frames (does the body turn 180 degrees from the travel direction on flagged nodes?), which decides
whether the C++ port must mirror/fakie the NPC clips (discrepancy D-12) and how the two recorded orientations relate (D-26).
Arguments as challenge_line_stats.py.
"""
import argparse, math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'livingworld'))
BS = chr(92)


def fwd(q):
    x, y, z, w = q
    return (2 * (x * z + y * w), 1 - 2 * (x * x + y * y), 2 * (y * z - x * w))  # column 2 of quat_to_matrix: image of +Z


def ang(a, b):
    ax, az, bx, bz = a[0], a[2], b[0], b[2]
    na, nb = math.hypot(ax, az), math.hypot(bx, bz)
    if na < 1e-6 or nb < 1e-6:
        return None
    return math.degrees(math.acos(max(-1.0, min(1.0, (ax * bx + az * bz) / (na * nb)))))


def pct(xs, p):
    xs = sorted(xs)
    return xs[min(len(xs) - 1, int(p * len(xs)))] if xs else float('nan')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--game-root', required=True)
    ap.add_argument('--setup-source', required=True)
    ap.add_argument('ids', nargs='+')
    a = ap.parse_args()
    sys.path.insert(0, os.path.abspath(a.setup_source))
    from tools.owned_game.big import BigArchive
    import aipath_data
    big = BigArchive(os.path.join(a.game_root, 'data', 'big', 'miscload.big'))
    entries = {e.path.replace(BS, '/').lower(): e for e in big.entries}
    for cid in a.ids:
        arena = big.read(entries['data/content/aipaths/aipath_challenge_ch_%s.rx2' % cid])
        count, directory = struct.unpack_from('>I', arena, 0x20)[0], struct.unpack_from('>I', arena, 0x30)[0]
        rec = None
        for i in range(count):
            e = directory + 24 * i
            if struct.unpack_from('>I', arena, e + 20)[0] == 0x00EB0014:
                s, n = struct.unpack_from('>I', arena, e)[0], struct.unpack_from('>I', arena, e + 8)[0]
                rec = arena[s:s + n]
        paths = aipath_data.parse_record(rec)['paths']
        groups = {False: ([], [], []), True: ([], [], [])}
        for p in paths:
            for nd in p['nodes']:
                vel, bq, sq, fl = nd[3:6], nd[6:10], nd[10:14], nd[21]
                if fl & (4 | 8) or 60.0 * math.hypot(vel[0], vel[2]) < 2.0:
                    continue
                g = groups[bool(fl & 1)]
                for k, q in enumerate((bq, sq)):
                    v = ang(fwd(q), vel)
                    if v is not None:
                        g[k].append(v)
                v = ang(fwd(bq), fwd(sq))
                if v is not None:
                    g[2].append(v)
        print('== %s' % cid)
        for sw in (False, True):
            b, s, bs = groups[sw]
            if not b:
                continue
            print('   switch=%d n=%d | board-vs-travel deg p50 %.1f p90 %.1f | skater-vs-travel p50 %.1f p90 %.1f | board-vs-skater p50 %.1f p90 %.1f p99 %.1f' % (
                sw, len(b), pct(b, .5), pct(b, .9), pct(s, .5), pct(s, .9), pct(bs, .5), pct(bs, .9), pct(bs, .99)))


if __name__ == '__main__':
    main()
