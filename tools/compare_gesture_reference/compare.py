"""Compare SK3GSO01 gesture logs (per tick: held, pattern, strength, distance, elapsed).
Usage: python compare.py CPP.bin RUST.bin [--report NEW.json]
Every differing word counts; recognitions and holds are also counted per side."""
import argparse, hashlib, json, struct
from pathlib import Path
a = argparse.ArgumentParser(); a.add_argument('cpp'); a.add_argument('rust'); a.add_argument('--report'); a = a.parse_args()
def load(p):
    d = Path(p).read_bytes(); assert d[:8] == b'SK3GSO01'
    seqs, ticks = struct.unpack_from('>II', d, 8)
    return d, seqs, ticks, list(struct.iter_unpack('>5I', d[16:]))
cb, s, t, c = load(a.cpp); rb, s2, t2, r = load(a.rust)
assert (s, t) == (s2, t2) and len(c) == len(r)
names = ['held', 'pattern', 'strength', 'distance', 'elapsed']
diff = {n: 0 for n in names}; first = None
for i, (x, y) in enumerate(zip(c, r)):
    for k, n in enumerate(names):
        if x[k] != y[k]:
            diff[n] += 1
            if first is None: first = dict(sequence=i // t, tick=i % t, field=n, cpp=hex(x[k]), rust=hex(y[k]))
rep = dict(sequences=s, ticks=s * t, recognitions_cpp=sum(x[1] != 0xFFFFFFFF for x in c),
           recognitions_rust=sum(y[1] != 0xFFFFFFFF for y in r), held_ticks_cpp=sum(x[0] != 0xFFFFFFFF for x in c),
           mismatched_words=diff, first_mismatch=first,
           cpp_sha256=hashlib.sha256(cb).hexdigest(), rust_sha256=hashlib.sha256(rb).hexdigest())
print(json.dumps(rep, indent=2))
if a.report: open(a.report, 'x').write(json.dumps(rep, indent=2) + chr(10))
raise SystemExit(4 if any(diff.values()) else 0)
