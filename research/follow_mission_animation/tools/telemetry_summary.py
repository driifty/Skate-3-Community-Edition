#!/usr/bin/env python3
"""Summarise an AI telemetry CSV written with SKATE3_LW_DIAG="telemetry=PATH" (living_world_system.hpp).

Reports per slot: rows, speed percentiles, time spent in each Move state, number of clip changes, hard-cut count (clip changes with
blend==1 on the first row after the change), and the leader rubber-band rate range. Read-only. Usage: telemetry_summary.py run.csv
"""
import csv, collections, sys


def pct(xs, p):
    xs = sorted(xs)
    return xs[min(len(xs) - 1, int(p * len(xs)))] if xs else float('nan')


def main():
    rows = list(csv.DictReader(open(sys.argv[1], newline='')))
    by = collections.defaultdict(list)
    for r in rows:
        by[(r['slot'], r['leader'])].append(r)
    for (slot, leader), rs in sorted(by.items()):
        sp = [float(r['speed']) for r in rs[1:]]
        states = collections.Counter()
        changes = cuts = 0
        prev = None
        for r in rs:
            states[r['move']] += float(r['dt'])
            if prev is not None and r['clip'] != prev['clip']:
                changes += 1
                if float(r['blend']) >= 1.0:
                    cuts += 1
            prev = r
        rates = [float(r['rate']) for r in rs]
        print('slot %s leader %s: %d rows, %.1f s' % (slot, leader, len(rs), float(rs[-1]['time']) - float(rs[0]['time'])))
        print('  speed m/s p10 %.2f p50 %.2f p90 %.2f max %.2f' % (pct(sp, .1), pct(sp, .5), pct(sp, .9), max(sp or [0])))
        print('  state seconds: ' + ', '.join('%s %.1f' % kv for kv in states.most_common()))
        print('  clip changes %d (hard cuts, blend==1 at the change: %d); rate %.3f..%.3f' % (changes, cuts, min(rates), max(rates)))


if __name__ == '__main__':
    main()
