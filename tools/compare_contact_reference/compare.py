"""Compare every corpus output word; zero-sign differences remain mismatches."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

def read(path, words=96, magic=b'SK3CTR01'):
    data = path.read_bytes()
    if len(data) < 12 or data[:8] != magic:
        raise ValueError('Bad synthetic corpus header')
    count, = struct.unpack_from('<I', data, 8)
    if count > 4096 or len(data) != 12 + count * words * 4:
        raise ValueError('Bad synthetic corpus length')
    return data, list(struct.iter_unpack(f'>{words}I', data[12:]))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cpp', type=Path)
    parser.add_argument('rust', type=Path)
    parser.add_argument('--report', type=Path)
    parser.add_argument('--input', type=Path)
    parser.add_argument('--reference-source', type=Path, action='append', default=[])
    parser.add_argument('--kind', choices=['contact','build'], default='contact')
    args = parser.parse_args()
    words, input_words, magic = (70,65,b'SK3CBR01') if args.kind == 'build' else (96,96,b'SK3CTR01')
    cpp_bytes, cpp = read(args.cpp,words,magic)
    rust_bytes, rust = read(args.rust,words,magic)
    if len(cpp) != len(rust):
        raise ValueError('Case count differs')
    exact_cases = zero_sign = other = 0
    first = []
    for case, (left, right) in enumerate(zip(cpp, rust)):
        exact_cases += left == right
        for word, (a, b) in enumerate(zip(left, right)):
            if a == b:
                continue
            zero = (a & 0x7fffffff) == (b & 0x7fffffff) == 0
            zero_sign += zero
            other += not zero
            if len(first) < 12:
                first.append(dict(case=case, word=word, cpp=f'{a:08x}', rust=f'{b:08x}', zero_sign_only=zero))
    report = dict(origin='synthetic differential; NOT Xbox verification',
                  scope=args.kind, cases=len(cpp), exact_cases=exact_cases, words_compared=len(cpp)*words,
                  zero_sign_mismatches=zero_sign, other_mismatches=other,
                  cpp_output_sha256=hashlib.sha256(cpp_bytes).hexdigest(),
                  rust_output_sha256=hashlib.sha256(rust_bytes).hexdigest(), first_mismatches=first)
    if args.input:
        input_bytes, inputs = read(args.input,input_words,magic)
        if len(inputs) != len(cpp):
            raise ValueError('Input/output case counts differ')
        report['input_sha256'] = hashlib.sha256(input_bytes).hexdigest()
    report['reference_sources'] = [dict(name=path.name, sha256=hashlib.sha256(path.read_bytes()).hexdigest())
                                   for path in args.reference_source]
    text = json.dumps(report, indent=2)
    print(text)
    if args.report:
        with args.report.open('x', encoding='utf-8') as output:
            output.write(text+'\n')
    # A sign-only difference is reported as a DIFFERENCE, not silently passed.
    return 4 if zero_sign or other else 0

if __name__ == '__main__':
    raise SystemExit(main())
