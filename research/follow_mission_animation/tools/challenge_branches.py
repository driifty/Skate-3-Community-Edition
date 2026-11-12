#!/usr/bin/env python3
"""Branch tables of the retail follow-the-leader AI lines (read-only research aid, route audit).

For each challenge file prints every path (serial, node count, duration, first/last node position) and its branch table entries
(source node, destination AIPathID serial / node / fraction), so the route graph (chains, merges, real choices) can be read off.
Same arguments as challenge_line_stats.py.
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
        serial_of = {}
        for p in paths:
            pid = p['id']
            serial_of[bytes.fromhex(pid['raw'])] = pid.get('serial')
        print('== %s: %d paths' % (cid, len(paths)))
        for p in paths:
            nd = p['nodes']
            secs = sum(n[17] for n in nd) / 60.0
            first, last = nd[0][0:3], nd[-1][0:3]
            print('  path serial %s idx %d: %d nodes %.1f s first (%.1f,%.1f,%.1f) last (%.1f,%.1f,%.1f) flags %s mask %s' % (
                p['id'].get('serial'), p['index'], len(nd), secs, *first, *last, p['flags'], p['skater_mask']))
            for br in p['branches']:
                dests = ['%s@%d(%.2f)' % (serial_of.get(bytes.fromhex(d['id'])), d['node'], d['frac']) for d in br['dests']]
                print('      branch at node %d -> %s' % (br['node'], ', '.join(dests)))


if __name__ == '__main__':
    main()
