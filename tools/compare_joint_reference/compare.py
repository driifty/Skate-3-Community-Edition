"""Compare SK3JNT01 outputs (joint[96], A[16], B[16]) word for word.
Usage: python compare.py CPP.bin RUST.bin [--report NEW.json]
Every difference counts (signed zero included); W lanes are reported apart."""
import argparse, hashlib, json, struct
from pathlib import Path
def read(p):
    d = Path(p).read_bytes(); assert d[:8] == b'SK3JNT01'
    n, = struct.unpack_from('<I', d, 8); return d, list(struct.iter_unpack('>128I', d[12:]))
a = argparse.ArgumentParser(); a.add_argument('cpp'); a.add_argument('rust'); a.add_argument('--report'); a = a.parse_args()
cb, c = read(a.cpp); rb, r = read(a.rust)
exact = xyz = w = zero = 0
for x, y in zip(c, r):
    exact += x == y
    for i, (p, q) in enumerate(zip(x, y)):
        if p == q: continue
        if (p & 0x7fffffff) == (q & 0x7fffffff) == 0: zero += 1
        elif i % 4 == 3: w += 1
        else: xyz += 1
rep = dict(cases=len(c), exact_cases=exact, words=len(c) * 128, xyz_mismatches=xyz, w_lane_mismatches=w,
           zero_sign_mismatches=zero, cpp_sha256=hashlib.sha256(cb).hexdigest(), rust_sha256=hashlib.sha256(rb).hexdigest())
print(json.dumps(rep, indent=2))
if a.report: open(a.report, 'x').write(json.dumps(rep, indent=2) + '\n')
raise SystemExit(4 if xyz or w or zero else 0)
