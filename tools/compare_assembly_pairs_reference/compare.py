#!/usr/bin/env python3
"""Compare fixed 132-u32 assembly-pair outputs from C++ and Rust.
Usage: python compare.py CPP RUST REPORT [--input INPUT_CORPUS]
The report includes hashes for inputs, exact words, signed-zero deltas,
numeric deltas, count differences, and acceptance flips.
"""
from pathlib import Path
import argparse
import hashlib
import json
import struct

WORDS_PER_RECORD = 132
MASK = 0x7fffffff
EMPTY_HASH = hashlib.sha256(b"").hexdigest()


def sha(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def tuples_hash(items: list[tuple[int, ...]]) -> str:
    return sha(b"".join(struct.pack("<I", x) for item in items for x in item))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cpp", type=Path)
    parser.add_argument("rust", type=Path)
    parser.add_argument("report", type=Path)
    parser.add_argument("--input", type=Path, help="optional input corpus to include by hash")
    args = parser.parse_args()
    cpp_bytes = args.cpp.read_bytes()
    rust_bytes = args.rust.read_bytes()
    for label, data in (("CPP", cpp_bytes), ("RUST", rust_bytes)):
        if len(data) % (WORDS_PER_RECORD * 4):
            parser.error(f"{label} byte length {len(data)} is not a whole 132-word record")
    if len(cpp_bytes) != len(rust_bytes):
        parser.error("CPP and RUST output lengths differ")
    records = len(cpp_bytes) // (WORDS_PER_RECORD * 4)
    cpp = struct.unpack(f"<{records * WORDS_PER_RECORD}I", cpp_bytes)
    rust = struct.unpack(f"<{records * WORDS_PER_RECORD}I", rust_bytes)
    exact_words = 0
    exact_records = 0
    zero_sign: list[tuple[int, ...]] = []
    numeric: list[tuple[int, ...]] = []
    countdiff: list[tuple[int, ...]] = []
    acceptflips: list[tuple[int, ...]] = []
    for record in range(records):
        equal = True
        base = record * WORDS_PER_RECORD
        for word in range(WORDS_PER_RECORD):
            a, b = cpp[base + word], rust[base + word]
            if a == b:
                exact_words += 1
                continue
            equal = False
            if word == 0:
                countdiff.append((record, a, b))
                if bool(a) != bool(b):
                    acceptflips.append((record, a, b))
            elif (a & MASK) == 0 and (b & MASK) == 0:
                zero_sign.append((record, word, a, b))
            else:
                numeric.append((record, word, a, b))
        exact_records += int(equal)
    report = {
        "recordCount": records,
        "wordsPerRecord": WORDS_PER_RECORD,
        "cpp": {"path": str(args.cpp), "bytes": len(cpp_bytes), "sha256": sha(cpp_bytes)},
        "rust": {"path": str(args.rust), "bytes": len(rust_bytes), "sha256": sha(rust_bytes)},
        "exact": {"words": exact_words, "records": exact_records},
        "zeroSign": {"wordDifferences": len(zero_sign), "sha256": tuples_hash(zero_sign)},
        "numeric": {"wordDifferences": len(numeric), "sha256": tuples_hash(numeric)},
        "countDiff": {"records": len(countdiff), "sha256": tuples_hash(countdiff)},
        "acceptFlips": {"records": len(acceptflips), "sha256": tuples_hash(acceptflips)},
    }
    if args.input is not None:
        input_bytes = args.input.read_bytes()
        report["input"] = {"path": str(args.input), "bytes": len(input_bytes), "sha256": sha(input_bytes)}
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
