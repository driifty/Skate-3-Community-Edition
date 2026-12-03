"""Packs the TAS tools mod (a launcher .sce, type "tas"; docs/TAS.md "The lock") from a TAS key file.

    python tools/make_tas_mod.py KEY_FILE OUT.sce [--version 1.0.0]

KEY_FILE is the private key (skate 3 cpp/private/tas/tas.key: never in this repository, never printed). The package holds info.json, a
thumbnail drawn here and mod/tas.s3taskey (the key). Whoever has the package has the key: share it only where the TAS tools may go.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
import sys
import zipfile
import zlib
from pathlib import Path


def read_key(path: Path) -> bytes:
    text = path.read_bytes().decode("utf-8-sig")
    lines = [l.strip() for l in text.splitlines() if l.strip()]
    if len(lines) < 2 or lines[0] != "S3TASKEY 1" or len(lines[1]) != 64:
        raise SystemExit(f"{path} is not a TAS key file")
    return bytes.fromhex(lines[1])


def png(width: int, height: int, pixel) -> bytes:
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            raw.extend(pixel(x, y))
    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def thumbnail() -> bytes:
    """256 x 256: the graph editor in miniature (dark lanes, a blue stick curve, orange button bars, the playhead)."""
    w = h = 256
    def curve(x: int) -> float:
        return 70 + 34 * math.sin(x / 17.0) * math.cos(x / 41.0)
    def pixel(x: int, y: int):
        bg = (14, 17, 20) if (y // 32) % 2 == 0 else (18, 21, 25)
        if 40 <= y <= 110 and abs(y - curve(x)) < 2.2:
            return (90, 184, 255)
        if 128 <= y <= 168 and abs(y - (148 - 18 * math.sin(x / 9.0))) < 2.0:
            return (190, 140, 255)
        for row, (a, b) in enumerate(((20, 70), (110, 150), (190, 240))):
            if 186 + row * 16 <= y <= 196 + row * 16 and a <= x <= b:
                return (255, 140, 40)
        if 168 <= x <= 170:
            return (255, 116, 0)
        if y < 6:
            return (255, 116, 0)
        return bg
    return png(w, h, pixel)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("key", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--version", default="1.0.0")
    args = parser.parse_args()
    key = read_key(args.key)
    key_id = hashlib.sha256(b"s3tas key id\x00" + key).hexdigest()[:16]
    info = {
        "id": "tas-tools",
        "name": "TAS Tools",
        "version": args.version,
        "type": "tas",
        "author": "Skate 3 Community Edition",
        "description": "Tool-assisted runs: record a run, edit its inputs tick by tick in a graph editor, slow the game down, step one "
                       "tick at a time, go back and re-record from any point, stitch takes together, save and share .s3tas files. "
                       "In Free Skate and Party Play: F7 in the game.",
        "tags": ["tas", "tools"],
    }
    args.out.parent.mkdir(parents=True, exist_ok=True)
    part = args.out.with_name(args.out.name + ".part")
    with zipfile.ZipFile(part, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr("info.json", json.dumps(info, indent=2) + "\n")
        archive.writestr("thumb.png", thumbnail())
        archive.writestr("mod/tas.s3taskey", "S3TASKEY 1\n" + key.hex() + "\n")
    part.replace(args.out)
    print(f"TAS mod written: {args.out} (key id {key_id})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
