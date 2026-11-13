#!/usr/bin/env python3
"""Locomotion-regime statistics of the retail follow-the-leader AI lines (read-only research aid, not a build input).

Reads data/content/aipaths/AIPATH_Challenge_ch_<id>.rx2 from the user's miscload.big through the sibling reference BIG reader
(--setup-source, the old recomp tree; research aid only per AGENTS.md), decodes the tAIPathData record with
tools/livingworld/aipath_data.parse_record and reports per challenge: path/node counts, duration, recorded speed percentiles,
heading-change rate, node spacing, flag fractions (switch 0x01 / air 0x04 / off-board 0x08) and event counts.

  python -I challenge_line_stats.py --game-root "G:/Skate 3 recomp" --setup-source "G:/Skate 3 recomp/skate 3 recomp" ftl_univ_02 ...
"""
import argparse, math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'livingworld'))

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
    data = os.path.join(a.game_root, 'data')
    big = BigArchive(os.path.join(data, 'big', 'miscload.big'))
    entries = {e.path.replace('\\', '/').lower(): e for e in big.entries}
    for cid in a.ids:
        key = 'data/content/aipaths/aipath_challenge_ch_%s.rx2' % cid
        if key not in entries:
            print(cid, 'no AI lines')
            continue
        arena = big.read(entries[key])
        count, directory = struct.unpack_from('>I', arena, 0x20)[0], struct.unpack_from('>I', arena, 0x30)[0]
        rec = None
        for i in range(count):
            e = directory + 24 * i
            if struct.unpack_from('>I', arena, e + 20)[0] == 0x00EB0014:
                start, size = struct.unpack_from('>I', arena, e)[0], struct.unpack_from('>I', arena, e + 8)[0]
                rec = arena[start:start + size]
                break
        paths = aipath_data.parse_record(rec)['paths']
        speeds, spacing, turn_rates, events = [], [], [], {}
        seconds = 0.0
        flags = {1: 0, 4: 0, 8: 0}
        nodes_total = 0
        for p in paths:
            nodes = p['nodes']  # [pos3, vel3, board_q4, skater_q4, raw, raw, trick, frames, wa, wb, event, flags]
            prev_h = None
            for n in nodes:
                vel, frames, event, fl = n[3:6], n[17], n[20], n[21]
                nodes_total += 1
                seconds += frames / 60.0
                sp = 60.0 * math.hypot(vel[0], vel[2])
                speeds.append(sp)
                spacing.append(frames)
                events[event] = events.get(event, 0) + 1
                for bit in flags:
                    flags[bit] += 1 if fl & bit else 0
                if sp > 1.0:
                    h = math.atan2(vel[0], vel[2])
                    if prev_h is not None and frames > 0:
                        dh = (h - prev_h + math.pi) % (2 * math.pi) - math.pi
                        turn_rates.append(abs(math.degrees(dh)) * 60.0 / frames)
                    prev_h = h
                else:
                    prev_h = None
        print('== %s: paths %d nodes %d total %.1f s' % (cid, len(paths), nodes_total, seconds))
        print('   node spacing frames p50 %d p90 %d max %d' % (pct(spacing, .5), pct(spacing, .9), max(spacing)))
        print('   speed m/s p10 %.2f p50 %.2f p90 %.2f max %.2f  (<1 m/s %.1f%%)' % (pct(speeds, .1), pct(speeds, .5), pct(speeds, .9), max(speeds), 100.0 * sum(s < 1 for s in speeds) / len(speeds)))
        if turn_rates:
            print('   heading change deg/s p50 %.1f p90 %.1f p99 %.1f max %.1f' % (pct(turn_rates, .5), pct(turn_rates, .9), pct(turn_rates, .99), max(turn_rates)))
        print('   events %s; flag fractions switch %.1f%% air %.1f%% offboard %.1f%%' % (events, *(100.0 * flags[b] / nodes_total for b in (1, 4, 8))))

if __name__ == '__main__':
    main()
