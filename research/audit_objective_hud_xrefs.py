#!/usr/bin/env python3
"""Bounded xref scan for the candidate TU3 objective HUD callback paths.

This is a research aid, not a decompiler: direct branch scans do not see
indirect/vtable calls, and immediate-pair scans only cover lis/addi address
materialization.
"""
from __future__ import annotations

import argparse
import hashlib
import re
import struct
from pathlib import Path

BASE = 0x82000000
TARGETS = {
    "Objective_GetObjectiveState": 0x8265CF20,
    "objective_row_builder_cached": 0x82664CC8,
    "objective_row_builder_array": 0x825BF358,
    "GetDisplayedObjectives": 0x82C6D5E8,
}
OBJECTIVE_KEY = 0x821F49A4
OBJECTIVE_STATE_CALLBACK = TARGETS["Objective_GetObjectiveState"]


def signed16(value: int) -> int:
    return value - 0x10000 if value & 0x8000 else value


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "image",
        nargs="?",
        type=Path,
        default=Path(__file__).resolve().parents[1] / "research/private/tu3/tu3-mapped.bin",
    )
    args = parser.parse_args()
    image = args.image.read_bytes()
    print(f"image_sha256={hashlib.sha256(image).hexdigest().upper()}")
    calls: dict[int, list[int]] = {address: [] for address in TARGETS.values()}
    key_xrefs: list[int] = []
    for offset in range(0, len(image) - 3, 4):
        word = int.from_bytes(image[offset : offset + 4], "big")
        pc = BASE + offset
        # PPC direct relative branch (b/bl), AA=0; keep link and non-link alike.
        if word >> 26 == 18 and not (word & 2):
            displacement = word & 0x03FFFFFC
            if displacement & 0x02000000:
                displacement -= 1 << 26
            target = pc + displacement
            if target in calls:
                calls[target].append(pc)
        # Narrow xref scan for lis/addi materialization of the "objective" key.
        if word >> 26 != 14 or (word & 0xFFFF) != (OBJECTIVE_KEY & 0xFFFF):
            continue
        base_register = (word >> 16) & 0x1F
        low = signed16(word & 0xFFFF)
        for previous in range(max(0, offset - 12), offset, 4):
            high_word = int.from_bytes(image[previous : previous + 4], "big")
            if high_word >> 26 != 15 or ((high_word >> 21) & 0x1F) != base_register:
                continue
            if ((high_word >> 16) & 0x1F) != 0:
                continue
            high = high_word & 0xFFFF
            if ((high << 16) + low) & 0xFFFFFFFF == OBJECTIVE_KEY:
                key_xrefs.append(pc)
                break

    for name, target in TARGETS.items():
        sites = ", ".join(f"0x{site:08X}" for site in calls[target]) or "none"
        print(f"direct_bl_xrefs {name} 0x{target:08X}: {sites}")
    pointer = struct.pack(">I", OBJECTIVE_STATE_CALLBACK)
    pointer_refs = [
        BASE + offset
        for offset in range(0, len(image) - 3, 4)
        if image[offset : offset + 4] == pointer
    ]
    print(
        "aligned_callback_pointer_occurrences Objective_GetObjectiveState: "
        + (", ".join(f"0x{site:08X}" for site in pointer_refs) or "none")
    )
    names = sorted(set(re.findall(rb"Objective_[A-Za-z0-9_]{1,80}", image)))
    print("Objective_* interface strings:")
    for name in names:
        print(f"  {name.decode('ascii')}")
    print(
        "lis_addi_xrefs_to_objective_instance_key: "
        + (", ".join(f"0x{site:08X}" for site in key_xrefs) or "none")
    )


if __name__ == "__main__":
    main()

