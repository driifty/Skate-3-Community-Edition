"""Compare SK3GJO01 ground-jump outputs (velocity[4], scalar, active) word for word.
Usage: python compare.py CORPUS.bin CPP.bin RUST.bin [--report NEW.json]
Cases are split by whether Rust's 'hippy' bit (+2480 & 0x1000) is set: TU3
82D93618 never reads +2480, so those cases are expected to diverge when the jump
flag is clear. Velocity mismatches report the largest relative difference."""
import argparse, collections, hashlib, json, struct
from pathlib import Path
IN_WORDS = 425 + 668 + 28
a = argparse.ArgumentParser(); a.add_argument('corpus'); a.add_argument('cpp'); a.add_argument('rust'); a.add_argument('--report'); a = a.parse_args()
def rows(p, magic, words):
    d = Path(p).read_bytes(); assert d[:8] == magic
    return d, list(struct.iter_unpack('>%dI' % words, d[12:]))
ib, ins = rows(a.corpus, b'SK3GJD01', IN_WORDS); cb, c = rows(a.cpp, b'SK3GJO01', 6); rb, r = rows(a.rust, b'SK3GJO01', 6)
F = lambda w: struct.unpack('>f', struct.pack('>I', w))[0]
rep = dict(input_sha256=hashlib.sha256(ib).hexdigest(), cpp_sha256=hashlib.sha256(cb).hexdigest(), rust_sha256=hashlib.sha256(rb).hexdigest())
bad = False
for name, hippy in (('no_hippy_bit', False), ('hippy_bit_set', True)):
    cases = exact = active = 0; fields = collections.Counter(); worst = 0.0; first = None
    for i, (w, x, y) in enumerate(zip(ins, c, r)):
        if bool(w[425 + 2480 // 4] & 0x1000) != hippy: continue
        cases += 1; exact += x == y; active += x[5]
        for k, (p, q) in enumerate(zip(x, y)):
            if p == q: continue
            fields[['vx', 'vy', 'vz', 'vw', 'scalar', 'active'][k]] += 1
            if k < 3:
                fp, fq = F(p), F(q); worst = max(worst, abs(fp - fq) / max(abs(fp), abs(fq), 1e-30))
            if first is None: first = dict(case=i, field=k, cpp=hex(p), rust=hex(q))
    rep[name] = dict(cases=cases, active_cpp=active, exact_cases=exact, mismatches=dict(fields), max_relative_velocity=worst, first=first)
    bad = bad or bool(fields)
print(json.dumps(rep, indent=2))
if a.report: open(a.report, 'x').write(json.dumps(rep, indent=2) + chr(10))
raise SystemExit(4 if bad else 0)
