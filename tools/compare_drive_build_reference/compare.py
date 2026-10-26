"""Compare SK3DBO01 drive rows (96 words per case) word for word.
Usage: python compare.py CORPUS.bin CPP.bin RUST.bin [--report NEW.json]
Every difference counts (signed zero included). Results are split by corpus
kind (Joint+0: 0 physical, 1 raw) and grouped by row byte offset, with the
largest relative difference per offset, so each gap can be traced to a
listing site. W lanes the joint pass never reads are listed apart."""
import argparse, collections, hashlib, json, struct
from pathlib import Path
IN_WORDS = 165
# W lanes the drive pass reads: +44 +60 (softness), +108..+188 (limits) and
# +300 +348 (inverse masses). Every other W lane is unread by 82AE2E78.
READ_W = {44, 60, 108, 124, 140, 156, 172, 188, 300, 348}
def rows(p, magic, words):
    d = Path(p).read_bytes(); assert d[:8] == magic
    return d, list(struct.iter_unpack('>%dI' % words, d[12:]))
a = argparse.ArgumentParser(); a.add_argument('corpus'); a.add_argument('cpp'); a.add_argument('rust'); a.add_argument('--report'); a = a.parse_args()
ib, ins = rows(a.corpus, b'SK3DBD01', IN_WORDS); cb, c = rows(a.cpp, b'SK3DBO01', 96); rb, r = rows(a.rust, b'SK3DBO01', 96)
F = lambda w: struct.unpack('>f', struct.pack('>I', w))[0]
rep = dict(input_sha256=hashlib.sha256(ib).hexdigest(), cpp_sha256=hashlib.sha256(cb).hexdigest(), rust_sha256=hashlib.sha256(rb).hexdigest())
failing = False
for kind, name in ((0, 'physical'), (1, 'raw')):
    cases = exact = exact_read = 0; by = collections.Counter(); worst = collections.defaultdict(float); zero = 0
    for w, x, y in zip(ins, c, r):
        if w[0] != kind: continue
        cases += 1; exact += x == y; read_ok = True
        for i, (p, q) in enumerate(zip(x, y)):
            if p == q: continue
            off = i * 4
            if (p & 0x7fffffff) == (q & 0x7fffffff) == 0: zero += 1; continue
            if off % 16 != 12 or off in READ_W: read_ok = False
            by[off] += 1
            fp, fq = F(p), F(q)
            rel = 1.0 if fp != fp or fq != fq else abs(fp - fq) / max(abs(fp), abs(fq), 1e-30)
            worst[off] = max(worst[off], rel)
        exact_read += read_ok
    rep[name] = dict(cases=cases, exact_cases=exact, cases_equal_on_solver_read_words=exact_read, zero_sign_mismatches=zero,
                     mismatches_by_row_byte={'+%d%s' % (k, ' (unread W)' if k % 16 == 12 and k not in READ_W else ''):
                                             dict(count=by[k], max_relative=float('%.3g' % worst[k])) for k in sorted(by)})
    failing = failing or bool(by) or bool(zero)
print(json.dumps(rep, indent=2))
if a.report: open(a.report, 'x').write(json.dumps(rep, indent=2) + chr(10))
raise SystemExit(4 if failing else 0)
