#!/usr/bin/env python3
"""How far does piecewise-linear node interpolation (the C++ sample_path) stray from a velocity-aware Hermite curve?

Read-only research aid. For every consecutive node pair of a retail challenge line it compares the linear midpoint (what
tools/deck_viewer/living_world.hpp::sample_path produces) with the cubic-Hermite midpoint built from the recorded node velocities
(m / frame). Retail's interpolation of AIPath::InterpolatedNode is NOT recovered; this only measures how much curvature the
recorded velocities imply between nodes. Same arguments as challenge_line_stats.py.
"""
import argparse, math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'livingworld'))
BS = chr(92)


def pct(x, q):
    x = sorted(x)
    return x[min(len(x) - 1, int(q * len(x)))] if x else float('nan')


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
        errs, air_errs, spans = [], [], []
        for p in paths:
            nd = p['nodes']  # [pos3, vel3 (m/frame), board_q4, skater_q4, raw, raw, trick, frames, wa, wb, event, flags]
            for k in range(len(nd) - 1):
                A, B = nd[k], nd[k + 1]
                f = B[17]  # frames from A to B
                if f < 2:
                    continue
                mid_lin = [(A[j] + B[j]) / 2 for j in range(3)]
                # Hermite at t = .5: h00 = h01 = .5, h10 = .125, h11 = -.125; tangents = v (m/frame) * f
                mid_h = [.5 * A[j] + .5 * B[j] + .125 * A[3 + j] * f - .125 * B[3 + j] * f for j in range(3)]
                err = math.dist(mid_lin, mid_h)
                errs.append(err)
                spans.append(f)
                if A[21] & 4 or B[21] & 4:
                    air_errs.append(err)
        print('== %s: %d spans; linear-vs-Hermite midpoint error m: p50 %.3f p90 %.3f p99 %.3f max %.3f; >0.05 m %.1f%%, >0.2 m %.1f%%' % (
            cid, len(errs), pct(errs, .5), pct(errs, .9), pct(errs, .99), max(errs), 100.0 * sum(e > .05 for e in errs) / len(errs), 100.0 * sum(e > .2 for e in errs) / len(errs)))
        print('   air-flag spans %d: p50 %.3f p90 %.3f max %.3f; span frames p90 %d max %d' % (len(air_errs), pct(air_errs, .5), pct(air_errs, .9), max(air_errs or [0]), pct(spans, .9), max(spans)))


if __name__ == '__main__':
    main()
