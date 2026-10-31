#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Read the original ABIN blend-pose key streams, independently of joint decoding.

Layout checked against TU3 Andale::Clip::EvalBlendPose (82D26010).
Outputs contain owned game data and must stay under this checkout's private/.
This is an offline inspector, not a runtime blend-tree evaluator.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import struct

BANKS = ("OnBoard", "OffBoard", "cac_viewer_male", "cac_viewer_female", "marquee_viewer", "sk83_marquee_viewer")

def name36(data, at):
    alphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ_"
    text = ""
    for word in struct.unpack_from(">6I", data, at):
        for weight in (79235168, 2085136, 54872, 1444, 38, 1):
            digit, word = divmod(word, weight)
            if digit > 37:
                raise ValueError("Invalid FastString36 digit")
            if digit:
                text += alphabet[digit - 1]
    return text

def inspect(data):
    clips = []
    at = 0x30
    while at + 0x30 <= len(data):
        size, kind, codec = struct.unpack_from(">III", data, at)
        if size == 0 and not any(data[at:]):
            break
        if size < 0x30 or at + size > len(data):
            raise ValueError(f"Invalid ABIN record at {at:#x}")
        end = at + size
        if kind == 2:
            base = (at + 0x37) & ~15
            if base + 0x38 > end:
                raise ValueError("Truncated AnimationData")
            table, flags = struct.unpack_from(">II", data, base + 0x30)
            count = (flags >> 13) & 31
            if count and (table < 0x38 or base + table + count * 4 > end):
                raise ValueError("Blend-pose table outside clip")
            streams = []
            for index in range(count):
                rel = struct.unpack_from(">I", data, base + table + index * 4)[0]
                part = base + rel
                if part < base or part + 52 > end:
                    raise ValueError("BlendPosePart outside clip")
                keys = struct.unpack_from(">I", data, part + 48)[0]
                if keys > (end - part - 52) // 4:
                    raise ValueError("BlendPosePart keys outside clip")
                # Signed times are intentional: some authored keys precede time0.
                values = [list(struct.unpack_from(">hH", data, part + 52 + k * 4)) for k in range(keys)]
                streams.append(dict(part=name36(data, part), mirror_part=name36(data, part + 24), offset=part, keys=values))
            fps, frames = struct.unpack_from(">ff", data, base + 32)
            clips.append(dict(clip=name36(data, at + 16), block_offset=at, data_base=base,
                              codec=codec, fps=fps, frames=frames, flags=flags,
                              stream_table_relative=table, streams=streams))
        at = end
    return clips

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bank-dir", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    args = p.parse_args()
    private = Path(__file__).resolve().parents[2] / "private"
    if not args.out.resolve().is_relative_to(private):
        p.error("Owned-data output must be under this checkout's private/")
    result = []
    for stem in BANKS:
        path = args.bank_dir / (stem + ".abin")
        data = path.read_bytes()
        clips = inspect(data)
        values = collections.Counter(value for row in clips for stream in row["streams"]
                                     if stream["part"] in ("LEFTHAND", "RIGHTHAND") for _, value in stream["keys"])
        count = sum(any(s["keys"] for s in row["streams"]) for row in clips)
        result.append(dict(bank=stem, source=str(path), sha256=hashlib.sha256(data).hexdigest(),
                           clips=clips, clip_count=len(clips), nonempty_stream_clips=count,
                           hand_key_values=dict(sorted(values.items()))))
        print(f"{stem}: {len(clips)} clips, {count} with nonempty pose streams")
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")

if __name__ == "__main__":
    main()
