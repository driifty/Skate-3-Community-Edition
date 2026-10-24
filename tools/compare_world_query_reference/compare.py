"""Compare C++ and Rust SK3WQR01 world-query outputs word for word.

Usage: python compare.py CPP.bin RUST.bin [--input IN.bin] [--hashes source-hashes.json]
       [--label NAME] [--report NEW.json] [--withhold]
Every difference, signed zero included, is reported (exit 4); an exact match
exits 0. --withhold omits mismatch words from the report (game-derived input).
"""
import argparse, hashlib, json, struct
from pathlib import Path

IN_WORDS, OUT_WORDS = 24, 102

def field(word):
    if word == 0: return 'accepted'
    if word == 1: return 'count'
    if word < 5: return 'normal'
    if word < 101: return 'pair_a' if (word - 5) % 6 < 3 else 'pair_b'
    return 'separation_limit'

def read(path, words):
    data = path.read_bytes()
    if len(data) < 12 or data[:8] != b'SK3WQR01': raise ValueError(f'Bad header: {path}')
    count, = struct.unpack_from('<I', data, 8)
    if count > 65536 or len(data) != 12 + count * words * 4: raise ValueError(f'Bad length: {path}')
    return data, list(struct.iter_unpack(f'>{words}I', data[12:]))

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('cpp', type=Path); p.add_argument('rust', type=Path)
    p.add_argument('--input', type=Path); p.add_argument('--report', type=Path)
    p.add_argument('--hashes', type=Path); p.add_argument('--label', default='synthetic')
    p.add_argument('--withhold', action='store_true')
    a = p.parse_args()
    cb, cpp = read(a.cpp, OUT_WORDS); rb, rust = read(a.rust, OUT_WORDS)
    if len(cpp) != len(rust): raise ValueError('Case count differs')
    exact = zero = other = flips = 0; per = {}; first = []
    for case, (l, r) in enumerate(zip(cpp, rust)):
        exact += l == r
        flips += l[0] != r[0]
        for word, (x, y) in enumerate(zip(l, r)):
            if x == y: continue
            z = (x & 0x7fffffff) == (y & 0x7fffffff) == 0
            zero += z; other += not z
            key = field(word); per.setdefault(key, [0, 0])[0 if z else 1] += 1
            if len(first) < 16: first.append(dict(case=case, word=word, field=key, cpp=f'{x:08x}', rust=f'{y:08x}', zero_sign_only=z))
    rep = dict(origin=f'{a.label} differential; NOT Xbox verification', cases=len(cpp), exact_cases=exact,
               words_compared=len(cpp) * OUT_WORDS, zero_sign_mismatches=zero, other_mismatches=other, accept_flips=flips,
               accepted_cpp=sum(c[0] for c in cpp), accepted_rust=sum(c[0] for c in rust),
               by_field={k: dict(zero_sign=v[0], other=v[1]) for k, v in sorted(per.items())},
               cpp_output_sha256=hashlib.sha256(cb).hexdigest(), rust_output_sha256=hashlib.sha256(rb).hexdigest(),
               first_mismatches=f'{len(first)} entries withheld (derived from game geometry)' if a.withhold else first)
    if a.input:
        ib, inputs = read(a.input, IN_WORDS)
        if len(inputs) != len(cpp): raise ValueError('Input/output case counts differ')
        rep['input_sha256'] = hashlib.sha256(ib).hexdigest()
    if a.hashes: rep['reference_sources'] = json.loads(a.hashes.read_text())
    text = json.dumps(rep, indent=2); print(text)
    if a.report:
        with a.report.open('x', encoding='utf-8') as out: out.write(text + '\n')
    return 4 if zero or other else 0

if __name__ == '__main__':
    raise SystemExit(main())
