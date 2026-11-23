#!/usr/bin/env python3
"""Reads the POS lines of a deck viewer log (--pos-trace 1) and reports what a custom map check wants to know:
the run of skater states, and for the ticks spent riding (state 100) how steady the deck's height and vertical speed
were. Used by the Example Plaza checks (maps/ExamplePlaza/checks, research/CUSTOM_MAPS.md "Measured").

    python tools/custom_maps/pos_report.py RUN.log [--from TICK] [--to TICK] [--crossings z|x:V1,V2,...]

--crossings lists planes the board crosses (floor seams): the deck height and vertical speed in the 6 ticks around each
crossing are printed, with the largest step in height from one tick to the next.
"""
import re
import sys

POS = re.compile(r"^POS tick (\d+) \| deck ([-\d.e+]+),([-\d.e+]+),([-\d.e+]+) velocity ([-\d.e+]+),([-\d.e+]+),([-\d.e+]+) forward \S+ state (\d+)")


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    first, last, crossings = 0, 10 ** 9, None
    i = 2
    while i < len(argv):
        if argv[i] == "--from":
            first = int(argv[i + 1]); i += 2
        elif argv[i] == "--to":
            last = int(argv[i + 1]); i += 2
        elif argv[i] == "--crossings":
            axis, values = argv[i + 1].split(":")
            crossings = (axis, [float(v) for v in values.split(",")]); i += 2
        else:
            print("unknown option", argv[i]); return 2
    rows = []
    with open(argv[1], encoding="utf-8", errors="replace") as f:
        for line in f:
            m = POS.match(line)
            if m:
                t = int(m.group(1))
                rows.append((t, float(m.group(2)), float(m.group(3)), float(m.group(4)), float(m.group(5)), float(m.group(6)), float(m.group(7)), int(m.group(8))))
    if not rows:
        print("no POS lines (run with --pos-trace 1)")
        return 1
    runs = []
    for r in rows:
        if runs and runs[-1][0] == r[7]:
            runs[-1][2] = r[0]
        else:
            runs.append([r[7], r[0], r[0]])
    print("states:", " ".join("%d[%d..%d]" % (s, a, b) for s, a, b in runs))
    window = [r for r in rows if first <= r[0] <= last]
    riding = [r for r in window if r[7] == 100]
    if riding:
        ys = [r[2] for r in riding]
        vys = [r[5] for r in riding]
        steps = [abs(b[2] - a[2]) for a, b in zip(riding, riding[1:]) if b[0] == a[0] + 1]
        print("riding ticks %d (of %d in the window): deck height %.4f .. %.4f m, |vertical speed| max %.4f m/s, largest height step per tick %.5f m"
              % (len(riding), len(window), min(ys), max(ys), max(abs(v) for v in vys), max(steps) if steps else 0.0))
        speed = [(r[4] ** 2 + r[6] ** 2) ** 0.5 for r in riding]
        print("horizontal speed %.2f -> %.2f m/s; travelled x %.2f -> %.2f, z %.2f -> %.2f" % (speed[0], speed[-1], riding[0][1], riding[-1][1], riding[0][3], riding[-1][3]))
    if crossings:
        axis, values = crossings
        k = 1 if axis == "x" else 3
        for v in values:
            hit = next((n for n in range(1, len(window)) if (window[n - 1][k] - v) * (window[n][k] - v) <= 0 and window[n - 1][k] != window[n][k]), None)
            if hit is None:
                print("  %s = %g: not crossed" % (axis, v))
                continue
            around = window[max(0, hit - 3): hit + 4]
            step = max(abs(b[2] - a[2]) for a, b in zip(around, around[1:]))
            print("  %s = %g at tick %d: height %s | vy %s | largest step %.5f m, states %s"
                  % (axis, v, window[hit][0], " ".join("%.4f" % r[2] for r in around), " ".join("%+.3f" % r[5] for r in around), step,
                     sorted(set(r[7] for r in around))))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
