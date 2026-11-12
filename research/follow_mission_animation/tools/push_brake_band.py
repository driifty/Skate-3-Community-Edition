#!/usr/bin/env python3
"""How often would a speed-ratio dead band trigger push / brake on a recorded challenge line? (read-only research aid)

For every ground node of the given challenge lines it computes v = current speed and d = speed 30 frames ahead (the controller's look-ahead,
LIVING_WORLD.md R7) and reports, for several band widths, the share of ground time with push (v < (1-b)*d) and brake (v > d/(1-b)).
Used to judge the PROVISIONAL +-3 % dead band of living_world_system.hpp::graph_locomotion. Arguments as challenge_line_stats.py.
"""
import argparse, math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'livingworld'))
BS = chr(92)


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
    bands = (0.03, 0.06, 0.10, 0.15, 0.20)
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
        total = 0.0
        push = {b: 0.0 for b in bands}
        brake = {b: 0.0 for b in bands}
        for p in paths:
            nd = p['nodes']
            for k in range(len(nd) - 1):
                if nd[k][21] & (4 | 8):
                    continue
                f = nd[k + 1][17] / 60.0
                v = 60.0 * math.hypot(nd[k][3], nd[k][5])
                j, fr = k, 0
                while j + 1 < len(nd) and fr < 30:
                    j += 1
                    fr += nd[j][17]
                d = 60.0 * math.hypot(nd[j][3], nd[j][5])
                total += f
                for b in bands:
                    if v < (1 - b) * d:
                        push[b] += f
                    if v > d / (1 - b) and v > 1.0:
                        brake[b] += f
        print('== %s ground time %.1f s' % (cid, total))
        print('   band ' + ' '.join('%5.0f%%' % (100 * b) for b in bands))
        print('   push ' + ' '.join('%5.1f%%' % (100 * push[b] / total) for b in bands))
        print('   brake' + ' '.join('%5.1f%%' % (100 * brake[b] / total) for b in bands))


if __name__ == '__main__':
    main()
